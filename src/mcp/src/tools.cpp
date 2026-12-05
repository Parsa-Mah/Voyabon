// voyabon-mcp - the M5 default tool set (create_card, add_effect, run_simulation).
//
// Every tool is AI-first: arguments are validated strictly up front, every
// error is a structured ToolExecutionError (never a raw exception), and
// results are plain JSON objects that carry "valid" plus the outcome.
#include "voyabon/mcp.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <map>
#include <thread>

#include "voyabon/agent.hpp"
#include "voyabon/dsl.hpp"
#include "voyabon/duel_config.hpp"
#include "voyabon/duel_schema.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/project_session.hpp"
#include "voyabon/replay.hpp"
#include "voyabon/schema.hpp"
#include "voyabon/types.hpp"

namespace voyabon::mcp {

namespace {

// --- shared helpers ──────────────────────────────────────────────────────────

// Hard resource caps (D-04 / EV-36). MCP is a trust boundary: a connected
// client must not be able to request unbounded work. Values are deliberately
// high enough for real use and low enough to bound memory/CPU.
inline constexpr std::int64_t kMaxMatches = 1'000'000;
inline constexpr std::int64_t kMaxEffectsPerCard = 64;
inline constexpr std::int64_t kMaxCardCost = 1'000'000;

/// Jobs cap: four times the hardware concurrency (at least 4). `jobs = 0`
/// still means "use hardware concurrency" inside runSimulation.
std::uint32_t maxJobs() {
    unsigned hardware = std::thread::hardware_concurrency();
    if (hardware == 0) hardware = 1;
    return hardware * 4u;
}

/// Load + validate the project (and its duel config when present) through the
/// shared duel::loadProjectSession (D-07). Throws ToolExecutionError when the
/// project is not valid.
using LoadedProject = duel::ProjectSession;

LoadedProject loadAndValidate(const std::string& projectPath) {
    auto session = duel::loadProjectSession(std::filesystem::path(projectPath));
    if (!session.coreValid) {
        throw ToolExecutionError(
            "project validation failed (" + std::to_string(session.coreErrors.size()) +
            " error(s)): " +
            (session.coreErrors.empty() ? "unknown" : session.coreErrors.front().message));
    }
    if (session.hasDuel && !session.duelValid) {
        throw ToolExecutionError(
            "duel.json validation failed (" + std::to_string(session.duelErrors.size()) +
            " error(s)): " +
            (session.duelErrors.empty() ? "unknown" : session.duelErrors.front().message));
    }
    return session;
}

/// Re-run the full project validation (core + duel, when present) after a
/// write. Throws ToolExecutionError with the collected errors when it fails.
void requireProjectValid(const std::string& projectPath, const std::string& whatHappened) {
    try {
        (void)loadAndValidate(projectPath);
    } catch (const ToolExecutionError& e) {
        throw ToolExecutionError(std::string(whatHappened) + ": " + e.message_);
    }
}

void requireString(const nlohmann::json& args, const std::string& field) {
    auto it = args.find(field);
    if (it == args.end() || !it->is_string() || it->get<std::string>().empty()) {
        throw ToolExecutionError("'" + field + "' is required (non-empty string)");
    }
}

void requireInteger(const nlohmann::json& args, const std::string& field, std::int64_t minimum) {
    auto it = args.find(field);
    if (it == args.end() || !it->is_number_integer() || it->get<std::int64_t>() < minimum) {
        throw ToolExecutionError("'" + field +
                                 "' is required (integer >= " + std::to_string(minimum) + ")");
    }
}

void requireIntegerAtMost(const nlohmann::json& args, const std::string& field,
                          std::int64_t maximum) {
    auto it = args.find(field);
    if (it != args.end() && it->is_number_integer() && it->get<std::int64_t>() > maximum) {
        throw ToolExecutionError("'" + field + "' must be <= " + std::to_string(maximum));
    }
}

void requireProjectPath(const nlohmann::json& args) {
    requireString(args, "projectPath");
    const auto& path = args.at("projectPath").get<std::string>();
    if (!std::filesystem::exists(path)) {
        throw ToolExecutionError("project path does not exist: " + path);
    }
    if (!std::filesystem::is_directory(path)) {
        throw ToolExecutionError("project path is not a directory: " + path);
    }
}

// Card ids / file names: keep to a safe alphabet so a card id can never escape
// the cards/ directory.
bool isFilenameSafeId(const std::string& id) {
    if (id.empty()) return false;
    if (id.size() > 64) return false;
    for (const char c : id) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
              c == '.')) {
            return false;
        }
    }
    return true;
}

/// Validate one effect record (shape + duel-layer interpretability when a
/// duel config is present). Returns the parsed record, or throws.
core::EffectRecord validateEffect(const nlohmann::json& effectJson,
                                  const duel::DuelConfig* duelConfig,
                                  const std::string& ownerLabel) {
    if (!effectJson.is_object()) {
        throw ToolExecutionError(ownerLabel + ": effect record must be an object");
    }
    auto parsed = core::EffectRecord::fromJSON(effectJson);
    if (!parsed.has_value()) {
        throw ToolExecutionError(ownerLabel + ": " + parsed.error().message);
    }
    // Core schema only guarantees type/payload shape; the game layer decides
    // what is interpretable. When a duel config is present, enforce the same
    // rule the duel layer uses (damage/heal/draw with integer amount >= 1 and
    // an optional self/enemy target).
    if (duelConfig != nullptr && !duel::duelLayerAcceptsEffect(*parsed)) {
        throw ToolExecutionError(ownerLabel + ": unsupported effect '" + parsed->type +
                                 "' (this project supports 'damage', 'heal' and 'draw' with "
                                 "integer 'amount' >= 1 and an optional 'self'/'enemy' target)");
    }
    return *parsed;
}

// --- create_card ─────────────────────────────────────────────────────────────

nlohmann::json handleCreateCard(const nlohmann::json& args) {
    requireProjectPath(args);
    requireString(args, "id");
    requireString(args, "name");
    requireInteger(args, "cost", 0);
    requireIntegerAtMost(args, "cost", kMaxCardCost);

    const auto& projectPath = args.at("projectPath").get<std::string>();
    const auto& id = args.at("id").get<std::string>();
    const auto& name = args.at("name").get<std::string>();
    const auto& cost = args.at("cost").get<std::int64_t>();

    // Effects (optional, default empty).
    std::vector<core::EffectRecord> effects;
    auto effectsIt = args.find("effects");
    if (effectsIt != args.end()) {
        if (!effectsIt->is_array()) {
            throw ToolExecutionError("'effects' must be an array");
        }
        if (static_cast<std::int64_t>(effectsIt->size()) > kMaxEffectsPerCard) {
            throw ToolExecutionError("'effects' must contain at most " +
                                     std::to_string(kMaxEffectsPerCard) + " entries");
        }
        for (const auto& effectJson : *effectsIt) {
            effects.push_back(validateEffect(effectJson, nullptr, "effects"));
        }
    }

    if (!isFilenameSafeId(id)) {
        throw ToolExecutionError("'id' must be a safe filename (lowercase letters, digits, '-', "
                                 "'_', '.'; max 64 chars)");
    }

    auto loaded = loadAndValidate(projectPath);
    const core::Project& project = *loaded.project;

    // Refuse to overwrite an existing card (same rule as the replay log's
    // duplicate-match guard).
    for (const auto& card : project.cards) {
        if (card.id == id) {
            throw ToolExecutionError("card id '" + id + "' already exists in this project");
        }
    }

    // Validate the new card against the project's game layer (duel).
    if (loaded.config.has_value()) {
        core::CardDefinition newCard(id, name, static_cast<std::int32_t>(cost), effects);
        for (const auto& effect : newCard.effects) {
            if (!duel::duelLayerAcceptsEffect(effect)) {
                throw ToolExecutionError(
                    "unsupported effect '" + effect.type +
                    "' (this project supports 'damage', 'heal' and 'draw' with integer 'amount' >= "
                    "1 and an optional 'self'/'enemy' target)");
            }
        }
    }

    // Write the card file with the project's existing formatting (sorted keys,
    // 2-space indent - same as the hand-written CardForge cards).
    core::CardDefinition card(id, name, static_cast<std::int32_t>(cost), effects);
    const auto cardsDir = std::filesystem::path(projectPath) / "cards";
    std::filesystem::create_directories(cardsDir);
    const auto cardFile = cardsDir / (id + ".json");
    {
        std::ofstream out(cardFile);
        if (!out.is_open()) {
            throw ToolExecutionError("cannot write card file: " + cardFile.string());
        }
        out << card.toJSON().dump(2) << '\n';
    }

    // Re-load from disk to confirm the project still validates end-to-end.
    requireProjectValid(projectPath, "project no longer validates after create_card");

    nlohmann::json result{
        {"valid", true},
        {"tool", "create_card"},
        {"card", card.toJSON()},
        {"cardFile", cardFile.string()},
    };
    return result;
}

// --- add_effect ──────────────────────────────────────────────────────────────

nlohmann::json handleAddEffect(const nlohmann::json& args) {
    requireProjectPath(args);
    requireString(args, "cardId");

    const auto& projectPath = args.at("projectPath").get<std::string>();
    const auto& cardId = args.at("cardId").get<std::string>();

    auto effectIt = args.find("effect");
    if (effectIt == args.end() || !effectIt->is_object()) {
        throw ToolExecutionError("'effect' is required (object with 'type' and 'payload')");
    }

    auto loaded = loadAndValidate(projectPath);
    core::Project project = *loaded.project;

    // Find the card.
    auto cardIt =
        std::find_if(project.cards.begin(), project.cards.end(),
                     [&cardId](const core::CardDefinition& card) { return card.id == cardId; });
    if (cardIt == project.cards.end()) {
        throw ToolExecutionError("card '" + cardId + "' not found in this project");
    }

    auto effect = validateEffect(*effectIt, loaded.config ? &*loaded.config : nullptr, "effect");

    // Apply to the in-memory copy, then rewrite the card file.
    core::CardDefinition updated = *cardIt;
    if (static_cast<std::int64_t>(updated.effects.size()) >= kMaxEffectsPerCard) {
        throw ToolExecutionError("card '" + cardId + "' already has the maximum of " +
                                 std::to_string(kMaxEffectsPerCard) + " effects");
    }
    updated.effects.push_back(effect);

    const auto cardFile = std::filesystem::path(projectPath) / "cards" / (cardId + ".json");
    {
        std::ofstream out(cardFile);
        if (!out.is_open()) {
            throw ToolExecutionError("cannot write card file: " + cardFile.string());
        }
        out << updated.toJSON().dump(2) << '\n';
    }

    // Re-load from disk to confirm the project still validates end-to-end.
    requireProjectValid(projectPath, "project no longer validates after add_effect");

    nlohmann::json result{
        {"valid", true},
        {"tool", "add_effect"},
        {"cardId", cardId},
        {"card", updated.toJSON()},
    };
    return result;
}

// --- run_simulation ──────────────────────────────────────────────────────────

nlohmann::json handleRunSimulation(const nlohmann::json& args) {
    requireProjectPath(args);
    requireInteger(args, "matches", 1);
    requireIntegerAtMost(args, "matches", kMaxMatches);

    const auto& projectPath = args.at("projectPath").get<std::string>();
    const auto& matches = args.at("matches").get<std::int64_t>();

    std::uint32_t jobs = 0;  // 0 = hardware concurrency
    auto jobsIt = args.find("jobs");
    if (jobsIt != args.end()) {
        if (!jobsIt->is_number_integer() || jobsIt->get<std::int64_t>() < 0) {
            throw ToolExecutionError("'jobs' must be an integer >= 0 (0 = hardware concurrency)");
        }
        if (static_cast<std::uint64_t>(jobsIt->get<std::int64_t>()) > maxJobs()) {
            throw ToolExecutionError("'jobs' must be <= " + std::to_string(maxJobs()) +
                                     " (0 = hardware concurrency)");
        }
        jobs = static_cast<std::uint32_t>(jobsIt->get<std::int64_t>());
    }

    std::optional<std::uint64_t> seedHashOverride;
    auto seedIt = args.find("seedHashOverride");
    if (seedIt != args.end()) {
        if (!seedIt->is_number_integer() || seedIt->get<std::int64_t>() < 0) {
            throw ToolExecutionError("'seedHashOverride' must be an integer >= 0");
        }
        seedHashOverride = static_cast<std::uint64_t>(seedIt->get<std::int64_t>());
    }

    auto loaded = loadAndValidate(projectPath);
    if (!loaded.config.has_value()) {
        throw ToolExecutionError(
            "project has no duel.json: run_simulation requires a duel-enabled project");
    }

    auto result =
        replay::runSimulation(*loaded.project, *loaded.config, static_cast<std::uint32_t>(matches),
                              jobs, std::nullopt, seedHashOverride);

    nlohmann::json response = result.toJSON();
    response["valid"] = result.allOk;
    response["tool"] = "run_simulation";
    return response;
}

// --- compile_project ─────────────────────────────────────────────────────────

nlohmann::json handleCompileProject(const nlohmann::json& args) {
    requireProjectPath(args);
    const auto& projectPath = args.at("projectPath").get<std::string>();

    auto result = dsl::compileProject(std::filesystem::path(projectPath));
    nlohmann::json response = result.toJSON();
    response["tool"] = "compile_project";
    return response;
}

// --- check_project ───────────────────────────────────────────────────────────

nlohmann::json handleCheckProject(const nlohmann::json& args) {
    requireProjectPath(args);
    const auto& projectPath = args.at("projectPath").get<std::string>();

    agent::CheckOptions options;
    options.compile = false;  // read-only tool: never rewrite cards from here
    auto simulateIt = args.find("simulate");
    if (simulateIt != args.end()) {
        if (!simulateIt->is_boolean()) {
            throw ToolExecutionError("'simulate' must be a boolean");
        }
        options.simulate = simulateIt->get<bool>();
    }

    auto report = agent::checkProject(std::filesystem::path(projectPath), options);
    nlohmann::json response = report.toJSON();
    response["tool"] = "check_project";
    return response;
}

// --- get_project_schema ──────────────────────────────────────────────────────

nlohmann::json handleGetProjectSchema(const nlohmann::json& args) {
    std::string kind = "all";
    auto kindIt = args.find("kind");
    if (kindIt != args.end()) {
        if (!kindIt->is_string() || kindIt->get<std::string>().empty()) {
            throw ToolExecutionError("'kind' must be a non-empty string");
        }
        kind = kindIt->get<std::string>();
    }

    nlohmann::json schema;
    if (kind == "all") {
        schema = duel::schema::projectBundle();
    } else if (kind == "project") {
        schema = core::schema::projectFile();
    } else if (kind == "card") {
        schema = core::schema::cardFile();
    } else if (kind == "match_config") {
        schema = core::schema::matchConfigFile();
    } else if (kind == "deck") {
        schema = core::schema::deckFile();
    } else if (kind == "effect") {
        schema = core::schema::effectRecord();
    } else if (kind == "duel") {
        schema = duel::schema::duelFile();
    } else if (kind == "duel_effect") {
        schema = duel::schema::duelEffect();
    } else {
        throw ToolExecutionError("'kind' must be one of all, project, card, match_config, deck, "
                                 "effect, duel, duel_effect");
    }

    return nlohmann::json{
        {"valid", true},
        {"tool", "get_project_schema"},
        {"kind", kind},
        {"schema", schema},
    };
}

}  // namespace

// --- registration ─────────────────────────────────────────────────────────────

void registerDefaultTools(McpServer& server) {
    server.addTool(
        {
            .name = "create_card",
            .title = "Create a Card",
            .description = "Create a new card definition in the project's cards/ directory. "
                           "Validates the project and refuses to overwrite an existing card. "
                           "Limits: cost <= 1,000,000; at most 64 effects per card.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"id", {{"type", "string"}}},
                         {"name", {{"type", "string"}}},
                         {"cost", {{"type", "integer"}, {"minimum", 0}, {"maximum", kMaxCardCost}}},
                         {"effects",
                          {{"type", "array"},
                           {"items", {{"type", "object"}}},
                           {"maxItems", kMaxEffectsPerCard}}},
                     }},
                    {"required", {"projectPath", "id", "name", "cost"}},
                },
            .permission = ToolPermission::Write,
        },
        handleCreateCard);

    server.addTool(
        {
            .name = "add_effect",
            .title = "Add an Effect",
            .description = "Append an effect record to an existing card in the project and "
                           "rewrite the card file. Refuses to add effects to a card that does "
                           "not exist, that the duel layer cannot interpret, or that already "
                           "has 64 effects.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"cardId", {{"type", "string"}}},
                         {"effect",
                          {{"type", "object"},
                           {"properties",
                            {
                                {"type", {{"type", "string"}}},
                                {"payload", {{"type", "object"}}},
                            }},
                           {"required", {"type", "payload"}}}},
                     }},
                    {"required", {"projectPath", "cardId", "effect"}},
                },
            .permission = ToolPermission::Write,
        },
        handleAddEffect);

    server.addTool(
        {
            .name = "run_simulation",
            .title = "Run a Mass Simulation",
            .description = "Run N headless CardForge duel matches over a project and return "
                           "aggregate JSON: winner/reason distributions, total actions, and "
                           "per-match checksums. Read-only and fully deterministic. "
                           "Limits: matches <= 1,000,000; jobs <= 4x hardware concurrency.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"matches",
                          {{"type", "integer"}, {"minimum", 1}, {"maximum", kMaxMatches}}},
                         {"jobs", {{"type", "integer"}, {"minimum", 0}, {"maximum", maxJobs()}}},
                         {"seedHashOverride", {{"type", "integer"}, {"minimum", 0}}},
                     }},
                    {"required", {"projectPath", "matches"}},
                },
            .permission = ToolPermission::Read,
        },
        handleRunSimulation);

    server.addTool(
        {
            .name = "compile_project",
            .title = "Compile Card DSL",
            .description = "Compile every cards/*.dsl source into canonical cards/*.json. "
                           "All-or-nothing: if any source is invalid, no JSON file is written. "
                           "Requires write permission (start the server with --allow-write).",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                     }},
                    {"required", {"projectPath"}},
                },
            .permission = ToolPermission::Write,
        },
        handleCompileProject);

    server.addTool(
        {
            .name = "check_project",
            .title = "Check a Project",
            .description = "Run the in-process build-play-read-fix loop without writing: load, "
                           "validate, and (optionally) play one deterministic match. Returns "
                           "the same CheckReport JSON as `voyabon check --no-compile`. "
                           "Read-only; compile_project is the write-permission tool.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"simulate", {{"type", "boolean"}, {"default", true}}},
                     }},
                    {"required", {"projectPath"}},
                },
            .permission = ToolPermission::Read,
        },
        handleCheckProject);

    server.addTool(
        {
            .name = "get_project_schema",
            .title = "Get Project Schema",
            .description = "Return the JSON Schema (2020-12) for project files: project.json, "
                           "cards/*.json, match_config.json, decks/*.json, duel.json, and the "
                           "CardForge effect shape. Tool input schemas are already exposed by "
                           "tools/list. Read-only.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"kind",
                          {
                              {"type", "string"},
                              {"enum",
                               nlohmann::json::array({"all", "project", "card", "match_config",
                                                      "deck", "effect", "duel", "duel_effect"})},
                          }},
                     }},
                    {"required", nlohmann::json::array()},
                },
            .permission = ToolPermission::Read,
        },
        handleGetProjectSchema);
}

}  // namespace voyabon::mcp

// voyabon-mcp - curated MCP tools over the typed Voyabon API.
//
// This file owns MCP transport-facing argument validation and tool metadata.
// All project loading, validation, writes, and simulation go through
// voyabon-api; MCP remains a compatibility adapter, not a second
// implementation.
#include "voyabon/mcp.hpp"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "voyabon/api.hpp"
#include "voyabon/types.hpp"

namespace voyabon::mcp {

namespace {

// Hard resource caps (D-04 / EV-36). MCP is a trust boundary: a connected
// client must not be able to request unbounded work.
inline constexpr std::int64_t kMaxMatches = 1'000'000;
inline constexpr std::int64_t kMaxEffectsPerCard = 64;
inline constexpr std::int64_t kMaxCardCost = 1'000'000;

std::uint32_t maxJobs() {
    unsigned hardware = std::thread::hardware_concurrency();
    if (hardware == 0) hardware = 1;
    return hardware * 4u;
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

api::Client makeClient(const nlohmann::json& args) {
    return api::Client(args.at("projectPath").get<std::string>());
}

std::string errorText(const api::ApiError& error) {
    if (error.errors.empty()) return "unknown API error";
    if (error.errors.size() == 1) return error.errors.front().message;
    std::string text = std::to_string(error.errors.size()) + " error(s): ";
    text += error.errors.front().message;
    return text;
}

core::EffectRecord parseEffectArg(const nlohmann::json& effectJson, const std::string& ownerLabel) {
    if (!effectJson.is_object()) {
        throw ToolExecutionError(ownerLabel + ": effect record must be an object");
    }
    auto parsed = core::EffectRecord::fromJSON(effectJson);
    if (!parsed.has_value()) {
        throw ToolExecutionError(ownerLabel + ": " + parsed.error().message);
    }
    return *parsed;
}

// --- create_card -------------------------------------------------------------

nlohmann::json handleCreateCard(const nlohmann::json& args) {
    requireProjectPath(args);
    requireString(args, "id");
    requireString(args, "name");
    requireInteger(args, "cost", 0);
    requireIntegerAtMost(args, "cost", kMaxCardCost);

    const auto& id = args.at("id").get<std::string>();
    const auto& name = args.at("name").get<std::string>();
    const auto cost = args.at("cost").get<std::int64_t>();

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
            effects.push_back(parseEffectArg(effectJson, "effects"));
        }
    }

    auto client = makeClient(args);
    core::CardDefinition card(id, name, static_cast<std::int32_t>(cost), effects);
    auto created = client.createCard(card);
    if (!created.has_value()) throw ToolExecutionError(errorText(created.error()));

    return nlohmann::json{
        {"valid", true},
        {"tool", "create_card"},
        {"card", created->card.toJSON()},
        {"cardFile", created->file.string()},
    };
}

// --- add_effect --------------------------------------------------------------

nlohmann::json handleAddEffect(const nlohmann::json& args) {
    requireProjectPath(args);
    requireString(args, "cardId");

    const auto& cardId = args.at("cardId").get<std::string>();
    auto effectIt = args.find("effect");
    if (effectIt == args.end() || !effectIt->is_object()) {
        throw ToolExecutionError("'effect' is required (object with 'type' and 'payload')");
    }

    const auto effect = parseEffectArg(*effectIt, "effect");
    auto client = makeClient(args);
    auto updated = client.addEffect(cardId, effect);
    if (!updated.has_value()) throw ToolExecutionError(errorText(updated.error()));

    return nlohmann::json{
        {"valid", true},
        {"tool", "add_effect"},
        {"cardId", cardId},
        {"card", updated->card.toJSON()},
    };
}

// --- run_simulation ----------------------------------------------------------

nlohmann::json handleRunSimulation(const nlohmann::json& args) {
    requireProjectPath(args);
    requireInteger(args, "matches", 1);
    requireIntegerAtMost(args, "matches", kMaxMatches);

    const auto& matches = args.at("matches").get<std::int64_t>();

    std::uint32_t jobs = 0;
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

    auto client = makeClient(args);
    auto result = client.simulate(static_cast<std::uint32_t>(matches), jobs, seedHashOverride);
    if (!result.has_value()) throw ToolExecutionError(errorText(result.error()));

    nlohmann::json response = result->toJSON();
    response["valid"] = result->allOk;
    response["tool"] = "run_simulation";
    return response;
}

// --- compile_project ---------------------------------------------------------

nlohmann::json handleCompileProject(const nlohmann::json& args) {
    requireProjectPath(args);
    auto client = makeClient(args);
    auto result = client.compile();
    if (!result.has_value()) throw ToolExecutionError(errorText(result.error()));

    nlohmann::json response = result->toJSON();
    response["tool"] = "compile_project";
    return response;
}

// --- check_project -----------------------------------------------------------

nlohmann::json handleCheckProject(const nlohmann::json& args) {
    requireProjectPath(args);

    agent::CheckOptions options;
    options.compile = false;  // read-only tool: never rewrite cards from here
    auto simulateIt = args.find("simulate");
    if (simulateIt != args.end()) {
        if (!simulateIt->is_boolean()) {
            throw ToolExecutionError("'simulate' must be a boolean");
        }
        options.simulate = simulateIt->get<bool>();
    }

    auto client = makeClient(args);
    auto report = client.check(options);
    if (!report.has_value()) throw ToolExecutionError(errorText(report.error()));

    nlohmann::json response = report->toJSON();
    response["tool"] = "check_project";
    return response;
}

// --- get_project_schema ------------------------------------------------------

nlohmann::json handleGetProjectSchema(const nlohmann::json& args) {
    std::string kind = "all";
    auto kindIt = args.find("kind");
    if (kindIt != args.end()) {
        if (!kindIt->is_string() || kindIt->get<std::string>().empty()) {
            throw ToolExecutionError("'kind' must be a non-empty string");
        }
        kind = kindIt->get<std::string>();
    }

    auto client = api::Client(".");
    auto schema = client.schema(kind);
    if (!schema.has_value()) throw ToolExecutionError(errorText(schema.error()));

    return nlohmann::json{
        {"valid", true},
        {"tool", "get_project_schema"},
        {"kind", kind},
        {"schema", *schema},
    };
}

}  // namespace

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
                           "cards/*.json, match_config.json, decks/*.json, asset metadata "
                           "sidecars, duel.json, the CardForge effect shape, or the typed API "
                           "manifest. Read-only.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"kind",
                          {
                              {"type", "string"},
                              {"enum", nlohmann::json::array({"all", "api", "project", "card",
                                                              "match_config", "deck", "effect",
                                                              "asset", "duel", "duel_effect"})},
                          }},
                     }},
                    {"required", nlohmann::json::array()},
                },
            .permission = ToolPermission::Read,
        },
        handleGetProjectSchema);
}

}  // namespace voyabon::mcp

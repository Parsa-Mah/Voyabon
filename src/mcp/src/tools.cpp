// voyabon-mcp - curated MCP tools over the typed Voyabon API.
//
// This file owns MCP transport-facing argument validation and tool metadata.
// All project loading, validation, writes, and simulation go through
// voyabon-api; MCP remains a compatibility adapter, not a second
// implementation.
#include "voyabon/mcp.hpp"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "voyabon/api.hpp"
#include "voyabon/effects.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/skills.hpp"
#include "voyabon/types.hpp"

namespace voyabon::mcp {

namespace {

// Hard resource caps (D-04 / EV-36). MCP is a trust boundary: a connected
// client must not be able to request unbounded work.
inline constexpr std::int64_t kMaxMatches = 1'000'000;
inline constexpr std::int64_t kMaxEffectsPerCard =
    static_cast<std::int64_t>(duel::kMaxCardEffects);
inline constexpr std::int64_t kMaxCardCost = 1'000'000;
// Fixed worker cap shared with the service (kDefaultMaxJobs in service.hpp) so
// the advertised schema and validation do not vary with runner hardware.
inline constexpr std::int64_t kMaxJobs = 64;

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
            throw ToolExecutionError(
                "'effects' must contain at most " + std::to_string(kMaxEffectsPerCard) +
                    " entries",
                "too-many-effects",
                nlohmann::json{{"maximum", kMaxEffectsPerCard}});
        }
        for (const auto& effectJson : *effectsIt) {
            effects.push_back(parseEffectArg(effectJson, "effects"));
        }
    }

    std::string timing = "sorcery";
    auto timingIt = args.find("timing");
    if (timingIt != args.end()) {
        if (!timingIt->is_string()) {
            throw ToolExecutionError("'timing' must be a string ('sorcery' or 'instant')");
        }
        timing = timingIt->get<std::string>();
        if (timing != "sorcery" && timing != "instant") {
            throw ToolExecutionError("'timing' must be 'sorcery' or 'instant'");
        }
    }

    std::string kind = "spell";
    auto kindIt = args.find("kind");
    if (kindIt != args.end()) {
        if (!kindIt->is_string()) {
            throw ToolExecutionError("'kind' must be a string ('spell' or 'entity')");
        }
        kind = kindIt->get<std::string>();
        if (kind != "spell" && kind != "entity") {
            throw ToolExecutionError("'kind' must be 'spell' or 'entity'");
        }
    }
    std::int32_t health = 0;
    auto healthIt = args.find("health");
    if (healthIt != args.end()) {
        if (!healthIt->is_number_integer() || healthIt->get<std::int64_t>() < 1 ||
            healthIt->get<std::int64_t>() > 1'000'000) {
            throw ToolExecutionError("'health' must be an integer in [1, 1000000]");
        }
        health = static_cast<std::int32_t>(healthIt->get<std::int64_t>());
    }
    nlohmann::json alternativeCost = nlohmann::json::object();
    auto alternativeIt = args.find("alternative_cost");
    if (alternativeIt != args.end()) {
        if (!alternativeIt->is_object()) {
            throw ToolExecutionError("'alternative_cost' must be an object ({type, amount})");
        }
        alternativeCost = *alternativeIt;
    }

    core::CardDefinition card(id, name, static_cast<std::int32_t>(cost), effects,
                              core::CardVisual{}, timing, kind, health,
                              std::move(alternativeCost));
    auto parsedEffects = duel::parseCardEffects(card);
    if (!parsedEffects.has_value()) {
        throw ToolExecutionError("invalid card effects: " + parsedEffects.error().message,
                                 parsedEffects.error().code, parsedEffects.error().toJSON());
    }
    auto client = makeClient(args);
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
    auto parsedEffect = duel::parseEffect(effect);
    if (!parsedEffect.has_value()) {
        throw ToolExecutionError("invalid effect: " + parsedEffect.error().message,
                                 parsedEffect.error().code, parsedEffect.error().toJSON());
    }
    auto client = makeClient(args);
    auto existing = client.getCard(cardId);
    if (!existing.has_value()) throw ToolExecutionError(errorText(existing.error()));
    core::CardDefinition candidate = existing->card;
    candidate.effects.push_back(effect);
    auto parsedCard = duel::parseCardEffects(candidate);
    if (!parsedCard.has_value()) {
        throw ToolExecutionError("invalid card effects: " + parsedCard.error().message,
                                 parsedCard.error().code, parsedCard.error().toJSON());
    }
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
            throw ToolExecutionError("'jobs' must be an integer >= 0");
        }
        if (static_cast<std::uint64_t>(jobsIt->get<std::int64_t>()) > kMaxJobs) {
            throw ToolExecutionError("'jobs' must be <= " + std::to_string(kMaxJobs) +
                                     " (0 = hardware concurrency)");
        }
        jobs = static_cast<std::uint32_t>(jobsIt->get<std::int64_t>());
    }

    std::optional<std::uint64_t> seedHashOverride;
    auto seedIt = args.find("seedHashOverride");
    if (seedIt != args.end()) {
        if (seedIt->is_string()) {
            const auto parsed = core::hashFromHex(seedIt->get<std::string>());
            if (!parsed.has_value()) {
                throw ToolExecutionError(
                    "'seedHashOverride' must be a 16-digit hex string or integer >= 0");
            }
            seedHashOverride = *parsed;
        } else if (seedIt->is_number_integer() && seedIt->get<std::int64_t>() >= 0) {
            seedHashOverride = static_cast<std::uint64_t>(seedIt->get<std::int64_t>());
        } else if (seedIt->is_number_unsigned()) {
            seedHashOverride = seedIt->get<std::uint64_t>();
        } else {
            throw ToolExecutionError(
                "'seedHashOverride' must be a 16-digit hex string or integer >= 0");
        }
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

// --- shared asset/template argument helpers ---------------------------------

std::optional<std::string> optionalString(const nlohmann::json& args, const std::string& field) {
    auto it = args.find(field);
    if (it == args.end()) return std::nullopt;
    if (!it->is_string()) {
        throw ToolExecutionError("'" + field + "' must be a string");
    }
    return it->get<std::string>();
}

bool optionalBool(const nlohmann::json& args, const std::string& field, bool fallback) {
    auto it = args.find(field);
    if (it == args.end()) return fallback;
    if (!it->is_boolean()) {
        throw ToolExecutionError("'" + field + "' must be a boolean");
    }
    return it->get<bool>();
}

std::optional<std::vector<std::string>>
optionalStringArray(const nlohmann::json& args, const std::string& field, std::size_t maximum) {
    auto it = args.find(field);
    if (it == args.end()) return std::nullopt;
    if (!it->is_array()) {
        throw ToolExecutionError("'" + field + "' must be an array of strings");
    }
    if (it->size() > maximum) {
        throw ToolExecutionError("'" + field + "' must contain at most " + std::to_string(maximum) +
                                 " entries");
    }
    std::vector<std::string> values;
    values.reserve(it->size());
    for (const auto& value : *it) {
        if (!value.is_string()) {
            throw ToolExecutionError("'" + field + "' must be an array of strings");
        }
        values.push_back(value.get<std::string>());
    }
    return values;
}

std::pair<std::size_t, std::size_t> pageArguments(const nlohmann::json& args) {
    std::size_t offset = 0;
    std::size_t limit = 100;
    auto offsetIt = args.find("offset");
    if (offsetIt != args.end()) {
        if (!offsetIt->is_number_integer() || offsetIt->get<std::int64_t>() < 0) {
            throw ToolExecutionError("'offset' must be an integer >= 0");
        }
        offset = static_cast<std::size_t>(offsetIt->get<std::int64_t>());
    }
    auto limitIt = args.find("limit");
    if (limitIt != args.end()) {
        if (!limitIt->is_number_integer() || limitIt->get<std::int64_t>() < 1 ||
            limitIt->get<std::int64_t>() > 1000) {
            throw ToolExecutionError("'limit' must be an integer in [1, 1000]");
        }
        limit = static_cast<std::size_t>(limitIt->get<std::int64_t>());
    }
    return {offset, limit};
}

api::CardTemplate parseTemplateArg(const nlohmann::json& args) {
    auto it = args.find("template");
    if (it == args.end() || !it->is_object()) {
        throw ToolExecutionError("'template' is required (card template object)");
    }
    auto parsed = api::CardTemplate::fromJSON(*it);
    if (!parsed.has_value()) {
        throw ToolExecutionError("'template': " + parsed.error().message);
    }
    return *parsed;
}

// --- list_assets -------------------------------------------------------------

nlohmann::json handleListAssets(const nlohmann::json& args) {
    requireProjectPath(args);
    const auto [offset, limit] = pageArguments(args);

    std::optional<api::AssetKind> kind;
    if (auto kindText = optionalString(args, "kind"); kindText.has_value()) {
        kind = api::assetKindFromString(*kindText);
        if (!kind.has_value()) {
            throw ToolExecutionError("'kind' must be 'image' or 'font'");
        }
    }
    const auto tag = optionalString(args, "tag");

    auto client = makeClient(args);
    auto assets = client.listAssets();
    if (!assets.has_value()) throw ToolExecutionError(errorText(assets.error()));

    std::vector<const api::AssetView*> filtered;
    for (const auto& view : *assets) {
        if (kind.has_value() && view.asset.kind != *kind) continue;
        if (tag.has_value() && std::find(view.asset.tags.begin(), view.asset.tags.end(), *tag) ==
                                   view.asset.tags.end()) {
            continue;
        }
        filtered.push_back(&view);
    }

    nlohmann::json page = nlohmann::json::array();
    for (std::size_t i = offset; i < filtered.size() && page.size() < limit; ++i) {
        page.push_back(filtered[i]->toJSON());
    }
    return nlohmann::json{
        {"valid", true},    {"tool", "list_assets"}, {"total", filtered.size()},
        {"offset", offset}, {"limit", limit},        {"assets", std::move(page)},
    };
}

// --- get_asset ---------------------------------------------------------------

nlohmann::json handleGetAsset(const nlohmann::json& args) {
    requireProjectPath(args);
    requireString(args, "id");
    const auto& id = args.at("id").get<std::string>();

    auto client = makeClient(args);
    auto asset = client.getAsset(id);
    if (!asset.has_value()) throw ToolExecutionError(errorText(asset.error()));
    auto references = client.assetReferences(id);
    if (!references.has_value()) throw ToolExecutionError(errorText(references.error()));

    nlohmann::json referenceJson = nlohmann::json::array();
    for (const auto& reference : *references)
        referenceJson.push_back(reference.toJSON());
    return nlohmann::json{
        {"valid", true},
        {"tool", "get_asset"},
        {"asset", asset->toJSON()},
        {"references", std::move(referenceJson)},
    };
}

// --- import_asset ------------------------------------------------------------

nlohmann::json handleImportAsset(const nlohmann::json& args) {
    requireProjectPath(args);
    requireString(args, "sourcePath");
    const auto& sourcePath = args.at("sourcePath").get<std::string>();

    api::AssetImportOptions options;
    options.id = optionalString(args, "id");
    if (auto tags = optionalStringArray(args, "tags", 32); tags.has_value()) {
        options.tags = std::move(*tags);
    }
    if (auto license = optionalString(args, "license"); license.has_value()) {
        options.license = std::move(*license);
    }
    if (auto source = optionalString(args, "source"); source.has_value()) {
        options.source = std::move(*source);
    }

    auto client = makeClient(args);
    auto asset = client.importAsset(sourcePath, options);
    if (!asset.has_value()) throw ToolExecutionError(errorText(asset.error()));
    return nlohmann::json{
        {"valid", true},
        {"tool", "import_asset"},
        {"asset", asset->toJSON()},
    };
}

// --- update_asset ------------------------------------------------------------

nlohmann::json handleUpdateAsset(const nlohmann::json& args) {
    requireProjectPath(args);
    requireString(args, "id");
    const auto& id = args.at("id").get<std::string>();

    api::AssetMetadataPatch patch;
    patch.tags = optionalStringArray(args, "tags", 32);
    patch.license = optionalString(args, "license");
    patch.source = optionalString(args, "source");
    if (!patch.tags.has_value() && !patch.license.has_value() && !patch.source.has_value()) {
        throw ToolExecutionError("at least one of 'tags', 'license', or 'source' is required");
    }

    auto client = makeClient(args);
    auto asset = client.updateAsset(id, patch, optionalString(args, "etag"));
    if (!asset.has_value()) throw ToolExecutionError(errorText(asset.error()));
    return nlohmann::json{
        {"valid", true},
        {"tool", "update_asset"},
        {"asset", asset->toJSON()},
    };
}

// --- delete_asset ------------------------------------------------------------

nlohmann::json handleDeleteAsset(const nlohmann::json& args) {
    requireProjectPath(args);
    requireString(args, "id");
    const auto& id = args.at("id").get<std::string>();
    const bool force = optionalBool(args, "force", false);

    auto client = makeClient(args);
    auto removed = client.deleteAsset(id, force, optionalString(args, "etag"));
    if (!removed.has_value()) throw ToolExecutionError(errorText(removed.error()));
    return nlohmann::json{
        {"valid", true},
        {"tool", "delete_asset"},
        {"deleted", id},
        {"forced", force},
    };
}

// --- list_templates ----------------------------------------------------------

nlohmann::json handleListTemplates(const nlohmann::json& args) {
    requireProjectPath(args);
    const auto [offset, limit] = pageArguments(args);

    auto client = makeClient(args);
    auto templates = client.listTemplates();
    if (!templates.has_value()) throw ToolExecutionError(errorText(templates.error()));

    nlohmann::json page = nlohmann::json::array();
    for (std::size_t i = offset; i < templates->size() && page.size() < limit; ++i) {
        page.push_back((*templates)[i].toJSON());
    }
    return nlohmann::json{
        {"valid", true},    {"tool", "list_templates"}, {"total", templates->size()},
        {"offset", offset}, {"limit", limit},           {"templates", std::move(page)},
    };
}

// --- get_template ------------------------------------------------------------

nlohmann::json handleGetTemplate(const nlohmann::json& args) {
    requireProjectPath(args);
    requireString(args, "id");
    const auto& id = args.at("id").get<std::string>();

    auto client = makeClient(args);
    auto cardTemplate = client.getTemplate(id);
    if (!cardTemplate.has_value()) throw ToolExecutionError(errorText(cardTemplate.error()));
    auto references = client.templateReferences(id);
    if (!references.has_value()) throw ToolExecutionError(errorText(references.error()));

    nlohmann::json referenceJson = nlohmann::json::array();
    for (const auto& reference : *references)
        referenceJson.push_back(reference.toJSON());
    return nlohmann::json{
        {"valid", true},
        {"tool", "get_template"},
        {"template", cardTemplate->toJSON()},
        {"references", std::move(referenceJson)},
    };
}

// --- create_template ---------------------------------------------------------

nlohmann::json handleCreateTemplate(const nlohmann::json& args) {
    requireProjectPath(args);
    const auto cardTemplate = parseTemplateArg(args);

    auto client = makeClient(args);
    auto created = client.createTemplate(cardTemplate);
    if (!created.has_value()) throw ToolExecutionError(errorText(created.error()));
    return nlohmann::json{
        {"valid", true},
        {"tool", "create_template"},
        {"template", created->toJSON()},
    };
}

// --- update_template ---------------------------------------------------------

nlohmann::json handleUpdateTemplate(const nlohmann::json& args) {
    requireProjectPath(args);
    const auto cardTemplate = parseTemplateArg(args);

    auto client = makeClient(args);
    auto updated = client.updateTemplate(cardTemplate, optionalString(args, "etag"));
    if (!updated.has_value()) throw ToolExecutionError(errorText(updated.error()));
    return nlohmann::json{
        {"valid", true},
        {"tool", "update_template"},
        {"template", updated->toJSON()},
    };
}

// --- delete_template ---------------------------------------------------------

nlohmann::json handleDeleteTemplate(const nlohmann::json& args) {
    requireProjectPath(args);
    requireString(args, "id");
    const auto& id = args.at("id").get<std::string>();
    const bool force = optionalBool(args, "force", false);

    auto client = makeClient(args);
    auto removed = client.deleteTemplate(id, force, optionalString(args, "etag"));
    if (!removed.has_value()) throw ToolExecutionError(errorText(removed.error()));
    return nlohmann::json{
        {"valid", true},
        {"tool", "delete_template"},
        {"deleted", id},
        {"forced", force},
    };
}

// --- diagnose_replay (Q-14) --------------------------------------------------

std::filesystem::path resolveLogArgument(const nlohmann::json& args, const std::string& field,
                                         bool required) {
    auto value = optionalString(args, field);
    if (!value.has_value() || value->empty()) {
        if (required) throw ToolExecutionError("'" + field + "' is required (non-empty string)");
        return {};
    }
    std::filesystem::path path(*value);
    if (path.is_relative()) {
        path = std::filesystem::path(args.at("projectPath").get<std::string>()) / path;
    }
    return path;
}

nlohmann::json handleDiagnoseReplay(const nlohmann::json& args) {
    requireProjectPath(args);
    requireString(args, "logPath");

    const auto logPath = resolveLogArgument(args, "logPath", true);
    const auto otherLogPath = resolveLogArgument(args, "otherLogPath", false);
    const std::string matchId = optionalString(args, "matchId").value_or("");
    const std::string otherMatchId = optionalString(args, "otherMatchId").value_or("");

    auto client = makeClient(args);
    auto diagnosis = client.diagnoseReplay(
        logPath, matchId,
        otherLogPath.empty() ? std::nullopt
                             : std::optional<std::filesystem::path>(otherLogPath),
        otherMatchId);
    if (!diagnosis.has_value()) throw ToolExecutionError(errorText(diagnosis.error()));

    nlohmann::json response = diagnosis->toJSON();
    response["valid"] = diagnosis->ok;
    response["tool"] = "diagnose_replay";
    response["log"] = logPath.string();
    if (!otherLogPath.empty()) response["other_log"] = otherLogPath.string();
    return response;
}

// --- skills (P5.5) ----------------------------------------------------------

std::vector<skills::SkillRoot>
skillRootsFor(const nlohmann::json& args, const std::filesystem::path& explicitRoot) {
    std::vector<skills::SkillRoot> roots;
    std::set<std::string> seen;
    const auto add = [&](const std::filesystem::path& path, const std::string& label) {
        if (path.empty()) return;
        std::error_code ec;
        const auto canonical = std::filesystem::weakly_canonical(path, ec);
        const std::string key = ec ? path.string() : canonical.string();
        if (!seen.insert(key).second) return;
        roots.push_back(skills::SkillRoot{ec ? path : canonical, label});
    };

    if (!explicitRoot.empty()) {
        add(explicitRoot, "explicit");
        return roots;
    }
    const auto projectPath = args.value("projectPath", std::string{});
    for (const auto& root : skills::defaultRoots(projectPath)) {
        add(root.path, root.label);
    }
    return roots;
}

skills::Catalog loadSkills(const nlohmann::json& args,
                           const std::filesystem::path& explicitRoot) {
    auto catalog = skills::Catalog::load(skillRootsFor(args, explicitRoot));
    if (!catalog.has_value()) {
        throw ToolExecutionError(catalog.error().message, catalog.error().code,
                                 catalog.error().toJSON());
    }
    return std::move(*catalog);
}

nlohmann::json handleListSkills(const nlohmann::json& args,
                                const std::filesystem::path& skillsRoot) {
    requireProjectPath(args);
    auto catalog = loadSkills(args, skillsRoot);
    auto response = catalog.toJSON(false);
    response["valid"] = true;
    response["tool"] = "list_skills";
    return response;
}

nlohmann::json handleGetSkill(const nlohmann::json& args,
                              const std::filesystem::path& skillsRoot) {
    requireProjectPath(args);
    requireString(args, "name");
    const std::string name = args.at("name").get<std::string>();
    auto catalog = loadSkills(args, skillsRoot);
    const skills::Skill* skill = catalog.find(name);
    if (skill == nullptr) {
        throw ToolExecutionError("skill not found: " + name, "skill-not-found");
    }
    return nlohmann::json{{"valid", true},
                          {"tool", "get_skill"},
                          {"skill", skill->toJSON(true)}};
}

}  // namespace

void registerDefaultTools(McpServer& server, const std::filesystem::path& skillsRoot) {
    server.addTool(
        {
            .name = "create_card",
            .title = "Create a Card",
            .description = "Create a new card definition in the project's cards/ directory. "
                           "Validates the project and refuses to overwrite an existing card. "
                           "Limits: cost <= 1,000,000; at most 64 effects per card; timing is "
                           "'sorcery' (default) or 'instant'; kind is 'spell' (default) or "
                           "'entity' (requires health in [1, 1000000]); optional alternative_cost "
                           "object {type: 'life'|'discard', amount}; effects follow the "
                           "duel_effect schema (damage/heal/draw/destroy/exile/discard, "
                           "trigger, continuous, condition, keyword).",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"id", {{"type", "string"}}},
                         {"name", {{"type", "string"}}},
                         {"cost", {{"type", "integer"}, {"minimum", 0}, {"maximum", kMaxCardCost}}},
                         {"timing",
                          {{"type", "string"},
                           {"enum", nlohmann::json::array({"sorcery", "instant"})},
                           {"default", "sorcery"}}},
                         {"kind",
                          {{"type", "string"},
                           {"enum", nlohmann::json::array({"spell", "entity"})},
                           {"default", "spell"}}},
                         {"health",
                          {{"type", "integer"}, {"minimum", 1}, {"maximum", 1'000'000}}},
                         {"alternative_cost",
                          {{"type", "object"},
                           {"properties",
                            {{"type",
                              {{"type", "string"},
                               {"enum", nlohmann::json::array({"life", "discard"})}}},
                             {"amount",
                              {{"type", "integer"}, {"minimum", 1}, {"maximum", 1'000'000}}}}},
                           {"required", {"type", "amount"}}}},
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
                           "Limits: matches <= 1,000,000; jobs <= 64.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"matches",
                          {{"type", "integer"}, {"minimum", 1}, {"maximum", kMaxMatches}}},
                         {"jobs", {{"type", "integer"}, {"minimum", 0}, {"maximum", kMaxJobs}}},
                         {"seedHashOverride",
                          {{"oneOf",
                            nlohmann::json::array(
                                {{{"type", "integer"}, {"minimum", 0}},
                                 {{"type", "string"},
                                  {"pattern", "^0x[0-9a-fA-F]{16}$"}}})}}},
                     }},
                    {"required", {"projectPath", "matches"}},
                },
            .permission = ToolPermission::Read,
            .access = ToolAccess::Simulate,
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
            .access = ToolAccess::Simulate,
        },
        handleCheckProject);

    server.addTool(
        {
            .name = "get_project_schema",
            .title = "Get Project Schema",
            .description = "Return the JSON Schema (2020-12) for project files: project.json, "
                           "cards/*.json, match_config.json, decks/*.json, asset metadata "
                           "sidecars, card visual templates, duel.json, the CardForge effect "
                           "shape, campaign.json, or the typed API manifest. Read-only.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"kind",
                          {
                              {"type", "string"},
                              {"enum", nlohmann::json::array(
                                           {"all", "api", "project", "card", "match_config", "deck",
                                            "effect", "asset", "template", "duel", "duel_effect",
                                            "campaign"})},
                          }},
                     }},
                    {"required", nlohmann::json::array()},
                },
            .permission = ToolPermission::Read,
        },
        handleGetProjectSchema);

    server.addTool(
        {
            .name = "list_assets",
            .title = "List Asset Metadata",
            .description = "List imported image/font assets with ids, content hashes, sizes, "
                           "tags, license, source, and file paths. Sorted by id; supports kind/tag "
                           "filters and bounded pagination (limit <= 1000). Read-only.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"kind", {{"type", "string"}, {"enum", {"image", "font"}}}},
                         {"tag", {{"type", "string"}}},
                         {"offset", {{"type", "integer"}, {"minimum", 0}}},
                         {"limit",
                          {{"type", "integer"},
                           {"minimum", 1},
                           {"maximum", 1000},
                           {"default", 100}}},
                     }},
                    {"required", {"projectPath"}},
                },
            .permission = ToolPermission::Read,
        },
        handleListAssets);

    server.addTool(
        {
            .name = "get_asset",
            .title = "Get an Asset",
            .description = "Return one imported asset's metadata, path, and the cards/templates "
                           "that reference it by id. Read-only.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"id", {{"type", "string"}}},
                     }},
                    {"required", {"projectPath", "id"}},
                },
            .permission = ToolPermission::Read,
        },
        handleGetAsset);

    server.addTool(
        {
            .name = "import_asset",
            .title = "Import an Asset",
            .description = "Copy an image or font into assets/, probe it, and write the "
                           "deterministic .meta.json sidecar. 64 MiB cap; image dimensions are "
                           "validated. Re-importing byte-identical content under the same id is "
                           "idempotent. Requires write permission.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"sourcePath", {{"type", "string"}}},
                         {"id", {{"type", "string"}}},
                         {"tags",
                          {{"type", "array"}, {"items", {{"type", "string"}}}, {"maxItems", 32}}},
                         {"license", {{"type", "string"}}},
                         {"source", {{"type", "string"}}},
                     }},
                    {"required", {"projectPath", "sourcePath"}},
                },
            .permission = ToolPermission::Write,
        },
        handleImportAsset);

    server.addTool(
        {
            .name = "update_asset",
            .title = "Update Asset Metadata",
            .description = "Update an asset's tags, license, or provenance note. Binary identity "
                           "and content hashes are immutable; use a reimport in the editor/CLI to "
                           "replace content. Optional etag gives optimistic concurrency. Requires "
                           "write permission.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"id", {{"type", "string"}}},
                         {"tags",
                          {{"type", "array"}, {"items", {{"type", "string"}}}, {"maxItems", 32}}},
                         {"license", {{"type", "string"}}},
                         {"source", {{"type", "string"}}},
                         {"etag", {{"type", "string"}}},
                     }},
                    {"required", {"projectPath", "id"}},
                },
            .permission = ToolPermission::Write,
        },
        handleUpdateAsset);

    server.addTool(
        {
            .name = "delete_asset",
            .title = "Delete an Asset",
            .description =
                "Delete an imported asset and its sidecar. Refuses while cards or "
                "templates reference it unless force=true. Optional etag gives optimistic "
                "concurrency. Requires write permission.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"id", {{"type", "string"}}},
                         {"force", {{"type", "boolean"}, {"default", false}}},
                         {"etag", {{"type", "string"}}},
                     }},
                    {"required", {"projectPath", "id"}},
                },
            .permission = ToolPermission::Write,
        },
        handleDeleteAsset);

    server.addTool(
        {
            .name = "list_templates",
            .title = "List Card Templates",
            .description =
                "List card visual templates with ids, names, canvas/layer data, file "
                "paths, and etags. Sorted by id; supports bounded pagination. Read-only.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"offset", {{"type", "integer"}, {"minimum", 0}}},
                         {"limit",
                          {{"type", "integer"},
                           {"minimum", 1},
                           {"maximum", 1000},
                           {"default", 100}}},
                     }},
                    {"required", {"projectPath"}},
                },
            .permission = ToolPermission::Read,
        },
        handleListTemplates);

    server.addTool(
        {
            .name = "get_template",
            .title = "Get a Card Template",
            .description = "Return one card visual template, its file/etag, and the cards that "
                           "reference it. Read-only.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"id", {{"type", "string"}}},
                     }},
                    {"required", {"projectPath", "id"}},
                },
            .permission = ToolPermission::Read,
        },
        handleGetTemplate);

    server.addTool(
        {
            .name = "create_template",
            .title = "Create a Card Template",
            .description =
                "Create templates/<id>.json from a card template object. Validates "
                "layer kinds, canvas/rect bounds, unique layer ids/kinds, and asset/font "
                "references. Requires write permission.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"template", {{"type", "object"}}},
                     }},
                    {"required", {"projectPath", "template"}},
                },
            .permission = ToolPermission::Write,
        },
        handleCreateTemplate);

    server.addTool(
        {
            .name = "update_template",
            .title = "Update a Card Template",
            .description = "Replace an existing card template document after shape and reference "
                           "validation. Optional etag gives optimistic concurrency. Requires write "
                           "permission.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"template", {{"type", "object"}}},
                         {"etag", {{"type", "string"}}},
                     }},
                    {"required", {"projectPath", "template"}},
                },
            .permission = ToolPermission::Write,
        },
        handleUpdateTemplate);

    server.addTool(
        {
            .name = "delete_template",
            .title = "Delete a Card Template",
            .description = "Delete a card template. Refuses while cards reference it unless "
                           "force=true. Optional etag gives optimistic concurrency. Requires write "
                           "permission.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"id", {{"type", "string"}}},
                         {"force", {{"type", "boolean"}, {"default", false}}},
                         {"etag", {{"type", "string"}}},
                     }},
                    {"required", {"projectPath", "id"}},
                },
            .permission = ToolPermission::Write,
        },
        handleDeleteTemplate);

    server.addTool(
        {
            .name = "diagnose_replay",
            .title = "Diagnose a Replay",
            .description =
                "Verify a replay log's per-tick state checksums, or compare two matches "
                "tick by tick when otherLogPath is given. Returns the first divergent tick, "
                "both states/actions, and the stored/computed checksums. Read-only and "
                "fully deterministic.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"logPath", {{"type", "string"}}},
                         {"otherLogPath", {{"type", "string"}}},
                         {"matchId", {{"type", "string"}}},
                         {"otherMatchId", {{"type", "string"}}},
                     }},
                    {"required", {"projectPath", "logPath"}},
                },
            .permission = ToolPermission::Read,
        },
        handleDiagnoseReplay);

    server.addTool(
        {
            .name = "list_skills",
            .title = "List Agent Skills",
            .description =
                "List the Agent Skills available to this project, including the shipped CardForge "
                "skills and project-local overrides. Returns name, description, source, allowed "
                "tool hints, and reference URIs without loading skill bodies. Read-only.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties", {{"projectPath", {{"type", "string"}}}}},
                    {"required", {"projectPath"}},
                },
            .permission = ToolPermission::Read,
            .access = ToolAccess::Read,
        },
        [skillsRoot](const nlohmann::json& args) {
            return handleListSkills(args, skillsRoot);
        });

    server.addTool(
        {
            .name = "get_skill",
            .title = "Get an Agent Skill",
            .description =
                "Load one Agent Skill by name: frontmatter, instructions, allowed-tool hints, and "
                "reference links. Skills are read-only teaching content and never grant authority; "
                "token scopes and approvals still apply. Read-only.",
            .inputSchema =
                {
                    {"type", "object"},
                    {"properties",
                     {
                         {"projectPath", {{"type", "string"}}},
                         {"name", {{"type", "string"}}},
                     }},
                    {"required", {"projectPath", "name"}},
                },
            .permission = ToolPermission::Read,
            .access = ToolAccess::Read,
        },
        [skillsRoot](const nlohmann::json& args) { return handleGetSkill(args, skillsRoot); });
}

}  // namespace voyabon::mcp

// voyabon-service - MCP tool bridge over the local service.
#include "mcp_http.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <fstream>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <system_error>
#include <thread>
#include <vector>

#include "internal.hpp"
#include "mcp_http_internal.hpp"
#include "voyabon/api.hpp"
#include "voyabon/code.hpp"
#include "voyabon/effects.hpp"
#include "voyabon/mcp.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/skills.hpp"
#include "voyabon/util.hpp"

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;
using nlohmann::json;

std::string argString(const json& args, const std::string& field) {
    auto it = args.find(field);
    if (it == args.end() || !it->is_string() || it->get<std::string>().empty()) {
        throw mcp::ToolExecutionError("'" + field + "' is required (non-empty string)",
                                      "invalid-params", json{{"field", field}});
    }
    return it->get<std::string>();
}

std::optional<std::string> argOptionalString(const json& args, const std::string& field) {
    auto it = args.find(field);
    if (it == args.end()) return std::nullopt;
    if (!it->is_string()) {
        throw mcp::ToolExecutionError("'" + field + "' must be a string", "invalid-params",
                                      json{{"field", field}});
    }
    return it->get<std::string>();
}

bool argBool(const json& args, const std::string& field, bool fallback) {
    auto it = args.find(field);
    if (it == args.end()) return fallback;
    if (!it->is_boolean()) {
        throw mcp::ToolExecutionError("'" + field + "' must be a boolean", "invalid-params",
                                      json{{"field", field}});
    }
    return it->get<bool>();
}

std::int64_t argInteger(const json& args, const std::string& field, std::int64_t fallback) {
    auto it = args.find(field);
    if (it == args.end()) return fallback;
    if (!it->is_number_integer()) {
        throw mcp::ToolExecutionError("'" + field + "' must be an integer", "invalid-params",
                                      json{{"field", field}});
    }
    return it->get<std::int64_t>();
}

std::vector<std::string> argStringArray(const json& args, const std::string& field,
                                        std::size_t maximum) {
    auto it = args.find(field);
    if (it == args.end()) return {};
    if (!it->is_array() || it->size() > maximum) {
        throw mcp::ToolExecutionError("'" + field + "' must be an array of at most " +
                                          std::to_string(maximum) + " strings",
                                      "invalid-params", json{{"field", field}});
    }
    std::vector<std::string> values;
    for (const auto& value : *it) {
        if (!value.is_string()) {
            throw mcp::ToolExecutionError("'" + field + "' must be an array of strings",
                                          "invalid-params", json{{"field", field}});
        }
        values.push_back(value.get<std::string>());
    }
    return values;
}

std::pair<std::size_t, std::size_t> pageArguments(const json& args) {
    const std::int64_t offset = argInteger(args, "offset", 0);
    if (offset < 0) {
        throw mcp::ToolExecutionError("'offset' must be >= 0", "invalid-params",
                                      json{{"field", "offset"}});
    }
    const std::int64_t limit = argInteger(args, "limit", 100);
    if (limit < 1 || limit > 1000) {
        throw mcp::ToolExecutionError("'limit' must be in [1, 1000]", "invalid-params",
                                      json{{"field", "limit"}});
    }
    return {static_cast<std::size_t>(offset), static_cast<std::size_t>(limit)};
}

fs::path canonicalExisting(const fs::path& path) {
    std::error_code error;
    auto canonical = fs::weakly_canonical(path, error);
    return error ? path : canonical;
}

void validateProjectPath(const json& args, const fs::path& project) {
    const auto requestedText = argOptionalString(args, "projectPath");
    if (!requestedText.has_value() || requestedText->empty()) return;  // bound project
    const fs::path requested(*requestedText);
    if (!fs::is_directory(requested)) {
        throw mcp::ToolExecutionError("project path does not exist: " + requested.string(),
                                      "invalid-project");
    }
    if (canonicalExisting(requested) != canonicalExisting(project)) {
        throw mcp::ToolExecutionError(
            "projectPath does not match the service project: " + requested.string(),
            "project-mismatch", json{{"service_project", canonicalExisting(project).string()}});
    }
}

json callServiceAllowApproval(service::Client& client, const std::string& method,
                              const json& params, const std::string& tool) {
    auto result = client.call(method, params);
    if (!result.has_value()) {
        if (result.error().code == kRpcApprovalRequired) {
            json pending = result.error().data;
            pending["valid"] = false;
            pending["tool"] = tool;
            pending["status"] = "approval_required";
            return pending;
        }
        throw mcp::ToolExecutionError(result.error().message, result.error().serviceCode,
                                      result.error().data);
    }
    return *result;
}

json shapeCardCreated(const json& result, const std::string& tool) {
    json response{{"valid", true}, {"tool", tool}};
    if (result.contains("card")) response["card"] = result.at("card");
    if (result.contains("file")) response["cardFile"] = result.at("file");
    return response;
}

json shapeAsset(const json& result, const std::string& tool) {
    return json{{"valid", true}, {"tool", tool}, {"asset", result}};
}

json shapeTemplate(const json& result, const std::string& tool) {
    return json{{"valid", true}, {"tool", tool}, {"template", result}};
}

skills::Catalog loadSkillsFor(const fs::path& project, const fs::path& docsRoot) {
    auto catalog = skills::Catalog::load(skills::defaultRoots(project, docsRoot));
    if (!catalog.has_value()) {
        throw mcp::ToolExecutionError(catalog.error().message, catalog.error().code,
                                      catalog.error().toJSON());
    }
    return std::move(*catalog);
}

}  // namespace

json callService(service::Client& client, const std::string& method, const json& params) {
    auto result = client.call(method, params);
    if (!result.has_value()) {
        throw mcp::ToolExecutionError(result.error().message, result.error().serviceCode,
                                      result.error().data);
    }
    return *result;
}

std::vector<mcp::ToolMetadata> codeModeToolCatalog() {
    std::vector<mcp::ToolMetadata> tools;
    tools.push_back(mcp::ToolMetadata{
        "search", "Search the Voyabon API and docs",
        "Search the typed API manifest, JSON Schema definitions, and Markdown documentation. "
        "Use this before execute to discover method names, parameter types, and access scopes.",
        json{{"type", "object"},
             {"properties",
              {{"query", json{{"type", "string"}}},
               {"kinds", json{{"type", "array"},
                              {"items", json{{"type", "string"},
                                             {"enum", {"methods", "schemas", "docs"}}}}}},
               {"limit", json{{"type", "integer"}, {"minimum", 1}, {"maximum", 50}}}}}},
        mcp::ToolPermission::Read, mcp::ToolAccess::Read});
    tools.push_back(mcp::ToolMetadata{
        "execute", "Execute a scoped code-mode script",
        "Execute a short JavaScript program against the generated write-aware SDK. There is no "
        "ambient filesystem, network, process, or module loader. Every host call is scoped and "
        "audited; writes from queue-mode tokens return approval_required and are not applied.",
        json{{"type", "object"},
             {"properties",
              {{"script", json{{"type", "string"}, {"maxLength", code::kMaxScriptBytes}}},
               {"maxCalls",
                json{{"type", "integer"}, {"minimum", 1}, {"maximum", code::kHardMaxCalls}}},
               {"timeoutMs", json{{"type", "integer"},
                                  {"minimum", code::kMinTimeoutMs},
                                  {"maximum", code::kHardMaxTimeoutMs}}},
               {"maxOutputBytes", json{{"type", "integer"},
                                       {"minimum", code::kMinMaxOutputBytes},
                                       {"maximum", code::kHardMaxOutputBytes}}}}},
             {"required", {"script"}}},
        mcp::ToolPermission::Read, mcp::ToolAccess::Read});
    return tools;
}

json callTool(service::Client& client, const fs::path& project, const fs::path& docsRoot,
              const std::vector<Scope>& scopes, const std::string& name, const json& args) {
    validateProjectPath(args, project);

    if (name == "create_card") {
        const std::string id = argString(args, "id");
        const std::string cardName = argString(args, "name");
        const std::int64_t cost = argInteger(args, "cost", -1);
        if (cost < 0) {
            throw mcp::ToolExecutionError("'cost' is required (integer >= 0)", "invalid-params",
                                          json{{"field", "cost"}});
        }
        json card{{"id", id}, {"name", cardName}, {"cost", cost}};
        if (auto timingIt = args.find("timing"); timingIt != args.end()) {
            if (!timingIt->is_string()) {
                throw mcp::ToolExecutionError("'timing' must be a string ('sorcery' or 'instant')",
                                              "invalid-params", json{{"field", "timing"}});
            }
            const std::string timing = timingIt->get<std::string>();
            if (timing != "sorcery" && timing != "instant") {
                throw mcp::ToolExecutionError("'timing' must be 'sorcery' or 'instant'",
                                              "invalid-params",
                                              json{{"field", "timing"}, {"value", timing}});
            }
            card["timing"] = timing;
        }
        if (auto kindIt = args.find("kind"); kindIt != args.end()) {
            if (!kindIt->is_string()) {
                throw mcp::ToolExecutionError("'kind' must be a string ('spell' or 'entity')",
                                              "invalid-params", json{{"field", "kind"}});
            }
            const std::string kind = kindIt->get<std::string>();
            if (kind != "spell" && kind != "entity") {
                throw mcp::ToolExecutionError("'kind' must be 'spell' or 'entity'",
                                              "invalid-params",
                                              json{{"field", "kind"}, {"value", kind}});
            }
            card["kind"] = kind;
        }
        if (auto healthIt = args.find("health"); healthIt != args.end()) {
            if (!healthIt->is_number_integer() || healthIt->get<std::int64_t>() < 1 ||
                healthIt->get<std::int64_t>() > 1'000'000) {
                throw mcp::ToolExecutionError("'health' must be an integer in [1, 1000000]",
                                              "invalid-params", json{{"field", "health"}});
            }
            card["health"] = healthIt->get<std::int64_t>();
        }
        if (auto alternativeIt = args.find("alternative_cost"); alternativeIt != args.end()) {
            if (!alternativeIt->is_object()) {
                throw mcp::ToolExecutionError("'alternative_cost' must be an object",
                                              "invalid-params",
                                              json{{"field", "alternative_cost"}});
            }
            card["alternative_cost"] = *alternativeIt;
        }
        if (auto effectsIt = args.find("effects"); effectsIt != args.end()) {
            if (!effectsIt->is_array() ||
                effectsIt->size() > voyabon::duel::kMaxCardEffects) {
                throw mcp::ToolExecutionError(
                    "'effects' must be an array with at most " +
                        std::to_string(voyabon::duel::kMaxCardEffects) + " entries",
                    "invalid-params");
            }
            card["effects"] = *effectsIt;
        }
        // Parse/validate the same card shape as stdio MCP before forwarding,
        // including alternative_cost, condition, keyword, timing, and kind.
        auto definition = voyabon::core::CardDefinition::fromJSON(card);
        if (!definition.has_value()) {
            throw mcp::ToolExecutionError("invalid card: " + definition.error().message,
                                          definition.error().code, definition.error().toJSON());
        }
        auto parsedEffects = voyabon::duel::parseCardEffects(*definition);
        if (!parsedEffects.has_value()) {
            throw mcp::ToolExecutionError("invalid card effects: " + parsedEffects.error().message,
                                          parsedEffects.error().code,
                                          parsedEffects.error().toJSON());
        }
        auto result = callServiceAllowApproval(client, "card.create", json{{"card", card}}, name);
        if (result.value("status", "") == "approval_required") return result;
        return shapeCardCreated(result, name);
    }
    if (name == "add_effect") {
        const std::string cardId = argString(args, "cardId");
        auto effectIt = args.find("effect");
        if (effectIt == args.end() || !effectIt->is_object()) {
            throw mcp::ToolExecutionError("'effect' is required (object)", "invalid-params");
        }
        auto effect = voyabon::core::EffectRecord::fromJSON(*effectIt);
        if (!effect.has_value()) {
            throw mcp::ToolExecutionError("'effect': " + effect.error().message,
                                          effect.error().code, effect.error().toJSON());
        }
        auto parsedEffect = voyabon::duel::parseEffect(*effect);
        if (!parsedEffect.has_value()) {
            throw mcp::ToolExecutionError("invalid effect: " + parsedEffect.error().message,
                                          parsedEffect.error().code,
                                          parsedEffect.error().toJSON());
        }
        // Validate the whole candidate card before forwarding/queueing, the same
        // way stdio MCP does (entity target scope, keyword/condition rules, cap).
        // card.get needs the read scope; write-only tokens skip this adapter
        // pre-check and rely on the authoritative service preview/API validation.
        if (service::hasScope(scopes, Scope::Read)) {
            auto current = callService(client, "card.get", json{{"id", cardId}});
            auto definition = voyabon::core::CardDefinition::fromJSON(current.at("card"));
            if (!definition.has_value()) {
                throw mcp::ToolExecutionError("invalid card: " + definition.error().message,
                                              definition.error().code,
                                              definition.error().toJSON());
            }
            definition->effects.push_back(*effect);
            auto parsedCard = voyabon::duel::parseCardEffects(*definition);
            if (!parsedCard.has_value()) {
                throw mcp::ToolExecutionError(
                    "invalid card effects: " + parsedCard.error().message,
                    parsedCard.error().code, parsedCard.error().toJSON());
            }
        }
        json params{{"cardId", cardId}, {"effect", *effectIt}};
        auto result = callServiceAllowApproval(client, "card.addEffect", params, name);
        if (result.value("status", "") == "approval_required") return result;
        return json{{"valid", true},
                    {"tool", name},
                    {"cardId", cardId},
                    {"card", result.value("card", json::object())}};
    }
    if (name == "run_simulation") {
        const std::int64_t matches = argInteger(args, "matches", 0);
        if (matches < 1 || matches > 1'000'000) {
            throw mcp::ToolExecutionError("'matches' must be in [1, 1000000]", "invalid-params",
                                          json{{"field", "matches"}});
        }
        json params{{"matches", matches}};
        if (args.contains("jobs")) params["jobs"] = argInteger(args, "jobs", 0);
        if (args.contains("seedHashOverride")) {
            const auto& seed = args.at("seedHashOverride");
            if (!seed.is_string() && !(seed.is_number_integer() && seed.get<std::int64_t>() >= 0) &&
                !seed.is_number_unsigned()) {
                throw mcp::ToolExecutionError(
                    "'seedHashOverride' must be a 16-digit hex string or integer >= 0",
                    "invalid-params", json{{"field", "seedHashOverride"}});
            }
            params["seedHash"] = seed;
        }
        auto result = callService(client, "simulation.massSimulate", params);
        result["valid"] = result.value("ok", false);
        result["tool"] = name;
        return result;
    }
    if (name == "compile_project") {
        auto result = callServiceAllowApproval(client, "authoring.compile", json::object(), name);
        if (result.value("status", "") == "approval_required") return result;
        result["tool"] = name;
        return result;
    }
    if (name == "check_project") {
        const bool simulate = argBool(args, "simulate", true);
        auto result =
            callService(client, "check.run", json{{"compile", false}, {"simulate", simulate}});
        result["tool"] = name;
        return result;
    }
    if (name == "get_project_schema") {
        const std::string kind = argOptionalString(args, "kind").value_or("all");
        auto result = callService(client, "project.schema", json{{"kind", kind}});
        return json{{"valid", true}, {"tool", name}, {"kind", kind}, {"schema", result}};
    }
    if (name == "list_assets") {
        const auto [offset, limit] = pageArguments(args);
        std::optional<std::string> kind = argOptionalString(args, "kind");
        if (kind.has_value() && *kind != "image" && *kind != "font") {
            throw mcp::ToolExecutionError("'kind' must be 'image' or 'font'", "invalid-params",
                                          json{{"field", "kind"}});
        }
        const auto tag = argOptionalString(args, "tag");
        auto assets = callService(client, "asset.list", json::object());
        if (!assets.is_array()) {
            throw mcp::ToolExecutionError("asset.list returned a non-array", "internal-error");
        }
        json filtered = json::array();
        for (const auto& asset : assets) {
            const auto& info = asset.at("asset");
            if (kind.has_value() && info.value("kind", "") != *kind) continue;
            if (tag.has_value()) {
                bool found = false;
                for (const auto& candidate : info.value("tags", json::array())) {
                    if (candidate.is_string() && candidate.get<std::string>() == *tag) {
                        found = true;
                        break;
                    }
                }
                if (!found) continue;
            }
            filtered.push_back(asset);
        }
        json page = json::array();
        for (std::size_t i = offset; i < filtered.size() && page.size() < limit; ++i) {
            page.push_back(filtered[i]);
        }
        return json{{"valid", true},    {"tool", name},   {"total", filtered.size()},
                    {"offset", offset}, {"limit", limit}, {"assets", std::move(page)}};
    }
    if (name == "get_asset") {
        const std::string id = argString(args, "id");
        auto asset = callService(client, "asset.get", json{{"id", id}});
        auto references = callService(client, "asset.references", json{{"id", id}});
        return json{{"valid", true}, {"tool", name}, {"asset", asset}, {"references", references}};
    }
    if (name == "import_asset") {
        const std::string sourcePath = argString(args, "sourcePath");
        json params{{"source", sourcePath}};
        if (auto value = argOptionalString(args, "id"); value.has_value()) params["id"] = *value;
        if (auto tags = argStringArray(args, "tags", 32); !tags.empty()) {
            params["tags"] = tags;
        }
        if (auto value = argOptionalString(args, "license"); value.has_value()) {
            params["license"] = *value;
        }
        if (auto value = argOptionalString(args, "source"); value.has_value()) {
            params["source_note"] = *value;
        }
        auto result = callServiceAllowApproval(client, "asset.import", params, name);
        if (result.value("status", "") == "approval_required") return result;
        return shapeAsset(result, name);
    }
    if (name == "update_asset") {
        const std::string id = argString(args, "id");
        json params{{"id", id}};
        if (args.contains("tags")) params["tags"] = argStringArray(args, "tags", 32);
        if (auto value = argOptionalString(args, "license"); value.has_value()) {
            params["license"] = *value;
        }
        if (auto value = argOptionalString(args, "source"); value.has_value()) {
            params["source"] = *value;
        }
        if (!params.contains("tags") && !params.contains("license") && !params.contains("source")) {
            throw mcp::ToolExecutionError(
                "at least one of 'tags', 'license', or 'source' is required", "invalid-params");
        }
        if (auto value = argOptionalString(args, "etag"); value.has_value()) {
            params["expectedEtag"] = *value;
        }
        auto result = callServiceAllowApproval(client, "asset.update", params, name);
        if (result.value("status", "") == "approval_required") return result;
        return shapeAsset(result, name);
    }
    if (name == "delete_asset") {
        const std::string id = argString(args, "id");
        const bool force = argBool(args, "force", false);
        json params{{"id", id}, {"force", force}};
        if (auto value = argOptionalString(args, "etag"); value.has_value()) {
            params["expectedEtag"] = *value;
        }
        auto result = callServiceAllowApproval(client, "asset.delete", params, name);
        if (result.value("status", "") == "approval_required") return result;
        return json{{"valid", true}, {"tool", name}, {"deleted", id}, {"forced", force}};
    }
    if (name == "list_templates") {
        const auto [offset, limit] = pageArguments(args);
        auto templates = callService(client, "template.list", json::object());
        if (!templates.is_array()) {
            throw mcp::ToolExecutionError("template.list returned a non-array", "internal-error");
        }
        json page = json::array();
        for (std::size_t i = offset; i < templates.size() && page.size() < limit; ++i) {
            page.push_back(templates[i]);
        }
        return json{{"valid", true},    {"tool", name},   {"total", templates.size()},
                    {"offset", offset}, {"limit", limit}, {"templates", std::move(page)}};
    }
    if (name == "get_template") {
        const std::string id = argString(args, "id");
        auto cardTemplate = callService(client, "template.get", json{{"id", id}});
        auto references = callService(client, "template.references", json{{"id", id}});
        return json{{"valid", true},
                    {"tool", name},
                    {"template", cardTemplate},
                    {"references", references}};
    }
    if (name == "create_template") {
        auto templateIt = args.find("template");
        if (templateIt == args.end() || !templateIt->is_object()) {
            throw mcp::ToolExecutionError("'template' is required (object)", "invalid-params");
        }
        auto result = callServiceAllowApproval(client, "template.create",
                                               json{{"template", *templateIt}}, name);
        if (result.value("status", "") == "approval_required") return result;
        return shapeTemplate(result, name);
    }
    if (name == "update_template") {
        auto templateIt = args.find("template");
        if (templateIt == args.end() || !templateIt->is_object()) {
            throw mcp::ToolExecutionError("'template' is required (object)", "invalid-params");
        }
        json params{{"template", *templateIt}};
        if (auto value = argOptionalString(args, "etag"); value.has_value()) {
            params["expectedEtag"] = *value;
        }
        auto result = callServiceAllowApproval(client, "template.update", params, name);
        if (result.value("status", "") == "approval_required") return result;
        return shapeTemplate(result, name);
    }
    if (name == "delete_template") {
        const std::string id = argString(args, "id");
        const bool force = argBool(args, "force", false);
        json params{{"id", id}, {"force", force}};
        if (auto value = argOptionalString(args, "etag"); value.has_value()) {
            params["expectedEtag"] = *value;
        }
        auto result = callServiceAllowApproval(client, "template.delete", params, name);
        if (result.value("status", "") == "approval_required") return result;
        return json{{"valid", true}, {"tool", name}, {"deleted", id}, {"forced", force}};
    }
    if (name == "diagnose_replay") {
        const std::string logPath = argString(args, "logPath");
        json params{{"logPath", logPath}};
        if (auto value = argOptionalString(args, "otherLogPath"); value.has_value()) {
            params["otherLogPath"] = *value;
        }
        if (auto value = argOptionalString(args, "matchId"); value.has_value()) {
            params["matchId"] = *value;
        }
        if (auto value = argOptionalString(args, "otherMatchId"); value.has_value()) {
            params["otherMatchId"] = *value;
        }
        auto result = callService(client, "simulation.diagnoseReplay", params);
        result["valid"] = result.value("ok", false);
        result["tool"] = name;
        result["log"] = logPath;
        if (params.contains("otherLogPath")) result["other_log"] = params["otherLogPath"];
        return result;
    }
    if (name == "list_skills") {
        if (!service::hasScope(scopes, Scope::Read)) {
            throw mcp::ToolExecutionError("skill tool requires the read scope", "missing-scope",
                                          json{{"missing", "read"}, {"tool", name}});
        }
        auto catalog = loadSkillsFor(project, docsRoot);
        auto result = catalog.toJSON(false);
        result["valid"] = true;
        result["tool"] = name;
        return result;
    }
    if (name == "get_skill") {
        if (!service::hasScope(scopes, Scope::Read)) {
            throw mcp::ToolExecutionError("skill tool requires the read scope", "missing-scope",
                                          json{{"missing", "read"}, {"tool", name}});
        }
        const std::string skillName = argString(args, "name");
        auto catalog = loadSkillsFor(project, docsRoot);
        const skills::Skill* skill = catalog.find(skillName);
        if (skill == nullptr) {
            throw mcp::ToolExecutionError("skill not found: " + skillName, "skill-not-found");
        }
        return json{{"valid", true}, {"tool", name}, {"skill", skill->toJSON(true)}};
    }

    throw mcp::ToolExecutionError("unknown tool: " + name, "unknown-tool");
}

}  // namespace voyabon::service::detail

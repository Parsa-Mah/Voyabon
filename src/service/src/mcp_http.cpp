// voyabon-service - modern MCP 2026-07-28 over loopback Streamable HTTP.
//
// Scope/approval/audit authority stays in the service: every authenticated MCP
// request opens a local service::Client connection, performs service.hello with
// the Bearer token, and maps tool calls to the service's existing methods. The
// MCP layer never mutates project files directly.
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
#include "voyabon/api.hpp"
#include "voyabon/code.hpp"
#include "voyabon/effects.hpp"
#include "voyabon/mcp.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/skills.hpp"

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;
using nlohmann::json;

constexpr std::size_t kMaxHeaderBytes = 16 * 1024;
constexpr std::size_t kMaxResourceBytes = 2 * 1024 * 1024;
constexpr int kMcpHeaderMismatch = -32020;
constexpr int kMcpUnauthorized = -33001;
constexpr int kMcpForbidden = -33002;
constexpr int kMcpUnavailable = -33003;

std::string toLower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string trim(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

bool isLoopbackHost(const std::string& host) {
    return host == "127.0.0.1" || host == "localhost" || host == "::1";
}

std::string normalizeHost(const std::string& host) {
    return host == "localhost" ? "127.0.0.1" : host;
}

bool isSafeId(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    if (id == "." || id == ".." || id.find("..") != std::string::npos) return false;
    return std::all_of(id.begin(), id.end(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
               c == '.';
    });
}

const std::string* findHeader(const std::map<std::string, std::string>& headers,
                              const std::string& lowerName) {
    auto it = headers.find(lowerName);
    return it == headers.end() ? nullptr : &it->second;
}

std::optional<std::string> decodeBase64(const std::string& text) {
    static const std::string alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int value = 0;
    int bits = -8;
    for (unsigned char c : text) {
        if (c == '=') break;
        const auto position = alphabet.find(static_cast<char>(c));
        if (position == std::string::npos) return std::nullopt;
        value = (value << 6) | static_cast<int>(position);
        bits += 6;
        if (bits >= 0) {
            out.push_back(static_cast<char>((value >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return out;
}

std::optional<std::string> decodeHeaderValue(const std::string& value) {
    constexpr const char* prefix = "=?base64?";
    constexpr const char* suffix = "?=";
    if (value.rfind(prefix, 0) == 0 && value.size() >= std::strlen(prefix) + std::strlen(suffix) &&
        value.substr(value.size() - std::strlen(suffix)) == suffix) {
        const std::string encoded =
            value.substr(std::strlen(prefix),
                         value.size() - std::strlen(prefix) - std::strlen(suffix));
        return decodeBase64(encoded);
    }
    return value;
}

json rpcError(const json& id, int code, const std::string& message,
              const json& data = json::object()) {
    json error{{"code", code}, {"message", message}};
    if (data.is_object() && !data.empty()) error["data"] = data;
    return json{{"jsonrpc", "2.0"}, {"id", id}, {"error", error}};
}

std::optional<fs::path> resolveWithin(const fs::path& root, const fs::path& relative) {
    std::error_code error;
    const fs::path canonicalRoot = fs::weakly_canonical(root, error);
    if (error) return std::nullopt;
    const fs::path canonicalFile = fs::weakly_canonical(root / relative, error);
    if (error) return std::nullopt;
    const std::string rootText = canonicalRoot.generic_string();
    const std::string fileText = canonicalFile.generic_string();
    if (fileText == rootText) return canonicalFile;
    if (fileText.rfind(rootText + "/", 0) != 0) return std::nullopt;
    return canonicalFile;
}

std::expected<std::string, std::string> readFileWithin(const fs::path& root,
                                                       const fs::path& relative,
                                                       std::size_t maximum) {
    const auto path = resolveWithin(root, relative);
    if (!path.has_value()) return std::unexpected("outside root");
    std::error_code error;
    if (!fs::is_regular_file(*path, error)) {
        return std::unexpected("not found");
    }
    const auto size = fs::file_size(*path, error);
    if (error || size > maximum) return std::unexpected("file too large");
    std::ifstream in(*path, std::ios::binary);
    if (!in.is_open()) return std::unexpected("cannot open file");
    std::string text(static_cast<std::size_t>(size), '\0');
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (!in.good() && !in.eof()) return std::unexpected("cannot read file");
    return text;
}

// --- service-backed tool bridge ---------------------------------------------

struct BridgeContext {
    service::Client* client = nullptr;
    fs::path projectPath;
    fs::path docsRoot;
    fs::path examplesRoot;
    std::vector<Scope> scopes;
    std::string serverVersion = "1.2.0";
    bool hasService = false;
    bool hasDocs = false;
    bool hasExamples = false;
};

std::string requireString(const json& args, const std::string& field) {
    auto it = args.find(field);
    if (it == args.end() || !it->is_string() || it->get<std::string>().empty()) {
        throw mcp::ToolExecutionError("'" + field + "' is required (non-empty string)",
                                      "invalid-params", json{{"field", field}});
    }
    return it->get<std::string>();
}

std::optional<std::string> optionalString(const json& args, const std::string& field) {
    auto it = args.find(field);
    if (it == args.end()) return std::nullopt;
    if (!it->is_string()) {
        throw mcp::ToolExecutionError("'" + field + "' must be a string", "invalid-params",
                                      json{{"field", field}});
    }
    return it->get<std::string>();
}

bool optionalBool(const json& args, const std::string& field, bool fallback) {
    auto it = args.find(field);
    if (it == args.end()) return fallback;
    if (!it->is_boolean()) {
        throw mcp::ToolExecutionError("'" + field + "' must be a boolean", "invalid-params",
                                      json{{"field", field}});
    }
    return it->get<bool>();
}

std::int64_t optionalInteger(const json& args, const std::string& field,
                             std::int64_t fallback) {
    auto it = args.find(field);
    if (it == args.end()) return fallback;
    if (!it->is_number_integer()) {
        throw mcp::ToolExecutionError("'" + field + "' must be an integer", "invalid-params",
                                      json{{"field", field}});
    }
    return it->get<std::int64_t>();
}

std::vector<std::string> optionalStringArray(const json& args, const std::string& field,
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
    const std::int64_t offset = optionalInteger(args, "offset", 0);
    if (offset < 0) {
        throw mcp::ToolExecutionError("'offset' must be >= 0", "invalid-params",
                                      json{{"field", "offset"}});
    }
    const std::int64_t limit = optionalInteger(args, "limit", 100);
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
    const auto requestedText = optionalString(args, "projectPath");
    if (!requestedText.has_value() || requestedText->empty()) return;  // bound project
    const fs::path requested(*requestedText);
    if (!fs::is_directory(requested)) {
        throw mcp::ToolExecutionError("project path does not exist: " + requested.string(),
                                      "invalid-project");
    }
    if (canonicalExisting(requested) != canonicalExisting(project)) {
        throw mcp::ToolExecutionError(
            "projectPath does not match the service project: " + requested.string(),
            "project-mismatch",
            json{{"service_project", canonicalExisting(project).string()}});
    }
}

json callService(service::Client& client, const std::string& method, const json& params) {
    auto result = client.call(method, params);
    if (!result.has_value()) {
        throw mcp::ToolExecutionError(result.error().message, result.error().serviceCode,
                                      result.error().data);
    }
    return *result;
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

std::vector<mcp::ToolMetadata> codeModeToolCatalog() {
    std::vector<mcp::ToolMetadata> tools;
    tools.push_back(mcp::ToolMetadata{
        "search",
        "Search the Voyabon API and docs",
        "Search the typed API manifest, JSON Schema definitions, and Markdown documentation. "
        "Use this before execute to discover method names, parameter types, and access scopes.",
        json{{"type", "object"},
             {"properties",
              {{"query", json{{"type", "string"}}},
               {"kinds",
                json{{"type", "array"},
                     {"items", json{{"type", "string"},
                                    {"enum", {"methods", "schemas", "docs"}}}}}},
               {"limit", json{{"type", "integer"}, {"minimum", 1}, {"maximum", 50}}}}}},
        mcp::ToolPermission::Read,
        mcp::ToolAccess::Read});
    tools.push_back(mcp::ToolMetadata{
        "execute",
        "Execute a scoped code-mode script",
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
               {"maxOutputBytes",
                json{{"type", "integer"},
                     {"minimum", code::kMinMaxOutputBytes},
                     {"maximum", code::kHardMaxOutputBytes}}}}},
             {"required", {"script"}}},
        mcp::ToolPermission::Read,
        mcp::ToolAccess::Read});
    return tools;
}

skills::Catalog loadSkillsFor(const fs::path& project, const fs::path& docsRoot) {
    auto catalog = skills::Catalog::load(skills::defaultRoots(project, docsRoot));
    if (!catalog.has_value()) {
        throw mcp::ToolExecutionError(catalog.error().message, catalog.error().code,
                                      catalog.error().toJSON());
    }
    return std::move(*catalog);
}

json callTool(service::Client& client, const fs::path& project, const fs::path& docsRoot,
              const std::vector<Scope>& scopes, const std::string& name, const json& args) {
    validateProjectPath(args, project);

    if (name == "create_card") {
        const std::string id = requireString(args, "id");
        const std::string cardName = requireString(args, "name");
        const std::int64_t cost = optionalInteger(args, "cost", -1);
        if (cost < 0) {
            throw mcp::ToolExecutionError("'cost' is required (integer >= 0)", "invalid-params",
                                          json{{"field", "cost"}});
        }
        json card{{"id", id}, {"name", cardName}, {"cost", cost}};
        if (auto timingIt = args.find("timing"); timingIt != args.end()) {
            if (!timingIt->is_string()) {
                throw mcp::ToolExecutionError(
                    "'timing' must be a string ('sorcery' or 'instant')", "invalid-params",
                    json{{"field", "timing"}});
            }
            const std::string timing = timingIt->get<std::string>();
            if (timing != "sorcery" && timing != "instant") {
                throw mcp::ToolExecutionError(
                    "'timing' must be 'sorcery' or 'instant'", "invalid-params",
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
        if (auto alternativeIt = args.find("alternative_cost");
            alternativeIt != args.end()) {
            if (!alternativeIt->is_object()) {
                throw mcp::ToolExecutionError("'alternative_cost' must be an object",
                                              "invalid-params",
                                              json{{"field", "alternative_cost"}});
            }
            card["alternative_cost"] = *alternativeIt;
        }
        if (auto effectsIt = args.find("effects"); effectsIt != args.end()) {
            if (!effectsIt->is_array() || effectsIt->size() > 64) {
                throw mcp::ToolExecutionError("'effects' must be an array with at most 64 entries",
                                              "invalid-params");
            }
            card["effects"] = *effectsIt;
        }
        // Parse/validate the same card shape as stdio MCP before forwarding,
        // including alternative_cost, condition, keyword, timing, and kind.
        auto definition = voyabon::core::CardDefinition::fromJSON(card);
        if (!definition.has_value()) {
            throw mcp::ToolExecutionError("invalid card: " + definition.error().message,
                                          "invalid-params", definition.error().toJSON());
        }
        auto parsedEffects = voyabon::duel::parseCardEffects(*definition);
        if (!parsedEffects.has_value()) {
            throw mcp::ToolExecutionError("invalid card effects: " + parsedEffects.error().message,
                                          "invalid-params", parsedEffects.error().toJSON());
        }
        auto result =
            callServiceAllowApproval(client, "card.create", json{{"card", card}}, name);
        if (result.value("status", "") == "approval_required") return result;
        return shapeCardCreated(result, name);
    }
    if (name == "add_effect") {
        const std::string cardId = requireString(args, "cardId");
        auto effectIt = args.find("effect");
        if (effectIt == args.end() || !effectIt->is_object()) {
            throw mcp::ToolExecutionError("'effect' is required (object)", "invalid-params");
        }
        json params{{"cardId", cardId}, {"effect", *effectIt}};
        auto result = callServiceAllowApproval(client, "card.addEffect", params, name);
        if (result.value("status", "") == "approval_required") return result;
        return json{{"valid", true}, {"tool", name}, {"cardId", cardId},
                    {"card", result.value("card", json::object())}};
    }
    if (name == "run_simulation") {
        const std::int64_t matches = optionalInteger(args, "matches", 0);
        if (matches < 1 || matches > 1'000'000) {
            throw mcp::ToolExecutionError("'matches' must be in [1, 1000000]", "invalid-params",
                                          json{{"field", "matches"}});
        }
        json params{{"matches", matches}};
        if (args.contains("jobs")) params["jobs"] = optionalInteger(args, "jobs", 0);
        if (args.contains("seedHashOverride")) {
            const auto& seed = args.at("seedHashOverride");
            if (!seed.is_string() &&
                !(seed.is_number_integer() && seed.get<std::int64_t>() >= 0) &&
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
        const bool simulate = optionalBool(args, "simulate", true);
        auto result = callService(client, "check.run",
                                  json{{"compile", false}, {"simulate", simulate}});
        result["tool"] = name;
        return result;
    }
    if (name == "get_project_schema") {
        const std::string kind = optionalString(args, "kind").value_or("all");
        auto result = callService(client, "project.schema", json{{"kind", kind}});
        return json{{"valid", true}, {"tool", name}, {"kind", kind}, {"schema", result}};
    }
    if (name == "list_assets") {
        const auto [offset, limit] = pageArguments(args);
        std::optional<std::string> kind = optionalString(args, "kind");
        if (kind.has_value() && *kind != "image" && *kind != "font") {
            throw mcp::ToolExecutionError("'kind' must be 'image' or 'font'", "invalid-params",
                                          json{{"field", "kind"}});
        }
        const auto tag = optionalString(args, "tag");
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
        return json{{"valid", true},    {"tool", name}, {"total", filtered.size()},
                    {"offset", offset}, {"limit", limit}, {"assets", std::move(page)}};
    }
    if (name == "get_asset") {
        const std::string id = requireString(args, "id");
        auto asset = callService(client, "asset.get", json{{"id", id}});
        auto references = callService(client, "asset.references", json{{"id", id}});
        return json{{"valid", true}, {"tool", name}, {"asset", asset},
                    {"references", references}};
    }
    if (name == "import_asset") {
        const std::string sourcePath = requireString(args, "sourcePath");
        json params{{"source", sourcePath}};
        if (auto value = optionalString(args, "id"); value.has_value()) params["id"] = *value;
        if (auto tags = optionalStringArray(args, "tags", 32); !tags.empty()) {
            params["tags"] = tags;
        }
        if (auto value = optionalString(args, "license"); value.has_value()) {
            params["license"] = *value;
        }
        if (auto value = optionalString(args, "source"); value.has_value()) {
            params["source_note"] = *value;
        }
        auto result = callServiceAllowApproval(client, "asset.import", params, name);
        if (result.value("status", "") == "approval_required") return result;
        return shapeAsset(result, name);
    }
    if (name == "update_asset") {
        const std::string id = requireString(args, "id");
        json params{{"id", id}};
        if (args.contains("tags")) params["tags"] = optionalStringArray(args, "tags", 32);
        if (auto value = optionalString(args, "license"); value.has_value()) {
            params["license"] = *value;
        }
        if (auto value = optionalString(args, "source"); value.has_value()) {
            params["source"] = *value;
        }
        if (!params.contains("tags") && !params.contains("license") &&
            !params.contains("source")) {
            throw mcp::ToolExecutionError(
                "at least one of 'tags', 'license', or 'source' is required", "invalid-params");
        }
        if (auto value = optionalString(args, "etag"); value.has_value()) {
            params["expectedEtag"] = *value;
        }
        auto result = callServiceAllowApproval(client, "asset.update", params, name);
        if (result.value("status", "") == "approval_required") return result;
        return shapeAsset(result, name);
    }
    if (name == "delete_asset") {
        const std::string id = requireString(args, "id");
        const bool force = optionalBool(args, "force", false);
        json params{{"id", id}, {"force", force}};
        if (auto value = optionalString(args, "etag"); value.has_value()) {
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
        return json{{"valid", true},       {"tool", name}, {"total", templates.size()},
                    {"offset", offset},    {"limit", limit}, {"templates", std::move(page)}};
    }
    if (name == "get_template") {
        const std::string id = requireString(args, "id");
        auto cardTemplate = callService(client, "template.get", json{{"id", id}});
        auto references = callService(client, "template.references", json{{"id", id}});
        return json{{"valid", true}, {"tool", name}, {"template", cardTemplate},
                    {"references", references}};
    }
    if (name == "create_template") {
        auto templateIt = args.find("template");
        if (templateIt == args.end() || !templateIt->is_object()) {
            throw mcp::ToolExecutionError("'template' is required (object)", "invalid-params");
        }
        auto result = callServiceAllowApproval(
            client, "template.create", json{{"template", *templateIt}}, name);
        if (result.value("status", "") == "approval_required") return result;
        return shapeTemplate(result, name);
    }
    if (name == "update_template") {
        auto templateIt = args.find("template");
        if (templateIt == args.end() || !templateIt->is_object()) {
            throw mcp::ToolExecutionError("'template' is required (object)", "invalid-params");
        }
        json params{{"template", *templateIt}};
        if (auto value = optionalString(args, "etag"); value.has_value()) {
            params["expectedEtag"] = *value;
        }
        auto result = callServiceAllowApproval(client, "template.update", params, name);
        if (result.value("status", "") == "approval_required") return result;
        return shapeTemplate(result, name);
    }
    if (name == "delete_template") {
        const std::string id = requireString(args, "id");
        const bool force = optionalBool(args, "force", false);
        json params{{"id", id}, {"force", force}};
        if (auto value = optionalString(args, "etag"); value.has_value()) {
            params["expectedEtag"] = *value;
        }
        auto result = callServiceAllowApproval(client, "template.delete", params, name);
        if (result.value("status", "") == "approval_required") return result;
        return json{{"valid", true}, {"tool", name}, {"deleted", id}, {"forced", force}};
    }
    if (name == "diagnose_replay") {
        const std::string logPath = requireString(args, "logPath");
        json params{{"logPath", logPath}};
        if (auto value = optionalString(args, "otherLogPath"); value.has_value()) {
            params["otherLogPath"] = *value;
        }
        if (auto value = optionalString(args, "matchId"); value.has_value()) {
            params["matchId"] = *value;
        }
        if (auto value = optionalString(args, "otherMatchId"); value.has_value()) {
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
        const std::string skillName = requireString(args, "name");
        auto catalog = loadSkillsFor(project, docsRoot);
        const skills::Skill* skill = catalog.find(skillName);
        if (skill == nullptr) {
            throw mcp::ToolExecutionError("skill not found: " + skillName, "skill-not-found");
        }
        return json{{"valid", true}, {"tool", name}, {"skill", skill->toJSON(true)}};
    }

    throw mcp::ToolExecutionError("unknown tool: " + name, "unknown-tool");
}

// --- teaching resources/prompts ---------------------------------------------

const std::map<std::string, std::string>& docsTopics() {
    static const std::map<std::string, std::string> topics = {
        {"architecture", "documents/engine-design.md"},
        {"decisions", "documents/AIWorkflow.md"},
        {"glossary", "AIHelper.md"},
        {"blueprint", "documents/blueprint.md"},
        {"roadmap", "documents/roadmap.md"},
        {"known-issues", "documents/known-issues.md"},
        {"ai-context", "documents/ai-context.md"},
        {"mcp-conformance", "documents/mcp-conformance.md"},
        {"service-security", "documents/service-security.md"},
        {"fuzzing", "documents/fuzzing.md"},
        {"2d-renderer", "documents/2d-renderer.md"},
    };
    return topics;
}

const std::set<std::string>& schemaKinds() {
    static const std::set<std::string> kinds = {
        "all", "project", "card", "match_config", "deck",
        "effect", "asset", "template", "duel", "duel_effect", "api",
    };
    return kinds;
}

void requireRead(const BridgeContext& context) {
    if (!service::hasScope(context.scopes, Scope::Read)) {
        throw mcp::NotFoundError("resource requires the read scope");
    }
}

std::string docsPathFor(const std::string& topic) {
    auto it = docsTopics().find(topic);
    if (it == docsTopics().end()) throw mcp::NotFoundError("unknown docs topic: " + topic);
    return it->second;
}

std::vector<mcp::ResourceContent> textContent(const std::string& uri,
                                              const std::string& mimeType,
                                              const std::string& text) {
    return {mcp::ResourceContent{.uri = uri, .mimeType = mimeType, .text = text}};
}

json promptLink(const std::string& uri, const std::string& name,
                const std::string& description, const std::string& mimeType) {
    return json{{"type", "resource_link"},
                {"uri", uri},
                {"name", name},
                {"description", description},
                {"mimeType", mimeType}};
}

json promptResult(const std::string& description, const std::string& text,
                  const std::vector<json>& links) {
    json messages = json::array();
    messages.push_back(json{{"role", "user"}, {"content", json{{"type", "text"}, {"text", text}}}});
    for (const auto& link : links) {
        messages.push_back(json{{"role", "user"}, {"content", link}});
    }
    return json{{"description", description}, {"messages", std::move(messages)}};
}

void registerTeachingSurface(mcp::McpServer& server, const BridgeContext& context) {
    auto addStaticResource = [&](mcp::ResourceMetadata metadata,
                                 mcp::ResourceHandler handler) {
        server.addResource(std::move(metadata), std::move(handler));
    };

    addStaticResource(
        {.uri = "voyabon://manifest",
         .name = "manifest",
         .title = "Voyabon API manifest",
         .description = "Service methods, scopes, roles, and approval modes",
         .mimeType = "application/json",
         .annotations = json{{"audience", json::array({"assistant"})}, {"priority", 0.9}}},
        [&](const std::string& uri) {
            requireRead(context);
            if (!context.hasService) throw mcp::ToolExecutionError("service is unavailable");
            return textContent(uri, "application/json",
                               callService(*context.client, "service.manifest", json::object())
                                   .dump(2));
        });

    addStaticResource(
        {.uri = "voyabon://schema/all",
         .name = "schema-all",
         .title = "All project JSON Schemas",
         .description = "JSON Schema 2020-12 bundle for project files",
         .mimeType = "application/schema+json",
         .annotations = json{{"audience", json::array({"assistant"})}, {"priority", 0.8}}},
        [&](const std::string& uri) {
            requireRead(context);
            if (!context.hasService) throw mcp::ToolExecutionError("service is unavailable");
            return textContent(uri, "application/schema+json",
                               callService(*context.client, "project.schema",
                                           json{{"kind", "all"}})
                                   .dump(2));
        });

    addStaticResource(
        {.uri = "voyabon://project/summary",
         .name = "project-summary",
         .title = "Current project summary",
         .description = "Project name, version, counts, and validation state",
         .mimeType = "application/json",
         .annotations = json{{"audience", json::array({"assistant"})}, {"priority", 0.7}}},
        [&](const std::string& uri) {
            requireRead(context);
            if (!context.hasService) throw mcp::ToolExecutionError("service is unavailable");
            return textContent(uri, "application/json",
                               callService(*context.client, "project.inspect", json::object())
                                   .dump(2));
        });

    if (context.hasDocs) {
        for (const auto& [topic, relative] : docsTopics()) {
            const auto resolved = resolveWithin(context.docsRoot, relative);
            if (!resolved.has_value()) continue;
            std::error_code error;
            if (!fs::is_regular_file(*resolved, error)) continue;
            addStaticResource(
                {.uri = "voyabon://docs/" + topic,
                 .name = topic,
                 .title = "Voyabon docs: " + topic,
                 .description = "Read-only project documentation",
                 .mimeType = "text/markdown",
                 .annotations =
                     json{{"audience", json::array({"assistant"})}, {"priority", 0.7}}},
                [&, topic](const std::string& uri) {
                    requireRead(context);
                    const std::string relative = docsPathFor(topic);
                    auto text = readFileWithin(context.docsRoot, relative, kMaxResourceBytes);
                    if (!text.has_value()) throw mcp::NotFoundError("docs topic not available");
                    return textContent(uri, "text/markdown", *text);
                });
        }
    }

    // Agent Skills: concrete resources make skills discoverable through
    // resources/list; the templates below remain the fallback/read path.
    std::optional<skills::Catalog> skillCatalog;
    auto loadedSkills =
        skills::Catalog::load(skills::defaultRoots(context.projectPath, context.docsRoot));
    if (loadedSkills.has_value()) {
        skillCatalog = std::move(*loadedSkills);
        for (const auto& skill : skillCatalog->skills()) {
            addStaticResource(
                {.uri = "voyabon://skills/" + skill.name,
                 .name = skill.name,
                 .title = "Agent Skill: " + skill.name,
                 .description = skill.description,
                 .mimeType = "text/markdown",
                 .annotations =
                     json{{"audience", json::array({"assistant"})}, {"priority", 0.8}}},
                [&, skill](const std::string& uri) {
                    requireRead(context);
                    return textContent(uri, "text/markdown", skill.body);
                });
        }
    }

    server.addResourceTemplate(
        {.uriTemplate = "voyabon://schema/{kind}",
         .name = "schema",
         .title = "Project JSON Schema",
         .description = "Schema kind: project, card, deck, effect, asset, template, duel, ...",
         .mimeType = "application/schema+json"},
        [&](const std::string& uri) {
            requireRead(context);
            if (!context.hasService) throw mcp::ToolExecutionError("service is unavailable");
            const std::string prefix = "voyabon://schema/";
            if (uri.rfind(prefix, 0) != 0) throw mcp::NotFoundError("unknown schema resource");
            const std::string kind = uri.substr(prefix.size());
            if (schemaKinds().find(kind) == schemaKinds().end()) {
                throw mcp::NotFoundError("unknown schema kind: " + kind);
            }
            return textContent(uri, "application/schema+json",
                               callService(*context.client, "project.schema", json{{"kind", kind}})
                                   .dump(2));
        });

    server.addResourceTemplate(
        {.uriTemplate = "voyabon://docs/{topic}",
         .name = "docs",
         .title = "Voyabon documentation",
         .description = "Architecture, decisions, glossary, roadmap, known issues, ...",
         .mimeType = "text/markdown"},
        [&](const std::string& uri) {
            requireRead(context);
            if (!context.hasDocs) throw mcp::NotFoundError("docs root is not configured");
            const std::string prefix = "voyabon://docs/";
            if (uri.rfind(prefix, 0) != 0) throw mcp::NotFoundError("unknown docs resource");
            const std::string topic = uri.substr(prefix.size());
            const std::string relative = docsPathFor(topic);
            auto text = readFileWithin(context.docsRoot, relative, kMaxResourceBytes);
            if (!text.has_value()) throw mcp::NotFoundError("docs topic not available");
            return textContent(uri, "text/markdown", *text);
        });

    server.addResourceTemplate(
        {.uriTemplate = "voyabon://project/{kind}/{id}",
         .name = "project-object",
         .title = "Project object",
         .description = "Current card, deck, asset, or template by id",
         .mimeType = "application/json"},
        [&](const std::string& uri) {
            requireRead(context);
            if (!context.hasService) throw mcp::ToolExecutionError("service is unavailable");
            const std::string prefix = "voyabon://project/";
            if (uri.rfind(prefix, 0) != 0) throw mcp::NotFoundError("unknown project resource");
            const std::string rest = uri.substr(prefix.size());
            const auto slash = rest.find('/');
            if (slash == std::string::npos) throw mcp::NotFoundError("missing object id");
            const std::string kind = rest.substr(0, slash);
            const std::string id = rest.substr(slash + 1);
            if (!isSafeId(id)) throw mcp::NotFoundError("invalid object id");
            std::string method;
            if (kind == "card") {
                method = "card.get";
            } else if (kind == "deck") {
                method = "deck.get";
            } else if (kind == "asset") {
                method = "asset.get";
            } else if (kind == "template") {
                method = "template.get";
            } else {
                throw mcp::NotFoundError("unknown project object kind: " + kind);
            }
            return textContent(uri, "application/json",
                               callService(*context.client, method, json{{"id", id}}).dump(2));
        });

    server.addResourceTemplate(
        {.uriTemplate = "voyabon://examples/{kind}/{id}",
         .name = "example",
         .title = "Canonical example",
         .description = "Showcase card, deck, or template",
         .mimeType = "application/json"},
        [&](const std::string& uri) {
            requireRead(context);
            if (!context.hasExamples) {
                throw mcp::NotFoundError("examples project is not configured");
            }
            const std::string prefix = "voyabon://examples/";
            if (uri.rfind(prefix, 0) != 0) throw mcp::NotFoundError("unknown example resource");
            const std::string rest = uri.substr(prefix.size());
            const auto slash = rest.find('/');
            if (slash == std::string::npos) throw mcp::NotFoundError("missing example id");
            const std::string kind = rest.substr(0, slash);
            const std::string id = rest.substr(slash + 1);
            if (!isSafeId(id)) throw mcp::NotFoundError("invalid example id");
            api::Client examples(context.examplesRoot);
            if (kind == "card") {
                auto card = examples.getCard(id);
                if (!card.has_value()) throw mcp::NotFoundError("example card not found");
                return textContent(uri, "application/json", card->toJSON().dump(2));
            }
            if (kind == "deck") {
                auto deck = examples.getDeck(id);
                if (!deck.has_value()) throw mcp::NotFoundError("example deck not found");
                return textContent(uri, "application/json", deck->toJSON().dump(2));
            }
            if (kind == "template") {
                auto cardTemplate = examples.getTemplate(id);
                if (!cardTemplate.has_value()) {
                    throw mcp::NotFoundError("example template not found");
                }
                return textContent(uri, "application/json", cardTemplate->toJSON().dump(2));
            }
            throw mcp::NotFoundError("unknown example kind: " + kind);
        });

    server.addResourceTemplate(
        {.uriTemplate = "voyabon://reports/{kind}",
         .name = "report",
         .title = "Balance or matchup report",
         .description = "Reports/balance.json or reports/matchup.json",
         .mimeType = "application/json"},
        [&](const std::string& uri) {
            requireRead(context);
            const std::string prefix = "voyabon://reports/";
            if (uri.rfind(prefix, 0) != 0) throw mcp::NotFoundError("unknown report resource");
            const std::string kind = uri.substr(prefix.size());
            if (kind != "balance" && kind != "matchup") {
                throw mcp::NotFoundError("unknown report kind: " + kind);
            }
            auto text = readFileWithin(context.projectPath,
                                       fs::path("reports") / (kind + ".json"),
                                       kMaxResourceBytes);
            if (!text.has_value()) throw mcp::NotFoundError("report not found: " + kind);
            return textContent(uri, "application/json", *text);
        });

    server.addResourceTemplate(
        {.uriTemplate = "voyabon://skills/{name}",
         .name = "skill",
         .title = "Agent Skill",
         .description = "skills/<name>/SKILL.md instructions",
         .mimeType = "text/markdown",
         .annotations = json::object()},
        [&, skillCatalog](const std::string& uri) {
            requireRead(context);
            const std::string prefix = "voyabon://skills/";
            if (uri.rfind(prefix, 0) != 0) throw mcp::NotFoundError("unknown skill resource");
            const std::string name = uri.substr(prefix.size());
            if (!isSafeId(name)) throw mcp::NotFoundError("invalid skill name");
            if (!skillCatalog.has_value()) {
                throw mcp::NotFoundError("skills are not available");
            }
            const skills::Skill* skill = skillCatalog->find(name);
            if (skill == nullptr) throw mcp::NotFoundError("skill not found: " + name);
            return textContent(uri, "text/markdown", skill->body);
        });

    server.addResourceTemplate(
        {.uriTemplate = "voyabon://skills/{name}/references/{file}",
         .name = "skill-reference",
         .title = "Agent Skill reference",
         .description = "One references/*.md document shipped with a skill",
         .mimeType = "text/markdown",
         .annotations = json::object()},
        [&, skillCatalog](const std::string& uri) {
            requireRead(context);
            const std::string prefix = "voyabon://skills/";
            if (uri.rfind(prefix, 0) != 0) throw mcp::NotFoundError("unknown skill resource");
            const std::string rest = uri.substr(prefix.size());
            const std::string marker = "/references/";
            const auto split = rest.find(marker);
            if (split == std::string::npos) {
                throw mcp::NotFoundError("unknown skill reference");
            }
            const std::string name = rest.substr(0, split);
            const std::string file = rest.substr(split + marker.size());
            if (!isSafeId(name) || file.empty() || file.find('/') != std::string::npos) {
                throw mcp::NotFoundError("invalid skill reference");
            }
            if (!skillCatalog.has_value()) {
                throw mcp::NotFoundError("skills are not available");
            }
            auto text = skillCatalog->readReference(name, file);
            if (!text.has_value()) throw mcp::NotFoundError(text.error().message);
            return textContent(uri, "text/markdown", *text);
        });

    server.addPrompt(
        {.name = "author-card",
         .title = "Author a card",
         .description = "Design, create, and validate one card",
         .arguments = {{.name = "role", .description = "aggro, support, control, or finisher",
                        .required = true},
                       {.name = "maxCost", .description = "Maximum mana cost", .required = false},
                       {.name = "effectBudget", .description = "Effect budget",
                        .required = false}}},
        [](const json& args) {
            const std::string role = args.value("role", "support");
            const std::string maxCost = args.value("maxCost", "6");
            const std::string budget = args.value("effectBudget", "8");
            const std::string text =
                "Design one " + role + " card for this project. Keep the cost at or below " +
                maxCost + " and the effect budget at or below " + budget +
                ". Read the card schema and architecture docs, then create the card with "
                "create_card, add effects with add_effect, and validate with check_project. "
                "Explain the role, cost/effect tradeoff, and expected counterplay.";
            return promptResult(
                "Author a card", text,
                {promptLink("voyabon://schema/card", "card schema", "Card JSON Schema",
                            "application/schema+json"),
                 promptLink("voyabon://docs/architecture", "architecture", "Engine architecture",
                            "text/markdown"),
                 promptLink("voyabon://examples/card/fireball", "fireball example",
                            "Canonical aggro card", "application/json")});
        });

    server.addPrompt(
        {.name = "tune-deck",
         .title = "Tune a deck",
         .description = "Analyze a deck, propose changes, and measure the delta",
         .arguments = {{.name = "deckId", .description = "Deck id", .required = true}}},
        [](const json& args) {
            const std::string deckId = args.value("deckId", "");
            const std::string text =
                "Analyze deck '" + deckId +
                "'. Read the deck schema and balance guidance, run check_project and "
                "run_simulation, then propose a minimal change set with expected win-rate impact "
                "and risks. Do not write until the user approves.";
            return promptResult(
                "Tune a deck", text,
                {promptLink("voyabon://schema/deck", "deck schema", "Deck JSON Schema",
                            "application/schema+json"),
                 promptLink("voyabon://reports/balance", "balance report",
                            "Latest balance report", "application/json"),
                 promptLink("voyabon://docs/ai-context", "balance guidance",
                            "Teaching context and balance metrics", "text/markdown")});
        });

    server.addPrompt(
        {.name = "debug-replay",
         .title = "Debug a replay",
         .description = "Verify checksums or compare two matches and explain the divergence",
         .arguments = {{.name = "logPath", .description = "Replay JSONL path", .required = false},
                       {.name = "matchId", .description = "Match id", .required = false}}},
        [](const json& args) {
            const std::string logPath = args.value("logPath", "<log>");
            const std::string matchId = args.value("matchId", "<match>");
            const std::string text =
                "Investigate replay " + logPath + " (match " + matchId +
                "). Call diagnose_replay to verify per-tick checksums or compare two logs. "
                "If there is a divergence, report the first divergent tick, both states/actions, "
                "and a minimal fix. Do not modify project files.";
            return promptResult(
                "Debug a replay", text,
                {promptLink("voyabon://docs/known-issues", "known issues", "Known defects",
                            "text/markdown"),
                 promptLink("voyabon://docs/architecture", "architecture", "Engine architecture",
                            "text/markdown")});
        });

    server.addPrompt(
        {.name = "review-change",
         .title = "Review a change",
         .description = "Summarize intent, risks, tests, and rollback",
         .arguments = {{.name = "changeSummary", .description = "Proposed change",
                        .required = false}}},
        [](const json& args) {
            const std::string summary = args.value("changeSummary", "");
            const std::string text =
                "Review the proposed change" + (summary.empty() ? "" : ": " + summary) +
                ". Summarize the intent, affected objects, validation/tests run, risks, and "
                "rollback plan. Prefer the approval queue for any write and call out scope or "
                "determinism concerns.";
            return promptResult(
                "Review a change", text,
                {promptLink("voyabon://docs/decisions", "decisions", "Architecture decisions",
                            "text/markdown"),
                 promptLink("voyabon://manifest", "manifest", "API scopes and methods",
                            "application/json")});
        });

    server.addPrompt(
        {.name = "explain-architecture",
         .title = "Explain architecture",
         .description = "Explain a module boundary or invariant",
         .arguments = {{.name = "topic", .description = "Topic", .required = false}}},
        [](const json& args) {
            const std::string topic = args.value("topic", "the module boundaries");
            const std::string text =
                "Explain " + topic +
                " for Voyabon. Name the relevant module boundary, the invariants it must "
                "preserve, and one anti-pattern to avoid. Link the decision log where useful.";
            return promptResult(
                "Explain architecture", text,
                {promptLink("voyabon://docs/architecture", "architecture", "Engine architecture",
                            "text/markdown"),
                 promptLink("voyabon://docs/decisions", "decisions", "Decision log",
                            "text/markdown")});
        });

    server.addPrompt(
        {.name = "onboard-contributor",
         .title = "Onboard a contributor",
         .description = "Build/test commands, conventions, and where to start",
         .arguments = {}},
        [](const json&) {
            const std::string text =
                "Onboard a contributor to Voyabon: build/test commands (./verify.sh, ctest, "
                "sanitizers, determinism, install), the docs map, determinism rules, the typed "
                "API mutation path, the MCP/service trust boundaries, and the next roadmap "
                "slice. Keep it concise and link the canonical docs.";
            return promptResult(
                "Onboard a contributor", text,
                {promptLink("voyabon://docs/architecture", "architecture", "Engine architecture",
                            "text/markdown"),
                 promptLink("voyabon://docs/roadmap", "roadmap", "Forward-looking roadmap",
                            "text/markdown"),
                 promptLink("voyabon://manifest", "manifest", "API manifest",
                            "application/json")});
        });
}

// --- HTTP plumbing -----------------------------------------------------------

struct HttpResponse {
    int status = 200;
    std::string reason = "OK";
    std::string body;
    std::vector<std::pair<std::string, std::string>> headers;
};

const char* reasonFor(int status) {
    switch (status) {
        case 200: return "OK";
        case 202: return "Accepted";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 406: return "Not Acceptable";
        case 408: return "Request Timeout";
        case 411: return "Length Required";
        case 413: return "Content Too Large";
        case 415: return "Unsupported Media Type";
        case 431: return "Request Header Fields Too Large";
        case 500: return "Internal Server Error";
        case 503: return "Service Unavailable";
        default: return "Error";
    }
}

void sendResponse(platform::LocalSocket& socket, const HttpResponse& response) {
    std::ostringstream head;
    head << "HTTP/1.1 " << response.status << " " << response.reason << "\r\n";
    head << "Content-Length: " << response.body.size() << "\r\n";
    head << "Connection: close\r\n";
    head << "Cache-Control: no-store\r\n";
    if (!response.body.empty()) head << "Content-Type: application/json\r\n";
    for (const auto& [name, value] : response.headers) {
        head << name << ": " << value << "\r\n";
    }
    head << "\r\n";
    const std::string text = head.str() + response.body;
    const auto bytes = std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
    (void)socket.sendAll(bytes);
}

HttpResponse jsonResponse(int status, const json& body,
                          std::vector<std::pair<std::string, std::string>> headers = {}) {
    HttpResponse response;
    response.status = status;
    response.reason = reasonFor(status);
    response.body = body.dump();
    response.headers = std::move(headers);
    return response;
}

HttpResponse errorResponse(int status, const json& id, int code, const std::string& message,
                           const json& data = json::object()) {
    std::vector<std::pair<std::string, std::string>> headers;
    if (status == 401) headers.push_back({"WWW-Authenticate", "Bearer realm=\"voyabon\""});
    if (status == 405) headers.push_back({"Allow", "POST"});
    return jsonResponse(status, rpcError(id, code, message, data), std::move(headers));
}

bool isAllowedOrigin(const std::string& origin) {
    if (origin.empty()) return true;
    auto stripPort = [](const std::string& hostPort) {
        if (hostPort.empty()) return hostPort;
        if (hostPort.front() == '[') {
            const auto close = hostPort.find(']');
            return close == std::string::npos ? hostPort : hostPort.substr(0, close + 1);
        }
        const auto colon = hostPort.rfind(':');
        return colon == std::string::npos ? hostPort : hostPort.substr(0, colon);
    };
    constexpr const char* httpPrefix = "http://";
    constexpr const char* httpsPrefix = "https://";
    std::string rest;
    if (origin.rfind(httpPrefix, 0) == 0) {
        rest = origin.substr(std::strlen(httpPrefix));
    } else if (origin.rfind(httpsPrefix, 0) == 0) {
        rest = origin.substr(std::strlen(httpsPrefix));
    } else {
        return false;
    }
    const std::string host = stripPort(rest);
    return host == "127.0.0.1" || host == "localhost" || host == "[::1]";
}

bool isAllowedHost(const std::string& host) {
    if (host.empty()) return true;
    const auto colon = host.rfind(':');
    const std::string name = colon == std::string::npos ? host : host.substr(0, colon);
    return name == "127.0.0.1" || name == "localhost" || name == "[::1]";
}

std::optional<std::string> bearerToken(const std::string& header) {
    constexpr const char* prefix = "Bearer ";
    if (header.size() <= std::strlen(prefix)) return std::nullopt;
    std::string scheme = header.substr(0, std::strlen(prefix));
    std::transform(scheme.begin(), scheme.end(), scheme.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (scheme != "bearer ") return std::nullopt;
    const std::string token = trim(header.substr(std::strlen(prefix)));
    if (token.empty()) return std::nullopt;
    return token;
}

std::string expectedMcpName(const json& message) {
    auto paramsIt = message.find("params");
    if (paramsIt == message.end() || !paramsIt->is_object()) return {};
    const std::string method =
        message.contains("method") && message["method"].is_string()
            ? message["method"].get<std::string>()
            : std::string{};
    const char* field = nullptr;
    if (method == "tools/call" || method == "prompts/get") {
        field = "name";
    } else if (method == "resources/read") {
        field = "uri";
    }
    if (field == nullptr) return {};
    auto valueIt = paramsIt->find(field);
    if (valueIt == paramsIt->end() || !valueIt->is_string()) return {};
    return valueIt->get<std::string>();
}

bool requiresMcpName(const std::string& method) {
    return method == "tools/call" || method == "resources/read" || method == "prompts/get";
}

std::optional<json> readJsonBody(const std::string& body, json& error,
                                 int& errorCode) {
    try {
        auto message = json::parse(body);
        if (!message.is_object()) {
            error = rpcError(nullptr, -32600, "request must be a JSON object");
            errorCode = -32600;
            return std::nullopt;
        }
        return message;
    } catch (const std::exception&) {
        error = rpcError(nullptr, -32700, "parse error");
        errorCode = -32700;
        return std::nullopt;
    }
}

}  // namespace

// --- public parser ----------------------------------------------------------

const std::string* HttpRequest::header(const std::string& lowerName) const {
    return findHeader(headers, lowerName);
}

std::expected<HttpRequest, HttpError> parseHttpRequest(const std::string& raw,
                                                       std::size_t maxBodyBytes) {
    const auto headEnd = raw.find("\r\n\r\n");
    if (headEnd == std::string::npos) {
        return std::unexpected(HttpError{400, "missing header terminator"});
    }
    if (headEnd > kMaxHeaderBytes) {
        return std::unexpected(HttpError{431, "request headers are too large"});
    }

    HttpRequest request;
    std::istringstream headStream(raw.substr(0, headEnd));
    std::string requestLine;
    if (!std::getline(headStream, requestLine)) {
        return std::unexpected(HttpError{400, "missing request line"});
    }
    if (!requestLine.empty() && requestLine.back() == '\r') requestLine.pop_back();
    {
        std::istringstream line(requestLine);
        std::string extra;
        if (!(line >> request.method >> request.path >> request.version) || (line >> extra)) {
            return std::unexpected(HttpError{400, "malformed request line"});
        }
    }
    if (request.method.empty() || request.path.empty() || request.version != "HTTP/1.1") {
        return std::unexpected(HttpError{400, "malformed request line"});
    }
    if (request.path.empty() || request.path.front() != '/') {
        return std::unexpected(HttpError{400, "request path must start with '/'"});
    }

    std::string line;
    bool seenContentLength = false;
    while (std::getline(headStream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        const auto colon = line.find(':');
        if (colon == std::string::npos || colon == 0) {
            return std::unexpected(HttpError{400, "malformed header"});
        }
        std::string name = toLower(trim(line.substr(0, colon)));
        const std::string value = trim(line.substr(colon + 1));
        if (name.empty() ||
            !std::all_of(name.begin(), name.end(), [](unsigned char c) {
                return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
                       c == '_';
            })) {
            return std::unexpected(HttpError{400, "malformed header name"});
        }
        if (std::any_of(value.begin(), value.end(), [](unsigned char c) {
                return c == '\r' || c == '\n' || c == '\0';
            })) {
            return std::unexpected(HttpError{400, "malformed header value"});
        }
        if (name == "transfer-encoding") {
            return std::unexpected(HttpError{400, "chunked request bodies are not supported"});
        }
        if (name == "content-length") {
            if (seenContentLength) {
                return std::unexpected(HttpError{400, "duplicate Content-Length"});
            }
            seenContentLength = true;
            if (value.empty() ||
                !std::all_of(value.begin(), value.end(),
                             [](unsigned char c) { return c >= '0' && c <= '9'; })) {
                return std::unexpected(HttpError{400, "invalid Content-Length"});
            }
            try {
                const auto length = std::stoull(value);
                if (length > maxBodyBytes) {
                    return std::unexpected(HttpError{413, "request body is too large"});
                }
                request.hasContentLength = true;
            } catch (...) {
                return std::unexpected(HttpError{400, "invalid Content-Length"});
            }
        }
        auto existing = request.headers.find(name);
        if (existing != request.headers.end()) {
            existing->second += ", " + value;
        } else {
            request.headers.emplace(std::move(name), value);
        }
    }

    request.body = raw.substr(headEnd + 4);
    if (request.body.size() > maxBodyBytes) {
        return std::unexpected(HttpError{413, "request body is too large"});
    }
    if (const auto* length = request.header("content-length"); length != nullptr) {
        std::size_t expected = 0;
        try {
            expected = static_cast<std::size_t>(std::stoull(*length));
        } catch (...) {
            return std::unexpected(HttpError{400, "invalid Content-Length"});
        }
        if (request.body.size() != expected) {
            return std::unexpected(HttpError{400, "body length does not match Content-Length"});
        }
    } else if (!request.body.empty()) {
        return std::unexpected(HttpError{400, "body without Content-Length"});
    }
    return request;
}

// --- HTTP server ------------------------------------------------------------

struct McpHttpServer::Impl {
    explicit Impl(McpHttpConfig value) : config(std::move(value)) {}

    McpHttpConfig config;
    std::atomic<bool> stopping{false};
    platform::TcpListener listener;
    std::uint16_t boundPort = 0;
    std::string endpoint;
    std::thread acceptThread;
    std::vector<std::thread> workers;
    std::mutex queueMutex;
    std::condition_variable queueCv;
    std::deque<platform::LocalSocket> queue;
    std::size_t activeConnections = 0;

    using Clock = std::chrono::steady_clock;

    static std::int64_t remainingMs(Clock::time_point deadline) {
        return std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now())
            .count();
    }

    std::string serviceEndpoint() const {
        if (!config.socketPath.empty()) return platform::pathToUtf8(config.socketPath);
        return normalizeHost(config.tcpHost) + ":" + std::to_string(config.tcpPort);
    }

    ClientOptions serviceClientOptions(Clock::time_point deadline) const {
        ClientOptions options;
        if (!config.socketPath.empty()) {
            options.socketPath = config.socketPath;
        } else {
            options.host = config.tcpHost;
            options.port = config.tcpPort;
        }
        // The service client uses this cap for both requests and responses.
        // Requests are small; responses (schema/docs) may approach the service
        // response cap, so use the larger limit here.
        options.maxMessageBytes = config.maxResponseBytes;
        const auto remaining = remainingMs(deadline);
        options.connectTimeoutMs = static_cast<std::uint32_t>(
            std::clamp<std::int64_t>(std::min<std::int64_t>(remaining, 2000), 1, 2000));
        constexpr std::int64_t kMaxTimeout =
            static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max());
        options.requestTimeoutMs = static_cast<std::uint32_t>(
            std::clamp<std::int64_t>(std::min<std::int64_t>(remaining, kMaxTimeout), 1,
                                     kMaxTimeout));
        return options;
    }

    void requestStop() {
        stopping.store(true, std::memory_order_release);
        queueCv.notify_all();
    }

    std::expected<void, ServiceError> bindLoopback() {
        const std::string host = normalizeHost(config.host);
        if (!isLoopbackHost(host)) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "non-loopback-bind",
                "the MCP HTTP endpoint only binds loopback addresses; got: " + config.host,
                json{{"host", config.host}}));
        }
        auto created = platform::TcpListener::listen(host, config.port);
        if (!created.has_value()) {
            return std::unexpected(makeError(kRpcInternalError, "socket-bind-failed",
                                             created.error().message,
                                             json{{"host", host}, {"port", config.port}}));
        }
        listener = std::move(*created);
        boundPort = listener.port();
        const bool ipv6 = host == "::1";
        endpoint = std::string("http://") + (ipv6 ? "[::1]" : host) + ":" +
                   std::to_string(boundPort) + "/mcp";
        return {};
    }

    bool readRequest(platform::LocalSocket& socket, std::string& raw, Clock::time_point deadline,
                     HttpError& error) {
        std::string buffer;
        while (true) {
            const auto headEnd = buffer.find("\r\n\r\n");
            if (headEnd != std::string::npos) {
                std::optional<std::size_t> contentLength;
                {
                    const std::string head = buffer.substr(0, headEnd);
                    std::istringstream lines(head);
                    std::string line;
                    while (std::getline(lines, line)) {
                        if (!line.empty() && line.back() == '\r') line.pop_back();
                        const auto colon = line.find(':');
                        if (colon == std::string::npos) continue;
                        if (toLower(trim(line.substr(0, colon))) != "content-length") continue;
                        try {
                            contentLength = static_cast<std::size_t>(
                                std::stoull(trim(line.substr(colon + 1))));
                        } catch (...) {
                            error = HttpError{400, "invalid Content-Length"};
                            return false;
                        }
                    }
                }
                if (contentLength.has_value() && *contentLength > config.maxBodyBytes) {
                    error = HttpError{413, "request body is too large"};
                    return false;
                }
                const std::size_t required =
                    headEnd + 4 + (contentLength.has_value() ? *contentLength : 0);
                if (buffer.size() >= required) {
                    raw = buffer.substr(0, required);
                    return true;
                }
            }
            if (headEnd == std::string::npos && buffer.size() > kMaxHeaderBytes) {
                error = HttpError{431, "request headers are too large"};
                return false;
            }
            if (buffer.size() > kMaxHeaderBytes + config.maxBodyBytes) {
                error = HttpError{413, "request is too large"};
                return false;
            }
            if (Clock::now() >= deadline) {
                error = HttpError{408, "request timeout"};
                return false;
            }
            auto ready = socket.waitReadable(200);
            if (!ready.has_value()) {
                error = HttpError{500, "socket poll failed"};
                return false;
            }
            if (!*ready) {
                if (stopping.load(std::memory_order_acquire)) {
                    error = HttpError{503, "server stopping"};
                    return false;
                }
                continue;
            }
            std::array<std::uint8_t, 4096> chunk{};
            auto received = socket.receive(chunk);
            if (!received.has_value()) {
                error = HttpError{500, "socket read failed"};
                return false;
            }
            if (*received == 0) {
                error = HttpError{0, "client closed"};
                return false;
            }
            buffer.append(reinterpret_cast<const char*>(chunk.data()), *received);
        }
    }

    std::unique_ptr<service::Client> authenticate(const HttpRequest& request,
                                                  Clock::time_point deadline,
                                                  std::string& errorCode,
                                                  std::string& errorMessage, int& status) {
        const auto* authorization = request.header("authorization");
        if (authorization == nullptr) return nullptr;
        const auto token = bearerToken(*authorization);
        if (!token.has_value()) {
            errorCode = "invalid-authorization";
            errorMessage = "Authorization must be 'Bearer <token>'";
            status = 401;
            return nullptr;
        }
        if (remainingMs(deadline) <= 0) {
            errorCode = "request-timeout";
            errorMessage = "request deadline exceeded";
            status = 408;
            return nullptr;
        }
        auto client = std::make_unique<service::Client>(serviceClientOptions(deadline));
        client->setRequestDeadline(deadline);
        auto connected = client->connect();
        if (!connected.has_value()) {
            if (remainingMs(deadline) <= 0) {
                errorCode = "request-timeout";
                errorMessage = "request deadline exceeded";
                status = 408;
            } else {
                errorCode = "service-unavailable";
                errorMessage = "cannot connect to voyabon-service";
                status = 503;
            }
            return nullptr;
        }
        auto hello = client->hello(*token, "voyabon-mcp-http", config.serverVersion);
        if (!hello.has_value()) {
            errorCode = hello.error().serviceCode;
            errorMessage = hello.error().message;
            if (hello.error().serviceCode == "request-timeout") {
                errorCode = "request-timeout";
                errorMessage = "request deadline exceeded";
                status = 408;
            } else {
                status = hello.error().code == kRpcUnauthorized ? 401 : 503;
            }
            return nullptr;
        }
        return client;
    }

    void handleClient(platform::LocalSocket socket) {
        (void)socket.setSendTimeout(5000);
        const auto deadline =
            Clock::now() +
            std::chrono::milliseconds(
                config.requestTimeoutMs == 0 ? kDefaultMcpHttpRequestTimeoutMs
                                             : config.requestTimeoutMs);

        std::string raw;
        HttpError readError;
        if (!readRequest(socket, raw, deadline, readError)) {
            if (readError.status == 0) return;
            sendResponse(socket, errorResponse(readError.status, nullptr, -32700,
                                           readError.message));
            return;
        }
        auto parsed = parseHttpRequest(raw, config.maxBodyBytes);
        if (!parsed.has_value()) {
            sendResponse(socket, errorResponse(parsed.error().status, nullptr, -32700,
                                           parsed.error().message));
            return;
        }
        const HttpRequest& request = *parsed;

        if (request.method != "POST") {
            sendResponse(socket, errorResponse(405, nullptr, -32600,
                                           "only POST is supported on the MCP endpoint"));
            return;
        }
        if (request.path != "/mcp") {
            sendResponse(socket, errorResponse(404, nullptr, -32601, "unknown MCP endpoint"));
            return;
        }
        if (const auto* origin = request.header("origin");
            origin != nullptr && !isAllowedOrigin(*origin)) {
            sendResponse(socket, errorResponse(403, nullptr, -32600,
                                           "Origin is not allowed"));
            return;
        }
        if (const auto* host = request.header("host"); host != nullptr && !isAllowedHost(*host)) {
            sendResponse(socket, errorResponse(403, nullptr, -32600, "Host is not allowed"));
            return;
        }
        if (const auto* accept = request.header("accept");
            accept != nullptr && accept->find("application/json") == std::string::npos &&
            accept->find("*/*") == std::string::npos) {
            sendResponse(socket, errorResponse(406, nullptr, -32600,
                                           "Accept must include application/json"));
            return;
        }
        if (const auto* contentType = request.header("content-type");
            contentType == nullptr ||
            contentType->find("application/json") == std::string::npos) {
            sendResponse(socket, errorResponse(415, nullptr, -32600,
                                           "Content-Type must be application/json"));
            return;
        }
        if (!request.hasContentLength) {
            sendResponse(socket, errorResponse(411, nullptr, -32600,
                                           "Content-Length is required"));
            return;
        }

        json bodyError;
        int bodyErrorCode = 0;
        auto message = readJsonBody(request.body, bodyError, bodyErrorCode);
        if (!message.has_value()) {
            sendResponse(socket, errorResponse(400, nullptr, bodyErrorCode,
                                           bodyError["error"]["message"].get<std::string>()));
            return;
        }

        const bool notification = !message->contains("id");
        if (notification) {
            auto notificationMethod = message->find("method");
            if (notificationMethod == message->end() || !notificationMethod->is_string()) {
                sendResponse(socket, errorResponse(400, nullptr, -32600,
                                               "notification requires a string 'method'"));
                return;
            }
            sendResponse(socket, HttpResponse{202, "Accepted", "", {}});
            return;
        }
        auto methodIt = message->find("method");
        if (methodIt == message->end() || !methodIt->is_string() ||
            methodIt->get<std::string>().empty()) {
            sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)), -32600,
                                           "'method' is required"));
            return;
        }
        const std::string method = methodIt->get<std::string>();
        if (method == "initialize") {
            sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)), -32600,
                                           "legacy initialize is not supported over HTTP; "
                                           "use the legacy stdio server"));
            return;
        }

        // Required modern headers and _meta agreement.
        const auto* protocolHeader = request.header("mcp-protocol-version");
        const auto* methodHeader = request.header("mcp-method");
        const auto* nameHeader = request.header("mcp-name");
        auto paramsIt = message->find("params");
        if (paramsIt == message->end() || !paramsIt->is_object()) {
            sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)), -32602,
                                           "modern requests require an object 'params'"));
            return;
        }
        auto metaIt = paramsIt->find("_meta");
        if (metaIt == paramsIt->end() || !metaIt->is_object()) {
            sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)), -32602,
                                           "modern requests require params._meta"));
            return;
        }
        const auto& meta = *metaIt;
        auto versionIt = meta.find("io.modelcontextprotocol/protocolVersion");
        if (versionIt == meta.end() || !versionIt->is_string()) {
            sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)), -32602,
                                           "_meta requires protocolVersion"));
            return;
        }
        auto capabilitiesIt = meta.find("io.modelcontextprotocol/clientCapabilities");
        if (capabilitiesIt == meta.end() || !capabilitiesIt->is_object()) {
            sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)), -32602,
                                           "_meta requires clientCapabilities"));
            return;
        }
        const std::string protocolVersion = versionIt->get<std::string>();
        if (protocolHeader == nullptr || *protocolHeader != protocolVersion) {
            sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)),
                                           kMcpHeaderMismatch,
                                           "MCP-Protocol-Version header does not match _meta"));
            return;
        }
        if (protocolVersion != mcp::kModernProtocolVersion) {
            sendResponse(socket, errorResponse(
                                 400, message->value("id", json(nullptr)), -32022,
                                 "Unsupported protocol version",
                                 json{{"supported", json::array({mcp::kModernProtocolVersion})},
                                      {"requested", protocolVersion}}));
            return;
        }
        if (methodHeader == nullptr || *methodHeader != method) {
            sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)),
                                           kMcpHeaderMismatch,
                                           "Mcp-Method header does not match the body"));
            return;
        }
        if (requiresMcpName(method)) {
            const std::string expected = expectedMcpName(*message);
            const auto decoded = nameHeader == nullptr
                                     ? std::nullopt
                                     : decodeHeaderValue(*nameHeader);
            if (!decoded.has_value() || *decoded != expected) {
                sendResponse(socket, errorResponse(400, message->value("id", json(nullptr)),
                                               kMcpHeaderMismatch,
                                               "Mcp-Name header does not match the body"));
                return;
            }
        }

        // Authentication. server/discover may run unauthenticated; every other
        // method requires a valid service token. A present-but-invalid token is
        // always rejected, even for discover.
        const bool hasAuthorization = request.header("authorization") != nullptr;
        std::string authCode;
        std::string authMessage;
        int authStatus = 401;
        auto client = authenticate(request, deadline, authCode, authMessage, authStatus);
        if (client == nullptr && hasAuthorization) {
            const int status = authStatus == 503 ? 503 : (authStatus == 408 ? 408 : 401);
            const int errorCode = status == 408 ? -32603
                                  : status == 503 ? kMcpUnavailable
                                                  : kMcpUnauthorized;
            sendResponse(socket, errorResponse(status, message->value("id", json(nullptr)),
                                           errorCode, authMessage,
                                           json{{"service_code", authCode}}));
            return;
        }
        if (client == nullptr && method != "server/discover") {
            if (authCode.empty()) {
                authCode = "missing-token";
                authMessage = "Authorization: Bearer <token> is required";
            }
            sendResponse(socket, errorResponse(401, message->value("id", json(nullptr)),
                                           kMcpUnauthorized, authMessage,
                                           json{{"service_code", authCode}}));
            return;
        }
        if (remainingMs(deadline) <= 0) {
            sendResponse(socket, errorResponse(408, message->value("id", json(nullptr)), -32603,
                                           "request deadline exceeded",
                                           json{{"service_code", "request-timeout"}}));
            return;
        }

        std::vector<Scope> scopes;
        if (client != nullptr) scopes = client->scopes();

        mcp::McpConfig mcpConfig;
        mcpConfig.allowWrite = true;
        mcpConfig.auditLogPath = "";  // the service audit log is authoritative
        mcpConfig.serverName = config.serverName;
        mcpConfig.serverVersion = config.serverVersion;
        mcpConfig.instructions =
            "Voyabon card project. Read voyabon://manifest, voyabon://docs/architecture, and "
            "voyabon://schema/card before authoring. Tools require read/write/simulate scopes; "
            "queued writes return approval_required and are not applied until an admin approves.";
        mcpConfig.modernToolFilter = [scopes](const mcp::ToolMetadata& metadata) {
            const mcp::ToolAccess access =
                metadata.permission == mcp::ToolPermission::Write ? mcp::ToolAccess::Write
                                                                  : metadata.access;
            switch (access) {
                case mcp::ToolAccess::Read: return hasScope(scopes, Scope::Read);
                case mcp::ToolAccess::Write: return hasScope(scopes, Scope::Write);
                case mcp::ToolAccess::Simulate: return hasScope(scopes, Scope::Simulate);
            }
            return false;
        };
        mcpConfig.modernCallFilter = [](const mcp::ToolMetadata&) { return true; };
        mcpConfig.modernMetadataTransform = [](mcp::ToolMetadata& metadata) {
            // The HTTP server is bound to one project; projectPath is
            // redundant on the modern surface (legacy stdio keeps it).
            if (!metadata.inputSchema.is_object()) return;
            if (auto properties = metadata.inputSchema.find("properties");
                properties != metadata.inputSchema.end() && properties->is_object()) {
                properties->erase("projectPath");
            }
            if (auto required = metadata.inputSchema.find("required");
                required != metadata.inputSchema.end() && required->is_array()) {
                nlohmann::json filtered = nlohmann::json::array();
                for (const auto& value : *required) {
                    if (value != "projectPath") filtered.push_back(value);
                }
                *required = std::move(filtered);
            }
        };

        BridgeContext bridge;
        bridge.client = client.get();
        bridge.projectPath = config.projectPath;
        bridge.docsRoot = config.docsRoot;
        bridge.examplesRoot = config.examplesRoot;
        bridge.scopes = scopes;
        bridge.serverVersion = config.serverVersion;
        bridge.hasService = client != nullptr;
        bridge.hasDocs = !config.docsRoot.empty();
        bridge.hasExamples = !config.examplesRoot.empty();

        mcp::McpServer server(mcpConfig);
        static const std::vector<mcp::ToolMetadata> catalog = [] {
            mcp::McpServer source(mcp::McpConfig{});
            mcp::registerDefaultTools(source);
            return source.toolCatalog();
        }();
        for (const auto& metadata : catalog) {
            const std::string toolName = metadata.name;
            server.addTool(metadata, [clientPtr = client.get(), project = config.projectPath,
                                      docsRoot = config.docsRoot, scopes = scopes,
                                      toolName](const json& args) {
                if (clientPtr == nullptr) {
                    throw mcp::ToolExecutionError("service is unavailable", "service-unavailable");
                }
                return callTool(*clientPtr, project, docsRoot, scopes, toolName, args);
            });
        }
        // Code mode (P5.6) is service-only: the standalone stdio server has no
        // token scopes or approval queue, so it does not expose execute.
        for (const auto& metadata : codeModeToolCatalog()) {
            const std::string toolName = metadata.name;
            server.addTool(metadata, [clientPtr = client.get(), toolName](const json& args) {
                if (clientPtr == nullptr) {
                    throw mcp::ToolExecutionError("service is unavailable", "service-unavailable");
                }
                if (toolName == "search") {
                    json params = json::object();
                    if (args.contains("query")) {
                        if (!args.at("query").is_string()) {
                            throw mcp::ToolExecutionError("'query' must be a string",
                                                          "invalid-params",
                                                          json{{"field", "query"}});
                        }
                        params["query"] = args.at("query");
                    }
                    if (args.contains("kinds")) params["kinds"] = args.at("kinds");
                    if (args.contains("limit")) params["limit"] = args.at("limit");
                    json result = callService(*clientPtr, "code.search", params);
                    result["valid"] = true;
                    result["tool"] = toolName;
                    return result;
                }
                if (!args.contains("script") || !args.at("script").is_string() ||
                    args.at("script").get<std::string>().empty()) {
                    throw mcp::ToolExecutionError("'script' is required (non-empty string)",
                                                  "invalid-params", json{{"field", "script"}});
                }
                json params{{"script", args.at("script")}};
                if (args.contains("maxCalls")) params["maxCalls"] = args.at("maxCalls");
                if (args.contains("timeoutMs")) params["timeoutMs"] = args.at("timeoutMs");
                if (args.contains("maxOutputBytes")) {
                    params["maxOutputBytes"] = args.at("maxOutputBytes");
                }
                json result = callService(*clientPtr, "code.execute", params);
                if (!result.value("ok", false)) {
                    const json error = result.value("error", json::object());
                    throw mcp::ToolExecutionError(
                        error.value("message", std::string("code-mode script failed")),
                        error.value("code", std::string("script-error")), result);
                }
                result["valid"] = true;
                result["tool"] = toolName;
                return result;
            });
        }
        registerTeachingSurface(server, bridge);

        auto response = server.handleMessage(*message);
        if (Clock::now() >= deadline) {
            sendResponse(socket, errorResponse(408, message->value("id", json(nullptr)), -32603,
                                           "request deadline exceeded",
                                           json{{"service_code", "request-timeout"}}));
            return;
        }
        if (!response.has_value()) {
            sendResponse(socket, HttpResponse{202, "Accepted", "", {{"Allow", "POST"}}});
            return;
        }
        if (response->contains("error")) {
            const int code = response->at("error").value("code", -32603);
            int status = 200;
            if (code == kMcpHeaderMismatch || code == -32021 || code == -32022 ||
                code == -32600 || code == -32602) {
                status = 400;
            } else if (code == -32601) {
                status = 404;
            } else if (code == kMcpForbidden) {
                status = 403;
            } else if (code == -32603) {
                status = 500;
            }
            sendResponse(socket, jsonResponse(status, *response));
            return;
        }
        const std::string dump = response->dump();
        if (dump.size() > config.maxResponseBytes) {
            sendResponse(socket, errorResponse(500, message->value("id", json(nullptr)),
                                           -32603, "response exceeds the maximum size"));
            return;
        }
        sendResponse(socket, jsonResponse(200, *response));
    }

    void workerLoop() {
        while (true) {
            platform::LocalSocket socket;
            {
                std::unique_lock lock(queueMutex);
                queueCv.wait(lock, [this] {
                    return stopping.load(std::memory_order_acquire) || !queue.empty();
                });
                if (stopping.load(std::memory_order_acquire)) break;
                socket = std::move(queue.front());
                queue.pop_front();
            }
            try {
                handleClient(std::move(socket));
            } catch (...) {
            }
            std::lock_guard lock(queueMutex);
            if (activeConnections > 0) --activeConnections;
        }
    }

    void acceptLoop() {
        while (!stopping.load(std::memory_order_acquire)) {
            if (!listener.valid()) break;
            auto ready = listener.waitReadable(200);
            if (!ready.has_value()) break;
            if (!*ready) continue;
            auto accepted = listener.accept();
            if (!accepted.has_value()) {
                if (stopping.load(std::memory_order_acquire)) break;
                continue;
            }
            {
                std::lock_guard lock(queueMutex);
                if (stopping.load(std::memory_order_acquire)) {
                    accepted->close();
                    continue;
                }
                if (activeConnections >= config.maxConnections) {
                    accepted->close();
                    continue;
                }
                ++activeConnections;
                queue.push_back(std::move(*accepted));
            }
            queueCv.notify_one();
        }
    }

    void stopWorkers() {
        {
            std::lock_guard lock(queueMutex);
            while (!queue.empty()) {
                queue.front().close();
                queue.pop_front();
                if (activeConnections > 0) --activeConnections;
            }
        }
        queueCv.notify_all();
        for (auto& worker : workers) {
            if (worker.joinable()) worker.join();
        }
        workers.clear();
    }
};

McpHttpServer::McpHttpServer(McpHttpConfig config)
    : impl_(std::make_unique<Impl>(std::move(config))) {}

McpHttpServer::~McpHttpServer() { stop(); }

std::expected<void, ServiceError> McpHttpServer::start() {
    if (impl_->listener.valid()) return {};
    impl_->stopping.store(false);
    auto bound = impl_->bindLoopback();
    if (!bound.has_value()) return bound;
    const std::size_t maxWorkers = std::max<std::size_t>(1, impl_->config.workers);
    const std::size_t workerCount =
        std::min(maxWorkers, std::max<std::size_t>(1, impl_->config.maxConnections));
    try {
        impl_->workers.reserve(workerCount);
        for (std::size_t i = 0; i < workerCount; ++i) {
            impl_->workers.emplace_back([impl = impl_.get()] { impl->workerLoop(); });
        }
        impl_->acceptThread = std::thread([impl = impl_.get()] { impl->acceptLoop(); });
    } catch (const std::system_error& error) {
        impl_->requestStop();
        impl_->stopWorkers();
        if (impl_->acceptThread.joinable()) impl_->acceptThread.join();
        impl_->listener.close();
        return std::unexpected(makeError(
            kRpcInternalError, "thread-start-failed",
            std::string("cannot start the MCP HTTP thread: ") + error.what()));
    }
    return {};
}

void McpHttpServer::stop() {
    if (!impl_) return;
    impl_->requestStop();
    if (impl_->acceptThread.joinable()) impl_->acceptThread.join();
    impl_->listener.close();
    impl_->stopWorkers();
}

bool McpHttpServer::running() const {
    return impl_ && impl_->listener.valid() &&
           !impl_->stopping.load(std::memory_order_acquire);
}

std::uint16_t McpHttpServer::port() const { return impl_ ? impl_->boundPort : 0; }

std::string McpHttpServer::endpoint() const { return impl_ ? impl_->endpoint : std::string{}; }

}  // namespace voyabon::service::detail

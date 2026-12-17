// voyabon-mcp - MCP server core.
// JSON-RPC framing + dual-era lifecycle (legacy 2025-06-18 and modern
// 2026-07-28) + security harness + audit logging.
#include "voyabon/mcp.hpp"

#include <algorithm>
#include <expected>
#include <fstream>
#include <sstream>

namespace voyabon::mcp {

// --- AuditLogger --------------------------------------------------------------
// Append-only JSONL audit log. One line per tool call, allowed or denied, with a
// deterministic per-session sequence number. No timestamps: the log is a stable,
// reproducible artifact of the session, not a wall-clock stream.
struct McpServer::AuditLogger {
    explicit AuditLogger(const std::string& path) : path_(path) {
        if (path_.empty()) return;  // logging disabled
        // Truncate-then-write, not app|trunc: combining those two modes makes
        // open() fail on Linux. The log is truncated per server launch (fresh
        // session), then closed immediately: each record appends and closes so
        // Windows can remove the project directory while the server is alive.
        std::ofstream truncate(path_, std::ios::out | std::ios::trunc | std::ios::binary);
        if (!truncate.is_open()) {
            throw std::runtime_error("cannot open MCP audit log: " + path_);
        }
    }

    void record(const std::string& tool, ToolPermission permission, bool allowed,
                const std::string& reason, bool ok) {
        if (path_.empty()) return;
        ++seq_;
        nlohmann::json entry{
            {"seq", seq_},
            {"tool", tool},
            {"permission", permission == ToolPermission::Read ? "read" : "write"},
            {"decision", allowed ? "allowed" : "denied"},
            {"reason", reason},
            {"result_ok", ok},
        };
        std::ofstream out(path_, std::ios::out | std::ios::app | std::ios::binary);
        if (!out.is_open()) return;
        out << entry.dump() << '\n';
        out.flush();
    }

    std::string path_;
    std::uint64_t seq_ = 0;
};

namespace {

// Standard JSON-RPC 2.0 error codes.
constexpr int kParseError = -32700;
constexpr int kInvalidRequest = -32600;
constexpr int kMethodNotFound = -32601;
constexpr int kInvalidParams = -32602;
constexpr int kInternalError = -32603;

// MCP-defined modern error codes and local implementation codes.
constexpr int kUnsupportedProtocolVersion = -32022;  // reserved by MCP
constexpr int kMcpForbidden = -33002;                // local, outside reserved range

struct PageRequest {
    std::size_t offset = 0;
    std::size_t limit = 100;
};

std::expected<PageRequest, std::string> parsePage(const nlohmann::json& params,
                                                  std::size_t limit) {
    PageRequest page;
    page.limit = limit;
    if (!params.is_object()) return page;
    auto cursorIt = params.find("cursor");
    if (cursorIt == params.end() || cursorIt->is_null()) return page;
    if (!cursorIt->is_string()) return std::unexpected("'cursor' must be a string");
    const std::string cursor = cursorIt->get<std::string>();
    constexpr const char* prefix = "offset:";
    if (cursor.rfind(prefix, 0) != 0) {
        return std::unexpected("invalid cursor; expected 'offset:<n>'");
    }
    const std::string number = cursor.substr(std::string(prefix).size());
    if (number.empty() ||
        !std::all_of(number.begin(), number.end(),
                     [](unsigned char c) { return c >= '0' && c <= '9'; })) {
        return std::unexpected("invalid cursor offset");
    }
    try {
        page.offset = static_cast<std::size_t>(std::stoull(number));
    } catch (...) {
        return std::unexpected("invalid cursor offset");
    }
    return page;
}

std::optional<std::string> nextCursor(const PageRequest& page, std::size_t total) {
    if (page.offset >= total) return std::nullopt;
    const std::size_t next = page.offset + page.limit;
    if (next >= total) return std::nullopt;
    return "offset:" + std::to_string(next);
}

bool matchesTemplate(const std::string& pattern, const std::string& uri) {
    std::size_t patternPos = 0;
    std::size_t uriPos = 0;
    while (patternPos < pattern.size()) {
        const std::size_t patternSlash = pattern.find('/', patternPos);
        const std::size_t uriSlash = uri.find('/', uriPos);
        const std::string patternSegment =
            pattern.substr(patternPos, patternSlash == std::string::npos
                                           ? std::string::npos
                                           : patternSlash - patternPos);
        const std::string uriSegment =
            uri.substr(uriPos, uriSlash == std::string::npos ? std::string::npos
                                                             : uriSlash - uriPos);
        const bool parameter = patternSegment.size() >= 2 && patternSegment.front() == '{' &&
                               patternSegment.back() == '}';
        if (parameter) {
            if (uriSegment.empty()) return false;
        } else if (patternSegment != uriSegment) {
            return false;
        }
        if (patternSlash == std::string::npos || uriSlash == std::string::npos) {
            return patternSlash == std::string::npos && uriSlash == std::string::npos;
        }
        patternPos = patternSlash + 1;
        uriPos = uriSlash + 1;
    }
    return uriPos == uri.size();
}

nlohmann::json resourceEntry(const ResourceMetadata& metadata) {
    nlohmann::json entry{{"uri", metadata.uri}, {"name", metadata.name}};
    if (!metadata.title.empty()) entry["title"] = metadata.title;
    if (!metadata.description.empty()) entry["description"] = metadata.description;
    if (!metadata.mimeType.empty()) entry["mimeType"] = metadata.mimeType;
    if (metadata.annotations.is_object() && !metadata.annotations.empty()) {
        entry["annotations"] = metadata.annotations;
    }
    return entry;
}

nlohmann::json resourceTemplateEntry(const ResourceTemplateMetadata& metadata) {
    nlohmann::json entry{{"uriTemplate", metadata.uriTemplate}, {"name", metadata.name}};
    if (!metadata.title.empty()) entry["title"] = metadata.title;
    if (!metadata.description.empty()) entry["description"] = metadata.description;
    if (!metadata.mimeType.empty()) entry["mimeType"] = metadata.mimeType;
    if (metadata.annotations.is_object() && !metadata.annotations.empty()) {
        entry["annotations"] = metadata.annotations;
    }
    return entry;
}

}  // namespace

// --- McpServer --------------------------------------------------------------

McpServer::McpServer(McpConfig config) : config_(std::move(config)) {
    if (!config_.auditLogPath.empty()) {
        audit_ = std::make_unique<AuditLogger>(config_.auditLogPath);  // throws on failure
    }
}

McpServer::~McpServer() = default;

void McpServer::addTool(ToolMetadata metadata, ToolHandler handler) {
    for (const auto& existing : tools_) {
        if (existing.metadata.name == metadata.name) {
            throw std::invalid_argument("duplicate tool name: " + metadata.name);
        }
    }
    tools_.push_back({std::move(metadata), std::move(handler)});
}

void McpServer::addResource(ResourceMetadata metadata, ResourceHandler handler) {
    for (const auto& existing : resources_) {
        if (existing.metadata.uri == metadata.uri) {
            throw std::invalid_argument("duplicate resource uri: " + metadata.uri);
        }
    }
    resources_.push_back({std::move(metadata), std::move(handler)});
}

void McpServer::addResourceTemplate(ResourceTemplateMetadata metadata,
                                    ResourceHandler handler) {
    for (const auto& existing : resourceTemplates_) {
        if (existing.metadata.uriTemplate == metadata.uriTemplate) {
            throw std::invalid_argument("duplicate resource template: " +
                                        metadata.uriTemplate);
        }
    }
    resourceTemplates_.push_back({std::move(metadata), std::move(handler)});
}

void McpServer::addPrompt(PromptMetadata metadata, PromptHandler handler) {
    for (const auto& existing : prompts_) {
        if (existing.metadata.name == metadata.name) {
            throw std::invalid_argument("duplicate prompt name: " + metadata.name);
        }
    }
    prompts_.push_back({std::move(metadata), std::move(handler)});
}

std::vector<ToolMetadata> McpServer::toolCatalog() const {
    std::vector<ToolMetadata> catalog;
    catalog.reserve(tools_.size());
    for (const auto& tool : tools_) catalog.push_back(tool.metadata);
    return catalog;
}

bool McpServer::isAllowed(const RegisteredTool& tool) const {
    if (tool.metadata.permission == ToolPermission::Write && !config_.allowWrite) {
        return false;
    }
    if (!config_.allowedTools.empty()) {
        const auto& allowed = config_.allowedTools;
        return std::find(allowed.begin(), allowed.end(), tool.metadata.name) != allowed.end();
    }
    return true;
}

bool McpServer::isModernToolAllowed(const RegisteredTool& tool, bool forCall) const {
    if (forCall) {
        if (config_.modernCallFilter) return config_.modernCallFilter(tool.metadata);
        if (config_.modernToolFilter) return config_.modernToolFilter(tool.metadata);
        return isAllowed(tool);
    }
    if (config_.modernToolFilter) return config_.modernToolFilter(tool.metadata);
    return isAllowed(tool);
}

nlohmann::json McpServer::successResponse(const nlohmann::json& id,
                                          const nlohmann::json& result) const {
    nlohmann::json response{{"jsonrpc", "2.0"}, {"id", id}, {"result", result}};
    return response;
}

nlohmann::json McpServer::errorResponse(const nlohmann::json& id, int code,
                                        const std::string& message) const {
    nlohmann::json response{
        {"jsonrpc", "2.0"},
        {"id", id.is_null() ? nlohmann::json(nullptr) : id},
        {"error", nlohmann::json{{"code", code}, {"message", message}}},
    };
    return response;
}

nlohmann::json McpServer::toolErrorResponse(const nlohmann::json& id,
                                            const std::string& message) const {
    // Tool-level failure: a tools/call result with isError=true (the spec's
    // sanctioned way to report execution failures), never a transport error.
    nlohmann::json response = successResponse(
        id,
        nlohmann::json{{"content", nlohmann::json::array({{{"type", "text"}, {"text", message}}})},
                       {"isError", true}});
    return response;
}

// --- Legacy 2025-06-18 dispatch ---------------------------------------------

nlohmann::json McpServer::handleToolsList(const nlohmann::json& id) {
    nlohmann::json list = nlohmann::json::array();
    for (const auto& tool : tools_) {
        if (!isAllowed(tool)) continue;  // don't advertise unusable tools
        nlohmann::json entry{{"name", tool.metadata.name}};
        if (!tool.metadata.title.empty()) entry["title"] = tool.metadata.title;
        if (!tool.metadata.description.empty()) entry["description"] = tool.metadata.description;
        if (!tool.metadata.inputSchema.empty()) entry["inputSchema"] = tool.metadata.inputSchema;
        list.push_back(entry);
    }
    return successResponse(id, nlohmann::json{{"tools", list}});
}

nlohmann::json McpServer::handleToolsCall(const nlohmann::json& id,
                                          const nlohmann::json& params) {
    if (!params.is_object()) {
        return errorResponse(id, kInvalidParams, "'params' must be an object");
    }

    auto nameIt = params.find("name");
    if (nameIt == params.end() || !nameIt->is_string() || nameIt->get<std::string>().empty()) {
        return errorResponse(id, kInvalidParams, "'params.name' is required (string)");
    }
    const std::string& toolName = nameIt->get<std::string>();

    auto arguments = params.value("arguments", nlohmann::json({}));
    if (!arguments.is_object()) {
        return errorResponse(id, kInvalidParams, "'params.arguments' must be an object");
    }

    const RegisteredTool* found = nullptr;
    for (const auto& tool : tools_) {
        if (tool.metadata.name == toolName) {
            found = &tool;
            break;
        }
    }

    if (found == nullptr) {
        std::string reason = "unknown tool: " + toolName;
        if (audit_)
            audit_->record(toolName, ToolPermission::Read, /*allowed=*/false, reason, /*ok=*/false);
        return toolErrorResponse(id, reason);
    }

    if (!isAllowed(*found)) {
        std::string reason;
        if (found->metadata.permission == ToolPermission::Write && !config_.allowWrite) {
            reason = "write permission denied: server was launched without write access "
                     "(start it with --allow-write)";
        } else {
            reason = "tool not on the server allowlist: " + toolName;
        }
        if (audit_)
            audit_->record(found->metadata.name, found->metadata.permission,
                           /*allowed=*/false, reason, /*ok=*/false);
        return toolErrorResponse(id, reason);
    }

    try {
        auto result = found->handler(arguments);
        if (audit_)
            audit_->record(found->metadata.name, found->metadata.permission,
                           /*allowed=*/true, /*reason=*/"", /*ok=*/true);
        // The canonical machine-readable payload is the JSON string in the
        // text content block.
        nlohmann::json response = successResponse(
            id, nlohmann::json{{"content", nlohmann::json::array(
                                               {{{"type", "text"}, {"text", result.dump()}}})},
                               {"isError", false}});
        return response;
    } catch (const ToolExecutionError& e) {
        if (audit_)
            audit_->record(found->metadata.name, found->metadata.permission,
                           /*allowed=*/true, e.message_, /*ok=*/false);
        return toolErrorResponse(id, e.message_);
    } catch (const std::exception&) {
        // Keep the client-facing result generic: exception messages can carry
        // internal state (paths, file contents) that should never leave the
        // server. The audit log records the same reason, and the audit detail
        // is the only channel that must never leak beyond the log file.
        if (audit_)
            audit_->record(found->metadata.name, found->metadata.permission,
                           /*allowed=*/true, "internal error", /*ok=*/false);
        return toolErrorResponse(id, "internal error");
    }
}

std::optional<nlohmann::json> McpServer::handleLegacyMessage(const nlohmann::json& message) {
    const std::string& method = message["method"].get<std::string>();
    const auto& id = message["id"];

    if (method == "initialize") {
        initialized_ = true;
        nlohmann::json result{
            {"protocolVersion", config_.protocolVersion},
            {"capabilities", nlohmann::json{{"tools", nlohmann::json{{"listChanged", false}}}}},
            {"serverInfo",
             nlohmann::json{{"name", config_.serverName}, {"version", config_.serverVersion}}},
        };
        return successResponse(id, result);
    }

    if (method == "ping") {
        // Pings are allowed before initialization (spec).
        return successResponse(id, nlohmann::json({}));
    }

    if (!initialized_) {
        return errorResponse(id, kInvalidRequest, "server not initialized: send initialize first");
    }

    if (method == "tools/list") {
        return handleToolsList(id);
    }
    if (method == "tools/call") {
        auto params = message.value("params", nlohmann::json({}));
        return handleToolsCall(id, params);
    }

    return errorResponse(id, kMethodNotFound, "method not found: " + method);
}

// --- Modern 2026-07-28 dispatch ---------------------------------------------

nlohmann::json McpServer::modernErrorResponse(const nlohmann::json& id, int code,
                                              const std::string& message,
                                              const nlohmann::json& data) const {
    nlohmann::json error{{"code", code}, {"message", message}};
    if (data.is_object() && !data.empty()) error["data"] = data;
    return nlohmann::json{{"jsonrpc", "2.0"}, {"id", id}, {"error", error}};
}

nlohmann::json McpServer::modernResult(const nlohmann::json& id,
                                       nlohmann::json result) const {
    result["resultType"] = "complete";
    if (!result.contains("_meta") || !result["_meta"].is_object()) {
        result["_meta"] = nlohmann::json::object();
    }
    result["_meta"]["io.modelcontextprotocol/serverInfo"] =
        nlohmann::json{{"name", config_.serverName}, {"version", config_.serverVersion}};
    return successResponse(id, result);
}

nlohmann::json McpServer::modernDiscover(const nlohmann::json& id) {
    nlohmann::json capabilities{
        {"tools", nlohmann::json{{"listChanged", false}}},
    };
    if (!resources_.empty() || !resourceTemplates_.empty()) {
        capabilities["resources"] =
            nlohmann::json{{"listChanged", false}, {"subscribe", false}};
    }
    if (!prompts_.empty()) {
        capabilities["prompts"] = nlohmann::json{{"listChanged", false}};
    }
    nlohmann::json result{
        {"supportedVersions", nlohmann::json::array({config_.modernProtocolVersion})},
        {"capabilities", std::move(capabilities)},
        {"ttlMs", 60'000},
        {"cacheScope", "public"},
    };
    if (!config_.instructions.empty()) result["instructions"] = config_.instructions;
    return modernResult(id, std::move(result));
}

nlohmann::json McpServer::modernToolsList(const nlohmann::json& id,
                                          const nlohmann::json& params) {
    auto page = parsePage(params, 100);
    if (!page.has_value()) return modernErrorResponse(id, kInvalidParams, page.error());

    std::vector<const RegisteredTool*> usable;
    for (const auto& tool : tools_) {
        if (isModernToolAllowed(tool, /*forCall=*/false)) usable.push_back(&tool);
    }
    std::sort(usable.begin(), usable.end(), [](const RegisteredTool* left,
                                               const RegisteredTool* right) {
        return left->metadata.name < right->metadata.name;
    });

    nlohmann::json list = nlohmann::json::array();
    const std::size_t end = std::min(usable.size(), page->offset + page->limit);
    for (std::size_t i = page->offset; i < end; ++i) {
        ToolMetadata metadata = usable[i]->metadata;
        if (config_.modernMetadataTransform) config_.modernMetadataTransform(metadata);
        nlohmann::json entry{{"name", metadata.name}};
        if (!metadata.title.empty()) entry["title"] = metadata.title;
        if (!metadata.description.empty()) entry["description"] = metadata.description;
        entry["inputSchema"] = metadata.inputSchema.is_object()
                                   ? metadata.inputSchema
                                   : nlohmann::json{{"type", "object"}};
        list.push_back(std::move(entry));
    }

    nlohmann::json result{{"tools", std::move(list)},
                          {"ttlMs", 60'000},
                          {"cacheScope", "private"}};
    if (auto cursor = nextCursor(*page, usable.size()); cursor.has_value()) {
        result["nextCursor"] = *cursor;
    }
    return modernResult(id, std::move(result));
}

nlohmann::json McpServer::modernToolsCall(const nlohmann::json& id,
                                          const nlohmann::json& params) {
    if (!params.is_object()) {
        return modernErrorResponse(id, kInvalidParams, "'params' must be an object");
    }
    auto nameIt = params.find("name");
    if (nameIt == params.end() || !nameIt->is_string() || nameIt->get<std::string>().empty()) {
        return modernErrorResponse(id, kInvalidParams, "'params.name' is required (string)");
    }
    const std::string toolName = nameIt->get<std::string>();
    auto arguments = params.value("arguments", nlohmann::json::object());
    if (!arguments.is_object()) {
        return modernErrorResponse(id, kInvalidParams,
                                   "'params.arguments' must be an object");
    }

    const RegisteredTool* found = nullptr;
    for (const auto& tool : tools_) {
        if (tool.metadata.name == toolName) {
            found = &tool;
            break;
        }
    }
    if (found == nullptr) {
        return modernErrorResponse(id, kInvalidParams, "unknown tool: " + toolName,
                                   nlohmann::json{{"tool", toolName}});
    }
    if (!isModernToolAllowed(*found, /*forCall=*/true)) {
        const std::string reason = "tool is not permitted for this caller: " + toolName;
        if (audit_)
            audit_->record(found->metadata.name, found->metadata.permission,
                           /*allowed=*/false, reason, /*ok=*/false);
        return modernErrorResponse(id, kMcpForbidden, reason,
                                   nlohmann::json{{"tool", toolName}});
    }

    auto buildErrorResult = [](const nlohmann::json& structured, const std::string& text) {
        return nlohmann::json{
            {"content", nlohmann::json::array({{{"type", "text"}, {"text", text}}})},
            {"isError", true},
            {"structuredContent", structured},
        };
    };

    try {
        auto result = found->handler(arguments);
        if (audit_)
            audit_->record(found->metadata.name, found->metadata.permission,
                           /*allowed=*/true, /*reason=*/"", /*ok=*/true);
        nlohmann::json toolResult{
            {"content",
             nlohmann::json::array({{{"type", "text"}, {"text", result.dump()}}})},
            {"isError", false},
            {"structuredContent", result},
        };
        return modernResult(id, std::move(toolResult));
    } catch (const ToolExecutionError& e) {
        if (audit_)
            audit_->record(found->metadata.name, found->metadata.permission,
                           /*allowed=*/true, e.message_, /*ok=*/false);
        nlohmann::json structured{{"error", nlohmann::json{{"message", e.message_}}}};
        if (!e.code_.empty()) structured["error"]["code"] = e.code_;
        if (e.data_.is_object() && !e.data_.empty()) structured["error"]["data"] = e.data_;
        return modernResult(id, buildErrorResult(structured, e.message_));
    } catch (const std::exception&) {
        if (audit_)
            audit_->record(found->metadata.name, found->metadata.permission,
                           /*allowed=*/true, "internal error", /*ok=*/false);
        return modernResult(
            id, buildErrorResult(nlohmann::json{{"error", {{"message", "internal error"}}}},
                                 "internal error"));
    }
}

nlohmann::json McpServer::modernResourcesList(const nlohmann::json& id,
                                              const nlohmann::json& params) {
    auto page = parsePage(params, 100);
    if (!page.has_value()) return modernErrorResponse(id, kInvalidParams, page.error());

    std::vector<const RegisteredResource*> sorted;
    sorted.reserve(resources_.size());
    for (const auto& resource : resources_) sorted.push_back(&resource);
    std::sort(sorted.begin(), sorted.end(), [](const RegisteredResource* left,
                                               const RegisteredResource* right) {
        return left->metadata.uri < right->metadata.uri;
    });

    nlohmann::json list = nlohmann::json::array();
    const std::size_t end = std::min(sorted.size(), page->offset + page->limit);
    for (std::size_t i = page->offset; i < end; ++i) {
        list.push_back(resourceEntry(sorted[i]->metadata));
    }
    nlohmann::json result{{"resources", std::move(list)},
                          {"ttlMs", 0},
                          {"cacheScope", "private"}};
    if (auto cursor = nextCursor(*page, sorted.size()); cursor.has_value()) {
        result["nextCursor"] = *cursor;
    }
    return modernResult(id, std::move(result));
}

nlohmann::json McpServer::modernResourceTemplatesList(const nlohmann::json& id,
                                                      const nlohmann::json& params) {
    auto page = parsePage(params, 100);
    if (!page.has_value()) return modernErrorResponse(id, kInvalidParams, page.error());

    std::vector<const RegisteredResourceTemplate*> sorted;
    sorted.reserve(resourceTemplates_.size());
    for (const auto& resourceTemplate : resourceTemplates_) sorted.push_back(&resourceTemplate);
    std::sort(sorted.begin(), sorted.end(),
              [](const RegisteredResourceTemplate* left, const RegisteredResourceTemplate* right) {
                  return left->metadata.uriTemplate < right->metadata.uriTemplate;
              });

    nlohmann::json list = nlohmann::json::array();
    const std::size_t end = std::min(sorted.size(), page->offset + page->limit);
    for (std::size_t i = page->offset; i < end; ++i) {
        list.push_back(resourceTemplateEntry(sorted[i]->metadata));
    }
    nlohmann::json result{{"resourceTemplates", std::move(list)},
                          {"ttlMs", 60'000},
                          {"cacheScope", "private"}};
    if (auto cursor = nextCursor(*page, sorted.size()); cursor.has_value()) {
        result["nextCursor"] = *cursor;
    }
    return modernResult(id, std::move(result));
}

nlohmann::json McpServer::modernResourcesRead(const nlohmann::json& id,
                                              const nlohmann::json& params) {
    if (!params.is_object()) {
        return modernErrorResponse(id, kInvalidParams, "'params' must be an object");
    }
    auto uriIt = params.find("uri");
    if (uriIt == params.end() || !uriIt->is_string() || uriIt->get<std::string>().empty()) {
        return modernErrorResponse(id, kInvalidParams, "'params.uri' is required (string)");
    }
    const std::string uri = uriIt->get<std::string>();

    const ResourceHandler* handler = nullptr;
    for (const auto& resource : resources_) {
        if (resource.metadata.uri == uri) {
            handler = &resource.handler;
            break;
        }
    }
    if (handler == nullptr) {
        for (const auto& resourceTemplate : resourceTemplates_) {
            if (matchesTemplate(resourceTemplate.metadata.uriTemplate, uri)) {
                handler = &resourceTemplate.handler;
                break;
            }
        }
    }
    if (handler == nullptr) {
        return modernErrorResponse(id, kInvalidParams, "resource not found: " + uri,
                                   nlohmann::json{{"uri", uri}});
    }

    try {
        auto contents = (*handler)(uri);
        if (contents.empty()) {
            return modernErrorResponse(id, kInvalidParams, "resource not found: " + uri,
                                       nlohmann::json{{"uri", uri}});
        }
        nlohmann::json array = nlohmann::json::array();
        for (const auto& content : contents) {
            nlohmann::json entry{{"uri", content.uri.empty() ? uri : content.uri},
                                 {"mimeType", content.mimeType}};
            if (!content.blob.empty()) {
                entry["blob"] = content.blob;
            } else {
                entry["text"] = content.text;
            }
            array.push_back(std::move(entry));
        }
        return modernResult(
            id, nlohmann::json{{"contents", std::move(array)},
                               {"ttlMs", 0},
                               {"cacheScope", "private"}});
    } catch (const NotFoundError& e) {
        return modernErrorResponse(id, kInvalidParams, e.message_,
                                   nlohmann::json{{"uri", uri}});
    } catch (const ToolExecutionError& e) {
        return modernErrorResponse(id, kInvalidParams, e.message_,
                                   nlohmann::json{{"uri", uri}});
    } catch (const std::exception&) {
        return modernErrorResponse(id, kInternalError, "internal error",
                                   nlohmann::json{{"uri", uri}});
    }
}

nlohmann::json McpServer::modernPromptsList(const nlohmann::json& id,
                                            const nlohmann::json& params) {
    auto page = parsePage(params, 100);
    if (!page.has_value()) return modernErrorResponse(id, kInvalidParams, page.error());

    std::vector<const RegisteredPrompt*> sorted;
    sorted.reserve(prompts_.size());
    for (const auto& prompt : prompts_) sorted.push_back(&prompt);
    std::sort(sorted.begin(), sorted.end(),
              [](const RegisteredPrompt* left, const RegisteredPrompt* right) {
                  return left->metadata.name < right->metadata.name;
              });

    nlohmann::json list = nlohmann::json::array();
    const std::size_t end = std::min(sorted.size(), page->offset + page->limit);
    for (std::size_t i = page->offset; i < end; ++i) {
        const auto& metadata = sorted[i]->metadata;
        nlohmann::json entry{{"name", metadata.name}};
        if (!metadata.title.empty()) entry["title"] = metadata.title;
        if (!metadata.description.empty()) entry["description"] = metadata.description;
        if (!metadata.arguments.empty()) {
            nlohmann::json arguments = nlohmann::json::array();
            for (const auto& argument : metadata.arguments) {
                nlohmann::json item{{"name", argument.name}, {"required", argument.required}};
                if (!argument.description.empty()) item["description"] = argument.description;
                arguments.push_back(std::move(item));
            }
            entry["arguments"] = std::move(arguments);
        }
        list.push_back(std::move(entry));
    }
    nlohmann::json result{{"prompts", std::move(list)},
                          {"ttlMs", 300'000},
                          {"cacheScope", "public"}};
    if (auto cursor = nextCursor(*page, sorted.size()); cursor.has_value()) {
        result["nextCursor"] = *cursor;
    }
    return modernResult(id, std::move(result));
}

nlohmann::json McpServer::modernPromptsGet(const nlohmann::json& id,
                                           const nlohmann::json& params) {
    if (!params.is_object()) {
        return modernErrorResponse(id, kInvalidParams, "'params' must be an object");
    }
    auto nameIt = params.find("name");
    if (nameIt == params.end() || !nameIt->is_string() || nameIt->get<std::string>().empty()) {
        return modernErrorResponse(id, kInvalidParams, "'params.name' is required (string)");
    }
    const std::string name = nameIt->get<std::string>();
    auto arguments = params.value("arguments", nlohmann::json::object());
    if (!arguments.is_object()) {
        return modernErrorResponse(id, kInvalidParams,
                                   "'params.arguments' must be an object");
    }

    const RegisteredPrompt* found = nullptr;
    for (const auto& prompt : prompts_) {
        if (prompt.metadata.name == name) {
            found = &prompt;
            break;
        }
    }
    if (found == nullptr) {
        return modernErrorResponse(id, kInvalidParams, "unknown prompt: " + name,
                                   nlohmann::json{{"prompt", name}});
    }

    for (const auto& argument : found->metadata.arguments) {
        auto valueIt = arguments.find(argument.name);
        if (argument.required && valueIt == arguments.end()) {
            return modernErrorResponse(
                id, kInvalidParams, "missing required prompt argument: " + argument.name,
                nlohmann::json{{"prompt", name}, {"argument", argument.name}});
        }
        if (valueIt != arguments.end() && !valueIt->is_string()) {
            return modernErrorResponse(
                id, kInvalidParams,
                "prompt argument must be a string: " + argument.name,
                nlohmann::json{{"prompt", name}, {"argument", argument.name}});
        }
    }
    for (auto it = arguments.begin(); it != arguments.end(); ++it) {
        const bool known = std::any_of(
            found->metadata.arguments.begin(), found->metadata.arguments.end(),
            [&](const PromptArgument& argument) { return argument.name == it.key(); });
        if (!known) {
            return modernErrorResponse(
                id, kInvalidParams, "unknown prompt argument: " + it.key(),
                nlohmann::json{{"prompt", name}, {"argument", it.key()}});
        }
    }

    try {
        auto prompt = found->handler(arguments);
        if (!prompt.is_object()) {
            return modernErrorResponse(id, kInternalError,
                                       "prompt handler returned a non-object");
        }
        return modernResult(id, std::move(prompt));
    } catch (const ToolExecutionError& e) {
        return modernErrorResponse(id, kInvalidParams, e.message_,
                                   nlohmann::json{{"prompt", name}});
    } catch (const std::exception&) {
        return modernErrorResponse(id, kInternalError, "internal error",
                                   nlohmann::json{{"prompt", name}});
    }
}

std::optional<nlohmann::json> McpServer::handleModernMessage(const nlohmann::json& message) {
    const std::string& method = message["method"].get<std::string>();
    const auto& id = message["id"];

    auto paramsIt = message.find("params");
    if (paramsIt == message.end() || !paramsIt->is_object()) {
        return modernErrorResponse(id, kInvalidParams,
                                   "modern requests require an object 'params'");
    }
    const auto& params = *paramsIt;
    auto metaIt = params.find("_meta");
    if (metaIt == params.end() || !metaIt->is_object()) {
        return modernErrorResponse(id, kInvalidParams,
                                   "modern requests require params._meta");
    }
    const auto& meta = *metaIt;

    const std::string versionKey = "io.modelcontextprotocol/protocolVersion";
    auto versionIt = meta.find(versionKey);
    if (versionIt == meta.end() || !versionIt->is_string()) {
        return modernErrorResponse(id, kInvalidParams,
                                   "params._meta requires " + versionKey);
    }
    const std::string version = versionIt->get<std::string>();
    if (version != config_.modernProtocolVersion) {
        return modernErrorResponse(
            id, kUnsupportedProtocolVersion, "Unsupported protocol version",
            nlohmann::json{{"supported", nlohmann::json::array({config_.modernProtocolVersion})},
                           {"requested", version}});
    }

    const std::string capabilitiesKey =
        "io.modelcontextprotocol/clientCapabilities";
    auto capabilitiesIt = meta.find(capabilitiesKey);
    if (capabilitiesIt == meta.end() || !capabilitiesIt->is_object()) {
        return modernErrorResponse(id, kInvalidParams,
                                   "params._meta requires an object " + capabilitiesKey);
    }

    const std::string clientInfoKey = "io.modelcontextprotocol/clientInfo";
    if (auto clientInfoIt = meta.find(clientInfoKey);
        clientInfoIt != meta.end() && !clientInfoIt->is_object()) {
        return modernErrorResponse(id, kInvalidParams,
                                   "params._meta " + clientInfoKey + " must be an object");
    }

    if (method == "server/discover") return modernDiscover(id);
    if (method == "tools/list") return modernToolsList(id, params);
    if (method == "tools/call") return modernToolsCall(id, params);
    if (method == "resources/list") return modernResourcesList(id, params);
    if (method == "resources/templates/list") return modernResourceTemplatesList(id, params);
    if (method == "resources/read") return modernResourcesRead(id, params);
    if (method == "prompts/list") return modernPromptsList(id, params);
    if (method == "prompts/get") return modernPromptsGet(id, params);

    return modernErrorResponse(id, kMethodNotFound, "method not found: " + method,
                               nlohmann::json{{"method", method}});
}

// --- Entry points -----------------------------------------------------------

std::optional<nlohmann::json> McpServer::handleMessage(const nlohmann::json& message) {
    if (!message.is_object()) {
        return errorResponse(nullptr, kInvalidRequest, "invalid JSON-RPC message");
    }
    auto jsonrpcIt = message.find("jsonrpc");
    if (jsonrpcIt == message.end() || !jsonrpcIt->is_string() ||
        jsonrpcIt->get<std::string>() != "2.0") {
        const nlohmann::json id = message.contains("id") ? message.at("id")
                                                         : nlohmann::json(nullptr);
        return errorResponse(id, kInvalidRequest, "jsonrpc must be \"2.0\"");
    }
    if (!message.contains("method") || !message["method"].is_string()) {
        return errorResponse(nullptr, kInvalidRequest, "invalid JSON-RPC message");
    }
    const std::string& method = message["method"].get<std::string>();
    const bool hasId = message.contains("id");

    // Notifications never get a response.
    if (!hasId) {
        if (method == "notifications/initialized") {
            initialized_ = true;
        }
        // Unknown notifications are ignored (spec).
        return std::nullopt;
    }

    bool modern = method == "server/discover";
    if (!modern) {
        auto paramsIt = message.find("params");
        modern = paramsIt != message.end() && paramsIt->is_object() &&
                 paramsIt->contains("_meta");
    }
    if (modern) return handleModernMessage(message);
    return handleLegacyMessage(message);
}

std::optional<nlohmann::json> McpServer::handleLine(const std::string& line, bool oversized) {
    if (oversized || line.size() > config_.maxMessageBytes) {
        return errorResponse(nullptr, kParseError,
                             "parse error: message exceeds " +
                                 std::to_string(config_.maxMessageBytes) + " bytes");
    }

    const auto first = line.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return std::nullopt;
    const auto last = line.find_last_not_of(" \t\r\n");
    const std::string trimmed = line.substr(first, last - first + 1);

    nlohmann::json message;
    try {
        message = nlohmann::json::parse(trimmed);
    } catch (const std::exception&) {
        // Protocol-level parse failure: respond with parse-error and keep
        // serving (never crash on a bad line).
        return errorResponse(nullptr, kParseError, "parse error");
    }
    return handleMessage(message);
}

}  // namespace voyabon::mcp

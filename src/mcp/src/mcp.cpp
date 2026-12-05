// voyabon-mcp - MCP server core (Milestone 5).
// JSON-RPC framing + lifecycle + security harness + audit logging.
// Protocol: MCP 2025-06-18 over stdio (newline-delimited JSON-RPC).
#include "voyabon/mcp.hpp"

#include <algorithm>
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
        // session) and only ever written sequentially from position 0.
        out_.open(path_, std::ios::out | std::ios::trunc | std::ios::binary);
        if (!out_.is_open()) {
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
        out_ << entry.dump() << '\n';
        out_.flush();
    }

    ~AuditLogger() {
        if (out_.is_open()) out_.flush();
    }

    std::string path_;
    std::ofstream out_;
    std::uint64_t seq_ = 0;
};

namespace {

// Standard JSON-RPC 2.0 error codes.
constexpr int kParseError = -32700;
constexpr int kInvalidRequest = -32600;
constexpr int kMethodNotFound = -32601;
constexpr int kInvalidParams = -32602;
constexpr int kInternalError = -32603;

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
    nlohmann::json response = successResponse(id, nlohmann::json{
        {"content", nlohmann::json::array({{{"type", "text"}, {"text", message}}})},
        {"isError", true}});
    return response;
}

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
        if (audit_) audit_->record(toolName, ToolPermission::Read, /*allowed=*/false,
                                   reason, /*ok=*/false);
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
        if (audit_) audit_->record(found->metadata.name, found->metadata.permission,
                                   /*allowed=*/false, reason, /*ok=*/false);
        return toolErrorResponse(id, reason);
    }

    try {
        auto result = found->handler(arguments);
        if (audit_) audit_->record(found->metadata.name, found->metadata.permission,
                                   /*allowed=*/true, /*reason=*/"", /*ok=*/true);
        // The canonical machine-readable payload is the JSON string in the
        // text content block.
        nlohmann::json response = successResponse(id, nlohmann::json{
            {"content", nlohmann::json::array({{{"type", "text"},
                                                {"text", result.dump()}}})},
            {"isError", false}});
        return response;
    } catch (const ToolExecutionError& e) {
        if (audit_) audit_->record(found->metadata.name, found->metadata.permission,
                                   /*allowed=*/true, e.message_, /*ok=*/false);
        return toolErrorResponse(id, e.message_);
    } catch (const std::exception&) {
        // Keep the client-facing result generic: exception messages can carry
        // internal state (paths, file contents) that should never leave the
        // server. The audit log records the same reason, and the audit detail
        // is the only channel that must never leak beyond the log file.
        if (audit_) audit_->record(found->metadata.name, found->metadata.permission,
                                   /*allowed=*/true, "internal error", /*ok=*/false);
        return toolErrorResponse(id, "internal error");
    }
}

std::optional<nlohmann::json> McpServer::handleMessage(const nlohmann::json& message) {
    if (!message.is_object() || !message.contains("method") || !message["method"].is_string()) {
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

    const auto& id = message["id"];

    if (method == "initialize") {
        initialized_ = true;
        nlohmann::json result{
            {"protocolVersion", config_.protocolVersion},
            {"capabilities", nlohmann::json{{"tools", nlohmann::json{{"listChanged", false}}}}},
            {"serverInfo", nlohmann::json{
                {"name", config_.serverName},
                {"version", config_.serverVersion}}},
        };
        return successResponse(id, result);
    }

    if (method == "ping") {
        // Pings are allowed before initialization (spec).
        return successResponse(id, nlohmann::json({}));
    }

    if (!initialized_) {
        return errorResponse(id, kInvalidRequest,
                            "server not initialized: send initialize first");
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

std::optional<nlohmann::json> McpServer::handleLine(const std::string& line, bool oversized) {
    if (oversized || line.size() > config_.maxMessageBytes) {
        return errorResponse(
            nullptr, kParseError,
            "parse error: message exceeds " + std::to_string(config_.maxMessageBytes) +
                " bytes");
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

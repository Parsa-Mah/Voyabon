// voyabon-mcp - MCP server core for the Voyabon IDE (Milestone 5).
//
// An AI-agent-first, headless MCP server. Protocol-agnostic core: JSON-RPC
// framing, tool registry, security harness, and audit logging all live here.
// The transport (stdin/stdout) lives in the voyabon-mcp executable - this
// library never touches stdio, which keeps it fully testable in-process.
//
// Transport framing (MCP 2025-06-18): newline-delimited JSON-RPC 2.0 over
// stdio. Messages are single-line JSON objects with no embedded newlines.
//
// Security model (EV-17): the server retains full control over execution.
// Every tool call passes through the security harness before dispatch:
//   - allowlisted dispatch (unknown tools are refused)
//   - permission check (write-permission tools only run when the server was
//     launched with write access enabled)
//   - input validation inside each tool (fail fast with structured errors)
//   - audit logging (every call, allowed or denied, recorded to an append-only
//     JSONL log)
#pragma once

#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace voyabon::mcp {

/// Default maximum size of one newline-delimited JSON-RPC message, excluding
/// the trailing newline (1 MiB). The transport rejects larger lines with a
/// parse error instead of parsing them.
inline constexpr std::size_t kDefaultMaxMessageBytes = 1'048'576;

/// Whether a tool may mutate state (write files, run sessions) or is read-only.
enum class ToolPermission { Read, Write };

/// Static metadata describing one tool, surfaced through `tools/list`.
struct ToolMetadata {
    std::string name;
    std::string title;
    std::string description;
    nlohmann::json inputSchema;  // JSON Schema object (not a "$schema" document)
    ToolPermission permission = ToolPermission::Read;
};

/// Server configuration (fixed at startup).
struct McpConfig {
    bool allowWrite = false;      // false => write-permission tools are refused
    std::string auditLogPath = "";  // empty => audit logging disabled (not recommended)
    std::string protocolVersion = "2025-06-18";
    std::string serverName = "voyabon-mcp";
    std::string serverVersion = "0.1.0";
    // Maximum accepted message size (bytes, excluding the newline). 0 would
    // reject every non-empty message; the executable enforces a positive value.
    std::size_t maxMessageBytes = kDefaultMaxMessageBytes;
    // Registered tools not in this allowlist are refused at dispatch time and
    // hidden from `tools/list`. Empty means "all registered tools".
    std::vector<std::string> allowedTools;
};

/// Tool-level failure (validation, permission, missing project state).
/// Thrown by tool handlers; the dispatcher reports it as a `tools/call`
/// result with isError=true, never as a transport/protocol error.
class ToolExecutionError : public std::exception {
public:
    explicit ToolExecutionError(std::string message) : message_(std::move(message)) {}
    const char* what() const noexcept override { return message_.c_str(); }
    std::string message_;
};

/// A tool handler takes the already-validated `arguments` object and returns
/// the tool's result object (surfaced as the text content of a `tools/call`
/// response). Throw ToolExecutionError to report a tool-level failure.
using ToolHandler = std::function<nlohmann::json(const nlohmann::json& arguments)>;

/// The MCP server core. One instance per stdio session.
class McpServer {
public:
    /// Throws std::runtime_error if the audit log cannot be opened.
    explicit McpServer(McpConfig config);
    ~McpServer();

    McpServer(const McpServer&) = delete;
    McpServer& operator=(const McpServer&) = delete;

    /// Register a tool. Throws std::invalid_argument on a duplicate name.
    void addTool(ToolMetadata metadata, ToolHandler handler);

    /// Handle a single already-parsed MCP message (a JSON object).
    /// Returns the JSON-RPC response to write to stdout, or std::nullopt for
    /// notifications (which never get a response).
    std::optional<nlohmann::json> handleMessage(const nlohmann::json& message);

    /// Handle one newline-delimited transport line: trim, reject oversized
    /// input, parse JSON, then dispatch through handleMessage(). Returns the
    /// response to write, or std::nullopt for blank lines and notifications.
    /// `oversized` is set by a bounded reader when the line exceeded
    /// maxMessageBytes and was truncated; it is rejected without parsing.
    std::optional<nlohmann::json> handleLine(const std::string& line,
                                             bool oversized = false);

    /// Whether the server has answered an `initialize` request.
    bool initialized() const { return initialized_; }

private:
    struct RegisteredTool {
        ToolMetadata metadata;
        ToolHandler handler;
    };
    struct AuditLogger;  // defined in mcp.cpp

    bool isAllowed(const RegisteredTool& tool) const;
    nlohmann::json handleToolsList(const nlohmann::json& id);
    nlohmann::json handleToolsCall(const nlohmann::json& id,
                                   const nlohmann::json& params);

    nlohmann::json successResponse(const nlohmann::json& id, const nlohmann::json& result) const;
    nlohmann::json errorResponse(const nlohmann::json& id, int code,
                                 const std::string& message) const;
    nlohmann::json toolErrorResponse(const nlohmann::json& id, const std::string& message) const;

    McpConfig config_;
    std::vector<RegisteredTool> tools_;
    std::unique_ptr<AuditLogger> audit_;
    bool initialized_ = false;
};

/// Register the default M5 tool set: create_card, add_effect, run_simulation.
void registerDefaultTools(McpServer& server);

}  // namespace voyabon::mcp

// voyabon-mcp - MCP server core for the Voyabon IDE.
//
// An AI-agent-first, headless MCP server. Protocol-agnostic core: JSON-RPC
// framing, tool registry, resources/prompts, security harness, and audit
// logging all live here. The transports (stdio in the executable, modern
// Streamable HTTP in voyabon-service) live outside this library, which keeps
// the protocol core fully testable in-process.
//
// Dual-era lifecycle:
//   - Legacy 2025-06-18: initialize handshake, ping, tools/list, tools/call.
//     This is the compatibility surface used by stdio clients.
//   - Modern 2026-07-28: stateless per-request _meta, server/discover,
//     resultType, resources/*, prompts/*. A request carrying params._meta (or
//     server/discover) selects modern semantics; results gain resultType and
//     _meta.io.modelcontextprotocol/serverInfo.
//
// Security model (EV-17): the server retains full control over execution.
// Every tool call passes through the security harness before dispatch:
//   - allowlisted dispatch (unknown tools are refused)
//   - permission check (write-permission tools only run when the server was
//     launched with write access enabled)
//   - optional modern tool filters (scope-based filtering in the service)
//   - input validation inside each tool (fail fast with structured errors)
//   - audit logging (every call, allowed or denied, recorded to an append-only
//     JSONL log)
//
// Resources and prompts are read-only data. They never mutate project state and
// never bypass the tool permission/scope checks.
#pragma once

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace voyabon::mcp {

/// Current modern protocol revision supported by this build.
inline constexpr const char* kModernProtocolVersion = "2026-07-28";

/// Legacy protocol revision kept for stdio compatibility.
inline constexpr const char* kLegacyProtocolVersion = "2025-06-18";

/// Default maximum size of one newline-delimited JSON-RPC message, excluding
/// the trailing newline (1 MiB). The transport rejects larger lines with a
/// parse error instead of parsing them.
inline constexpr std::size_t kDefaultMaxMessageBytes = 1'048'576;

/// Whether a tool may mutate state (write files, run sessions) or is read-only.
enum class ToolPermission { Read, Write };

/// Coarse access class used by the modern service surface to filter tools by
/// token scope. The legacy stdio harness only uses ToolPermission.
enum class ToolAccess { Read, Write, Simulate };

/// Static metadata describing one tool, surfaced through `tools/list`.
struct ToolMetadata {
    std::string name;
    std::string title;
    std::string description;
    nlohmann::json inputSchema;  // JSON Schema object (not a "$schema" document)
    ToolPermission permission = ToolPermission::Read;
    ToolAccess access = ToolAccess::Read;
};

/// Server configuration (fixed at startup).
struct McpConfig {
    bool allowWrite = false;        // false => write-permission tools are refused
    std::string auditLogPath = "";  // empty => audit logging disabled (not recommended)
    std::string protocolVersion = kLegacyProtocolVersion;
    std::string modernProtocolVersion = kModernProtocolVersion;
    std::string serverName = "voyabon-mcp";
    std::string serverVersion = "1.1.0";
    std::string instructions;  // optional server/discover guidance
    // Optional directory containing `<name>/SKILL.md` skill directories.
    // Empty means the transport/library picks project, docs, cwd, and
    // installed roots.
    std::filesystem::path skillsRoot;
    // Maximum accepted message size (bytes, excluding the newline). 0 would
    // reject every non-empty message; the executable enforces a positive value.
    std::size_t maxMessageBytes = kDefaultMaxMessageBytes;
    // Registered tools not in this allowlist are refused at dispatch time and
    // hidden from `tools/list`. Empty means "all registered tools".
    std::vector<std::string> allowedTools;
    // Optional modern-only policy callbacks. Empty = use isAllowed().
    // `modernToolFilter` controls tools/list; `modernCallFilter` controls
    // tools/call. The service uses the former for scope filtering and leaves
    // the latter empty so every call reaches the service's own audit/approval
    // path (which enforces scopes authoritatively).
    std::function<bool(const ToolMetadata&)> modernToolFilter;
    std::function<bool(const ToolMetadata&)> modernCallFilter;
    // Optional modern-only metadata transform applied when building
    // tools/list entries. The service uses it to drop the redundant
    // projectPath argument (the HTTP server is bound to one project).
    std::function<void(ToolMetadata&)> modernMetadataTransform;
};

/// Stable tool-level failure (validation, permission, missing project state).
/// Thrown by tool handlers; the dispatcher reports it as a tool result with
/// isError=true, never as a transport/protocol error. `code` and `data` are
/// optional machine-readable details surfaced by the modern structured result.
class ToolExecutionError : public std::exception {
public:
    explicit ToolExecutionError(std::string message, std::string code = {},
                               nlohmann::json data = nlohmann::json::object())
        : message_(std::move(message)), code_(std::move(code)), data_(std::move(data)) {}
    const char* what() const noexcept override { return message_.c_str(); }
    std::string message_;
    std::string code_;
    nlohmann::json data_;
};

/// A tool handler takes the already-validated `arguments` object and returns
/// the tool's result object (surfaced as structuredContent/text content).
using ToolHandler = std::function<nlohmann::json(const nlohmann::json& arguments)>;

/// One read-only resource (static URI). Resources are data, not instructions.
struct ResourceMetadata {
    std::string uri;
    std::string name;
    std::string title;
    std::string description;
    std::string mimeType = "application/json";
    nlohmann::json annotations;  // optional MCP annotations object
};

/// One parameterized resource URI template using simple `{name}` segments.
struct ResourceTemplateMetadata {
    std::string uriTemplate;
    std::string name;
    std::string title;
    std::string description;
    std::string mimeType = "application/json";
    nlohmann::json annotations;
};

/// One returned resource content block. Set exactly one of text/blob.
struct ResourceContent {
    std::string uri;
    std::string mimeType = "application/json";
    std::string text;
    std::string blob;  // base64, opaque to the core
};

using ResourceHandler = std::function<std::vector<ResourceContent>(const std::string& uri)>;

/// Prompt metadata (MCP prompts/list shape).
struct PromptArgument {
    std::string name;
    std::string description;
    bool required = false;
};

struct PromptMetadata {
    std::string name;
    std::string title;
    std::string description;
    std::vector<PromptArgument> arguments;
};

/// Prompt handler returns an object with `description` and `messages`
/// (standard MCP PromptMessage array). Throws ToolExecutionError on invalid
/// arguments; the dispatcher maps that to -32602 for prompts.
using PromptHandler = std::function<nlohmann::json(const nlohmann::json& arguments)>;

/// Raised by resource/prompt handlers when the URI/name is unknown.
class NotFoundError : public std::exception {
public:
    explicit NotFoundError(std::string message) : message_(std::move(message)) {}
    const char* what() const noexcept override { return message_.c_str(); }
    std::string message_;
};

/// The MCP server core. One instance per session/stdio process; the service
/// creates a fresh instance per modern HTTP request (stateless).
class McpServer {
public:
    /// Throws std::runtime_error if the audit log cannot be opened.
    explicit McpServer(McpConfig config);
    ~McpServer();

    McpServer(const McpServer&) = delete;
    McpServer& operator=(const McpServer&) = delete;

    /// Register a tool. Throws std::invalid_argument on a duplicate name.
    void addTool(ToolMetadata metadata, ToolHandler handler);

    /// Register a static resource. Throws std::invalid_argument on duplicates.
    void addResource(ResourceMetadata metadata, ResourceHandler handler);

    /// Register a parameterized resource template.
    void addResourceTemplate(ResourceTemplateMetadata metadata, ResourceHandler handler);

    /// Register a prompt. Throws std::invalid_argument on duplicates.
    void addPrompt(PromptMetadata metadata, PromptHandler handler);

    /// Copy of the registered tool metadata in registration order. Used by
    /// adapters that need the canonical catalog (for example the service's
    /// scope-aware HTTP bridge) without duplicating schemas.
    std::vector<ToolMetadata> toolCatalog() const;

    /// Handle a single already-parsed MCP message (a JSON object).
    /// Returns the JSON-RPC response to write, or std::nullopt for
    /// notifications (which never get a response). Detects modern requests by
    /// the presence of params._meta (or server/discover).
    std::optional<nlohmann::json> handleMessage(const nlohmann::json& message);

    /// Handle one newline-delimited transport line: trim, reject oversized
    /// input, parse JSON, then dispatch through handleMessage(). Returns the
    /// response to write, or std::nullopt for blank lines and notifications.
    /// `oversized` is set by a bounded reader when the line exceeded
    /// maxMessageBytes and was truncated; it is rejected without parsing.
    std::optional<nlohmann::json> handleLine(const std::string& line, bool oversized = false);

    /// Whether the server has answered an `initialize` request.
    bool initialized() const { return initialized_; }

private:
    struct RegisteredTool {
        ToolMetadata metadata;
        ToolHandler handler;
    };
    struct RegisteredResource {
        ResourceMetadata metadata;
        ResourceHandler handler;
    };
    struct RegisteredResourceTemplate {
        ResourceTemplateMetadata metadata;
        ResourceHandler handler;
    };
    struct RegisteredPrompt {
        PromptMetadata metadata;
        PromptHandler handler;
    };
    struct AuditLogger;  // defined in mcp.cpp

    bool isAllowed(const RegisteredTool& tool) const;
    bool isModernToolAllowed(const RegisteredTool& tool, bool forCall) const;

    // Legacy dispatch (unchanged compatibility surface).
    std::optional<nlohmann::json> handleLegacyMessage(const nlohmann::json& message);

    // Modern dispatch (stateless 2026-07-28 subset).
    std::optional<nlohmann::json> handleModernMessage(const nlohmann::json& message);

    nlohmann::json handleToolsList(const nlohmann::json& id);
    nlohmann::json handleToolsCall(const nlohmann::json& id, const nlohmann::json& params);

    nlohmann::json modernErrorResponse(const nlohmann::json& id, int code,
                                       const std::string& message,
                                       const nlohmann::json& data = nlohmann::json::object()) const;
    nlohmann::json modernResult(const nlohmann::json& id, nlohmann::json result) const;
    nlohmann::json modernDiscover(const nlohmann::json& id);
    nlohmann::json modernToolsList(const nlohmann::json& id, const nlohmann::json& params);
    nlohmann::json modernToolsCall(const nlohmann::json& id, const nlohmann::json& params);
    nlohmann::json modernResourcesList(const nlohmann::json& id, const nlohmann::json& params);
    nlohmann::json modernResourceTemplatesList(const nlohmann::json& id,
                                              const nlohmann::json& params);
    nlohmann::json modernResourcesRead(const nlohmann::json& id, const nlohmann::json& params);
    nlohmann::json modernPromptsList(const nlohmann::json& id, const nlohmann::json& params);
    nlohmann::json modernPromptsGet(const nlohmann::json& id, const nlohmann::json& params);

    nlohmann::json successResponse(const nlohmann::json& id, const nlohmann::json& result) const;
    nlohmann::json errorResponse(const nlohmann::json& id, int code,
                                 const std::string& message) const;
    nlohmann::json toolErrorResponse(const nlohmann::json& id, const std::string& message) const;

    McpConfig config_;
    std::vector<RegisteredTool> tools_;
    std::vector<RegisteredResource> resources_;
    std::vector<RegisteredResourceTemplate> resourceTemplates_;
    std::vector<RegisteredPrompt> prompts_;
    std::unique_ptr<AuditLogger> audit_;
    bool initialized_ = false;
};

/// Register the curated tool set: cards, assets, templates, simulation,
/// compilation, checks, schema export, replay diagnosis, and skills. The
/// optional `skillsRoot` is a directory containing `<name>/SKILL.md`; when
/// empty, project, docs, current-directory, and installed roots are used.
void registerDefaultTools(McpServer& server,
                          const std::filesystem::path& skillsRoot = {});

}  // namespace voyabon::mcp

// voyabon-service - authenticated local JSON-RPC service over the typed API
// (post-v1.0 Phase 5, P5.1/P5.2).
//
// One project per service process. Clients authenticate with a per-project
// token, receive scoped access, and every call is appended to a deterministic
// audit log. Transports are newline-delimited JSON-RPC 2.0 over a Unix domain
// socket (default) or loopback TCP (opt-in).
//
// The service is a security boundary, but not an OS sandbox: same-user
// processes can read the token store unless the agent is isolated in a
// separate user/container. See documents/service-security.md.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace voyabon::service {

inline constexpr std::uint32_t kServiceProtocolVersion = 2;
inline constexpr const char* kServiceVersion = "1.13.0";
inline constexpr const char* kMcpServerVersion = "1.2.0";
inline constexpr std::size_t kDefaultMaxMessageBytes = 1024 * 1024;
inline constexpr std::size_t kDefaultMaxResponseBytes = 8 * 1024 * 1024;
inline constexpr std::uint32_t kDefaultMaxSimulationMatches = 4096;
inline constexpr std::size_t kDefaultMaxConnections = 32;
inline constexpr std::uint32_t kDefaultHandshakeTimeoutMs = 5000;
inline constexpr std::uint32_t kDefaultConnectionIdleTimeoutMs = 5 * 60 * 1000;
inline constexpr std::uint32_t kDefaultRequestTimeoutMs = 30000;
inline constexpr std::uint32_t kDefaultMcpHttpRequestTimeoutMs = 5000;
inline constexpr std::size_t kDefaultMcpHttpWorkers = 4;
inline constexpr std::uint32_t kDefaultMaxJobs = 64;
inline constexpr std::uint32_t kDefaultMaxPendingApprovals = 100;
inline constexpr std::uint32_t kDefaultMaxApprovalEntries = 200;
inline constexpr std::uint32_t kDefaultVaultIdleTimeoutMs = 15 * 60 * 1000;
inline constexpr std::uint32_t kMaxVaultIdleTimeoutMs = 24 * 60 * 60 * 1000;
inline constexpr std::uint32_t kDefaultDocumentHistoryEntries = 100;
inline constexpr std::uint32_t kMaxDocumentHistoryEntries = 500;

// JSON-RPC 2.0 reserved codes and Voyabon application codes.
inline constexpr int kRpcParseError = -32700;
inline constexpr int kRpcInvalidRequest = -32600;
inline constexpr int kRpcMethodNotFound = -32601;
inline constexpr int kRpcInvalidParams = -32602;
inline constexpr int kRpcInternalError = -32603;
inline constexpr int kRpcApiError = -32000;
inline constexpr int kRpcUnauthorized = -32001;
inline constexpr int kRpcForbidden = -32002;
inline constexpr int kRpcApprovalRequired = -32003;
inline constexpr int kRpcCapExceeded = -32004;
inline constexpr int kRpcPathDenied = -32005;
inline constexpr int kRpcApprovalStale = -32006;
inline constexpr int kRpcApprovalDecided = -32007;

/// Access scope. Scopes are independent: `admin` does not imply `read`.
enum class Scope { Read, Write, Simulate, Admin };

/// How write-class operations are authorized.
enum class ApprovalMode { Auto, Queue };

const char* scopeName(Scope scope);
std::optional<Scope> scopeFromString(const std::string& text);
std::vector<std::string> scopeNames(const std::vector<Scope>& scopes);
bool hasScope(const std::vector<Scope>& scopes, Scope scope);

/// Role presets map to scopes plus an approval default.
struct RolePreset {
    std::string name;
    std::vector<Scope> scopes;
    ApprovalMode approval;

    static std::optional<RolePreset> find(const std::string& name);
    static std::vector<std::string> names();
};

const char* approvalName(ApprovalMode mode);
std::optional<ApprovalMode> approvalFromString(const std::string& text);

/// Stable structured error returned by the service and its client.
struct ServiceError {
    int code = kRpcInternalError;        // JSON-RPC error code
    std::string serviceCode;             // stable snake/kebab code for clients
    std::string message;                 // human-readable
    nlohmann::json data = nlohmann::json::object();

    nlohmann::json toJSON() const;
};

/// One issued token. `secret` is only serialized by `create`/`toJSON(true)`;
/// list/status output never includes it.
struct Token {
    std::string id;
    std::string name;
    std::string secret;
    std::string role;
    std::vector<Scope> scopes;
    ApprovalMode approval = ApprovalMode::Auto;
    std::uint64_t createdSeq = 0;
    std::uint64_t lastUsedSeq = 0;
    bool revoked = false;

    nlohmann::json toJSON(bool includeSecret = false) const;
};

/// Per-project token store. The file is created atomically with 0600
/// permissions under the user config directory (or an explicit state dir).
class TokenStore {
public:
    /// Default token-store path for a project. The project path is canonicalized
    /// before hashing so equivalent spellings share one store.
    static std::filesystem::path defaultPath(const std::filesystem::path& projectPath,
                                             const std::filesystem::path& stateDir = {});

    /// Load a store, or start with an empty in-memory store when the file does
    /// not exist. A malformed store is an error; the service fails closed.
    static std::expected<TokenStore, ServiceError>
    load(const std::filesystem::path& projectPath, const std::filesystem::path& stateDir = {});

    /// Atomically persist the store (temp file + rename, 0600).
    std::expected<void, ServiceError> save() const;

    /// Create a token with a random id/secret. The secret is returned in the
    /// Token and is never recoverable from the store API again.
    std::expected<Token, ServiceError> create(std::string name, std::vector<Scope> scopes,
                                              ApprovalMode approval, std::string role = {});

    std::optional<Token> find(const std::string& id) const;
    std::optional<Token> authenticate(const std::string& secret) const;
    std::expected<void, ServiceError> revoke(const std::string& id);
    std::expected<void, ServiceError> markUsed(const std::string& id, std::uint64_t sequence);

    const std::vector<Token>& tokens() const { return tokens_; }
    const std::filesystem::path& path() const { return path_; }
    const std::filesystem::path& projectPath() const { return projectPath_; }

private:
    static std::expected<TokenStore, ServiceError>
    loadAt(const std::filesystem::path& canonicalProject,
           const std::filesystem::path& storePath);
    std::expected<void, ServiceError> saveUnlocked() const;

    std::filesystem::path path_;
    std::filesystem::path projectPath_;
    std::vector<Token> tokens_;
    std::uint64_t nextCreatedSeq_ = 1;
};

/// One append-only audit line. No timestamps and no request parameters are
/// stored; `paramsHash` is a stable non-cryptographic FNV-1a 64 hash for
/// correlation only (not an integrity/authentication proof). Document
/// change metadata (`change`, `document`, `asset`, `etag`) is content-free and
/// safe to keep for sealed projects: it feeds the history view.
struct AuditRecord {
    std::uint64_t seq = 0;
    std::string client;
    std::string clientVersion;
    std::string tokenId;
    std::string tokenName;
    std::string tokenRole;
    std::string method;
    std::vector<Scope> requiredScopes;
    std::string decision;  // "allowed" | "denied" | "pending"
    std::string outcome;   // "ok" | "error" | "pending" | "rejected" | "failed"
    std::string errorCode;
    std::string paramsHash;
    std::string approvalId;  // empty for ordinary calls
    std::string change;      // "create" | "update" | "delete" | ...
    std::string document;    // project-relative document path
    std::string asset;       // asset id for asset changes
    std::string etag;        // resulting content etag on success
    std::string handoffId;   // handoff link for handoff.* coordination calls

    nlohmann::json toJSON() const;
};

/// Query for the audit-backed document history view. `path` and `asset` are
/// mutually exclusive; an empty target returns the project-wide change
/// timeline. `before` is an exclusive sequence bound (0 = newest first).
struct DocumentHistoryQuery {
    std::string path;
    std::string asset;
    std::uint64_t before = 0;
    std::uint32_t limit = 100;
};

/// Read a bounded, newest-first document-change timeline from an audit log.
/// The audit log stores only metadata; no document content is returned. A
/// missing log yields an empty timeline (`present: false`) rather than an
/// error. The result is deterministic JSON.
std::expected<nlohmann::json, ServiceError>
readDocumentHistory(const std::filesystem::path& auditPath, const DocumentHistoryQuery& query);

/// Append-only JSONL audit log. Sequence numbers continue across restarts.
class AuditLog {
public:
    static std::expected<std::unique_ptr<AuditLog>, ServiceError>
    open(const std::filesystem::path& path);

    /// Assign the next sequence, append one canonical JSON line, flush, and
    /// return the assigned sequence.
    std::expected<std::uint64_t, ServiceError> append(AuditRecord record);

    /// Next sequence number; takes the audit lock so status reads are safe
    /// while another connection appends.
    std::uint64_t nextSeq();
    const std::filesystem::path& path() const { return path_; }

    ~AuditLog();
    AuditLog(const AuditLog&) = delete;
    AuditLog& operator=(const AuditLog&) = delete;

private:
    AuditLog() = default;

    std::filesystem::path path_;
    std::uint64_t nextSeq_ = 1;
    struct Stream;
    std::unique_ptr<Stream> stream_;
};

/// Service configuration. `socketPath` takes precedence over `listenHost`;
/// leaving both empty selects the default Unix socket.
struct ServiceOptions {
    std::filesystem::path projectPath;
    std::filesystem::path socketPath;
    std::string listenHost;  // only 127.0.0.1 / localhost / ::1 are accepted
    std::uint16_t listenPort = 0;
    std::filesystem::path stateDir;
    std::filesystem::path auditPath;  // empty = <project>/.voyabon/audit.jsonl
    std::vector<std::filesystem::path> importRoots;
    std::size_t maxMessageBytes = kDefaultMaxMessageBytes;
    std::size_t maxResponseBytes = kDefaultMaxResponseBytes;
    std::uint32_t maxSimulationMatches = kDefaultMaxSimulationMatches;
    std::size_t maxConnections = kDefaultMaxConnections;
    std::uint32_t handshakeTimeoutMs = kDefaultHandshakeTimeoutMs;
    // Close authenticated connections that send no request for this long.
    std::uint32_t connectionIdleTimeoutMs = kDefaultConnectionIdleTimeoutMs;
    std::uint32_t maxPendingApprovals = kDefaultMaxPendingApprovals;
    std::uint32_t maxApprovalEntries = kDefaultMaxApprovalEntries;
    // Auto-lock the service-held project key after this many milliseconds of
    // inactivity. Zero disables the idle lock.
    std::uint32_t vaultIdleTimeoutMs = kDefaultVaultIdleTimeoutMs;
    // Modern MCP 2026-07-28 over loopback Streamable HTTP (P5.3). Disabled by
    // default; the endpoint is a local extension backed by this service's
    // scopes, approvals, and audit. Port 0 binds an ephemeral port.
    bool mcpHttpEnabled = false;
    std::string mcpHttpHost = "127.0.0.1";
    std::uint16_t mcpHttpPort = 0;
    std::size_t mcpHttpWorkers = kDefaultMcpHttpWorkers;
    std::uint32_t mcpHttpRequestTimeoutMs = kDefaultMcpHttpRequestTimeoutMs;
    // Root for voyabon://docs/* (repository root in a build tree, the installed
    // share/doc/voyabon in a package). Empty disables docs resources.
    std::filesystem::path mcpDocsRoot;
    // Showcase project root for voyabon://examples/*. Empty disables them.
    std::filesystem::path mcpExamplesRoot;
};

std::filesystem::path defaultSocketPath(const std::filesystem::path& projectPath);
std::filesystem::path defaultAuditPath(const std::filesystem::path& projectPath);

/// In-process server. `start()` binds and launches the accept loop; `stop()`
/// closes the listener, waits for workers, and is safe to call repeatedly.
class Server {
public:
    explicit Server(ServiceOptions options);
    ~Server();

    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    std::expected<void, ServiceError> start();
    void stop();
    bool running() const;
    std::string endpoint() const;
    std::uint16_t port() const;
    std::uint64_t handledRequests() const;
    /// Modern MCP HTTP endpoint ("http://host:port/mcp"), or empty when disabled.
    std::string mcpHttpEndpoint() const;
    std::uint16_t mcpHttpPort() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

struct ClientOptions {
    std::filesystem::path socketPath;
    std::string host;
    std::uint16_t port = 0;
    std::size_t maxMessageBytes = kDefaultMaxMessageBytes;
    std::uint32_t connectTimeoutMs = 2000;
    // Read/request deadline for each call. Zero disables the relative deadline.
    std::uint32_t requestTimeoutMs = kDefaultRequestTimeoutMs;
};

/// Synchronous client used by the CLI, tests, and (later) the GUI.
class Client {
public:
    explicit Client(ClientOptions options);
    ~Client();

    Client(Client&&) noexcept;
    Client& operator=(Client&&) noexcept;
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    std::expected<void, ServiceError> connect();
    std::expected<nlohmann::json, ServiceError>
    hello(const std::string& token, const std::string& clientName,
          const std::string& clientVersion = kServiceVersion);
    std::expected<nlohmann::json, ServiceError>
    call(const std::string& method, const nlohmann::json& params = nlohmann::json::object());
    std::expected<nlohmann::json, ServiceError> status();
    std::expected<void, ServiceError> shutdown();

    // --- approvals (P5.2) ------------------------------------------------
    std::expected<nlohmann::json, ServiceError>
    approvalList(const nlohmann::json& params = nlohmann::json::object());
    std::expected<nlohmann::json, ServiceError> approvalGet(const std::string& id);
    std::expected<nlohmann::json, ServiceError> approvalApprove(const std::string& id);
    std::expected<nlohmann::json, ServiceError>
    approvalReject(const std::string& id, const std::string& reason = {});

    /// Bound subsequent requests by an absolute steady_clock deadline. An
    /// empty time_point clears the absolute deadline; requestTimeoutMs still
    /// applies to each call.
    void setRequestDeadline(std::chrono::steady_clock::time_point deadline);

    void close();
    bool connected() const;
    const std::vector<Scope>& scopes() const;
    const std::string& project() const;
    const std::string& tokenId() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/// Deterministic service/API method manifest: names, required scopes, and
/// descriptions. Every `api::Client::describe()` method must appear here.
nlohmann::json serviceManifest();

}  // namespace voyabon::service

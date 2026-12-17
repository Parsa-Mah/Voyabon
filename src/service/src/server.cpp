// voyabon-service - socket transport, handshake, authorization, and audit.
#include "voyabon/service.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <system_error>
#include <thread>

#include "approval.hpp"
#include "document_history.hpp"
#include "internal.hpp"
#include "mcp_http.hpp"
#include "project_seal.hpp"
#include "voyabon/api.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/platform.hpp"

namespace voyabon::service {
namespace {

namespace fs = std::filesystem;

constexpr int kPollTimeoutMs = 200;

std::string defaultStateRoot() {
    if (const auto env = platform::environmentVariable("VOYABON_STATE_DIR");
        env.has_value() && !env->empty()) {
        return *env;
    }
    if (const auto runtime = platform::userRuntimeDirectory("voyabon"); runtime.has_value()) {
        return platform::pathToUtf8(*runtime);
    }
    return platform::pathToUtf8(fs::current_path() / ".voyabon");
}

std::string projectHash(const fs::path& path) {
    return core::formatHashHex(core::fnv1a64(path.generic_string()));
}

bool isLoopbackHost(const std::string& host) {
    return host == "127.0.0.1" || host == "localhost" || host == "::1";
}

std::string normalizeHost(const std::string& host) {
    return host == "localhost" ? "127.0.0.1" : host;
}

bool sendText(platform::LocalSocket& socket, const std::string& text) {
    const auto bytes = std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
    return socket.sendAll(bytes).has_value();
}

}  // namespace

std::filesystem::path defaultSocketPath(const std::filesystem::path& projectPath) {
    const fs::path canonical = detail::canonicalProjectPath(projectPath);
    return fs::path(defaultStateRoot()) / (projectHash(canonical) + ".sock");
}

std::filesystem::path defaultAuditPath(const std::filesystem::path& projectPath) {
    return detail::canonicalProjectPath(projectPath) / ".voyabon" / "audit.jsonl";
}

struct Server::Impl {
    explicit Impl(ServiceOptions value) : options(std::move(value)) {
        vaultKey.setIdleTimeout(std::chrono::milliseconds(options.vaultIdleTimeoutMs));
    }

    ServiceOptions options;
    fs::path projectRoot;
    fs::path auditPath;
    fs::path socketPath;
    std::unique_ptr<AuditLog> audit;
    std::atomic<bool> stopping{false};
    std::atomic<bool> started{false};
    platform::LocalSocket unixListener;
    platform::TcpListener tcpListener;
    std::atomic<std::uint64_t> handled{0};
    std::uint16_t boundPort = 0;
    std::string endpoint;
    std::unique_ptr<detail::McpHttpServer> mcpHttp;
    std::mutex mcpEndpointMutex;
    std::string mcpHttpEndpoint;
    std::thread acceptThread;
    std::mutex tokenMutex;
    std::mutex activeMutex;
    std::size_t active = 0;
    detail::VaultKeyHolder vaultKey;
    bool coreDumpsDisabled = false;
    bool processNotDumpable = false;
    bool dumpPolicyBestEffort = false;
    std::thread idleThread;
    std::mutex idleMutex;
    std::condition_variable idleCv;
    bool idleStop = false;

    struct Worker {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> done;
    };
    std::mutex workersMutex;
    std::vector<Worker> workers;

    std::size_t activeCount() {
        std::lock_guard lock(activeMutex);
        return active;
    }

    void requestStop() {
        stopping.store(true, std::memory_order_release);
        {
            std::lock_guard lock(idleMutex);
            idleStop = true;
        }
        idleCv.notify_all();
    }

    // Zeroize an idle vault without requiring a request. Runs until stop() so
    // the key does not stay resident when all clients disconnect.
    void idleLoop() {
        std::unique_lock<std::mutex> lock(idleMutex);
        while (!idleStop) {
            idleCv.wait_for(lock, std::chrono::milliseconds(100),
                            [this] { return idleStop; });
            if (idleStop) break;
            lock.unlock();
            {
                // Do not zeroize the key while an in-flight document request may
                // still need it; a busy service defers the idle lock to a quiet
                // tick. try_to_lock keeps the watchdog from blocking readers.
                std::unique_lock<std::shared_mutex> sealed(detail::sealedProjectMutex(),
                                                           std::try_to_lock);
                if (sealed.owns_lock() && vaultKey.idleExpired()) {
                    // Remove plaintext before reporting the key as locked so a
                    // status poll cannot observe a locked vault with a worktree
                    // still on disk.
                    auto removed = detail::removeSealedProjectWorktree(projectRoot);
                    if (removed.has_value() && vaultKey.lockIfIdle()) {
                        AuditRecord record;
                        record.client = "service";
                        record.clientVersion = kServiceVersion;
                        record.method = "vault.lock";
                        record.decision = "allowed";
                        record.outcome = "ok";
                        record.errorCode = "idle-timeout";
                        (void)appendAudit(record);
                    }
                }
            }
            lock.lock();
        }
    }

    ~Impl() {
        unixListener.close();
        tcpListener.close();
        if (!socketPath.empty()) {
            std::error_code error;
            fs::remove(socketPath, error);
        }
    }

    std::expected<void, ServiceError> bindUnix() {
        socketPath = options.socketPath.empty() ? defaultSocketPath(projectRoot)
                                                : options.socketPath;
        std::error_code pathError;
        if (socketPath.is_relative()) {
            socketPath = fs::absolute(socketPath, pathError);
        }
        socketPath = socketPath.lexically_normal();
        const std::string socketLabel = platform::pathToUtf8(socketPath);

        auto state = platform::inspectLocalSocketPath(socketPath);
        if (!state.has_value()) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "socket-create-failed",
                "cannot inspect the socket path: " + state.error().message,
                nlohmann::json{{"socket", socketLabel}}));
        }
        if (*state == platform::LocalSocketPathState::Endpoint) {
            auto connected = platform::LocalSocket::connect(socketPath, 250);
            if (connected.has_value()) {
                connected->close();
                return std::unexpected(detail::makeError(
                    kRpcInternalError, "address-in-use",
                    "another service is already listening on: " + socketLabel,
                    nlohmann::json{{"socket", socketLabel}}));
            }
            if (connected.error().code == "connect-timeout") {
                return std::unexpected(detail::makeError(
                    kRpcInternalError, "address-in-use",
                    "the socket path is still accepting connections: " + socketLabel,
                    nlohmann::json{{"socket", socketLabel}}));
            }
            auto removed = platform::removeLocalSocketFile(socketPath);
            if (!removed.has_value()) {
                return std::unexpected(detail::makeError(
                    kRpcInternalError, "socket-path-exists",
                    "cannot remove the stale socket path: " + removed.error().message,
                    nlohmann::json{{"socket", socketLabel}}));
            }
        } else if (*state == platform::LocalSocketPathState::Other) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "socket-path-exists",
                "socket path exists and is not a socket: " + socketLabel,
                nlohmann::json{{"socket", socketLabel}}));
        }

        const fs::path parent = socketPath.parent_path();
        if (!parent.empty()) {
            auto directory = detail::ensurePrivateDirectory(parent);
            if (!directory.has_value()) {
                return std::unexpected(detail::makeError(
                    kRpcInternalError, "socket-create-failed",
                    "cannot create socket directory: " + directory.error().message,
                    nlohmann::json{{"path", platform::pathToUtf8(parent)}}));
            }
        }

        auto created = platform::LocalSocket::listen(socketPath);
        if (!created.has_value()) {
            const bool tooLong = created.error().code == "path-too-long";
            const char* code = tooLong ? "socket-path-too-long" : "socket-bind-failed";
            return std::unexpected(detail::makeError(
                tooLong ? kRpcInvalidParams : kRpcInternalError, code,
                created.error().message,
                nlohmann::json{{"socket", socketLabel}}));
        }
        unixListener = std::move(*created);
        endpoint = socketLabel;
        return {};
    }

    std::expected<void, ServiceError> bindTcp() {
        const std::string host = normalizeHost(options.listenHost);
        if (!isLoopbackHost(host)) {
            return std::unexpected(detail::makeError(
                kRpcInvalidParams, "non-loopback-bind",
                "the service only binds loopback addresses; got: " + options.listenHost,
                nlohmann::json{{"host", options.listenHost}}));
        }
        auto created = platform::TcpListener::listen(host, options.listenPort);
        if (!created.has_value()) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "socket-bind-failed", created.error().message,
                nlohmann::json{{"host", host}, {"port", options.listenPort}}));
        }
        tcpListener = std::move(*created);
        boundPort = tcpListener.port();
        endpoint = host + ":" + std::to_string(boundPort);
        return {};
    }

    enum class ReadResult { Line, Timeout, Closed, Error };

    ReadResult readLine(platform::LocalSocket& socket, std::string& buffer, std::string& line,
                        std::size_t maximum, std::chrono::steady_clock::time_point deadline,
                        const ServiceError& timeoutError, ServiceError& error) {
        while (true) {
            const auto newline = buffer.find('\n');
            if (newline != std::string::npos) {
                line = buffer.substr(0, newline);
                buffer.erase(0, newline + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.size() > maximum) {
                    error = detail::makeError(kRpcInvalidRequest, "message-too-large",
                                              "request exceeds the maximum message size",
                                              nlohmann::json{{"maximum", maximum}});
                    return ReadResult::Error;
                }
                return ReadResult::Line;
            }
            if (buffer.size() > maximum) {
                error = detail::makeError(kRpcInvalidRequest, "message-too-large",
                                          "request exceeds the maximum message size",
                                          nlohmann::json{{"maximum", maximum}});
                return ReadResult::Error;
            }
            if (deadline != std::chrono::steady_clock::time_point{} &&
                std::chrono::steady_clock::now() >= deadline) {
                error = timeoutError;
                return ReadResult::Timeout;
            }

            auto ready = socket.waitReadable(kPollTimeoutMs);
            if (!ready.has_value()) {
                error = detail::makeError(kRpcInternalError, "socket-poll-failed",
                                          ready.error().message);
                return ReadResult::Error;
            }
            if (!*ready) {
                if (stopping.load(std::memory_order_acquire)) return ReadResult::Closed;
                continue;
            }
            std::array<std::uint8_t, 4096> chunk{};
            auto received = socket.receive(chunk);
            if (!received.has_value()) return ReadResult::Closed;
            if (*received == 0) return ReadResult::Closed;
            buffer.append(reinterpret_cast<const char*>(chunk.data()), *received);
        }
    }

    bool writeJson(platform::LocalSocket& socket, const nlohmann::json& value) {
        const std::string line = value.dump() + "\n";
        if (line.size() > options.maxResponseBytes) {
            const nlohmann::json id =
                value.contains("id") ? value.at("id") : nlohmann::json(nullptr);
            const nlohmann::json error{
                {"jsonrpc", "2.0"},
                {"id", id},
                {"error",
                 detail::makeError(kRpcInternalError, "response-too-large",
                                   "response exceeds the maximum size")
                     .toJSON()}};
            return sendText(socket, error.dump() + "\n");
        }
        return sendText(socket, line);
    }

    void sendError(platform::LocalSocket& socket, const nlohmann::json& id,
                   const ServiceError& error) {
        writeJson(socket,
                  nlohmann::json{{"jsonrpc", "2.0"}, {"id", id}, {"error", error.toJSON()}});
    }

    void sendResult(platform::LocalSocket& socket, const nlohmann::json& id,
                    const nlohmann::json& result) {
        writeJson(socket, nlohmann::json{{"jsonrpc", "2.0"}, {"id", id}, {"result", result}});
    }

    std::expected<std::uint64_t, ServiceError>
    appendAudit(const AuditRecord& record) {
        if (!audit) return std::unexpected(detail::makeError(
            kRpcInternalError, "audit-unavailable", "audit log is not open"));
        return audit->append(record);
    }

    struct Session {
        Token token;
        std::string clientName;
        std::string clientVersion;
        bool authenticated = false;
    };

    void handleConnection(platform::LocalSocket socket) {
        (void)socket.setSendTimeout(5000);

        Session session;
        std::string buffer;
        std::string line;
        ServiceError error;

        const ServiceError handshakeTimeout =
            detail::makeError(kRpcUnauthorized, "handshake-timeout",
                              "client did not authenticate in time");
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::milliseconds(options.handshakeTimeoutMs);
        const auto read = readLine(socket, buffer, line, options.maxMessageBytes, deadline,
                                   handshakeTimeout, error);
        if (read != ReadResult::Line) {
            if (read == ReadResult::Error || read == ReadResult::Timeout) {
                sendError(socket, nullptr, error);
            }
            return;
        }

        const auto hello = handleHello(socket, line, session);
        if (!hello) return;

        while (!stopping.load(std::memory_order_acquire)) {
            const ServiceError idleTimeout =
                detail::makeError(kRpcInternalError, "connection-idle-timeout",
                                  "connection was idle for too long");
            const auto idleDeadline = std::chrono::steady_clock::now() +
                                      std::chrono::milliseconds(options.connectionIdleTimeoutMs);
            const auto result = readLine(socket, buffer, line, options.maxMessageBytes,
                                         idleDeadline, idleTimeout, error);
            if (result == ReadResult::Closed) break;
            if (result == ReadResult::Timeout) {
                if (!buffer.empty()) sendError(socket, nullptr, error);
                break;
            }
            if (result == ReadResult::Error) {
                sendError(socket, nullptr, error);
                break;
            }
            if (!handleRequest(socket, line, session)) break;
        }
    }

    bool handleHello(platform::LocalSocket& socket, const std::string& line, Session& session) {
        nlohmann::json request;
        try {
            request = nlohmann::json::parse(line);
        } catch (const std::exception&) {
            sendError(socket, nullptr,
                      detail::makeError(kRpcParseError, "parse-error", "malformed JSON"));
            return false;
        }
        if (!request.is_object()) {
            sendError(socket, nullptr,
                      detail::makeError(kRpcInvalidRequest, "invalid-request",
                                        "request must be a JSON object"));
            return false;
        }
        const auto id = request.contains("id") ? request.at("id") : nlohmann::json(nullptr);
        if (!request.contains("jsonrpc") || !request.at("jsonrpc").is_string() ||
            request.at("jsonrpc").get<std::string>() != "2.0") {
            sendError(socket, id, detail::makeError(kRpcInvalidRequest, "invalid-request",
                                                "jsonrpc must be \"2.0\""));
            return false;
        }
        if (!request.contains("method") || !request.at("method").is_string() ||
            request.at("method").get<std::string>() != "service.hello") {
            sendError(socket, id,
                      detail::makeError(kRpcUnauthorized, "handshake-required",
                                        "the first request must be service.hello"));
            return false;
        }
        if (!request.contains("params") || !request.at("params").is_object()) {
            sendError(socket, id, detail::makeError(kRpcInvalidParams, "invalid-params",
                                                "service.hello requires a params object"));
            return false;
        }
        const auto& params = request.at("params");
        if (!params.contains("token") || !params.at("token").is_string()) {
            sendError(socket, id, detail::makeError(kRpcUnauthorized, "missing-token",
                                                "service.hello requires a token"));
            return false;
        }
        const std::string secret = params.at("token").get<std::string>();

        std::string clientName = "unknown";
        std::string clientVersion;
        if (params.contains("client") && params.at("client").is_object()) {
            const auto& client = params.at("client");
            if (client.contains("name") && client.at("name").is_string()) {
                clientName = client.at("name").get<std::string>();
            }
            if (client.contains("version") && client.at("version").is_string()) {
                clientVersion = client.at("version").get<std::string>();
            }
        }

        TokenStore store;
        {
            std::lock_guard lock(tokenMutex);
            auto loaded = TokenStore::load(projectRoot, options.stateDir);
            if (!loaded.has_value()) {
                sendError(socket, id, loaded.error());
                auditAuth(clientName, clientVersion, secret, false, loaded.error().serviceCode);
                return false;
            }
            store = std::move(*loaded);
        }
        const auto token = store.authenticate(secret);
        if (!token.has_value()) {
            const auto denied = detail::makeError(kRpcUnauthorized, "invalid-token",
                                                  "token is invalid or revoked");
            sendError(socket, id, denied);
            auditAuth(clientName, clientVersion, secret, false, denied.serviceCode);
            return false;
        }

        nlohmann::json redacted = params;
        redacted.erase("token");
        AuditRecord record;
        record.client = clientName;
        record.clientVersion = clientVersion;
        record.tokenId = token->id;
        record.tokenName = token->name;
        record.method = "service.hello";
        record.decision = "allowed";
        record.outcome = "ok";
        record.paramsHash = detail::paramsHash(redacted);
        auto sequence = appendAudit(record);
        if (!sequence.has_value()) {
            sendError(socket, id, sequence.error());
            return false;
        }
        {
            std::lock_guard lock(tokenMutex);
            (void)store.markUsed(token->id, *sequence);
        }

        session.token = *token;
        session.clientName = clientName;
        session.clientVersion = clientVersion;
        session.authenticated = true;
        handled.fetch_add(1, std::memory_order_relaxed);

        sendResult(socket, id,
                   nlohmann::json{
                       {"api_version", api::Client::describe().at("api_version")},
                       {"approval", approvalName(token->approval)},
                       {"client_id", token->id},
                       {"project", platform::pathToUtf8(projectRoot)},
                       {"protocol_version", kServiceProtocolVersion},
                       {"scopes", scopeNames(token->scopes)},
                       {"service_version", kServiceVersion}});
        return true;
    }

    void auditAuth(const std::string& clientName, const std::string& clientVersion,
                   const std::string& secret, bool allowed, const std::string& errorCode) {
        nlohmann::json redacted{{"client", clientName}};
        AuditRecord record;
        record.client = clientName;
        record.clientVersion = clientVersion;
        record.method = "service.hello";
        record.decision = allowed ? "allowed" : "denied";
        record.outcome = allowed ? "ok" : "error";
        record.errorCode = errorCode;
        record.paramsHash = detail::paramsHash(redacted);
        (void)secret;  // never log or hash secrets
        (void)appendAudit(record);
    }

    bool handleRequest(platform::LocalSocket& socket, const std::string& line, Session& session) {
        nlohmann::json request;
        try {
            request = nlohmann::json::parse(line);
        } catch (const std::exception&) {
            sendError(socket, nullptr,
                      detail::makeError(kRpcParseError, "parse-error", "malformed JSON"));
            return true;
        }
        if (!request.is_object()) {
            sendError(socket, nullptr,
                      detail::makeError(kRpcInvalidRequest, "invalid-request",
                                        "request must be a JSON object"));
            return true;
        }
        const bool hasId = request.contains("id");
        const nlohmann::json id = hasId ? request.at("id") : nlohmann::json(nullptr);
        if (!request.contains("jsonrpc") || !request.at("jsonrpc").is_string() ||
            request.at("jsonrpc").get<std::string>() != "2.0") {
            if (hasId) {
                sendError(socket, id, detail::makeError(kRpcInvalidRequest, "invalid-request",
                                                    "jsonrpc must be \"2.0\""));
            }
            return true;
        }
        if (!request.contains("method") || !request.at("method").is_string()) {
            if (hasId) {
                sendError(socket, id, detail::makeError(kRpcInvalidRequest, "invalid-request",
                                                    "request is missing a method"));
            }
            return true;
        }
        const std::string method = request.at("method").get<std::string>();
        nlohmann::json params = nlohmann::json::object();
        if (request.contains("params") && !request.at("params").is_null()) {
            if (!request.at("params").is_object()) {
                if (hasId) {
                    sendError(socket, id, detail::makeError(kRpcInvalidParams, "invalid-params",
                                                        "params must be an object"));
                }
                return true;
            }
            params = request.at("params");
        }

        if (method == "service.hello") {
            if (hasId) {
                sendError(socket, id, detail::makeError(kRpcInvalidRequest, "already-authenticated",
                                                    "service.hello is only valid once"));
            }
            return true;
        }

        const detail::MethodSpec* spec = detail::findMethod(method);
        TokenStore store;
        {
            std::lock_guard lock(tokenMutex);
            auto loaded = TokenStore::load(projectRoot, options.stateDir);
            if (!loaded.has_value()) {
                if (hasId) sendError(socket, id, loaded.error());
                (void)auditRequest(session, method, params, spec, "denied", "error",
                             loaded.error().serviceCode);
                return true;
            }
            store = std::move(*loaded);
        }
        const auto token = store.find(session.token.id);
        if (!token.has_value() || token->revoked ||
            !detail::constantTimeEquals(token->secret, session.token.secret)) {
            const auto denied = detail::makeError(kRpcUnauthorized, "invalid-token",
                                                  "token is invalid or revoked");
            if (hasId) sendError(socket, id, denied);
            (void)auditRequest(session, method, params, spec, "denied", "error",
                         denied.serviceCode);
            return true;
        }
        session.token = *token;

        if (spec == nullptr) {
            const auto denied = detail::makeError(kRpcMethodNotFound, "method-not-found",
                                                  "unknown method: " + method,
                                                  nlohmann::json{{"method", method}});
            if (hasId) sendError(socket, id, denied);
            (void)auditRequest(session, method, params, spec, "denied", "error",
                         denied.serviceCode);
            return true;
        }

        for (const Scope scope : spec->scopes) {
            if (!hasScope(token->scopes, scope)) {
                const auto denied = detail::makeError(
                    kRpcForbidden, "missing-scope", "token lacks the required scope",
                    nlohmann::json{{"missing", scopeName(scope)}, {"method", method}});
                if (hasId) sendError(socket, id, denied);
                (void)auditRequest(session, method, params, spec, "denied", "error",
                             denied.serviceCode);
                return true;
            }
        }

        // Some methods only mutate when specific params are present. Check the
        // dynamic write requirement before approval/queue handling so a
        // simulate-only token cannot compile or write a log indirectly.
        const bool writeOperation = detail::requiresWriteForParams(*spec, params);
        if (writeOperation && !hasScope(token->scopes, Scope::Write)) {
            const auto denied = detail::makeError(
                kRpcForbidden, "missing-scope", "token lacks the required write scope",
                nlohmann::json{{"missing", "write"}, {"method", method}});
            if (hasId) sendError(socket, id, denied);
            (void)auditRequest(session, method, params, spec, "denied", "error",
                         denied.serviceCode);
            return true;
        }

        detail::DispatchContext context;
        context.projectPath = projectRoot;
        context.stateDir = options.stateDir;
        context.importRoots = options.importRoots;
        for (auto& root : context.importRoots) root = detail::canonicalProjectPath(root);
        context.maxSimulationMatches = options.maxSimulationMatches;
        context.maxPendingApprovals = options.maxPendingApprovals;
        context.maxApprovalEntries = options.maxApprovalEntries;
        context.activeClients = activeCount();
        context.lastAuditSeq = audit ? audit->nextSeq() - 1 : 0;
        context.tokenCount = store.tokens().size();
        context.endpoint = endpoint;
        {
            std::lock_guard lock(mcpEndpointMutex);
            context.mcpHttpEndpoint = mcpHttpEndpoint;
        }
        context.tokenId = token->id;
        context.tokenName = token->name;
        context.tokenRole = token->role;
        context.clientName = session.clientName;
        context.clientVersion = session.clientVersion;
        context.tokenScopes = token->scopes;
        context.approval = token->approval;
        context.docsRoot = options.mcpDocsRoot;
        context.auditPath = audit ? audit->path()
                                  : (options.auditPath.empty()
                                         ? defaultAuditPath(projectRoot)
                                         : options.auditPath);
        context.auditAppend = [this](AuditRecord record) { return appendAudit(record); };
        context.coreDumpsDisabled = coreDumpsDisabled;
        context.processNotDumpable = processNotDumpable;
        context.dumpPolicyBestEffort = dumpPolicyBestEffort;
        context.vaultKey = &vaultKey;
        if (method == "service.status") {
            auto pending = detail::countPendingApprovals(projectRoot);
            if (pending.has_value()) context.pendingApprovals = *pending;
        }

        // Sealed projects are served from a service-owned working tree while the
        // vault is unlocked. Document requests hold the shared lock for their
        // whole duration; seal/unseal/lock take it exclusively, so a migration
        // cannot race an in-flight API call.
        std::shared_lock<std::shared_mutex> sealedGuard(detail::sealedProjectMutex(),
                                                        std::defer_lock);
        fs::path apiRoot = projectRoot;
        if (detail::requiresProjectData(method)) {
            sealedGuard.lock();
            auto state = detail::readSealedProjectState(projectRoot);
            if (!state.has_value()) {
                if (hasId) sendError(socket, id, state.error());
                (void)auditRequest(session, method, params, spec, "allowed", "error",
                             state.error().serviceCode);
                return true;
            }
            if (state->sealed) {
                auto ensured = vaultKey.withKey(
                    [&](const vault::ProjectKey& key)
                        -> std::expected<void, ServiceError> {
                        return detail::ensureSealedProjectWorktree(projectRoot, key);
                    });
                if (!ensured.has_value()) {
                    if (hasId) sendError(socket, id, ensured.error());
                    (void)auditRequest(session, method, params, spec, "allowed", "error",
                                 ensured.error().serviceCode);
                    return true;
                }
                apiRoot = detail::sealedProjectWorktreePath(projectRoot);
            }
        }
        context.apiRoot = apiRoot;
        api::Client client(apiRoot);

        if (token->approval == ApprovalMode::Queue && writeOperation &&
            detail::isQueueableWrite(method)) {
            // Keep the preview snapshot consistent with concurrent writers.
            std::lock_guard<std::recursive_mutex> previewGuard(detail::projectMutationMutex());
            auto preview = detail::previewWrite(client, method, params, context);
            if (!preview.has_value()) {
                if (hasId) sendError(socket, id, preview.error());
                (void)auditRequest(session, method, params, spec, "denied", "error",
                             preview.error().serviceCode);
                return true;
            }
            auto etagCheck = detail::checkPreviewEtag(params, *preview);
            if (!etagCheck.has_value()) {
                if (hasId) sendError(socket, id, etagCheck.error());
                (void)auditRequest(session, method, params, spec, "denied", "error",
                             etagCheck.error().serviceCode);
                return true;
            }

            detail::ApprovalEntry entry;
            entry.tokenId = token->id;
            entry.tokenName = token->name;
            entry.tokenRole = token->role;
            entry.client = session.clientName;
            entry.clientVersion = session.clientVersion;
            entry.method = method;
            entry.requiredScopes = spec->scopes;
            if (writeOperation && !hasScope(entry.requiredScopes, Scope::Write)) {
                entry.requiredScopes.push_back(Scope::Write);
            }
            entry.params = params;
            entry.paramsHash = detail::paramsHash(params);
            auto target = detail::changeTargetFor(method, params, nullptr, context.apiRoot);
            detail::applyPreviewTarget(method, preview->diff, target);
            entry.change = target.change;
            entry.document = target.document;
            entry.asset = target.asset;
            entry.diff = preview->diff;
            entry.precondition = preview->precondition;
            entry.executionParams = preview->executionParams;

            auto queued = detail::enqueueApproval(projectRoot, std::move(entry),
                                                  options.maxPendingApprovals,
                                                  options.maxApprovalEntries);
            if (!queued.has_value()) {
                if (hasId) sendError(socket, id, queued.error());
                (void)auditRequest(session, method, params, spec, "denied", "error",
                             queued.error().serviceCode);
                return true;
            }
            auto sequence = auditRequest(session, method, params, spec, "pending", "pending", "",
                                         queued->id, &queued->requiredScopes, nullptr, {},
                                         &target);
            if (!sequence.has_value()) {
                if (hasId) sendError(socket, id, sequence.error());
                return true;
            }
            auto view = queued->toViewJSON();
            if (!hasScope(token->scopes, Scope::Read)) {
                view["diff"] = nullptr;
                view["diff_redacted"] = true;
            }
            if (hasId) {
                sendError(socket, id,
                          detail::makeError(
                              kRpcApprovalRequired, "approval-required",
                              "this token queues write operations; the request is pending approval",
                              nlohmann::json{{"approval_id", queued->id},
                                             {"approval", std::move(view)},
                                             {"method", method},
                                             {"status", "pending"}}));
            }
            handled.fetch_add(1, std::memory_order_relaxed);
            return true;
        }

        std::string auditApprovalId;
        if (method.rfind("approval.", 0) == 0) {
            const auto idIt = params.find("id");
            if (idIt != params.end() && idIt->is_string()) {
                auditApprovalId = idIt->get<std::string>();
            }
        }

        auto result = detail::dispatch(client, method, params, context);
        if (!result.has_value()) {
            if (hasId) sendError(socket, id, result.error());
            (void)auditRequest(session, method, params, spec, "allowed", "error",
                         result.error().serviceCode, auditApprovalId);
            return true;
        }

        auto sequence =
            auditRequest(session, method, params, spec, "allowed", "ok", "", auditApprovalId,
                         nullptr, &*result, context.apiRoot);
        if (!sequence.has_value()) {
            if (hasId) sendError(socket, id, sequence.error());
            return true;
        }
        if (hasId) sendResult(socket, id, *result);
        handled.fetch_add(1, std::memory_order_relaxed);

        if (method == "service.shutdown") {
            requestStop();
            return false;
        }
        return true;
    }

    std::expected<std::uint64_t, ServiceError>
    auditRequest(Session& session, const std::string& method,
                 const nlohmann::json& params, const detail::MethodSpec* spec,
                 const std::string& decision, const std::string& outcome,
                 const std::string& errorCode, const std::string& approvalId = "",
                 const std::vector<Scope>* requiredScopes = nullptr,
                 const nlohmann::json* result = nullptr,
                 const std::filesystem::path& apiRoot = {},
                 const detail::ChangeTarget* targetOverride = nullptr) {
        // Never hash a passphrase or recovery code into the audit trail. Vault
        // lifecycle methods are admin-only and never queued, so no raw params
        // are persisted.
        nlohmann::json auditParams = params;
        if (method == "vault.create" || method == "vault.unlock" ||
            method == "vault.rotate") {
            auditParams.erase("passphrase");
        }
        if (method == "vault.recover") {
            auditParams.erase("recoveryCode");
            auditParams.erase("recoveryShares");
        }
        AuditRecord record;
        record.client = session.clientName;
        record.clientVersion = session.clientVersion;
        record.tokenId = session.token.id;
        record.tokenName = session.token.name;
        record.tokenRole = session.token.role;
        record.method = method;
        if (requiredScopes != nullptr) {
            record.requiredScopes = *requiredScopes;
        } else if (spec != nullptr) {
            record.requiredScopes = spec->scopes;
        }
        record.decision = decision;
        record.outcome = outcome;
        record.errorCode = errorCode;
        record.paramsHash = detail::paramsHash(auditParams);
        record.approvalId = approvalId;
        const std::filesystem::path targetRoot =
            apiRoot.empty() ? projectRoot : apiRoot;
        const detail::ChangeTarget target =
            targetOverride != nullptr
                ? *targetOverride
                : detail::changeTargetFor(method, auditParams, result, targetRoot);
        record.change = target.change;
        record.document = target.document;
        record.asset = target.asset;
        record.etag = target.etag;
        record.handoffId = target.handoffId;
        return appendAudit(record);
    }

    void acceptLoop() {
        while (!stopping.load(std::memory_order_acquire)) {
            std::expected<bool, platform::PlatformError> ready;
            if (unixListener.valid()) {
                ready = unixListener.waitReadable(kPollTimeoutMs);
            } else if (tcpListener.valid()) {
                ready = tcpListener.waitReadable(kPollTimeoutMs);
            } else {
                break;
            }
            if (!ready.has_value()) break;
            if (!*ready) continue;

            auto accepted = unixListener.valid() ? unixListener.accept() : tcpListener.accept();
            if (!accepted.has_value()) {
                if (stopping.load(std::memory_order_acquire)) break;
                continue;
            }
            {
                std::lock_guard lock(activeMutex);
                if (active >= options.maxConnections) {
                    accepted->close();
                    continue;
                }
                ++active;
            }
            try {
                auto done = std::make_shared<std::atomic<bool>>(false);
                std::thread thread([this, client = std::move(*accepted), done]() mutable {
                    try {
                        handleConnection(std::move(client));
                    } catch (...) {
                        // handleConnection owns the socket value.
                    }
                    {
                        std::lock_guard lock(activeMutex);
                        --active;
                    }
                    done->store(true, std::memory_order_release);
                });
                std::lock_guard lock(workersMutex);
                workers.push_back(Worker{std::move(thread), std::move(done)});
            } catch (const std::exception&) {
                std::lock_guard lock(activeMutex);
                --active;
            }

            // Reap completed connection threads so a long-lived service does
            // not accumulate joinable thread handles.
            {
                std::lock_guard lock(workersMutex);
                for (auto it = workers.begin(); it != workers.end();) {
                    if (it->done->load(std::memory_order_acquire)) {
                        if (it->thread.joinable()) it->thread.join();
                        it = workers.erase(it);
                    } else {
                        ++it;
                    }
                }
            }
        }
    }
};

Server::Server(ServiceOptions options) : impl_(std::make_unique<Impl>(std::move(options))) {}

Server::~Server() { stop(); }

std::expected<void, ServiceError> Server::start() {
    if (impl_->started.load()) {
        return std::unexpected(detail::makeError(kRpcInternalError, "already-running",
                                                 "the service is already running"));
    }
    const detail::ProcessHardening hardening = detail::hardenProcess();
    impl_->coreDumpsDisabled = hardening.coreDumpsDisabled;
    impl_->processNotDumpable = hardening.notDumpable;
    impl_->dumpPolicyBestEffort = hardening.bestEffort;
    if (!hardening.coreDumpsDisabled && !hardening.bestEffort) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "core-dump-hardening-failed",
            "cannot disable core dumps for the key-holding service"));
    }
    if (impl_->options.maxMessageBytes == 0 || impl_->options.maxResponseBytes == 0 ||
        impl_->options.maxConnections == 0 || impl_->options.handshakeTimeoutMs == 0 ||
        impl_->options.connectionIdleTimeoutMs == 0 || impl_->options.mcpHttpWorkers == 0 ||
        impl_->options.mcpHttpRequestTimeoutMs == 0) {
        return std::unexpected(detail::makeError(
            kRpcInvalidParams, "invalid-options", "service caps must be greater than zero"));
    }
    if (impl_->options.connectionIdleTimeoutMs > 86'400'000) {
        return std::unexpected(detail::makeError(
            kRpcInvalidParams, "invalid-options",
            "connectionIdleTimeoutMs must be between 1 and 86400000"));
    }
    if (impl_->options.mcpHttpRequestTimeoutMs > 600'000) {
        return std::unexpected(detail::makeError(
            kRpcInvalidParams, "invalid-options",
            "mcpHttpRequestTimeoutMs must be between 1 and 600000"));
    }
    if (impl_->options.mcpHttpWorkers > 256) {
        return std::unexpected(detail::makeError(
            kRpcInvalidParams, "invalid-options", "mcpHttpWorkers must be between 1 and 256"));
    }
    if (impl_->options.vaultIdleTimeoutMs > kMaxVaultIdleTimeoutMs) {
        return std::unexpected(detail::makeError(
            kRpcInvalidParams, "invalid-options",
            "vaultIdleTimeoutMs must be between 0 and 86400000"));
    }
    if (impl_->options.maxPendingApprovals == 0 ||
        impl_->options.maxApprovalEntries < impl_->options.maxPendingApprovals) {
        return std::unexpected(detail::makeError(
            kRpcInvalidParams, "invalid-options",
            "approval caps must be non-zero and maxApprovalEntries must be at least "
            "maxPendingApprovals"));
    }
    if (!impl_->options.socketPath.empty() && !impl_->options.listenHost.empty()) {
        return std::unexpected(detail::makeError(
            kRpcInvalidParams, "invalid-options",
            "configure either a Unix socket or a TCP listener, not both"));
    }

    std::error_code error;
    impl_->projectRoot = detail::canonicalProjectPath(impl_->options.projectPath);
    if (!fs::is_directory(impl_->projectRoot, error) || error) {
        return std::unexpected(detail::makeError(
            kRpcInvalidParams, "project-not-found",
            "project directory does not exist: " + impl_->projectRoot.string(),
            nlohmann::json{{"path", impl_->projectRoot.string()}}));
    }
    // A previous service run may have left the sealed-project working tree
    // behind. No key is held at startup, so plaintext must not survive a restart.
    {
        std::unique_lock<std::shared_mutex> sealed(detail::sealedProjectMutex());
        auto removed = detail::removeSealedProjectWorktree(impl_->projectRoot);
        if (!removed.has_value()) return std::unexpected(removed.error());
    }
    impl_->auditPath =
        impl_->options.auditPath.empty() ? defaultAuditPath(impl_->projectRoot)
                                         : impl_->options.auditPath;
    auto audit = AuditLog::open(impl_->auditPath);
    if (!audit.has_value()) return std::unexpected(audit.error());
    impl_->audit = std::move(*audit);

    {
        std::lock_guard lock(impl_->tokenMutex);
        auto store = TokenStore::load(impl_->projectRoot, impl_->options.stateDir);
        if (!store.has_value()) return std::unexpected(store.error());
    }

    // A previous process may have stopped mid-execution. Mark those entries
    // failed once so they are never auto-retried. A corrupt store is reported
    // by approval calls; read-only work still starts.
    (void)detail::recoverInterruptedApprovals(impl_->projectRoot);

    std::expected<void, ServiceError> bound =
        impl_->options.listenHost.empty() ? impl_->bindUnix() : impl_->bindTcp();
    if (!bound.has_value()) return bound;

    impl_->stopping.store(false);
    impl_->started.store(true);
    try {
        impl_->acceptThread = std::thread([impl = impl_.get()] {
            try {
                impl->acceptLoop();
            } catch (...) {
                impl->requestStop();
            }
        });
    } catch (const std::system_error& error) {
        impl_->started.store(false);
        impl_->requestStop();
        return std::unexpected(detail::makeError(
            kRpcInternalError, "thread-start-failed",
            std::string("cannot start the accept thread: ") + error.what()));
    }

    if (impl_->options.mcpHttpEnabled) {
        detail::McpHttpConfig httpConfig;
        httpConfig.host = impl_->options.mcpHttpHost.empty() ? "127.0.0.1"
                                                             : impl_->options.mcpHttpHost;
        httpConfig.port = impl_->options.mcpHttpPort;
        httpConfig.projectPath = impl_->projectRoot;
        if (!impl_->socketPath.empty()) {
            httpConfig.socketPath = impl_->socketPath;
        } else {
            httpConfig.tcpHost = normalizeHost(impl_->options.listenHost);
            httpConfig.tcpPort = impl_->boundPort;
        }
        httpConfig.docsRoot = impl_->options.mcpDocsRoot;
        httpConfig.examplesRoot = impl_->options.mcpExamplesRoot;
        httpConfig.maxBodyBytes = impl_->options.maxMessageBytes;
        httpConfig.maxResponseBytes = impl_->options.maxResponseBytes;
        httpConfig.maxConnections = impl_->options.maxConnections;
        httpConfig.workers = impl_->options.mcpHttpWorkers;
        httpConfig.requestTimeoutMs = impl_->options.mcpHttpRequestTimeoutMs;
        httpConfig.serverVersion = kMcpServerVersion;
        impl_->mcpHttp = std::make_unique<detail::McpHttpServer>(std::move(httpConfig));
        auto httpStarted = impl_->mcpHttp->start();
        if (!httpStarted.has_value()) {
            impl_->mcpHttp.reset();
            impl_->requestStop();
            if (impl_->acceptThread.joinable()) impl_->acceptThread.join();
            impl_->started.store(false);
            return httpStarted;
        }
        {
            std::lock_guard lock(impl_->mcpEndpointMutex);
            impl_->mcpHttpEndpoint = impl_->mcpHttp->endpoint();
        }
    }
    {
        std::lock_guard lock(impl_->idleMutex);
        impl_->idleStop = false;
    }
    try {
        impl_->idleThread = std::thread([impl = impl_.get()] { impl->idleLoop(); });
    } catch (const std::system_error& error) {
        impl_->requestStop();
        if (impl_->acceptThread.joinable()) impl_->acceptThread.join();
        if (impl_->mcpHttp) {
            impl_->mcpHttp->stop();
            impl_->mcpHttp.reset();
        }
        impl_->started.store(false);
        return std::unexpected(detail::makeError(
            kRpcInternalError, "thread-start-failed",
            std::string("cannot start the vault idle thread: ") + error.what()));
    }
    return {};
}

void Server::stop() {
    if (!impl_ || !impl_->started.exchange(false)) return;
    // Stop accepting new HTTP requests first, but keep the object alive until
    // in-flight service workers have finished reading its endpoint.
    if (impl_->mcpHttp) impl_->mcpHttp->stop();
    impl_->requestStop();
    if (impl_->acceptThread.joinable()) impl_->acceptThread.join();
    impl_->unixListener.close();
    impl_->tcpListener.close();
    if (!impl_->socketPath.empty()) {
        std::error_code error;
        fs::remove(impl_->socketPath, error);
    }

    std::vector<Impl::Worker> workers;
    {
        std::lock_guard lock(impl_->workersMutex);
        workers.swap(impl_->workers);
    }
    for (auto& worker : workers) {
        if (worker.thread.joinable()) worker.thread.join();
    }
    if (impl_->idleThread.joinable()) {
        {
            std::lock_guard lock(impl_->idleMutex);
            impl_->idleStop = true;
        }
        impl_->idleCv.notify_all();
        impl_->idleThread.join();
    }
    {
        std::lock_guard lock(impl_->mcpEndpointMutex);
        impl_->mcpHttpEndpoint.clear();
    }
    impl_->mcpHttp.reset();
    {
        std::unique_lock<std::shared_mutex> sealed(detail::sealedProjectMutex());
        (void)detail::removeSealedProjectWorktree(impl_->projectRoot);
    }
}

bool Server::running() const {
    if (!impl_->started.load() || impl_->stopping.load()) return false;
    if (impl_->mcpHttp && !impl_->mcpHttp->running()) return false;
    return true;
}

std::string Server::endpoint() const { return impl_->endpoint; }

std::uint16_t Server::port() const { return impl_->boundPort; }

std::string Server::mcpHttpEndpoint() const {
    std::lock_guard lock(impl_->mcpEndpointMutex);
    return impl_->mcpHttpEndpoint;
}

std::uint16_t Server::mcpHttpPort() const {
    return impl_->mcpHttp ? impl_->mcpHttp->port() : 0;
}

std::uint64_t Server::handledRequests() const {
    return impl_->handled.load(std::memory_order_relaxed);
}

}  // namespace voyabon::service

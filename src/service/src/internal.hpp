// voyabon-service - internal helpers shared by the service implementation.
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/api.hpp"
#include "voyabon/service.hpp"

namespace voyabon::service::detail {

class VaultKeyHolder;

ServiceError makeError(int code, std::string serviceCode, std::string message,
                       nlohmann::json data = nlohmann::json::object());
ServiceError fromApiError(const api::ApiError& error);
ServiceError fromVaultError(const core::ErrorRecord& error);

/// Stable FNV-1a hash of canonical params. Never store raw params in the audit
/// log; callers must redact secrets before hashing.
std::string paramsHash(const nlohmann::json& params);

/// Validate a parsed local JSON-RPC response for `requestId` and return its
/// result. Shared by the client and the response-JSON fuzz target.
std::expected<nlohmann::json, ServiceError>
interpretServiceResponse(const nlohmann::json& response, const nlohmann::json& requestId);

/// Serializes project mutations within the service process. Recursive so an
/// approval handler can hold it across its precondition recheck and dispatch.
/// Read handlers do not take it; atomic writes and ETags protect concurrent reads.
std::recursive_mutex& projectMutationMutex();

std::expected<std::string, ServiceError> randomHex(std::size_t bytes);
bool constantTimeEquals(const std::string& a, const std::string& b);
std::filesystem::path canonicalProjectPath(const std::filesystem::path& path);

/// Best-effort process hardening for a key-holding service: disable core dumps
/// (fatal if the limit cannot be lowered) and, on Linux, clear the dumpable
/// flag. Returns which controls succeeded.
struct ProcessHardening {
    bool coreDumpsDisabled = false;
    bool notDumpable = false;
    bool bestEffort = false;
};
ProcessHardening hardenProcess();

std::expected<void, ServiceError> ensurePrivateDirectory(const std::filesystem::path& path);
inline constexpr std::uint64_t kMaxServiceWriteBytes = 128ull << 20;
std::expected<void, ServiceError> writeFileAtomic0600(
    const std::filesystem::path& path, const std::string& text,
    std::uint64_t maxBytes = kMaxServiceWriteBytes);
std::expected<void, ServiceError> writeFileAtomic0600Bytes(
    const std::filesystem::path& path, std::span<const std::uint8_t> bytes,
    std::uint64_t maxBytes = kMaxServiceWriteBytes);

/// Resolve a project-relative path and reject absolute/traversal escapes.
std::expected<std::filesystem::path, ServiceError>
resolveReadPath(const std::filesystem::path& projectRoot, const std::string& value);
std::expected<std::filesystem::path, ServiceError>
resolveWritePath(const std::filesystem::path& projectRoot, const std::string& value);
/// Like resolveWritePath but never creates parent directories; used by
/// approval previews so planning a write has no side effects.
std::expected<std::filesystem::path, ServiceError>
resolveWritePathDryRun(const std::filesystem::path& projectRoot, const std::string& value);
std::expected<std::filesystem::path, ServiceError>
resolveImportPath(const std::filesystem::path& projectRoot,
                  const std::vector<std::filesystem::path>& importRoots,
                  const std::string& value);

/// Audit append callback exposed to dispatch handlers (approval decisions and
/// executed queued writes need to append records while holding the approval
/// lock).
using AuditAppend = std::function<std::expected<std::uint64_t, ServiceError>(AuditRecord)>;

struct DispatchContext {
    std::filesystem::path projectPath;
    // Root the typed API reads/writes while serving a sealed project. It is the
    // service-owned working tree while the project is sealed and unlocked, and
    // plain empty otherwise (document helpers then use projectPath). Vault and
    // object paths always use projectPath so AAD and service state stay stable.
    std::filesystem::path apiRoot;
    std::filesystem::path stateDir;
    std::vector<std::filesystem::path> importRoots;
    std::uint32_t maxSimulationMatches = kDefaultMaxSimulationMatches;
    std::uint32_t maxPendingApprovals = kDefaultMaxPendingApprovals;
    std::uint32_t maxApprovalEntries = kDefaultMaxApprovalEntries;
    std::uint64_t activeClients = 0;
    std::uint64_t lastAuditSeq = 0;
    std::uint64_t tokenCount = 0;
    std::uint64_t pendingApprovals = 0;
    std::string endpoint;
    std::string mcpHttpEndpoint;
    std::string tokenId;
    std::string tokenName;
    std::string tokenRole;
    // Token that owns a queued write when an approval is executed by an admin.
    // Empty for ordinary requests; asset-lock enforcement uses it instead of
    // tokenId so a queued write keeps its original owner.
    std::string writeOwnerTokenId;
    std::string clientName;
    std::string clientVersion;
    std::vector<Scope> tokenScopes;
    ApprovalMode approval = ApprovalMode::Auto;
    std::filesystem::path docsRoot;
    // Audit log backing the document history view. Explicit --audit-log paths
    // are reflected here; empty falls back to defaultAuditPath(projectPath).
    std::filesystem::path auditPath;
    AuditAppend auditAppend;
    // Process hardening state for diagnostics (Phase 6).
    bool coreDumpsDisabled = false;
    bool processNotDumpable = false;
    bool dumpPolicyBestEffort = false;
    // Service-held vault key (Phase 6). Non-owning; the Server owns the holder.
    VaultKeyHolder* vaultKey = nullptr;
};

/// Root that project documents (cards/decks/templates/assets/DSL) live under for
/// this request. Sealed projects are served from their working tree.
inline const std::filesystem::path& documentRoot(const DispatchContext& context) {
    return context.apiRoot.empty() ? context.projectPath : context.apiRoot;
}

using Handler = std::function<std::expected<nlohmann::json, ServiceError>(
    api::Client& client, const nlohmann::json& params, const DispatchContext& context)>;

struct MethodSpec {
    std::string name;
    std::vector<Scope> scopes;
    std::string description;
    bool handshake = false;
    Handler handler;
};

const std::vector<MethodSpec>& methods();
const MethodSpec* findMethod(const std::string& name);

std::expected<nlohmann::json, ServiceError>
dispatch(api::Client& client, const std::string& method, const nlohmann::json& params,
         const DispatchContext& context);

/// Code-mode handlers (P5.6). `codeSearch` is read-only; `codeExecute` routes
/// every script host call through the same scoped/audited service dispatch and
/// queues writes for queue-mode tokens.
std::expected<nlohmann::json, ServiceError>
codeSearch(const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
codeExecute(api::Client& client, const nlohmann::json& params,
            const DispatchContext& context);

bool requiresScope(const MethodSpec& method, Scope scope);

/// True when a method mutates project state for these params. Most write
/// methods are static; `check.run` writes only when compiling, and
/// `simulation.massSimulate`/`simulation.balance` write only when a log path is
/// present. Dynamic write checks keep approval and scopes honest.
bool requiresWriteForParams(const MethodSpec& method, const nlohmann::json& params);

/// True when a write-class method may be queued for approval. Asset-lock
/// metadata is executed immediately by an authorized token.
bool isQueueableWrite(const std::string& method);

/// Internal parameter-validation exception; dispatch converts it to a stable
/// `invalid-params` ServiceError. It never crosses the public service boundary.
struct ParamError {
    ServiceError error;
};

[[noreturn]] void paramError(std::string serviceCode, std::string message,
                             nlohmann::json data = nlohmann::json::object());

/// JSON parameter helpers with stable errors.
void requireObject(const nlohmann::json& value, const std::string& field);
std::string requireString(const nlohmann::json& params, const std::string& field,
                          bool allowEmpty = false);
std::optional<std::string> optionalString(const nlohmann::json& params,
                                          const std::string& field);
bool optionalBool(const nlohmann::json& params, const std::string& field, bool fallback);
std::uint32_t requireUint32(const nlohmann::json& params, const std::string& field,
                            std::uint32_t minimum, std::uint32_t maximum,
                            std::uint32_t fallback);
std::optional<std::uint64_t> optionalSeedHash(const nlohmann::json& params,
                                             const std::string& field);
std::optional<std::uint64_t> optionalUint64(const nlohmann::json& params,
                                            const std::string& field);
std::vector<std::string> optionalStringArray(const nlohmann::json& params,
                                             const std::string& field);

/// Typed parsers shared by dispatch handlers and approval previews.
core::CardDefinition parseCard(const nlohmann::json& params);
core::EffectRecord parseEffect(const nlohmann::json& params);
core::Deck parseDeck(const nlohmann::json& params);
api::AssetMetadataPatch parseAssetPatch(const nlohmann::json& params);
api::CardTemplate parseTemplate(const nlohmann::json& params);

std::optional<std::filesystem::path> optionalWritePath(const nlohmann::json& params,
                                                       const std::string& field,
                                                       const DispatchContext& context);
std::filesystem::path requiredReadPath(const nlohmann::json& params, const std::string& field,
                                       const DispatchContext& context);
std::filesystem::path requiredWritePath(const nlohmann::json& params, const std::string& field,
                                        const DispatchContext& context);
std::uint32_t cappedMatches(const nlohmann::json& params, const DispatchContext& context,
                            const std::uint32_t maximum);
std::uint32_t jobsParam(const nlohmann::json& params);

template <typename T>
nlohmann::json toJsonArray(const std::vector<T>& values) {
    nlohmann::json array = nlohmann::json::array();
    for (const auto& value : values) array.push_back(value.toJSON());
    return array;
}

}  // namespace voyabon::service::detail

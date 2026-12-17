// voyabon-service - sealed object APIs over voyabon-vault (Phase 6).
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "internal.hpp"
#include "vault_key.hpp"

namespace voyabon::service::detail {

// Per-call plaintext cap. Binary content is accepted as 0x-prefixed hex, so the
// wire form can be up to twice this size; the transport cap is separate.
inline constexpr std::uint64_t kMaxObjectPlaintextBytes = 1ull << 20;
inline constexpr std::string_view kObjectVersion = "v1";

std::filesystem::path defaultVaultEnvelopePath(const std::filesystem::path& projectRoot);
/// Persistent project id stored in `sealed/manifest.json` (when sealed) or
/// `project.json` (`project_id`). Returns empty when no id has been assigned.
std::string projectVaultId(const std::filesystem::path& projectRoot);
/// Resolve the persistent project id or migrate/create one. Checks the sealed
/// manifest and project.json first, then any legacy key envelope (hint or
/// default path) so old object ciphertext stays readable, and finally generates
/// a random `proj_<32 hex>` id. Newly discovered legacy ids are persisted into
/// `project.json` when it is present as plaintext.
std::expected<std::string, ServiceError>
ensureProjectVaultId(const std::filesystem::path& projectRoot,
                     const std::filesystem::path& envelopeHint = {});
bool isValidProjectVaultId(const std::string& id);

/// Validate a virtual object path (no absolute paths, traversal, or odd
/// characters) and return its canonical generic form.
std::expected<std::string, ServiceError> canonicalObjectPath(const std::string& value);

std::filesystem::path sealedObjectPath(const std::filesystem::path& projectRoot,
                                       const std::string& canonicalPath);

/// FNV-1a of the sealed bytes, or "0x0" when the file is absent/unreadable.
std::string sealedObjectEtag(const std::filesystem::path& path);

/// Decode the mutually exclusive `content`/`contentHex` params into plaintext.
std::expected<std::vector<std::uint8_t>, ServiceError>
objectContent(const nlohmann::json& params);

// Service methods. Signatures match detail::Handler.
std::expected<nlohmann::json, ServiceError>
vaultCreate(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
vaultUnlock(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
vaultRecover(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
vaultRecovery(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
vaultRecoveryShamir(api::Client& client, const nlohmann::json& params,
                    const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
vaultRotate(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
vaultRotateProject(api::Client& client, const nlohmann::json& params,
                   const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
vaultLock(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
vaultStatus(api::Client& client, const nlohmann::json& params, const DispatchContext& context);

std::expected<nlohmann::json, ServiceError>
objectList(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
objectRead(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
objectView(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
objectWrite(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
objectDelete(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
objectHistory(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
objectDiff(api::Client& client, const nlohmann::json& params, const DispatchContext& context);

}  // namespace voyabon::service::detail

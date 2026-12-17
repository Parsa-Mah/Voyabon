// voyabon-service - sealed project storage (Phase 6).
//
// A sealed card project keeps its documents (project.json, match/duel configs,
// cards, decks, templates, and assets) as XChaCha20-Poly1305 sealed objects
// under `sealed/objects` at the project root, with a canonical
// `sealed/manifest.json` that records the sealed paths and content hashes.
// Ciphertext is Git-visible; plaintext exists only in an owner-only service
// working tree (`.voyabon/worktree`) while the vault is unlocked. The service
// is the only supported access path for a sealed project.
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "internal.hpp"

namespace voyabon::service::detail {

inline constexpr std::uint32_t kMinSealedProjectFormatVersion = 1;
/// Version 2 records the persistent random project id; version 1 manifests
/// remain readable and keep their stored (possibly path-derived) project id.
inline constexpr std::uint32_t kSealedProjectFormatVersion = 2;
inline constexpr std::string_view kSealedProjectObjectVersion = "seal-v1";
inline constexpr std::uint64_t kMaxSealedProjectFileBytes = 64ull << 20;   // 64 MiB
inline constexpr std::uint64_t kMaxSealedProjectTotalBytes = 512ull << 20; // 512 MiB
inline constexpr std::size_t kMaxSealedProjectFiles = 4096;

struct SealedProjectEntry {
    std::string path;           // project-relative canonical path
    std::uint64_t bytes = 0;    // plaintext bytes
    std::string plaintextEtag;  // FNV-1a of the plaintext bytes
    std::string sealedEtag;     // FNV-1a of the sealed file bytes

    bool operator==(const SealedProjectEntry& other) const;
    nlohmann::json toJSON() const;
};

struct SealedProjectState {
    bool sealed = false;
    std::string projectId;
    std::uint64_t totalBytes = 0;
    std::vector<SealedProjectEntry> objects;

    nlohmann::json toJSON() const;
};

std::filesystem::path sealedProjectDirectory(const std::filesystem::path& projectRoot);
std::filesystem::path sealedProjectManifestPath(const std::filesystem::path& projectRoot);
std::filesystem::path sealedProjectObjectsDirectory(const std::filesystem::path& projectRoot);
std::filesystem::path sealedProjectWorktreePath(const std::filesystem::path& projectRoot);
std::filesystem::path sealedProjectObjectPath(const std::filesystem::path& projectRoot,
                                              const std::string& canonicalPath);

/// Read and validate the seal manifest. A missing manifest is an unsealed
/// project; a malformed or mismatched manifest fails closed.
std::expected<SealedProjectState, ServiceError>
readSealedProjectState(const std::filesystem::path& projectRoot);

/// Parse one manifest document for a fixed project id. Exposed for fuzz tests;
/// the service always uses readSealedProjectState on the real manifest path.
std::expected<SealedProjectState, ServiceError>
parseSealedProjectManifest(std::string_view projectId, std::string_view text);

/// Service-wide shared/exclusive lock for sealed-project state. Document
/// requests hold it shared; seal, unseal, materialize, and worktree removal
/// hold it exclusively so a migration cannot race an in-flight API call.
std::shared_mutex& sealedProjectMutex();

/// Methods that read or write project documents and therefore need the sealed
/// working tree (everything except service/vault/object/approval metadata,
/// status, the seal lifecycle, and the direct project document adapters).
bool requiresProjectData(const std::string& method);

/// Materialize the sealed project into the owner-only working tree when it is
/// absent. Requires an unlocked project key; no-op for unsealed projects.
std::expected<void, ServiceError>
ensureSealedProjectWorktree(const std::filesystem::path& projectRoot,
                            const vault::ProjectKey& key);

/// Remove the working tree (plaintext copy). Safe when it does not exist.
std::expected<void, ServiceError>
removeSealedProjectWorktree(const std::filesystem::path& projectRoot);

/// Seal project files that changed since the manifest was written. No-op for
/// unsealed projects.
std::expected<void, ServiceError>
resealSealedProjectChanges(const std::filesystem::path& projectRoot,
                           const vault::ProjectKey& key);

/// Open and authenticate one manifest entry. Verifies both manifest hashes and
/// returns the plaintext bytes. Requires the unlocked project key.
std::expected<std::vector<std::uint8_t>, ServiceError>
openSealedProjectEntry(const std::filesystem::path& projectRoot,
                       const vault::ProjectKey& key, const std::string& projectId,
                       const SealedProjectEntry& entry);

/// True when a canonical project path is part of the sealable document set.
bool isSealableProjectPath(const std::string& path);

/// List the project documents covered by sealing. Works for sealed and
/// unsealed projects; the result is sorted and excludes `assets/.cache`.
std::expected<std::vector<std::string>, ServiceError>
listSealableProjectFiles(const std::filesystem::path& projectRoot);

/// Recompute every manifest `sealed_etag` from the current ciphertext. Used
/// after a project-KEK rotation changes headers without changing plaintext.
std::expected<void, ServiceError>
refreshSealedProjectHashes(const std::filesystem::path& projectRoot);

// Service methods. Signatures match detail::Handler.
std::expected<nlohmann::json, ServiceError>
projectSealStatus(api::Client& client, const nlohmann::json& params,
                  const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
projectSeal(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
projectUnseal(api::Client& client, const nlohmann::json& params,
              const DispatchContext& context);

}  // namespace voyabon::service::detail

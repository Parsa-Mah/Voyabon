// voyabon-service - internal helpers shared by the vault_store implementation files.
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "internal.hpp"
#include "voyabon/vault.hpp"
#include "vault_store.hpp"

namespace voyabon::service::detail {

inline constexpr std::size_t kMaxPassphraseBytes = 1024;
inline constexpr std::uint64_t kMaxSealedBytes = kMaxObjectPlaintextBytes + (2ull << 20);
inline constexpr std::size_t kMaxObjectHistoryEntries = 20;

std::filesystem::path objectsDirectory(const std::filesystem::path& projectRoot);
std::filesystem::path historyDirectory(const std::filesystem::path& projectRoot);
std::filesystem::path objectHistoryDirectory(const std::filesystem::path& projectRoot,
                                             const std::string& canonicalPath);
std::mutex& objectMutationMutex();

vault::ObjectContext objectContextFor(const std::filesystem::path& projectRoot,
                                      const std::string& canonicalPath, std::string_view version);
vault::ObjectContext objectContext(const DispatchContext& context,
                                   const std::string& canonicalPath);

std::expected<std::string, ServiceError> readFileBounded(const std::filesystem::path& path,
                                                         std::uint64_t maxBytes);

struct HistoryEntry {
    std::uint64_t revision = 0;
    std::string version;
    std::filesystem::path path;
    std::uint64_t sealedBytes = 0;
};

std::vector<HistoryEntry> listHistory(const std::filesystem::path& projectRoot,
                                      const std::string& canonicalPath);
std::uint64_t nextRevision(const std::vector<HistoryEntry>& history);
std::string historyEntryName(std::uint64_t revision, std::string_view version);
bool parseHistoryEntryName(const std::string& filename, std::uint64_t& revision,
                           std::string& version);
void pruneHistory(const std::filesystem::path& projectRoot, const std::string& canonicalPath);
std::expected<void, ServiceError> removeObjectHistory(const std::filesystem::path& projectRoot,
                                                      const std::string& canonicalPath);
std::expected<void, ServiceError> archiveCurrentObject(const std::filesystem::path& projectRoot,
                                                       const std::string& canonicalPath);

struct ResolvedRevision {
    std::filesystem::path file;
    std::uint64_t revision = 0;
    std::string version;
    bool current = false;
    std::string etag;
    std::uint64_t sealedBytes = 0;
};

ResolvedRevision makeResolved(const std::filesystem::path& file, std::uint64_t revision,
                              std::string version, bool current);
std::optional<ResolvedRevision> findRevision(const std::filesystem::path& projectRoot,
                                             const std::string& canonicalPath,
                                             const std::string& etag);
nlohmann::json revisionJson(const ResolvedRevision& revision, std::size_t plaintextBytes);

std::expected<void, ServiceError> checkExpectedEtag(const nlohmann::json& params,
                                                    const std::string& actual);
std::filesystem::path envelopePathFor(const nlohmann::json& params, const DispatchContext& context,
                                      bool forWrite);

struct RotationRecovery {
    std::string action;
    std::size_t files = 0;
};

bool rotationJournalPending(const std::filesystem::path& projectRoot);
std::expected<std::optional<RotationRecovery>, ServiceError>
recoverProjectKeyRotation(const DispatchContext& context, std::string_view passphrase,
                          const std::filesystem::path& envelopePath, const std::string& projectId);

}  // namespace voyabon::service::detail

// voyabon-service - project-key rotation journal, rollback, and handlers.
#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "project_seal.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/util.hpp"
#include "voyabon/vault.hpp"
#include "vault_store.hpp"
#include "vault_store_internal.hpp"

namespace voyabon::service::detail {

namespace fs = std::filesystem;

constexpr std::uint32_t kRotationJournalVersion = 1;
constexpr std::size_t kMaxRotationFiles = 65536;
constexpr std::uint64_t kMaxRotationJournalBytes = 64ull << 20;
constexpr std::uint64_t kMaxRotationManifestBytes = 16ull << 20;

enum class RotationStore { Object, History, Sealed };

struct RotationFile {
    RotationStore store = RotationStore::Object;
    fs::path file;
    std::string path;
    std::string version;
    std::uint64_t revision = 0;
    std::vector<std::uint8_t> header;
};

struct RotationJournal {
    std::string projectId;
    std::array<std::uint8_t, vault::kKeyIdBytes> oldKeyId{};
    std::array<std::uint8_t, vault::kKeyIdBytes> newKeyId{};
    vault::KeyEnvelope oldEnvelope;
    std::optional<std::string> manifest;
    std::vector<RotationFile> files;
};

const char* rotationStoreName(RotationStore store) {
    switch (store) {
        case RotationStore::Object:
            return "object";
        case RotationStore::History:
            return "history";
        case RotationStore::Sealed:
            return "sealed";
    }
    return "object";
}

std::optional<RotationStore> rotationStoreFromName(const std::string& name) {
    if (name == "object") return RotationStore::Object;
    if (name == "history") return RotationStore::History;
    if (name == "sealed") return RotationStore::Sealed;
    return std::nullopt;
}

bool safeRotationVersion(const std::string& version) {
    if (version.empty() || version.size() > 256 || version == "." || version == "..") {
        return false;
    }
    for (const char character : version) {
        const bool allowed = (character >= 'a' && character <= 'z') ||
                             (character >= 'A' && character <= 'Z') ||
                             (character >= '0' && character <= '9') || character == '.' ||
                             character == '_' || character == '-';
        if (!allowed) return false;
    }
    return true;
}

fs::path rotationJournalPath(const fs::path& projectRoot) {
    return projectRoot / ".voyabon" / "project-key-rotation.json";
}

bool rotationJournalPending(const fs::path& projectRoot) {
    std::error_code error;
    return fs::is_regular_file(rotationJournalPath(projectRoot), error) && !error;
}

std::uint64_t rotationUintField(const nlohmann::json& json, const char* key) {
    const auto found = json.find(key);
    if (found == json.end() || !found->is_number_integer()) return 0;
    if (found->is_number_unsigned()) return found->get<std::uint64_t>();
    const std::int64_t value = found->get<std::int64_t>();
    return value < 0 ? 0 : static_cast<std::uint64_t>(value);
}

std::optional<std::array<std::uint8_t, vault::kKeyIdBytes>> parseKeyId(std::string text) {
    auto decoded = core::hexDecode(text, vault::kKeyIdBytes);
    if (!decoded.has_value()) return std::nullopt;
    std::array<std::uint8_t, vault::kKeyIdBytes> id{};
    std::copy(decoded->begin(), decoded->end(), id.begin());
    return id;
}

std::optional<std::vector<std::uint8_t>> parseHeaderHex(const std::string& text,
                                                        std::size_t maxBytes) {
    auto bytes = core::hexDecode(text);
    if (!bytes.has_value() || bytes->empty() || bytes->size() > maxBytes) return std::nullopt;
    return bytes;
}

std::uint64_t rotationMaxBytes(RotationStore store) {
    return store == RotationStore::Sealed ? kMaxSealedProjectFileBytes + (2ull << 20)
                                          : kMaxSealedBytes;
}

vault::ObjectContext rotationContext(const fs::path& projectRoot, const RotationFile& file) {
    return vault::ObjectContext{projectVaultId(projectRoot), file.path, file.version};
}

fs::path rotationFilePath(const fs::path& projectRoot, RotationStore store, const std::string& path,
                          const std::string& version, std::uint64_t revision) {
    switch (store) {
        case RotationStore::Object:
            return sealedObjectPath(projectRoot, path);
        case RotationStore::History:
            return objectHistoryDirectory(projectRoot, path) / historyEntryName(revision, version);
        case RotationStore::Sealed:
            return sealedProjectObjectPath(projectRoot, path);
    }
    return {};
}

std::expected<std::optional<RotationJournal>, ServiceError>
readRotationJournal(const fs::path& projectRoot, const std::string& projectId) {
    const fs::path path = rotationJournalPath(projectRoot);
    std::error_code error;
    if (!fs::exists(path, error)) {
        if (error) {
            return std::unexpected(makeError(
                kRpcInternalError, "rotation-journal-read-failed",
                "cannot inspect the project-key rotation journal",
                nlohmann::json{{"path", path.generic_string()}, {"error", error.message()}}));
        }
        return std::optional<RotationJournal>{};
    }
    auto text = readFileBounded(path, kMaxRotationJournalBytes);
    if (!text.has_value()) return std::unexpected(text.error());

    nlohmann::json json;
    try {
        json = nlohmann::json::parse(*text);
    } catch (const nlohmann::json::exception&) {
        return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                         "project-key rotation journal is not valid JSON"));
    }
    if (!json.is_object() || rotationUintField(json, "format_version") != kRotationJournalVersion ||
        core::jsonStringField(json, "project_id") != projectId) {
        return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                         "project-key rotation journal has an invalid header"));
    }
    auto oldKeyId = parseKeyId(core::jsonStringField(json, "old_key_id"));
    auto newKeyId = parseKeyId(core::jsonStringField(json, "new_key_id"));
    if (!oldKeyId.has_value() || !newKeyId.has_value()) {
        return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                         "project-key rotation journal has invalid key ids"));
    }
    const auto envelopeIt = json.find("old_envelope");
    if (envelopeIt == json.end() || !envelopeIt->is_object()) {
        return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                         "project-key rotation journal has no old envelope"));
    }
    auto oldEnvelope = vault::KeyEnvelope::fromJSON(*envelopeIt);
    if (!oldEnvelope.has_value() || oldEnvelope->projectId != projectId ||
        oldEnvelope->wrappedProjectKey.keyId != *oldKeyId) {
        return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                         "project-key rotation journal old envelope is invalid"));
    }

    RotationJournal journal;
    journal.projectId = projectId;
    journal.oldKeyId = *oldKeyId;
    journal.newKeyId = *newKeyId;
    journal.oldEnvelope = std::move(*oldEnvelope);
    if (const auto manifestIt = json.find("manifest"); manifestIt != json.end()) {
        if (!manifestIt->is_string()) {
            return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                             "project-key rotation journal manifest is invalid"));
        }
        if (manifestIt->get_ref<const std::string&>().size() > kMaxRotationManifestBytes) {
            return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                             "project-key rotation journal manifest is too large"));
        }
        journal.manifest = manifestIt->get<std::string>();
    }

    const auto filesIt = json.find("files");
    if (filesIt == json.end() || !filesIt->is_array() || filesIt->size() > kMaxRotationFiles) {
        return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                         "project-key rotation journal has an invalid file list"));
    }
    for (const auto& item : *filesIt) {
        if (!item.is_object()) {
            return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                             "project-key rotation journal entry is invalid"));
        }
        auto store = rotationStoreFromName(core::jsonStringField(item, "store"));
        auto canonical = canonicalObjectPath(core::jsonStringField(item, "path"));
        const std::string version = core::jsonStringField(item, "version");
        if (!store.has_value() || !canonical.has_value() || !safeRotationVersion(version)) {
            return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                             "project-key rotation journal entry is invalid"));
        }
        const std::uint64_t revision = rotationUintField(item, "revision");
        if (*store == RotationStore::History && revision == 0) {
            return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                             "project-key rotation history entry has no revision"));
        }
        auto header =
            parseHeaderHex(core::jsonStringField(item, "header"), vault::kMaxObjectHeaderBytes);
        if (!header.has_value()) {
            return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                             "project-key rotation journal header is invalid"));
        }
        RotationFile file;
        file.store = *store;
        file.file = rotationFilePath(projectRoot, *store, *canonical, version, revision);
        file.path = *canonical;
        file.version = version;
        file.revision = revision;
        file.header = std::move(*header);
        journal.files.push_back(std::move(file));
    }
    return std::optional<RotationJournal>{std::move(journal)};
}

std::expected<void, ServiceError> writeRotationJournal(const fs::path& projectRoot,
                                                       const RotationJournal& journal) {
    nlohmann::json files = nlohmann::json::array();
    for (const auto& file : journal.files) {
        nlohmann::json entry{{"header", core::hexEncode(file.header)},
                             {"path", file.path},
                             {"store", rotationStoreName(file.store)},
                             {"version", file.version}};
        if (file.store == RotationStore::History) entry["revision"] = file.revision;
        files.push_back(std::move(entry));
    }
    nlohmann::json json{{"files", std::move(files)},
                        {"format_version", kRotationJournalVersion},
                        {"new_key_id", core::hexEncode(journal.newKeyId)},
                        {"old_envelope", journal.oldEnvelope.toJSON()},
                        {"old_key_id", core::hexEncode(journal.oldKeyId)},
                        {"project_id", journal.projectId}};
    if (journal.manifest.has_value()) json["manifest"] = *journal.manifest;
    const std::string text = json.dump(2) + "\n";
    if (text.size() > kMaxRotationJournalBytes) {
        return std::unexpected(makeError(kRpcCapExceeded, "rotation-journal-too-large",
                                         "project-key rotation journal exceeds the size cap",
                                         nlohmann::json{{"maximum", kMaxRotationJournalBytes}}));
    }
    return writeFileAtomic0600(rotationJournalPath(projectRoot), text);
}

std::expected<void, ServiceError>
restoreRotationFileHeader(const RotationFile& file, std::span<const std::uint8_t> originalHeader) {
    auto bytes = readFileBounded(file.file, rotationMaxBytes(file.store));
    if (!bytes.has_value()) return std::unexpected(bytes.error());
    auto currentHeader = vault::sealedObjectHeader(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size()));
    if (!currentHeader.has_value()) return std::unexpected(fromVaultError(currentHeader.error()));
    std::string restored(reinterpret_cast<const char*>(originalHeader.data()),
                         originalHeader.size());
    restored.append(*bytes, currentHeader->size(), bytes->size() - currentHeader->size());
    return writeFileAtomic0600(file.file, restored);
}

std::expected<void, ServiceError> rollbackRotation(const fs::path& projectRoot,
                                                   const RotationJournal& journal) {
    for (const auto& file : journal.files) {
        auto restored = restoreRotationFileHeader(file, file.header);
        if (!restored.has_value()) return std::unexpected(restored.error());
    }
    if (journal.manifest.has_value()) {
        auto written =
            writeFileAtomic0600(sealedProjectManifestPath(projectRoot), *journal.manifest);
        if (!written.has_value()) return std::unexpected(written.error());
    }
    std::error_code error;
    fs::remove(rotationJournalPath(projectRoot), error);
    if (error) {
        return std::unexpected(
            makeError(kRpcInternalError, "rotation-journal-remove-failed",
                      "project-key rotation rolled back but its journal could not be removed",
                      nlohmann::json{{"error", error.message()}}));
    }
    return {};
}

std::expected<std::vector<RotationFile>, ServiceError>
enumerateRotationFiles(const fs::path& projectRoot) {
    std::vector<RotationFile> files;
    const auto addFile = [&](RotationStore store, const fs::path& file, const std::string& path,
                             const std::string& version,
                             std::uint64_t revision) -> std::expected<void, ServiceError> {
        auto bytes = readFileBounded(file, rotationMaxBytes(store));
        if (!bytes.has_value()) return std::unexpected(bytes.error());
        auto header = vault::sealedObjectHeader(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size()));
        if (!header.has_value()) return std::unexpected(fromVaultError(header.error()));
        files.push_back(RotationFile{store, file, path, version, revision, std::move(*header)});
        if (files.size() > kMaxRotationFiles) {
            return std::unexpected(makeError(kRpcCapExceeded, "rotation-too-many-files",
                                             "project-key rotation exceeds the file-count cap",
                                             nlohmann::json{{"maximum", kMaxRotationFiles}}));
        }
        return {};
    };

    const fs::path objects = objectsDirectory(projectRoot);
    std::error_code objectsError;
    const bool objectsExist = fs::exists(objects, objectsError);
    if (objectsError) {
        return std::unexpected(makeError(kRpcInternalError, "rotation-scan-failed",
                                         "cannot inspect sealed objects for project-key rotation",
                                         nlohmann::json{{"error", objectsError.message()}}));
    }
    if (objectsExist && fs::is_directory(objects, objectsError)) {
        for (fs::recursive_directory_iterator
                 it(objects, fs::directory_options::skip_permission_denied, objectsError),
             end;
             !objectsError && it != end; it.increment(objectsError)) {
            std::error_code statusError;
            const fs::file_status status = it->symlink_status(statusError);
            if (statusError) break;
            if (fs::is_symlink(status)) {
                return std::unexpected(makeError(kRpcPathDenied, "rotation-symlink",
                                                 "project-key rotation does not follow symlinks: " +
                                                     it->path().generic_string()));
            }
            if (!fs::is_regular_file(status) || it->path().extension() != ".sealed") continue;
            const fs::path relative = fs::relative(it->path(), objects, statusError);
            if (statusError) break;
            std::string path = relative.generic_string();
            path.resize(path.size() - std::string_view(".sealed").size());
            auto canonical = canonicalObjectPath(path);
            if (!canonical.has_value()) return std::unexpected(canonical.error());
            auto added = addFile(RotationStore::Object, it->path(), *canonical,
                                 std::string(kObjectVersion), 0);
            if (!added.has_value()) return std::unexpected(added.error());
        }
    }
    if (objectsError) {
        return std::unexpected(makeError(kRpcInternalError, "rotation-scan-failed",
                                         "cannot scan sealed objects for project-key rotation",
                                         nlohmann::json{{"error", objectsError.message()}}));
    }

    const fs::path history = historyDirectory(projectRoot);
    std::error_code historyError;
    const bool historyExists = fs::exists(history, historyError);
    if (historyError) {
        return std::unexpected(
            makeError(kRpcInternalError, "rotation-scan-failed",
                      "cannot inspect sealed object history for project-key rotation",
                      nlohmann::json{{"error", historyError.message()}}));
    }
    if (historyExists && fs::is_directory(history, historyError)) {
        for (fs::recursive_directory_iterator
                 it(history, fs::directory_options::skip_permission_denied, historyError),
             end;
             !historyError && it != end; it.increment(historyError)) {
            std::error_code statusError;
            const fs::file_status status = it->symlink_status(statusError);
            if (statusError) break;
            if (fs::is_symlink(status)) {
                return std::unexpected(makeError(kRpcPathDenied, "rotation-symlink",
                                                 "project-key rotation does not follow symlinks: " +
                                                     it->path().generic_string()));
            }
            if (!fs::is_regular_file(status) || it->path().extension() != ".sealed") continue;
            std::uint64_t revision = 0;
            std::string version;
            if (!parseHistoryEntryName(it->path().filename().string(), revision, version)) {
                continue;
            }
            const fs::path relative = fs::relative(it->path(), history, statusError);
            if (statusError) break;
            const std::string path = relative.parent_path().generic_string();
            auto canonical = canonicalObjectPath(path);
            if (!canonical.has_value()) return std::unexpected(canonical.error());
            auto added = addFile(RotationStore::History, it->path(), *canonical, version, revision);
            if (!added.has_value()) return std::unexpected(added.error());
        }
    }
    if (historyError) {
        return std::unexpected(
            makeError(kRpcInternalError, "rotation-scan-failed",
                      "cannot scan sealed object history for project-key rotation",
                      nlohmann::json{{"error", historyError.message()}}));
    }

    auto state = readSealedProjectState(projectRoot);
    if (!state.has_value()) return std::unexpected(state.error());
    if (state->sealed) {
        for (const auto& entry : state->objects) {
            auto added =
                addFile(RotationStore::Sealed, sealedProjectObjectPath(projectRoot, entry.path),
                        entry.path, std::string(kSealedProjectObjectVersion), 0);
            if (!added.has_value()) return std::unexpected(added.error());
        }
    }

    std::sort(files.begin(), files.end(), [](const RotationFile& a, const RotationFile& b) {
        if (a.store != b.store) return static_cast<int>(a.store) < static_cast<int>(b.store);
        if (a.path != b.path) return a.path < b.path;
        return a.revision < b.revision;
    });
    return files;
}

std::expected<void, ServiceError> rewrapRotationFile(const fs::path& projectRoot,
                                                     const RotationFile& file,
                                                     const vault::ProjectKey& oldKey,
                                                     const vault::ProjectKey& newKey) {
    auto bytes = readFileBounded(file.file, rotationMaxBytes(file.store));
    if (!bytes.has_value()) return std::unexpected(bytes.error());
    auto rewrapped = vault::rewrapObject(
        oldKey, newKey, rotationContext(projectRoot, file),
        std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(bytes->data()),
                                      bytes->size()));
    if (!rewrapped.has_value()) return std::unexpected(fromVaultError(rewrapped.error()));
    return writeFileAtomic0600(
        file.file,
        std::string(reinterpret_cast<const char*>(rewrapped->data()), rewrapped->size()));
}

std::expected<std::optional<RotationRecovery>, ServiceError>
recoverProjectKeyRotation(const DispatchContext& context, std::string_view passphrase,
                          const fs::path& envelopePath, const std::string& projectId) {
    auto journal = readRotationJournal(context.projectPath, projectId);
    if (!journal.has_value()) return std::unexpected(journal.error());
    if (!journal->has_value()) return std::optional<RotationRecovery>{};

    std::lock_guard<std::mutex> objectGuard(objectMutationMutex());
    auto envelope = vault::readKeyEnvelopeFile(envelopePath);
    if (!envelope.has_value()) return std::unexpected(fromVaultError(envelope.error()));
    const auto currentKeyId = envelope->wrappedProjectKey.keyId;

    if (currentKeyId == (*journal)->oldKeyId) {
        auto rolledBack = rollbackRotation(context.projectPath, **journal);
        if (!rolledBack.has_value()) return std::unexpected(rolledBack.error());
        return std::optional<RotationRecovery>{
            RotationRecovery{"rolled-back", (*journal)->files.size()}};
    }
    if (currentKeyId != (*journal)->newKeyId) {
        return std::unexpected(
            makeError(kRpcInternalError, "rotation-key-mismatch",
                      "the key envelope matches neither side of the pending project-key rotation"));
    }

    auto oldKey = vault::unlockProjectKey((*journal)->oldEnvelope, passphrase);
    if (!oldKey.has_value()) {
        return std::unexpected(makeError(
            kRpcApiError, "rotation-recovery-required",
            "a project-key rotation is pending; unlock with the rotation passphrase to finish it",
            nlohmann::json{{"hint", "vault.unlock"}}));
    }
    if (oldKey->id() != (*journal)->oldKeyId) {
        return std::unexpected(makeError(kRpcInternalError, "rotation-key-mismatch",
                                         "the journal old key does not match its key envelope"));
    }

    std::size_t rotated = 0;
    // The held key is the new key; rewrap every remaining old-key file.
    auto completed = context.vaultKey->withKey(
        [&](const vault::ProjectKey& newKey) -> std::expected<void, ServiceError> {
            for (const auto& file : (*journal)->files) {
                auto bytes = readFileBounded(file.file, rotationMaxBytes(file.store));
                if (!bytes.has_value()) return std::unexpected(bytes.error());
                auto keyId = vault::sealedObjectKeyId(std::span<const std::uint8_t>(
                    reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size()));
                if (!keyId.has_value()) return std::unexpected(fromVaultError(keyId.error()));
                if (*keyId == (*journal)->newKeyId) continue;
                if (*keyId != (*journal)->oldKeyId) {
                    return std::unexpected(
                        makeError(kRpcInternalError, "rotation-key-mismatch",
                                  "a project-key rotation file has an unexpected key id"));
                }
                auto rewrapped = rewrapRotationFile(context.projectPath, file, *oldKey, newKey);
                if (!rewrapped.has_value()) return std::unexpected(rewrapped.error());
                ++rotated;
            }
            return {};
        });
    if (!completed.has_value()) return std::unexpected(completed.error());

    auto refreshed = refreshSealedProjectHashes(context.projectPath);
    if (!refreshed.has_value()) return std::unexpected(refreshed.error());
    std::error_code error;
    fs::remove(rotationJournalPath(context.projectPath), error);
    if (error) {
        return std::unexpected(
            makeError(kRpcInternalError, "rotation-journal-remove-failed",
                      "project-key rotation completed but its journal could not be removed",
                      nlohmann::json{{"error", error.message()}}));
    }
    return std::optional<RotationRecovery>{RotationRecovery{"completed", rotated}};
}

std::expected<nlohmann::json, ServiceError>
vaultRotateProject(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    const std::string passphrase = requireString(params, "passphrase");
    if (passphrase.empty() || passphrase.size() > kMaxPassphraseBytes) {
        return std::unexpected(makeError(kRpcInvalidParams, "invalid-passphrase",
                                         "passphrase must be 1..1024 characters",
                                         nlohmann::json{{"maximum", kMaxPassphraseBytes}}));
    }
    const fs::path target = envelopePathFor(params, context, /*forWrite=*/true);
    auto ensuredId = ensureProjectVaultId(context.projectPath, target);
    if (!ensuredId.has_value()) return std::unexpected(ensuredId.error());
    const std::string projectId = *ensuredId;

    std::unique_lock<std::shared_mutex> sealedGuard(sealedProjectMutex());
    std::lock_guard<std::mutex> objectGuard(objectMutationMutex());

    if (rotationJournalPending(context.projectPath)) {
        return std::unexpected(
            makeError(kRpcApiError, "project-rotation-pending",
                      "a project-key rotation is already pending; unlock to finish or roll it back",
                      nlohmann::json{{"hint", "vault.unlock"}}));
    }
    auto envelope = vault::readKeyEnvelopeFile(target);
    if (!envelope.has_value()) return std::unexpected(fromVaultError(envelope.error()));
    if (envelope->projectId != projectId) {
        return std::unexpected(makeError(kRpcUnauthorized, "vault-project-mismatch",
                                         "the key envelope belongs to a different project",
                                         nlohmann::json{{"envelope_project", envelope->projectId},
                                                        {"service_project", projectId}}));
    }

    std::optional<vault::ProjectKey> newKey;
    std::string recoveryCode;
    std::vector<std::string> recoveryShares;
    bool recoverySharesMode = false;
    bool recoveryCreated = false;
    bool journalPending = false;
    bool rollbackFailed = false;
    std::size_t objectCount = 0;
    std::size_t historyCount = 0;
    std::size_t sealedCount = 0;

    auto rotated = context.vaultKey->withKey(
        [&](const vault::ProjectKey& oldKey) -> std::expected<void, ServiceError> {
            auto verified = vault::unlockProjectKey(*envelope, passphrase);
            if (!verified.has_value()) return std::unexpected(fromVaultError(verified.error()));
            if (verified->id() != oldKey.id()) {
                return std::unexpected(makeError(kRpcApiError, "vault-key-mismatch",
                                                 "the held key does not match the key envelope"));
            }

            auto files = enumerateRotationFiles(context.projectPath);
            if (!files.has_value()) return std::unexpected(files.error());
            auto generated = vault::generateProjectKey();
            if (!generated.has_value()) return std::unexpected(fromVaultError(generated.error()));
            newKey = std::move(*generated);

            auto nextEnvelope = vault::rewrapKeyEnvelope(projectId, passphrase, *newKey);
            if (!nextEnvelope.has_value()) {
                return std::unexpected(fromVaultError(nextEnvelope.error()));
            }
            if (envelope->recovery.has_value()) {
                if (envelope->recovery->shares != 0) {
                    auto material = vault::createRecoveryShares(projectId, *newKey);
                    if (!material.has_value()) {
                        return std::unexpected(fromVaultError(material.error()));
                    }
                    nextEnvelope->recovery = std::move(material->wrap);
                    recoveryShares = std::move(material->shares);
                    recoverySharesMode = true;
                } else {
                    auto material = vault::createRecovery(projectId, *newKey);
                    if (!material.has_value()) {
                        return std::unexpected(fromVaultError(material.error()));
                    }
                    nextEnvelope->recovery = std::move(material->wrap);
                    recoveryCode = std::move(material->code);
                }
                recoveryCreated = true;
            }

            RotationJournal journal;
            journal.projectId = projectId;
            journal.oldKeyId = oldKey.id();
            journal.newKeyId = newKey->id();
            journal.oldEnvelope = *envelope;
            journal.files = std::move(*files);
            std::error_code manifestError;
            if (fs::is_regular_file(sealedProjectManifestPath(context.projectPath),
                                    manifestError) &&
                !manifestError) {
                auto manifest = readFileBounded(sealedProjectManifestPath(context.projectPath),
                                                kMaxRotationManifestBytes);
                if (!manifest.has_value()) return std::unexpected(manifest.error());
                journal.manifest = std::move(*manifest);
            }
            auto writtenJournal = writeRotationJournal(context.projectPath, journal);
            if (!writtenJournal.has_value()) return std::unexpected(writtenJournal.error());

            const auto rollback = [&]() {
                auto result = rollbackRotation(context.projectPath, journal);
                if (!result.has_value()) rollbackFailed = true;
            };

            for (const auto& file : journal.files) {
                auto rewrapped = rewrapRotationFile(context.projectPath, file, oldKey, *newKey);
                if (!rewrapped.has_value()) {
                    rollback();
                    return std::unexpected(rewrapped.error());
                }
            }
            auto refreshed = refreshSealedProjectHashes(context.projectPath);
            if (!refreshed.has_value()) {
                rollback();
                return std::unexpected(refreshed.error());
            }
            auto writtenEnvelope = vault::writeKeyEnvelopeFile(target, *nextEnvelope);
            if (!writtenEnvelope.has_value()) {
                rollback();
                return std::unexpected(fromVaultError(writtenEnvelope.error()));
            }

            for (const auto& file : journal.files) {
                if (file.store == RotationStore::Object) ++objectCount;
                if (file.store == RotationStore::History) ++historyCount;
                if (file.store == RotationStore::Sealed) ++sealedCount;
            }
            std::error_code removeError;
            fs::remove(rotationJournalPath(context.projectPath), removeError);
            journalPending = static_cast<bool>(removeError);
            return {};
        });
    if (!rotated.has_value()) {
        if (rollbackFailed) context.vaultKey->lock();
        return std::unexpected(rotated.error());
    }
    if (!newKey.has_value()) {
        return std::unexpected(makeError(kRpcInternalError, "rotation-key-missing",
                                         "project-key rotation produced no new key"));
    }
    context.vaultKey->adopt(std::move(*newKey), projectId, target);

    nlohmann::json status = context.vaultKey->status();
    status["rotated"] = true;
    status["project_key_rotated"] = true;
    status["envelope_path"] = target.generic_string();
    status["objects_rotated"] = objectCount;
    status["history_rotated"] = historyCount;
    status["sealed_objects_rotated"] = sealedCount;
    status["recovery_created"] = recoveryCreated;
    status["recovery_mode"] = !recoveryCreated ? "none" : recoverySharesMode ? "shares" : "code";
    if (recoveryCreated && recoverySharesMode) {
        status["recovery_shares"] = recoveryShares;
        status["recovery_threshold"] = vault::kRecoveryShareThreshold;
    } else if (recoveryCreated) {
        status["recovery_code"] = recoveryCode;
    }
    if (journalPending) status["journal_pending"] = true;
    return status;
}

}  // namespace voyabon::service::detail

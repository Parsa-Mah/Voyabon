// voyabon-service - sealed object APIs over voyabon-vault (Phase 6).
//
// The service holds the unlocked project KEK and exposes virtual object paths
// through scoped/audited methods. Object bytes are only written through
// vault::sealObject; no plaintext is stored on disk. Paths, sizes, and the
// content hash of the sealed file still leak (documented Phase 6 limit).
#include "vault_store.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "content_diff.hpp"
#include "object_view.hpp"
#include "project_seal.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/util.hpp"
#include "voyabon/vault.hpp"
#include "vault_store_internal.hpp"

namespace voyabon::service::detail {

namespace fs = std::filesystem;

fs::path objectsDirectory(const fs::path& projectRoot) {
    return projectRoot / ".voyabon" / "objects";
}

fs::path historyDirectory(const fs::path& projectRoot) {
    return projectRoot / ".voyabon" / "history";
}

fs::path objectHistoryDirectory(const fs::path& projectRoot, const std::string& canonicalPath) {
    return historyDirectory(projectRoot) / canonicalPath;
}

std::mutex& objectMutationMutex() {
    static std::mutex mutex;
    return mutex;
}

vault::ObjectContext objectContextFor(const fs::path& projectRoot, const std::string& canonicalPath,
                                      std::string_view version) {
    return vault::ObjectContext{projectVaultId(projectRoot), canonicalPath, std::string(version)};
}

vault::ObjectContext objectContext(const DispatchContext& context,
                                   const std::string& canonicalPath) {
    return objectContextFor(context.projectPath, canonicalPath, kObjectVersion);
}

std::string historyEntryName(std::uint64_t revision, std::string_view version) {
    char prefix[32];
    std::snprintf(prefix, sizeof(prefix), "%08llu", static_cast<unsigned long long>(revision));
    return std::string(prefix) + "-" + std::string(version) + ".sealed";
}

bool parseHistoryEntryName(const std::string& filename, std::uint64_t& revision,
                           std::string& version) {
    constexpr std::string_view kSuffix = ".sealed";
    if (filename.size() <= kSuffix.size() ||
        filename.compare(filename.size() - kSuffix.size(), kSuffix.size(), kSuffix) != 0) {
        return false;
    }
    const std::size_t dash = filename.find('-');
    if (dash == std::string::npos || dash < 8) return false;
    std::uint64_t parsed = 0;
    const auto [end, error] = std::from_chars(filename.data(), filename.data() + dash, parsed);
    if (error != std::errc{} || end != filename.data() + dash) return false;
    const std::size_t versionEnd = filename.size() - kSuffix.size();
    if (versionEnd <= dash + 1) return false;
    revision = parsed;
    version = filename.substr(dash + 1, versionEnd - dash - 1);
    return true;
}

std::expected<std::string, ServiceError> readFileBounded(const fs::path& path,
                                                         std::uint64_t maxBytes) {
    std::error_code error;
    if (!fs::is_regular_file(path, error) || error) {
        return std::unexpected(makeError(kRpcInvalidParams, "object-not-found",
                                         "sealed object not found: " + path.generic_string(),
                                         nlohmann::json{{"file", path.generic_string()}}));
    }
    const std::uintmax_t size = fs::file_size(path, error);
    if (error) {
        return std::unexpected(
            makeError(kRpcInternalError, "read-failed",
                      "cannot read sealed object size: " + path.generic_string(),
                      nlohmann::json{{"file", path.generic_string()}, {"error", error.message()}}));
    }
    if (size > maxBytes) {
        return std::unexpected(makeError(
            kRpcCapExceeded, "object-too-large",
            "sealed object exceeds the read cap: " + path.generic_string(),
            nlohmann::json{
                {"file", path.generic_string()}, {"bytes", size}, {"maximum", maxBytes}}));
    }
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return std::unexpected(makeError(kRpcInternalError, "read-failed",
                                         "cannot open sealed object: " + path.generic_string(),
                                         nlohmann::json{{"file", path.generic_string()}}));
    }
    std::string bytes(static_cast<std::size_t>(size), '\0');
    in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!in || static_cast<std::uintmax_t>(in.gcount()) != size) {
        return std::unexpected(makeError(kRpcInternalError, "read-failed",
                                         "cannot read sealed object: " + path.generic_string(),
                                         nlohmann::json{{"file", path.generic_string()}}));
    }
    return bytes;
}

std::vector<HistoryEntry> listHistory(const fs::path& projectRoot,
                                      const std::string& canonicalPath) {
    std::vector<HistoryEntry> entries;
    const fs::path directory = objectHistoryDirectory(projectRoot, canonicalPath);
    std::error_code error;
    if (!fs::is_directory(directory, error) || error) return entries;
    for (fs::directory_iterator it(directory, fs::directory_options::skip_permission_denied, error),
         end;
         !error && it != end; it.increment(error)) {
        std::error_code fileError;
        if (!it->is_regular_file(fileError) || fileError) continue;
        std::uint64_t revision = 0;
        std::string version;
        if (!parseHistoryEntryName(it->path().filename().string(), revision, version)) continue;
        const std::uintmax_t size = it->file_size(fileError);
        if (fileError) continue;
        entries.push_back(HistoryEntry{revision, std::move(version), it->path(),
                                       static_cast<std::uint64_t>(size)});
    }
    std::sort(entries.begin(), entries.end(),
              [](const HistoryEntry& a, const HistoryEntry& b) { return a.revision < b.revision; });
    return entries;
}

std::uint64_t nextRevision(const std::vector<HistoryEntry>& history) {
    return history.empty() ? 1 : history.back().revision + 1;
}

void pruneHistory(const fs::path& projectRoot, const std::string& canonicalPath) {
    const auto history = listHistory(projectRoot, canonicalPath);
    if (history.size() <= kMaxObjectHistoryEntries) return;
    std::error_code error;
    for (std::size_t index = 0; index + kMaxObjectHistoryEntries < history.size(); ++index) {
        fs::remove(history[index].path, error);
        error.clear();
    }
}

std::expected<void, ServiceError> removeObjectHistory(const fs::path& projectRoot,
                                                      const std::string& canonicalPath) {
    // History directories mirror object paths, so `.voyabon/history/a` can also
    // contain subdirectories for the distinct object `a/b`. Remove only this
    // object's revision files, then drop the directory if it is now empty.
    const fs::path directory = objectHistoryDirectory(projectRoot, canonicalPath);
    std::error_code error;
    if (!fs::is_directory(directory, error) || error) return {};
    for (fs::directory_iterator it(directory, fs::directory_options::skip_permission_denied, error),
         end;
         !error && it != end; it.increment(error)) {
        std::error_code fileError;
        if (!it->is_regular_file(fileError) || fileError) continue;
        fs::remove(it->path(), fileError);
        if (fileError) {
            return std::unexpected(
                makeError(kRpcInternalError, "delete-failed",
                          "cannot remove sealed object history: " + fileError.message(),
                          nlohmann::json{{"path", canonicalPath}}));
        }
    }
    if (error) {
        return std::unexpected(makeError(kRpcInternalError, "delete-failed",
                                         "cannot scan sealed object history: " + error.message(),
                                         nlohmann::json{{"path", canonicalPath}}));
    }
    fs::remove(directory, error);  // non-recursive; ignored when subdirectories remain
    return {};
}

std::expected<void, ServiceError> archiveCurrentObject(const fs::path& projectRoot,
                                                       const std::string& canonicalPath) {
    const fs::path current = sealedObjectPath(projectRoot, canonicalPath);
    std::error_code error;
    if (!fs::is_regular_file(current, error) || error) return {};
    auto bytes = readFileBounded(current, kMaxSealedBytes);
    if (!bytes.has_value()) return std::unexpected(bytes.error());
    const auto history = listHistory(projectRoot, canonicalPath);
    const fs::path entry = objectHistoryDirectory(projectRoot, canonicalPath) /
                           historyEntryName(nextRevision(history), kObjectVersion);
    return writeFileAtomic0600(entry, *bytes);
}

ResolvedRevision makeResolved(const fs::path& file, std::uint64_t revision, std::string version,
                              bool current) {
    std::error_code error;
    const std::uintmax_t size = fs::file_size(file, error);
    return ResolvedRevision{file,
                            revision,
                            std::move(version),
                            current,
                            sealedObjectEtag(file),
                            error ? 0 : static_cast<std::uint64_t>(size)};
}

std::optional<ResolvedRevision> findRevision(const fs::path& projectRoot,
                                             const std::string& canonicalPath,
                                             const std::string& etag) {
    const fs::path current = sealedObjectPath(projectRoot, canonicalPath);
    std::error_code error;
    if (fs::is_regular_file(current, error) && !error) {
        auto bytes = readFileBounded(current, kMaxSealedBytes);
        if (bytes.has_value()) {
            const std::string actual = core::formatHashHex(core::fnv1a64(*bytes));
            if (actual == etag) {
                return makeResolved(current, nextRevision(listHistory(projectRoot, canonicalPath)),
                                    std::string(kObjectVersion), true);
            }
        }
    }
    const auto history = listHistory(projectRoot, canonicalPath);
    for (auto it = history.rbegin(); it != history.rend(); ++it) {
        auto bytes = readFileBounded(it->path, kMaxSealedBytes);
        if (!bytes.has_value()) continue;
        const std::string actual = core::formatHashHex(core::fnv1a64(*bytes));
        if (actual != etag) continue;
        return makeResolved(it->path, it->revision, it->version, false);
    }
    return std::nullopt;
}

nlohmann::json revisionJson(const ResolvedRevision& revision, std::size_t plaintextBytes) {
    return nlohmann::json{{"etag", revision.etag},
                          {"revision", revision.revision},
                          {"version", revision.version},
                          {"current", revision.current},
                          {"bytes", plaintextBytes}};
}

std::expected<std::vector<std::uint8_t>, ServiceError> objectContent(const nlohmann::json& params) {
    const bool hasText = params.contains("content") && params.at("content").is_string();
    const bool hasHex = params.contains("contentHex") && params.at("contentHex").is_string();
    if (hasText == hasHex) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-content",
            "provide exactly one of 'content' (text) or 'contentHex' (0x-prefixed hex)",
            nlohmann::json{{"fields", nlohmann::json::array({"content", "contentHex"})}}));
    }
    if (hasText) {
        const std::string text = params.at("content").get<std::string>();
        if (text.size() > kMaxObjectPlaintextBytes) {
            return std::unexpected(makeError(
                kRpcCapExceeded, "object-too-large", "object content exceeds the 1 MiB cap",
                nlohmann::json{{"bytes", text.size()}, {"maximum", kMaxObjectPlaintextBytes}}));
        }
        return std::vector<std::uint8_t>(text.begin(), text.end());
    }

    const std::string text = params.at("contentHex").get<std::string>();
    std::string normalized = text;
    if (normalized.size() >= 2 && normalized[0] == '0' &&
        (normalized[1] == 'x' || normalized[1] == 'X')) {
        normalized.erase(0, 2);
    }
    if (normalized.size() % 2 != 0 || normalized.size() / 2 > kMaxObjectPlaintextBytes) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-content-hex",
            "contentHex must contain an even number of hex characters within the 1 MiB cap",
            nlohmann::json{{"characters", normalized.size()}}));
    }
    auto bytes = core::hexDecode(text);
    if (!bytes.has_value()) {
        const auto offset = core::hexInvalidOffset(normalized);
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-content-hex", "contentHex contains a non-hex character",
            nlohmann::json{{"index", offset.value_or(0)}}));
    }
    return *bytes;
}

std::expected<void, ServiceError> checkExpectedEtag(const nlohmann::json& params,
                                                    const std::string& actual) {
    const auto found = params.find("expectedEtag");
    if (found == params.end() || found->is_null()) return {};
    if (!found->is_string()) {
        return std::unexpected(makeError(kRpcInvalidParams, "invalid-type",
                                         "'expectedEtag' must be a string",
                                         nlohmann::json{{"field", "expectedEtag"}}));
    }
    const std::string expected = found->get<std::string>();
    if (expected == actual) return {};
    return std::unexpected(makeError(kRpcApiError, "version-mismatch",
                                     "object changed since it was read (expected etag " + expected +
                                         ", actual " + actual + ")",
                                     nlohmann::json{{"expected", expected}, {"actual", actual}}));
}

std::filesystem::path envelopePathFor(const nlohmann::json& params, const DispatchContext& context,
                                      bool forWrite) {
    const auto found = params.find("envelopePath");
    if (found == params.end() || !found->is_string() || found->get<std::string>().empty()) {
        return defaultVaultEnvelopePath(context.projectPath);
    }
    const std::string value = found->get<std::string>();
    auto resolved = forWrite ? resolveWritePath(context.projectPath, value)
                             : resolveReadPath(context.projectPath, value);
    if (!resolved.has_value()) throw ParamError{resolved.error()};
    return *resolved;
}

// --- VaultKeyHolder --------------------------------------------------------

std::expected<void, ServiceError> VaultKeyHolder::unlock(const fs::path& envelopePath,
                                                         std::string_view passphrase,
                                                         const std::string& expectedProjectId) {
    if (passphrase.empty()) {
        return std::unexpected(
            makeError(kRpcInvalidParams, "empty-passphrase", "passphrase must not be empty"));
    }
    auto envelope = vault::readKeyEnvelopeFile(envelopePath);
    if (!envelope.has_value()) return std::unexpected(fromVaultError(envelope.error()));
    if (envelope->projectId != expectedProjectId) {
        return std::unexpected(makeError(kRpcUnauthorized, "vault-project-mismatch",
                                         "the key envelope belongs to a different project",
                                         nlohmann::json{{"envelope_project", envelope->projectId},
                                                        {"service_project", expectedProjectId}}));
    }
    auto key = vault::unlockProjectKey(*envelope, passphrase);
    if (!key.has_value()) return std::unexpected(fromVaultError(key.error()));

    std::lock_guard<std::mutex> guard(mutex_);
    key_ = std::move(*key);
    projectId_ = envelope->projectId;
    envelopePath_ = envelopePath;
    lastActivity_ = Clock::now();
    lastLockReason_.clear();
    return {};
}

std::expected<void, ServiceError>
VaultKeyHolder::unlockWithRecovery(const fs::path& envelopePath, std::string_view recoveryCode,
                                   const std::string& expectedProjectId) {
    if (recoveryCode.empty()) {
        return std::unexpected(
            makeError(kRpcInvalidParams, "empty-recovery-code", "recovery code must not be empty"));
    }
    auto envelope = vault::readKeyEnvelopeFile(envelopePath);
    if (!envelope.has_value()) return std::unexpected(fromVaultError(envelope.error()));
    if (envelope->projectId != expectedProjectId) {
        return std::unexpected(makeError(kRpcUnauthorized, "vault-project-mismatch",
                                         "the key envelope belongs to a different project",
                                         nlohmann::json{{"envelope_project", envelope->projectId},
                                                        {"service_project", expectedProjectId}}));
    }
    auto key = vault::unlockProjectKeyWithRecovery(*envelope, recoveryCode);
    if (!key.has_value()) return std::unexpected(fromVaultError(key.error()));

    // Adopt the key and consume the wrap under the key lock so a concurrent
    // lock() cannot leave the code consumed while the vault is locked. A failed
    // rewrite leaves the key adopted and the code valid, so the caller can retry
    // or rotate the passphrase.
    std::lock_guard<std::mutex> guard(mutex_);
    key_ = std::move(*key);
    projectId_ = envelope->projectId;
    envelopePath_ = envelopePath;
    lastActivity_ = Clock::now();
    lastLockReason_.clear();
    envelope->recovery.reset();
    auto written = vault::writeKeyEnvelopeFile(envelopePath, *envelope);
    if (!written.has_value()) return std::unexpected(fromVaultError(written.error()));
    return {};
}

std::expected<void, ServiceError>
VaultKeyHolder::unlockWithRecoveryShares(const fs::path& envelopePath,
                                         std::span<const std::string> shares,
                                         const std::string& expectedProjectId) {
    if (shares.empty()) {
        return std::unexpected(makeError(kRpcInvalidParams, "empty-recovery-shares",
                                         "at least one recovery share is required"));
    }
    auto envelope = vault::readKeyEnvelopeFile(envelopePath);
    if (!envelope.has_value()) return std::unexpected(fromVaultError(envelope.error()));
    if (envelope->projectId != expectedProjectId) {
        return std::unexpected(makeError(kRpcUnauthorized, "vault-project-mismatch",
                                         "the key envelope belongs to a different project",
                                         nlohmann::json{{"envelope_project", envelope->projectId},
                                                        {"service_project", expectedProjectId}}));
    }
    auto key = vault::unlockProjectKeyWithRecoveryShares(*envelope, shares);
    if (!key.has_value()) return std::unexpected(fromVaultError(key.error()));

    // Adopt the key and consume the wrap under the key lock so a concurrent
    // lock() cannot leave the shares consumed while the vault is locked. A
    // failed rewrite leaves the key adopted and the shares valid for a retry.
    std::lock_guard<std::mutex> guard(mutex_);
    key_ = std::move(*key);
    projectId_ = envelope->projectId;
    envelopePath_ = envelopePath;
    lastActivity_ = Clock::now();
    lastLockReason_.clear();
    envelope->recovery.reset();
    auto written = vault::writeKeyEnvelopeFile(envelopePath, *envelope);
    if (!written.has_value()) return std::unexpected(fromVaultError(written.error()));
    return {};
}

std::expected<std::string, ServiceError>
VaultKeyHolder::mintRecovery(const std::string& expectedProjectId) {
    std::lock_guard<std::mutex> guard(mutex_);
    if (!key_.valid()) {
        return std::unexpected(makeError(kRpcApiError, "vault-locked",
                                         "the project vault key is not unlocked",
                                         nlohmann::json{{"hint", "vault.unlock"}}));
    }
    if (projectId_ != expectedProjectId) {
        return std::unexpected(makeError(
            kRpcUnauthorized, "vault-project-mismatch",
            "the held key belongs to a different project",
            nlohmann::json{{"held_project", projectId_}, {"service_project", expectedProjectId}}));
    }
    if (envelopePath_.empty()) {
        return std::unexpected(makeError(kRpcInternalError, "vault-envelope-missing",
                                         "the held key has no key-envelope path"));
    }
    auto envelope = vault::readKeyEnvelopeFile(envelopePath_);
    if (!envelope.has_value()) return std::unexpected(fromVaultError(envelope.error()));
    if (envelope->projectId != expectedProjectId) {
        return std::unexpected(makeError(kRpcUnauthorized, "vault-project-mismatch",
                                         "the key envelope belongs to a different project",
                                         nlohmann::json{{"envelope_project", envelope->projectId},
                                                        {"service_project", expectedProjectId}}));
    }
    auto material = vault::createRecovery(expectedProjectId, key_);
    if (!material.has_value()) return std::unexpected(fromVaultError(material.error()));
    envelope->recovery = material->wrap;
    auto written = vault::writeKeyEnvelopeFile(envelopePath_, *envelope);
    if (!written.has_value()) return std::unexpected(fromVaultError(written.error()));
    lastActivity_ = Clock::now();
    return material->code;
}

std::expected<std::vector<std::string>, ServiceError>
VaultKeyHolder::mintRecoveryShares(const std::string& expectedProjectId) {
    std::lock_guard<std::mutex> guard(mutex_);
    if (!key_.valid()) {
        return std::unexpected(makeError(kRpcApiError, "vault-locked",
                                         "the project vault key is not unlocked",
                                         nlohmann::json{{"hint", "vault.unlock"}}));
    }
    if (projectId_ != expectedProjectId) {
        return std::unexpected(makeError(
            kRpcUnauthorized, "vault-project-mismatch",
            "the held key belongs to a different project",
            nlohmann::json{{"held_project", projectId_}, {"service_project", expectedProjectId}}));
    }
    if (envelopePath_.empty()) {
        return std::unexpected(makeError(kRpcInternalError, "vault-envelope-missing",
                                         "the held key has no key-envelope path"));
    }
    auto envelope = vault::readKeyEnvelopeFile(envelopePath_);
    if (!envelope.has_value()) return std::unexpected(fromVaultError(envelope.error()));
    if (envelope->projectId != expectedProjectId) {
        return std::unexpected(makeError(kRpcUnauthorized, "vault-project-mismatch",
                                         "the key envelope belongs to a different project",
                                         nlohmann::json{{"envelope_project", envelope->projectId},
                                                        {"service_project", expectedProjectId}}));
    }
    auto material = vault::createRecoveryShares(expectedProjectId, key_);
    if (!material.has_value()) return std::unexpected(fromVaultError(material.error()));
    envelope->recovery = std::move(material->wrap);
    auto written = vault::writeKeyEnvelopeFile(envelopePath_, *envelope);
    if (!written.has_value()) return std::unexpected(fromVaultError(written.error()));
    lastActivity_ = Clock::now();
    return std::move(material->shares);
}

void VaultKeyHolder::adopt(vault::ProjectKey key, std::string projectId,
                           std::filesystem::path envelopePath) {
    std::lock_guard<std::mutex> guard(mutex_);
    key_ = std::move(key);
    projectId_ = std::move(projectId);
    envelopePath_ = std::move(envelopePath);
    lastActivity_ = Clock::now();
    lastLockReason_.clear();
}

void VaultKeyHolder::setIdleTimeout(std::chrono::milliseconds timeout) {
    std::lock_guard<std::mutex> guard(mutex_);
    idleTimeout_ = timeout;
}

bool VaultKeyHolder::idleExpiredLocked(Clock::time_point now) const {
    return key_.valid() && idleTimeout_.count() > 0 && lastActivity_.has_value() &&
           now - *lastActivity_ >= idleTimeout_;
}

void VaultKeyHolder::lockLocked(std::string reason) {
    key_.reset();
    projectId_.clear();
    envelopePath_.clear();
    lastActivity_.reset();
    lastLockReason_ = std::move(reason);
}

void VaultKeyHolder::lock() {
    std::lock_guard<std::mutex> guard(mutex_);
    lockLocked("explicit");
}

bool VaultKeyHolder::lockIfIdle() {
    std::lock_guard<std::mutex> guard(mutex_);
    if (!idleExpiredLocked(Clock::now())) return false;
    lockLocked("idle");
    return true;
}

bool VaultKeyHolder::idleExpired() const {
    std::lock_guard<std::mutex> guard(mutex_);
    return idleExpiredLocked(Clock::now());
}

nlohmann::json VaultKeyHolder::status() const {
    std::lock_guard<std::mutex> guard(mutex_);
    std::optional<std::int64_t> remaining;
    if (key_.valid() && idleTimeout_.count() > 0 && lastActivity_.has_value()) {
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - *lastActivity_)
                .count();
        remaining = elapsed >= idleTimeout_.count() ? 0 : idleTimeout_.count() - elapsed;
    }
    return nlohmann::json{
        {"locked", !key_.valid()},
        {"key_id",
         key_.valid() ? nlohmann::json(core::hexEncode(key_.id())) : nlohmann::json(nullptr)},
        {"key_mlocked", key_.valid() && key_.memoryLocked()},
        {"project_id", projectId_},
        {"envelope", envelopePath_.empty() ? nlohmann::json(nullptr)
                                           : nlohmann::json(envelopePath_.generic_string())},
        {"idle_timeout_ms", idleTimeout_.count()},
        {"idle_remaining_ms",
         remaining.has_value() ? nlohmann::json(*remaining) : nlohmann::json(nullptr)},
        {"last_lock_reason",
         lastLockReason_.empty() ? nlohmann::json(nullptr) : nlohmann::json(lastLockReason_)}};
}

// --- Shared helpers --------------------------------------------------------

std::filesystem::path defaultVaultEnvelopePath(const fs::path& projectRoot) {
    return projectRoot / ".voyabon" / "key-envelope.json";
}

bool isValidProjectVaultId(const std::string& id) {
    if (id.rfind("proj_", 0) != 0 || id.size() <= 5 || id.size() > 80) return false;
    for (const char character : id) {
        const bool safe = (character >= 'a' && character <= 'z') ||
                          (character >= 'A' && character <= 'Z') ||
                          (character >= '0' && character <= '9') || character == '.' ||
                          character == '_' || character == '-';
        if (!safe) return false;
    }
    return true;
}

namespace {

std::optional<nlohmann::json> readProjectJsonObject(const fs::path& path, std::uint64_t maxBytes) {
    auto bytes = platform::readFileBounded(path, maxBytes);
    if (!bytes.has_value()) return std::nullopt;
    try {
        nlohmann::json json = nlohmann::json::parse(*bytes);
        if (!json.is_object()) return std::nullopt;
        return json;
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

std::string projectIdFromJson(const nlohmann::json& json) {
    const auto it = json.find("project_id");
    if (it == json.end() || !it->is_string()) return {};
    const std::string value = it->get<std::string>();
    return isValidProjectVaultId(value) ? value : std::string{};
}

std::expected<void, ServiceError> persistProjectVaultId(const fs::path& projectRoot,
                                                        const std::string& projectId) {
    const fs::path projectFile = projectRoot / "project.json";
    std::error_code error;
    if (!fs::is_regular_file(projectFile, error)) {
        if (error) {
            return std::unexpected(
                makeError(kRpcInternalError, "project-file-unreadable",
                          "cannot inspect project.json while persisting the project id",
                          nlohmann::json{{"file", projectFile.generic_string()},
                                         {"error", error.message()}}));
        }
        // A sealed project has no plaintext project.json; its manifest carries
        // the persistent id instead.
        return {};
    }
    constexpr std::uint64_t kMaxProjectJsonBytes = 4ull << 20;
    auto bytes = platform::readFileBounded(projectFile, kMaxProjectJsonBytes);
    if (!bytes.has_value()) {
        return std::unexpected(
            makeError(kRpcApiError, "project-file-unreadable",
                      "cannot read project.json while persisting the project id: " +
                          projectFile.generic_string(),
                      nlohmann::json{{"file", projectFile.generic_string()},
                                     {"error", bytes.error().message}}));
    }
    nlohmann::json json;
    try {
        json = nlohmann::json::parse(*bytes);
    } catch (const std::exception&) {
        return std::unexpected(
            makeError(kRpcApiError, "project-file-invalid",
                      "project.json is not valid JSON while persisting the project id",
                      nlohmann::json{{"file", projectFile.generic_string()}}));
    }
    if (!json.is_object()) {
        return std::unexpected(makeError(kRpcApiError, "project-file-invalid",
                                         "project.json must be a JSON object",
                                         nlohmann::json{{"file", projectFile.generic_string()}}));
    }
    if (const auto existing = json.find("project_id"); existing != json.end()) {
        if (!existing->is_string() || !isValidProjectVaultId(existing->get<std::string>())) {
            return std::unexpected(makeError(
                kRpcApiError, "project-id-invalid",
                "project.json project_id is invalid; repair it before creating a vault",
                nlohmann::json{{"file", projectFile.generic_string()}, {"field", "project_id"}}));
        }
        if (existing->get<std::string>() == projectId) return {};
        return std::unexpected(
            makeError(kRpcApiError, "project-id-mismatch",
                      "project.json project_id does not match the key envelope's project id",
                      nlohmann::json{{"stored", existing->get<std::string>()},
                                     {"envelope", projectId},
                                     {"file", projectFile.generic_string()}}));
    }
    json["project_id"] = projectId;
    std::string text;
    try {
        text = json.dump(2) + "\n";
    } catch (const std::exception&) {
        return std::unexpected(makeError(kRpcInternalError, "serialize-error",
                                         "cannot serialize project.json with project_id",
                                         nlohmann::json{{"file", projectFile.generic_string()}}));
    }
    auto written = writeFileAtomic0600(projectFile, text, kMaxProjectJsonBytes);
    if (!written.has_value()) return std::unexpected(written.error());
    return {};
}

std::expected<std::string, ServiceError> generateProjectVaultId() {
    constexpr std::size_t kIdBytes = 16;
    auto bytes = platform::randomBytes(kIdBytes);
    if (!bytes.has_value()) {
        return std::unexpected(makeError(kRpcInternalError, "random-failed",
                                         "cannot generate a project id",
                                         nlohmann::json{{"error", bytes.error().message}}));
    }
    static constexpr char kHex[] = "0123456789abcdef";
    std::string id = "proj_";
    id.reserve(5 + kIdBytes * 2);
    for (const std::uint8_t byte : *bytes) {
        id.push_back(kHex[byte >> 4]);
        id.push_back(kHex[byte & 0x0f]);
    }
    return id;
}

}  // namespace

std::string projectVaultId(const fs::path& projectRoot) {
    // The sealed manifest is plaintext and authoritative while sealed.
    const fs::path manifest = projectRoot / "sealed" / "manifest.json";
    std::error_code error;
    if (fs::is_regular_file(manifest, error) && !error) {
        if (auto json = readProjectJsonObject(manifest, 4ull << 20); json.has_value()) {
            if (const std::string id = projectIdFromJson(*json); !id.empty()) return id;
        }
    }
    const fs::path projectFile = projectRoot / "project.json";
    error.clear();
    if (fs::is_regular_file(projectFile, error) && !error) {
        if (auto json = readProjectJsonObject(projectFile, 4ull << 20); json.has_value()) {
            if (const std::string id = projectIdFromJson(*json); !id.empty()) return id;
        }
    }
    return {};
}

std::expected<std::string, ServiceError> ensureProjectVaultId(const fs::path& projectRoot,
                                                              const fs::path& envelopeHint) {
    if (const std::string stored = projectVaultId(projectRoot); !stored.empty()) {
        return stored;
    }

    // Migrate legacy path-derived ids from existing envelopes so old sealed
    // object ciphertext keeps authenticating; persist the id into project.json
    // so it is no longer tied to the checkout path.
    const fs::path candidates[] = {envelopeHint, defaultVaultEnvelopePath(projectRoot)};
    for (const fs::path& candidate : candidates) {
        if (candidate.empty()) continue;
        auto envelope = vault::readKeyEnvelopeFile(candidate);
        if (!envelope.has_value() || !isValidProjectVaultId(envelope->projectId)) continue;
        auto persisted = persistProjectVaultId(projectRoot, envelope->projectId);
        if (!persisted.has_value()) return std::unexpected(persisted.error());
        return envelope->projectId;
    }

    auto generated = generateProjectVaultId();
    if (!generated.has_value()) return std::unexpected(generated.error());
    auto persisted = persistProjectVaultId(projectRoot, *generated);
    if (!persisted.has_value()) return std::unexpected(persisted.error());
    return *generated;
}

fs::path sealedObjectPath(const fs::path& projectRoot, const std::string& canonicalPath) {
    return objectsDirectory(projectRoot) / (canonicalPath + ".sealed");
}

std::string sealedObjectEtag(const fs::path& path) {
    auto bytes = readFileBounded(path, kMaxSealedBytes);
    if (!bytes.has_value()) return "0x0";
    return core::formatHashHex(core::fnv1a64(*bytes));
}

}  // namespace voyabon::service::detail

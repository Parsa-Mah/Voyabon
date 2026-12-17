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
#include "voyabon/vault.hpp"

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;

constexpr std::size_t kMaxObjectPathBytes = 4096;
constexpr std::size_t kMaxPathSegmentBytes = 128;
constexpr std::size_t kMaxPassphraseBytes = 1024;
constexpr std::uint64_t kMaxSealedBytes = kMaxObjectPlaintextBytes + (2ull << 20);
constexpr std::size_t kMaxObjectHistoryEntries = 20;

ServiceError fromVaultError(const core::ErrorRecord& error) {
    nlohmann::json data = error.context.is_object() ? error.context : nlohmann::json::object();
    return makeError(kRpcApiError, error.code.empty() ? "vault-error" : error.code,
                     error.message.empty() ? "vault operation failed" : error.message,
                     std::move(data));
}

std::string hexBytes(std::span<const std::uint8_t> bytes) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string text = "0x";
    text.reserve(2 + bytes.size() * 2);
    for (const std::uint8_t byte : bytes) {
        text.push_back(kHex[byte >> 4]);
        text.push_back(kHex[byte & 0x0f]);
    }
    return text;
}

int hexDigit(char character) {
    if (character >= '0' && character <= '9') return character - '0';
    if (character >= 'a' && character <= 'f') return character - 'a' + 10;
    if (character >= 'A' && character <= 'F') return character - 'A' + 10;
    return -1;
}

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
    return vault::ObjectContext{projectVaultId(projectRoot), canonicalPath,
                                std::string(version)};
}

vault::ObjectContext objectContext(const DispatchContext& context,
                                   const std::string& canonicalPath) {
    return objectContextFor(context.projectPath, canonicalPath, kObjectVersion);
}

std::string historyEntryName(std::uint64_t revision, std::string_view version) {
    char prefix[32];
    std::snprintf(prefix, sizeof(prefix), "%08llu",
                  static_cast<unsigned long long>(revision));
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
        return std::unexpected(makeError(
            kRpcInvalidParams, "object-not-found",
            "sealed object not found: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}}));
    }
    const std::uintmax_t size = fs::file_size(path, error);
    if (error) {
        return std::unexpected(makeError(
            kRpcInternalError, "read-failed",
            "cannot read sealed object size: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}, {"error", error.message()}}));
    }
    if (size > maxBytes) {
        return std::unexpected(makeError(
            kRpcCapExceeded, "object-too-large",
            "sealed object exceeds the read cap: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}, {"bytes", size},
                           {"maximum", maxBytes}}));
    }
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return std::unexpected(makeError(
            kRpcInternalError, "read-failed", "cannot open sealed object: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}}));
    }
    std::string bytes(static_cast<std::size_t>(size), '\0');
    in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!in || static_cast<std::uintmax_t>(in.gcount()) != size) {
        return std::unexpected(makeError(
            kRpcInternalError, "read-failed", "cannot read sealed object: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}}));
    }
    return bytes;
}

struct HistoryEntry {
    std::uint64_t revision = 0;
    std::string version;
    fs::path path;
    std::uint64_t sealedBytes = 0;
};

std::vector<HistoryEntry> listHistory(const fs::path& projectRoot,
                                      const std::string& canonicalPath) {
    std::vector<HistoryEntry> entries;
    const fs::path directory = objectHistoryDirectory(projectRoot, canonicalPath);
    std::error_code error;
    if (!fs::is_directory(directory, error) || error) return entries;
    for (fs::directory_iterator it(directory, fs::directory_options::skip_permission_denied,
                                   error),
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
    std::sort(entries.begin(), entries.end(), [](const HistoryEntry& a, const HistoryEntry& b) {
        return a.revision < b.revision;
    });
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
    for (fs::directory_iterator it(directory, fs::directory_options::skip_permission_denied,
                                   error),
         end;
         !error && it != end; it.increment(error)) {
        std::error_code fileError;
        if (!it->is_regular_file(fileError) || fileError) continue;
        fs::remove(it->path(), fileError);
        if (fileError) {
            return std::unexpected(makeError(
                kRpcInternalError, "delete-failed",
                "cannot remove sealed object history: " + fileError.message(),
                nlohmann::json{{"path", canonicalPath}}));
        }
    }
    if (error) {
        return std::unexpected(makeError(
            kRpcInternalError, "delete-failed",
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

struct ResolvedRevision {
    fs::path file;
    std::uint64_t revision = 0;
    std::string version;
    bool current = false;
    std::string etag;
    std::uint64_t sealedBytes = 0;
};

ResolvedRevision makeResolved(const fs::path& file, std::uint64_t revision, std::string version,
                              bool current) {
    std::error_code error;
    const std::uintmax_t size = fs::file_size(file, error);
    return ResolvedRevision{file, revision, std::move(version), current, sealedObjectEtag(file),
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
                return makeResolved(current,
                                    nextRevision(listHistory(projectRoot, canonicalPath)),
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

}  // namespace

std::expected<std::vector<std::uint8_t>, ServiceError>
objectContent(const nlohmann::json& params) {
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
                nlohmann::json{{"bytes", text.size()},
                               {"maximum", kMaxObjectPlaintextBytes}}));
        }
        return std::vector<std::uint8_t>(text.begin(), text.end());
    }

    std::string text = params.at("contentHex").get<std::string>();
    if (text.size() >= 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        text.erase(0, 2);
    }
    if (text.size() % 2 != 0 || text.size() / 2 > kMaxObjectPlaintextBytes) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-content-hex",
            "contentHex must contain an even number of hex characters within the 1 MiB cap",
            nlohmann::json{{"characters", text.size()}}));
    }
    std::vector<std::uint8_t> bytes(text.size() / 2, 0);
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        const int high = hexDigit(text[index * 2]);
        const int low = hexDigit(text[index * 2 + 1]);
        if (high < 0 || low < 0) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-content-hex", "contentHex contains a non-hex character",
                nlohmann::json{{"index", index * 2}}));
        }
        bytes[index] = static_cast<std::uint8_t>((high << 4) | low);
    }
    return bytes;
}

namespace {

std::expected<void, ServiceError>
checkExpectedEtag(const nlohmann::json& params, const std::string& actual) {
    const auto found = params.find("expectedEtag");
    if (found == params.end() || found->is_null()) return {};
    if (!found->is_string()) {
        return std::unexpected(makeError(kRpcInvalidParams, "invalid-type",
                                         "'expectedEtag' must be a string",
                                         nlohmann::json{{"field", "expectedEtag"}}));
    }
    const std::string expected = found->get<std::string>();
    if (expected == actual) return {};
    return std::unexpected(makeError(
        kRpcApiError, "version-mismatch",
        "object changed since it was read (expected etag " + expected + ", actual " + actual + ")",
        nlohmann::json{{"expected", expected}, {"actual", actual}}));
}

std::filesystem::path envelopePathFor(const nlohmann::json& params,
                                      const DispatchContext& context, bool forWrite) {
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

}  // namespace

// --- VaultKeyHolder --------------------------------------------------------

std::expected<void, ServiceError>
VaultKeyHolder::unlock(const fs::path& envelopePath, std::string_view passphrase,
                       const std::string& expectedProjectId) {
    if (passphrase.empty()) {
        return std::unexpected(makeError(kRpcInvalidParams, "empty-passphrase",
                                         "passphrase must not be empty"));
    }
    auto envelope = vault::readKeyEnvelopeFile(envelopePath);
    if (!envelope.has_value()) return std::unexpected(fromVaultError(envelope.error()));
    if (envelope->projectId != expectedProjectId) {
        return std::unexpected(makeError(
            kRpcUnauthorized, "vault-project-mismatch",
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
VaultKeyHolder::unlockWithRecovery(const fs::path& envelopePath,
                                   std::string_view recoveryCode,
                                   const std::string& expectedProjectId) {
    if (recoveryCode.empty()) {
        return std::unexpected(makeError(kRpcInvalidParams, "empty-recovery-code",
                                         "recovery code must not be empty"));
    }
    auto envelope = vault::readKeyEnvelopeFile(envelopePath);
    if (!envelope.has_value()) return std::unexpected(fromVaultError(envelope.error()));
    if (envelope->projectId != expectedProjectId) {
        return std::unexpected(makeError(
            kRpcUnauthorized, "vault-project-mismatch",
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
        return std::unexpected(makeError(
            kRpcUnauthorized, "vault-project-mismatch",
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
            nlohmann::json{{"held_project", projectId_},
                           {"service_project", expectedProjectId}}));
    }
    if (envelopePath_.empty()) {
        return std::unexpected(makeError(kRpcInternalError, "vault-envelope-missing",
                                         "the held key has no key-envelope path"));
    }
    auto envelope = vault::readKeyEnvelopeFile(envelopePath_);
    if (!envelope.has_value()) return std::unexpected(fromVaultError(envelope.error()));
    if (envelope->projectId != expectedProjectId) {
        return std::unexpected(makeError(
            kRpcUnauthorized, "vault-project-mismatch",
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
            nlohmann::json{{"held_project", projectId_},
                           {"service_project", expectedProjectId}}));
    }
    if (envelopePath_.empty()) {
        return std::unexpected(makeError(kRpcInternalError, "vault-envelope-missing",
                                         "the held key has no key-envelope path"));
    }
    auto envelope = vault::readKeyEnvelopeFile(envelopePath_);
    if (!envelope.has_value()) return std::unexpected(fromVaultError(envelope.error()));
    if (envelope->projectId != expectedProjectId) {
        return std::unexpected(makeError(
            kRpcUnauthorized, "vault-project-mismatch",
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
        {"key_id", key_.valid() ? nlohmann::json(hexBytes(key_.id())) : nlohmann::json(nullptr)},
        {"key_mlocked", key_.valid() && key_.memoryLocked()},
        {"project_id", projectId_},
        {"envelope", envelopePath_.empty() ? nlohmann::json(nullptr)
                                           : nlohmann::json(envelopePath_.generic_string())},
        {"idle_timeout_ms", idleTimeout_.count()},
        {"idle_remaining_ms", remaining.has_value() ? nlohmann::json(*remaining)
                                                    : nlohmann::json(nullptr)},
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

std::optional<nlohmann::json> readProjectJsonObject(const fs::path& path,
                                                    std::uint64_t maxBytes) {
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
            return std::unexpected(makeError(
                kRpcInternalError, "project-file-unreadable",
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
        return std::unexpected(makeError(
            kRpcApiError, "project-file-unreadable",
            "cannot read project.json while persisting the project id: " + projectFile.generic_string(),
            nlohmann::json{{"file", projectFile.generic_string()},
                           {"error", bytes.error().message}}));
    }
    nlohmann::json json;
    try {
        json = nlohmann::json::parse(*bytes);
    } catch (const std::exception&) {
        return std::unexpected(makeError(
            kRpcApiError, "project-file-invalid",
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
        return std::unexpected(makeError(
            kRpcApiError, "project-id-mismatch",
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
        return std::unexpected(makeError(
            kRpcInternalError, "random-failed", "cannot generate a project id",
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

std::expected<std::string, ServiceError>
ensureProjectVaultId(const fs::path& projectRoot, const fs::path& envelopeHint) {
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

std::expected<std::string, ServiceError> canonicalObjectPath(const std::string& value) {
    if (value.empty() || value.size() > kMaxObjectPathBytes) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-object-path",
            "object path must be non-empty and at most 4096 characters",
            nlohmann::json{{"field", "path"}}));
    }
    // fs::path silently collapses "//" and drops a trailing separator, so
    // reject malformed separators before iterating components.
    if (value.front() == '/' || value.back() == '/' || value.find("//") != std::string::npos) {
        return std::unexpected(makeError(
            kRpcPathDenied, "invalid-object-path",
            "object path must use single '/' separators with no leading or trailing slash",
            nlohmann::json{{"path", value}}));
    }
    const fs::path input(value);
    std::string canonical;
    for (const auto& component : input) {
        const std::string segment = component.generic_string();
        if (segment.empty() || segment == "." || segment == "..") {
            return std::unexpected(makeError(
                kRpcPathDenied, "invalid-object-path",
                "object path has an empty, '.', or '..' segment",
                nlohmann::json{{"path", value}, {"segment", segment}}));
        }
        if (segment.size() > kMaxPathSegmentBytes) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-object-path",
                "an object path segment exceeds 128 characters",
                nlohmann::json{{"path", value}}));
        }
        for (const char character : segment) {
            const auto byte = static_cast<unsigned char>(character);
            const bool allowed = (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') ||
                                 (byte >= '0' && byte <= '9') || character == '.' ||
                                 character == '_' || character == '-';
            if (!allowed) {
                return std::unexpected(makeError(
                    kRpcPathDenied, "invalid-object-path",
                    "object path segments may only use letters, digits, '.', '_', and '-'",
                    nlohmann::json{{"path", value}, {"segment", segment}}));
            }
        }
        if (!canonical.empty()) canonical.push_back('/');
        canonical += segment;
    }
    if (canonical.empty()) {
        return std::unexpected(makeError(kRpcPathDenied, "invalid-object-path",
                                         "object path has no usable segment",
                                         nlohmann::json{{"path", value}}));
    }
    return canonical;
}

fs::path sealedObjectPath(const fs::path& projectRoot, const std::string& canonicalPath) {
    return objectsDirectory(projectRoot) / (canonicalPath + ".sealed");
}

std::string sealedObjectEtag(const fs::path& path) {
    auto bytes = readFileBounded(path, kMaxSealedBytes);
    if (!bytes.has_value()) return "0x0";
    return core::formatHashHex(core::fnv1a64(*bytes));
}

// --- Vault methods ---------------------------------------------------------

namespace {
bool rotationJournalPending(const std::filesystem::path& projectRoot);
}

std::expected<nlohmann::json, ServiceError>
vaultCreate(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    const std::string passphrase = requireString(params, "passphrase");
    if (passphrase.empty() || passphrase.size() > kMaxPassphraseBytes) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-passphrase",
            "passphrase must be 1..1024 characters",
            nlohmann::json{{"maximum", kMaxPassphraseBytes}}));
    }
    const bool force = optionalBool(params, "force", false);
    const bool withRecovery = optionalBool(params, "recovery", true);
    const std::string recoveryMode = optionalString(params, "recoveryMode").value_or("code");
    if (recoveryMode != "code" && recoveryMode != "shares") {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-recovery-mode",
            "recoveryMode must be 'code' or 'shares'",
            nlohmann::json{{"field", "recoveryMode"}, {"value", recoveryMode}}));
    }
    if (!withRecovery && recoveryMode != "code") {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-recovery-mode",
            "recoveryMode requires recovery=true",
            nlohmann::json{{"field", "recoveryMode"}}));
    }
    if (rotationJournalPending(context.projectPath)) {
        return std::unexpected(makeError(
            kRpcApiError, "project-rotation-pending",
            "a project-key rotation is pending; unlock with the rotation passphrase to finish it",
            nlohmann::json{{"hint", "vault.unlock"}}));
    }
    auto existingState = readSealedProjectState(context.projectPath);
    if (!existingState.has_value()) return std::unexpected(existingState.error());
    if (existingState->sealed) {
        return std::unexpected(makeError(
            kRpcApiError, "project-sealed",
            "the project is sealed; unseal it before creating a new key envelope",
            nlohmann::json{{"hint", "project.unseal"}}));
    }
    const fs::path target = envelopePathFor(params, context, /*forWrite=*/true);
    std::error_code error;
    if (fs::exists(target, error) && !force) {
        return std::unexpected(makeError(
            kRpcApiError, "vault-already-initialized",
            "a key envelope already exists; pass force=true to replace it and shred all objects",
            nlohmann::json{{"path", target.generic_string()}}));
    }

    auto ensuredId = ensureProjectVaultId(context.projectPath, target);
    if (!ensuredId.has_value()) return std::unexpected(ensuredId.error());
    const std::string projectId = *ensuredId;
    std::string recoveryCode;
    std::vector<std::string> recoveryShares;
    vault::KeyEnvelope envelope;
    if (withRecovery && recoveryMode == "shares") {
        auto created = vault::createKeyEnvelope(projectId, passphrase);
        if (!created.has_value()) return std::unexpected(fromVaultError(created.error()));
        envelope = std::move(*created);
        auto project = vault::unlockProjectKey(envelope, passphrase);
        if (!project.has_value()) return std::unexpected(fromVaultError(project.error()));
        auto material = vault::createRecoveryShares(projectId, *project);
        if (!material.has_value()) return std::unexpected(fromVaultError(material.error()));
        envelope.recovery = std::move(material->wrap);
        recoveryShares = std::move(material->shares);
    } else if (withRecovery) {
        auto created = vault::createKeyEnvelopeWithRecovery(projectId, passphrase);
        if (!created.has_value()) return std::unexpected(fromVaultError(created.error()));
        envelope = std::move(created->envelope);
        recoveryCode = std::move(created->recoveryCode);
    } else {
        auto created = vault::createKeyEnvelope(projectId, passphrase);
        if (!created.has_value()) return std::unexpected(fromVaultError(created.error()));
        envelope = std::move(*created);
    }
    auto written = vault::writeKeyEnvelopeFile(target, envelope);
    if (!written.has_value()) return std::unexpected(fromVaultError(written.error()));
    auto unlocked = context.vaultKey->unlock(target, passphrase, projectId);
    if (!unlocked.has_value()) return std::unexpected(unlocked.error());

    // A forced re-key makes every prior sealed object unrecoverable. Remove the
    // ciphertext too so the old objects do not linger on disk.
    bool shredded = false;
    if (force) {
        std::lock_guard<std::mutex> guard(objectMutationMutex());
        std::error_code cleanup;
        fs::remove_all(objectsDirectory(context.projectPath), cleanup);
        cleanup.clear();
        fs::remove_all(historyDirectory(context.projectPath), cleanup);
        shredded = !cleanup;
    }

    nlohmann::json status = context.vaultKey->status();
    status["created"] = true;
    status["envelope_path"] = target.generic_string();
    status["recovery"] = withRecovery;
    status["recovery_mode"] = withRecovery ? recoveryMode : "none";
    if (withRecovery && recoveryMode == "shares") {
        status["recovery_shares"] = recoveryShares;
        status["recovery_threshold"] = vault::kRecoveryShareThreshold;
    } else if (withRecovery) {
        status["recovery_code"] = recoveryCode;
    }
    if (force) status["objects_shredded"] = shredded;
    return status;
}

namespace {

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

std::string rotationStringField(const nlohmann::json& json, const char* key) {
    const auto found = json.find(key);
    return found != json.end() && found->is_string() ? found->get<std::string>() : std::string();
}

std::uint64_t rotationUintField(const nlohmann::json& json, const char* key) {
    const auto found = json.find(key);
    if (found == json.end() || !found->is_number_integer()) return 0;
    if (found->is_number_unsigned()) return found->get<std::uint64_t>();
    const std::int64_t value = found->get<std::int64_t>();
    return value < 0 ? 0 : static_cast<std::uint64_t>(value);
}

std::optional<std::array<std::uint8_t, vault::kKeyIdBytes>> parseKeyId(std::string text) {
    if (text.size() >= 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        text.erase(0, 2);
    }
    if (text.size() != vault::kKeyIdBytes * 2) return std::nullopt;
    std::array<std::uint8_t, vault::kKeyIdBytes> id{};
    for (std::size_t index = 0; index < id.size(); ++index) {
        const int high = hexDigit(text[index * 2]);
        const int low = hexDigit(text[index * 2 + 1]);
        if (high < 0 || low < 0) return std::nullopt;
        id[index] = static_cast<std::uint8_t>((high << 4) | low);
    }
    return id;
}

std::optional<std::vector<std::uint8_t>> parseHeaderHex(const std::string& text,
                                                        std::size_t maxBytes) {
    std::string value = text;
    if (value.size() >= 2 && value[0] == '0' && (value[1] == 'x' || value[1] == 'X')) {
        value.erase(0, 2);
    }
    if (value.size() % 2 != 0 || value.size() / 2 > maxBytes) return std::nullopt;
    std::vector<std::uint8_t> bytes(value.size() / 2, 0);
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        const int high = hexDigit(value[index * 2]);
        const int low = hexDigit(value[index * 2 + 1]);
        if (high < 0 || low < 0) return std::nullopt;
        bytes[index] = static_cast<std::uint8_t>((high << 4) | low);
    }
    return bytes;
}

std::uint64_t rotationMaxBytes(RotationStore store) {
    return store == RotationStore::Sealed
               ? kMaxSealedProjectFileBytes + (2ull << 20)
               : kMaxSealedBytes;
}

vault::ObjectContext rotationContext(const fs::path& projectRoot,
                                     const RotationFile& file) {
    return vault::ObjectContext{projectVaultId(projectRoot), file.path, file.version};
}

fs::path rotationFilePath(const fs::path& projectRoot, RotationStore store,
                          const std::string& path, const std::string& version,
                          std::uint64_t revision) {
    switch (store) {
        case RotationStore::Object:
            return sealedObjectPath(projectRoot, path);
        case RotationStore::History:
            return objectHistoryDirectory(projectRoot, path) /
                   historyEntryName(revision, version);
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
                nlohmann::json{{"path", path.generic_string()},
                               {"error", error.message()}}));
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
    if (!json.is_object() || rotationUintField(json, "format_version") !=
                                     kRotationJournalVersion ||
        rotationStringField(json, "project_id") != projectId) {
        return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                         "project-key rotation journal has an invalid header"));
    }
    auto oldKeyId = parseKeyId(rotationStringField(json, "old_key_id"));
    auto newKeyId = parseKeyId(rotationStringField(json, "new_key_id"));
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
    if (filesIt == json.end() || !filesIt->is_array() ||
        filesIt->size() > kMaxRotationFiles) {
        return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                         "project-key rotation journal has an invalid file list"));
    }
    for (const auto& item : *filesIt) {
        if (!item.is_object()) {
            return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                             "project-key rotation journal entry is invalid"));
        }
        auto store = rotationStoreFromName(rotationStringField(item, "store"));
        auto canonical = canonicalObjectPath(rotationStringField(item, "path"));
        const std::string version = rotationStringField(item, "version");
        if (!store.has_value() || !canonical.has_value() ||
            !safeRotationVersion(version)) {
            return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                             "project-key rotation journal entry is invalid"));
        }
        const std::uint64_t revision = rotationUintField(item, "revision");
        if (*store == RotationStore::History && revision == 0) {
            return std::unexpected(makeError(kRpcInternalError, "rotation-journal-invalid",
                                             "project-key rotation history entry has no revision"));
        }
        auto header = parseHeaderHex(rotationStringField(item, "header"),
                                     vault::kMaxObjectHeaderBytes);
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

std::expected<void, ServiceError>
writeRotationJournal(const fs::path& projectRoot, const RotationJournal& journal) {
    nlohmann::json files = nlohmann::json::array();
    for (const auto& file : journal.files) {
        nlohmann::json entry{{"header", hexBytes(file.header)},
                             {"path", file.path},
                             {"store", rotationStoreName(file.store)},
                             {"version", file.version}};
        if (file.store == RotationStore::History) entry["revision"] = file.revision;
        files.push_back(std::move(entry));
    }
    nlohmann::json json{{"files", std::move(files)},
                        {"format_version", kRotationJournalVersion},
                        {"new_key_id", hexBytes(journal.newKeyId)},
                        {"old_envelope", journal.oldEnvelope.toJSON()},
                        {"old_key_id", hexBytes(journal.oldKeyId)},
                        {"project_id", journal.projectId}};
    if (journal.manifest.has_value()) json["manifest"] = *journal.manifest;
    const std::string text = json.dump(2) + "\n";
    if (text.size() > kMaxRotationJournalBytes) {
        return std::unexpected(makeError(kRpcCapExceeded, "rotation-journal-too-large",
                                         "project-key rotation journal exceeds the size cap",
                                         nlohmann::json{{"maximum",
                                                         kMaxRotationJournalBytes}}));
    }
    return writeFileAtomic0600(rotationJournalPath(projectRoot), text);
}

std::expected<void, ServiceError>
restoreRotationFileHeader(const RotationFile& file,
                          std::span<const std::uint8_t> originalHeader) {
    auto bytes = readFileBounded(file.file, rotationMaxBytes(file.store));
    if (!bytes.has_value()) return std::unexpected(bytes.error());
    auto currentHeader = vault::sealedObjectHeader(
        std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size()));
    if (!currentHeader.has_value()) return std::unexpected(fromVaultError(currentHeader.error()));
    std::string restored(reinterpret_cast<const char*>(originalHeader.data()),
                         originalHeader.size());
    restored.append(*bytes, currentHeader->size(), bytes->size() - currentHeader->size());
    return writeFileAtomic0600(file.file, restored);
}

std::expected<void, ServiceError>
rollbackRotation(const fs::path& projectRoot, const RotationJournal& journal) {
    for (const auto& file : journal.files) {
        auto restored = restoreRotationFileHeader(file, file.header);
        if (!restored.has_value()) return std::unexpected(restored.error());
    }
    if (journal.manifest.has_value()) {
        auto written = writeFileAtomic0600(sealedProjectManifestPath(projectRoot),
                                           *journal.manifest);
        if (!written.has_value()) return std::unexpected(written.error());
    }
    std::error_code error;
    fs::remove(rotationJournalPath(projectRoot), error);
    if (error) {
        return std::unexpected(makeError(
            kRpcInternalError, "rotation-journal-remove-failed",
            "project-key rotation rolled back but its journal could not be removed",
            nlohmann::json{{"error", error.message()}}));
    }
    return {};
}

std::expected<std::vector<RotationFile>, ServiceError>
enumerateRotationFiles(const fs::path& projectRoot) {
    std::vector<RotationFile> files;
    const auto addFile = [&](RotationStore store, const fs::path& file,
                             const std::string& path, const std::string& version,
                             std::uint64_t revision)
        -> std::expected<void, ServiceError> {
        auto bytes = readFileBounded(file, rotationMaxBytes(store));
        if (!bytes.has_value()) return std::unexpected(bytes.error());
        auto header = vault::sealedObjectHeader(
            std::span<const std::uint8_t>(
                reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size()));
        if (!header.has_value()) return std::unexpected(fromVaultError(header.error()));
        files.push_back(RotationFile{store, file, path, version, revision,
                                     std::move(*header)});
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
        return std::unexpected(makeError(
            kRpcInternalError, "rotation-scan-failed",
            "cannot inspect sealed objects for project-key rotation",
            nlohmann::json{{"error", objectsError.message()}}));
    }
    if (objectsExist && fs::is_directory(objects, objectsError)) {
        for (fs::recursive_directory_iterator it(
                 objects, fs::directory_options::skip_permission_denied, objectsError),
             end;
             !objectsError && it != end; it.increment(objectsError)) {
            std::error_code statusError;
            const fs::file_status status = it->symlink_status(statusError);
            if (statusError) break;
            if (fs::is_symlink(status)) {
                return std::unexpected(makeError(
                    kRpcPathDenied, "rotation-symlink",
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
        return std::unexpected(makeError(
            kRpcInternalError, "rotation-scan-failed",
            "cannot scan sealed objects for project-key rotation",
            nlohmann::json{{"error", objectsError.message()}}));
    }

    const fs::path history = historyDirectory(projectRoot);
    std::error_code historyError;
    const bool historyExists = fs::exists(history, historyError);
    if (historyError) {
        return std::unexpected(makeError(
            kRpcInternalError, "rotation-scan-failed",
            "cannot inspect sealed object history for project-key rotation",
            nlohmann::json{{"error", historyError.message()}}));
    }
    if (historyExists && fs::is_directory(history, historyError)) {
        for (fs::recursive_directory_iterator it(
                 history, fs::directory_options::skip_permission_denied, historyError),
             end;
             !historyError && it != end; it.increment(historyError)) {
            std::error_code statusError;
            const fs::file_status status = it->symlink_status(statusError);
            if (statusError) break;
            if (fs::is_symlink(status)) {
                return std::unexpected(makeError(
                    kRpcPathDenied, "rotation-symlink",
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
            auto added = addFile(RotationStore::History, it->path(), *canonical, version,
                                 revision);
            if (!added.has_value()) return std::unexpected(added.error());
        }
    }
    if (historyError) {
        return std::unexpected(makeError(
            kRpcInternalError, "rotation-scan-failed",
            "cannot scan sealed object history for project-key rotation",
            nlohmann::json{{"error", historyError.message()}}));
    }

    auto state = readSealedProjectState(projectRoot);
    if (!state.has_value()) return std::unexpected(state.error());
    if (state->sealed) {
        for (const auto& entry : state->objects) {
            auto added = addFile(RotationStore::Sealed,
                                 sealedProjectObjectPath(projectRoot, entry.path), entry.path,
                                 std::string(kSealedProjectObjectVersion), 0);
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

std::expected<void, ServiceError>
rewrapRotationFile(const fs::path& projectRoot, const RotationFile& file,
                   const vault::ProjectKey& oldKey, const vault::ProjectKey& newKey) {
    auto bytes = readFileBounded(file.file, rotationMaxBytes(file.store));
    if (!bytes.has_value()) return std::unexpected(bytes.error());
    auto rewrapped = vault::rewrapObject(
        oldKey, newKey, rotationContext(projectRoot, file),
        std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size()));
    if (!rewrapped.has_value()) return std::unexpected(fromVaultError(rewrapped.error()));
    return writeFileAtomic0600(
        file.file,
        std::string(reinterpret_cast<const char*>(rewrapped->data()), rewrapped->size()));
}

struct RotationRecovery {
    std::string action;
    std::size_t files = 0;
};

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
        return std::unexpected(makeError(
            kRpcInternalError, "rotation-key-mismatch",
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
        return std::unexpected(makeError(
            kRpcInternalError, "rotation-key-mismatch",
            "the journal old key does not match its key envelope"));
    }

    std::size_t rotated = 0;
    // The held key is the new key; rewrap every remaining old-key file.
    auto completed = context.vaultKey->withKey(
        [&](const vault::ProjectKey& newKey)
            -> std::expected<void, ServiceError> {
            for (const auto& file : (*journal)->files) {
                auto bytes = readFileBounded(file.file, rotationMaxBytes(file.store));
                if (!bytes.has_value()) return std::unexpected(bytes.error());
                auto keyId = vault::sealedObjectKeyId(
                    std::span<const std::uint8_t>(
                        reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size()));
                if (!keyId.has_value()) return std::unexpected(fromVaultError(keyId.error()));
                if (*keyId == (*journal)->newKeyId) continue;
                if (*keyId != (*journal)->oldKeyId) {
                    return std::unexpected(makeError(
                        kRpcInternalError, "rotation-key-mismatch",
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
        return std::unexpected(makeError(
            kRpcInternalError, "rotation-journal-remove-failed",
            "project-key rotation completed but its journal could not be removed",
            nlohmann::json{{"error", error.message()}}));
    }
    return std::optional<RotationRecovery>{RotationRecovery{"completed", rotated}};
}

}  // namespace

std::expected<nlohmann::json, ServiceError>
vaultUnlock(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    const std::string passphrase = requireString(params, "passphrase");
    const fs::path target = envelopePathFor(params, context, /*forWrite=*/false);
    auto state = readSealedProjectState(context.projectPath);
    if (!state.has_value()) return std::unexpected(state.error());
    std::unique_lock<std::shared_mutex> guard(sealedProjectMutex(), std::defer_lock);
    if (state->sealed) guard.lock();

    auto ensuredId = ensureProjectVaultId(context.projectPath, target);
    if (!ensuredId.has_value()) return std::unexpected(ensuredId.error());
    const std::string projectId = *ensuredId;
    auto unlocked = context.vaultKey->unlock(target, passphrase, projectId);
    if (!unlocked.has_value()) return std::unexpected(unlocked.error());
    auto recovered = recoverProjectKeyRotation(context, passphrase, target, projectId);
    if (!recovered.has_value()) {
        context.vaultKey->lock();
        return std::unexpected(recovered.error());
    }
    if (state->sealed) {
        auto materialized = context.vaultKey->withKey(
            [&](const vault::ProjectKey& key) -> std::expected<void, ServiceError> {
                return ensureSealedProjectWorktree(context.projectPath, key);
            });
        if (!materialized.has_value()) {
            context.vaultKey->lock();
            return std::unexpected(materialized.error());
        }
    }
    nlohmann::json status = context.vaultKey->status();
    status["project_sealed"] = state->sealed;
    if (state->sealed) status["worktree_present"] = true;
    if (recovered->has_value()) {
        status["rotation_recovered"] = (*recovered)->action;
        status["rotation_files"] = (*recovered)->files;
    }
    return status;
}

std::expected<nlohmann::json, ServiceError>
vaultRecover(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    const bool hasCode =
        params.contains("recoveryCode") && !params.at("recoveryCode").is_null();
    const bool hasShares =
        params.contains("recoveryShares") && !params.at("recoveryShares").is_null();
    if (hasCode == hasShares) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-recovery-params",
            "provide exactly one of 'recoveryCode' or 'recoveryShares'",
            nlohmann::json{{"fields", nlohmann::json::array({"recoveryCode", "recoveryShares"})}}));
    }
    std::string recoveryCode;
    std::vector<std::string> recoveryShares;
    if (hasCode) {
        recoveryCode = requireString(params, "recoveryCode");
        if (recoveryCode.empty() || recoveryCode.size() > kMaxPassphraseBytes) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-recovery-code",
                "recoveryCode must be 1..1024 characters",
                nlohmann::json{{"maximum", kMaxPassphraseBytes}}));
        }
    } else {
        const auto& array = params.at("recoveryShares");
        if (!array.is_array() || array.empty() ||
            array.size() > vault::kMaxRecoveryShares) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-recovery-shares",
                "recoveryShares must be a non-empty array within the share cap",
                nlohmann::json{{"maximum", vault::kMaxRecoveryShares}}));
        }
        for (const auto& entry : array) {
            if (!entry.is_string()) {
                return std::unexpected(makeError(
                    kRpcInvalidParams, "invalid-recovery-shares",
                    "every recovery share must be a string"));
            }
            std::string share = entry.get<std::string>();
            if (share.empty() || share.size() > kMaxPassphraseBytes) {
                return std::unexpected(makeError(
                    kRpcInvalidParams, "invalid-recovery-share",
                    "every recovery share must be 1..1024 characters",
                    nlohmann::json{{"maximum", kMaxPassphraseBytes}}));
            }
            recoveryShares.push_back(std::move(share));
        }
    }
    if (rotationJournalPending(context.projectPath)) {
        return std::unexpected(makeError(
            kRpcApiError, "project-rotation-pending",
            "a project-key rotation is pending; unlock with the rotation passphrase to finish it",
            nlohmann::json{{"hint", "vault.unlock"}}));
    }
    // Recovery consumes the envelope's recovery wrap, so the envelope is a
    // write target even though the caller only supplies recovery material.
    const fs::path target = envelopePathFor(params, context, /*forWrite=*/true);
    auto state = readSealedProjectState(context.projectPath);
    if (!state.has_value()) return std::unexpected(state.error());
    std::unique_lock<std::shared_mutex> guard(sealedProjectMutex(), std::defer_lock);
    if (state->sealed) guard.lock();

    auto ensuredId = ensureProjectVaultId(context.projectPath, target);
    if (!ensuredId.has_value()) return std::unexpected(ensuredId.error());
    std::expected<void, ServiceError> unlocked = hasCode
        ? context.vaultKey->unlockWithRecovery(target, recoveryCode, *ensuredId)
        : context.vaultKey->unlockWithRecoveryShares(target, recoveryShares, *ensuredId);
    if (!unlocked.has_value()) return std::unexpected(unlocked.error());
    if (state->sealed) {
        auto materialized = context.vaultKey->withKey(
            [&](const vault::ProjectKey& key) -> std::expected<void, ServiceError> {
                return ensureSealedProjectWorktree(context.projectPath, key);
            });
        if (!materialized.has_value()) {
            context.vaultKey->lock();
            return std::unexpected(materialized.error());
        }
    }
    nlohmann::json status = context.vaultKey->status();
    status["recovered"] = true;
    status["recovery_consumed"] = true;
    status["recovery_mode"] = hasShares ? "shares" : "code";
    status["envelope_path"] = target.generic_string();
    status["project_sealed"] = state->sealed;
    if (state->sealed) status["worktree_present"] = true;
    return status;
}

std::expected<nlohmann::json, ServiceError>
vaultRecovery(api::Client&, const nlohmann::json&, const DispatchContext& context) {
    auto ensuredId = ensureProjectVaultId(context.projectPath);
    if (!ensuredId.has_value()) return std::unexpected(ensuredId.error());
    auto code = context.vaultKey->mintRecovery(*ensuredId);
    if (!code.has_value()) return std::unexpected(code.error());
    nlohmann::json status = context.vaultKey->status();
    status["recovery_created"] = true;
    status["recovery_mode"] = "code";
    status["recovery_code"] = *code;
    return status;
}

std::expected<nlohmann::json, ServiceError>
vaultRecoveryShamir(api::Client&, const nlohmann::json&, const DispatchContext& context) {
    auto ensuredId = ensureProjectVaultId(context.projectPath);
    if (!ensuredId.has_value()) return std::unexpected(ensuredId.error());
    auto shares = context.vaultKey->mintRecoveryShares(*ensuredId);
    if (!shares.has_value()) return std::unexpected(shares.error());
    nlohmann::json status = context.vaultKey->status();
    status["recovery_created"] = true;
    status["recovery_mode"] = "shares";
    status["recovery_shares"] = *shares;
    status["recovery_threshold"] = vault::kRecoveryShareThreshold;
    return status;
}

std::expected<nlohmann::json, ServiceError>
vaultRotate(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    const std::string passphrase = requireString(params, "passphrase");
    if (passphrase.empty() || passphrase.size() > kMaxPassphraseBytes) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-passphrase", "passphrase must be 1..1024 characters",
            nlohmann::json{{"maximum", kMaxPassphraseBytes}}));
    }
    const fs::path target = envelopePathFor(params, context, /*forWrite=*/true);
    auto ensuredId = ensureProjectVaultId(context.projectPath, target);
    if (!ensuredId.has_value()) return std::unexpected(ensuredId.error());
    const std::string projectId = *ensuredId;
    if (rotationJournalPending(context.projectPath)) {
        return std::unexpected(makeError(
            kRpcApiError, "project-rotation-pending",
            "a project-key rotation is pending; unlock with the rotation passphrase to finish it",
            nlohmann::json{{"hint", "vault.unlock"}}));
    }

    // Keep an existing recovery wrap valid across a passphrase rotation: it
    // wraps the same project KEK, and replacing the envelope must not silently
    // drop the only recovery path.
    std::optional<vault::KeyEnvelope> previous;
    if (auto existing = vault::readKeyEnvelopeFile(target);
        existing.has_value() && existing->projectId == projectId) {
        previous = std::move(*existing);
    }

    // Rewrap the held project key under a fresh master key. The project KEK is
    // unchanged, so existing sealed objects stay readable; only the envelope
    // changes. Re-unlocking afterwards verifies the new envelope.
    auto rotated = context.vaultKey->withKey(
        [&](const vault::ProjectKey& key) -> std::expected<void, ServiceError> {
            auto envelope = vault::rewrapKeyEnvelope(projectId, passphrase, key);
            if (!envelope.has_value()) return std::unexpected(fromVaultError(envelope.error()));
            if (previous.has_value() && previous->recovery.has_value()) {
                envelope->recovery = previous->recovery;
            }
            auto written = vault::writeKeyEnvelopeFile(target, *envelope);
            if (!written.has_value()) return std::unexpected(fromVaultError(written.error()));
            return {};
        });
    if (!rotated.has_value()) return std::unexpected(rotated.error());

    auto unlocked = context.vaultKey->unlock(target, passphrase, projectId);
    if (!unlocked.has_value()) return std::unexpected(unlocked.error());
    nlohmann::json status = context.vaultKey->status();
    status["rotated"] = true;
    status["envelope_path"] = target.generic_string();
    return status;
}

std::expected<nlohmann::json, ServiceError>
vaultRotateProject(api::Client&, const nlohmann::json& params,
                   const DispatchContext& context) {
    const std::string passphrase = requireString(params, "passphrase");
    if (passphrase.empty() || passphrase.size() > kMaxPassphraseBytes) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-passphrase", "passphrase must be 1..1024 characters",
            nlohmann::json{{"maximum", kMaxPassphraseBytes}}));
    }
    const fs::path target = envelopePathFor(params, context, /*forWrite=*/true);
    auto ensuredId = ensureProjectVaultId(context.projectPath, target);
    if (!ensuredId.has_value()) return std::unexpected(ensuredId.error());
    const std::string projectId = *ensuredId;

    std::unique_lock<std::shared_mutex> sealedGuard(sealedProjectMutex());
    std::lock_guard<std::mutex> objectGuard(objectMutationMutex());

    if (rotationJournalPending(context.projectPath)) {
        return std::unexpected(makeError(
            kRpcApiError, "project-rotation-pending",
            "a project-key rotation is already pending; unlock to finish or roll it back",
            nlohmann::json{{"hint", "vault.unlock"}}));
    }
    auto envelope = vault::readKeyEnvelopeFile(target);
    if (!envelope.has_value()) return std::unexpected(fromVaultError(envelope.error()));
    if (envelope->projectId != projectId) {
        return std::unexpected(makeError(
            kRpcUnauthorized, "vault-project-mismatch",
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
                return std::unexpected(makeError(
                    kRpcApiError, "vault-key-mismatch",
                    "the held key does not match the key envelope"));
            }

            auto files = enumerateRotationFiles(context.projectPath);
            if (!files.has_value()) return std::unexpected(files.error());
            auto generated = vault::generateProjectKey();
            if (!generated.has_value()) return std::unexpected(fromVaultError(generated.error()));
            newKey = std::move(*generated);

            auto nextEnvelope =
                vault::rewrapKeyEnvelope(projectId, passphrase, *newKey);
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
    status["recovery_mode"] = !recoveryCreated ? "none"
                              : recoverySharesMode ? "shares"
                                                   : "code";
    if (recoveryCreated && recoverySharesMode) {
        status["recovery_shares"] = recoveryShares;
        status["recovery_threshold"] = vault::kRecoveryShareThreshold;
    } else if (recoveryCreated) {
        status["recovery_code"] = recoveryCode;
    }
    if (journalPending) status["journal_pending"] = true;
    return status;
}

std::expected<nlohmann::json, ServiceError>
vaultLock(api::Client&, const nlohmann::json&, const DispatchContext& context) {
    auto state = readSealedProjectState(context.projectPath);
    if (!state.has_value()) return std::unexpected(state.error());
    std::unique_lock<std::shared_mutex> guard(sealedProjectMutex(), std::defer_lock);
    if (state->sealed) guard.lock();

    context.vaultKey->lock();
    nlohmann::json status = context.vaultKey->status();
    status["locked"] = true;
    if (state->sealed) {
        auto removed = removeSealedProjectWorktree(context.projectPath);
        status["worktree_removed"] = removed.has_value();
        if (!removed.has_value()) {
            return std::unexpected(makeError(
                kRpcApiError, "worktree-remove-failed",
                "the vault is locked but the sealed-project working tree could not be removed",
                removed.error().data));
        }
    }
    return status;
}

std::expected<nlohmann::json, ServiceError>
vaultStatus(api::Client&, const nlohmann::json&, const DispatchContext& context) {
    nlohmann::json status = context.vaultKey->status();
    status["rotation_pending"] = rotationJournalPending(context.projectPath);
    auto state = readSealedProjectState(context.projectPath);
    if (!state.has_value()) {
        // Status must stay readable so a malformed manifest can be diagnosed;
        // every operation that needs the sealed store still fails closed.
        status["project_sealed"] = nullptr;
        status["sealed_project_error"] = state.error().serviceCode;
        return status;
    }
    status["project_sealed"] = state->sealed;
    if (state->sealed) {
        std::error_code error;
        status["worktree_present"] =
            fs::is_directory(sealedProjectWorktreePath(context.projectPath), error) && !error;
        status["sealed_objects"] = state->objects.size();
    }
    return status;
}

// --- Object methods --------------------------------------------------------

std::expected<nlohmann::json, ServiceError>
objectList(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    std::string prefix;
    if (const auto found = params.find("prefix"); found != params.end() && found->is_string()) {
        prefix = found->get<std::string>();
        if (!prefix.empty()) {
            auto validated = canonicalObjectPath(prefix);
            if (!validated.has_value()) return std::unexpected(validated.error());
            prefix = *validated;
        }
    }

    std::vector<nlohmann::json> entries;
    const fs::path directory = objectsDirectory(context.projectPath);
    std::error_code error;
    if (fs::is_directory(directory, error) && !error) {
        for (fs::recursive_directory_iterator it(
                 directory, fs::directory_options::skip_permission_denied, error),
             end;
             !error && it != end; it.increment(error)) {
            std::error_code fileError;
            if (!it->is_regular_file(fileError) || fileError) continue;
            if (it->path().extension().string() != ".sealed") continue;
            const fs::path relative = fs::relative(it->path(), directory, fileError);
            if (fileError) continue;
            std::string path = relative.generic_string();
            path.resize(path.size() - std::string_view(".sealed").size());
            if (!prefix.empty() && path != prefix && path.rfind(prefix + "/", 0) != 0) continue;
            const auto size = it->file_size(fileError);
            if (fileError) continue;
            entries.push_back(nlohmann::json{{"path", path},
                                              {"sealed_bytes", size},
                                              {"etag", sealedObjectEtag(it->path())}});
        }
    }
    std::sort(entries.begin(), entries.end(), [](const nlohmann::json& a, const nlohmann::json& b) {
        return a.at("path").get<std::string>() < b.at("path").get<std::string>();
    });
    const std::size_t count = entries.size();
    nlohmann::json array = nlohmann::json::array();
    for (auto& entry : entries) array.push_back(std::move(entry));
    return nlohmann::json{{"objects", std::move(array)},
                          {"count", count},
                          {"version", std::string(kObjectVersion)}};
}

std::expected<nlohmann::json, ServiceError>
objectRead(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto path = canonicalObjectPath(requireString(params, "path"));
    if (!path.has_value()) return std::unexpected(path.error());

    std::string requestedEtag;
    const auto etagField = params.find("etag");
    if (etagField != params.end() && !etagField->is_null()) {
        if (!etagField->is_string() || etagField->get<std::string>().empty()) {
            return std::unexpected(makeError(kRpcInvalidParams, "invalid-type",
                                             "'etag' must be a non-empty string",
                                             nlohmann::json{{"field", "etag"}}));
        }
        requestedEtag = etagField->get<std::string>();
    }

    struct OpenedObject {
        ResolvedRevision revision;
        std::vector<std::uint8_t> content;
    };
    std::lock_guard<std::mutex> guard(objectMutationMutex());
    // Check the key first: a locked vault must not reveal whether an object
    // exists through an object-not-found response.
    auto opened = context.vaultKey->withKey(
        [&](const vault::ProjectKey& key) -> std::expected<OpenedObject, ServiceError> {
            ResolvedRevision revision;
            if (requestedEtag.empty()) {
                const fs::path target = sealedObjectPath(context.projectPath, *path);
                std::error_code error;
                if (!fs::is_regular_file(target, error) || error) {
                    return std::unexpected(makeError(
                        kRpcInvalidParams, "object-not-found",
                        "sealed object not found: " + *path, nlohmann::json{{"path", *path}}));
                }
                revision = makeResolved(
                    target, nextRevision(listHistory(context.projectPath, *path)),
                    std::string(kObjectVersion), true);
            } else {
                auto found = findRevision(context.projectPath, *path, requestedEtag);
                if (!found.has_value()) {
                    return std::unexpected(makeError(
                        kRpcInvalidParams, "object-version-not-found",
                        "no sealed revision matches the requested etag",
                        nlohmann::json{{"path", *path}, {"etag", requestedEtag}}));
                }
                revision = std::move(*found);
            }
            auto bytes = vault::readSealedObject(
                revision.file, key,
                objectContextFor(context.projectPath, *path, revision.version), kMaxSealedBytes);
            if (!bytes.has_value()) return std::unexpected(fromVaultError(bytes.error()));
            return OpenedObject{std::move(revision), std::move(*bytes)};
        });
    if (!opened.has_value()) return std::unexpected(opened.error());

    nlohmann::json result{{"path", *path},
                          {"bytes", opened->content.size()},
                          {"content_hex", hexBytes(opened->content)},
                          {"version", opened->revision.version},
                          {"etag", opened->revision.etag},
                          {"revision", opened->revision.revision},
                          {"current", opened->revision.current}};
    if (isTextualBytes(opened->content)) {
        result["content"] = std::string(opened->content.begin(), opened->content.end());
    }
    return result;
}

std::expected<nlohmann::json, ServiceError>
objectView(api::Client& client, const nlohmann::json& params,
           const DispatchContext& context) {
    auto read = objectRead(client, params, context);
    if (!read.has_value()) return std::unexpected(read.error());
    const std::string path = read->at("path").get<std::string>();
    const std::string etag = read->at("etag").get<std::string>();

    std::string hex = read->at("content_hex").get<std::string>();
    if (hex.size() >= 2 && hex[0] == '0' && (hex[1] == 'x' || hex[1] == 'X')) hex.erase(0, 2);
    std::vector<std::uint8_t> content(hex.size() / 2, 0);
    for (std::size_t index = 0; index < content.size(); ++index) {
        const int high = hexDigit(hex[index * 2]);
        const int low = hexDigit(hex[index * 2 + 1]);
        if (high < 0 || low < 0) {
            return std::unexpected(makeError(kRpcInternalError, "object-content-invalid",
                                             "stored object hex is malformed"));
        }
        content[index] = static_cast<std::uint8_t>((high << 4) | low);
    }

    auto view = buildObjectView(path, etag, content);
    if (!view.has_value()) return std::unexpected(view.error());
    nlohmann::json result = view->toJSON();
    result["revision"] = read->at("revision");
    result["current"] = read->at("current");
    result["version"] = read->at("version");
    return result;
}

std::expected<nlohmann::json, ServiceError>
objectWrite(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto path = canonicalObjectPath(requireString(params, "path"));
    if (!path.has_value()) return std::unexpected(path.error());
    auto content = objectContent(params);
    if (!content.has_value()) return std::unexpected(content.error());

    std::lock_guard<std::mutex> guard(objectMutationMutex());
    const fs::path target = sealedObjectPath(context.projectPath, *path);
    auto etagCheck = checkExpectedEtag(params, sealedObjectEtag(target));
    if (!etagCheck.has_value()) return std::unexpected(etagCheck.error());

    auto sealed = context.vaultKey->withKey(
        [&](const vault::ProjectKey& key)
            -> std::expected<std::vector<std::uint8_t>, ServiceError> {
            auto sealedBytes = vault::sealObject(key, objectContext(context, *path), *content);
            if (!sealedBytes.has_value()) {
                return std::unexpected(fromVaultError(sealedBytes.error()));
            }
            return std::move(*sealedBytes);
        });
    if (!sealed.has_value()) return std::unexpected(sealed.error());

    // Preserve the current revision before replacing it. If archiving fails the
    // write is aborted; a failed replacement can leave a duplicate history entry,
    // which is harmless.
    auto archived = archiveCurrentObject(context.projectPath, *path);
    if (!archived.has_value()) return std::unexpected(archived.error());
    pruneHistory(context.projectPath, *path);

    const std::string sealedText(reinterpret_cast<const char*>(sealed->data()), sealed->size());
    auto written = writeFileAtomic0600(target, sealedText);
    if (!written.has_value()) return std::unexpected(written.error());
    return nlohmann::json{{"path", *path},
                          {"bytes", content->size()},
                          {"version", std::string(kObjectVersion)},
                          {"etag", sealedObjectEtag(target)},
                          {"revision", nextRevision(listHistory(context.projectPath, *path))},
                          {"current", true}};
}

std::expected<nlohmann::json, ServiceError>
objectDelete(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto path = canonicalObjectPath(requireString(params, "path"));
    if (!path.has_value()) return std::unexpected(path.error());
    const fs::path target = sealedObjectPath(context.projectPath, *path);

    std::lock_guard<std::mutex> guard(objectMutationMutex());
    // Authenticate the object before shredding it: a wrong key or a path/context
    // mismatch must not be treated as a successful deletion, and a locked vault
    // must not reveal whether the object exists.
    auto verified = context.vaultKey->withKey(
        [&](const vault::ProjectKey& key) -> std::expected<void, ServiceError> {
            const std::string etag = sealedObjectEtag(target);
            if (etag == "0x0") {
                return std::unexpected(makeError(
                    kRpcInvalidParams, "object-not-found", "sealed object not found: " + *path,
                    nlohmann::json{{"path", *path}}));
            }
            auto etagCheck = checkExpectedEtag(params, etag);
            if (!etagCheck.has_value()) return std::unexpected(etagCheck.error());
            auto opened = vault::readSealedObject(target, key, objectContext(context, *path),
                                                  kMaxSealedBytes);
            if (!opened.has_value()) return std::unexpected(fromVaultError(opened.error()));
            return {};
        });
    if (!verified.has_value()) return std::unexpected(verified.error());

    // Deleting an object shreds every revision: keeping history would defeat the
    // deletion guarantee once the ciphertext is still readable with the live key.
    const auto history = listHistory(context.projectPath, *path);
    std::error_code error;
    fs::remove(target, error);
    if (error) {
        return std::unexpected(makeError(kRpcInternalError, "delete-failed",
                                         "cannot remove sealed object: " + error.message(),
                                         nlohmann::json{{"path", *path}}));
    }
    auto historyRemoved = removeObjectHistory(context.projectPath, *path);
    if (!historyRemoved.has_value()) return std::unexpected(historyRemoved.error());
    return nlohmann::json{{"deleted", *path}, {"revisions_deleted", history.size()}};
}

std::expected<nlohmann::json, ServiceError>
objectHistory(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto path = canonicalObjectPath(requireString(params, "path"));
    if (!path.has_value()) return std::unexpected(path.error());
    const std::uint32_t limit =
        requireUint32(params, "limit", 1, static_cast<std::uint32_t>(kMaxObjectHistoryEntries),
                      static_cast<std::uint32_t>(kMaxObjectHistoryEntries));

    std::lock_guard<std::mutex> guard(objectMutationMutex());
    const auto history = listHistory(context.projectPath, *path);
    const fs::path currentPath = sealedObjectPath(context.projectPath, *path);
    std::error_code error;
    nlohmann::json current = nullptr;
    if (fs::is_regular_file(currentPath, error) && !error) {
        const ResolvedRevision revision =
            makeResolved(currentPath, nextRevision(history), std::string(kObjectVersion), true);
        current = nlohmann::json{{"revision", revision.revision},
                                 {"version", revision.version},
                                 {"sealed_bytes", revision.sealedBytes},
                                 {"etag", revision.etag},
                                 {"current", true}};
    }
    nlohmann::json revisions = nlohmann::json::array();
    for (auto it = history.rbegin(); it != history.rend() && revisions.size() < limit; ++it) {
        revisions.push_back(nlohmann::json{{"revision", it->revision},
                                           {"version", it->version},
                                           {"sealed_bytes", it->sealedBytes},
                                           {"etag", sealedObjectEtag(it->path)},
                                           {"current", false}});
    }
    const std::size_t count = revisions.size();
    return nlohmann::json{{"path", *path},
                          {"current", std::move(current)},
                          {"revisions", std::move(revisions)},
                          {"count", count},
                          {"version", std::string(kObjectVersion)}};
}

std::expected<nlohmann::json, ServiceError>
objectDiff(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto path = canonicalObjectPath(requireString(params, "path"));
    if (!path.has_value()) return std::unexpected(path.error());

    const auto optionalEtag =
        [&](const char* field) -> std::expected<std::optional<std::string>, ServiceError> {
        const auto found = params.find(field);
        if (found == params.end() || found->is_null()) return std::optional<std::string>{};
        if (!found->is_string() || found->get<std::string>().empty()) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-type",
                std::string("'") + field + "' must be a non-empty string",
                nlohmann::json{{"field", field}}));
        }
        return std::optional<std::string>(found->get<std::string>());
    };
    auto fromEtag = optionalEtag("from");
    if (!fromEtag.has_value()) return std::unexpected(fromEtag.error());
    auto toEtag = optionalEtag("to");
    if (!toEtag.has_value()) return std::unexpected(toEtag.error());

    std::lock_guard<std::mutex> guard(objectMutationMutex());
    const auto history = listHistory(context.projectPath, *path);
    const fs::path currentPath = sealedObjectPath(context.projectPath, *path);
    std::error_code error;
    const bool hasCurrent = fs::is_regular_file(currentPath, error) && !error;

    const auto resolve =
        [&](const std::string& etag) -> std::expected<ResolvedRevision, ServiceError> {
        auto found = findRevision(context.projectPath, *path, etag);
        if (!found.has_value()) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "object-version-not-found",
                "no sealed revision matches the requested etag",
                nlohmann::json{{"path", *path}, {"etag", etag}}));
        }
        return std::move(*found);
    };

    ResolvedRevision toRevision;
    if (toEtag->has_value()) {
        auto resolved = resolve(**toEtag);
        if (!resolved.has_value()) return std::unexpected(resolved.error());
        toRevision = std::move(*resolved);
    } else if (hasCurrent) {
        toRevision =
            makeResolved(currentPath, nextRevision(history), std::string(kObjectVersion), true);
    } else {
        return std::unexpected(makeError(
            kRpcInvalidParams, "object-not-found", "sealed object not found: " + *path,
            nlohmann::json{{"path", *path}}));
    }

    ResolvedRevision fromRevision;
    if (fromEtag->has_value()) {
        auto resolved = resolve(**fromEtag);
        if (!resolved.has_value()) return std::unexpected(resolved.error());
        fromRevision = std::move(*resolved);
    } else if (!history.empty()) {
        fromRevision = makeResolved(history.back().path, history.back().revision,
                                    history.back().version, false);
    } else {
        fromRevision = toRevision;
    }

    struct DiffContents {
        std::vector<std::uint8_t> before;
        std::vector<std::uint8_t> after;
    };
    auto contents = context.vaultKey->withKey(
        [&](const vault::ProjectKey& key) -> std::expected<DiffContents, ServiceError> {
            auto before = vault::readSealedObject(
                fromRevision.file, key,
                objectContextFor(context.projectPath, *path, fromRevision.version),
                kMaxSealedBytes);
            if (!before.has_value()) return std::unexpected(fromVaultError(before.error()));
            auto after = vault::readSealedObject(
                toRevision.file, key,
                objectContextFor(context.projectPath, *path, toRevision.version), kMaxSealedBytes);
            if (!after.has_value()) return std::unexpected(fromVaultError(after.error()));
            return DiffContents{std::move(*before), std::move(*after)};
        });
    if (!contents.has_value()) return std::unexpected(contents.error());

    const bool changed = fromRevision.etag != toRevision.etag;
    nlohmann::json result{{"path", *path},
                          {"changed", changed},
                          {"from", revisionJson(fromRevision, contents->before.size())},
                          {"to", revisionJson(toRevision, contents->after.size())}};
    const ContentDiff diff = diffContent(contents->before, contents->after);
    if (!changed) {
        result["text"] = diff.textual;
        result["lines"] = nlohmann::json::array();
        return result;
    }
    result["text"] = diff.textual;
    if (!diff.textual) {
        result["binary"] = true;
        return result;
    }

    result["lines"] = diff.lines;
    result["truncated"] = diff.truncated;
    if (diff.json) {
        result["json"] = true;
        result["json_changes"] = diff.jsonChanges;
        result["json_truncated"] = diff.jsonTruncated;
    }
    return result;
}

}  // namespace voyabon::service::detail

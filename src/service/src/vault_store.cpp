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

#include "project_seal.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/vault.hpp"

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;

constexpr std::size_t kMaxObjectPathBytes = 4096;
constexpr std::size_t kMaxPathSegmentBytes = 128;
constexpr std::size_t kMaxPassphraseBytes = 1024;
constexpr std::uint64_t kMaxSealedBytes = kMaxObjectPlaintextBytes + (2ull << 20);
constexpr std::size_t kMaxObjectHistoryEntries = 20;
constexpr std::size_t kMaxDiffCells = 1'000'000;
constexpr std::size_t kMaxDiffLines = 10'000;
constexpr std::size_t kMaxJsonDiffEntries = 500;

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

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t newline = text.find('\n', start);
        if (newline == std::string::npos) {
            lines.push_back(text.substr(start));
            break;
        }
        lines.push_back(text.substr(start, newline - start));
        start = newline + 1;
    }
    return lines;
}

std::vector<nlohmann::json> diffLines(const std::vector<std::string>& before,
                                      const std::vector<std::string>& after, bool& truncated) {
    std::vector<nlohmann::json> changes;
    std::size_t prefix = 0;
    while (prefix < before.size() && prefix < after.size() && before[prefix] == after[prefix]) {
        ++prefix;
    }
    std::size_t suffix = 0;
    while (suffix < before.size() - prefix && suffix < after.size() - prefix &&
           before[before.size() - 1 - suffix] == after[after.size() - 1 - suffix]) {
        ++suffix;
    }
    const std::size_t beforeCount = before.size() - prefix - suffix;
    const std::size_t afterCount = after.size() - prefix - suffix;
    if (beforeCount == 0 && afterCount == 0) return changes;

    const auto append = [&](std::string_view op, const std::string& text) {
        if (changes.size() >= kMaxDiffLines) {
            truncated = true;
            return false;
        }
        changes.push_back(nlohmann::json{{"op", op}, {"text", text}});
        return true;
    };
    if (beforeCount == 0) {
        for (std::size_t index = 0; index < afterCount; ++index) {
            if (!append("add", after[prefix + index])) break;
        }
        return changes;
    }
    if (afterCount == 0) {
        for (std::size_t index = 0; index < beforeCount; ++index) {
            if (!append("remove", before[prefix + index])) break;
        }
        return changes;
    }
    if (beforeCount > kMaxDiffLines || afterCount > kMaxDiffLines ||
        beforeCount * afterCount > kMaxDiffCells) {
        for (std::size_t index = 0; index < beforeCount; ++index) {
            if (!append("remove", before[prefix + index])) return changes;
        }
        for (std::size_t index = 0; index < afterCount; ++index) {
            if (!append("add", after[prefix + index])) return changes;
        }
        return changes;
    }

    const std::size_t columns = afterCount + 1;
    std::vector<std::uint32_t> table((beforeCount + 1) * columns, 0);
    for (std::size_t i = beforeCount; i-- > 0;) {
        for (std::size_t j = afterCount; j-- > 0;) {
            if (before[prefix + i] == after[prefix + j]) {
                table[i * columns + j] = table[(i + 1) * columns + j + 1] + 1;
            } else {
                table[i * columns + j] =
                    std::max(table[(i + 1) * columns + j], table[i * columns + j + 1]);
            }
        }
    }
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < beforeCount && j < afterCount) {
        if (before[prefix + i] == after[prefix + j]) {
            ++i;
            ++j;
        } else if (table[(i + 1) * columns + j] >= table[i * columns + j + 1]) {
            if (!append("remove", before[prefix + i])) return changes;
            ++i;
        } else {
            if (!append("add", after[prefix + j])) return changes;
            ++j;
        }
    }
    while (i < beforeCount) {
        if (!append("remove", before[prefix + i])) return changes;
        ++i;
    }
    while (j < afterCount) {
        if (!append("add", after[prefix + j])) return changes;
        ++j;
    }
    return changes;
}

std::string jsonPointerToken(const std::string& key) {
    std::string token;
    token.reserve(key.size());
    for (const char character : key) {
        if (character == '~') {
            token += "~0";
        } else if (character == '/') {
            token += "~1";
        } else {
            token.push_back(character);
        }
    }
    return token;
}

std::string childPointer(const std::string& parent, const std::string& token) {
    return parent + "/" + token;
}

std::string jsonTypeName(const nlohmann::json& value) {
    return std::string(value.type_name());
}

void appendJsonChanges(const nlohmann::json& before, const nlohmann::json& after,
                       const std::string& path, std::vector<nlohmann::json>& changes,
                       bool& truncated) {
    if (changes.size() >= kMaxJsonDiffEntries) {
        truncated = true;
        return;
    }
    if (before == after) return;
    if (before.is_object() && after.is_object()) {
        for (auto it = before.begin(); it != before.end(); ++it) {
            const std::string child = childPointer(path, jsonPointerToken(it.key()));
            const auto found = after.find(it.key());
            if (found == after.end()) {
                if (changes.size() >= kMaxJsonDiffEntries) {
                    truncated = true;
                    return;
                }
                changes.push_back(
                    nlohmann::json{{"op", "remove"}, {"path", child}, {"before", it.value()}});
            } else {
                appendJsonChanges(it.value(), *found, child, changes, truncated);
                if (truncated) return;
            }
        }
        for (auto it = after.begin(); it != after.end(); ++it) {
            if (before.contains(it.key())) continue;
            if (changes.size() >= kMaxJsonDiffEntries) {
                truncated = true;
                return;
            }
            changes.push_back(nlohmann::json{
                {"op", "add"}, {"path", childPointer(path, jsonPointerToken(it.key()))},
                {"after", it.value()}});
        }
        return;
    }
    if (before.is_array() && after.is_array()) {
        const std::size_t common = std::min(before.size(), after.size());
        for (std::size_t index = 0; index < common; ++index) {
            appendJsonChanges(before[index], after[index],
                              childPointer(path, std::to_string(index)), changes, truncated);
            if (truncated) return;
        }
        for (std::size_t index = common; index < before.size(); ++index) {
            if (changes.size() >= kMaxJsonDiffEntries) {
                truncated = true;
                return;
            }
            changes.push_back(nlohmann::json{
                {"op", "remove"}, {"path", childPointer(path, std::to_string(index))},
                {"before", before[index]}});
        }
        for (std::size_t index = common; index < after.size(); ++index) {
            if (changes.size() >= kMaxJsonDiffEntries) {
                truncated = true;
                return;
            }
            changes.push_back(nlohmann::json{
                {"op", "add"}, {"path", childPointer(path, std::to_string(index))},
                {"after", after[index]}});
        }
        return;
    }
    nlohmann::json change{{"op", "replace"}, {"path", path}};
    if (before.is_primitive() && after.is_primitive()) {
        change["before"] = before;
        change["after"] = after;
    } else {
        change["before_type"] = jsonTypeName(before);
        change["after_type"] = jsonTypeName(after);
    }
    changes.push_back(std::move(change));
}

std::optional<nlohmann::json> tryParseJson(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return std::nullopt;
    if (text[first] != '{' && text[first] != '[') return std::nullopt;
    try {
        return nlohmann::json::parse(text);
    } catch (const nlohmann::json::exception&) {
        return std::nullopt;
    }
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

bool isTextual(std::span<const std::uint8_t> bytes) {
    for (const std::uint8_t byte : bytes) {
        const bool allowed = byte == 0x09 || byte == 0x0a || byte == 0x0d ||
                             (byte >= 0x20 && byte <= 0x7e);
        if (!allowed) return false;
    }
    return true;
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

std::string projectVaultId(const fs::path& projectRoot) {
    return "proj_" + core::formatHashHex(core::fnv1a64(projectRoot.generic_string()));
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

    const std::string projectId = projectVaultId(context.projectPath);
    std::string recoveryCode;
    vault::KeyEnvelope envelope;
    if (withRecovery) {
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
    if (withRecovery) status["recovery_code"] = recoveryCode;
    if (force) status["objects_shredded"] = shredded;
    return status;
}

std::expected<nlohmann::json, ServiceError>
vaultUnlock(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    const std::string passphrase = requireString(params, "passphrase");
    const fs::path target = envelopePathFor(params, context, /*forWrite=*/false);
    auto state = readSealedProjectState(context.projectPath);
    if (!state.has_value()) return std::unexpected(state.error());
    std::unique_lock<std::shared_mutex> guard(sealedProjectMutex(), std::defer_lock);
    if (state->sealed) guard.lock();

    auto unlocked = context.vaultKey->unlock(target, passphrase,
                                             projectVaultId(context.projectPath));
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
    status["project_sealed"] = state->sealed;
    if (state->sealed) status["worktree_present"] = true;
    return status;
}

std::expected<nlohmann::json, ServiceError>
vaultRecover(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    const std::string recoveryCode = requireString(params, "recoveryCode");
    if (recoveryCode.empty() || recoveryCode.size() > kMaxPassphraseBytes) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-recovery-code",
            "recoveryCode must be 1..1024 characters",
            nlohmann::json{{"maximum", kMaxPassphraseBytes}}));
    }
    // Recovery consumes the envelope's recovery wrap, so the envelope is a
    // write target even though the caller only supplies a code.
    const fs::path target = envelopePathFor(params, context, /*forWrite=*/true);
    auto state = readSealedProjectState(context.projectPath);
    if (!state.has_value()) return std::unexpected(state.error());
    std::unique_lock<std::shared_mutex> guard(sealedProjectMutex(), std::defer_lock);
    if (state->sealed) guard.lock();

    auto unlocked = context.vaultKey->unlockWithRecovery(
        target, recoveryCode, projectVaultId(context.projectPath));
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
    status["envelope_path"] = target.generic_string();
    status["project_sealed"] = state->sealed;
    if (state->sealed) status["worktree_present"] = true;
    return status;
}

std::expected<nlohmann::json, ServiceError>
vaultRecovery(api::Client&, const nlohmann::json&, const DispatchContext& context) {
    auto code = context.vaultKey->mintRecovery(projectVaultId(context.projectPath));
    if (!code.has_value()) return std::unexpected(code.error());
    nlohmann::json status = context.vaultKey->status();
    status["recovery_created"] = true;
    status["recovery_code"] = *code;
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
    const std::string projectId = projectVaultId(context.projectPath);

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
    if (isTextual(opened->content)) {
        result["content"] = std::string(opened->content.begin(), opened->content.end());
    }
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
    if (!changed) {
        result["text"] = isTextual(contents->before);
        result["lines"] = nlohmann::json::array();
        return result;
    }
    const bool textual = isTextual(contents->before) && isTextual(contents->after);
    result["text"] = textual;
    if (!textual) {
        result["binary"] = true;
        return result;
    }

    const std::string beforeText(contents->before.begin(), contents->before.end());
    const std::string afterText(contents->after.begin(), contents->after.end());
    bool truncated = false;
    result["lines"] = diffLines(splitLines(beforeText), splitLines(afterText), truncated);
    result["truncated"] = truncated;

    const auto beforeJson = tryParseJson(beforeText);
    const auto afterJson = tryParseJson(afterText);
    if (beforeJson.has_value() && afterJson.has_value()) {
        std::vector<nlohmann::json> changes;
        bool jsonTruncated = false;
        appendJsonChanges(*beforeJson, *afterJson, "", changes, jsonTruncated);
        result["json"] = true;
        result["json_changes"] = std::move(changes);
        result["json_truncated"] = jsonTruncated;
    }
    return result;
}

}  // namespace voyabon::service::detail

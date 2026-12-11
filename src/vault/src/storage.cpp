// voyabon-vault - key-envelope persistence and sealed-object file I/O.
#include "voyabon/vault.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <fcntl.h>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

#include "voyabon/error_record.hpp"

namespace voyabon::vault {
namespace {

namespace fs = std::filesystem;
using core::ErrorRecord;

// Keep the KDF bounds in sync with deriveMasterKeyWithSalt in vault.cpp.
constexpr std::uint32_t kMaxKdfOps = 1'000;
constexpr std::uint64_t kMinKdfMemory = 8ull * 1024 * 1024;
constexpr std::uint64_t kMaxKdfMemory = 4ull * 1024 * 1024 * 1024;
constexpr std::size_t kMaxEnvelopeString = kMaxContextBytes;
constexpr std::size_t kMaxIoChunk = 1u << 30;

constexpr std::string_view kKdfAlgorithm = "argon2id13";
constexpr std::string_view kPassphraseSource = "passphrase";

template <typename T>
std::expected<T, ErrorRecord> storageError(
    std::string code, std::string message,
    nlohmann::json context = nlohmann::json::object()) {
    return std::unexpected(ErrorRecord(std::move(code), std::move(message), std::move(context)));
}

std::string errorText(int error) {
    return std::error_code(error, std::generic_category()).message();
}

std::string hexEncode(std::span<const std::uint8_t> bytes) {
    static constexpr char kHexDigits[] = "0123456789abcdef";
    std::string text = "0x";
    text.reserve(2 + bytes.size() * 2);
    for (const std::uint8_t byte : bytes) {
        text.push_back(kHexDigits[byte >> 4]);
        text.push_back(kHexDigits[byte & 0x0F]);
    }
    return text;
}

int hexDigit(char character) {
    if (character >= '0' && character <= '9') return character - '0';
    if (character >= 'a' && character <= 'f') return character - 'a' + 10;
    if (character >= 'A' && character <= 'F') return character - 'A' + 10;
    return -1;
}

std::expected<std::vector<std::uint8_t>, ErrorRecord> hexDecode(std::string_view text,
                                                                std::size_t expectedBytes,
                                                                const char* field) {
    if (text.size() >= 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        text.remove_prefix(2);
    }
    if (text.size() != expectedBytes * 2) {
        return storageError<std::vector<std::uint8_t>>(
            "invalid-envelope", "hex field has the wrong length",
            {{"field", field}, {"expected_bytes", expectedBytes}, {"actual_chars", text.size()}});
    }
    std::vector<std::uint8_t> bytes(expectedBytes, 0);
    for (std::size_t index = 0; index < expectedBytes; ++index) {
        const int high = hexDigit(text[index * 2]);
        const int low = hexDigit(text[index * 2 + 1]);
        if (high < 0 || low < 0) {
            return storageError<std::vector<std::uint8_t>>(
                "invalid-envelope", "hex field contains a non-hex character",
                {{"field", field}, {"index", index * 2}});
        }
        bytes[index] = static_cast<std::uint8_t>((high << 4) | low);
    }
    return bytes;
}

template <std::size_t N>
std::expected<std::array<std::uint8_t, N>, ErrorRecord> hexArrayField(const nlohmann::json& object,
                                                                      const char* key) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_string()) {
        return storageError<std::array<std::uint8_t, N>>(
            "invalid-envelope", "required hex field is missing or not a string", {{"field", key}});
    }
    auto decoded = hexDecode(it->get<std::string>(), N, key);
    if (!decoded.has_value()) return std::unexpected(decoded.error());
    std::array<std::uint8_t, N> result{};
    std::copy(decoded->begin(), decoded->end(), result.begin());
    return result;
}

std::expected<WrappedKey, ErrorRecord> wrappedKeyField(const nlohmann::json& object,
                                                       const char* field) {
    const auto it = object.find(field);
    if (it == object.end() || !it->is_object()) {
        return storageError<WrappedKey>("invalid-envelope", "required wrapped key is missing",
                                        {{"field", field}});
    }
    const auto keyId = hexArrayField<kKeyIdBytes>(*it, "key_id");
    if (!keyId.has_value()) return std::unexpected(keyId.error());
    const auto nonce = hexArrayField<kNonceBytes>(*it, "nonce");
    if (!nonce.has_value()) return std::unexpected(nonce.error());
    const auto ciphertext = hexArrayField<kKeyBytes + kAeadTagBytes>(*it, "ciphertext");
    if (!ciphertext.has_value()) return std::unexpected(ciphertext.error());
    WrappedKey wrapped;
    wrapped.keyId = *keyId;
    wrapped.nonce = *nonce;
    wrapped.ciphertext = *ciphertext;
    return wrapped;
}

std::optional<std::string> stringField(const nlohmann::json& object, const char* key) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_string()) return std::nullopt;
    return it->get<std::string>();
}

std::optional<std::int64_t> integerField(const nlohmann::json& object, const char* key) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_number_integer()) return std::nullopt;
    try {
        return it->get<std::int64_t>();
    } catch (const nlohmann::json::exception&) {
        return std::nullopt;
    }
}

std::expected<std::vector<std::uint8_t>, ErrorRecord> readFileBounded(const fs::path& path,
                                                                     std::uint64_t maxBytes) {
    if (path.empty()) {
        return storageError<std::vector<std::uint8_t>>("invalid-argument",
                                                        "file path must not be empty");
    }
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) {
        const int error = errno;
        return storageError<std::vector<std::uint8_t>>(
            error == ENOENT ? "not-found" : "read-error",
            "cannot open file: " + errorText(error),
            {{"file", path.string()}, {"errno", error}});
    }

    struct stat info {};
    if (::fstat(fd, &info) != 0) {
        const int error = errno;
        ::close(fd);
        return storageError<std::vector<std::uint8_t>>(
            "read-error", "cannot inspect file: " + errorText(error),
            {{"file", path.string()}, {"errno", error}});
    }
    if (!S_ISREG(info.st_mode)) {
        ::close(fd);
        return storageError<std::vector<std::uint8_t>>(
            "read-error", "path is not a regular file", {{"file", path.string()}});
    }
    if (info.st_size < 0) {
        ::close(fd);
        return storageError<std::vector<std::uint8_t>>(
            "read-error", "file size is invalid", {{"file", path.string()}});
    }
    const auto size = static_cast<std::uint64_t>(info.st_size);
    if (size > maxBytes) {
        ::close(fd);
        return storageError<std::vector<std::uint8_t>>(
            "too-large", "file exceeds the maximum size",
            {{"file", path.string()}, {"bytes", size}, {"maximum", maxBytes}});
    }
    if (size > std::numeric_limits<std::size_t>::max()) {
        ::close(fd);
        return storageError<std::vector<std::uint8_t>>(
            "too-large", "file does not fit in memory", {{"file", path.string()}});
    }

    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size), 0);
    std::size_t offset = 0;
    int readError = 0;
    while (offset < bytes.size()) {
        const std::size_t remaining = bytes.size() - offset;
        const std::size_t chunk = std::min<std::size_t>(remaining, kMaxIoChunk);
        const ssize_t received = ::read(fd, bytes.data() + offset, chunk);
        if (received < 0) {
            if (errno == EINTR) continue;
            readError = errno;
            break;
        }
        if (received == 0) break;
        offset += static_cast<std::size_t>(received);
    }
    ::close(fd);
    if (readError != 0) {
        return storageError<std::vector<std::uint8_t>>(
            "read-error", "cannot read file: " + errorText(readError),
            {{"file", path.string()}, {"errno", readError}});
    }
    if (offset != bytes.size()) {
        return storageError<std::vector<std::uint8_t>>(
            "read-error", "file changed while it was being read", {{"file", path.string()}});
    }
    return bytes;
}

std::expected<void, ErrorRecord> writeFileAtomic(const fs::path& path,
                                                 std::span<const std::uint8_t> bytes) {
    if (path.empty()) {
        return storageError<void>("invalid-argument", "file path must not be empty");
    }
    fs::path parent = path.parent_path();
    if (parent.empty()) {
        parent = ".";
    } else {
        auto ensured = ensurePrivateDirectory(parent);
        if (!ensured.has_value()) return std::unexpected(ensured.error());
    }
    std::error_code directoryError;
    if (!fs::is_directory(parent, directoryError) || directoryError) {
        return storageError<void>("directory-missing", "parent path is not a directory",
                                  {{"file", path.string()}, {"parent", parent.string()}});
    }

    const std::string filename = path.filename().string();
    if (filename.empty() || filename == "." || filename == "..") {
        return storageError<void>("invalid-argument", "file path has no usable filename",
                                  {{"file", path.string()}});
    }
    std::string pattern = (parent / ("." + filename + ".tmp.XXXXXX")).string();
    std::vector<char> patternBuffer(pattern.begin(), pattern.end());
    patternBuffer.push_back('\0');
    const int handle = ::mkstemp(patternBuffer.data());
    if (handle < 0) {
        const int error = errno;
        return storageError<void>(
            "write-error", "cannot create temporary file: " + errorText(error),
            {{"file", path.string()}, {"errno", error}});
    }
    const fs::path temporary(patternBuffer.data());

    int savedError = 0;
    bool ok = ::fchmod(handle, S_IRUSR | S_IWUSR) == 0;
    if (!ok) savedError = errno;
    std::size_t offset = 0;
    while (ok && offset < bytes.size()) {
        const std::size_t remaining = bytes.size() - offset;
        const std::size_t chunk = std::min<std::size_t>(remaining, kMaxIoChunk);
        const ssize_t written = ::write(handle, bytes.data() + offset, chunk);
        if (written < 0) {
            if (errno == EINTR) continue;
            savedError = errno;
            ok = false;
            break;
        }
        if (written == 0) {
            savedError = EIO;
            ok = false;
            break;
        }
        offset += static_cast<std::size_t>(written);
    }
    if (ok && ::fsync(handle) != 0) {
        savedError = errno;
        ok = false;
    }
    if (::close(handle) != 0 && ok) {
        savedError = errno;
        ok = false;
    }
    if (!ok) {
        ::unlink(temporary.c_str());
        return storageError<void>("write-error", "cannot write file: " + errorText(savedError),
                                  {{"file", path.string()},
                                   {"temporary", temporary.string()},
                                   {"errno", savedError}});
    }
    if (::rename(temporary.c_str(), path.c_str()) != 0) {
        const int error = errno;
        ::unlink(temporary.c_str());
        return storageError<void>("write-error", "cannot replace file: " + errorText(error),
                                  {{"file", path.string()}, {"errno", error}});
    }

    // Directory fsync is best-effort: some WSL/9p and network filesystems reject it
    // even when the rename itself is durable enough for local use.
    const int directoryFd = ::open(parent.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directoryFd >= 0) {
        (void)::fsync(directoryFd);
        (void)::close(directoryFd);
    }
    return {};
}

std::span<const std::uint8_t> textBytes(const std::string& text) {
    return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
}

template <typename T>
std::expected<T, ErrorRecord> withFileContext(std::expected<T, ErrorRecord> result,
                                              const fs::path& path) {
    if (result.has_value()) return std::move(result);
    ErrorRecord error = result.error();
    if (!error.context.is_object()) error.context = nlohmann::json::object();
    error.context["file"] = path.string();
    return std::unexpected(std::move(error));
}

}  // namespace

nlohmann::json KeyEnvelope::toJSON() const {
    nlohmann::json json{
        {"format_version", kKeyEnvelopeFormatVersion},
        {"kdf",
         nlohmann::json{{"algorithm", std::string(kKdfAlgorithm)},
                        {"mem_limit_bytes", kdf.memLimitBytes},
                        {"ops_limit", kdf.opsLimit},
                        {"parallelism", kdf.parallelism}}},
        {"master_key_id", hexEncode(masterKeyId)},
        {"project_id", projectId},
        {"salt", hexEncode(salt)},
        {"source", std::string(kPassphraseSource)},
        {"wrapped_project_key",
         nlohmann::json{{"ciphertext", hexEncode(wrappedProjectKey.ciphertext)},
                        {"key_id", hexEncode(wrappedProjectKey.keyId)},
                        {"nonce", hexEncode(wrappedProjectKey.nonce)}}},
    };
    if (recovery.has_value()) {
        nlohmann::json recoveryJson{
            {"master_key_id", hexEncode(recovery->masterKeyId)},
            {"wrapped_project_key",
             nlohmann::json{{"ciphertext", hexEncode(recovery->wrappedProjectKey.ciphertext)},
                            {"key_id", hexEncode(recovery->wrappedProjectKey.keyId)},
                            {"nonce", hexEncode(recovery->wrappedProjectKey.nonce)}}}};
        if (recovery->shares != 0) {
            recoveryJson["shares"] = recovery->shares;
            recoveryJson["threshold"] = recovery->threshold;
        }
        json["recovery"] = std::move(recoveryJson);
    }
    return json;
}

std::expected<KeyEnvelope, core::ErrorRecord> KeyEnvelope::fromJSON(
    const nlohmann::json& json) {
    if (!json.is_object()) {
        return storageError<KeyEnvelope>("invalid-envelope",
                                         "key envelope must be a JSON object");
    }
    const auto version = integerField(json, "format_version");
    if (!version.has_value()) {
        return storageError<KeyEnvelope>("invalid-envelope",
                                         "key envelope requires integer 'format_version'",
                                         {{"field", "format_version"}});
    }
    if (*version != static_cast<std::int64_t>(kKeyEnvelopeFormatVersion)) {
        return storageError<KeyEnvelope>(
            "unsupported-version", "key envelope format version is not supported",
            {{"format_version", *version}, {"supported", kKeyEnvelopeFormatVersion}});
    }
    const auto source = stringField(json, "source");
    if (!source.has_value()) {
        return storageError<KeyEnvelope>("invalid-envelope",
                                         "key envelope requires string 'source'",
                                         {{"field", "source"}});
    }
    if (*source != kPassphraseSource) {
        return storageError<KeyEnvelope>("unsupported-source",
                                         "key envelope source is not supported",
                                         {{"source", *source}});
    }
    const auto projectId = stringField(json, "project_id");
    if (!projectId.has_value() || projectId->empty() ||
        projectId->size() > kMaxEnvelopeString) {
        return storageError<KeyEnvelope>(
            "invalid-envelope", "key envelope requires a non-empty bounded 'project_id'",
            {{"field", "project_id"}});
    }

    const auto kdfIt = json.find("kdf");
    if (kdfIt == json.end() || !kdfIt->is_object()) {
        return storageError<KeyEnvelope>("invalid-envelope",
                                         "key envelope requires a 'kdf' object",
                                         {{"field", "kdf"}});
    }
    const auto algorithm = stringField(*kdfIt, "algorithm");
    if (!algorithm.has_value() || *algorithm != kKdfAlgorithm) {
        return storageError<KeyEnvelope>("invalid-envelope",
                                         "key envelope KDF algorithm is not supported",
                                         {{"field", "kdf.algorithm"}});
    }
    const auto ops = integerField(*kdfIt, "ops_limit");
    if (!ops.has_value() || *ops < 1 ||
        *ops > static_cast<std::int64_t>(kMaxKdfOps)) {
        return storageError<KeyEnvelope>("invalid-envelope",
                                         "key envelope KDF ops limit is out of range",
                                         {{"field", "kdf.ops_limit"}});
    }
    const auto memory = integerField(*kdfIt, "mem_limit_bytes");
    if (!memory.has_value() || *memory < static_cast<std::int64_t>(kMinKdfMemory) ||
        *memory > static_cast<std::int64_t>(kMaxKdfMemory)) {
        return storageError<KeyEnvelope>("invalid-envelope",
                                         "key envelope KDF memory limit is out of range",
                                         {{"field", "kdf.mem_limit_bytes"}});
    }
    const auto parallelism = integerField(*kdfIt, "parallelism");
    if (!parallelism.has_value() || *parallelism != 1) {
        return storageError<KeyEnvelope>(
            "invalid-envelope", "key envelope KDF parallelism must be 1",
            {{"field", "kdf.parallelism"}});
    }

    const auto salt = hexArrayField<kSaltBytes>(json, "salt");
    if (!salt.has_value()) return std::unexpected(salt.error());
    const auto masterKeyId = hexArrayField<kKeyIdBytes>(json, "master_key_id");
    if (!masterKeyId.has_value()) return std::unexpected(masterKeyId.error());

    auto wrapped = wrappedKeyField(json, "wrapped_project_key");
    if (!wrapped.has_value()) return std::unexpected(wrapped.error());

    std::optional<RecoveryWrap> recovery;
    if (const auto recoveryIt = json.find("recovery"); recoveryIt != json.end()) {
        if (!recoveryIt->is_object()) {
            return storageError<KeyEnvelope>("invalid-envelope",
                                             "envelope 'recovery' must be an object",
                                             {{"field", "recovery"}});
        }
        const auto recoveryKeyId = hexArrayField<kKeyIdBytes>(*recoveryIt, "master_key_id");
        if (!recoveryKeyId.has_value()) return std::unexpected(recoveryKeyId.error());
        auto recoveryWrapped = wrappedKeyField(*recoveryIt, "wrapped_project_key");
        if (!recoveryWrapped.has_value()) return std::unexpected(recoveryWrapped.error());
        RecoveryWrap wrap;
        wrap.masterKeyId = *recoveryKeyId;
        wrap.wrappedProjectKey = *recoveryWrapped;

        const auto shareCount = integerField(*recoveryIt, "shares");
        const auto threshold = integerField(*recoveryIt, "threshold");
        if (shareCount.has_value() != threshold.has_value()) {
            return storageError<KeyEnvelope>(
                "invalid-envelope",
                "envelope recovery requires both 'shares' and 'threshold' or neither",
                {{"field", "recovery"}});
        }
        if (shareCount.has_value()) {
            if (*shareCount < 2 ||
                *shareCount > static_cast<std::int64_t>(kMaxRecoveryShares) ||
                *threshold < 2 || *threshold > *shareCount) {
                return storageError<KeyEnvelope>(
                    "invalid-envelope", "envelope recovery share parameters are out of range",
                    {{"shares", *shareCount}, {"threshold", *threshold}});
            }
            wrap.shares = static_cast<std::uint32_t>(*shareCount);
            wrap.threshold = static_cast<std::uint32_t>(*threshold);
        }
        recovery = wrap;
    }

    KeyEnvelope envelope;
    envelope.projectId = *projectId;
    envelope.source = KeyEnvelopeSource::Passphrase;
    envelope.kdf = KdfParams{static_cast<std::uint32_t>(*ops),
                             static_cast<std::uint64_t>(*memory),
                             static_cast<std::uint32_t>(*parallelism)};
    envelope.salt = *salt;
    envelope.masterKeyId = *masterKeyId;
    envelope.wrappedProjectKey = *wrapped;
    envelope.recovery = recovery;
    return envelope;
}

std::expected<KeyEnvelope, core::ErrorRecord>
rewrapKeyEnvelope(std::string_view projectId, std::string_view passphrase,
                  const ProjectKey& project, const KdfParams& params) {
    if (projectId.empty() || projectId.size() > kMaxContextBytes) {
        return storageError<KeyEnvelope>(
            "invalid-argument", "project id must be non-empty and bounded",
            {{"field", "projectId"}});
    }
    if (!project.valid()) {
        return storageError<KeyEnvelope>("invalid-key",
                                         "project key is not valid (shredded or empty)",
                                         {{"field", "projectKey"}});
    }
    auto derived = deriveMasterKey(passphrase, params);
    if (!derived.has_value()) return std::unexpected(derived.error());
    auto wrapped =
        wrapProjectKey(derived->key, project, ProjectContext{std::string(projectId)});
    if (!wrapped.has_value()) return std::unexpected(wrapped.error());

    KeyEnvelope envelope;
    envelope.projectId = std::string(projectId);
    envelope.source = KeyEnvelopeSource::Passphrase;
    envelope.kdf = derived->params;
    envelope.salt = derived->salt;
    envelope.masterKeyId = derived->key.id();
    envelope.wrappedProjectKey = *wrapped;
    return envelope;
}

std::expected<KeyEnvelope, core::ErrorRecord> createKeyEnvelope(std::string_view projectId,
                                                                std::string_view passphrase,
                                                                const KdfParams& params) {
    auto project = generateProjectKey();
    if (!project.has_value()) return std::unexpected(project.error());
    return rewrapKeyEnvelope(projectId, passphrase, *project, params);
}

std::expected<KeyEnvelopeWithRecovery, core::ErrorRecord>
createKeyEnvelopeWithRecovery(std::string_view projectId, std::string_view passphrase,
                              const KdfParams& params) {
    auto project = generateProjectKey();
    if (!project.has_value()) return std::unexpected(project.error());
    auto envelope = rewrapKeyEnvelope(projectId, passphrase, *project, params);
    if (!envelope.has_value()) return std::unexpected(envelope.error());
    auto recovery = createRecovery(projectId, *project);
    if (!recovery.has_value()) return std::unexpected(recovery.error());
    envelope->recovery = std::move(recovery->wrap);
    return KeyEnvelopeWithRecovery{std::move(*envelope), std::move(recovery->code)};
}

std::expected<ProjectKey, core::ErrorRecord> unlockProjectKey(const KeyEnvelope& envelope,
                                                              std::string_view passphrase) {
    if (envelope.projectId.empty() || envelope.projectId.size() > kMaxContextBytes) {
        return storageError<ProjectKey>(
            "invalid-envelope", "key envelope project id is empty or too long",
            {{"field", "projectId"}});
    }
    if (envelope.source != KeyEnvelopeSource::Passphrase) {
        return storageError<ProjectKey>("unsupported-source",
                                        "key envelope source is not supported");
    }
    auto master = deriveMasterKeyWithSalt(passphrase, envelope.salt, envelope.kdf);
    if (!master.has_value()) return std::unexpected(master.error());
    if (master->id() != envelope.masterKeyId) {
        return storageError<ProjectKey>(
            "authentication-failed",
            "passphrase does not match the key envelope (wrong passphrase or modified envelope)");
    }
    return unwrapProjectKey(*master, envelope.wrappedProjectKey,
                            ProjectContext{envelope.projectId});
}

std::expected<void, core::ErrorRecord> ensurePrivateDirectory(
    const std::filesystem::path& directory) {
    if (directory.empty()) {
        return storageError<void>("invalid-argument", "directory path must not be empty");
    }
    std::error_code error;
    if (fs::exists(directory, error)) {
        if (error) {
            return storageError<void>("write-error",
                                      "cannot inspect directory: " + error.message(),
                                      {{"path", directory.string()}});
        }
        if (!fs::is_directory(directory, error) || error) {
            return storageError<void>("invalid-argument",
                                      "path exists but is not a directory",
                                      {{"path", directory.string()}});
        }
        // Existing directories are deliberately left untouched: chmod-ing an
        // arbitrary caller-supplied parent (for example /tmp) would be unsafe.
        return {};
    }
    if (error) {
        return storageError<void>("write-error",
                                  "cannot inspect directory: " + error.message(),
                                  {{"path", directory.string()}});
    }

    std::vector<fs::path> missing;
    fs::path current = directory;
    while (!current.empty() && !fs::exists(current, error)) {
        if (error) {
            return storageError<void>("write-error",
                                      "cannot inspect directory: " + error.message(),
                                      {{"path", current.string()}});
        }
        missing.push_back(current);
        const fs::path parent = current.parent_path();
        if (parent == current) break;
        current = parent;
    }
    for (auto it = missing.rbegin(); it != missing.rend(); ++it) {
        std::error_code createError;
        fs::create_directory(*it, createError);
        if (createError) {
            return storageError<void>("write-error",
                                      "cannot create directory: " + createError.message(),
                                      {{"path", it->string()}});
        }
        fs::permissions(*it, fs::perms::owner_all, fs::perm_options::replace, createError);
        if (createError) {
            return storageError<void>(
                "write-error",
                "cannot restrict directory permissions: " + createError.message(),
                {{"path", it->string()}});
        }
    }
    return {};
}

std::expected<void, core::ErrorRecord> writeKeyEnvelopeFile(const fs::path& path,
                                                            const KeyEnvelope& envelope) {
    const auto json = envelope.toJSON();
    auto validated = KeyEnvelope::fromJSON(json);
    if (!validated.has_value()) return std::unexpected(validated.error());
    std::string text;
    try {
        text = json.dump(2) + "\n";
    } catch (const std::exception& error) {
        return storageError<void>(
            "invalid-envelope", std::string("cannot serialize key envelope: ") + error.what());
    }
    return writeFileAtomic(path, textBytes(text));
}

std::expected<KeyEnvelope, core::ErrorRecord> readKeyEnvelopeFile(const fs::path& path) {
    auto bytes = readFileBounded(path, kMaxKeyEnvelopeBytes);
    if (!bytes.has_value()) return std::unexpected(bytes.error());
    const std::string text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    nlohmann::json json;
    try {
        json = nlohmann::json::parse(text);
    } catch (const std::exception& error) {
        return storageError<KeyEnvelope>(
            "invalid-json", std::string("invalid key envelope JSON: ") + error.what(),
            {{"file", path.string()}});
    }
    return withFileContext(KeyEnvelope::fromJSON(json), path);
}

std::expected<void, core::ErrorRecord> writeSealedObject(
    const fs::path& path, const ProjectKey& project, const ObjectContext& context,
    std::span<const std::uint8_t> plaintext) {
    auto sealed = sealObject(project, context, plaintext);
    if (!sealed.has_value()) return std::unexpected(sealed.error());
    return writeFileAtomic(path, *sealed);
}

std::expected<std::vector<std::uint8_t>, core::ErrorRecord> readSealedObject(
    const fs::path& path, const ProjectKey& project, const ObjectContext& context,
    std::uint64_t maxSealedBytes) {
    auto sealed = readFileBounded(path, maxSealedBytes);
    if (!sealed.has_value()) return std::unexpected(sealed.error());
    return withFileContext(openObject(project, context, *sealed), path);
}

}  // namespace voyabon::vault

// voyabon-service - sealed object APIs over voyabon-vault (Phase 6).
//
// The service holds the unlocked project KEK and exposes virtual object paths
// through scoped/audited methods. Object bytes are only written through
// vault::sealObject; no plaintext is stored on disk. Paths, sizes, and the
// content hash of the sealed file still leak (documented Phase 6 limit).
#include "vault_store.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "voyabon/hash.hpp"
#include "voyabon/vault.hpp"

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;

constexpr std::size_t kMaxObjectPathBytes = 4096;
constexpr std::size_t kMaxPathSegmentBytes = 128;
constexpr std::size_t kMaxPassphraseBytes = 1024;
constexpr std::uint64_t kMaxSealedBytes = kMaxObjectPlaintextBytes + (2ull << 20);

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

vault::ObjectContext objectContext(const DispatchContext& context,
                                   const std::string& canonicalPath) {
    return vault::ObjectContext{projectVaultId(context.projectPath), canonicalPath,
                                std::string(kObjectVersion)};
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
    return {};
}

void VaultKeyHolder::lock() {
    std::lock_guard<std::mutex> guard(mutex_);
    key_.reset();
    projectId_.clear();
    envelopePath_.clear();
}

nlohmann::json VaultKeyHolder::status() const {
    std::lock_guard<std::mutex> guard(mutex_);
    return nlohmann::json{
        {"locked", !key_.valid()},
        {"key_id", key_.valid() ? nlohmann::json(hexBytes(key_.id())) : nlohmann::json(nullptr)},
        {"project_id", projectId_},
        {"envelope", envelopePath_.empty() ? nlohmann::json(nullptr)
                                           : nlohmann::json(envelopePath_.generic_string())}};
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
    std::error_code error;
    if (!fs::is_regular_file(path, error) || error) return "0x0";
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return "0x0";
    const std::string bytes((std::istreambuf_iterator<char>(in)),
                            std::istreambuf_iterator<char>());
    return core::formatHashHex(core::fnv1a64(bytes));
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
    const fs::path target = envelopePathFor(params, context, /*forWrite=*/true);
    std::error_code error;
    if (fs::exists(target, error) && !force) {
        return std::unexpected(makeError(
            kRpcApiError, "vault-already-initialized",
            "a key envelope already exists; pass force=true to replace it and shred all objects",
            nlohmann::json{{"path", target.generic_string()}}));
    }

    const std::string projectId = projectVaultId(context.projectPath);
    auto envelope = vault::createKeyEnvelope(projectId, passphrase);
    if (!envelope.has_value()) return std::unexpected(fromVaultError(envelope.error()));
    auto written = vault::writeKeyEnvelopeFile(target, *envelope);
    if (!written.has_value()) return std::unexpected(fromVaultError(written.error()));
    auto unlocked = context.vaultKey->unlock(target, passphrase, projectId);
    if (!unlocked.has_value()) return std::unexpected(unlocked.error());

    nlohmann::json status = context.vaultKey->status();
    status["created"] = true;
    status["envelope_path"] = target.generic_string();
    return status;
}

std::expected<nlohmann::json, ServiceError>
vaultUnlock(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    const std::string passphrase = requireString(params, "passphrase");
    const fs::path target = envelopePathFor(params, context, /*forWrite=*/false);
    auto unlocked = context.vaultKey->unlock(target, passphrase,
                                             projectVaultId(context.projectPath));
    if (!unlocked.has_value()) return std::unexpected(unlocked.error());
    return context.vaultKey->status();
}

std::expected<nlohmann::json, ServiceError>
vaultLock(api::Client&, const nlohmann::json&, const DispatchContext& context) {
    context.vaultKey->lock();
    nlohmann::json status = context.vaultKey->status();
    status["locked"] = true;
    return status;
}

std::expected<nlohmann::json, ServiceError>
vaultStatus(api::Client&, const nlohmann::json&, const DispatchContext& context) {
    return context.vaultKey->status();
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
    const fs::path target = sealedObjectPath(context.projectPath, *path);
    // Check the key first: a locked vault must not reveal whether an object
    // exists through an object-not-found response.
    auto plaintext = context.vaultKey->withKey(
        [&](const vault::ProjectKey& key) -> std::expected<std::vector<std::uint8_t>, ServiceError> {
            std::error_code error;
            if (!fs::is_regular_file(target, error) || error) {
                return std::unexpected(makeError(
                    kRpcInvalidParams, "object-not-found", "sealed object not found: " + *path,
                    nlohmann::json{{"path", *path}}));
            }
            auto opened = vault::readSealedObject(target, key, objectContext(context, *path),
                                                  kMaxSealedBytes);
            if (!opened.has_value()) return std::unexpected(fromVaultError(opened.error()));
            return std::move(*opened);
        });
    if (!plaintext.has_value()) return std::unexpected(plaintext.error());

    nlohmann::json result{{"path", *path},
                          {"bytes", plaintext->size()},
                          {"content_hex", hexBytes(*plaintext)},
                          {"version", std::string(kObjectVersion)},
                          {"etag", sealedObjectEtag(target)}};
    if (isTextual(*plaintext)) {
        result["content"] = std::string(plaintext->begin(), plaintext->end());
    }
    return result;
}

std::expected<nlohmann::json, ServiceError>
objectWrite(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto path = canonicalObjectPath(requireString(params, "path"));
    if (!path.has_value()) return std::unexpected(path.error());
    auto content = objectContent(params);
    if (!content.has_value()) return std::unexpected(content.error());

    const fs::path target = sealedObjectPath(context.projectPath, *path);
    auto etagCheck = checkExpectedEtag(params, sealedObjectEtag(target));
    if (!etagCheck.has_value()) return std::unexpected(etagCheck.error());

    auto sealed = context.vaultKey->withKey(
        [&](const vault::ProjectKey& key) -> std::expected<std::vector<std::uint8_t>, ServiceError> {
            auto sealedBytes = vault::sealObject(key, objectContext(context, *path), *content);
            if (!sealedBytes.has_value()) {
                return std::unexpected(fromVaultError(sealedBytes.error()));
            }
            return std::move(*sealedBytes);
        });
    if (!sealed.has_value()) return std::unexpected(sealed.error());

    const std::string sealedText(reinterpret_cast<const char*>(sealed->data()), sealed->size());
    auto written = writeFileAtomic0600(target, sealedText);
    if (!written.has_value()) return std::unexpected(written.error());
    return nlohmann::json{{"path", *path},
                          {"bytes", content->size()},
                          {"version", std::string(kObjectVersion)},
                          {"etag", sealedObjectEtag(target)}};
}

std::expected<nlohmann::json, ServiceError>
objectDelete(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto path = canonicalObjectPath(requireString(params, "path"));
    if (!path.has_value()) return std::unexpected(path.error());
    const fs::path target = sealedObjectPath(context.projectPath, *path);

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

    std::error_code error;
    fs::remove(target, error);
    if (error) {
        return std::unexpected(makeError(kRpcInternalError, "delete-failed",
                                         "cannot remove sealed object: " + error.message(),
                                         nlohmann::json{{"path", *path}}));
    }
    return nlohmann::json{{"deleted", *path}};
}

}  // namespace voyabon::service::detail

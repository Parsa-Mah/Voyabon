// voyabon-service - sealed project storage (Phase 6).
//
// Seal migrates the project documents into `sealed/objects` as
// XChaCha20-Poly1305 sealed files and removes the plaintext from the project
// tree. While the vault is unlocked the service keeps an owner-only working
// tree at `.voyabon/worktree` so the typed API can read, validate, and edit the
// project; every successful write reseals the changed files. Locking the vault
// removes the working tree, and unseal restores the plaintext documents.
#include "project_seal.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "voyabon/hash.hpp"
#include "voyabon/vault.hpp"
#include "vault_store.hpp"

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;

constexpr std::uint64_t kMaxManifestBytes = 4ull << 20;
constexpr std::int64_t kMaxPlaintextBytes = static_cast<std::int64_t>(
    kMaxSealedProjectFileBytes + (2ull << 20));

const std::array<const char*, 3> kSealableFiles = {"duel.json", "match_config.json",
                                                   "project.json"};
const std::array<const char*, 4> kSealableDirectories = {"assets", "cards", "decks",
                                                         "templates"};

ServiceError fromVaultError(const core::ErrorRecord& error) {
    nlohmann::json data = error.context.is_object() ? error.context : nlohmann::json::object();
    return makeError(kRpcApiError, error.code.empty() ? "vault-error" : error.code,
                     error.message.empty() ? "vault operation failed" : error.message,
                     std::move(data));
}

std::string hashBytes(std::span<const std::uint8_t> bytes) {
    if (bytes.empty()) return core::formatHashHex(core::fnv1a64(std::string()));
    const std::string text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return core::formatHashHex(core::fnv1a64(text));
}

std::string hashText(std::string_view text) {
    return core::formatHashHex(core::fnv1a64(std::string(text)));
}

bool isSealablePath(const std::string& path) {
    for (const char* name : kSealableFiles) {
        if (path == name) return true;
    }
    for (const char* name : kSealableDirectories) {
        const std::string_view directory(name);
        if (path.size() <= directory.size() + 1 ||
            path.compare(0, directory.size(), directory) != 0 ||
            path[directory.size()] != '/') {
            continue;
        }
        if (path.find("/.cache/") != std::string::npos ||
            (path.size() >= 8 && path.compare(path.size() - 8, 8, "/.cache") == 0)) {
            return false;
        }
        return true;
    }
    return false;
}

std::expected<std::string, ServiceError> readFileBounded(const fs::path& path,
                                                         std::uint64_t maxBytes) {
    std::error_code error;
    if (!fs::is_regular_file(path, error) || error) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "project-file-missing",
            "project file not found: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}}));
    }
    const std::uintmax_t size = fs::file_size(path, error);
    if (error) {
        return std::unexpected(makeError(
            kRpcInternalError, "read-failed",
            "cannot read project file size: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}, {"error", error.message()}}));
    }
    if (size > maxBytes) {
        return std::unexpected(makeError(
            kRpcCapExceeded, "project-file-too-large",
            "project file exceeds the sealing cap: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}, {"bytes", size},
                           {"maximum", maxBytes}}));
    }
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return std::unexpected(makeError(
            kRpcInternalError, "read-failed",
            "cannot open project file: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}}));
    }
    std::string bytes(static_cast<std::size_t>(size), '\0');
    in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!in || static_cast<std::uintmax_t>(in.gcount()) != size) {
        return std::unexpected(makeError(
            kRpcInternalError, "read-failed",
            "cannot read project file: " + path.generic_string(),
            nlohmann::json{{"file", path.generic_string()}}));
    }
    return bytes;
}

std::expected<std::vector<std::string>, ServiceError>
collectProjectFiles(const fs::path& root) {
    std::vector<std::string> files;
    std::uint64_t totalBytes = 0;
    std::error_code error;

    const auto add = [&](const fs::path& absolute) -> std::expected<void, ServiceError> {
        std::error_code statusError;
        const fs::file_status status = fs::symlink_status(absolute, statusError);
        if (statusError) {
            return std::unexpected(makeError(
                kRpcInternalError, "read-failed",
                "cannot stat project file: " + absolute.generic_string(),
                nlohmann::json{{"file", absolute.generic_string()},
                               {"error", statusError.message()}}));
        }
        if (fs::is_symlink(status)) {
            return std::unexpected(makeError(
                kRpcPathDenied, "project-seal-symlink",
                "sealed projects do not follow symlinks: " + absolute.generic_string(),
                nlohmann::json{{"file", absolute.generic_string()}}));
        }
        if (!fs::is_regular_file(status)) return {};
        const fs::path relative = fs::relative(absolute, root, statusError);
        if (statusError) {
            return std::unexpected(makeError(
                kRpcInternalError, "read-failed",
                "cannot resolve project-relative path: " + absolute.generic_string(),
                nlohmann::json{{"file", absolute.generic_string()}}));
        }
        auto canonical = canonicalObjectPath(relative.generic_string());
        if (!canonical.has_value()) {
            return std::unexpected(makeError(
                kRpcPathDenied, "invalid-project-path",
                "project file path is not representable in the sealed store: " +
                    relative.generic_string(),
                nlohmann::json{{"file", relative.generic_string()}}));
        }
        const std::uintmax_t size = fs::file_size(absolute, statusError);
        if (statusError) {
            return std::unexpected(makeError(
                kRpcInternalError, "read-failed",
                "cannot read project file size: " + absolute.generic_string(),
                nlohmann::json{{"file", absolute.generic_string()},
                               {"error", statusError.message()}}));
        }
        if (size > kMaxSealedProjectFileBytes) {
            return std::unexpected(makeError(
                kRpcCapExceeded, "project-file-too-large",
                "project file exceeds the sealing cap: " + relative.generic_string(),
                nlohmann::json{{"file", relative.generic_string()}, {"bytes", size},
                               {"maximum", kMaxSealedProjectFileBytes}}));
        }
        totalBytes += size;
        if (totalBytes > kMaxSealedProjectTotalBytes) {
            return std::unexpected(makeError(
                kRpcCapExceeded, "project-too-large",
                "project exceeds the sealed-project size cap",
                nlohmann::json{{"maximum", kMaxSealedProjectTotalBytes}}));
        }
        files.push_back(std::move(*canonical));
        if (files.size() > kMaxSealedProjectFiles) {
            return std::unexpected(makeError(
                kRpcCapExceeded, "too-many-project-files",
                "project exceeds the sealed-project file-count cap",
                nlohmann::json{{"maximum", kMaxSealedProjectFiles}}));
        }
        return {};
    };

    for (const char* name : kSealableFiles) {
        const fs::path path = root / name;
        std::error_code fileError;
        const fs::file_status status = fs::symlink_status(path, fileError);
        if (fileError) {
            if (fileError == std::errc::no_such_file_or_directory) continue;
            return std::unexpected(makeError(
                kRpcInternalError, "read-failed",
                "cannot inspect project file: " + path.generic_string(),
                nlohmann::json{{"file", path.generic_string()},
                               {"error", fileError.message()}}));
        }
        if (!fs::is_regular_file(status)) continue;
        auto added = add(path);
        if (!added.has_value()) return std::unexpected(added.error());
    }
    for (const char* name : kSealableDirectories) {
        const fs::path directory = root / name;
        std::error_code directoryError;
        const fs::file_status status = fs::symlink_status(directory, directoryError);
        if (directoryError) {
            if (directoryError == std::errc::no_such_file_or_directory) continue;
            return std::unexpected(makeError(
                kRpcInternalError, "read-failed",
                "cannot inspect project directory: " + directory.generic_string(),
                nlohmann::json{{"directory", directory.generic_string()},
                               {"error", directoryError.message()}}));
        }
        if (!fs::is_directory(status)) continue;
        for (fs::recursive_directory_iterator it(
                 directory, fs::directory_options::skip_permission_denied, error),
             end;
             !error && it != end; it.increment(error)) {
            if (it->is_directory(error) && !error &&
                it->path().filename() == fs::path(".cache")) {
                it.disable_recursion_pending();
                continue;
            }
            if (error) break;
            auto added = add(it->path());
            if (!added.has_value()) return std::unexpected(added.error());
        }
        if (error) {
            return std::unexpected(makeError(
                kRpcInternalError, "read-failed",
                "cannot scan project directory: " + directory.generic_string(),
                nlohmann::json{{"directory", directory.generic_string()},
                               {"error", error.message()}}));
        }
    }

    std::sort(files.begin(), files.end());
    files.erase(std::unique(files.begin(), files.end()), files.end());
    return files;
}

std::string manifestMarker(const std::string& manifestText) { return hashText(manifestText); }

std::expected<std::string, ServiceError> readManifestText(const fs::path& manifestPath) {
    return readFileBounded(manifestPath, kMaxManifestBytes);
}

std::expected<SealedProjectState, ServiceError>
parseManifest(const std::string& projectId, const std::string& text) {
    nlohmann::json json;
    try {
        json = nlohmann::json::parse(text);
    } catch (const nlohmann::json::exception& exception) {
        return std::unexpected(makeError(
            kRpcInternalError, "sealed-project-manifest-invalid",
            std::string("malformed sealed-project manifest: ") + exception.what()));
    }
    const auto invalid = [&](const std::string& message) {
        return std::unexpected(makeError(
            kRpcInternalError, "sealed-project-manifest-invalid", message));
    };
    if (!json.is_object()) return invalid("manifest must be a JSON object");
    if (!json.contains("format_version") || !json.at("format_version").is_number_unsigned() ||
        json.at("format_version").get<std::uint32_t>() != kSealedProjectFormatVersion) {
        return invalid("unsupported sealed-project manifest format version");
    }
    if (!json.contains("sealed") || !json.at("sealed").is_boolean() ||
        !json.at("sealed").get<bool>()) {
        return invalid("manifest must mark the project sealed");
    }
    if (!json.contains("project_id") || !json.at("project_id").is_string() ||
        json.at("project_id").get<std::string>() != projectId) {
        return invalid("manifest belongs to a different project id");
    }

    SealedProjectState state;
    state.sealed = true;
    state.projectId = projectId;
    if (!json.contains("objects") || !json.at("objects").is_array()) {
        return invalid("manifest objects must be an array");
    }
    std::string previous;
    for (const auto& item : json.at("objects")) {
        if (!item.is_object()) return invalid("manifest object entry must be an object");
        if (!item.contains("path") || !item.at("path").is_string()) {
            return invalid("manifest object entry is missing a path");
        }
        auto path = canonicalObjectPath(item.at("path").get<std::string>());
        if (!path.has_value()) return invalid("manifest object path is invalid");
        if (!isSealablePath(*path)) {
            return invalid("manifest object path is outside the sealable project set");
        }
        if (!previous.empty() && *path <= previous) {
            return invalid("manifest object paths must be unique and sorted");
        }
        previous = *path;
        if (!item.contains("bytes") || !item.at("bytes").is_number_unsigned()) {
            return invalid("manifest object entry is missing byte counts");
        }
        const std::uint64_t bytes = item.at("bytes").get<std::uint64_t>();
        if (bytes > kMaxSealedProjectFileBytes) {
            return invalid("manifest object entry exceeds the file-size cap");
        }
        if (!item.contains("plaintext_etag") || !item.at("plaintext_etag").is_string() ||
            !item.contains("sealed_etag") || !item.at("sealed_etag").is_string()) {
            return invalid("manifest object entry is missing content hashes");
        }
        const std::string plaintextEtag = item.at("plaintext_etag").get<std::string>();
        const std::string sealedEtag = item.at("sealed_etag").get<std::string>();
        if (plaintextEtag.empty() || sealedEtag.empty()) {
            return invalid("manifest object content hashes must not be empty");
        }
        state.totalBytes += bytes;
        if (state.totalBytes > kMaxSealedProjectTotalBytes) {
            return invalid("manifest exceeds the sealed-project size cap");
        }
        state.objects.push_back(SealedProjectEntry{std::move(*path), bytes, plaintextEtag,
                                                   sealedEtag});
    }
    if (state.objects.size() > kMaxSealedProjectFiles) {
        return invalid("manifest exceeds the sealed-project file-count cap");
    }
    if (json.contains("count") &&
        (!json.at("count").is_number_unsigned() ||
         json.at("count").get<std::size_t>() != state.objects.size())) {
        return invalid("manifest object count does not match its entries");
    }
    if (json.contains("total_bytes") &&
        (!json.at("total_bytes").is_number_unsigned() ||
         json.at("total_bytes").get<std::uint64_t>() != state.totalBytes)) {
        return invalid("manifest total_bytes does not match its entries");
    }
    return state;
}

std::expected<void, ServiceError> writeManifest(const fs::path& projectRoot,
                                                const SealedProjectState& state) {
    return writeFileAtomic0600(sealedProjectManifestPath(projectRoot),
                               state.toJSON().dump(2) + "\n");
}

std::expected<SealedProjectEntry, ServiceError>
sealEntry(const fs::path& projectRoot, const vault::ProjectKey& key,
          const std::string& projectId, const std::string& path,
          std::span<const std::uint8_t> plaintext) {
    const vault::ObjectContext objectContext{projectId, path,
                                             std::string(kSealedProjectObjectVersion)};
    auto sealed = vault::sealObject(key, objectContext, plaintext);
    if (!sealed.has_value()) return std::unexpected(fromVaultError(sealed.error()));

    const fs::path target = sealedProjectObjectPath(projectRoot, path);
    const std::string sealedText(reinterpret_cast<const char*>(sealed->data()), sealed->size());
    auto written = writeFileAtomic0600(target, sealedText);
    if (!written.has_value()) return std::unexpected(written.error());
    return SealedProjectEntry{path, plaintext.size(), hashBytes(plaintext),
                              hashBytes(*sealed)};
}

std::expected<std::vector<std::uint8_t>, ServiceError>
openEntry(const fs::path& projectRoot, const vault::ProjectKey& key,
          const std::string& projectId, const SealedProjectEntry& entry) {
    const fs::path target = sealedProjectObjectPath(projectRoot, entry.path);
    auto raw = readFileBounded(target, kMaxPlaintextBytes);
    if (!raw.has_value()) return std::unexpected(raw.error());
    if (hashText(*raw) != entry.sealedEtag) {
        return std::unexpected(makeError(
            kRpcApiError, "sealed-project-hash-mismatch",
            "sealed project object does not match its manifest hash: " + entry.path,
            nlohmann::json{{"path", entry.path}}));
    }
    const vault::ObjectContext objectContext{projectId, entry.path,
                                             std::string(kSealedProjectObjectVersion)};
    auto sealed = vault::readSealedObject(target, key, objectContext, kMaxPlaintextBytes);
    if (!sealed.has_value()) return std::unexpected(fromVaultError(sealed.error()));
    if (sealed->size() != entry.bytes) {
        return std::unexpected(makeError(
            kRpcApiError, "sealed-project-size-mismatch",
            "sealed project object plaintext size does not match the manifest: " + entry.path,
            nlohmann::json{{"path", entry.path}, {"bytes", sealed->size()},
                           {"expected", entry.bytes}}));
    }
    if (hashBytes(*sealed) != entry.plaintextEtag) {
        return std::unexpected(makeError(
            kRpcApiError, "sealed-project-hash-mismatch",
            "sealed project object plaintext does not match the manifest: " + entry.path,
            nlohmann::json{{"path", entry.path}}));
    }
    return std::move(*sealed);
}

std::expected<void, ServiceError>
writeWorktreeFile(const fs::path& worktree, const std::string& path,
                  std::span<const std::uint8_t> bytes) {
    std::string text;
    if (!bytes.empty()) {
        text.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }
    return writeFileAtomic0600(worktree / fs::path(path), text);
}

std::expected<void, ServiceError> removeEmptyParents(const fs::path& stop,
                                                     const fs::path& path) {
    std::error_code error;
    fs::path current = path;
    while (current != stop && current.has_parent_path()) {
        if (!fs::is_directory(current, error) || error) break;
        if (!fs::is_empty(current, error) || error) break;
        fs::remove(current, error);
        if (error) break;
        current = current.parent_path();
    }
    return {};
}

std::expected<void, ServiceError> materializeLocked(const fs::path& projectRoot,
                                                    const vault::ProjectKey& key,
                                                    const SealedProjectState& state) {
    const fs::path worktree = sealedProjectWorktreePath(projectRoot);
    const fs::path manifestPath = sealedProjectManifestPath(projectRoot);
    auto manifestText = readManifestText(manifestPath);
    if (!manifestText.has_value()) return std::unexpected(manifestText.error());
    const std::string marker = manifestMarker(*manifestText);

    std::error_code error;
    if (fs::is_directory(worktree, error) && !error) {
        auto existing = readFileBounded(worktree / ".sealed-manifest", 256);
        if (existing.has_value() && *existing == marker) return {};
    }
    auto removed = removeSealedProjectWorktree(projectRoot);
    if (!removed.has_value()) return removed;

    auto ensured = ensurePrivateDirectory(worktree.parent_path());
    if (!ensured.has_value()) return ensured;
    fs::create_directories(worktree, error);
    if (error) {
        return std::unexpected(makeError(
            kRpcInternalError, "worktree-create-failed",
            "cannot create the sealed-project working tree",
            nlohmann::json{{"path", worktree.generic_string()}, {"error", error.message()}}));
    }
    fs::permissions(worktree, fs::perms::owner_all, fs::perm_options::replace, error);
    if (error) {
        return std::unexpected(makeError(
            kRpcInternalError, "worktree-permissions-failed",
            "cannot restrict the sealed-project working tree permissions",
            nlohmann::json{{"path", worktree.generic_string()}, {"error", error.message()}}));
    }

    for (const auto& entry : state.objects) {
        auto bytes = openEntry(projectRoot, key, state.projectId, entry);
        if (!bytes.has_value()) {
            (void)removeSealedProjectWorktree(projectRoot);
            return std::unexpected(bytes.error());
        }
        auto written = writeWorktreeFile(worktree, entry.path, *bytes);
        if (!written.has_value()) {
            (void)removeSealedProjectWorktree(projectRoot);
            return std::unexpected(written.error());
        }
    }
    auto markerWritten = writeFileAtomic0600(worktree / ".sealed-manifest", marker);
    if (!markerWritten.has_value()) {
        (void)removeSealedProjectWorktree(projectRoot);
        return std::unexpected(markerWritten.error());
    }
    return {};
}

std::expected<SealedProjectState, ServiceError>
sealInitialLocked(const fs::path& projectRoot, const vault::ProjectKey& key) {
    auto files = collectProjectFiles(projectRoot);
    if (!files.has_value()) return std::unexpected(files.error());
    if (files->empty()) {
        return std::unexpected(makeError(
            kRpcApiError, "project-has-no-sealable-files",
            "the project has no sealable documents (project.json, cards, decks, templates, "
            "assets, or match/duel configs)"));
    }

    auto removed = removeSealedProjectWorktree(projectRoot);
    if (!removed.has_value()) return std::unexpected(removed.error());
    const fs::path worktree = sealedProjectWorktreePath(projectRoot);
    const auto abortSeal = [&](const ServiceError& error)
        -> std::expected<SealedProjectState, ServiceError> {
        (void)removeSealedProjectWorktree(projectRoot);
        std::error_code cleanup;
        fs::remove_all(sealedProjectDirectory(projectRoot), cleanup);
        return std::unexpected(error);
    };
    auto ensured = ensurePrivateDirectory(worktree.parent_path());
    if (!ensured.has_value()) return abortSeal(ensured.error());
    std::error_code directoryError;
    fs::create_directories(worktree, directoryError);
    if (directoryError) {
        return abortSeal(makeError(
            kRpcInternalError, "worktree-create-failed",
            "cannot create the sealed-project working tree",
            nlohmann::json{{"path", worktree.generic_string()},
                           {"error", directoryError.message()}}));
    }
    fs::permissions(worktree, fs::perms::owner_all, fs::perm_options::replace, directoryError);
    if (directoryError) {
        return abortSeal(makeError(
            kRpcInternalError, "worktree-permissions-failed",
            "cannot restrict the sealed-project working tree permissions",
            nlohmann::json{{"path", worktree.generic_string()},
                           {"error", directoryError.message()}}));
    }

    SealedProjectState state;
    state.sealed = true;
    state.projectId = projectVaultId(projectRoot);
    for (const std::string& path : *files) {
        auto plaintext = readFileBounded(projectRoot / fs::path(path),
                                         kMaxSealedProjectFileBytes);
        if (!plaintext.has_value()) return abortSeal(plaintext.error());
        auto written = writeWorktreeFile(
            worktree, path, std::span<const std::uint8_t>(
                                reinterpret_cast<const std::uint8_t*>(plaintext->data()),
                                plaintext->size()));
        if (!written.has_value()) return abortSeal(written.error());
        auto entry = sealEntry(projectRoot, key, state.projectId, path,
                               std::span<const std::uint8_t>(
                                   reinterpret_cast<const std::uint8_t*>(plaintext->data()),
                                   plaintext->size()));
        if (!entry.has_value()) return abortSeal(entry.error());
        state.totalBytes += entry->bytes;
        state.objects.push_back(std::move(*entry));
    }

    auto written = writeManifest(projectRoot, state);
    if (!written.has_value()) return abortSeal(written.error());

    // The manifest is the commit point. Remove the plaintext copies only after
    // the sealed store and manifest are on disk; a failure leaves duplicates
    // that a later seal refresh removes.
    std::vector<std::string> leftovers;
    for (const std::string& path : *files) {
        std::error_code error;
        if (!fs::remove(projectRoot / fs::path(path), error) && error) {
            leftovers.push_back(path);
        }
        (void)removeEmptyParents(projectRoot, (projectRoot / fs::path(path)).parent_path());
    }
    if (!leftovers.empty()) {
        return std::unexpected(makeError(
            kRpcInternalError, "sealed-project-cleanup-failed",
            "the project is sealed but some plaintext files could not be removed",
            nlohmann::json{{"files", leftovers}, {"sealed", true}}));
    }

    auto markerText = readManifestText(sealedProjectManifestPath(projectRoot));
    if (markerText.has_value()) {
        (void)writeFileAtomic0600(worktree / ".sealed-manifest", manifestMarker(*markerText));
    }
    return state;
}

std::expected<SealedProjectState, ServiceError>
refreshLocked(const fs::path& projectRoot, const vault::ProjectKey& key) {
    auto state = readSealedProjectState(projectRoot);
    if (!state.has_value()) return std::unexpected(state.error());
    if (!state->sealed) {
        return std::unexpected(makeError(kRpcApiError, "project-not-sealed",
                                         "the project is not sealed",
                                         nlohmann::json{{"hint", "project.seal"}}));
    }
    auto materialized = materializeLocked(projectRoot, key, *state);
    if (!materialized.has_value()) return std::unexpected(materialized.error());

    const fs::path worktree = sealedProjectWorktreePath(projectRoot);
    auto files = collectProjectFiles(worktree);
    if (!files.has_value()) return std::unexpected(files.error());

    std::map<std::string, SealedProjectEntry> previous;
    for (const auto& entry : state->objects) previous.emplace(entry.path, entry);

    SealedProjectState next;
    next.sealed = true;
    next.projectId = state->projectId;
    for (const std::string& path : *files) {
        auto plaintext = readFileBounded(worktree / fs::path(path),
                                         kMaxSealedProjectFileBytes);
        if (!plaintext.has_value()) return std::unexpected(plaintext.error());
        const auto span = std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(plaintext->data()), plaintext->size());
        const std::string plaintextEtag = hashBytes(span);
        const auto found = previous.find(path);
        if (found != previous.end() && found->second.plaintextEtag == plaintextEtag) {
            next.totalBytes += found->second.bytes;
            next.objects.push_back(found->second);
            continue;
        }
        auto entry = sealEntry(projectRoot, key, state->projectId, path, span);
        if (!entry.has_value()) return std::unexpected(entry.error());
        next.totalBytes += entry->bytes;
        next.objects.push_back(std::move(*entry));
    }

    auto written = writeManifest(projectRoot, next);
    if (!written.has_value()) return std::unexpected(written.error());

    // Remove sealed blobs for files deleted from the working tree.
    std::error_code error;
    for (const auto& entry : state->objects) {
        if (std::any_of(next.objects.begin(), next.objects.end(),
                        [&](const SealedProjectEntry& kept) {
                            return kept.path == entry.path;
                        })) {
            continue;
        }
        const fs::path blob = sealedProjectObjectPath(projectRoot, entry.path);
        fs::remove(blob, error);
        error.clear();
        (void)removeEmptyParents(sealedProjectObjectsDirectory(projectRoot),
                                 blob.parent_path());
    }

    auto manifestText = readManifestText(sealedProjectManifestPath(projectRoot));
    if (manifestText.has_value()) {
        (void)writeFileAtomic0600(sealedProjectWorktreePath(projectRoot) / ".sealed-manifest",
                                  manifestMarker(*manifestText));
    }
    return next;
}

// A failed first seal can leave duplicate plaintext at the project root after
// the manifest is committed. Remove duplicates that match the sealed store and
// report files that differ so they are never deleted silently.
std::expected<void, ServiceError>
removeDuplicatePlaintext(const fs::path& projectRoot, const SealedProjectState& state) {
    auto files = collectProjectFiles(projectRoot);
    if (!files.has_value()) return std::unexpected(files.error());
    if (files->empty()) return {};

    std::vector<std::string> conflicts;
    for (const std::string& path : *files) {
        auto plaintext = readFileBounded(projectRoot / fs::path(path),
                                         kMaxSealedProjectFileBytes);
        if (!plaintext.has_value()) return std::unexpected(plaintext.error());
        const auto span = std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(plaintext->data()), plaintext->size());
        const std::string etag = hashBytes(span);
        const auto found = std::find_if(state.objects.begin(), state.objects.end(),
                                        [&](const SealedProjectEntry& entry) {
                                            return entry.path == path;
                                        });
        if (found == state.objects.end() || found->plaintextEtag != etag) {
            conflicts.push_back(path);
            continue;
        }
        std::error_code error;
        fs::remove(projectRoot / fs::path(path), error);
        if (error) {
            conflicts.push_back(path);
            continue;
        }
        (void)removeEmptyParents(projectRoot, (projectRoot / fs::path(path)).parent_path());
    }
    if (!conflicts.empty()) {
        return std::unexpected(makeError(
            kRpcApiError, "sealed-project-plaintext-conflict",
            "plaintext project files differ from or are missing in the sealed store; "
            "inspect and remove them before sealing again",
            nlohmann::json{{"files", conflicts}}));
    }
    return {};
}

}  // namespace

std::expected<std::vector<std::uint8_t>, ServiceError>
openSealedProjectEntry(const std::filesystem::path& projectRoot,
                       const vault::ProjectKey& key, const std::string& projectId,
                       const SealedProjectEntry& entry) {
    return openEntry(projectRoot, key, projectId, entry);
}

bool isSealableProjectPath(const std::string& path) { return isSealablePath(path); }

std::expected<std::vector<std::string>, ServiceError>
listSealableProjectFiles(const std::filesystem::path& projectRoot) {
    return collectProjectFiles(projectRoot);
}

std::expected<void, ServiceError>
refreshSealedProjectHashes(const std::filesystem::path& projectRoot) {
    auto state = readSealedProjectState(projectRoot);
    if (!state.has_value()) return std::unexpected(state.error());
    if (!state->sealed) return {};
    for (auto& entry : state->objects) {
        const fs::path target = sealedProjectObjectPath(projectRoot, entry.path);
        auto bytes = readFileBounded(target, static_cast<std::uint64_t>(kMaxPlaintextBytes));
        if (!bytes.has_value()) return std::unexpected(bytes.error());
        entry.sealedEtag = hashText(*bytes);
    }
    return writeManifest(projectRoot, *state);
}

bool SealedProjectEntry::operator==(const SealedProjectEntry& other) const {
    return path == other.path && bytes == other.bytes &&
           plaintextEtag == other.plaintextEtag && sealedEtag == other.sealedEtag;
}

nlohmann::json SealedProjectEntry::toJSON() const {
    return nlohmann::json{{"bytes", bytes},
                          {"path", path},
                          {"plaintext_etag", plaintextEtag},
                          {"sealed_etag", sealedEtag}};
}

nlohmann::json SealedProjectState::toJSON() const {
    nlohmann::json entries = nlohmann::json::array();
    for (const auto& entry : objects) entries.push_back(entry.toJSON());
    return nlohmann::json{{"count", objects.size()},
                          {"format_version", kSealedProjectFormatVersion},
                          {"objects", std::move(entries)},
                          {"project_id", projectId},
                          {"sealed", sealed},
                          {"total_bytes", totalBytes}};
}

std::filesystem::path sealedProjectDirectory(const std::filesystem::path& projectRoot) {
    return projectRoot / "sealed";
}

std::filesystem::path sealedProjectManifestPath(const std::filesystem::path& projectRoot) {
    return sealedProjectDirectory(projectRoot) / "manifest.json";
}

std::filesystem::path
sealedProjectObjectsDirectory(const std::filesystem::path& projectRoot) {
    return sealedProjectDirectory(projectRoot) / "objects";
}

std::filesystem::path sealedProjectWorktreePath(const std::filesystem::path& projectRoot) {
    return projectRoot / ".voyabon" / "worktree";
}

std::filesystem::path sealedProjectObjectPath(const std::filesystem::path& projectRoot,
                                              const std::string& canonicalPath) {
    return sealedProjectObjectsDirectory(projectRoot) / (canonicalPath + ".sealed");
}

std::expected<SealedProjectState, ServiceError>
readSealedProjectState(const std::filesystem::path& projectRoot) {
    const fs::path manifest = sealedProjectManifestPath(projectRoot);
    std::error_code error;
    if (!fs::exists(manifest, error)) {
        if (error) {
            return std::unexpected(makeError(
                kRpcInternalError, "sealed-project-read-failed",
                "cannot inspect the sealed-project manifest",
                nlohmann::json{{"manifest", manifest.generic_string()},
                               {"error", error.message()}}));
        }
        return SealedProjectState{};
    }
    if (!fs::is_regular_file(manifest, error) || error) {
        return std::unexpected(makeError(
            kRpcInternalError, "sealed-project-manifest-invalid",
            "the sealed-project manifest is not a regular file",
            nlohmann::json{{"manifest", manifest.generic_string()}}));
    }
    const fs::file_status linkStatus = fs::symlink_status(manifest, error);
    if (error || fs::is_symlink(linkStatus)) {
        return std::unexpected(makeError(
            kRpcInternalError, "sealed-project-manifest-invalid",
            "the sealed-project manifest must not be a symlink",
            nlohmann::json{{"manifest", manifest.generic_string()}}));
    }
    auto text = readManifestText(manifest);
    if (!text.has_value()) return std::unexpected(text.error());
    return parseManifest(projectVaultId(projectRoot), *text);
}

std::expected<SealedProjectState, ServiceError>
parseSealedProjectManifest(std::string_view projectId, std::string_view text) {
    return parseManifest(std::string(projectId), std::string(text));
}

std::shared_mutex& sealedProjectMutex() {
    static std::shared_mutex mutex;
    return mutex;
}

bool requiresProjectData(const std::string& method) {
    if (method.rfind("service.", 0) == 0) return false;
    if (method.rfind("vault.", 0) == 0) return false;
    if (method.rfind("object.", 0) == 0) return false;
    if (method.rfind("handoff.", 0) == 0) return false;
    if (method == "project.list" || method == "project.read" ||
        method == "project.view" || method == "project.diff" ||
        method == "project.history" || method == "project.mergePreview" ||
        method == "project.sealStatus" || method == "project.seal" ||
        method == "project.unseal") {
        return false;
    }
    if (method == "asset.unlock" || method == "asset.lockStatus") return false;
    if (method == "approval.list" || method == "approval.get" ||
        method == "approval.reject") {
        return false;
    }
    if (method == "code.search") return false;
    return true;
}

std::expected<void, ServiceError>
ensureSealedProjectWorktree(const std::filesystem::path& projectRoot,
                            const vault::ProjectKey& key) {
    auto state = readSealedProjectState(projectRoot);
    if (!state.has_value()) return std::unexpected(state.error());
    if (!state->sealed) return {};
    return materializeLocked(projectRoot, key, *state);
}

std::expected<void, ServiceError>
removeSealedProjectWorktree(const std::filesystem::path& projectRoot) {
    const fs::path worktree = sealedProjectWorktreePath(projectRoot);
    std::error_code error;
    if (!fs::exists(worktree, error)) {
        if (error) {
            return std::unexpected(makeError(
                kRpcInternalError, "worktree-remove-failed",
                "cannot inspect the sealed-project working tree",
                nlohmann::json{{"path", worktree.generic_string()},
                               {"error", error.message()}}));
        }
        return {};
    }
    fs::remove_all(worktree, error);
    if (error) {
        return std::unexpected(makeError(
            kRpcInternalError, "worktree-remove-failed",
            "cannot remove the sealed-project working tree",
            nlohmann::json{{"path", worktree.generic_string()},
                           {"error", error.message()}}));
    }
    return {};
}

std::expected<void, ServiceError>
resealSealedProjectChanges(const std::filesystem::path& projectRoot,
                           const vault::ProjectKey& key) {
    auto state = readSealedProjectState(projectRoot);
    if (!state.has_value()) return std::unexpected(state.error());
    if (!state->sealed) return {};
    auto refreshed = refreshLocked(projectRoot, key);
    if (!refreshed.has_value()) return std::unexpected(refreshed.error());
    return {};
}

// --- Service methods -------------------------------------------------------

std::expected<nlohmann::json, ServiceError>
projectSealStatus(api::Client&, const nlohmann::json&, const DispatchContext& context) {
    std::shared_lock<std::shared_mutex> guard(sealedProjectMutex());
    auto state = readSealedProjectState(context.projectPath);
    if (!state.has_value()) return std::unexpected(state.error());
    nlohmann::json status = state->toJSON();
    status["manifest"] = sealedProjectManifestPath(context.projectPath).generic_string();
    std::error_code error;
    status["worktree_present"] =
        fs::is_directory(sealedProjectWorktreePath(context.projectPath), error) && !error;
    return status;
}

std::expected<nlohmann::json, ServiceError>
projectSeal(api::Client&, const nlohmann::json&, const DispatchContext& context) {
    if (context.vaultKey == nullptr) {
        return std::unexpected(makeError(kRpcInternalError, "vault-unavailable",
                                         "the service has no vault key holder"));
    }
    std::unique_lock<std::shared_mutex> guard(sealedProjectMutex());
    auto before = readSealedProjectState(context.projectPath);
    if (!before.has_value()) return std::unexpected(before.error());
    auto sealed = context.vaultKey->withKey(
        [&](const vault::ProjectKey& key) -> std::expected<SealedProjectState, ServiceError> {
            if (!before->sealed) return sealInitialLocked(context.projectPath, key);
            return refreshLocked(context.projectPath, key);
        });
    if (!sealed.has_value()) return std::unexpected(sealed.error());
    auto cleanup = removeDuplicatePlaintext(context.projectPath, *sealed);
    if (!cleanup.has_value()) return std::unexpected(cleanup.error());

    nlohmann::json status = sealed->toJSON();
    status["manifest"] = sealedProjectManifestPath(context.projectPath).generic_string();
    status["refreshed"] = before->sealed;
    status["worktree_present"] = true;
    return status;
}

std::expected<nlohmann::json, ServiceError>
projectUnseal(api::Client&, const nlohmann::json&, const DispatchContext& context) {
    if (context.vaultKey == nullptr) {
        return std::unexpected(makeError(kRpcInternalError, "vault-unavailable",
                                         "the service has no vault key holder"));
    }
    std::unique_lock<std::shared_mutex> guard(sealedProjectMutex());
    auto state = readSealedProjectState(context.projectPath);
    if (!state.has_value()) return std::unexpected(state.error());
    if (!state->sealed) {
        return std::unexpected(makeError(kRpcApiError, "project-not-sealed",
                                         "the project is not sealed",
                                         nlohmann::json{{"hint", "project.seal"}}));
    }

    // Persist any working-tree edits before restoring the plaintext tree.
    auto refreshed = context.vaultKey->withKey(
        [&](const vault::ProjectKey& key) -> std::expected<void, ServiceError> {
            return resealSealedProjectChanges(context.projectPath, key);
        });
    if (!refreshed.has_value()) return std::unexpected(refreshed.error());
    state = readSealedProjectState(context.projectPath);
    if (!state.has_value()) return std::unexpected(state.error());

    // Refuse to overwrite plaintext files that appeared while sealed.
    std::vector<std::string> existing;
    for (const auto& entry : state->objects) {
        std::error_code error;
        if (fs::exists(context.projectPath / fs::path(entry.path), error)) {
            existing.push_back(entry.path);
        }
    }
    if (!existing.empty()) {
        return std::unexpected(makeError(
            kRpcApiError, "sealed-project-target-exists",
            "plaintext files already exist for sealed objects; move them before unsealing",
            nlohmann::json{{"files", existing}}));
    }

    // Verify every object before writing anything so a tampered store cannot
    // produce a partially restored project.
    auto verified = context.vaultKey->withKey(
        [&](const vault::ProjectKey& key) -> std::expected<void, ServiceError> {
            for (const auto& entry : state->objects) {
                auto bytes = openEntry(context.projectPath, key, state->projectId, entry);
                if (!bytes.has_value()) return std::unexpected(bytes.error());
            }
            return {};
        });
    if (!verified.has_value()) return std::unexpected(verified.error());

    std::vector<std::filesystem::path> writtenPaths;
    auto restored = context.vaultKey->withKey(
        [&](const vault::ProjectKey& key) -> std::expected<void, ServiceError> {
            for (const auto& entry : state->objects) {
                auto bytes = openEntry(context.projectPath, key, state->projectId, entry);
                if (!bytes.has_value()) return std::unexpected(bytes.error());
                const std::string text(reinterpret_cast<const char*>(bytes->data()),
                                       bytes->size());
                const fs::path destination = context.projectPath / fs::path(entry.path);
                auto written = writeFileAtomic0600(destination, text);
                if (!written.has_value()) return std::unexpected(written.error());
                writtenPaths.push_back(destination);
            }
            return {};
        });
    if (!restored.has_value()) {
        // The seal is still the source of truth; remove a partial restore so a
        // retry is not blocked by our own half-written plaintext files.
        std::error_code cleanup;
        for (const auto& path : writtenPaths) {
            fs::remove(path, cleanup);
            cleanup.clear();
            (void)removeEmptyParents(context.projectPath, path.parent_path());
        }
        return std::unexpected(restored.error());
    }

    const std::size_t count = state->objects.size();
    const std::uint64_t bytes = state->totalBytes;
    std::error_code error;
    fs::remove_all(sealedProjectDirectory(context.projectPath), error);
    if (error) {
        return std::unexpected(makeError(
            kRpcInternalError, "sealed-project-remove-failed",
            "project plaintext was restored but sealed ciphertext could not be removed",
            nlohmann::json{{"path", sealedProjectDirectory(context.projectPath).generic_string()},
                           {"error", error.message()}}));
    }
    auto removed = removeSealedProjectWorktree(context.projectPath);
    if (!removed.has_value()) return std::unexpected(removed.error());

    nlohmann::json status = SealedProjectState{}.toJSON();
    status["unsealed"] = true;
    status["restored_objects"] = count;
    status["restored_bytes"] = bytes;
    return status;
}

}  // namespace voyabon::service::detail

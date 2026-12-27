// voyabon-api - deterministic player build/deploy packaging (Phase 10 P10.1).
//
// Packages a validated duel project into `build/<project>/`:
//   build/<project>/bin/<player executable>
//   build/<project>/project/<project documents + assets>
//   build/<project>/build-manifest.json   (no wall-clock timestamps)
//
// The package is deterministic for the same inputs and target platform/arch;
// packaging writes only under the build directory and never edits project
// documents.
#include <algorithm>
#include <cctype>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "internal.hpp"
#include "voyabon/api.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/replay.hpp"
#include "voyabon/version.hpp"

namespace voyabon::api {
namespace {

namespace fs = std::filesystem;

constexpr std::uint64_t kMaxPackageFileBytes = 64ull << 20;
constexpr std::uint64_t kMaxPlayerBinaryBytes = 512ull << 20;
constexpr std::uint64_t kMaxManifestBytes = 4ull << 20;

ApiError packageError(std::string code, std::string message, nlohmann::json context) {
    return ApiError::make(std::move(code), std::move(message), std::move(context));
}

std::string genericUtf8(const fs::path& path) {
    std::string text = platform::pathToUtf8(path);
    std::replace(text.begin(), text.end(), '\\', '/');
    return text;
}

std::string packageSlug(const fs::path& projectPath, const std::string& projectName) {
    std::string raw = platform::pathToUtf8(projectPath.lexically_normal().filename());
    if (raw.empty() || raw == "." || raw == "..") raw = projectName;
    std::string slug;
    slug.reserve(std::min<std::size_t>(raw.size(), 64));
    for (unsigned char c : raw) {
        if (slug.size() >= 64) break;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.') {
            slug.push_back(static_cast<char>(c));
        } else if (c >= 'A' && c <= 'Z') {
            slug.push_back(static_cast<char>(c - 'A' + 'a'));
        } else {
            slug.push_back('-');
        }
    }
    while (!slug.empty() && (slug.back() == '.' || slug.back() == '-')) slug.pop_back();
    while (!slug.empty() && slug.front() == '-') slug.erase(slug.begin());
    if (slug.empty() || slug == "." || slug == "..") slug = "project";
    return slug;
}

ApiError platformFailure(const platform::PlatformError& error, const fs::path& path,
                         const char* code, const char* prefix) {
    return packageError(code, std::string(prefix) + ": " + error.message,
                        nlohmann::json{{"file", path.string()}, {"error", error.message}});
}

void addDirectoryFiles(const fs::path& projectRoot, const fs::path& relativeDirectory,
                       std::vector<fs::path>& files, bool skipAssetCache) {
    std::error_code error;
    const fs::path directory = projectRoot / relativeDirectory;
    const fs::file_status status = fs::symlink_status(directory, error);
    if (error == std::errc::no_such_file_or_directory || status.type() == fs::file_type::not_found)
        return;
    if (error || !fs::is_directory(status) || fs::is_symlink(status)) return;
    for (fs::recursive_directory_iterator it(directory, fs::directory_options::skip_permission_denied,
                                             error),
         end;
         !error && it != end; it.increment(error)) {
        std::error_code entryError;
        const fs::file_status entryStatus = fs::symlink_status(it->path(), entryError);
        if (entryError) continue;
        if (fs::is_directory(entryStatus)) {
            if (skipAssetCache && it->path().filename() == ".cache") {
                it.disable_recursion_pending();
            }
            continue;
        }
        if (!fs::is_regular_file(entryStatus)) continue;
        const fs::path relative = it->path().lexically_relative(projectRoot);
        files.push_back(relative);
    }
}

Result<std::vector<fs::path>> collectProjectFiles(const fs::path& projectRoot) {
    std::vector<fs::path> files;
    for (const char* required : {"project.json", "match_config.json", "duel.json"}) {
        const fs::path relative(required);
        std::error_code error;
        const fs::file_status status = fs::symlink_status(projectRoot / relative, error);
        if (error || status.type() == fs::file_type::not_found) {
            return std::unexpected(packageError(
                "missing-project-file", std::string(required) + " is missing from the project",
                nlohmann::json{{"file", relative.generic_string()}}));
        }
        if (!fs::is_regular_file(status)) {
            return std::unexpected(packageError(
                "invalid-project-file", std::string(required) + " is not a regular file",
                nlohmann::json{{"file", relative.generic_string()}}));
        }
        files.push_back(relative);
    }
    for (const char* optionalFile : {"campaign.json"}) {
        const fs::path relative(optionalFile);
        std::error_code error;
        const fs::file_status status = fs::symlink_status(projectRoot / relative, error);
        if (!error && fs::is_regular_file(status)) files.push_back(relative);
    }
    addDirectoryFiles(projectRoot, "cards", files, false);
    addDirectoryFiles(projectRoot, "decks", files, false);
    addDirectoryFiles(projectRoot, "assets", files, true);
    addDirectoryFiles(projectRoot, "templates", files, false);

    std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) {
        return genericUtf8(a) < genericUtf8(b);
    });
    files.erase(std::unique(files.begin(), files.end()), files.end());
    return files;
}

Result<void> validatePackageReferences(const Client& client, const core::Project& project) {
    std::set<std::string> assetIds;
    auto assets = client.listAssets();
    if (!assets.has_value()) return std::unexpected(assets.error());
    for (const auto& view : *assets) assetIds.insert(view.asset.id);

    std::set<std::string> templateIds;
    auto templates = client.listTemplates();
    if (!templates.has_value()) return std::unexpected(templates.error());
    for (const auto& view : *templates) {
        templateIds.insert(view.cardTemplate.id);
        for (const auto& layer : view.cardTemplate.layers) {
            if (!layer.assetId.empty() && assetIds.count(layer.assetId) == 0) {
                return std::unexpected(packageError(
                    "missing-asset",
                    "template '" + view.cardTemplate.id + "' layer '" + layer.id +
                        "' references missing asset '" + layer.assetId + "'",
                    nlohmann::json{{"template", view.cardTemplate.id},
                                   {"layer", layer.id},
                                   {"asset", layer.assetId}}));
            }
            if (!layer.fontAssetId.empty() && assetIds.count(layer.fontAssetId) == 0) {
                return std::unexpected(packageError(
                    "missing-asset",
                    "template '" + view.cardTemplate.id + "' layer '" + layer.id +
                        "' references missing font asset '" + layer.fontAssetId + "'",
                    nlohmann::json{{"template", view.cardTemplate.id},
                                   {"layer", layer.id},
                                   {"font", layer.fontAssetId}}));
            }
        }
    }

    for (const auto& card : project.cards) {
        if (!card.visual.artAssetId.empty() && assetIds.count(card.visual.artAssetId) == 0) {
            return std::unexpected(packageError(
                "missing-asset",
                "card '" + card.id + "' references missing asset '" + card.visual.artAssetId +
                    "'",
                nlohmann::json{{"card", card.id}, {"asset", card.visual.artAssetId}}));
        }
        if (!card.visual.templateId.empty() && templateIds.count(card.visual.templateId) == 0) {
            return std::unexpected(packageError(
                "missing-template",
                "card '" + card.id + "' references missing template '" +
                    card.visual.templateId + "'",
                nlohmann::json{{"card", card.id}, {"template", card.visual.templateId}}));
        }
    }
    return {};
}

void removeTreeNoThrow(const fs::path& path) {
    std::error_code ignored;
    fs::remove_all(path, ignored);
}

}  // namespace

nlohmann::json PackageResult::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["project"] = projectName;
    json["engine_version"] = engineVersion;
    json["content_hash"] = projectContentHash;
    json["seed_hash"] = seedHash;
    json["target"] = {{"platform", platform}, {"arch", arch}};
    json["directory"] = genericUtf8(directory);
    json["manifest"] = genericUtf8(manifestPath);
    json["player"] = genericUtf8(playerPath);
    json["files"] = files;
    return json;
}

Result<PackageResult> Client::buildPackage(const PackageOptions& options) const {
    auto loaded = detail::requireDuelSession(projectPath_, "package");
    if (!loaded.has_value()) return std::unexpected(loaded.error());

    auto references = validatePackageReferences(*this, *loaded->project);
    if (!references.has_value()) return std::unexpected(references.error());

    if (options.outputRoot.empty()) {
        return std::unexpected(
            packageError("invalid-argument", "package output root must not be empty", {}));
    }
    std::error_code error;
    const fs::path absoluteOutputRoot = fs::absolute(options.outputRoot, error);
    if (error) {
        return std::unexpected(packageError(
            "invalid-argument", "cannot resolve package output root",
            nlohmann::json{{"path", options.outputRoot.string()}}));
    }
    {
        std::error_code statusError;
        const fs::file_status status = fs::symlink_status(absoluteOutputRoot, statusError);
        if (!statusError && fs::is_symlink(status)) {
            return std::unexpected(packageError(
                "symlink-not-allowed", "package output root must not be a symlink",
                nlohmann::json{{"path", absoluteOutputRoot.string()}}));
        }
        if (statusError && statusError != std::errc::no_such_file_or_directory) {
            return std::unexpected(packageError(
                "invalid-argument", "cannot inspect package output root: " + statusError.message(),
                nlohmann::json{{"path", absoluteOutputRoot.string()}}));
        }
    }
    const fs::path outputRoot = fs::weakly_canonical(absoluteOutputRoot, error);
    if (error) {
        return std::unexpected(packageError(
            "invalid-argument", "cannot resolve package output root",
            nlohmann::json{{"path", options.outputRoot.string()}}));
    }
    if (outputRoot.filename() != "build") {
        return std::unexpected(packageError(
            "invalid-output-root", "packages write only under a directory named 'build'",
            nlohmann::json{{"path", outputRoot.string()}}));
    }

    if (options.playerBinary.empty()) {
        return std::unexpected(packageError(
            "invalid-argument", "player binary path is required",
            nlohmann::json{{"field", "playerBinary"}}));
    }
    const fs::path playerSource =
        fs::absolute(options.playerBinary, error).lexically_normal();
    if (error) {
        return std::unexpected(packageError(
            "invalid-argument", "cannot resolve player binary path",
            nlohmann::json{{"path", options.playerBinary.string()}}));
    }
    const fs::file_status playerStatus = fs::symlink_status(playerSource, error);
    if (error || playerStatus.type() == fs::file_type::not_found) {
        return std::unexpected(packageError(
            "player-binary-not-found", "player binary does not exist: " + playerSource.string(),
            nlohmann::json{{"path", playerSource.string()}}));
    }
    if (!fs::is_regular_file(playerStatus)) {
        return std::unexpected(packageError(
            "player-binary-not-found", "player binary is not a regular file: " +
                                           playerSource.string(),
            nlohmann::json{{"path", playerSource.string()}}));
    }

    const fs::path projectRoot = fs::weakly_canonical(fs::absolute(projectPath_, error), error);
    if (error) {
        return std::unexpected(packageError(
            "invalid-argument", "cannot resolve project path",
            nlohmann::json{{"path", projectPath_.string()}}));
    }
    const std::string slug = packageSlug(projectRoot, loaded->project->name);
    const fs::path packageDir = outputRoot / slug;
    const fs::path staging = outputRoot / ("." + slug + ".staging");
    if (packageDir == projectRoot || platform::pathIsWithin(packageDir, projectRoot) ||
        platform::pathIsWithin(staging, projectRoot)) {
        return std::unexpected(packageError(
            "output-path-conflict", "package directory would overwrite the project directory",
            nlohmann::json{{"directory", packageDir.string()}}));
    }
    if (platform::pathIsWithin(projectRoot, packageDir)) {
        const fs::path relative = packageDir.lexically_relative(projectRoot);
        const auto first = relative.begin();
        if (first == relative.end() || first->string() != "build") {
            return std::unexpected(packageError(
                "output-path-conflict",
                "package output may only be inside build/ when it is under the project",
                nlohmann::json{{"directory", packageDir.string()}}));
        }
    }
    for (const fs::path& target : {packageDir, staging}) {
        std::error_code statusError;
        const fs::file_status status = fs::symlink_status(target, statusError);
        if (!statusError && fs::is_symlink(status)) {
            return std::unexpected(packageError(
                "symlink-not-allowed", "package output path must not be a symlink",
                nlohmann::json{{"path", target.string()}}));
        }
        if (statusError && statusError != std::errc::no_such_file_or_directory) {
            return std::unexpected(packageError(
                "invalid-argument", "cannot inspect package output path: " + statusError.message(),
                nlohmann::json{{"path", target.string()}}));
        }
    }

    auto files = collectProjectFiles(projectRoot);
    if (!files.has_value()) return std::unexpected(files.error());

    fs::create_directories(outputRoot, error);
    if (error) {
        return std::unexpected(packageError(
            "write-error", "cannot create package output root: " + error.message(),
            nlohmann::json{{"path", outputRoot.string()}}));
    }

    removeTreeNoThrow(staging);
    auto ensured = platform::ensurePrivateDirectory(staging);
    if (!ensured.has_value()) {
        return std::unexpected(platformFailure(ensured.error(), staging, "write-error",
                                               "cannot create package staging directory"));
    }

    std::string contentInput = "voyabon-project-content-v1\n";
    for (const auto& relative : *files) {
        auto bytes = platform::readFileContained(projectRoot, relative, kMaxPackageFileBytes);
        if (!bytes.has_value()) {
            removeTreeNoThrow(staging);
            const auto& readError = bytes.error();
            const char* code =
                readError.code == "too-large" ? "file-too-large" : "package-read-error";
            return std::unexpected(platformFailure(readError, projectRoot / relative, code,
                                                   "cannot read project file"));
        }
        const std::string data(reinterpret_cast<const char*>(bytes->data()), bytes->size());
        contentInput += genericUtf8(relative) + " " + std::to_string(bytes->size()) + " " +
                        core::formatHashHex(core::fnv1a64(data)) + "\n";
        const fs::path destination = staging / "project" / relative;
        auto wrote =
            platform::writeFileAtomicBounded(destination, *bytes, kMaxPackageFileBytes, true);
        if (!wrote.has_value()) {
            removeTreeNoThrow(staging);
            return std::unexpected(platformFailure(wrote.error(), destination, "write-error",
                                                   "cannot write package file"));
        }
    }
    const std::string projectContentHash =
        core::formatHashHex(core::fnv1a64(contentInput));

    const std::string playerFilename = platform::pathToUtf8(playerSource.filename());
    const fs::path stagedPlayer = staging / "bin" / playerSource.filename();
    auto copiedPlayer = platform::copyFileAtomic(playerSource, stagedPlayer, kMaxPlayerBinaryBytes,
                                                  true);
    if (!copiedPlayer.has_value()) {
        removeTreeNoThrow(staging);
        return std::unexpected(platformFailure(copiedPlayer.error(), playerSource,
                                               "player-copy-error",
                                               "cannot copy player binary"));
    }

    const std::uint64_t matchSeed =
        replay::deriveMatchSeed(replay::projectSeedHash(*loaded->project), 0);
    const std::string pkgPlatform(platform::targetPlatform());
    const std::string pkgArch(platform::targetArchitecture());
    nlohmann::json manifest = nlohmann::json::object();
    manifest["format_version"] = 1;
    manifest["engine_version"] = core::kEngineVersion;
    manifest["project"] = {{"name", loaded->project->name},
                           {"version", loaded->project->version},
                           {"content_hash", projectContentHash}};
    manifest["target"] = {{"platform", pkgPlatform}, {"arch", pkgArch}};
    manifest["duel"] = {{"seed_hash", core::formatHashHex(matchSeed)},
                        {"config", loaded->config->toJSON()}};
    manifest["layout"] = {{"player", "bin/" + playerFilename}, {"project", "project"}};
    const std::string manifestText = manifest.dump(2) + "\n";
    const fs::path stagedManifest = staging / "build-manifest.json";
    auto wroteManifest = platform::writeFileAtomicBounded(
        stagedManifest,
        std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(manifestText.data()),
                                      manifestText.size()),
        kMaxManifestBytes, true);
    if (!wroteManifest.has_value()) {
        removeTreeNoThrow(staging);
        return std::unexpected(platformFailure(wroteManifest.error(), stagedManifest,
                                               "write-error", "cannot write package manifest"));
    }

    removeTreeNoThrow(packageDir);
    fs::rename(staging, packageDir, error);
    if (error) {
        removeTreeNoThrow(staging);
        return std::unexpected(packageError(
            "write-error", "cannot finalize package directory: " + error.message(),
            nlohmann::json{{"directory", packageDir.string()}}));
    }

    PackageResult result;
    result.directory = packageDir;
    result.manifestPath = packageDir / "build-manifest.json";
    result.playerPath = packageDir / "bin" / playerSource.filename();
    result.projectName = loaded->project->name;
    result.engineVersion = core::kEngineVersion;
    result.projectContentHash = projectContentHash;
    result.seedHash = core::formatHashHex(matchSeed);
    result.platform = pkgPlatform;
    result.arch = pkgArch;
    result.files = files->size();
    return result;
}

}  // namespace voyabon::api

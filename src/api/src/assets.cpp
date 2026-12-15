// voyabon-api - asset pipeline services (post-v1.0 Phase 3).
//
// Imported binaries live under assets/<kind>/ next to an authoritative
// .meta.json sidecar. Cards reference assets by stable id, never by path.
// Imports and metadata writes are deterministic and atomic per file; the
// thumbnail cache is derived data under assets/.cache/ and is never committed.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "internal.hpp"
#include "stb_image.h"
#include "stb_image_write.h"
#include "voyabon/api.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/platform.hpp"

namespace voyabon::api {
namespace {

namespace fs = std::filesystem;

constexpr std::uint64_t kMaxAssetBytes = 64ull * 1024ull * 1024ull;
constexpr std::uint64_t kMaxMetadataBytes = 1024ull * 1024ull;
constexpr std::uint32_t kMaxImageDimension = 8192;
constexpr std::uint64_t kMaxImagePixels = 16'777'216;  // 4096x4096 RGBA
constexpr std::size_t kMaxTags = 32;
constexpr std::size_t kMaxTagLength = 64;
constexpr std::size_t kMaxProvenanceLength = 512;
constexpr std::uint32_t kDefaultThumbnailSize = 128;
constexpr std::uint32_t kMinThumbnailSize = 16;
constexpr std::uint32_t kMaxThumbnailSize = 512;
constexpr std::uint32_t kAssetFormatVersion = 1;

const std::set<std::string> kTemplateAssetFields = {"art", "asset", "font", "frame", "icon"};

std::string toLower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string trim(std::string text) {
    const auto notSpace = [](unsigned char c) { return std::isspace(c) == 0; };
    text.erase(text.begin(), std::find_if(text.begin(), text.end(), notSpace));
    text.erase(std::find_if(text.rbegin(), text.rend(), notSpace).base(), text.end());
    return text;
}

bool isSafeRelativePath(const fs::path& path) {
    if (path.empty() || path.is_absolute()) return false;
    for (const auto& part : path) {
        const std::string text = part.string();
        if (text.empty() || text == "." || text == "..") return false;
    }
    return true;
}

bool isAssetFilePath(const fs::path& path) {
    if (!isSafeRelativePath(path)) return false;
    auto it = path.begin();
    return it != path.end() && it->string() == "assets";
}

fs::path assetsRoot(const fs::path& projectPath) {
    return projectPath / "assets";
}

fs::path absoluteAssetFile(const fs::path& projectPath, const Asset& asset) {
    return projectPath / asset.file;
}

fs::path sidecarPath(const fs::path& projectPath, const Asset& asset) {
    fs::path meta = absoluteAssetFile(projectPath, asset);
    meta += ".meta.json";
    return meta;
}

const char* kindDirectory(AssetKind kind) {
    return kind == AssetKind::Font ? "fonts" : "images";
}

std::string normalizeFormat(const std::string& extension) {
    const std::string lower = toLower(extension);
    if (lower == "jpg" || lower == "jpeg") return "jpeg";
    return lower;
}

std::optional<AssetKind> kindFromExtension(const std::string& extension) {
    const std::string format = normalizeFormat(extension);
    if (format == "png" || format == "jpeg" || format == "bmp" || format == "gif" ||
        format == "tga") {
        return AssetKind::Image;
    }
    if (format == "ttf" || format == "otf") return AssetKind::Font;
    return std::nullopt;
}

bool isFontMagic(const std::string& bytes) {
    if (bytes.size() < 12) return false;
    const auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
    const bool truetype = data[0] == 0x00 && data[1] == 0x01 && data[2] == 0x00 && data[3] == 0x00;
    const bool otto = bytes.compare(0, 4, "OTTO") == 0;
    const bool trueType = bytes.compare(0, 4, "true") == 0;
    const bool type1 = bytes.compare(0, 4, "typ1") == 0;
    const bool collection = bytes.compare(0, 4, "ttcf") == 0;
    return truetype || otto || trueType || type1 || collection;
}

Result<std::string> readSourceFile(const fs::path& path, std::uint64_t maxBytes,
                                   const std::string& codePrefix) {
    auto bytes = platform::readFileBounded(path, maxBytes);
    if (!bytes.has_value()) {
        const auto& error = bytes.error();
        if (error.code == "not-found") {
            return std::unexpected(ApiError::make(
                codePrefix + "-not-found", "file does not exist: " + path.string(),
                nlohmann::json{{"file", path.string()}}));
        }
        if (error.code == "too-large") {
            return std::unexpected(ApiError::make(
                codePrefix + "-too-large",
                "file exceeds the maximum size of " + std::to_string(maxBytes) + " bytes",
                nlohmann::json{{"file", path.string()},
                               {"bytes", error.size},
                               {"maximum", error.limit == 0 ? maxBytes : error.limit}}));
        }
        return std::unexpected(ApiError::make(
            codePrefix + "-read-error", "cannot read file: " + path.string(),
            nlohmann::json{{"file", path.string()}, {"error", error.message}}));
    }
    if (bytes->empty()) {
        return std::unexpected(ApiError::make(codePrefix + "-empty", "file is empty",
                                              nlohmann::json{{"file", path.string()}}));
    }
    return std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size());
}

Result<std::string> readProjectSourceFile(const fs::path& projectPath, const fs::path& relative,
                                          std::uint64_t maxBytes, const std::string& codePrefix) {
    auto text = detail::readProjectFileText(projectPath, relative, maxBytes, codePrefix);
    if (!text.has_value()) return std::unexpected(text.error());
    if (text->empty()) {
        return std::unexpected(ApiError::make(
            codePrefix + "-empty", "file is empty",
            nlohmann::json{{"file", (projectPath / relative).string()}}));
    }
    return *text;
}

Result<nlohmann::json> readProjectJsonFile(const fs::path& projectPath,
                                           const fs::path& relative,
                                           const std::string& codePrefix) {
    auto text = readProjectSourceFile(projectPath, relative, kMaxMetadataBytes, codePrefix);
    if (!text.has_value()) return std::unexpected(text.error());
    try {
        return nlohmann::json::parse(*text);
    } catch (const std::exception& e) {
        return std::unexpected(ApiError::make(
            codePrefix + "-invalid-json", std::string("invalid JSON: ") + e.what(),
            nlohmann::json{{"file", (projectPath / relative).string()}}));
    }
}

Result<std::vector<std::string>> normalizeTags(const std::vector<std::string>& tags) {
    std::vector<std::string> normalized;
    normalized.reserve(tags.size());
    for (const auto& raw : tags) {
        const std::string tag = trim(raw);
        if (tag.empty()) {
            return std::unexpected(ApiError::make("invalid-tag", "asset tags must not be empty",
                                                  nlohmann::json{{"field", "tags"}}));
        }
        if (tag.size() > kMaxTagLength) {
            return std::unexpected(ApiError::make("invalid-tag",
                                                  "asset tags must be at most " +
                                                      std::to_string(kMaxTagLength) + " characters",
                                                  nlohmann::json{{"field", "tags"}, {"tag", tag}}));
        }
        for (const char c : tag) {
            if (static_cast<unsigned char>(c) < 0x20) {
                return std::unexpected(
                    ApiError::make("invalid-tag", "asset tags must not contain control characters",
                                   nlohmann::json{{"field", "tags"}, {"tag", tag}}));
            }
        }
        normalized.push_back(tag);
    }
    std::sort(normalized.begin(), normalized.end());
    normalized.erase(std::unique(normalized.begin(), normalized.end()), normalized.end());
    if (normalized.size() > kMaxTags) {
        return std::unexpected(ApiError::make(
            "too-many-tags", "an asset may have at most " + std::to_string(kMaxTags) + " tags",
            nlohmann::json{{"field", "tags"}, {"maximum", kMaxTags}}));
    }
    return normalized;
}

std::string deriveAssetId(const std::string& stem) {
    std::string id;
    id.reserve(stem.size());
    bool lastDash = false;
    for (const char raw : stem) {
        const unsigned char c = static_cast<unsigned char>(raw);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            id.push_back(static_cast<char>(c));
            lastDash = false;
        } else if (c >= 'A' && c <= 'Z') {
            id.push_back(static_cast<char>(c - 'A' + 'a'));
            lastDash = false;
        } else if (!lastDash && !id.empty()) {
            id.push_back('-');
            lastDash = true;
        }
    }
    while (!id.empty() && id.back() == '-')
        id.pop_back();
    if (id.size() > 64) id.resize(64);
    while (!id.empty() && id.back() == '-')
        id.pop_back();
    if (id.empty()) id = "asset";
    return id;
}

Result<AssetImageInfo> probeImage(const std::string& bytes, const std::string& format) {
    int width = 0;
    int height = 0;
    int channels = 0;
    if (stbi_info_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()),
                              static_cast<int>(bytes.size()), &width, &height, &channels) == 0) {
        return std::unexpected(ApiError::make("invalid-image",
                                              "cannot decode image header: " + format,
                                              nlohmann::json{{"format", format}}));
    }
    if (width <= 0 || height <= 0 || static_cast<std::uint32_t>(width) > kMaxImageDimension ||
        static_cast<std::uint32_t>(height) > kMaxImageDimension ||
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) > kMaxImagePixels) {
        return std::unexpected(
            ApiError::make("image-too-large",
                           "image dimensions must be in [1, " + std::to_string(kMaxImageDimension) +
                               "] and at most " + std::to_string(kMaxImagePixels) + " pixels",
                           nlohmann::json{{"width", width}, {"height", height}}));
    }

    // Full decode catches truncated/corrupt pixel data before the project
    // accepts the file; the pixels are discarded.
    int decodedWidth = 0;
    int decodedHeight = 0;
    int decodedChannels = 0;
    stbi_uc* pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()),
                                            static_cast<int>(bytes.size()), &decodedWidth,
                                            &decodedHeight, &decodedChannels, 4);
    if (pixels == nullptr) {
        return std::unexpected(ApiError::make("invalid-image",
                                              "cannot decode image pixels: " + format,
                                              nlohmann::json{{"format", format}}));
    }
    stbi_image_free(pixels);
    if (decodedWidth != width || decodedHeight != height) {
        return std::unexpected(ApiError::make("invalid-image",
                                              "image header and decoded dimensions disagree",
                                              nlohmann::json{{"format", format}}));
    }

    AssetImageInfo info;
    info.format = format;
    info.width = static_cast<std::uint32_t>(width);
    info.height = static_cast<std::uint32_t>(height);
    info.channels = static_cast<std::uint32_t>(channels);
    return info;
}

Result<void> validateFont(const std::string& bytes, const std::string& format) {
    if (!isFontMagic(bytes)) {
        return std::unexpected(ApiError::make("invalid-font",
                                              "file does not look like a TrueType/OpenType font",
                                              nlohmann::json{{"format", format}}));
    }
    return {};
}

AssetView makeView(const fs::path& projectPath, const Asset& asset) {
    AssetView view;
    view.asset = asset;
    view.etag = contentEtag(asset.toJSON());
    view.metaFile = sidecarPath(projectPath, asset);
    view.filePath = absoluteAssetFile(projectPath, asset);
    return view;
}

Result<AssetView> loadAssetView(const fs::path& projectPath, const fs::path& metaPath,
                                bool verifyContent) {
    const fs::path metaRelative = metaPath.lexically_relative(projectPath);
    const auto firstComponent = metaRelative.begin();
    if (metaRelative.is_absolute() || firstComponent == metaRelative.end() ||
        *firstComponent == "..") {
        return std::unexpected(ApiError::make(
            "path-denied", "asset sidecar escapes the project directory",
            nlohmann::json{{"file", metaPath.string()}}));
    }
    auto json = readProjectJsonFile(projectPath, metaRelative, "asset-metadata");
    if (!json.has_value()) return std::unexpected(json.error());

    auto parsed = Asset::fromJSON(*json);
    if (!parsed.has_value()) return std::unexpected(ApiError(parsed.error()));

    if (sidecarPath(projectPath, *parsed) != metaPath) {
        return std::unexpected(ApiError::make(
            "asset-metadata-mismatch",
            "asset sidecar location does not match its 'file' field for id '" + parsed->id + "'",
            nlohmann::json{{"id", parsed->id},
                           {"meta_file", metaPath.string()},
                           {"expected", sidecarPath(projectPath, *parsed).string()}}));
    }

    const fs::path filePath = absoluteAssetFile(projectPath, *parsed);
    auto size = platform::fileSizeContained(projectPath, parsed->file);
    if (!size.has_value()) {
        const auto& error = size.error();
        if (error.code == "symlink" || error.code == "path-outside-root") {
            return std::unexpected(ApiError::make(
                "path-denied", "asset binary must not follow symlinks or escape the project",
                nlohmann::json{{"id", parsed->id},
                               {"file", filePath.string()},
                               {"error", error.message}}));
        }
        return std::unexpected(ApiError::make(
            "asset-file-not-found", "asset binary does not exist for id '" + parsed->id + "'",
            nlohmann::json{{"id", parsed->id},
                           {"file", filePath.string()},
                           {"error", error.message}}));
    }
    const std::uint64_t actualSize = *size;
    if (actualSize != parsed->bytes) {
        return std::unexpected(ApiError::make(
            "asset-size-mismatch",
            "asset binary size does not match its metadata for id '" + parsed->id + "'",
            nlohmann::json{{"id", parsed->id},
                           {"file", filePath.string()},
                           {"expected", parsed->bytes},
                           {"actual", actualSize}}));
    }

    if (verifyContent) {
        auto bytes = readProjectSourceFile(projectPath, parsed->file, kMaxAssetBytes,
                                           "asset-file");
        if (!bytes.has_value()) return std::unexpected(bytes.error());
        const std::string actualHash = core::formatHashHex(core::fnv1a64(*bytes));
        if (actualHash != parsed->contentHash) {
            return std::unexpected(
                ApiError::make("asset-hash-mismatch",
                               "asset binary changed outside the API for id '" + parsed->id + "'",
                               nlohmann::json{{"id", parsed->id},
                                              {"file", filePath.string()},
                                              {"expected", parsed->contentHash},
                                              {"actual", actualHash}}));
        }
    }
    AssetView view = makeView(projectPath, *parsed);
    view.metaFile = metaPath;
    return view;
}

Result<std::vector<AssetView>> loadAllAssets(const fs::path& projectPath,
                                             bool verifyContent = false) {
    const fs::path root = assetsRoot(projectPath);
    std::error_code error;
    const fs::file_status rootStatus = fs::symlink_status(root, error);
    if (rootStatus.type() == fs::file_type::not_found ||
        error == std::errc::no_such_file_or_directory || error == std::errc::not_a_directory) {
        return std::vector<AssetView>{};
    }
    if (error) {
        return std::unexpected(
            ApiError::make("read-error", "cannot inspect assets directory: " + error.message(),
                           nlohmann::json{{"file", root.string()}}));
    }
    if (fs::is_symlink(rootStatus)) {
        return std::unexpected(ApiError::make("symlink-not-allowed",
                                              "assets directory must not be a symlink",
                                              nlohmann::json{{"file", root.string()}}));
    }
    if (!fs::is_directory(rootStatus)) {
        return std::unexpected(ApiError::make("invalid-type",
                                              "assets path is not a directory: " + root.string(),
                                              nlohmann::json{{"file", root.string()}}));
    }

    std::vector<AssetView> assets;
    std::vector<core::ErrorRecord> errors;
    std::set<std::string> seenIds;
    static constexpr std::string_view kMetaSuffix = ".meta.json";

    for (fs::recursive_directory_iterator
             it(root, fs::directory_options::skip_permission_denied, error),
         end;
         !error && it != end; it.increment(error)) {
        std::error_code entryError;
        const fs::file_status status = fs::symlink_status(it->path(), entryError);
        if (entryError) continue;
        if (fs::is_symlink(status)) {
            const std::string name = it->path().filename().string();
            if (name.size() > kMetaSuffix.size() &&
                name.compare(name.size() - kMetaSuffix.size(), kMetaSuffix.size(), kMetaSuffix) ==
                    0) {
                errors.emplace_back("symlink-not-allowed",
                                    "asset metadata files must not be symlinks",
                                    nlohmann::json{{"file", it->path().string()}});
            }
            continue;
        }
        if (fs::is_directory(status)) {
            if (it->path().filename() == ".cache") it.disable_recursion_pending();
            continue;
        }
        if (!fs::is_regular_file(status)) continue;

        const std::string filename = it->path().filename().string();
        if (filename.size() <= kMetaSuffix.size() ||
            filename.compare(filename.size() - kMetaSuffix.size(), kMetaSuffix.size(),
                             kMetaSuffix) != 0) {
            continue;
        }

        auto view = loadAssetView(projectPath, it->path(), verifyContent);
        if (!view.has_value()) {
            errors.insert(errors.end(), view.error().errors.begin(), view.error().errors.end());
            continue;
        }
        if (!seenIds.insert(view->asset.id).second) {
            errors.emplace_back(
                "duplicate-id",
                "duplicate asset id: " + view->asset.id + " (sidecar " + it->path().string() + ")",
                nlohmann::json{{"id", view->asset.id}, {"file", it->path().string()}});
            continue;
        }
        assets.push_back(std::move(*view));
    }
    if (error) {
        errors.emplace_back("read-error", "cannot scan assets directory: " + error.message(),
                            nlohmann::json{{"file", root.string()}});
    }
    if (!errors.empty()) return std::unexpected(ApiError(std::move(errors)));

    std::sort(assets.begin(), assets.end(),
              [](const AssetView& a, const AssetView& b) { return a.asset.id < b.asset.id; });
    return assets;
}

Result<AssetView> findAssetView(const fs::path& projectPath, const std::string& id) {
    auto all = loadAllAssets(projectPath);
    if (!all.has_value()) return std::unexpected(all.error());
    for (const auto& view : *all) {
        if (view.asset.id == id) return loadAssetView(projectPath, view.metaFile, true);
    }
    return std::unexpected(ApiError::make("asset-not-found",
                                          "asset '" + id + "' not found in this project",
                                          nlohmann::json{{"id", id}}));
}

Result<void> writeAssetFiles(const fs::path& projectPath, const Asset& asset,
                             const std::string& bytes, bool cleanupBinaryOnFailure) {
    const fs::path filePath = absoluteAssetFile(projectPath, asset);
    const fs::path metaPath = sidecarPath(projectPath, asset);

    auto wroteBinary = detail::writeFileAtomic(filePath, bytes, kMaxAssetBytes);
    if (!wroteBinary.has_value()) return std::unexpected(wroteBinary.error());

    const std::string text = asset.toJSON().dump(2) + "\n";
    auto wroteMeta = detail::writeFileAtomic(metaPath, text);
    if (!wroteMeta.has_value()) {
        if (cleanupBinaryOnFailure) {
            std::error_code ignored;
            fs::remove(filePath, ignored);
        }
        return std::unexpected(wroteMeta.error());
    }
    return {};
}

void removeThumbnailCache(const fs::path& projectPath, const std::string& assetId,
                          const std::string& contentHash) {
    const fs::path cacheDir = assetsRoot(projectPath) / ".cache" / "thumbnails";
    const std::string prefix = assetId + "-" + contentHash + "-";
    std::error_code error;
    if (!fs::is_directory(cacheDir, error) || error) return;
    for (fs::directory_iterator it(cacheDir, error), end; !error && it != end;
         it.increment(error)) {
        if (!it->is_regular_file(error) || error) continue;
        const std::string name = it->path().filename().string();
        if (name.size() > prefix.size() && name.compare(0, prefix.size(), prefix) == 0) {
            std::error_code ignored;
            fs::remove(it->path(), ignored);
        }
    }
}

void collectTemplateReferences(const nlohmann::json& json, const std::string& assetId,
                               const std::string& pointer,
                               std::vector<AssetReference>& references) {
    if (json.is_object()) {
        for (auto it = json.begin(); it != json.end(); ++it) {
            const std::string field = pointer + "/" + it.key();
            if (kTemplateAssetFields.count(it.key()) > 0 && it->is_string() &&
                it->get<std::string>() == assetId) {
                references.push_back(AssetReference{"template", std::string{}, field});
            }
            collectTemplateReferences(*it, assetId, field, references);
        }
    } else if (json.is_array()) {
        for (std::size_t index = 0; index < json.size(); ++index) {
            collectTemplateReferences(json[index], assetId, pointer + "/" + std::to_string(index),
                                      references);
        }
    }
}

Result<AssetThumbnail> generateThumbnail(const fs::path& projectPath, const AssetView& view,
                                         std::uint32_t maxSize) {
    const Asset& asset = view.asset;
    if (asset.kind != AssetKind::Image || !asset.image.has_value()) {
        return std::unexpected(ApiError::make(
            "thumbnail-unsupported", "thumbnails are only generated for image assets",
            nlohmann::json{{"id", asset.id}, {"kind", assetKindName(asset.kind)}}));
    }

    const std::uint32_t sourceWidth = asset.image->width;
    const std::uint32_t sourceHeight = asset.image->height;
    std::uint32_t width = sourceWidth;
    std::uint32_t height = sourceHeight;
    if (sourceWidth > maxSize || sourceHeight > maxSize) {
        if (sourceWidth >= sourceHeight) {
            width = maxSize;
            height =
                std::max(1u, static_cast<std::uint32_t>(static_cast<std::uint64_t>(sourceHeight) *
                                                        maxSize / sourceWidth));
        } else {
            height = maxSize;
            width =
                std::max(1u, static_cast<std::uint32_t>(static_cast<std::uint64_t>(sourceWidth) *
                                                        maxSize / sourceHeight));
        }
    }

    const fs::path cacheDir = assetsRoot(projectPath) / ".cache" / "thumbnails";
    const fs::path cachePath =
        cacheDir / (asset.id + "-" + asset.contentHash + "-" + std::to_string(maxSize) + ".png");
    const std::string etag = contentEtag(nlohmann::json{{"asset", asset.id},
                                                        {"content_hash", asset.contentHash},
                                                        {"max_size", maxSize},
                                                        {"thumbnail_version", 1}});

    std::error_code error;
    if (fs::is_regular_file(cachePath, error) && !error) {
        return AssetThumbnail{asset.id, cachePath, width, height, etag};
    }

    auto bytes = readProjectSourceFile(projectPath, asset.file, kMaxAssetBytes, "asset-file");
    if (!bytes.has_value()) return std::unexpected(bytes.error());

    int probedWidth = 0;
    int probedHeight = 0;
    int probedChannels = 0;
    if (stbi_info_from_memory(reinterpret_cast<const stbi_uc*>(bytes->data()),
                              static_cast<int>(bytes->size()), &probedWidth, &probedHeight,
                              &probedChannels) == 0 ||
        probedWidth <= 0 || probedHeight <= 0 ||
        static_cast<std::uint32_t>(probedWidth) > kMaxImageDimension ||
        static_cast<std::uint32_t>(probedHeight) > kMaxImageDimension ||
        static_cast<std::uint64_t>(probedWidth) * static_cast<std::uint64_t>(probedHeight) >
            kMaxImagePixels) {
        return std::unexpected(ApiError::make("invalid-image",
                                              "asset image exceeds the thumbnail safety bounds",
                                              nlohmann::json{{"id", asset.id}}));
    }

    int decodedWidth = 0;
    int decodedHeight = 0;
    int decodedChannels = 0;
    stbi_uc* pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes->data()),
                                            static_cast<int>(bytes->size()), &decodedWidth,
                                            &decodedHeight, &decodedChannels, 4);
    if (pixels == nullptr || decodedWidth <= 0 || decodedHeight <= 0) {
        if (pixels != nullptr) stbi_image_free(pixels);
        return std::unexpected(ApiError::make("invalid-image",
                                              "cannot decode asset image for thumbnail",
                                              nlohmann::json{{"id", asset.id}}));
    }

    std::vector<stbi_uc> resized(static_cast<std::size_t>(width) * height * 4, 0);
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::uint32_t sourceY = static_cast<std::uint32_t>(
            static_cast<std::uint64_t>(y) * static_cast<std::uint32_t>(decodedHeight) / height);
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::uint32_t sourceX = static_cast<std::uint32_t>(
                static_cast<std::uint64_t>(x) * static_cast<std::uint32_t>(decodedWidth) / width);
            const std::size_t from =
                (static_cast<std::size_t>(sourceY) * decodedWidth + sourceX) * 4;
            const std::size_t to = (static_cast<std::size_t>(y) * width + x) * 4;
            for (int channel = 0; channel < 4; ++channel) {
                resized[to + channel] = pixels[from + channel];
            }
        }
    }
    stbi_image_free(pixels);

    std::string png;
    const auto append = [](void* context, void* data, int size) {
        auto* output = static_cast<std::string*>(context);
        output->append(static_cast<const char*>(data), static_cast<std::size_t>(size));
    };
    if (stbi_write_png_to_func(append, &png, static_cast<int>(width), static_cast<int>(height), 4,
                               resized.data(), static_cast<int>(width * 4)) == 0) {
        return std::unexpected(ApiError::make("thumbnail-error", "cannot encode thumbnail PNG",
                                              nlohmann::json{{"id", asset.id}}));
    }

    const fs::path cacheRelative =
        fs::path("assets") / ".cache" / "thumbnails" / cachePath.filename();
    auto resolvedCache =
        platform::resolveContainedPathNoFollow(projectPath, cacheRelative, true);
    if (!resolvedCache.has_value()) {
        return std::unexpected(ApiError::make(
            "path-denied", "thumbnail cache path must not follow symlinks",
            nlohmann::json{{"file", cacheDir.string()}, {"error", resolvedCache.error().message}}));
    }
    auto wrote = detail::writeFileAtomicBytes(
        *resolvedCache,
        std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(png.data()),
                                      png.size()),
        kMaxAssetBytes);
    if (!wrote.has_value()) return std::unexpected(wrote.error());
    return AssetThumbnail{asset.id, cachePath, width, height, etag};
}

}  // namespace

// --- asset model ----------------------------------------------------------

const char* assetKindName(AssetKind kind) {
    return kind == AssetKind::Font ? "font" : "image";
}

std::optional<AssetKind> assetKindFromString(const std::string& text) {
    if (text == "image") return AssetKind::Image;
    if (text == "font") return AssetKind::Font;
    return std::nullopt;
}

nlohmann::json AssetImageInfo::toJSON() const {
    return nlohmann::json{
        {"channels", channels}, {"format", format}, {"height", height}, {"width", width}};
}

nlohmann::json Asset::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["format_version"] = formatVersion;
    json["content_hash"] = contentHash;
    json["bytes"] = bytes;
    json["file"] = file.generic_string();
    json["id"] = id;
    json["kind"] = assetKindName(kind);
    if (!license.empty()) json["license"] = license;
    if (image.has_value()) json["image"] = image->toJSON();
    if (!source.empty()) json["source"] = source;
    json["tags"] = tags;
    return json;
}

std::expected<Asset, core::ErrorRecord> Asset::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(core::ErrorRecord("invalid-type", "asset metadata must be an object",
                                                 nlohmann::json{{"expected", "object"}}));
    }

    Asset asset;
    auto versionIt = json.find("format_version");
    if (versionIt != json.end()) {
        if (!versionIt->is_number_integer() || versionIt->get<std::int64_t>() < 1 ||
            static_cast<std::uint64_t>(versionIt->get<std::int64_t>()) > kAssetFormatVersion) {
            return std::unexpected(
                core::ErrorRecord("unsupported-format-version",
                                  "asset metadata format_version is newer than this build supports",
                                  nlohmann::json{{"field", "format_version"}}));
        }
        asset.formatVersion = static_cast<std::uint32_t>(versionIt->get<std::int64_t>());
    }

    auto idIt = json.find("id");
    if (idIt == json.end() || !idIt->is_string() || idIt->get<std::string>().empty()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "asset metadata requires a non-empty string 'id'",
                                                 nlohmann::json{{"field", "id"}}));
    }
    asset.id = idIt->get<std::string>();
    if (!detail::isSafeFileId(asset.id)) {
        return std::unexpected(core::ErrorRecord(
            "invalid-id",
            "asset id must be lowercase letters, digits, '-', '_', '.', max 64 characters",
            nlohmann::json{{"field", "id"}, {"id", asset.id}}));
    }

    auto kindIt = json.find("kind");
    if (kindIt == json.end() || !kindIt->is_string()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "asset metadata requires string 'kind'",
                                                 nlohmann::json{{"field", "kind"}}));
    }
    auto kind = assetKindFromString(kindIt->get<std::string>());
    if (!kind.has_value()) {
        return std::unexpected(core::ErrorRecord(
            "invalid-type", "asset 'kind' must be 'image' or 'font'",
            nlohmann::json{{"field", "kind"}, {"kind", kindIt->get<std::string>()}}));
    }
    asset.kind = *kind;

    auto fileIt = json.find("file");
    if (fileIt == json.end() || !fileIt->is_string() || fileIt->get<std::string>().empty()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "asset metadata requires string 'file'",
                                                 nlohmann::json{{"field", "file"}}));
    }
    asset.file = fs::path(fileIt->get<std::string>());
    if (!isAssetFilePath(asset.file)) {
        return std::unexpected(core::ErrorRecord(
            "invalid-path", "asset 'file' must be a safe project-relative path under assets/",
            nlohmann::json{{"field", "file"}, {"file", fileIt->get<std::string>()}}));
    }

    auto hashIt = json.find("content_hash");
    if (hashIt == json.end() || !hashIt->is_string() || hashIt->get<std::string>().size() != 18 ||
        !core::hashFromHex(hashIt->get<std::string>()).has_value()) {
        return std::unexpected(core::ErrorRecord(
            "missing-required-field", "asset metadata requires a 0x-prefixed 16-hex 'content_hash'",
            nlohmann::json{{"field", "content_hash"}}));
    }
    asset.contentHash = hashIt->get<std::string>();

    auto bytesIt = json.find("bytes");
    if (bytesIt == json.end() || !bytesIt->is_number_integer() ||
        bytesIt->get<std::int64_t>() < 1 ||
        static_cast<std::uint64_t>(bytesIt->get<std::int64_t>()) > kMaxAssetBytes) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "asset metadata requires integer 'bytes' in [1, " +
                                                     std::to_string(kMaxAssetBytes) + "]",
                                                 nlohmann::json{{"field", "bytes"}}));
    }
    asset.bytes = static_cast<std::uint64_t>(bytesIt->get<std::int64_t>());

    if (asset.kind == AssetKind::Image) {
        auto imageIt = json.find("image");
        if (imageIt == json.end() || !imageIt->is_object()) {
            return std::unexpected(core::ErrorRecord("missing-required-field",
                                                     "image asset metadata requires object 'image'",
                                                     nlohmann::json{{"field", "image"}}));
        }
        AssetImageInfo info;
        auto formatIt = imageIt->find("format");
        if (formatIt == imageIt->end() || !formatIt->is_string() ||
            formatIt->get<std::string>().empty()) {
            return std::unexpected(core::ErrorRecord("missing-required-field",
                                                     "image metadata requires string 'format'",
                                                     nlohmann::json{{"field", "image.format"}}));
        }
        info.format = normalizeFormat(formatIt->get<std::string>());
        const auto readDimension = [&](const char* key, std::uint32_t& value) {
            auto it = imageIt->find(key);
            if (it == imageIt->end() || !it->is_number_integer() || it->get<std::int64_t>() < 1 ||
                static_cast<std::uint64_t>(it->get<std::int64_t>()) > kMaxImageDimension) {
                return false;
            }
            value = static_cast<std::uint32_t>(it->get<std::int64_t>());
            return true;
        };
        if (!readDimension("width", info.width) || !readDimension("height", info.height)) {
            return std::unexpected(
                core::ErrorRecord("missing-required-field",
                                  "image metadata requires integer 'width'/'height' in [1, " +
                                      std::to_string(kMaxImageDimension) + "]",
                                  nlohmann::json{{"field", "image"}}));
        }
        auto channelsIt = imageIt->find("channels");
        if (channelsIt == imageIt->end() || !channelsIt->is_number_integer() ||
            channelsIt->get<std::int64_t>() < 1 || channelsIt->get<std::int64_t>() > 4) {
            return std::unexpected(core::ErrorRecord(
                "missing-required-field", "image metadata requires integer 'channels' in [1, 4]",
                nlohmann::json{{"field", "image.channels"}}));
        }
        info.channels = static_cast<std::uint32_t>(channelsIt->get<std::int64_t>());
        if (static_cast<std::uint64_t>(info.width) * info.height > kMaxImagePixels) {
            return std::unexpected(core::ErrorRecord(
                "out-of-range",
                "image exceeds the maximum of " + std::to_string(kMaxImagePixels) + " pixels",
                nlohmann::json{{"field", "image"}}));
        }
        asset.image = info;
    }

    const auto readProvenance = [&](const char* key, std::string& value) {
        auto it = json.find(key);
        if (it == json.end()) return true;
        if (!it->is_string() || it->get<std::string>().size() > kMaxProvenanceLength) {
            return false;
        }
        value = it->get<std::string>();
        return true;
    };
    if (!readProvenance("source", asset.source) || !readProvenance("license", asset.license)) {
        return std::unexpected(
            core::ErrorRecord("invalid-type",
                              "asset 'source'/'license' must be strings of at most " +
                                  std::to_string(kMaxProvenanceLength) + " characters",
                              nlohmann::json{{"field", "source"}}));
    }

    auto tagsIt = json.find("tags");
    if (tagsIt != json.end()) {
        if (!tagsIt->is_array() || tagsIt->size() > kMaxTags) {
            return std::unexpected(core::ErrorRecord("invalid-type",
                                                     "asset 'tags' must be an array of at most " +
                                                         std::to_string(kMaxTags) + " strings",
                                                     nlohmann::json{{"field", "tags"}}));
        }
        for (const auto& tagJson : *tagsIt) {
            if (!tagJson.is_string() || tagJson.get<std::string>().empty() ||
                tagJson.get<std::string>().size() > kMaxTagLength) {
                return std::unexpected(
                    core::ErrorRecord("invalid-type",
                                      "asset tags must be non-empty strings of at most " +
                                          std::to_string(kMaxTagLength) + " characters",
                                      nlohmann::json{{"field", "tags"}}));
            }
            asset.tags.push_back(tagJson.get<std::string>());
        }
    }
    return asset;
}

nlohmann::json AssetView::toJSON() const {
    return nlohmann::json{{"asset", asset.toJSON()},
                          {"etag", etag},
                          {"file", filePath.string()},
                          {"meta_file", metaFile.string()}};
}

nlohmann::json AssetReference::toJSON() const {
    return nlohmann::json{{"field", field}, {"id", id}, {"kind", kind}};
}

nlohmann::json AssetThumbnail::toJSON() const {
    return nlohmann::json{{"asset", assetId},
                          {"etag", etag},
                          {"file", file.string()},
                          {"height", height},
                          {"width", width}};
}

// --- asset services -------------------------------------------------------

namespace {

struct InspectedSource {
    AssetSourceInspection view;
    std::string bytes;
};

Result<InspectedSource> inspectSource(const fs::path& sourcePath,
                                      const std::optional<std::string>& requestedId) {
    const std::string extension = toLower(sourcePath.extension().string());
    if (extension.size() < 2 || extension.front() != '.') {
        return std::unexpected(ApiError::make("unsupported-asset-type",
                                              "asset source has no file extension",
                                              nlohmann::json{{"file", sourcePath.string()}}));
    }
    const std::string extensionText = extension.substr(1);
    auto kind = kindFromExtension(extensionText);
    if (!kind.has_value()) {
        return std::unexpected(ApiError::make(
            "unsupported-asset-type",
            "supported asset types are png, jpeg, bmp, gif, tga, ttf, and otf",
            nlohmann::json{{"file", sourcePath.string()}, {"extension", extension}}));
    }
    const std::string format = normalizeFormat(extensionText);

    auto bytes = readSourceFile(sourcePath, kMaxAssetBytes, "asset-source");
    if (!bytes.has_value()) return std::unexpected(bytes.error());

    std::optional<AssetImageInfo> image;
    if (*kind == AssetKind::Image) {
        auto probed = probeImage(*bytes, format);
        if (!probed.has_value()) return std::unexpected(probed.error());
        image = *probed;
    } else {
        auto probed = validateFont(*bytes, format);
        if (!probed.has_value()) return std::unexpected(probed.error());
    }

    std::string id = requestedId.value_or(deriveAssetId(sourcePath.stem().string()));
    if (!detail::isSafeFileId(id)) {
        return std::unexpected(ApiError::make(
            "invalid-asset-id",
            "'id' must be a safe filename (lowercase letters, digits, '-', '_', '.', max 64 "
            "chars): " +
                id,
            nlohmann::json{{"field", "id"}, {"id", id}}));
    }

    InspectedSource inspected;
    inspected.view.id = std::move(id);
    inspected.view.kind = *kind;
    inspected.view.file = fs::path("assets") / kindDirectory(*kind) /
                          (inspected.view.id + "." + extensionText);
    inspected.view.format = format;
    inspected.view.contentHash = core::formatHashHex(core::fnv1a64(*bytes));
    inspected.view.bytes = bytes->size();
    inspected.view.image = image;
    inspected.bytes = std::move(*bytes);
    return inspected;
}

}  // namespace

nlohmann::json AssetSourceInspection::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["id"] = id;
    json["kind"] = assetKindName(kind);
    json["file"] = file.generic_string();
    json["format"] = format;
    json["content_hash"] = contentHash;
    json["bytes"] = bytes;
    if (image.has_value()) json["image"] = image->toJSON();
    return json;
}

Result<AssetSourceInspection>
Client::inspectAssetSource(const std::filesystem::path& sourcePath,
                           const std::optional<std::string>& id) const {
    auto inspected = inspectSource(sourcePath, id);
    if (!inspected.has_value()) return std::unexpected(inspected.error());
    return inspected->view;
}

Result<std::vector<AssetView>> Client::listAssets() const {
    return loadAllAssets(projectPath_);
}

Result<AssetView> Client::getAsset(const std::string& id) const {
    return findAssetView(projectPath_, id);
}

Result<AssetView> Client::importAsset(const std::filesystem::path& sourcePath,
                                      const AssetImportOptions& options) {
    std::error_code dirError;
    if (!fs::is_directory(projectPath_, dirError) || dirError) {
        return std::unexpected(ApiError::make(
            "project-not-found", "project directory does not exist: " + projectPath_.string(),
            nlohmann::json{{"file", projectPath_.string()}}));
    }

    auto inspected = inspectSource(sourcePath, options.id);
    if (!inspected.has_value()) return std::unexpected(inspected.error());
    const AssetSourceInspection& source = inspected->view;

    auto existing = findAssetView(projectPath_, source.id);
    if (existing.has_value()) {
        if (existing->asset.kind == source.kind &&
            existing->asset.contentHash == source.contentHash &&
            existing->asset.bytes == source.bytes) {
            return existing;
        }
        return std::unexpected(ApiError::make(
            "asset-exists",
            "asset id '" + source.id +
                "' already exists with different content; use reimportAsset",
            nlohmann::json{{"id", source.id},
                           {"existing_hash", existing->asset.contentHash},
                           {"new_hash", source.contentHash}}));
    }
    if (!existing.has_value() && existing.error().first() != nullptr &&
        existing.error().first()->code != "asset-not-found") {
        return std::unexpected(existing.error());
    }

    auto normalizedTags = normalizeTags(options.tags);
    if (!normalizedTags.has_value()) return std::unexpected(normalizedTags.error());

    Asset asset;
    asset.id = source.id;
    asset.kind = source.kind;
    asset.file = source.file;
    asset.contentHash = source.contentHash;
    asset.bytes = source.bytes;
    asset.image = source.image;
    asset.source = options.source.empty() ? sourcePath.string() : options.source;
    asset.license = options.license;
    asset.tags = *normalizedTags;

    const fs::path filePath = absoluteAssetFile(projectPath_, asset);
    std::error_code fileError;
    if (fs::exists(filePath, fileError) ||
        fs::exists(sidecarPath(projectPath_, asset), fileError)) {
        return std::unexpected(ApiError::make(
            "asset-file-conflict",
            "an unrelated file already exists for asset id '" + asset.id + "'",
            nlohmann::json{{"id", asset.id}, {"file", filePath.string()}}));
    }

    auto wrote = writeAssetFiles(projectPath_, asset, inspected->bytes, true);
    if (!wrote.has_value()) return std::unexpected(wrote.error());
    return makeView(projectPath_, asset);
}

Result<AssetView> Client::updateAsset(const std::string& id, const AssetMetadataPatch& patch,
                                      const std::optional<std::string>& expectedEtag) {
    auto existing = findAssetView(projectPath_, id);
    if (!existing.has_value()) return std::unexpected(existing.error());
    if (expectedEtag.has_value() && *expectedEtag != existing->etag) {
        return std::unexpected(detail::versionMismatch(*expectedEtag, existing->etag));
    }

    Asset asset = existing->asset;
    if (patch.tags.has_value()) {
        auto normalized = normalizeTags(*patch.tags);
        if (!normalized.has_value()) return std::unexpected(normalized.error());
        asset.tags = *normalized;
    }
    if (patch.license.has_value()) {
        if (patch.license->size() > kMaxProvenanceLength) {
            return std::unexpected(ApiError::make("invalid-license", "license text is too long",
                                                  nlohmann::json{{"field", "license"}}));
        }
        asset.license = *patch.license;
    }
    if (patch.source.has_value()) {
        if (patch.source->size() > kMaxProvenanceLength) {
            return std::unexpected(ApiError::make("invalid-source", "source text is too long",
                                                  nlohmann::json{{"field", "source"}}));
        }
        asset.source = *patch.source;
    }

    const std::string text = asset.toJSON().dump(2) + "\n";
    auto wrote = detail::writeFileAtomic(sidecarPath(projectPath_, asset), text);
    if (!wrote.has_value()) return std::unexpected(wrote.error());
    return makeView(projectPath_, asset);
}

Result<AssetView> Client::reimportAsset(const std::string& id,
                                        const std::filesystem::path& sourcePath,
                                        const std::optional<std::string>& expectedEtag) {
    auto existing = findAssetView(projectPath_, id);
    if (!existing.has_value()) return std::unexpected(existing.error());
    if (expectedEtag.has_value() && *expectedEtag != existing->etag) {
        return std::unexpected(detail::versionMismatch(*expectedEtag, existing->etag));
    }

    auto inspected = inspectSource(sourcePath, std::optional<std::string>(id));
    if (!inspected.has_value()) return std::unexpected(inspected.error());
    const AssetSourceInspection& source = inspected->view;
    if (source.kind != existing->asset.kind) {
        return std::unexpected(ApiError::make(
            "asset-kind-mismatch", "reimport source must have the same kind as asset '" + id + "'",
            nlohmann::json{{"id", id}, {"kind", assetKindName(existing->asset.kind)}}));
    }

    Asset updated = existing->asset;
    const fs::path oldMeta = sidecarPath(projectPath_, updated);
    const fs::path oldFile = absoluteAssetFile(projectPath_, updated);
    updated.file = source.file;
    updated.contentHash = source.contentHash;
    updated.bytes = source.bytes;
    updated.image = source.image;
    updated.source = sourcePath.string();

    const fs::path newFile = absoluteAssetFile(projectPath_, updated);
    std::error_code fileError;
    if (newFile != oldFile && fs::exists(newFile, fileError) && !fileError) {
        return std::unexpected(ApiError::make(
            "asset-file-conflict", "reimport target already exists: " + newFile.string(),
            nlohmann::json{{"id", id}, {"file", newFile.string()}}));
    }

    auto wrote = writeAssetFiles(projectPath_, updated, inspected->bytes, false);
    if (!wrote.has_value()) return std::unexpected(wrote.error());

    if (newFile != oldFile) {
        std::error_code ignored;
        fs::remove(oldFile, ignored);
        fs::remove(oldMeta, ignored);
    }
    removeThumbnailCache(projectPath_, id, existing->asset.contentHash);
    removeThumbnailCache(projectPath_, id, updated.contentHash);
    return makeView(projectPath_, updated);
}

Result<std::vector<AssetReference>> Client::assetReferences(const std::string& id) const {
    auto assetView = findAssetView(projectPath_, id);
    if (!assetView.has_value()) return std::unexpected(assetView.error());

    std::vector<AssetReference> references;
    std::vector<core::ErrorRecord> errors;

    const fs::path cardsDir = projectPath_ / "cards";
    std::error_code error;
    const fs::file_status cardsStatus = fs::symlink_status(cardsDir, error);
    if (cardsStatus.type() == fs::file_type::not_found ||
        error == std::errc::no_such_file_or_directory || error == std::errc::not_a_directory) {
        error.clear();
    } else if (!error && !fs::is_symlink(cardsStatus) && fs::is_directory(cardsStatus)) {
        for (fs::directory_iterator it(cardsDir, error), end; !error && it != end;
             it.increment(error)) {
            std::error_code entryError;
            const fs::file_status status = fs::symlink_status(it->path(), entryError);
            if (entryError || !fs::is_regular_file(status) ||
                it->path().extension() != ".json") {
                if (!entryError && fs::is_symlink(status) &&
                    it->path().extension() == ".json") {
                    errors.emplace_back("symlink-not-allowed", "card files must not be symlinks",
                                        nlohmann::json{{"file", it->path().string()}});
                }
                continue;
            }
            auto json = readProjectJsonFile(projectPath_, fs::path("cards") / it->path().filename(),
                                            "card");
            if (!json.has_value()) {
                errors.insert(errors.end(), json.error().errors.begin(), json.error().errors.end());
                continue;
            }
            auto idIt = json->find("id");
            const std::string cardId = idIt != json->end() && idIt->is_string()
                                           ? idIt->get<std::string>()
                                           : it->path().stem().string();
            auto visualIt = json->find("visual");
            if (visualIt == json->end() || !visualIt->is_object()) continue;
            auto artIt = visualIt->find("art");
            if (artIt != visualIt->end() && artIt->is_string() && artIt->get<std::string>() == id) {
                references.push_back(AssetReference{"card", cardId, "visual.art"});
            }
            auto overridesIt = visualIt->find("overrides");
            if (overridesIt != visualIt->end() && overridesIt->is_object()) {
                for (const auto& [layerId, overrides] : overridesIt->items()) {
                    if (!overrides.is_object()) continue;
                    for (const char* key : {"asset", "font"}) {
                        auto value = overrides.find(key);
                        if (value == overrides.end() || !value->is_string() ||
                            value->get<std::string>() != id) {
                            continue;
                        }
                        references.push_back(AssetReference{
                            "card", cardId, "visual.overrides." + layerId + "." + key});
                    }
                }
            }
        }
    }
    if (error) {
        errors.emplace_back("read-error", "cannot scan cards directory: " + error.message(),
                            nlohmann::json{{"file", cardsDir.string()}});
    }

    const fs::path templatesDir = projectPath_ / "templates";
    error.clear();
    const fs::file_status templatesStatus = fs::symlink_status(templatesDir, error);
    if (templatesStatus.type() == fs::file_type::not_found ||
        error == std::errc::no_such_file_or_directory || error == std::errc::not_a_directory) {
        error.clear();
    } else if (!error && !fs::is_symlink(templatesStatus) &&
               fs::is_directory(templatesStatus)) {
        for (fs::directory_iterator it(templatesDir, error), end; !error && it != end;
             it.increment(error)) {
            std::error_code entryError;
            const fs::file_status status = fs::symlink_status(it->path(), entryError);
            if (entryError || !fs::is_regular_file(status) ||
                it->path().extension() != ".json") {
                if (!entryError && fs::is_symlink(status) &&
                    it->path().extension() == ".json") {
                    errors.emplace_back("symlink-not-allowed",
                                        "template files must not be symlinks",
                                        nlohmann::json{{"file", it->path().string()}});
                }
                continue;
            }
            auto json = readProjectJsonFile(projectPath_,
                                            fs::path("templates") / it->path().filename(),
                                            "template");
            if (!json.has_value()) {
                errors.insert(errors.end(), json.error().errors.begin(), json.error().errors.end());
                continue;
            }
            auto idIt = json->find("id");
            const std::string templateId = idIt != json->end() && idIt->is_string()
                                               ? idIt->get<std::string>()
                                               : it->path().stem().string();
            std::size_t before = references.size();
            collectTemplateReferences(*json, id, "", references);
            for (std::size_t index = before; index < references.size(); ++index) {
                references[index].id = templateId;
            }
        }
    }
    if (error) {
        errors.emplace_back("read-error", "cannot scan templates directory: " + error.message(),
                            nlohmann::json{{"file", templatesDir.string()}});
    }

    if (!errors.empty()) return std::unexpected(ApiError(std::move(errors)));
    std::sort(references.begin(), references.end(),
              [](const AssetReference& a, const AssetReference& b) {
                  if (a.kind != b.kind) return a.kind < b.kind;
                  if (a.id != b.id) return a.id < b.id;
                  return a.field < b.field;
              });
    references.erase(std::unique(references.begin(), references.end(),
                                 [](const AssetReference& a, const AssetReference& b) {
                                     return a.kind == b.kind && a.id == b.id && a.field == b.field;
                                 }),
                     references.end());
    return references;
}

Result<void> Client::deleteAsset(const std::string& id, bool force,
                                 const std::optional<std::string>& expectedEtag) {
    auto existing = findAssetView(projectPath_, id);
    if (!existing.has_value()) return std::unexpected(existing.error());
    if (expectedEtag.has_value() && *expectedEtag != existing->etag) {
        return std::unexpected(detail::versionMismatch(*expectedEtag, existing->etag));
    }

    auto references = assetReferences(id);
    if (!references.has_value()) return std::unexpected(references.error());
    if (!references->empty() && !force) {
        nlohmann::json refs = nlohmann::json::array();
        for (const auto& reference : *references)
            refs.push_back(reference.toJSON());
        return std::unexpected(
            ApiError::make("asset-in-use", "asset '" + id + "' is referenced by cards or templates",
                           nlohmann::json{{"id", id}, {"references", std::move(refs)}}));
    }

    // Remove the sidecar first: once it is gone the asset leaves the catalog,
    // so a failure removing the binary cannot leave an undeletable entry.
    std::error_code error;
    const bool removedMeta = fs::remove(existing->metaFile, error);
    if (error) {
        return std::unexpected(
            ApiError::make("delete-error", "cannot delete asset metadata: " + error.message(),
                           nlohmann::json{{"id", id}, {"file", existing->metaFile.string()}}));
    }
    error.clear();
    const bool removedFile = fs::remove(existing->filePath, error);
    if (error) {
        return std::unexpected(
            ApiError::make("delete-error", "cannot delete asset file: " + error.message(),
                           nlohmann::json{{"id", id}, {"file", existing->filePath.string()}}));
    }
    if (!removedFile && !removedMeta) {
        return std::unexpected(ApiError::make("asset-file-missing",
                                              "asset '" + id + "' has no files to delete",
                                              nlohmann::json{{"id", id}}));
    }
    removeThumbnailCache(projectPath_, id, existing->asset.contentHash);
    return {};
}

Result<AssetThumbnail> Client::thumbnail(const std::string& id, std::uint32_t maxSize) const {
    auto view = findAssetView(projectPath_, id);
    if (!view.has_value()) return std::unexpected(view.error());
    if (maxSize == 0) maxSize = kDefaultThumbnailSize;
    maxSize = std::clamp(maxSize, kMinThumbnailSize, kMaxThumbnailSize);
    return generateThumbnail(projectPath_, *view, maxSize);
}

nlohmann::json detail::assetFileSchema() {
    return nlohmann::json{
        {"$schema", "https://json-schema.org/draft/2020-12/schema"},
        {"$id", "https://voyabon.dev/schema/asset-meta.json"},
        {"title", "Voyabon asset metadata sidecar"},
        {"description",
         "Authoritative metadata for one imported asset. Binary content lives at 'file'; "
         "cards and templates reference assets by 'id'."},
        {"type", "object"},
        {"properties",
         {{"format_version", {{"type", "integer"}, {"minimum", 1}, {"maximum", 1}}},
          {"id",
           {{"type", "string"},
            {"minLength", 1},
            {"maxLength", 64},
            {"pattern", "^[a-z0-9._-]+$"}}},
          {"kind", {{"type", "string"}, {"enum", {"image", "font"}}}},
          {"file", {{"type", "string"}, {"pattern", "^assets/"}}},
          {"content_hash", {{"type", "string"}, {"pattern", "^0x[0-9a-f]{16}$"}}},
          {"bytes", {{"type", "integer"}, {"minimum", 1}}},
          {"image",
           {{"type", "object"},
            {"properties",
             {{"format", {{"type", "string"}}},
              {"width", {{"type", "integer"}, {"minimum", 1}}},
              {"height", {{"type", "integer"}, {"minimum", 1}}},
              {"channels", {{"type", "integer"}, {"minimum", 1}, {"maximum", 4}}}}},
            {"required", {"format", "width", "height", "channels"}}}},
          {"source", {{"type", "string"}}},
          {"license", {{"type", "string"}}},
          {"tags",
           {{"type", "array"},
            {"maxItems", kMaxTags},
            {"items", {{"type", "string"}, {"minLength", 1}, {"maxLength", kMaxTagLength}}}}}}},
        {"required", {"id", "kind", "file", "content_hash", "bytes", "tags"}}};
}

}  // namespace voyabon::api

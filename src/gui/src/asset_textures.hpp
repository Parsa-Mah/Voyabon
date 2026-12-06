// voyabon-gui - SDL texture cache for asset thumbnails and previews (EV-62).
#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>

struct SDL_Renderer;
struct SDL_Texture;

namespace voyabon::gui {

struct AssetTexture {
    SDL_Texture* texture = nullptr;
    int width = 0;
    int height = 0;

    explicit operator bool() const { return texture != nullptr; }
};

/// Loads PNG/JPEG/etc. through stb_image and uploads SDL textures on demand.
/// Invalidation uses the file's last-write time; generated thumbnails already
/// carry their asset hash in the filename.
class AssetTextureCache {
public:
    explicit AssetTextureCache(SDL_Renderer* renderer);
    ~AssetTextureCache();

    AssetTextureCache(const AssetTextureCache&) = delete;
    AssetTextureCache& operator=(const AssetTextureCache&) = delete;

    const AssetTexture* load(const std::filesystem::path& path);
    void clear();

private:
    struct Entry {
        AssetTexture texture;
        std::filesystem::file_time_type modified{};
    };

    SDL_Renderer* renderer_;
    std::unordered_map<std::string, Entry> entries_;
};

}  // namespace voyabon::gui

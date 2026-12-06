// voyabon-gui - SDL texture cache implementation (EV-62).
#include "asset_textures.hpp"

#include <system_error>

#include <SDL3/SDL.h>

#include "stb_image.h"

namespace voyabon::gui {

AssetTextureCache::AssetTextureCache(SDL_Renderer* renderer) : renderer_(renderer) {}

AssetTextureCache::~AssetTextureCache() {
    clear();
}

const AssetTexture* AssetTextureCache::load(const std::filesystem::path& path) {
    if (renderer_ == nullptr || path.empty()) return nullptr;

    std::error_code error;
    const auto modified = std::filesystem::last_write_time(path, error);
    if (error) return nullptr;

    const std::string key = path.string();
    auto found = entries_.find(key);
    if (found != entries_.end() && found->second.modified == modified) {
        return &found->second.texture;
    }
    if (found != entries_.end()) {
        SDL_DestroyTexture(found->second.texture.texture);
        entries_.erase(found);
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* pixels = stbi_load(path.string().c_str(), &width, &height, &channels, 4);
    if (pixels == nullptr || width <= 0 || height <= 0) {
        if (pixels != nullptr) stbi_image_free(pixels);
        return nullptr;
    }

    SDL_Texture* texture = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_STATIC, width, height);
    if (texture == nullptr || !SDL_UpdateTexture(texture, nullptr, pixels, width * 4)) {
        if (texture != nullptr) SDL_DestroyTexture(texture);
        stbi_image_free(pixels);
        return nullptr;
    }
    stbi_image_free(pixels);
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);

    Entry entry;
    entry.texture.texture = texture;
    entry.texture.width = width;
    entry.texture.height = height;
    entry.modified = modified;
    auto inserted = entries_.emplace(key, entry);
    return &inserted.first->second.texture;
}

void AssetTextureCache::clear() {
    for (auto& [key, entry] : entries_) {
        (void)key;
        SDL_DestroyTexture(entry.texture.texture);
    }
    entries_.clear();
}

}  // namespace voyabon::gui

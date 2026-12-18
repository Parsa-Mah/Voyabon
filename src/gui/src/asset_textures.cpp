// voyabon-gui - GPU texture cache implementation (EV-62, M8.3).
#include "asset_textures.hpp"

#include <system_error>

#include "stb_image.h"

namespace voyabon::gui {

AssetTextureCache::AssetTextureCache(render2d::GpuDevice* device) : device_(device) {}

AssetTextureCache::~AssetTextureCache() {
    clear();
}

const AssetTexture* AssetTextureCache::load(const std::filesystem::path& path) {
    if (device_ == nullptr || path.empty()) return nullptr;

    std::error_code error;
    const auto modified = std::filesystem::last_write_time(path, error);
    if (error) return nullptr;

    const std::string key = path.string();
    auto found = entries_.find(key);
    if (found != entries_.end() && found->second.modified == modified) {
        return &found->second.texture;
    }
    if (found != entries_.end()) {
        device_->destroyTexture(found->second.texture.handle);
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

    render2d::TextureDesc desc;
    desc.width = static_cast<std::uint32_t>(width);
    desc.height = static_cast<std::uint32_t>(height);
    desc.format = render2d::TextureFormat::RGBA8;
    desc.usage = render2d::TextureUsage::Sampled;
    const render2d::TextureHandle handle = device_->createTexture(desc, pixels);
    stbi_image_free(pixels);
    if (!handle.valid()) return nullptr;

    Entry entry;
    entry.texture.handle = handle;
    entry.texture.nativeId = device_->nativeTextureId(handle);
    entry.texture.width = width;
    entry.texture.height = height;
    entry.modified = modified;
    auto inserted = entries_.emplace(key, entry);
    return &inserted.first->second.texture;
}

void AssetTextureCache::clear() {
    if (device_ != nullptr) {
        for (auto& [key, entry] : entries_) {
            (void)key;
            device_->destroyTexture(entry.texture.handle);
        }
    }
    entries_.clear();
}

}  // namespace voyabon::gui

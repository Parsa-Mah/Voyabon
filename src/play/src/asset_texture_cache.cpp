#include "voyabon/play_scene.hpp"

#include <system_error>
#include <utility>

#include "stb_image.h"

namespace voyabon::play {

ImageTextureCache::ImageTextureCache(render2d::GpuDevice& device) : device_(device) {}

ImageTextureCache::~ImageTextureCache() {
    clear();
}

const ImageTexture* ImageTextureCache::load(const std::filesystem::path& path) {
    lastError_.clear();
    if (path.empty()) {
        lastError_ = "empty image path";
        return nullptr;
    }

    std::error_code error;
    const auto modified = std::filesystem::last_write_time(path, error);
    if (error) {
        lastError_ = "image file is unavailable: " + path.string();
        return nullptr;
    }

    const std::string key = path.string();
    auto found = entries_.find(key);
    if (found != entries_.end() && found->second.modified == modified) {
        return &found->second.texture;
    }
    if (found != entries_.end()) {
        if (found->second.texture.handle.valid()) {
            device_.destroyTexture(found->second.texture.handle);
        }
        entries_.erase(found);
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* pixels = stbi_load(path.string().c_str(), &width, &height, &channels, 4);
    if (pixels == nullptr || width <= 0 || height <= 0) {
        if (pixels != nullptr) {
            stbi_image_free(pixels);
        }
        lastError_ = "cannot decode image: " + path.string();
        return nullptr;
    }

    render2d::TextureDesc desc;
    desc.width = static_cast<std::uint32_t>(width);
    desc.height = static_cast<std::uint32_t>(height);
    desc.format = render2d::TextureFormat::RGBA8;
    desc.usage = render2d::TextureUsage::Sampled;
    const render2d::TextureHandle handle = device_.createTexture(desc, pixels);
    stbi_image_free(pixels);
    if (!handle.valid()) {
        lastError_ = "GPU texture upload failed: " + path.string();
        return nullptr;
    }

    Entry entry;
    entry.texture.handle = handle;
    entry.texture.width = desc.width;
    entry.texture.height = desc.height;
    entry.modified = modified;
    auto inserted = entries_.emplace(key, entry);
    return &inserted.first->second.texture;
}

void ImageTextureCache::clear() {
    for (auto& [key, entry] : entries_) {
        (void)key;
        if (entry.texture.handle.valid()) {
            device_.destroyTexture(entry.texture.handle);
        }
    }
    entries_.clear();
}

}  // namespace voyabon::play

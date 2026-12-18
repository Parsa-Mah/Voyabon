// voyabon-gui - GPU texture cache for asset thumbnails and previews (EV-62, M8.3).
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>

#include "voyabon/render2d/gpu_device.hpp"

namespace voyabon::gui {

struct AssetTexture {
    render2d::TextureHandle handle;
    std::uintptr_t nativeId = 0;  // backend-native id (SDL_GPUTexture* for ImGui)
    int width = 0;
    int height = 0;

    explicit operator bool() const { return handle.valid(); }
};

/// Loads PNG/JPEG/etc. through stb_image and uploads textures through the
/// supplied GpuDevice on demand. The cache is device-agnostic (headless tests
/// use NullDevice); the SDL_GPU backend provides nativeTextureId() values for
/// ImGui::Image. Invalidation uses the file's last-write time; generated
/// thumbnails already carry their asset hash in the filename. A null device
/// makes load() return nullptr so headless tests can still construct panels.
class AssetTextureCache {
public:
    explicit AssetTextureCache(render2d::GpuDevice* device);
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

    render2d::GpuDevice* device_;
    std::unordered_map<std::string, Entry> entries_;
};

}  // namespace voyabon::gui

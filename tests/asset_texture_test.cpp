// voyabon-gui - headless GPU texture cache tests (EV-62, M8.3).
#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <vector>

#include "asset_textures.hpp"
#include "stb_image_write.h"
#include "voyabon/render2d/null_device.hpp"

namespace {

namespace fs = std::filesystem;

static int testCounter = 0;

fs::path uniqueRootDir(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-asset-textures-" + std::to_string(++testCounter) + "-" + tag);
}

bool writePng(const fs::path& path, int width, int height, std::uint8_t seed) {
    fs::create_directories(path.parent_path());
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4, 0);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t index = (static_cast<std::size_t>(y) * width + x) * 4;
            pixels[index + 0] = static_cast<unsigned char>(seed + x * 8);
            pixels[index + 1] = static_cast<unsigned char>(seed + y * 8);
            pixels[index + 2] = 0x60;
            pixels[index + 3] = 0xFF;
        }
    }
    return stbi_write_png(path.string().c_str(), width, height, 4, pixels.data(), width * 4) != 0;
}

}  // namespace

TEST(AssetTextures, LoadsCachesAndClearsPng) {
    const auto root = uniqueRootDir("load");
    const auto image = root / "art.png";
    ASSERT_TRUE(writePng(image, 7, 3, 1));

    voyabon::render2d::NullDevice device;
    {
        voyabon::gui::AssetTextureCache cache(&device);
        const voyabon::gui::AssetTexture* first = cache.load(image);
        ASSERT_NE(first, nullptr);
        EXPECT_TRUE(*first);
        EXPECT_TRUE(first->handle.valid());
        EXPECT_EQ(first->nativeId, 0u);  // NullDevice has no native texture id
        EXPECT_EQ(first->width, 7);
        EXPECT_EQ(first->height, 3);
        EXPECT_EQ(device.liveTextureCount(), 1u);

        const voyabon::gui::AssetTexture* again = cache.load(image);
        EXPECT_EQ(again, first);
        const auto firstHandle = first->handle;

        // Changed file timestamp invalidates the entry and re-uploads.
        ASSERT_TRUE(writePng(image, 4, 4, 2));
        std::error_code timeError;
        fs::last_write_time(image, fs::last_write_time(image, timeError) + std::chrono::seconds(2),
                            timeError);
        ASSERT_FALSE(timeError);
        const voyabon::gui::AssetTexture* changed = cache.load(image);
        ASSERT_NE(changed, nullptr);
        EXPECT_NE(changed->handle.id, firstHandle.id);
        EXPECT_EQ(changed->width, 4);
        EXPECT_EQ(changed->height, 4);
        EXPECT_EQ(device.liveTextureCount(), 1u);

        cache.clear();
        EXPECT_EQ(device.liveTextureCount(), 0u);
        EXPECT_EQ(cache.load(root / "missing.png"), nullptr);
        const voyabon::gui::AssetTexture* reloaded = cache.load(image);
        ASSERT_NE(reloaded, nullptr);
        EXPECT_EQ(reloaded->width, 4);
        EXPECT_EQ(reloaded->height, 4);
        EXPECT_EQ(device.liveTextureCount(), 1u);
    }
    EXPECT_EQ(device.liveTextureCount(), 0u);

    // A null device keeps headless panel tests working without a GPU.
    voyabon::gui::AssetTextureCache headless(nullptr);
    EXPECT_EQ(headless.load(image), nullptr);
    headless.clear();

    fs::remove_all(root);
}

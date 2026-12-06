// voyabon-gui - headless SDL texture cache tests (EV-62).
#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <vector>

#include <SDL3/SDL.h>

#include "asset_textures.hpp"
#include "stb_image_write.h"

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

TEST(AssetTextures, LoadsAndCachesPng) {
    const auto root = uniqueRootDir("load");
    const auto image = root / "art.png";
    ASSERT_TRUE(writePng(image, 7, 3, 1));

    SDL_Surface* surface = SDL_CreateSurface(32, 32, SDL_PIXELFORMAT_RGBA32);
    ASSERT_NE(surface, nullptr) << SDL_GetError();
    SDL_Renderer* renderer = SDL_CreateSoftwareRenderer(surface);
    ASSERT_NE(renderer, nullptr) << SDL_GetError();

    {
        voyabon::gui::AssetTextureCache cache(renderer);
        const voyabon::gui::AssetTexture* first = cache.load(image);
        ASSERT_NE(first, nullptr);
        EXPECT_TRUE(*first);
        EXPECT_EQ(first->width, 7);
        EXPECT_EQ(first->height, 3);

        const voyabon::gui::AssetTexture* again = cache.load(image);
        EXPECT_EQ(again, first);

        cache.clear();
        EXPECT_EQ(cache.load(root / "missing.png"), nullptr);
        const voyabon::gui::AssetTexture* reloaded = cache.load(image);
        ASSERT_NE(reloaded, nullptr);
        EXPECT_EQ(reloaded->width, 7);
        EXPECT_EQ(reloaded->height, 3);
    }

    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    fs::remove_all(root);
}

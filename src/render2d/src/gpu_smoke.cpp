// Voyabon render2d - M8.2 Section D/F / M8.4 headless SDL_GPU smoke and budget check.
//
// Renders deterministic test scenes through the real SDL_GPU backend and
// Renderer2D into offscreen RGBA8 targets, downloads the pixels, and checks
// sprites, atlas seam/bleed boundaries, bitmap text, integer scaling,
// centered letterbox/pillarbox bars, and M8.4 paper-tier materials/lights
// (masked cutout, translucent blend, point/global forward lights, normal-map
// directional response, ambient fallback, and the Low quality tier). No window
// is created for the default smoke, so it runs on lavapipe/llvmpipe in CI and
// on any Vulkan/D3D12/Metal device.
//
// Usage:
//   voyabon-render2d-gpu-smoke [--expect-format spirv|dxbc|dxil|msl]
//                              [--swapchain] [--benchmark]
//
// --expect-format fails unless the device selected that committed shader
// format (used by the Windows DXBC and macOS MSL CI smoke steps).
// --swapchain additionally creates a hidden SDL window and renders the same
// scene through the real swapchain path (needs a display, not run in the
// default headless gate). --benchmark additionally renders deterministic
// 1,000/2,000-sprite scenes, enforces the draw-call budgets (<20 typical,
// <50 worst case), and prints local frame-time measurements without asserting
// a frame rate (software rasterizers validate correctness only).
//
// Exit code 0 on success, 1 on failure, 2 on bad arguments. The headless ctest
// gate does not run this executable unless VOYABON_RENDER2D_GPU_TESTS=ON is
// configured.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "voyabon/render2d/composite_layout.hpp"
#include "voyabon/render2d/draw_list.hpp"
#include "voyabon/render2d/font.hpp"
#include "voyabon/render2d/paper.hpp"
#include "voyabon/render2d/renderer.hpp"
#include "voyabon/render2d/sdlgpu_device.hpp"

namespace {

using namespace voyabon::render2d;

constexpr std::uint32_t kVirtualWidth = 32;
constexpr std::uint32_t kVirtualHeight = 20;
constexpr std::uint32_t kScale = 3;
const Color kClear = Color::rgba(0, 0, 64, 255);
const Color kLetterbox = Color::rgba(0, 0, 0, 255);
const Color kRed = Color::rgba(255, 0, 0, 255);
const Color kGreen = Color::rgba(0, 255, 0, 255);
const Color kYellow = Color::rgba(255, 255, 0, 255);
const Color kWhite = Color::rgba(255, 255, 255, 255);
const Color kBlack = Color::rgba(0, 0, 0, 255);
const Color kMagenta = Color::rgba(255, 0, 255, 255);
const Color kAdditiveOverClear = Color::rgba(255, 0, 64, 255);

struct Pixel {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 0;
};

Pixel pixelAt(const std::vector<std::uint8_t>& pixels, std::uint32_t width, int x, int y) {
    const std::size_t offset = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                                static_cast<std::size_t>(x)) *
                               4U;
    return Pixel{pixels[offset + 0U], pixels[offset + 1U], pixels[offset + 2U],
                 pixels[offset + 3U]};
}

bool closeColor(Pixel pixel, Color color, int tolerance = 1) {
    const auto close = [tolerance](std::uint8_t actual, std::uint8_t expected) {
        return std::abs(static_cast<int>(actual) - static_cast<int>(expected)) <= tolerance;
    };
    return close(pixel.r, color.r) && close(pixel.g, color.g) && close(pixel.b, color.b) &&
           close(pixel.a, color.a);
}

std::string colorString(Pixel pixel) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%u,%u,%u,%u", static_cast<unsigned>(pixel.r),
                  static_cast<unsigned>(pixel.g), static_cast<unsigned>(pixel.b),
                  static_cast<unsigned>(pixel.a));
    return buffer;
}

void expectPixel(const std::vector<std::uint8_t>& pixels, std::uint32_t width,
                 const std::string& label, int x, int y, Color expected,
                 std::vector<std::string>& failures, int tolerance = 1) {
    const Pixel actual = pixelAt(pixels, width, x, y);
    if (!closeColor(actual, expected, tolerance)) {
        char buffer[256];
        std::snprintf(buffer, sizeof(buffer), "%s at (%d,%d): expected %u,%u,%u,%u, got %s",
                      label.c_str(), x, y, static_cast<unsigned>(expected.r),
                      static_cast<unsigned>(expected.g), static_cast<unsigned>(expected.b),
                      static_cast<unsigned>(expected.a), colorString(actual).c_str());
        failures.emplace_back(buffer);
    }
}

void expectBrightnessAtLeast(const std::vector<std::uint8_t>& pixels, std::uint32_t width,
                             const std::string& label, int x, int y, int minimum,
                             std::vector<std::string>& failures) {
    const Pixel actual = pixelAt(pixels, width, x, y);
    const int brightest = std::max({actual.r, actual.g, actual.b});
    if (brightest < minimum) {
        char buffer[256];
        std::snprintf(buffer, sizeof(buffer), "%s at (%d,%d): expected brightness >= %d, got %s",
                      label.c_str(), x, y, minimum, colorString(actual).c_str());
        failures.emplace_back(buffer);
    }
}

std::uint64_t hashPixels(const std::vector<std::uint8_t>& pixels) {
    std::uint64_t hash = 14695981039346656037ull;
    for (std::uint8_t byte : pixels) {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    return hash;
}

struct Options {
    std::string expectFormat;
    bool swapchain = false;
    bool benchmark = false;
};

void printUsage() {
    std::printf(
        "voyabon-render2d-gpu-smoke - M8.2 SDL_GPU scene smoke\n"
        "Usage: voyabon-render2d-gpu-smoke [options]\n"
        "  --expect-format F  Require selected shader format spirv|dxbc|dxil|msl\n"
        "  --swapchain        Also validate the window swapchain path (needs a display)\n"
        "  --benchmark        Also measure 1,000/2,000-sprite scenes and draw-call budgets\n"
        "  --help             Show this help\n");
}

bool validFormatName(const std::string& format) {
    return format == "spirv" || format == "dxbc" || format == "dxil" || format == "msl";
}

Camera2D makeCamera() {
    Camera2D camera;
    camera.position = {static_cast<float>(kVirtualWidth) * 0.5f,
                       static_cast<float>(kVirtualHeight) * 0.5f};
    camera.viewport = {static_cast<float>(kVirtualWidth), static_cast<float>(kVirtualHeight)};
    camera.zoom = 1.0f;
    camera.pixelPerfect = true;
    return camera;
}

std::vector<std::uint8_t> makeAtlasPixels() {
    constexpr std::uint32_t kAtlasSize = 4;
    std::vector<std::uint8_t> pixels(kAtlasSize * kAtlasSize * 4U);
    for (std::uint32_t y = 0; y < kAtlasSize; ++y) {
        for (std::uint32_t x = 0; x < kAtlasSize; ++x) {
            const Color color = (y < 2) ? (x < 2 ? kRed : kGreen) : Color::rgba(0, 0, 255, 255);
            const std::size_t offset = (static_cast<std::size_t>(y) * kAtlasSize + x) * 4U;
            pixels[offset + 0U] = color.r;
            pixels[offset + 1U] = color.g;
            pixels[offset + 2U] = color.b;
            pixels[offset + 3U] = color.a;
        }
    }
    return pixels;
}

void buildScene(DrawList& list, TextureHandle atlas) {
    list.setCamera(makeCamera());
    list.reserve(6);

    SpriteDraw red;
    red.texture = atlas;
    red.source = {0.0f, 0.0f, 2.0f, 2.0f};
    red.textureSize = {4.0f, 4.0f};
    red.destination = {0.0f, 0.0f, 6.0f, 4.0f};
    red.origin = {0.0f, 0.0f};
    red.tint = kWhite;
    list.addSprite(red);

    SpriteDraw green = red;
    green.source = {2.0f, 0.0f, 2.0f, 2.0f};
    green.destination = {6.0f, 0.0f, 6.0f, 4.0f};
    list.addSprite(green);

    QuadDraw quad;
    quad.rect = {0.0f, 4.0f, 8.0f, 4.0f};
    quad.color = kYellow;
    list.addQuad(quad);

    TextDraw text;
    text.font = kEmbeddedPixelFont;
    text.text = "A";
    text.position = {16.0f, 0.0f};
    text.color = kWhite;
    text.scale = 1.0f;
    list.addText(text);

    // Distinct blend modes exercise the cached sprite pipelines per blend.
    QuadDraw additive;
    additive.rect = {24.0f, 12.0f, 4.0f, 4.0f};
    additive.color = kRed;
    additive.blend = BlendMode::Additive;
    list.addQuad(additive);

    QuadDraw opaque;
    opaque.rect = {24.0f, 4.0f, 4.0f, 4.0f};
    opaque.color = kMagenta;
    opaque.blend = BlendMode::Opaque;
    list.addQuad(opaque);
}

void checkScenePixels(const std::vector<std::uint8_t>& pixels, std::uint32_t outputWidth,
                      const CompositeLayout& layout, const std::vector<std::string>& labels,
                      std::vector<std::string>& failures) {
    const int originX = static_cast<int>(layout.viewport.x);
    const int originY = static_cast<int>(layout.viewport.y);
    const auto outputX = [&](int virtualX) {
        return originX + virtualX * static_cast<int>(kScale) + static_cast<int>(kScale / 2U);
    };
    const auto outputY = [&](int virtualY) {
        return originY + virtualY * static_cast<int>(kScale) + static_cast<int>(kScale / 2U);
    };
    const std::string& name = labels[0];

    // Clear background and sprites with a crisp atlas seam between x=5 and x=6.
    expectPixel(pixels, outputWidth, name + " clear", outputX(30), outputY(15), kClear, failures);
    expectPixel(pixels, outputWidth, name + " red sprite", outputX(2), outputY(2), kRed, failures);
    expectPixel(pixels, outputWidth, name + " red seam", outputX(5), outputY(2), kRed, failures);
    expectPixel(pixels, outputWidth, name + " green seam", outputX(6), outputY(2), kGreen,
                failures);
    expectPixel(pixels, outputWidth, name + " green sprite", outputX(11), outputY(2), kGreen,
                failures);
    expectPixel(pixels, outputWidth, name + " snipped after sprites", outputX(12), outputY(0),
                kClear, failures);

    // Untextured quad uses the 1x1 white fallback texture and yellow tint.
    expectPixel(pixels, outputWidth, name + " quad", outputX(1), outputY(4), kYellow, failures);
    expectPixel(pixels, outputWidth, name + " quad edge", outputX(7), outputY(7), kYellow,
                failures);
    expectPixel(pixels, outputWidth, name + " quad outside", outputX(8), outputY(4), kClear,
                failures);

    // Additive and opaque blend pipelines.
    expectPixel(pixels, outputWidth, name + " additive quad", outputX(25), outputY(13),
                kAdditiveOverClear, failures, 1);
    expectPixel(pixels, outputWidth, name + " opaque quad", outputX(25), outputY(5), kMagenta,
                failures);

    // Text is checked pixel-by-pixel against the embedded font atlas at scale 3.
    const BitmapFont& font = embeddedPixelFont();
    const std::vector<std::uint8_t>& atlasPixels = embeddedPixelFontAtlasPixels();
    const Glyph glyph = font.glyph('A');
    int visibleGlyphPixels = 0;
    for (int dy = 0; dy < static_cast<int>(glyph.source.height); ++dy) {
        for (int dx = 0; dx < static_cast<int>(glyph.source.width); ++dx) {
            const int atlasX = static_cast<int>(glyph.source.x) + dx;
            const int atlasY = static_cast<int>(glyph.source.y) + dy;
            const std::size_t atlasOffset = (static_cast<std::size_t>(atlasY) * font.atlasWidth +
                                             static_cast<std::size_t>(atlasX)) *
                                            4U;
            const std::uint8_t alpha = atlasPixels[atlasOffset + 3U];
            if (glyph.visible && alpha >= 128U) {
                ++visibleGlyphPixels;
            }
            const Color expected = (glyph.visible && alpha >= 128U) ? kWhite : kClear;
            expectPixel(pixels, outputWidth,
                        name + " glyph(" + std::to_string(dx) + "," + std::to_string(dy) + ")",
                        outputX(16 + dx), outputY(dy), expected, failures, 1);
        }
    }
    if (visibleGlyphPixels == 0) {
        failures.push_back(name + " glyph 'A' has no visible pixels");
    }
}

std::vector<std::uint8_t> makeSolidPixels(std::uint32_t width, std::uint32_t height, Color color) {
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4U);
    for (std::size_t offset = 0; offset < pixels.size(); offset += 4U) {
        pixels[offset + 0U] = color.r;
        pixels[offset + 1U] = color.g;
        pixels[offset + 2U] = color.b;
        pixels[offset + 3U] = color.a;
    }
    return pixels;
}

std::vector<std::uint8_t> makeMaskedPixels() {
    constexpr std::uint32_t kSize = 4;
    std::vector<std::uint8_t> pixels(kSize * kSize * 4U, 255U);
    // Column 2 is below the 0.5 cutout cutoff; the other columns are opaque.
    for (std::uint32_t y = 0; y < kSize; ++y) {
        const std::size_t offset = (static_cast<std::size_t>(y) * kSize + 2U) * 4U;
        pixels[offset + 3U] = 64U;
    }
    return pixels;
}

Camera2D makePaperCamera() {
    Camera2D camera;
    camera.position = {16.0f, 10.0f};
    camera.viewport = {32.0f, 20.0f};
    camera.zoom = 1.0f;
    camera.pixelPerfect = true;
    return camera;
}

SpriteDraw makePaperSprite(TextureHandle albedo, Rect destination, Rect source = {}) {
    SpriteDraw sprite;
    sprite.texture = albedo;
    sprite.textureSize = {4.0f, 4.0f};
    sprite.source = source;
    sprite.destination = destination;
    sprite.origin = {0.0f, 0.0f};
    sprite.material = MaterialId::Lit;
    sprite.blend = BlendMode::Opaque;
    return sprite;
}

void runPaperSmoke(SdlGpuDevice& device, std::vector<std::string>& failures) {
    const std::size_t failuresBefore = failures.size();
    const std::vector<std::uint8_t> maskedPixels = makeMaskedPixels();
    const std::vector<std::uint8_t> whitePixels = makeSolidPixels(4, 4, kWhite);
    const std::vector<std::uint8_t> rightNormalPixels =
        makeSolidPixels(4, 4, Color::rgba(255, 128, 128, 255));

    const auto createSampled = [&](const std::vector<std::uint8_t>& pixels,
                                   const std::string& label) {
        TextureDesc desc;
        desc.width = 4;
        desc.height = 4;
        desc.format = TextureFormat::RGBA8;
        desc.usage = TextureUsage::Sampled;
        const TextureHandle handle = device.createTexture(desc, pixels.data());
        if (!handle.valid()) {
            failures.push_back("paper: create " + label + " failed: " + device.lastError());
        }
        return handle;
    };
    const TextureHandle maskedAlbedo = createSampled(maskedPixels, "masked albedo");
    const TextureHandle whiteAlbedo = createSampled(whitePixels, "white albedo");
    const TextureHandle rightNormal = createSampled(rightNormalPixels, "right normal");
    if (!maskedAlbedo.valid() || !whiteAlbedo.valid() || !rightNormal.valid()) {
        if (maskedAlbedo.valid()) {
            device.destroyTexture(maskedAlbedo);
        }
        if (whiteAlbedo.valid()) {
            device.destroyTexture(whiteAlbedo);
        }
        if (rightNormal.valid()) {
            device.destroyTexture(rightNormal);
        }
        std::printf("gpu.paper.ok=false\n");
        return;
    }

    Renderer2D renderer(device);
    const auto renderAndDownload = [&](const DrawList& list, const RenderOptions& options,
                                       const std::string& label,
                                       std::vector<std::uint8_t>& pixels) {
        TextureDesc outputDesc;
        outputDesc.width = 32;
        outputDesc.height = 20;
        outputDesc.format = TextureFormat::RGBA8;
        outputDesc.usage = TextureUsage::SampledRenderTarget;
        const TextureHandle output = device.createTexture(outputDesc, nullptr);
        RenderStats stats;
        if (!output.valid()) {
            failures.push_back("paper " + label + ": create output failed: " + device.lastError());
            return stats;
        }
        stats = renderer.render(list, list.camera(), FrameDesc{32, 20, output}, options);
        if (!device.ok()) {
            failures.push_back("paper " + label + ": render failed: " + device.lastError());
        }
        std::string downloadError;
        if (!device.downloadTexture(output, pixels, &downloadError)) {
            failures.push_back("paper " + label + ": download failed: " + downloadError);
        }
        device.destroyTexture(output);
        return stats;
    };

    // Paper scene A: masked cutout, translucent blend, point-light falloff,
    // and normal-mapped directional response (normal maps point +x).
    DrawList paperA;
    paperA.setCamera(makePaperCamera());
    SpriteDraw maskedSolid =
        makePaperSprite(maskedAlbedo, {0.0f, 0.0f, 2.0f, 2.0f}, {0.0f, 0.0f, 2.0f, 4.0f});
    maskedSolid.material = MaterialId::Masked;
    paperA.addSprite(maskedSolid);
    SpriteDraw maskedLow =
        makePaperSprite(maskedAlbedo, {2.0f, 0.0f, 2.0f, 2.0f}, {2.0f, 0.0f, 1.0f, 4.0f});
    maskedLow.material = MaterialId::Masked;
    paperA.addSprite(maskedLow);
    SpriteDraw maskedHigh =
        makePaperSprite(maskedAlbedo, {4.0f, 0.0f, 2.0f, 2.0f}, {3.0f, 0.0f, 1.0f, 4.0f});
    maskedHigh.material = MaterialId::Masked;
    paperA.addSprite(maskedHigh);

    QuadDraw translucent;
    translucent.rect = {6.0f, 0.0f, 2.0f, 2.0f};
    translucent.color = Color::rgba(255, 255, 255, 128);
    translucent.material = MaterialId::Translucent;
    translucent.blend = BlendMode::Alpha;
    paperA.addQuad(translucent);

    // Flat-normal lit sprite under a point light at (2, 6), radius 2.
    paperA.addSprite(
        makePaperSprite(whiteAlbedo, {0.0f, 4.0f, 4.0f, 4.0f}, {0.0f, 0.0f, 4.0f, 4.0f}));
    // Normal-mapped sprites on opposite sides of a light at (12, 6):
    // B (left) faces the light, C (right) faces away from it.
    SpriteDraw litRight =
        makePaperSprite(whiteAlbedo, {8.0f, 4.0f, 4.0f, 4.0f}, {0.0f, 0.0f, 4.0f, 4.0f});
    litRight.normalTexture = rightNormal;
    paperA.addSprite(litRight);
    SpriteDraw litAway = litRight;
    litAway.destination = {12.0f, 4.0f, 4.0f, 4.0f};
    paperA.addSprite(litAway);

    paperA.addLight({LightKind::Point, {2.0f, 6.0f}, 2.0f, kWhite, 1.0f});
    paperA.addLight({LightKind::Point, {12.0f, 6.0f}, 4.0f, kWhite, 1.0f});

    RenderOptions mediumOptions;
    mediumOptions.clearColor = kClear;
    mediumOptions.letterboxColor = kLetterbox;
    mediumOptions.lighting.qualityTier = QualityTier::Medium;
    mediumOptions.lighting.ambientColor = kBlack;
    std::vector<std::uint8_t> mediumPixels;
    const RenderStats mediumStats =
        renderAndDownload(paperA, mediumOptions, "medium", mediumPixels);
    if (mediumStats.lighting.inputLightCount != 2U || mediumStats.lighting.activeLightCount != 2U ||
        mediumStats.lighting.droppedLightCount != 0U ||
        mediumStats.lighting.ignoredLightCount != 0U ||
        !mediumStats.lighting.forwardLightingEnabled) {
        failures.push_back("paper medium: unexpected lighting stats");
    }
    if (!mediumPixels.empty()) {
        expectPixel(mediumPixels, 32, "paper masked solid", 0, 0, kWhite, failures);
        expectPixel(mediumPixels, 32, "paper masked low alpha", 2, 0, kClear, failures);
        expectPixel(mediumPixels, 32, "paper masked high alpha", 4, 0, kWhite, failures);
        expectPixel(mediumPixels, 32, "paper translucent", 6, 0, Color::rgba(128, 128, 160, 255),
                    failures, 2);
        expectBrightnessAtLeast(mediumPixels, 32, "paper point light inside", 2, 6, 30, failures);
        expectPixel(mediumPixels, 32, "paper point light outside", 0, 4, kBlack, failures, 1);
        expectBrightnessAtLeast(mediumPixels, 32, "paper normal facing light", 10, 6, 30, failures);
        expectPixel(mediumPixels, 32, "paper normal facing away", 14, 6, kBlack, failures, 1);
    }

    // Low tier disables forward lighting; masked/translucent behavior stays.
    RenderOptions lowOptions = mediumOptions;
    lowOptions.lighting.qualityTier = QualityTier::Low;
    std::vector<std::uint8_t> lowPixels;
    const RenderStats lowStats = renderAndDownload(paperA, lowOptions, "low", lowPixels);
    if (lowStats.lighting.activeLightCount != 0U || lowStats.lighting.droppedLightCount != 2U ||
        lowStats.lighting.forwardLightingEnabled) {
        failures.push_back("paper low: unexpected lighting stats");
    }
    if (!lowPixels.empty()) {
        expectPixel(lowPixels, 32, "paper low masked solid", 0, 0, kWhite, failures);
        expectPixel(lowPixels, 32, "paper low masked discard", 2, 0, kClear, failures);
        expectPixel(lowPixels, 32, "paper low translucent", 6, 0, Color::rgba(128, 128, 160, 255),
                    failures, 2);
        expectPixel(lowPixels, 32, "paper low point off", 2, 6, kBlack, failures, 1);
        expectPixel(lowPixels, 32, "paper low normal off", 10, 6, kBlack, failures, 1);
    }

    // Paper scene B: global light adds uniformly; Low tier falls back to ambient.
    DrawList paperB;
    paperB.setCamera(makePaperCamera());
    paperB.addSprite(
        makePaperSprite(whiteAlbedo, {0.0f, 0.0f, 4.0f, 4.0f}, {0.0f, 0.0f, 4.0f, 4.0f}));
    paperB.addLight({LightKind::Global, {0.0f, 0.0f}, 0.0f, kGreen, 1.0f});
    std::vector<std::uint8_t> globalPixels;
    const RenderStats globalStats =
        renderAndDownload(paperB, mediumOptions, "global", globalPixels);
    if (globalStats.lighting.activeLightCount != 1U ||
        !globalStats.lighting.forwardLightingEnabled) {
        failures.push_back("paper global: unexpected lighting stats");
    }
    if (!globalPixels.empty()) {
        expectPixel(globalPixels, 32, "paper global light", 2, 2, kGreen, failures, 1);
    }
    RenderOptions ambientOptions = lowOptions;
    ambientOptions.lighting.ambientColor = Color::rgba(32, 64, 96, 255);
    std::vector<std::uint8_t> ambientPixels;
    renderAndDownload(paperB, ambientOptions, "ambient", ambientPixels);
    if (!ambientPixels.empty()) {
        expectPixel(ambientPixels, 32, "paper ambient only", 2, 2, Color::rgba(32, 64, 96, 255),
                    failures, 1);
    }

    device.destroyTexture(maskedAlbedo);
    device.destroyTexture(whiteAlbedo);
    device.destroyTexture(rightNormal);
    std::printf("gpu.paper.ok=%s\n", failures.size() == failuresBefore ? "true" : "false");
    if (failures.size() == failuresBefore && !mediumPixels.empty()) {
        std::printf("gpu.paper.hash=%016llx\n",
                    static_cast<unsigned long long>(hashPixels(mediumPixels)));
    }
}

bool runScene(SdlGpuDevice& device, Renderer2D& renderer, DrawList& list, std::uint32_t outputWidth,
              std::uint32_t outputHeight, const std::string& label,
              std::vector<std::string>& failures) {
    TextureDesc outputDesc;
    outputDesc.width = outputWidth;
    outputDesc.height = outputHeight;
    outputDesc.format = TextureFormat::RGBA8;
    outputDesc.usage = TextureUsage::SampledRenderTarget;
    const TextureHandle output = device.createTexture(outputDesc, nullptr);
    if (!output.valid()) {
        failures.push_back(label + ": create output texture failed: " + device.lastError());
        return false;
    }

    RenderOptions options;
    options.clearColor = kClear;
    options.letterboxColor = kLetterbox;
    const FrameDesc frame{outputWidth, outputHeight, output};
    const RenderStats stats = renderer.render(list, list.camera(), frame, options);
    if (!device.ok()) {
        failures.push_back(label + ": render failed: " + device.lastError());
        device.destroyTexture(output);
        return false;
    }
    if (!stats.composite.valid() || !stats.composite.integerScale || stats.composite.downscaled) {
        failures.push_back(label + ": expected a valid integer composite layout");
    }
    if (stats.composite.outputWidth != outputWidth ||
        stats.composite.outputHeight != outputHeight) {
        failures.push_back(label + ": composite output size mismatch");
    }
    if (stats.composite.scale != static_cast<float>(kScale)) {
        failures.push_back(label + ": expected integer scale 3");
    }
    if (stats.drawCalls != 5U) {
        failures.push_back(label + ": expected 5 batches (sprites/quad/text/blends), got " +
                           std::to_string(stats.drawCalls));
    }

    std::vector<std::uint8_t> pixels;
    std::string downloadError;
    if (!device.downloadTexture(output, pixels, &downloadError)) {
        failures.push_back(label + ": download failed: " + downloadError);
        device.destroyTexture(output);
        return false;
    }
    const CompositeLayout layout =
        computeCompositeLayout(outputWidth, outputHeight, kVirtualWidth, kVirtualHeight);
    checkScenePixels(pixels, outputWidth, layout, {label}, failures);

    // Letterbox/pillarbox bars are exactly the letterbox clear color.
    const int left = static_cast<int>(layout.viewport.x);
    const int top = static_cast<int>(layout.viewport.y);
    const int right = static_cast<int>(layout.viewport.right());
    const int bottom = static_cast<int>(layout.viewport.bottom());
    for (int y = 0; y < static_cast<int>(outputHeight); ++y) {
        if (left > 0) {
            expectPixel(pixels, outputWidth, label + " left bar", 0, y, kLetterbox, failures, 0);
            expectPixel(pixels, outputWidth, label + " left bar edge", left - 1, y, kLetterbox,
                        failures, 0);
        }
        if (right < static_cast<int>(outputWidth)) {
            expectPixel(pixels, outputWidth, label + " right bar", right, y, kLetterbox, failures,
                        0);
            expectPixel(pixels, outputWidth, label + " right bar end",
                        static_cast<int>(outputWidth) - 1, y, kLetterbox, failures, 0);
        }
    }
    for (int x = 0; x < static_cast<int>(outputWidth); ++x) {
        if (top > 0) {
            expectPixel(pixels, outputWidth, label + " top bar", x, 0, kLetterbox, failures, 0);
            expectPixel(pixels, outputWidth, label + " top bar edge", x, top - 1, kLetterbox,
                        failures, 0);
        }
        if (bottom < static_cast<int>(outputHeight)) {
            expectPixel(pixels, outputWidth, label + " bottom bar", x, bottom, kLetterbox, failures,
                        0);
            expectPixel(pixels, outputWidth, label + " bottom bar end", x,
                        static_cast<int>(outputHeight) - 1, kLetterbox, failures, 0);
        }
    }

    std::printf("gpu.smoke.%s=%ux%u scale=%g viewport=%g,%g,%g,%g hash=%016llx\n", label.c_str(),
                outputWidth, outputHeight, static_cast<double>(layout.scale),
                static_cast<double>(layout.viewport.x), static_cast<double>(layout.viewport.y),
                static_cast<double>(layout.viewport.width),
                static_cast<double>(layout.viewport.height),
                static_cast<unsigned long long>(hashPixels(pixels)));
    device.destroyTexture(output);
    return failures.empty();
}

Camera2D makeBenchCamera() {
    Camera2D camera;
    camera.position = {240.0f, 135.0f};
    camera.viewport = {480.0f, 270.0f};
    camera.zoom = 1.0f;
    camera.pixelPerfect = true;
    return camera;
}

DrawList buildTypicalBenchScene(TextureHandle atlas, std::size_t spriteCount) {
    DrawList list;
    list.setCamera(makeBenchCamera());
    list.reserve(spriteCount + 40U);

    for (int index = 0; index < 16; ++index) {
        QuadDraw panel;
        panel.rect = {static_cast<float>((index % 4) * 120), static_cast<float>((index / 4) * 68),
                      112.0f, 60.0f};
        panel.color = Color::rgba(24, static_cast<std::uint8_t>(48 + index * 8), 96, 255);
        list.addQuad(panel);
    }
    for (std::size_t index = 0; index < spriteCount; ++index) {
        SpriteDraw sprite;
        sprite.texture = atlas;
        sprite.textureSize = {4.0f, 4.0f};
        sprite.source = {0.0f, 0.0f, 4.0f, 4.0f};
        sprite.destination = {static_cast<float>((index % 30U) * 16U),
                              static_cast<float>(((index / 30U) % 17U) * 16U), 16.0f, 16.0f};
        sprite.tint = Color::rgba(static_cast<std::uint8_t>((index * 37U) & 0xFFU), 200, 128, 255);
        sprite.layer = 1;
        list.addSprite(sprite);
    }
    for (int index = 0; index < 16; ++index) {
        QuadDraw glow;
        glow.rect = {static_cast<float>(index * 28), 250.0f, 12.0f, 12.0f};
        glow.color = Color::rgba(255, 220, 64, 96);
        glow.layer = 2;
        glow.blend = BlendMode::Additive;
        list.addQuad(glow);
    }
    TextDraw label;
    label.font = kEmbeddedPixelFont;
    label.text = "CardForge 1.0";
    label.position = {8.0f, 8.0f};
    label.layer = 3;
    list.addText(label);
    TextDraw score = label;
    score.text = "Turn 3 / HP 20";
    score.position = {8.0f, 20.0f};
    list.addText(score);
    return list;
}

DrawList buildWorstBenchScene(TextureHandle atlas, std::size_t spriteCount,
                              std::uint32_t layerCount) {
    DrawList list;
    list.setCamera(makeBenchCamera());
    list.reserve(spriteCount);
    const std::size_t safeCount = std::max<std::size_t>(spriteCount, 1U);
    for (std::size_t index = 0; index < spriteCount; ++index) {
        const auto layer = static_cast<std::uint32_t>(index * layerCount / safeCount);
        SpriteDraw sprite;
        sprite.texture = atlas;
        sprite.textureSize = {4.0f, 4.0f};
        sprite.source = {0.0f, 0.0f, 4.0f, 4.0f};
        sprite.destination = {static_cast<float>((index % 30U) * 16U),
                              static_cast<float>(((index / 30U) % 17U) * 16U), 16.0f, 16.0f};
        sprite.tint = Color::rgba(static_cast<std::uint8_t>((index * 29U) & 0xFFU), 160,
                                  static_cast<std::uint8_t>((layer * 6U) & 0xFFU), 255);
        sprite.layer = layer;
        sprite.material = static_cast<MaterialId>(layer % 4U);
        sprite.blend = static_cast<BlendMode>(layer % 3U);
        list.addSprite(sprite);
    }
    return list;
}

void runBenchmarkScene(SdlGpuDevice& device, Renderer2D& renderer, const DrawList& list,
                       const std::string& label, std::size_t spriteCount,
                       std::uint32_t drawCallBudget, std::uint32_t expectedDrawCalls,
                       std::vector<std::string>& failures) {
    const std::size_t failuresBefore = failures.size();
    TextureDesc outputDesc;
    outputDesc.width = 1280;
    outputDesc.height = 720;
    outputDesc.format = TextureFormat::RGBA8;
    outputDesc.usage = TextureUsage::SampledRenderTarget;
    const TextureHandle output = device.createTexture(outputDesc, nullptr);
    if (!output.valid()) {
        failures.push_back(label + ": create output texture failed: " + device.lastError());
        std::printf("gpu.bench.%s.ok=false\n", label.c_str());
        return;
    }

    RenderOptions options;
    options.clearColor = Color::rgba(12, 20, 40, 255);
    options.letterboxColor = kLetterbox;
    const FrameDesc frame{outputDesc.width, outputDesc.height, output};

    // Warm up cached pipelines, dynamic buffers, and the 480x270 scene target.
    RenderStats stats = renderer.render(list, list.camera(), frame, options);
    std::string idleError;
    if (!device.ok() || !device.waitIdle(&idleError)) {
        failures.push_back(label +
                           ": warmup failed: " + (device.ok() ? idleError : device.lastError()));
    }
    if (stats.batches.spriteCount != spriteCount) {
        failures.push_back(label + ": expected " + std::to_string(spriteCount) +
                           " visible sprites, got " + std::to_string(stats.batches.spriteCount));
    }
    if (stats.drawCalls != expectedDrawCalls) {
        failures.push_back(label + ": expected " + std::to_string(expectedDrawCalls) +
                           " draw calls, got " + std::to_string(stats.drawCalls));
    }
    if (stats.drawCalls >= drawCallBudget) {
        failures.push_back(label + ": draw calls " + std::to_string(stats.drawCalls) +
                           " exceeded budget <" + std::to_string(drawCallBudget));
    }

    constexpr int kFrames = 20;
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    for (int frameIndex = 0; frameIndex < kFrames; ++frameIndex) {
        stats = renderer.render(list, list.camera(), frame, options);
    }
    const bool rendered = device.ok();
    const bool waited = device.waitIdle(&idleError);
    const double elapsedMs =
        std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    if (!rendered || !waited) {
        failures.push_back(
            label + ": benchmark render failed: " + (rendered ? idleError : device.lastError()));
    }

    std::vector<std::uint8_t> pixels;
    std::string downloadError;
    if (!device.downloadTexture(output, pixels, &downloadError)) {
        failures.push_back(label + ": download failed: " + downloadError);
    } else {
        expectPixel(pixels, outputDesc.width, label + " letterbox", 0, 0, options.letterboxColor,
                    failures, 0);
    }

    const double msPerFrame = elapsedMs / static_cast<double>(kFrames);
    const double fps = msPerFrame > 0.0 ? 1000.0 / msPerFrame : 0.0;
    std::printf("gpu.bench.%s.sprites=%llu\n", label.c_str(),
                static_cast<unsigned long long>(spriteCount));
    std::printf("gpu.bench.%s.draw_calls=%u\n", label.c_str(), stats.drawCalls);
    std::printf("gpu.bench.%s.draw_call_budget=%u\n", label.c_str(), drawCallBudget);
    std::printf("gpu.bench.%s.batches=%zu\n", label.c_str(), stats.batches.batchCount);
    std::printf("gpu.bench.%s.vertices=%zu\n", label.c_str(), stats.batches.vertexCount);
    std::printf("gpu.bench.%s.indices=%zu\n", label.c_str(), stats.batches.indexCount);
    std::printf("gpu.bench.%s.frames=%d\n", label.c_str(), kFrames);
    std::printf("gpu.bench.%s.elapsed_ms=%.3f\n", label.c_str(), elapsedMs);
    std::printf("gpu.bench.%s.ms_per_frame=%.3f\n", label.c_str(), msPerFrame);
    std::printf("gpu.bench.%s.fps=%.1f\n", label.c_str(), fps);
    std::printf("gpu.bench.%s.ok=%s\n", label.c_str(),
                failures.size() == failuresBefore ? "true" : "false");
    device.destroyTexture(output);
}

void runBenchmark(SdlGpuDevice& device, TextureHandle atlas, std::vector<std::string>& failures) {
    const std::size_t failuresBefore = failures.size();
    Renderer2D renderer(device);
    const DrawList typical1000 = buildTypicalBenchScene(atlas, 1000U);
    const DrawList typical2000 = buildTypicalBenchScene(atlas, 2000U);
    const DrawList worst2000 = buildWorstBenchScene(atlas, 2000U, 40U);
    runBenchmarkScene(device, renderer, typical1000, "typical_1000", 1000U, 20U, 4U, failures);
    runBenchmarkScene(device, renderer, typical2000, "typical_2000", 2000U, 20U, 4U, failures);
    runBenchmarkScene(device, renderer, worst2000, "worst_2000", 2000U, 50U, 40U, failures);
    std::printf("gpu.bench.ok=%s\n", failures.size() == failuresBefore ? "true" : "false");
}

void runSwapchainSmoke(SdlGpuDevice& device, const DrawList& list,
                       std::vector<std::string>& failures) {
    const std::size_t failuresBefore = failures.size();
    SDL_Window* window =
        SDL_CreateWindow("Voyabon render2d smoke", 640, 360,
                         SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (window == nullptr) {
        failures.push_back(std::string("swapchain: SDL_CreateWindow: ") + SDL_GetError());
        std::printf("gpu.swapchain.ok=false\n");
        return;
    }
    std::string attachError;
    if (!device.attachWindow(window, &attachError)) {
        failures.push_back("swapchain: attachWindow: " +
                           (attachError.empty() ? device.lastError() : attachError));
        SDL_DestroyWindow(window);
        std::printf("gpu.swapchain.ok=false\n");
        return;
    }
    std::printf("gpu.swapchain.size=%ux%u\n", device.swapchainWidth(), device.swapchainHeight());

    constexpr int kFrames = 3;
    {
        Renderer2D renderer(device);
        RenderOptions options;
        options.clearColor = Color::rgba(10, 16, 32, 255);
        options.letterboxColor = kLetterbox;
        for (int frameIndex = 0; frameIndex < kFrames; ++frameIndex) {
            int pixelWidth = 0;
            int pixelHeight = 0;
            SDL_GetWindowSizeInPixels(window, &pixelWidth, &pixelHeight);
            if (pixelWidth <= 0 || pixelHeight <= 0) {
                failures.push_back("swapchain: window has no pixel size");
                break;
            }
            const FrameDesc frame{static_cast<std::uint32_t>(pixelWidth),
                                  static_cast<std::uint32_t>(pixelHeight), kNoTexture};
            const RenderStats stats = renderer.render(list, list.camera(), frame, options);
            if (!device.ok()) {
                failures.push_back("swapchain: render failed: " + device.lastError());
                break;
            }
            if (!stats.composite.valid() || stats.composite.scale < 1.0f) {
                failures.push_back("swapchain: invalid composite layout");
                break;
            }
        }
    }
    std::string idleError;
    if (!device.waitIdle(&idleError)) {
        failures.push_back("swapchain: waitIdle: " + idleError);
    }
    device.detachWindow();
    SDL_DestroyWindow(window);
    std::printf("gpu.swapchain.frames=%d\n", kFrames);
    std::printf("gpu.swapchain.ok=%s\n", failures.size() == failuresBefore ? "true" : "false");
}

}  // namespace

int main(int argc, char** argv) {
    Options options;
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "--expect-format" && index + 1 < argc) {
            options.expectFormat = argv[++index];
        } else if (argument == "--swapchain") {
            options.swapchain = true;
        } else if (argument == "--benchmark") {
            options.benchmark = true;
        } else if (argument == "--help" || argument == "-h") {
            printUsage();
            return 0;
        } else {
            std::fprintf(stderr, "error: unknown argument '%s'\n", argument.c_str());
            printUsage();
            return 2;
        }
    }
    if (!options.expectFormat.empty() && !validFormatName(options.expectFormat)) {
        std::fprintf(stderr, "error: invalid --expect-format '%s'\n", options.expectFormat.c_str());
        return 2;
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "error: SDL_Init(SDL_INIT_VIDEO): %s\n", SDL_GetError());
        return 1;
    }
    std::string createError;
    std::unique_ptr<SdlGpuDevice> device = SdlGpuDevice::create({}, &createError);
    if (device == nullptr) {
        std::fprintf(stderr, "error: SdlGpuDevice::create: %s\n", createError.c_str());
        SDL_Quit();
        return 1;
    }

    const SdlGpuDeviceInfo& info = device->info();
    std::printf("gpu.smoke.driver=%s\n", info.driver.empty() ? "unknown" : info.driver.c_str());
    std::printf("gpu.smoke.device=%s\n",
                info.deviceName.empty() ? "unknown" : info.deviceName.c_str());
    std::printf("gpu.smoke.shader_format=%s\n", info.shaderFormat.c_str());

    std::vector<std::string> failures;
    if (!options.expectFormat.empty() && info.shaderFormat != options.expectFormat) {
        failures.push_back("expected shader format '" + options.expectFormat + "', got '" +
                           info.shaderFormat + "'");
    }

    if (failures.empty()) {
        const std::vector<std::uint8_t> atlasPixels = makeAtlasPixels();
        TextureDesc atlasDesc;
        atlasDesc.width = 4;
        atlasDesc.height = 4;
        atlasDesc.format = TextureFormat::RGBA8;
        atlasDesc.usage = TextureUsage::Sampled;
        const TextureHandle atlas = device->createTexture(atlasDesc, atlasPixels.data());
        if (!atlas.valid()) {
            failures.push_back("create atlas texture: " + device->lastError());
        } else {
            DrawList list;
            buildScene(list, atlas);
            {
                Renderer2D renderer(*device);
                runScene(*device, renderer, list, 96, 60, "96x60", failures);
                runScene(*device, renderer, list, 100, 60, "100x60_pillarbox", failures);
                runScene(*device, renderer, list, 96, 64, "96x64_letterbox", failures);

                // Scene-target resize and a single opaque quad at scale 4.
                DrawList resized;
                Camera2D smallCamera;
                smallCamera.position = {8.0f, 5.0f};
                smallCamera.viewport = {16.0f, 10.0f};
                smallCamera.zoom = 1.0f;
                smallCamera.pixelPerfect = true;
                resized.setCamera(smallCamera);
                QuadDraw solid;
                solid.rect = {0.0f, 0.0f, 16.0f, 10.0f};
                solid.color = kGreen;
                resized.addQuad(solid);

                TextureDesc resizeOutputDesc;
                resizeOutputDesc.width = 64;
                resizeOutputDesc.height = 40;
                resizeOutputDesc.usage = TextureUsage::SampledRenderTarget;
                const TextureHandle resizeOutput = device->createTexture(resizeOutputDesc, nullptr);
                RenderOptions resizeOptions;
                resizeOptions.clearColor = kClear;
                resizeOptions.letterboxColor = kLetterbox;
                if (resizeOutput.valid()) {
                    const RenderStats resizeStats = renderer.render(
                        resized, resized.camera(), FrameDesc{64, 40, resizeOutput}, resizeOptions);
                    std::vector<std::uint8_t> resizedPixels;
                    std::string resizeError;
                    if (renderer.sceneWidth() != 16U || renderer.sceneHeight() != 10U) {
                        failures.push_back("resize: scene target dimensions were not updated");
                    }
                    if (resizeStats.composite.scale != 4.0f || resizeStats.drawCalls != 1U) {
                        failures.push_back("resize: expected scale 4 and one draw call");
                    }
                    if (!device->downloadTexture(resizeOutput, resizedPixels, &resizeError)) {
                        failures.push_back("resize: download failed: " + resizeError);
                    } else {
                        expectPixel(resizedPixels, 64, "resize", 10, 10, kGreen, failures);
                        std::printf("gpu.smoke.16x10_resize=64x40 scale=4 hash=%016llx\n",
                                    static_cast<unsigned long long>(hashPixels(resizedPixels)));
                    }
                    device->destroyTexture(resizeOutput);
                } else {
                    failures.push_back("resize: create output texture failed: " +
                                       device->lastError());
                }

                std::string idleError;
                if (!device->waitIdle(&idleError)) {
                    failures.push_back("waitIdle: " + idleError);
                }
            }
            runPaperSmoke(*device, failures);
            if (options.swapchain) {
                runSwapchainSmoke(*device, list, failures);
            }
            if (options.benchmark) {
                runBenchmark(*device, atlas, failures);
            }
            device->destroyTexture(atlas);
        }
        if (!device->ok()) {
            failures.push_back("device error: " + device->lastError());
        }
    }

    for (const std::string& failure : failures) {
        std::fprintf(stderr, "error: %s\n", failure.c_str());
    }
    const bool ok = failures.empty();
    std::printf("gpu.smoke.ok=%s\n", ok ? "true" : "false");

    device.reset();
    SDL_Quit();
    return ok ? 0 : 1;
}

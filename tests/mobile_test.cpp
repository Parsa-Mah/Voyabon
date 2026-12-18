// voyabon-render2d - M8.5 mobile presentation core tests.
//
// Covers mobile quality profiles and internal resolutions, safe-area-aware
// composite layout, logical/normalized touch mapping, the ASTC/RGBA8 texture
// policy and NullDevice format path, the lifecycle state machine, and the
// Renderer2D safe-area/scene-target release paths. No display or GPU required.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include "voyabon/platform.hpp"
#include "voyabon/render2d/camera.hpp"
#include "voyabon/render2d/composite_layout.hpp"
#include "voyabon/render2d/draw_list.hpp"
#include "voyabon/render2d/gpu_device.hpp"
#include "voyabon/render2d/mobile.hpp"
#include "voyabon/render2d/null_device.hpp"
#include "voyabon/render2d/paper.hpp"
#include "voyabon/render2d/renderer.hpp"

namespace {

namespace r2d = voyabon::render2d;

}  // namespace

TEST(MobileProfileTest, TiersSelectResolutionAndOrientation) {
    EXPECT_EQ(r2d::kDefaultMobileQualityTier, r2d::QualityTier::Low);
    const r2d::MobileProfile defaults;
    EXPECT_EQ(defaults.qualityTier, r2d::QualityTier::Low);
    EXPECT_EQ(defaults.orientation, r2d::MobileOrientation::Landscape);
    EXPECT_EQ(defaults.virtualWidth, 480u);
    EXPECT_EQ(defaults.virtualHeight, 270u);
    EXPECT_EQ(defaults.maxForwardLights, 0u);
    EXPECT_FALSE(defaults.postProcessing);

    EXPECT_EQ(r2d::mobileOrientationForSize(1920, 1080), r2d::MobileOrientation::Landscape);
    EXPECT_EQ(r2d::mobileOrientationForSize(1080, 1920), r2d::MobileOrientation::Portrait);
    EXPECT_EQ(r2d::mobileOrientationForSize(100, 100), r2d::MobileOrientation::Landscape);

    const r2d::MobileProfile low =
        r2d::mobileProfile(r2d::QualityTier::Low, r2d::MobileOrientation::Landscape);
    EXPECT_EQ(low.virtualWidth, 480u);
    EXPECT_EQ(low.virtualHeight, 270u);
    EXPECT_EQ(low.maxForwardLights, 0u);
    EXPECT_EQ(low.lighting.qualityTier, r2d::QualityTier::Low);
    EXPECT_EQ(low.lighting.ambientColor.packedRGBA(), r2d::kDefaultAmbientLight.packedRGBA());
    EXPECT_FALSE(low.postProcessing);

    const r2d::MobileProfile mediumPortrait =
        r2d::mobileProfile(r2d::QualityTier::Medium, r2d::MobileOrientation::Portrait);
    EXPECT_EQ(mediumPortrait.virtualWidth, 360u);
    EXPECT_EQ(mediumPortrait.virtualHeight, 640u);
    EXPECT_EQ(mediumPortrait.maxForwardLights, 4u);

    const r2d::MobileProfile high =
        r2d::mobileProfile(r2d::QualityTier::High, r2d::MobileOrientation::Landscape);
    EXPECT_EQ(high.virtualWidth, 960u);
    EXPECT_EQ(high.virtualHeight, 540u);
    EXPECT_EQ(high.maxForwardLights, 8u);
}

TEST(MobileSafeAreaTest, ComputesSafeRectAndInsets) {
    const auto notch = r2d::safeAreaRect(2400, 1080, r2d::SafeAreaInsets{120, 0, 120, 0});
    ASSERT_TRUE(notch.has_value());
    EXPECT_FLOAT_EQ(notch->x, 120.0f);
    EXPECT_FLOAT_EQ(notch->y, 0.0f);
    EXPECT_FLOAT_EQ(notch->width, 2160.0f);
    EXPECT_FLOAT_EQ(notch->height, 1080.0f);

    const auto full = r2d::safeAreaRect(100, 50, r2d::SafeAreaInsets{});
    ASSERT_TRUE(full.has_value());
    EXPECT_FLOAT_EQ(full->width, 100.0f);
    EXPECT_FLOAT_EQ(full->height, 50.0f);

    EXPECT_FALSE(r2d::safeAreaRect(100, 50, r2d::SafeAreaInsets{50, 0, 50, 0}).has_value());
    EXPECT_FALSE(
        r2d::safeAreaRect(100, 50,
                          r2d::SafeAreaInsets{std::numeric_limits<std::uint32_t>::max(), 0, 1, 0})
            .has_value());
    EXPECT_FALSE(r2d::safeAreaRect(0, 50, r2d::SafeAreaInsets{}).has_value());

    // Window logical rect -> physical insets (2x density).
    const auto insets = r2d::safeAreaInsetsFromWindowRect(800, 360, 80, 0, 640, 360, 1600, 720);
    ASSERT_TRUE(insets.has_value());
    EXPECT_EQ(insets->left, 160u);
    EXPECT_EQ(insets->top, 0u);
    EXPECT_EQ(insets->right, 160u);
    EXPECT_EQ(insets->bottom, 0u);

    const auto portrait = r2d::safeAreaInsetsFromWindowRect(400, 800, 0, 100, 400, 600, 800, 1600);
    ASSERT_TRUE(portrait.has_value());
    EXPECT_EQ(portrait->top, 200u);
    EXPECT_EQ(portrait->bottom, 200u);

    const auto clamped =
        r2d::safeAreaInsetsFromWindowRect(800, 360, -50, -50, 1000, 1000, 1600, 720);
    ASSERT_TRUE(clamped.has_value());
    EXPECT_TRUE(clamped->isZero());

    EXPECT_FALSE(r2d::safeAreaInsetsFromWindowRect(800, 360, 10, 10, 0, 10, 1600, 720).has_value());
    EXPECT_FALSE(r2d::safeAreaInsetsFromWindowRect(0, 360, 0, 0, 10, 10, 1600, 720).has_value());
}

TEST(MobileSafeAreaTest, LayoutsSceneInsideSafeArea) {
    const r2d::CompositeLayout layout =
        r2d::computeMobileCompositeLayout(1280, 720, r2d::SafeAreaInsets{100, 40, 0, 0}, 320, 180);
    ASSERT_TRUE(layout.valid());
    EXPECT_EQ(layout.outputWidth, 1280u);
    EXPECT_EQ(layout.outputHeight, 720u);
    EXPECT_EQ(layout.virtualWidth, 320u);
    EXPECT_EQ(layout.virtualHeight, 180u);
    EXPECT_FLOAT_EQ(layout.scale, 3.0f);
    EXPECT_TRUE(layout.integerScale);
    EXPECT_FALSE(layout.downscaled);
    EXPECT_FLOAT_EQ(layout.viewport.x, 210.0f);
    EXPECT_FLOAT_EQ(layout.viewport.y, 110.0f);
    EXPECT_FLOAT_EQ(layout.viewport.width, 960.0f);
    EXPECT_FLOAT_EQ(layout.viewport.height, 540.0f);

    const r2d::CompositeLayout portrait = r2d::computeMobileCompositeLayout(
        1080, 2400, r2d::SafeAreaInsets{0, 120, 0, 120}, 270, 480);
    ASSERT_TRUE(portrait.valid());
    EXPECT_FLOAT_EQ(portrait.scale, 4.0f);
    EXPECT_TRUE(portrait.integerScale);
    EXPECT_FLOAT_EQ(portrait.viewport.x, 0.0f);
    EXPECT_FLOAT_EQ(portrait.viewport.y, 240.0f);
    EXPECT_FLOAT_EQ(portrait.viewport.width, 1080.0f);
    EXPECT_FLOAT_EQ(portrait.viewport.height, 1920.0f);

    const r2d::CompositeLayout empty =
        r2d::computeMobileCompositeLayout(640, 360, r2d::SafeAreaInsets{320, 0, 320, 0}, 320, 180);
    EXPECT_FALSE(empty.valid());
    EXPECT_FALSE(
        r2d::computeMobileCompositeLayout(0, 360, r2d::SafeAreaInsets{}, 320, 180).valid());
}

TEST(MobileInputTest, MapsLogicalAndNormalizedPoints) {
    const r2d::CompositeLayout full = r2d::computeCompositeLayout(1280, 720, 320, 180);
    const auto center = r2d::mapLogicalPointToVirtual(r2d::Vec2{320.0f, 180.0f}, 640, 360, full);
    ASSERT_TRUE(center.has_value());
    EXPECT_FLOAT_EQ(center->x, 160.0f);
    EXPECT_FLOAT_EQ(center->y, 90.0f);

    const auto origin = r2d::mapLogicalPointToVirtual(r2d::Vec2{0.0f, 0.0f}, 640, 360, full);
    ASSERT_TRUE(origin.has_value());
    EXPECT_FLOAT_EQ(origin->x, 0.0f);
    EXPECT_FLOAT_EQ(origin->y, 0.0f);

    // Half-open viewport: the exact right/bottom edge is outside.
    EXPECT_FALSE(
        r2d::mapLogicalPointToVirtual(r2d::Vec2{640.0f, 360.0f}, 640, 360, full).has_value());
    EXPECT_FALSE(
        r2d::mapLogicalPointToVirtual(r2d::Vec2{-1.0f, 10.0f}, 640, 360, full).has_value());
    EXPECT_FALSE(r2d::mapLogicalPointToVirtual(r2d::Vec2{10.0f, 10.0f}, 0, 360, full).has_value());
    EXPECT_FALSE(r2d::mapLogicalPointToVirtual(
                     r2d::Vec2{std::numeric_limits<float>::quiet_NaN(), 0.0f}, 640, 360, full)
                     .has_value());

    // Letterboxed/pillarboxed layout: mapped through the viewport offset/scale.
    const r2d::CompositeLayout pillarbox = r2d::computeCompositeLayout(1280, 720, 400, 300);
    ASSERT_TRUE(pillarbox.valid());
    EXPECT_FLOAT_EQ(pillarbox.scale, 2.0f);
    EXPECT_FLOAT_EQ(pillarbox.viewport.x, 240.0f);
    EXPECT_FLOAT_EQ(pillarbox.viewport.y, 60.0f);
    const auto pillarboxCenter =
        r2d::mapLogicalPointToVirtual(r2d::Vec2{640.0f, 360.0f}, 1280, 720, pillarbox);
    ASSERT_TRUE(pillarboxCenter.has_value());
    EXPECT_FLOAT_EQ(pillarboxCenter->x, 200.0f);
    EXPECT_FLOAT_EQ(pillarboxCenter->y, 150.0f);
    EXPECT_FALSE(
        r2d::mapLogicalPointToVirtual(r2d::Vec2{128.0f, 360.0f}, 1280, 720, pillarbox).has_value());
    EXPECT_FALSE(r2d::mapLogicalPointToVirtual(r2d::Vec2{1280.0f, 720.0f}, 1280, 720, pillarbox)
                     .has_value());

    // Normalized SDL3 touch coordinates map directly to physical output pixels.
    const auto normalizedCenter = r2d::mapNormalizedPointToVirtual(r2d::Vec2{0.5f, 0.5f}, full);
    ASSERT_TRUE(normalizedCenter.has_value());
    EXPECT_FLOAT_EQ(normalizedCenter->x, 160.0f);
    EXPECT_FLOAT_EQ(normalizedCenter->y, 90.0f);
    const auto normalizedQuarter = r2d::mapNormalizedPointToVirtual(r2d::Vec2{0.25f, 0.75f}, full);
    ASSERT_TRUE(normalizedQuarter.has_value());
    EXPECT_FLOAT_EQ(normalizedQuarter->x, 80.0f);
    EXPECT_FLOAT_EQ(normalizedQuarter->y, 135.0f);
    EXPECT_FALSE(r2d::mapNormalizedPointToVirtual(r2d::Vec2{0.1f, 0.5f}, pillarbox).has_value());
    EXPECT_FALSE(r2d::mapNormalizedPointToVirtual(r2d::Vec2{1.0f, 1.0f}, full).has_value());
    EXPECT_FALSE(r2d::mapNormalizedPointToVirtual(
                     r2d::Vec2{std::numeric_limits<float>::infinity(), 0.5f}, full)
                     .has_value());
}

TEST(MobileLifecycleTest, TracksForegroundBackgroundMemoryAndTermination) {
    r2d::MobileLifecycle lifecycle;
    EXPECT_EQ(lifecycle.state(), r2d::MobileLifecycleState::Foreground);
    EXPECT_TRUE(lifecycle.renderAllowed());
    EXPECT_FALSE(lifecycle.terminated());
    EXPECT_FALSE(lifecycle.consumeResourceRelease());

    lifecycle.onWillEnterBackground();
    EXPECT_EQ(lifecycle.state(), r2d::MobileLifecycleState::Background);
    EXPECT_FALSE(lifecycle.renderAllowed());
    lifecycle.onWillEnterBackground();
    EXPECT_EQ(lifecycle.state(), r2d::MobileLifecycleState::Background);

    lifecycle.onWillEnterForeground();
    EXPECT_EQ(lifecycle.state(), r2d::MobileLifecycleState::Foreground);
    EXPECT_TRUE(lifecycle.renderAllowed());
    lifecycle.onWillEnterBackground();
    lifecycle.onDidEnterForeground();
    EXPECT_EQ(lifecycle.state(), r2d::MobileLifecycleState::Foreground);

    lifecycle.onLowMemory();
    lifecycle.onLowMemory();
    EXPECT_TRUE(lifecycle.consumeResourceRelease());
    EXPECT_FALSE(lifecycle.consumeResourceRelease());

    lifecycle.onTerminating();
    EXPECT_EQ(lifecycle.state(), r2d::MobileLifecycleState::Terminated);
    EXPECT_TRUE(lifecycle.terminated());
    EXPECT_FALSE(lifecycle.renderAllowed());
    lifecycle.onWillEnterForeground();
    lifecycle.onDidEnterForeground();
    lifecycle.onWillEnterBackground();
    EXPECT_EQ(lifecycle.state(), r2d::MobileLifecycleState::Terminated);
}

TEST(MobileTextureTest, AstcRgba8PolicyAndNullDevicePath) {
    EXPECT_STREQ(r2d::textureFormatName(r2d::TextureFormat::RGBA8), "rgba8");
    EXPECT_STREQ(r2d::textureFormatName(r2d::TextureFormat::ASTC4x4), "astc4x4");

    EXPECT_EQ(r2d::textureFormatByteSize(r2d::TextureFormat::RGBA8, 4, 3), 48u);
    EXPECT_EQ(r2d::textureFormatByteSize(r2d::TextureFormat::RGBA8, 0, 3), 0u);
    EXPECT_EQ(r2d::textureFormatByteSize(r2d::TextureFormat::ASTC4x4, 8, 4), 32u);
    EXPECT_EQ(r2d::textureFormatByteSize(r2d::TextureFormat::ASTC4x4, 4, 4), 16u);
    EXPECT_EQ(r2d::textureFormatByteSize(r2d::TextureFormat::ASTC4x4, 6, 4), 0u);
    EXPECT_EQ(r2d::textureFormatByteSize(r2d::TextureFormat::ASTC4x4, 0, 4), 0u);

    r2d::TextureDesc desc;
    desc.width = 3;
    desc.height = 1;
    EXPECT_TRUE(desc.valid());
    desc.format = r2d::TextureFormat::ASTC4x4;
    desc.width = 8;
    desc.height = 4;
    EXPECT_TRUE(desc.valid());
    desc.width = 6;
    EXPECT_FALSE(desc.valid());
    desc.width = 8;
    desc.height = 0;
    EXPECT_FALSE(desc.valid());

    EXPECT_EQ(r2d::selectMobileTextureFormat(true), r2d::TextureFormat::ASTC4x4);
    EXPECT_EQ(r2d::selectMobileTextureFormat(true, false), r2d::TextureFormat::RGBA8);
    EXPECT_EQ(r2d::selectMobileTextureFormat(false, true), r2d::TextureFormat::RGBA8);

    r2d::NullDevice device;
    EXPECT_TRUE(device.supportsTextureFormat(r2d::TextureFormat::RGBA8));
    EXPECT_TRUE(device.supportsTextureFormat(r2d::TextureFormat::ASTC4x4));

    r2d::TextureDesc astc;
    astc.width = 8;
    astc.height = 4;
    astc.format = r2d::TextureFormat::ASTC4x4;
    astc.usage = r2d::TextureUsage::Sampled;
    const std::uint8_t blocks[32] = {1, 2, 3, 4};
    const r2d::TextureHandle handle = device.createTexture(astc, blocks);
    ASSERT_TRUE(handle.valid());
    EXPECT_TRUE(device.valid());
    ASSERT_NE(device.textureInfo(handle), nullptr);
    EXPECT_EQ(device.textureInfo(handle)->desc.format, r2d::TextureFormat::ASTC4x4);
    EXPECT_NE(device.textureInfo(handle)->contentHash, 0u);
    device.destroyTexture(handle);
    EXPECT_TRUE(device.valid());

    // Compressed textures are sampled-only; non-block-aligned sizes are invalid.
    device.reset();
    astc.usage = r2d::TextureUsage::SampledRenderTarget;
    EXPECT_EQ(device.createTexture(astc, blocks), r2d::kNoTexture);
    EXPECT_FALSE(device.valid());
    device.reset();
    astc.usage = r2d::TextureUsage::Sampled;
    astc.width = 6;
    EXPECT_EQ(device.createTexture(astc, blocks), r2d::kNoTexture);
    EXPECT_FALSE(device.valid());

    r2d::TextureDesc rgba;
    rgba.width = 2;
    rgba.height = 2;
    rgba.usage = r2d::TextureUsage::Sampled;
    const std::uint8_t pixels[16] = {};
    device.reset();
    const r2d::TextureHandle rgbaHandle = device.createTexture(rgba, pixels);
    EXPECT_TRUE(rgbaHandle.valid());
    EXPECT_EQ(device.textureInfo(rgbaHandle)->desc.format, r2d::TextureFormat::RGBA8);
}

TEST(MobileRendererTest, SafeAreaLayoutAndSceneTargetRelease) {
    r2d::NullDevice device;
    r2d::Renderer2D renderer(device);
    r2d::DrawList list;
    r2d::Camera2D camera;
    camera.viewport = {320.0f, 180.0f};
    list.setCamera(camera);
    const r2d::FrameDesc frame{1280, 720, r2d::kNoTexture};

    r2d::RenderOptions options;
    options.safeArea = r2d::SafeAreaInsets{100, 40, 0, 0};
    const r2d::RenderStats stats = renderer.render(list, list.camera(), frame, options);
    EXPECT_TRUE(stats.composite.valid());
    EXPECT_FLOAT_EQ(stats.composite.scale, 3.0f);
    EXPECT_TRUE(stats.composite.integerScale);
    EXPECT_NEAR(stats.composite.viewport.x, 210.0f, 0.001f);
    EXPECT_NEAR(stats.composite.viewport.y, 110.0f, 0.001f);
    EXPECT_FLOAT_EQ(stats.composite.viewport.width, 960.0f);
    EXPECT_FLOAT_EQ(stats.composite.viewport.height, 540.0f);
    EXPECT_TRUE(device.valid());
    EXPECT_NEAR(device.lastFrame().composite.layout.viewport.x, 210.0f, 0.001f);
    EXPECT_NEAR(device.lastFrame().composite.layout.viewport.y, 110.0f, 0.001f);

    // Invalid/empty safe area falls back to the regular full-output layout.
    r2d::RenderOptions invalidOptions;
    invalidOptions.safeArea = r2d::SafeAreaInsets{640, 0, 640, 0};
    const r2d::RenderStats fallback = renderer.render(list, list.camera(), frame, invalidOptions);
    EXPECT_TRUE(fallback.composite.valid());
    EXPECT_FLOAT_EQ(fallback.composite.scale, 4.0f);
    EXPECT_NEAR(fallback.composite.viewport.x, 0.0f, 0.001f);
    EXPECT_NEAR(fallback.composite.viewport.y, 0.0f, 0.001f);
    EXPECT_TRUE(device.valid());

    const r2d::TextureHandle before = renderer.sceneTarget();
    ASSERT_TRUE(before.valid());
    EXPECT_EQ(device.liveTextureCount(), 1u);
    renderer.releaseSceneTarget();
    EXPECT_FALSE(renderer.sceneTarget().valid());
    EXPECT_EQ(device.liveTextureCount(), 0u);
    EXPECT_TRUE(device.valid());

    const r2d::RenderStats rebuilt = renderer.render(list, list.camera(), frame, options);
    EXPECT_TRUE(rebuilt.composite.valid());
    EXPECT_TRUE(renderer.sceneTarget().valid());
    EXPECT_NE(renderer.sceneTarget(), before);
    EXPECT_EQ(device.liveTextureCount(), 1u);
    EXPECT_TRUE(device.valid());
}

TEST(MobilePlatformTest, DesktopHostIsNotMobile) {
#if !defined(__ANDROID__) && !(defined(__APPLE__) && defined(TARGET_OS_IOS) && TARGET_OS_IOS)
    EXPECT_FALSE(voyabon::platform::isMobilePlatform());
#endif
}

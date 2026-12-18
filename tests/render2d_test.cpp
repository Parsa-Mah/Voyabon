// voyabon-render2d - headless core tests (Phase 8a M8.1/M8.2/M8.4).
//
// Covers camera math, atlas metadata and UV insets, painter's-order sorting,
// culling, CPU quad batching, deterministic snapshots, the NullDevice
// Renderer2D frame flow, M8.2 draw-call/performance budgets for 1,000-2,000
// sprite scenes, and the M8.4 paper profile (materials, normal-map batch keys,
// forward lighting preparation/caps, and quality tiers). No display or GPU is
// required.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "voyabon/render2d/atlas.hpp"
#include "voyabon/render2d/batcher.hpp"
#include "voyabon/render2d/camera.hpp"
#include "voyabon/render2d/composite_layout.hpp"
#include "voyabon/render2d/draw_list.hpp"
#include "voyabon/render2d/font.hpp"
#include "voyabon/render2d/gpu_device.hpp"
#include "voyabon/render2d/null_device.hpp"
#include "voyabon/render2d/paper.hpp"
#include "voyabon/render2d/renderer.hpp"
#include "voyabon/render2d/types.hpp"

namespace {

namespace r2d = voyabon::render2d;

r2d::Camera2D makeCamera(float x, float y, float width = 100.0f, float height = 100.0f) {
    r2d::Camera2D camera;
    camera.position = {x, y};
    camera.viewport = {width, height};
    return camera;
}

r2d::SpriteDraw makeSprite(r2d::TextureHandle texture, r2d::Color tint) {
    r2d::SpriteDraw sprite;
    sprite.texture = texture;
    sprite.textureSize = {100.0f, 100.0f};
    sprite.source = {0.0f, 0.0f, 100.0f, 100.0f};
    sprite.destination = {0.0f, 0.0f, 100.0f, 100.0f};
    sprite.tint = tint;
    return sprite;
}

const r2d::Color kRed = r2d::Color::rgba(255, 0, 0, 255);
const r2d::Color kGreen = r2d::Color::rgba(0, 255, 0, 255);
const r2d::Color kBlue = r2d::Color::rgba(0, 0, 255, 255);
const r2d::Color kWhite = r2d::Color::rgba(255, 255, 255, 255);

/// Typical card/pixel-art tableau at 480x270: background panels, one-atlas
/// sprites, additive highlights, and bitmap HUD text in four state runs.
r2d::DrawList buildTypicalCardScene(std::size_t spriteCount) {
    r2d::DrawList list;
    r2d::Camera2D camera;
    camera.position = {240.0f, 135.0f};
    camera.viewport = {480.0f, 270.0f};
    camera.pixelPerfect = true;
    list.setCamera(camera);
    list.reserve(spriteCount + 40U);

    for (int index = 0; index < 16; ++index) {
        r2d::QuadDraw panel;
        panel.rect = {static_cast<float>((index % 4) * 120), static_cast<float>((index / 4) * 68),
                      112.0f, 60.0f};
        panel.color = r2d::Color::rgba(24, static_cast<std::uint8_t>(48 + index * 8), 96, 255);
        panel.layer = 0;
        list.addQuad(panel);
    }

    for (std::size_t index = 0; index < spriteCount; ++index) {
        r2d::SpriteDraw sprite;
        sprite.texture = r2d::TextureHandle{1};
        sprite.textureSize = {256.0f, 256.0f};
        sprite.source = {0.0f, 0.0f, 16.0f, 16.0f};
        sprite.destination = {static_cast<float>((index % 30U) * 16U),
                              static_cast<float>(((index / 30U) % 17U) * 16U), 16.0f, 16.0f};
        sprite.tint =
            r2d::Color::rgba(static_cast<std::uint8_t>((index * 37U) & 0xFFU), 200, 128, 255);
        sprite.layer = 1;
        list.addSprite(sprite);
    }

    for (int index = 0; index < 16; ++index) {
        r2d::QuadDraw glow;
        glow.rect = {static_cast<float>(index * 28), 250.0f, 12.0f, 12.0f};
        glow.color = r2d::Color::rgba(255, 220, 64, 96);
        glow.layer = 2;
        glow.blend = r2d::BlendMode::Additive;
        list.addQuad(glow);
    }

    r2d::TextDraw label;
    label.font = r2d::kEmbeddedPixelFont;
    label.text = "CardForge 1.0";
    label.position = {8.0f, 8.0f};
    label.color = r2d::Color::white();
    label.layer = 3;
    list.addText(label);
    r2d::TextDraw score = label;
    score.text = "Turn 3 / HP 20";
    score.position = {8.0f, 20.0f};
    list.addText(score);
    return list;
}

/// Worst-case 2,000-sprite layout with a configurable number of state runs:
/// each layer has one texture/material/blend combination and stays contiguous.
r2d::DrawList buildWorstCaseCardScene(std::size_t spriteCount, std::uint32_t layerCount) {
    r2d::DrawList list;
    r2d::Camera2D camera;
    camera.position = {240.0f, 135.0f};
    camera.viewport = {480.0f, 270.0f};
    camera.pixelPerfect = true;
    list.setCamera(camera);
    list.reserve(spriteCount);

    constexpr std::size_t kCellsPerRow = 30U;
    constexpr std::size_t kRows = 17U;
    constexpr std::uint32_t kMaterials = 4U;
    constexpr std::uint32_t kBlends = 3U;
    const std::size_t safeCount = std::max<std::size_t>(spriteCount, 1U);
    for (std::size_t index = 0; index < spriteCount; ++index) {
        const auto layer = static_cast<std::uint32_t>(index * layerCount / safeCount);
        r2d::SpriteDraw sprite;
        sprite.texture = r2d::TextureHandle{layer % 4U + 1U};
        sprite.textureSize = {256.0f, 256.0f};
        sprite.source = {0.0f, 0.0f, 16.0f, 16.0f};
        sprite.destination = {static_cast<float>((index % kCellsPerRow) * 16U),
                              static_cast<float>(((index / kCellsPerRow) % kRows) * 16U), 16.0f,
                              16.0f};
        sprite.tint = r2d::Color::rgba(static_cast<std::uint8_t>((index * 29U) & 0xFFU), 160,
                                       static_cast<std::uint8_t>((layer * 6U) & 0xFFU), 255);
        sprite.layer = layer;
        sprite.material = static_cast<r2d::MaterialId>(layer % kMaterials);
        sprite.blend = static_cast<r2d::BlendMode>(layer % kBlends);
        list.addSprite(sprite);
    }
    return list;
}

TEST(Vec2Test, ArithmeticAndLength) {
    const r2d::Vec2 a{3.0f, 4.0f};
    const r2d::Vec2 b{1.0f, 2.0f};
    EXPECT_FLOAT_EQ((a + b).x, 4.0f);
    EXPECT_FLOAT_EQ((a + b).y, 6.0f);
    EXPECT_FLOAT_EQ((a - b).x, 2.0f);
    EXPECT_FLOAT_EQ((a * 2.0f).x, 6.0f);
    EXPECT_FLOAT_EQ(r2d::dot(a, b), 11.0f);
    EXPECT_FLOAT_EQ(r2d::length(a), 5.0f);

    const r2d::Vec2 unit = r2d::normalized(a);
    EXPECT_FLOAT_EQ(unit.x, 0.6f);
    EXPECT_FLOAT_EQ(unit.y, 0.8f);
    EXPECT_FLOAT_EQ(r2d::normalized({}).x, 0.0f);
}

TEST(RectTest, Geometry) {
    const r2d::Rect rect{0.0f, 0.0f, 10.0f, 10.0f};
    EXPECT_TRUE(rect.valid());
    EXPECT_FLOAT_EQ(rect.right(), 10.0f);
    EXPECT_FLOAT_EQ(rect.bottom(), 10.0f);
    EXPECT_FLOAT_EQ(rect.center().x, 5.0f);
    EXPECT_FLOAT_EQ(rect.center().y, 5.0f);

    EXPECT_TRUE(rect.intersects({5.0f, 5.0f, 10.0f, 10.0f}));
    EXPECT_FALSE(rect.intersects({10.0f, 0.0f, 5.0f, 5.0f}));
    EXPECT_TRUE(rect.contains({0.0f, 0.0f}));
    EXPECT_FALSE(rect.contains({10.0f, 10.0f}));

    const r2d::Rect expanded = rect.expanded(2.0f);
    EXPECT_FLOAT_EQ(expanded.x, -2.0f);
    EXPECT_FLOAT_EQ(expanded.width, 14.0f);
}

TEST(Mat3Test, TransformCompositionAndInverse) {
    const r2d::Mat3 identity = r2d::Mat3::identity();
    const r2d::Vec2 point = identity.transformPoint({2.0f, 3.0f});
    EXPECT_FLOAT_EQ(point.x, 2.0f);
    EXPECT_FLOAT_EQ(point.y, 3.0f);

    const r2d::Mat3 translation = r2d::Mat3::translation({10.0f, 10.0f});
    const r2d::Vec2 translated = translation.transformPoint({1.0f, 2.0f});
    EXPECT_FLOAT_EQ(translated.x, 11.0f);
    EXPECT_FLOAT_EQ(translated.y, 12.0f);

    const r2d::Mat3 scale = r2d::Mat3::scale({2.0f, 2.0f});
    const r2d::Mat3 composed = translation * scale;
    const r2d::Vec2 composedPoint = composed.transformPoint({1.0f, 1.0f});
    EXPECT_FLOAT_EQ(composedPoint.x, 12.0f);
    EXPECT_FLOAT_EQ(composedPoint.y, 12.0f);

    const r2d::Mat3 quarterTurn = r2d::Mat3::rotation(3.14159265358979323846f * 0.5f);
    const r2d::Vec2 rotated = quarterTurn.transformPoint({1.0f, 0.0f});
    EXPECT_NEAR(rotated.x, 0.0f, 1e-5f);
    EXPECT_NEAR(rotated.y, 1.0f, 1e-5f);

    const r2d::Mat3 inverse = composed.inverse();
    const r2d::Vec2 roundTrip = inverse.transformPoint(composedPoint);
    EXPECT_NEAR(roundTrip.x, 1.0f, 1e-5f);
    EXPECT_NEAR(roundTrip.y, 1.0f, 1e-5f);

    const r2d::Mat3 singular = r2d::Mat3::scale({0.0f, 1.0f});
    EXPECT_FLOAT_EQ(singular.inverse().m[0][0], 1.0f);
}

TEST(ColorTest, PackingAndFactories) {
    const r2d::Color color = r2d::Color::rgba(1, 2, 3, 4);
    EXPECT_EQ(color.packedRGBA(), 0x04030201u);
    EXPECT_EQ(r2d::Color::white().packedRGBA(), 0xFFFFFFFFu);
    EXPECT_EQ(r2d::Color::transparent().packedRGBA(), 0x00000000u);
}

TEST(CameraTest, DefaultAndPan) {
    const r2d::Camera2D camera;
    const r2d::Vec2 center = camera.worldToScreen({0.0f, 0.0f});
    EXPECT_FLOAT_EQ(center.x, 240.0f);
    EXPECT_FLOAT_EQ(center.y, 135.0f);

    const r2d::Camera2D panned = makeCamera(10.0f, 20.0f);
    const r2d::Vec2 pannedCenter = panned.worldToScreen({10.0f, 20.0f});
    EXPECT_FLOAT_EQ(pannedCenter.x, 50.0f);
    EXPECT_FLOAT_EQ(pannedCenter.y, 50.0f);

    const r2d::Vec2 origin = panned.worldToScreen({0.0f, 0.0f});
    EXPECT_FLOAT_EQ(origin.x, 40.0f);
    EXPECT_FLOAT_EQ(origin.y, 30.0f);

    const r2d::Vec2 roundTrip = panned.screenToWorld({40.0f, 30.0f});
    EXPECT_NEAR(roundTrip.x, 0.0f, 1e-5f);
    EXPECT_NEAR(roundTrip.y, 0.0f, 1e-5f);
}

TEST(CameraTest, ZoomRotationAndBounds) {
    r2d::Camera2D camera;
    camera.viewport = {100.0f, 100.0f};
    camera.zoom = 2.0f;
    const r2d::Vec2 zoomed = camera.worldToScreen({1.0f, 0.0f});
    EXPECT_FLOAT_EQ(zoomed.x, 52.0f);
    EXPECT_FLOAT_EQ(zoomed.y, 50.0f);

    camera.zoom = 1.0f;
    camera.rotation = 3.14159265358979323846f * 0.5f;
    const r2d::Vec2 rotated = camera.worldToScreen({1.0f, 0.0f});
    EXPECT_NEAR(rotated.x, 50.0f, 1e-5f);
    EXPECT_NEAR(rotated.y, 49.0f, 1e-5f);

    const r2d::Camera2D panned = makeCamera(10.0f, 20.0f, 100.0f, 50.0f);
    const r2d::Rect bounds = panned.worldBounds();
    EXPECT_FLOAT_EQ(bounds.x, -40.0f);
    EXPECT_FLOAT_EQ(bounds.y, -5.0f);
    EXPECT_FLOAT_EQ(bounds.width, 100.0f);
    EXPECT_FLOAT_EQ(bounds.height, 50.0f);

    r2d::Camera2D rotatedCamera;
    rotatedCamera.viewport = {100.0f, 50.0f};
    rotatedCamera.rotation = 3.14159265358979323846f * 0.5f;
    const r2d::Rect rotatedBounds = rotatedCamera.worldBounds();
    EXPECT_NEAR(rotatedBounds.x, -25.0f, 1e-5f);
    EXPECT_NEAR(rotatedBounds.y, -50.0f, 1e-5f);
    EXPECT_NEAR(rotatedBounds.width, 50.0f, 1e-5f);
    EXPECT_NEAR(rotatedBounds.height, 100.0f, 1e-5f);

    EXPECT_TRUE(panned.visible({0.0f, 0.0f, 10.0f, 10.0f}));
    EXPECT_FALSE(panned.visible({200.0f, 200.0f, 10.0f, 10.0f}));
    EXPECT_FALSE(panned.visible({-60.0f, 0.0f, 5.0f, 10.0f}));
    EXPECT_TRUE(panned.visible({-60.0f, 0.0f, 5.0f, 10.0f}, 20.0f));
}

TEST(CameraTest, PixelPerfectSnapping) {
    r2d::Camera2D camera;
    camera.viewport = {100.0f, 100.0f};
    camera.position = {0.4f, 0.4f};
    camera.pixelPerfect = true;
    const r2d::Vec2 snapped = camera.snappedPosition();
    EXPECT_FLOAT_EQ(snapped.x, 0.0f);
    EXPECT_FLOAT_EQ(snapped.y, 0.0f);

    camera.position = {0.6f, 0.6f};
    const r2d::Vec2 rounded = camera.snappedPosition();
    EXPECT_FLOAT_EQ(rounded.x, 1.0f);
    EXPECT_FLOAT_EQ(rounded.y, 1.0f);

    camera.zoom = 2.0f;
    camera.position = {0.3f, 0.3f};
    const r2d::Vec2 halfPixel = camera.snappedPosition();
    EXPECT_FLOAT_EQ(halfPixel.x, 0.5f);
    EXPECT_FLOAT_EQ(halfPixel.y, 0.5f);

    camera.pixelPerfect = false;
    EXPECT_FLOAT_EQ(camera.snappedPosition().x, 0.3f);

    camera.pixelPerfect = true;
    const r2d::Vec2 screen = camera.worldToScreen({0.5f, 0.5f});
    EXPECT_FLOAT_EQ(screen.x, 50.0f);
    EXPECT_FLOAT_EQ(screen.y, 50.0f);

    const r2d::Vec2 snappedScreen = camera.snapScreen({1.4f, 2.6f});
    EXPECT_FLOAT_EQ(snappedScreen.x, 1.0f);
    EXPECT_FLOAT_EQ(snappedScreen.y, 3.0f);
    camera.pixelPerfect = false;
    const r2d::Vec2 unsnapped = camera.snapScreen({1.4f, 2.6f});
    EXPECT_FLOAT_EQ(unsnapped.x, 1.4f);
    EXPECT_FLOAT_EQ(unsnapped.y, 2.6f);
}

TEST(CameraTest, InvalidConfigurationIsEmpty) {
    r2d::Camera2D camera;
    camera.zoom = 0.0f;
    EXPECT_FALSE(camera.valid());
    EXPECT_FALSE(camera.worldBounds().valid());
    EXPECT_FALSE(camera.visible({0.0f, 0.0f, 10.0f, 10.0f}));
    EXPECT_FLOAT_EQ(camera.viewMatrix().m[0][0], 1.0f);

    camera.zoom = 1.0f;
    camera.viewport = {0.0f, 100.0f};
    EXPECT_FALSE(camera.valid());
}

TEST(AtlasTest, UvRectsAndValidation) {
    r2d::Atlas atlas;
    const auto pageId = atlas.addPage({r2d::TextureHandle{7}, 100, 200});
    ASSERT_TRUE(pageId.has_value());
    EXPECT_EQ(pageId->id, 1u);

    r2d::AtlasRegion region;
    region.page = *pageId;
    region.source = {10.0f, 20.0f, 30.0f, 40.0f};
    const auto regionId = atlas.addRegion(region);
    ASSERT_TRUE(regionId.has_value());
    EXPECT_EQ(regionId->id, 1u);
    EXPECT_TRUE(atlas.valid());

    const r2d::Rect exact = atlas.uvRect(*regionId, 0.0f);
    EXPECT_FLOAT_EQ(exact.x, 0.1f);
    EXPECT_FLOAT_EQ(exact.y, 0.1f);
    EXPECT_FLOAT_EQ(exact.width, 0.3f);
    EXPECT_FLOAT_EQ(exact.height, 0.2f);

    const r2d::Rect inset = atlas.uvRect(*regionId);
    EXPECT_FLOAT_EQ(inset.x, 0.105f);
    EXPECT_FLOAT_EQ(inset.y, 0.1025f);
    EXPECT_FLOAT_EQ(inset.width, 0.29f);
    EXPECT_FLOAT_EQ(inset.height, 0.195f);

    const r2d::Rect missing = atlas.uvRect(r2d::AtlasRegionId{99});
    EXPECT_FALSE(missing.valid());

    r2d::AtlasRegion outside;
    outside.page = *pageId;
    outside.source = {90.0f, 190.0f, 30.0f, 30.0f};
    EXPECT_FALSE(atlas.addRegion(outside).has_value());

    r2d::AtlasRegion nineSlice;
    nineSlice.page = *pageId;
    nineSlice.source = {0.0f, 0.0f, 20.0f, 20.0f};
    nineSlice.nineSlice = {4, 4, 4, 4};
    EXPECT_TRUE(atlas.addRegion(nineSlice).has_value());
}

TEST(DrawListTest, StoresItemsLightsAndCamera) {
    r2d::DrawList list;
    EXPECT_TRUE(list.empty());

    list.addSprite(makeSprite(r2d::TextureHandle{1}, kRed));
    list.addQuad({{0.0f, 0.0f, 10.0f, 10.0f}, kGreen});
    list.addText({r2d::FontHandle{1}, "hello", {0.0f, 0.0f}});
    list.addLight({r2d::LightKind::Point, {0.0f, 0.0f}, 10.0f, kBlue, 1.0f});

    EXPECT_EQ(list.size(), 3u);
    EXPECT_EQ(list.lights().size(), 1u);
    EXPECT_EQ(list.items()[0].kind(), r2d::DrawItem::Kind::Sprite);
    EXPECT_EQ(list.items()[1].kind(), r2d::DrawItem::Kind::Quad);
    EXPECT_EQ(list.items()[2].kind(), r2d::DrawItem::Kind::Text);

    list.camera().position = {5.0f, 5.0f};
    list.clear();
    EXPECT_TRUE(list.empty());
    EXPECT_TRUE(list.lights().empty());
    EXPECT_FLOAT_EQ(list.camera().position.x, 5.0f);
}

TEST(BatcherTest, SingleSpriteGeometry) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));
    list.addSprite(makeSprite(r2d::TextureHandle{1}, kRed));

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    const r2d::BatchStats& stats = batcher.stats();

    EXPECT_EQ(stats.itemCount, 1u);
    EXPECT_EQ(stats.spriteCount, 1u);
    EXPECT_EQ(stats.culledCount, 0u);
    EXPECT_EQ(stats.batchCount, 1u);
    EXPECT_EQ(stats.vertexCount, 4u);
    EXPECT_EQ(stats.indexCount, 6u);
    EXPECT_EQ(stats.invalidCount, 0u);

    const r2d::BatchData& data = batcher.data();
    ASSERT_EQ(data.batches.size(), 1u);
    EXPECT_EQ(data.batches[0].texture, r2d::TextureHandle{1});
    EXPECT_EQ(data.batches[0].material, r2d::MaterialId::Unlit);
    EXPECT_EQ(data.batches[0].blend, r2d::BlendMode::Alpha);
    EXPECT_EQ(data.batches[0].firstIndex, 0u);
    EXPECT_EQ(data.batches[0].indexCount, 6u);

    ASSERT_EQ(data.vertices.size(), 4u);
    EXPECT_FLOAT_EQ(data.vertices[0].x, 0.0f);
    EXPECT_FLOAT_EQ(data.vertices[0].y, 0.0f);
    EXPECT_FLOAT_EQ(data.vertices[1].x, 100.0f);
    EXPECT_FLOAT_EQ(data.vertices[1].y, 0.0f);
    EXPECT_FLOAT_EQ(data.vertices[2].x, 100.0f);
    EXPECT_FLOAT_EQ(data.vertices[2].y, 100.0f);
    EXPECT_FLOAT_EQ(data.vertices[3].x, 0.0f);
    EXPECT_FLOAT_EQ(data.vertices[3].y, 100.0f);
    EXPECT_FLOAT_EQ(data.vertices[0].u, 0.0f);
    EXPECT_FLOAT_EQ(data.vertices[1].u, 1.0f);
    EXPECT_FLOAT_EQ(data.vertices[2].v, 1.0f);
    EXPECT_EQ(data.vertices[0].color, kRed.packedRGBA());

    const std::vector<std::uint32_t> expected = {0, 1, 2, 0, 2, 3};
    EXPECT_EQ(data.indices, expected);
}

TEST(BatcherTest, UvInsetAndSourceRect) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));
    r2d::SpriteDraw sprite = makeSprite(r2d::TextureHandle{1}, kRed);
    sprite.source = {10.0f, 10.0f, 20.0f, 20.0f};
    sprite.sourceInset = 0.5f;
    list.addSprite(sprite);

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    const r2d::BatchData& data = batcher.data();
    ASSERT_EQ(data.vertices.size(), 4u);
    EXPECT_FLOAT_EQ(data.vertices[0].u, 0.105f);
    EXPECT_FLOAT_EQ(data.vertices[0].v, 0.105f);
    EXPECT_FLOAT_EQ(data.vertices[1].u, 0.295f);
    EXPECT_FLOAT_EQ(data.vertices[1].v, 0.105f);
    EXPECT_FLOAT_EQ(data.vertices[2].u, 0.295f);
    EXPECT_FLOAT_EQ(data.vertices[2].v, 0.295f);
    EXPECT_FLOAT_EQ(data.vertices[3].u, 0.105f);
    EXPECT_FLOAT_EQ(data.vertices[3].v, 0.295f);
}

TEST(BatcherTest, RotatedSpriteAroundPivot) {
    r2d::DrawList list;
    list.setCamera(makeCamera(5.0f, 5.0f, 10.0f, 10.0f));
    r2d::SpriteDraw sprite = makeSprite(r2d::TextureHandle{1}, kRed);
    sprite.destination = {0.0f, 0.0f, 10.0f, 10.0f};
    sprite.rotation = 3.14159265358979323846f * 0.5f;
    list.addSprite(sprite);

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    const r2d::BatchData& data = batcher.data();
    ASSERT_EQ(data.vertices.size(), 4u);
    EXPECT_NEAR(data.vertices[0].x, 10.0f, 1e-4f);
    EXPECT_NEAR(data.vertices[0].y, 0.0f, 1e-4f);
    EXPECT_NEAR(data.vertices[1].x, 10.0f, 1e-4f);
    EXPECT_NEAR(data.vertices[1].y, 10.0f, 1e-4f);
    EXPECT_NEAR(data.vertices[2].x, 0.0f, 1e-4f);
    EXPECT_NEAR(data.vertices[2].y, 10.0f, 1e-4f);
    EXPECT_NEAR(data.vertices[3].x, 0.0f, 1e-4f);
    EXPECT_NEAR(data.vertices[3].y, 0.0f, 1e-4f);
}

TEST(BatcherTest, QuadGeometryAndBatchBreak) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));

    r2d::QuadDraw quad;
    quad.rect = {0.0f, 0.0f, 10.0f, 10.0f};
    quad.color = kGreen;
    list.addQuad(quad);

    r2d::SpriteDraw sprite = makeSprite(r2d::TextureHandle{1}, kRed);
    sprite.destination = {20.0f, 0.0f, 10.0f, 10.0f};
    list.addSprite(sprite);

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    EXPECT_EQ(batcher.stats().quadCount, 1u);
    EXPECT_EQ(batcher.stats().spriteCount, 1u);
    EXPECT_EQ(batcher.stats().batchCount, 2u);
    ASSERT_EQ(batcher.data().vertices.size(), 8u);
    EXPECT_FLOAT_EQ(batcher.data().vertices[0].x, 0.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[1].x, 10.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[2].y, 10.0f);
    EXPECT_EQ(batcher.data().vertices[0].color, kGreen.packedRGBA());
    EXPECT_FALSE(batcher.data().batches[0].texture.valid());
    EXPECT_EQ(batcher.data().batches[0].firstIndex, 0u);
    EXPECT_EQ(batcher.data().batches[1].texture, r2d::TextureHandle{1});
    EXPECT_EQ(batcher.data().batches[1].firstIndex, 6u);
}

TEST(BatcherTest, BreaksOnTextureMaterialAndBlend) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));

    r2d::SpriteDraw first = makeSprite(r2d::TextureHandle{1}, kRed);
    first.destination = {0.0f, 0.0f, 10.0f, 10.0f};
    r2d::SpriteDraw second = first;
    second.texture = r2d::TextureHandle{2};
    second.tint = kGreen;
    r2d::SpriteDraw third = first;
    third.tint = kBlue;
    list.addSprite(first);
    list.addSprite(second);
    list.addSprite(third);

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    ASSERT_EQ(batcher.data().batches.size(), 3u);
    EXPECT_EQ(batcher.data().batches[0].indexCount, 6u);
    EXPECT_EQ(batcher.data().batches[1].indexCount, 6u);
    EXPECT_EQ(batcher.data().batches[2].indexCount, 6u);
    EXPECT_EQ(batcher.data().vertices[0].color, kRed.packedRGBA());
    EXPECT_EQ(batcher.data().vertices[4].color, kGreen.packedRGBA());
    EXPECT_EQ(batcher.data().vertices[8].color, kBlue.packedRGBA());

    list.clear();
    list.setCamera(makeCamera(50.0f, 50.0f));
    r2d::SpriteDraw alpha = first;
    r2d::SpriteDraw additive = first;
    additive.blend = r2d::BlendMode::Additive;
    list.addSprite(alpha);
    list.addSprite(additive);
    batcher.build(list, list.camera());
    EXPECT_EQ(batcher.data().batches.size(), 2u);

    list.clear();
    list.setCamera(makeCamera(50.0f, 50.0f));
    r2d::SpriteDraw lit = first;
    lit.material = r2d::MaterialId::Lit;
    list.addSprite(first);
    list.addSprite(lit);
    batcher.build(list, list.camera());
    EXPECT_EQ(batcher.data().batches.size(), 2u);
}

TEST(BatcherTest, StableInsertionOrderForEqualKeys) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));

    r2d::SpriteDraw red = makeSprite(r2d::TextureHandle{1}, kRed);
    red.destination = {0.0f, 0.0f, 10.0f, 10.0f};
    r2d::SpriteDraw green = red;
    green.texture = r2d::TextureHandle{2};
    green.tint = kGreen;
    r2d::SpriteDraw blue = red;
    blue.tint = kBlue;
    list.addSprite(red);
    list.addSprite(green);
    list.addSprite(blue);

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    // Texture is a batch-break key, not a reorder key: insertion order wins.
    EXPECT_EQ(batcher.data().vertices[0].color, kRed.packedRGBA());
    EXPECT_EQ(batcher.data().vertices[4].color, kGreen.packedRGBA());
    EXPECT_EQ(batcher.data().vertices[8].color, kBlue.packedRGBA());
    EXPECT_EQ(batcher.data().batches.size(), 3u);
}

TEST(BatcherTest, SortsByLayerThenOrder) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));

    r2d::SpriteDraw red = makeSprite(r2d::TextureHandle{1}, kRed);
    red.destination = {0.0f, 0.0f, 10.0f, 10.0f};
    red.layer = 2;
    r2d::SpriteDraw green = red;
    green.tint = kGreen;
    green.layer = 1;
    r2d::SpriteDraw blue = red;
    blue.tint = kBlue;
    blue.layer = 1;
    blue.order = -1;

    list.addSprite(red);
    list.addSprite(green);
    list.addSprite(blue);

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    ASSERT_EQ(batcher.data().vertices.size(), 12u);
    EXPECT_EQ(batcher.data().vertices[0].color, kBlue.packedRGBA());
    EXPECT_EQ(batcher.data().vertices[4].color, kGreen.packedRGBA());
    EXPECT_EQ(batcher.data().vertices[8].color, kRed.packedRGBA());
}

TEST(BatcherTest, YSortAndNonYsortOrdering) {
    r2d::DrawList list;
    list.setCamera(makeCamera(0.0f, 0.0f));
    list.camera().viewport = {100.0f, 100.0f};

    r2d::SpriteDraw low = makeSprite(r2d::TextureHandle{1}, kRed);
    low.destination = {-5.0f, 0.0f, 10.0f, 10.0f};
    low.ySort = true;

    r2d::SpriteDraw high = makeSprite(r2d::TextureHandle{1}, kGreen);
    high.destination = {-5.0f, 20.0f, 10.0f, 10.0f};
    high.ySort = true;

    r2d::SpriteDraw ui = makeSprite(r2d::TextureHandle{1}, kBlue);
    ui.destination = {-5.0f, -20.0f, 10.0f, 10.0f};
    ui.ySort = false;

    list.addSprite(low);
    list.addSprite(high);
    list.addSprite(ui);

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    ASSERT_EQ(batcher.data().vertices.size(), 12u);
    // Non-y-sorted UI stays first; y-sorted sprites order by bottom edge.
    EXPECT_EQ(batcher.data().vertices[0].color, kBlue.packedRGBA());
    EXPECT_EQ(batcher.data().vertices[4].color, kRed.packedRGBA());
    EXPECT_EQ(batcher.data().vertices[8].color, kGreen.packedRGBA());
}

TEST(BatcherTest, CullsOutsideAndKeepsPartialSprites) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));

    r2d::SpriteDraw outside = makeSprite(r2d::TextureHandle{1}, kRed);
    outside.destination = {200.0f, 200.0f, 10.0f, 10.0f};
    r2d::SpriteDraw partial = makeSprite(r2d::TextureHandle{1}, kGreen);
    partial.destination = {90.0f, 90.0f, 20.0f, 20.0f};
    list.addSprite(outside);
    list.addSprite(partial);

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    EXPECT_EQ(batcher.stats().itemCount, 2u);
    EXPECT_EQ(batcher.stats().culledCount, 1u);
    EXPECT_EQ(batcher.stats().spriteCount, 1u);
    EXPECT_EQ(batcher.stats().batchCount, 1u);
    EXPECT_EQ(batcher.data().vertices[0].color, kGreen.packedRGBA());
}

TEST(BatcherTest, TextBatchesGlyphQuadsAndBreaksOnAtlasTexture) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));

    r2d::SpriteDraw red = makeSprite(r2d::TextureHandle{1}, kRed);
    red.destination = {0.0f, 0.0f, 10.0f, 10.0f};
    r2d::SpriteDraw green = red;
    green.tint = kGreen;
    green.destination = {20.0f, 0.0f, 10.0f, 10.0f};
    list.addSprite(red);
    list.addText({r2d::kEmbeddedPixelFont, "A B", {0.0f, 0.0f}, kBlue});
    list.addSprite(green);

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    EXPECT_EQ(batcher.stats().textCount, 1u);
    EXPECT_EQ(batcher.stats().glyphCount, 2u);
    EXPECT_EQ(batcher.stats().skippedTextCount, 0u);
    EXPECT_EQ(batcher.stats().batchCount, 3u);
    ASSERT_EQ(batcher.data().vertices.size(), 16u);
    EXPECT_EQ(batcher.data().vertices[0].color, kRed.packedRGBA());
    // "A" cell (col 1, row 2) at virtual-screen (0, 0).
    EXPECT_FLOAT_EQ(batcher.data().vertices[4].x, 0.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[4].y, 0.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[4].u, 8.0f / 128.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[4].v, 16.0f / 48.0f);
    EXPECT_EQ(batcher.data().vertices[4].color, kBlue.packedRGBA());
    // Space advances 6 virtual pixels; "B" cell is col 2, row 2.
    EXPECT_FLOAT_EQ(batcher.data().vertices[8].x, 12.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[8].u, 16.0f / 128.0f);
    EXPECT_EQ(batcher.data().batches[1].texture, r2d::kEmbeddedPixelFontTexture);
    EXPECT_EQ(batcher.data().batches[1].material, r2d::MaterialId::Unlit);
    EXPECT_EQ(batcher.data().batches[1].blend, r2d::BlendMode::Alpha);
    EXPECT_EQ(batcher.data().batches[2].texture, r2d::TextureHandle{1});
    EXPECT_EQ(batcher.data().vertices[12].color, kGreen.packedRGBA());
}

TEST(FontTest, EmbeddedMetricsAtlasAndFallback) {
    const r2d::BitmapFont& font = r2d::embeddedPixelFont();
    ASSERT_TRUE(font.valid());
    EXPECT_EQ(font.atlasTexture, r2d::kEmbeddedPixelFontTexture);
    EXPECT_EQ(font.atlasWidth, 128u);
    EXPECT_EQ(font.atlasHeight, 48u);
    EXPECT_EQ(font.cellWidth, 8u);
    EXPECT_EQ(font.cellHeight, 8u);
    EXPECT_EQ(font.columns, 16u);
    EXPECT_EQ(font.firstCodepoint, 32u);
    EXPECT_FLOAT_EQ(font.lineHeight, 8.0f);
    ASSERT_EQ(font.glyphs.size(), 95u);

    const r2d::Glyph space = font.glyph(' ');
    EXPECT_FALSE(space.visible);
    EXPECT_FLOAT_EQ(space.advance, 6.0f);

    const r2d::Glyph letterA = font.glyph('A');
    EXPECT_TRUE(letterA.visible);
    EXPECT_FLOAT_EQ(letterA.advance, 6.0f);
    EXPECT_FLOAT_EQ(letterA.source.x, 8.0f);
    EXPECT_FLOAT_EQ(letterA.source.y, 16.0f);
    EXPECT_FLOAT_EQ(letterA.source.width, 6.0f);
    EXPECT_FLOAT_EQ(letterA.source.height, 8.0f);

    const r2d::Glyph question = font.glyph('?');
    EXPECT_FLOAT_EQ(question.source.x, 120.0f);
    EXPECT_FLOAT_EQ(question.source.y, 8.0f);
    const r2d::Glyph fallback = font.glyph(0x00E9u);
    EXPECT_FLOAT_EQ(fallback.source.x, question.source.x);
    EXPECT_FLOAT_EQ(fallback.source.y, question.source.y);

    const std::vector<std::uint8_t>& pixels = r2d::embeddedPixelFontAtlasPixels();
    ASSERT_EQ(pixels.size(), 128u * 48u * 4u);
    // 'A' row 0 is 00100; the center column is opaque, the left column clear.
    const std::size_t center = (16u * 128u + 10u) * 4u;
    const std::size_t left = (16u * 128u + 8u) * 4u;
    EXPECT_EQ(pixels[center + 3], 255u);
    EXPECT_EQ(pixels[left + 3], 0u);
    EXPECT_EQ(pixels[center + 0], 255u);
}

TEST(BatcherTest, TextNewlinesTabsColorsAndMissingFont) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));
    r2d::TextDraw multiline;
    multiline.font = r2d::kEmbeddedPixelFont;
    multiline.text = "A\nB";
    multiline.position = {5.0f, 5.0f};
    multiline.scale = 2.0f;
    list.addText(multiline);

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    EXPECT_EQ(batcher.stats().glyphCount, 2u);
    ASSERT_EQ(batcher.data().vertices.size(), 8u);
    // Camera 50,50 viewport 100 -> world (5,5) maps to (5,5).
    EXPECT_FLOAT_EQ(batcher.data().vertices[0].x, 5.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[0].y, 5.0f);
    // Scaled glyph is 12x16; second line advances lineHeight(8)*scale(2)=16.
    EXPECT_FLOAT_EQ(batcher.data().vertices[4].x, 5.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[4].y, 21.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[2].x, 17.0f);

    list.clear();
    list.setCamera(makeCamera(50.0f, 50.0f));
    list.addText({r2d::kEmbeddedPixelFont, "A\tB", {5.0f, 5.0f}});
    batcher.build(list, list.camera());
    ASSERT_EQ(batcher.data().vertices.size(), 8u);
    // A advances 6, tab jumps to column 4 (18 more), B starts at x=5+24.
    EXPECT_FLOAT_EQ(batcher.data().vertices[4].x, 29.0f);

    list.clear();
    list.setCamera(makeCamera(50.0f, 50.0f));
    list.addText({r2d::kEmbeddedPixelFont, " ", {5.0f, 5.0f}});
    batcher.build(list, list.camera());
    EXPECT_EQ(batcher.stats().textCount, 1u);
    EXPECT_EQ(batcher.stats().glyphCount, 0u);
    EXPECT_EQ(batcher.stats().skippedTextCount, 1u);
    EXPECT_EQ(batcher.stats().invalidCount, 0u);

    list.clear();
    list.setCamera(makeCamera(50.0f, 50.0f));
    list.addText({r2d::kNoFont, "hello", {5.0f, 5.0f}});
    batcher.build(list, list.camera());
    EXPECT_EQ(batcher.stats().textCount, 1u);
    EXPECT_EQ(batcher.stats().glyphCount, 0u);
    EXPECT_EQ(batcher.stats().skippedTextCount, 1u);
    EXPECT_EQ(batcher.stats().invalidCount, 1u);
    EXPECT_TRUE(batcher.data().empty());
}

TEST(BatcherTest, TextUtf8FallbackAndCulling) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));
    // U+00E9 is not in the ASCII font, so it renders the '?' glyph.
    list.addText({r2d::kEmbeddedPixelFont, "\xC3\xA9", {5.0f, 5.0f}});
    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    ASSERT_EQ(batcher.stats().glyphCount, 1u);
    ASSERT_EQ(batcher.data().vertices.size(), 4u);
    EXPECT_FLOAT_EQ(batcher.data().vertices[0].u, 120.0f / 128.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[0].v, 8.0f / 48.0f);

    list.clear();
    list.setCamera(makeCamera(50.0f, 50.0f));
    list.addText({r2d::kEmbeddedPixelFont, "offscreen", {500.0f, 500.0f}});
    batcher.build(list, list.camera());
    EXPECT_EQ(batcher.stats().textCount, 0u);
    EXPECT_EQ(batcher.stats().culledCount, 1u);
    EXPECT_TRUE(batcher.data().empty());
}

TEST(BatcherTest, PixelPerfectSnapsSpritesQuadsAndText) {
    r2d::Camera2D camera;
    camera.viewport = {100.0f, 100.0f};

    r2d::DrawList list;
    list.setCamera(camera);
    r2d::SpriteDraw sprite = makeSprite(r2d::TextureHandle{1}, kRed);
    sprite.destination = {10.3f, 20.6f, 5.6f, 4.1f};
    list.addSprite(sprite);

    r2d::QuadBatcher batcher;
    batcher.build(list, camera);
    ASSERT_EQ(batcher.data().vertices.size(), 4u);
    EXPECT_FLOAT_EQ(batcher.data().vertices[0].x, 60.3f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[0].y, 70.6f);

    camera.pixelPerfect = true;
    list.setCamera(camera);
    batcher.build(list, camera);
    ASSERT_EQ(batcher.data().vertices.size(), 4u);
    EXPECT_FLOAT_EQ(batcher.data().vertices[0].x, 60.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[0].y, 71.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[1].x, 66.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[2].y, 75.0f);

    list.clear();
    list.setCamera(camera);
    r2d::QuadDraw quad;
    quad.rect = {10.3f, 10.3f, 10.4f, 5.6f};
    list.addQuad(quad);
    batcher.build(list, camera);
    ASSERT_EQ(batcher.data().vertices.size(), 4u);
    EXPECT_FLOAT_EQ(batcher.data().vertices[0].x, 60.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[0].y, 60.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[2].x, 71.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[2].y, 66.0f);

    list.clear();
    list.setCamera(camera);
    list.addText({r2d::kEmbeddedPixelFont, "hi", {10.3f, 10.6f}});
    batcher.build(list, camera);
    ASSERT_EQ(batcher.data().vertices.size(), 8u);
    EXPECT_FLOAT_EQ(batcher.data().vertices[0].x, 60.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[0].y, 61.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[2].x, 66.0f);
    EXPECT_FLOAT_EQ(batcher.data().vertices[2].y, 69.0f);

    // Rotated sprites keep their shape and snap the pivot translation.
    camera.pixelPerfect = false;
    list.clear();
    list.setCamera(camera);
    r2d::SpriteDraw rotated = makeSprite(r2d::TextureHandle{1}, kRed);
    rotated.destination = {10.3f, 10.3f, 10.0f, 10.0f};
    rotated.rotation = 3.14159265358979323846f * 0.5f;
    list.addSprite(rotated);
    batcher.build(list, camera);
    const std::vector<r2d::Vertex> unrotated = batcher.data().vertices;

    camera.pixelPerfect = true;
    list.setCamera(camera);
    batcher.build(list, camera);
    ASSERT_EQ(batcher.data().vertices.size(), 4u);
    for (std::size_t index = 0; index < 4; ++index) {
        EXPECT_NEAR(batcher.data().vertices[index].x, unrotated[index].x - 0.3f, 1e-4f);
        EXPECT_NEAR(batcher.data().vertices[index].y, unrotated[index].y - 0.3f, 1e-4f);
    }
}

TEST(BatcherTest, TextSnapshotIsDeterministic) {
    r2d::DrawList list;
    r2d::Camera2D camera;
    camera.position = {240.0f, 135.0f};
    camera.viewport = {480.0f, 270.0f};
    camera.pixelPerfect = true;
    list.setCamera(camera);
    list.addText({r2d::kEmbeddedPixelFont, "Voyabon 1.0\nPixel Cards", {10.3f, 20.6f}, kRed});

    r2d::QuadBatcher first;
    first.build(list, list.camera());
    r2d::QuadBatcher second;
    second.build(list, list.camera());

    EXPECT_EQ(first.stats().glyphCount, 20u);
    EXPECT_EQ(first.stats().batchCount, 1u);
    EXPECT_EQ(first.stats().vertexCount, 80u);
    EXPECT_EQ(first.stats().indexCount, 120u);
    EXPECT_EQ(first.data().vertices, second.data().vertices);
    EXPECT_EQ(first.data().indices, second.data().indices);
    const std::uint64_t vertexHash = r2d::hashVertexData(first.data().vertices);
    const std::uint64_t indexHash = r2d::hashIndexData(first.data().indices);
    EXPECT_EQ(vertexHash, 0x8de9cec1b1acc631ull);
    EXPECT_EQ(indexHash, 0x35e3ac96f19df5a5ull);
}

TEST(CompositeLayoutTest, CommonIntegerScales) {
    const r2d::CompositeLayout hd = r2d::computeCompositeLayout(1280, 720, 480, 270);
    ASSERT_TRUE(hd.valid());
    EXPECT_EQ(hd.outputWidth, 1280u);
    EXPECT_EQ(hd.outputHeight, 720u);
    EXPECT_FLOAT_EQ(hd.scale, 2.0f);
    EXPECT_TRUE(hd.integerScale);
    EXPECT_FALSE(hd.downscaled);
    EXPECT_FLOAT_EQ(hd.viewport.x, 160.0f);
    EXPECT_FLOAT_EQ(hd.viewport.y, 90.0f);
    EXPECT_FLOAT_EQ(hd.viewport.width, 960.0f);
    EXPECT_FLOAT_EQ(hd.viewport.height, 540.0f);

    const r2d::CompositeLayout full = r2d::computeCompositeLayout(1920, 1080, 480, 270);
    EXPECT_FLOAT_EQ(full.scale, 4.0f);
    EXPECT_FLOAT_EQ(full.viewport.x, 0.0f);
    EXPECT_FLOAT_EQ(full.viewport.y, 0.0f);
    EXPECT_FLOAT_EQ(full.viewport.width, 1920.0f);
    EXPECT_FLOAT_EQ(full.viewport.height, 1080.0f);

    const r2d::CompositeLayout uhd = r2d::computeCompositeLayout(2560, 1440, 480, 270);
    EXPECT_FLOAT_EQ(uhd.scale, 5.0f);
    EXPECT_FLOAT_EQ(uhd.viewport.x, 80.0f);
    EXPECT_FLOAT_EQ(uhd.viewport.y, 45.0f);
    EXPECT_FLOAT_EQ(uhd.viewport.width, 2400.0f);
    EXPECT_FLOAT_EQ(uhd.viewport.height, 1350.0f);
}

TEST(CompositeLayoutTest, OddSizesCenterWithFloorOffset) {
    const r2d::CompositeLayout odd = r2d::computeCompositeLayout(1001, 701, 480, 270);
    ASSERT_TRUE(odd.valid());
    EXPECT_FLOAT_EQ(odd.scale, 2.0f);
    EXPECT_FLOAT_EQ(odd.viewport.x, 20.0f);
    EXPECT_FLOAT_EQ(odd.viewport.y, 80.0f);
    EXPECT_FLOAT_EQ(odd.viewport.width, 960.0f);
    EXPECT_FLOAT_EQ(odd.viewport.height, 540.0f);

    const r2d::CompositeLayout wide = r2d::computeCompositeLayout(1400, 500, 480, 270);
    ASSERT_TRUE(wide.valid());
    EXPECT_FLOAT_EQ(wide.scale, 1.0f);
    EXPECT_FLOAT_EQ(wide.viewport.x, 460.0f);
    EXPECT_FLOAT_EQ(wide.viewport.y, 115.0f);
    EXPECT_FLOAT_EQ(wide.viewport.width, 480.0f);
    EXPECT_FLOAT_EQ(wide.viewport.height, 270.0f);
}

TEST(CompositeLayoutTest, HighDpiUsesPhysicalPixels) {
    const r2d::CompositeLayout hidpi = r2d::computeCompositeLayout(640, 360, 480, 270, 1.5f);
    ASSERT_TRUE(hidpi.valid());
    EXPECT_EQ(hidpi.outputWidth, 960u);
    EXPECT_EQ(hidpi.outputHeight, 540u);
    EXPECT_FLOAT_EQ(hidpi.scale, 2.0f);
    EXPECT_FLOAT_EQ(hidpi.viewport.x, 0.0f);
    EXPECT_FLOAT_EQ(hidpi.viewport.y, 0.0f);
    EXPECT_FLOAT_EQ(hidpi.viewport.width, 960.0f);
    EXPECT_FLOAT_EQ(hidpi.viewport.height, 540.0f);

    const r2d::CompositeLayout retina = r2d::computeCompositeLayout(1280, 720, 480, 270, 2.0f);
    ASSERT_TRUE(retina.valid());
    EXPECT_EQ(retina.outputWidth, 2560u);
    EXPECT_EQ(retina.outputHeight, 1440u);
    EXPECT_FLOAT_EQ(retina.scale, 5.0f);
    EXPECT_FLOAT_EQ(retina.viewport.x, 80.0f);
    EXPECT_FLOAT_EQ(retina.viewport.y, 45.0f);
    EXPECT_FLOAT_EQ(retina.viewport.width, 2400.0f);
    EXPECT_FLOAT_EQ(retina.viewport.height, 1350.0f);

    const r2d::CompositeLayout scaled = r2d::computeCompositeLayout(1280, 720, 480, 270, 1.25f);
    EXPECT_EQ(scaled.outputWidth, 1600u);
    EXPECT_EQ(scaled.outputHeight, 900u);
    EXPECT_FLOAT_EQ(scaled.scale, 3.0f);
    EXPECT_FLOAT_EQ(scaled.viewport.x, 80.0f);
    EXPECT_FLOAT_EQ(scaled.viewport.y, 45.0f);
}

TEST(CompositeLayoutTest, FractionalNearestFallbackBelowVirtual) {
    const r2d::CompositeLayout small = r2d::computeCompositeLayout(320, 180, 480, 270);
    ASSERT_TRUE(small.valid());
    EXPECT_FALSE(small.integerScale);
    EXPECT_TRUE(small.downscaled);
    EXPECT_NEAR(small.scale, 2.0f / 3.0f, 1e-6f);
    EXPECT_FLOAT_EQ(small.viewport.x, 0.0f);
    EXPECT_FLOAT_EQ(small.viewport.y, 0.0f);
    EXPECT_FLOAT_EQ(small.viewport.width, 320.0f);
    EXPECT_FLOAT_EQ(small.viewport.height, 180.0f);

    const r2d::CompositeLayout odd = r2d::computeCompositeLayout(300, 200, 480, 270);
    ASSERT_TRUE(odd.valid());
    EXPECT_TRUE(odd.downscaled);
    EXPECT_FLOAT_EQ(odd.viewport.x, 0.0f);
    EXPECT_FLOAT_EQ(odd.viewport.y, 16.0f);
    EXPECT_FLOAT_EQ(odd.viewport.width, 300.0f);
    EXPECT_FLOAT_EQ(odd.viewport.height, 168.0f);

    const r2d::CompositeLayout tiny = r2d::computeCompositeLayout(100, 100, 480, 270);
    ASSERT_TRUE(tiny.valid());
    EXPECT_FLOAT_EQ(tiny.viewport.x, 0.0f);
    EXPECT_FLOAT_EQ(tiny.viewport.y, 22.0f);
    EXPECT_FLOAT_EQ(tiny.viewport.width, 100.0f);
    EXPECT_FLOAT_EQ(tiny.viewport.height, 56.0f);
}

TEST(CompositeLayoutTest, InvalidInputsReturnInvalidLayout) {
    EXPECT_FALSE(r2d::computeCompositeLayout(0, 720, 480, 270).valid());
    EXPECT_FALSE(r2d::computeCompositeLayout(1280, 0, 480, 270).valid());
    EXPECT_FALSE(r2d::computeCompositeLayout(1280, 720, 0, 270).valid());
    EXPECT_FALSE(r2d::computeCompositeLayout(1280, 720, 480, 0).valid());
    EXPECT_FALSE(r2d::computeCompositeLayout(1280, 720, 480, 270, 0.0f).valid());
    EXPECT_FALSE(r2d::computeCompositeLayout(1280, 720, 480, 270, -1.0f).valid());
    EXPECT_FALSE(
        r2d::computeCompositeLayout(1280, 720, 480, 270, std::numeric_limits<float>::quiet_NaN())
            .valid());
}

TEST(BatcherTest, ReportsInvalidSprites) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));
    r2d::SpriteDraw invalid = makeSprite(r2d::TextureHandle{}, kRed);
    invalid.destination = {0.0f, 0.0f, 10.0f, 10.0f};
    list.addSprite(invalid);

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    EXPECT_EQ(batcher.stats().invalidCount, 1u);
    EXPECT_EQ(batcher.stats().batchCount, 0u);
}

TEST(BatcherTest, ThousandSpritesBatchInOneCall) {
    r2d::DrawList list;
    r2d::Camera2D camera;
    camera.position = {240.0f, 135.0f};
    camera.viewport = {480.0f, 270.0f};
    list.setCamera(camera);

    for (int index = 0; index < 1000; ++index) {
        r2d::SpriteDraw sprite;
        sprite.texture = r2d::TextureHandle{1};
        sprite.textureSize = {8.0f, 8.0f};
        sprite.source = {0.0f, 0.0f, 8.0f, 8.0f};
        sprite.destination = {static_cast<float>(index % 40) * 8.0f,
                              static_cast<float>(index / 40) * 8.0f, 8.0f, 8.0f};
        sprite.tint = r2d::Color::rgba(static_cast<std::uint8_t>(index & 0xFF), 128, 64);
        list.addSprite(sprite);
    }

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    EXPECT_EQ(batcher.stats().itemCount, 1000u);
    EXPECT_EQ(batcher.stats().spriteCount, 1000u);
    EXPECT_EQ(batcher.stats().culledCount, 0u);
    EXPECT_EQ(batcher.stats().batchCount, 1u);
    EXPECT_EQ(batcher.stats().vertexCount, 4000u);
    EXPECT_EQ(batcher.stats().indexCount, 6000u);
    ASSERT_EQ(batcher.data().batches.size(), 1u);
    EXPECT_EQ(batcher.data().batches[0].indexCount, 6000u);
    EXPECT_EQ(batcher.data().vertices.front().x, 0.0f);
    EXPECT_EQ(batcher.data().vertices.front().y, 0.0f);
    EXPECT_EQ(batcher.data().vertices[3996].x, 312.0f);
    EXPECT_EQ(batcher.data().vertices[3996].y, 192.0f);
    EXPECT_EQ(batcher.data().indices.back(), 3999u);

    const std::uint64_t vertexHash = r2d::hashVertexData(batcher.data().vertices);
    const std::uint64_t indexHash = r2d::hashIndexData(batcher.data().indices);
    EXPECT_EQ(vertexHash, 0x1cffd96ec2b37c69ull);
    EXPECT_EQ(indexHash, 0x0938a3ce8d8806a5ull);
}

TEST(BatcherTest, ThousandAlternatingTexturesBreakEveryQuad) {
    r2d::DrawList list;
    r2d::Camera2D camera;
    camera.position = {240.0f, 135.0f};
    camera.viewport = {480.0f, 270.0f};
    list.setCamera(camera);

    for (int index = 0; index < 1000; ++index) {
        r2d::SpriteDraw sprite;
        sprite.texture = r2d::TextureHandle{index % 2 == 0 ? 1u : 2u};
        sprite.textureSize = {8.0f, 8.0f};
        sprite.source = {0.0f, 0.0f, 8.0f, 8.0f};
        sprite.destination = {static_cast<float>(index % 40) * 8.0f,
                              static_cast<float>(index / 40) * 8.0f, 8.0f, 8.0f};
        list.addSprite(sprite);
    }

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    EXPECT_EQ(batcher.stats().batchCount, 1000u);
    EXPECT_EQ(batcher.data().batches.size(), 1000u);
    EXPECT_EQ(batcher.data().batches.front().indexCount, 6u);
    EXPECT_EQ(batcher.data().batches.back().indexCount, 6u);
}

TEST(BatcherTest, IsDeterministicAcrossRebuilds) {
    r2d::DrawList list;
    r2d::Camera2D camera;
    camera.position = {240.0f, 135.0f};
    camera.viewport = {480.0f, 270.0f};
    list.setCamera(camera);

    for (int index = 0; index < 1000; ++index) {
        r2d::SpriteDraw sprite;
        sprite.texture = r2d::TextureHandle{static_cast<std::uint32_t>(index % 4 + 1)};
        sprite.textureSize = {8.0f, 8.0f};
        sprite.source = {0.0f, 0.0f, 8.0f, 8.0f};
        sprite.destination = {static_cast<float>(index % 40) * 8.0f,
                              static_cast<float>(index / 40) * 8.0f, 8.0f, 8.0f};
        sprite.layer = static_cast<std::uint32_t>(index % 3);
        sprite.order = index % 5;
        sprite.tint = r2d::Color::rgba(static_cast<std::uint8_t>(index & 0xFF), 64, 128);
        list.addSprite(sprite);
    }

    r2d::QuadBatcher first;
    first.build(list, list.camera());
    r2d::QuadBatcher second;
    second.build(list, list.camera());

    EXPECT_EQ(first.data().vertices, second.data().vertices);
    EXPECT_EQ(first.data().indices, second.data().indices);
    EXPECT_EQ(first.data().batches, second.data().batches);
    EXPECT_EQ(r2d::hashVertexData(first.data().vertices),
              r2d::hashVertexData(second.data().vertices));
}

TEST(RendererTest, NullDeviceCapturesFrameAndHashes) {
    r2d::NullDevice device;
    r2d::Renderer2D renderer(device);

    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));
    r2d::SpriteDraw first = makeSprite(r2d::TextureHandle{1}, kRed);
    first.destination = {0.0f, 0.0f, 10.0f, 10.0f};
    r2d::SpriteDraw second = first;
    second.destination = {20.0f, 0.0f, 10.0f, 10.0f};
    list.addSprite(first);
    list.addSprite(second);

    const r2d::FrameDesc frame{100, 100, r2d::kNoTexture};
    const r2d::RenderStats stats = renderer.render(list, frame);

    EXPECT_EQ(stats.drawCalls, 1u);
    EXPECT_EQ(stats.batches.batchCount, 1u);
    EXPECT_TRUE(stats.composite.valid());
    EXPECT_FLOAT_EQ(stats.composite.scale, 1.0f);
    EXPECT_TRUE(device.valid());
    EXPECT_FALSE(device.inFrame());
    EXPECT_EQ(device.frameCount(), 1u);
    EXPECT_EQ(device.liveTextureCount(), 1u);
    EXPECT_TRUE(renderer.sceneTarget().valid());
    EXPECT_EQ(renderer.sceneWidth(), 100u);
    EXPECT_EQ(renderer.sceneHeight(), 100u);

    const r2d::NullFrame& captured = device.lastFrame();
    EXPECT_EQ(captured.frame.width, 100u);
    EXPECT_EQ(captured.frame.height, 100u);
    EXPECT_EQ(captured.submissionCount, 1u);
    EXPECT_EQ(captured.data.vertices.size(), 8u);
    EXPECT_EQ(captured.data.indices.size(), 12u);
    EXPECT_EQ(captured.vertexHash, r2d::hashVertexData(renderer.batcher().data().vertices));
    EXPECT_EQ(captured.indexHash, r2d::hashIndexData(renderer.batcher().data().indices));
    EXPECT_TRUE(captured.hasScenePass);
    EXPECT_TRUE(captured.hasCompositePass);
    EXPECT_EQ(captured.scene.target, renderer.sceneTarget());
    EXPECT_EQ(captured.scene.width, 100u);
    EXPECT_EQ(captured.scene.height, 100u);
    EXPECT_EQ(captured.scene.format, r2d::TextureFormat::RGBA8);
    EXPECT_EQ(captured.scene.clearColor.packedRGBA(), r2d::Color::black().packedRGBA());
    EXPECT_EQ(captured.composite.source, renderer.sceneTarget());
    EXPECT_EQ(captured.composite.target, r2d::kNoTexture);
    EXPECT_FLOAT_EQ(captured.composite.layout.viewport.width, 100.0f);
    EXPECT_FLOAT_EQ(captured.composite.layout.viewport.height, 100.0f);
    EXPECT_EQ(captured.composite.clearColor.packedRGBA(), r2d::Color::black().packedRGBA());

    r2d::DrawList empty;
    empty.setCamera(makeCamera(50.0f, 50.0f));
    const r2d::RenderStats emptyStats = renderer.render(empty, frame);
    EXPECT_EQ(emptyStats.drawCalls, 0u);
    EXPECT_EQ(device.frameCount(), 2u);
    EXPECT_EQ(device.liveTextureCount(), 1u);
    EXPECT_TRUE(device.lastFrame().data.batches.empty());
    EXPECT_TRUE(device.lastFrame().hasScenePass);
    EXPECT_TRUE(device.lastFrame().hasCompositePass);
    EXPECT_TRUE(device.valid());
}

TEST(RendererTest, SceneTargetReuseResizeAndDestruction) {
    r2d::NullDevice device;
    r2d::TextureHandle firstHandle;
    {
        r2d::Renderer2D renderer(device);
        r2d::DrawList list;
        list.setCamera(makeCamera(50.0f, 50.0f));
        const r2d::FrameDesc frame{100, 100, r2d::kNoTexture};
        renderer.render(list, frame);
        firstHandle = renderer.sceneTarget();
        ASSERT_TRUE(firstHandle.valid());
        EXPECT_EQ(device.liveTextureCount(), 1u);
        ASSERT_NE(device.textureInfo(firstHandle), nullptr);
        EXPECT_EQ(device.textureInfo(firstHandle)->desc.usage,
                  r2d::TextureUsage::SampledRenderTarget);

        renderer.render(list, frame);
        EXPECT_EQ(renderer.sceneTarget(), firstHandle);
        EXPECT_EQ(device.liveTextureCount(), 1u);

        r2d::DrawList wide;
        wide.setCamera(makeCamera(50.0f, 50.0f, 200.0f, 100.0f));
        renderer.render(wide, frame);
        EXPECT_NE(renderer.sceneTarget(), firstHandle);
        EXPECT_EQ(renderer.sceneWidth(), 200u);
        EXPECT_EQ(device.liveTextureCount(), 1u);
        ASSERT_NE(device.textureInfo(firstHandle), nullptr);
        EXPECT_FALSE(device.textureInfo(firstHandle)->alive);
        EXPECT_TRUE(device.valid());
    }
    EXPECT_EQ(device.liveTextureCount(), 0u);
}

TEST(RendererTest, OptionsAndExternalTargetFlowToDevice) {
    r2d::NullDevice device;
    r2d::TextureDesc targetDesc;
    targetDesc.width = 64;
    targetDesc.height = 64;
    targetDesc.usage = r2d::TextureUsage::SampledRenderTarget;
    const r2d::TextureHandle external = device.createTexture(targetDesc, nullptr);
    ASSERT_TRUE(external.valid());

    r2d::DrawList list;
    list.setCamera(makeCamera(240.0f, 135.0f, 480.0f, 270.0f));
    r2d::RenderOptions options;
    options.clearColor = kRed;
    options.letterboxColor = kBlue;
    options.sceneTarget = external;
    const r2d::FrameDesc output{1280, 720, r2d::kNoTexture};

    r2d::RenderStats stats;
    {
        r2d::Renderer2D renderer(device);
        stats = renderer.render(list, list.camera(), output, options);
        EXPECT_EQ(renderer.sceneTarget(), r2d::kNoTexture);
        EXPECT_EQ(device.liveTextureCount(), 1u);
    }
    EXPECT_TRUE(device.valid());
    EXPECT_EQ(device.liveTextureCount(), 1u);

    const r2d::NullFrame& captured = device.lastFrame();
    EXPECT_EQ(captured.scene.target, external);
    EXPECT_EQ(captured.scene.clearColor.packedRGBA(), kRed.packedRGBA());
    EXPECT_EQ(captured.composite.source, external);
    EXPECT_EQ(captured.composite.clearColor.packedRGBA(), kBlue.packedRGBA());
    EXPECT_EQ(stats.composite.outputWidth, 1280u);
    EXPECT_EQ(stats.composite.outputHeight, 720u);
    EXPECT_FLOAT_EQ(stats.composite.scale, 2.0f);
    EXPECT_FLOAT_EQ(stats.composite.viewport.x, 160.0f);
    EXPECT_FLOAT_EQ(stats.composite.viewport.y, 90.0f);
    EXPECT_FLOAT_EQ(stats.composite.viewport.width, 960.0f);
    EXPECT_FLOAT_EQ(stats.composite.viewport.height, 540.0f);

    device.destroyTexture(external);
    EXPECT_EQ(device.liveTextureCount(), 0u);
    EXPECT_TRUE(device.valid());
}

TEST(RendererTest, NullDeviceRejectsInvalidPassAndResourceSequences) {
    r2d::NullDevice device;
    r2d::BatchData empty;

    // Submitting outside a scene pass is invalid.
    device.submitBatches(empty);
    EXPECT_FALSE(device.valid());

    device.reset();
    device.endFrame();
    EXPECT_FALSE(device.valid());

    device.reset();
    device.beginFrame({100, 100, r2d::kNoTexture});
    device.beginFrame({100, 100, r2d::kNoTexture});
    EXPECT_FALSE(device.valid());

    // Invalid texture creation and double destroy.
    device.reset();
    EXPECT_EQ(device.createTexture({0, 10}, nullptr), r2d::kNoTexture);
    EXPECT_FALSE(device.valid());
    r2d::TextureDesc sampled;
    sampled.width = 2;
    sampled.height = 2;
    sampled.usage = r2d::TextureUsage::Sampled;
    device.reset();
    EXPECT_EQ(device.createTexture(sampled, nullptr), r2d::kNoTexture);
    EXPECT_FALSE(device.valid());
    const std::uint8_t pixels[16] = {};
    const r2d::TextureHandle texture = device.createTexture(sampled, pixels);
    EXPECT_TRUE(texture.valid());
    EXPECT_TRUE(device.hasTexture(texture));
    EXPECT_NE(device.textureInfo(texture)->contentHash, 0u);
    device.destroyTexture(texture);
    device.destroyTexture(texture);
    EXPECT_FALSE(device.valid());

    // Pipeline lifecycle.
    device.reset();
    r2d::PipelineDesc pipelineDesc;
    pipelineDesc.kind = r2d::PipelineKind::Sprite;
    pipelineDesc.material = r2d::MaterialId::Unlit;
    pipelineDesc.blend = r2d::BlendMode::Alpha;
    const r2d::PipelineHandle pipeline = device.createPipeline(pipelineDesc);
    ASSERT_TRUE(pipeline.valid());
    EXPECT_TRUE(device.hasPipeline(pipeline));
    EXPECT_EQ(device.livePipelineCount(), 1u);
    ASSERT_NE(device.pipelineInfo(pipeline), nullptr);
    EXPECT_EQ(device.pipelineInfo(pipeline)->desc, pipelineDesc);
    device.destroyPipeline(pipeline);
    EXPECT_EQ(device.livePipelineCount(), 0u);
    device.destroyPipeline(pipeline);
    EXPECT_FALSE(device.valid());

    // Scene/composite pass order and handle validation.
    device.reset();
    r2d::TextureDesc sceneDesc;
    sceneDesc.width = 16;
    sceneDesc.height = 9;
    sceneDesc.usage = r2d::TextureUsage::SampledRenderTarget;
    const r2d::TextureHandle scene = device.createTexture(sceneDesc, nullptr);
    ASSERT_TRUE(scene.valid());

    device.beginFrame({32, 18, r2d::kNoTexture});
    r2d::ScenePassDesc scenePass;
    scenePass.target = scene;
    scenePass.width = 16;
    scenePass.height = 9;
    device.beginScenePass(scenePass);
    device.beginScenePass(scenePass);
    EXPECT_FALSE(device.valid());

    device.reset();
    sceneDesc.usage = r2d::TextureUsage::SampledRenderTarget;
    const r2d::TextureHandle freshScene = device.createTexture(sceneDesc, nullptr);
    device.beginFrame({32, 18, r2d::kNoTexture});
    scenePass.target = freshScene;
    device.beginScenePass(scenePass);
    device.endScenePass();
    r2d::CompositePassDesc composite;
    composite.source = freshScene;
    composite.layout = r2d::computeCompositeLayout(32, 18, 16, 9);
    composite.layout = r2d::computeCompositeLayout(16, 9, 16, 9);
    device.composite(composite);
    device.composite(composite);
    EXPECT_FALSE(device.valid());

    device.reset();
    const r2d::TextureHandle finalScene = device.createTexture(sceneDesc, nullptr);
    device.beginFrame({16, 9, r2d::kNoTexture});
    scenePass.target = finalScene;
    device.beginScenePass(scenePass);
    device.endScenePass();
    device.endFrame();
    EXPECT_FALSE(device.valid());

    device.reset();
    const r2d::TextureHandle lastScene = device.createTexture(sceneDesc, nullptr);
    device.beginFrame({16, 9, r2d::kNoTexture});
    scenePass.target = lastScene;
    scenePass.width = 0;
    device.beginScenePass(scenePass);
    EXPECT_FALSE(device.valid());
}

TEST(RendererTest, TypicalSceneDrawCallBudget) {
    for (const std::size_t spriteCount : {1000U, 2000U}) {
        const r2d::DrawList list = buildTypicalCardScene(spriteCount);
        r2d::NullDevice device;
        r2d::Renderer2D renderer(device);
        const r2d::RenderStats stats =
            renderer.render(list, list.camera(), r2d::FrameDesc{1280, 720, r2d::kNoTexture});

        EXPECT_EQ(stats.batches.itemCount, spriteCount + 34U);
        EXPECT_EQ(stats.batches.spriteCount, spriteCount);
        EXPECT_EQ(stats.batches.culledCount, 0U);
        EXPECT_EQ(stats.batches.batchCount, 4U);
        EXPECT_EQ(stats.drawCalls, 4U);
        EXPECT_LT(stats.drawCalls, 20U);
        EXPECT_TRUE(stats.composite.valid());
        EXPECT_FLOAT_EQ(stats.composite.scale, 2.0f);
        EXPECT_TRUE(device.valid());
        EXPECT_EQ(device.lastFrame().data.batches.size(), stats.drawCalls);
        EXPECT_EQ(device.lastFrame().data.vertices.size(), stats.batches.vertexCount);
        EXPECT_EQ(device.lastFrame().data.indices.size(), stats.batches.indexCount);
    }
}

TEST(RendererTest, WorstCaseSceneDrawCallBudget) {
    constexpr std::size_t kSprites = 2000U;
    constexpr std::uint32_t kLayers = 40U;
    const r2d::DrawList list = buildWorstCaseCardScene(kSprites, kLayers);

    r2d::QuadBatcher first;
    first.build(list, list.camera());
    EXPECT_EQ(first.stats().spriteCount, kSprites);
    EXPECT_EQ(first.stats().culledCount, 0U);
    EXPECT_EQ(first.stats().batchCount, kLayers);
    EXPECT_EQ(first.data().batches.size(), kLayers);
    EXPECT_EQ(first.stats().vertexCount, kSprites * 4U);
    EXPECT_EQ(first.stats().indexCount, kSprites * 6U);

    r2d::NullDevice device;
    r2d::Renderer2D renderer(device);
    const r2d::RenderStats stats =
        renderer.render(list, list.camera(), r2d::FrameDesc{1280, 720, r2d::kNoTexture});
    EXPECT_EQ(stats.drawCalls, kLayers);
    EXPECT_LT(stats.drawCalls, 50U);
    EXPECT_TRUE(device.valid());
    EXPECT_EQ(device.lastFrame().data.batches.size(), kLayers);

    r2d::QuadBatcher second;
    second.build(list, list.camera());
    EXPECT_EQ(first.data().vertices, second.data().vertices);
    EXPECT_EQ(first.data().indices, second.data().indices);
    EXPECT_EQ(first.data().batches, second.data().batches);
}

TEST(BatcherTest, TwoThousandSpriteSceneIsDeterministic) {
    const r2d::DrawList list = buildTypicalCardScene(2000U);
    r2d::QuadBatcher first;
    first.build(list, list.camera());
    r2d::QuadBatcher second;
    second.build(list, list.camera());

    EXPECT_EQ(first.stats().itemCount, 2034U);
    EXPECT_EQ(first.stats().spriteCount, 2000U);
    EXPECT_EQ(first.stats().quadCount, 32U);
    EXPECT_EQ(first.stats().textCount, 2U);
    EXPECT_EQ(first.stats().culledCount, 0U);
    EXPECT_EQ(first.stats().batchCount, 4U);
    EXPECT_EQ(first.data().vertices, second.data().vertices);
    EXPECT_EQ(first.data().indices, second.data().indices);
    EXPECT_EQ(first.data().batches, second.data().batches);

    const std::uint64_t vertexHash = r2d::hashVertexData(first.data().vertices);
    const std::uint64_t indexHash = r2d::hashIndexData(first.data().indices);
    EXPECT_EQ(vertexHash, 0x2726dba3a4d30ee9ull);
    EXPECT_EQ(indexHash, 0xddae5ce10a844725ull);
}

TEST(RendererTest, TwoThousandSpriteFrameBudget) {
    const r2d::DrawList typical = buildTypicalCardScene(2000U);
    const r2d::DrawList worst = buildWorstCaseCardScene(2000U, 40U);
    constexpr int kFramesPerScene = 30;
    constexpr double kBudgetMs = 3000.0;

    r2d::NullDevice device;
    r2d::Renderer2D renderer(device);
    const r2d::FrameDesc frame{1280, 720, r2d::kNoTexture};
    const auto start = std::chrono::steady_clock::now();
    for (int index = 0; index < kFramesPerScene; ++index) {
        renderer.render(typical, typical.camera(), frame);
        renderer.render(worst, worst.camera(), frame);
    }
    const double elapsedMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();

    RecordProperty("frames", kFramesPerScene * 2);
    RecordProperty("elapsed_ms", static_cast<int>(elapsedMs));
    RecordProperty("budget_ms", static_cast<int>(kBudgetMs));
    EXPECT_TRUE(device.valid());
    EXPECT_EQ(device.frameCount(), static_cast<std::size_t>(kFramesPerScene * 2));
    EXPECT_LT(elapsedMs, kBudgetMs) << kFramesPerScene * 2 << " 2,000-sprite frames took "
                                    << elapsedMs << " ms (budget " << kBudgetMs << " ms)";
}

TEST(PaperProfileTest, QualityTiersAndDefaults) {
    EXPECT_EQ(r2d::kMaxForwardLights, 8u);
    EXPECT_EQ(r2d::maxForwardLights(r2d::QualityTier::Low), 0u);
    EXPECT_EQ(r2d::maxForwardLights(r2d::QualityTier::Medium), 4u);
    EXPECT_EQ(r2d::maxForwardLights(r2d::QualityTier::High), 8u);
    EXPECT_STREQ(r2d::qualityTierName(r2d::QualityTier::Low), "low");
    EXPECT_STREQ(r2d::qualityTierName(r2d::QualityTier::Medium), "medium");
    EXPECT_STREQ(r2d::qualityTierName(r2d::QualityTier::High), "high");
    EXPECT_STREQ(r2d::qualityTierName(static_cast<r2d::QualityTier>(7)), "unknown");
    EXPECT_FLOAT_EQ(r2d::kMaskedAlphaCutoff, 0.5f);
    EXPECT_EQ(r2d::kDefaultAmbientLight.packedRGBA(),
              r2d::Color::rgba(64, 64, 64, 255).packedRGBA());

    const r2d::LightingSettings settings;
    EXPECT_EQ(settings.qualityTier, r2d::QualityTier::Medium);
    EXPECT_EQ(settings.ambientColor.packedRGBA(), r2d::kDefaultAmbientLight.packedRGBA());
    const r2d::RenderOptions options;
    EXPECT_EQ(options.lighting.qualityTier, r2d::QualityTier::Medium);
}

TEST(BatcherTest, PaperMaterialsHaveDistinctBatchKeys) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));
    const r2d::MaterialId materials[] = {r2d::MaterialId::Unlit, r2d::MaterialId::Masked,
                                         r2d::MaterialId::Lit, r2d::MaterialId::Translucent};
    for (int index = 0; index < 4; ++index) {
        r2d::SpriteDraw sprite = makeSprite(r2d::TextureHandle{1}, kRed);
        sprite.destination = {0.0f, static_cast<float>(index * 10), 10.0f, 10.0f};
        sprite.material = materials[index];
        list.addSprite(sprite);
    }

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    ASSERT_EQ(batcher.data().batches.size(), 4u);
    for (int index = 0; index < 4; ++index) {
        EXPECT_EQ(batcher.data().batches[static_cast<std::size_t>(index)].material,
                  materials[index]);
        EXPECT_EQ(batcher.data().batches[static_cast<std::size_t>(index)].indexCount, 6u);
    }
}

TEST(BatcherTest, LitNormalMapBatchKey) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));

    r2d::SpriteDraw lit = makeSprite(r2d::TextureHandle{1}, kRed);
    lit.destination = {0.0f, 0.0f, 10.0f, 10.0f};
    lit.material = r2d::MaterialId::Lit;
    lit.blend = r2d::BlendMode::Opaque;
    list.addSprite(lit);
    r2d::SpriteDraw mapped = lit;
    mapped.normalTexture = r2d::TextureHandle{2};
    mapped.destination = {20.0f, 0.0f, 10.0f, 10.0f};
    list.addSprite(mapped);
    r2d::SpriteDraw mappedAgain = mapped;
    mappedAgain.destination = {40.0f, 0.0f, 10.0f, 10.0f};
    list.addSprite(mappedAgain);

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    ASSERT_EQ(batcher.data().batches.size(), 2u);
    EXPECT_EQ(batcher.data().batches[0].normalTexture, r2d::kNoTexture);
    EXPECT_EQ(batcher.data().batches[0].indexCount, 6u);
    EXPECT_EQ(batcher.data().batches[1].normalTexture, r2d::TextureHandle{2});
    EXPECT_EQ(batcher.data().batches[1].indexCount, 12u);

    // Non-Lit materials ignore normalTexture in the batch key and descriptor.
    r2d::DrawList unlit;
    unlit.setCamera(makeCamera(50.0f, 50.0f));
    r2d::SpriteDraw first = makeSprite(r2d::TextureHandle{1}, kRed);
    first.destination = {0.0f, 0.0f, 10.0f, 10.0f};
    first.normalTexture = r2d::TextureHandle{5};
    unlit.addSprite(first);
    r2d::SpriteDraw second = makeSprite(r2d::TextureHandle{1}, kGreen);
    second.destination = {20.0f, 0.0f, 10.0f, 10.0f};
    unlit.addSprite(second);

    r2d::QuadBatcher unlitBatcher;
    unlitBatcher.build(unlit, unlit.camera());
    EXPECT_EQ(unlitBatcher.stats().batchCount, 1u);
    EXPECT_EQ(unlitBatcher.data().batches[0].normalTexture, r2d::kNoTexture);
}

TEST(LightingTest, ConvertsPointAndGlobalLights) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f, 100.0f, 100.0f));
    list.addLight({r2d::LightKind::Point, {60.0f, 40.0f}, 5.0f, kRed, 0.25f});
    list.addLight({r2d::LightKind::Global, {123.0f, 456.0f}, 99.0f, kGreen, 2.0f});

    r2d::LightingStats stats;
    const r2d::LightingDesc desc =
        r2d::prepareLighting(list, list.camera(), r2d::LightingSettings{}, &stats);
    ASSERT_TRUE(desc.valid());
    EXPECT_EQ(desc.qualityTier, r2d::QualityTier::Medium);
    EXPECT_EQ(desc.ambientColor.packedRGBA(), r2d::kDefaultAmbientLight.packedRGBA());
    EXPECT_TRUE(desc.enabled);
    ASSERT_EQ(desc.lightCount, 2u);
    EXPECT_FLOAT_EQ(desc.lights[0].screenPosition.x, 60.0f);
    EXPECT_FLOAT_EQ(desc.lights[0].screenPosition.y, 40.0f);
    EXPECT_FLOAT_EQ(desc.lights[0].radius, 5.0f);
    EXPECT_EQ(desc.lights[0].color.packedRGBA(), kRed.packedRGBA());
    EXPECT_FLOAT_EQ(desc.lights[0].intensity, 0.25f);
    EXPECT_FALSE(desc.lights[0].global);
    EXPECT_TRUE(desc.lights[1].global);
    EXPECT_FLOAT_EQ(desc.lights[1].radius, 0.0f);
    EXPECT_FLOAT_EQ(desc.lights[1].screenPosition.x, 0.0f);
    EXPECT_FLOAT_EQ(desc.lights[1].screenPosition.y, 0.0f);
    EXPECT_EQ(desc.lights[1].color.packedRGBA(), kGreen.packedRGBA());
    EXPECT_FLOAT_EQ(desc.lights[1].intensity, 2.0f);
    EXPECT_EQ(stats.inputLightCount, 2u);
    EXPECT_EQ(stats.activeLightCount, 2u);
    EXPECT_EQ(stats.droppedLightCount, 0u);
    EXPECT_EQ(stats.ignoredLightCount, 0u);
    EXPECT_TRUE(stats.forwardLightingEnabled);
}

TEST(LightingTest, CapsByQualityTierAndIgnoresInvalid) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));
    for (int index = 0; index < 6; ++index) {
        list.addLight({r2d::LightKind::Point,
                       {10.0f + static_cast<float>(index), 10.0f},
                       5.0f,
                       kWhite,
                       1.0f});
    }
    list.addLight({r2d::LightKind::Spot, {10.0f, 10.0f}, 5.0f, kWhite, 1.0f});
    list.addLight({r2d::LightKind::Sprite, {10.0f, 10.0f}, 5.0f, kWhite, 1.0f});
    list.addLight({r2d::LightKind::Freeform, {10.0f, 10.0f}, 5.0f, kWhite, 1.0f});
    list.addLight({r2d::LightKind::Point,
                   {std::numeric_limits<float>::quiet_NaN(), 10.0f},
                   5.0f,
                   kWhite,
                   1.0f});
    list.addLight({r2d::LightKind::Point, {10.0f, 10.0f}, 0.0f, kWhite, 1.0f});
    list.addLight({r2d::LightKind::Point, {10.0f, 10.0f}, 5.0f, kWhite, -1.0f});

    r2d::LightingSettings settings;
    r2d::LightingStats mediumStats;
    const r2d::LightingDesc medium =
        r2d::prepareLighting(list, list.camera(), settings, &mediumStats);
    ASSERT_TRUE(medium.valid());
    EXPECT_EQ(mediumStats.inputLightCount, 12u);
    EXPECT_EQ(mediumStats.activeLightCount, 4u);
    EXPECT_EQ(mediumStats.droppedLightCount, 2u);
    EXPECT_EQ(mediumStats.ignoredLightCount, 6u);
    EXPECT_TRUE(mediumStats.forwardLightingEnabled);
    EXPECT_EQ(medium.lightCount, 4u);

    settings.qualityTier = r2d::QualityTier::High;
    r2d::LightingStats highStats;
    const r2d::LightingDesc high = r2d::prepareLighting(list, list.camera(), settings, &highStats);
    EXPECT_EQ(highStats.activeLightCount, 6u);
    EXPECT_EQ(highStats.droppedLightCount, 0u);
    EXPECT_EQ(highStats.ignoredLightCount, 6u);
    EXPECT_TRUE(highStats.forwardLightingEnabled);
    EXPECT_EQ(high.lightCount, 6u);

    settings.qualityTier = r2d::QualityTier::Low;
    r2d::LightingStats lowStats;
    const r2d::LightingDesc low = r2d::prepareLighting(list, list.camera(), settings, &lowStats);
    EXPECT_TRUE(low.valid());
    EXPECT_EQ(lowStats.activeLightCount, 0u);
    EXPECT_EQ(lowStats.droppedLightCount, 6u);
    EXPECT_EQ(lowStats.ignoredLightCount, 6u);
    EXPECT_FALSE(lowStats.forwardLightingEnabled);
    EXPECT_FALSE(low.enabled);
    EXPECT_EQ(low.lightCount, 0u);

    r2d::DrawList empty;
    empty.setCamera(list.camera());
    r2d::LightingStats emptyStats;
    const r2d::LightingDesc none =
        r2d::prepareLighting(empty, empty.camera(), r2d::LightingSettings{}, &emptyStats);
    EXPECT_TRUE(none.valid());
    EXPECT_FALSE(none.enabled);
    EXPECT_EQ(none.lightCount, 0u);
    EXPECT_EQ(emptyStats.inputLightCount, 0u);
    EXPECT_FALSE(emptyStats.forwardLightingEnabled);
}

TEST(RendererTest, LightingFlowsThroughScenePass) {
    r2d::NullDevice device;
    r2d::Renderer2D renderer(device);
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f, 100.0f, 100.0f));
    list.addLight({r2d::LightKind::Point, {60.0f, 40.0f}, 5.0f, kRed, 0.5f});
    list.addLight({r2d::LightKind::Point, {20.0f, 30.0f}, 8.0f, kGreen, 1.0f});

    r2d::RenderOptions options;
    options.lighting.qualityTier = r2d::QualityTier::High;
    options.lighting.ambientColor = r2d::Color::rgba(10, 20, 30, 255);
    const r2d::FrameDesc frame{100, 100, r2d::kNoTexture};
    const r2d::RenderStats stats = renderer.render(list, list.camera(), frame, options);
    EXPECT_TRUE(device.valid());
    EXPECT_EQ(stats.lighting.qualityTier, r2d::QualityTier::High);
    EXPECT_EQ(stats.lighting.inputLightCount, 2u);
    EXPECT_EQ(stats.lighting.activeLightCount, 2u);
    EXPECT_EQ(stats.lighting.droppedLightCount, 0u);
    EXPECT_EQ(stats.lighting.ignoredLightCount, 0u);
    EXPECT_TRUE(stats.lighting.forwardLightingEnabled);

    const r2d::ScenePassDesc& captured = device.lastFrame().scene;
    EXPECT_TRUE(captured.valid());
    EXPECT_EQ(captured.lighting.qualityTier, r2d::QualityTier::High);
    EXPECT_EQ(captured.lighting.ambientColor.packedRGBA(),
              r2d::Color::rgba(10, 20, 30, 255).packedRGBA());
    EXPECT_TRUE(captured.lighting.enabled);
    ASSERT_EQ(captured.lighting.lightCount, 2u);
    EXPECT_FLOAT_EQ(captured.lighting.lights[0].screenPosition.x, 60.0f);
    EXPECT_FLOAT_EQ(captured.lighting.lights[0].screenPosition.y, 40.0f);
    EXPECT_FLOAT_EQ(captured.lighting.lights[1].screenPosition.x, 20.0f);
    EXPECT_FLOAT_EQ(captured.lighting.lights[1].screenPosition.y, 30.0f);

    r2d::RenderOptions lowOptions = options;
    lowOptions.lighting.qualityTier = r2d::QualityTier::Low;
    const r2d::RenderStats lowStats = renderer.render(list, list.camera(), frame, lowOptions);
    EXPECT_TRUE(device.valid());
    EXPECT_EQ(lowStats.lighting.qualityTier, r2d::QualityTier::Low);
    EXPECT_EQ(lowStats.lighting.activeLightCount, 0u);
    EXPECT_EQ(lowStats.lighting.droppedLightCount, 2u);
    EXPECT_FALSE(lowStats.lighting.forwardLightingEnabled);
    EXPECT_EQ(device.lastFrame().scene.lighting.lightCount, 0u);
    EXPECT_FALSE(device.lastFrame().scene.lighting.enabled);
}

TEST(RendererTest, InvalidLightingDescriptorRejected) {
    r2d::NullDevice device;
    r2d::TextureDesc sceneDesc;
    sceneDesc.width = 16;
    sceneDesc.height = 9;
    sceneDesc.usage = r2d::TextureUsage::SampledRenderTarget;
    const r2d::TextureHandle scene = device.createTexture(sceneDesc, nullptr);
    ASSERT_TRUE(scene.valid());

    r2d::ScenePassDesc pass;
    pass.target = scene;
    pass.width = 16;
    pass.height = 9;
    pass.lighting.lightCount = r2d::kMaxForwardLights + 1;
    EXPECT_FALSE(pass.lighting.valid());
    EXPECT_FALSE(pass.valid());
    device.beginFrame({32, 18, r2d::kNoTexture});
    device.beginScenePass(pass);
    EXPECT_FALSE(device.valid());

    device.reset();
    const r2d::TextureHandle freshScene = device.createTexture(sceneDesc, nullptr);
    r2d::LightingDesc lighting;
    lighting.lightCount = 1;
    lighting.lights[0].screenPosition = {1.0f, 1.0f};
    lighting.lights[0].radius = 0.0f;
    lighting.lights[0].global = false;
    lighting.enabled = true;
    EXPECT_FALSE(lighting.valid());
    pass.target = freshScene;
    pass.lighting = lighting;
    EXPECT_FALSE(pass.valid());
}

TEST(BatcherTest, PaperSceneIsDeterministic) {
    r2d::DrawList list;
    r2d::Camera2D camera;
    camera.position = {240.0f, 135.0f};
    camera.viewport = {480.0f, 270.0f};
    camera.pixelPerfect = true;
    list.setCamera(camera);

    r2d::SpriteDraw masked;
    masked.texture = r2d::TextureHandle{1};
    masked.textureSize = {64.0f, 64.0f};
    masked.source = {0.0f, 0.0f, 16.0f, 16.0f};
    masked.destination = {16.0f, 16.0f, 32.0f, 32.0f};
    masked.origin = {0.0f, 0.0f};
    masked.material = r2d::MaterialId::Masked;
    masked.blend = r2d::BlendMode::Opaque;
    list.addSprite(masked);

    r2d::SpriteDraw lit = masked;
    lit.texture = r2d::TextureHandle{2};
    lit.normalTexture = r2d::TextureHandle{3};
    lit.destination = {64.0f, 32.0f, 32.0f, 32.0f};
    lit.material = r2d::MaterialId::Lit;
    list.addSprite(lit);

    r2d::QuadDraw glow;
    glow.rect = {120.0f, 64.0f, 40.0f, 40.0f};
    glow.color = r2d::Color::rgba(255, 220, 64, 128);
    glow.material = r2d::MaterialId::Translucent;
    glow.blend = r2d::BlendMode::Alpha;
    glow.layer = 1;
    list.addQuad(glow);

    r2d::TextDraw text;
    text.font = r2d::kEmbeddedPixelFont;
    text.text = "Paper";
    text.position = {24.0f, 120.0f};
    text.layer = 2;
    list.addText(text);

    list.addLight({r2d::LightKind::Point, {80.0f, 48.0f}, 64.0f, kWhite, 1.0f});
    list.addLight({r2d::LightKind::Global, {0.0f, 0.0f}, 0.0f, kBlue, 0.5f});

    r2d::QuadBatcher first;
    first.build(list, list.camera());
    r2d::QuadBatcher second;
    second.build(list, list.camera());

    EXPECT_EQ(first.stats().itemCount, 4u);
    EXPECT_EQ(first.stats().spriteCount, 2u);
    EXPECT_EQ(first.stats().quadCount, 1u);
    EXPECT_EQ(first.stats().textCount, 1u);
    EXPECT_EQ(first.stats().glyphCount, 5u);
    EXPECT_EQ(first.stats().batchCount, 4u);
    EXPECT_EQ(first.stats().vertexCount, 32u);
    EXPECT_EQ(first.stats().indexCount, 48u);
    EXPECT_EQ(first.stats().invalidCount, 0u);
    ASSERT_EQ(first.data().batches.size(), 4u);
    EXPECT_EQ(first.data().batches[0].material, r2d::MaterialId::Masked);
    EXPECT_EQ(first.data().batches[1].material, r2d::MaterialId::Lit);
    EXPECT_EQ(first.data().batches[1].normalTexture, r2d::TextureHandle{3});
    EXPECT_EQ(first.data().batches[2].material, r2d::MaterialId::Translucent);
    EXPECT_EQ(first.data().batches[3].material, r2d::MaterialId::Unlit);

    EXPECT_EQ(first.data().vertices, second.data().vertices);
    EXPECT_EQ(first.data().indices, second.data().indices);
    EXPECT_EQ(first.data().batches, second.data().batches);
    const std::uint64_t vertexHash = r2d::hashVertexData(first.data().vertices);
    const std::uint64_t indexHash = r2d::hashIndexData(first.data().indices);
    EXPECT_EQ(vertexHash, 0xc2a0374330999f05ull);
    EXPECT_EQ(indexHash, 0xf21d0ef71a9ccaa5ull);

    r2d::LightingStats stats;
    const r2d::LightingDesc lighting =
        r2d::prepareLighting(list, list.camera(), r2d::LightingSettings{}, &stats);
    EXPECT_TRUE(lighting.valid());
    EXPECT_EQ(lighting.lightCount, 2u);
    EXPECT_EQ(stats.inputLightCount, 2u);
    EXPECT_TRUE(stats.forwardLightingEnabled);
}

}  // namespace

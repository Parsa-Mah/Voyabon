// voyabon-render2d - headless core tests (Phase 8a M8.1).
//
// Covers camera math, atlas metadata and UV insets, painter's-order sorting,
// culling, CPU quad batching, deterministic snapshots, and the NullDevice
// Renderer2D frame flow. No display or GPU is required.
#include <cmath>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "voyabon/render2d/atlas.hpp"
#include "voyabon/render2d/batcher.hpp"
#include "voyabon/render2d/camera.hpp"
#include "voyabon/render2d/draw_list.hpp"
#include "voyabon/render2d/null_device.hpp"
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

const r2d::Color kRed = r2d::Color::rgba(255, 0, 0);
const r2d::Color kGreen = r2d::Color::rgba(0, 255, 0);
const r2d::Color kBlue = r2d::Color::rgba(0, 0, 255);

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

TEST(BatcherTest, TextIsABarrierAndSkippedInM81) {
    r2d::DrawList list;
    list.setCamera(makeCamera(50.0f, 50.0f));

    r2d::SpriteDraw red = makeSprite(r2d::TextureHandle{1}, kRed);
    red.destination = {0.0f, 0.0f, 10.0f, 10.0f};
    r2d::SpriteDraw green = red;
    green.tint = kGreen;
    green.destination = {20.0f, 0.0f, 10.0f, 10.0f};
    list.addSprite(red);
    list.addText({r2d::FontHandle{1}, "hello", {0.0f, 0.0f}});
    list.addSprite(green);

    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    EXPECT_EQ(batcher.stats().textCount, 1u);
    EXPECT_EQ(batcher.stats().skippedTextCount, 1u);
    EXPECT_EQ(batcher.stats().batchCount, 2u);
    EXPECT_EQ(batcher.data().vertices[0].color, kRed.packedRGBA());
    EXPECT_EQ(batcher.data().vertices[4].color, kGreen.packedRGBA());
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
    EXPECT_TRUE(device.valid());
    EXPECT_FALSE(device.inFrame());
    EXPECT_EQ(device.frameCount(), 1u);

    const r2d::NullFrame& captured = device.lastFrame();
    EXPECT_EQ(captured.frame.width, 100u);
    EXPECT_EQ(captured.frame.height, 100u);
    EXPECT_EQ(captured.submissionCount, 1u);
    EXPECT_EQ(captured.data.vertices.size(), 8u);
    EXPECT_EQ(captured.data.indices.size(), 12u);
    EXPECT_EQ(captured.vertexHash, r2d::hashVertexData(renderer.batcher().data().vertices));
    EXPECT_EQ(captured.indexHash, r2d::hashIndexData(renderer.batcher().data().indices));

    r2d::DrawList empty;
    empty.setCamera(makeCamera(50.0f, 50.0f));
    const r2d::RenderStats emptyStats = renderer.render(empty, frame);
    EXPECT_EQ(emptyStats.drawCalls, 0u);
    EXPECT_EQ(device.frameCount(), 2u);
    EXPECT_TRUE(device.lastFrame().data.batches.empty());
}

TEST(RendererTest, NullDeviceRejectsInvalidFrameOrder) {
    r2d::NullDevice device;
    r2d::BatchData empty;
    device.submitBatches(empty);
    EXPECT_FALSE(device.valid());

    device.reset();
    device.beginFrame({100, 100, r2d::kNoTexture});
    device.beginFrame({100, 100, r2d::kNoTexture});
    EXPECT_FALSE(device.valid());

    device.reset();
    device.endFrame();
    EXPECT_FALSE(device.valid());
}

}  // namespace

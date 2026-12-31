// voyabon-runtime-render2d - presentation boundary converter.
#include "voyabon/runtime/render2d_bridge.hpp"

#include <cmath>

#include "voyabon/runtime/fixed_math.hpp"

namespace voyabon::runtime {

namespace {

float toFloat(core::Fixed value) {
    // Q16.16 backing / 65536 is exact for the safe runtime coordinate range.
    return static_cast<float>(value.backing()) / 65536.0f;
}

render2d::MaterialId toMaterial(QuadMaterial material) {
    switch (material) {
        case QuadMaterial::Unlit:
            return render2d::MaterialId::Unlit;
        case QuadMaterial::Masked:
            return render2d::MaterialId::Masked;
        case QuadMaterial::Lit:
            return render2d::MaterialId::Lit;
        case QuadMaterial::Translucent:
            return render2d::MaterialId::Translucent;
    }
    return render2d::MaterialId::Unlit;
}

render2d::BlendMode toBlend(QuadBlend blend) {
    switch (blend) {
        case QuadBlend::Alpha:
            return render2d::BlendMode::Alpha;
        case QuadBlend::Additive:
            return render2d::BlendMode::Additive;
        case QuadBlend::Opaque:
            return render2d::BlendMode::Opaque;
    }
    return render2d::BlendMode::Alpha;
}

void addQuadItem(const SnapshotItem& item, render2d::DrawList& out) {
    // M8b.0 QuadDraw is axis-aligned: skip rotated world transforms.
    if (item.world.b.backing() != 0 || item.world.c.backing() != 0) return;
    const float scaleX = toFloat(item.world.a);
    const float scaleY = toFloat(item.world.d);
    float x = toFloat(item.world.tx);
    float y = toFloat(item.world.ty);
    float width = toFloat(item.quad.size.x) * scaleX;
    float height = toFloat(item.quad.size.y) * scaleY;
    if (width < 0.0f) {
        x += width;
        width = -width;
    }
    if (height < 0.0f) {
        y += height;
        height = -height;
    }
    if (width <= 0.0f || height <= 0.0f) return;

    render2d::QuadDraw quad;
    quad.rect = {x, y, width, height};
    quad.color = render2d::Color::rgba(item.quad.color.r, item.quad.color.g, item.quad.color.b,
                                       item.quad.color.a);
    quad.layer = item.quad.layer;
    quad.order = item.quad.order;
    quad.ySort = item.quad.ySort;
    quad.material = toMaterial(item.quad.material);
    quad.blend = toBlend(item.quad.blend);
    out.addQuad(quad);
}

void addSpriteItem(const SnapshotItem& item, const SpriteResolver& resolver,
                   render2d::DrawList& out) {
    if (!resolver) return;
    const std::optional<SpriteTextureInfo> info = resolver(item.spriteId);
    if (!info) return;
    if (!item.hasSource || item.source.width == 0 || item.source.height == 0) return;

    const float a = toFloat(item.world.a);
    const float b = toFloat(item.world.b);
    const float c = toFloat(item.world.c);
    const float d = toFloat(item.world.d);
    const float scaleX = std::hypot(a, c);
    const float scaleY = std::hypot(b, d);
    if (scaleX <= 0.0f || scaleY <= 0.0f) return;
    const float ppu = toFloat(item.pixelsPerUnit);
    if (ppu <= 0.0f) return;
    float width = (item.quad.size.x.backing() > 0 ? toFloat(item.quad.size.x)
                                                  : static_cast<float>(item.source.width) / ppu) *
                  scaleX;
    float height = (item.quad.size.y.backing() > 0 ? toFloat(item.quad.size.y)
                                                   : static_cast<float>(item.source.height) / ppu) *
                   scaleY;
    if (width <= 0.0f || height <= 0.0f) return;
    const float pivotX = toFloat(item.pivot.x);
    const float pivotY = toFloat(item.pivot.y);
    const float tx = toFloat(item.world.tx);
    const float ty = toFloat(item.world.ty);

    render2d::SpriteDraw sprite;
    sprite.texture = info->texture;
    sprite.source = {static_cast<float>(item.source.x), static_cast<float>(item.source.y),
                     static_cast<float>(item.source.width), static_cast<float>(item.source.height)};
    sprite.textureSize = {info->textureWidth, info->textureHeight};
    sprite.sourceInset = info->sourceInset;
    sprite.destination = {tx - pivotX * width, ty - pivotY * height, width, height};
    sprite.origin = {pivotX, pivotY};
    sprite.rotation = std::atan2(c, a);
    sprite.tint = render2d::Color::rgba(item.quad.color.r, item.quad.color.g, item.quad.color.b,
                                        item.quad.color.a);
    sprite.layer = item.quad.layer;
    sprite.order = item.quad.order;
    sprite.ySort = item.quad.ySort;
    sprite.material = toMaterial(item.quad.material);
    sprite.blend = toBlend(item.quad.blend);
    // M8b.1 carries tile flip flags in the snapshot; SpriteDraw has no flip
    // field, so flipping stays a snapshot-level datum for now.
    out.addSprite(sprite);
}

}  // namespace

void buildDrawList(const SceneSnapshot& snapshot, const render2d::Camera2D& camera,
                   render2d::DrawList& out) {
    out.clear();
    out.setCamera(camera);
    out.reserve(snapshot.items.size());
    for (const SnapshotItem& item : snapshot.items) {
        if (item.kind != SnapshotItemKind::Quad) continue;
        addQuadItem(item, out);
    }
}

void buildDrawList(const SceneSnapshot& snapshot, const render2d::Camera2D& camera,
                   const SpriteResolver& resolver, render2d::DrawList& out) {
    out.clear();
    out.setCamera(camera);
    out.reserve(snapshot.items.size());
    for (const SnapshotItem& item : snapshot.items) {
        if (item.kind == SnapshotItemKind::Quad) {
            addQuadItem(item, out);
        } else {
            addSpriteItem(item, resolver, out);
        }
    }
}

}  // namespace voyabon::runtime

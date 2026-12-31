// voyabon-runtime-render2d - presentation boundary converter.
#include "voyabon/runtime/render2d_bridge.hpp"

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

}  // namespace

void buildDrawList(const SceneSnapshot& snapshot, const render2d::Camera2D& camera,
                   render2d::DrawList& out) {
    out.clear();
    out.setCamera(camera);
    out.reserve(snapshot.items.size());
    for (const SnapshotItem& item : snapshot.items) {
        // M8b.0 QuadDraw is axis-aligned: skip rotated world transforms.
        if (item.world.b.backing() != 0 || item.world.c.backing() != 0) continue;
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
        if (width <= 0.0f || height <= 0.0f) continue;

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
}

}  // namespace voyabon::runtime

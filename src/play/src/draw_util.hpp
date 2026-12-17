// voyabon-play-scene - internal draw-list helpers shared by the card adapter
// and Play scene builder.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "voyabon/gui/card_composer.hpp"
#include "voyabon/render2d/draw_list.hpp"

namespace voyabon::play::detail {

inline render2d::Color toRenderColor(const gui::Rgba& color) {
    return render2d::Color::rgba(color.r, color.g, color.b, color.a);
}

inline bool addQuad(render2d::DrawList& list, const render2d::Rect& rect, render2d::Color color,
                    std::uint32_t layer, render2d::BlendMode blend = render2d::BlendMode::Alpha) {
    if (!rect.valid()) {
        return false;
    }
    render2d::QuadDraw quad;
    quad.rect = rect;
    quad.color = color;
    quad.layer = layer;
    quad.blend = blend;
    quad.material = render2d::MaterialId::Unlit;
    list.addQuad(quad);
    return true;
}

inline std::size_t addRectOutline(render2d::DrawList& list, const render2d::Rect& rect,
                                  float thickness, render2d::Color color, std::uint32_t layer,
                                  render2d::BlendMode blend = render2d::BlendMode::Alpha) {
    if (!rect.valid() || thickness <= 0.0f) {
        return 0;
    }
    const float clamped = std::min(thickness, std::min(rect.width, rect.height) * 0.5f);
    if (clamped <= 0.0f) {
        return 0;
    }
    std::size_t count = 0;
    if (addQuad(list, {rect.x, rect.y, rect.width, clamped}, color, layer, blend)) {
        ++count;
    }
    if (addQuad(list, {rect.x, rect.bottom() - clamped, rect.width, clamped}, color, layer,
                blend)) {
        ++count;
    }
    if (addQuad(list, {rect.x, rect.y + clamped, clamped, rect.height - clamped * 2.0f}, color,
                layer, blend)) {
        ++count;
    }
    if (addQuad(list,
                {rect.right() - clamped, rect.y + clamped, clamped, rect.height - clamped * 2.0f},
                color, layer, blend)) {
        ++count;
    }
    return count;
}

}  // namespace voyabon::play::detail

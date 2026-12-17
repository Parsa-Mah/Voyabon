// voyabon-play-scene - gui::CardRenderPlan -> render2d::DrawList adapter.
#include "voyabon/play_scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "draw_util.hpp"
#include "text_layout.hpp"
#include "voyabon/render2d/font.hpp"

namespace voyabon::play {
namespace {

using render2d::Color;
using render2d::Rect;
using render2d::SpriteDraw;
using render2d::TextDraw;

void emitSprite(render2d::DrawList& list, render2d::TextureHandle texture,
                const ImageTexture& image, const Rect& source, const Rect& destination,
                std::uint32_t layer, CardPlanDrawResult& result) {
    if (!source.valid() || !destination.valid()) {
        return;
    }
    SpriteDraw sprite;
    sprite.texture = texture;
    sprite.source = source;
    sprite.textureSize =
        render2d::Vec2{static_cast<float>(image.width), static_cast<float>(image.height)};
    sprite.destination = destination;
    sprite.origin = render2d::Vec2{0.0f, 0.0f};
    sprite.tint = Color::white();
    sprite.layer = layer;
    sprite.material = render2d::MaterialId::Unlit;
    sprite.blend = render2d::BlendMode::Alpha;
    list.addSprite(sprite);
    ++result.sprites;
}

void appendImage(render2d::DrawList& list, const gui::CardPrimitive& primitive, const Rect& rect,
                 float scale, ImageTextureCache& textures, std::uint32_t layer,
                 CardPlanDrawResult& result) {
    const ImageTexture* texture = nullptr;
    if (!primitive.assetPath.empty()) {
        texture = textures.load(primitive.assetPath);
    }
    if (texture == nullptr || !texture->valid()) {
        std::string message = "missing-texture: asset '" + primitive.assetId + "'";
        if (!primitive.assetPath.empty()) {
            message += " (" + primitive.assetPath + ")";
        }
        result.diagnostics.push_back(std::move(message));
        result.quads += detail::addRectOutline(list, rect, std::max(1.0f, scale),
                                               Color::rgba(150, 90, 90, 180), layer);
        return;
    }

    const std::int64_t left = std::max(0, primitive.nineSlice.left);
    const std::int64_t right = std::max(0, primitive.nineSlice.right);
    const std::int64_t top = std::max(0, primitive.nineSlice.top);
    const std::int64_t bottom = std::max(0, primitive.nineSlice.bottom);
    const std::int64_t textureWidth = static_cast<std::int64_t>(texture->width);
    const std::int64_t textureHeight = static_cast<std::int64_t>(texture->height);
    const bool nineSlice = (left > 0 || right > 0 || top > 0 || bottom > 0) &&
                           left + right < textureWidth && top + bottom < textureHeight;
    if (nineSlice) {
        const float sourceX[4] = {0.0f, static_cast<float>(left),
                                  static_cast<float>(textureWidth - right),
                                  static_cast<float>(textureWidth)};
        const float sourceY[4] = {0.0f, static_cast<float>(top),
                                  static_cast<float>(textureHeight - bottom),
                                  static_cast<float>(textureHeight)};
        const float destX[4] = {rect.x, rect.x + static_cast<float>(left) * scale,
                                rect.right() - static_cast<float>(right) * scale, rect.right()};
        const float destY[4] = {rect.y, rect.y + static_cast<float>(top) * scale,
                                rect.bottom() - static_cast<float>(bottom) * scale, rect.bottom()};
        for (int row = 0; row < 3; ++row) {
            for (int column = 0; column < 3; ++column) {
                if (destX[column + 1] <= destX[column] || destY[row + 1] <= destY[row]) {
                    continue;
                }
                const Rect source{sourceX[column], sourceY[row],
                                  sourceX[column + 1] - sourceX[column],
                                  sourceY[row + 1] - sourceY[row]};
                const Rect destination{destX[column], destY[row], destX[column + 1] - destX[column],
                                       destY[row + 1] - destY[row]};
                emitSprite(list, texture->handle, *texture, source, destination, layer, result);
            }
        }
        return;
    }

    const float width = static_cast<float>(texture->width);
    const float height = static_cast<float>(texture->height);
    const float sourceAspect = width / height;
    const float rectAspect = rect.width / rect.height;
    Rect source{0.0f, 0.0f, width, height};
    Rect destination = rect;
    if (primitive.fit == "cover") {
        if (sourceAspect > rectAspect) {
            const float visible = rectAspect / sourceAspect;
            const float croppedWidth = width * visible;
            source = {(width - croppedWidth) * 0.5f, 0.0f, croppedWidth, height};
        } else {
            const float visible = sourceAspect / rectAspect;
            const float croppedHeight = height * visible;
            source = {0.0f, (height - croppedHeight) * 0.5f, width, croppedHeight};
        }
    } else {
        if (sourceAspect > rectAspect) {
            const float fittedHeight = rect.width / sourceAspect;
            destination.y = rect.y + (rect.height - fittedHeight) * 0.5f;
            destination.height = fittedHeight;
        } else {
            const float fittedWidth = rect.height * sourceAspect;
            destination.x = rect.x + (rect.width - fittedWidth) * 0.5f;
            destination.width = fittedWidth;
        }
    }
    emitSprite(list, texture->handle, *texture, source, destination, layer, result);
}

void appendText(render2d::DrawList& list, const gui::CardPrimitive& primitive, float originX,
                float originY, float scale, std::uint32_t layer, CardPlanDrawResult& result) {
    const render2d::BitmapFont& font = render2d::embeddedPixelFont();
    const int fontSize = std::max(1, primitive.fontSize);
    const float localScale = static_cast<float>(fontSize) / font.lineHeight;
    const float wrapWidth = static_cast<float>(primitive.width);
    std::vector<std::string> lines = detail::wrapText(font, primitive.text, localScale, wrapWidth);
    const std::size_t maxLines = static_cast<std::size_t>(std::max(1, primitive.maxLines));
    if (lines.size() > maxLines) {
        lines.resize(maxLines);
    }
    const float lineStep = static_cast<float>(fontSize + std::max(0, primitive.lineSpacing));
    float startY = static_cast<float>(primitive.y);
    if (primitive.align == "center" && primitive.width == primitive.height) {
        const float total = lineStep * static_cast<float>(lines.size());
        startY += (static_cast<float>(primitive.height) - total) * 0.5f;
    }
    const Color color = detail::toRenderColor(primitive.color);
    for (std::size_t index = 0; index < lines.size(); ++index) {
        if (lines[index].empty()) {
            continue;
        }
        const float lineWidth = detail::textWidth(font, lines[index], localScale);
        float localX = static_cast<float>(primitive.x);
        if (primitive.align == "center") {
            localX += (static_cast<float>(primitive.width) - lineWidth) * 0.5f;
        } else if (primitive.align == "right") {
            localX += static_cast<float>(primitive.width) - lineWidth;
        }
        TextDraw text;
        text.font = render2d::kEmbeddedPixelFont;
        text.text = lines[index];
        text.position =
            render2d::Vec2{originX + localX * scale,
                           originY + (startY + static_cast<float>(index) * lineStep) * scale};
        text.color = color;
        text.scale = localScale * scale;
        text.layer = layer;
        list.addText(std::move(text));
        ++result.textDraws;
    }
}

}  // namespace

CardPlanDrawResult appendCardPlan(render2d::DrawList& list, const gui::CardRenderPlan& plan,
                                  const Rect& destination, ImageTextureCache& textures,
                                  std::uint32_t layer) {
    CardPlanDrawResult result;
    if (plan.width <= 0 || plan.height <= 0 || !destination.valid()) {
        result.diagnostics.emplace_back(
            "invalid-card-plan: plan canvas and destination must be positive");
        return result;
    }

    const float planWidth = static_cast<float>(plan.width);
    const float planHeight = static_cast<float>(plan.height);
    const float scale = std::min(destination.width / planWidth, destination.height / planHeight);
    const float cardWidth = planWidth * scale;
    const float cardHeight = planHeight * scale;
    const float originX = destination.x + (destination.width - cardWidth) * 0.5f;
    const float originY = destination.y + (destination.height - cardHeight) * 0.5f;
    const Rect cardRect{originX, originY, cardWidth, cardHeight};

    if (detail::addQuad(list, cardRect, detail::toRenderColor(plan.background), layer)) {
        ++result.quads;
    }
    result.quads +=
        detail::addRectOutline(list, cardRect, 1.0f, Color::rgba(255, 255, 255, 40), layer);

    const auto mapRect = [&](int x, int y, int width, int height) {
        return Rect{originX + static_cast<float>(x) * scale,
                    originY + static_cast<float>(y) * scale, static_cast<float>(width) * scale,
                    static_cast<float>(height) * scale};
    };

    for (const gui::CardPrimitive& primitive : plan.primitives) {
        const Rect rect = mapRect(primitive.x, primitive.y, primitive.width, primitive.height);
        if (!rect.valid()) {
            result.diagnostics.push_back("invalid-primitive: layer rectangle is empty");
            continue;
        }
        if (primitive.kind == gui::CardPrimitiveKind::Image) {
            appendImage(list, primitive, rect, scale, textures, layer, result);
            continue;
        }
        if (primitive.hasBackground) {
            if (detail::addQuad(list, rect, detail::toRenderColor(primitive.background), layer)) {
                ++result.quads;
            }
        }
        if (primitive.kind == gui::CardPrimitiveKind::Rect) {
            if (detail::addQuad(list, rect, detail::toRenderColor(primitive.color), layer)) {
                ++result.quads;
            }
            continue;
        }
        appendText(list, primitive, originX, originY, scale, layer, result);
    }
    return result;
}

}  // namespace voyabon::play

#include "voyabon/render2d/batcher.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <type_traits>

#include "voyabon/render2d/font.hpp"

namespace voyabon::render2d {
namespace {

bool finiteVec(Vec2 value) {
    return std::isfinite(value.x) && std::isfinite(value.y);
}

struct SortKey {
    std::uint32_t layer = 0;
    std::int32_t order = 0;
    float depth = 0.0f;
    bool ySorted = false;
};

SortKey sortKeyFor(const DrawItem& item) {
    return std::visit(
        [](const auto& draw) -> SortKey {
            using DrawType = std::decay_t<decltype(draw)>;
            if constexpr (std::is_same_v<DrawType, SpriteDraw>) {
                const float depth = draw.destination.y + draw.destination.height;
                return {draw.layer, draw.order, draw.ySort && std::isfinite(depth) ? depth : 0.0f,
                        draw.ySort};
            } else if constexpr (std::is_same_v<DrawType, QuadDraw>) {
                const float depth = draw.rect.y + draw.rect.height;
                return {draw.layer, draw.order, draw.ySort && std::isfinite(depth) ? depth : 0.0f,
                        draw.ySort};
            } else {
                return {draw.layer, draw.order,
                        draw.ySort && std::isfinite(draw.position.y) ? draw.position.y : 0.0f,
                        draw.ySort};
            }
        },
        item.draw);
}

bool sortKeyLess(const SortKey& a, const SortKey& b) {
    if (a.layer != b.layer) {
        return a.layer < b.layer;
    }
    if (a.order != b.order) {
        return a.order < b.order;
    }
    // Non-y-sorted items keep authored order ahead of y-sorted items on the same
    // layer/order. Only y-sorted items compare by depth.
    if (a.ySorted != b.ySorted) {
        return !a.ySorted;
    }
    if (a.ySorted) {
        return a.depth < b.depth;
    }
    return false;
}

Rect spriteWorldBounds(const SpriteDraw& sprite) {
    if (!sprite.destination.valid()) {
        return {};
    }
    if (sprite.rotation == 0.0f) {
        return sprite.destination;
    }
    if (!std::isfinite(sprite.rotation) || !finiteVec(sprite.origin)) {
        return {};
    }

    const float width = sprite.destination.width;
    const float height = sprite.destination.height;
    const Vec2 pivot{sprite.destination.x + sprite.origin.x * width,
                     sprite.destination.y + sprite.origin.y * height};
    const float cosine = std::cos(sprite.rotation);
    const float sine = std::sin(sprite.rotation);
    const Vec2 localCorners[4] = {
        {-sprite.origin.x * width, -sprite.origin.y * height},
        {(1.0f - sprite.origin.x) * width, -sprite.origin.y * height},
        {(1.0f - sprite.origin.x) * width, (1.0f - sprite.origin.y) * height},
        {-sprite.origin.x * width, (1.0f - sprite.origin.y) * height},
    };

    float minX = std::numeric_limits<float>::max();
    float maxX = std::numeric_limits<float>::lowest();
    float minY = std::numeric_limits<float>::max();
    float maxY = std::numeric_limits<float>::lowest();
    for (const Vec2& local : localCorners) {
        const Vec2 world{pivot.x + cosine * local.x - sine * local.y,
                         pivot.y + sine * local.x + cosine * local.y};
        minX = std::min(minX, world.x);
        maxX = std::max(maxX, world.x);
        minY = std::min(minY, world.y);
        maxY = std::max(maxY, world.y);
    }
    return {minX, minY, maxX - minX, maxY - minY};
}

const BitmapFont* resolveFont(FontHandle handle) {
    if (handle != kEmbeddedPixelFont) {
        return nullptr;
    }
    const BitmapFont& font = embeddedPixelFont();
    return font.valid() ? &font : nullptr;
}

std::uint32_t nextCodepoint(const std::string& text, std::size_t& index) {
    const auto first = static_cast<std::uint8_t>(text[index]);
    if (first < 0x80u) {
        ++index;
        return first;
    }
    int continuationCount = 0;
    std::uint32_t codepoint = 0;
    if ((first & 0xE0u) == 0xC0u) {
        continuationCount = 1;
        codepoint = first & 0x1Fu;
    } else if ((first & 0xF0u) == 0xE0u) {
        continuationCount = 2;
        codepoint = first & 0x0Fu;
    } else if ((first & 0xF8u) == 0xF0u) {
        continuationCount = 3;
        codepoint = first & 0x07u;
    } else {
        ++index;
        return 0xFFFDu;
    }
    if (index + 1 + static_cast<std::size_t>(continuationCount) > text.size()) {
        ++index;
        return 0xFFFDu;
    }
    for (int offset = 1; offset <= continuationCount; ++offset) {
        const auto byte = static_cast<std::uint8_t>(text[index + static_cast<std::size_t>(offset)]);
        if ((byte & 0xC0u) != 0x80u) {
            ++index;
            return 0xFFFDu;
        }
        codepoint = (codepoint << 6U) | (byte & 0x3Fu);
    }
    index += 1 + static_cast<std::size_t>(continuationCount);
    return codepoint;
}

Rect textWorldBounds(const TextDraw& text) {
    const BitmapFont* font = resolveFont(text.font);
    if (font == nullptr || text.text.empty() || !finiteVec(text.position) ||
        !std::isfinite(text.scale) || text.scale <= 0.0f) {
        return {};
    }

    float penX = 0.0f;
    float penY = 0.0f;
    float maxX = 0.0f;
    float maxY = 0.0f;
    std::uint32_t column = 0;
    for (std::size_t index = 0; index < text.text.size();) {
        const std::uint32_t codepoint = nextCodepoint(text.text, index);
        if (codepoint == '\n') {
            penX = 0.0f;
            penY += font->lineHeight;
            column = 0;
            continue;
        }
        if (codepoint == '\r') {
            continue;
        }
        if (codepoint == '\t') {
            const std::uint32_t nextStop = (column / 4U + 1U) * 4U;
            penX += static_cast<float>(nextStop - column) * font->glyph(' ').advance;
            column = nextStop;
            maxX = std::max(maxX, penX);
            maxY = std::max(maxY, penY + font->lineHeight);
            continue;
        }
        const Glyph glyph = font->glyph(codepoint);
        if (glyph.source.valid()) {
            maxX = std::max(maxX, penX + glyph.source.width);
        }
        penX += glyph.advance;
        maxY = std::max(maxY, penY + font->lineHeight);
        ++column;
    }
    if (maxX <= 0.0f || maxY <= 0.0f) {
        return {};
    }
    return {text.position.x, text.position.y, maxX * text.scale, maxY * text.scale};
}

void snapAxisAlignedQuad(Vec2& topLeft, Vec2& topRight, Vec2& bottomRight, Vec2& bottomLeft) {
    const float left = std::round(topLeft.x);
    const float top = std::round(topLeft.y);
    float right = std::round(bottomRight.x);
    float bottom = std::round(bottomRight.y);
    if (right <= left) {
        right = left + 1.0f;
    }
    if (bottom <= top) {
        bottom = top + 1.0f;
    }
    topLeft = {left, top};
    topRight = {right, top};
    bottomRight = {right, bottom};
    bottomLeft = {left, bottom};
}

void snapTranslatedQuad(Vec2& topLeft, Vec2& topRight, Vec2& bottomRight, Vec2& bottomLeft,
                        Vec2 pivotScreen, const Camera2D& camera) {
    const Vec2 delta = camera.snapScreen(pivotScreen) - pivotScreen;
    topLeft += delta;
    topRight += delta;
    bottomRight += delta;
    bottomLeft += delta;
}

}  // namespace

void BatchData::clear() {
    vertices.clear();
    indices.clear();
    batches.clear();
}

void QuadBatcher::build(const DrawList& list, const Camera2D& camera) {
    data_.clear();
    stats_ = {};
    batchOpen_ = false;
    stats_.itemCount = list.items().size();

    order_.clear();
    order_.reserve(list.items().size());

    if (!camera.valid()) {
        // A broken camera is a configuration error; emit nothing and report the
        // items as culled rather than emitting coordinates full of NaNs.
        stats_.culledCount = stats_.itemCount;
        return;
    }

    const Rect cameraBounds = camera.worldBounds();
    for (std::size_t index = 0; index < list.items().size(); ++index) {
        const DrawItem& item = list.items()[index];
        bool visible = true;
        std::visit(
            [&](const auto& draw) {
                using DrawType = std::decay_t<decltype(draw)>;
                if constexpr (std::is_same_v<DrawType, SpriteDraw>) {
                    visible = cameraBounds.intersects(spriteWorldBounds(draw));
                } else if constexpr (std::is_same_v<DrawType, QuadDraw>) {
                    visible = cameraBounds.intersects(draw.rect);
                } else {
                    const Rect bounds = textWorldBounds(draw);
                    // Empty/invalid text still reaches appendText so it is
                    // counted as skipped or invalid rather than culled.
                    visible = !bounds.valid() || cameraBounds.intersects(bounds);
                }
            },
            item.draw);
        if (!visible) {
            ++stats_.culledCount;
            continue;
        }
        order_.push_back(index);
    }

    std::stable_sort(order_.begin(), order_.end(), [&](std::size_t a, std::size_t b) {
        return sortKeyLess(sortKeyFor(list.items()[a]), sortKeyFor(list.items()[b]));
    });

    const std::size_t requiredVertices = order_.size() * 4;
    const std::size_t requiredIndices = order_.size() * 6;
    if (data_.vertices.capacity() < requiredVertices) {
        data_.vertices.reserve(requiredVertices);
    }
    if (data_.indices.capacity() < requiredIndices) {
        data_.indices.reserve(requiredIndices);
    }
    if (data_.batches.capacity() < order_.size()) {
        data_.batches.reserve(order_.size());
    }

    for (std::size_t index : order_) {
        const DrawItem& item = list.items()[index];
        std::visit(
            [&](const auto& draw) {
                using DrawType = std::decay_t<decltype(draw)>;
                if constexpr (std::is_same_v<DrawType, SpriteDraw>) {
                    ++stats_.spriteCount;
                    appendSprite(draw, camera);
                } else if constexpr (std::is_same_v<DrawType, QuadDraw>) {
                    ++stats_.quadCount;
                    appendQuad(draw, camera);
                } else {
                    ++stats_.textCount;
                    appendText(draw, camera);
                }
            },
            item.draw);
    }

    stats_.vertexCount = data_.vertices.size();
    stats_.indexCount = data_.indices.size();
    stats_.batchCount = data_.batches.size();
}

bool QuadBatcher::compatible(TextureHandle texture, TextureHandle normalTexture,
                             MaterialId material, BlendMode blend) const {
    if (!batchOpen_ || data_.batches.empty()) {
        return false;
    }
    const Batch& batch = data_.batches.back();
    return batch.texture == texture && batch.normalTexture == normalTexture &&
           batch.material == material && batch.blend == blend;
}

void QuadBatcher::beginBatch(TextureHandle texture, TextureHandle normalTexture,
                             MaterialId material, BlendMode blend) {
    data_.batches.push_back(Batch{texture, normalTexture, material, blend,
                                  static_cast<std::uint32_t>(data_.indices.size()), 0});
    batchOpen_ = true;
}

void QuadBatcher::emitQuad(Vec2 topLeft, Vec2 topRight, Vec2 bottomRight, Vec2 bottomLeft, float u0,
                           float v0, float u1, float v1, std::uint32_t color, TextureHandle texture,
                           TextureHandle normalTexture, MaterialId material, BlendMode blend) {
    if (data_.vertices.size() >
            static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()) - 4 ||
        data_.indices.size() >
            static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()) - 6) {
        ++stats_.invalidCount;
        return;
    }

    if (!compatible(texture, normalTexture, material, blend)) {
        beginBatch(texture, normalTexture, material, blend);
    }

    const std::uint32_t base = static_cast<std::uint32_t>(data_.vertices.size());
    data_.vertices.push_back({topLeft.x, topLeft.y, u0, v0, color});
    data_.vertices.push_back({topRight.x, topRight.y, u1, v0, color});
    data_.vertices.push_back({bottomRight.x, bottomRight.y, u1, v1, color});
    data_.vertices.push_back({bottomLeft.x, bottomLeft.y, u0, v1, color});
    data_.indices.push_back(base);
    data_.indices.push_back(base + 1);
    data_.indices.push_back(base + 2);
    data_.indices.push_back(base);
    data_.indices.push_back(base + 2);
    data_.indices.push_back(base + 3);
    data_.batches.back().indexCount += 6;
}

void QuadBatcher::appendSprite(const SpriteDraw& sprite, const Camera2D& camera) {
    if (!sprite.texture.valid() || !finiteVec(sprite.textureSize) || sprite.textureSize.x <= 0.0f ||
        sprite.textureSize.y <= 0.0f || !sprite.destination.valid() || !finiteVec(sprite.origin) ||
        !std::isfinite(sprite.rotation) || !std::isfinite(sprite.sourceInset)) {
        ++stats_.invalidCount;
        return;
    }

    Rect source = sprite.source;
    if (!source.valid()) {
        source = {0.0f, 0.0f, sprite.textureSize.x, sprite.textureSize.y};
    }
    constexpr float tolerance = 1e-4f;
    if (source.x < 0.0f || source.y < 0.0f || source.right() > sprite.textureSize.x + tolerance ||
        source.bottom() > sprite.textureSize.y + tolerance) {
        ++stats_.invalidCount;
        return;
    }

    const float inset = std::max(0.0f, sprite.sourceInset);
    float u0 = (source.x + inset) / sprite.textureSize.x;
    float v0 = (source.y + inset) / sprite.textureSize.y;
    float u1 = (source.right() - inset) / sprite.textureSize.x;
    float v1 = (source.bottom() - inset) / sprite.textureSize.y;
    if (u1 <= u0 || v1 <= v0) {
        u0 = source.x / sprite.textureSize.x;
        v0 = source.y / sprite.textureSize.y;
        u1 = source.right() / sprite.textureSize.x;
        v1 = source.bottom() / sprite.textureSize.y;
    }
    u0 = std::clamp(u0, 0.0f, 1.0f);
    v0 = std::clamp(v0, 0.0f, 1.0f);
    u1 = std::clamp(u1, 0.0f, 1.0f);
    v1 = std::clamp(v1, 0.0f, 1.0f);

    const float width = sprite.destination.width;
    const float height = sprite.destination.height;
    const Vec2 pivot{sprite.destination.x + sprite.origin.x * width,
                     sprite.destination.y + sprite.origin.y * height};
    const float cosine = std::cos(sprite.rotation);
    const float sine = std::sin(sprite.rotation);
    const auto transformCorner = [&](float localX, float localY) {
        const Vec2 world{pivot.x + cosine * localX - sine * localY,
                         pivot.y + sine * localX + cosine * localY};
        return camera.worldToScreen(world);
    };

    Vec2 topLeft = transformCorner(-sprite.origin.x * width, -sprite.origin.y * height);
    Vec2 topRight = transformCorner((1.0f - sprite.origin.x) * width, -sprite.origin.y * height);
    Vec2 bottomRight =
        transformCorner((1.0f - sprite.origin.x) * width, (1.0f - sprite.origin.y) * height);
    Vec2 bottomLeft = transformCorner(-sprite.origin.x * width, (1.0f - sprite.origin.y) * height);
    if (camera.pixelPerfect) {
        if (sprite.rotation == 0.0f && camera.rotation == 0.0f) {
            snapAxisAlignedQuad(topLeft, topRight, bottomRight, bottomLeft);
        } else {
            snapTranslatedQuad(topLeft, topRight, bottomRight, bottomLeft,
                               camera.worldToScreen(pivot), camera);
        }
    }

    const TextureHandle normalTexture =
        sprite.material == MaterialId::Lit ? sprite.normalTexture : kNoTexture;
    emitQuad(topLeft, topRight, bottomRight, bottomLeft, u0, v0, u1, v1, sprite.tint.packedRGBA(),
             sprite.texture, normalTexture, sprite.material, sprite.blend);
}

void QuadBatcher::appendQuad(const QuadDraw& quad, const Camera2D& camera) {
    if (!quad.rect.valid()) {
        ++stats_.invalidCount;
        return;
    }

    Vec2 topLeft = camera.worldToScreen({quad.rect.left(), quad.rect.top()});
    Vec2 topRight = camera.worldToScreen({quad.rect.right(), quad.rect.top()});
    Vec2 bottomRight = camera.worldToScreen({quad.rect.right(), quad.rect.bottom()});
    Vec2 bottomLeft = camera.worldToScreen({quad.rect.left(), quad.rect.bottom()});
    if (camera.pixelPerfect) {
        if (camera.rotation == 0.0f) {
            snapAxisAlignedQuad(topLeft, topRight, bottomRight, bottomLeft);
        } else {
            snapTranslatedQuad(topLeft, topRight, bottomRight, bottomLeft, topLeft, camera);
        }
    }

    emitQuad(topLeft, topRight, bottomRight, bottomLeft, 0.0f, 0.0f, 0.0f, 0.0f,
             quad.color.packedRGBA(), kNoTexture, kNoTexture, quad.material, quad.blend);
}

void QuadBatcher::appendText(const TextDraw& text, const Camera2D& camera) {
    const BitmapFont* font = resolveFont(text.font);
    if (font == nullptr || !finiteVec(text.position) || !std::isfinite(text.scale) ||
        text.scale <= 0.0f) {
        ++stats_.invalidCount;
        ++stats_.skippedTextCount;
        return;
    }

    const std::size_t glyphsBefore = stats_.glyphCount;
    float penX = 0.0f;
    float penY = 0.0f;
    std::uint32_t column = 0;
    for (std::size_t index = 0; index < text.text.size();) {
        const std::uint32_t codepoint = nextCodepoint(text.text, index);
        if (codepoint == '\n') {
            penX = 0.0f;
            penY += font->lineHeight * text.scale;
            column = 0;
            continue;
        }
        if (codepoint == '\r') {
            continue;
        }
        if (codepoint == '\t') {
            const std::uint32_t nextStop = (column / 4U + 1U) * 4U;
            penX += static_cast<float>(nextStop - column) * font->glyph(' ').advance * text.scale;
            column = nextStop;
            continue;
        }

        const Glyph glyph = font->glyph(codepoint);
        if (glyph.visible && glyph.source.valid()) {
            const Rect destination{text.position.x + penX, text.position.y + penY,
                                   glyph.source.width * text.scale,
                                   glyph.source.height * text.scale};
            const float u0 = glyph.source.x / static_cast<float>(font->atlasWidth);
            const float v0 = glyph.source.y / static_cast<float>(font->atlasHeight);
            const float u1 = glyph.source.right() / static_cast<float>(font->atlasWidth);
            const float v1 = glyph.source.bottom() / static_cast<float>(font->atlasHeight);

            Vec2 topLeft = camera.worldToScreen({destination.left(), destination.top()});
            Vec2 topRight = camera.worldToScreen({destination.right(), destination.top()});
            Vec2 bottomRight = camera.worldToScreen({destination.right(), destination.bottom()});
            Vec2 bottomLeft = camera.worldToScreen({destination.left(), destination.bottom()});
            if (camera.pixelPerfect) {
                if (camera.rotation == 0.0f) {
                    snapAxisAlignedQuad(topLeft, topRight, bottomRight, bottomLeft);
                } else {
                    snapTranslatedQuad(topLeft, topRight, bottomRight, bottomLeft, topLeft, camera);
                }
            }
            emitQuad(topLeft, topRight, bottomRight, bottomLeft, u0, v0, u1, v1,
                     text.color.packedRGBA(), font->atlasTexture, kNoTexture, MaterialId::Unlit,
                     BlendMode::Alpha);
            ++stats_.glyphCount;
        }
        penX += glyph.advance * text.scale;
        ++column;
    }

    if (stats_.glyphCount == glyphsBefore) {
        ++stats_.skippedTextCount;
    }
}

}  // namespace voyabon::render2d

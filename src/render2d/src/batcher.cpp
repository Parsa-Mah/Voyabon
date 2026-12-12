#include "voyabon/render2d/batcher.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <type_traits>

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
                    // Text needs font metrics before it can be culled safely.
                    visible = true;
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
                    ++stats_.skippedTextCount;
                    // Text uses a separate pipeline in M8.2; keep it as an
                    // explicit barrier so later sprites cannot batch across it.
                    batchOpen_ = false;
                }
            },
            item.draw);
    }

    stats_.vertexCount = data_.vertices.size();
    stats_.indexCount = data_.indices.size();
    stats_.batchCount = data_.batches.size();
}

bool QuadBatcher::compatible(TextureHandle texture, MaterialId material, BlendMode blend) const {
    if (!batchOpen_ || data_.batches.empty()) {
        return false;
    }
    const Batch& batch = data_.batches.back();
    return batch.texture == texture && batch.material == material && batch.blend == blend;
}

void QuadBatcher::beginBatch(TextureHandle texture, MaterialId material, BlendMode blend) {
    data_.batches.push_back(
        Batch{texture, material, blend, static_cast<std::uint32_t>(data_.indices.size()), 0});
    batchOpen_ = true;
}

void QuadBatcher::emitQuad(Vec2 topLeft, Vec2 topRight, Vec2 bottomRight, Vec2 bottomLeft, float u0,
                           float v0, float u1, float v1, std::uint32_t color, TextureHandle texture,
                           MaterialId material, BlendMode blend) {
    if (data_.vertices.size() >
            static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()) - 4 ||
        data_.indices.size() >
            static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()) - 6) {
        ++stats_.invalidCount;
        return;
    }

    if (!compatible(texture, material, blend)) {
        beginBatch(texture, material, blend);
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

    const Vec2 topLeft = transformCorner(-sprite.origin.x * width, -sprite.origin.y * height);
    const Vec2 topRight =
        transformCorner((1.0f - sprite.origin.x) * width, -sprite.origin.y * height);
    const Vec2 bottomRight =
        transformCorner((1.0f - sprite.origin.x) * width, (1.0f - sprite.origin.y) * height);
    const Vec2 bottomLeft =
        transformCorner(-sprite.origin.x * width, (1.0f - sprite.origin.y) * height);

    emitQuad(topLeft, topRight, bottomRight, bottomLeft, u0, v0, u1, v1, sprite.tint.packedRGBA(),
             sprite.texture, sprite.material, sprite.blend);
}

void QuadBatcher::appendQuad(const QuadDraw& quad, const Camera2D& camera) {
    if (!quad.rect.valid()) {
        ++stats_.invalidCount;
        return;
    }

    const Vec2 topLeft = camera.worldToScreen({quad.rect.left(), quad.rect.top()});
    const Vec2 topRight = camera.worldToScreen({quad.rect.right(), quad.rect.top()});
    const Vec2 bottomRight = camera.worldToScreen({quad.rect.right(), quad.rect.bottom()});
    const Vec2 bottomLeft = camera.worldToScreen({quad.rect.left(), quad.rect.bottom()});

    emitQuad(topLeft, topRight, bottomRight, bottomLeft, 0.0f, 0.0f, 0.0f, 0.0f,
             quad.color.packedRGBA(), kNoTexture, quad.material, quad.blend);
}

}  // namespace voyabon::render2d

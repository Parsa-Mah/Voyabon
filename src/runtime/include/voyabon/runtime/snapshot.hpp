// voyabon-runtime - read-only presentation snapshot value types.
//
// SceneSnapshot holds fixed-point world transforms and quad presentation data;
// it never aliases or mutates runtime state. The separate render2d bridge
// converts it to floats/DrawList at the presentation boundary.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "voyabon/runtime/entity.hpp"
#include "voyabon/runtime/fixed_math.hpp"

namespace voyabon::runtime {

inline constexpr std::size_t kMaxSnapshotItems = 65536;

enum class SnapshotItemKind : std::uint8_t { Quad = 0, Sprite = 1 };

struct SnapshotItem {
    bool operator==(const SnapshotItem&) const = default;

    EntityId entityId = kInvalidEntityId;
    std::string key;
    /// Resolved world affine transform (fixed-point; rotation encoded in b/c).
    Mat2x3Fixed world;
    /// Local normalized rotation in turns (exposed for rotated sprite draws).
    core::Fixed rotationTurns;
    SnapshotItemKind kind = SnapshotItemKind::Quad;
    /// Quad payload for Quad items (colored quads and particles).
    Quad2D quad;
    /// Sprite payload for Sprite items (resolved from sprite/animation docs).
    std::string spriteId;
    PixelRect source;
    bool hasSource = false;
    Vec2Fixed pivot;
    core::Fixed pixelsPerUnit;
    bool flipX = false;
    bool flipY = false;
};

struct SceneSnapshot {
    std::uint64_t tickCount = 0;
    /// Presentation-only interpolation fraction [0, 1); never in state checksums.
    core::Fixed interpolationAlpha;
    /// Drawable items in ascending EntityId order.
    std::vector<SnapshotItem> items;
};

}  // namespace voyabon::runtime

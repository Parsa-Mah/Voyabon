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

struct SnapshotItem {
    EntityId entityId = kInvalidEntityId;
    std::string key;
    /// Resolved world affine transform (fixed-point; rotation encoded in b/c).
    Mat2x3Fixed world;
    /// Local normalized rotation in turns (exposed for future rotated draws).
    core::Fixed rotationTurns;
    Quad2D quad;
};

struct SceneSnapshot {
    std::uint64_t tickCount = 0;
    /// Presentation-only interpolation fraction [0, 1); never in state checksums.
    core::Fixed interpolationAlpha;
    /// Drawable items in ascending EntityId order.
    std::vector<SnapshotItem> items;
};

}  // namespace voyabon::runtime

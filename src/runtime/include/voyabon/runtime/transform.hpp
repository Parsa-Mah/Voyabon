// voyabon-runtime - 2D transform component and deterministic hierarchy resolve.
#pragma once

#include <expected>
#include <vector>

#include "voyabon/error_record.hpp"
#include "voyabon/runtime/fixed_math.hpp"

namespace voyabon::runtime {

class World;

/// Local 2D transform component. Defaults are identity (0,0 / 0 turns / 1,1).
/// Rotation is stored in normalized Q16.16 turns [0, 1).
struct Transform2D {
    Vec2Fixed position;
    core::Fixed rotation;
    Vec2Fixed scale;

    Transform2D();
    static Transform2D identity() { return Transform2D(); }
    bool operator==(const Transform2D&) const = default;
};

/// Build the local affine matrix R(rotation) * S(scale) + translate(position).
std::expected<Mat2x3Fixed, core::ErrorRecord> localTransformMatrix(const Transform2D& transform);

/// Deterministically resolve world transforms for every alive entity.
/// Traversal visits roots and children in ascending EntityId order; cycles,
/// missing parents, and depths beyond kMaxHierarchyDepth are structured errors.
/// Result is indexed by EntityId (size == world.nextEntityId()).
std::expected<std::vector<Mat2x3Fixed>, core::ErrorRecord>
resolveWorldTransforms(const World& world);

}  // namespace voyabon::runtime

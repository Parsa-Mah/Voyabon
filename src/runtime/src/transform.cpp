// voyabon-runtime - transform matrix + deterministic hierarchy resolution.
#include "voyabon/runtime/transform.hpp"

#include <algorithm>
#include <utility>

#include "internal.hpp"
#include "voyabon/runtime/entity.hpp"

namespace voyabon::runtime {

Transform2D::Transform2D() {
    const auto one = core::Fixed::fromBacking(kFixedOne).value();
    scale = Vec2Fixed{one, one};
}

std::expected<Mat2x3Fixed, core::ErrorRecord> localTransformMatrix(const Transform2D& transform) {
    const core::Fixed cos = cosTurns(transform.rotation);
    const core::Fixed sin = sinTurns(transform.rotation);

    // R(turns) * S(scale):
    //   [ cos*sx  -sin*sy ]
    //   [ sin*sx   cos*sy ]
    auto a = fixedMul(cos, transform.scale.x, "local.a");
    if (!a) return std::unexpected(a.error());
    auto sin_sy = fixedMul(sin, transform.scale.y, "local.b");
    if (!sin_sy) return std::unexpected(sin_sy.error());
    auto b = fixedSub(core::Fixed(), *sin_sy, "local.b");
    if (!b) return std::unexpected(b.error());
    auto c = fixedMul(sin, transform.scale.x, "local.c");
    if (!c) return std::unexpected(c.error());
    auto d = fixedMul(cos, transform.scale.y, "local.d");
    if (!d) return std::unexpected(d.error());

    return Mat2x3Fixed{*a, *b, transform.position.x, *c, *d, transform.position.y};
}

std::expected<std::vector<Mat2x3Fixed>, core::ErrorRecord>
resolveWorldTransforms(const World& world) {
    const EntityId nextId = world.nextEntityId();
    std::vector<Mat2x3Fixed> resolved(nextId > 0 ? static_cast<std::size_t>(nextId) : 0);
    const Mat2x3Fixed identity = Mat2x3Fixed::identity();

    for (const EntityId id : world.entitiesSorted()) {
        const EntityId parent = world.parent(id);
        if (parent != kInvalidEntityId && !world.alive(parent)) {
            return std::unexpected(
                detail::makeError("unknown-parent", "entity references a parent that is not alive",
                                  nlohmann::json{{"entity", id}, {"parent", parent}}));
        }
    }

    std::vector<std::pair<EntityId, std::int32_t>> stack;
    std::vector<std::uint8_t> visitedFlags(nextId > 0 ? static_cast<std::size_t>(nextId) : 0, 0);
    std::size_t visited = 0;
    for (const EntityId root : world.entitiesSorted()) {
        if (world.parent(root) != kInvalidEntityId) continue;
        stack.push_back({root, 0});
        while (!stack.empty()) {
            const auto [id, depth] = stack.back();
            stack.pop_back();
            if (depth > kMaxHierarchyDepth) {
                return std::unexpected(detail::makeError(
                    "out-of-range", "hierarchy depth exceeds the supported maximum",
                    nlohmann::json{{"entity", id}, {"max_depth", kMaxHierarchyDepth}}));
            }
            const Transform2D* transform = world.findTransform(id);
            auto local = transform != nullptr
                             ? localTransformMatrix(*transform)
                             : std::expected<Mat2x3Fixed, core::ErrorRecord>(identity);
            if (!local) return std::unexpected(local.error());

            const EntityId parent = world.parent(id);
            const Mat2x3Fixed parentWorld =
                parent == kInvalidEntityId ? identity : resolved[parent];
            auto worldMatrix = composeMat2x3(parentWorld, *local);
            if (!worldMatrix) return std::unexpected(worldMatrix.error());
            resolved[id] = *worldMatrix;
            if (id < visitedFlags.size()) visitedFlags[id] = 1;
            ++visited;

            const std::vector<EntityId> kids = world.children(id);
            // Push in reverse so ascending EntityId children are visited first.
            for (auto it = kids.rbegin(); it != kids.rend(); ++it) {
                stack.push_back({*it, depth + 1});
            }
        }
    }

    if (visited != world.entityCount()) {
        EntityId offender = kInvalidEntityId;
        for (const EntityId id : world.entitiesSorted()) {
            if (id < visitedFlags.size() && visitedFlags[id] == 0) {
                offender = id;
                break;
            }
        }
        return std::unexpected(detail::makeError(
            "parent-cycle", "parent hierarchy contains a cycle (entity unreachable from roots)",
            nlohmann::json{{"entity", offender}}));
    }
    return resolved;
}

}  // namespace voyabon::runtime

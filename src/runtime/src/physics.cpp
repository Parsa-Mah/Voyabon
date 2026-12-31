// voyabon-runtime - deterministic fixed-point 2D physics implementation.
#include "voyabon/runtime/physics.hpp"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <optional>
#include <set>
#include <utility>

#include "internal.hpp"

namespace voyabon::runtime {

namespace {

constexpr std::int32_t kTwoPiBacking = 411775;                     // 2*pi in Q16.16
constexpr std::int32_t kPiBacking = 205887;                        // pi in Q16.16
constexpr std::int32_t kPositionCorrectionPercentBacking = 52429;  // 0.8
constexpr std::int32_t kSlopBacking = 66;                          // ~0.001

core::Fixed fixedInt(std::int32_t whole) {
    return core::Fixed::fromBacking(whole * core::Fixed::kOne).value();
}

core::Fixed fixedRatio(std::int64_t numerator, std::int64_t denominator) {
    const std::int64_t scaled =
        (static_cast<std::int64_t>(core::Fixed::kOne) * numerator) / denominator;
    if (scaled < core::Fixed::kMinBacking) {
        return core::Fixed::fromBacking(core::Fixed::kMinBacking).value();
    }
    if (scaled > core::Fixed::kMaxBacking) {
        return core::Fixed::fromBacking(core::Fixed::kMaxBacking).value();
    }
    return core::Fixed::fromBacking(static_cast<std::int32_t>(scaled)).value();
}

core::Fixed fixedRaw(std::int32_t backing) {
    return core::Fixed::fromBacking(backing).value();
}

bool coordinateInRange(core::Fixed value) {
    return value.backing() >= -kMaxCoordinateBacking && value.backing() <= kMaxCoordinateBacking;
}

core::Fixed absFixed(core::Fixed value) {
    const std::int64_t v = value.backing();
    const std::int64_t a = v < 0 ? -v : v;
    return core::Fixed::fromBacking(
               static_cast<std::int32_t>(std::min<std::int64_t>(a, core::Fixed::kMaxBacking)))
        .value();
}

/// Error-propagating fixed-point calculator (checked arithmetic, compact
/// solver code; the first error is preserved and returned by the caller).
struct Calc {
    std::optional<core::ErrorRecord> error;

    core::Fixed add(core::Fixed a, core::Fixed b, const char* op) {
        auto r = fixedAdd(a, b, op);
        if (!r) {
            if (!error) error = r.error();
            return core::Fixed();
        }
        return *r;
    }
    core::Fixed sub(core::Fixed a, core::Fixed b, const char* op) {
        auto r = fixedSub(a, b, op);
        if (!r) {
            if (!error) error = r.error();
            return core::Fixed();
        }
        return *r;
    }
    core::Fixed mul(core::Fixed a, core::Fixed b, const char* op) {
        auto r = fixedMul(a, b, op);
        if (!r) {
            if (!error) error = r.error();
            return core::Fixed();
        }
        return *r;
    }
    core::Fixed div(core::Fixed a, core::Fixed b, const char* op) {
        auto r = fixedDiv(a, b, op);
        if (!r) {
            if (!error) error = r.error();
            return core::Fixed();
        }
        return *r;
    }
    Vec2Fixed addV(Vec2Fixed a, Vec2Fixed b, const char* op) {
        return {add(a.x, b.x, op), add(a.y, b.y, op)};
    }
    Vec2Fixed subV(Vec2Fixed a, Vec2Fixed b, const char* op) {
        return {sub(a.x, b.x, op), sub(a.y, b.y, op)};
    }
    Vec2Fixed mulV(Vec2Fixed v, core::Fixed scale, const char* op) {
        return {mul(v.x, scale, op), mul(v.y, scale, op)};
    }
    core::Fixed dot(Vec2Fixed a, Vec2Fixed b, const char* op) {
        return add(mul(a.x, b.x, op), mul(a.y, b.y, op), op);
    }
    Vec2Fixed rotate(Vec2Fixed v, core::Fixed turns, const char* op) {
        const core::Fixed c = cosTurns(turns);
        const core::Fixed s = sinTurns(turns);
        return {sub(mul(c, v.x, op), mul(s, v.y, op), op),
                add(mul(s, v.x, op), mul(c, v.y, op), op)};
    }
    Vec2Fixed rotateInv(Vec2Fixed v, core::Fixed turns, const char* op) {
        const core::Fixed c = cosTurns(turns);
        const core::Fixed s = sinTurns(turns);
        return {add(mul(c, v.x, op), mul(s, v.y, op), op),
                sub(mul(c, v.y, op), mul(s, v.x, op), op)};
    }
};

Vec2Fixed negateVec(Calc& calc, Vec2Fixed v, const char* op) {
    return calc.mulV(v, fixedInt(-1), op);
}

struct Shape {
    EntityId id = kInvalidEntityId;
    const Collider2D* collider = nullptr;
    const RigidBody2D* body = nullptr;
    Vec2Fixed position;
    Vec2Fixed scale{fixedInt(1), fixedInt(1)};
    core::Fixed rotation;
    Vec2Fixed center;
    Vec2Fixed velocity;
    core::Fixed angularVelocity;
    bool dynamic = false;
    bool kinematic = false;
    core::Fixed invMass;
    core::Fixed invInertia;
    core::Fixed friction;
    core::Fixed restitution;
};

struct Aabb {
    Vec2Fixed min;
    Vec2Fixed max;
};

Vec2Fixed axisX(core::Fixed rotation) {
    return {cosTurns(rotation), sinTurns(rotation)};
}
Vec2Fixed axisY(core::Fixed rotation) {
    return {fixedRaw(-sinTurns(rotation).backing()), cosTurns(rotation)};
}

Aabb shapeAabb(const Shape& shape) {
    const Collider2D& collider = *shape.collider;
    const auto clamp = [](std::int64_t value) -> core::Fixed {
        if (value < core::Fixed::kMinBacking) value = core::Fixed::kMinBacking;
        if (value > core::Fixed::kMaxBacking) value = core::Fixed::kMaxBacking;
        return core::Fixed::fromBacking(static_cast<std::int32_t>(value)).value();
    };
    const std::int64_t cx = shape.center.x.backing();
    const std::int64_t cy = shape.center.y.backing();
    if (collider.shape == ColliderShape::Circle) {
        const std::int64_t r = collider.radius.backing();
        return {{clamp(cx - r), clamp(cy - r)}, {clamp(cx + r), clamp(cy + r)}};
    }
    const std::int64_t absC =
        std::abs(static_cast<std::int64_t>(cosTurns(shape.rotation).backing()));
    const std::int64_t absS =
        std::abs(static_cast<std::int64_t>(sinTurns(shape.rotation).backing()));
    const std::int64_t hx = collider.halfExtents.x.backing();
    const std::int64_t hy = collider.halfExtents.y.backing();
    const std::int64_t ex = (absC * hx + absS * hy) / core::Fixed::kOne;
    const std::int64_t ey = (absS * hx + absC * hy) / core::Fixed::kOne;
    return {{clamp(cx - ex), clamp(cy - ey)}, {clamp(cx + ex), clamp(cy + ey)}};
}

struct Manifold {
    Vec2Fixed normal;  // from A to B
    core::Fixed penetration;
    Vec2Fixed point;
};

std::optional<Manifold> collideBoxBox(Calc& calc, const Shape& a, const Shape& b) {
    const Vec2Fixed delta = calc.subV(b.center, a.center, "collide.delta");
    const Vec2Fixed aX = axisX(a.rotation);
    const Vec2Fixed aY = axisY(a.rotation);
    const Vec2Fixed bX = axisX(b.rotation);
    const Vec2Fixed bY = axisY(b.rotation);
    const Vec2Fixed axes[4] = {aX, aY, bX, bY};

    bool found = false;
    core::Fixed bestOverlap;
    Vec2Fixed bestNormal;
    for (const Vec2Fixed& axis : axes) {
        const core::Fixed rA = calc.add(calc.mul(absFixed(calc.dot(axis, aX, "collide.r")),
                                                 a.collider->halfExtents.x, "collide.r"),
                                        calc.mul(absFixed(calc.dot(axis, aY, "collide.r")),
                                                 a.collider->halfExtents.y, "collide.r"),
                                        "collide.r");
        const core::Fixed rB = calc.add(calc.mul(absFixed(calc.dot(axis, bX, "collide.r")),
                                                 b.collider->halfExtents.x, "collide.r"),
                                        calc.mul(absFixed(calc.dot(axis, bY, "collide.r")),
                                                 b.collider->halfExtents.y, "collide.r"),
                                        "collide.r");
        const core::Fixed distance = absFixed(calc.dot(delta, axis, "collide.dist"));
        const core::Fixed overlap =
            calc.sub(calc.add(rA, rB, "collide.overlap"), distance, "collide.overlap");
        if (calc.error) return std::nullopt;
        if (overlap.backing() <= 0) return std::nullopt;
        if (!found || overlap.backing() < bestOverlap.backing()) {
            found = true;
            bestOverlap = overlap;
            const core::Fixed sign =
                calc.dot(delta, axis, "collide.sign").backing() < 0 ? fixedInt(-1) : fixedInt(1);
            bestNormal = calc.mulV(axis, sign, "collide.normal");
        }
    }
    if (!found || calc.error) return std::nullopt;
    // M8b.1 uses the center midpoint as the OBB contact point (face-clipping
    // manifolds are a later refinement); this avoids spurious torque when two
    // axis-aligned faces meet symmetrically.
    const Vec2Fixed midpoint = calc.mulV(calc.addV(a.center, b.center, "collide.point"),
                                         fixedRatio(1, 2), "collide.point");
    if (calc.error) return std::nullopt;
    return Manifold{bestNormal, bestOverlap, midpoint};
}

std::optional<Manifold> collideCircleCircle(Calc& calc, const Shape& a, const Shape& b) {
    const Vec2Fixed delta = calc.subV(b.center, a.center, "collide.cc.delta");
    auto dist = fixedLength(delta);
    if (!dist) {
        if (!calc.error) calc.error = dist.error();
        return std::nullopt;
    }
    const core::Fixed radiusSum =
        calc.add(a.collider->radius, b.collider->radius, "collide.cc.radius");
    if (calc.error || dist->backing() >= radiusSum.backing()) return std::nullopt;
    Vec2Fixed normal;
    if (dist->backing() == 0) {
        normal = {fixedInt(1), core::Fixed()};
    } else {
        auto normalized = fixedNormalize(delta);
        if (!normalized) {
            if (!calc.error) calc.error = normalized.error();
            return std::nullopt;
        }
        normal = *normalized;
    }
    const core::Fixed penetration = calc.sub(radiusSum, *dist, "collide.cc.pen");
    const Vec2Fixed point =
        calc.addV(a.center,
                  calc.mulV(normal,
                            calc.sub(a.collider->radius,
                                     calc.mul(penetration, fixedRatio(1, 2), "collide.cc.point"),
                                     "collide.cc.point"),
                            "collide.cc.point"),
                  "collide.cc.point");
    if (calc.error) return std::nullopt;
    return Manifold{normal, penetration, point};
}

/// Circle (A) vs box (B); returns normal from circle to box.
std::optional<Manifold> collideCircleBox(Calc& calc, const Shape& circle, const Shape& box) {
    const Vec2Fixed delta = calc.subV(circle.center, box.center, "collide.cb.delta");
    const Vec2Fixed local = calc.rotateInv(delta, box.rotation, "collide.cb.local");
    const core::Fixed hx = box.collider->halfExtents.x;
    const core::Fixed hy = box.collider->halfExtents.y;
    const auto clampFixed = [](core::Fixed value, core::Fixed lo, core::Fixed hi) {
        if (value.backing() < lo.backing()) return lo;
        if (value.backing() > hi.backing()) return hi;
        return value;
    };
    const core::Fixed negHx = fixedRaw(-hx.backing());
    const core::Fixed negHy = fixedRaw(-hy.backing());
    const Vec2Fixed closest{clampFixed(local.x, negHx, hx), clampFixed(local.y, negHy, hy)};
    const Vec2Fixed diff = calc.subV(local, closest, "collide.cb.diff");
    const bool inside = diff.x.backing() == 0 && diff.y.backing() == 0;
    Vec2Fixed normalBoxToCircle;
    core::Fixed penetration;
    Vec2Fixed pointLocal;
    if (!inside) {
        auto dist = fixedLength(diff);
        if (!dist) {
            if (!calc.error) calc.error = dist.error();
            return std::nullopt;
        }
        if (calc.error || dist->backing() >= circle.collider->radius.backing()) return std::nullopt;
        auto normalized = fixedNormalize(diff);
        if (!normalized) {
            if (!calc.error) calc.error = normalized.error();
            return std::nullopt;
        }
        normalBoxToCircle = *normalized;
        penetration = calc.sub(circle.collider->radius, *dist, "collide.cb.pen");
        pointLocal = closest;
    } else {
        const core::Fixed dx = calc.sub(hx, absFixed(local.x), "collide.cb.face");
        const core::Fixed dy = calc.sub(hy, absFixed(local.y), "collide.cb.face");
        if (dx.backing() <= dy.backing()) {
            const core::Fixed sign = local.x.backing() >= 0 ? fixedInt(1) : fixedInt(-1);
            normalBoxToCircle = {sign, core::Fixed()};
            penetration = calc.add(circle.collider->radius, dx, "collide.cb.pen");
            pointLocal = {calc.mul(sign, hx, "collide.cb.point"), local.y};
        } else {
            const core::Fixed sign = local.y.backing() >= 0 ? fixedInt(1) : fixedInt(-1);
            normalBoxToCircle = {core::Fixed(), sign};
            penetration = calc.add(circle.collider->radius, dy, "collide.cb.pen");
            pointLocal = {local.x, calc.mul(sign, hy, "collide.cb.point")};
        }
    }
    const Vec2Fixed normalBoxToCircleWorld =
        calc.rotate(normalBoxToCircle, box.rotation, "collide.cb.n");
    const Vec2Fixed normalCircleToBox = negateVec(calc, normalBoxToCircleWorld, "collide.cb.n");
    const Vec2Fixed pointWorld = calc.addV(
        box.center, calc.rotate(pointLocal, box.rotation, "collide.cb.world"), "collide.cb.world");
    if (calc.error) return std::nullopt;
    return Manifold{normalCircleToBox, penetration, pointWorld};
}

std::optional<Manifold> collideShapes(Calc& calc, const Shape& a, const Shape& b) {
    const bool aCircle = a.collider->shape == ColliderShape::Circle;
    const bool bCircle = b.collider->shape == ColliderShape::Circle;
    if (!aCircle && !bCircle) return collideBoxBox(calc, a, b);
    if (aCircle && bCircle) return collideCircleCircle(calc, a, b);
    if (aCircle) return collideCircleBox(calc, a, b);
    auto manifold = collideCircleBox(calc, b, a);
    if (!manifold) return std::nullopt;
    manifold->normal = negateVec(calc, manifold->normal, "collide.flip");
    if (calc.error) return std::nullopt;
    return manifold;
}

struct BodyDerived {
    core::Fixed invMass;
    core::Fixed invInertia;
};

std::optional<BodyDerived> deriveBody(Calc& calc, const Shape& shape) {
    if (!shape.dynamic || shape.collider == nullptr) {
        return BodyDerived{core::Fixed(), core::Fixed()};
    }
    const RigidBody2D& body = *shape.body;
    const Collider2D& collider = *shape.collider;
    core::Fixed area;
    if (collider.shape == ColliderShape::Circle) {
        area = calc.mul(fixedRaw(kPiBacking),
                        calc.mul(collider.radius, collider.radius, "mass.area"), "mass.area");
    } else {
        area = calc.mul(calc.mul(fixedInt(2), collider.halfExtents.x, "mass.area"),
                        calc.mul(fixedInt(2), collider.halfExtents.y, "mass.area"), "mass.area");
    }
    const core::Fixed mass = calc.mul(body.density, area, "mass.mass");
    if (calc.error) {
        calc.error = detail::makeError("out-of-range",
                                       "dynamic body mass/inertia exceeds fixed-point bounds",
                                       nlohmann::json{{"entity", shape.id}, {"limit", 4096}});
        return std::nullopt;
    }
    if (mass.backing() <= 0 || mass.backing() > 4096 * core::Fixed::kOne) {
        calc.error = detail::makeError("out-of-range",
                                       "dynamic body mass is outside the supported M8b.1 range",
                                       nlohmann::json{{"limit", 4096}, {"entity", shape.id}});
        return std::nullopt;
    }
    core::Fixed inertia;
    if (collider.shape == ColliderShape::Circle) {
        inertia =
            calc.div(calc.mul(mass, calc.mul(collider.radius, collider.radius, "mass.inertia"),
                              "mass.inertia"),
                     fixedInt(2), "mass.inertia");
    } else {
        const core::Fixed w = calc.mul(fixedInt(2), collider.halfExtents.x, "mass.inertia");
        const core::Fixed h = calc.mul(fixedInt(2), collider.halfExtents.y, "mass.inertia");
        const core::Fixed sum = calc.add(calc.mul(w, w, "mass.inertia"),
                                         calc.mul(h, h, "mass.inertia"), "mass.inertia");
        inertia = calc.div(calc.mul(mass, sum, "mass.inertia"), fixedInt(12), "mass.inertia");
    }
    if (calc.error) {
        calc.error = detail::makeError("out-of-range",
                                       "dynamic body mass/inertia exceeds fixed-point bounds",
                                       nlohmann::json{{"entity", shape.id}, {"limit", 8192}});
        return std::nullopt;
    }
    if (inertia.backing() <= 0 || inertia.backing() > 8192 * core::Fixed::kOne) {
        calc.error = detail::makeError("out-of-range",
                                       "dynamic body inertia is outside the supported M8b.1 range",
                                       nlohmann::json{{"limit", 8192}, {"entity", shape.id}});
        return std::nullopt;
    }
    return BodyDerived{calc.div(fixedInt(1), mass, "mass.inv"),
                       calc.div(fixedInt(1), inertia, "mass.inv")};
}

std::uint64_t integerSqrt64(std::uint64_t value) {
    std::uint64_t result = 0;
    std::uint64_t bit = std::uint64_t{1} << 62;
    while (bit > value)
        bit >>= 2;
    while (bit != 0) {
        if (value >= result + bit) {
            value -= result + bit;
            result = (result >> 1) + bit;
        } else {
            result >>= 1;
        }
        bit >>= 2;
    }
    return result;
}

struct ContactWork {
    EntityId a = kInvalidEntityId;
    EntityId b = kInvalidEntityId;
    Vec2Fixed normal;
    Vec2Fixed tangent;
    core::Fixed penetration;
    Vec2Fixed point;
    Vec2Fixed rA;
    Vec2Fixed rB;
    core::Fixed normalMass;
    core::Fixed tangentMass;
    core::Fixed normalImpulse;
    core::Fixed tangentImpulse;
    core::Fixed restitution;
    core::Fixed friction;
    std::size_t indexA = 0;
    std::size_t indexB = 0;
};

}  // namespace

std::optional<core::ErrorRecord> validatePhysicsConfig(const PhysicsConfig& config,
                                                       const std::string& field) {
    if (!coordinateInRange(config.gravity.x) || !coordinateInRange(config.gravity.y)) {
        return core::ErrorRecord("out-of-range",
                                 "physics gravity exceeds the safe coordinate range",
                                 nlohmann::json{{"field", field}, {"limit", kMaxCoordinateUnits}});
    }
    if (config.iterations == 0 || config.iterations > kMaxPhysicsIterations) {
        return core::ErrorRecord(
            "out-of-range", "physics iterations must be within [1, 16]",
            nlohmann::json{{"field", field}, {"limit", kMaxPhysicsIterations}});
    }
    if (config.substeps == 0 || config.substeps > kMaxPhysicsSubsteps) {
        return core::ErrorRecord("out-of-range", "physics substeps must be within [1, 4]",
                                 nlohmann::json{{"field", field}, {"limit", kMaxPhysicsSubsteps}});
    }
    return std::nullopt;
}

PhysicsWorld::PhysicsWorld(PhysicsConfig config) : config_(config) {
    if (validatePhysicsConfig(config_)) config_ = PhysicsConfig{};
}

std::expected<void, core::ErrorRecord> PhysicsWorld::setConfig(PhysicsConfig config) {
    if (auto error = validatePhysicsConfig(config)) return std::unexpected(std::move(*error));
    config_ = config;
    return {};
}

std::expected<void, core::ErrorRecord> PhysicsWorld::step(World& world) {
    const core::Fixed one = fixedInt(1);

    std::vector<Shape> shapes;
    const std::vector<EntityId> colliderIds = world.entitiesWithCollider();
    const std::vector<EntityId> bodyIds = world.entitiesWithBody();
    std::set<EntityId> allIds(colliderIds.begin(), colliderIds.end());
    allIds.insert(bodyIds.begin(), bodyIds.end());
    for (const EntityId id : allIds) {
        if (world.parent(id) != kInvalidEntityId) {
            return std::unexpected(detail::makeError(
                "invalid-value", "physics collider/body entities must be root-level in M8b.1",
                nlohmann::json{{"entity", id}}));
        }
    }
    for (const EntityId id : allIds) {
        Shape shape;
        shape.id = id;
        shape.collider = world.findCollider(id);
        shape.body = world.findBody(id);
        const Transform2D* transform = world.findTransform(id);
        Transform2D local = transform != nullptr ? *transform : Transform2D();
        shape.position = local.position;
        shape.scale = local.scale;
        shape.rotation = normalizeTurns(local.rotation);
        if (shape.body != nullptr) {
            shape.velocity = shape.body->velocity;
            shape.angularVelocity = shape.body->angularVelocity;
            shape.dynamic = shape.body->motion == BodyMotion::Dynamic;
            shape.kinematic = shape.body->motion == BodyMotion::Kinematic;
            shape.friction = shape.body->friction;
            shape.restitution = shape.body->restitution;
        }
        if (shape.collider != nullptr) {
            Calc calc;
            shape.center =
                calc.addV(shape.position,
                          calc.rotate(shape.collider->offset, shape.rotation, "physics.offset"),
                          "physics.center");
            if (calc.error) return std::unexpected(*calc.error);
        } else {
            shape.center = shape.position;
        }
        shapes.push_back(shape);
    }
    for (Shape& shape : shapes) {
        Calc calc;
        auto derived = deriveBody(calc, shape);
        if (!derived) {
            if (calc.error) return std::unexpected(*calc.error);
            return std::unexpected(detail::makeError("invalid-value", "invalid physics body",
                                                     nlohmann::json{{"entity", shape.id}}));
        }
        shape.invMass = derived->invMass;
        shape.invInertia = derived->invInertia;
    }

    const core::Fixed dt =
        config_.substeps == 1 ? one : fixedRatio(1, static_cast<std::int32_t>(config_.substeps));
    // Stage warm-start/contact/body updates locally so a failed direct
    // PhysicsWorld::step leaves member state unchanged until commit.
    std::map<std::pair<EntityId, EntityId>, WarmStart> workingWarmStart = warmStart_;
    std::map<std::pair<EntityId, EntityId>, WarmStart> nextWarmStart;
    std::vector<ContactPoint> finalContacts;

    for (std::uint32_t substep = 0; substep < config_.substeps; ++substep) {
        // 1. Integrate dynamic/kinematic bodies.
        for (Shape& shape : shapes) {
            if (!shape.dynamic && !shape.kinematic) continue;
            Calc calc;
            if (shape.dynamic) {
                const Vec2Fixed accel =
                    calc.mulV(config_.gravity, shape.body->gravityScale, "physics.gravity");
                shape.velocity = calc.addV(shape.velocity, calc.mulV(accel, dt, "physics.velocity"),
                                           "physics.velocity");
            }
            shape.position = calc.addV(
                shape.position, calc.mulV(shape.velocity, dt, "physics.integrate"), "physics.pos");
            shape.rotation = normalizeTurns(
                calc.add(shape.rotation, calc.mul(shape.angularVelocity, dt, "physics.rotate"),
                         "physics.rot"));
            if (shape.collider != nullptr) {
                shape.center =
                    calc.addV(shape.position,
                              calc.rotate(shape.collider->offset, shape.rotation, "physics.offset"),
                              "physics.center");
            } else {
                shape.center = shape.position;
            }
            if (calc.error) return std::unexpected(*calc.error);
            if (!coordinateInRange(shape.position.x) || !coordinateInRange(shape.position.y)) {
                return std::unexpected(detail::makeError(
                    "out-of-range", "physics body left the safe coordinate range",
                    nlohmann::json{{"entity", shape.id}, {"limit", kMaxCoordinateUnits}}));
            }
        }

        // 2. Broadphase: sweep-and-prune, canonical pair list.
        std::vector<std::pair<std::size_t, Aabb>> aabbs;
        for (std::size_t i = 0; i < shapes.size(); ++i) {
            if (shapes[i].collider != nullptr) aabbs.push_back({i, shapeAabb(shapes[i])});
        }
        std::sort(aabbs.begin(), aabbs.end(), [](const auto& lhs, const auto& rhs) {
            if (lhs.second.min.x != rhs.second.min.x) return lhs.second.min.x < rhs.second.min.x;
            return lhs.first < rhs.first;
        });
        std::vector<std::pair<std::size_t, std::size_t>> pairs;
        for (std::size_t i = 0; i < aabbs.size(); ++i) {
            for (std::size_t j = i + 1; j < aabbs.size(); ++j) {
                if (aabbs[j].second.min.x.backing() >= aabbs[i].second.max.x.backing()) break;
                if (aabbs[j].second.min.y.backing() >= aabbs[i].second.max.y.backing() ||
                    aabbs[i].second.min.y.backing() >= aabbs[j].second.max.y.backing()) {
                    continue;
                }
                std::size_t a = aabbs[i].first;
                std::size_t b = aabbs[j].first;
                if (a > b) std::swap(a, b);
                pairs.push_back({a, b});
            }
        }
        std::sort(pairs.begin(), pairs.end());
        if (pairs.size() > kMaxPhysicsPairs) {
            return std::unexpected(detail::makeError(
                "out-of-range", "physics broadphase pair count exceeds the runtime limit",
                nlohmann::json{{"limit", kMaxPhysicsPairs}}));
        }

        // 3. Narrowphase with layer/mask filter.
        std::vector<ContactWork> works;
        for (const auto& [indexA, indexB] : pairs) {
            const Shape& a = shapes[indexA];
            const Shape& b = shapes[indexB];
            if ((a.collider->category & b.collider->mask) == 0 ||
                (b.collider->category & a.collider->mask) == 0) {
                continue;
            }
            Calc calc;
            auto manifold = collideShapes(calc, a, b);
            if (calc.error) return std::unexpected(*calc.error);
            if (!manifold) continue;
            ContactWork work;
            work.a = a.id;
            work.b = b.id;
            work.normal = manifold->normal;
            work.tangent = {fixedRaw(-manifold->normal.y.backing()), manifold->normal.x};
            work.penetration = manifold->penetration;
            work.point = manifold->point;
            work.rA = {fixedRaw(manifold->point.x.backing() - a.center.x.backing()),
                       fixedRaw(manifold->point.y.backing() - a.center.y.backing())};
            work.rB = {fixedRaw(manifold->point.x.backing() - b.center.x.backing()),
                       fixedRaw(manifold->point.y.backing() - b.center.y.backing())};
            const std::int32_t frictionSum = (a.body != nullptr ? a.body->friction.backing() : 0) +
                                             (b.body != nullptr ? b.body->friction.backing() : 0);
            work.friction = fixedRatio(frictionSum, 2 * core::Fixed::kOne);
            work.restitution = a.body != nullptr ? a.body->restitution : core::Fixed();
            if (b.body != nullptr && b.body->restitution.backing() > work.restitution.backing()) {
                work.restitution = b.body->restitution;
            }
            work.indexA = indexA;
            work.indexB = indexB;
            const auto cached = workingWarmStart.find({work.a, work.b});
            if (cached != workingWarmStart.end()) {
                work.normalImpulse = cached->second.normalImpulse;
                work.tangentImpulse = cached->second.tangentImpulse;
            }
            works.push_back(std::move(work));
        }
        std::sort(works.begin(), works.end(), [](const ContactWork& x, const ContactWork& y) {
            if (x.a != y.a) return x.a < y.a;
            return x.b < y.b;
        });
        if (works.size() > kMaxPhysicsContacts) {
            return std::unexpected(
                detail::makeError("out-of-range", "physics contact count exceeds the runtime limit",
                                  nlohmann::json{{"limit", kMaxPhysicsContacts}}));
        }

        // 4. Effective masses and warm start.
        for (ContactWork& contact : works) {
            Calc calc;
            const Shape& a = shapes[contact.indexA];
            const Shape& b = shapes[contact.indexB];
            const auto arm = [&](const Vec2Fixed& r, const Vec2Fixed& axis) {
                return calc.sub(calc.mul(r.x, axis.y, "solver.arm"),
                                calc.mul(r.y, axis.x, "solver.arm"), "solver.arm");
            };
            const core::Fixed rnA = arm(contact.rA, contact.normal);
            const core::Fixed rnB = arm(contact.rB, contact.normal);
            const core::Fixed rtA = arm(contact.rA, contact.tangent);
            const core::Fixed rtB = arm(contact.rB, contact.tangent);
            const core::Fixed normalDenom = calc.add(
                calc.add(
                    calc.add(a.invMass, b.invMass, "solver.mass"),
                    calc.add(calc.mul(a.invInertia, calc.mul(rnA, rnA, "solver.i"), "solver.mass"),
                             calc.mul(b.invInertia, calc.mul(rnB, rnB, "solver.i"), "solver.mass"),
                             "solver.mass"),
                    "solver.mass"),
                core::Fixed(), "solver.mass");
            const core::Fixed tangentDenom = calc.add(
                calc.add(
                    calc.add(a.invMass, b.invMass, "solver.mass"),
                    calc.add(calc.mul(a.invInertia, calc.mul(rtA, rtA, "solver.i"), "solver.mass"),
                             calc.mul(b.invInertia, calc.mul(rtB, rtB, "solver.i"), "solver.mass"),
                             "solver.mass"),
                    "solver.mass"),
                core::Fixed(), "solver.mass");
            if (calc.error) return std::unexpected(*calc.error);
            contact.normalMass = normalDenom.backing() > 0
                                     ? calc.div(one, normalDenom, "solver.inv")
                                     : core::Fixed();
            contact.tangentMass = tangentDenom.backing() > 0
                                      ? calc.div(one, tangentDenom, "solver.inv")
                                      : core::Fixed();
            if (calc.error) return std::unexpected(*calc.error);

            if (contact.normalImpulse.backing() != 0 || contact.tangentImpulse.backing() != 0) {
                Shape& shapeA = shapes[contact.indexA];
                Shape& shapeB = shapes[contact.indexB];
                const Vec2Fixed impulse =
                    calc.addV(calc.mulV(contact.normal, contact.normalImpulse, "solver.warm"),
                              calc.mulV(contact.tangent, contact.tangentImpulse, "solver.warm"),
                              "solver.warm");
                const auto apply = [&](Shape& target, Vec2Fixed impulseVec, const Vec2Fixed& r) {
                    target.velocity = calc.addV(
                        target.velocity, calc.mulV(impulseVec, target.invMass, "solver.warm"),
                        "solver.warm");
                    const core::Fixed torque =
                        calc.sub(calc.mul(r.x, impulseVec.y, "solver.warm"),
                                 calc.mul(r.y, impulseVec.x, "solver.warm"), "solver.warm");
                    const core::Fixed radDelta = calc.mul(target.invInertia, torque, "solver.warm");
                    target.angularVelocity = calc.add(
                        target.angularVelocity,
                        calc.div(radDelta, fixedRaw(kTwoPiBacking), "solver.warm"), "solver.warm");
                };
                apply(shapeB, impulse, contact.rB);
                apply(shapeA, negateVec(calc, impulse, "solver.warm"), contact.rA);
                if (calc.error) return std::unexpected(*calc.error);
            }
        }

        // 5. Sequential impulses (normal + Coulomb friction).
        for (std::uint32_t iteration = 0; iteration < config_.iterations; ++iteration) {
            for (ContactWork& contact : works) {
                Shape& a = shapes[contact.indexA];
                Shape& b = shapes[contact.indexB];
                Calc calc;
                const auto relativeVelocity = [&]() -> Vec2Fixed {
                    const Vec2Fixed wa =
                        calc.mulV({fixedRaw(-contact.rA.y.backing()), contact.rA.x},
                                  calc.mul(a.angularVelocity, fixedRaw(kTwoPiBacking), "solver.w"),
                                  "solver.w");
                    const Vec2Fixed wb =
                        calc.mulV({fixedRaw(-contact.rB.y.backing()), contact.rB.x},
                                  calc.mul(b.angularVelocity, fixedRaw(kTwoPiBacking), "solver.w"),
                                  "solver.w");
                    return calc.subV(calc.addV(b.velocity, wb, "solver.rel"),
                                     calc.addV(a.velocity, wa, "solver.rel"), "solver.rel");
                };
                const auto applyImpulse = [&](Shape& target, const Vec2Fixed& r,
                                              Vec2Fixed impulse) {
                    target.velocity = calc.addV(target.velocity,
                                                calc.mulV(impulse, target.invMass, "solver.apply"),
                                                "solver.apply");
                    const core::Fixed torque =
                        calc.sub(calc.mul(r.x, impulse.y, "solver.apply"),
                                 calc.mul(r.y, impulse.x, "solver.apply"), "solver.apply");
                    const core::Fixed radDelta =
                        calc.mul(target.invInertia, torque, "solver.apply");
                    target.angularVelocity =
                        calc.add(target.angularVelocity,
                                 calc.div(radDelta, fixedRaw(kTwoPiBacking), "solver.apply"),
                                 "solver.apply");
                };
                const Vec2Fixed relVel = relativeVelocity();
                const core::Fixed vn = calc.dot(relVel, contact.normal, "solver.vn");
                core::Fixed targetDelta;
                if (vn.backing() < 0) {
                    const core::Fixed restitutionBias =
                        calc.mul(contact.restitution, absFixed(vn), "solver.bias");
                    targetDelta = calc.add(absFixed(vn), restitutionBias, "solver.lambda");
                } else {
                    // Separating contact: allow the accumulated warm-start impulse
                    // to be reduced (the accumulated clamp below keeps it >= 0).
                    targetDelta = fixedRaw(-vn.backing());
                }
                const core::Fixed lambda =
                    calc.mul(contact.normalMass, targetDelta, "solver.lambda");
                const core::Fixed oldNormal = contact.normalImpulse;
                core::Fixed newNormal = calc.add(oldNormal, lambda, "solver.accum");
                if (newNormal.backing() < 0) newNormal = core::Fixed();
                const core::Fixed deltaNormal = calc.sub(newNormal, oldNormal, "solver.delta");
                contact.normalImpulse = newNormal;
                const Vec2Fixed normalImpulse =
                    calc.mulV(contact.normal, deltaNormal, "solver.imp");
                applyImpulse(b, contact.rB, normalImpulse);
                applyImpulse(a, contact.rA, negateVec(calc, normalImpulse, "solver.imp"));

                const Vec2Fixed relVel2 = relativeVelocity();
                const core::Fixed vt = calc.dot(relVel2, contact.tangent, "solver.vt");
                const core::Fixed lambdaT =
                    calc.mul(contact.tangentMass, fixedRaw(-vt.backing()), "solver.lambdaT");
                const core::Fixed oldTangent = contact.tangentImpulse;
                core::Fixed newTangent = calc.add(oldTangent, lambdaT, "solver.accumT");
                const core::Fixed maxFriction =
                    calc.mul(contact.friction, contact.normalImpulse, "solver.friction");
                if (newTangent.backing() > maxFriction.backing()) newTangent = maxFriction;
                if (newTangent.backing() < -maxFriction.backing()) {
                    newTangent = fixedRaw(-maxFriction.backing());
                }
                const core::Fixed deltaTangent = calc.sub(newTangent, oldTangent, "solver.deltaT");
                contact.tangentImpulse = newTangent;
                const Vec2Fixed tangentImpulse =
                    calc.mulV(contact.tangent, deltaTangent, "solver.impT");
                applyImpulse(b, contact.rB, tangentImpulse);
                applyImpulse(a, contact.rA, negateVec(calc, tangentImpulse, "solver.impT"));
                if (calc.error) return std::unexpected(*calc.error);
            }
        }

        // 6. Positional correction (linear, bounded, `slop` tolerance).
        for (ContactWork& contact : works) {
            Shape& a = shapes[contact.indexA];
            Shape& b = shapes[contact.indexB];
            Calc calc;
            const core::Fixed invMassSum = calc.add(a.invMass, b.invMass, "solver.corr");
            if (calc.error) return std::unexpected(*calc.error);
            if (invMassSum.backing() <= 0) continue;
            const core::Fixed pen =
                contact.penetration.backing() > kSlopBacking ? contact.penetration : core::Fixed();
            const core::Fixed correction =
                calc.div(calc.mul(pen, fixedRaw(kPositionCorrectionPercentBacking), "solver.corr"),
                         invMassSum, "solver.corr");
            const Vec2Fixed delta = calc.mulV(contact.normal, correction, "solver.corr");
            a.position =
                calc.subV(a.position, calc.mulV(delta, a.invMass, "solver.corr"), "solver.corr");
            b.position =
                calc.addV(b.position, calc.mulV(delta, b.invMass, "solver.corr"), "solver.corr");
            if (a.collider != nullptr) {
                a.center = calc.addV(a.position,
                                     calc.rotate(a.collider->offset, a.rotation, "physics.offset"),
                                     "physics.center");
            }
            if (b.collider != nullptr) {
                b.center = calc.addV(b.position,
                                     calc.rotate(b.collider->offset, b.rotation, "physics.offset"),
                                     "physics.center");
            }
            if (calc.error) return std::unexpected(*calc.error);
        }

        finalContacts.clear();
        nextWarmStart.clear();
        for (const ContactWork& contact : works) {
            ContactPoint out;
            out.a = contact.a;
            out.b = contact.b;
            out.normal = contact.normal;
            out.penetration = contact.penetration;
            out.point = contact.point;
            out.normalImpulse = contact.normalImpulse;
            out.tangentImpulse = contact.tangentImpulse;
            finalContacts.push_back(out);
            nextWarmStart[{contact.a, contact.b}] =
                WarmStart{contact.normalImpulse, contact.tangentImpulse};
        }
        workingWarmStart = nextWarmStart;
    }

    std::vector<std::pair<EntityId, Transform2D>> transformWrites;
    std::vector<std::pair<EntityId, RigidBody2D>> bodyWrites;
    for (const Shape& shape : shapes) {
        if (!shape.dynamic && !shape.kinematic) continue;
        if (!world.alive(shape.id)) {
            return std::unexpected(detail::makeError("unknown-entity",
                                                     "physics entity is not alive",
                                                     nlohmann::json{{"entity", shape.id}}));
        }
        if (!coordinateInRange(shape.position.x) || !coordinateInRange(shape.position.y)) {
            return std::unexpected(detail::makeError(
                "out-of-range", "physics body left the safe coordinate range",
                nlohmann::json{{"entity", shape.id}, {"limit", kMaxCoordinateUnits}}));
        }
        Transform2D transform;
        transform.position = shape.position;
        transform.rotation = normalizeTurns(shape.rotation);
        transform.scale = shape.scale;
        transformWrites.emplace_back(shape.id, transform);
        if (shape.body != nullptr) {
            RigidBody2D updated = *shape.body;
            updated.velocity = shape.velocity;
            updated.angularVelocity = shape.angularVelocity;
            if (!coordinateInRange(updated.velocity.x) || !coordinateInRange(updated.velocity.y)) {
                return std::unexpected(detail::makeError(
                    "out-of-range", "physics body velocity exceeds the safe coordinate range",
                    nlohmann::json{{"entity", shape.id}, {"limit", kMaxCoordinateUnits}}));
            }
            if (auto error = validateRigidBody2D(updated, "body")) {
                return std::unexpected(*error);
            }
            bodyWrites.emplace_back(shape.id, updated);
        }
    }
    for (const auto& [id, transform] : transformWrites) {
        if (auto result = world.setTransform(id, transform); !result) {
            return std::unexpected(result.error());
        }
    }
    for (const auto& [id, body] : bodyWrites) {
        if (auto result = world.setBody(id, body); !result) {
            return std::unexpected(result.error());
        }
    }
    contacts_ = std::move(finalContacts);
    warmStart_ = std::move(workingWarmStart);
    return {};
}

std::vector<EntityId> PhysicsWorld::overlapPoint(const World& world, Vec2Fixed point) const {
    std::vector<EntityId> hits;
    for (const EntityId id : world.entitiesWithCollider()) {
        const Collider2D* collider = world.findCollider(id);
        const Transform2D* transform = world.findTransform(id);
        const Transform2D local = transform != nullptr ? *transform : Transform2D();
        Calc calc;
        const Vec2Fixed center =
            calc.addV(local.position, calc.rotate(collider->offset, local.rotation, "query.offset"),
                      "query.center");
        const Vec2Fixed delta = calc.subV(point, center, "query.delta");
        if (calc.error) continue;
        bool inside = false;
        if (collider->shape == ColliderShape::Circle) {
            auto dist = fixedLength(delta);
            if (dist) inside = dist->backing() <= collider->radius.backing();
        } else {
            const Vec2Fixed localPoint = calc.rotateInv(delta, local.rotation, "query.local");
            inside = std::abs(localPoint.x.backing()) <= collider->halfExtents.x.backing() &&
                     std::abs(localPoint.y.backing()) <= collider->halfExtents.y.backing();
        }
        if (inside) hits.push_back(id);
    }
    std::sort(hits.begin(), hits.end());
    return hits;
}

std::vector<EntityId> PhysicsWorld::overlapCircle(const World& world, Vec2Fixed center,
                                                  core::Fixed radius) const {
    std::vector<EntityId> hits;
    if (radius.backing() < 0) return hits;
    for (const EntityId id : world.entitiesWithCollider()) {
        const Collider2D* collider = world.findCollider(id);
        const Transform2D* transform = world.findTransform(id);
        const Transform2D local = transform != nullptr ? *transform : Transform2D();
        Calc calc;
        const Vec2Fixed shapeCenter =
            calc.addV(local.position, calc.rotate(collider->offset, local.rotation, "query.offset"),
                      "query.center");
        const Vec2Fixed delta = calc.subV(center, shapeCenter, "query.delta");
        if (calc.error) continue;
        bool overlaps = false;
        if (collider->shape == ColliderShape::Circle) {
            auto dist = fixedLength(delta);
            if (dist) {
                overlaps = static_cast<std::int64_t>(dist->backing()) <=
                           static_cast<std::int64_t>(radius.backing()) +
                               static_cast<std::int64_t>(collider->radius.backing());
            }
        } else {
            const Vec2Fixed localPoint = calc.rotateInv(delta, local.rotation, "query.local");
            const auto clamp = [](std::int32_t value, std::int32_t lo, std::int32_t hi) {
                return value < lo ? lo : (value > hi ? hi : value);
            };
            const Vec2Fixed closest{
                fixedRaw(clamp(localPoint.x.backing(), -collider->halfExtents.x.backing(),
                               collider->halfExtents.x.backing())),
                fixedRaw(clamp(localPoint.y.backing(), -collider->halfExtents.y.backing(),
                               collider->halfExtents.y.backing()))};
            const Vec2Fixed diff = calc.subV(localPoint, closest, "query.diff");
            auto dist = fixedLength(diff);
            if (dist) overlaps = dist->backing() <= radius.backing();
        }
        if (overlaps) hits.push_back(id);
    }
    std::sort(hits.begin(), hits.end());
    return hits;
}

std::vector<RaycastHit> PhysicsWorld::raycast(const World& world, Vec2Fixed origin,
                                              Vec2Fixed direction, core::Fixed maxDistance) const {
    std::vector<RaycastHit> hits;
    auto length = fixedLength(direction);
    if (!length || length->backing() == 0 || maxDistance.backing() < 0) return hits;
    auto normalized = fixedNormalize(direction);
    if (!normalized) return hits;
    const Vec2Fixed d = *normalized;
    const std::int64_t kScale = core::Fixed::kOne;
    const std::int64_t maxBacking = maxDistance.backing();

    for (const EntityId id : world.entitiesWithCollider()) {
        const Collider2D* collider = world.findCollider(id);
        const Transform2D* transform = world.findTransform(id);
        const Transform2D local = transform != nullptr ? *transform : Transform2D();
        Calc calc;
        const Vec2Fixed center =
            calc.addV(local.position, calc.rotate(collider->offset, local.rotation, "ray.offset"),
                      "ray.center");
        const Vec2Fixed rel = calc.subV(origin, center, "ray.rel");
        if (calc.error) continue;
        std::optional<core::Fixed> bestDistance;
        Vec2Fixed bestNormal;

        if (collider->shape == ColliderShape::Circle) {
            // Solve in Q16 backing int64 to avoid squared-length overflow for
            // distant/out-of-range query points within the ±1024 scene scale
            // and beyond (e.g. origin -200, radius 200).
            const std::int64_t rx = rel.x.backing();
            const std::int64_t ry = rel.y.backing();
            const std::int64_t dx = d.x.backing();
            const std::int64_t dy = d.y.backing();
            const std::int64_t rb = collider->radius.backing();
            if (rb <= 0) continue;
            const std::int64_t proj = (rx * dx + ry * dy) / kScale;
            const std::int64_t px = rx - (proj * dx) / kScale;
            const std::int64_t py = ry - (proj * dy) / kScale;
            const std::int64_t perpSq = (px * px + py * py) / kScale;
            const std::int64_t radSq = (rb * rb) / kScale;
            if (perpSq > radSq) continue;
            const std::int64_t halfChordSq = radSq - perpSq;
            const std::uint64_t root = integerSqrt64(static_cast<std::uint64_t>(halfChordSq) *
                                                     static_cast<std::uint64_t>(kScale));
            const std::int64_t halfChord = static_cast<std::int64_t>(root);
            const std::int64_t t1 = -proj - halfChord;
            const std::int64_t t2 = -proj + halfChord;
            std::optional<std::int64_t> chosen;
            if (t1 >= 0) {
                chosen = t1;
            } else if (t2 >= 0) {
                chosen = t2;
            }
            if (chosen && *chosen <= maxBacking) {
                bestDistance = fixedRaw(static_cast<std::int32_t>(*chosen));
                const Vec2Fixed point =
                    calc.addV(origin, calc.mulV(d, *bestDistance, "ray.pt"), "ray.pt");
                if (!calc.error) {
                    auto n = fixedNormalize(calc.subV(point, center, "ray.n"));
                    if (!n && calc.error) calc.error.reset();
                    bestNormal =
                        n ? *n : Vec2Fixed{fixedRaw(-d.x.backing()), fixedRaw(-d.y.backing())};
                }
            }
        } else {
            const Vec2Fixed localOrigin = calc.rotateInv(rel, local.rotation, "ray.box.o");
            const Vec2Fixed localDir = calc.rotateInv(d, local.rotation, "ray.box.d");
            if (calc.error) continue;
            const std::int64_t kUnbounded = std::numeric_limits<std::int64_t>::max() / 4;
            std::int64_t tMin = -kUnbounded;
            std::int64_t tMax = kUnbounded;
            bool hit = true;
            Vec2Fixed normalLocal;
            const auto slab = [&](std::int64_t o, std::int64_t dir, std::int64_t halfExtent,
                                  Vec2Fixed& normalOut, bool useX) {
                if (dir == 0) {
                    return o >= -halfExtent && o <= halfExtent;
                }
                const std::int64_t num1 = (-halfExtent - o) * kScale;
                const std::int64_t num2 = (halfExtent - o) * kScale;
                const std::int64_t t1 = num1 / dir;
                const std::int64_t t2 = num2 / dir;
                const std::int64_t tNear = t1 < t2 ? t1 : t2;
                const std::int64_t tFar = t1 < t2 ? t2 : t1;
                if (tNear > tMin) {
                    tMin = tNear;
                    normalOut =
                        useX ? Vec2Fixed{dir < 0 ? fixedInt(1) : fixedInt(-1), core::Fixed()}
                             : Vec2Fixed{core::Fixed(), dir < 0 ? fixedInt(1) : fixedInt(-1)};
                }
                if (tFar < tMax) tMax = tFar;
                return tMin <= tMax;
            };
            hit = slab(localOrigin.x.backing(), localDir.x.backing(),
                       collider->halfExtents.x.backing(), normalLocal, true);
            if (hit) {
                hit = slab(localOrigin.y.backing(), localDir.y.backing(),
                           collider->halfExtents.y.backing(), normalLocal, false);
            }
            if (hit && tMin >= 0 && tMin <= maxBacking) {
                bestDistance = fixedRaw(static_cast<std::int32_t>(tMin));
                bestNormal = calc.rotate(normalLocal, local.rotation, "ray.n");
                if (calc.error) {
                    bestDistance.reset();
                    calc.error.reset();
                }
            }
        }
        if (bestDistance && !calc.error) {
            const Vec2Fixed point =
                calc.addV(origin, calc.mulV(d, *bestDistance, "ray.pt"), "ray.pt");
            if (!calc.error) hits.push_back(RaycastHit{id, *bestDistance, point, bestNormal});
        }
    }
    std::sort(hits.begin(), hits.end(), [](const RaycastHit& a, const RaycastHit& b) {
        if (a.distance.backing() != b.distance.backing()) {
            return a.distance.backing() < b.distance.backing();
        }
        return a.entity < b.entity;
    });
    return hits;
}

void PhysicsWorld::appendChecksum(std::string& bytes) const {
    bytes += "physics gravity=" + std::to_string(config_.gravity.x.backing()) + " " +
             std::to_string(config_.gravity.y.backing()) +
             " iter=" + std::to_string(config_.iterations) +
             " substeps=" + std::to_string(config_.substeps) + "\n";
    bytes += "physics_contacts=" + std::to_string(contacts_.size()) + "\n";
    for (const ContactPoint& contact : contacts_) {
        bytes += "contact " + std::to_string(contact.a) + " " + std::to_string(contact.b) + " " +
                 std::to_string(contact.normal.x.backing()) + " " +
                 std::to_string(contact.normal.y.backing()) + " " +
                 std::to_string(contact.penetration.backing()) + " " +
                 std::to_string(contact.point.x.backing()) + " " +
                 std::to_string(contact.point.y.backing()) + " " +
                 std::to_string(contact.normalImpulse.backing()) + " " +
                 std::to_string(contact.tangentImpulse.backing()) + "\n";
    }
    bytes += "physics_warm=" + std::to_string(warmStart_.size()) + "\n";
    for (const auto& [key, value] : warmStart_) {
        bytes += "warm " + std::to_string(key.first) + " " + std::to_string(key.second) + " " +
                 std::to_string(value.normalImpulse.backing()) + " " +
                 std::to_string(value.tangentImpulse.backing()) + "\n";
    }
}

}  // namespace voyabon::runtime

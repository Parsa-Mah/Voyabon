// voyabon-runtime - deterministic fixed-point 2D collision and physics (M8b.1).
//
// All state uses Q16.16 core::Fixed. Broadphase is sweep-and-prune with sorted
// candidate pairs; narrowphase uses SAT for boxes and exact fixed-point circle
// tests; the solver is sequential impulses with fixed iteration/substep counts
// (selected over XPBD in EV-173). Physics operates on collider/body entities
// that are root-level in M8b.1 (local transform == world transform) and uses
// entity transforms as body positions. No multithreading, no floating point.
#pragma once

#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "voyabon/error_record.hpp"
#include "voyabon/runtime/components.hpp"
#include "voyabon/runtime/entity.hpp"
#include "voyabon/runtime/fixed_math.hpp"

namespace voyabon::runtime {

inline constexpr std::uint32_t kMaxPhysicsIterations = 16;
inline constexpr std::uint32_t kMaxPhysicsSubsteps = 4;
inline constexpr std::size_t kMaxPhysicsPairs = 32768;
inline constexpr std::size_t kMaxPhysicsContacts = 16384;

struct PhysicsConfig {
    /// Acceleration in world units per tick^2.
    Vec2Fixed gravity;
    std::uint32_t iterations = 4;
    std::uint32_t substeps = 1;

    bool operator==(const PhysicsConfig&) const = default;
};

std::optional<core::ErrorRecord> validatePhysicsConfig(const PhysicsConfig& config,
                                                       const std::string& field = "physics");

struct ContactPoint {
    /// Canonical pair order: a < b.
    EntityId a = kInvalidEntityId;
    EntityId b = kInvalidEntityId;
    /// Unit normal pointing from a to b.
    Vec2Fixed normal;
    core::Fixed penetration;
    Vec2Fixed point;
    core::Fixed normalImpulse;
    core::Fixed tangentImpulse;

    bool operator==(const ContactPoint&) const = default;
};

struct RaycastHit {
    EntityId entity = kInvalidEntityId;
    core::Fixed distance;
    Vec2Fixed point;
    Vec2Fixed normal;
};

/// Stateful physics world integrated into SceneRuntime. The warm-start cache
/// and last contact list are part of deterministic state/checksums.
class PhysicsWorld {
public:
    explicit PhysicsWorld(PhysicsConfig config = {});

    const PhysicsConfig& config() const { return config_; }
    std::expected<void, core::ErrorRecord> setConfig(PhysicsConfig config);

    /// Advance one 60 Hz tick: integrate bodies, broadphase/narrowphase,
    /// sequential-impulse solve, and write dynamic/kinematic transforms back.
    std::expected<void, core::ErrorRecord> step(World& world);

    const std::vector<ContactPoint>& contacts() const { return contacts_; }

    /// Deterministic collision queries (results sorted by EntityId; raycasts
    /// sorted by distance then EntityId).
    std::vector<EntityId> overlapPoint(const World& world, Vec2Fixed point) const;
    std::vector<EntityId> overlapCircle(const World& world, Vec2Fixed center,
                                        core::Fixed radius) const;
    std::vector<RaycastHit> raycast(const World& world, Vec2Fixed origin, Vec2Fixed direction,
                                    core::Fixed maxDistance) const;

    /// Append canonical physics state (config, warm-start cache, contacts) for
    /// the runtime state checksum.
    void appendChecksum(std::string& bytes) const;

private:
    struct WarmStart {
        core::Fixed normalImpulse;
        core::Fixed tangentImpulse;
    };

    PhysicsConfig config_;
    std::map<std::pair<EntityId, EntityId>, WarmStart> warmStart_;
    std::vector<ContactPoint> contacts_;
};

}  // namespace voyabon::runtime

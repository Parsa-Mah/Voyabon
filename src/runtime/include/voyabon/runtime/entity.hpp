// voyabon-runtime - typed component world with stable, non-recycled EntityIds.
//
// Entities receive monotonically increasing uint32 IDs (0 is invalid). IDs are
// never recycled, so identity and query order stay stable across despawns.
// Components live in typed sparse-set pools; every query returns entities in
// ascending EntityId order regardless of storage/insertion order.
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

#include "voyabon/error_record.hpp"
#include "voyabon/runtime/components.hpp"
#include "voyabon/runtime/fixed_math.hpp"
#include "voyabon/runtime/transform.hpp"

namespace voyabon::runtime {

using EntityId = std::uint32_t;
inline constexpr EntityId kInvalidEntityId = 0;

/// Runtime bounds keep memory/iteration bounded and testable.
inline constexpr std::size_t kMaxEntities = 4096;
inline constexpr EntityId kMaxEntityId = 65536;
inline constexpr std::int32_t kMaxHierarchyDepth = 64;
/// Enough for `instanceId/prefabEntityId` (64 + 1 + 64 bytes).
inline constexpr std::size_t kMaxEntityKeyBytes = 129;

namespace detail {

/// Typed sparse-set pool keyed by EntityId. Iteration order is the dense array
/// order; callers must sort when a deterministic EntityId order is required.
template <typename T> class SparseSet {
public:
    bool has(EntityId id) const {
        return id < sparse_.size() && sparse_[id] >= 0 &&
               static_cast<std::size_t>(sparse_[id]) < dense_.size() &&
               dense_[static_cast<std::size_t>(sparse_[id])] == id;
    }

    const T* get(EntityId id) const {
        if (!has(id)) return nullptr;
        return &values_[static_cast<std::size_t>(sparse_[id])];
    }

    T* get(EntityId id) {
        if (!has(id)) return nullptr;
        return &values_[static_cast<std::size_t>(sparse_[id])];
    }

    void set(EntityId id, T value) {
        if (has(id)) {
            values_[static_cast<std::size_t>(sparse_[id])] = std::move(value);
            return;
        }
        if (id >= sparse_.size()) sparse_.resize(static_cast<std::size_t>(id) + 1, -1);
        sparse_[id] = static_cast<std::int32_t>(dense_.size());
        dense_.push_back(id);
        values_.push_back(std::move(value));
    }

    bool remove(EntityId id) {
        if (!has(id)) return false;
        const std::size_t index = static_cast<std::size_t>(sparse_[id]);
        const std::size_t last = dense_.size() - 1;
        if (index != last) {
            dense_[index] = dense_[last];
            values_[index] = std::move(values_[last]);
            sparse_[dense_[index]] = static_cast<std::int32_t>(index);
        }
        dense_.pop_back();
        values_.pop_back();
        sparse_[id] = -1;
        return true;
    }

    const std::vector<EntityId>& dense() const { return dense_; }
    bool empty() const { return dense_.empty(); }

private:
    std::vector<std::int32_t> sparse_;
    std::vector<EntityId> dense_;
    std::vector<T> values_;
};

}  // namespace detail

/// Entity/component world. All mutators validate entity liveness and bounds.
class World {
public:
    World() = default;

    /// Spawn a new entity with the next monotonic EntityId. Fails when the
    /// alive-entity cap or ID ceiling is reached.
    std::expected<EntityId, core::ErrorRecord> spawn();

    /// Despawn an entity, removing its components, key, and parent link.
    /// Children become roots (their parent is cleared). Returns false when the
    /// entity is not alive.
    bool despawn(EntityId id);

    bool alive(EntityId id) const;
    std::size_t entityCount() const { return alive_.size(); }

    /// Next ID that spawn() would assign (also the upper bound for ID-indexed
    /// resolution vectors).
    EntityId nextEntityId() const { return nextId_; }

    /// Alive entities in ascending EntityId order.
    std::vector<EntityId> entitiesSorted() const { return alive_; }

    /// Optional stable key for debugging/checksums (visible ASCII, <= 128 bytes).
    std::expected<void, core::ErrorRecord> setEntityKey(EntityId id, std::string key);
    const std::string& entityKey(EntityId id) const;

    /// Hierarchy relationship (single parent, parent == 0 clears). Rejects
    /// unknown/self/cyclic parents and depths beyond kMaxHierarchyDepth.
    std::expected<void, core::ErrorRecord> setParent(EntityId child, EntityId parent);
    EntityId parent(EntityId id) const;
    std::vector<EntityId> children(EntityId id) const;

    /// Transform component (rotation is normalized to [0, 1) turns on set;
    /// position and scale are bounded to +/- kMaxCoordinateUnits).
    std::expected<void, core::ErrorRecord> setTransform(EntityId id, Transform2D transform);
    bool hasTransform(EntityId id) const;
    const Transform2D* findTransform(EntityId id) const;
    bool removeTransform(EntityId id);
    std::vector<EntityId> entitiesWithTransform() const;

    /// Quad component (size must be positive and <= kMaxCoordinateUnits).
    std::expected<void, core::ErrorRecord> setQuad(EntityId id, Quad2D quad);
    bool hasQuad(EntityId id) const;
    const Quad2D* findQuad(EntityId id) const;
    bool removeQuad(EntityId id);
    std::vector<EntityId> entitiesWithQuad() const;

    // M8b.1 components. Every setter validates the component, rejects unknown
    // entities, and replaces any existing component on the same entity.
    std::expected<void, core::ErrorRecord> setCollider(EntityId id, Collider2D collider);
    bool hasCollider(EntityId id) const;
    const Collider2D* findCollider(EntityId id) const;
    bool removeCollider(EntityId id);
    std::vector<EntityId> entitiesWithCollider() const;

    std::expected<void, core::ErrorRecord> setBody(EntityId id, RigidBody2D body);
    bool hasBody(EntityId id) const;
    const RigidBody2D* findBody(EntityId id) const;
    bool removeBody(EntityId id);
    std::vector<EntityId> entitiesWithBody() const;

    std::expected<void, core::ErrorRecord> setSprite(EntityId id, Sprite2D sprite);
    bool hasSprite(EntityId id) const;
    const Sprite2D* findSprite(EntityId id) const;
    bool removeSprite(EntityId id);
    std::vector<EntityId> entitiesWithSprite() const;

    std::expected<void, core::ErrorRecord> setAnimation(EntityId id, AnimationPlayer2D animation);
    bool hasAnimation(EntityId id) const;
    const AnimationPlayer2D* findAnimation(EntityId id) const;
    AnimationPlayer2D* mutableAnimation(EntityId id);
    bool removeAnimation(EntityId id);
    std::vector<EntityId> entitiesWithAnimation() const;

    std::expected<void, core::ErrorRecord> setTilemap(EntityId id, Tilemap2D tilemap);
    bool hasTilemap(EntityId id) const;
    const Tilemap2D* findTilemap(EntityId id) const;
    bool removeTilemap(EntityId id);
    std::vector<EntityId> entitiesWithTilemap() const;

    std::expected<void, core::ErrorRecord> setParticleEmitter(EntityId id,
                                                              ParticleEmitter2D emitter);
    bool hasParticleEmitter(EntityId id) const;
    const ParticleEmitter2D* findParticleEmitter(EntityId id) const;
    bool removeParticleEmitter(EntityId id);
    std::vector<EntityId> entitiesWithParticleEmitter() const;

    std::expected<void, core::ErrorRecord> setAudioSource(EntityId id, AudioSource2D source);
    bool hasAudioSource(EntityId id) const;
    const AudioSource2D* findAudioSource(EntityId id) const;
    bool removeAudioSource(EntityId id);
    std::vector<EntityId> entitiesWithAudioSource() const;

private:
    void detachFromParent(EntityId id);

    EntityId nextId_ = 1;
    std::vector<EntityId> alive_;
    std::vector<EntityId> parents_;
    std::vector<std::vector<EntityId>> children_;
    std::vector<std::string> keys_;
    detail::SparseSet<Transform2D> transforms_;
    detail::SparseSet<Quad2D> quads_;
    detail::SparseSet<Collider2D> colliders_;
    detail::SparseSet<RigidBody2D> bodies_;
    detail::SparseSet<Sprite2D> sprites_;
    detail::SparseSet<AnimationPlayer2D> animations_;
    detail::SparseSet<Tilemap2D> tilemaps_;
    detail::SparseSet<ParticleEmitter2D> emitters_;
    detail::SparseSet<AudioSource2D> audioSources_;
};

}  // namespace voyabon::runtime

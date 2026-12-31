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

/// Quad render material / blend enums (closed registry for M8b.0).
enum class QuadMaterial : std::uint8_t { Unlit = 0, Masked = 1, Lit = 2, Translucent = 3 };
enum class QuadBlend : std::uint8_t { Alpha = 0, Additive = 1, Opaque = 2 };

struct ColorRGBA {
    std::uint8_t r = 255;
    std::uint8_t g = 255;
    std::uint8_t b = 255;
    std::uint8_t a = 255;

    bool operator==(const ColorRGBA&) const = default;
};

/// Minimal M8b.0 render primitive: an axis-aligned colored quad.
struct Quad2D {
    Vec2Fixed size;  // both axes must be > 0
    ColorRGBA color;
    QuadMaterial material = QuadMaterial::Unlit;
    QuadBlend blend = QuadBlend::Alpha;
    std::uint32_t layer = 0;
    std::int32_t order = 0;
    bool ySort = false;

    bool operator==(const Quad2D&) const = default;
};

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

private:
    void detachFromParent(EntityId id);

    EntityId nextId_ = 1;
    std::vector<EntityId> alive_;
    std::vector<EntityId> parents_;
    std::vector<std::vector<EntityId>> children_;
    std::vector<std::string> keys_;
    detail::SparseSet<Transform2D> transforms_;
    detail::SparseSet<Quad2D> quads_;
};

}  // namespace voyabon::runtime

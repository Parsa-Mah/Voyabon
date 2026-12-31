// voyabon-runtime - headless deterministic fixed-step runtime.
//
// A tick is the atomic simulation step at kRuntimeTicksPerSecond (60 Hz).
// Tick order in M8b.0: input snapshot/action state -> tick counter advance ->
// transform resolution if dirty. Systems in later milestones insert fixed
// passes between action evaluation and transform resolution. No real-time
// clock lives here; FixedStepAccumulator is an integer rational adapter that a
// windowed/presentation loop drives with synthetic or wall-clock nanoseconds.
#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include "voyabon/error_record.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/rng.hpp"
#include "voyabon/runtime/entity.hpp"
#include "voyabon/runtime/fixed_math.hpp"
#include "voyabon/runtime/input.hpp"
#include "voyabon/runtime/scene_document.hpp"
#include "voyabon/runtime/snapshot.hpp"
#include "voyabon/runtime/transform.hpp"

namespace voyabon::runtime {

inline constexpr std::uint32_t kRuntimeTicksPerSecond = 60;
inline constexpr std::uint64_t kRuntimeLogicVersion = 1;

/// Integer rational fixed-timestep accumulator (presentation adapter, outside
/// deterministic state). Accumulates elapsed nanoseconds scaled by 60; one
/// tick consumes 1e9 scaled units. Steps per frame are clamped (spiral-of-death
/// guard); excess backlog is dropped while the fractional remainder is kept.
class FixedStepAccumulator {
public:
    explicit FixedStepAccumulator(std::uint32_t maxStepsPerFrame = 4);

    /// Consume elapsed nanoseconds, return the number of fixed ticks to run.
    std::uint32_t consume(std::uint64_t elapsedNs);

    /// Leftover fraction of a tick in [0, 1), presentation-only.
    core::Fixed alpha() const;

    void reset() { scaled_ = 0; }
    std::uint32_t maxStepsPerFrame() const { return maxStepsPerFrame_; }

private:
    static constexpr std::uint64_t kUnitsPerTick = 1000000000ULL;
    std::uint64_t scaled_ = 0;
    std::uint32_t maxStepsPerFrame_ = 4;
};

/// Deterministic runtime over a World with seeded RNG, fixed-step ticking,
/// input/action state, and canonical state checksums.
class SceneRuntime {
public:
    explicit SceneRuntime(std::uint64_t seed = 0);

    /// Expand a scene document (validating references) and build the runtime in
    /// canonical expansion order. Returns structured validation errors on bad
    /// documents/overrides or transform overflow.
    static std::expected<SceneRuntime, ValidationErrors>
    fromScene(const SceneDocument& scene, const PrefabLookup& lookup, std::uint64_t seed = 0);

    const World& world() const { return world_; }

    // World mutation wrappers (keep transform cache invalidation consistent).
    std::expected<EntityId, core::ErrorRecord> spawnEntity(std::string key = {});
    bool despawnEntity(EntityId id);
    std::expected<void, core::ErrorRecord> setEntityKey(EntityId id, std::string key);
    std::expected<void, core::ErrorRecord> setParent(EntityId child, EntityId parent);
    std::expected<void, core::ErrorRecord> setTransform(EntityId id, Transform2D transform);
    bool removeTransform(EntityId id);
    std::expected<void, core::ErrorRecord> setQuad(EntityId id, Quad2D quad);
    bool removeQuad(EntityId id);

    // Programmatic input-action mapping (no project document in M8b.0).
    std::expected<void, core::ErrorRecord> setActionMap(ActionMap map);
    const ActionMap& actionMap() const { return actionMap_; }
    const ActionState& actionState() const { return actionState_; }

    // Stepping: advances exactly one tick (or loops `steps` times).
    std::expected<void, core::ErrorRecord> step(const InputFrame& input);
    std::expected<void, core::ErrorRecord> advance(std::uint32_t steps, const InputFrame& input);
    std::uint64_t tickCount() const { return tickCount_; }

    // Seeded deterministic RNG (SplitMix64; state is part of the checksum).
    std::uint64_t nextRandomU64();
    std::uint32_t nextRandomU32();
    std::uint64_t initialSeed() const { return initialSeed_; }

    /// FNV-1a 64 identity/integrity checksum of complete deterministic state
    /// (logic version, seed, RNG state, tick count, entities/hierarchy/
    /// components, action state). Not authentication.
    std::uint64_t stateChecksum() const;

    /// Resolved world transform for an alive entity.
    std::expected<Mat2x3Fixed, core::ErrorRecord> worldTransform(EntityId id) const;

    /// Read-only snapshot of drawable quads in ascending EntityId order.
    std::expected<SceneSnapshot, core::ErrorRecord>
    snapshot(core::Fixed interpolationAlpha = core::Fixed()) const;

private:
    std::expected<void, core::ErrorRecord> ensureTransformsResolved() const;
    void markTransformsDirty();

    World world_;
    core::SplitMix64 rng_;
    std::uint64_t initialSeed_ = 0;
    std::uint64_t tickCount_ = 0;
    ActionMap actionMap_;
    ActionState actionState_;
    mutable bool transformsDirty_ = true;
    mutable std::vector<Mat2x3Fixed> worldTransforms_;
};

}  // namespace voyabon::runtime

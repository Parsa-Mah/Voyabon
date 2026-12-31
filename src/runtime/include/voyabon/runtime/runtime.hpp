// voyabon-runtime - headless deterministic fixed-step runtime.
//
// A tick is the atomic simulation step at kRuntimeTicksPerSecond (60 Hz).
// Tick order in M8b.1: input snapshot/action state -> physics (integrate,
// collide, solve, write body transforms) -> transform resolution -> animation
// playback -> CPU particles -> audio command emission (outside deterministic
// state). Audio commands never feed back into simulation state/checksums.
// No real-time clock lives here; FixedStepAccumulator is an integer rational
// adapter that a windowed/presentation loop drives with synthetic or
// wall-clock nanoseconds.
#pragma once

#include <cstdint>
#include <expected>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "voyabon/error_record.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/rng.hpp"
#include "voyabon/runtime/asset_documents.hpp"
#include "voyabon/runtime/audio.hpp"
#include "voyabon/runtime/entity.hpp"
#include "voyabon/runtime/fixed_math.hpp"
#include "voyabon/runtime/input.hpp"
#include "voyabon/runtime/physics.hpp"
#include "voyabon/runtime/scene_document.hpp"
#include "voyabon/runtime/snapshot.hpp"
#include "voyabon/runtime/transform.hpp"

namespace voyabon::runtime {

inline constexpr std::uint32_t kRuntimeTicksPerSecond = 60;
inline constexpr std::uint64_t kRuntimeLogicVersion = 2;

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

/// Deterministic input-action event dispatched for one tick (derived from the
/// previous/current action values; sorted by action name).
enum class ActionEventKind : std::uint8_t { Pressed = 0, Released = 1, Changed = 2 };
struct ActionEvent {
    std::string action;
    ActionEventKind kind = ActionEventKind::Pressed;
    core::Fixed value;

    bool operator==(const ActionEvent&) const = default;
};

/// Animation boundary event emitted by the animation system when playback
/// enters a frame carrying an event marker (sorted by EntityId, frame).
struct AnimationEvent {
    EntityId entityId = kInvalidEntityId;
    std::string key;
    std::string animation;
    std::uint32_t frame = 0;
    std::string event;

    bool operator==(const AnimationEvent&) const = default;
};

/// One deterministic CPU particle (world-space fixed-point state).
struct Particle {
    Vec2Fixed position;
    Vec2Fixed velocity;
    std::uint32_t age = 0;
    std::uint32_t lifetime = 1;

    bool operator==(const Particle&) const = default;
};

/// Asset documents bundled for `fromScene` reference validation/runtime use.
struct RuntimeAssets {
    std::vector<SpriteDocument> sprites;
    std::vector<AnimationDocument> animations;
};

/// Deterministic runtime over a World with seeded RNG, fixed-step ticking,
/// input/action state, physics, animation playback, CPU particles, audio
/// command boundary, and canonical state checksums.
class SceneRuntime {
public:
    explicit SceneRuntime(std::uint64_t seed = 0);

    /// Expand a scene document (validating references) and build the runtime in
    /// canonical expansion order. Asset documents (optional) resolve sprite,
    /// animation, and tilemap references; when `assets` is null a scene with
    /// asset references reports unknown-sprite/unknown-animation errors.
    static std::expected<SceneRuntime, ValidationErrors>
    fromScene(const SceneDocument& scene, const PrefabLookup& lookup, std::uint64_t seed = 0,
              const RuntimeAssets* assets = nullptr);

    const World& world() const { return world_; }

    /// Install/replace typed asset documents (validated, sorted by id).
    std::expected<void, core::ErrorRecord> setSpriteDocuments(std::vector<SpriteDocument> docs);
    std::expected<void, core::ErrorRecord>
    setAnimationDocuments(std::vector<AnimationDocument> docs);
    const std::map<std::string, SpriteDocument>& spriteDocuments() const { return sprites_; }
    const std::map<std::string, AnimationDocument>& animationDocuments() const {
        return animations_;
    }

    // World mutation wrappers (keep transform cache invalidation consistent).
    std::expected<EntityId, core::ErrorRecord> spawnEntity(std::string key = {});
    bool despawnEntity(EntityId id);
    std::expected<void, core::ErrorRecord> setEntityKey(EntityId id, std::string key);
    std::expected<void, core::ErrorRecord> setParent(EntityId child, EntityId parent);
    std::expected<void, core::ErrorRecord> setTransform(EntityId id, Transform2D transform);
    bool removeTransform(EntityId id);
    std::expected<void, core::ErrorRecord> setQuad(EntityId id, Quad2D quad);
    bool removeQuad(EntityId id);
    std::expected<void, core::ErrorRecord> setCollider(EntityId id, Collider2D collider);
    bool removeCollider(EntityId id);
    std::expected<void, core::ErrorRecord> setBody(EntityId id, RigidBody2D body);
    bool removeBody(EntityId id);
    std::expected<void, core::ErrorRecord> setSprite(EntityId id, Sprite2D sprite);
    bool removeSprite(EntityId id);
    std::expected<void, core::ErrorRecord> setAnimation(EntityId id, AnimationPlayer2D animation);
    bool removeAnimation(EntityId id);
    std::expected<void, core::ErrorRecord> setTilemap(EntityId id, Tilemap2D tilemap);
    bool removeTilemap(EntityId id);
    std::expected<void, core::ErrorRecord> setParticleEmitter(EntityId id,
                                                              ParticleEmitter2D emitter);
    bool removeParticleEmitter(EntityId id);
    std::expected<void, core::ErrorRecord> setAudioSource(EntityId id, AudioSource2D source);
    bool removeAudioSource(EntityId id);

    // Physics config and deterministic collision queries.
    std::expected<void, core::ErrorRecord> setPhysicsConfig(PhysicsConfig config);
    const PhysicsConfig& physicsConfig() const { return physics_.config(); }
    const PhysicsWorld& physics() const { return physics_; }
    const std::vector<ContactPoint>& contacts() const { return physics_.contacts(); }
    std::vector<EntityId> overlapPoint(Vec2Fixed point) const;
    std::vector<EntityId> overlapCircle(Vec2Fixed center, core::Fixed radius) const;
    std::vector<RaycastHit> raycast(Vec2Fixed origin, Vec2Fixed direction,
                                    core::Fixed maxDistance) const;

    // Programmatic input-action mapping (no project document in M8b.1).
    std::expected<void, core::ErrorRecord> setActionMap(ActionMap map);
    const ActionMap& actionMap() const { return actionMap_; }
    const ActionState& actionState() const { return actionState_; }
    const std::vector<ActionEvent>& actionEvents() const { return actionEvents_; }
    const std::vector<AnimationEvent>& animationEvents() const { return animationEvents_; }

    // Audio command boundary (outside deterministic state/checksums).
    std::expected<void, core::ErrorRecord> queueAudioCommand(AudioCommand command);
    std::vector<AudioCommand> takeAudioCommands();

    // Stepping: advances exactly one tick (or loops `steps` times).
    std::expected<void, core::ErrorRecord> step(const InputFrame& input);
    std::expected<void, core::ErrorRecord> advance(std::uint32_t steps, const InputFrame& input);
    std::uint64_t tickCount() const { return tickCount_; }

    // Seeded deterministic RNG (SplitMix64; state is part of the checksum).
    std::uint64_t nextRandomU64();
    std::uint32_t nextRandomU32();
    std::uint64_t initialSeed() const { return initialSeed_; }

    /// FNV-1a 64 identity/integrity checksum of complete deterministic state
    /// (logic version, seed, RNG, tick, entity/components, loaded sprite/
    /// animation document hashes, physics config/contacts/warm cache,
    /// animation/particle state, action/animation events; audio commands and
    /// audio_source components excluded). Not authentication.
    std::uint64_t stateChecksum() const;

    /// Resolved world transform for an alive entity.
    std::expected<Mat2x3Fixed, core::ErrorRecord> worldTransform(EntityId id) const;

    /// Read-only snapshot of drawable items in ascending EntityId order (quad,
    /// sprite/animation, tilemap, particles per entity).
    std::expected<SceneSnapshot, core::ErrorRecord>
    snapshot(core::Fixed interpolationAlpha = core::Fixed()) const;

private:
    struct EmitterState {
        std::vector<Particle> particles;
        std::uint64_t rngState = 0;
        core::Fixed accumulator;
        bool burstDone = false;
    };

    std::expected<void, core::ErrorRecord> ensureTransformsResolved() const;
    void markTransformsDirty();
    std::expected<void, core::ErrorRecord> stepAnimation();
    std::expected<void, core::ErrorRecord> stepParticles();
    void emitAudioForTick();

    World world_;
    core::SplitMix64 rng_;
    std::uint64_t initialSeed_ = 0;
    std::uint64_t tickCount_ = 0;
    ActionMap actionMap_;
    ActionState actionState_;
    std::vector<ActionEvent> actionEvents_;
    std::vector<AnimationEvent> animationEvents_;
    std::map<std::string, SpriteDocument> sprites_;
    std::map<std::string, AnimationDocument> animations_;
    std::map<EntityId, EmitterState> emitterStates_;
    PhysicsWorld physics_;
    std::map<EntityId, std::string> startedAudio_;
    std::vector<AudioCommand> pendingAudio_;
    mutable bool transformsDirty_ = true;
    mutable std::vector<Mat2x3Fixed> worldTransforms_;
};

}  // namespace voyabon::runtime

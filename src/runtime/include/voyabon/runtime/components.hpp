// voyabon-runtime - typed component data shared by the world, scene documents,
// and deterministic runtime systems (M8b.1).
//
// All simulation state uses Q16.16 fixed point; no floating point appears in
// component data. Scene JSON encodes fixed-point values as decimal strings.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "voyabon/error_record.hpp"
#include "voyabon/runtime/fixed_math.hpp"

namespace voyabon::runtime {

/// Closed M8b.1 tilemap limits.
inline constexpr std::uint32_t kMaxTilemapDimension = 256;
inline constexpr std::size_t kMaxTilesetSprites = 4096;
inline constexpr std::size_t kMaxTilemapTiles = 65536;
inline constexpr std::uint32_t kTileIdMask = 0xFFFFu;
inline constexpr std::uint32_t kTileFlipX = 1u << 16;
inline constexpr std::uint32_t kTileFlipY = 1u << 17;
inline constexpr std::uint32_t kTileAllowedBits = kTileIdMask | kTileFlipX | kTileFlipY;

/// Closed M8b.1 particle limits.
inline constexpr std::uint32_t kMaxParticlesPerEmitter = 1024;
inline constexpr std::size_t kMaxTotalParticles = 8192;
inline constexpr std::uint32_t kMaxParticleLifetimeTicks = 4096;

/// Pixel rectangle in source-image space (presentation metadata only).
struct PixelRect {
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    bool operator==(const PixelRect&) const = default;
};

enum class QuadMaterial : std::uint8_t { Unlit = 0, Masked = 1, Lit = 2, Translucent = 3 };
enum class QuadBlend : std::uint8_t { Alpha = 0, Additive = 1, Opaque = 2 };

struct ColorRGBA {
    std::uint8_t r = 255;
    std::uint8_t g = 255;
    std::uint8_t b = 255;
    std::uint8_t a = 255;

    bool operator==(const ColorRGBA&) const = default;
};

/// M8b.0 render primitive: an axis-aligned colored quad.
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

enum class ColliderShape : std::uint8_t { Box = 0, Circle = 1 };

/// Collision shape attached to an entity transform (local-space center offset).
/// Colliders are root entities in M8b.1 (physics uses local transforms).
struct Collider2D {
    ColliderShape shape = ColliderShape::Box;
    Vec2Fixed halfExtents;  // box half extents, default derived at construction
    core::Fixed radius;
    Vec2Fixed offset;
    std::uint32_t category = 1;  // non-zero bitmask
    std::uint32_t mask = 0xFFFFFFFFu;

    Collider2D();
    bool operator==(const Collider2D&) const = default;
};

enum class BodyMotion : std::uint8_t { Static = 0, Kinematic = 1, Dynamic = 2 };

/// Rigid body parameters (velocities are per-tick units; 60 Hz fixed step).
struct RigidBody2D {
    BodyMotion motion = BodyMotion::Static;
    Vec2Fixed velocity;
    core::Fixed angularVelocity;  // turns per tick
    core::Fixed gravityScale;
    core::Fixed friction;     // [0, 4]
    core::Fixed restitution;  // [0, 1]
    core::Fixed density;      // (0, 1024]

    RigidBody2D();
    bool operator==(const RigidBody2D&) const = default;
};

/// Sprite presentation component; `sprite` references sprites/<id>.json or an
/// animation frame's sprite id.
struct Sprite2D {
    std::string sprite;
    ColorRGBA color;
    QuadMaterial material = QuadMaterial::Unlit;
    QuadBlend blend = QuadBlend::Alpha;
    std::uint32_t layer = 0;
    std::int32_t order = 0;
    bool ySort = false;

    bool operator==(const Sprite2D&) const = default;
};

/// Animation playback component. `frameIndex`/`frameTicks`/`finished`/
/// `reversing` are deterministic runtime state and are not serialized in scene
/// documents.
struct AnimationPlayer2D {
    std::string animation;
    bool playing = true;
    std::uint32_t frameIndex = 0;
    std::uint32_t frameTicks = 0;
    bool finished = false;
    bool reversing = false;

    bool operator==(const AnimationPlayer2D&) const = default;
};

/// Tilemap component. Tile entries are row-major `tileId | flip bits`;
/// `tileSprites[tileId - 1]` resolves the sprite document for a tile id.
struct Tilemap2D {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    Vec2Fixed tileSize;
    std::vector<std::string> tileSprites;
    std::vector<std::uint32_t> tiles;
    std::uint32_t layer = 0;
    std::int32_t order = 0;
    bool ySort = false;

    Tilemap2D();
    bool operator==(const Tilemap2D&) const = default;
};

/// CPU particle emitter component (fixed 60 Hz deterministic particles).
struct ParticleEmitter2D {
    std::uint32_t maxParticles = 64;
    core::Fixed ratePerTick;  // [0, 64] particles/tick
    std::uint32_t burstCount = 0;
    bool oneShot = false;
    std::uint32_t lifetimeTicks = 60;
    Vec2Fixed offset;
    core::Fixed speedMin;
    core::Fixed speedMax;
    Vec2Fixed acceleration;
    core::Fixed sizeStart;
    core::Fixed sizeEnd;
    ColorRGBA colorStart;
    ColorRGBA colorEnd;
    std::uint32_t layer = 0;
    std::int32_t order = 0;
    bool ySort = false;

    ParticleEmitter2D();
    bool operator==(const ParticleEmitter2D&) const = default;
};

/// Audio source component. Runtime emits audio commands from it; audio state
/// never feeds back into simulation state or checksums.
struct AudioSource2D {
    std::string clip;
    bool autoplay = true;
    bool loop = false;
    core::Fixed volume;  // [0, 1]
    core::Fixed pan;     // [-1, 1]
    core::Fixed pitch;   // [0.25, 4]

    AudioSource2D();
    bool operator==(const AudioSource2D&) const = default;
};

/// Component validators shared by World setters and scene document parsing.
/// `field` is the JSON-style context path used in error records.
std::optional<core::ErrorRecord> validateCollider2D(const Collider2D& collider,
                                                    const std::string& field);
std::optional<core::ErrorRecord> validateRigidBody2D(const RigidBody2D& body,
                                                     const std::string& field);
std::optional<core::ErrorRecord> validateSprite2D(const Sprite2D& sprite, const std::string& field);
std::optional<core::ErrorRecord> validateAnimationPlayer2D(const AnimationPlayer2D& player,
                                                           const std::string& field);
std::optional<core::ErrorRecord> validateTilemap2D(const Tilemap2D& tilemap,
                                                   const std::string& field);
std::optional<core::ErrorRecord> validateParticleEmitter2D(const ParticleEmitter2D& emitter,
                                                           const std::string& field);
std::optional<core::ErrorRecord> validateAudioSource2D(const AudioSource2D& source,
                                                       const std::string& field);

}  // namespace voyabon::runtime

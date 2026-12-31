// voyabon-runtime - component defaults and validation (M8b.1).
#include "voyabon/runtime/components.hpp"

#include <cstdlib>
#include <utility>

#include "voyabon/project.hpp"

namespace voyabon::runtime {

namespace {

core::Fixed fixedFromInt(std::int32_t whole) {
    return core::Fixed::fromBacking(whole * core::Fixed::kOne).value();
}

core::ErrorRecord error(const char* code, std::string message, const std::string& field,
                        nlohmann::json extra = nlohmann::json::object()) {
    extra["field"] = field;
    return core::ErrorRecord(code, std::move(message), std::move(extra));
}

bool inRange(core::Fixed value, std::int32_t minBacking, std::int32_t maxBacking) {
    return value.backing() >= minBacking && value.backing() <= maxBacking;
}

bool coordinateInRange(core::Fixed value) {
    return inRange(value, -kMaxCoordinateBacking, kMaxCoordinateBacking);
}

bool positiveSizeInRange(core::Fixed value) {
    return value.backing() > 0 && value.backing() <= kMaxCoordinateBacking;
}

}  // namespace

Collider2D::Collider2D() : halfExtents{fixedFromInt(1), fixedFromInt(1)}, radius(fixedFromInt(1)) {}

RigidBody2D::RigidBody2D()
    : gravityScale(fixedFromInt(1)), friction(core::Fixed::fromBacking(13107).value()),  // 0.2
      restitution(core::Fixed()), density(core::Fixed::fromBacking(core::Fixed::kOne).value()) {}

Tilemap2D::Tilemap2D() : tileSize{fixedFromInt(1), fixedFromInt(1)} {}

ParticleEmitter2D::ParticleEmitter2D()
    : speedMin(core::Fixed()), speedMax(core::Fixed()), sizeStart(fixedFromInt(1)),
      sizeEnd(fixedFromInt(1)) {}

AudioSource2D::AudioSource2D()
    : volume(core::Fixed::fromBacking(core::Fixed::kOne).value()),
      pitch(core::Fixed::fromBacking(core::Fixed::kOne).value()) {}

std::optional<core::ErrorRecord> validateCollider2D(const Collider2D& collider,
                                                    const std::string& field) {
    if (collider.shape != ColliderShape::Box && collider.shape != ColliderShape::Circle) {
        return error("invalid-value", "collider shape must be box or circle", field);
    }
    if (collider.shape == ColliderShape::Box) {
        if (!positiveSizeInRange(collider.halfExtents.x) ||
            !positiveSizeInRange(collider.halfExtents.y)) {
            return error("out-of-range",
                         "collider half_extents must be positive and within (0, 1024]", field,
                         nlohmann::json{{"limit", kMaxCoordinateUnits}});
        }
    } else if (!positiveSizeInRange(collider.radius)) {
        return error("out-of-range", "collider radius must be positive and within (0, 1024]", field,
                     nlohmann::json{{"limit", kMaxCoordinateUnits}});
    }
    if (!coordinateInRange(collider.offset.x) || !coordinateInRange(collider.offset.y)) {
        return error("out-of-range", "collider offset exceeds the safe coordinate range", field,
                     nlohmann::json{{"limit", kMaxCoordinateUnits}});
    }
    if (collider.category == 0) {
        return error("invalid-value", "collider category bitmask must be non-zero", field);
    }
    return std::nullopt;
}

std::optional<core::ErrorRecord> validateRigidBody2D(const RigidBody2D& body,
                                                     const std::string& field) {
    if (body.motion != BodyMotion::Static && body.motion != BodyMotion::Kinematic &&
        body.motion != BodyMotion::Dynamic) {
        return error("invalid-value", "body motion must be static, kinematic, or dynamic", field);
    }
    if (!coordinateInRange(body.velocity.x) || !coordinateInRange(body.velocity.y)) {
        return error("out-of-range", "body velocity exceeds the safe coordinate range", field,
                     nlohmann::json{{"limit", kMaxCoordinateUnits}});
    }
    if (!inRange(body.angularVelocity, -16 * core::Fixed::kOne, 16 * core::Fixed::kOne)) {
        return error("out-of-range", "body angular_velocity must be within [-16, 16] turns/tick",
                     field);
    }
    if (!inRange(body.gravityScale, -8 * core::Fixed::kOne, 8 * core::Fixed::kOne)) {
        return error("out-of-range", "body gravity_scale must be within [-8, 8]", field);
    }
    if (!inRange(body.friction, 0, 4 * core::Fixed::kOne)) {
        return error("out-of-range", "body friction must be within [0, 4]", field);
    }
    if (!inRange(body.restitution, 0, core::Fixed::kOne)) {
        return error("out-of-range", "body restitution must be within [0, 1]", field);
    }
    if (body.density.backing() <= 0 || body.density.backing() > 1024 * core::Fixed::kOne) {
        return error("out-of-range", "body density must be within (0, 1024]", field);
    }
    return std::nullopt;
}

std::optional<core::ErrorRecord> validateSprite2D(const Sprite2D& sprite,
                                                  const std::string& field) {
    if (!core::isSafeFileId(sprite.sprite)) {
        return error("invalid-id", "sprite reference must be a safe lowercase id", field);
    }
    if (static_cast<unsigned>(sprite.material) > 3 || static_cast<unsigned>(sprite.blend) > 2) {
        return error("invalid-value", "sprite material/blend enum value is out of range", field);
    }
    return std::nullopt;
}

std::optional<core::ErrorRecord> validateAnimationPlayer2D(const AnimationPlayer2D& player,
                                                           const std::string& field) {
    if (!core::isSafeFileId(player.animation)) {
        return error("invalid-id", "animation reference must be a safe lowercase id", field);
    }
    return std::nullopt;
}

std::optional<core::ErrorRecord> validateTilemap2D(const Tilemap2D& tilemap,
                                                   const std::string& field) {
    if (tilemap.width == 0 || tilemap.height == 0 || tilemap.width > kMaxTilemapDimension ||
        tilemap.height > kMaxTilemapDimension) {
        return error("out-of-range", "tilemap width/height must be within [1, 256]", field,
                     nlohmann::json{{"limit", kMaxTilemapDimension}});
    }
    const std::uint64_t tileCount =
        static_cast<std::uint64_t>(tilemap.width) * static_cast<std::uint64_t>(tilemap.height);
    if (tileCount > kMaxTilemapTiles || tilemap.tiles.size() != tileCount) {
        return error("invalid-value", "tilemap tiles must have exactly width*height entries", field,
                     nlohmann::json{{"expected", tileCount}, {"actual", tilemap.tiles.size()}});
    }
    if (!positiveSizeInRange(tilemap.tileSize.x) || !positiveSizeInRange(tilemap.tileSize.y)) {
        return error("out-of-range", "tilemap tile_size must be positive and within (0, 1024]",
                     field);
    }
    if (static_cast<std::int64_t>(tilemap.width) * tilemap.tileSize.x.backing() >
            kMaxCoordinateBacking ||
        static_cast<std::int64_t>(tilemap.height) * tilemap.tileSize.y.backing() >
            kMaxCoordinateBacking) {
        return error("out-of-range", "tilemap extent exceeds the safe coordinate range", field,
                     nlohmann::json{{"limit", kMaxCoordinateUnits}});
    }
    if (tilemap.tileSprites.size() > kMaxTilesetSprites) {
        return error("out-of-range", "tilemap tile sprite count exceeds the maximum", field,
                     nlohmann::json{{"limit", kMaxTilesetSprites}});
    }
    for (const std::string& sprite : tilemap.tileSprites) {
        if (!core::isSafeFileId(sprite)) {
            return error("invalid-id", "tilemap tile sprite reference must be a safe lowercase id",
                         field);
        }
    }
    for (const std::uint32_t tile : tilemap.tiles) {
        if ((tile & ~kTileAllowedBits) != 0) {
            return error("invalid-value", "tilemap tile entry has unsupported bits set", field);
        }
        const std::uint32_t id = tile & kTileIdMask;
        if (id == 0 && (tile & ~kTileIdMask) != 0) {
            return error("invalid-value", "empty tilemap entry must not set flip bits", field);
        }
        if (id != 0 && id > tilemap.tileSprites.size()) {
            return error("invalid-value", "tilemap tile id has no tile_sprites entry", field,
                         nlohmann::json{{"tile", tile}, {"sprites", tilemap.tileSprites.size()}});
        }
    }
    return std::nullopt;
}

std::optional<core::ErrorRecord> validateParticleEmitter2D(const ParticleEmitter2D& emitter,
                                                           const std::string& field) {
    if (emitter.maxParticles == 0 || emitter.maxParticles > kMaxParticlesPerEmitter) {
        return error("out-of-range", "max_particles must be within [1, 1024]", field,
                     nlohmann::json{{"limit", kMaxParticlesPerEmitter}});
    }
    if (!inRange(emitter.ratePerTick, 0, 64 * core::Fixed::kOne)) {
        return error("out-of-range", "rate_per_tick must be within [0, 64]", field);
    }
    if (emitter.burstCount > kMaxParticlesPerEmitter) {
        return error("out-of-range", "burst_count must be within [0, 1024]", field,
                     nlohmann::json{{"limit", kMaxParticlesPerEmitter}});
    }
    if (emitter.lifetimeTicks == 0 || emitter.lifetimeTicks > kMaxParticleLifetimeTicks) {
        return error("out-of-range", "lifetime_ticks must be within [1, 4096]", field,
                     nlohmann::json{{"limit", kMaxParticleLifetimeTicks}});
    }
    if (!coordinateInRange(emitter.offset.x) || !coordinateInRange(emitter.offset.y) ||
        !coordinateInRange(emitter.acceleration.x) || !coordinateInRange(emitter.acceleration.y)) {
        return error("out-of-range",
                     "particle offset/acceleration exceed the safe coordinate range", field);
    }
    if (emitter.speedMin.backing() < 0 || emitter.speedMax.backing() < emitter.speedMin.backing() ||
        emitter.speedMax.backing() > kMaxCoordinateBacking) {
        return error("out-of-range", "particle speed range must satisfy 0 <= min <= max <= 1024",
                     field);
    }
    if (!positiveSizeInRange(emitter.sizeStart) || !positiveSizeInRange(emitter.sizeEnd)) {
        return error("out-of-range", "particle sizes must be positive and within (0, 1024]", field);
    }
    return std::nullopt;
}

std::optional<core::ErrorRecord> validateAudioSource2D(const AudioSource2D& source,
                                                       const std::string& field) {
    if (!core::isSafeFileId(source.clip)) {
        return error("invalid-id", "audio clip reference must be a safe lowercase id", field);
    }
    if (!inRange(source.volume, 0, core::Fixed::kOne)) {
        return error("out-of-range", "audio volume must be within [0, 1]", field);
    }
    if (!inRange(source.pan, -core::Fixed::kOne, core::Fixed::kOne)) {
        return error("out-of-range", "audio pan must be within [-1, 1]", field);
    }
    if (source.pitch.backing() < core::Fixed::kOne / 4 ||
        source.pitch.backing() > 4 * core::Fixed::kOne) {
        return error("out-of-range", "audio pitch must be within [0.25, 4]", field);
    }
    return std::nullopt;
}

}  // namespace voyabon::runtime

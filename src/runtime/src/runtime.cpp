// voyabon-runtime - deterministic fixed-step runtime implementation (M8b.1).
#include "voyabon/runtime/runtime.hpp"

#include <algorithm>
#include <map>
#include <utility>

#include "internal.hpp"

namespace voyabon::runtime {

namespace {

core::Fixed fixedInt(std::int32_t whole) {
    return core::Fixed::fromBacking(whole * core::Fixed::kOne).value();
}

core::Fixed fixedRaw(std::int32_t backing) {
    return core::Fixed::fromBacking(backing).value();
}

bool coordinateInRange(core::Fixed value) {
    return value.backing() >= -kMaxCoordinateBacking && value.backing() <= kMaxCoordinateBacking;
}

std::uint64_t emitterSeed(std::uint64_t worldSeed, EntityId id) {
    return worldSeed ^ (static_cast<std::uint64_t>(id) * 0x9E3779B97F4A7C15ULL) ^
           0x5041525449434C45ULL;
}

}  // namespace

FixedStepAccumulator::FixedStepAccumulator(std::uint32_t maxStepsPerFrame)
    : maxStepsPerFrame_(maxStepsPerFrame == 0 ? 1 : maxStepsPerFrame) {}

std::uint32_t FixedStepAccumulator::consume(std::uint64_t elapsedNs) {
    const std::uint64_t maxScaled = ~std::uint64_t{0};
    if (elapsedNs != 0) {
        const std::uint64_t limit = (maxScaled - scaled_) / kRuntimeTicksPerSecond;
        if (elapsedNs > limit) {
            scaled_ = maxScaled;
        } else {
            scaled_ += elapsedNs * kRuntimeTicksPerSecond;
        }
    }
    const std::uint64_t fullTicks = scaled_ / kUnitsPerTick;
    scaled_ %= kUnitsPerTick;
    if (fullTicks >= maxStepsPerFrame_) return maxStepsPerFrame_;
    return static_cast<std::uint32_t>(fullTicks);
}

core::Fixed FixedStepAccumulator::alpha() const {
    const std::uint64_t backing = (scaled_ * 65536ULL) / kUnitsPerTick;
    return core::Fixed::fromBacking(static_cast<std::int32_t>(backing)).value();
}

SceneRuntime::SceneRuntime(std::uint64_t seed) : rng_(seed), initialSeed_(seed) {}

std::expected<void, core::ErrorRecord>
SceneRuntime::setSpriteDocuments(std::vector<SpriteDocument> docs) {
    std::map<std::string, SpriteDocument> next;
    for (const SpriteDocument& doc : docs) {
        auto parsed = SpriteDocument::fromJSON(doc.toJSON());
        if (!parsed) return std::unexpected(parsed.error().front());
        if (next.count(parsed->id) != 0) {
            return std::unexpected(detail::makeError("duplicate-id", "duplicate sprite document id",
                                                     nlohmann::json{{"id", parsed->id}}));
        }
        const std::string id = parsed->id;
        next.emplace(id, std::move(*parsed));
    }
    sprites_ = std::move(next);
    return {};
}

std::expected<void, core::ErrorRecord>
SceneRuntime::setAnimationDocuments(std::vector<AnimationDocument> docs) {
    std::map<std::string, AnimationDocument> next;
    for (const AnimationDocument& doc : docs) {
        if (doc.loop != AnimationLoopMode::Once && doc.loop != AnimationLoopMode::Loop &&
            doc.loop != AnimationLoopMode::PingPong) {
            return std::unexpected(detail::makeError("invalid-value",
                                                     "animation loop mode is out of range",
                                                     nlohmann::json{{"field", "loop"}}));
        }
        auto parsed = AnimationDocument::fromJSON(doc.toJSON());
        if (!parsed) return std::unexpected(parsed.error().front());
        if (next.count(parsed->id) != 0) {
            return std::unexpected(detail::makeError("duplicate-id",
                                                     "duplicate animation document id",
                                                     nlohmann::json{{"id", parsed->id}}));
        }
        const std::string id = parsed->id;
        next.emplace(id, std::move(*parsed));
    }
    animations_ = std::move(next);
    return {};
}

std::expected<SceneRuntime, ValidationErrors> SceneRuntime::fromScene(const SceneDocument& scene,
                                                                      const PrefabLookup& lookup,
                                                                      std::uint64_t seed,
                                                                      const RuntimeAssets* assets) {
    auto expanded = expandScene(scene, lookup);
    if (!expanded) return std::unexpected(expanded.error());

    SceneRuntime runtime(seed);
    ValidationErrors errors;
    if (assets != nullptr) {
        if (auto result = runtime.setSpriteDocuments(assets->sprites); !result) {
            errors.push_back(result.error());
        }
        if (auto result = runtime.setAnimationDocuments(assets->animations); !result) {
            errors.push_back(result.error());
        }
    }
    if (errors.empty()) {
        const SpriteLookup spriteLookup =
            [&runtime](const std::string& id) -> const SpriteDocument* {
            const auto it = runtime.sprites_.find(id);
            return it == runtime.sprites_.end() ? nullptr : &it->second;
        };
        const AnimationLookup animationLookup =
            [&runtime](const std::string& id) -> const AnimationDocument* {
            const auto it = runtime.animations_.find(id);
            return it == runtime.animations_.end() ? nullptr : &it->second;
        };
        for (const ExpandedEntity& entity : expanded->entities) {
            if (entity.sprite && spriteLookup(entity.sprite->sprite) == nullptr) {
                errors.push_back(detail::makeError(
                    "unknown-sprite", "sprite reference cannot be resolved",
                    nlohmann::json{{"key", entity.key}, {"sprite", entity.sprite->sprite}}));
            }
            if (entity.animation) {
                const AnimationDocument* animation = animationLookup(entity.animation->animation);
                if (animation == nullptr) {
                    errors.push_back(detail::makeError(
                        "unknown-animation", "animation reference cannot be resolved",
                        nlohmann::json{{"key", entity.key},
                                       {"animation", entity.animation->animation}}));
                } else if (auto refs = validateAnimationReferences(*animation, spriteLookup);
                           !refs) {
                    for (const core::ErrorRecord& error : refs.error()) {
                        core::ErrorRecord copy = error;
                        copy.context["key"] = entity.key;
                        errors.push_back(std::move(copy));
                    }
                }
            }
            if (entity.tilemap) {
                for (const std::string& spriteId : entity.tilemap->tileSprites) {
                    if (spriteLookup(spriteId) == nullptr) {
                        errors.push_back(detail::makeError(
                            "unknown-sprite", "tilemap tile sprite reference cannot be resolved",
                            nlohmann::json{{"key", entity.key}, {"sprite", spriteId}}));
                    }
                }
            }
        }
    }
    if (!errors.empty()) return std::unexpected(std::move(errors));

    std::map<std::string, EntityId> idsByKey;
    for (const ExpandedEntity& entity : expanded->entities) {
        auto id = runtime.spawnEntity(entity.key);
        if (!id) {
            errors.push_back(id.error());
            continue;
        }
        idsByKey.emplace(entity.key, *id);
        if (entity.transform) {
            if (auto result = runtime.setTransform(*id, *entity.transform); !result) {
                errors.push_back(result.error());
            }
        }
        if (entity.quad) {
            if (auto result = runtime.setQuad(*id, *entity.quad); !result) {
                errors.push_back(result.error());
            }
        }
        if (entity.collider) {
            if (auto result = runtime.setCollider(*id, *entity.collider); !result) {
                errors.push_back(result.error());
            }
        }
        if (entity.body) {
            if (auto result = runtime.setBody(*id, *entity.body); !result) {
                errors.push_back(result.error());
            }
        }
        if (entity.sprite) {
            if (auto result = runtime.setSprite(*id, *entity.sprite); !result) {
                errors.push_back(result.error());
            }
        }
        if (entity.animation) {
            AnimationPlayer2D player = *entity.animation;
            player.frameIndex = 0;
            player.frameTicks = 0;
            player.finished = false;
            player.reversing = false;
            if (auto result = runtime.setAnimation(*id, player); !result) {
                errors.push_back(result.error());
            }
        }
        if (entity.tilemap) {
            if (auto result = runtime.setTilemap(*id, *entity.tilemap); !result) {
                errors.push_back(result.error());
            }
        }
        if (entity.particles) {
            if (auto result = runtime.setParticleEmitter(*id, *entity.particles); !result) {
                errors.push_back(result.error());
            }
        }
        if (entity.audioSource) {
            if (auto result = runtime.setAudioSource(*id, *entity.audioSource); !result) {
                errors.push_back(result.error());
            }
        }
    }
    for (const ExpandedEntity& entity : expanded->entities) {
        if (entity.parentKey.empty()) continue;
        const auto child = idsByKey.find(entity.key);
        const auto parent = idsByKey.find(entity.parentKey);
        if (child == idsByKey.end() || parent == idsByKey.end()) {
            errors.push_back(detail::makeError(
                "unknown-parent", "expanded parent key cannot be resolved",
                nlohmann::json{{"key", entity.key}, {"parent", entity.parentKey}}));
            continue;
        }
        if (auto result = runtime.setParent(child->second, parent->second); !result) {
            errors.push_back(result.error());
        }
    }
    if (errors.empty()) {
        auto resolved = runtime.ensureTransformsResolved();
        if (!resolved) errors.push_back(resolved.error());
    }
    if (!errors.empty()) return std::unexpected(std::move(errors));
    return runtime;
}

void SceneRuntime::markTransformsDirty() {
    transformsDirty_ = true;
}

std::expected<EntityId, core::ErrorRecord> SceneRuntime::spawnEntity(std::string key) {
    auto id = world_.spawn();
    if (!id) return std::unexpected(id.error());
    if (!key.empty()) {
        if (auto result = world_.setEntityKey(*id, std::move(key)); !result) {
            world_.despawn(*id);
            return std::unexpected(result.error());
        }
    }
    markTransformsDirty();
    return id;
}

bool SceneRuntime::despawnEntity(EntityId id) {
    if (!world_.despawn(id)) return false;
    emitterStates_.erase(id);
    const auto audio = startedAudio_.find(id);
    if (audio != startedAudio_.end()) {
        AudioCommand stop;
        stop.kind = AudioCommandKind::Stop;
        stop.clip = audio->second;
        pendingAudio_.push_back(stop);
        startedAudio_.erase(audio);
    }
    markTransformsDirty();
    return true;
}

std::expected<void, core::ErrorRecord> SceneRuntime::setEntityKey(EntityId id, std::string key) {
    return world_.setEntityKey(id, std::move(key));
}

std::expected<void, core::ErrorRecord> SceneRuntime::setParent(EntityId child, EntityId parent) {
    auto result = world_.setParent(child, parent);
    if (result) markTransformsDirty();
    return result;
}

std::expected<void, core::ErrorRecord> SceneRuntime::setTransform(EntityId id,
                                                                  Transform2D transform) {
    auto result = world_.setTransform(id, transform);
    if (result) markTransformsDirty();
    return result;
}

bool SceneRuntime::removeTransform(EntityId id) {
    if (!world_.removeTransform(id)) return false;
    markTransformsDirty();
    return true;
}

std::expected<void, core::ErrorRecord> SceneRuntime::setQuad(EntityId id, Quad2D quad) {
    return world_.setQuad(id, std::move(quad));
}

bool SceneRuntime::removeQuad(EntityId id) {
    return world_.removeQuad(id);
}

std::expected<void, core::ErrorRecord> SceneRuntime::setCollider(EntityId id, Collider2D collider) {
    return world_.setCollider(id, std::move(collider));
}
bool SceneRuntime::removeCollider(EntityId id) {
    return world_.removeCollider(id);
}
std::expected<void, core::ErrorRecord> SceneRuntime::setBody(EntityId id, RigidBody2D body) {
    return world_.setBody(id, std::move(body));
}
bool SceneRuntime::removeBody(EntityId id) {
    return world_.removeBody(id);
}
std::expected<void, core::ErrorRecord> SceneRuntime::setSprite(EntityId id, Sprite2D sprite) {
    return world_.setSprite(id, std::move(sprite));
}
bool SceneRuntime::removeSprite(EntityId id) {
    return world_.removeSprite(id);
}
std::expected<void, core::ErrorRecord> SceneRuntime::setAnimation(EntityId id,
                                                                  AnimationPlayer2D animation) {
    return world_.setAnimation(id, std::move(animation));
}
bool SceneRuntime::removeAnimation(EntityId id) {
    return world_.removeAnimation(id);
}
std::expected<void, core::ErrorRecord> SceneRuntime::setTilemap(EntityId id, Tilemap2D tilemap) {
    return world_.setTilemap(id, std::move(tilemap));
}
bool SceneRuntime::removeTilemap(EntityId id) {
    return world_.removeTilemap(id);
}
std::expected<void, core::ErrorRecord> SceneRuntime::setParticleEmitter(EntityId id,
                                                                        ParticleEmitter2D emitter) {
    auto result = world_.setParticleEmitter(id, std::move(emitter));
    if (result) emitterStates_.erase(id);
    return result;
}
bool SceneRuntime::removeParticleEmitter(EntityId id) {
    if (!world_.removeParticleEmitter(id)) return false;
    emitterStates_.erase(id);
    return true;
}
std::expected<void, core::ErrorRecord> SceneRuntime::setAudioSource(EntityId id,
                                                                    AudioSource2D source) {
    return world_.setAudioSource(id, std::move(source));
}
bool SceneRuntime::removeAudioSource(EntityId id) {
    return world_.removeAudioSource(id);
}

std::expected<void, core::ErrorRecord> SceneRuntime::setPhysicsConfig(PhysicsConfig config) {
    return physics_.setConfig(config);
}

std::vector<EntityId> SceneRuntime::overlapPoint(Vec2Fixed point) const {
    return physics_.overlapPoint(world_, point);
}

std::vector<EntityId> SceneRuntime::overlapCircle(Vec2Fixed center, core::Fixed radius) const {
    return physics_.overlapCircle(world_, center, radius);
}

std::vector<RaycastHit> SceneRuntime::raycast(Vec2Fixed origin, Vec2Fixed direction,
                                              core::Fixed maxDistance) const {
    return physics_.raycast(world_, origin, direction, maxDistance);
}

std::expected<void, core::ErrorRecord> SceneRuntime::setActionMap(ActionMap map) {
    actionMap_ = std::move(map);
    actionState_ = ActionState{};
    actionEvents_.clear();
    for (const auto& [name, definition] : actionMap_.actions()) {
        (void)definition;
        actionState_.entries.emplace(name, ActionStateEntry{});
    }
    return {};
}

std::expected<void, core::ErrorRecord> SceneRuntime::queueAudioCommand(AudioCommand command) {
    if (auto error = validateAudioCommand(command)) return std::unexpected(std::move(*error));
    pendingAudio_.push_back(std::move(command));
    return {};
}

std::vector<AudioCommand> SceneRuntime::takeAudioCommands() {
    std::vector<AudioCommand> out;
    out.swap(pendingAudio_);
    return out;
}

std::expected<void, core::ErrorRecord> SceneRuntime::ensureTransformsResolved() const {
    if (!transformsDirty_) return {};
    auto resolved = resolveWorldTransforms(world_);
    if (!resolved) return std::unexpected(resolved.error());
    worldTransforms_ = std::move(*resolved);
    transformsDirty_ = false;
    return {};
}

std::expected<void, core::ErrorRecord> SceneRuntime::stepAnimation() {
    animationEvents_.clear();
    const std::vector<EntityId> entities = world_.entitiesWithAnimation();
    for (const EntityId id : entities) {
        AnimationPlayer2D* player = world_.mutableAnimation(id);
        if (player == nullptr) continue;
        const auto docIt = animations_.find(player->animation);
        if (docIt == animations_.end()) {
            return std::unexpected(detail::makeError(
                "unknown-animation", "animation reference cannot be resolved",
                nlohmann::json{{"entity", id}, {"animation", player->animation}}));
        }
        const AnimationDocument& doc = docIt->second;
        if (doc.frames.empty()) {
            return std::unexpected(detail::makeError(
                "invalid-value", "animation document has no frames",
                nlohmann::json{{"entity", id}, {"animation", player->animation}}));
        }
        if (player->frameIndex >= doc.frames.size()) player->frameIndex = 0;
        if (!player->playing || player->finished) continue;
        if (player->frameTicks == ~std::uint32_t{0}) {
            return std::unexpected(detail::makeError("out-of-range",
                                                     "animation frame tick counter overflow",
                                                     nlohmann::json{{"entity", id}}));
        }
        ++player->frameTicks;
        const std::uint32_t duration = doc.frames[player->frameIndex].durationTicks;
        if (player->frameTicks < duration) continue;
        player->frameTicks -= duration;
        bool advanced = false;
        const std::uint32_t frameCount = static_cast<std::uint32_t>(doc.frames.size());
        switch (doc.loop) {
            case AnimationLoopMode::Once:
                if (player->frameIndex + 1 < frameCount) {
                    ++player->frameIndex;
                    advanced = true;
                } else {
                    player->finished = true;
                }
                break;
            case AnimationLoopMode::Loop:
                player->frameIndex = (player->frameIndex + 1) % frameCount;
                advanced = true;
                break;
            case AnimationLoopMode::PingPong:
                if (frameCount == 1) {
                    player->frameIndex = 0;
                    advanced = true;
                } else if (!player->reversing) {
                    if (player->frameIndex + 1 >= frameCount) {
                        player->reversing = true;
                        player->frameIndex = frameCount - 2;
                    } else {
                        ++player->frameIndex;
                    }
                    advanced = true;
                } else {
                    if (player->frameIndex == 0) {
                        player->reversing = false;
                        player->frameIndex = 1;
                    } else {
                        --player->frameIndex;
                    }
                    advanced = true;
                }
                break;
        }
        if (advanced) {
            const AnimationFrame& frame = doc.frames[player->frameIndex];
            if (!frame.event.empty()) {
                AnimationEvent event;
                event.entityId = id;
                event.key = world_.entityKey(id);
                event.animation = player->animation;
                event.frame = player->frameIndex;
                event.event = frame.event;
                animationEvents_.push_back(std::move(event));
            }
        }
    }
    return {};
}

std::expected<void, core::ErrorRecord> SceneRuntime::stepParticles() {
    // Drop state for despawned or no-longer-emitting entities.
    for (auto it = emitterStates_.begin(); it != emitterStates_.end();) {
        if (!world_.alive(it->first) || !world_.hasParticleEmitter(it->first)) {
            it = emitterStates_.erase(it);
        } else {
            ++it;
        }
    }
    std::size_t totalAlive = 0;
    for (const auto& [id, state] : emitterStates_) {
        (void)id;
        totalAlive += state.particles.size();
    }

    const std::vector<EntityId> entities = world_.entitiesWithParticleEmitter();
    for (const EntityId id : entities) {
        const ParticleEmitter2D* config = world_.findParticleEmitter(id);
        if (config == nullptr) continue;
        auto [stateIt, inserted] = emitterStates_.try_emplace(id);
        EmitterState& state = stateIt->second;
        if (inserted) {
            state.rngState = emitterSeed(initialSeed_, id);
            state.accumulator = core::Fixed();
            state.burstDone = false;
        }
        if (id >= worldTransforms_.size()) {
            return std::unexpected(detail::makeError("unknown-entity",
                                                     "particle emitter transform was not resolved",
                                                     nlohmann::json{{"entity", id}}));
        }
        const Mat2x3Fixed& world = worldTransforms_[id];
        Vec2Fixed spawn;
        {
            auto ax = fixedMul(world.a, config->offset.x, "particles.offset");
            if (!ax) return std::unexpected(ax.error());
            auto bx = fixedMul(world.b, config->offset.y, "particles.offset");
            if (!bx) return std::unexpected(bx.error());
            auto sumX = fixedAdd(*ax, *bx, "particles.offset");
            if (!sumX) return std::unexpected(sumX.error());
            auto x = fixedAdd(*sumX, world.tx, "particles.offset");
            if (!x) return std::unexpected(x.error());
            auto ay = fixedMul(world.c, config->offset.x, "particles.offset");
            if (!ay) return std::unexpected(ay.error());
            auto by = fixedMul(world.d, config->offset.y, "particles.offset");
            if (!by) return std::unexpected(by.error());
            auto sumY = fixedAdd(*ay, *by, "particles.offset");
            if (!sumY) return std::unexpected(sumY.error());
            auto y = fixedAdd(*sumY, world.ty, "particles.offset");
            if (!y) return std::unexpected(y.error());
            if (!coordinateInRange(*x) || !coordinateInRange(*y)) {
                return std::unexpected(detail::makeError(
                    "out-of-range", "particle spawn position exceeds the safe coordinate range",
                    nlohmann::json{{"entity", id}, {"limit", kMaxCoordinateUnits}}));
            }
            spawn = Vec2Fixed{*x, *y};
        }

        core::SplitMix64 rng(state.rngState);
        const auto emitOne = [&]() -> std::expected<void, core::ErrorRecord> {
            if (state.particles.size() >= config->maxParticles ||
                totalAlive >= kMaxTotalParticles) {
                return {};
            }
            const core::Fixed angle = fixedRaw(static_cast<std::int32_t>(rng.nextU32() & 0xFFFFu));
            const core::Fixed fraction =
                fixedRaw(static_cast<std::int32_t>(rng.nextU32() & 0xFFFFu));
            auto speedDelta = fixedSub(config->speedMax, config->speedMin, "particles.speed");
            if (!speedDelta) return std::unexpected(speedDelta.error());
            auto scaledSpeed = fixedMul(fraction, *speedDelta, "particles.speed");
            if (!scaledSpeed) return std::unexpected(scaledSpeed.error());
            auto speed = fixedAdd(config->speedMin, *scaledSpeed, "particles.speed");
            if (!speed) return std::unexpected(speed.error());
            auto vx = fixedMul(cosTurns(angle), *speed, "particles.velocity");
            if (!vx) return std::unexpected(vx.error());
            auto vy = fixedMul(sinTurns(angle), *speed, "particles.velocity");
            if (!vy) return std::unexpected(vy.error());
            Particle particle;
            particle.position = spawn;
            particle.velocity = Vec2Fixed{*vx, *vy};
            particle.age = 0;
            particle.lifetime = config->lifetimeTicks;
            state.particles.push_back(particle);
            ++totalAlive;
            state.rngState = rng.state();
            return {};
        };

        if (!state.burstDone) {
            for (std::uint32_t i = 0; i < config->burstCount; ++i) {
                if (auto result = emitOne(); !result) return result;
            }
            state.burstDone = true;
        }
        if (!config->oneShot) {
            auto nextAccumulator =
                fixedAdd(state.accumulator, config->ratePerTick, "particles.accumulator");
            if (!nextAccumulator) return std::unexpected(nextAccumulator.error());
            state.accumulator = *nextAccumulator;
            const core::Fixed one = fixedInt(1);
            while (state.accumulator.backing() >= one.backing()) {
                if (auto result = emitOne(); !result) return result;
                auto remainder = fixedSub(state.accumulator, one, "particles.accumulator");
                if (!remainder) return std::unexpected(remainder.error());
                state.accumulator = *remainder;
            }
        }

        for (std::size_t i = 0; i < state.particles.size();) {
            Particle& particle = state.particles[i];
            ++particle.age;
            if (particle.age >= particle.lifetime) {
                state.particles.erase(state.particles.begin() + static_cast<std::ptrdiff_t>(i));
                --totalAlive;
                continue;
            }
            auto velocity =
                fixedAdd(particle.velocity.x, config->acceleration.x, "particles.integrate");
            if (!velocity) return std::unexpected(velocity.error());
            auto velocityY =
                fixedAdd(particle.velocity.y, config->acceleration.y, "particles.integrate");
            if (!velocityY) return std::unexpected(velocityY.error());
            particle.velocity = Vec2Fixed{*velocity, *velocityY};
            auto posX = fixedAdd(particle.position.x, particle.velocity.x, "particles.integrate");
            if (!posX) return std::unexpected(posX.error());
            auto posY = fixedAdd(particle.position.y, particle.velocity.y, "particles.integrate");
            if (!posY) return std::unexpected(posY.error());
            if (!coordinateInRange(*posX) || !coordinateInRange(*posY)) {
                return std::unexpected(detail::makeError(
                    "out-of-range", "particle left the safe coordinate range",
                    nlohmann::json{{"entity", id}, {"limit", kMaxCoordinateUnits}}));
            }
            particle.position = Vec2Fixed{*posX, *posY};
            ++i;
        }
    }
    return {};
}

void SceneRuntime::emitAudioForTick() {
    for (auto it = startedAudio_.begin(); it != startedAudio_.end();) {
        const AudioSource2D* source = world_.findAudioSource(it->first);
        if (source == nullptr || !source->autoplay || source->clip != it->second) {
            AudioCommand stop;
            stop.kind = AudioCommandKind::Stop;
            stop.clip = it->second;
            pendingAudio_.push_back(stop);
            it = startedAudio_.erase(it);
        } else {
            ++it;
        }
    }
    for (const EntityId id : world_.entitiesWithAudioSource()) {
        const AudioSource2D* source = world_.findAudioSource(id);
        if (source == nullptr || !source->autoplay) continue;
        if (startedAudio_.count(id) != 0) continue;
        AudioCommand play;
        play.kind = AudioCommandKind::Play;
        play.clip = source->clip;
        play.loop = source->loop;
        play.volume = source->volume;
        play.pan = source->pan;
        play.pitch = source->pitch;
        pendingAudio_.push_back(play);
        startedAudio_.emplace(id, source->clip);
    }
}

std::expected<void, core::ErrorRecord> SceneRuntime::step(const InputFrame& input) {
    SceneRuntime backup = *this;
    const auto restore = [&]() { *this = backup; };

    // 1. Input snapshot -> action state (edges previous/current) and events.
    auto nextState = actionMap_.evaluate(input, &actionState_);
    if (!nextState) return std::unexpected(nextState.error());
    if (tickCount_ == ~std::uint64_t{0}) {
        return std::unexpected(detail::makeError("out-of-range", "tick counter overflow",
                                                 nlohmann::json{{"field", "tick"}}));
    }
    std::vector<ActionEvent> events;
    for (const auto& [name, entry] : nextState->entries) {
        if (entry.current == entry.previous) continue;
        const ActionDefinition* definition = actionMap_.find(name);
        if (definition != nullptr && definition->kind == ActionKind::Axis) {
            events.push_back(ActionEvent{name, ActionEventKind::Changed, entry.current});
            continue;
        }
        const bool wasHeld = entry.previous.backing() > 0;
        const bool isHeld = entry.current.backing() > 0;
        if (!wasHeld && isHeld) {
            events.push_back(ActionEvent{name, ActionEventKind::Pressed, entry.current});
        } else if (wasHeld && !isHeld) {
            events.push_back(ActionEvent{name, ActionEventKind::Released, entry.current});
        } else {
            events.push_back(ActionEvent{name, ActionEventKind::Changed, entry.current});
        }
    }
    actionState_ = std::move(*nextState);
    ++tickCount_;
    actionEvents_ = std::move(events);

    // 2. Physics systems (fixed order).
    if (auto result = physics_.step(world_); !result) {
        restore();
        return std::unexpected(result.error());
    }
    markTransformsDirty();
    // 3. Transform resolution (needed by particles and snapshots).
    if (auto resolved = ensureTransformsResolved(); !resolved) {
        restore();
        return std::unexpected(resolved.error());
    }
    // 4. Animation playback.
    if (auto result = stepAnimation(); !result) {
        restore();
        return std::unexpected(result.error());
    }
    // 5. CPU particles.
    if (auto result = stepParticles(); !result) {
        restore();
        return std::unexpected(result.error());
    }
    // 6. Audio commands (outside deterministic state/checksum).
    emitAudioForTick();
    return {};
}

std::expected<void, core::ErrorRecord> SceneRuntime::advance(std::uint32_t steps,
                                                             const InputFrame& input) {
    for (std::uint32_t i = 0; i < steps; ++i) {
        if (auto result = step(input); !result) return result;
    }
    return {};
}

std::uint64_t SceneRuntime::nextRandomU64() {
    return rng_.next();
}

std::uint32_t SceneRuntime::nextRandomU32() {
    return rng_.nextU32();
}

std::uint64_t SceneRuntime::stateChecksum() const {
    std::string bytes = "voyabon-runtime-state/2\n";
    bytes += "logic=" + std::to_string(kRuntimeLogicVersion) + "\n";
    bytes += "seed=" + std::to_string(initialSeed_) + "\n";
    bytes += "rng=" + std::to_string(rng_.state()) + "\n";
    bytes += "tick=" + std::to_string(tickCount_) + "\n";
    bytes += "next_id=" + std::to_string(world_.nextEntityId()) + "\n";
    bytes += "action_map=" + std::to_string(actionMap_.actions().size()) + "\n";
    for (const auto& [name, definition] : actionMap_.actions()) {
        bytes += "action_def " + name +
                 " kind=" + std::to_string(static_cast<int>(definition.kind)) +
                 " dz=" + std::to_string(definition.deadzone.backing()) +
                 " bindings=" + std::to_string(definition.bindings.size()) + "\n";
        for (const ActionBinding& binding : definition.bindings) {
            bytes += " binding " + std::to_string(static_cast<int>(binding.control.device)) + " " +
                     std::to_string(binding.control.deviceIndex) + " " +
                     std::to_string(binding.control.code) + " " +
                     std::to_string(binding.scale.backing()) + " " +
                     (binding.deadzone ? "1 " + std::to_string(binding.deadzone->backing()) : "0") +
                     "\n";
        }
    }
    bytes += "sprite_docs=" + std::to_string(sprites_.size()) + "\n";
    for (const auto& [id, doc] : sprites_) {
        bytes += "sprite_doc " + id + " " + core::formatHashHex(core::fnv1a64(doc.dump())) + "\n";
    }
    bytes += "animation_docs=" + std::to_string(animations_.size()) + "\n";
    for (const auto& [id, doc] : animations_) {
        bytes +=
            "animation_doc " + id + " " + core::formatHashHex(core::fnv1a64(doc.dump())) + "\n";
    }
    const std::vector<EntityId> entities = world_.entitiesSorted();
    bytes += "entities=" + std::to_string(entities.size()) + "\n";
    for (const EntityId id : entities) {
        bytes += "entity " + std::to_string(id) + " " + world_.entityKey(id) +
                 " parent=" + std::to_string(world_.parent(id)) + "\n";
        if (const Transform2D* transform = world_.findTransform(id)) {
            bytes += " transform " + std::to_string(transform->position.x.backing()) + " " +
                     std::to_string(transform->position.y.backing()) + " " +
                     std::to_string(transform->rotation.backing()) + " " +
                     std::to_string(transform->scale.x.backing()) + " " +
                     std::to_string(transform->scale.y.backing()) + "\n";
        }
        if (const Quad2D* quad = world_.findQuad(id)) {
            bytes += " quad " + std::to_string(quad->size.x.backing()) + " " +
                     std::to_string(quad->size.y.backing()) + " " + std::to_string(quad->color.r) +
                     " " + std::to_string(quad->color.g) + " " + std::to_string(quad->color.b) +
                     " " + std::to_string(quad->color.a) + " " +
                     std::to_string(static_cast<int>(quad->material)) + " " +
                     std::to_string(static_cast<int>(quad->blend)) + " " +
                     std::to_string(quad->layer) + " " + std::to_string(quad->order) + " " +
                     (quad->ySort ? "1" : "0") + "\n";
        }
        if (const Collider2D* collider = world_.findCollider(id)) {
            bytes += " collider " + std::to_string(static_cast<int>(collider->shape)) + " " +
                     std::to_string(collider->halfExtents.x.backing()) + " " +
                     std::to_string(collider->halfExtents.y.backing()) + " " +
                     std::to_string(collider->radius.backing()) + " " +
                     std::to_string(collider->offset.x.backing()) + " " +
                     std::to_string(collider->offset.y.backing()) + " " +
                     std::to_string(collider->category) + " " + std::to_string(collider->mask) +
                     "\n";
        }
        if (const RigidBody2D* body = world_.findBody(id)) {
            bytes += " body " + std::to_string(static_cast<int>(body->motion)) + " " +
                     std::to_string(body->velocity.x.backing()) + " " +
                     std::to_string(body->velocity.y.backing()) + " " +
                     std::to_string(body->angularVelocity.backing()) + " " +
                     std::to_string(body->gravityScale.backing()) + " " +
                     std::to_string(body->friction.backing()) + " " +
                     std::to_string(body->restitution.backing()) + " " +
                     std::to_string(body->density.backing()) + "\n";
        }
        if (const Sprite2D* sprite = world_.findSprite(id)) {
            bytes += " sprite " + sprite->sprite + " " + std::to_string(sprite->color.r) + " " +
                     std::to_string(sprite->color.g) + " " + std::to_string(sprite->color.b) + " " +
                     std::to_string(sprite->color.a) + " " +
                     std::to_string(static_cast<int>(sprite->material)) + " " +
                     std::to_string(static_cast<int>(sprite->blend)) + " " +
                     std::to_string(sprite->layer) + " " + std::to_string(sprite->order) + " " +
                     (sprite->ySort ? "1" : "0") + "\n";
        }
        if (const AnimationPlayer2D* animation = world_.findAnimation(id)) {
            bytes += " animation " + animation->animation + " " + (animation->playing ? "1" : "0") +
                     " " + std::to_string(animation->frameIndex) + " " +
                     std::to_string(animation->frameTicks) + " " +
                     (animation->finished ? "1" : "0") + " " + (animation->reversing ? "1" : "0") +
                     "\n";
        }
        if (const Tilemap2D* tilemap = world_.findTilemap(id)) {
            bytes += " tilemap " + std::to_string(tilemap->width) + " " +
                     std::to_string(tilemap->height) + " " +
                     std::to_string(tilemap->tileSize.x.backing()) + " " +
                     std::to_string(tilemap->tileSize.y.backing()) + " " +
                     std::to_string(tilemap->layer) + " " + std::to_string(tilemap->order) + " " +
                     (tilemap->ySort ? "1" : "0") + "\n";
            for (const std::string& sprite : tilemap->tileSprites) {
                bytes += " tile_sprite " + sprite + "\n";
            }
            for (const std::uint32_t tile : tilemap->tiles) {
                bytes += " tile " + std::to_string(tile) + "\n";
            }
        }
        if (const ParticleEmitter2D* emitter = world_.findParticleEmitter(id)) {
            bytes +=
                " particles " + std::to_string(emitter->maxParticles) + " " +
                std::to_string(emitter->ratePerTick.backing()) + " " +
                std::to_string(emitter->burstCount) + " " + (emitter->oneShot ? "1" : "0") + " " +
                std::to_string(emitter->lifetimeTicks) + " " +
                std::to_string(emitter->offset.x.backing()) + " " +
                std::to_string(emitter->offset.y.backing()) + " " +
                std::to_string(emitter->speedMin.backing()) + " " +
                std::to_string(emitter->speedMax.backing()) + " " +
                std::to_string(emitter->acceleration.x.backing()) + " " +
                std::to_string(emitter->acceleration.y.backing()) + " " +
                std::to_string(emitter->sizeStart.backing()) + " " +
                std::to_string(emitter->sizeEnd.backing()) + " " +
                std::to_string(emitter->colorStart.r) + " " +
                std::to_string(emitter->colorStart.g) + " " +
                std::to_string(emitter->colorStart.b) + " " +
                std::to_string(emitter->colorStart.a) + " " + std::to_string(emitter->colorEnd.r) +
                " " + std::to_string(emitter->colorEnd.g) + " " +
                std::to_string(emitter->colorEnd.b) + " " + std::to_string(emitter->colorEnd.a) +
                " " + std::to_string(emitter->layer) + " " + std::to_string(emitter->order) + " " +
                (emitter->ySort ? "1" : "0") + "\n";
        }
    }
    physics_.appendChecksum(bytes);
    bytes += "actions=" + std::to_string(actionState_.entries.size()) + "\n";
    for (const auto& [name, entry] : actionState_.entries) {
        bytes += "action " + name + " " + std::to_string(entry.previous.backing()) + " " +
                 std::to_string(entry.current.backing()) + "\n";
    }
    bytes += "action_events=" + std::to_string(actionEvents_.size()) + "\n";
    for (const ActionEvent& event : actionEvents_) {
        bytes += "a_event " + event.action + " " + std::to_string(static_cast<int>(event.kind)) +
                 " " + std::to_string(event.value.backing()) + "\n";
    }
    bytes += "animation_events=" + std::to_string(animationEvents_.size()) + "\n";
    for (const AnimationEvent& event : animationEvents_) {
        bytes += "anim_event " + std::to_string(event.entityId) + " " + event.key + " " +
                 event.animation + " " + std::to_string(event.frame) + " " + event.event + "\n";
    }
    bytes += "emitters=" + std::to_string(emitterStates_.size()) + "\n";
    for (const auto& [id, state] : emitterStates_) {
        bytes += "emitter " + std::to_string(id) + " rng=" + std::to_string(state.rngState) +
                 " acc=" + std::to_string(state.accumulator.backing()) +
                 " burst=" + (state.burstDone ? "1" : "0") +
                 " particles=" + std::to_string(state.particles.size()) + "\n";
        for (const Particle& particle : state.particles) {
            bytes += " particle " + std::to_string(particle.position.x.backing()) + " " +
                     std::to_string(particle.position.y.backing()) + " " +
                     std::to_string(particle.velocity.x.backing()) + " " +
                     std::to_string(particle.velocity.y.backing()) + " " +
                     std::to_string(particle.age) + " " + std::to_string(particle.lifetime) + "\n";
        }
    }
    return core::fnv1a64(bytes);
}

std::expected<Mat2x3Fixed, core::ErrorRecord> SceneRuntime::worldTransform(EntityId id) const {
    if (!world_.alive(id)) {
        return std::unexpected(detail::makeError("unknown-entity", "entity is not alive",
                                                 nlohmann::json{{"entity", id}}));
    }
    if (auto resolved = ensureTransformsResolved(); !resolved) {
        return std::unexpected(resolved.error());
    }
    if (id >= worldTransforms_.size()) {
        return std::unexpected(detail::makeError(
            "unknown-entity", "entity transform was not resolved", nlohmann::json{{"entity", id}}));
    }
    return worldTransforms_[id];
}

std::expected<SceneSnapshot, core::ErrorRecord>
SceneRuntime::snapshot(core::Fixed interpolationAlpha) const {
    if (auto resolved = ensureTransformsResolved(); !resolved) {
        return std::unexpected(resolved.error());
    }
    SceneSnapshot out;
    out.tickCount = tickCount_;
    out.interpolationAlpha = interpolationAlpha;
    const auto pushItem = [&out](SnapshotItem item) -> std::expected<void, core::ErrorRecord> {
        if (out.items.size() >= kMaxSnapshotItems) {
            return std::unexpected(
                detail::makeError("out-of-range", "snapshot item count exceeds the runtime limit",
                                  nlohmann::json{{"limit", kMaxSnapshotItems}}));
        }
        out.items.push_back(std::move(item));
        return {};
    };
    const std::vector<EntityId> entities = world_.entitiesSorted();
    for (const EntityId id : entities) {
        const Mat2x3Fixed world =
            id < worldTransforms_.size() ? worldTransforms_[id] : Mat2x3Fixed::identity();
        const Transform2D* transform = world_.findTransform(id);
        const core::Fixed rotation =
            transform != nullptr ? normalizeTurns(transform->rotation) : core::Fixed();

        if (const Quad2D* quad = world_.findQuad(id)) {
            SnapshotItem item;
            item.entityId = id;
            item.key = world_.entityKey(id);
            item.world = world;
            item.rotationTurns = rotation;
            item.kind = SnapshotItemKind::Quad;
            item.quad = *quad;
            if (auto pushed = pushItem(std::move(item)); !pushed) {
                return std::unexpected(pushed.error());
            }
        }

        const Sprite2D* spriteComponent = world_.findSprite(id);
        const AnimationPlayer2D* animation = world_.findAnimation(id);
        if (spriteComponent != nullptr || animation != nullptr) {
            std::string spriteId;
            if (animation != nullptr) {
                const auto docIt = animations_.find(animation->animation);
                if (docIt == animations_.end()) {
                    return std::unexpected(detail::makeError(
                        "unknown-animation", "animation reference cannot be resolved",
                        nlohmann::json{{"entity", id}, {"animation", animation->animation}}));
                }
                const AnimationDocument& doc = docIt->second;
                if (doc.frames.empty()) {
                    return std::unexpected(detail::makeError("invalid-value",
                                                             "animation document has no frames",
                                                             nlohmann::json{{"entity", id}}));
                }
                const std::size_t index =
                    animation->frameIndex < doc.frames.size() ? animation->frameIndex : 0;
                spriteId = doc.frames[index].sprite;
            } else if (spriteComponent != nullptr) {
                spriteId = spriteComponent->sprite;
            }
            const auto spriteIt = sprites_.find(spriteId);
            if (spriteIt == sprites_.end()) {
                return std::unexpected(
                    detail::makeError("unknown-sprite", "sprite reference cannot be resolved",
                                      nlohmann::json{{"entity", id}, {"sprite", spriteId}}));
            }
            const SpriteDocument& sprite = spriteIt->second;
            SnapshotItem item;
            item.entityId = id;
            item.key = world_.entityKey(id);
            item.world = world;
            item.rotationTurns = rotation;
            item.kind = SnapshotItemKind::Sprite;
            item.spriteId = spriteId;
            item.source = sprite.source;
            item.hasSource = true;
            item.pivot = sprite.pivot;
            item.pixelsPerUnit = sprite.pixelsPerUnit;
            if (spriteComponent != nullptr) {
                item.quad.color = spriteComponent->color;
                item.quad.material = spriteComponent->material;
                item.quad.blend = spriteComponent->blend;
                item.quad.layer = spriteComponent->layer;
                item.quad.order = spriteComponent->order;
                item.quad.ySort = spriteComponent->ySort;
            }
            if (auto pushed = pushItem(std::move(item)); !pushed) {
                return std::unexpected(pushed.error());
            }
        }

        if (const Tilemap2D* tilemap = world_.findTilemap(id)) {
            for (std::uint32_t row = 0; row < tilemap->height; ++row) {
                for (std::uint32_t col = 0; col < tilemap->width; ++col) {
                    const std::size_t index = static_cast<std::size_t>(row) * tilemap->width + col;
                    if (index >= tilemap->tiles.size()) continue;
                    const std::uint32_t tile = tilemap->tiles[index];
                    const std::uint32_t tileId = tile & kTileIdMask;
                    if (tileId == 0) continue;
                    if (tileId > tilemap->tileSprites.size()) {
                        return std::unexpected(detail::makeError(
                            "invalid-value", "tilemap tile id has no tile_sprites entry",
                            nlohmann::json{{"entity", id}, {"tile", tile}}));
                    }
                    const std::string& spriteId = tilemap->tileSprites[tileId - 1];
                    const auto spriteIt = sprites_.find(spriteId);
                    if (spriteIt == sprites_.end()) {
                        return std::unexpected(detail::makeError(
                            "unknown-sprite", "tilemap tile sprite reference cannot be resolved",
                            nlohmann::json{{"entity", id}, {"sprite", spriteId}}));
                    }
                    auto offsetX =
                        fixedMul(tilemap->tileSize.x,
                                 fixedRaw(static_cast<std::int32_t>(col * core::Fixed::kOne)),
                                 "snapshot.tile");
                    auto offsetY =
                        fixedMul(tilemap->tileSize.y,
                                 fixedRaw(static_cast<std::int32_t>(row * core::Fixed::kOne)),
                                 "snapshot.tile");
                    if (!offsetX || !offsetY) {
                        return std::unexpected(detail::makeError("runtime-overflow",
                                                                 "tilemap tile offset overflow",
                                                                 nlohmann::json{{"entity", id}}));
                    }
                    auto tileWorld =
                        composeMat2x3(world, translationMatrix(Vec2Fixed{*offsetX, *offsetY}));
                    if (!tileWorld) return std::unexpected(tileWorld.error());
                    const SpriteDocument& sprite = spriteIt->second;
                    SnapshotItem item;
                    item.entityId = id;
                    item.key = world_.entityKey(id);
                    item.world = *tileWorld;
                    item.rotationTurns = rotation;
                    item.kind = SnapshotItemKind::Sprite;
                    item.spriteId = spriteId;
                    item.source = sprite.source;
                    item.hasSource = true;
                    item.pivot = Vec2Fixed{};
                    item.pixelsPerUnit = sprite.pixelsPerUnit;
                    item.flipX = (tile & kTileFlipX) != 0;
                    item.flipY = (tile & kTileFlipY) != 0;
                    item.quad.size = tilemap->tileSize;
                    item.quad.layer = tilemap->layer;
                    item.quad.order = tilemap->order;
                    item.quad.ySort = tilemap->ySort;
                    if (auto pushed = pushItem(std::move(item)); !pushed) {
                        return std::unexpected(pushed.error());
                    }
                }
            }
        }

        if (const ParticleEmitter2D* emitter = world_.findParticleEmitter(id)) {
            const auto stateIt = emitterStates_.find(id);
            if (stateIt != emitterStates_.end()) {
                const auto lerpFixed = [](core::Fixed from, core::Fixed to, std::uint32_t age,
                                          std::uint32_t lifetime) -> core::Fixed {
                    if (lifetime == 0) return to;
                    const std::int64_t delta =
                        static_cast<std::int64_t>(to.backing()) - from.backing();
                    const std::int64_t value =
                        from.backing() + delta * static_cast<std::int64_t>(age) /
                                             static_cast<std::int64_t>(lifetime);
                    return fixedRaw(static_cast<std::int32_t>(value));
                };
                const auto lerpColor = [](std::uint8_t from, std::uint8_t to, std::uint32_t age,
                                          std::uint32_t lifetime) -> std::uint8_t {
                    if (lifetime == 0) return to;
                    const std::int64_t delta = static_cast<std::int64_t>(to) - from;
                    return static_cast<std::uint8_t>(from +
                                                     delta * static_cast<std::int64_t>(age) /
                                                         static_cast<std::int64_t>(lifetime));
                };
                for (const Particle& particle : stateIt->second.particles) {
                    SnapshotItem item;
                    item.entityId = id;
                    item.key = world_.entityKey(id);
                    item.world = translationMatrix(particle.position);
                    item.rotationTurns = core::Fixed();
                    item.kind = SnapshotItemKind::Quad;
                    const core::Fixed size = lerpFixed(emitter->sizeStart, emitter->sizeEnd,
                                                       particle.age, particle.lifetime);
                    item.quad.size = {size, size};
                    item.quad.color =
                        ColorRGBA{lerpColor(emitter->colorStart.r, emitter->colorEnd.r,
                                            particle.age, particle.lifetime),
                                  lerpColor(emitter->colorStart.g, emitter->colorEnd.g,
                                            particle.age, particle.lifetime),
                                  lerpColor(emitter->colorStart.b, emitter->colorEnd.b,
                                            particle.age, particle.lifetime),
                                  lerpColor(emitter->colorStart.a, emitter->colorEnd.a,
                                            particle.age, particle.lifetime)};
                    item.quad.layer = emitter->layer;
                    item.quad.order = emitter->order;
                    item.quad.ySort = emitter->ySort;
                    if (auto pushed = pushItem(std::move(item)); !pushed) {
                        return std::unexpected(pushed.error());
                    }
                }
            }
        }
    }
    return out;
}

}  // namespace voyabon::runtime

// voyabon-runtime - deterministic fixed-step runtime implementation.
#include "voyabon/runtime/runtime.hpp"

#include <algorithm>
#include <map>
#include <utility>

#include "internal.hpp"

namespace voyabon::runtime {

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
    // scaled_ is always < 1e9 after consume(); convert to Q16.16 fraction.
    const std::uint64_t backing = (scaled_ * 65536ULL) / kUnitsPerTick;
    return core::Fixed::fromBacking(static_cast<std::int32_t>(backing)).value();
}

SceneRuntime::SceneRuntime(std::uint64_t seed) : rng_(seed), initialSeed_(seed) {}

std::expected<SceneRuntime, ValidationErrors> SceneRuntime::fromScene(const SceneDocument& scene,
                                                                      const PrefabLookup& lookup,
                                                                      std::uint64_t seed) {
    auto expanded = expandScene(scene, lookup);
    if (!expanded) return std::unexpected(expanded.error());

    SceneRuntime runtime(seed);
    ValidationErrors errors;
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

std::expected<void, core::ErrorRecord> SceneRuntime::setActionMap(ActionMap map) {
    actionMap_ = std::move(map);
    actionState_ = ActionState{};
    for (const auto& [name, definition] : actionMap_.actions()) {
        (void)definition;
        actionState_.entries.emplace(name, ActionStateEntry{});
    }
    return {};
}

std::expected<void, core::ErrorRecord> SceneRuntime::ensureTransformsResolved() const {
    if (!transformsDirty_) return {};
    auto resolved = resolveWorldTransforms(world_);
    if (!resolved) return std::unexpected(resolved.error());
    worldTransforms_ = std::move(*resolved);
    transformsDirty_ = false;
    return {};
}

std::expected<void, core::ErrorRecord> SceneRuntime::step(const InputFrame& input) {
    // 1. Input snapshot -> action state (edges previous/current).
    auto nextState = actionMap_.evaluate(input, &actionState_);
    if (!nextState) return std::unexpected(nextState.error());
    // 2. Tick counter advance (checked before any state commit).
    if (tickCount_ == ~std::uint64_t{0}) {
        return std::unexpected(detail::makeError("out-of-range", "tick counter overflow",
                                                 nlohmann::json{{"field", "tick"}}));
    }
    const ActionState previousState = actionState_;
    const std::uint64_t previousTick = tickCount_;
    actionState_ = std::move(*nextState);
    ++tickCount_;
    // 3. Transform resolution if dirty (M8b.0 has no gameplay systems yet).
    // A failed tick leaves action/tick state unchanged (atomic error recovery).
    if (auto resolved = ensureTransformsResolved(); !resolved) {
        actionState_ = previousState;
        tickCount_ = previousTick;
        return std::unexpected(resolved.error());
    }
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
    std::string bytes = "voyabon-runtime-state/1\n";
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
    }
    bytes += "actions=" + std::to_string(actionState_.entries.size()) + "\n";
    for (const auto& [name, entry] : actionState_.entries) {
        bytes += "action " + name + " " + std::to_string(entry.previous.backing()) + " " +
                 std::to_string(entry.current.backing()) + "\n";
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
    const std::vector<EntityId> drawables = world_.entitiesWithQuad();
    out.items.reserve(drawables.size());
    for (const EntityId id : drawables) {
        const Quad2D* quad = world_.findQuad(id);
        if (quad == nullptr) continue;
        SnapshotItem item;
        item.entityId = id;
        item.key = world_.entityKey(id);
        item.world = id < worldTransforms_.size() ? worldTransforms_[id] : Mat2x3Fixed{};
        const Transform2D* transform = world_.findTransform(id);
        item.rotationTurns =
            transform != nullptr ? normalizeTurns(transform->rotation) : core::Fixed();
        item.quad = *quad;
        out.items.push_back(std::move(item));
    }
    return out;
}

}  // namespace voyabon::runtime

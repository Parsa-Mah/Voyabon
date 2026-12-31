// voyabon-runtime - entity/component world implementation.
#include "voyabon/runtime/entity.hpp"

#include <algorithm>
#include <utility>

#include "internal.hpp"

namespace voyabon::runtime {

namespace {

bool withinCoordinateBound(core::Fixed value) {
    const std::int64_t backing = value.backing();
    return backing >= -kMaxCoordinateBacking && backing <= kMaxCoordinateBacking;
}

}  // namespace

std::expected<EntityId, core::ErrorRecord> World::spawn() {
    if (alive_.size() >= kMaxEntities) {
        return std::unexpected(
            detail::makeError("out-of-range", "entity count exceeds the runtime maximum",
                              nlohmann::json{{"limit", kMaxEntities}, {"field", "entities"}}));
    }
    if (nextId_ > kMaxEntityId) {
        return std::unexpected(detail::makeError(
            "out-of-range", "entity id space is exhausted (ids are never recycled)",
            nlohmann::json{{"limit", kMaxEntityId}, {"field", "entity"}}));
    }
    const EntityId id = nextId_;
    ++nextId_;
    if (parents_.size() < nextId_) parents_.resize(nextId_, 0);
    if (children_.size() < nextId_) children_.resize(nextId_);
    if (keys_.size() < nextId_) keys_.resize(nextId_);
    alive_.push_back(id);
    return id;
}

void World::detachFromParent(EntityId id) {
    if (id >= parents_.size()) return;
    const EntityId oldParent = parents_[id];
    if (oldParent != kInvalidEntityId && oldParent < children_.size()) {
        auto& siblings = children_[oldParent];
        siblings.erase(std::remove(siblings.begin(), siblings.end(), id), siblings.end());
    }
    parents_[id] = kInvalidEntityId;
}

bool World::despawn(EntityId id) {
    if (!alive(id)) return false;
    detachFromParent(id);
    if (id < children_.size()) {
        for (const EntityId child : children_[id]) {
            if (child < parents_.size()) parents_[child] = kInvalidEntityId;
        }
        children_[id].clear();
    }
    transforms_.remove(id);
    quads_.remove(id);
    colliders_.remove(id);
    bodies_.remove(id);
    sprites_.remove(id);
    animations_.remove(id);
    tilemaps_.remove(id);
    emitters_.remove(id);
    audioSources_.remove(id);
    if (id < keys_.size()) keys_[id].clear();
    auto it = std::lower_bound(alive_.begin(), alive_.end(), id);
    if (it != alive_.end() && *it == id) alive_.erase(it);
    return true;
}

bool World::alive(EntityId id) const {
    return id != kInvalidEntityId && std::binary_search(alive_.begin(), alive_.end(), id);
}

std::expected<void, core::ErrorRecord> World::setEntityKey(EntityId id, std::string key) {
    if (!alive(id)) {
        return std::unexpected(detail::makeError("unknown-entity",
                                                 "cannot set key on an entity that is not alive",
                                                 nlohmann::json{{"entity", id}}));
    }
    if (key.size() > kMaxEntityKeyBytes) {
        return std::unexpected(
            detail::makeError("out-of-range", "entity key exceeds the maximum length",
                              nlohmann::json{{"field", "key"}, {"limit", kMaxEntityKeyBytes}}));
    }
    for (const char c : key) {
        const unsigned char byte = static_cast<unsigned char>(c);
        if (byte < 0x21 || byte > 0x7E) {
            return std::unexpected(detail::makeError(
                "invalid-value", "entity key must be visible ASCII without whitespace",
                nlohmann::json{{"field", "key"}}));
        }
    }
    keys_[id] = std::move(key);
    return {};
}

const std::string& World::entityKey(EntityId id) const {
    static const std::string empty;
    if (!alive(id) || id >= keys_.size()) return empty;
    return keys_[id];
}

std::expected<void, core::ErrorRecord> World::setParent(EntityId child, EntityId parent) {
    if (!alive(child)) {
        return std::unexpected(detail::makeError("unknown-entity",
                                                 "cannot parent an entity that is not alive",
                                                 nlohmann::json{{"entity", child}}));
    }
    if (parent != kInvalidEntityId && !alive(parent)) {
        return std::unexpected(
            detail::makeError("unknown-parent", "parent entity is not alive",
                              nlohmann::json{{"entity", child}, {"parent", parent}}));
    }
    if (parent == child) {
        return std::unexpected(detail::makeError("parent-cycle",
                                                 "an entity cannot be its own parent",
                                                 nlohmann::json{{"entity", child}}));
    }

    // Reject cycles and compute the ancestor depth of the proposed parent.
    std::int32_t ancestorDepth = 0;
    EntityId cursor = parent;
    while (cursor != kInvalidEntityId) {
        if (cursor == child) {
            return std::unexpected(
                detail::makeError("parent-cycle", "setting this parent would create a cycle",
                                  nlohmann::json{{"entity", child}, {"parent", parent}}));
        }
        cursor = this->parent(cursor);
        ++ancestorDepth;
        if (cursor == kInvalidEntityId) break;
    }

    // Subtree height below child (edges), plus ancestor depth + 1, must fit.
    std::int32_t subtreeHeight = 0;
    std::vector<std::pair<EntityId, std::int32_t>> stack;
    if (child < children_.size()) {
        for (const EntityId kid : children_[child])
            stack.push_back({kid, 1});
    }
    while (!stack.empty()) {
        const auto [id, depth] = stack.back();
        stack.pop_back();
        subtreeHeight = std::max(subtreeHeight, depth);
        if (id < children_.size()) {
            for (const EntityId kid : children_[id])
                stack.push_back({kid, depth + 1});
        }
    }
    const std::int32_t newDepth = parent == kInvalidEntityId ? 0 : ancestorDepth;
    if (newDepth + subtreeHeight > kMaxHierarchyDepth) {
        return std::unexpected(detail::makeError(
            "out-of-range", "parent hierarchy depth exceeds the supported maximum",
            nlohmann::json{{"entity", child}, {"max_depth", kMaxHierarchyDepth}}));
    }

    detachFromParent(child);
    if (parent != kInvalidEntityId) {
        parents_[child] = parent;
        auto& siblings = children_[parent];
        const auto it = std::lower_bound(siblings.begin(), siblings.end(), child);
        siblings.insert(it, child);
    }
    return {};
}

EntityId World::parent(EntityId id) const {
    if (!alive(id) || id >= parents_.size()) return kInvalidEntityId;
    return parents_[id];
}

std::vector<EntityId> World::children(EntityId id) const {
    if (!alive(id) || id >= children_.size()) return {};
    return children_[id];
}

std::expected<void, core::ErrorRecord> World::setTransform(EntityId id, Transform2D transform) {
    if (!alive(id)) {
        return std::unexpected(detail::makeError(
            "unknown-entity", "cannot set transform on an entity that is not alive",
            nlohmann::json{{"entity", id}}));
    }
    if (!withinCoordinateBound(transform.position.x) ||
        !withinCoordinateBound(transform.position.y) || !withinCoordinateBound(transform.scale.x) ||
        !withinCoordinateBound(transform.scale.y)) {
        return std::unexpected(detail::makeError(
            "out-of-range", "transform position/scale exceeds the safe coordinate range",
            nlohmann::json{
                {"entity", id}, {"field", "transform"}, {"limit", kMaxCoordinateUnits}}));
    }
    transform.rotation = normalizeTurns(transform.rotation);
    transforms_.set(id, transform);
    return {};
}

bool World::hasTransform(EntityId id) const {
    return alive(id) && transforms_.has(id);
}

const Transform2D* World::findTransform(EntityId id) const {
    if (!alive(id)) return nullptr;
    return transforms_.get(id);
}

bool World::removeTransform(EntityId id) {
    return alive(id) && transforms_.remove(id);
}

std::vector<EntityId> World::entitiesWithTransform() const {
    std::vector<EntityId> result = transforms_.dense();
    std::sort(result.begin(), result.end());
    return result;
}

std::expected<void, core::ErrorRecord> World::setQuad(EntityId id, Quad2D quad) {
    if (!alive(id)) {
        return std::unexpected(detail::makeError("unknown-entity",
                                                 "cannot set quad on an entity that is not alive",
                                                 nlohmann::json{{"entity", id}}));
    }
    if (quad.size.x.backing() <= 0 || quad.size.y.backing() <= 0 ||
        quad.size.x.backing() > kMaxCoordinateBacking ||
        quad.size.y.backing() > kMaxCoordinateBacking) {
        return std::unexpected(detail::makeError(
            "out-of-range", "quad size must be positive and within the safe coordinate range",
            nlohmann::json{
                {"entity", id}, {"field", "quad.size"}, {"limit", kMaxCoordinateUnits}}));
    }
    quads_.set(id, quad);
    return {};
}

bool World::hasQuad(EntityId id) const {
    return alive(id) && quads_.has(id);
}

const Quad2D* World::findQuad(EntityId id) const {
    if (!alive(id)) return nullptr;
    return quads_.get(id);
}

bool World::removeQuad(EntityId id) {
    return alive(id) && quads_.remove(id);
}

std::vector<EntityId> World::entitiesWithQuad() const {
    std::vector<EntityId> result = quads_.dense();
    std::sort(result.begin(), result.end());
    return result;
}

namespace {

template <typename T>
std::expected<void, core::ErrorRecord>
setValidatedComponent(detail::SparseSet<T>& pool, const std::vector<EntityId>& alive, EntityId id,
                      T value, const std::string& field,
                      std::optional<core::ErrorRecord> (*validate)(const T&, const std::string&)) {
    if (!std::binary_search(alive.begin(), alive.end(), id)) {
        return std::unexpected(detail::makeError(
            "unknown-entity", "cannot set component on an entity that is not alive",
            nlohmann::json{{"entity", id}, {"field", field}}));
    }
    if (auto error = validate(value, field)) return std::unexpected(std::move(*error));
    pool.set(id, std::move(value));
    return {};
}

}  // namespace

#define VOYABON_WORLD_COMPONENT_ACCESSORS(Type, Pool, Setter, Has, Find, Remove, With, Validator,  \
                                          FieldName)                                               \
    std::expected<void, core::ErrorRecord> World::Setter(EntityId id, Type value) {                \
        return setValidatedComponent(Pool##_, alive_, id, std::move(value), FieldName, Validator); \
    }                                                                                              \
    bool World::Has(EntityId id) const {                                                           \
        return alive(id) && Pool##_.has(id);                                                       \
    }                                                                                              \
    const Type* World::Find(EntityId id) const {                                                   \
        if (!alive(id)) return nullptr;                                                            \
        return Pool##_.get(id);                                                                    \
    }                                                                                              \
    bool World::Remove(EntityId id) {                                                              \
        return alive(id) && Pool##_.remove(id);                                                    \
    }                                                                                              \
    std::vector<EntityId> World::With() const {                                                    \
        std::vector<EntityId> result = Pool##_.dense();                                            \
        std::sort(result.begin(), result.end());                                                   \
        return result;                                                                             \
    }

VOYABON_WORLD_COMPONENT_ACCESSORS(Collider2D, colliders, setCollider, hasCollider, findCollider,
                                  removeCollider, entitiesWithCollider, validateCollider2D,
                                  "collider")
VOYABON_WORLD_COMPONENT_ACCESSORS(RigidBody2D, bodies, setBody, hasBody, findBody, removeBody,
                                  entitiesWithBody, validateRigidBody2D, "body")
VOYABON_WORLD_COMPONENT_ACCESSORS(Sprite2D, sprites, setSprite, hasSprite, findSprite, removeSprite,
                                  entitiesWithSprite, validateSprite2D, "sprite")
VOYABON_WORLD_COMPONENT_ACCESSORS(AnimationPlayer2D, animations, setAnimation, hasAnimation,
                                  findAnimation, removeAnimation, entitiesWithAnimation,
                                  validateAnimationPlayer2D, "animation")
VOYABON_WORLD_COMPONENT_ACCESSORS(Tilemap2D, tilemaps, setTilemap, hasTilemap, findTilemap,
                                  removeTilemap, entitiesWithTilemap, validateTilemap2D, "tilemap")
VOYABON_WORLD_COMPONENT_ACCESSORS(ParticleEmitter2D, emitters, setParticleEmitter,
                                  hasParticleEmitter, findParticleEmitter, removeParticleEmitter,
                                  entitiesWithParticleEmitter, validateParticleEmitter2D,
                                  "particles")
VOYABON_WORLD_COMPONENT_ACCESSORS(AudioSource2D, audioSources, setAudioSource, hasAudioSource,
                                  findAudioSource, removeAudioSource, entitiesWithAudioSource,
                                  validateAudioSource2D, "audio_source")

#undef VOYABON_WORLD_COMPONENT_ACCESSORS

AnimationPlayer2D* World::mutableAnimation(EntityId id) {
    if (!alive(id)) return nullptr;
    return animations_.get(id);
}

}  // namespace voyabon::runtime

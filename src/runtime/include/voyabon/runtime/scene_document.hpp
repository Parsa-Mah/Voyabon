// voyabon-runtime - scene/prefab format 1 models with canonical JSON and
// prefab instantiation/overrides.
//
// Document paths follow the Phase 8b lock: scenes/<id>.json, prefabs/<id>.json
// (file IO / typed API wiring lands in M8b.2). Load/save here are library-level
// JSON model operations and never touch the filesystem.
//
// Format 1 summary:
//   scene:  { entities: [...], format_version: 1, id, name, prefab_instances?: [...] }
//   prefab: { entities: [...], format_version: 1, id, name }
// Entities have required safe `id`, optional `name` (omitted when == id),
// optional `parent` (same-document entity id), and optional `components`
// (`transform`, `quad`; unknown components/fields are errors).
// Numeric component fields are decimal strings parsed with core::Fixed; JSON
// floating-point numbers are rejected. Canonical output sorts entities by id,
// prefab instances by id, overrides by (entity, path), omits default-valued
// optional fields, uses 2-space indent + trailing newline.
// Prefabs are single-root and non-nested in format 1; `prefab_instances` in a
// prefab is rejected with `unsupported-nested-prefab`. Override paths are
// JSON-Pointer-like strings into existing component fields
// (e.g. `/transform/position/x`, `/quad/color`).
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/error_record.hpp"
#include "voyabon/runtime/asset_documents.hpp"
#include "voyabon/runtime/entity.hpp"
#include "voyabon/runtime/fixed_math.hpp"
#include "voyabon/runtime/transform.hpp"

namespace voyabon::runtime {

inline constexpr std::int32_t kSceneFormatVersion = 1;
inline constexpr std::size_t kMaxDocumentEntities = 4096;
inline constexpr std::size_t kMaxPrefabInstances = 1024;
inline constexpr std::size_t kMaxOverridesPerInstance = 4096;
inline constexpr std::size_t kMaxDocumentIdLength = 64;
inline constexpr std::size_t kMaxDisplayNameBytes = 256;

using ValidationErrors = std::vector<core::ErrorRecord>;

struct SceneEntity {
    std::string id;
    /// Display name; empty or equal to id canonicalizes as omitted (display name = id).
    std::string name;
    /// Parent entity id within the same document (empty = root).
    std::string parent;
    std::optional<Transform2D> transform;
    std::optional<Quad2D> quad;
    std::optional<Collider2D> collider;
    std::optional<RigidBody2D> body;
    std::optional<Sprite2D> sprite;
    std::optional<AnimationPlayer2D> animation;
    std::optional<Tilemap2D> tilemap;
    std::optional<ParticleEmitter2D> particles;
    std::optional<AudioSource2D> audioSource;

    bool operator==(const SceneEntity&) const = default;
};

struct PrefabOverride {
    std::string entity;
    std::string path;
    nlohmann::json value;

    bool operator==(const PrefabOverride&) const = default;
};

struct PrefabInstance {
    std::string id;
    std::string prefab;
    /// Scene-owned entity id that becomes parent of the prefab root (empty = root).
    std::string parent;
    std::vector<PrefabOverride> overrides;

    bool operator==(const PrefabInstance&) const = default;
};

struct SceneDocument {
    std::int32_t formatVersion = kSceneFormatVersion;
    std::string id;
    std::string name;
    std::vector<SceneEntity> entities;
    std::vector<PrefabInstance> prefabInstances;

    nlohmann::json toJSON() const;
    /// Canonical text: sorted arrays, 2-space indent, trailing newline.
    std::string dump() const;
    static std::expected<SceneDocument, ValidationErrors> fromJSON(const nlohmann::json& json);

    bool operator==(const SceneDocument&) const = default;
};

struct PrefabDocument {
    std::int32_t formatVersion = kSceneFormatVersion;
    std::string id;
    std::string name;
    std::vector<SceneEntity> entities;

    nlohmann::json toJSON() const;
    std::string dump() const;
    static std::expected<PrefabDocument, ValidationErrors> fromJSON(const nlohmann::json& json);

    bool operator==(const PrefabDocument&) const = default;
};

/// Prefab document lookup callback (M8b.0 resolves in memory; M8b.2 wires project IO).
using PrefabLookup = std::function<const PrefabDocument*(const std::string& id)>;

/// Validate scene structure plus prefab references and override targets/paths.
std::expected<void, ValidationErrors> validateSceneReferences(const SceneDocument& scene,
                                                              const PrefabLookup& lookup);

/// Validate scene (and expanded prefab-instance) sprite/animation/tilemap asset
/// references against typed asset document lookups (reference guard; project
/// IO wiring lands in M8b.2). `prefabs` resolves prefab instances; scenes
/// without instances may omit it.
std::expected<void, ValidationErrors>
validateSceneAssetReferences(const SceneDocument& scene, const SpriteLookup& sprites,
                             const AnimationLookup& animations, const PrefabLookup& prefabs = {});

struct ExpandedEntity {
    /// Stable key: document entity id, or `instanceId/prefabEntityId` for prefabs.
    std::string key;
    std::string parentKey;
    std::optional<Transform2D> transform;
    std::optional<Quad2D> quad;
    std::optional<Collider2D> collider;
    std::optional<RigidBody2D> body;
    std::optional<Sprite2D> sprite;
    std::optional<AnimationPlayer2D> animation;
    std::optional<Tilemap2D> tilemap;
    std::optional<ParticleEmitter2D> particles;
    std::optional<AudioSource2D> audioSource;

    bool operator==(const ExpandedEntity&) const = default;
};

struct ExpandedScene {
    /// Canonical expansion order: scene-owned entities sorted by id, then
    /// prefab instances sorted by id with each prefab's entities sorted by id.
    std::vector<ExpandedEntity> entities;
};

/// Validate references and expand prefab instances/overrides in canonical order.
std::expected<ExpandedScene, ValidationErrors> expandScene(const SceneDocument& scene,
                                                           const PrefabLookup& lookup);

}  // namespace voyabon::runtime

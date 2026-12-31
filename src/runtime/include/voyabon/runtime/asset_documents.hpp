// voyabon-runtime - typed 2D asset documents (M8b.1, format 1).
//
// Document paths follow the Phase 8b lock: sprites/<id>.json,
// atlases/<id>.json, animations/<id>.json. These are library-level model
// operations (parse/dump/validate/deterministic atlas packing); project IO,
// typed API wiring, package/seal copy, and cache writes land in M8b.2.
//
// Canonical output: 2-space indent + trailing newline, fixed-point numeric
// fields as decimal strings (JSON floating-point numbers are rejected),
// atlas sprite lists sorted by id. Animation frame order is significant.
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/runtime/components.hpp"
#include "voyabon/runtime/fixed_math.hpp"

namespace voyabon::runtime {

inline constexpr std::int32_t kAssetFormatVersion = 1;
inline constexpr std::uint32_t kMaxPixelDimension = 16384;
inline constexpr std::uint32_t kMaxPixelCoordinate = 65536;
inline constexpr std::size_t kMaxAtlasSprites = 1024;
inline constexpr std::uint32_t kMaxAtlasPages = 64;
inline constexpr std::uint32_t kMaxAtlasPadding = 64;
inline constexpr std::size_t kMaxAnimationFrames = 256;
inline constexpr std::uint32_t kMaxFrameDurationTicks = 65535;

using AssetValidationErrors = std::vector<core::ErrorRecord>;

struct SpriteDocument {
    std::int32_t formatVersion = kAssetFormatVersion;
    std::string id;
    std::string name;
    /// Project asset id (assets/<kind>/<id>.<ext> metadata id) for the image.
    std::string image;
    /// Source pixel rectangle inside the image.
    PixelRect source;
    /// Normalized pivot in [0, 1] on each axis (default 0.5, 0.5).
    Vec2Fixed pivot;
    /// Pixels per world unit, in (0, 1024].
    core::Fixed pixelsPerUnit;

    SpriteDocument();

    nlohmann::json toJSON() const;
    std::string dump() const;
    static std::expected<SpriteDocument, AssetValidationErrors>
    fromJSON(const nlohmann::json& json);

    bool operator==(const SpriteDocument&) const = default;
};

struct AtlasDocument {
    std::int32_t formatVersion = kAssetFormatVersion;
    std::string id;
    std::string name;
    std::uint32_t pageWidth = 1024;
    std::uint32_t pageHeight = 1024;
    std::uint32_t maxPages = 8;
    std::uint32_t padding = 2;
    std::uint32_t extrusion = 1;
    /// Sprite ids packed by this atlas; canonical order is sorted by id.
    std::vector<std::string> sprites;

    nlohmann::json toJSON() const;
    std::string dump() const;
    static std::expected<AtlasDocument, AssetValidationErrors> fromJSON(const nlohmann::json& json);

    bool operator==(const AtlasDocument&) const = default;
};

using SpriteLookup = std::function<const SpriteDocument*(const std::string& id)>;

struct PackedAtlasRegion {
    std::string sprite;
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    bool operator==(const PackedAtlasRegion&) const = default;
};

struct PackedAtlasPage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<PackedAtlasRegion> regions;

    bool operator==(const PackedAtlasPage&) const = default;
};

struct PackedAtlas {
    /// Pack pages in deterministic creation order; regions sorted by sprite id.
    /// The content hash covers the atlas id, page size, padding, extrusion,
    /// and packed pages; `toJSON()` emits format_version 1 (cache reader/version
    /// rejection lands with M8b.2 cache materialization).
    std::vector<PackedAtlasPage> pages;
    std::uint64_t contentHash = 0;

    nlohmann::json toJSON() const;
    std::string dump() const;

    bool operator==(const PackedAtlas&) const = default;
};

/// Validate atlas structure and resolve sprite references (via callback).
std::expected<void, AssetValidationErrors> validateAtlasReferences(const AtlasDocument& atlas,
                                                                   const SpriteLookup& lookup);

/// Deterministic shelf packing (first-fit decreasing height with full tie
/// breaks). The result is independent of the input sprite list order once the
/// atlas document is parsed/canonicalized. Pure function: no filesystem IO.
std::expected<PackedAtlas, AssetValidationErrors> packAtlas(const AtlasDocument& atlas,
                                                            const SpriteLookup& lookup);

/// Deterministic relative cache path for the packed atlas metadata:
/// `assets/.cache/atlases/<atlas-id>/<content-hash>.json` (Git-ignored,
/// derived; M8b.2 writes/loads it). Returns an empty string when `atlas.id`
/// is not a safe file id.
std::string atlasCachePath(const AtlasDocument& atlas, const PackedAtlas& packed);
inline constexpr const char* kAtlasCacheDirectory = "assets/.cache/atlases";

enum class AnimationLoopMode : std::uint8_t { Once = 0, Loop = 1, PingPong = 2 };

struct AnimationFrame {
    std::string sprite;
    std::uint32_t durationTicks = 1;
    /// Optional event marker name (safe id); fired when the frame is entered.
    std::string event;

    bool operator==(const AnimationFrame&) const = default;
};

struct AnimationDocument {
    std::int32_t formatVersion = kAssetFormatVersion;
    std::string id;
    std::string name;
    std::vector<AnimationFrame> frames;
    AnimationLoopMode loop = AnimationLoopMode::Once;

    nlohmann::json toJSON() const;
    std::string dump() const;
    static std::expected<AnimationDocument, AssetValidationErrors>
    fromJSON(const nlohmann::json& json);

    bool operator==(const AnimationDocument&) const = default;
};

using AnimationLookup = std::function<const AnimationDocument*(const std::string& id)>;

/// Validate an animation document's sprite frame references (via callback).
std::expected<void, AssetValidationErrors>
validateAnimationReferences(const AnimationDocument& animation, const SpriteLookup& lookup);

}  // namespace voyabon::runtime

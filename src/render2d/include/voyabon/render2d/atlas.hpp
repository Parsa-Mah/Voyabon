// voyabon-render2d - atlas metadata.
//
// M8.1 defines the deterministic metadata the renderer needs: page size,
// source rectangle, pivot, trim, pixels-per-unit, and nine-slice insets. The
// asset pipeline owns packing; the renderer never packs or mutates atlases at
// runtime.
#pragma once

#include <compare>
#include <cstdint>
#include <optional>
#include <vector>

#include "voyabon/render2d/types.hpp"

namespace voyabon::render2d {

struct AtlasPageId {
    std::uint32_t id = 0;

    constexpr bool valid() const { return id != 0; }
    friend constexpr bool operator==(AtlasPageId, AtlasPageId) = default;
    friend constexpr auto operator<=>(AtlasPageId, AtlasPageId) = default;
};

struct AtlasRegionId {
    std::uint32_t id = 0;

    constexpr bool valid() const { return id != 0; }
    friend constexpr bool operator==(AtlasRegionId, AtlasRegionId) = default;
    friend constexpr auto operator<=>(AtlasRegionId, AtlasRegionId) = default;
};

inline constexpr AtlasPageId kNoAtlasPage{};
inline constexpr AtlasRegionId kNoAtlasRegion{};

/// Nine-slice insets in source pixels. A zeroed slice means "not nine-slice".
struct NineSlice {
    std::uint32_t left = 0;
    std::uint32_t top = 0;
    std::uint32_t right = 0;
    std::uint32_t bottom = 0;

    constexpr bool empty() const { return left == 0 && top == 0 && right == 0 && bottom == 0; }

    constexpr bool validFor(std::uint32_t width, std::uint32_t height) const {
        return static_cast<std::uint64_t>(left) + static_cast<std::uint64_t>(right) <= width &&
               static_cast<std::uint64_t>(top) + static_cast<std::uint64_t>(bottom) <= height;
    }
};

struct AtlasPage {
    TextureHandle texture;
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    constexpr bool valid() const { return width > 0 && height > 0; }
};

struct AtlasRegion {
    AtlasPageId page;
    /// Source rectangle inside the page, in pixels.
    Rect source;
    /// Normalized pivot within the source rectangle.
    Vec2 pivot{0.5f, 0.5f};
    /// When true, `trim` is the opaque sub-rectangle inside `source`.
    bool trimmed = false;
    Rect trim;
    /// Pixels per world unit for this sprite (1.0 for pixel art at 1:1).
    Vec2 pixelsPerUnit{1.0f, 1.0f};
    NineSlice nineSlice;

    bool valid(const AtlasPage& page) const;
};

/// Deterministic metadata collection. Ids are 1-based indexes into `pages` /
/// `regions`; callers add pages and regions in a stable order.
struct Atlas {
    std::vector<AtlasPage> pages;
    std::vector<AtlasRegion> regions;

    bool valid() const;

    const AtlasPage* page(AtlasPageId id) const;
    const AtlasRegion* region(AtlasRegionId id) const;

    /// Normalized UV rect for a region, optionally inset by texels to avoid
    /// bleeding from neighboring atlas entries. The default is half a texel.
    Rect uvRect(AtlasRegionId id, float insetTexels = 0.5f) const;

    std::optional<AtlasPageId> addPage(AtlasPage page);
    std::optional<AtlasRegionId> addRegion(AtlasRegion region);
};

}  // namespace voyabon::render2d

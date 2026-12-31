// voyabon-runtime-render2d - read-only snapshot -> render2d DrawList bridge.
//
// This is the only runtime-side conversion to floating point; it never feeds
// values back into deterministic state. Unrotated quads become QuadDraw rects.
// QuadDraw is axis-aligned, so rotated snapshot items are skipped in M8b.0
// (rotation remains available in the snapshot for future sprite draws).
#pragma once

#include <functional>
#include <optional>
#include <string>

#include "voyabon/render2d/camera.hpp"
#include "voyabon/render2d/draw_list.hpp"
#include "voyabon/runtime/snapshot.hpp"

namespace voyabon::runtime {

/// Presentation-only texture metadata resolved by the adapter for a sprite id.
struct SpriteTextureInfo {
    render2d::TextureHandle texture;
    float textureWidth = 0.0f;
    float textureHeight = 0.0f;
    float sourceInset = 0.0f;
};

using SpriteResolver = std::function<std::optional<SpriteTextureInfo>(const std::string& spriteId)>;

/// Clear `out`, set its camera, and append quad snapshot items in snapshot
/// order (M8b.0 behavior; sprite items are skipped).
void buildDrawList(const SceneSnapshot& snapshot, const render2d::Camera2D& camera,
                   render2d::DrawList& out);

/// Extended M8b.1 bridge: quad items plus sprite/tile/animation items resolved
/// through `resolver`. Sprite destination size comes from source pixels /
/// pixels_per_unit scaled by the fixed-point world matrix (or explicit
/// quad.size for tilemap cells, anchored top-left); destination rotation is
/// derived at the float presentation boundary only. M8b.1 limits: tile flip
/// flags are snapshot-only and negative-scale sprite transforms are not
/// mirrored (`render2d::SpriteDraw` has no flip/mirror field yet).
void buildDrawList(const SceneSnapshot& snapshot, const render2d::Camera2D& camera,
                   const SpriteResolver& resolver, render2d::DrawList& out);

}  // namespace voyabon::runtime

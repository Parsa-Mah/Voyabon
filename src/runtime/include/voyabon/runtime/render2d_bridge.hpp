// voyabon-runtime-render2d - read-only snapshot -> render2d DrawList bridge.
//
// This is the only runtime-side conversion to floating point; it never feeds
// values back into deterministic state. Unrotated quads become QuadDraw rects.
// QuadDraw is axis-aligned, so rotated snapshot items are skipped in M8b.0
// (rotation remains available in the snapshot for future sprite draws).
#pragma once

#include "voyabon/render2d/camera.hpp"
#include "voyabon/render2d/draw_list.hpp"
#include "voyabon/runtime/snapshot.hpp"

namespace voyabon::runtime {

/// Clear `out`, set its camera, and append drawable quads in snapshot order.
void buildDrawList(const SceneSnapshot& snapshot, const render2d::Camera2D& camera,
                   render2d::DrawList& out);

}  // namespace voyabon::runtime

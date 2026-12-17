// voyabon-render2d - 2D camera.
//
// The camera maps world units to the virtual-resolution target (for example
// 480x270). The final composite performs integer scaling, letterboxing, and the
// nearest upscale; this class deliberately knows nothing about the swapchain.
#pragma once

#include "voyabon/render2d/types.hpp"

namespace voyabon::render2d {

struct Camera2D {
    /// World point shown at the center of the viewport.
    Vec2 position{0.0f, 0.0f};
    /// Virtual target size in pixels (the low-resolution scene target).
    Vec2 viewport{480.0f, 270.0f};
    /// Virtual pixels per world unit. 1.0 means one world unit per pixel.
    float zoom = 1.0f;
    /// Radians; positive rotates the camera clockwise on screen (y grows down).
    float rotation = 0.0f;
    /// Snap the camera translation to the virtual pixel grid.
    bool pixelPerfect = false;

    bool valid() const;
    Vec2 snappedPosition() const;
    /// Rounds a virtual-screen point to whole virtual pixels in pixel-perfect
    /// mode; returns it unchanged otherwise.
    Vec2 snapScreen(Vec2 point) const;

    /// World -> virtual-screen pixels.
    Mat3 viewMatrix() const;
    Mat3 inverseViewMatrix() const;
    Vec2 worldToScreen(Vec2 world) const;
    Vec2 screenToWorld(Vec2 screen) const;

    /// AABB of the visible world region (larger than the viewport when rotated).
    Rect worldBounds() const;

    /// True when the world-space AABB intersects the visible region.
    bool visible(const Rect& worldAabb, float margin = 0.0f) const;
};

}  // namespace voyabon::render2d

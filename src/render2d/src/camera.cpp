#include "voyabon/render2d/camera.hpp"

#include <algorithm>
#include <cmath>

namespace voyabon::render2d {
namespace {

bool finiteVec(Vec2 value) {
    return std::isfinite(value.x) && std::isfinite(value.y);
}

}  // namespace

bool Camera2D::valid() const {
    return finiteVec(position) && finiteVec(viewport) && viewport.x > 0.0f && viewport.y > 0.0f &&
           std::isfinite(zoom) && zoom > 0.0f && std::isfinite(rotation);
}

Vec2 Camera2D::snappedPosition() const {
    if (!pixelPerfect || !valid()) {
        return position;
    }
    // Snapping world position to 1/zoom puts the camera translation on whole
    // virtual pixels. Rotation is not pixel-perfect; profiles that need crisp
    // pixels keep rotation at zero.
    return {std::round(position.x * zoom) / zoom, std::round(position.y * zoom) / zoom};
}

Vec2 Camera2D::snapScreen(Vec2 point) const {
    if (!pixelPerfect) {
        return point;
    }
    return {std::round(point.x), std::round(point.y)};
}

Mat3 Camera2D::viewMatrix() const {
    if (!valid()) {
        return Mat3::identity();
    }
    const Vec2 center{viewport.x * 0.5f, viewport.y * 0.5f};
    const Vec2 snapped = snappedPosition();
    return Mat3::translation(center) * Mat3::scale({zoom, zoom}) * Mat3::rotation(-rotation) *
           Mat3::translation(-snapped);
}

Mat3 Camera2D::inverseViewMatrix() const {
    return viewMatrix().inverse();
}

Vec2 Camera2D::worldToScreen(Vec2 world) const {
    return viewMatrix().transformPoint(world);
}

Vec2 Camera2D::screenToWorld(Vec2 screen) const {
    return inverseViewMatrix().transformPoint(screen);
}

Rect Camera2D::worldBounds() const {
    if (!valid()) {
        return {};
    }
    const Mat3 inverse = inverseViewMatrix();
    const Vec2 corners[4] = {
        inverse.transformPoint({0.0f, 0.0f}),
        inverse.transformPoint({viewport.x, 0.0f}),
        inverse.transformPoint({viewport.x, viewport.y}),
        inverse.transformPoint({0.0f, viewport.y}),
    };

    float minX = corners[0].x;
    float maxX = corners[0].x;
    float minY = corners[0].y;
    float maxY = corners[0].y;
    for (int index = 1; index < 4; ++index) {
        minX = std::min(minX, corners[index].x);
        maxX = std::max(maxX, corners[index].x);
        minY = std::min(minY, corners[index].y);
        maxY = std::max(maxY, corners[index].y);
    }
    return {minX, minY, maxX - minX, maxY - minY};
}

bool Camera2D::visible(const Rect& worldAabb, float margin) const {
    return valid() && worldAabb.valid() && worldBounds().intersects(worldAabb.expanded(margin));
}

}  // namespace voyabon::render2d

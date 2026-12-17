// voyabon-render2d - presentation-only 2D types.
//
// Rendering is allowed to use floats; the deterministic game state stays
// fixed-point. Nothing here is serialized or fed back into core/duel state.
#pragma once

#include <cmath>
#include <compare>
#include <cstdint>

namespace voyabon::render2d {

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

constexpr Vec2 operator+(Vec2 a, Vec2 b) {
    return {a.x + b.x, a.y + b.y};
}
constexpr Vec2 operator-(Vec2 a, Vec2 b) {
    return {a.x - b.x, a.y - b.y};
}
constexpr Vec2 operator-(Vec2 v) {
    return {-v.x, -v.y};
}
constexpr Vec2 operator*(Vec2 v, float scale) {
    return {v.x * scale, v.y * scale};
}
constexpr Vec2 operator*(float scale, Vec2 v) {
    return {v.x * scale, v.y * scale};
}
constexpr Vec2 operator/(Vec2 v, float scale) {
    return {v.x / scale, v.y / scale};
}
constexpr Vec2& operator+=(Vec2& a, Vec2 b) {
    a = a + b;
    return a;
}
constexpr Vec2& operator-=(Vec2& a, Vec2 b) {
    a = a - b;
    return a;
}

constexpr float dot(Vec2 a, Vec2 b) {
    return a.x * b.x + a.y * b.y;
}

inline float length(Vec2 v) {
    return std::sqrt(dot(v, v));
}

inline Vec2 normalized(Vec2 v) {
    const float magnitude = length(v);
    return magnitude > 0.0f ? v / magnitude : Vec2{};
}

/// Axis-aligned rectangle in world or virtual-screen pixels. `valid()` requires
/// a positive width and height; zero-sized rectangles are rejected by the
/// batcher instead of silently producing degenerate quads.
struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    constexpr float left() const { return x; }
    constexpr float top() const { return y; }
    constexpr float right() const { return x + width; }
    constexpr float bottom() const { return y + height; }
    constexpr Vec2 center() const { return {x + width * 0.5f, y + height * 0.5f}; }

    constexpr bool valid() const { return width > 0.0f && height > 0.0f; }

    /// Half-open containment: left/top inclusive, right/bottom exclusive.
    constexpr bool contains(Vec2 point) const {
        return valid() && point.x >= x && point.x < right() && point.y >= y && point.y < bottom();
    }

    /// Touching edges do not count as intersecting.
    constexpr bool intersects(const Rect& other) const {
        return valid() && other.valid() && x < other.right() && other.x < right() &&
               y < other.bottom() && other.y < bottom();
    }

    constexpr Rect expanded(float margin) const {
        if (!valid()) {
            return {};
        }
        return {x - margin, y - margin, width + margin * 2.0f, height + margin * 2.0f};
    }
};

/// RGBA8 tint. The packed layout is R in the low byte, then G, B, A, matching
/// the vertex color word uploaded to the GPU.
struct Color {
    std::uint8_t r = 255;
    std::uint8_t g = 255;
    std::uint8_t b = 255;
    std::uint8_t a = 255;

    constexpr std::uint32_t packedRGBA() const {
        return static_cast<std::uint32_t>(r) | (static_cast<std::uint32_t>(g) << 8) |
               (static_cast<std::uint32_t>(b) << 16) | (static_cast<std::uint32_t>(a) << 24);
    }

    static constexpr Color rgba(std::uint8_t red, std::uint8_t green, std::uint8_t blue,
                                std::uint8_t alpha = 255) {
        return {red, green, blue, alpha};
    }
    static constexpr Color white() { return {255, 255, 255, 255}; }
    static constexpr Color black() { return {0, 0, 0, 255}; }
    static constexpr Color transparent() { return {0, 0, 0, 0}; }
};

/// Row-major 3x3 affine matrix. 2D points are column vectors, so a transform is
/// applied as `matrix * point`; composition reads left-to-right as usual.
struct Mat3 {
    float m[3][3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};

    static constexpr Mat3 identity() { return {}; }

    static constexpr Mat3 translation(Vec2 offset) {
        Mat3 result;
        result.m[0][2] = offset.x;
        result.m[1][2] = offset.y;
        return result;
    }

    static constexpr Mat3 scale(Vec2 factor) {
        Mat3 result;
        result.m[0][0] = factor.x;
        result.m[1][1] = factor.y;
        return result;
    }

    /// Positive radians rotate clockwise on screen because world y grows down.
    static Mat3 rotation(float radians) {
        const float c = std::cos(radians);
        const float s = std::sin(radians);
        Mat3 result;
        result.m[0][0] = c;
        result.m[0][1] = -s;
        result.m[1][0] = s;
        result.m[1][1] = c;
        return result;
    }

    constexpr Mat3 operator*(const Mat3& rhs) const {
        Mat3 result;
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 3; ++col) {
                result.m[row][col] = m[row][0] * rhs.m[0][col] + m[row][1] * rhs.m[1][col] +
                                     m[row][2] * rhs.m[2][col];
            }
        }
        return result;
    }

    constexpr Vec2 transformPoint(Vec2 point) const {
        return {m[0][0] * point.x + m[0][1] * point.y + m[0][2],
                m[1][0] * point.x + m[1][1] * point.y + m[1][2]};
    }

    constexpr Vec2 transformVector(Vec2 vector) const {
        return {m[0][0] * vector.x + m[0][1] * vector.y, m[1][0] * vector.x + m[1][1] * vector.y};
    }

    /// Inverse of an affine matrix. A singular or non-finite matrix returns
    /// identity so a bad camera cannot poison a frame with NaNs.
    Mat3 inverse() const {
        const float a = m[0][0];
        const float b = m[0][1];
        const float c = m[0][2];
        const float d = m[1][0];
        const float e = m[1][1];
        const float f = m[1][2];
        const float determinant = a * e - b * d;
        if (determinant == 0.0f || !std::isfinite(determinant)) {
            return identity();
        }
        const float inverseDeterminant = 1.0f / determinant;
        Mat3 result;
        result.m[0][0] = e * inverseDeterminant;
        result.m[0][1] = -b * inverseDeterminant;
        result.m[0][2] = (b * f - e * c) * inverseDeterminant;
        result.m[1][0] = -d * inverseDeterminant;
        result.m[1][1] = a * inverseDeterminant;
        result.m[1][2] = (d * c - a * f) * inverseDeterminant;
        result.m[2][0] = 0.0f;
        result.m[2][1] = 0.0f;
        result.m[2][2] = 1.0f;
        return result;
    }

    bool isFinite() const {
        for (const auto& row : m) {
            for (float value : row) {
                if (!std::isfinite(value)) {
                    return false;
                }
            }
        }
        return true;
    }
};

/// Opaque presentation handles. Zero is always invalid; the backend maps ids to
/// its own resources without exposing SDL types through public headers.
struct TextureHandle {
    std::uint32_t id = 0;

    constexpr bool valid() const { return id != 0; }
    friend constexpr bool operator==(TextureHandle, TextureHandle) = default;
    friend constexpr auto operator<=>(TextureHandle, TextureHandle) = default;
};

struct FontHandle {
    std::uint32_t id = 0;

    constexpr bool valid() const { return id != 0; }
    friend constexpr bool operator==(FontHandle, FontHandle) = default;
    friend constexpr auto operator<=>(FontHandle, FontHandle) = default;
};

inline constexpr TextureHandle kNoTexture{};
inline constexpr FontHandle kNoFont{};

}  // namespace voyabon::render2d

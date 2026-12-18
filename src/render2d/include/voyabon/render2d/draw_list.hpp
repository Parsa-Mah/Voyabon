// voyabon-render2d - flat draw list.
//
// A DrawList is a per-frame presentation buffer, not a scene graph or ECS. The
// caller builds it from a read-only snapshot; the renderer sorts, culls, and
// batches it without writing back into game state.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "voyabon/render2d/camera.hpp"
#include "voyabon/render2d/types.hpp"

namespace voyabon::render2d {

enum class MaterialId : std::uint8_t { Unlit, Masked, Lit, Translucent };
enum class BlendMode : std::uint8_t { Alpha, Additive, Opaque };
enum class LightKind : std::uint8_t { Point, Spot, Global, Sprite, Freeform };

struct SpriteDraw {
    TextureHandle texture;
    /// Optional tangent-space normal map used by MaterialId::Lit. The normal
    /// map shares the albedo UV layout (align normal pages to albedo atlases);
    /// kNoTexture means a flat normal (0, 0, 1).
    TextureHandle normalTexture;
    /// Atlas region in texture pixels. An empty rect means the full texture.
    Rect source;
    /// Texture page size in pixels, required to normalize UVs.
    Vec2 textureSize;
    /// Extra UV inset in texels (0.5 for padded atlas entries).
    float sourceInset = 0.0f;
    /// Unrotated destination rectangle in world units.
    Rect destination;
    /// Normalized pivot inside the destination rectangle.
    Vec2 origin{0.5f, 0.5f};
    float rotation = 0.0f;
    Color tint = Color::white();
    std::uint32_t layer = 0;
    std::int32_t order = 0;
    bool ySort = false;
    MaterialId material = MaterialId::Unlit;
    BlendMode blend = BlendMode::Alpha;
};

struct QuadDraw {
    Rect rect;
    Color color = Color::white();
    std::uint32_t layer = 0;
    std::int32_t order = 0;
    bool ySort = false;
    MaterialId material = MaterialId::Unlit;
    BlendMode blend = BlendMode::Alpha;
};

struct TextDraw {
    FontHandle font;
    std::string text;
    /// Top-left of the first glyph cell in world units.
    Vec2 position;
    Color color = Color::white();
    float scale = 1.0f;
    std::uint32_t layer = 0;
    std::int32_t order = 0;
    bool ySort = false;
};

struct LightDraw {
    LightKind kind = LightKind::Point;
    Vec2 position;
    float radius = 0.0f;
    Color color = Color::white();
    float intensity = 1.0f;
    // M8.4 forward lighting supports Point and Global; Spot, Sprite, and
    // Freeform are reserved for later quality tiers and currently ignored.
};

/// Renderable item held by the draw list. Lights are kept separately because
/// they feed the light-accumulation pass, not the sprite batch stream.
struct DrawItem {
    std::variant<SpriteDraw, QuadDraw, TextDraw> draw;

    explicit DrawItem(SpriteDraw value) : draw(std::move(value)) {}
    explicit DrawItem(QuadDraw value) : draw(std::move(value)) {}
    explicit DrawItem(TextDraw value) : draw(std::move(value)) {}

    /// Variant order is the public DrawKind order.
    enum class Kind : std::uint8_t { Sprite, Quad, Text };
    Kind kind() const { return static_cast<Kind>(draw.index()); }
};

class DrawList {
public:
    /// Clears draw items and lights but preserves the camera configuration.
    void clear();
    void reserve(std::size_t count);

    void addSprite(SpriteDraw sprite);
    void addQuad(QuadDraw quad);
    void addText(TextDraw text);
    void addLight(LightDraw light);

    std::size_t size() const { return items_.size(); }
    bool empty() const { return items_.empty(); }

    const std::vector<DrawItem>& items() const { return items_; }
    const std::vector<LightDraw>& lights() const { return lights_; }

    const Camera2D& camera() const { return camera_; }
    Camera2D& camera() { return camera_; }
    void setCamera(Camera2D camera) { camera_ = camera; }

private:
    std::vector<DrawItem> items_;
    std::vector<LightDraw> lights_;
    Camera2D camera_;
};

}  // namespace voyabon::render2d

// voyabon-render2d - CPU quad batcher.
//
// The MVP batches consecutive compatible draws into one vertex/index stream.
// Compatibility means the same texture, material, and blend mode. Draw order is
// painter's order: layer, then order, then optional y-sort depth, with stable
// insertion order for ties. Texture/material/blend are batch-break keys, not
// reordering keys, so overlapping sprites keep their authored order.
//
// M8.2 adds embedded bitmap-font text: TextDraw records are culled with font
// metrics and emit glyph quads into the same textured stream.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "voyabon/render2d/camera.hpp"
#include "voyabon/render2d/draw_list.hpp"

namespace voyabon::render2d {

struct Vertex {
    float x = 0.0f;
    float y = 0.0f;
    float u = 0.0f;
    float v = 0.0f;
    std::uint32_t color = 0xFFFFFFFFu;

    friend bool operator==(const Vertex&, const Vertex&) = default;
};

struct Batch {
    TextureHandle texture;
    /// Normal map bound to the second sampler for MaterialId::Lit batches;
    /// kNoTexture means the flat-normal fallback texture.
    TextureHandle normalTexture;
    MaterialId material = MaterialId::Unlit;
    BlendMode blend = BlendMode::Alpha;
    /// Offset into BatchData::indices.
    std::uint32_t firstIndex = 0;
    std::uint32_t indexCount = 0;

    friend bool operator==(const Batch&, const Batch&) = default;
};

struct BatchData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<Batch> batches;

    void clear();
    bool empty() const { return indices.empty(); }
};

struct BatchStats {
    /// Total draw items in the list (sprites, quads, and text).
    std::size_t itemCount = 0;
    /// Items rejected by camera/AABB culling.
    std::size_t culledCount = 0;
    /// Visible sprite items processed (including invalid records).
    std::size_t spriteCount = 0;
    /// Visible quad items processed (including invalid records).
    std::size_t quadCount = 0;
    /// Visible text items processed.
    std::size_t textCount = 0;
    /// Glyph quads emitted from visible text items.
    std::size_t glyphCount = 0;
    /// Visible text items that emitted no glyph quads (empty, whitespace-only,
    /// unsupported font, or invalid position/scale).
    std::size_t skippedTextCount = 0;
    /// Visible records skipped for invalid texture/UV/destination/text data.
    std::size_t invalidCount = 0;
    std::size_t vertexCount = 0;
    std::size_t indexCount = 0;
    std::size_t batchCount = 0;
};

class QuadBatcher {
public:
    /// Clears and rebuilds the CPU mesh. The draw list and camera are read-only.
    void build(const DrawList& list, const Camera2D& camera);

    const BatchData& data() const { return data_; }
    const BatchStats& stats() const { return stats_; }

private:
    bool compatible(TextureHandle texture, TextureHandle normalTexture, MaterialId material,
                    BlendMode blend) const;
    void beginBatch(TextureHandle texture, TextureHandle normalTexture, MaterialId material,
                    BlendMode blend);
    void emitQuad(Vec2 topLeft, Vec2 topRight, Vec2 bottomRight, Vec2 bottomLeft, float u0,
                  float v0, float u1, float v1, std::uint32_t color, TextureHandle texture,
                  TextureHandle normalTexture, MaterialId material, BlendMode blend);
    void appendSprite(const SpriteDraw& sprite, const Camera2D& camera);
    void appendQuad(const QuadDraw& quad, const Camera2D& camera);
    void appendText(const TextDraw& text, const Camera2D& camera);

    BatchData data_;
    BatchStats stats_;
    std::vector<std::size_t> order_;
    bool batchOpen_ = false;
};

}  // namespace voyabon::render2d

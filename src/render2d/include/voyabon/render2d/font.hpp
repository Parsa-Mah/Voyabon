// voyabon-render2d - bitmap font interface and embedded pixel font.
//
// M8.2 starts game text with an embedded deterministic 5x7 pixel font in an
// 8x8 atlas cell grid. The atlas is generated from static bit patterns at
// runtime (no file I/O or host font dependency) so headless tests and the GPU
// backend share identical metrics and pixels.
#pragma once

#include <cstdint>
#include <vector>

#include "voyabon/render2d/types.hpp"

namespace voyabon::render2d {

/// Reserved handle for the embedded pixel font (ASCII 32..126).
inline constexpr FontHandle kEmbeddedPixelFont{1};
/// Reserved texture handle for the embedded font atlas. The GPU backend maps
/// this handle to the uploaded embedded atlas texture.
inline constexpr TextureHandle kEmbeddedPixelFontTexture{0xFFFF0001u};

struct Glyph {
    /// Source rectangle in the font atlas, in texels.
    Rect source;
    /// Horizontal advance in virtual pixels before text scale.
    float advance = 0.0f;
    /// False for whitespace glyphs that still advance but emit no quad.
    bool visible = true;
};

struct BitmapFont {
    TextureHandle atlasTexture;
    std::uint32_t atlasWidth = 0;
    std::uint32_t atlasHeight = 0;
    /// Atlas cell stride in texels (row/column pitch).
    std::uint32_t cellWidth = 0;
    std::uint32_t cellHeight = 0;
    /// Number of atlas columns (row-major glyph order).
    std::uint32_t columns = 0;
    /// First Unicode codepoint covered by the contiguous glyph range.
    std::uint32_t firstCodepoint = 32;
    /// Baseline-to-baseline distance in virtual pixels before text scale.
    float lineHeight = 0.0f;
    std::vector<Glyph> glyphs;

    bool valid() const;
    /// Returns the glyph for a codepoint, falling back to '?' for missing
    /// codepoints (or the first glyph if '?' is absent).
    Glyph glyph(std::uint32_t codepoint) const;
};

/// Embedded deterministic ASCII pixel font: 5x7 glyphs in 6x8 quads on an 8x8
/// cell grid, 16 columns by 6 rows (128x48 atlas), advance 6, line height 8.
const BitmapFont& embeddedPixelFont();

/// RGBA8 pixels for `embeddedPixelFont().atlasTexture`, row-major top-left:
/// opaque white glyph pixels, transparent white everywhere else.
const std::vector<std::uint8_t>& embeddedPixelFontAtlasPixels();

}  // namespace voyabon::render2d

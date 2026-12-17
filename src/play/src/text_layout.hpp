// voyabon-play-scene - internal bitmap-font text measurement/layout helpers.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "voyabon/render2d/font.hpp"

namespace voyabon::play::detail {

/// Decodes one UTF-8 codepoint from `text[index]`, advancing `index` over the
/// sequence. Invalid bytes advance one byte and return U+FFFD (matching the
/// text batcher's decoder).
std::uint32_t nextCodepoint(const std::string& text, std::size_t& index);

/// Advance width of one codepoint at `scale`, using the embedded font metrics.
float codepointAdvance(const render2d::BitmapFont& font, std::uint32_t codepoint, float scale);

/// Width of one line of text at `scale` in the same units as `TextDraw::position`.
float textWidth(const render2d::BitmapFont& font, const std::string& text, float scale);

/// Splits on explicit '\n' and wraps paragraphs on spaces to `maxWidth` (if
/// positive), trimming spaces at wrap boundaries. Empty input yields one empty
/// line.
std::vector<std::string> wrapText(const render2d::BitmapFont& font, const std::string& text,
                                  float scale, float maxWidth);

/// Single-line truncation to fit `maxWidth` (if positive), cutting on a UTF-8
/// codepoint boundary. Returns the input unchanged when it already fits.
std::string truncateText(const render2d::BitmapFont& font, const std::string& text, float scale,
                         float maxWidth);

}  // namespace voyabon::play::detail

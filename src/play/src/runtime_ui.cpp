// voyabon-play-scene - deterministic runtime UI toolkit (Phase 14 P14.1).
#include "voyabon/runtime_ui.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "draw_util.hpp"
#include "text_layout.hpp"
#include "voyabon/render2d/font.hpp"

namespace voyabon::ui {
namespace {

using render2d::Color;
using render2d::Rect;

bool finiteRect(const Rect& rect) {
    return std::isfinite(rect.x) && std::isfinite(rect.y) && std::isfinite(rect.width) &&
           std::isfinite(rect.height) && rect.width > 0.0f && rect.height > 0.0f;
}

bool finiteBounds(const Rect& rect) {
    return std::isfinite(rect.x) && std::isfinite(rect.y) && std::isfinite(rect.width) &&
           std::isfinite(rect.height);
}

bool usableCanvas(float scale, float offsetX, float offsetY) {
    return std::isfinite(scale) && scale > 0.0f && std::isfinite(offsetX) && std::isfinite(offsetY);
}

bool validSplitGap(float gap) {
    return std::isfinite(gap) && gap >= 0.0f;
}

std::vector<Rect> zeroCells(std::size_t count) {
    return std::vector<Rect>(count, Rect{0.0f, 0.0f, 0.0f, 0.0f});
}

}  // namespace

Rect UiLayout::inset(const Rect& bounds, const UiInsets& insets) {
    const auto validInset = [](float value) { return std::isfinite(value) && value >= 0.0f; };
    if (!finiteBounds(bounds) || bounds.width <= 0.0f || bounds.height <= 0.0f ||
        !validInset(insets.left) || !validInset(insets.top) || !validInset(insets.right) ||
        !validInset(insets.bottom)) {
        return Rect{0.0f, 0.0f, 0.0f, 0.0f};
    }
    const float width = std::max(0.0f, bounds.width - insets.left - insets.right);
    const float height = std::max(0.0f, bounds.height - insets.top - insets.bottom);
    return Rect{bounds.x + insets.left, bounds.y + insets.top, width, height};
}

std::vector<Rect> UiLayout::columns(const Rect& bounds, std::size_t count, float gap) {
    if (count == 0) {
        return {};
    }
    if (!finiteBounds(bounds) || !validSplitGap(gap) || bounds.width <= 0.0f ||
        bounds.height <= 0.0f) {
        return zeroCells(count);
    }
    const float usable = bounds.width - gap * static_cast<float>(count - 1);
    if (usable <= 0.0f) {
        return zeroCells(count);
    }
    const float cell = usable / static_cast<float>(count);
    std::vector<Rect> cells;
    cells.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        cells.push_back(Rect{bounds.x + static_cast<float>(index) * (cell + gap), bounds.y, cell,
                             bounds.height});
    }
    return cells;
}

std::vector<Rect> UiLayout::rows(const Rect& bounds, std::size_t count, float gap) {
    if (count == 0) {
        return {};
    }
    if (!finiteBounds(bounds) || !validSplitGap(gap) || bounds.width <= 0.0f ||
        bounds.height <= 0.0f) {
        return zeroCells(count);
    }
    const float usable = bounds.height - gap * static_cast<float>(count - 1);
    if (usable <= 0.0f) {
        return zeroCells(count);
    }
    const float cell = usable / static_cast<float>(count);
    std::vector<Rect> cells;
    cells.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        cells.push_back(Rect{bounds.x, bounds.y + static_cast<float>(index) * (cell + gap),
                             bounds.width, cell});
    }
    return cells;
}

UiCanvas::UiCanvas(render2d::DrawList& list, float scale, float offsetX, float offsetY,
                   std::uint32_t layer, UiTheme theme)
    : list_(list), scale_(scale), offsetX_(offsetX), offsetY_(offsetY), layer_(layer),
      theme_(std::move(theme)) {}

Rect UiCanvas::map(const Rect& design) const {
    if (!usableCanvas(scale_, offsetX_, offsetY_) || !finiteBounds(design)) {
        return Rect{0.0f, 0.0f, 0.0f, 0.0f};
    }
    const Rect mapped{offsetX_ + design.x * scale_, offsetY_ + design.y * scale_,
                      design.width * scale_, design.height * scale_};
    if (!finiteBounds(mapped)) {
        return Rect{0.0f, 0.0f, 0.0f, 0.0f};
    }
    return mapped;
}

namespace {

float borderPixels(const Rect& mapped, float designWidth, float scale) {
    const float width = std::max(1.0f, std::isfinite(designWidth) ? designWidth * scale : 1.0f);
    return std::min(width, std::min(mapped.width, mapped.height) * 0.5f);
}

}  // namespace

void UiCanvas::panel(const Rect& design, Color fill, Color border, float borderWidth) {
    if (!finiteRect(design) || !usableCanvas(scale_, offsetX_, offsetY_)) {
        return;
    }
    const Rect mapped = map(design);
    if (!finiteRect(mapped)) {
        return;
    }
    play::detail::addQuad(list_, mapped, fill, layer_);
    const float thickness = borderPixels(mapped, borderWidth, scale_);
    if (thickness > 0.0f && border.a > 0) {
        play::detail::addRectOutline(list_, mapped, thickness, border, layer_);
    }
}

void UiCanvas::surface(const Rect& design, bool raised, bool accent) {
    panel(design, raised ? theme_.surfaceRaised : theme_.surface,
          accent ? theme_.accentBorder : theme_.surfaceBorder);
}

void UiCanvas::bar(const Rect& design, float fraction, Color fill) {
    if (!finiteRect(design) || !usableCanvas(scale_, offsetX_, offsetY_)) {
        return;
    }
    const Rect mapped = map(design);
    if (!finiteRect(mapped)) {
        return;
    }
    play::detail::addQuad(list_, mapped, theme_.barBackground, layer_);
    const float clamped = std::isnan(fraction) ? 0.0f : std::clamp(fraction, 0.0f, 1.0f);
    if (clamped > 0.0f) {
        Rect filled = mapped;
        filled.width = mapped.width * clamped;
        play::detail::addQuad(list_, filled, fill, layer_);
    }
    play::detail::addRectOutline(list_, mapped, borderPixels(mapped, 1.0f, scale_),
                                 theme_.barBorder, layer_);
}

void UiCanvas::label(const Rect& design, std::string_view text, Color color, float textScale,
                     UiAlign align, bool wrap, bool centerVertically) {
    if (text.empty() || !finiteRect(design) || !(textScale > 0.0f) || !std::isfinite(textScale) ||
        !usableCanvas(scale_, offsetX_, offsetY_)) {
        return;
    }
    const render2d::BitmapFont& font = render2d::embeddedPixelFont();
    std::string content(text);
    if (!wrap) {
        for (char& character : content) {
            const auto byte = static_cast<unsigned char>(character);
            if (byte < 0x20u || byte == 0x7Fu) {
                character = ' ';
            }
        }
    }
    std::vector<std::string> lines;
    if (wrap) {
        lines = play::detail::wrapText(font, content, textScale, design.width);
    } else {
        lines.push_back(play::detail::truncateText(font, content, textScale, design.width));
    }
    if (lines.empty() || lines.front().empty()) {
        return;
    }
    const float lineHeight = font.lineHeight * textScale;
    const float lineGap = wrap ? 2.0f : 0.0f;
    if (wrap) {
        const float slot = lineHeight + lineGap;
        if (std::isfinite(slot) && slot > 0.0f) {
            const float fit = (design.height + lineGap) / slot;
            if (fit < static_cast<float>(lines.size())) {
                lines.resize(fit <= 1.0f ? 1u : static_cast<std::size_t>(fit));
            }
        }
    }
    const float blockHeight =
        static_cast<float>(lines.size()) * lineHeight +
        (lines.size() > 1 ? static_cast<float>(lines.size() - 1) * lineGap : 0.0f);
    float y = centerVertically ? design.y + (design.height - blockHeight) * 0.5f : design.y;
    y = std::max(design.y, y);
    for (const std::string& line : lines) {
        if (!line.empty()) {
            const float width = play::detail::textWidth(font, line, textScale);
            float x = design.x;
            if (align == UiAlign::Center) {
                x = design.x + (design.width - width) * 0.5f;
            } else if (align == UiAlign::Right) {
                x = design.x + design.width - width;
            }
            const float pixelX = offsetX_ + x * scale_;
            const float pixelY = offsetY_ + y * scale_;
            const float pixelScale = textScale * scale_;
            if (std::isfinite(pixelX) && std::isfinite(pixelY) && std::isfinite(pixelScale)) {
                render2d::TextDraw draw;
                draw.font = render2d::kEmbeddedPixelFont;
                draw.text = line;
                draw.position = render2d::Vec2{pixelX, pixelY};
                draw.color = color;
                draw.scale = pixelScale;
                draw.layer = layer_;
                list_.addText(std::move(draw));
            }
        }
        y += lineHeight + lineGap;
    }
}

void UiCanvas::button(const Rect& design, std::string_view text, UiButtonState state,
                      std::uint32_t id, std::uint32_t value, std::vector<UiHitTarget>& hits) {
    if (!finiteRect(design) || !usableCanvas(scale_, offsetX_, offsetY_)) {
        return;
    }
    Color fill = theme_.button;
    Color border = theme_.buttonBorder;
    Color textColor = theme_.text;
    if (state == UiButtonState::Selected) {
        fill = theme_.buttonSelected;
        border = theme_.buttonSelectedBorder;
    } else if (state == UiButtonState::Disabled) {
        fill = theme_.buttonDisabled;
        border = theme_.buttonDisabledBorder;
        textColor = theme_.textDisabled;
    }
    panel(design, fill, border);
    const Rect labelRect{design.x + 4.0f, design.y + 1.0f, std::max(0.0f, design.width - 8.0f),
                         std::max(0.0f, design.height - 2.0f)};
    label(labelRect, text, textColor, 1.0f, UiAlign::Center, false, true);
    if (state != UiButtonState::Disabled) {
        const Rect mapped = map(design);
        if (finiteRect(mapped)) {
            hits.push_back(UiHitTarget{mapped, id, value});
        }
    }
}

}  // namespace voyabon::ui

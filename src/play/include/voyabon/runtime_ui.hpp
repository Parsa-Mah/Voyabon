// voyabon-play-scene - deterministic runtime UI toolkit (Phase 14 P14.1).
//
// A small, headless-testable widget and layout layer for game-content UI drawn
// into render2d::DrawList records in the 640x360 Play design space. It is used
// by voyabon-play-scene's runtime screens (main menu, deck select, settings,
// in-match HUD) and shared by the GUI Play viewport and voyabon-player.
//
// The toolkit is presentation-only: it never reads or mutates game state,
// never allocates GPU resources, and produces deterministic draw items and hit
// regions. ImGui remains the editor UI.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "voyabon/render2d/draw_list.hpp"

namespace voyabon::ui {

/// Color palette for runtime (game-content) widgets. Defaults match the Play
/// scene table/status colors.
struct UiTheme {
    render2d::Color background = render2d::Color::rgba(18, 22, 29);
    render2d::Color surface = render2d::Color::rgba(24, 30, 39);
    render2d::Color surfaceRaised = render2d::Color::rgba(31, 43, 58);
    render2d::Color surfaceBorder = render2d::Color::rgba(52, 62, 76);
    render2d::Color accentBorder = render2d::Color::rgba(95, 165, 235);
    render2d::Color button = render2d::Color::rgba(52, 86, 128);
    render2d::Color buttonBorder = render2d::Color::rgba(100, 112, 130);
    render2d::Color buttonSelected = render2d::Color::rgba(42, 92, 70);
    render2d::Color buttonSelectedBorder = render2d::Color::rgba(152, 236, 156);
    render2d::Color buttonDisabled = render2d::Color::rgba(38, 42, 50);
    render2d::Color buttonDisabledBorder = render2d::Color::rgba(68, 78, 90);
    render2d::Color text = render2d::Color::rgba(235, 240, 247);
    render2d::Color textNormal = render2d::Color::rgba(214, 222, 232);
    render2d::Color textDim = render2d::Color::rgba(160, 174, 194);
    render2d::Color textDisabled = render2d::Color::rgba(120, 128, 140);
    render2d::Color barBackground = render2d::Color::rgba(38, 44, 54);
    render2d::Color barBorder = render2d::Color::rgba(90, 100, 116);
    render2d::Color hpFill = render2d::Color::rgba(196, 70, 76);
    render2d::Color manaFill = render2d::Color::rgba(64, 125, 210);
};

/// Padding/margin in design-space pixels.
struct UiInsets {
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
};

enum class UiAlign : std::uint8_t { Left, Center, Right };
enum class UiButtonState : std::uint8_t { Normal, Selected, Disabled };

/// One widget hit region emitted in virtual-screen pixels (already scaled and
/// offset from the design layout) with caller-defined id/value.
struct UiHitTarget {
    render2d::Rect rect;
    std::uint32_t id = 0;
    std::uint32_t value = 0;
};

/// Deterministic design-space layout helpers. Invalid, non-finite, negative-gap,
/// or overflowing inputs never throw and return zero-sized rects.
struct UiLayout {
    /// Shrinks `bounds` by `insets`, clamping width/height at zero.
    static render2d::Rect inset(const render2d::Rect& bounds, const UiInsets& insets);
    /// Splits `bounds` into `count` equal-width columns separated by `gap`
    /// (`gap` must be finite and non-negative; invalid inputs yield zero cells).
    static std::vector<render2d::Rect> columns(const render2d::Rect& bounds, std::size_t count,
                                               float gap);
    /// Splits `bounds` into `count` equal-height rows separated by `gap`
    /// (`gap` must be finite and non-negative; invalid inputs yield zero cells).
    static std::vector<render2d::Rect> rows(const render2d::Rect& bounds, std::size_t count,
                                            float gap);
};

/// Design-space widget painter. Maps 640x360 design rectangles into virtual
/// pixels and appends quads/text to `list` on one layer; button hits are
/// returned through `std::vector<UiHitTarget>` (no hidden global state).
/// Draw calls with a non-finite/non-positive scale, non-finite offset, or
/// non-finite/empty rectangle are ignored.
class UiCanvas {
public:
    UiCanvas(render2d::DrawList& list, float scale, float offsetX, float offsetY,
             std::uint32_t layer, UiTheme theme = {});

    render2d::Rect map(const render2d::Rect& design) const;
    float scale() const { return scale_; }
    const UiTheme& theme() const { return theme_; }

    /// Filled panel with a border (design pixels mapped to virtual pixels).
    void panel(const render2d::Rect& design, render2d::Color fill, render2d::Color border,
               float borderWidth = 1.0f);
    /// Themed surface panel; `raised` picks surfaceRaised, `accent` the accent
    /// border. Used for cards/dialogs/panels in runtime screens.
    void surface(const render2d::Rect& design, bool raised = false, bool accent = false);
    /// Horizontal gauge bar with a clamped [0, 1] fill fraction (NaN draws no
    /// fill; +/-infinity clamps to 0/1 like any finite out-of-range value).
    void bar(const render2d::Rect& design, float fraction, render2d::Color fill);
    /// Single-line (truncated; ASCII control bytes become spaces) or wrapped
    /// bitmap text inside `design` (wrapped lines are capped to the lines that
    /// fit `design.height`). `align` positions the text horizontally;
    /// `centerVertically` centers the line block vertically inside `design`
    /// (buttons use this).
    void label(const render2d::Rect& design, std::string_view text, render2d::Color color,
               float textScale = 1.0f, UiAlign align = UiAlign::Left, bool wrap = false,
               bool centerVertically = false);
    /// Themed labeled button. Enabled/Selected buttons append one hit region
    /// with `id`/`value`; Disabled buttons draw dimmed and emit no hit.
    void button(const render2d::Rect& design, std::string_view text, UiButtonState state,
                std::uint32_t id, std::uint32_t value, std::vector<UiHitTarget>& hits);

private:
    render2d::DrawList& list_;
    float scale_ = 1.0f;
    float offsetX_ = 0.0f;
    float offsetY_ = 0.0f;
    std::uint32_t layer_ = 0;
    UiTheme theme_;
};

}  // namespace voyabon::ui

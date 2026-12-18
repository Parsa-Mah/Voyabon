// voyabon-gui - rendering for the viewport (D-08 split).
//
// Rendering is pure UI: it reads ViewportState and never mutates deterministic
// state. Every state change is requested through viewport.cpp, which calls the
// duel rules API.
#pragma once

#include <optional>
#include <string>

namespace voyabon::gui {

struct ViewportState;
class AssetFontCache;
class AssetTextureCache;
class PlayView;

/// Draw the editor shell. `playView` is optional so headless interaction tests
/// can draw the panels without a GPU device; when present, the Play workspace
/// renders its game content through render2d into an offscreen texture.
void drawViewport(ViewportState& viewport, AssetTextureCache& textures, AssetFontCache& fonts,
                  PlayView* playView = nullptr);

/// Test-only hook: draw one AI Ops tab body into the current ImGui window so the
/// interaction gate can exercise every tab without duplicating panel layout.
void drawAiOpsTabForTest(ViewportState& viewport, const std::string& tab);

/// Screen-space bounds of an instrumented ImGui widget, recorded during the
/// most recent frame. Used by the headless interaction test to drive real
/// pointer events without a window; production callers do not need this.
struct UiItemBounds {
    float minX = 0.0f;
    float minY = 0.0f;
    float maxX = 0.0f;
    float maxY = 0.0f;
};

std::optional<UiItemBounds> uiItemBoundsForTest(const std::string& label);
void clearUiItemBoundsForTest();

}  // namespace voyabon::gui

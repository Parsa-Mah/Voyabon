// voyabon-gui - rendering for the viewport (D-08 split).
//
// Rendering is pure UI: it reads ViewportState and never mutates deterministic
// state. Every state change is requested through viewport.cpp, which calls the
// duel rules API.
#pragma once

namespace voyabon::gui {

struct ViewportState;

void drawViewport(ViewportState& viewport);

}  // namespace voyabon::gui

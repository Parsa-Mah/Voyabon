// voyabon-gui - headless smoke check (D-08 split).
#pragma once

#include <string>

namespace voyabon::gui {

/// Load + validate, create a duel, apply one legal action, print JSON.
/// Exercises the same core/duel wiring as windowed mode without SDL video.
int runSmoke(const std::string& projectPath);

}  // namespace voyabon::gui

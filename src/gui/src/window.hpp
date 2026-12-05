// voyabon-gui - SDL3 + Dear ImGui window bootstrap (D-08 split).
#pragma once

#include "project_io.hpp"

namespace voyabon::gui {

/// Open the windowed viewport and run until the window closes.
int runWindowed(LoadedProject loaded);

}  // namespace voyabon::gui

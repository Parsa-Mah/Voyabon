// voyabon-gui - SDL3 + Dear ImGui window bootstrap (D-08 split).
#pragma once

#include <string>

#include "project_io.hpp"

namespace voyabon::gui {

/// Open the windowed viewport and run until the window closes. An optional
/// workspace name selects the initial role layout.
int runWindowed(LoadedProject loaded, const std::string& initialWorkspace = {});

}  // namespace voyabon::gui

// voyabon-gui - project loading for the viewport (D-08 split).
//
// The viewport uses the same contract as the CLI: the core project first, then
// the optional duel.json. Kept separate from UI state so the loader can be
// reused by the smoke mode and the diagnostics reload path.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "voyabon/duel_config.hpp"
#include "voyabon/error_record.hpp"
#include "voyabon/project.hpp"

namespace voyabon::gui {

struct LoadedProject {
    std::string path;
    std::optional<core::Project> project;
    std::optional<duel::DuelConfig> config;
    std::vector<core::ErrorRecord> errors;
    bool valid = false;
};

LoadedProject loadAndValidate(const std::string& projectPath);

}  // namespace voyabon::gui

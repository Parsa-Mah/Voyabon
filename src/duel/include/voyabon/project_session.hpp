// voyabon-duel - shared project session loading (D-07).
//
// One implementation of "load the core project, then validate duel.json when
// present" used by the CLI, MCP tools, agent loop, and viewport. Keeping this
// in the duel layer is deliberate: the duel config validation needs both the
// core project and the game layer, and every caller already links voyabon-duel.
#pragma once

#include <filesystem>
#include <optional>
#include <vector>

#include "voyabon/campaign.hpp"
#include "voyabon/duel_config.hpp"
#include "voyabon/error_record.hpp"
#include "voyabon/project.hpp"

namespace voyabon::duel {

/// Result of loading one project tree. `project` is set when the core project
/// is valid; `config` is set when duel.json exists and validates; `campaign`
/// is set when campaign.json exists and validates. Errors are kept separated
/// by stage so callers (the agent loop) can attribute them, with `errors` as
/// the combined core-then-duel-then-campaign list for simple callers.
struct ProjectSession {
    std::optional<core::Project> project;
    std::optional<DuelConfig> config;
    std::optional<CampaignDefinition> campaign;
    std::vector<core::ErrorRecord> errors;  // core errors, then duel, then campaign
    std::vector<core::ErrorRecord> coreErrors;
    std::vector<core::ErrorRecord> duelErrors;
    std::vector<core::ErrorRecord> campaignErrors;
    bool hasDuel = false;  // duel.json exists
    bool coreValid = false;
    bool duelValid = true;  // true when no duel or valid duel
    bool hasCampaign = false;   // campaign.json exists
    bool campaignValid = true;  // true when no campaign or valid campaign
    bool valid = false;         // coreValid && duelValid && campaignValid
};

/// Load + validate a project directory, including duel.json when present.
/// Never throws: all failures are structured error records.
ProjectSession loadProjectSession(const std::filesystem::path& path);

}  // namespace voyabon::duel

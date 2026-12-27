// voyabon-player - lightweight player and deterministic smoke model.
//
// The player is presentation over the existing deterministic engine: it loads
// a project (or a packaged build), runs the same fixed-step duel loop through
// the rules API, and never mutates project documents.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/duel_config.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/error_record.hpp"
#include "voyabon/player_profile.hpp"
#include "voyabon/project.hpp"

namespace voyabon::player {

/// Result of loading a project directory or a `build/<project>/` package.
struct LoadedProject {
    std::filesystem::path path;         // resolved project directory
    std::filesystem::path packageRoot;  // set when loading a package
    std::optional<core::Project> project;
    std::optional<duel::DuelConfig> config;
    std::optional<duel::CampaignDefinition> campaign;  // optional campaign.json
    std::vector<core::ErrorRecord> errors;
    bool valid = false;
};

/// Resolve a package root (`build-manifest.json` + `project/`) to its project
/// directory; returns the input unchanged for a plain project directory.
std::filesystem::path resolveProjectRoot(const std::filesystem::path& path);

/// Load, validate, and check duel/assets references for a project or package.
/// Never throws: all failures are structured error records.
LoadedProject loadPlayerProject(const std::filesystem::path& path);

/// Live playable state. Every mutation goes through the duel rules API.
struct PlayerState {
    core::Project project;
    duel::DuelConfig config;
    duel::DuelState duel;
    std::vector<duel::ReplayEntry> log;
    std::string campaignStageId;  // campaign stage being played (empty outside campaigns)
    std::string error;
    bool active = false;
    bool matchOver = false;
};

/// Begin a fresh match on `project`/`config`. The seed is deck-derived unless
/// `seedHashOverride` is given, matching `createDuel`/`runDuel`.
bool beginMatch(PlayerState& state, const core::Project& project, const duel::DuelConfig& config,
                std::optional<std::uint64_t> seedHashOverride = std::nullopt);

/// Apply one action through `duel::applyAction`, recording a replay entry.
/// Returns false and sets `state.error` when the action is rejected.
bool applyPlayerAction(PlayerState& state, const duel::DuelAction& action);

/// Seat controlled by the human in the standalone player (player 0) and the
/// deterministic AI opponent (player 1). Phase 17 (G-09).
inline constexpr int kHumanSeat = duel::kHumanSeat;
inline constexpr int kOpponentSeat = duel::kOpponentSeat;

/// Result of running the deterministic AI opponent until control returns to a
/// non-AI seat, the match ends, or the action bound is reached.
struct AiOpponentRun {
    std::size_t actionsApplied = 0;
    bool matchOver = false;
    bool ok = true;
    std::string error;  // structured rules error JSON or "ai-action-limit"
};

/// Apply deterministic `chooseAiAction()` actions for `kOpponentSeat` through
/// `applyPlayerAction()` while it is that seat's turn/priority. Stops when the
/// acting seat is not the opponent, the match ends, or `maxActions` actions
/// were applied (then `ok=false`, error "ai-action-limit"). Every state change
/// still goes through the rules API; the project stays read-only.
AiOpponentRun runOpponentAi(PlayerState& state, const duel::AiPolicy& policy,
                            std::size_t maxActions = 4096);

/// Capture a validated, project-bound in-progress match save for `state.log`.
/// Requires an active player state; never mutates `state`.
std::expected<MatchSave, core::ErrorRecord> captureMatchSave(const PlayerState& state,
                                                             const std::string& slot);

/// Restore a PlayerState from a parsed save, verifying that the save's project
/// name/version/fingerprint and config match `project`. Returns a structured
/// error for incompatible, malformed, or inconsistent saves.
std::expected<PlayerState, core::ErrorRecord> restoreMatchSave(const core::Project& project,
                                                               const MatchSave& save);

/// True when `slot` in `store` exists, parses/restores against `project` (an
/// in-progress match), and any non-empty `campaign_stage` names a currently
/// unlocked stage in `campaign` for `profile`. Used to decide whether Continue
/// is offered; never throws and never writes.
bool isMatchSaveLoadable(const PlayerStore& store, const core::Project& project,
                         const duel::CampaignDefinition* campaign, const PlayerProfile& profile,
                         const std::string& slot);

/// All legal actions for the current player, derived from the rules API.
std::vector<duel::DuelAction> legalActions(const PlayerState& state);

/// Fixed deterministic seed for match index 0, identical to CLI simulation's
/// derivation for the same project.
std::uint64_t fixedMatchSeed(const core::Project& project, std::uint32_t matchIndex = 0);

/// Result of a headless deterministic run over the existing fixed-step loop.
struct DeterministicRun {
    bool ok = false;
    core::ErrorRecord error;
    std::string projectName;
    std::uint64_t seedHash = 0;
    std::uint64_t matchChecksum = 0;
    duel::DuelSummary summary;

    nlohmann::json toJSON() const;
};

/// Run the fixed-step duel loop with the deterministic policy and the fixed
/// match seed (or an explicit override), computing the same per-match checksum
/// as `replay::runSimulation`/`voyabon simulate`.
DeterministicRun runDeterministic(const core::Project& project, const duel::DuelConfig& config,
                                  std::optional<std::uint64_t> seedHashOverride = std::nullopt);

/// Headless JSON smoke report for a project or package path.
nlohmann::json smokeReport(const std::filesystem::path& path,
                           std::optional<std::uint64_t> seedHashOverride = std::nullopt);

/// Print `smokeReport` and return 0 on a successful playthrough, 1 otherwise.
int runSmoke(const std::filesystem::path& path,
             std::optional<std::uint64_t> seedHashOverride = std::nullopt);

/// True when this build includes the optional SDL_GPU render2d backend
/// (VOYABON_BUILD_RENDER2D_SDLGPU). The windowed player uses SDL_GPU only
/// since M8.3; there is no SDL_Renderer fallback.
bool render2dBackendAvailable();

/// Optional player window settings.
struct PlayerRunOptions {
    /// Player data root for profile/saves; empty uses defaultPlayerDataRoot().
    std::optional<std::filesystem::path> dataRoot;
};

/// Open the direct-swapchain render2d Play view (M8.2 Section E; default
/// windowed view since M8.3). Returns std::nullopt and fills `error` when the
/// build lacks SDL_GPU or the GPU device/window/swapchain cannot be created.
std::optional<int> runRender2dWindowed(const LoadedProject& loaded, const PlayerRunOptions& options,
                                       std::string* error = nullptr);

/// Backwards-compatible overload using the default player data root.
std::optional<int> runRender2dWindowed(const LoadedProject& loaded, std::string* error = nullptr);

}  // namespace voyabon::player

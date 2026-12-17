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
#include "voyabon/project.hpp"

namespace voyabon::player {

/// Result of loading a project directory or a `build/<project>/` package.
struct LoadedProject {
    std::filesystem::path path;         // resolved project directory
    std::filesystem::path packageRoot;  // set when loading a package
    std::optional<core::Project> project;
    std::optional<duel::DuelConfig> config;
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

/// Open the minimal windowed play view (SDL3 renderer, no editor backend).
int runWindowed(const LoadedProject& loaded);

/// True when this build includes the optional SDL_GPU render2d backend
/// (VOYABON_BUILD_RENDER2D_SDLGPU). The SDL_Renderer view remains the fallback.
bool render2dBackendAvailable();

/// Open the direct-swapchain render2d Play preview/player view (M8.2 Section E).
/// Returns std::nullopt and fills `error` when the GPU backend or window cannot
/// be created so callers can keep the existing SDL_Renderer path.
std::optional<int> runRender2dWindowed(const LoadedProject& loaded, std::string* error = nullptr);

}  // namespace voyabon::player

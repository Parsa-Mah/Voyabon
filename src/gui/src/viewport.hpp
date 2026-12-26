// voyabon-gui - viewport state and the rules-API mutation boundary (D-08 split).
//
// The viewport READS DuelState and WRITES only through the duel rules API
// (getLegalActions() -> applyAction()) - no raw state mutation behind the
// engine's back. UI-only bookkeeping (the action log, the last check report,
// the last rules error) lives alongside the deterministic state here, not in
// the renderer.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "voyabon/agent.hpp"
#include "voyabon/duel_config.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/editor.hpp"
#include "voyabon/play_interaction.hpp"
#include "voyabon/play_ui.hpp"
#include "voyabon/project.hpp"
#include "ai_ops.hpp"
#include "asset_browser.hpp"
#include "balance_dashboard.hpp"
#include "code_workspace.hpp"
#include "editor_model.hpp"
#include "replay_viewer.hpp"
#include "template_editor.hpp"

namespace voyabon::gui {

/// Role-oriented editor layouts. A workspace is a set of visible dock panels
/// over the same project, not a separate application or file format.
enum class Workspace { Home, Art, Design, Code, AiOps, Play };

const char* workspaceName(Workspace workspace);
std::optional<Workspace> workspaceFromName(const std::string& name);

struct LogEntry {
    std::uint64_t tick = 0;  // tick of the applied action
    std::string player;
    std::string action;  // "play" | "end_turn" | "pass"
    std::string cardId;
    std::int32_t damage = 0;
    std::int32_t heal = 0;
    std::int32_t draw = 0;
    std::int32_t entityDamage = 0;
    std::int32_t entityHeal = 0;
    std::int32_t destroy = 0;
    std::int32_t exile = 0;
    std::int32_t discard = 0;
    std::uint32_t targetInstanceId = 0;
    bool alternativeCost = false;
};

/// Headless one-line summary of a duel action-log entry's declared outcome.
std::string formatActionOutcome(const LogEntry& entry);

struct ViewportState {
    // Owned so a successful compile can swap in the regenerated cards.
    std::optional<core::Project> project;
    std::optional<duel::DuelConfig> config;
    duel::DuelState duel;
    std::vector<LogEntry> log;
    std::string error;  // last rules-API error (UI only)
    std::string projectPath;
    play::PlayPicker playPicker;  // interactive Play mode/target selection (UI only)
    play::PlayUiState playUi;     // runtime UI screen/decks/settings (UI only)
    agent::CheckReport check;     // last build-play-read-fix report
    bool hasCheck = false;

    // Phase 4 IDE shell (EV-49/EV-51): one card and one deck draft at a time,
    // plus UI messages.
    CardEditor editor;
    DeckEditor deckEditor;
    std::string selectedCardId;
    std::string selectedDeckId;
    std::string deckAddCardId;
    std::string deckCardFilter;
    std::string uiMessage;
    std::string newCardId = "new-card";
    std::string newCardName = "New Card";

    // Post-v1.0 Phase 2 editor shell: role workspaces and document tabs.
    Workspace workspace = Workspace::Design;
    bool layoutInitialized = false;
    bool resetLayoutRequested = false;
    editor::DocumentSession documents;

    // Post-v1.0 Phase 4 Design workspace: balance and replay view models.
    BalanceDashboard balanceDashboard;
    ReplayViewer replayViewer;
    std::string replayLogPath;

    // Post-v1.0 Phase 3 Art workspace: headless asset catalog/browser model.
    AssetBrowser assetBrowser;
    bool assetBrowserInitialized = false;
    bool clearAssetTexturesRequested = false;
    std::string assetBrowserPreviewId;

    // Post-v1.0 Phase 5 P5.4 Code workspace: project tree, DSL diagnostics,
    // schema/API explorer, simulation controls, editor/gate shortcuts, log.
    CodeWorkspace codeWorkspace;
    bool codeInitialized = false;
    bool focusCodeRequested = false;

    // Post-v1.0 Phase 5 P5.5 AI Ops control plane: service/client status,
    // approvals/diffs, audit, Agent Skills, and transcript evals. The model
    // never runs agent code; writes still go through the service.
    AiOpsConsole aiOps;
    bool aiOpsInitialized = false;
    bool focusAiOpsRequested = false;

    // Card visual templates: catalog, document draft, and live preview.
    std::vector<api::TemplateView> templates;
    bool templatesInitialized = false;
    TemplateEditor templateEditor;
    std::string selectedTemplateId;
    std::string newTemplateId = "new-template";
    std::string newTemplateName = "New Template";
    std::string previewTemplateId;
    std::string previewCardId;
    int templateLayerIndex = 0;

    // Panel visibility is a workspace preset, not a second source of truth.
    bool showProject = true;
    bool showEditor = true;
    bool showInspector = true;
    bool showPreview = true;
    bool showDiagnostics = true;
    bool showBalance = true;
    bool showReplay = true;
    bool showAssets = false;
    bool showAiOps = false;
    bool showDuel = false;
    bool showConsole = false;
    bool showCode = false;
};

enum class MatchOutcome { InProgress, Eliminated, MaxTicks, Stalemate };

/// Mirrors the duel run loop's end conditions; UI-level only.
MatchOutcome matchOutcome(const duel::DuelState& state, const core::Project& project);
const char* outcomeLabel(MatchOutcome outcome);

/// Start a fresh duel on the current project/config.
void restart(ViewportState& viewport);

/// Apply an action through the rules API and append it to the UI log.
bool applyDuelAction(ViewportState& viewport, const core::Project& project,
                     const duel::DuelAction& action);

/// Reload the project from disk after a successful compile and restart the duel.
bool reloadProject(ViewportState& viewport);

/// Run the build-play-read-fix check; optionally compile cards/*.dsl first.
void runCheck(ViewportState& viewport, bool compile);

/// Reload the card template catalog from templates/*.json.
bool refreshTemplates(ViewportState& viewport);

/// Apply a workspace preset (panel visibility) to the shell.
void setWorkspace(ViewportState& viewport, Workspace workspace);

}  // namespace voyabon::gui

// voyabon-gui - viewport state and rules-API mutation implementation (D-08).
#include "viewport.hpp"

#include <string>
#include <utility>

#include "project_io.hpp"

namespace voyabon::gui {

const char* workspaceName(Workspace workspace) {
    switch (workspace) {
        case Workspace::Home:
            return "Home";
        case Workspace::Art:
            return "Art";
        case Workspace::Design:
            return "Design";
        case Workspace::Code:
            return "Code";
        case Workspace::AiOps:
            return "AI Ops";
        case Workspace::Play:
            return "Play";
    }
    return "Design";
}

std::optional<Workspace> workspaceFromName(const std::string& name) {
    if (name == "home") return Workspace::Home;
    if (name == "art") return Workspace::Art;
    if (name == "design") return Workspace::Design;
    if (name == "code") return Workspace::Code;
    if (name == "ai-ops" || name == "aiops") return Workspace::AiOps;
    if (name == "play") return Workspace::Play;
    return std::nullopt;
}

void setWorkspace(ViewportState& viewport, Workspace workspace) {
    viewport.workspace = workspace;
    viewport.showProject = true;
    viewport.showEditor = false;
    viewport.showInspector = true;
    viewport.showPreview = false;
    viewport.showDiagnostics = true;
    viewport.showBalance = false;
    viewport.showReplay = false;
    viewport.showAssets = false;
    viewport.showAiOps = false;
    viewport.showDuel = false;
    viewport.showConsole = false;
    viewport.showCode = false;

    switch (workspace) {
        case Workspace::Home:
            viewport.showEditor = true;
            break;
        case Workspace::Art:
            viewport.showAssets = true;
            viewport.showPreview = true;
            break;
        case Workspace::Design:
            viewport.showEditor = true;
            viewport.showPreview = true;
            viewport.showBalance = true;
            viewport.showReplay = true;
            break;
        case Workspace::Code:
            viewport.showCode = true;
            viewport.showInspector = false;
            viewport.showDiagnostics = false;
            viewport.focusCodeRequested = true;
            break;
        case Workspace::AiOps:
            viewport.showAiOps = true;
            viewport.showConsole = true;
            viewport.showEditor = false;
            viewport.focusAiOpsRequested = true;
            break;
        case Workspace::Play:
            viewport.showProject = false;
            viewport.showDuel = true;
            viewport.showPreview = true;
            viewport.showReplay = true;
            viewport.showEditor = false;
            break;
    }
}

MatchOutcome matchOutcome(const duel::DuelState& state, const core::Project& project) {
    switch (duel::matchOutcome(state, project)) {
        case duel::MatchOutcome::Eliminated:
            return MatchOutcome::Eliminated;
        case duel::MatchOutcome::MaxTicks:
            return MatchOutcome::MaxTicks;
        case duel::MatchOutcome::Stalemate:
            return MatchOutcome::Stalemate;
        case duel::MatchOutcome::InProgress:
            break;
    }
    return MatchOutcome::InProgress;
}

const char* outcomeLabel(MatchOutcome outcome) {
    switch (outcome) {
        case MatchOutcome::Eliminated:
            return "eliminated";
        case MatchOutcome::MaxTicks:
            return "max_ticks";
        case MatchOutcome::Stalemate:
            return "stalemate";
        default:
            return "in_progress";
    }
}

std::string formatActionOutcome(const LogEntry& entry) {
    std::string outcome;
    const auto add = [&](const std::string& text) {
        if (!outcome.empty()) outcome += ", ";
        outcome += text;
    };
    if (entry.damage > 0) add(std::to_string(entry.damage) + " damage");
    if (entry.heal > 0) add(std::to_string(entry.heal) + " heal");
    if (entry.draw > 0) add("draw " + std::to_string(entry.draw));
    if (entry.entityDamage > 0) add(std::to_string(entry.entityDamage) + " entity damage");
    if (entry.entityHeal > 0) add(std::to_string(entry.entityHeal) + " entity heal");
    if (entry.destroy > 0) add("destroy " + std::to_string(entry.destroy));
    if (entry.exile > 0) add("exile " + std::to_string(entry.exile));
    if (entry.discard > 0) add("discard " + std::to_string(entry.discard));
    if (entry.targetInstanceId != 0) {
        add("target #" + std::to_string(entry.targetInstanceId));
    }
    if (entry.alternativeCost) add("alt cost");
    return outcome.empty() ? std::string("no immediate effect") : outcome;
}

void restart(ViewportState& viewport) {
    viewport.playPicker.cancel();
    viewport.playUi.progress.notice.clear();
    if (viewport.playUi.tutorial.active) {
        viewport.playUi.tutorial.step = play::PlayUiTutorialStep::PlayCard;
    }
    play::initPlayUiState(viewport.playUi, *viewport.project, *viewport.config);
    const duel::DuelConfig config =
        play::applyPlayUiDecks(*viewport.config, *viewport.project, viewport.playUi);
    auto fresh = duel::createDuel(*viewport.project, config);
    if (fresh) {
        viewport.duel = *fresh;
        viewport.log.clear();
        viewport.error.clear();
    } else {
        viewport.error = fresh.error().toJSON().dump();
    }
}

namespace {

bool applyDuelActionOnce(ViewportState& viewport, const core::Project& project,
                         const duel::DuelAction& action) {
    const std::uint64_t nextTick = viewport.duel.tickCount + 1;
    const int actorIndex = duel::actingPlayerIndex(viewport.duel);
    const std::string actor =
        (actorIndex >= 0 && actorIndex < static_cast<int>(viewport.duel.players.size()))
            ? viewport.duel.players[actorIndex].id
            : std::string{"<unknown>"};

    auto result = duel::applyAction(viewport.duel, action, project);
    if (!result) {
        viewport.error = result.error().toJSON().dump();
        return false;
    }

    LogEntry entry;
    entry.tick = nextTick;
    entry.player = actor;
    if (action.type == duel::DuelActionType::PlayCard) {
        const auto effects = duel::cardEffectSummary(project, action.cardId);
        entry.action = "play";
        entry.cardId = action.cardId;
        entry.damage = effects.damage;
        entry.heal = effects.heal;
        entry.draw = effects.draw;
        entry.entityDamage = effects.entityDamage;
        entry.entityHeal = effects.entityHeal;
        entry.destroy = effects.destroy;
        entry.exile = effects.exile;
        entry.discard = effects.discard;
        entry.targetInstanceId = action.targetInstanceId;
        entry.alternativeCost = action.alternativeCost;
    } else if (action.type == duel::DuelActionType::PassPriority) {
        entry.action = "pass";
    } else {
        entry.action = "end_turn";
    }
    viewport.log.push_back(std::move(entry));
    viewport.duel = *result;
    viewport.error.clear();
    viewport.playPicker.cancel();
    return true;
}

}  // namespace

bool applyDuelAction(ViewportState& viewport, const core::Project& project,
                     const duel::DuelAction& action) {
    if (voyabon::gui::matchOutcome(viewport.duel, project) != MatchOutcome::InProgress) {
        viewport.error = "match-over";
        return false;
    }
    if (duel::actingPlayerIndex(viewport.duel) != duel::kHumanSeat) {
        viewport.error = "not-human-turn";
        return false;
    }
    if (!applyDuelActionOnce(viewport, project, action)) return false;
    if (viewport.playUi.tutorial.active) {
        if (action.type == duel::DuelActionType::PlayCard) {
            play::notePlayUiTutorialCardPlayed(viewport.playUi);
        } else if (action.type == duel::DuelActionType::EndTurn) {
            play::notePlayUiTutorialEndTurn(viewport.playUi);
        }
    }
    // The opponent seat (player 1) is driven by the deterministic AI policy
    // from PlayUiSettings; keep applying its legal actions until a human (seat
    // 0) decision is pending or the match ends (Phase 17, G-09).
    constexpr std::size_t kMaxAiActions = 4096;
    for (std::size_t step = 0; step < kMaxAiActions; ++step) {
        if (voyabon::gui::matchOutcome(viewport.duel, project) != MatchOutcome::InProgress) {
            break;
        }
        if (duel::actingPlayerIndex(viewport.duel) != duel::kOpponentSeat) break;
        const duel::DuelAction aiAction =
            duel::chooseAiAction(viewport.duel, project, viewport.playUi.settings.opponentAi);
        if (!applyDuelActionOnce(viewport, project, aiAction)) return false;
    }
    if (viewport.playUi.tutorial.active) {
        if (voyabon::gui::matchOutcome(viewport.duel, project) != MatchOutcome::InProgress) {
            play::finishPlayUiTutorialPractice(viewport.playUi);
            viewport.playUi.progress.notice = "Tutorial complete";
        } else if (viewport.duel.stack.empty() && viewport.duel.currentPlayer == duel::kHumanSeat &&
                   duel::actingPlayerIndex(viewport.duel) == duel::kHumanSeat) {
            play::notePlayUiTutorialHumanTurn(viewport.playUi);
        }
    }
    if (voyabon::gui::matchOutcome(viewport.duel, project) != MatchOutcome::InProgress) {
        return true;
    }
    if (duel::actingPlayerIndex(viewport.duel) == duel::kOpponentSeat) {
        viewport.error = "ai-action-limit";
        return false;
    }
    return true;
}

bool reloadProject(ViewportState& viewport) {
    auto loaded = loadAndValidate(viewport.projectPath);
    if (!loaded.valid || !loaded.project.has_value() || !loaded.config.has_value()) {
        viewport.error = "reload failed: the compiled project no longer validates";
        return false;
    }
    viewport.project = std::move(*loaded.project);
    viewport.config = std::move(*loaded.config);
    viewport.assetBrowserInitialized = false;
    viewport.templatesInitialized = false;

    // Keep a clean draft in sync with the reloaded card; never discard an
    // unsaved draft behind the user's back.
    if (viewport.editor.active() && !viewport.editor.dirty()) {
        const std::string id = viewport.editor.card().id;
        const core::CardDefinition* found = nullptr;
        for (const auto& card : viewport.project->cards) {
            if (card.id == id) {
                found = &card;
                break;
            }
        }
        if (found != nullptr) {
            viewport.editor.begin(*found);
        } else {
            viewport.editor.clear();
            viewport.selectedCardId.clear();
        }
    }

    // Same rule for the deck draft: only follow reloads when there is nothing
    // unsaved to preserve.
    if (viewport.deckEditor.active() && !viewport.deckEditor.dirty()) {
        const std::string id = viewport.deckEditor.deck().id;
        const core::Deck* found = nullptr;
        for (const auto& deck : viewport.project->decks) {
            if (deck.id == id) {
                found = &deck;
                break;
            }
        }
        if (found != nullptr) {
            viewport.deckEditor.begin(*found);
        } else {
            viewport.deckEditor.clear();
            viewport.selectedDeckId.clear();
        }
    }

    restart(viewport);
    return viewport.error.empty();
}

void runCheck(ViewportState& viewport, bool compile) {
    agent::CheckOptions options;
    options.compile = compile;
    options.simulate = true;
    viewport.check = agent::checkProject(viewport.projectPath, options);
    viewport.hasCheck = true;
    viewport.codeWorkspace.recordCheck(viewport.check);
    // A successful compile rewrites cards/*.json; reload so the viewport plays
    // the newly generated cards instead of the stale in-memory project.
    if (compile && viewport.check.compile.ok) {
        reloadProject(viewport);
    }
}

bool refreshTemplates(ViewportState& viewport) {
    api::Client client(viewport.projectPath);
    auto templates = client.listTemplates();
    if (!templates.has_value()) {
        viewport.uiMessage = templates.error().firstMessage();
        return false;
    }
    viewport.templates = std::move(*templates);
    viewport.templatesInitialized = true;
    return true;
}

}  // namespace voyabon::gui

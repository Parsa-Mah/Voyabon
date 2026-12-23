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
    if (state.winner >= 0) return MatchOutcome::Eliminated;
    if (state.tickCount >= project.matchConfig.maxTicks) return MatchOutcome::MaxTicks;
    bool bothEmpty = true;
    for (const auto& player : state.players) {
        if (!player.hand.empty() || !player.deck.empty()) {
            bothEmpty = false;
            break;
        }
    }
    if (bothEmpty && state.stack.empty()) return MatchOutcome::Stalemate;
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

void restart(ViewportState& viewport) {
    auto fresh = duel::createDuel(*viewport.project, *viewport.config);
    if (fresh) {
        viewport.duel = *fresh;
        viewport.log.clear();
        viewport.error.clear();
    } else {
        viewport.error = fresh.error().toJSON().dump();
    }
}

bool applyDuelAction(ViewportState& viewport, const core::Project& project,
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

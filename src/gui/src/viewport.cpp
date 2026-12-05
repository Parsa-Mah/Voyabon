// voyabon-gui - viewport state and rules-API mutation implementation (D-08).
#include "viewport.hpp"

#include <string>
#include <utility>

#include "project_io.hpp"

namespace voyabon::gui {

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
    if (bothEmpty) return MatchOutcome::Stalemate;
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
    const std::string actor = viewport.duel.players[viewport.duel.currentPlayer].id;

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
    // A successful compile rewrites cards/*.json; reload so the viewport plays
    // the newly generated cards instead of the stale in-memory project.
    if (compile && viewport.check.compile.ok) {
        reloadProject(viewport);
    }
}

}  // namespace voyabon::gui

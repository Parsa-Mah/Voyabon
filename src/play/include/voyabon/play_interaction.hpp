// voyabon-play-scene - headless interactive Play choice model (Phase 13 P13.1).
//
// Turns duel::getLegalActions() PlayCard entries into presentation choices and
// tracks the deterministic picker flow shared by the GUI Play workspace and the
// standalone player: a single legal play applies immediately; multiple cost
// modes ask for a mode; a mode with multiple legal board targets asks for an
// entity target. All state changes still go through duel::applyAction() in the
// adapters - this module only derives read-only choices and UI selection state.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "voyabon/duel_state.hpp"
#include "voyabon/project.hpp"

namespace voyabon::play {

/// Board entity cards rendered per player in the 640x360 Play layout; hidden
/// legal targets stay selectable through the target page overlay.
inline constexpr std::size_t kVisibleBoardCardsPerPlayer = 5;
inline constexpr std::size_t kHiddenTargetPageSize = 6;

struct PlayActionChoice {
    duel::DuelAction action;
    std::string modeLabel;    // "Mana 2", "Pay 2 life", "Discard 1", ...
    std::string targetLabel;  // "Goblin #201 (HP 2/2)"; empty without a target
    std::string label;        // modeLabel, or "modeLabel -> targetLabel"
};

struct PlayModeChoice {
    bool alternativeCost = false;
    std::string label;
};

struct PlayTargetChoice {
    std::uint32_t instanceId = 0;
    std::string label;
};

enum class PlayPickerStage : std::uint8_t { Idle, ChoosingMode, ChoosingTarget };

/// UI selection state for interactive play. Adapters store one instance, pass
/// it into PlaySceneOptions/picker routing, and reset it after a state change.
struct PlayPicker {
    PlayPickerStage stage = PlayPickerStage::Idle;
    std::uint32_t cardInstanceId = 0;
    bool alternativeCost = false;  // chosen mode while ChoosingTarget
    std::size_t page = 0;          // hidden-target page while ChoosingTarget

    bool active() const { return stage != PlayPickerStage::Idle; }
    void cancel() {
        stage = PlayPickerStage::Idle;
        cardInstanceId = 0;
        alternativeCost = false;
        page = 0;
    }
};

struct PlayPickerStep {
    std::optional<duel::DuelAction> action;  // ready for duel::applyAction
    bool handled = false;                    // click matched the current state
};

/// Legal PlayCard actions for the acting player with stable presentation
/// labels, in duel::getLegalActions() order (mana mode first, then alternative
/// cost; one action per legal entity target). Never mutates state.
std::vector<PlayActionChoice> legalPlayChoices(const core::Project& project,
                                               const duel::DuelState& duel);

/// Distinct cost modes for one hand card, in legal-action order.
std::vector<PlayModeChoice> playModeChoices(const std::vector<PlayActionChoice>& choices,
                                            std::uint32_t cardInstanceId);

/// Distinct entity targets legal for one card + cost mode, in legal-action
/// order (targetInstanceId == 0 is excluded).
std::vector<PlayTargetChoice> playTargetChoices(const std::vector<PlayActionChoice>& choices,
                                                std::uint32_t cardInstanceId, bool alternativeCost);

/// The board entities currently drawn as selectable cards (the first
/// kVisibleBoardCardsPerPlayer entries of each player's board).
std::vector<std::uint32_t> visibleBoardEntityIds(const duel::DuelState& duel);

/// Legal entity targets hidden behind the visible board-card cap for one card
/// + cost mode, in legal-action order.
std::vector<PlayTargetChoice> hiddenPlayTargets(const std::vector<PlayActionChoice>& choices,
                                                const std::vector<std::uint32_t>& visibleEntityIds,
                                                std::uint32_t cardInstanceId, bool alternativeCost);

/// Click a hand card: returns the action immediately when the card has exactly
/// one legal play; opens ChoosingMode when it has multiple cost modes; opens
/// ChoosingTarget when its only mode has multiple entity targets. Returns
/// handled=false and cancels the picker for a card with no legal PlayCard
/// action.
PlayPickerStep clickPlayCard(const core::Project& project, const duel::DuelState& duel,
                             PlayPicker& picker, std::uint32_t cardInstanceId);

/// Choose mana (false) or alternative cost (true) while ChoosingMode. A mode
/// with one legal action completes immediately; a mode with multiple entity
/// targets moves to ChoosingTarget.
PlayPickerStep choosePlayMode(const core::Project& project, const duel::DuelState& duel,
                              PlayPicker& picker, bool alternativeCost);

/// Choose a board-entity target while ChoosingTarget. Returns the matching
/// legal PlayCard action and resets the picker, or handled=false when the id is
/// not a legal target for the pending card and mode.
PlayPickerStep choosePlayTarget(const core::Project& project, const duel::DuelState& duel,
                                PlayPicker& picker, std::uint32_t targetInstanceId);

/// Scroll the hidden-target page overlay while ChoosingTarget; clamps to the
/// current page count. Returns false when no hidden targets exist.
bool scrollPlayTargets(const core::Project& project, const duel::DuelState& duel,
                       PlayPicker& picker, int delta);

}  // namespace voyabon::play

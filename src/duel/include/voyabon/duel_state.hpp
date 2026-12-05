// voyabon-duel - CardForge duel state, rules and the run loop.
// The duel layer is built ON the core: it reuses core::CardInstance,
// fnv1a64/canonicalDeckString (seed derivation) and SplitMix64 (deterministic
// tie-breaks). The core stays game-agnostic; everything duel-specific lives
// here (EV-08 / EV-24).
//
// Duel rules (strict alternation, tick = 1 action):
//   - createDuel deals up to startingHand cards to each player at match init
//     and begins player 1's first turn (mana refill).
//   - The current player may play an affordable card (1 tick) or end their
//     turn (1 tick).
//   - At the start of a player's turn their mana ceiling is
//     min(startingMana + (turn-1) * manaPerTurn, manaCap) and their pool
//     refills to it. Playing a card spends its cost; a card the player cannot
//     afford is not a legal action.
//   - Applying an action resolves card effects (damage targets the enemy),
//     moves the played card to the played-pile, advances the tick clock,
//     then draws drawPerTurn cards for the acting player (skipped if the
//     deck is empty), and alternates the current player (refilling the new
//     current player's mana).
//   - The first player to reach 0 HP loses; the match ends (winner = the
//     opposing player). A tick-cap hit or both players running dry ends the
//     match as "timeout".
#pragma once

#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/duel_config.hpp"
#include "voyabon/error_record.hpp"
#include "voyabon/project.hpp"
#include "voyabon/types.hpp"

namespace voyabon::duel {

/// A single player in the duel (game-specific state on top of the core model).
struct DuelPlayer {
    std::string id;                                    // e.g. "player-1"
    std::int32_t hp = 0;                               // current HP (>= 0)
    std::uint32_t mana = 0;                            // mana available this turn
    std::uint32_t maxMana = 0;                         // mana ceiling this turn
    std::uint32_t turnsTaken = 0;                      // turns started (mana ramp counter)
    std::vector<core::CardInstance> hand;              // playable instances in hand
    std::vector<core::CardInstance> deck;              // remaining deck instances
    std::vector<core::CardInstance> played;            // cards used during the match

    nlohmann::json toJSON() const;
    static std::expected<DuelPlayer, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// Live duel state. Session identity (tick + seed hash) matches the core
/// convention; all game-specific data lives here.
struct DuelState {
    std::uint64_t tickCount = 0;
    std::uint64_t seedHash = 0;                         // hash of canonical deck contents
    std::vector<DuelPlayer> players;
    std::int32_t currentPlayer = 0;                     // index into players
    std::int32_t winner = -1;                           // -1 = undecided, else player index
    std::uint32_t drawPerTurn = 1;                      // cards drawn for the acting player (from config)
    std::uint32_t startingMana = 1;                     // mana on a player's first turn (from config)
    std::uint32_t manaPerTurn = 1;                      // mana ceiling growth per turn (from config)
    std::uint32_t manaCap = 10;                         // maximum mana ceiling (from config)

    nlohmann::json toJSON() const;
    static std::expected<DuelState, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

enum class DuelActionType { PlayCard, EndTurn };

struct DuelAction {
    DuelActionType type = DuelActionType::EndTurn;
    std::string cardId;        // card definition id (PlayCard only)
    std::uint32_t instanceId = 0;  // card instance id (PlayCard only)

    nlohmann::json toJSON() const;
};

/// Create the initial duel state: seed derived from the canonical deck
/// contents (or an explicit override - used by mass-simulation to vary the
/// seed per match), starting hands dealt (up to startingHand cards each).
/// Errors only on mismatched player/deck assignment (unparseable config);
/// pre-validated projects never reach this failure.
std::expected<DuelState, core::ErrorRecord> createDuel(
    const core::Project& project,
    const DuelConfig& config,
    std::optional<std::uint64_t> seedHashOverride = std::nullopt);

/// All legal actions for the current player: one play action per hand card the
/// player can afford (cost <= current mana), plus the always-legal end-turn
/// action. The project is needed because card costs live in the definitions.
std::vector<DuelAction> getLegalActions(const DuelState& state, const core::Project& project);

/// Deterministic policy (see EV-24/EV-38): highest total damage among the
/// affordable legal plays, tie-broken by lowest cost, then by a seeded
/// SplitMix64 hash of (tick, currentPlayer, cardId). Falls back to end turn
/// when there is nothing affordable to play. Unaffordable cards are never
/// chosen because they are not legal actions.
DuelAction chooseAction(const DuelState& state, const core::Project& project);

/// Total damage a card definition deals (sum of its `damage` effects).
std::int32_t damageDealtByCard(const core::Project& project, const std::string& cardId);

/// Apply one action and return the new state (or an error record).
/// Resolves card effects (damage targets the enemy player), spends the card's
/// mana cost, advances the tick clock, draws for the acting player, alternates
/// the current player (refilling their mana), and records the winner when the
/// enemy reaches 0 HP. Playing a card the current player cannot afford is
/// rejected with an "insufficient-mana" error.
std::expected<DuelState, core::ErrorRecord> applyAction(
    const DuelState& state, const DuelAction& action, const core::Project& project);

/// One replay entry (one applied action).
struct ReplayEntry {
    std::uint64_t tick = 0;
    std::string player;                 // player id who acted
    std::string action;                 // "play" | "end_turn"
    std::string cardId;                 // empty for end_turn
    std::int32_t damage = 0;            // total damage the played card dealt

    nlohmann::json toJSON() const;
};

/// The outcome of a fully played match.
struct DuelSummary {
    bool ok = false;                    // false when the run could not complete
    core::ErrorRecord error;            // set when !ok
    DuelState state;                    // final state
    std::vector<ReplayEntry> replay;
    std::string winner;                 // player id, or "timeout" when undecided
    std::string reason;                 // "eliminated" | "max_ticks" | "stalemate" | ""

    nlohmann::json toJSON() const;
};

/// Optional per-run instrumentation hook. All callbacks are optional, and
/// fired in this order around the run loop:
///   onMatchStart(state)               - once, with the initial state
///   onAction(action, before, after)   - once per applied action
///   onMatchEnd(summary)               - once, at the very end (even on error)
/// Used by the replay backend to stream events to the archive log.
struct DuelRunHook {
    std::function<void(const DuelState& initialState)> onMatchStart;
    std::function<void(const DuelAction& action, const DuelState& before,
                       const DuelState& after)> onAction;
    std::function<void(const DuelSummary& summary)> onMatchEnd;
};

/// Run a match end-to-end: load-side state is created by createDuel, then the
/// deterministic policy is applied until the match ends (winner, tick cap, or
/// stalemate). Pure with respect to its inputs: same project + same config
/// always produce byte-identical output. The optional seed override lets the
/// mass-simulation backend vary the seed per match while keeping the
/// core behavior unchanged.
DuelSummary runDuel(const core::Project& project, const DuelConfig& config,
                    const DuelRunHook& hook = DuelRunHook{},
                    std::optional<std::uint64_t> seedHashOverride = std::nullopt);

}  // namespace voyabon::duel

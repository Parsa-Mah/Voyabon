// voyabon-duel - CardForge duel state, rules and the run loop.
// The duel layer is built ON the core: it reuses core::CardInstance,
// fnv1a64/canonicalDeckString (seed derivation) and SplitMix64 (deterministic
// tie-breaks). The core stays game-agnostic; everything duel-specific lives
// here (EV-08 / EV-24).
//
// Duel rules (tick = 1 applied action; see documents/engine-design.md §5.4c
// for the full effect queue/ordering contract):
//   - createDuel deals up to startingHand cards to each player at match init
//     and begins player 1's first turn (mana refill).
//   - Main phase (stack empty): the active player may play an affordable card
//     (1 tick) or end their turn (1 tick).
//   - Playing a card puts it on the stack, spends its mana cost, and advances
//     the tick. Sorcery-timed cards can only be played in the main phase;
//     instant-timed cards can also be played whenever their controller holds
//     priority while the stack is non-empty. Priority passes automatically
//     when the priority holder has no affordable instant in hand (implicit
//     passes do not advance the tick and are not replay actions). When both
//     players pass consecutively, the top stack item resolves (LIFO). An
//     explicit PassPriority action is one tick.
//   - At the start of a player's turn their mana ceiling is
//     min(startingMana + (turn-1) * manaPerTurn, manaCap) and their pool
//     refills to it. Playing a card spends its cost; a card the player cannot
//     afford is not a legal action. A turn completes when its action's stack
//     empties: the active player draws drawPerTurn cards (skipped if the deck
//     is empty), the current player alternates, and the new turn begins.
//   - Immediate effects resolve in source order: `damage` and `heal` target
//     self or enemy (HP floors at 0 and heals cap at maxHp), and `draw` pulls
//     cards from the target player's deck. `trigger` records are static
//     abilities active from the played pile; `continuous` records are static
//     additive modifiers from the played pile. A resolving card enters its
//     controller's played pile after its effect batch.
//   - A player at 0 HP loses; if both players are at 0 after a resolution, the
//     active player loses (self-destruct backfires). A tick-cap hit or both
//     players running dry (with an empty stack) ends the match as "timeout".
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
    std::string id;                          // e.g. "player-1"
    std::int32_t hp = 0;                     // current HP (>= 0)
    std::uint32_t mana = 0;                  // mana available this turn
    std::uint32_t maxMana = 0;               // mana ceiling this turn
    std::uint32_t turnsTaken = 0;            // turns started (mana ramp counter)
    std::vector<core::CardInstance> hand;    // playable instances in hand
    std::vector<core::CardInstance> deck;    // remaining deck instances
    std::vector<core::CardInstance> played;  // cards used during the match

    nlohmann::json toJSON() const;
    static std::expected<DuelPlayer, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// One item on the LIFO resolution stack: a played card waiting to resolve or
/// a triggered ability created by an event. `effectIndex` indexes the source
/// card's top-level effects array for a Trigger item.
struct StackItem {
    enum class Kind { Card, Trigger };

    Kind kind = Kind::Card;
    std::int32_t controller = 0;   // player index that controls the item
    std::string cardId;            // card definition id
    std::uint32_t instanceId = 0;  // card instance (for Card items / source traceability)
    std::uint32_t effectIndex = 0; // Trigger items: index into source card effects

    nlohmann::json toJSON() const;
    static std::expected<StackItem, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// Hard bounds that keep stack/trigger resolution finite and serialized state
/// bounded.
inline constexpr std::size_t kMaxStackItems = 1024;
inline constexpr std::uint32_t kMaxResolutionSteps = 4096;

/// Live duel state. Session identity (tick + seed hash) matches the core
/// convention; all game-specific data lives here. Stack/priority fields are
/// serialized only while the stack is non-empty, so legacy states (and their
/// FNV-1a checksums) are byte-identical.
struct DuelState {
    std::uint64_t tickCount = 0;
    std::uint64_t seedHash = 0;  // hash of canonical deck contents
    std::vector<DuelPlayer> players;
    std::int32_t currentPlayer = 0;  // index into players (active player)
    std::int32_t winner = -1;        // -1 = undecided, else player index
    std::int32_t maxHp = 0;          // starting/max HP (heal ceiling)
    std::uint32_t drawPerTurn = 1;   // cards drawn for the acting player (from config)
    std::uint32_t startingMana = 1;  // mana on a player's first turn (from config)
    std::uint32_t manaPerTurn = 1;   // mana ceiling growth per turn (from config)
    std::uint32_t manaCap = 10;      // maximum mana ceiling (from config)

    std::vector<StackItem> stack;       // bottom -> top; back() resolves next
    std::int32_t priorityPlayer = -1;   // holder of priority; main phase = currentPlayer
    std::uint32_t consecutivePasses = 0;  // passes since the last stack change (0/1)
    bool turnCompletionPending = false;   // emptying the stack completes the active turn

    nlohmann::json toJSON() const;
    static std::expected<DuelState, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// Deterministic per-tick state checksum: FNV-1a 64 of the canonical state JSON
/// (the same serializer used by checkpoints and replays). Two states with the
/// same content always produce the same checksum across builds; a changed tick,
/// player, hand, mana pool, or winner changes it.
std::uint64_t stateChecksum(const DuelState& state);

/// Hex form used by replay logs and divergence reports ("0x" + 16 lowercase
/// hex digits, matching core::formatHashHex).
std::string stateChecksumHex(const DuelState& state);

enum class DuelActionType { PlayCard, EndTurn, PassPriority };

struct DuelAction {
    DuelActionType type = DuelActionType::EndTurn;
    std::string cardId;            // card definition id (PlayCard only)
    std::uint32_t instanceId = 0;  // card instance id (PlayCard only)

    nlohmann::json toJSON() const;
};

/// Player index that would act next: the active player in the main phase, or
/// the priority holder while the stack is non-empty. Used by replay logs,
/// policies, and adapters to attribute the next action consistently.
std::int32_t actingPlayerIndex(const DuelState& state);

/// Create the initial duel state: seed derived from the canonical deck
/// contents (or an explicit override - used by mass-simulation to vary the
/// seed per match), starting hands dealt (up to startingHand cards each).
/// Errors only on mismatched player/deck assignment (unparseable config);
/// pre-validated projects never reach this failure.
std::expected<DuelState, core::ErrorRecord>
createDuel(const core::Project& project, const DuelConfig& config,
           std::optional<std::uint64_t> seedHashOverride = std::nullopt);

/// All legal actions for the acting player. Main phase (stack empty): one play
/// action per affordable hand card (cost <= current mana, any timing) plus the
/// always-legal end-turn action. Response window (stack non-empty): one play
/// action per affordable instant-timed hand card plus PassPriority. The project
/// is needed because costs and timings live in card definitions.
std::vector<DuelAction> getLegalActions(const DuelState& state, const core::Project& project);

/// Deterministic policy (see EV-24/EV-38/EV-40, extended EV-144): scores each
/// affordable play by its declared immediate impact - enemy damage (weighted
/// 2x), self-damage (2x penalty), self-heal capped by missing HP, healing given
/// to the enemy (a penalty), and card draw - then picks the highest score,
/// tie-broken by lowest cost and then by a seeded SplitMix64 hash of (tick,
/// actingPlayer, cardId). A play that scores 0 or less is not chosen: the
/// policy ends the turn in the main phase, or passes priority while the stack
/// is non-empty. Unaffordable cards are never chosen because they are not
/// legal actions.
DuelAction chooseAction(const DuelState& state, const core::Project& project);

/// Summary of a card's declared effects, split for replay/UI purposes.
struct CardEffectSummary {
    std::int32_t damage = 0;  // enemy-targeted damage
    std::int32_t heal = 0;    // self-targeted heal
    std::int32_t draw = 0;    // cards drawn by the acting player
};

/// Declared effect summary of a card (0s when the card is unknown or invalid).
CardEffectSummary cardEffectSummary(const core::Project& project, const std::string& cardId);

/// Total enemy damage a card definition deals (sum of its enemy-targeted
/// `damage` effects). Kept as the narrow compatibility helper.
std::int32_t damageDealtByCard(const core::Project& project, const std::string& cardId);

/// Apply one action and return the new state (or an error record). Implements
/// the priority/stack interaction model: playing a card pays its cost, puts it
/// on the stack, and fires card_played triggers; priority passes automatically
/// when the priority holder has no affordable instant, and both-pass resolution
/// pops the stack LIFO. Immediate effects resolve in source order with static
/// continuous modifiers applied (clamped to [0, kMaxDamage]); triggered effects
/// caused by a batch go on the stack after the batch in deterministic APNAP
/// order. Resolution is bounded by kMaxResolutionSteps (an exceeded budget is a
/// structured "resolution-limit-exceeded" error). The tick clock advances once
/// per applied action; when the turn's stack empties the active player draws,
/// the current player alternates and the new turn begins. Playing a card the
/// acting player cannot afford is rejected with "insufficient-mana";
/// unknown/malformed effects are rejected rather than ignored.
std::expected<DuelState, core::ErrorRecord>
applyAction(const DuelState& state, const DuelAction& action, const core::Project& project);

/// One replay entry (one applied action).
struct ReplayEntry {
    std::uint64_t tick = 0;
    std::string player;       // player id who acted
    std::string action;       // "play" | "end_turn" | "pass"
    std::string cardId;       // empty for end_turn/pass
    std::int32_t damage = 0;  // enemy damage the played card dealt
    std::int32_t heal = 0;    // self heal the played card applied
    std::int32_t draw = 0;    // cards the played card drew for the actor

    nlohmann::json toJSON() const;
};

/// The outcome of a fully played match.
struct DuelSummary {
    bool ok = false;          // false when the run could not complete
    core::ErrorRecord error;  // set when !ok
    DuelState state;          // final state
    std::vector<ReplayEntry> replay;
    std::string winner;  // player id, or "timeout" when undecided
    std::string reason;  // "eliminated" | "max_ticks" | "stalemate" | ""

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
    std::function<void(const DuelAction& action, const DuelState& before, const DuelState& after)>
        onAction;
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

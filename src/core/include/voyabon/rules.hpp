// voyabon-core - deterministic tick-clock action API (black box).
//
// Ownership decision (EV-43): voyabon-duel is the current game engine;
// voyabon-core is the deterministic library it builds on (fixed-point, RNG,
// JSON, tick clock). The core keeps the rules-engine shape -
// getLegalActions() -> applyAction() - but its only action is "advance";
// game actions live in the duel layer. No UI, no rendering coupled in.
#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/project.hpp"
#include "voyabon/types.hpp"

namespace voyabon::core {

/// A single structured action. Type is game-agnostic in the core; the core
/// defines one legal action for now: "advance" (advance the tick clock).
struct Action {
    std::string type;
    std::uint64_t ticks;

    Action() : type("advance"), ticks(1) {}
    Action(std::string type_in, std::uint64_t ticks_in = 1)
        : type(std::move(type_in)), ticks(ticks_in) {}

    nlohmann::json toJSON() const;
    static std::expected<Action, ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// Get all legal actions available in the current state (pure function).
std::vector<Action> getLegalActions(const EngineState& state);

/// Apply an action and return the new state (or an error record).
/// Deterministic: same state + same action always yields the same result.
std::expected<EngineState, ErrorRecord> applyAction(const EngineState& state, const Action& action);

/// Advance the tick clock by N ticks (convenience over repeated applyAction(1)).
/// Invariant: advance(state, N) == N single-tick advances (tested).
std::expected<EngineState, ErrorRecord> advance(const EngineState& state, std::uint64_t ticks);

/// Build the initial state for a validated project (tick 0, seeded RNG seed,
/// players from the match config, empty hands and board).
EngineState createInitialState(const Project& project);

/// Canonical serialization of deck contents (sorted decks, sorted entries) -
/// the immutable session input hashed for the PRNG seed.
std::string canonicalDeckString(const Project& project);

}  // namespace voyabon::core

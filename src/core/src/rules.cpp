// voyabon-core - deterministic tick-clock action API implementation.
#include "voyabon/rules.hpp"

#include <limits>

#include "voyabon/hash.hpp"
#include "voyabon/project.hpp"

namespace voyabon::core {

// --- Action ----------------------------------------------------------------

nlohmann::json Action::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["ticks"] = ticks;
    json["type"] = type;
    return json;
}

std::expected<Action, ErrorRecord> Action::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(ErrorRecord("invalid-type", "action must be an object",
                                           nlohmann::json{{"expected", "object"}}));
    }
    auto typeIt = json.find("type");
    if (typeIt == json.end() || !typeIt->is_string() || typeIt->get<std::string>().empty()) {
        return std::unexpected(ErrorRecord("missing-required-field",
                                           "action requires a non-empty string 'type'",
                                           nlohmann::json{{"field", "type"}}));
    }
    std::uint64_t ticks = 1;
    auto ticksIt = json.find("ticks");
    if (ticksIt != json.end()) {
        if (!ticksIt->is_number_integer() || ticksIt->get<std::int64_t>() < 1) {
            return std::unexpected(ErrorRecord("out-of-range",
                                               "action 'ticks' must be an integer >= 1",
                                               nlohmann::json{{"field", "ticks"}}));
        }
        ticks = static_cast<std::uint64_t>(ticksIt->get<std::int64_t>());
    }
    return Action(typeIt->get<std::string>(), ticks);
}

// --- Rules API --------------------------------------------------------------

std::vector<Action> getLegalActions(const EngineState& /*state*/) {
    // The core defines one legal action: advance the tick clock by 1.
    // Game actions (play a card, end turn, ...) live in voyabon-duel (EV-43).
    return {Action("advance", 1)};
}

std::expected<EngineState, ErrorRecord> applyAction(const EngineState& state,
                                                    const Action& action) {
    if (action.type != "advance") {
        return std::unexpected(ErrorRecord("unknown-action", "unknown action type: " + action.type,
                                           nlohmann::json{{"action_type", action.type}}));
    }
    // Advance the tick clock.
    std::uint64_t newTicks = state.tickCount + action.ticks;  // no wrap: ticks >= 1
    if (newTicks < state.tickCount) {                         // overflow guard
        return std::unexpected(
            ErrorRecord("out-of-range", "tick count overflow",
                        nlohmann::json{{"tick_count", state.tickCount}, {"ticks", action.ticks}}));
    }
    return EngineState(newTicks, state.seedHash, state.players, state.board);
}

std::expected<EngineState, ErrorRecord> advance(const EngineState& state, std::uint64_t ticks) {
    // Convenience over advancing one tick at a time (same observable result).
    if (ticks == 0) {
        return EngineState(state.tickCount, state.seedHash, state.players, state.board);
    }
    if (ticks > std::numeric_limits<std::uint64_t>::max() - state.tickCount) {
        return std::unexpected(
            ErrorRecord("out-of-range", "tick count overflow",
                        nlohmann::json{{"tick_count", state.tickCount}, {"ticks", ticks}}));
    }
    return EngineState(state.tickCount + ticks, state.seedHash, state.players, state.board);
}

EngineState createInitialState(const Project& project) {
    auto seedHash = fnv1a64(canonicalDeckString(project));

    std::vector<Player> players;
    players.reserve(project.matchConfig.players);
    for (std::uint32_t i = 0; i < project.matchConfig.players; ++i) {
        players.emplace_back("player-" + std::to_string(i + 1));
    }

    return EngineState(0, seedHash, players, {});
}

}  // namespace voyabon::core

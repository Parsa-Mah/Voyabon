// voyabon-duel - duel state + rules implementation.
#include "voyabon/duel_state.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "voyabon/effects.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/rng.hpp"
#include "voyabon/rules.hpp"

namespace voyabon::duel {

namespace {

std::optional<std::int64_t> jsonInt64(const nlohmann::json& value) {
    if (value.is_number_unsigned()) {
        const auto raw = value.get<std::uint64_t>();
        if (raw > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return std::nullopt;
        }
        return static_cast<std::int64_t>(raw);
    }
    if (value.is_number_integer()) return value.get<std::int64_t>();
    return std::nullopt;
}

bool isJsonInteger(const nlohmann::json& value) {
    return value.is_number_integer() || value.is_number_unsigned();
}

bool bothPlayersEmpty(const DuelState& state) {
    for (const auto& player : state.players) {
        if (!player.hand.empty() || !player.deck.empty()) return false;
    }
    return true;
}

/// Draw up to `count` cards for a player, stopping at an empty deck.
void drawCards(DuelPlayer& player, std::int64_t count) {
    for (std::int64_t drawn = 0; drawn < count && !player.deck.empty(); ++drawn) {
        player.hand.push_back(player.deck.front());
        player.deck.erase(player.deck.begin());
    }
}

std::uint32_t tieBreakHash(const DuelState& state, int actor, const std::string& cardId) {
    // Deterministic tie-break derived from the match's immutable seed plus the
    // current game context (same inputs -> same output, forever).
    std::string key = "tiebreak|" + std::to_string(state.seedHash) + "|" +
                      std::to_string(state.tickCount) + "|" + std::to_string(actor) + "|" +
                      cardId;
    return core::SplitMix64(core::fnv1a64(key)).nextU32();
}

const core::CardDefinition* findCard(const core::Project& project, const std::string& cardId) {
    for (const auto& card : project.cards) {
        if (card.id == cardId) return &card;
    }
    return nullptr;
}

/// Begin a player's turn: ramp their mana ceiling and refill the pool.
/// Ceiling = min(startingMana + (turnsTaken - 1) * manaPerTurn, manaCap),
/// where turnsTaken is the count of turns already started by this player
/// (0 before the first call). Arithmetic is done in uint64 so no ramp value
/// can overflow.
void beginTurn(DuelState& state, int playerIndex) {
    if (playerIndex < 0 || playerIndex >= static_cast<int>(state.players.size())) return;
    auto& player = state.players[playerIndex];
    player.turnsTaken += 1;
    const std::uint64_t ramp = (static_cast<std::uint64_t>(player.turnsTaken) - 1u) *
                               static_cast<std::uint64_t>(state.manaPerTurn);
    std::uint64_t ceiling = static_cast<std::uint64_t>(state.startingMana) + ramp;
    if (ceiling > state.manaCap) ceiling = state.manaCap;
    player.maxMana = static_cast<std::uint32_t>(ceiling);
    player.mana = player.maxMana;
}

}  // namespace

// --- Serialization -----------------------------------------------------------

nlohmann::json StackItem::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["kind"] = (kind == Kind::Card) ? "card" : "trigger";
    json["controller"] = controller;
    json["card_id"] = cardId;
    json["instance_id"] = instanceId;
    if (kind == Kind::Trigger) json["effect_index"] = effectIndex;
    return json;
}

std::expected<StackItem, core::ErrorRecord> StackItem::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(core::ErrorRecord("invalid-type", "stack item must be an object",
                                                 nlohmann::json{{"expected", "object"}}));
    }
    auto kindIt = json.find("kind");
    if (kindIt == json.end() || !kindIt->is_string()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "stack item requires string 'kind'",
                                                 nlohmann::json{{"field", "kind"}}));
    }
    const std::string kindName = kindIt->get<std::string>();
    StackItem item;
    if (kindName == "card") {
        item.kind = Kind::Card;
    } else if (kindName == "trigger") {
        item.kind = Kind::Trigger;
    } else {
        return std::unexpected(core::ErrorRecord(
            "invalid-type", "stack item 'kind' must be 'card' or 'trigger'",
            nlohmann::json{{"field", "kind"}, {"value", kindName}}));
    }

    auto readIndex = [&](const char* field, std::int32_t& out) -> std::optional<core::ErrorRecord> {
        auto it = json.find(field);
        if (it == json.end() || !isJsonInteger(*it)) {
            return core::ErrorRecord("missing-required-field",
                                     std::string("stack item requires integer '") + field + "'",
                                     nlohmann::json{{"field", field}});
        }
        const auto value = jsonInt64(*it);
        if (!value.has_value() || *value < 0 ||
            *value > std::numeric_limits<std::int32_t>::max()) {
            return core::ErrorRecord("out-of-range",
                                     std::string("stack item '") + field + "' is out of range",
                                     nlohmann::json{{"field", field}});
        }
        out = static_cast<std::int32_t>(*value);
        return std::nullopt;
    };
    auto readUnsigned = [&](const char* field, std::uint32_t& out,
                            bool required) -> std::optional<core::ErrorRecord> {
        auto it = json.find(field);
        if (it == json.end()) {
            if (!required) return std::nullopt;
            return core::ErrorRecord("missing-required-field",
                                     std::string("stack item requires integer '") + field + "'",
                                     nlohmann::json{{"field", field}});
        }
        if (!isJsonInteger(*it)) {
            return core::ErrorRecord("invalid-type",
                                     std::string("stack item '") + field + "' must be an integer",
                                     nlohmann::json{{"field", field}});
        }
        const auto value = jsonInt64(*it);
        if (!value.has_value() || *value < 0 ||
            *value > static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max())) {
            return core::ErrorRecord(
                "out-of-range", std::string("stack item '") + field + "' is out of range",
                nlohmann::json{{"field", field}});
        }
        out = static_cast<std::uint32_t>(*value);
        return std::nullopt;
    };

    std::int32_t controller = 0;
    if (auto error = readIndex("controller", controller)) return std::unexpected(*error);
    item.controller = controller;

    auto cardIt = json.find("card_id");
    if (cardIt == json.end() || !cardIt->is_string() || cardIt->get<std::string>().empty()) {
        return std::unexpected(core::ErrorRecord(
            "missing-required-field", "stack item requires non-empty string 'card_id'",
            nlohmann::json{{"field", "card_id"}}));
    }
    item.cardId = cardIt->get<std::string>();
    if (auto error = readUnsigned("instance_id", item.instanceId, true)) {
        return std::unexpected(*error);
    }
    if (item.kind == Kind::Trigger) {
        if (auto error = readUnsigned("effect_index", item.effectIndex, true)) {
            return std::unexpected(*error);
        }
    }
    return item;
}

nlohmann::json DuelPlayer::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["id"] = id;
    json["hp"] = hp;
    json["mana"] = mana;
    json["max_mana"] = maxMana;
    json["turns_taken"] = turnsTaken;
    auto toArray = [](const std::vector<core::CardInstance>& instances) {
        nlohmann::json array = nlohmann::json::array();
        for (const auto& instance : instances)
            array.push_back(instance.toJSON());
        return array;
    };
    json["hand"] = toArray(hand);
    json["deck"] = toArray(deck);
    json["played"] = toArray(played);
    return json;
}

std::expected<DuelPlayer, core::ErrorRecord> DuelPlayer::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(core::ErrorRecord("invalid-type", "duel player must be an object",
                                                 nlohmann::json{{"expected", "object"}}));
    }
    auto idIt = json.find("id");
    if (idIt == json.end() || !idIt->is_string() || idIt->get<std::string>().empty()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "duel player requires a non-empty string 'id'",
                                                 nlohmann::json{{"field", "id"}}));
    }
    auto hpIt = json.find("hp");
    if (hpIt == json.end() || !hpIt->is_number_integer()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "duel player requires integer 'hp'",
                                                 nlohmann::json{{"field", "hp"}}));
    }
    auto readNonNegative = [&](const char* field,
                               std::uint32_t& out) -> std::optional<core::ErrorRecord> {
        auto it = json.find(field);
        if (it == json.end() || !it->is_number_integer() || it->get<std::int64_t>() < 0) {
            return core::ErrorRecord("missing-required-field",
                                     std::string("duel player requires non-negative integer '") +
                                         field + "'",
                                     nlohmann::json{{"field", field}});
        }
        out = static_cast<std::uint32_t>(it->get<std::int64_t>());
        return std::nullopt;
    };
    std::uint32_t mana = 0;
    std::uint32_t maxMana = 0;
    std::uint32_t turnsTaken = 0;
    if (auto error = readNonNegative("mana", mana)) return std::unexpected(*error);
    if (auto error = readNonNegative("max_mana", maxMana)) return std::unexpected(*error);
    if (auto error = readNonNegative("turns_taken", turnsTaken)) return std::unexpected(*error);
    auto parseInstances = [](const nlohmann::json& array)
        -> std::expected<std::vector<core::CardInstance>, core::ErrorRecord> {
        if (!array.is_array()) {
            return std::unexpected(core::ErrorRecord("invalid-type",
                                                     "card instance list must be an array",
                                                     nlohmann::json{{"expected", "array"}}));
        }
        std::vector<core::CardInstance> instances;
        for (const auto& item : array) {
            auto instance = core::CardInstance::fromJSON(item);
            if (!instance.has_value()) {
                return std::unexpected(instance.error());
            }
            instances.push_back(*instance);
        }
        return instances;
    };
    auto handIt = json.find("hand");
    auto deckIt = json.find("deck");
    auto playedIt = json.find("played");
    auto hand = parseInstances(handIt != json.end() ? *handIt : nlohmann::json::array());
    if (!hand.has_value()) return std::unexpected(hand.error());
    auto deck = parseInstances(deckIt != json.end() ? *deckIt : nlohmann::json::array());
    if (!deck.has_value()) return std::unexpected(deck.error());
    auto played = parseInstances(playedIt != json.end() ? *playedIt : nlohmann::json::array());
    if (!played.has_value()) return std::unexpected(played.error());

    DuelPlayer player;
    player.id = idIt->get<std::string>();
    player.hp = hpIt->get<std::int32_t>();
    player.mana = mana;
    player.maxMana = maxMana;
    player.turnsTaken = turnsTaken;
    player.hand = *hand;
    player.deck = *deck;
    player.played = *played;
    return player;
}

nlohmann::json DuelState::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["tick_count"] = tickCount;
    // Replay format v4 serializes the 64-bit seed as a hex string so
    // JavaScript and other IEEE-754 clients do not lose precision.
    json["seed_hash"] = core::formatHashHex(seedHash);
    json["max_hp"] = maxHp;
    json["draw_per_turn"] = drawPerTurn;
    json["starting_mana"] = startingMana;
    json["mana_per_turn"] = manaPerTurn;
    json["mana_cap"] = manaCap;
    json["current_player"] = currentPlayer;
    json["winner"] = winner;
    nlohmann::json playerArray = nlohmann::json::array();
    for (const auto& player : players)
        playerArray.push_back(player.toJSON());
    json["players"] = playerArray;
    // Interaction-model fields are emitted only while the stack is non-empty.
    // Legacy states therefore keep their exact canonical bytes and checksums.
    if (!stack.empty()) {
        nlohmann::json stackArray = nlohmann::json::array();
        for (const auto& item : stack)
            stackArray.push_back(item.toJSON());
        json["stack"] = std::move(stackArray);
        json["priority_player"] = priorityPlayer;
        json["passes"] = consecutivePasses;
        json["turn_pending"] = turnCompletionPending;
    }
    return json;
}

std::expected<DuelState, core::ErrorRecord> DuelState::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(core::ErrorRecord("invalid-type", "duel state must be an object",
                                                 nlohmann::json{{"expected", "object"}}));
    }
    auto tickIt = json.find("tick_count");
    if (tickIt == json.end() || !tickIt->is_number_integer() || tickIt->get<std::int64_t>() < 0) {
        return std::unexpected(core::ErrorRecord(
            "missing-required-field", "duel state requires non-negative integer 'tick_count'",
            nlohmann::json{{"field", "tick_count"}}));
    }
    auto seedIt = json.find("seed_hash");
    if (seedIt == json.end()) {
        return std::unexpected(core::ErrorRecord(
            "missing-required-field", "duel state requires 'seed_hash' (hex string)",
            nlohmann::json{{"field", "seed_hash"}}));
    }
    std::uint64_t parsedSeedHash = 0;
    if (seedIt->is_string()) {
        const auto parsed = core::hashFromHex(seedIt->get<std::string>());
        if (!parsed.has_value()) {
            return std::unexpected(core::ErrorRecord(
                "invalid-type", "duel state 'seed_hash' must be a 16-digit hex string",
                nlohmann::json{{"field", "seed_hash"}}));
        }
        parsedSeedHash = *parsed;
    } else if (seedIt->is_number_unsigned()) {
        // Legacy numeric form (replay format v2/v3 and pre-v4 snapshots).
        parsedSeedHash = seedIt->get<std::uint64_t>();
    } else if (seedIt->is_number_integer()) {
        const auto signedSeed = seedIt->get<std::int64_t>();
        if (signedSeed < 0) {
            return std::unexpected(core::ErrorRecord(
                "invalid-type", "duel state 'seed_hash' must not be negative",
                nlohmann::json{{"field", "seed_hash"}}));
        }
        parsedSeedHash = static_cast<std::uint64_t>(signedSeed);
    } else {
        return std::unexpected(core::ErrorRecord(
            "invalid-type", "duel state 'seed_hash' must be a hex string or non-negative integer",
            nlohmann::json{{"field", "seed_hash"}}));
    }
    auto drawIt = json.find("draw_per_turn");
    if (drawIt == json.end() || !drawIt->is_number_integer() || drawIt->get<std::int64_t>() < 0) {
        return std::unexpected(core::ErrorRecord(
            "missing-required-field", "duel state requires non-negative integer 'draw_per_turn'",
            nlohmann::json{{"field", "draw_per_turn"}}));
    }
    // max_hp was added in Phase 2 (EV-40). Missing means a pre-effects state:
    // default it from the players so old replays/checkpoints still load.
    std::optional<std::int32_t> parsedMaxHp;
    auto maxHpIt = json.find("max_hp");
    if (maxHpIt != json.end()) {
        if (!maxHpIt->is_number_integer() || maxHpIt->get<std::int64_t>() < 1 ||
            maxHpIt->get<std::int64_t>() > kMaxHp) {
            return std::unexpected(core::ErrorRecord(
                "invalid-type",
                "duel state 'max_hp' must be an integer in [1, " + std::to_string(kMaxHp) + "]",
                nlohmann::json{{"field", "max_hp"}}));
        }
        parsedMaxHp = static_cast<std::int32_t>(maxHpIt->get<std::int64_t>());
    }
    auto startingManaIt = json.find("starting_mana");
    if (startingManaIt == json.end() || !startingManaIt->is_number_integer() ||
        startingManaIt->get<std::int64_t>() < 0) {
        return std::unexpected(core::ErrorRecord(
            "missing-required-field", "duel state requires non-negative integer 'starting_mana'",
            nlohmann::json{{"field", "starting_mana"}}));
    }
    auto manaPerTurnIt = json.find("mana_per_turn");
    if (manaPerTurnIt == json.end() || !manaPerTurnIt->is_number_integer() ||
        manaPerTurnIt->get<std::int64_t>() < 0) {
        return std::unexpected(core::ErrorRecord(
            "missing-required-field", "duel state requires non-negative integer 'mana_per_turn'",
            nlohmann::json{{"field", "mana_per_turn"}}));
    }
    auto manaCapIt = json.find("mana_cap");
    if (manaCapIt == json.end() || !manaCapIt->is_number_integer() ||
        manaCapIt->get<std::int64_t>() < 1) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "duel state requires integer 'mana_cap' >= 1",
                                                 nlohmann::json{{"field", "mana_cap"}}));
    }
    auto currentIt = json.find("current_player");
    if (currentIt == json.end() || !currentIt->is_number_integer()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "duel state requires integer 'current_player'",
                                                 nlohmann::json{{"field", "current_player"}}));
    }
    auto winnerIt = json.find("winner");
    if (winnerIt == json.end() || !winnerIt->is_number_integer()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "duel state requires integer 'winner'",
                                                 nlohmann::json{{"field", "winner"}}));
    }
    auto playersIt = json.find("players");
    if (playersIt == json.end() || !playersIt->is_array()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "duel state requires an array 'players'",
                                                 nlohmann::json{{"field", "players"}}));
    }

    DuelState state;
    state.tickCount = static_cast<std::uint64_t>(tickIt->get<std::int64_t>());
    state.seedHash = parsedSeedHash;
    state.drawPerTurn = static_cast<std::uint32_t>(drawIt->get<std::int64_t>());
    state.startingMana = static_cast<std::uint32_t>(startingManaIt->get<std::int64_t>());
    state.manaPerTurn = static_cast<std::uint32_t>(manaPerTurnIt->get<std::int64_t>());
    state.manaCap = static_cast<std::uint32_t>(manaCapIt->get<std::int64_t>());
    state.currentPlayer = currentIt->get<std::int32_t>();
    state.winner = winnerIt->get<std::int32_t>();
    for (const auto& playerJson : *playersIt) {
        auto player = DuelPlayer::fromJSON(playerJson);
        if (!player.has_value()) {
            return std::unexpected(player.error());
        }
        state.players.push_back(*player);
    }
    if (state.currentPlayer >= static_cast<int>(state.players.size()) || state.currentPlayer < -1) {
        return std::unexpected(
            core::ErrorRecord("invalid-state", "current player out of range",
                              nlohmann::json{{"current_player", state.currentPlayer}}));
    }
    if (state.winner >= static_cast<int>(state.players.size()) || state.winner < -1) {
        return std::unexpected(core::ErrorRecord("invalid-state", "winner player out of range",
                                                 nlohmann::json{{"winner", state.winner}}));
    }
    if (parsedMaxHp.has_value()) {
        state.maxHp = *parsedMaxHp;
    } else {
        std::int32_t maxHp = 1;
        for (const auto& player : state.players)
            maxHp = std::max(maxHp, player.hp);
        state.maxHp = maxHp;
    }

    // Interaction-model fields (replay format v5+). Absent in legacy states:
    // default to a main-phase state with an empty stack.
    auto stackIt = json.find("stack");
    if (stackIt != json.end()) {
        if (!stackIt->is_array()) {
            return std::unexpected(core::ErrorRecord("invalid-type",
                                                     "duel state 'stack' must be an array",
                                                     nlohmann::json{{"field", "stack"}}));
        }
        if (stackIt->size() > kMaxStackItems) {
            return std::unexpected(core::ErrorRecord(
                "out-of-range",
                "duel state 'stack' exceeds the maximum of " + std::to_string(kMaxStackItems) +
                    " items",
                nlohmann::json{{"field", "stack"}, {"maximum", kMaxStackItems}}));
        }
        for (const auto& itemJson : *stackIt) {
            auto item = StackItem::fromJSON(itemJson);
            if (!item.has_value()) return std::unexpected(item.error());
            if (item->controller < 0 || item->controller >= static_cast<int>(state.players.size())) {
                return std::unexpected(core::ErrorRecord(
                    "invalid-state", "stack item controller is out of range",
                    nlohmann::json{{"controller", item->controller}}));
            }
            state.stack.push_back(*item);
        }
    }
    if (!state.stack.empty()) {
        auto priorityIt = json.find("priority_player");
        if (priorityIt == json.end() || !isJsonInteger(*priorityIt)) {
            return std::unexpected(core::ErrorRecord(
                "missing-required-field", "non-empty stack requires integer 'priority_player'",
                nlohmann::json{{"field", "priority_player"}}));
        }
        const auto priority = jsonInt64(*priorityIt);
        if (!priority.has_value() || *priority < 0 ||
            *priority >= static_cast<std::int64_t>(state.players.size())) {
            return std::unexpected(core::ErrorRecord("invalid-state",
                                                     "priority_player out of range",
                                                     nlohmann::json{{"field", "priority_player"}}));
        }
        state.priorityPlayer = static_cast<std::int32_t>(*priority);

        auto passesIt = json.find("passes");
        if (passesIt == json.end() || !isJsonInteger(*passesIt)) {
            return std::unexpected(core::ErrorRecord(
                "missing-required-field", "non-empty stack requires integer 'passes'",
                nlohmann::json{{"field", "passes"}}));
        }
        const auto passes = jsonInt64(*passesIt);
        if (!passes.has_value() || *passes < 0 || *passes > 1) {
            return std::unexpected(core::ErrorRecord(
                "invalid-type", "duel state 'passes' must be 0 or 1",
                nlohmann::json{{"field", "passes"}}));
        }
        state.consecutivePasses = static_cast<std::uint32_t>(*passes);

        auto pendingIt = json.find("turn_pending");
        if (pendingIt == json.end() || !pendingIt->is_boolean()) {
            return std::unexpected(core::ErrorRecord(
                "missing-required-field", "non-empty stack requires boolean 'turn_pending'",
                nlohmann::json{{"field", "turn_pending"}}));
        }
        state.turnCompletionPending = pendingIt->get<bool>();
    } else {
        state.priorityPlayer = state.currentPlayer;
        state.consecutivePasses = 0;
        state.turnCompletionPending = false;
    }
    return state;
}

std::uint64_t stateChecksum(const DuelState& state) {
    // Hash the legacy numeric seed_hash encoding so checksums stay identical
    // across the replay v4 hex serialization change; old v3 logs still verify.
    nlohmann::json canonical = state.toJSON();
    canonical["seed_hash"] = state.seedHash;
    return core::fnv1a64(canonical.dump());
}

std::string stateChecksumHex(const DuelState& state) {
    return core::formatHashHex(stateChecksum(state));
}

nlohmann::json DuelAction::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    if (type == DuelActionType::PlayCard) {
        json["action"] = "play";
        json["card_id"] = cardId;
        json["instance_id"] = instanceId;
    } else if (type == DuelActionType::PassPriority) {
        json["action"] = "pass";
    } else {
        json["action"] = "end_turn";
    }
    return json;
}

std::int32_t actingPlayerIndex(const DuelState& state) {
    if (state.stack.empty()) return state.currentPlayer;
    if (state.priorityPlayer >= 0 &&
        state.priorityPlayer < static_cast<std::int32_t>(state.players.size())) {
        return state.priorityPlayer;
    }
    return state.currentPlayer;
}

nlohmann::json ReplayEntry::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["action"] = action;
    json["player"] = player;
    json["tick"] = tick;
    if (!cardId.empty()) json["card_id"] = cardId;
    if (damage > 0) json["damage"] = damage;
    if (heal > 0) json["heal"] = heal;
    if (draw > 0) json["draw"] = draw;
    return json;
}

nlohmann::json DuelSummary::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["valid"] = ok;
    if (!ok) {
        json["errors"] = nlohmann::json::array({error.toJSON()});
        return json;
    }
    json["winner"] = winner;
    json["reason"] = reason;
    json["turn_count"] = state.tickCount;
    nlohmann::json finalHp = nlohmann::json({});
    for (const auto& player : state.players)
        finalHp[player.id] = player.hp;
    json["final_hp"] = finalHp;
    json["replay"] = nlohmann::json::array();
    for (const auto& entry : replay)
        json["replay"].push_back(entry.toJSON());
    return json;
}

// --- Initial state -----------------------------------------------------------

std::expected<DuelState, core::ErrorRecord>
createDuel(const core::Project& project, const DuelConfig& config,
           std::optional<std::uint64_t> seedHashOverride) {
    const auto& players = project.matchConfig.players;
    if (config.deckIds.size() != static_cast<std::size_t>(players)) {
        return std::unexpected(
            core::ErrorRecord("invalid-type",
                              "deck_ids must list exactly one deck per player (" +
                                  std::to_string(players) + " players)",
                              nlohmann::json{{"deck_ids", config.deckIds}}));
    }
    // Defense in depth (D-03): reject out-of-range stats before any cast.
    if (config.hp < 1 || config.hp > kMaxHp) {
        return std::unexpected(core::ErrorRecord(
            "out-of-range", "duel config 'hp' must be in [1, " + std::to_string(kMaxHp) + "]",
            nlohmann::json{{"field", "hp"}, {"value", config.hp}}));
    }
    if (config.startingHand > kMaxStartingHand) {
        return std::unexpected(core::ErrorRecord(
            "out-of-range",
            "duel config 'starting_hand' must be <= " + std::to_string(kMaxStartingHand),
            nlohmann::json{{"field", "starting_hand"}, {"value", config.startingHand}}));
    }
    if (config.drawPerTurn > kMaxDrawPerTurn) {
        return std::unexpected(core::ErrorRecord(
            "out-of-range",
            "duel config 'draw_per_turn' must be <= " + std::to_string(kMaxDrawPerTurn),
            nlohmann::json{{"field", "draw_per_turn"}, {"value", config.drawPerTurn}}));
    }
    if (config.startingMana > kMaxMana) {
        return std::unexpected(core::ErrorRecord(
            "out-of-range", "duel config 'starting_mana' must be <= " + std::to_string(kMaxMana),
            nlohmann::json{{"field", "starting_mana"}, {"value", config.startingMana}}));
    }
    if (config.manaPerTurn > kMaxMana) {
        return std::unexpected(core::ErrorRecord(
            "out-of-range", "duel config 'mana_per_turn' must be <= " + std::to_string(kMaxMana),
            nlohmann::json{{"field", "mana_per_turn"}, {"value", config.manaPerTurn}}));
    }
    if (config.manaCap < 1 || config.manaCap > kMaxMana) {
        return std::unexpected(core::ErrorRecord(
            "out-of-range",
            "duel config 'mana_cap' must be in [1, " + std::to_string(kMaxMana) + "]",
            nlohmann::json{{"field", "mana_cap"}, {"value", config.manaCap}}));
    }

    // Seed: the same immutable input the core uses (canonical deck contents).
    const std::uint64_t seedHash =
        seedHashOverride ? *seedHashOverride : core::fnv1a64(core::canonicalDeckString(project));

    DuelState state;
    state.tickCount = 0;
    state.seedHash = seedHash;
    state.maxHp = static_cast<std::int32_t>(config.hp);
    state.drawPerTurn = config.drawPerTurn;
    state.startingMana = config.startingMana;
    state.manaPerTurn = config.manaPerTurn;
    state.manaCap = config.manaCap;

    std::uint32_t nextInstanceId = 1;
    for (std::uint32_t i = 0; i < players; ++i) {
        const core::Deck* deck = nullptr;
        for (const auto& candidate : project.decks) {
            if (candidate.id == config.deckIds[i]) {
                deck = &candidate;
                break;
            }
        }
        if (deck == nullptr) {
            return std::unexpected(
                core::ErrorRecord("unresolvable-reference",
                                  "duel config references unknown deck id: " + config.deckIds[i],
                                  nlohmann::json{{"deck_id", config.deckIds[i]}}));
        }

        // Expand the deck into deterministic instance ids (sequential, in deck order).
        std::vector<core::CardInstance> deckInstances;
        for (const auto& entry : deck->cards) {
            for (std::uint32_t copy = 0; copy < entry.quantity; ++copy) {
                deckInstances.emplace_back(nextInstanceId++, entry.cardId);
            }
        }

        DuelPlayer player;
        player.id = "player-" + std::to_string(i + 1);
        player.hp = static_cast<std::int32_t>(config.hp);
        player.mana = 0;
        player.maxMana = 0;
        player.turnsTaken = 0;

        const auto dealCount =
            std::min(static_cast<std::size_t>(config.startingHand), deckInstances.size());
        player.hand.assign(deckInstances.begin(), deckInstances.begin() + dealCount);
        player.deck.assign(deckInstances.begin() + dealCount, deckInstances.end());
        state.players.push_back(player);
    }

    state.currentPlayer = 0;
    state.priorityPlayer = state.currentPlayer;
    // Player 1's first turn begins immediately: ramp + refill their mana.
    beginTurn(state, state.currentPlayer);
    return state;
}

// --- Rules API ----------------------------------------------------------------

std::vector<DuelAction> getLegalActions(const DuelState& state, const core::Project& project) {
    std::vector<DuelAction> actions;
    // The duel layer is exactly two-player; reject malformed/deserialized
    // states before action/index logic assumes an opponent exists.
    if (state.players.size() != 2) return actions;
    if (!state.stack.empty()) {
        // Response window: only the priority holder acts, and only with
        // instant-timed affordable cards (or PassPriority).
        if (state.priorityPlayer < 0 ||
            state.priorityPlayer >= static_cast<int>(state.players.size())) {
            return actions;
        }
        const auto& actor = state.players[state.priorityPlayer];
        for (const auto& instance : actor.hand) {
            const auto* definition = findCard(project, instance.cardId);
            if (definition == nullptr) continue;
            if (definition->timing != "instant") continue;
            if (static_cast<std::int64_t>(definition->cost) >
                static_cast<std::int64_t>(actor.mana)) {
                continue;
            }
            actions.push_back({DuelActionType::PlayCard, instance.cardId, instance.instanceId});
        }
        actions.push_back({DuelActionType::PassPriority, "", 0});
        return actions;
    }
    if (state.currentPlayer < 0 || state.currentPlayer >= static_cast<int>(state.players.size())) {
        return actions;
    }
    const auto& actor = state.players[state.currentPlayer];
    for (const auto& instance : actor.hand) {
        const auto* definition = findCard(project, instance.cardId);
        // A card with no definition cannot be priced, so it is not playable.
        if (definition == nullptr) continue;
        // Cost gates playability: unaffordable cards are not legal actions.
        if (static_cast<std::int64_t>(definition->cost) > static_cast<std::int64_t>(actor.mana)) {
            continue;
        }
        actions.push_back({DuelActionType::PlayCard, instance.cardId, instance.instanceId});
    }
    actions.push_back({DuelActionType::EndTurn, "", 0});
    return actions;
}

namespace {

/// Deterministic heuristic score for one affordable play. Damage to the enemy
/// is weighted 2x; self-damage is a 2x penalty; self-heal counts only for the
/// HP actually missing; healing the enemy is a penalty; drawing is worth one
/// point per card. Pure function of state + project.
std::int64_t scorePlay(const DuelState& state, const core::Project& project, int actor,
                       const std::string& cardId) {
    if (state.players.size() != 2 || actor < 0 || actor >= 2) return 0;
    const auto* definition = findCard(project, cardId);
    if (definition == nullptr) return 0;
    auto parsed = parseCardEffects(*definition);
    if (!parsed.has_value()) return 0;
    const auto totals = sumEffects(*parsed);

    const int enemy = 1 - actor;
    const std::int64_t hpCap = state.maxHp > 0 ? state.maxHp : kMaxHp;
    const auto missingHp = [&](int index) {
        return std::max<std::int64_t>(0, hpCap - state.players[index].hp);
    };
    const std::int64_t effectiveSelfHeal = std::min(totals.heal, missingHp(actor));
    const std::int64_t effectiveEnemyHeal = std::min(totals.enemyHeal, missingHp(enemy));

    return 2 * (totals.damage - totals.selfDamage) + (effectiveSelfHeal - effectiveEnemyHeal) +
           (totals.draw - totals.enemyDraw);
}

}  // namespace

DuelAction chooseAction(const DuelState& state, const core::Project& project) {
    auto actions = getLegalActions(state, project);
    const bool responseWindow = !state.stack.empty();
    const int actor = actingPlayerIndex(state);
    DuelAction best = responseWindow ? DuelAction{DuelActionType::PassPriority, "", 0}
                                     : DuelAction{DuelActionType::EndTurn, "", 0};
    bool bestIsPlay = false;
    std::int64_t bestScore = 0;
    int bestCost = 0;
    std::uint32_t bestHash = 0;

    for (const auto& action : actions) {
        if (action.type != DuelActionType::PlayCard) continue;
        const auto* definition = findCard(project, action.cardId);
        const int cost = definition ? definition->cost : 0;
        const std::int64_t score = scorePlay(state, project, actor, action.cardId);
        // A play that gains nothing (e.g. a heal at full HP) is not chosen;
        // ending the turn (or passing priority) is at least as good and saves
        // the card.
        if (score <= 0) continue;
        const std::uint32_t hash = tieBreakHash(state, actor, action.cardId);

        // Greedy: highest effective impact, then cheapest, then a seeded
        // tie-break. Every candidate is affordable because getLegalActions()
        // filtered them.
        const bool isBetter = !bestIsPlay || score > bestScore ||
                              (score == bestScore && cost < bestCost) ||
                              (score == bestScore && cost == bestCost && hash < bestHash);
        if (isBetter) {
            best = action;
            bestIsPlay = true;
            bestCost = cost;
            bestScore = score;
            bestHash = hash;
        }
    }
    return best;
}

CardEffectSummary cardEffectSummary(const core::Project& project, const std::string& cardId) {
    CardEffectSummary summary;
    const auto* definition = findCard(project, cardId);
    if (definition == nullptr) return summary;
    auto parsed = parseCardEffects(*definition);
    if (!parsed.has_value()) return summary;
    const auto totals = sumEffects(*parsed);
    summary.damage = static_cast<std::int32_t>(totals.damage);
    summary.heal = static_cast<std::int32_t>(totals.heal);
    summary.draw = static_cast<std::int32_t>(totals.draw);
    return summary;
}

std::int32_t damageDealtByCard(const core::Project& project, const std::string& cardId) {
    return cardEffectSummary(project, cardId).damage;
}

namespace {

/// Per-action effect cache + project reference. Parsing each card definition
/// once per action keeps continuous/trigger scans cheap without touching the
/// serialized state or determinism.
struct ResolutionContext {
    const core::Project& project;
    std::map<std::string, std::optional<std::vector<ResolvedEffect>>> cache;

    const std::optional<std::vector<ResolvedEffect>>& effectsFor(const std::string& cardId) {
        auto found = cache.find(cardId);
        if (found != cache.end()) return found->second;
        std::optional<std::vector<ResolvedEffect>> parsed;
        if (const auto* definition = findCard(project, cardId)) {
            auto result = parseCardEffects(*definition);
            if (result.has_value()) parsed = std::move(*result);
        }
        return cache.emplace(cardId, std::move(parsed)).first->second;
    }
};

bool consumeResolutionStep(std::uint32_t& remaining, core::ErrorRecord& error) {
    if (remaining == 0) {
        error = core::ErrorRecord(
            "resolution-limit-exceeded",
            "effect resolution exceeded the limit of " + std::to_string(kMaxResolutionSteps) +
                " steps in one action",
            nlohmann::json{{"limit", kMaxResolutionSteps}});
        return false;
    }
    --remaining;
    return true;
}

bool hasAffordableInstant(const DuelState& state, const core::Project& project, int player) {
    if (player < 0 || player >= static_cast<int>(state.players.size())) return false;
    const auto& actor = state.players[player];
    for (const auto& instance : actor.hand) {
        const auto* definition = findCard(project, instance.cardId);
        if (definition == nullptr) continue;
        if (definition->timing != "instant") continue;
        if (static_cast<std::int64_t>(definition->cost) <=
            static_cast<std::int64_t>(actor.mana)) {
            return true;
        }
    }
    return false;
}

/// Collect active triggered abilities matching one event, in deterministic
/// resolution order: active player's triggers first, then the non-active
/// player's; within a player, played-pile order then effect index order.
void collectTriggers(ResolutionContext& ctx, const DuelState& state, TriggerEvent event,
                     int eventSubject, std::vector<StackItem>& out) {
    for (int slot = 0; slot < 2; ++slot) {
        const int controller = (slot == 0) ? state.currentPlayer : 1 - state.currentPlayer;
        if (controller < 0 || controller >= static_cast<int>(state.players.size())) continue;
        for (const auto& instance : state.players[controller].played) {
            const auto& parsed = ctx.effectsFor(instance.cardId);
            if (!parsed.has_value()) continue;
            for (std::size_t index = 0; index < parsed->size(); ++index) {
                const auto& effect = (*parsed)[index];
                if (effect.type != EffectType::Trigger || effect.triggerEvent != event) continue;
                bool matches = false;
                switch (effect.triggerSubject) {
                    case EffectScope::Self:
                        matches = (eventSubject == controller);
                        break;
                    case EffectScope::Enemy:
                        matches = (eventSubject != controller);
                        break;
                    case EffectScope::Any:
                        matches = true;
                        break;
                }
                if (!matches) continue;
                StackItem item;
                item.kind = StackItem::Kind::Trigger;
                item.controller = controller;
                item.cardId = instance.cardId;
                item.instanceId = instance.instanceId;
                item.effectIndex = static_cast<std::uint32_t>(index);
                out.push_back(std::move(item));
            }
        }
    }
}

/// Push triggers onto the LIFO stack so the first collected trigger resolves
/// first (reverse insertion), consuming resolution budget per item.
bool pushTriggers(DuelState& state, const std::vector<StackItem>& triggers,
                  std::uint32_t& budget, core::ErrorRecord& error) {
    for (auto it = triggers.rbegin(); it != triggers.rend(); ++it) {
        if (!consumeResolutionStep(budget, error)) return false;
        if (state.stack.size() >= kMaxStackItems) {
            error = core::ErrorRecord(
                "resolution-limit-exceeded",
                "the resolution stack exceeded the maximum of " +
                    std::to_string(kMaxStackItems) + " items",
                nlohmann::json{{"limit", kMaxStackItems}});
            return false;
        }
        state.stack.push_back(*it);
    }
    return true;
}

/// If any player is at 0 HP, end the match immediately: set the winner (both
/// dead -> active player loses) and discard the remaining stack.
bool applyDeath(DuelState& state) {
    bool anyDead = false;
    for (const auto& player : state.players) {
        if (player.hp <= 0) anyDead = true;
    }
    if (!anyDead) return false;
    const int actor = state.currentPlayer;
    const int enemy = 1 - actor;
    const bool actorDead = state.players[actor].hp <= 0;
    const bool enemyDead = state.players[enemy].hp <= 0;
    state.winner = (enemyDead && !actorDead) ? actor : enemy;
    state.stack.clear();
    state.priorityPlayer = state.currentPlayer;
    state.consecutivePasses = 0;
    return true;
}

/// Apply one immediate effect for `controller`, applying that controller's
/// active continuous modifiers (clamped to [0, kMaxDamage]) and queueing any
/// triggered abilities caused by the event into `pendingTriggers`.
void applyImmediateEffect(ResolutionContext& ctx, DuelState& state, const ResolvedEffect& effect,
                          int controller, std::vector<StackItem>& pendingTriggers) {
    const int targetIndex = effect.target == EffectTarget::Self ? controller : 1 - controller;
    std::int64_t modifier = 0;
    for (const auto& instance : state.players[controller].played) {
        const auto& parsed = ctx.effectsFor(instance.cardId);
        if (!parsed.has_value()) continue;
        for (const auto& candidate : *parsed) {
            if (candidate.type != EffectType::Continuous) continue;
            if (candidate.continuousStat != effect.type) continue;
            const EffectScope relative =
                (targetIndex == controller) ? EffectScope::Self : EffectScope::Enemy;
            if (candidate.continuousTarget != EffectScope::Any &&
                candidate.continuousTarget != relative) {
                continue;
            }
            modifier += candidate.amount;
            // Legal decks/played piles keep the exact sum tiny (<= kMaxDamage per
            // card x bounded deck size); this wide defensive saturation only
            // prevents overflow from hostile/hand-crafted in-memory states.
            constexpr std::int64_t kOverflowGuard =
                std::numeric_limits<std::int64_t>::max() / 4;
            if (modifier > kOverflowGuard) modifier = kOverflowGuard;
            if (modifier < -kOverflowGuard) modifier = -kOverflowGuard;
        }
    }
    std::int64_t amount = static_cast<std::int64_t>(effect.amount) + modifier;
    if (amount < 0) amount = 0;
    if (amount > kMaxDamage) amount = kMaxDamage;

    auto& target = state.players[targetIndex];
    switch (effect.type) {
        case EffectType::Damage: {
            const std::int64_t hpBefore = target.hp;
            const std::int64_t hpAfter = std::max<std::int64_t>(0, hpBefore - amount);
            target.hp = static_cast<std::int32_t>(hpAfter);
            if (hpAfter < hpBefore) {
                collectTriggers(ctx, state, TriggerEvent::DamageTaken, targetIndex,
                                pendingTriggers);
            }
            break;
        }
        case EffectType::Heal: {
            const std::int64_t hpCap = state.maxHp > 0 ? state.maxHp : kMaxHp;
            if (static_cast<std::int64_t>(target.hp) < hpCap) {
                const std::int64_t hpAfter = std::min<std::int64_t>(
                    hpCap, static_cast<std::int64_t>(target.hp) + amount);
                target.hp = static_cast<std::int32_t>(hpAfter);
            }
            break;
        }
        case EffectType::Draw:
            drawCards(target, amount);
            break;
        case EffectType::Trigger:
        case EffectType::Continuous:
            break;
    }
}

/// Resolve the top stack item (LIFO): a card's immediate effects in source
/// order, or a trigger's nested immediate effects, then move a resolved card
/// to its controller's played pile and push pending triggers on top. Returns
/// false with a structured error on malformed references/budget exhaustion.
bool resolveStackTop(ResolutionContext& ctx, DuelState& state, std::uint32_t& budget,
                     core::ErrorRecord& error) {
    if (state.stack.empty()) return true;
    if (!consumeResolutionStep(budget, error)) return false;
    const StackItem item = state.stack.back();
    state.stack.pop_back();

    const auto& parsed = ctx.effectsFor(item.cardId);
    if (!parsed.has_value()) {
        error = core::ErrorRecord(
            "unresolvable-reference",
            "stack item references unknown or invalid card '" + item.cardId + "'",
            nlohmann::json{{"card_id", item.cardId}});
        return false;
    }

    std::vector<StackItem> pendingTriggers;
    if (item.kind == StackItem::Kind::Card) {
        for (const auto& effect : *parsed) {
            if (!isImmediateEffect(effect.type)) continue;
            applyImmediateEffect(ctx, state, effect, item.controller, pendingTriggers);
        }
        state.players[item.controller].played.emplace_back(item.instanceId, item.cardId);
    } else {
        if (item.effectIndex >= parsed->size() ||
            (*parsed)[item.effectIndex].type != EffectType::Trigger) {
            error = core::ErrorRecord(
                "invalid-state", "trigger stack item does not reference a trigger effect",
                nlohmann::json{{"card_id", item.cardId}, {"effect_index", item.effectIndex}});
            return false;
        }
        const auto& trigger = (*parsed)[item.effectIndex];
        for (const auto& nested : trigger.triggerEffects) {
            applyImmediateEffect(ctx, state, nested, item.controller, pendingTriggers);
        }
    }

    state.consecutivePasses = 0;
    if (applyDeath(state)) return true;
    if (!pushTriggers(state, pendingTriggers, budget, error)) return false;
    state.priorityPlayer = state.currentPlayer;
    state.consecutivePasses = 0;
    return true;
}

/// Advance auto-passes/resolution until either the priority holder has an
/// affordable instant to decide on or the stack becomes empty. Implicit passes
/// do not advance the tick or appear in replays.
bool settleStack(ResolutionContext& ctx, DuelState& state, std::uint32_t& budget,
                 core::ErrorRecord& error) {
    while (!state.stack.empty() && state.winner < 0) {
        if (hasAffordableInstant(state, ctx.project, state.priorityPlayer)) return true;
        if (state.consecutivePasses >= 1) {
            state.consecutivePasses = 0;
            if (!resolveStackTop(ctx, state, budget, error)) return false;
            if (state.winner >= 0) return true;
            state.priorityPlayer = state.currentPlayer;
        } else {
            state.consecutivePasses = 1;
            state.priorityPlayer = 1 - state.priorityPlayer;
        }
    }
    return true;
}

/// Finish the legacy turn-end bookkeeping after a resolution that ended the
/// match: draw for the active player and alternate (matches pre-5.4c states).
void finishMatchAfterAction(DuelState& state) {
    drawCards(state.players[state.currentPlayer], state.drawPerTurn);
    state.currentPlayer = 1 - state.currentPlayer;
    state.priorityPlayer = state.currentPlayer;
    state.consecutivePasses = 0;
    state.turnCompletionPending = false;
    state.stack.clear();
}

/// Complete the active player's turn: draw, alternate, begin the new turn
/// (mana ramp/refill), fire turn_start triggers, and settle them.
bool completeTurn(ResolutionContext& ctx, DuelState& state, std::uint32_t& budget,
                  core::ErrorRecord& error) {
    drawCards(state.players[state.currentPlayer], state.drawPerTurn);
    state.currentPlayer = 1 - state.currentPlayer;
    state.priorityPlayer = state.currentPlayer;
    state.consecutivePasses = 0;
    state.turnCompletionPending = false;
    beginTurn(state, state.currentPlayer);

    std::vector<StackItem> triggers;
    collectTriggers(ctx, state, TriggerEvent::TurnStart, state.currentPlayer, triggers);
    state.priorityPlayer = state.currentPlayer;
    state.consecutivePasses = 0;
    if (!pushTriggers(state, triggers, budget, error)) return false;
    if (!state.stack.empty()) {
        if (!settleStack(ctx, state, budget, error)) return false;
    }
    return true;
}

/// Shared post-resolution step: finish match bookkeeping on death, stop at a
/// response-window decision point, or complete the turn when the active
/// action's stack has emptied.
bool finishAction(ResolutionContext& ctx, DuelState& state, std::uint32_t& budget,
                  core::ErrorRecord& error) {
    if (state.winner >= 0) {
        if (state.turnCompletionPending) finishMatchAfterAction(state);
        state.turnCompletionPending = false;
        return true;
    }
    if (!state.stack.empty()) return true;
    if (!state.turnCompletionPending) {
        state.priorityPlayer = state.currentPlayer;
        state.consecutivePasses = 0;
        return true;
    }
    state.turnCompletionPending = false;
    return completeTurn(ctx, state, budget, error);
}

}  // namespace

std::expected<DuelState, core::ErrorRecord>
applyAction(const DuelState& state, const DuelAction& action, const core::Project& project) {
    if (state.players.empty()) {
        return std::unexpected(
            core::ErrorRecord("invalid-state", "duel has no players", nlohmann::json{{}}));
    }
    if (state.currentPlayer < 0 || state.currentPlayer >= static_cast<int>(state.players.size())) {
        return std::unexpected(
            core::ErrorRecord("invalid-state", "current player index is out of range",
                              nlohmann::json{{"current_player", state.currentPlayer}}));
    }
    if (state.winner >= 0) {
        return std::unexpected(core::ErrorRecord("invalid-state", "match is already over",
                                                 nlohmann::json{{"winner", state.winner}}));
    }
    if (state.players.size() != 2) {
        return std::unexpected(
            core::ErrorRecord("invalid-state", "the duel layer supports exactly 2 players",
                              nlohmann::json{{"players", state.players.size()}}));
    }
    if (!state.stack.empty()) {
        if (state.priorityPlayer < 0 ||
            state.priorityPlayer >= static_cast<int>(state.players.size())) {
            return std::unexpected(
                core::ErrorRecord("invalid-state", "priority player index is out of range",
                                  nlohmann::json{{"priority_player", state.priorityPlayer}}));
        }
        if (state.consecutivePasses > 1) {
            return std::unexpected(
                core::ErrorRecord("invalid-state", "duel state 'passes' must be 0 or 1",
                                  nlohmann::json{{"passes", state.consecutivePasses}}));
        }
        for (const auto& item : state.stack) {
            if (item.controller < 0 ||
                item.controller >= static_cast<std::int32_t>(state.players.size())) {
                return std::unexpected(core::ErrorRecord(
                    "invalid-state", "stack item controller is out of range",
                    nlohmann::json{{"controller", item.controller}}));
            }
        }
    }

    auto newState = state;  // copy
    ResolutionContext ctx{project, {}};
    std::uint32_t budget = kMaxResolutionSteps;

    if (action.type == DuelActionType::PlayCard) {
        const bool mainPhase = newState.stack.empty();
        const int actor = mainPhase ? newState.currentPlayer : newState.priorityPlayer;
        const int enemy = 1 - actor;

        // The card must be in the acting player's hand.
        auto& hand = newState.players[actor].hand;
        auto instanceIt =
            std::find_if(hand.begin(), hand.end(), [&](const core::CardInstance& instance) {
                return instance.instanceId == action.instanceId && instance.cardId == action.cardId;
            });
        if (instanceIt == hand.end()) {
            return std::unexpected(core::ErrorRecord(
                "invalid-action", "card instance is not in the current player's hand",
                nlohmann::json{{"instance_id", action.instanceId}}));
        }
        // Take the card out of hand before resolving effects: draw effects can
        // append to the hand and would invalidate this iterator.
        const core::CardInstance playedCard = *instanceIt;
        hand.erase(instanceIt);

        // Parse effects first: unknown/malformed effects are rejected honestly
        // rather than silently ignored, and the per-card totals are bounded.
        const auto* definition = findCard(project, action.cardId);
        if (definition == nullptr) {
            return std::unexpected(core::ErrorRecord("unresolvable-reference",
                                                     "unknown card definition id: " + action.cardId,
                                                     nlohmann::json{{"card_id", action.cardId}}));
        }
        auto effects = parseCardEffects(*definition);
        if (!effects.has_value()) return std::unexpected(effects.error());

        if (!mainPhase && definition->timing != "instant") {
            return std::unexpected(core::ErrorRecord(
                "invalid-action",
                "card '" + definition->id + "' has " + definition->timing +
                    " timing and cannot be played while the stack is not empty",
                nlohmann::json{{"card_id", definition->id},
                               {"timing", definition->timing},
                               {"reason", "timing"}}));
        }

        // Cost gates playability. getLegalActions() already hides unaffordable
        // cards; this is defense in depth for direct applyAction() callers.
        const std::int64_t cost = static_cast<std::int64_t>(definition->cost);
        const std::int64_t available = static_cast<std::int64_t>(newState.players[actor].mana);
        if (cost > available) {
            return std::unexpected(core::ErrorRecord(
                "insufficient-mana",
                "card '" + definition->id + "' costs " + std::to_string(cost) +
                    " mana but the current player has " + std::to_string(available),
                nlohmann::json{{"card_id", definition->id}, {"cost", cost}, {"mana", available}}));
        }

        // Pay the cost, move the card onto the stack, and advance the tick.
        newState.players[actor].mana = static_cast<std::uint32_t>(available - cost);
        StackItem item;
        item.kind = StackItem::Kind::Card;
        item.controller = actor;
        item.cardId = playedCard.cardId;
        item.instanceId = playedCard.instanceId;
        if (newState.stack.size() >= kMaxStackItems) {
            return std::unexpected(core::ErrorRecord(
                "resolution-limit-exceeded",
                "the resolution stack exceeded the maximum of " +
                    std::to_string(kMaxStackItems) + " items",
                nlohmann::json{{"limit", kMaxStackItems}}));
        }
        newState.stack.push_back(item);
        if (mainPhase) newState.turnCompletionPending = true;
        newState.consecutivePasses = 0;
        newState.tickCount = state.tickCount + 1;

        // card_played triggers are evaluated at play time (before the card
        // itself enters the played pile) and resolve above the card.
        std::vector<StackItem> triggers;
        collectTriggers(ctx, newState, TriggerEvent::CardPlayed, actor, triggers);
        core::ErrorRecord error;
        if (!pushTriggers(newState, triggers, budget, error)) {
            return std::unexpected(error);
        }
        newState.priorityPlayer = enemy;
        if (!settleStack(ctx, newState, budget, error)) return std::unexpected(error);
        if (!finishAction(ctx, newState, budget, error)) return std::unexpected(error);
        return newState;
    }

    if (action.type == DuelActionType::PassPriority) {
        if (newState.stack.empty()) {
            return std::unexpected(core::ErrorRecord(
                "invalid-action", "priority can only be passed while the stack is not empty",
                nlohmann::json{{}}));
        }
        const int actor = newState.priorityPlayer;
        newState.tickCount = state.tickCount + 1;
        core::ErrorRecord error;
        if (newState.consecutivePasses == 0) {
            newState.consecutivePasses = 1;
            newState.priorityPlayer = 1 - actor;
            if (!settleStack(ctx, newState, budget, error)) return std::unexpected(error);
        } else {
            // Second consecutive pass: resolve the top item now.
            newState.consecutivePasses = 0;
            if (!resolveStackTop(ctx, newState, budget, error)) return std::unexpected(error);
            if (newState.winner < 0) {
                newState.priorityPlayer = newState.currentPlayer;
                newState.consecutivePasses = 0;
                if (!settleStack(ctx, newState, budget, error)) return std::unexpected(error);
            }
        }
        if (!finishAction(ctx, newState, budget, error)) return std::unexpected(error);
        return newState;
    }

    if (action.type == DuelActionType::EndTurn) {
        if (!newState.stack.empty()) {
            return std::unexpected(core::ErrorRecord(
                "invalid-action", "cannot end the turn while the stack is not empty",
                nlohmann::json{{"stack_size", newState.stack.size()}}));
        }
        newState.tickCount = state.tickCount + 1;
        core::ErrorRecord error;
        if (!completeTurn(ctx, newState, budget, error)) return std::unexpected(error);
        return newState;
    }

    return std::unexpected(
        core::ErrorRecord("unknown-action", "unknown action type", nlohmann::json{{}}));
}

// --- Run loop ----------------------------------------------------------------

DuelSummary runDuel(const core::Project& project, const DuelConfig& config, const DuelRunHook& hook,
                    std::optional<std::uint64_t> seedHashOverride) {
    DuelSummary summary;

    auto created = createDuel(project, config, seedHashOverride);
    if (!created.has_value()) {
        summary.ok = false;
        summary.error = created.error();
        if (hook.onMatchStart) {
            // Early-exit before any state exists - nothing to archive, skip.
        }
        if (hook.onMatchEnd) hook.onMatchEnd(summary);
        return summary;
    }
    summary.state = *created;

    if (hook.onMatchStart) hook.onMatchStart(summary.state);

    const std::uint64_t maxTicks = project.matchConfig.maxTicks;

    while (true) {
        if (summary.state.winner >= 0) {
            summary.reason = "eliminated";
            break;
        }
        if (summary.state.tickCount >= maxTicks) {
            summary.reason = "max_ticks";
            break;
        }
        if (bothPlayersEmpty(summary.state) && summary.state.stack.empty()) {
            summary.reason = "stalemate";
            break;
        }

        auto action = chooseAction(summary.state, project);
        auto before = summary.state;
        auto next = applyAction(summary.state, action, project);
        if (!next.has_value()) {
            summary.ok = false;
            summary.error = next.error();
            if (hook.onMatchEnd) hook.onMatchEnd(summary);
            return summary;
        }

        ReplayEntry entry;
        entry.tick = summary.state.tickCount + 1;
        entry.player = summary.state.players[actingPlayerIndex(summary.state)].id;
        if (action.type == DuelActionType::PlayCard) {
            const auto summaryEffects = cardEffectSummary(project, action.cardId);
            entry.action = "play";
            entry.cardId = action.cardId;
            entry.damage = summaryEffects.damage;
            entry.heal = summaryEffects.heal;
            entry.draw = summaryEffects.draw;
        } else if (action.type == DuelActionType::PassPriority) {
            entry.action = "pass";
        } else {
            entry.action = "end_turn";
        }
        summary.replay.push_back(entry);
        summary.state = *next;

        if (hook.onAction) hook.onAction(action, before, summary.state);
    }

    // Resolve the winner before firing onMatchEnd so the hook sees the final,
    // complete summary (matches that end by elimination, tick cap or stalemate
    // all go through this path).
    if (summary.reason == "eliminated") {
        summary.winner = summary.state.players[summary.state.winner].id;
    } else {
        summary.winner = "timeout";
    }
    summary.ok = true;

    if (hook.onMatchEnd) hook.onMatchEnd(summary);
    return summary;
}

}  // namespace voyabon::duel

// voyabon-duel - duel state + rules implementation.
#include "voyabon/duel_state.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <type_traits>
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

std::uint32_t tieBreakHash(const DuelState& state, int actor, const std::string& cardId,
                           std::uint32_t targetInstanceId = 0,
                           bool alternativeCost = false) {
    // Deterministic tie-break derived from the match's immutable seed plus the
    // current game context (same inputs -> same output, forever). The target
    // is appended only when present so legacy no-target keys stay identical;
    // alternative-cost plays append a separate marker.
    std::string key = "tiebreak|" + std::to_string(state.seedHash) + "|" +
                      std::to_string(state.tickCount) + "|" + std::to_string(actor) + "|" +
                      cardId;
    if (targetInstanceId != 0) key += "|" + std::to_string(targetInstanceId);
    if (alternativeCost) key += "|alt";
    return core::SplitMix64(core::fnv1a64(key)).nextU32();
}

const core::CardDefinition* findCard(const core::Project& project, const std::string& cardId) {
    for (const auto& card : project.cards) {
        if (card.id == cardId) return &card;
    }
    return nullptr;
}

/// True when any in-play card (played pile or board) of either player has an
/// active `turn_start` trigger, so ending turns can still change the state.
bool hasActiveTurnStartTrigger(const core::Project& project, const DuelState& state) {
    std::map<std::string, bool> cache;
    const auto cardHasTurnStart = [&](const std::string& cardId) {
        const auto found = cache.find(cardId);
        if (found != cache.end()) return found->second;
        bool active = false;
        if (const auto* card = findCard(project, cardId)) {
            auto parsed = parseCardEffects(*card);
            if (parsed.has_value()) {
                for (const auto& effect : *parsed) {
                    if (effect.type == EffectType::Trigger &&
                        effect.triggerEvent == TriggerEvent::TurnStart) {
                        active = true;
                        break;
                    }
                }
            }
        }
        cache.emplace(cardId, active);
        return active;
    };
    for (const auto& player : state.players) {
        for (const auto& instance : player.played) {
            if (cardHasTurnStart(instance.cardId)) return true;
        }
        for (const auto& entity : player.board) {
            if (cardHasTurnStart(entity.cardId)) return true;
        }
    }
    return false;
}

const BoardEntity* findBoardEntity(const DuelPlayer& player, std::uint32_t instanceId) {
    if (instanceId == 0) return nullptr;
    for (const auto& entity : player.board) {
        if (entity.instanceId == instanceId) return &entity;
    }
    return nullptr;
}

bool parsedHasKeyword(const std::vector<ResolvedEffect>& effects, Keyword keyword) {
    for (const auto& effect : effects) {
        if (effect.type == EffectType::Keyword && effect.keyword == keyword) return true;
    }
    return false;
}

int parsedWardAmount(const std::vector<ResolvedEffect>& effects) {
    std::int64_t total = 0;
    for (const auto& effect : effects) {
        if (effect.type == EffectType::Keyword && effect.keyword == Keyword::Ward) {
            total += effect.amount;
        }
    }
    if (total > kMaxDamage) total = kMaxDamage;
    return static_cast<int>(total);
}

bool cardHasKeyword(const core::Project& project, const std::string& cardId, Keyword keyword) {
    const auto* card = findCard(project, cardId);
    if (card == nullptr) return false;
    auto parsed = parseCardEffects(*card);
    if (!parsed.has_value()) return false;
    return parsedHasKeyword(*parsed, keyword);
}

bool alternativeCostPlayable(const DuelPlayer& player, const ResolvedAlternativeCost& cost) {
    if (cost.type == ResolvedAlternativeCost::Type::Life) {
        return static_cast<std::int64_t>(player.hp) > static_cast<std::int64_t>(cost.amount);
    }
    // The played card is still in hand here: amount other cards are needed.
    return player.hand.size() > static_cast<std::size_t>(cost.amount);
}

/// Evaluate a condition effect against the current state for `controller`.
bool evaluateCondition(const ResolvedEffect& effect, const DuelState& state, int controller) {
    if (controller < 0 || controller >= static_cast<int>(state.players.size())) return false;
    const int enemy = 1 - controller;
    const auto& self = state.players[controller];
    const bool hasEnemy = enemy >= 0 && enemy < static_cast<int>(state.players.size());
    const DuelPlayer* other = hasEnemy ? &state.players[enemy] : nullptr;
    switch (effect.conditionCheck) {
        case ConditionCheck::SelfHpAtMost:
            return static_cast<std::int64_t>(self.hp) <= effect.conditionValue;
        case ConditionCheck::EnemyHpAtMost:
            return other != nullptr &&
                   static_cast<std::int64_t>(other->hp) <= effect.conditionValue;
        case ConditionCheck::SelfControlsEntity:
            return !self.board.empty();
        case ConditionCheck::EnemyControlsEntity:
            return other != nullptr && !other->board.empty();
        case ConditionCheck::SelfHandAtLeast:
            return self.hand.size() >= static_cast<std::size_t>(effect.conditionValue);
        case ConditionCheck::EnemyHandAtLeast:
            return other != nullptr &&
                   other->hand.size() >= static_cast<std::size_t>(effect.conditionValue);
    }
    return false;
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

nlohmann::json BoardEntity::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["card_id"] = cardId;
    json["health"] = health;
    json["instance_id"] = instanceId;
    return json;
}

std::expected<BoardEntity, core::ErrorRecord> BoardEntity::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(core::ErrorRecord("invalid-type", "board entity must be an object",
                                                 nlohmann::json{{"expected", "object"}}));
    }
    auto cardIt = json.find("card_id");
    if (cardIt == json.end() || !cardIt->is_string() || cardIt->get<std::string>().empty()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "board entity requires non-empty string 'card_id'",
                                                 nlohmann::json{{"field", "card_id"}}));
    }
    auto healthIt = json.find("health");
    if (healthIt == json.end() || !healthIt->is_number_integer() ||
        healthIt->get<std::int64_t>() < 1 || healthIt->get<std::int64_t>() > kMaxEntityHealth) {
        return std::unexpected(core::ErrorRecord(
            "invalid-type",
            "board entity 'health' must be an integer in [1, " +
                std::to_string(kMaxEntityHealth) + "]",
            nlohmann::json{{"field", "health"}}));
    }
    auto idIt = json.find("instance_id");
    if (idIt == json.end() || !idIt->is_number_integer()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "board entity requires integer 'instance_id'",
                                                 nlohmann::json{{"field", "instance_id"}}));
    }
    const auto rawId = jsonInt64(*idIt);
    if (!rawId.has_value() || *rawId < 1 ||
        *rawId > static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max())) {
        return std::unexpected(core::ErrorRecord("out-of-range",
                                                 "board entity 'instance_id' out of range",
                                                 nlohmann::json{{"field", "instance_id"}}));
    }
    BoardEntity entity;
    entity.instanceId = static_cast<std::uint32_t>(*rawId);
    entity.cardId = cardIt->get<std::string>();
    entity.health = static_cast<std::int32_t>(healthIt->get<std::int64_t>());
    return entity;
}

nlohmann::json StackItem::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["kind"] = (kind == Kind::Card) ? "card" : "trigger";
    json["controller"] = controller;
    json["card_id"] = cardId;
    json["instance_id"] = instanceId;
    if (kind == Kind::Trigger) json["effect_index"] = effectIndex;
    // Emitted only when a target was chosen so legacy stack JSON stays identical.
    if (kind == Kind::Card && targetInstanceId != 0) json["target_id"] = targetInstanceId;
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
    if (item.instanceId == 0) {
        return std::unexpected(core::ErrorRecord(
            "out-of-range", "stack item 'instance_id' must be >= 1",
            nlohmann::json{{"field", "instance_id"}}));
    }
    if (item.kind == Kind::Trigger) {
        if (auto error = readUnsigned("effect_index", item.effectIndex, true)) {
            return std::unexpected(*error);
        }
    }
    auto targetIt = json.find("target_id");
    if (targetIt != json.end()) {
        if (item.kind != Kind::Card) {
            return std::unexpected(core::ErrorRecord(
                "invalid-type", "trigger stack item must not carry 'target_id'",
                nlohmann::json{{"field", "target_id"}}));
        }
        if (!isJsonInteger(*targetIt)) {
            return std::unexpected(core::ErrorRecord(
                "invalid-type", "stack item 'target_id' must be an integer",
                nlohmann::json{{"field", "target_id"}}));
        }
        const auto target = jsonInt64(*targetIt);
        if (!target.has_value() || *target < 0 ||
            *target > static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max())) {
            return std::unexpected(core::ErrorRecord(
                "out-of-range", "stack item 'target_id' is out of range",
                nlohmann::json{{"field", "target_id"}}));
        }
        item.targetInstanceId = static_cast<std::uint32_t>(*target);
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
        for (const auto& instance : instances) array.push_back(instance.toJSON());
        return array;
    };
    json["hand"] = toArray(hand);
    json["deck"] = toArray(deck);
    json["played"] = toArray(played);
    // Board/zone fields are emitted only while non-empty so legacy state JSON
    // and FNV-1a checksums stay byte-identical.
    if (!board.empty()) {
        nlohmann::json array = nlohmann::json::array();
        for (const auto& entity : board) array.push_back(entity.toJSON());
        json["board"] = std::move(array);
    }
    if (!graveyard.empty()) json["graveyard"] = toArray(graveyard);
    if (!exile.empty()) json["exile"] = toArray(exile);
    if (!discard.empty()) json["discard"] = toArray(discard);
    if (!sideboard.empty()) json["sideboard"] = toArray(sideboard);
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
            if (instance->instanceId == 0) {
                return std::unexpected(core::ErrorRecord(
                    "out-of-range", "card instance 'instance_id' must be >= 1",
                    nlohmann::json{{"field", "instance_id"}}));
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

    auto parseOptionalZone = [&](const char* field)
        -> std::expected<std::vector<core::CardInstance>, core::ErrorRecord> {
        auto it = json.find(field);
        if (it == json.end()) return std::vector<core::CardInstance>{};
        if (!it->is_array()) {
            return std::unexpected(core::ErrorRecord(
                "invalid-type", std::string("duel player '") + field + "' must be an array",
                nlohmann::json{{"field", field}}));
        }
        if (it->size() > kMaxZoneCards) {
            return std::unexpected(core::ErrorRecord(
                "out-of-range",
                std::string("duel player '") + field + "' exceeds the maximum of " +
                    std::to_string(kMaxZoneCards) + " cards",
                nlohmann::json{{"field", field}, {"maximum", kMaxZoneCards}}));
        }
        return parseInstances(*it);
    };
    auto graveyard = parseOptionalZone("graveyard");
    if (!graveyard.has_value()) return std::unexpected(graveyard.error());
    auto exile = parseOptionalZone("exile");
    if (!exile.has_value()) return std::unexpected(exile.error());
    auto discard = parseOptionalZone("discard");
    if (!discard.has_value()) return std::unexpected(discard.error());
    auto sideboard = parseOptionalZone("sideboard");
    if (!sideboard.has_value()) return std::unexpected(sideboard.error());

    std::vector<BoardEntity> board;
    auto boardIt = json.find("board");
    if (boardIt != json.end()) {
        if (!boardIt->is_array()) {
            return std::unexpected(core::ErrorRecord("invalid-type",
                                                     "duel player 'board' must be an array",
                                                     nlohmann::json{{"field", "board"}}));
        }
        if (boardIt->size() > kMaxBoardEntities) {
            return std::unexpected(core::ErrorRecord(
                "out-of-range",
                "duel player 'board' exceeds the maximum of " +
                    std::to_string(kMaxBoardEntities) + " entities",
                nlohmann::json{{"field", "board"}, {"maximum", kMaxBoardEntities}}));
        }
        std::vector<std::uint32_t> seenIds;
        seenIds.reserve(boardIt->size());
        for (const auto& entityJson : *boardIt) {
            auto entity = BoardEntity::fromJSON(entityJson);
            if (!entity.has_value()) return std::unexpected(entity.error());
            if (std::find(seenIds.begin(), seenIds.end(), entity->instanceId) != seenIds.end()) {
                return std::unexpected(core::ErrorRecord(
                    "invalid-state", "duplicate board entity instance_id",
                    nlohmann::json{{"field", "board"}, {"instance_id", entity->instanceId}}));
            }
            seenIds.push_back(entity->instanceId);
            board.push_back(*entity);
        }
    }

    DuelPlayer player;
    player.id = idIt->get<std::string>();
    player.hp = hpIt->get<std::int32_t>();
    player.mana = mana;
    player.maxMana = maxMana;
    player.turnsTaken = turnsTaken;
    player.hand = *hand;
    player.deck = *deck;
    player.played = *played;
    player.board = std::move(board);
    player.graveyard = *graveyard;
    player.exile = *exile;
    player.discard = *discard;
    player.sideboard = *sideboard;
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
    // Board entity instance ids share one namespace across both boards.
    std::vector<std::uint32_t> boardIds;
    for (const auto& player : state.players) {
        for (const auto& entity : player.board) {
            if (std::find(boardIds.begin(), boardIds.end(), entity.instanceId) != boardIds.end()) {
                return std::unexpected(core::ErrorRecord(
                    "invalid-state", "duplicate board entity instance_id",
                    nlohmann::json{{"field", "board"}, {"instance_id", entity.instanceId}}));
            }
            boardIds.push_back(entity.instanceId);
        }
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
        if (targetInstanceId != 0) json["target_id"] = targetInstanceId;
        if (alternativeCost) json["alternative_cost"] = true;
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

MatchOutcome matchOutcome(const DuelState& state, const core::Project& project) {
    if (state.winner >= 0) return MatchOutcome::Eliminated;
    if (state.tickCount >= project.matchConfig.maxTicks) return MatchOutcome::MaxTicks;
    if (state.stack.empty() && bothPlayersEmpty(state) &&
        !hasActiveTurnStartTrigger(project, state)) {
        return MatchOutcome::Stalemate;
    }
    return MatchOutcome::InProgress;
}

nlohmann::json ReplayEntry::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["action"] = action;
    json["player"] = player;
    json["tick"] = tick;
    if (!cardId.empty()) json["card_id"] = cardId;
    if (targetInstanceId != 0) json["target_id"] = targetInstanceId;
    if (alternativeCost) json["alternative_cost"] = true;
    if (damage > 0) json["damage"] = damage;
    if (heal > 0) json["heal"] = heal;
    if (draw > 0) json["draw"] = draw;
    if (entityDamage > 0) json["entity_damage"] = entityDamage;
    if (entityHeal > 0) json["entity_heal"] = entityHeal;
    if (destroy > 0) json["destroy"] = destroy;
    if (exile > 0) json["exile"] = exile;
    if (discard > 0) json["discard"] = discard;
    return json;
}

std::expected<ReplayEntry, core::ErrorRecord> ReplayEntry::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(core::ErrorRecord("invalid-type", "replay entry must be an object",
                                                 nlohmann::json{{"expected", "object"}}));
    }
    const auto actionIt = json.find("action");
    if (actionIt == json.end() || !actionIt->is_string()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "replay entry requires string 'action'",
                                                 nlohmann::json{{"field", "action"}}));
    }
    const std::string action = actionIt->get<std::string>();
    if (action != "play" && action != "end_turn" && action != "pass") {
        return std::unexpected(core::ErrorRecord(
            "invalid-type", "replay entry 'action' must be play, end_turn, or pass",
            nlohmann::json{{"field", "action"}}));
    }
    const auto playerIt = json.find("player");
    if (playerIt == json.end() || !playerIt->is_string() || playerIt->get<std::string>().empty() ||
        playerIt->get<std::string>().size() > 256) {
        return std::unexpected(
            core::ErrorRecord("missing-required-field",
                              "replay entry requires a non-empty string 'player' (max 256 bytes)",
                              nlohmann::json{{"field", "player"}}));
    }
    const auto tickIt = json.find("tick");
    const auto parsedTick = tickIt == json.end() ? std::nullopt : jsonInt64(*tickIt);
    if (!parsedTick.has_value() || *parsedTick < 0) {
        return std::unexpected(core::ErrorRecord(
            "missing-required-field", "replay entry requires non-negative integer 'tick'",
            nlohmann::json{{"field", "tick"}}));
    }

    ReplayEntry entry;
    entry.action = action;
    entry.player = playerIt->get<std::string>();
    entry.tick = static_cast<std::uint64_t>(*parsedTick);

    const auto stringField = [&](const char* field,
                                 std::string& out) -> std::optional<core::ErrorRecord> {
        const auto it = json.find(field);
        if (it == json.end()) return std::nullopt;
        if (!it->is_string() || it->get<std::string>().empty() ||
            it->get<std::string>().size() > 256) {
            return core::ErrorRecord("invalid-type",
                                     std::string("replay entry '") + field +
                                         "' must be a non-empty string (max 256 bytes)",
                                     nlohmann::json{{"field", field}});
        }
        out = it->get<std::string>();
        return std::nullopt;
    };
    if (const auto error = stringField("card_id", entry.cardId)) {
        return std::unexpected(*error);
    }
    if (action == "play" && entry.cardId.empty()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "play replay entry requires non-empty 'card_id'",
                                                 nlohmann::json{{"field", "card_id"}}));
    }

    const auto uintField = [&](const char* field, std::uint64_t maximum,
                               auto& out) -> std::optional<core::ErrorRecord> {
        const auto it = json.find(field);
        if (it == json.end()) return std::nullopt;
        const auto parsed = jsonInt64(*it);
        if (!parsed.has_value() || *parsed < 0 || static_cast<std::uint64_t>(*parsed) > maximum) {
            return core::ErrorRecord("out-of-range",
                                     std::string("replay entry '") + field +
                                         "' must be an integer in [0, " + std::to_string(maximum) +
                                         "]",
                                     nlohmann::json{{"field", field}});
        }
        out = static_cast<std::remove_reference_t<decltype(out)>>(*parsed);
        return std::nullopt;
    };
    constexpr auto kMaxCount = static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max());
    if (const auto error = uintField("target_id", std::numeric_limits<std::uint32_t>::max(),
                                     entry.targetInstanceId)) {
        return std::unexpected(*error);
    }
    if (json.contains("alternative_cost")) {
        const auto& flag = json.at("alternative_cost");
        if (!flag.is_boolean()) {
            return std::unexpected(core::ErrorRecord(
                "invalid-type", "replay entry 'alternative_cost' must be a boolean",
                nlohmann::json{{"field", "alternative_cost"}}));
        }
        entry.alternativeCost = flag.get<bool>();
    }
    if (const auto error = uintField("damage", kMaxCount, entry.damage)) {
        return std::unexpected(*error);
    }
    if (const auto error = uintField("heal", kMaxCount, entry.heal)) {
        return std::unexpected(*error);
    }
    if (const auto error = uintField("draw", kMaxCount, entry.draw)) {
        return std::unexpected(*error);
    }
    if (const auto error = uintField("entity_damage", kMaxCount, entry.entityDamage)) {
        return std::unexpected(*error);
    }
    if (const auto error = uintField("entity_heal", kMaxCount, entry.entityHeal)) {
        return std::unexpected(*error);
    }
    if (const auto error = uintField("destroy", kMaxCount, entry.destroy)) {
        return std::unexpected(*error);
    }
    if (const auto error = uintField("exile", kMaxCount, entry.exile)) {
        return std::unexpected(*error);
    }
    if (const auto error = uintField("discard", kMaxCount, entry.discard)) {
        return std::unexpected(*error);
    }
    return entry;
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

        // Expand the deck into deterministic instance ids (sequential, in deck
        // order). Sideboard instances follow the main deck ids and stay in the
        // player's sideboard zone; legacy decks without a sideboard consume no
        // extra ids, so instance assignment stays unchanged.
        std::vector<core::CardInstance> deckInstances;
        for (const auto& entry : deck->cards) {
            for (std::uint32_t copy = 0; copy < entry.quantity; ++copy) {
                deckInstances.emplace_back(nextInstanceId++, entry.cardId);
            }
        }
        std::vector<core::CardInstance> sideboardInstances;
        for (const auto& entry : deck->sideboard) {
            for (std::uint32_t copy = 0; copy < entry.quantity; ++copy) {
                sideboardInstances.emplace_back(nextInstanceId++, entry.cardId);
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
        player.sideboard = std::move(sideboardInstances);
        state.players.push_back(player);
    }

    state.currentPlayer = 0;
    state.priorityPlayer = state.currentPlayer;
    // Player 1's first turn begins immediately: ramp + refill their mana.
    beginTurn(state, state.currentPlayer);
    return state;
}

// --- Rules API ----------------------------------------------------------------

namespace {

/// Append the legal play actions for one affordable hand card. A card whose
/// top-level immediate effects (or condition-nested effects) target board
/// entities produces one action per valid target entity in board order; cards
/// with no valid target are not legal. Hexproof enemy entities are skipped.
/// A card with an affordable alternative cost also emits alternative-cost play
/// actions. The caller supplies the actor and the response-window timing gate.
void appendPlayActions(std::vector<DuelAction>& actions, const DuelState& state,
                       const core::Project& project, int actor,
                       const core::CardInstance& instance, bool requireInstant) {
    if (actor < 0 || actor >= static_cast<int>(state.players.size())) return;
    const auto& player = state.players[actor];
    const auto* definition = findCard(project, instance.cardId);
    // A card with no definition cannot be priced, so it is not playable.
    if (definition == nullptr) return;
    if (requireInstant && definition->timing != "instant") return;
    auto parsed = parseCardEffects(*definition);
    if (!parsed.has_value()) return;
    auto alternative = parseAlternativeCost(*definition);
    if (!alternative.has_value()) return;
    // Cost gates playability: unaffordable cards are not legal actions.
    const bool manaPayable =
        static_cast<std::int64_t>(definition->cost) <= static_cast<std::int64_t>(player.mana);
    const bool alternativePayable =
        alternative->has_value() && alternativeCostPlayable(player, **alternative);
    if (!manaPayable && !alternativePayable) return;

    const auto entityTarget = cardEntityTarget(*parsed);
    std::vector<std::uint32_t> targets;
    bool needsTarget = false;
    if (entityTarget.has_value()) {
        needsTarget = true;
        const int owner = (*entityTarget == EffectTarget::SelfEntity) ? actor : 1 - actor;
        if (owner < 0 || owner >= static_cast<int>(state.players.size())) return;
        for (const auto& entity : state.players[owner].board) {
            if (*entityTarget == EffectTarget::EnemyEntity &&
                cardHasKeyword(project, entity.cardId, Keyword::Hexproof)) {
                continue;
            }
            targets.push_back(entity.instanceId);
        }
        if (targets.empty()) return;
    }

    for (const bool alternativeMode : {false, true}) {
        if (alternativeMode ? !alternativePayable : !manaPayable) continue;
        if (!needsTarget) {
            actions.push_back(
                {DuelActionType::PlayCard, instance.cardId, instance.instanceId, 0,
                 alternativeMode});
            continue;
        }
        for (const auto targetId : targets) {
            actions.push_back({DuelActionType::PlayCard, instance.cardId, instance.instanceId,
                               targetId, alternativeMode});
        }
    }
}

}  // namespace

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
        const int actor = state.priorityPlayer;
        for (const auto& instance : state.players[actor].hand) {
            appendPlayActions(actions, state, project, actor, instance, /*requireInstant=*/true);
        }
        actions.push_back({DuelActionType::PassPriority, "", 0, 0, false});
        return actions;
    }
    if (state.currentPlayer < 0 || state.currentPlayer >= static_cast<int>(state.players.size())) {
        return actions;
    }
    const int actor = state.currentPlayer;
    for (const auto& instance : state.players[actor].hand) {
        appendPlayActions(actions, state, project, actor, instance, /*requireInstant=*/false);
    }
    actions.push_back({DuelActionType::EndTurn, "", 0, 0, false});
    return actions;
}

namespace {

/// Integer effect weights for one AI policy. The default (normal / balanced /
/// midrange) values are exactly the legacy greedy weights:
/// damage 2, self-damage 2, heal 1, enemy-heal 1, draw 1, enemy-draw 1,
/// entity impact 2, entity heal 1, discard 1, board value 1, no cost bonus.
struct AiWeights {
    std::int64_t damage = 2;
    std::int64_t selfDamage = 2;
    std::int64_t heal = 1;
    std::int64_t enemyHeal = 1;
    std::int64_t draw = 1;
    std::int64_t enemyDraw = 1;
    std::int64_t entityImpact = 2;
    std::int64_t entityHeal = 1;
    std::int64_t discard = 1;
    std::int64_t boardValue = 1;
    std::int64_t lowCostBonus = 0;  // added for play actions costing <= 2
};

AiWeights weightsForPolicy(const AiPolicy& policy) {
    AiWeights weights;
    switch (policy.archetype) {
        case AiArchetype::Aggro:
            weights.damage = 3;
            weights.lowCostBonus = 2;
            break;
        case AiArchetype::Midrange:
            break;
        case AiArchetype::Control:
            weights.damage = 1;
            weights.heal = 2;
            weights.draw = 2;
            weights.discard = 2;
            break;
    }
    switch (policy.personality) {
        case AiPersonality::Aggressive:
            weights.damage += 1;
            weights.selfDamage = std::max<std::int64_t>(1, weights.selfDamage - 1);
            weights.heal = std::max<std::int64_t>(0, weights.heal - 1);
            break;
        case AiPersonality::Balanced:
            break;
        case AiPersonality::Defensive:
            weights.damage = std::max<std::int64_t>(1, weights.damage - 1);
            weights.selfDamage += 1;
            weights.heal += 1;
            weights.entityHeal += 1;
            weights.boardValue += 1;
            break;
    }
    return weights;
}

/// Deterministic heuristic score for one affordable play action. With the
/// default weights this is exactly the legacy scoring: enemy damage weighted
/// 2x; self-damage 2x penalty; effective self-heal; enemy-heal penalty; draw
/// 1 point per card; entity damage/destroy/exile 2x effective impact; entity
/// heal and discard 1x; entity board presence = health. Pure function of state
/// + project + action + policy weights.
std::int64_t scoreActionWithWeights(const DuelState& state, const core::Project& project, int actor,
                                    const DuelAction& action, const AiWeights& weights) {
    if (state.players.size() != 2 || actor < 0 || actor >= 2) return 0;
    const auto* definition = findCard(project, action.cardId);
    if (definition == nullptr) return 0;
    auto parsed = parseCardEffects(*definition);
    if (!parsed.has_value()) return 0;

    const int enemy = 1 - actor;
    const std::int64_t hpCap = state.maxHp > 0 ? state.maxHp : kMaxHp;
    const auto missingHp = [&](int index) {
        return std::max<std::int64_t>(0, hpCap - state.players[index].hp);
    };

    std::int64_t damage = 0;
    std::int64_t selfDamage = 0;
    std::int64_t heal = 0;
    std::int64_t enemyHeal = 0;
    std::int64_t draw = 0;
    std::int64_t enemyDraw = 0;
    const std::int64_t boardHealth =
        definition->kind == "entity" ? static_cast<std::int64_t>(definition->health) : 0;
    std::int64_t entityImpact = 0;
    std::int64_t entityHealImpact = 0;
    std::int64_t discardImpact = 0;

    const BoardEntity* targetEntity = nullptr;
    int targetOwner = -1;
    if (action.targetInstanceId != 0) {
        for (int index = 0; index < 2; ++index) {
            if (const auto* found =
                    findBoardEntity(state.players[index], action.targetInstanceId)) {
                targetEntity = found;
                targetOwner = index;
                break;
            }
        }
    }

    const auto accumulate = [&](const auto& self, const ResolvedEffect& effect) -> void {
        if (effect.type == EffectType::Condition) {
            if (!evaluateCondition(effect, state, actor)) return;
            for (const auto& nested : effect.conditionEffects)
                self(self, nested);
            return;
        }
        if (!isImmediateEffect(effect.type)) return;
        if (isPlayerTarget(effect.target)) {
            switch (effect.type) {
                case EffectType::Damage:
                    if (effect.target == EffectTarget::Enemy) {
                        damage += effect.amount;
                    } else {
                        selfDamage += effect.amount;
                    }
                    break;
                case EffectType::Heal:
                    if (effect.target == EffectTarget::Self) {
                        heal += effect.amount;
                    } else {
                        enemyHeal += effect.amount;
                    }
                    break;
                case EffectType::Draw:
                    if (effect.target == EffectTarget::Self) {
                        draw += effect.amount;
                    } else {
                        enemyDraw += effect.amount;
                    }
                    break;
                case EffectType::Discard: {
                    const auto handSize = state.players[actor].hand.size();
                    // The card being played is still in hand while scoring; its
                    // self-discard affects only the remaining cards.
                    const std::int64_t postPlayHand =
                        handSize > 0 ? static_cast<std::int64_t>(handSize - 1) : 0;
                    if (effect.target == EffectTarget::Enemy) {
                        discardImpact += std::min<std::int64_t>(
                            effect.amount,
                            static_cast<std::int64_t>(state.players[enemy].hand.size()));
                    } else {
                        discardImpact -= std::min<std::int64_t>(effect.amount, postPlayHand);
                    }
                    break;
                }
                default:
                    break;
            }
            return;
        }
        // Entity-targeted effects: only the chosen target matters (legal
        // actions guarantee a valid target for the required scope).
        if (targetEntity == nullptr) return;
        const int expectedOwner = effect.target == EffectTarget::SelfEntity ? actor : enemy;
        if (targetOwner != expectedOwner) return;
        const std::int64_t health = targetEntity->health;
        switch (effect.type) {
            case EffectType::Damage: {
                const std::int64_t amount =
                    std::min<std::int64_t>(effect.amount, std::max<std::int64_t>(0, health));
                entityImpact += expectedOwner == actor ? -amount : amount;
                break;
            }
            case EffectType::Heal: {
                const auto* targetDefinition = findCard(project, targetEntity->cardId);
                const std::int64_t maxHealth =
                    targetDefinition != nullptr && targetDefinition->health > 0
                        ? targetDefinition->health
                        : health;
                const std::int64_t amount = std::min<std::int64_t>(
                    effect.amount, std::max<std::int64_t>(0, maxHealth - health));
                entityHealImpact += expectedOwner == actor ? amount : -amount;
                break;
            }
            case EffectType::Destroy:
            case EffectType::Exile:
                entityImpact += expectedOwner == actor ? -health : health;
                break;
            default:
                break;
        }
    };
    for (const auto& effect : *parsed)
        accumulate(accumulate, effect);

    const std::int64_t effectiveSelfHeal = std::min(heal, missingHp(actor));
    const std::int64_t effectiveEnemyHeal = std::min(enemyHeal, missingHp(enemy));
    std::int64_t score = weights.damage * damage - weights.selfDamage * selfDamage +
                         weights.heal * effectiveSelfHeal - weights.enemyHeal * effectiveEnemyHeal +
                         weights.draw * draw - weights.enemyDraw * enemyDraw +
                         weights.entityImpact * entityImpact +
                         weights.entityHeal * entityHealImpact + weights.discard * discardImpact +
                         weights.boardValue * boardHealth;
    if (weights.lowCostBonus != 0 && definition->cost <= 2) score += weights.lowCostBonus;
    return score;
}

}  // namespace

DuelAction chooseAiAction(const DuelState& state, const core::Project& project,
                          const AiPolicy& policy) {
    const AiWeights weights = weightsForPolicy(policy);
    const auto actions = getLegalActions(state, project);
    const bool responseWindow = !state.stack.empty();
    const int actor = actingPlayerIndex(state);
    const DuelAction noPlay = responseWindow
                                  ? DuelAction{DuelActionType::PassPriority, "", 0, 0, false}
                                  : DuelAction{DuelActionType::EndTurn, "", 0, 0, false};

    // Easy is deliberately myopic and deterministic: every third tick
    // (including tick 0) it yields instead of playing; otherwise it takes the
    // cheapest positive-score action (highest score within that cost).
    if (policy.difficulty == AiDifficulty::Easy && state.tickCount % 3 == 0) {
        return noPlay;
    }

    auto evaluatePosition = [&](const DuelState& candidateState) -> std::int64_t {
        constexpr std::int64_t kTerminalValue = 1'000'000'000'000LL;
        if (candidateState.players.size() != 2 || actor < 0 || actor > 1) return 0;
        if (candidateState.winner >= 0) {
            return candidateState.winner == actor ? kTerminalValue : -kTerminalValue;
        }
        const int enemy = 1 - actor;
        const auto& me = candidateState.players[actor];
        const auto& other = candidateState.players[enemy];
        std::int64_t value = weights.heal * static_cast<std::int64_t>(me.hp) -
                             weights.damage * static_cast<std::int64_t>(other.hp);
        std::int64_t ownBoard = 0;
        for (const auto& entity : me.board)
            ownBoard += entity.health;
        std::int64_t enemyBoard = 0;
        for (const auto& entity : other.board)
            enemyBoard += entity.health;
        value += weights.boardValue * ownBoard - weights.entityImpact * enemyBoard;
        value += weights.draw * static_cast<std::int64_t>(me.hand.size()) -
                 weights.draw * static_cast<std::int64_t>(other.hand.size());
        return value;
    };

    if (policy.difficulty == AiDifficulty::Hard) {
        // Lookahead is bounded: evaluate at most 16 candidate plays, sorted by
        // immediate score so huge hands stay deterministic and finite.
        constexpr std::size_t kMaxHardCandidates = 16;
        struct Candidate {
            DuelAction action;
            std::int64_t score = 0;
            int cost = 0;
            std::uint32_t hash = 0;
        };
        const auto candidateBefore = [](const Candidate& a, const Candidate& b) {
            if (a.score != b.score) return a.score > b.score;
            if (a.cost != b.cost) return a.cost < b.cost;
            if (a.action.alternativeCost != b.action.alternativeCost) {
                return !a.action.alternativeCost;
            }
            return a.hash < b.hash;
        };
        std::vector<Candidate> candidates;
        candidates.reserve(kMaxHardCandidates);
        for (const auto& action : actions) {
            if (action.type != DuelActionType::PlayCard) continue;
            const auto* definition = findCard(project, action.cardId);
            Candidate candidate;
            candidate.action = action;
            candidate.score = scoreActionWithWeights(state, project, actor, action, weights);
            candidate.cost = definition ? definition->cost : 0;
            candidate.hash = tieBreakHash(state, actor, action.cardId, action.targetInstanceId,
                                          action.alternativeCost);
            const auto position =
                std::lower_bound(candidates.begin(), candidates.end(), candidate, candidateBefore);
            if (position == candidates.end() && candidates.size() >= kMaxHardCandidates) {
                continue;
            }
            candidates.insert(position, std::move(candidate));
            if (candidates.size() > kMaxHardCandidates) candidates.pop_back();
        }

        // Evaluate one legal action (play or the no-play default) after one
        // deterministic legacy-greedy opponent reply when the opponent acts
        // next. Bounded to two plies and pure with respect to the input state.
        const auto simulateValue = [&](const DuelAction& action) -> std::int64_t {
            auto next = applyAction(state, action, project);
            if (!next.has_value()) return evaluatePosition(state);
            if (next->winner >= 0) return evaluatePosition(*next);
            const int nextActor = actingPlayerIndex(*next);
            if (nextActor >= 0 && nextActor != actor &&
                matchOutcome(*next, project) == MatchOutcome::InProgress) {
                const auto reply = chooseAction(*next, project);
                auto afterReply = applyAction(*next, reply, project);
                if (afterReply.has_value()) return evaluatePosition(*afterReply);
            }
            return evaluatePosition(*next);
        };

        const std::int64_t baselineValue = simulateValue(noPlay);
        std::int64_t bestValue = baselineValue;
        bool bestIsPlay = false;
        Candidate bestCandidate;
        const auto betterThanBest = [&](const Candidate& candidate, std::int64_t value) {
            if (!bestIsPlay) {
                return value > baselineValue || (value == baselineValue && candidate.score > 0);
            }
            if (value != bestValue) return value > bestValue;
            if (candidate.score != bestCandidate.score)
                return candidate.score > bestCandidate.score;
            if (candidate.cost != bestCandidate.cost) return candidate.cost < bestCandidate.cost;
            if (candidate.action.alternativeCost != bestCandidate.action.alternativeCost) {
                return !candidate.action.alternativeCost;
            }
            return candidate.hash < bestCandidate.hash;
        };

        for (const Candidate& candidate : candidates) {
            const std::int64_t value = simulateValue(candidate.action);
            if (betterThanBest(candidate, value)) {
                bestIsPlay = true;
                bestValue = value;
                bestCandidate = candidate;
            }
        }
        return bestIsPlay ? bestCandidate.action : noPlay;
    }

    // Normal (legacy greedy) and easy share this candidate scan. Easy prefers
    // the cheapest cost (then highest score); normal prefers highest score.
    DuelAction best = noPlay;
    bool bestIsPlay = false;
    bool bestAlternative = false;
    std::int64_t bestScore = 0;
    int bestCost = 0;
    std::uint32_t bestHash = 0;

    for (const auto& action : actions) {
        if (action.type != DuelActionType::PlayCard) continue;
        const auto* definition = findCard(project, action.cardId);
        const int cost = definition ? definition->cost : 0;
        const std::int64_t score = scoreActionWithWeights(state, project, actor, action, weights);
        // A play that gains nothing (e.g. a heal at full HP) is not chosen;
        // ending the turn (or passing priority) is at least as good and saves
        // the card.
        if (score <= 0) continue;
        const std::uint32_t hash = tieBreakHash(state, actor, action.cardId,
                                                action.targetInstanceId, action.alternativeCost);

        // Greedy: highest effective impact (or cheapest for easy), then mana
        // payment over an alternative cost, then a seeded tie-break. Every
        // candidate is affordable because getLegalActions() filtered them.
        const bool isBetter =
            policy.difficulty == AiDifficulty::Easy
                ? (!bestIsPlay || cost < bestCost || (cost == bestCost && score > bestScore) ||
                   (cost == bestCost && score == bestScore && !action.alternativeCost &&
                    bestAlternative) ||
                   (cost == bestCost && score == bestScore &&
                    action.alternativeCost == bestAlternative && hash < bestHash))
                : (!bestIsPlay || score > bestScore || (score == bestScore && cost < bestCost) ||
                   (score == bestScore && cost == bestCost && !action.alternativeCost &&
                    bestAlternative) ||
                   (score == bestScore && cost == bestCost &&
                    action.alternativeCost == bestAlternative && hash < bestHash));
        if (isBetter) {
            best = action;
            bestIsPlay = true;
            bestAlternative = action.alternativeCost;
            bestCost = cost;
            bestScore = score;
            bestHash = hash;
        }
    }
    return best;
}

DuelAction chooseAction(const DuelState& state, const core::Project& project) {
    return chooseAiAction(state, project, AiPolicy{});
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
    summary.entityDamage = static_cast<std::int32_t>(totals.entityDamage);
    summary.entityHeal = static_cast<std::int32_t>(totals.entityHeal);
    summary.destroy = static_cast<std::int32_t>(totals.destroy);
    summary.exile = static_cast<std::int32_t>(totals.exile);
    summary.discard = static_cast<std::int32_t>(totals.discard);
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
    if (state.stack.empty() || state.priorityPlayer != player) return false;
    // Legal actions already account for timing, mana, and required board
    // entity targets (a targetless entity-targeting card is not playable).
    for (const auto& action : getLegalActions(state, project)) {
        if (action.type == DuelActionType::PlayCard) return true;
    }
    return false;
}

/// Collect active triggered abilities matching one event, in deterministic
/// resolution order: active player's triggers first, then the non-active
/// player's; within a player, in-play order (played pile order, then board
/// order) then effect index order.
void collectTriggers(ResolutionContext& ctx, const DuelState& state, TriggerEvent event,
                     int eventSubject, std::vector<StackItem>& out) {
    for (int slot = 0; slot < 2; ++slot) {
        const int controller = (slot == 0) ? state.currentPlayer : 1 - state.currentPlayer;
        if (controller < 0 || controller >= static_cast<int>(state.players.size())) continue;
        const auto collectFromCard = [&](const std::string& cardId, std::uint32_t instanceId) {
            const auto& parsed = ctx.effectsFor(cardId);
            if (!parsed.has_value()) return;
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
                item.cardId = cardId;
                item.instanceId = instanceId;
                item.effectIndex = static_cast<std::uint32_t>(index);
                out.push_back(std::move(item));
            }
        };
        for (const auto& instance : state.players[controller].played) {
            collectFromCard(instance.cardId, instance.instanceId);
        }
        for (const auto& entity : state.players[controller].board) {
            collectFromCard(entity.cardId, entity.instanceId);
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
/// active continuous modifiers to player-targeted damage/heal/draw (clamped to
/// [0, kMaxDamage]) and queueing triggered abilities caused by player damage
/// into `pendingTriggers`. Condition records evaluate their predicate against
/// the current state and recurse into nested immediate effects when true.
/// Entity-targeted effects resolve against the chosen board entity
/// (`targetInstanceId`), honor the target's ward damage reduction, and fizzle
/// when that entity is gone. Player damage from a card with lifesteal heals its
/// controller by the HP actually lost.
void applyImmediateEffect(ResolutionContext& ctx, DuelState& state, const ResolvedEffect& effect,
                          int controller, std::uint32_t targetInstanceId,
                          std::vector<StackItem>& pendingTriggers,
                          const std::string& sourceCardId) {
    const int enemy = 1 - controller;
    if (effect.type == EffectType::Condition) {
        if (!evaluateCondition(effect, state, controller)) return;
        for (const auto& nested : effect.conditionEffects) {
            applyImmediateEffect(ctx, state, nested, controller, targetInstanceId,
                                 pendingTriggers, sourceCardId);
        }
        return;
    }
    if (effect.type == EffectType::Keyword || effect.type == EffectType::Trigger ||
        effect.type == EffectType::Continuous) {
        return;
    }
    if (effect.type == EffectType::Discard) {
        const int targetIndex = effect.target == EffectTarget::Self ? controller : enemy;
        auto& targetPlayer = state.players[targetIndex];
        auto& hand = targetPlayer.hand;
        for (std::int32_t count = 0; count < effect.amount && !hand.empty(); ++count) {
            targetPlayer.discard.push_back(hand.back());
            hand.pop_back();
        }
        return;
    }
    if (isEntityTarget(effect.target)) {
        const int owner = effect.target == EffectTarget::SelfEntity ? controller : enemy;
        auto& board = state.players[owner].board;
        auto it = std::find_if(board.begin(), board.end(), [&](const BoardEntity& entity) {
            return entity.instanceId == targetInstanceId;
        });
        if (it == board.end()) return;  // target gone: fizzle
        const std::uint32_t entityInstanceId = it->instanceId;
        const std::string entityCardId = it->cardId;
        switch (effect.type) {
            case EffectType::Damage: {
                int ward = 0;
                const auto& targetEffects = ctx.effectsFor(entityCardId);
                if (targetEffects.has_value()) ward = parsedWardAmount(*targetEffects);
                const std::int64_t damage =
                    std::max<std::int64_t>(0, static_cast<std::int64_t>(effect.amount) - ward);
                const std::int64_t healthAfter =
                    std::max<std::int64_t>(0, static_cast<std::int64_t>(it->health) - damage);
                it->health = static_cast<std::int32_t>(healthAfter);
                if (healthAfter <= 0) {
                    state.players[owner].graveyard.emplace_back(entityInstanceId, entityCardId);
                    board.erase(it);
                }
                break;
            }
            case EffectType::Heal: {
                const auto* definition = findCard(ctx.project, entityCardId);
                const std::int64_t maxHealth =
                    definition != nullptr && definition->health > 0
                        ? static_cast<std::int64_t>(definition->health)
                        : static_cast<std::int64_t>(it->health);
                const std::int64_t healed =
                    std::min<std::int64_t>(maxHealth, static_cast<std::int64_t>(it->health) +
                                                          static_cast<std::int64_t>(effect.amount));
                it->health = static_cast<std::int32_t>(std::max<std::int64_t>(it->health, healed));
                break;
            }
            case EffectType::Destroy:
                state.players[owner].graveyard.emplace_back(entityInstanceId, entityCardId);
                board.erase(it);
                break;
            case EffectType::Exile:
                state.players[owner].exile.emplace_back(entityInstanceId, entityCardId);
                board.erase(it);
                break;
            default:
                break;
        }
        return;
    }

    const int targetIndex = effect.target == EffectTarget::Self ? controller : enemy;
    std::int64_t modifier = 0;
    const bool playerStatEffect = effect.type == EffectType::Damage ||
                                  effect.type == EffectType::Heal ||
                                  effect.type == EffectType::Draw;
    if (playerStatEffect) {
        const auto addContinuousFromCard = [&](const std::string& cardId) {
            const auto& parsed = ctx.effectsFor(cardId);
            if (!parsed.has_value()) return;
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
                // Legal decks/in-play piles keep the exact sum tiny (<= kMaxDamage
                // per card x bounded deck size); this wide defensive saturation
                // only prevents overflow from hostile/hand-crafted in-memory states.
                constexpr std::int64_t kOverflowGuard =
                    std::numeric_limits<std::int64_t>::max() / 4;
                if (modifier > kOverflowGuard) modifier = kOverflowGuard;
                if (modifier < -kOverflowGuard) modifier = -kOverflowGuard;
            }
        };
        for (const auto& instance : state.players[controller].played) {
            addContinuousFromCard(instance.cardId);
        }
        for (const auto& entity : state.players[controller].board) {
            addContinuousFromCard(entity.cardId);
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
                // Lifesteal: opponent-player damage heals the card's controller
                // by the HP actually lost (capped at max HP).
                if (targetIndex == enemy) {
                    const auto& sourceEffects = ctx.effectsFor(sourceCardId);
                    if (sourceEffects.has_value() &&
                        parsedHasKeyword(*sourceEffects, Keyword::Lifesteal)) {
                        const std::int64_t healCap = state.maxHp > 0 ? state.maxHp : kMaxHp;
                        const std::int64_t hpLost = hpBefore - hpAfter;
                        const std::int64_t controllerHp = state.players[controller].hp;
                        state.players[controller].hp = static_cast<std::int32_t>(
                            std::min<std::int64_t>(healCap, controllerHp + hpLost));
                    }
                }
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
        case EffectType::Destroy:
        case EffectType::Exile:
        case EffectType::Discard:
        case EffectType::Trigger:
        case EffectType::Continuous:
        case EffectType::Condition:
        case EffectType::Keyword:
            break;
    }
}

/// Resolve the top stack item (LIFO): a card's immediate effects in source
/// order, or a trigger's nested immediate effects, then move a resolved spell
/// to its controller's played pile / a resolved entity to their board and push
/// pending triggers on top. Returns false with a structured error on malformed
/// references/budget exhaustion.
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
            applyImmediateEffect(ctx, state, effect, item.controller, item.targetInstanceId,
                                 pendingTriggers, item.cardId);
        }
        const auto* definition = findCard(ctx.project, item.cardId);
        if (definition != nullptr && definition->kind == "entity") {
            if (state.players[item.controller].board.size() >= kMaxBoardEntities) {
                error = core::ErrorRecord(
                    "resolution-limit-exceeded",
                    "the board exceeded the maximum of " +
                        std::to_string(kMaxBoardEntities) + " entities",
                    nlohmann::json{{"limit", kMaxBoardEntities}});
                return false;
            }
            BoardEntity entity;
            entity.instanceId = item.instanceId;
            entity.cardId = item.cardId;
            entity.health = definition->health;
            state.players[item.controller].board.push_back(std::move(entity));
        } else {
            state.players[item.controller].played.emplace_back(item.instanceId, item.cardId);
        }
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
            applyImmediateEffect(ctx, state, nested, item.controller, 0, pendingTriggers,
                                 item.cardId);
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

        auto alternative = parseAlternativeCost(*definition);
        if (!alternative.has_value()) return std::unexpected(alternative.error());

        // Cost gates playability. getLegalActions() already hides unaffordable
        // cards; this is defense in depth for direct applyAction() callers.
        // The mana cost is the default payment; cards with alternative_cost may
        // instead pay their declared life/discard cost (action.alternativeCost).
        const std::int64_t cost = static_cast<std::int64_t>(definition->cost);
        const std::int64_t available = static_cast<std::int64_t>(newState.players[actor].mana);
        if (action.alternativeCost) {
            if (!alternative->has_value()) {
                return std::unexpected(core::ErrorRecord(
                    "invalid-action",
                    "card '" + definition->id + "' has no alternative cost",
                    nlohmann::json{{"card_id", definition->id},
                                   {"reason", "alternative-cost"}}));
            }
            const auto& alt = **alternative;
            if (alt.type == ResolvedAlternativeCost::Type::Life) {
                const std::int64_t hp = static_cast<std::int64_t>(newState.players[actor].hp);
                // Paying life must leave the player above 0 HP.
                if (hp <= static_cast<std::int64_t>(alt.amount)) {
                    return std::unexpected(core::ErrorRecord(
                        "insufficient-resource",
                        "card '" + definition->id + "' alternative cost requires paying " +
                            std::to_string(alt.amount) + " life but the current player has " +
                            std::to_string(hp) + " HP",
                        nlohmann::json{{"card_id", definition->id},
                                       {"resource", "life"},
                                       {"required", alt.amount},
                                       {"available", hp}}));
                }
            } else {
                const std::int64_t handSize = static_cast<std::int64_t>(
                    newState.players[actor].hand.size());
                if (handSize < static_cast<std::int64_t>(alt.amount)) {
                    return std::unexpected(core::ErrorRecord(
                        "insufficient-resource",
                        "card '" + definition->id + "' alternative cost requires discarding " +
                            std::to_string(alt.amount) + " other card(s) but the current player has " +
                            std::to_string(handSize),
                        nlohmann::json{{"card_id", definition->id},
                                       {"resource", "discard"},
                                       {"required", alt.amount},
                                       {"available", handSize}}));
                }
            }
        } else if (cost > available) {
            return std::unexpected(core::ErrorRecord(
                "insufficient-mana",
                "card '" + definition->id + "' costs " + std::to_string(cost) +
                    " mana but the current player has " + std::to_string(available),
                nlohmann::json{{"card_id", definition->id}, {"cost", cost}, {"mana", available}}));
        }

        // Entity targeting is explicit for cards whose top-level immediate
        // effects target a board entity. Other cards must not carry a target.
        const auto entityTarget = cardEntityTarget(*effects);
        if (entityTarget.has_value()) {
            const int owner = *entityTarget == EffectTarget::SelfEntity ? actor : enemy;
            const BoardEntity* targetEntity =
                action.targetInstanceId == 0
                    ? nullptr
                    : findBoardEntity(newState.players[owner], action.targetInstanceId);
            if (action.targetInstanceId == 0 || targetEntity == nullptr) {
                return std::unexpected(core::ErrorRecord(
                    "invalid-target",
                    "card '" + definition->id + "' requires a target entity on " +
                        std::string(*entityTarget == EffectTarget::SelfEntity ? "self"
                                                                              : "enemy") +
                        " board",
                    nlohmann::json{{"card_id", definition->id},
                                   {"target_id", action.targetInstanceId},
                                   {"target", effectTargetName(*entityTarget)}}));
            }
            if (*entityTarget == EffectTarget::EnemyEntity &&
                cardHasKeyword(project, targetEntity->cardId, Keyword::Hexproof)) {
                return std::unexpected(core::ErrorRecord(
                    "invalid-target",
                    "card '" + definition->id + "' cannot target hexproof entity '" +
                        targetEntity->cardId + "'",
                    nlohmann::json{{"card_id", definition->id},
                                   {"target_id", action.targetInstanceId},
                                   {"target", effectTargetName(*entityTarget)},
                                   {"reason", "hexproof"}}));
            }
        } else if (action.targetInstanceId != 0) {
            return std::unexpected(core::ErrorRecord(
                "invalid-target",
                "card '" + definition->id + "' does not target a board entity",
                nlohmann::json{{"card_id", definition->id},
                               {"target_id", action.targetInstanceId}}));
        }

        // Pay the cost, move the card onto the stack, and advance the tick.
        if (action.alternativeCost) {
            const auto& alt = **alternative;
            if (alt.type == ResolvedAlternativeCost::Type::Life) {
                newState.players[actor].hp -= alt.amount;
            } else {
                auto& remainingHand = newState.players[actor].hand;
                auto& discardZone = newState.players[actor].discard;
                for (std::int32_t count = 0; count < alt.amount && !remainingHand.empty();
                     ++count) {
                    discardZone.push_back(remainingHand.back());
                    remainingHand.pop_back();
                }
            }
        } else {
            newState.players[actor].mana = static_cast<std::uint32_t>(available - cost);
        }
        StackItem item;
        item.kind = StackItem::Kind::Card;
        item.controller = actor;
        item.cardId = playedCard.cardId;
        item.instanceId = playedCard.instanceId;
        item.targetInstanceId = action.targetInstanceId;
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
                    std::optional<std::uint64_t> seedHashOverride, const DuelRunOptions& options) {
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

    while (true) {
        const MatchOutcome outcome = matchOutcome(summary.state, project);
        if (outcome == MatchOutcome::Eliminated) {
            summary.reason = "eliminated";
            break;
        }
        if (outcome == MatchOutcome::MaxTicks) {
            summary.reason = "max_ticks";
            break;
        }
        if (outcome == MatchOutcome::Stalemate) {
            summary.reason = "stalemate";
            break;
        }

        const int actorIndex = actingPlayerIndex(summary.state);
        DuelAction action;
        if (actorIndex >= 0 && actorIndex < static_cast<int>(options.aiPolicies.size()) &&
            options.aiPolicies[actorIndex].has_value()) {
            action = chooseAiAction(summary.state, project, *options.aiPolicies[actorIndex]);
        } else {
            action = chooseAction(summary.state, project);
        }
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
            entry.targetInstanceId = action.targetInstanceId;
            entry.alternativeCost = action.alternativeCost;
            entry.damage = summaryEffects.damage;
            entry.heal = summaryEffects.heal;
            entry.draw = summaryEffects.draw;
            entry.entityDamage = summaryEffects.entityDamage;
            entry.entityHeal = summaryEffects.entityHeal;
            entry.destroy = summaryEffects.destroy;
            entry.exile = summaryEffects.exile;
            entry.discard = summaryEffects.discard;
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

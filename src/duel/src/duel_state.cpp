// voyabon-duel - duel state + rules implementation.
#include "voyabon/duel_state.hpp"

#include <algorithm>
#include <cstdint>

#include "voyabon/effects.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/rng.hpp"
#include "voyabon/rules.hpp"

namespace voyabon::duel {

namespace {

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

std::uint32_t tieBreakHash(const DuelState& state, const std::string& cardId) {
    // Deterministic tie-break derived from the match's immutable seed plus the
    // current game context (same inputs -> same output, forever).
    std::string key = "tiebreak|" + std::to_string(state.seedHash) + "|" +
                      std::to_string(state.tickCount) + "|" + std::to_string(state.currentPlayer) +
                      "|" + cardId;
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
    json["action"] = (type == DuelActionType::PlayCard) ? "play" : "end_turn";
    if (type == DuelActionType::PlayCard) {
        json["card_id"] = cardId;
        json["instance_id"] = instanceId;
    }
    return json;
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
    // Player 1's first turn begins immediately: ramp + refill their mana.
    beginTurn(state, state.currentPlayer);
    return state;
}

// --- Rules API ----------------------------------------------------------------

std::vector<DuelAction> getLegalActions(const DuelState& state, const core::Project& project) {
    std::vector<DuelAction> actions;
    if (state.players.empty()) return actions;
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
    DuelAction best{DuelActionType::EndTurn, "", 0};
    bool bestIsPlay = false;
    std::int64_t bestScore = 0;
    int bestCost = 0;
    std::uint32_t bestHash = 0;

    for (const auto& action : actions) {
        if (action.type != DuelActionType::PlayCard) continue;
        const auto* definition = findCard(project, action.cardId);
        const int cost = definition ? definition->cost : 0;
        const std::int64_t score = scorePlay(state, project, state.currentPlayer, action.cardId);
        // A play that gains nothing (e.g. a heal at full HP) is not chosen;
        // ending the turn is at least as good and saves the card.
        if (score <= 0) continue;
        const std::uint32_t hash = tieBreakHash(state, action.cardId);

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

    const int actor = state.currentPlayer;
    const int enemy = 1 - actor;

    auto newState = state;  // copy

    if (action.type == DuelActionType::PlayCard) {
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

        // Resolve effects in source order. HP math runs in int64 and is
        // clamped before narrowing; heals never exceed the match's max HP.
        const std::int64_t hpCap = newState.maxHp > 0 ? newState.maxHp : kMaxHp;
        for (const auto& effect : *effects) {
            const int targetIndex = effect.target == EffectTarget::Self ? actor : enemy;
            auto& target = newState.players[targetIndex];
            switch (effect.type) {
                case EffectType::Damage: {
                    const std::int64_t hpAfter = std::max<std::int64_t>(
                        0, static_cast<std::int64_t>(target.hp) - effect.amount);
                    target.hp = static_cast<std::int32_t>(hpAfter);
                    break;
                }
                case EffectType::Heal: {
                    if (static_cast<std::int64_t>(target.hp) < hpCap) {
                        const std::int64_t hpAfter = std::min<std::int64_t>(
                            hpCap, static_cast<std::int64_t>(target.hp) + effect.amount);
                        target.hp = static_cast<std::int32_t>(hpAfter);
                    }
                    break;
                }
                case EffectType::Draw:
                    drawCards(target, effect.amount);
                    break;
            }
        }

        // Spend the card's mana cost, then move it to the played pile.
        newState.players[actor].mana = static_cast<std::uint32_t>(available - cost);
        newState.players[actor].played.push_back(playedCard);
    } else if (action.type != DuelActionType::EndTurn) {
        return std::unexpected(
            core::ErrorRecord("unknown-action", "unknown action type", nlohmann::json{{}}));
    }

    newState.tickCount = state.tickCount + 1;

    // Draw for the acting player (skipped when the deck is empty).
    drawCards(newState.players[actor], newState.drawPerTurn);

    // Alternate the current player.
    newState.currentPlayer = enemy;

    // Winner: an HP total at 0 loses. If a self-damaging action drops both
    // players to 0, the acting player loses (self-destruct backfires).
    const bool actorDead = newState.players[actor].hp <= 0;
    const bool enemyDead = newState.players[enemy].hp <= 0;
    if (actorDead || enemyDead) {
        newState.winner = (enemyDead && !actorDead) ? actor : enemy;
    } else {
        // Begin the new current player's turn: ramp + refill their mana.
        beginTurn(newState, enemy);
    }

    return newState;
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
        if (bothPlayersEmpty(summary.state)) {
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
        entry.player = summary.state.players[summary.state.currentPlayer].id;
        if (action.type == DuelActionType::PlayCard) {
            const auto summaryEffects = cardEffectSummary(project, action.cardId);
            entry.action = "play";
            entry.cardId = action.cardId;
            entry.damage = summaryEffects.damage;
            entry.heal = summaryEffects.heal;
            entry.draw = summaryEffects.draw;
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

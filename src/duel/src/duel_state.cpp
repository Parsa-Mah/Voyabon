// voyabon-duel - duel state + rules implementation.
#include "voyabon/duel_state.hpp"

#include <algorithm>
#include <cstdint>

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

std::uint32_t tieBreakHash(const DuelState& state, const std::string& cardId) {
    // Deterministic tie-break derived from the match's immutable seed plus the
    // current game context (same inputs -> same output, forever).
    std::string key = "tiebreak|" + std::to_string(state.seedHash) + "|" +
                      std::to_string(state.tickCount) + "|" +
                      std::to_string(state.currentPlayer) + "|" + cardId;
    return core::SplitMix64(core::fnv1a64(key)).nextU32();
}

const core::CardDefinition* findCard(const core::Project& project, const std::string& cardId) {
    for (const auto& card : project.cards) {
        if (card.id == cardId) return &card;
    }
    return nullptr;
}

}  // namespace

// --- Serialization -----------------------------------------------------------

nlohmann::json DuelPlayer::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["id"] = id;
    json["hp"] = hp;
    auto toArray = [](const std::vector<core::CardInstance>& instances) {
        nlohmann::json array = nlohmann::json::array();
        for (const auto& instance : instances) array.push_back(instance.toJSON());
        return array;
    };
    json["hand"] = toArray(hand);
    json["deck"] = toArray(deck);
    json["played"] = toArray(played);
    return json;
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
    return json;
}

nlohmann::json DuelSummary::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["valid"] = ok;
    if (!ok) {
        json["errors"] = nlohmann::json::array({ error.toJSON() });
        return json;
    }
    json["winner"] = winner;
    json["reason"] = reason;
    json["turn_count"] = state.tickCount;
    nlohmann::json finalHp = nlohmann::json({});
    for (const auto& player : state.players) finalHp[player.id] = player.hp;
    json["final_hp"] = finalHp;
    json["replay"] = nlohmann::json::array();
    for (const auto& entry : replay) json["replay"].push_back(entry.toJSON());
    return json;
}

// --- Initial state -----------------------------------------------------------

std::expected<DuelState, core::ErrorRecord> createDuel(
    const core::Project& project,
    const DuelConfig& config) {
    const auto& players = project.matchConfig.players;
    if (config.deckIds.size() != static_cast<std::size_t>(players)) {
        return std::unexpected(core::ErrorRecord(
            "invalid-type",
            "deck_ids must list exactly one deck per player (" +
                std::to_string(players) + " players)",
            nlohmann::json{{"deck_ids", config.deckIds}}));
    }

    // Seed: the same immutable input the core uses (canonical deck contents).
    const std::uint64_t seedHash = core::fnv1a64(core::canonicalDeckString(project));

    DuelState state;
    state.tickCount = 0;
    state.seedHash = seedHash;
    state.drawPerTurn = config.drawPerTurn;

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
            return std::unexpected(core::ErrorRecord(
                "unresolvable-reference",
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

        const auto dealCount = std::min(
            static_cast<std::size_t>(config.startingHand), deckInstances.size());
        player.hand.assign(deckInstances.begin(), deckInstances.begin() + dealCount);
        player.deck.assign(deckInstances.begin() + dealCount, deckInstances.end());
        state.players.push_back(player);
    }

    state.currentPlayer = 0;
    return state;
}

// --- Rules API ----------------------------------------------------------------

std::vector<DuelAction> getLegalActions(const DuelState& state) {
    std::vector<DuelAction> actions;
    if (state.players.empty()) return actions;
    if (state.currentPlayer < 0 ||
        state.currentPlayer >= static_cast<int>(state.players.size())) {
        return actions;
    }
    for (const auto& instance : state.players[state.currentPlayer].hand) {
        actions.push_back({DuelActionType::PlayCard, instance.cardId, instance.instanceId});
    }
    actions.push_back({DuelActionType::EndTurn, "", 0});
    return actions;
}

DuelAction chooseAction(const DuelState& state, const core::Project& project) {
    auto actions = getLegalActions(state);
    DuelAction best{DuelActionType::EndTurn, "", 0};
    bool bestIsPlay = false;
    int bestCost = 0;
    int bestDamage = 0;
    std::uint32_t bestHash = 0;

    for (const auto& action : actions) {
        if (action.type != DuelActionType::PlayCard) continue;
        const auto* definition = findCard(project, action.cardId);
        const int cost = definition ? definition->cost : 0;
        const int damage = damageDealtByCard(project, action.cardId);
        const std::uint32_t hash = tieBreakHash(state, action.cardId);

        const bool isBetter = !bestIsPlay ||
            cost < bestCost ||
            (cost == bestCost && damage > bestDamage) ||
            (cost == bestCost && damage == bestDamage && hash < bestHash);
        if (isBetter) {
            best = action;
            bestIsPlay = true;
            bestCost = cost;
            bestDamage = damage;
            bestHash = hash;
        }
    }
    return best;
}

std::int32_t damageDealtByCard(const core::Project& project, const std::string& cardId) {
    const auto* definition = findCard(project, cardId);
    if (definition == nullptr) return 0;
    std::int32_t total = 0;
    for (const auto& effect : definition->effects) {
        if (effect.type != "damage") continue;
        auto amountIt = effect.payload.find("amount");
        if (amountIt == effect.payload.end() || !amountIt->is_number_integer()) continue;
        total += static_cast<std::int32_t>(amountIt->get<std::int64_t>());
    }
    return total;
}

std::expected<DuelState, core::ErrorRecord> applyAction(
    const DuelState& state, const DuelAction& action, const core::Project& project) {
    if (state.players.empty()) {
        return std::unexpected(core::ErrorRecord(
            "invalid-state", "duel has no players", nlohmann::json{{}}));
    }
    if (state.currentPlayer < 0 ||
        state.currentPlayer >= static_cast<int>(state.players.size())) {
        return std::unexpected(core::ErrorRecord(
            "invalid-state", "current player index is out of range",
            nlohmann::json{{"current_player", state.currentPlayer}}));
    }
    if (state.winner >= 0) {
        return std::unexpected(core::ErrorRecord(
            "invalid-state", "match is already over",
            nlohmann::json{{"winner", state.winner}}));
    }
    if (state.players.size() != 2) {
        return std::unexpected(core::ErrorRecord(
            "invalid-state", "the duel layer supports exactly 2 players",
            nlohmann::json{{"players", state.players.size()}}));
    }

    const int actor = state.currentPlayer;
    const int enemy = 1 - actor;

    auto newState = state;  // copy

    if (action.type == DuelActionType::PlayCard) {
        // The card must be in the acting player's hand.
        auto& hand = newState.players[actor].hand;
        auto instanceIt = std::find_if(hand.begin(), hand.end(),
            [&](const core::CardInstance& instance) {
                return instance.instanceId == action.instanceId && instance.cardId == action.cardId;
            });
        if (instanceIt == hand.end()) {
            return std::unexpected(core::ErrorRecord(
                "invalid-action",
                "card instance is not in the current player's hand",
                nlohmann::json{{"instance_id", action.instanceId}}));
        }

        // Resolve effects. Only "damage" is supported; every other effect is
        // rejected honestly rather than silently ignored.
        const auto* definition = findCard(project, action.cardId);
        if (definition == nullptr) {
            return std::unexpected(core::ErrorRecord(
                "unresolvable-reference",
                "unknown card definition id: " + action.cardId,
                nlohmann::json{{"card_id", action.cardId}}));
        }
        std::int32_t totalDamage = 0;
        for (const auto& effect : definition->effects) {
            if (effect.type != "damage") {
                return std::unexpected(core::ErrorRecord(
                    "unknown-effect-type",
                    "card '" + definition->id + "' uses unsupported effect type '" + effect.type + "'",
                    nlohmann::json{{"card_id", definition->id}, {"effect_type", effect.type}}));
            }
            auto amountIt = effect.payload.find("amount");
            if (amountIt == effect.payload.end() || !amountIt->is_number_integer() ||
                amountIt->get<std::int64_t>() < 1) {
                return std::unexpected(core::ErrorRecord(
                    "invalid-type",
                    "damage effect of card '" + definition->id + "' requires integer 'amount' >= 1",
                    nlohmann::json{{"card_id", definition->id}, {"effect_type", "damage"}}));
            }
            totalDamage += static_cast<std::int32_t>(amountIt->get<std::int64_t>());
        }

        // Apply damage to the enemy (floors at 0).
        auto& enemyState = newState.players[enemy];
        enemyState.hp = std::max<std::int32_t>(0, enemyState.hp - totalDamage);

        // Move the card from hand to the played pile.
        newState.players[actor].played.push_back(*instanceIt);
        newState.players[actor].hand.erase(instanceIt);
    } else if (action.type != DuelActionType::EndTurn) {
        return std::unexpected(core::ErrorRecord(
            "unknown-action", "unknown action type", nlohmann::json{{}}));
    }

    newState.tickCount = state.tickCount + 1;

    // Draw for the acting player (skipped when the deck is empty).
    if (newState.drawPerTurn > 0) {
        auto& drawPlayer = newState.players[actor];
        std::uint32_t drawn = 0;
        while (drawn < newState.drawPerTurn && !drawPlayer.deck.empty()) {
            drawPlayer.hand.push_back(drawPlayer.deck.front());
            drawPlayer.deck.erase(drawPlayer.deck.begin());
            ++drawn;
        }
    }

    // Alternate the current player.
    newState.currentPlayer = enemy;

    // Winner: the enemy whose HP reached 0 loses; the actor wins.
    if (newState.players[enemy].hp <= 0) {
        newState.winner = actor;
    }

    return newState;
}

// --- Run loop ----------------------------------------------------------------

DuelSummary runDuel(const core::Project& project, const DuelConfig& config) {
    DuelSummary summary;

    auto created = createDuel(project, config);
    if (!created.has_value()) {
        summary.ok = false;
        summary.error = created.error();
        return summary;
    }
    summary.state = *created;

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
        auto next = applyAction(summary.state, action, project);
        if (!next.has_value()) {
            summary.ok = false;
            summary.error = next.error();
            return summary;
        }

        ReplayEntry entry;
        entry.tick = summary.state.tickCount + 1;
        entry.player = summary.state.players[summary.state.currentPlayer].id;
        if (action.type == DuelActionType::PlayCard) {
            entry.action = "play";
            entry.cardId = action.cardId;
            entry.damage = damageDealtByCard(project, action.cardId);
        } else {
            entry.action = "end_turn";
            entry.damage = 0;
        }
        summary.replay.push_back(entry);
        summary.state = *next;
    }

    if (summary.reason == "eliminated") {
        summary.winner = summary.state.players[summary.state.winner].id;
    } else {
        summary.winner = "timeout";
    }
    summary.ok = true;
    return summary;
}

}  // namespace voyabon::duel

// voyabon-core - data-oriented state model implementation.
#include "voyabon/types.hpp"

#include <limits>
#include <utility>

#include "voyabon/hash.hpp"

namespace voyabon::core {

// --- EffectRecord ---------------------------------------------------------

nlohmann::json EffectRecord::toJSON() const {
    // sorted key order (std::map): {"payload": ..., "type": ...}
    nlohmann::json record = nlohmann::json({});
    record["payload"] = payload;
    record["type"] = type;
    return record;
}

std::expected<EffectRecord, ErrorRecord> EffectRecord::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(ErrorRecord("invalid-type", "effect record must be an object",
                                           nlohmann::json{{"expected", "object"}}));
    }
    auto typeIt = json.find("type");
    if (typeIt == json.end() || !typeIt->is_string() || typeIt->get<std::string>().empty()) {
        return std::unexpected(ErrorRecord("missing-required-field",
                                           "effect record requires a non-empty string 'type'",
                                           nlohmann::json{{"field", "type"}}));
    }
    auto payloadIt = json.find("payload");
    nlohmann::json payload = payloadIt != json.end() ? *payloadIt : nlohmann::json({});
    if (!payload.is_object()) {
        return std::unexpected(ErrorRecord("invalid-type",
                                           "effect record 'payload' must be an object",
                                           nlohmann::json{{"field", "payload"}}));
    }
    return EffectRecord(typeIt->get<std::string>(), payload);
}

// --- CardVisual -----------------------------------------------------------

bool CardVisual::empty() const {
    return templateId.empty() && artAssetId.empty() && overrides.empty();
}

nlohmann::json CardVisual::toJSON() const {
    nlohmann::json visual = nlohmann::json::object();
    if (!artAssetId.empty()) visual["art"] = artAssetId;
    if (!overrides.empty()) visual["overrides"] = overrides;
    if (!templateId.empty()) visual["template"] = templateId;
    return visual;
}

std::expected<CardVisual, ErrorRecord> CardVisual::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(ErrorRecord("invalid-type", "card 'visual' must be an object",
                                           nlohmann::json{{"field", "visual"}}));
    }

    CardVisual visual;
    auto templateIt = json.find("template");
    if (templateIt != json.end()) {
        if (!templateIt->is_string() || templateIt->get<std::string>().empty()) {
            return std::unexpected(ErrorRecord("invalid-type",
                                               "card visual 'template' must be a non-empty string",
                                               nlohmann::json{{"field", "visual.template"}}));
        }
        visual.templateId = templateIt->get<std::string>();
    }

    auto artIt = json.find("art");
    if (artIt != json.end()) {
        if (!artIt->is_string() || artIt->get<std::string>().empty()) {
            return std::unexpected(ErrorRecord("invalid-type",
                                               "card visual 'art' must be a non-empty string",
                                               nlohmann::json{{"field", "visual.art"}}));
        }
        visual.artAssetId = artIt->get<std::string>();
    }

    auto overridesIt = json.find("overrides");
    if (overridesIt != json.end()) {
        if (!overridesIt->is_object()) {
            return std::unexpected(ErrorRecord("invalid-type",
                                               "card visual 'overrides' must be an object",
                                               nlohmann::json{{"field", "visual.overrides"}}));
        }
        visual.overrides = *overridesIt;
    }
    return visual;
}

// --- CardDefinition -------------------------------------------------------

nlohmann::json CardDefinition::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["cost"] = cost;
    json["effects"] = nlohmann::json::array();
    for (const auto& effect : effects)
        json["effects"].push_back(effect.toJSON());
    json["id"] = id;
    json["name"] = name;
    // "sorcery" is the default and is omitted so pre-interaction-model card
    // JSON keeps its exact bytes and ETag.
    if (timing != "sorcery") json["timing"] = timing;
    // "spell" is the default and is omitted so pre-board-model card JSON keeps
    // its exact bytes and ETag; health is omitted when absent (0).
    if (kind != "spell") json["kind"] = kind;
    if (health > 0) json["health"] = health;
    // Emit non-empty objects; non-object values are serialized as-is so
    // validation/round-trip rejects them instead of silently dropping them.
    if (!alternativeCost.is_object() || !alternativeCost.empty()) {
        json["alternative_cost"] = alternativeCost;
    }
    if (!visual.empty()) json["visual"] = visual.toJSON();
    return json;
}

std::expected<CardDefinition, ErrorRecord> CardDefinition::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(ErrorRecord("invalid-type", "card definition must be an object",
                                           nlohmann::json{{"expected", "object"}}));
    }

    auto idIt = json.find("id");
    if (idIt == json.end() || !idIt->is_string() || idIt->get<std::string>().empty()) {
        return std::unexpected(ErrorRecord("missing-required-field",
                                           "card definition requires a non-empty string 'id'",
                                           nlohmann::json{{"field", "id"}}));
    }
    auto nameIt = json.find("name");
    if (nameIt == json.end() || !nameIt->is_string() || nameIt->get<std::string>().empty()) {
        return std::unexpected(ErrorRecord("missing-required-field",
                                           "card definition requires a non-empty string 'name'",
                                           nlohmann::json{{"field", "name"}}));
    }
    auto costIt = json.find("cost");
    if (costIt == json.end() || !costIt->is_number_integer() || costIt->get<std::int64_t>() < 0 ||
        costIt->get<std::int64_t>() > static_cast<std::int64_t>(INT32_MAX)) {
        return std::unexpected(
            ErrorRecord("missing-required-field",
                        "card definition requires an integer 'cost' in [0, INT32_MAX]",
                        nlohmann::json{{"field", "cost"}}));
    }

    std::vector<EffectRecord> effects;
    auto effectsIt = json.find("effects");
    if (effectsIt != json.end()) {
        if (!effectsIt->is_array()) {
            return std::unexpected(ErrorRecord("invalid-type",
                                               "card definition 'effects' must be an array",
                                               nlohmann::json{{"field", "effects"}}));
        }
        if (effectsIt->size() > kMaxCardEffects) {
            return std::unexpected(ErrorRecord(
                "too-many-effects",
                "card definition declares " + std::to_string(effectsIt->size()) +
                    " effects; the maximum is " + std::to_string(kMaxCardEffects),
                nlohmann::json{{"field", "effects"}, {"maximum", kMaxCardEffects}}));
        }
        for (const auto& effectJson : *effectsIt) {
            auto effect = EffectRecord::fromJSON(effectJson);
            if (!effect.has_value()) {
                return std::unexpected(effect.error());
            }
            effects.push_back(*effect);
        }
    }

    std::string timing = "sorcery";
    auto timingIt = json.find("timing");
    if (timingIt != json.end()) {
        if (!timingIt->is_string() || timingIt->get<std::string>().empty() ||
            timingIt->get<std::string>().size() > 64) {
            return std::unexpected(ErrorRecord(
                "invalid-type",
                "card definition 'timing' must be a non-empty string of at most 64 characters",
                nlohmann::json{{"field", "timing"}}));
        }
        timing = timingIt->get<std::string>();
    }

    std::string kind = "spell";
    auto kindIt = json.find("kind");
    if (kindIt != json.end()) {
        if (!kindIt->is_string() || kindIt->get<std::string>().empty() ||
            kindIt->get<std::string>().size() > 64) {
            return std::unexpected(ErrorRecord(
                "invalid-type",
                "card definition 'kind' must be a non-empty string of at most 64 characters",
                nlohmann::json{{"field", "kind"}}));
        }
        kind = kindIt->get<std::string>();
    }

    std::int32_t health = 0;
    auto healthIt = json.find("health");
    if (healthIt != json.end()) {
        if (!healthIt->is_number_integer() || healthIt->get<std::int64_t>() < 0 ||
            healthIt->get<std::int64_t>() > std::numeric_limits<std::int32_t>::max()) {
            return std::unexpected(ErrorRecord(
                "invalid-type",
                "card definition 'health' must be an integer in [0, INT32_MAX]",
                nlohmann::json{{"field", "health"}}));
        }
        health = static_cast<std::int32_t>(healthIt->get<std::int64_t>());
    }

    nlohmann::json alternativeCost = nlohmann::json::object();
    auto alternativeIt = json.find("alternative_cost");
    if (alternativeIt != json.end()) {
        if (!alternativeIt->is_object()) {
            return std::unexpected(ErrorRecord(
                "invalid-type", "card definition 'alternative_cost' must be an object",
                nlohmann::json{{"field", "alternative_cost"}}));
        }
        auto costTypeIt = alternativeIt->find("type");
        if (costTypeIt == alternativeIt->end() || !costTypeIt->is_string() ||
            costTypeIt->get<std::string>().empty()) {
            return std::unexpected(ErrorRecord(
                "missing-required-field",
                "card definition 'alternative_cost' requires non-empty string 'type'",
                nlohmann::json{{"field", "alternative_cost.type"}}));
        }
        auto amountIt = alternativeIt->find("amount");
        if (amountIt == alternativeIt->end() || !amountIt->is_number_integer() ||
            amountIt->get<std::int64_t>() < 1 ||
            amountIt->get<std::int64_t>() > std::numeric_limits<std::int32_t>::max()) {
            return std::unexpected(ErrorRecord(
                "invalid-type",
                "card definition 'alternative_cost.amount' must be an integer in [1, INT32_MAX]",
                nlohmann::json{{"field", "alternative_cost.amount"}}));
        }
        alternativeCost = *alternativeIt;
    }

    CardVisual visual;
    auto visualIt = json.find("visual");
    if (visualIt != json.end()) {
        auto parsed = CardVisual::fromJSON(*visualIt);
        if (!parsed.has_value()) return std::unexpected(parsed.error());
        visual = std::move(*parsed);
    }

    return CardDefinition{idIt->get<std::string>(), nameIt->get<std::string>(),
                          static_cast<std::int32_t>(costIt->get<std::int64_t>()), effects,
                          std::move(visual), std::move(timing), std::move(kind), health,
                          std::move(alternativeCost)};
}

// --- CardInstance ----------------------------------------------------------

nlohmann::json CardInstance::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["card_id"] = cardId;
    json["instance_id"] = instanceId;
    return json;
}

std::expected<CardInstance, ErrorRecord> CardInstance::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(ErrorRecord("invalid-type", "card instance must be an object",
                                           nlohmann::json{{"expected", "object"}}));
    }
    auto idIt = json.find("instance_id");
    if (idIt == json.end() || !idIt->is_number_integer()) {
        return std::unexpected(ErrorRecord("missing-required-field",
                                           "card instance requires integer 'instance_id'",
                                           nlohmann::json{{"field", "instance_id"}}));
    }
    auto cardIt = json.find("card_id");
    if (cardIt == json.end() || !cardIt->is_string() || cardIt->get<std::string>().empty()) {
        return std::unexpected(ErrorRecord("missing-required-field",
                                           "card instance requires a non-empty string 'card_id'",
                                           nlohmann::json{{"field", "card_id"}}));
    }
    auto instanceValue = idIt->get<std::int64_t>();
    if (instanceValue < 0 || instanceValue > 0xFFFFFFFFull) {
        return std::unexpected(ErrorRecord("out-of-range",
                                           "card instance 'instance_id' out of range",
                                           nlohmann::json{{"field", "instance_id"}}));
    }
    return CardInstance(static_cast<std::uint32_t>(instanceValue), cardIt->get<std::string>());
}

// --- Player ----------------------------------------------------------------

nlohmann::json Player::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["hand"] = nlohmann::json::array();
    for (const auto& instance : hand)
        json["hand"].push_back(instance.toJSON());
    json["id"] = id;
    return json;
}

std::expected<Player, ErrorRecord> Player::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(ErrorRecord("invalid-type", "player must be an object",
                                           nlohmann::json{{"expected", "object"}}));
    }
    auto idIt = json.find("id");
    if (idIt == json.end() || !idIt->is_string() || idIt->get<std::string>().empty()) {
        return std::unexpected(ErrorRecord("missing-required-field",
                                           "player requires a non-empty string 'id'",
                                           nlohmann::json{{"field", "id"}}));
    }
    std::vector<CardInstance> hand;
    auto handIt = json.find("hand");
    if (handIt != json.end()) {
        if (!handIt->is_array()) {
            return std::unexpected(ErrorRecord("invalid-type", "player 'hand' must be an array",
                                               nlohmann::json{{"field", "hand"}}));
        }
        for (const auto& instanceJson : *handIt) {
            auto instance = CardInstance::fromJSON(instanceJson);
            if (!instance.has_value()) {
                return std::unexpected(instance.error());
            }
            hand.push_back(*instance);
        }
    }
    Player player(idIt->get<std::string>());
    player.hand = hand;
    return player;
}

// --- EngineState ------------------------------------------------------------

nlohmann::json EngineState::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["board"] = nlohmann::json::array();
    for (const auto& instance : board)
        json["board"].push_back(instance.toJSON());
    json["players"] = nlohmann::json::array();
    for (const auto& player : players)
        json["players"].push_back(player.toJSON());
    json["seed_hash"] = formatHashHex(seedHash);
    json["tick_count"] = tickCount;
    return json;
}

std::expected<EngineState, ErrorRecord> EngineState::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(ErrorRecord("invalid-type", "engine state must be an object",
                                           nlohmann::json{{"expected", "object"}}));
    }

    auto tickIt = json.find("tick_count");
    if (tickIt == json.end() || !tickIt->is_number_integer() || tickIt->get<std::int64_t>() < 0) {
        return std::unexpected(ErrorRecord("missing-required-field",
                                           "engine state requires integer 'tick_count' >= 0",
                                           nlohmann::json{{"field", "tick_count"}}));
    }

    auto seedIt = json.find("seed_hash");
    if (seedIt == json.end() || !seedIt->is_string()) {
        return std::unexpected(ErrorRecord("missing-required-field",
                                           "engine state requires string 'seed_hash' (hex)",
                                           nlohmann::json{{"field", "seed_hash"}}));
    }
    auto parsedSeed = hashFromHex(seedIt->get<std::string>());
    if (!parsedSeed.has_value()) {
        return std::unexpected(ErrorRecord("invalid-type",
                                           "engine state 'seed_hash' is not valid hex",
                                           nlohmann::json{{"field", "seed_hash"}}));
    }

    std::vector<Player> players;
    auto playersIt = json.find("players");
    if (playersIt != json.end()) {
        if (!playersIt->is_array()) {
            return std::unexpected(ErrorRecord("invalid-type",
                                               "engine state 'players' must be an array",
                                               nlohmann::json{{"field", "players"}}));
        }
        for (const auto& playerJson : *playersIt) {
            auto player = Player::fromJSON(playerJson);
            if (!player.has_value()) {
                return std::unexpected(player.error());
            }
            players.push_back(*player);
        }
    }

    std::vector<CardInstance> board;
    auto boardIt = json.find("board");
    if (boardIt != json.end()) {
        if (!boardIt->is_array()) {
            return std::unexpected(ErrorRecord("invalid-type",
                                               "engine state 'board' must be an array",
                                               nlohmann::json{{"field", "board"}}));
        }
        for (const auto& instanceJson : *boardIt) {
            auto instance = CardInstance::fromJSON(instanceJson);
            if (!instance.has_value()) {
                return std::unexpected(instance.error());
            }
            board.push_back(*instance);
        }
    }

    return EngineState(static_cast<std::uint64_t>(tickIt->get<std::int64_t>()), *parsedSeed,
                       players, board);
}

}  // namespace voyabon::core

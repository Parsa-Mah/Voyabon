// voyabon-duel - card-effect parsing and validation (Phase 2, EV-40;
// Phase 12 P12.2, EV-144; Phase 12 P12.3, EV-145 adds board entity targeting,
// destroy/exile/discard, and entity card kind/health validation).
#include "voyabon/effects.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <string>

#include "voyabon/duel_config.hpp"

namespace voyabon::duel {

namespace {

core::ErrorRecord effectError(const std::string& code, const std::string& message,
                              const std::string& cardId, const std::string& effectType,
                              nlohmann::json context = nlohmann::json::object()) {
    context["effect_type"] = effectType;
    if (!cardId.empty()) context["card_id"] = cardId;
    return core::ErrorRecord(code, message, std::move(context));
}

std::string cardLabel(const std::string& cardId) {
    return cardId.empty() ? std::string("<unknown>") : cardId;
}

std::optional<EffectType> parseEffectType(const std::string& name) {
    if (name == "damage") return EffectType::Damage;
    if (name == "heal") return EffectType::Heal;
    if (name == "draw") return EffectType::Draw;
    if (name == "destroy") return EffectType::Destroy;
    if (name == "exile") return EffectType::Exile;
    if (name == "discard") return EffectType::Discard;
    if (name == "trigger") return EffectType::Trigger;
    if (name == "continuous") return EffectType::Continuous;
    if (name == "condition") return EffectType::Condition;
    if (name == "keyword") return EffectType::Keyword;
    return std::nullopt;
}

std::optional<ConditionCheck> parseConditionCheckName(const std::string& name) {
    if (name == "self_hp_at_most") return ConditionCheck::SelfHpAtMost;
    if (name == "enemy_hp_at_most") return ConditionCheck::EnemyHpAtMost;
    if (name == "self_controls_entity") return ConditionCheck::SelfControlsEntity;
    if (name == "enemy_controls_entity") return ConditionCheck::EnemyControlsEntity;
    if (name == "self_hand_at_least") return ConditionCheck::SelfHandAtLeast;
    if (name == "enemy_hand_at_least") return ConditionCheck::EnemyHandAtLeast;
    return std::nullopt;
}

std::optional<Keyword> parseKeywordName(const std::string& name) {
    if (name == "ward") return Keyword::Ward;
    if (name == "lifesteal") return Keyword::Lifesteal;
    if (name == "hexproof") return Keyword::Hexproof;
    return std::nullopt;
}

bool conditionNeedsValue(ConditionCheck check) {
    switch (check) {
        case ConditionCheck::SelfHpAtMost:
        case ConditionCheck::EnemyHpAtMost:
        case ConditionCheck::SelfHandAtLeast:
        case ConditionCheck::EnemyHandAtLeast:
            return true;
        case ConditionCheck::SelfControlsEntity:
        case ConditionCheck::EnemyControlsEntity:
            return false;
    }
    return false;
}

std::optional<EffectScope> parseScopeName(const std::string& name) {
    if (name == "self") return EffectScope::Self;
    if (name == "enemy") return EffectScope::Enemy;
    if (name == "any") return EffectScope::Any;
    return std::nullopt;
}

std::optional<TriggerEvent> parseTriggerEventName(const std::string& name) {
    if (name == "card_played") return TriggerEvent::CardPlayed;
    if (name == "turn_start") return TriggerEvent::TurnStart;
    if (name == "damage_taken") return TriggerEvent::DamageTaken;
    return std::nullopt;
}

bool immediateStatName(const std::string& name, EffectType& out) {
    if (name == "damage") {
        out = EffectType::Damage;
        return true;
    }
    if (name == "heal") {
        out = EffectType::Heal;
        return true;
    }
    if (name == "draw") {
        out = EffectType::Draw;
        return true;
    }
    return false;
}

std::vector<EffectTarget> allowedTargets(EffectType type, bool nested) {
    if (nested) {
        if (type == EffectType::Damage || type == EffectType::Heal ||
            type == EffectType::Draw) {
            return {EffectTarget::Self, EffectTarget::Enemy};
        }
        return {};
    }
    switch (type) {
        case EffectType::Damage:
        case EffectType::Heal:
            return {EffectTarget::Self, EffectTarget::Enemy, EffectTarget::SelfEntity,
                    EffectTarget::EnemyEntity};
        case EffectType::Draw:
        case EffectType::Discard:
            return {EffectTarget::Self, EffectTarget::Enemy};
        case EffectType::Destroy:
        case EffectType::Exile:
            return {EffectTarget::SelfEntity, EffectTarget::EnemyEntity};
        case EffectType::Trigger:
        case EffectType::Continuous:
        case EffectType::Condition:
        case EffectType::Keyword:
            return {};
    }
    return {};
}

nlohmann::json targetNames(const std::vector<EffectTarget>& targets) {
    nlohmann::json names = nlohmann::json::array();
    for (const auto target : targets) names.push_back(effectTargetName(target));
    return names;
}

std::expected<ResolvedEffect, core::ErrorRecord>
parseImmediateEffect(const core::EffectRecord& effect, EffectType type, const std::string& cardId,
                     bool nested) {
    const std::string& rawType = effect.type;
    const bool requiresAmount = type == EffectType::Damage || type == EffectType::Heal ||
                                type == EffectType::Draw || type == EffectType::Discard;
    std::int64_t amount = 0;
    auto amountIt = effect.payload.find("amount");
    if (requiresAmount) {
        if (amountIt == effect.payload.end() || !amountIt->is_number_integer() ||
            amountIt->get<std::int64_t>() < 1 || amountIt->get<std::int64_t>() > kMaxDamage) {
            return std::unexpected(effectError(
                "invalid-type",
                std::string(effectTypeName(type)) + " effect of card '" + cardLabel(cardId) +
                    "' requires integer 'amount' in [1, " + std::to_string(kMaxDamage) + "]",
                cardId, rawType, nlohmann::json{{"field", "amount"}}));
        }
        amount = amountIt->get<std::int64_t>();
    } else if (amountIt != effect.payload.end()) {
        return std::unexpected(effectError(
            "invalid-type",
            std::string(effectTypeName(type)) + " effect of card '" + cardLabel(cardId) +
                "' does not accept 'amount'",
            cardId, rawType, nlohmann::json{{"field", "amount"}}));
    }

    const auto allowed = allowedTargets(type, nested);
    EffectTarget target = defaultEffectTarget(type);
    auto targetIt = effect.payload.find("target");
    if (targetIt != effect.payload.end()) {
        if (!targetIt->is_string()) {
            return std::unexpected(effectError(
                "invalid-target",
                std::string(effectTypeName(type)) + " effect of card '" + cardLabel(cardId) +
                    "' requires string 'target'",
                cardId, rawType, nlohmann::json{{"field", "target"}}));
        }
        const auto parsedTarget = parseEffectTargetName(targetIt->get<std::string>());
        if (!parsedTarget.has_value() ||
            std::find(allowed.begin(), allowed.end(), *parsedTarget) == allowed.end()) {
            return std::unexpected(effectError(
                "invalid-target",
                std::string(effectTypeName(type)) + " effect of card '" + cardLabel(cardId) +
                    "' has unsupported target '" + targetIt->get<std::string>() + "'",
                cardId, rawType,
                nlohmann::json{{"field", "target"},
                               {"value", *targetIt},
                               {"supported", targetNames(allowed)}}));
        }
        target = *parsedTarget;
    } else if (std::find(allowed.begin(), allowed.end(), target) == allowed.end()) {
        return std::unexpected(effectError(
            "invalid-target",
            std::string(effectTypeName(type)) + " effect of card '" + cardLabel(cardId) +
                "' requires an explicit target",
            cardId, rawType,
            nlohmann::json{{"field", "target"}, {"supported", targetNames(allowed)}}));
    }

    ResolvedEffect resolved;
    resolved.type = type;
    resolved.target = target;
    resolved.amount = static_cast<std::int32_t>(amount);
    return resolved;
}

std::expected<ResolvedEffect, core::ErrorRecord>
parseTriggerEffect(const core::EffectRecord& effect, const std::string& cardId) {
    const nlohmann::json& payload = effect.payload;
    auto whenIt = payload.find("when");
    if (whenIt == payload.end() || !whenIt->is_string()) {
        return std::unexpected(effectError(
            "invalid-type",
            "trigger effect of card '" + cardLabel(cardId) +
                "' requires string 'when' ('card_played', 'turn_start', or 'damage_taken')",
            cardId, "trigger", nlohmann::json{{"field", "when"}}));
    }
    const auto event = parseTriggerEventName(whenIt->get<std::string>());
    if (!event.has_value()) {
        return std::unexpected(effectError(
            "invalid-type",
            "trigger effect of card '" + cardLabel(cardId) + "' has unknown event '" +
                whenIt->get<std::string>() +
                "' (expected 'card_played', 'turn_start', or 'damage_taken')",
            cardId, "trigger",
            nlohmann::json{{"field", "when"},
                           {"value", *whenIt},
                           {"supported", nlohmann::json::array(
                                             {"card_played", "turn_start", "damage_taken"})}}));
    }

    EffectScope subject = EffectScope::Self;
    auto subjectIt = payload.find("subject");
    if (subjectIt != payload.end()) {
        if (!subjectIt->is_string()) {
            return std::unexpected(effectError(
                "invalid-target",
                "trigger effect of card '" + cardLabel(cardId) +
                    "' requires string 'subject' ('self', 'enemy', or 'any')",
                cardId, "trigger", nlohmann::json{{"field", "subject"}}));
        }
        const auto parsedSubject = parseScopeName(subjectIt->get<std::string>());
        if (!parsedSubject.has_value()) {
            return std::unexpected(effectError(
                "invalid-target",
                "trigger effect of card '" + cardLabel(cardId) + "' has unknown subject '" +
                    subjectIt->get<std::string>() + "' (expected 'self', 'enemy', or 'any')",
                cardId, "trigger",
                nlohmann::json{{"field", "subject"}, {"value", *subjectIt}}));
        }
        subject = *parsedSubject;
    }

    auto effectsIt = payload.find("effects");
    if (effectsIt == payload.end() || !effectsIt->is_array() || effectsIt->empty()) {
        return std::unexpected(effectError(
            "missing-required-field",
            "trigger effect of card '" + cardLabel(cardId) +
                "' requires a non-empty array 'effects' of damage/heal/draw records",
            cardId, "trigger", nlohmann::json{{"field", "effects"}}));
    }
    if (effectsIt->size() > kMaxNestedTriggerEffects) {
        return std::unexpected(effectError(
            "out-of-range",
            "trigger effect of card '" + cardLabel(cardId) + "' may contain at most " +
                std::to_string(kMaxNestedTriggerEffects) + " nested effects",
            cardId, "trigger",
            nlohmann::json{{"field", "effects"}, {"maximum", kMaxNestedTriggerEffects}}));
    }

    ResolvedEffect resolved;
    resolved.type = EffectType::Trigger;
    resolved.triggerEvent = *event;
    resolved.triggerSubject = subject;
    for (const auto& nestedJson : *effectsIt) {
        auto nestedRecord = core::EffectRecord::fromJSON(nestedJson);
        if (!nestedRecord.has_value()) {
            return std::unexpected(effectError(
                nestedRecord.error().code,
                "trigger effect of card '" + cardLabel(cardId) +
                    "' has an invalid nested effect: " + nestedRecord.error().message,
                cardId, "trigger", nlohmann::json{{"field", "effects"}}));
        }
        const auto nestedType = parseEffectType(nestedRecord->type);
        if (!nestedType.has_value()) {
            return std::unexpected(effectError(
                "unknown-effect-type",
                "trigger effect of card '" + cardLabel(cardId) +
                    "' uses unsupported nested effect type '" + nestedRecord->type +
                    "' (supported: damage, heal, draw)",
                cardId, "trigger",
                nlohmann::json{{"field", "effects"},
                               {"value", nestedRecord->type},
                               {"supported", nlohmann::json::array({"damage", "heal", "draw"})}}));
        }
        if (*nestedType != EffectType::Damage && *nestedType != EffectType::Heal &&
            *nestedType != EffectType::Draw) {
            return std::unexpected(effectError(
                "invalid-type",
                "trigger effect of card '" + cardLabel(cardId) +
                    "' may contain only damage, heal, or draw effects",
                cardId, "trigger", nlohmann::json{{"field", "effects"}, {"value", nestedRecord->type}}));
        }
        auto nested = parseImmediateEffect(*nestedRecord, *nestedType, cardId, /*nested=*/true);
        if (!nested.has_value()) return std::unexpected(nested.error());
        resolved.triggerEffects.push_back(*nested);
    }
    return resolved;
}

std::expected<ResolvedEffect, core::ErrorRecord>
parseContinuousEffect(const core::EffectRecord& effect, const std::string& cardId) {
    const nlohmann::json& payload = effect.payload;
    auto statIt = payload.find("stat");
    EffectType stat = EffectType::Damage;
    if (statIt == payload.end() || !statIt->is_string() ||
        !immediateStatName(statIt->get<std::string>(), stat)) {
        return std::unexpected(effectError(
            "invalid-type",
            "continuous effect of card '" + cardLabel(cardId) +
                "' requires string 'stat' ('damage', 'heal', or 'draw')",
            cardId, "continuous", nlohmann::json{{"field", "stat"}}));
    }
    auto amountIt = payload.find("amount");
    if (amountIt == payload.end() || !amountIt->is_number_integer()) {
        return std::unexpected(effectError(
            "invalid-type",
            "continuous effect of card '" + cardLabel(cardId) +
                "' requires a non-zero integer 'amount' in [-" + std::to_string(kMaxDamage) +
                ", " + std::to_string(kMaxDamage) + "]",
            cardId, "continuous", nlohmann::json{{"field", "amount"}}));
    }
    const std::int64_t amount = amountIt->get<std::int64_t>();
    if (amount == 0 || amount < -kMaxDamage || amount > kMaxDamage) {
        return std::unexpected(effectError(
            "invalid-type",
            "continuous effect of card '" + cardLabel(cardId) +
                "' requires a non-zero integer 'amount' in [-" + std::to_string(kMaxDamage) +
                ", " + std::to_string(kMaxDamage) + "]",
            cardId, "continuous", nlohmann::json{{"field", "amount"}}));
    }

    EffectScope target = EffectScope::Any;
    auto targetIt = payload.find("target");
    if (targetIt != payload.end()) {
        if (!targetIt->is_string()) {
            return std::unexpected(effectError(
                "invalid-target",
                "continuous effect of card '" + cardLabel(cardId) +
                    "' requires string 'target' ('self', 'enemy', or 'any')",
                cardId, "continuous", nlohmann::json{{"field", "target"}}));
        }
        const auto parsedTarget = parseScopeName(targetIt->get<std::string>());
        if (!parsedTarget.has_value()) {
            return std::unexpected(effectError(
                "invalid-target",
                "continuous effect of card '" + cardLabel(cardId) + "' has unknown target '" +
                    targetIt->get<std::string>() + "' (expected 'self', 'enemy', or 'any')",
                cardId, "continuous",
                nlohmann::json{{"field", "target"}, {"value", *targetIt}}));
        }
        target = *parsedTarget;
    }

    ResolvedEffect resolved;
    resolved.type = EffectType::Continuous;
    resolved.amount = static_cast<std::int32_t>(amount);
    resolved.continuousStat = stat;
    resolved.continuousTarget = target;
    return resolved;
}

std::expected<ResolvedEffect, core::ErrorRecord>
parseConditionEffect(const core::EffectRecord& effect, const std::string& cardId) {
    const nlohmann::json& payload = effect.payload;
    auto checkIt = payload.find("check");
    if (checkIt == payload.end() || !checkIt->is_string()) {
        return std::unexpected(effectError(
            "invalid-type",
            "condition effect of card '" + cardLabel(cardId) +
                "' requires string 'check' (self_hp_at_most, enemy_hp_at_most, "
                "self_controls_entity, enemy_controls_entity, self_hand_at_least, "
                "enemy_hand_at_least)",
            cardId, "condition",
            nlohmann::json{{"field", "check"},
                           {"supported", nlohmann::json::array(
                                             {"self_hp_at_most", "enemy_hp_at_most",
                                              "self_controls_entity", "enemy_controls_entity",
                                              "self_hand_at_least", "enemy_hand_at_least"})}}));
    }
    const auto parsedCheck = parseConditionCheckName(checkIt->get<std::string>());
    if (!parsedCheck.has_value()) {
        return std::unexpected(effectError(
            "invalid-type",
            "condition effect of card '" + cardLabel(cardId) + "' has unknown check '" +
                checkIt->get<std::string>() + "'",
            cardId, "condition",
            nlohmann::json{{"field", "check"},
                           {"value", *checkIt},
                           {"supported", nlohmann::json::array(
                                             {"self_hp_at_most", "enemy_hp_at_most",
                                              "self_controls_entity", "enemy_controls_entity",
                                              "self_hand_at_least", "enemy_hand_at_least"})}}));
    }

    ResolvedEffect resolved;
    resolved.type = EffectType::Condition;
    resolved.conditionCheck = *parsedCheck;

    const bool needsValue = conditionNeedsValue(*parsedCheck);
    auto valueIt = payload.find("value");
    if (needsValue) {
        if (valueIt == payload.end() || !valueIt->is_number_integer()) {
            return std::unexpected(effectError(
                "invalid-type",
                "condition effect of card '" + cardLabel(cardId) +
                    "' requires integer 'value' for check '" + checkIt->get<std::string>() + "'",
                cardId, "condition", nlohmann::json{{"field", "value"}}));
        }
        const std::int64_t raw = valueIt->get<std::int64_t>();
        const bool hpCheck = *parsedCheck == ConditionCheck::SelfHpAtMost ||
                             *parsedCheck == ConditionCheck::EnemyHpAtMost;
        const std::int64_t maximum = hpCheck ? kMaxHp : kMaxDamage;
        if (raw < 0 || raw > maximum) {
            return std::unexpected(effectError(
                "out-of-range",
                "condition effect of card '" + cardLabel(cardId) +
                    "' requires 'value' in [0, " + std::to_string(maximum) + "]",
                cardId, "condition",
                nlohmann::json{{"field", "value"}, {"value", raw}, {"maximum", maximum}}));
        }
        resolved.conditionValue = static_cast<std::int32_t>(raw);
    } else if (valueIt != payload.end()) {
        return std::unexpected(effectError(
            "invalid-type",
            "condition effect of card '" + cardLabel(cardId) + "' check '" +
                checkIt->get<std::string>() + "' does not accept 'value'",
            cardId, "condition", nlohmann::json{{"field", "value"}}));
    }

    auto effectsIt = payload.find("effects");
    if (effectsIt == payload.end() || !effectsIt->is_array() || effectsIt->empty()) {
        return std::unexpected(effectError(
            "missing-required-field",
            "condition effect of card '" + cardLabel(cardId) +
                "' requires a non-empty array 'effects' of immediate records",
            cardId, "condition", nlohmann::json{{"field", "effects"}}));
    }
    if (effectsIt->size() > kMaxNestedConditionEffects) {
        return std::unexpected(effectError(
            "out-of-range",
            "condition effect of card '" + cardLabel(cardId) + "' may contain at most " +
                std::to_string(kMaxNestedConditionEffects) + " nested effects",
            cardId, "condition",
            nlohmann::json{{"field", "effects"}, {"maximum", kMaxNestedConditionEffects}}));
    }
    for (const auto& nestedJson : *effectsIt) {
        auto nestedRecord = core::EffectRecord::fromJSON(nestedJson);
        if (!nestedRecord.has_value()) {
            return std::unexpected(effectError(
                nestedRecord.error().code,
                "condition effect of card '" + cardLabel(cardId) +
                    "' has an invalid nested effect: " + nestedRecord.error().message,
                cardId, "condition", nlohmann::json{{"field", "effects"}}));
        }
        const auto nestedType = parseEffectType(nestedRecord->type);
        if (!nestedType.has_value()) {
            return std::unexpected(effectError(
                "unknown-effect-type",
                "condition effect of card '" + cardLabel(cardId) +
                    "' uses unsupported nested effect type '" + nestedRecord->type +
                    "' (supported: damage, heal, draw, destroy, exile, discard)",
                cardId, "condition",
                nlohmann::json{{"field", "effects"},
                               {"value", nestedRecord->type},
                               {"supported", nlohmann::json::array(
                                                 {"damage", "heal", "draw", "destroy", "exile",
                                                  "discard"})}}));
        }
        if (*nestedType == EffectType::Trigger || *nestedType == EffectType::Continuous ||
            *nestedType == EffectType::Condition || *nestedType == EffectType::Keyword) {
            return std::unexpected(effectError(
                "invalid-type",
                "condition effect of card '" + cardLabel(cardId) +
                    "' may contain only immediate damage/heal/draw/destroy/exile/discard effects",
                cardId, "condition",
                nlohmann::json{{"field", "effects"}, {"value", nestedRecord->type}}));
        }
        auto nested = parseImmediateEffect(*nestedRecord, *nestedType, cardId, /*nested=*/false);
        if (!nested.has_value()) return std::unexpected(nested.error());
        resolved.conditionEffects.push_back(*nested);
    }
    return resolved;
}

std::expected<ResolvedEffect, core::ErrorRecord>
parseKeywordEffect(const core::EffectRecord& effect, const std::string& cardId) {
    const nlohmann::json& payload = effect.payload;
    auto nameIt = payload.find("name");
    if (nameIt == payload.end() || !nameIt->is_string()) {
        return std::unexpected(effectError(
            "invalid-keyword",
            "keyword effect of card '" + cardLabel(cardId) +
                "' requires string 'name' (ward, lifesteal, hexproof)",
            cardId, "keyword",
            nlohmann::json{{"field", "name"},
                           {"supported", nlohmann::json::array({"ward", "lifesteal", "hexproof"})}}));
    }
    const auto parsed = parseKeywordName(nameIt->get<std::string>());
    if (!parsed.has_value()) {
        return std::unexpected(effectError(
            "invalid-keyword",
            "keyword effect of card '" + cardLabel(cardId) + "' has unknown keyword '" +
                nameIt->get<std::string>() + "' (supported: ward, lifesteal, hexproof)",
            cardId, "keyword",
            nlohmann::json{{"field", "name"},
                           {"value", *nameIt},
                           {"supported", nlohmann::json::array({"ward", "lifesteal", "hexproof"})}}));
    }
    ResolvedEffect resolved;
    resolved.type = EffectType::Keyword;
    resolved.keyword = *parsed;
    auto amountIt = payload.find("amount");
    if (*parsed == Keyword::Ward) {
        if (amountIt == payload.end() || !amountIt->is_number_integer() ||
            amountIt->get<std::int64_t>() < 1 || amountIt->get<std::int64_t>() > kMaxDamage) {
            return std::unexpected(effectError(
                "invalid-keyword",
                "keyword 'ward' of card '" + cardLabel(cardId) + "' requires integer 'amount' in [1, " +
                    std::to_string(kMaxDamage) + "]",
                cardId, "keyword", nlohmann::json{{"field", "amount"}}));
        }
        resolved.amount = static_cast<std::int32_t>(amountIt->get<std::int64_t>());
    } else if (amountIt != payload.end()) {
        return std::unexpected(effectError(
            "invalid-keyword",
            "keyword '" + nameIt->get<std::string>() + "' of card '" + cardLabel(cardId) +
                "' does not accept 'amount'",
            cardId, "keyword", nlohmann::json{{"field", "amount"}}));
    }
    return resolved;
}

}  // namespace

const char* effectTypeName(EffectType type) {
    switch (type) {
        case EffectType::Damage:
            return "damage";
        case EffectType::Heal:
            return "heal";
        case EffectType::Draw:
            return "draw";
        case EffectType::Destroy:
            return "destroy";
        case EffectType::Exile:
            return "exile";
        case EffectType::Discard:
            return "discard";
        case EffectType::Trigger:
            return "trigger";
        case EffectType::Continuous:
            return "continuous";
        case EffectType::Condition:
            return "condition";
        case EffectType::Keyword:
            return "keyword";
    }
    return "damage";
}

const char* effectTargetName(EffectTarget target) {
    switch (target) {
        case EffectTarget::Self:
            return "self";
        case EffectTarget::Enemy:
            return "enemy";
        case EffectTarget::SelfEntity:
            return "self_entity";
        case EffectTarget::EnemyEntity:
            return "enemy_entity";
    }
    return "enemy";
}

const char* effectScopeName(EffectScope scope) {
    switch (scope) {
        case EffectScope::Self:
            return "self";
        case EffectScope::Enemy:
            return "enemy";
        case EffectScope::Any:
            return "any";
    }
    return "any";
}

const char* triggerEventName(TriggerEvent event) {
    switch (event) {
        case TriggerEvent::CardPlayed:
            return "card_played";
        case TriggerEvent::TurnStart:
            return "turn_start";
        case TriggerEvent::DamageTaken:
            return "damage_taken";
    }
    return "card_played";
}

const char* conditionCheckName(ConditionCheck check) {
    switch (check) {
        case ConditionCheck::SelfHpAtMost:
            return "self_hp_at_most";
        case ConditionCheck::EnemyHpAtMost:
            return "enemy_hp_at_most";
        case ConditionCheck::SelfControlsEntity:
            return "self_controls_entity";
        case ConditionCheck::EnemyControlsEntity:
            return "enemy_controls_entity";
        case ConditionCheck::SelfHandAtLeast:
            return "self_hand_at_least";
        case ConditionCheck::EnemyHandAtLeast:
            return "enemy_hand_at_least";
    }
    return "self_hp_at_most";
}

const char* keywordName(Keyword keyword) {
    switch (keyword) {
        case Keyword::Ward:
            return "ward";
        case Keyword::Lifesteal:
            return "lifesteal";
        case Keyword::Hexproof:
            return "hexproof";
    }
    return "ward";
}

bool isImmediateEffect(EffectType type) {
    return type == EffectType::Damage || type == EffectType::Heal || type == EffectType::Draw ||
           type == EffectType::Destroy || type == EffectType::Exile ||
           type == EffectType::Discard || type == EffectType::Condition;
}

bool isEntityTarget(EffectTarget target) {
    return target == EffectTarget::SelfEntity || target == EffectTarget::EnemyEntity;
}

bool isPlayerTarget(EffectTarget target) {
    return target == EffectTarget::Self || target == EffectTarget::Enemy;
}

std::optional<EffectTarget> parseEffectTargetName(const std::string& name) {
    if (name == "self") return EffectTarget::Self;
    if (name == "enemy") return EffectTarget::Enemy;
    if (name == "self_entity") return EffectTarget::SelfEntity;
    if (name == "enemy_entity") return EffectTarget::EnemyEntity;
    return std::nullopt;
}

EffectTarget defaultEffectTarget(EffectType type) {
    // Damage and discard default to hitting the opponent; support effects
    // default to helping the acting player. This preserves pre-Phase-2 damage
    // records, which carry only { "amount": N }.
    switch (type) {
        case EffectType::Damage:
            return EffectTarget::Enemy;
        case EffectType::Heal:
        case EffectType::Draw:
            return EffectTarget::Self;
        case EffectType::Destroy:
        case EffectType::Exile:
            return EffectTarget::EnemyEntity;
        case EffectType::Discard:
            return EffectTarget::Enemy;
        case EffectType::Trigger:
        case EffectType::Continuous:
        case EffectType::Condition:
        case EffectType::Keyword:
            return EffectTarget::Enemy;
    }
    return EffectTarget::Enemy;
}

std::expected<ResolvedEffect, core::ErrorRecord> parseEffect(const core::EffectRecord& effect,
                                                             const std::string& cardId) {
    if (!effect.payload.is_object()) {
        return std::unexpected(effectError("invalid-type",
                                           "effect of card '" + cardLabel(cardId) +
                                               "' requires an object payload",
                                           cardId, effect.type,
                                           nlohmann::json{{"field", "payload"}}));
    }

    const auto type = parseEffectType(effect.type);
    if (!type.has_value()) {
        return std::unexpected(effectError(
            "unknown-effect-type",
            "card '" + cardLabel(cardId) + "' uses unsupported effect type '" + effect.type +
                "' (supported: damage, heal, draw, destroy, exile, discard, trigger, "
                "continuous, condition, keyword)",
            cardId, effect.type,
            nlohmann::json{{"supported", nlohmann::json::array({"damage", "heal", "draw", "destroy",
                                                                "exile", "discard", "trigger",
                                                                "continuous", "condition",
                                                                "keyword"})}}));
    }

    if (*type == EffectType::Trigger) return parseTriggerEffect(effect, cardId);
    if (*type == EffectType::Continuous) return parseContinuousEffect(effect, cardId);
    if (*type == EffectType::Condition) return parseConditionEffect(effect, cardId);
    if (*type == EffectType::Keyword) return parseKeywordEffect(effect, cardId);
    return parseImmediateEffect(effect, *type, cardId, /*nested=*/false);
}

std::expected<std::optional<ResolvedAlternativeCost>, core::ErrorRecord>
parseAlternativeCost(const core::CardDefinition& card) {
    if (!card.alternativeCost.is_object()) {
        return std::unexpected(core::ErrorRecord(
            "invalid-alternative-cost",
            "card '" + cardLabel(card.id) + "' alternative_cost must be an object",
            nlohmann::json{{"card_id", card.id}, {"field", "alternative_cost"}}));
    }
    if (card.alternativeCost.empty()) return std::optional<ResolvedAlternativeCost>{};

    auto typeIt = card.alternativeCost.find("type");
    if (typeIt == card.alternativeCost.end() || !typeIt->is_string()) {
        return std::unexpected(core::ErrorRecord(
            "invalid-alternative-cost",
            "alternative_cost of card '" + cardLabel(card.id) +
                "' requires string 'type' ('life' or 'discard')",
            nlohmann::json{{"card_id", card.id},
                           {"field", "alternative_cost.type"},
                           {"supported", nlohmann::json::array({"life", "discard"})}}));
    }
    const std::string type = typeIt->get<std::string>();
    ResolvedAlternativeCost cost;
    if (type == "life") {
        cost.type = ResolvedAlternativeCost::Type::Life;
    } else if (type == "discard") {
        cost.type = ResolvedAlternativeCost::Type::Discard;
    } else {
        return std::unexpected(core::ErrorRecord(
            "invalid-alternative-cost",
            "alternative_cost of card '" + cardLabel(card.id) + "' has unknown type '" + type +
                "' (supported: life, discard)",
            nlohmann::json{{"card_id", card.id},
                           {"field", "alternative_cost.type"},
                           {"value", type},
                           {"supported", nlohmann::json::array({"life", "discard"})}}));
    }
    auto amountIt = card.alternativeCost.find("amount");
    if (amountIt == card.alternativeCost.end() || !amountIt->is_number_integer()) {
        return std::unexpected(core::ErrorRecord(
            "invalid-alternative-cost",
            "alternative_cost of card '" + cardLabel(card.id) + "' requires integer 'amount'",
            nlohmann::json{{"card_id", card.id}, {"field", "alternative_cost.amount"}}));
    }
    const std::int64_t amount = amountIt->get<std::int64_t>();
    const std::int64_t maximum =
        cost.type == ResolvedAlternativeCost::Type::Life ? kMaxHp : kMaxDamage;
    if (amount < 1 || amount > maximum) {
        return std::unexpected(core::ErrorRecord(
            "invalid-alternative-cost",
            "alternative_cost of card '" + cardLabel(card.id) +
                "' requires 'amount' in [1, " + std::to_string(maximum) + "] for type '" + type +
                "'",
            nlohmann::json{{"card_id", card.id},
                           {"field", "alternative_cost.amount"},
                           {"value", amount},
                           {"maximum", maximum}}));
    }
    cost.amount = static_cast<std::int32_t>(amount);
    return std::optional<ResolvedAlternativeCost>{cost};
}

std::expected<void, core::ErrorRecord> validateCardTiming(const core::CardDefinition& card) {
    if (card.timing == "sorcery" || card.timing == "instant") return {};
    return std::unexpected(core::ErrorRecord(
        "invalid-timing",
        "card '" + cardLabel(card.id) + "' has unsupported timing '" + card.timing +
            "' (supported: sorcery, instant)",
        nlohmann::json{{"card_id", card.id},
                       {"timing", card.timing},
                       {"supported", nlohmann::json::array({"sorcery", "instant"})}}));
}

std::expected<void, core::ErrorRecord> validateCardKind(const core::CardDefinition& card) {
    if (card.kind != "spell" && card.kind != "entity") {
        return std::unexpected(core::ErrorRecord(
            "invalid-kind",
            "card '" + cardLabel(card.id) + "' has unsupported kind '" + card.kind +
                "' (supported: spell, entity)",
            nlohmann::json{{"card_id", card.id},
                           {"kind", card.kind},
                           {"supported", nlohmann::json::array({"spell", "entity"})}}));
    }
    if (card.kind == "spell" && card.health != 0) {
        return std::unexpected(core::ErrorRecord(
            "invalid-health",
            "spell card '" + cardLabel(card.id) + "' must not declare 'health'",
            nlohmann::json{{"card_id", card.id}, {"field", "health"}, {"value", card.health}}));
    }
    if (card.kind == "entity" &&
        (card.health < 1 || card.health > kMaxEntityHealth)) {
        return std::unexpected(core::ErrorRecord(
            "invalid-health",
            "entity card '" + cardLabel(card.id) + "' requires integer 'health' in [1, " +
                std::to_string(kMaxEntityHealth) + "]",
            nlohmann::json{{"card_id", card.id},
                           {"field", "health"},
                           {"value", card.health},
                           {"minimum", 1},
                           {"maximum", kMaxEntityHealth}}));
    }
    return {};
}

std::expected<std::vector<ResolvedEffect>, core::ErrorRecord>
parseCardEffects(const core::CardDefinition& card) {
    auto timingValid = validateCardTiming(card);
    if (!timingValid.has_value()) return std::unexpected(timingValid.error());
    auto kindValid = validateCardKind(card);
    if (!kindValid.has_value()) return std::unexpected(kindValid.error());
    auto alternative = parseAlternativeCost(card);
    if (!alternative.has_value()) return std::unexpected(alternative.error());
    if (card.effects.size() > kMaxCardEffects) {
        return std::unexpected(effectError(
            "too-many-effects",
            "card '" + card.id + "' declares " + std::to_string(card.effects.size()) +
                " effects; the maximum is " + std::to_string(kMaxCardEffects),
            card.id, "effects",
            nlohmann::json{{"field", "effects"},
                           {"maximum", kMaxCardEffects},
                           {"count", card.effects.size()}}));
    }

    std::vector<ResolvedEffect> resolved;
    resolved.reserve(card.effects.size());

    std::int64_t totalDamage = 0;
    std::int64_t totalHeal = 0;
    std::int64_t totalDraw = 0;
    std::int64_t totalDiscard = 0;
    std::int64_t totalDestroy = 0;
    std::int64_t totalExile = 0;
    std::int64_t continuousDamage = 0;
    std::int64_t continuousHeal = 0;
    std::int64_t continuousDraw = 0;
    bool targetSelfEntity = false;
    bool targetEnemyEntity = false;
    std::set<std::string> keywordNames;

    const auto addImmediate = [&](const ResolvedEffect& effect) -> bool {
        std::int64_t* total = nullptr;
        switch (effect.type) {
            case EffectType::Damage:
                total = &totalDamage;
                break;
            case EffectType::Heal:
                total = &totalHeal;
                break;
            case EffectType::Draw:
                total = &totalDraw;
                break;
            case EffectType::Discard:
                total = &totalDiscard;
                break;
            case EffectType::Destroy:
                ++totalDestroy;
                return totalDestroy + totalExile <= static_cast<std::int64_t>(kMaxCardEffects);
            case EffectType::Exile:
                ++totalExile;
                return totalDestroy + totalExile <= static_cast<std::int64_t>(kMaxCardEffects);
            case EffectType::Trigger:
            case EffectType::Continuous:
            case EffectType::Condition:
            case EffectType::Keyword:
                return true;
        }
        return (*total += effect.amount) <= kMaxDamage;
    };
    const auto noteEntityTarget = [&](const ResolvedEffect& effect) {
        if (effect.target == EffectTarget::SelfEntity) targetSelfEntity = true;
        if (effect.target == EffectTarget::EnemyEntity) targetEnemyEntity = true;
    };
    const auto addContinuous = [&](const ResolvedEffect& effect) -> bool {
        const std::int64_t magnitude =
            effect.amount < 0 ? -static_cast<std::int64_t>(effect.amount) : effect.amount;
        std::int64_t* total = nullptr;
        switch (effect.continuousStat) {
            case EffectType::Damage:
                total = &continuousDamage;
                break;
            case EffectType::Heal:
                total = &continuousHeal;
                break;
            case EffectType::Draw:
                total = &continuousDraw;
                break;
            default:
                return true;
        }
        return (*total += magnitude) <= kMaxDamage;
    };

    for (const auto& effect : card.effects) {
        auto parsed = parseEffect(effect, card.id);
        if (!parsed.has_value()) return std::unexpected(parsed.error());

        bool withinBounds = true;
        if (isImmediateEffect(parsed->type)) {
            withinBounds = addImmediate(*parsed);
            noteEntityTarget(*parsed);
            if (parsed->type == EffectType::Condition) {
                for (const auto& nested : parsed->conditionEffects) {
                    if (!(withinBounds = addImmediate(nested) && withinBounds)) break;
                    noteEntityTarget(nested);
                }
            }
        } else if (parsed->type == EffectType::Trigger) {
            for (const auto& nested : parsed->triggerEffects) {
                if (!(withinBounds = addImmediate(nested) && withinBounds)) break;
            }
        } else if (parsed->type == EffectType::Continuous) {
            withinBounds = addContinuous(*parsed);
        } else if (parsed->type == EffectType::Keyword) {
            const std::string name = keywordName(parsed->keyword);
            if (!keywordNames.insert(name).second) {
                return std::unexpected(effectError(
                    "invalid-keyword",
                    "card '" + card.id + "' declares keyword '" + name + "' more than once",
                    card.id, "keyword",
                    nlohmann::json{{"field", "keyword"}, {"value", name}}));
            }
            if ((parsed->keyword == Keyword::Ward || parsed->keyword == Keyword::Hexproof) &&
                card.kind != "entity") {
                return std::unexpected(effectError(
                    "invalid-keyword",
                    "keyword '" + name + "' of card '" + card.id + "' requires kind entity",
                    card.id, "keyword",
                    nlohmann::json{{"card_id", card.id},
                                   {"field", "kind"},
                                   {"keyword", name},
                                   {"kind", card.kind}}));
            }
        }
        if (!withinBounds) {
            if (totalDestroy + totalExile >
                static_cast<std::int64_t>(kMaxCardEffects)) {
                return std::unexpected(effectError(
                    "too-many-effects",
                    "card '" + card.id +
                        "' declares more than the maximum of " +
                        std::to_string(kMaxCardEffects) +
                        " destroy/exile effects in total",
                    card.id, effectTypeName(parsed->type),
                    nlohmann::json{{"total_destroy", totalDestroy},
                                   {"total_exile", totalExile},
                                   {"maximum", kMaxCardEffects}}));
            }
            return std::unexpected(effectError(
                "out-of-range",
                "card '" + card.id + "' effect totals exceed the maximum of " +
                    std::to_string(kMaxDamage) + " per effect type",
                card.id, effectTypeName(parsed->type),
                nlohmann::json{{"total_damage", totalDamage},
                               {"total_heal", totalHeal},
                               {"total_draw", totalDraw},
                               {"total_discard", totalDiscard},
                               {"total_destroy", totalDestroy},
                               {"total_exile", totalExile},
                               {"total_continuous_damage", continuousDamage},
                               {"total_continuous_heal", continuousHeal},
                               {"total_continuous_draw", continuousDraw},
                               {"max", kMaxDamage}}));
        }
        resolved.push_back(*parsed);
    }

    if (targetSelfEntity && targetEnemyEntity) {
        return std::unexpected(effectError(
            "invalid-target",
            "card '" + card.id +
                "' cannot mix self_entity and enemy_entity targets in its immediate effects",
            card.id, "immediate",
            nlohmann::json{{"field", "target"},
                           {"supported", nlohmann::json::array({"self_entity", "enemy_entity"})}}));
    }
    return resolved;
}

std::optional<EffectTarget> cardEntityTarget(const std::vector<ResolvedEffect>& effects) {
    for (const auto& effect : effects) {
        if (effect.type == EffectType::Condition) {
            if (auto nestedTarget = cardEntityTarget(effect.conditionEffects)) return nestedTarget;
            continue;
        }
        if (!isImmediateEffect(effect.type)) continue;
        if (isEntityTarget(effect.target)) return effect.target;
    }
    return std::nullopt;
}

EffectTotals sumEffects(const std::vector<ResolvedEffect>& effects) {
    EffectTotals totals;
    const auto accumulate = [&](const auto& self, const ResolvedEffect& effect) -> void {
        if (effect.type == EffectType::Condition) {
            for (const auto& nested : effect.conditionEffects) self(self, nested);
            return;
        }
        if (!isImmediateEffect(effect.type)) return;
        switch (effect.type) {
            case EffectType::Damage:
                if (effect.target == EffectTarget::Enemy) {
                    totals.damage += effect.amount;
                } else if (effect.target == EffectTarget::Self) {
                    totals.selfDamage += effect.amount;
                } else if (effect.target == EffectTarget::EnemyEntity) {
                    totals.entityDamage += effect.amount;
                } else {
                    totals.selfEntityDamage += effect.amount;
                }
                break;
            case EffectType::Heal:
                if (effect.target == EffectTarget::Self) {
                    totals.heal += effect.amount;
                } else if (effect.target == EffectTarget::Enemy) {
                    totals.enemyHeal += effect.amount;
                } else if (effect.target == EffectTarget::SelfEntity) {
                    totals.entityHeal += effect.amount;
                } else {
                    totals.enemyEntityHeal += effect.amount;
                }
                break;
            case EffectType::Draw:
                if (effect.target == EffectTarget::Self) {
                    totals.draw += effect.amount;
                } else {
                    totals.enemyDraw += effect.amount;
                }
                break;
            case EffectType::Destroy:
                if (effect.target == EffectTarget::EnemyEntity) {
                    totals.destroy += 1;
                } else {
                    totals.selfDestroy += 1;
                }
                break;
            case EffectType::Exile:
                if (effect.target == EffectTarget::EnemyEntity) {
                    totals.exile += 1;
                } else {
                    totals.selfExile += 1;
                }
                break;
            case EffectType::Discard:
                if (effect.target == EffectTarget::Enemy) {
                    totals.discard += effect.amount;
                } else {
                    totals.selfDiscard += effect.amount;
                }
                break;
            case EffectType::Trigger:
            case EffectType::Continuous:
            case EffectType::Condition:
            case EffectType::Keyword:
                break;
        }
    };
    for (const auto& effect : effects) accumulate(accumulate, effect);
    return totals;
}

}  // namespace voyabon::duel

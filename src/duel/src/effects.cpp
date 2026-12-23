// voyabon-duel - card-effect parsing and validation (Phase 2, EV-40;
// Phase 12 P12.2, EV-144; Phase 12 P12.3, EV-145 adds board entity targeting,
// destroy/exile/discard, and entity card kind/health validation).
#include "voyabon/effects.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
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
    return std::nullopt;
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

bool isImmediateEffect(EffectType type) {
    return type == EffectType::Damage || type == EffectType::Heal || type == EffectType::Draw ||
           type == EffectType::Destroy || type == EffectType::Exile || type == EffectType::Discard;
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
                "' (supported: damage, heal, draw, destroy, exile, discard, trigger, continuous)",
            cardId, effect.type,
            nlohmann::json{{"supported", nlohmann::json::array({"damage", "heal", "draw", "destroy",
                                                                "exile", "discard", "trigger",
                                                                "continuous"})}}));
    }

    if (*type == EffectType::Trigger) return parseTriggerEffect(effect, cardId);
    if (*type == EffectType::Continuous) return parseContinuousEffect(effect, cardId);
    return parseImmediateEffect(effect, *type, cardId, /*nested=*/false);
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

    std::vector<ResolvedEffect> resolved;
    resolved.reserve(card.effects.size());

    std::int64_t totalDamage = 0;
    std::int64_t totalHeal = 0;
    std::int64_t totalDraw = 0;
    std::int64_t totalDiscard = 0;
    std::int64_t continuousDamage = 0;
    std::int64_t continuousHeal = 0;
    std::int64_t continuousDraw = 0;
    bool targetSelfEntity = false;
    bool targetEnemyEntity = false;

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
            case EffectType::Exile:
                return true;  // no amount; each effect is already bounded by payload size
            case EffectType::Trigger:
            case EffectType::Continuous:
                return true;
        }
        return (*total += effect.amount) <= kMaxDamage;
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
            if (parsed->target == EffectTarget::SelfEntity) targetSelfEntity = true;
            if (parsed->target == EffectTarget::EnemyEntity) targetEnemyEntity = true;
        } else if (parsed->type == EffectType::Trigger) {
            for (const auto& nested : parsed->triggerEffects) {
                if (!(withinBounds = addImmediate(nested) && withinBounds)) break;
            }
        } else if (parsed->type == EffectType::Continuous) {
            withinBounds = addContinuous(*parsed);
        }
        if (!withinBounds) {
            return std::unexpected(effectError(
                "out-of-range",
                "card '" + card.id + "' effect totals exceed the maximum of " +
                    std::to_string(kMaxDamage) + " per effect type",
                card.id, effectTypeName(parsed->type),
                nlohmann::json{{"total_damage", totalDamage},
                               {"total_heal", totalHeal},
                               {"total_draw", totalDraw},
                               {"total_discard", totalDiscard},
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
        if (!isImmediateEffect(effect.type)) continue;
        if (isEntityTarget(effect.target)) return effect.target;
    }
    return std::nullopt;
}

EffectTotals sumEffects(const std::vector<ResolvedEffect>& effects) {
    EffectTotals totals;
    for (const auto& effect : effects) {
        if (!isImmediateEffect(effect.type)) continue;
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
                break;
        }
    }
    return totals;
}

}  // namespace voyabon::duel

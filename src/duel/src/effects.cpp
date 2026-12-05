// voyabon-duel - card-effect parsing and validation (Phase 2, EV-40).
#include "voyabon/effects.hpp"

#include <cstdint>
#include <optional>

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

std::optional<EffectType> parseEffectType(const std::string& name) {
    if (name == "damage") return EffectType::Damage;
    if (name == "heal") return EffectType::Heal;
    if (name == "draw") return EffectType::Draw;
    return std::nullopt;
}

std::optional<EffectTarget> parseTargetName(const std::string& name) {
    if (name == "self") return EffectTarget::Self;
    if (name == "enemy") return EffectTarget::Enemy;
    return std::nullopt;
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
    }
    return "damage";
}

const char* effectTargetName(EffectTarget target) {
    return target == EffectTarget::Self ? "self" : "enemy";
}

EffectTarget defaultEffectTarget(EffectType type) {
    // Damage defaults to hitting the opponent; support effects default to
    // helping the acting player. This preserves pre-Phase-2 damage records,
    // which carry only { "amount": N }.
    return type == EffectType::Damage ? EffectTarget::Enemy : EffectTarget::Self;
}

std::expected<ResolvedEffect, core::ErrorRecord> parseEffect(const core::EffectRecord& effect,
                                                             const std::string& cardId) {
    const auto type = parseEffectType(effect.type);
    if (!type.has_value()) {
        return std::unexpected(effectError(
            "unknown-effect-type",
            "card '" + (cardId.empty() ? std::string("<unknown>") : cardId) +
                "' uses unsupported effect type '" + effect.type +
                "' (supported: damage, heal, draw)",
            cardId, effect.type,
            nlohmann::json{{"supported", nlohmann::json::array({"damage", "heal", "draw"})}}));
    }

    auto amountIt = effect.payload.find("amount");
    if (amountIt == effect.payload.end() || !amountIt->is_number_integer() ||
        amountIt->get<std::int64_t>() < 1 || amountIt->get<std::int64_t>() > kMaxDamage) {
        return std::unexpected(effectError(
            "invalid-type",
            std::string(effectTypeName(*type)) + " effect of card '" +
                (cardId.empty() ? std::string("<unknown>") : cardId) +
                "' requires integer 'amount' in [1, " + std::to_string(kMaxDamage) + "]",
            cardId, effect.type, nlohmann::json{{"field", "amount"}}));
    }

    EffectTarget target = defaultEffectTarget(*type);
    auto targetIt = effect.payload.find("target");
    if (targetIt != effect.payload.end()) {
        if (!targetIt->is_string()) {
            return std::unexpected(
                effectError("invalid-target",
                            std::string(effectTypeName(*type)) + " effect of card '" +
                                (cardId.empty() ? std::string("<unknown>") : cardId) +
                                "' requires string 'target' ('self' or 'enemy')",
                            cardId, effect.type, nlohmann::json{{"field", "target"}}));
        }
        const auto parsedTarget = parseTargetName(targetIt->get<std::string>());
        if (!parsedTarget.has_value()) {
            return std::unexpected(effectError(
                "invalid-target",
                std::string(effectTypeName(*type)) + " effect of card '" +
                    (cardId.empty() ? std::string("<unknown>") : cardId) +
                    "' has unknown target '" + targetIt->get<std::string>() +
                    "' (expected 'self' or 'enemy')",
                cardId, effect.type, nlohmann::json{{"field", "target"}, {"value", *targetIt}}));
        }
        target = *parsedTarget;
    }

    ResolvedEffect resolved;
    resolved.type = *type;
    resolved.target = target;
    resolved.amount = static_cast<std::int32_t>(amountIt->get<std::int64_t>());
    return resolved;
}

std::expected<std::vector<ResolvedEffect>, core::ErrorRecord>
parseCardEffects(const core::CardDefinition& card) {
    std::vector<ResolvedEffect> resolved;
    resolved.reserve(card.effects.size());

    std::int64_t totalDamage = 0;
    std::int64_t totalHeal = 0;
    std::int64_t totalDraw = 0;
    for (const auto& effect : card.effects) {
        auto parsed = parseEffect(effect, card.id);
        if (!parsed.has_value()) return std::unexpected(parsed.error());

        switch (parsed->type) {
            case EffectType::Damage:
                totalDamage += parsed->amount;
                break;
            case EffectType::Heal:
                totalHeal += parsed->amount;
                break;
            case EffectType::Draw:
                totalDraw += parsed->amount;
                break;
        }
        const auto exceeds = [](std::int64_t total) { return total > kMaxDamage; };
        if (exceeds(totalDamage) || exceeds(totalHeal) || exceeds(totalDraw)) {
            return std::unexpected(effectError("out-of-range",
                                               "card '" + card.id +
                                                   "' effect totals exceed the maximum of " +
                                                   std::to_string(kMaxDamage) + " per effect type",
                                               card.id, effectTypeName(parsed->type),
                                               nlohmann::json{{"total_damage", totalDamage},
                                                              {"total_heal", totalHeal},
                                                              {"total_draw", totalDraw},
                                                              {"max", kMaxDamage}}));
        }
        resolved.push_back(*parsed);
    }
    return resolved;
}

EffectTotals sumEffects(const std::vector<ResolvedEffect>& effects) {
    EffectTotals totals;
    for (const auto& effect : effects) {
        switch (effect.type) {
            case EffectType::Damage:
                if (effect.target == EffectTarget::Enemy) {
                    totals.damage += effect.amount;
                } else {
                    totals.selfDamage += effect.amount;
                }
                break;
            case EffectType::Heal:
                if (effect.target == EffectTarget::Self) {
                    totals.heal += effect.amount;
                } else {
                    totals.enemyHeal += effect.amount;
                }
                break;
            case EffectType::Draw:
                if (effect.target == EffectTarget::Self) {
                    totals.draw += effect.amount;
                } else {
                    totals.enemyDraw += effect.amount;
                }
                break;
        }
    }
    return totals;
}

}  // namespace voyabon::duel

// voyabon-duel - declarative card-effect model and validation (Phase 2 EV-40;
// Phase 12 P12.2 EV-144 adds interaction-model effects and card timing).
//
// Effects are game-defined payloads on core::EffectRecord. The duel layer
// interprets immediate effects, triggered effects, and continuous effects:
//
//   damage <amount> to self|enemy      (default target: enemy)
//   heal   <amount> to self|enemy      (default target: self)
//   draw   <amount> to self|enemy      (default target: self)
//   trigger <when> [subject] -> nested immediate effects
//   continuous <stat> <amount> [target scope]
//
// Immediate effects resolve in source order when the card or trigger resolves.
// `amount` is an integer in [1, kMaxDamage]. The optional `target` string
// selects who the effect applies to; a missing target uses the type default,
// so pre-Phase-2 damage cards ({ "amount": N }) keep their original meaning.
//
// Triggered effects are static abilities on a card that is in its controller's
// played pile. They fire on a closed event set:
//   card_played  - a player plays a card (subject = that player)
//   turn_start   - a player's turn begins (subject = that player)
//   damage_taken - a player's HP decreases from a damage effect (subject = player)
// The optional `subject` filter is "self" (default; subject == controller),
// "enemy" (subject == opponent), or "any". Nested `effects` may contain only
// immediate damage/heal/draw records; self/enemy there are relative to the
// trigger controller. Triggered abilities are placed on the stack after the
// resolving item's own effect batch (see the ordering contract in
// documents/engine-design.md §5.4c).
//
// Continuous effects are static abilities active while their source card is in
// its controller's played pile. Payload:
//   {"stat": "damage"|"heal"|"draw", "amount": +/-N, "target": "self"|"enemy"|"any"}
// `target` (default "any") selects which of the controller's effects the
// modifier applies to: "self" = effects targeting the controller, "enemy" =
// effects targeting the opponent, "any" = both. Modifiers stack additively
// with integer arithmetic and each effect's final amount is clamped to
// [0, kMaxDamage]. A card's own continuous effects are not active while it
// resolves; they apply to later effects once the card enters the played pile.
//
// Card targeting (damage/heal a card entity) is deliberately not modelled yet:
// the duel has no board or card entities until Phase 12 P12.3 (G-03).
#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/error_record.hpp"
#include "voyabon/types.hpp"

namespace voyabon::duel {

/// Who an immediate effect applies to.
enum class EffectTarget { Self, Enemy };

/// What a card effect record does.
enum class EffectType { Damage, Heal, Draw, Trigger, Continuous };

/// Player-relative scope used by trigger subjects and continuous targets.
enum class EffectScope { Self, Enemy, Any };

/// Closed event vocabulary for triggered effects.
enum class TriggerEvent { CardPlayed, TurnStart, DamageTaken };

/// Hard cap on nested immediate effects inside one trigger record.
inline constexpr std::size_t kMaxNestedTriggerEffects = 64;

/// A validated effect record: the JSON payload has been parsed and bounded.
struct ResolvedEffect {
    EffectType type = EffectType::Damage;
    EffectTarget target = EffectTarget::Enemy;
    std::int32_t amount = 0;

    // Trigger only:
    TriggerEvent triggerEvent = TriggerEvent::CardPlayed;
    EffectScope triggerSubject = EffectScope::Self;
    std::vector<ResolvedEffect> triggerEffects;  // immediate effects only

    // Continuous only:
    EffectType continuousStat = EffectType::Damage;
    EffectScope continuousTarget = EffectScope::Any;
};

/// Stable lowercase names used in JSON and diagnostics.
const char* effectTypeName(EffectType type);
const char* effectTargetName(EffectTarget target);
const char* effectScopeName(EffectScope scope);
const char* triggerEventName(TriggerEvent event);

/// True for damage/heal/draw (the only effect types allowed in a trigger).
bool isImmediateEffect(EffectType type);

/// Default target for an effect type when the payload omits `target`.
EffectTarget defaultEffectTarget(EffectType type);

/// Parse and validate one effect record. `cardId` is used only for error
/// context (may be empty). Returns a structured error for an unknown type, a
/// malformed payload, a bad amount/scope/target, or an invalid trigger.
std::expected<ResolvedEffect, core::ErrorRecord> parseEffect(const core::EffectRecord& effect,
                                                             const std::string& cardId = {});

/// Validate a card's timing string: "sorcery" (the default) or "instant".
std::expected<void, core::ErrorRecord> validateCardTiming(const core::CardDefinition& card);

/// Parse every effect of a card, preserving source order. Enforces the per-card
/// cumulative bounds (total damage, total heal, and total draw each
/// <= core bound kMaxDamage, including nested trigger effects; absolute
/// continuous modifiers per stat <= kMaxDamage) in addition to the per-effect
/// checks and timing validation.
std::expected<std::vector<ResolvedEffect>, core::ErrorRecord>
parseCardEffects(const core::CardDefinition& card);

/// Aggregate totals over top-level immediate resolved effects, split by target.
/// Triggered and continuous records are not counted as declared immediate
/// output.
struct EffectTotals {
    std::int64_t damage = 0;      ///< enemy-targeted damage
    std::int64_t selfDamage = 0;  ///< self-targeted damage
    std::int64_t heal = 0;        ///< self-targeted heal
    std::int64_t enemyHeal = 0;   ///< heal applied to the enemy
    std::int64_t draw = 0;        ///< cards drawn by the acting player
    std::int64_t enemyDraw = 0;   ///< cards drawn by the enemy
};

EffectTotals sumEffects(const std::vector<ResolvedEffect>& effects);

}  // namespace voyabon::duel

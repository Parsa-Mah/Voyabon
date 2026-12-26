// voyabon-duel - declarative card-effect model and validation (Phase 2 EV-40;
// Phase 12 P12.2 EV-144 adds interaction-model effects and card timing;
// Phase 12 P12.3 EV-145 adds board entities, explicit targeting, and zones).
//
// Effects are game-defined payloads on core::EffectRecord. The duel layer
// interprets immediate effects, triggered effects, and continuous effects:
//
//   damage  <amount> to self|enemy|self_entity|enemy_entity   (default: enemy)
//   heal    <amount> to self|enemy|self_entity|enemy_entity   (default: self)
//   draw    <amount> [to self|enemy]                          (default: self)
//   destroy self_entity|enemy_entity                          (default: enemy_entity)
//   exile   self_entity|enemy_entity                          (default: enemy_entity)
//   discard <amount> [to self|enemy]                          (default: enemy)
//   trigger <when> [subject] -> nested immediate player effects
//   continuous <stat> <amount> [target scope]
//   condition <check> [value] -> nested immediate effects
//   keyword <name> [amount] (ward/lifesteal/hexproof)
//
// Immediate effects resolve in source order when the card or trigger resolves.
// `amount` is an integer in [1, kMaxDamage]. The optional `target` string
// selects who or what the effect applies to; a missing target uses the type
// default, so pre-Phase-2 damage cards ({ "amount": N }) keep their original
// meaning. Entity-targeted effects require an explicit target instance chosen
// when the card is played (DuelAction::targetInstanceId); if the entity is gone
// when the effect resolves the effect fizzles. A card's top-level immediate
// effects may not mix self_entity and enemy_entity targets.
//
// Triggered effects are static abilities on a card in its controller's played
// pile or on its board. They fire on a closed event set:
//   card_played  - a player plays a card (subject = that player)
//   turn_start   - a player's turn begins (subject = that player)
//   damage_taken - a player's HP decreases from a damage effect (subject = player)
// The optional `subject` filter is "self" (default; subject == controller),
// "enemy" (subject == opponent), or "any". Nested `effects` may contain only
// player-targeted immediate damage/heal/draw records; self/enemy there are
// relative to the trigger controller. Triggered abilities are placed on the
// stack after the resolving item's own effect batch (see the ordering contract
// in documents/engine-design.md §5.4c).
//
// Continuous effects are static abilities active while their source card is in
// its controller's played pile or on its board. Payload:
//   {"stat": "damage"|"heal"|"draw", "amount": +/-N, "target": "self"|"enemy"|"any"}
// `target` (default "any") selects which of the controller's player-targeted
// effects the modifier applies to: "self" = effects targeting the controller,
// "enemy" = effects targeting the opponent, "any" = both. Modifiers stack
// additively with integer arithmetic and each player-targeted effect's final
// amount is clamped to [0, kMaxDamage]. A card's own continuous effects are not
// active while it resolves; they apply to later effects once the card enters
// its controller's played pile or board. Entity-targeted effects are not
// modified by continuous records.
//
// Conditions (P12.4) wrap immediate effects and evaluate a closed state check
// when they resolve: self_hp_at_most / enemy_hp_at_most (value in [0,kMaxHp]),
// self_controls_entity / enemy_controls_entity (no value), or
// self_hand_at_least / enemy_hand_at_least (value in [0,kMaxDamage]). Nested
// effects must be immediate records (no nested conditions/triggers/continuous/
// keywords) and count toward the card's cumulative bounds and single entity
// target scope. False checks skip their nested effects.
//
// Keywords (P12.4) are static abilities active from the played pile or board:
//   ward <N>       entity-only: incoming entity-targeted damage is reduced by N
//   hexproof       entity-only: cannot be targeted by enemy_entity effects
//   lifesteal      damage dealt by this card to the opponent player heals its
//                  controller by the HP actually lost
//
// Alternative costs live on the card definition (`alternative_cost`):
//   {"type":"life","amount":N}    pay N HP instead of mana (requires HP > N)
//   {"type":"discard","amount":N} discard N other hand cards instead of mana
#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/error_record.hpp"
#include "voyabon/types.hpp"

namespace voyabon::duel {

/// Who or what an immediate effect applies to.
enum class EffectTarget { Self, Enemy, SelfEntity, EnemyEntity };

/// What a card effect record does.
enum class EffectType { Damage, Heal, Draw, Destroy, Exile, Discard, Trigger, Continuous, Condition, Keyword };

/// Player-relative scope used by trigger subjects and continuous targets.
enum class EffectScope { Self, Enemy, Any };

/// Closed event vocabulary for triggered effects.
enum class TriggerEvent { CardPlayed, TurnStart, DamageTaken };

/// Closed state-predicate vocabulary for condition effects.
enum class ConditionCheck {
    SelfHpAtMost,
    EnemyHpAtMost,
    SelfControlsEntity,
    EnemyControlsEntity,
    SelfHandAtLeast,
    EnemyHandAtLeast,
};

/// Closed keyword vocabulary (P12.4).
enum class Keyword { Ward, Lifesteal, Hexproof };

/// Hard cap on top-level effect records per card (shared with the core card
/// schema/loader and API/MCP limits).
inline constexpr std::size_t kMaxCardEffects = core::kMaxCardEffects;
/// Hard cap on nested immediate effects inside one trigger record.
inline constexpr std::size_t kMaxNestedTriggerEffects = 64;
/// Hard cap on nested immediate effects inside one condition record.
inline constexpr std::size_t kMaxNestedConditionEffects = 64;

/// A validated effect record: the JSON payload has been parsed and bounded.
struct ResolvedEffect {
    EffectType type = EffectType::Damage;
    EffectTarget target = EffectTarget::Enemy;
    std::int32_t amount = 0;

    // Trigger only:
    TriggerEvent triggerEvent = TriggerEvent::CardPlayed;
    EffectScope triggerSubject = EffectScope::Self;
    std::vector<ResolvedEffect> triggerEffects;  // immediate player effects only

    // Continuous only:
    EffectType continuousStat = EffectType::Damage;
    EffectScope continuousTarget = EffectScope::Any;

    // Condition only:
    ConditionCheck conditionCheck = ConditionCheck::SelfHpAtMost;
    std::int32_t conditionValue = 0;
    std::vector<ResolvedEffect> conditionEffects;  // immediate effects only

    // Keyword only:
    Keyword keyword = Keyword::Ward;
};

/// Validated card-level alternative cost (P12.4). `life` pays HP instead of
/// mana; `discard` discards N other hand cards instead of mana.
struct ResolvedAlternativeCost {
    enum class Type { Life, Discard };
    Type type = Type::Life;
    std::int32_t amount = 0;
};

/// Stable lowercase names used in JSON and diagnostics.
const char* effectTypeName(EffectType type);
const char* effectTargetName(EffectTarget target);
const char* effectScopeName(EffectScope scope);
const char* triggerEventName(TriggerEvent event);
const char* conditionCheckName(ConditionCheck check);
const char* keywordName(Keyword keyword);

/// True for damage/heal/draw/destroy/exile/discard and the condition wrapper
/// (the immediate-effect set resolved by applyImmediateEffect).
bool isImmediateEffect(EffectType type);

/// True when `target` refers to a card entity on a board.
bool isEntityTarget(EffectTarget target);

/// True when `target` refers to a player.
bool isPlayerTarget(EffectTarget target);

/// Default target for an effect type when the payload omits `target`.
EffectTarget defaultEffectTarget(EffectType type);

/// Parse one target token (`self`, `enemy`, `self_entity`, `enemy_entity`).
std::optional<EffectTarget> parseEffectTargetName(const std::string& name);

/// Parse and validate one effect record. `cardId` is used only for error
/// context (may be empty). Returns a structured error for an unknown type, a
/// malformed payload, a bad amount/scope/target, or an invalid trigger.
std::expected<ResolvedEffect, core::ErrorRecord> parseEffect(const core::EffectRecord& effect,
                                                             const std::string& cardId = {});

/// Validate a card's timing string: "sorcery" (the default) or "instant".
std::expected<void, core::ErrorRecord> validateCardTiming(const core::CardDefinition& card);

/// Validate a card's kind ("spell" default or "entity") and entity health.
std::expected<void, core::ErrorRecord> validateCardKind(const core::CardDefinition& card);

/// Parse and validate a card's optional alternative cost. An absent/empty
/// alternative_cost returns nullopt; malformed objects, unknown types, and
/// out-of-range amounts return a structured `invalid-alternative-cost` error.
std::expected<std::optional<ResolvedAlternativeCost>, core::ErrorRecord>
parseAlternativeCost(const core::CardDefinition& card);

/// Parse every effect of a card, preserving source order. Enforces the
/// top-level `kMaxCardEffects = 64` record cap, the per-card cumulative bounds
/// (total damage, total heal, total draw, and total discard each <= core bound
/// kMaxDamage, including nested trigger and condition effects; absolute
/// continuous modifiers per stat <= kMaxDamage) in addition to the per-effect
/// checks, timing/kind validation, alternative-cost validation, keyword
/// kind/duplicate rules, and the single entity-target-scope rule.
std::expected<std::vector<ResolvedEffect>, core::ErrorRecord>
parseCardEffects(const core::CardDefinition& card);

/// The entity target scope required by a card's top-level immediate effects
/// (recursing into condition-nested effects), or nullopt when the card does not
/// target a board entity.
std::optional<EffectTarget> cardEntityTarget(const std::vector<ResolvedEffect>& effects);

/// Aggregate declared immediate output over top-level effects, split by target,
/// recursing into condition-nested effects. Triggered, continuous, and keyword
/// records are not counted as declared immediate output.
struct EffectTotals {
    std::int64_t damage = 0;              ///< enemy-targeted player damage
    std::int64_t selfDamage = 0;          ///< self-targeted player damage
    std::int64_t heal = 0;                ///< self-targeted player heal
    std::int64_t enemyHeal = 0;           ///< heal applied to the enemy player
    std::int64_t draw = 0;                ///< cards drawn by the acting player
    std::int64_t enemyDraw = 0;           ///< cards drawn by the enemy
    std::int64_t entityDamage = 0;        ///< enemy board entity damage
    std::int64_t selfEntityDamage = 0;    ///< own board entity damage
    std::int64_t entityHeal = 0;          ///< own board entity heal
    std::int64_t enemyEntityHeal = 0;     ///< enemy board entity heal
    std::int64_t destroy = 0;             ///< enemy board entity destroy effects
    std::int64_t selfDestroy = 0;         ///< own board entity destroy effects
    std::int64_t exile = 0;               ///< enemy board entity exile effects
    std::int64_t selfExile = 0;           ///< own board entity exile effects
    std::int64_t discard = 0;             ///< enemy player discard amount
    std::int64_t selfDiscard = 0;         ///< own player discard amount
};

EffectTotals sumEffects(const std::vector<ResolvedEffect>& effects);

}  // namespace voyabon::duel

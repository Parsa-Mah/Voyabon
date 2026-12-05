// voyabon-duel - declarative card-effect model and validation (Phase 2).
//
// Effects are game-defined payloads on core::EffectRecord. The duel layer
// interprets three effect types and a two-sided target model:
//
//   damage <amount> to self|enemy   (default: enemy)
//   heal   <amount> to self|enemy   (default: self)
//   draw   <amount> to self|enemy   (default: self)
//
// `amount` is an integer in [1, kMaxDamage]. The optional `target` string
// selects who the effect applies to; a missing target uses the type default,
// so pre-Phase-2 damage cards ({ "amount": N }) keep their original meaning.
//
// Card targeting (damage/heal a card entity) is deliberately not modelled yet:
// the duel has no board or card entities, only hand/deck/played piles. It will
// arrive with the card-entity model instead of being faked here (EV-40).
#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/error_record.hpp"
#include "voyabon/types.hpp"

namespace voyabon::duel {

/// Who a card effect applies to.
enum class EffectTarget { Self, Enemy };

/// What a card effect does.
enum class EffectType { Damage, Heal, Draw };

/// A validated effect record: the JSON payload has been parsed and bounded.
struct ResolvedEffect {
    EffectType type = EffectType::Damage;
    EffectTarget target = EffectTarget::Enemy;
    std::int32_t amount = 0;
};

/// Stable lowercase names used in JSON and diagnostics.
const char* effectTypeName(EffectType type);
const char* effectTargetName(EffectTarget target);

/// Default target for an effect type when the payload omits `target`.
EffectTarget defaultEffectTarget(EffectType type);

/// Parse and validate one effect record. `cardId` is used only for error
/// context (may be empty). Returns a structured error for an unknown type, a
/// non-integer/out-of-range `amount`, or an unknown `target`.
std::expected<ResolvedEffect, core::ErrorRecord> parseEffect(const core::EffectRecord& effect,
                                                             const std::string& cardId = {});

/// Parse every effect of a card, preserving source order. Enforces the per-card
/// cumulative bounds (total damage, total heal, and total draw each
/// <= core bound kMaxDamage) in addition to the per-effect checks.
std::expected<std::vector<ResolvedEffect>, core::ErrorRecord>
parseCardEffects(const core::CardDefinition& card);

/// Aggregate totals over resolved effects, split by target.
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

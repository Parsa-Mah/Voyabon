// voyabon-duel - exported JSON Schema implementation (EV-44).
#include "voyabon/duel_schema.hpp"

#include <cstdint>

#include "voyabon/campaign.hpp"
#include "voyabon/duel_config.hpp"
#include "voyabon/effects.hpp"
#include "voyabon/schema.hpp"

namespace voyabon::duel::schema {

namespace {

constexpr const char* kDialect = "https://json-schema.org/draft/2020-12/schema";

nlohmann::json objectSchema(const char* id, const char* title, const char* description) {
    return nlohmann::json{
        {"$schema", kDialect},        {"$id", id},        {"title", title},
        {"description", description}, {"type", "object"}, {"additionalProperties", true},
    };
}

nlohmann::json nonEmptyString(const char* description) {
    return nlohmann::json{
        {"type", "string"},
        {"minLength", 1},
        {"description", description},
    };
}

nlohmann::json integerRange(std::int64_t minimum, std::int64_t maximum, const char* description) {
    return nlohmann::json{
        {"type", "integer"},
        {"minimum", minimum},
        {"maximum", maximum},
        {"description", description},
    };
}

}  // namespace

nlohmann::json duelFile() {
    nlohmann::json schema =
        objectSchema("https://voyabon.dev/schema/duel.json", "CardForge duel.json",
                     "CardForge-specific configuration. Cross-file invariants (exactly two "
                     "players, one deck id per player, deck ids resolve) are enforced by "
                     "the duel loader.");
    schema["properties"] = {
        {"hp", integerRange(1, kMaxHp, "Starting HP per player.")},
        {"starting_hand", integerRange(0, kMaxStartingHand, "Cards dealt at match start.")},
        {"draw_per_turn", integerRange(0, kMaxDrawPerTurn, "Cards drawn after each turn.")},
        {"starting_mana",
         integerRange(0, kMaxMana, "Mana available on the first turn (default 1).")},
        {"mana_per_turn", integerRange(0, kMaxMana, "Mana ceiling growth per turn (default 1).")},
        {"mana_cap", integerRange(1, kMaxMana, "Maximum mana ceiling (default 10).")},
        {"deck_ids",
         {
             {"type", "array"},
             {"minItems", 1},
             {"items", nonEmptyString("Deck id assigned to one player.")},
             {"description", "One deck id per player, in player order."},
         }},
    };
    schema["required"] =
        nlohmann::json::array({"hp", "starting_hand", "draw_per_turn", "deck_ids"});
    return schema;
}

namespace {

nlohmann::json immediateEffectShape() {
    return nlohmann::json{
        {"type", "object"},
        {"properties",
         {
             {"type",
              {
                  {"type", "string"},
                  {"enum", nlohmann::json::array({"damage", "heal", "draw"})},
                  {"description", "Immediate effect type."},
              }},
             {"payload",
              {
                  {"type", "object"},
                  {"properties",
                   {
                       {"amount", integerRange(1, kMaxDamage, "Effect amount.")},
                       {"target",
                        {
                            {"type", "string"},
                            {"enum", nlohmann::json::array({"self", "enemy"})},
                            {"description",
                             "Effect target (optional; defaults: damage->enemy, "
                             "heal/draw->self)."},
                        }},
                   }},
                  {"required", nlohmann::json::array({"amount"})},
                  {"additionalProperties", true},
              }},
         }},
        {"required", nlohmann::json::array({"type", "payload"})},
    };
}

nlohmann::json cardImmediateEffect(const char* type, bool requiresAmount,
                                   nlohmann::json targets, const char* description) {
    nlohmann::json payloadProperties = nlohmann::json::object();
    nlohmann::json payloadRequired = nlohmann::json::array();
    if (requiresAmount) {
        payloadProperties["amount"] = integerRange(1, kMaxDamage, "Effect amount.");
        payloadRequired.push_back("amount");
    }
    payloadProperties["target"] = {
        {"type", "string"},
        {"enum", std::move(targets)},
        {"description",
         "Effect target (optional; a missing target uses the type default)."},
    };
    nlohmann::json payload{
        {"type", "object"},
        {"properties", std::move(payloadProperties)},
        {"additionalProperties", true},
    };
    if (!payloadRequired.empty()) payload["required"] = std::move(payloadRequired);

    nlohmann::json effect{
        {"type", "object"},
        {"description", description},
        {"properties",
         {
             {"type", {{"type", "string"}, {"enum", nlohmann::json::array({type})}}},
             {"payload", std::move(payload)},
         }},
        {"required", nlohmann::json::array({"type", "payload"})},
    };
    return effect;
}

}  // namespace

nlohmann::json duelEffect() {
    nlohmann::json schema = objectSchema(
        "https://voyabon.dev/schema/duel-effect.json", "CardForge effect",
        "One CardForge effect record: immediate card effects (damage/heal/draw/destroy/"
        "exile/discard, including board entity targets), a triggered ability (trigger), a "
        "continuous modifier (continuous), a conditional immediate batch (condition), or a "
        "static keyword (keyword: ward, lifesteal, hexproof). Triggered and continuous records "
        "are static abilities active while their source card is in its controller's played pile "
        "or on its board; conditions evaluate their closed state check when they resolve; "
        "keywords are active from the played pile or board. Mixing self_entity and enemy_entity "
        "targets in one card's immediate/condition effects is rejected by the duel parser.");

    nlohmann::json immediate = immediateEffectShape();
    immediate["description"] =
        "Immediate damage/heal/draw effect with a bounded amount and an optional self/enemy "
        "target (the only records allowed inside a trigger's nested effects).";

    nlohmann::json trigger = nlohmann::json{
        {"type", "object"},
        {"description",
         "Triggered ability on a card in its controller's played pile or on their board."},
        {"properties",
         {
             {"type", {{"type", "string"}, {"enum", nlohmann::json::array({"trigger"})}}},
             {"payload",
              {
                  {"type", "object"},
                  {"properties",
                   {
                       {"when",
                        {
                            {"type", "string"},
                            {"enum", nlohmann::json::array(
                                         {"card_played", "turn_start", "damage_taken"})},
                            {"description", "Firing event."},
                        }},
                       {"subject",
                        {
                            {"type", "string"},
                            {"enum", nlohmann::json::array({"self", "enemy", "any"})},
                            {"description",
                             "Whose event fires the trigger relative to the controller "
                             "(optional, default self)."},
                        }},
                       {"effects",
                        {
                            {"type", "array"},
                            {"minItems", 1},
                            {"maxItems", kMaxNestedTriggerEffects},
                            {"items", immediateEffectShape()},
                            {"description", "Nested immediate effects, resolved in order."},
                        }},
                   }},
                  {"required", nlohmann::json::array({"when", "effects"})},
                  {"additionalProperties", true},
              }},
         }},
        {"required", nlohmann::json::array({"type", "payload"})},
    };

    nlohmann::json continuous = nlohmann::json{
        {"type", "object"},
        {"description",
         "Continuous modifier on a card in its controller's played pile or on their board; "
         "modifiers stack "
         "additively and each effect's final amount is clamped to [0, kMaxDamage]."},
        {"properties",
         {
             {"type", {{"type", "string"}, {"enum", nlohmann::json::array({"continuous"})}}},
             {"payload",
              {
                  {"type", "object"},
                  {"properties",
                   {
                       {"stat",
                        {
                            {"type", "string"},
                            {"enum", nlohmann::json::array({"damage", "heal", "draw"})},
                            {"description", "Effect stat modified by this record."},
                        }},
                       {"amount",
                        {
                            {"oneOf",
                             nlohmann::json::array(
                                 {integerRange(-kMaxDamage, -1,
                                               "Negative modifier applied to matching effects."),
                                  integerRange(1, kMaxDamage,
                                               "Positive modifier applied to matching effects.")})},
                            {"description", "Non-zero signed modifier applied to matching effects."},
                        }},
                       {"target",
                        {
                            {"type", "string"},
                            {"enum", nlohmann::json::array({"self", "enemy", "any"})},
                            {"description",
                             "Which of the controller's effects are modified: self = targeting "
                             "the controller, enemy = targeting the opponent, any = both "
                             "(optional, default any)."},
                        }},
                   }},
                  {"required", nlohmann::json::array({"stat", "amount"})},
                  {"additionalProperties", true},
              }},
         }},
        {"required", nlohmann::json::array({"type", "payload"})},
    };

    nlohmann::json damageEffect =
        cardImmediateEffect("damage", true,
                            nlohmann::json::array({"self", "enemy", "self_entity", "enemy_entity"}),
                            "Immediate damage to a player (self/enemy) or a board entity "
                            "(self_entity/enemy_entity, requiring an explicit target). Default "
                            "target: enemy.");
    nlohmann::json healEffect =
        cardImmediateEffect("heal", true,
                            nlohmann::json::array({"self", "enemy", "self_entity", "enemy_entity"}),
                            "Immediate heal to a player (self/enemy) or a board entity "
                            "(self_entity/enemy_entity, requiring an explicit target). Default "
                            "target: self.");
    nlohmann::json drawEffect =
        cardImmediateEffect("draw", true, nlohmann::json::array({"self", "enemy"}),
                            "Draw cards from a player's deck. Default target: self.");
    nlohmann::json destroyEffect =
        cardImmediateEffect("destroy", false,
                            nlohmann::json::array({"self_entity", "enemy_entity"}),
                            "Destroy a chosen board entity (moves it to its controller's "
                            "graveyard). Default target: enemy_entity.");
    nlohmann::json exileEffect =
        cardImmediateEffect("exile", false,
                            nlohmann::json::array({"self_entity", "enemy_entity"}),
                            "Exile a chosen board entity (moves it to its controller's exile "
                            "zone). Default target: enemy_entity.");
    nlohmann::json discardEffect =
        cardImmediateEffect("discard", true, nlohmann::json::array({"self", "enemy"}),
                            "Discard cards from a player's hand into their discard zone "
                            "(newest cards first). Default target: enemy.");

    const nlohmann::json conditionEffects{
        {"type", "array"},
        {"minItems", 1},
        {"maxItems", kMaxNestedConditionEffects},
        {"items",
         {{"oneOf", nlohmann::json::array(
                        {damageEffect, healEffect, drawEffect, destroyEffect, exileEffect,
                         discardEffect})}}},
        {"description", "Nested immediate effects, resolved in order when true."},
    };

    nlohmann::json condition = nlohmann::json{
        {"type", "object"},
        {"description",
         "Conditional immediate effect batch. The closed state check is evaluated when the "
         "record resolves; nested immediate effects apply only when it is true."},
        {"properties",
         {
             {"type", {{"type", "string"}, {"enum", nlohmann::json::array({"condition"})}}},
             {"payload",
              {
                  {"type", "object"},
                  {"oneOf",
                   nlohmann::json::array(
                       {nlohmann::json{
                            {"type", "object"},
                            {"properties",
                             {
                                 {"check",
                                  {
                                      {"type", "string"},
                                      {"enum", nlohmann::json::array(
                                                   {"self_hp_at_most", "enemy_hp_at_most",
                                                    "self_hand_at_least",
                                                    "enemy_hand_at_least"})},
                                      {"description", "Threshold condition check."},
                                  }},
                                 {"value", integerRange(0, kMaxDamage,
                                                        "Threshold value (required for threshold "
                                                        "checks).")},
                                 {"effects", conditionEffects},
                             }},
                            {"required", nlohmann::json::array({"check", "value", "effects"})},
                        },
                        nlohmann::json{
                            {"type", "object"},
                            {"properties",
                             {
                                 {"check",
                                  {
                                      {"type", "string"},
                                      {"enum", nlohmann::json::array(
                                                   {"self_controls_entity",
                                                    "enemy_controls_entity"})},
                                      {"description", "Board-presence condition check."},
                                  }},
                                 {"effects", conditionEffects},
                             }},
                            {"required", nlohmann::json::array({"check", "effects"})},
                            {"not", {{"required", nlohmann::json::array({"value"})}}},
                        }})},
                  {"additionalProperties", true},
              }},
         }},
        {"required", nlohmann::json::array({"type", "payload"})},
    };

    nlohmann::json keyword = nlohmann::json{
        {"type", "object"},
        {"description",
         "Static keyword ability active while the card is in its controller's played pile or on "
         "their board. ward requires an amount and kind entity; hexproof requires kind entity; "
         "lifesteal applies to damage dealt to the opponent player by the card. The duel parser "
         "also rejects duplicate keywords and ward/hexproof on spells."},
        {"properties",
         {
             {"type", {{"type", "string"}, {"enum", nlohmann::json::array({"keyword"})}}},
             {"payload",
              {
                  {"type", "object"},
                  {"oneOf",
                   nlohmann::json::array(
                       {nlohmann::json{
                            {"type", "object"},
                            {"properties",
                             {
                                 {"name",
                                  {
                                      {"type", "string"},
                                      {"enum", nlohmann::json::array({"ward"})},
                                      {"description", "Ward keyword."},
                                  }},
                                 {"amount",
                                  integerRange(1, kMaxDamage,
                                               "Ward damage-reduction amount (required for ward).")},
                             }},
                            {"required", nlohmann::json::array({"name", "amount"})},
                        },
                        nlohmann::json{
                            {"type", "object"},
                            {"properties",
                             {
                                 {"name",
                                  {
                                      {"type", "string"},
                                      {"enum",
                                       nlohmann::json::array({"lifesteal", "hexproof"})},
                                      {"description", "Keyword without an amount."},
                                  }},
                             }},
                            {"required", nlohmann::json::array({"name"})},
                            {"not", {{"required", nlohmann::json::array({"amount"})}}},
                        }})},
                  {"additionalProperties", true},
              }},
         }},
        {"required", nlohmann::json::array({"type", "payload"})},
    };

    schema["oneOf"] = nlohmann::json::array({std::move(damageEffect), std::move(healEffect),
                                             std::move(drawEffect), std::move(destroyEffect),
                                             std::move(exileEffect), std::move(discardEffect),
                                             std::move(trigger), std::move(continuous),
                                             std::move(condition), std::move(keyword)});
    return schema;
}

nlohmann::json campaignFile() {
    const nlohmann::json unlocks = {
        {"type", "object"},
        {"properties",
         {
             {"cards",
              {
                  {"type", "array"},
                  {"maxItems", kMaxCampaignUnlocks},
                  {"uniqueItems", true},
                  {"items", nonEmptyString("Card id unlocked by this campaign entry.")},
              }},
             {"decks",
              {
                  {"type", "array"},
                  {"maxItems", kMaxCampaignUnlocks},
                  {"uniqueItems", true},
                  {"items", nonEmptyString("Deck id unlocked by this campaign entry.")},
              }},
         }},
        {"additionalProperties", true},
    };
    nlohmann::json schema = objectSchema(
        "https://voyabon.dev/schema/campaign.json", "CardForge campaign.json",
        "Optional meta-progression campaign document. Stages unlock sequentially in array "
        "order; winning a stage applies its rewards once. Card/deck references and stage id "
        "uniqueness are enforced by the duel loader.");
    schema["properties"] = {
        {"format_version",
         {{"type", "integer"},
          {"const", kCampaignFormatVersion},
          {"description", "Campaign file format version (current 1)."}}},
        {"starting_unlocks", unlocks},
        {"stages",
         {
             {"type", "array"},
             {"minItems", 1},
             {"maxItems", kMaxCampaignStages},
             {"items",
              {
                  {"type", "object"},
                  {"properties",
                   {
                       {"id",
                        {{"type", "string"},
                         {"minLength", 1},
                         {"maxLength", 64},
                         {"pattern", "^[a-z0-9._-]+$"},
                         {"not", {{"enum", nlohmann::json::array({".", ".."})}}},
                         {"description", "Unique safe stage id (lowercase [a-z0-9._-], max 64)."}}},
                       {"name",
                        {{"type", "string"},
                         {"minLength", 1},
                         {"maxLength", kMaxCampaignNameBytes},
                         {"pattern", "^[^\\u0000-\\u001f\\u007f]+$"},
                         {"description", "Single-line stage display name."}}},
                       {"opponent_deck", nonEmptyString("Project deck id played by player 2.")},
                       {"player_deck",
                        nonEmptyString(
                            "Optional project deck id played by player 1; omitted uses the "
                            "selected unlocked deck.")},
                       {"rewards", unlocks},
                   }},
                  {"required", nlohmann::json::array({"id", "name", "opponent_deck"})},
                  {"additionalProperties", true},
              }},
         }},
    };
    schema["required"] = nlohmann::json::array({"format_version", "stages"});
    return schema;
}

nlohmann::json projectBundle() {
    return nlohmann::json{
        {"$schema", kDialect},
        {"$id", "https://voyabon.dev/schema/voyabon-project-files.json"},
        {"title", "Voyabon project files"},
        {"description", "Every project-file schema exported by Voyabon. Cross-file "
                        "invariants are enforced by the loaders, not by these per-file "
                        "schemas."},
        {"$defs",
         {
             {"project", core::schema::projectFile()},
             {"card", core::schema::cardFile()},
             {"match_config", core::schema::matchConfigFile()},
             {"deck", core::schema::deckFile()},
             {"effect", core::schema::effectRecord()},
             {"duel", duelFile()},
             {"duel_effect", duelEffect()},
             {"campaign", campaignFile()},
         }},
    };
}

}  // namespace voyabon::duel::schema

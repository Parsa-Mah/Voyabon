// voyabon-duel - exported JSON Schema implementation (EV-44).
#include "voyabon/duel_schema.hpp"

#include <cstdint>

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
        "exile/discard, including board entity targets), a triggered ability (trigger), or a "
        "continuous modifier (continuous). Triggered and continuous records are static "
        "abilities active while their source card is in its controller's played pile or on "
        "its board. Mixing self_entity and enemy_entity targets in one card's immediate "
        "effects is rejected by the duel parser.");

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

    schema["oneOf"] = nlohmann::json::array(
        {cardImmediateEffect("damage", true, nlohmann::json::array({"self", "enemy", "self_entity", "enemy_entity"}),
                             "Immediate damage to a player (self/enemy) or a board entity "
                             "(self_entity/enemy_entity, requiring an explicit target). Default "
                             "target: enemy."),
         cardImmediateEffect("heal", true, nlohmann::json::array({"self", "enemy", "self_entity", "enemy_entity"}),
                             "Immediate heal to a player (self/enemy) or a board entity "
                             "(self_entity/enemy_entity, requiring an explicit target). Default "
                             "target: self."),
         cardImmediateEffect("draw", true, nlohmann::json::array({"self", "enemy"}),
                             "Draw cards from a player's deck. Default target: self."),
         cardImmediateEffect("destroy", false, nlohmann::json::array({"self_entity", "enemy_entity"}),
                             "Destroy a chosen board entity (moves it to its controller's "
                             "graveyard). Default target: enemy_entity."),
         cardImmediateEffect("exile", false, nlohmann::json::array({"self_entity", "enemy_entity"}),
                             "Exile a chosen board entity (moves it to its controller's exile "
                             "zone). Default target: enemy_entity."),
         cardImmediateEffect("discard", true, nlohmann::json::array({"self", "enemy"}),
                             "Discard cards from a player's hand into their discard zone "
                             "(newest cards first). Default target: enemy."),
         std::move(trigger), std::move(continuous)});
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
         }},
    };
}

}  // namespace voyabon::duel::schema

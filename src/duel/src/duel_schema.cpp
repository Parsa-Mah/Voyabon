// voyabon-duel - exported JSON Schema implementation (EV-44).
#include "voyabon/duel_schema.hpp"

#include <cstdint>

#include "voyabon/duel_config.hpp"
#include "voyabon/schema.hpp"

namespace voyabon::duel::schema {

namespace {

constexpr const char* kDialect = "https://json-schema.org/draft/2020-12/schema";

nlohmann::json objectSchema(const char* id, const char* title, const char* description) {
    return nlohmann::json{
        {"$schema", kDialect},
        {"$id", id},
        {"title", title},
        {"description", description},
        {"type", "object"},
        {"additionalProperties", true},
    };
}

nlohmann::json nonEmptyString(const char* description) {
    return nlohmann::json{
        {"type", "string"},
        {"minLength", 1},
        {"description", description},
    };
}

nlohmann::json integerRange(std::int64_t minimum, std::int64_t maximum,
                            const char* description) {
    return nlohmann::json{
        {"type", "integer"},
        {"minimum", minimum},
        {"maximum", maximum},
        {"description", description},
    };
}

}  // namespace

nlohmann::json duelFile() {
    nlohmann::json schema = objectSchema(
        "https://voyabon.dev/schema/duel.json", "CardForge duel.json",
        "CardForge-specific configuration. Cross-file invariants (exactly two "
        "players, one deck id per player, deck ids resolve) are enforced by "
        "the duel loader.");
    schema["properties"] = {
        {"hp", integerRange(1, kMaxHp, "Starting HP per player.")},
        {"starting_hand", integerRange(0, kMaxStartingHand,
                                        "Cards dealt at match start.")},
        {"draw_per_turn", integerRange(0, kMaxDrawPerTurn,
                                       "Cards drawn after each turn.")},
        {"starting_mana", integerRange(0, kMaxMana,
                                       "Mana available on the first turn (default 1).")},
        {"mana_per_turn", integerRange(0, kMaxMana,
                                       "Mana ceiling growth per turn (default 1).")},
        {"mana_cap", integerRange(1, kMaxMana,
                                  "Maximum mana ceiling (default 10).")},
        {"deck_ids", {
            {"type", "array"},
            {"minItems", 1},
            {"items", nonEmptyString("Deck id assigned to one player.")},
            {"description", "One deck id per player, in player order."},
        }},
    };
    schema["required"] = nlohmann::json::array(
        {"hp", "starting_hand", "draw_per_turn", "deck_ids"});
    return schema;
}

nlohmann::json duelEffect() {
    nlohmann::json schema = objectSchema(
        "https://voyabon.dev/schema/duel-effect.json", "CardForge effect",
        "A damage/heal/draw effect with a bounded amount and an optional "
        "self/enemy target (defaults: damage->enemy, heal/draw->self).");
    schema["properties"] = {
        {"type", {
            {"type", "string"},
            {"enum", nlohmann::json::array({"damage", "heal", "draw"})},
            {"description", "Effect type."},
        }},
        {"payload", {
            {"type", "object"},
            {"properties", {
                {"amount", integerRange(1, kMaxDamage, "Effect amount.")},
                {"target", {
                    {"type", "string"},
                    {"enum", nlohmann::json::array({"self", "enemy"})},
                    {"description", "Effect target (optional; type-specific default)."},
                }},
            }},
            {"required", nlohmann::json::array({"amount"})},
            {"additionalProperties", true},
        }},
    };
    schema["required"] = nlohmann::json::array({"type", "payload"});
    return schema;
}

nlohmann::json projectBundle() {
    return nlohmann::json{
        {"$schema", kDialect},
        {"$id", "https://voyabon.dev/schema/voyabon-project-files.json"},
        {"title", "Voyabon project files"},
        {"description",
         "Every project-file schema exported by Voyabon. Cross-file "
         "invariants are enforced by the loaders, not by these per-file "
         "schemas."},
        {"$defs", {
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

// voyabon-core - exported JSON Schema implementation (Phase 3, EV-44).
#include "voyabon/schema.hpp"

#include <cstdint>
#include <limits>
#include <string>

#include "voyabon/project.hpp"

namespace voyabon::core::schema {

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

nlohmann::json integerMinimum(std::int64_t minimum, const char* description) {
    return nlohmann::json{
        {"type", "integer"},
        {"minimum", minimum},
        {"description", description},
    };
}

nlohmann::json deckEntry() {
    return nlohmann::json{
        {"type", "object"},
        {"properties",
         {
             {"card", nonEmptyString("Card id reference.")},
             {"quantity", integerRange(1, kMaxDeckQuantity, "Copies of the card in this deck.")},
         }},
        {"required", nlohmann::json::array({"card", "quantity"})},
        {"additionalProperties", true},
    };
}

}  // namespace

nlohmann::json projectFile() {
    nlohmann::json schema =
        objectSchema("https://voyabon.dev/schema/project.json", "Voyabon project.json",
                     "Project manifest. A missing format_version means version 1.");
    schema["properties"] = {
        {"format_version",
         integerRange(1, kProjectFormatVersion, "Project file format version (current 1).")},
        {"name", nonEmptyString("Project display name.")},
        {"version", nonEmptyString("Project version string.")},
        {"project_id",
         nonEmptyString("Optional persistent project identifier (proj_...); generated when a "
                        "vault or sealed project first needs one.")},
    };
    schema["required"] = nlohmann::json::array({"name", "version"});
    return schema;
}

nlohmann::json cardFile() {
    nlohmann::json schema =
        objectSchema("https://voyabon.dev/schema/card.json", "Voyabon card definition",
                     "One card type under cards/. Effects are game-defined records; the "
                     "CardForge duel layer further constrains them (duel_effect).");
    schema["properties"] = {
        {"id", nonEmptyString("Stable card id.")},
        {"name", nonEmptyString("Display name.")},
        {"cost",
         integerRange(0, std::numeric_limits<std::int32_t>::max(), "Whole-number mana cost.")},
        {"effects",
         {
             {"type", "array"},
             {"items", effectRecord()},
             {"maxItems", kMaxCardEffects},
             {"description",
              "Game-defined effects, resolved in source order (max 64; see duel_effect for "
              "the CardForge effect shapes)."},
         }},
        {"timing",
         {{"type", "string"},
          {"minLength", 1},
          {"maxLength", 64},
          {"description",
           "Optional game-defined card timing. CardForge uses 'sorcery' (the default when "
           "omitted) and 'instant'."}}},
        {"kind",
         {{"type", "string"},
          {"minLength", 1},
          {"maxLength", 64},
          {"description",
           "Optional game-defined card kind. CardForge uses 'spell' (the default when omitted) "
           "and 'entity' (enters the board with 'health')."}}},
        {"health",
         integerRange(0, std::numeric_limits<std::int32_t>::max(),
                      "Optional game-defined entity health (0/omitted for spells; CardForge "
                      "entities require [1, 1,000,000]).")},
        {"alternative_cost",
         {{"type", "object"},
          {"description",
           "Optional game-defined alternative cost (omitted when unused). CardForge uses "
           "{ type: 'life'|'discard', amount: N } in addition to the mana cost."},
          {"properties",
           {{"type", nonEmptyString("Alternative cost type (CardForge: life, discard).")},
            {"amount",
             integerRange(1, std::numeric_limits<std::int32_t>::max(),
                          "Alternative cost amount.")}}},
          {"required", nlohmann::json::array({"type", "amount"})},
          {"additionalProperties", true}}},
        {"visual",
         {
             {"type", "object"},
             {"description",
              "Optional visual bindings. Assets and templates are referenced by stable id, "
              "not by file path."},
             {"properties",
              {
                  {"template", nonEmptyString("Visual template document id.")},
                  {"art", nonEmptyString("Imported image asset id.")},
                  {"overrides",
                   {{"type", "object"}, {"description", "Template-specific overrides."}}},
              }},
         }},
    };
    schema["required"] = nlohmann::json::array({"id", "name", "cost"});
    return schema;
}

nlohmann::json matchConfigFile() {
    nlohmann::json schema =
        objectSchema("https://voyabon.dev/schema/match-config.json", "Voyabon match_config.json",
                     "Game-agnostic match configuration. HP counts and the turn model are "
                     "game-specific and live in the game layer.");
    schema["properties"] = {
        {"players", integerRange(1, kMaxPlayers, "Number of players.")},
        {"max_ticks", integerMinimum(1, "Game-wide tick cap.")},
    };
    schema["required"] = nlohmann::json::array({"players", "max_ticks"});
    return schema;
}

nlohmann::json deckFile() {
    nlohmann::json schema =
        objectSchema("https://voyabon.dev/schema/deck.json", "Voyabon deck list",
                     "One deck under decks/. Card references must resolve to cards in the "
                     "same project; the loader enforces that cross-file invariant.");
    schema["properties"] = {
        {"id", nonEmptyString("Stable deck id.")},
        {"cards",
         {
             {"type", "array"},
             {"minItems", 1},
             {"items", deckEntry()},
             {"description", "Card references with quantities."},
         }},
        {"sideboard",
         {
             {"type", "array"},
             {"items", deckEntry()},
             {"description",
              "Optional sideboard card references with quantities (pre-game reserve, omitted "
              "from the main deck). CardForge loads them into each player's sideboard zone."},
         }},
    };
    schema["required"] = nlohmann::json::array({"id", "cards"});
    return schema;
}

nlohmann::json effectRecord() {
    nlohmann::json schema =
        objectSchema("https://voyabon.dev/schema/effect.json", "Voyabon effect record",
                     "Game-defined effect payload on a card.");
    schema["properties"] = {
        {"type", nonEmptyString("Effect type name.")},
        {"payload",
         {
             {"type", "object"},
             {"description", "Game-defined effect payload."},
         }},
    };
    schema["required"] = nlohmann::json::array({"type"});
    return schema;
}

}  // namespace voyabon::core::schema

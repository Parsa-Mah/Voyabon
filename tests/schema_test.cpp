// voyabon-core/duel - exported JSON Schema tests (Phase 3, EV-44).
//
// The loaders remain the source of truth; these tests pin the exported
// contract (required fields, bounds, dialect, bundle contents) so an agent or
// editor can rely on it without reading the C++ validators.
#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <string>

#include <nlohmann/json.hpp>

#include "voyabon/duel_schema.hpp"
#include "voyabon/schema.hpp"

namespace {

constexpr const char* kDialect = "https://json-schema.org/draft/2020-12/schema";

bool hasRequired(const nlohmann::json& schema, const std::string& field) {
    const auto it = schema.find("required");
    if (it == schema.end() || !it->is_array()) return false;
    for (const auto& item : *it) {
        if (item.is_string() && item.get<std::string>() == field) return true;
    }
    return false;
}

void expectDialect(const nlohmann::json& schema) {
    ASSERT_TRUE(schema.contains("$schema"));
    EXPECT_EQ(schema.at("$schema").get<std::string>(), kDialect);
    EXPECT_EQ(schema.at("type").get<std::string>(), "object");
}

}  // namespace

TEST(Schema, ProjectFileContract) {
    const auto schema = voyabon::core::schema::projectFile();
    expectDialect(schema);
    EXPECT_TRUE(hasRequired(schema, "name"));
    EXPECT_TRUE(hasRequired(schema, "version"));
    EXPECT_FALSE(hasRequired(schema, "format_version"));
    EXPECT_EQ(schema["properties"]["format_version"]["minimum"].get<int>(), 1);
    EXPECT_EQ(schema["properties"]["format_version"]["maximum"].get<int>(), 1);
    EXPECT_EQ(schema["properties"]["name"]["minLength"].get<int>(), 1);
}

TEST(Schema, CardFileContract) {
    const auto schema = voyabon::core::schema::cardFile();
    expectDialect(schema);
    EXPECT_TRUE(hasRequired(schema, "id"));
    EXPECT_TRUE(hasRequired(schema, "name"));
    EXPECT_TRUE(hasRequired(schema, "cost"));
    EXPECT_EQ(schema["properties"]["cost"]["minimum"].get<int>(), 0);
    EXPECT_EQ(schema["properties"]["cost"]["maximum"].get<std::int64_t>(),
              std::numeric_limits<std::int32_t>::max());
    ASSERT_TRUE(schema["properties"]["effects"].contains("items"));
    EXPECT_EQ(schema["properties"]["effects"]["items"]["type"].get<std::string>(), "object");
    EXPECT_EQ(schema["properties"]["effects"]["maxItems"].get<std::size_t>(), 64u);
    EXPECT_EQ(schema["properties"]["timing"]["type"].get<std::string>(), "string");
    EXPECT_EQ(schema["properties"]["timing"]["minLength"].get<int>(), 1);
    EXPECT_EQ(schema["properties"]["kind"]["type"].get<std::string>(), "string");
    EXPECT_EQ(schema["properties"]["kind"]["minLength"].get<int>(), 1);
    EXPECT_EQ(schema["properties"]["kind"]["maxLength"].get<int>(), 64);
    EXPECT_EQ(schema["properties"]["health"]["type"].get<std::string>(), "integer");
    EXPECT_EQ(schema["properties"]["health"]["minimum"].get<int>(), 0);
    EXPECT_EQ(schema["properties"]["health"]["maximum"].get<std::int64_t>(),
              std::numeric_limits<std::int32_t>::max());
    ASSERT_TRUE(schema["properties"].contains("alternative_cost"));
    const auto& alternativeCost = schema["properties"]["alternative_cost"];
    EXPECT_EQ(alternativeCost["type"].get<std::string>(), "object");
    EXPECT_TRUE(hasRequired(alternativeCost, "type"));
    EXPECT_TRUE(hasRequired(alternativeCost, "amount"));
    EXPECT_EQ(alternativeCost["properties"]["amount"]["minimum"].get<int>(), 1);
}

TEST(Schema, MatchConfigContract) {
    const auto schema = voyabon::core::schema::matchConfigFile();
    expectDialect(schema);
    EXPECT_TRUE(hasRequired(schema, "players"));
    EXPECT_TRUE(hasRequired(schema, "max_ticks"));
    EXPECT_EQ(schema["properties"]["players"]["minimum"].get<int>(), 1);
    EXPECT_EQ(schema["properties"]["max_ticks"]["minimum"].get<int>(), 1);
}

TEST(Schema, DeckFileContract) {
    const auto schema = voyabon::core::schema::deckFile();
    expectDialect(schema);
    EXPECT_TRUE(hasRequired(schema, "id"));
    EXPECT_TRUE(hasRequired(schema, "cards"));
    EXPECT_EQ(schema["properties"]["cards"]["minItems"].get<int>(), 1);
    const auto& entry = schema["properties"]["cards"]["items"];
    EXPECT_TRUE(hasRequired(entry, "card"));
    EXPECT_TRUE(hasRequired(entry, "quantity"));
    EXPECT_EQ(entry["properties"]["quantity"]["minimum"].get<int>(), 1);
    ASSERT_TRUE(schema["properties"].contains("sideboard"));
    const auto& sideboard = schema["properties"]["sideboard"];
    EXPECT_EQ(sideboard["type"].get<std::string>(), "array");
    EXPECT_TRUE(hasRequired(sideboard["items"], "card"));
    EXPECT_TRUE(hasRequired(sideboard["items"], "quantity"));
}

TEST(Schema, DuelFileContract) {
    const auto schema = voyabon::duel::schema::duelFile();
    expectDialect(schema);
    EXPECT_TRUE(hasRequired(schema, "hp"));
    EXPECT_TRUE(hasRequired(schema, "starting_hand"));
    EXPECT_TRUE(hasRequired(schema, "draw_per_turn"));
    EXPECT_TRUE(hasRequired(schema, "deck_ids"));
    EXPECT_FALSE(hasRequired(schema, "starting_mana"));
    EXPECT_FALSE(hasRequired(schema, "mana_per_turn"));
    EXPECT_FALSE(hasRequired(schema, "mana_cap"));
    EXPECT_EQ(schema["properties"]["hp"]["minimum"].get<int>(), 1);
    EXPECT_EQ(schema["properties"]["mana_cap"]["minimum"].get<int>(), 1);
    EXPECT_EQ(schema["properties"]["deck_ids"]["minItems"].get<int>(), 1);
}

TEST(Schema, DuelEffectContract) {
    const auto schema = voyabon::duel::schema::duelEffect();
    expectDialect(schema);
    const auto& branches = schema.at("oneOf");
    ASSERT_EQ(branches.size(), 10u);

    // Card immediate branches: damage, heal, draw, destroy, exile, discard.
    const char* immediateNames[6] = {"damage", "heal", "draw",
                                     "destroy", "exile", "discard"};
    for (std::size_t i = 0; i < 6; ++i) {
        const auto& branch = branches[i];
        EXPECT_TRUE(hasRequired(branch, "type"));
        EXPECT_TRUE(hasRequired(branch, "payload"));
        const auto& types = branch["properties"]["type"]["enum"];
        ASSERT_EQ(types.size(), 1u);
        EXPECT_EQ(types[0].get<std::string>(), immediateNames[i]);
        const auto& payload = branch["properties"]["payload"];
        if (std::string(immediateNames[i]) == "destroy" ||
            std::string(immediateNames[i]) == "exile") {
            EXPECT_FALSE(payload.contains("required"));
        } else {
            EXPECT_TRUE(hasRequired(payload, "amount"));
            EXPECT_EQ(payload["properties"]["amount"]["minimum"].get<int>(), 1);
        }
        const auto& targets = payload["properties"]["target"]["enum"];
        const bool entityTargets = std::string(immediateNames[i]) == "destroy" ||
                                   std::string(immediateNames[i]) == "exile";
        const bool playerOnly = std::string(immediateNames[i]) == "draw" ||
                                std::string(immediateNames[i]) == "discard";
        EXPECT_EQ(targets.size(), entityTargets ? 2u : (playerOnly ? 2u : 4u));
    }
    EXPECT_EQ(branches[0]["properties"]["payload"]["properties"]["target"]["enum"].size(), 4u);
    EXPECT_EQ(branches[2]["properties"]["payload"]["properties"]["target"]["enum"].size(), 2u);

    // Trigger branch with player-targeted nested immediate effects only.
    const auto& trigger = branches[6];
    EXPECT_EQ(trigger["properties"]["type"]["enum"][0].get<std::string>(), "trigger");
    EXPECT_TRUE(hasRequired(trigger, "type"));
    EXPECT_TRUE(hasRequired(trigger, "payload"));
    const auto& triggerPayload = trigger["properties"]["payload"];
    EXPECT_TRUE(hasRequired(triggerPayload, "when"));
    EXPECT_TRUE(hasRequired(triggerPayload, "effects"));
    EXPECT_EQ(triggerPayload["properties"]["when"]["enum"].size(), 3u);
    EXPECT_EQ(triggerPayload["properties"]["subject"]["enum"].size(), 3u);
    ASSERT_TRUE(triggerPayload["properties"]["effects"].contains("items"));
    const auto& nestedTypes =
        triggerPayload["properties"]["effects"]["items"]["properties"]["type"]["enum"];
    EXPECT_EQ(nestedTypes.size(), 3u);
    EXPECT_EQ(triggerPayload["properties"]["effects"]["items"]["properties"]["payload"]
                  ["properties"]["target"]["enum"]
                      .size(),
              2u);

    // Continuous branch.
    const auto& continuous = branches[7];
    EXPECT_EQ(continuous["properties"]["type"]["enum"][0].get<std::string>(), "continuous");
    EXPECT_TRUE(hasRequired(continuous, "type"));
    EXPECT_TRUE(hasRequired(continuous, "payload"));
    const auto& continuousPayload = continuous["properties"]["payload"];
    EXPECT_TRUE(hasRequired(continuousPayload, "stat"));
    EXPECT_TRUE(hasRequired(continuousPayload, "amount"));
    EXPECT_EQ(continuousPayload["properties"]["stat"]["enum"].size(), 3u);
    EXPECT_EQ(continuousPayload["properties"]["target"]["enum"].size(), 3u);
    const auto& continuousAmount = continuousPayload["properties"]["amount"];
    ASSERT_EQ(continuousAmount.at("oneOf").size(), 2u);
    EXPECT_EQ(continuousAmount.at("oneOf")[0]["minimum"].get<std::int64_t>(), -1'000'000);
    EXPECT_EQ(continuousAmount.at("oneOf")[0]["maximum"].get<std::int64_t>(), -1);
    EXPECT_EQ(continuousAmount.at("oneOf")[1]["minimum"].get<std::int64_t>(), 1);
    EXPECT_EQ(continuousAmount.at("oneOf")[1]["maximum"].get<std::int64_t>(), 1'000'000);

    // Condition branch (P12.4): threshold vs board-presence payload oneOf.
    const auto& condition = branches[8];
    EXPECT_EQ(condition["properties"]["type"]["enum"][0].get<std::string>(), "condition");
    EXPECT_TRUE(hasRequired(condition, "type"));
    EXPECT_TRUE(hasRequired(condition, "payload"));
    const auto& conditionPayload = condition["properties"]["payload"];
    ASSERT_TRUE(conditionPayload.contains("oneOf"));
    ASSERT_EQ(conditionPayload.at("oneOf").size(), 2u);
    const auto& thresholdPayload = conditionPayload.at("oneOf")[0];
    EXPECT_TRUE(hasRequired(thresholdPayload, "check"));
    EXPECT_TRUE(hasRequired(thresholdPayload, "value"));
    EXPECT_TRUE(hasRequired(thresholdPayload, "effects"));
    EXPECT_EQ(thresholdPayload["properties"]["check"]["enum"].size(), 4u);
    EXPECT_EQ(thresholdPayload["properties"]["value"]["minimum"].get<int>(), 0);
    EXPECT_EQ(thresholdPayload["properties"]["value"]["maximum"].get<std::int64_t>(),
              1'000'000);
    EXPECT_EQ(thresholdPayload["properties"]["effects"]["minItems"].get<int>(), 1);
    EXPECT_EQ(thresholdPayload["properties"]["effects"]["maxItems"].get<int>(), 64);
    ASSERT_TRUE(thresholdPayload["properties"]["effects"]["items"].contains("oneOf"));
    EXPECT_EQ(thresholdPayload["properties"]["effects"]["items"]["oneOf"].size(), 6u);
    const auto& boardPayload = conditionPayload.at("oneOf")[1];
    EXPECT_TRUE(hasRequired(boardPayload, "check"));
    EXPECT_TRUE(hasRequired(boardPayload, "effects"));
    EXPECT_EQ(boardPayload["properties"]["check"]["enum"].size(), 2u);
    EXPECT_FALSE(boardPayload["properties"].contains("value"));
    ASSERT_TRUE(boardPayload.contains("not"));
    EXPECT_TRUE(hasRequired(boardPayload.at("not"), "value"));

    // Keyword branch (P12.4): ward (with required amount) vs amount-free keywords.
    const auto& keyword = branches[9];
    EXPECT_EQ(keyword["properties"]["type"]["enum"][0].get<std::string>(), "keyword");
    EXPECT_TRUE(hasRequired(keyword, "type"));
    EXPECT_TRUE(hasRequired(keyword, "payload"));
    const auto& keywordPayload = keyword["properties"]["payload"];
    ASSERT_TRUE(keywordPayload.contains("oneOf"));
    ASSERT_EQ(keywordPayload.at("oneOf").size(), 2u);
    const auto& wardPayload = keywordPayload.at("oneOf")[0];
    EXPECT_TRUE(hasRequired(wardPayload, "name"));
    EXPECT_TRUE(hasRequired(wardPayload, "amount"));
    EXPECT_EQ(wardPayload["properties"]["name"]["enum"].size(), 1u);
    EXPECT_EQ(wardPayload["properties"]["name"]["enum"][0].get<std::string>(), "ward");
    EXPECT_EQ(wardPayload["properties"]["amount"]["minimum"].get<int>(), 1);
    EXPECT_EQ(wardPayload["properties"]["amount"]["maximum"].get<std::int64_t>(),
              1'000'000);
    const auto& simpleKeywordPayload = keywordPayload.at("oneOf")[1];
    EXPECT_TRUE(hasRequired(simpleKeywordPayload, "name"));
    EXPECT_FALSE(simpleKeywordPayload["properties"].contains("amount"));
    EXPECT_EQ(simpleKeywordPayload["properties"]["name"]["enum"].size(), 2u);
    ASSERT_TRUE(simpleKeywordPayload.contains("not"));
    EXPECT_TRUE(hasRequired(simpleKeywordPayload.at("not"), "amount"));
}

TEST(Schema, ProjectBundleContainsEveryDefinition) {
    const auto bundle = voyabon::duel::schema::projectBundle();
    ASSERT_TRUE(bundle.contains("$schema"));
    EXPECT_EQ(bundle.at("$schema").get<std::string>(), kDialect);
    ASSERT_TRUE(bundle.contains("$defs"));
    const auto& defs = bundle["$defs"];
    for (const std::string name : {"project", "card", "match_config", "deck", "effect", "duel",
                                   "duel_effect", "campaign"}) {
        EXPECT_TRUE(defs.contains(name)) << "missing $defs." << name;
        EXPECT_EQ(defs.at(name).at("$schema").get<std::string>(), kDialect);
    }
    const auto& campaign = defs.at("campaign");
    EXPECT_EQ(campaign["properties"]["format_version"]["const"].get<int>(), 1);
    EXPECT_EQ(campaign["properties"]["stages"]["items"]["properties"]["id"]["maxLength"].get<int>(),
              64);
    EXPECT_EQ(campaign["properties"]["stages"]["items"]["properties"]["name"]["maxLength"].get<int>(),
              128);
}

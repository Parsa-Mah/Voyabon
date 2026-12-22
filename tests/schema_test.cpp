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
    EXPECT_EQ(schema["properties"]["timing"]["type"].get<std::string>(), "string");
    EXPECT_EQ(schema["properties"]["timing"]["minLength"].get<int>(), 1);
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
    ASSERT_EQ(branches.size(), 3u);

    // Immediate damage/heal/draw branch.
    const auto& immediate = branches[0];
    EXPECT_TRUE(hasRequired(immediate, "type"));
    EXPECT_TRUE(hasRequired(immediate, "payload"));
    const auto& types = immediate["properties"]["type"]["enum"];
    ASSERT_EQ(types.size(), 3u);
    EXPECT_EQ(types[0].get<std::string>(), "damage");
    EXPECT_EQ(types[1].get<std::string>(), "heal");
    EXPECT_EQ(types[2].get<std::string>(), "draw");
    const auto& immediatePayload = immediate["properties"]["payload"];
    EXPECT_TRUE(hasRequired(immediatePayload, "amount"));
    EXPECT_EQ(immediatePayload["properties"]["amount"]["minimum"].get<int>(), 1);
    EXPECT_EQ(immediatePayload["properties"]["target"]["enum"].size(), 2u);

    // Trigger branch.
    const auto& trigger = branches[1];
    EXPECT_EQ(trigger["properties"]["type"]["enum"][0].get<std::string>(), "trigger");
    EXPECT_TRUE(hasRequired(trigger, "type"));
    EXPECT_TRUE(hasRequired(trigger, "payload"));
    const auto& triggerPayload = trigger["properties"]["payload"];
    EXPECT_TRUE(hasRequired(triggerPayload, "when"));
    EXPECT_TRUE(hasRequired(triggerPayload, "effects"));
    EXPECT_EQ(triggerPayload["properties"]["when"]["enum"].size(), 3u);
    EXPECT_EQ(triggerPayload["properties"]["subject"]["enum"].size(), 3u);
    ASSERT_TRUE(triggerPayload["properties"]["effects"].contains("items"));

    // Continuous branch.
    const auto& continuous = branches[2];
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
}

TEST(Schema, ProjectBundleContainsEveryDefinition) {
    const auto bundle = voyabon::duel::schema::projectBundle();
    ASSERT_TRUE(bundle.contains("$schema"));
    EXPECT_EQ(bundle.at("$schema").get<std::string>(), kDialect);
    ASSERT_TRUE(bundle.contains("$defs"));
    const auto& defs = bundle["$defs"];
    for (const std::string name :
         {"project", "card", "match_config", "deck", "effect", "duel", "duel_effect"}) {
        EXPECT_TRUE(defs.contains(name)) << "missing $defs." << name;
        EXPECT_EQ(defs.at(name).at("$schema").get<std::string>(), kDialect);
    }
}

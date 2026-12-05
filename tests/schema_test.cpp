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
    EXPECT_TRUE(hasRequired(schema, "type"));
    EXPECT_TRUE(hasRequired(schema, "payload"));
    const auto& types = schema["properties"]["type"]["enum"];
    ASSERT_EQ(types.size(), 3u);
    EXPECT_EQ(types[0].get<std::string>(), "damage");
    EXPECT_EQ(types[1].get<std::string>(), "heal");
    EXPECT_EQ(types[2].get<std::string>(), "draw");
    const auto& payload = schema["properties"]["payload"];
    EXPECT_TRUE(hasRequired(payload, "amount"));
    EXPECT_EQ(payload["properties"]["amount"]["minimum"].get<int>(), 1);
    EXPECT_EQ(payload["properties"]["target"]["enum"].size(), 2u);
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

// voyabon-balance - headless deck analysis tests (post-v1.0 Phase 4, P4.1).
#include <cstdint>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "voyabon/balance.hpp"
#include "voyabon/project.hpp"
#include "voyabon/types.hpp"

namespace {

namespace core = voyabon::core;
namespace balance = voyabon::balance;

core::EffectRecord effect(const std::string& type, std::int64_t amount,
                          const std::string& target = {}) {
    nlohmann::json payload = {{"amount", amount}};
    if (!target.empty()) payload["target"] = target;
    return core::EffectRecord{type, std::move(payload)};
}

core::Project makeProject() {
    core::Project project;
    project.name = "balance-test";
    project.version = "1.0.0";
    project.matchConfig = core::MatchConfig{2, 1000};

    project.cards.emplace_back("fireball", "Fireball", 4,
                               std::vector<core::EffectRecord>{effect("damage", 6)});
    project.cards.emplace_back("mend", "Mend", 2,
                               std::vector<core::EffectRecord>{effect("heal", 5)});
    project.cards.emplace_back("insight", "Insight", 1,
                               std::vector<core::EffectRecord>{effect("draw", 1)});
    project.cards.emplace_back(
        "sacrifice", "Sacrifice", 0,
        std::vector<core::EffectRecord>{effect("damage", 5, "self"), effect("draw", 1)});
    project.cards.emplace_back("mega", "Mega", 10,
                               std::vector<core::EffectRecord>{effect("damage", 1'000'000)});
    return project;
}

TEST(DeckAnalysis, CountsCurveAndDeclaredEffects) {
    const auto project = makeProject();
    const core::Deck deck{"main", {{"fireball", 2}, {"mend", 1}, {"insight", 2}}};

    const auto analysis = balance::analyzeDeck(project, deck);

    EXPECT_EQ(analysis.deckId, "main");
    EXPECT_EQ(analysis.totalCards, 5u);
    EXPECT_EQ(analysis.resolvedCards, 5u);
    EXPECT_EQ(analysis.uniqueCards, 3u);
    EXPECT_EQ(analysis.minCost, 1);
    EXPECT_EQ(analysis.maxCost, 4);
    EXPECT_EQ(analysis.averageCostMilli, 2400);
    ASSERT_EQ(analysis.costHistogram.size(), 3u);
    EXPECT_EQ(analysis.costHistogram.at(1), 2u);
    EXPECT_EQ(analysis.costHistogram.at(2), 1u);
    EXPECT_EQ(analysis.costHistogram.at(4), 2u);
    EXPECT_EQ(analysis.damage, 12);
    EXPECT_EQ(analysis.heal, 5);
    EXPECT_EQ(analysis.draw, 2);
    EXPECT_TRUE(analysis.missingCards.empty());
    EXPECT_FALSE(analysis.empty());
}

TEST(DeckAnalysis, SelfTargetedDamageIsNotEnemyDamage) {
    const auto project = makeProject();
    const core::Deck deck{"self", {{"sacrifice", 1}}};

    const auto analysis = balance::analyzeDeck(project, deck);

    EXPECT_EQ(analysis.totalCards, 1u);
    EXPECT_EQ(analysis.damage, 0);
    EXPECT_EQ(analysis.heal, 0);
    EXPECT_EQ(analysis.draw, 1);
    ASSERT_EQ(analysis.costHistogram.size(), 1u);
    EXPECT_EQ(analysis.costHistogram.at(0), 1u);
    EXPECT_EQ(analysis.averageCostMilli, 0);
}

TEST(DeckAnalysis, UnknownCardsAreReportedAndExcluded) {
    const auto project = makeProject();
    const core::Deck deck{"missing", {{"ghost", 3}, {"fireball", 1}}};

    const auto analysis = balance::analyzeDeck(project, deck);

    EXPECT_EQ(analysis.totalCards, 4u);
    EXPECT_EQ(analysis.resolvedCards, 1u);
    EXPECT_EQ(analysis.uniqueCards, 1u);
    EXPECT_EQ(analysis.minCost, 4);
    EXPECT_EQ(analysis.maxCost, 4);
    EXPECT_EQ(analysis.averageCostMilli, 4000);
    EXPECT_EQ(analysis.damage, 6);
    ASSERT_EQ(analysis.missingCards.size(), 1u);
    EXPECT_EQ(analysis.missingCards.front(), "ghost");
    ASSERT_EQ(analysis.costHistogram.size(), 1u);
    EXPECT_EQ(analysis.costHistogram.at(4), 1u);
}

TEST(DeckAnalysis, DuplicateEntriesAggregate) {
    const auto project = makeProject();
    const core::Deck deck{"duplicates", {{"fireball", 1}, {"fireball", 1}}};

    const auto analysis = balance::analyzeDeck(project, deck);

    EXPECT_EQ(analysis.totalCards, 2u);
    EXPECT_EQ(analysis.resolvedCards, 2u);
    EXPECT_EQ(analysis.uniqueCards, 1u);
    EXPECT_EQ(analysis.averageCostMilli, 4000);
    EXPECT_EQ(analysis.damage, 12);
    ASSERT_EQ(analysis.costHistogram.size(), 1u);
    EXPECT_EQ(analysis.costHistogram.at(4), 2u);
}

TEST(DeckAnalysis, EmptyDeckHasZeroStats) {
    const auto project = makeProject();
    const core::Deck deck{"empty", {}};

    const auto analysis = balance::analyzeDeck(project, deck);

    EXPECT_TRUE(analysis.empty());
    EXPECT_EQ(analysis.totalCards, 0u);
    EXPECT_EQ(analysis.resolvedCards, 0u);
    EXPECT_EQ(analysis.uniqueCards, 0u);
    EXPECT_EQ(analysis.minCost, 0);
    EXPECT_EQ(analysis.maxCost, 0);
    EXPECT_EQ(analysis.averageCostMilli, 0);
    EXPECT_TRUE(analysis.costHistogram.empty());
    EXPECT_TRUE(analysis.missingCards.empty());
}

TEST(DeckAnalysis, EffectTotalsStayInsideInt64) {
    const auto project = makeProject();
    const core::Deck deck{"large", {{"mega", core::kMaxDeckQuantity}}};

    const auto analysis = balance::analyzeDeck(project, deck);

    EXPECT_EQ(analysis.totalCards, core::kMaxDeckQuantity);
    EXPECT_EQ(analysis.damage, 100'000'000'000LL);
    EXPECT_EQ(analysis.averageCostMilli, 10000);
}

TEST(DeckAnalysis, JSONIsDeterministicAndMachineReadable) {
    const auto project = makeProject();
    const core::Deck deck{"main", {{"fireball", 2}, {"mend", 1}, {"insight", 2}}};

    const auto first = balance::analyzeDeck(project, deck).toJSON();
    const auto second = balance::analyzeDeck(project, deck).toJSON();

    EXPECT_EQ(first.dump(), second.dump());
    EXPECT_EQ(first.at("format_version").get<std::uint32_t>(), 2u);
    EXPECT_EQ(first.at("deck").get<std::string>(), "main");
    EXPECT_EQ(first.at("average_cost_milli").get<std::int64_t>(), 2400);
    EXPECT_EQ(first.at("cost_histogram").at("1").get<std::uint64_t>(), 2u);
    EXPECT_EQ(first.at("cost_histogram").at("4").get<std::uint64_t>(), 2u);
    EXPECT_TRUE(first.at("missing_cards").empty());
}

TEST(DeckAnalysis, CountsEntityCardsAndZoneEffects) {
    core::Project project;
    project.name = "balance-zones";
    project.version = "1.0.0";
    project.matchConfig = core::MatchConfig{2, 100};

    core::CardDefinition sentinel("sentinel", "Sentinel", 2, {});
    sentinel.kind = "entity";
    sentinel.health = 3;
    core::CardDefinition lash(
        "lash", "Lash", 1,
        {core::EffectRecord("damage", nlohmann::json{{"amount", 2}, {"target", "enemy_entity"}})});
    core::CardDefinition banish(
        "banish", "Banish", 2,
        {core::EffectRecord("exile", nlohmann::json{{"target", "enemy_entity"}})});
    core::CardDefinition forbid(
        "forbid", "Forbid", 1,
        {core::EffectRecord("discard", nlohmann::json{{"amount", 2}})});
    project.cards = {sentinel, lash, banish, forbid};
    const core::Deck deck{"zones", {{"sentinel", 2}, {"lash", 1}, {"banish", 1}, {"forbid", 1}}};

    const auto analysis = balance::analyzeDeck(project, deck);
    EXPECT_EQ(analysis.totalCards, 5u);
    EXPECT_EQ(analysis.entityCards, 2u);
    EXPECT_EQ(analysis.entityHealth, 6);
    EXPECT_EQ(analysis.entityDamage, 2);
    EXPECT_EQ(analysis.entityHeal, 0);
    EXPECT_EQ(analysis.destroy, 0);
    EXPECT_EQ(analysis.exile, 1);
    EXPECT_EQ(analysis.discard, 2);
    EXPECT_EQ(analysis.damage, 0);

    const auto json = analysis.toJSON();
    EXPECT_EQ(json.at("format_version").get<std::uint32_t>(), 2u);
    EXPECT_EQ(json.at("entity_cards").get<std::uint64_t>(), 2u);
    EXPECT_EQ(json.at("entity_health").get<std::int64_t>(), 6);
    EXPECT_EQ(json.at("entity_damage").get<std::int64_t>(), 2);
    EXPECT_EQ(json.at("exile").get<std::int64_t>(), 1);
    EXPECT_EQ(json.at("discard").get<std::int64_t>(), 2);
}


}  // namespace


TEST(DeckAnalysis, ConditionalEffectsAreCountedAsDeclaredPotential) {
    auto project = makeProject();
    project.cards.emplace_back(
        "finisher", "Finisher", 2,
        std::vector<core::EffectRecord>{core::EffectRecord(
            "condition",
            nlohmann::json{
                {"check", "enemy_hp_at_most"},
                {"value", 8},
                {"effects",
                 nlohmann::json::array(
                     {core::EffectRecord("damage", nlohmann::json{{"amount", 4}}).toJSON()})}})},
        core::CardVisual{}, "sorcery", "spell", 0,
        nlohmann::json{{"type", "life"}, {"amount", 2}});
    const core::Deck deck{"expr", {{"finisher", 2}}};
    const auto analysis = balance::analyzeDeck(project, deck);
    EXPECT_EQ(analysis.totalCards, 2u);
    EXPECT_EQ(analysis.damage, 8);
}

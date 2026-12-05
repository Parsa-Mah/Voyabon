// voyabon-core - engine state model + rules API tests.
#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "voyabon/hash.hpp"
#include "voyabon/rules.hpp"

namespace {

constexpr std::uint64_t kSeed = 0x21ef8bd61fe6ec8aULL;

voyabon::core::EngineState makeState(std::uint64_t tickCount) {
    return voyabon::core::EngineState(tickCount, kSeed, {}, {});
}

TEST(StateSerialization, ByteIdenticalAcrossRepeatedSerializations) {
    auto state = makeState(7);
    auto json1 = state.toJSON();
    auto json2 = state.toJSON();
    EXPECT_EQ(json1.dump(), json2.dump());
}

TEST(StateSerialization, JSONRoundTrip) {
    voyabon::core::Player player("player-1");
    player.hand.emplace_back(1, "fireball");

    voyabon::core::EngineState state(3, kSeed, {player},
                                     {voyabon::core::CardInstance(2, "fireball")});
    auto json = state.toJSON();
    auto restored = voyabon::core::EngineState::fromJSON(json);

    ASSERT_TRUE(restored.has_value());
    EXPECT_EQ(restored->tickCount, 3);
    EXPECT_EQ(restored->seedHash, kSeed);
    ASSERT_EQ(restored->players.size(), 1);
    EXPECT_EQ(restored->players[0].id, "player-1");
    ASSERT_EQ(restored->players[0].hand.size(), 1);
    EXPECT_EQ(restored->players[0].hand[0].cardId, "fireball");
    ASSERT_EQ(restored->board.size(), 1);
    EXPECT_EQ(restored->board[0].instanceId, 2);

    // Round-trip is byte-identical.
    EXPECT_EQ(restored->toJSON().dump(), json.dump());
}

TEST(RulesApi, AdvanceTicksMatchesSingleTickAdvances) {
    auto state = makeState(0);

    // One advance(N) call vs N single-tick applies.
    const std::uint64_t ticks = 5;
    auto bulk = voyabon::core::advance(state, ticks);
    ASSERT_TRUE(bulk.has_value());

    auto stepwise = state;
    for (std::uint64_t i = 0; i < ticks; ++i) {
        auto next = voyabon::core::applyAction(stepwise, voyabon::core::Action("advance", 1));
        ASSERT_TRUE(next.has_value());
        stepwise = *next;
    }

    EXPECT_EQ(bulk->tickCount, stepwise.tickCount);
    EXPECT_EQ(bulk->toJSON().dump(), stepwise.toJSON().dump());
}

TEST(RulesApi, GetLegalActionsPureAndDeterministic) {
    auto state = makeState(0);
    auto actions1 = voyabon::core::getLegalActions(state);
    auto actions2 = voyabon::core::getLegalActions(state);
    ASSERT_EQ(actions1.size(), actions2.size());
    ASSERT_EQ(actions1.size(), 1);
    EXPECT_EQ(actions1[0].type, "advance");
    EXPECT_EQ(actions1[0].ticks, 1);
}

TEST(RulesApi, UnknownActionRejected) {
    auto state = makeState(0);
    auto result = voyabon::core::applyAction(state, voyabon::core::Action("explode", 1));
    EXPECT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, "unknown-action");
}

TEST(RulesApi, SameSeedSameActionsByteIdenticalState) {
    // Same seed + same action list => byte-identical serialized state.
    auto stateA = makeState(0);
    auto stateB = makeState(0);

    auto nextA = voyabon::core::applyAction(stateA, voyabon::core::Action("advance", 1));
    auto nextB = voyabon::core::applyAction(stateB, voyabon::core::Action("advance", 1));
    ASSERT_TRUE(nextA.has_value());
    ASSERT_TRUE(nextB.has_value());

    EXPECT_EQ(nextA->toJSON().dump(), nextB->toJSON().dump());
}

TEST(RulesApi, InitialStateDeterministicFromProject) {
    // Same project -> byte-identical initial state (same seed derivation).
    voyabon::core::Project project;
    project.name = "TestGame";
    project.version = "0.1.0";
    project.matchConfig = {2, 100};
    project.cards.emplace_back("fireball", "Fireball", 2);
    project.decks.emplace_back("deck-1", std::vector<voyabon::core::Deck::Entry>{{"fireball", 4}});
    project.decks.emplace_back("deck-2", std::vector<voyabon::core::Deck::Entry>{{"fireball", 2}});

    auto stateA = voyabon::core::createInitialState(project);
    auto stateB = voyabon::core::createInitialState(project);

    EXPECT_EQ(stateA.toJSON().dump(), stateB.toJSON().dump());
    EXPECT_EQ(stateA.players.size(), 2u);
    EXPECT_EQ(stateA.players[0].id, "player-1");
    EXPECT_EQ(stateA.players[1].id, "player-2");
    EXPECT_EQ(stateA.tickCount, 0u);
    EXPECT_EQ(stateA.seedHash, stateB.seedHash);
}

TEST(RulesApi, InitialStateSeedMatchesCanonicalHash) {
    voyabon::core::Project project;
    project.name = "TestGame";
    project.version = "0.1.0";
    project.matchConfig = {2, 100};
    project.cards.emplace_back("fireball", "Fireball", 2);
    project.decks.emplace_back("deck-1", std::vector<voyabon::core::Deck::Entry>{{"fireball", 4}});

    auto canonical = voyabon::core::canonicalDeckString(project);
    auto expectedSeed = voyabon::core::fnv1a64(canonical);

    auto state = voyabon::core::createInitialState(project);
    EXPECT_EQ(state.seedHash, expectedSeed);
}

TEST(RulesApi, AdvanceZeroTicksIsStable) {
    auto state = makeState(4);
    auto next = voyabon::core::advance(state, 0);
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(next->tickCount, 4);
    EXPECT_EQ(next->toJSON().dump(), state.toJSON().dump());
}

}  // namespace

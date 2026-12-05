// voyabon-duel - CardForge duel game layer tests.
#include <gtest/gtest.h>

#include <limits>
#include <set>
#include <string>
#include <vector>

#include "voyabon/duel_config.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/rules.hpp"

namespace {

voyabon::core::CardDefinition fireball(std::int32_t amount = 6, std::int32_t cost = 4) {
    voyabon::core::EffectRecord effect("damage", nlohmann::json{{"amount", amount}});
    return voyabon::core::CardDefinition("fireball", "Fireball", cost, {effect});
}

/// A small two-player CardForge project: 8-card decks, 20 HP (config), 32 max ticks.
voyabon::core::Project makeProject(const voyabon::core::CardDefinition& card = fireball()) {
    voyabon::core::MatchConfig matchConfig{2, 32};
    voyabon::core::Deck deck1("deck-1", {{"fireball", 8}});
    voyabon::core::Deck deck2("deck-2", {{"fireball", 8}});
    return voyabon::core::Project("CardForge", "0.1.0", {card}, matchConfig, {deck1, deck2});
}

voyabon::duel::DuelConfig makeConfig(const std::vector<std::string>& deckIds = {"deck-1", "deck-2"}) {
    voyabon::duel::DuelConfig config;
    config.hp = 20;
    config.startingHand = 4;
    config.drawPerTurn = 1;
    config.deckIds = deckIds;
    return config;
}

TEST(DuelState, CreateDuelDealsStartingHandsAndDecks) {
    auto project = makeProject();
    auto config = makeConfig();

    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    EXPECT_EQ(state->tickCount, 0u);
    EXPECT_EQ(state->winner, -1);
    ASSERT_EQ(state->players.size(), 2u);

    for (std::int32_t i = 0; i < 2; ++i) {
        const auto& player = state->players[i];
        EXPECT_EQ(player.id, "player-" + std::to_string(i + 1));
        EXPECT_EQ(player.hp, 20);
        EXPECT_EQ(player.hand.size(), 4u);
        EXPECT_EQ(player.deck.size(), 4u);
        EXPECT_TRUE(player.played.empty());
        for (const auto& instance : player.hand) {
            EXPECT_EQ(instance.cardId, "fireball");
        }
    }

    // Instance ids are sequential starting from 1 across the whole match.
    std::set<std::uint32_t> ids;
    for (const auto& player : state->players) {
        for (const auto& instance : player.hand) ids.insert(instance.instanceId);
        for (const auto& instance : player.deck) ids.insert(instance.instanceId);
    }
    EXPECT_EQ(ids.size(), 16u);
    EXPECT_TRUE(ids.count(1));
    EXPECT_TRUE(ids.count(16));
}

TEST(DuelState, SeedHashMatchesCore) {
    auto project = makeProject();
    auto config = makeConfig();

    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    const std::uint64_t expected = voyabon::core::fnv1a64(
        voyabon::core::canonicalDeckString(project));
    EXPECT_EQ(state->seedHash, expected);
}

TEST(DuelRules, TurnOrderAlternatesAndTicksAdvance) {
    auto project = makeProject();
    auto config = makeConfig();
    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    // Player 1 plays a card.
    auto action = voyabon::duel::chooseAction(*state, project);
    ASSERT_EQ(action.type, voyabon::duel::DuelActionType::PlayCard);
    auto next = voyabon::duel::applyAction(*state, action, project);
    ASSERT_TRUE(next.has_value());

    EXPECT_EQ(next->tickCount, 1u);
    EXPECT_EQ(next->currentPlayer, 1);

    // Player 2 plays.
    auto action2 = voyabon::duel::chooseAction(*next, project);
    auto next2 = voyabon::duel::applyAction(*next, action2, project);
    ASSERT_TRUE(next2.has_value());

    EXPECT_EQ(next2->tickCount, 2u);
    EXPECT_EQ(next2->currentPlayer, 0);
}

TEST(DuelRules, DamageTargetsEnemyAndDepletesHP) {
    auto project = makeProject();
    auto config = makeConfig();
    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    auto action = voyabon::duel::chooseAction(*state, project);
    auto next = voyabon::duel::applyAction(*state, action, project);
    ASSERT_TRUE(next.has_value());

    // Player 1 dealt 6 damage to player 2 (Fireball, no self-damage).
    EXPECT_EQ(next->players[0].hp, 20);
    EXPECT_EQ(next->players[1].hp, 14);
}

TEST(DuelRules, EndOfMatchWhenEnemyReachesZeroHP) {
    auto project = makeProject(fireball(25, 4));  // one-shot kill card
    auto config = makeConfig();
    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    auto action = voyabon::duel::chooseAction(*state, project);
    auto next = voyabon::duel::applyAction(*state, action, project);
    ASSERT_TRUE(next.has_value());

    EXPECT_EQ(next->players[1].hp, 0);
    EXPECT_EQ(next->winner, 0);  // player 1 wins
}

TEST(DuelRules, EndTurnIsAvailableAndLegal) {
    voyabon::core::CardDefinition plain("plain", "Plain", 0, {});
    voyabon::core::MatchConfig matchConfig{2, 32};
    voyabon::core::Deck deck1("deck-1", {{"plain", 4}});
    voyabon::core::Deck deck2("deck-2", {{"plain", 4}});
    voyabon::core::Project project("CardForge", "0.1.0", {plain}, matchConfig, {deck1, deck2});

    auto config = makeConfig();
    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    auto legal = voyabon::duel::getLegalActions(*state);
    // 4 hand cards + end turn.
    EXPECT_EQ(legal.size(), 5u);
    EXPECT_EQ(legal.back().type, voyabon::duel::DuelActionType::EndTurn);
    EXPECT_EQ(legal.back().cardId, "");
}

TEST(DuelRun, DeterministicAcrossRepeatedRuns) {
    auto project = makeProject();
    auto config = makeConfig();

    auto summary1 = voyabon::duel::runDuel(project, config);
    auto summary2 = voyabon::duel::runDuel(project, config);

    ASSERT_TRUE(summary1.ok);
    ASSERT_TRUE(summary2.ok);
    EXPECT_EQ(summary1.state.tickCount, summary2.state.tickCount);
    EXPECT_EQ(summary1.winner, summary2.winner);
    EXPECT_EQ(summary1.reason, summary2.reason);
    EXPECT_EQ(summary1.toJSON().dump(), summary2.toJSON().dump());
}

TEST(DuelRun, MatchEndsWithAWinner) {
    auto project = makeProject();
    auto config = makeConfig();

    auto summary = voyabon::duel::runDuel(project, config);
    ASSERT_TRUE(summary.ok);

    // With 20 HP each and 6 damage Fireballs, the match resolves in a few turns.
    EXPECT_EQ(summary.reason, "eliminated");
    EXPECT_TRUE(summary.winner == "player-1" || summary.winner == "player-2");
    EXPECT_GT(summary.replay.size(), 0u);

    // The final HP of the winner is above 0; the loser's HP is 0.
    EXPECT_EQ(summary.state.players[summary.state.winner].hp > 0, true);
    EXPECT_GT(summary.state.players[summary.state.winner].hp, 0);
    EXPECT_EQ(summary.state.players[1 - summary.state.winner].hp, 0);
}

TEST(DuelRun, TickCapProducesTimeoutReason) {
    auto project = makeProject();
    project.matchConfig.maxTicks = 3;
    auto config = makeConfig();

    auto summary = voyabon::duel::runDuel(project, config);
    ASSERT_TRUE(summary.ok);

    EXPECT_EQ(summary.reason, "max_ticks");
    EXPECT_EQ(summary.winner, "timeout");
    EXPECT_EQ(summary.state.tickCount, 3u);
}

TEST(DuelRun, DeckExhaustionLeavesMatchContinue) {
    // P1's deck (2 fireballs) runs out in the first two turns; P2 keeps playing.
    // The match is NOT cut short: P2 draws and plays, until the tick cap.
    voyabon::core::MatchConfig matchConfig{2, 20};
    voyabon::core::Deck deck1("deck-1", {{"fireball", 2}});
    voyabon::core::Deck deck2("deck-2", {{"fireball", 8}});
    voyabon::core::Project project("CardForge", "0.1.0", {fireball()}, matchConfig, {deck1, deck2});

    auto config = makeConfig();
    config.hp = 100;
    config.startingHand = 2;
    config.drawPerTurn = 1;

    auto summary = voyabon::duel::runDuel(project, config);
    ASSERT_TRUE(summary.ok);

    // P2 (8 fireballs) also exhausts its deck by tick 16, which ends the match
    // with a stalemate before the 20-tick cap is reached. Neither player reaches
    // 0 HP (100 HP each, 6 damage per play), so this must not be "eliminated".
    EXPECT_EQ(summary.reason, "stalemate");
    EXPECT_EQ(summary.winner, "timeout");
    EXPECT_LT(summary.state.tickCount, 20u);

    // Player 1's deck ran out: they only played the two initial cards.
    EXPECT_EQ(summary.state.players[0].played.size(), 2u);
    // Player 2 kept playing (and drawing) after player 1 was exhausted.
    EXPECT_GT(summary.state.players[1].played.size(), 2u);
}

TEST(DuelRules, MatchContinuesAfterBothDecksAreEmpty) {
    // Both decks are exhausted; the match still ends cleanly with the tick cap
    // (both players end turn). Nothing crashes and no winner is declared.
    voyabon::core::CardDefinition plain("plain", "Plain", 0, {});
    voyabon::core::MatchConfig matchConfig{2, 20};
    voyabon::core::Deck deck1("deck-1", {{"plain", 2}});
    voyabon::core::Deck deck2("deck-2", {{"plain", 2}});
    voyabon::core::Project project("CardForge", "0.1.0", {plain}, matchConfig, {deck1, deck2});

    auto config = makeConfig();
    config.startingHand = 2;
    config.drawPerTurn = 1;

    auto summary = voyabon::duel::runDuel(project, config);
    ASSERT_TRUE(summary.ok);

    // Players play their starting hands, draw, play the remaining cards; both
    // decks exhaust. The match ends with stalemate (nothing left to play).
    EXPECT_EQ(summary.reason, "stalemate");
    EXPECT_EQ(summary.winner, "timeout");
}

TEST(DuelRules, WinnerIsNeverTheLosingPlayer) {
    // With one-shot kill cards, player 1 wins on tick 1 deterministically.
    auto project = makeProject(fireball(25, 4));
    auto config = makeConfig();

    auto summary = voyabon::duel::runDuel(project, config);
    ASSERT_TRUE(summary.ok);
    EXPECT_EQ(summary.reason, "eliminated");
    EXPECT_EQ(summary.winner, "player-1");
    EXPECT_EQ(summary.state.players[0].hp, 20);
    EXPECT_EQ(summary.state.players[1].hp, 0);
}

TEST(DuelConfigLoader, LoadsValidDuelConfig) {
    auto project = makeProject();

    nlohmann::json json = {
        {"hp", 20},
        {"starting_hand", 4},
        {"draw_per_turn", 1},
        {"deck_ids", nlohmann::json::array({"deck-1", "deck-2"})},
    };
    auto loaded = voyabon::duel::DuelConfig::fromJSON(json);

    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(loaded->hp, 20u);
    EXPECT_EQ(loaded->startingHand, 4u);
    EXPECT_EQ(loaded->drawPerTurn, 1u);
    EXPECT_EQ(loaded->deckIds, std::vector<std::string>({"deck-1", "deck-2"}));
}

TEST(DuelConfigLoader, RejectsMalformedFields) {
    nlohmann::json missing = {{"hp", 20}};
    auto loaded2 = voyabon::duel::DuelConfig::fromJSON(missing);
    EXPECT_FALSE(loaded2.has_value());

    nlohmann::json badHp = {{"hp", 0}, {"starting_hand", 4}, {"draw_per_turn", 1},
                            {"deck_ids", nlohmann::json::array({"deck-1", "deck-2"})}};
    auto loaded3 = voyabon::duel::DuelConfig::fromJSON(badHp);
    EXPECT_FALSE(loaded3.has_value());

    nlohmann::json badDecks = {{"hp", 20}, {"starting_hand", 4}, {"draw_per_turn", 1},
                               {"deck_ids", nlohmann::json::array({"deck-1"})}};
    auto loaded4 = voyabon::duel::DuelConfig::fromJSON(badDecks);
    EXPECT_TRUE(loaded4.has_value());  // fromJSON checks shape only; count checks later
}

TEST(DuelConfigLoader, RejectsUnknownEffectTypes) {
    // The duel layer rejects cards whose effects it cannot interpret.
    auto project = makeProject();
    voyabon::core::EffectRecord healEffect("heal", nlohmann::json{{"amount", 5}});
    voyabon::core::CardDefinition card("heal", "Heal", 1, {healEffect});
    project.cards = {card};
    voyabon::core::Deck deck("deck-1", {{"heal", 4}});
    voyabon::core::Deck deck2("deck-2", {{"heal", 4}});
    project.decks = {deck, deck2};

    auto duelConfig = makeConfig();
    duelConfig.deckIds = {"deck-1", "deck-2"};

    // The full validation path rejects the unknown effect type.
    auto errors = voyabon::duel::validateDuelConfig(project, duelConfig);
    EXPECT_GT(errors.size(), 0u);
    EXPECT_EQ(errors.front().code, "unknown-effect-type");
}

TEST(DuelConfigLoader, RejectsMismatchedDeckCount) {
    auto project = makeProject();

    nlohmann::json json = {
        {"hp", 20},
        {"starting_hand", 4},
        {"draw_per_turn", 1},
        {"deck_ids", nlohmann::json::array({"deck-1"})},
    };
    auto config = voyabon::duel::DuelConfig::fromJSON(json);
    ASSERT_TRUE(config.has_value());

    auto errors = voyabon::duel::validateDuelConfig(project, *config);
    EXPECT_GT(errors.size(), 0u);
    EXPECT_EQ(errors.front().code, "invalid-type");
}

// --- Hardening: bounds and checked damage (D-02 / D-03) ----------------------

TEST(DuelConfigLoader, RejectsHpAboveBound) {
    nlohmann::json base = {
        {"starting_hand", 4},
        {"draw_per_turn", 1},
        {"deck_ids", nlohmann::json::array({"deck-1", "deck-2"})},
    };

    auto huge = base;
    huge["hp"] = std::numeric_limits<std::int64_t>::max();
    EXPECT_FALSE(voyabon::duel::DuelConfig::fromJSON(huge).has_value());

    auto over = base;
    over["hp"] = voyabon::duel::kMaxHp + 1u;
    EXPECT_FALSE(voyabon::duel::DuelConfig::fromJSON(over).has_value());

    auto boundary = base;
    boundary["hp"] = voyabon::duel::kMaxHp;
    auto loaded = voyabon::duel::DuelConfig::fromJSON(boundary);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(loaded->hp, voyabon::duel::kMaxHp);
}

TEST(DuelConfigLoader, RejectsStartingHandAndDrawAboveBound) {
    nlohmann::json base = {
        {"hp", 20},
        {"starting_hand", 4},
        {"draw_per_turn", 1},
        {"deck_ids", nlohmann::json::array({"deck-1", "deck-2"})},
    };

    auto badHand = base;
    badHand["starting_hand"] = voyabon::duel::kMaxStartingHand + 1u;
    EXPECT_FALSE(voyabon::duel::DuelConfig::fromJSON(badHand).has_value());

    auto badDraw = base;
    badDraw["draw_per_turn"] = voyabon::duel::kMaxDrawPerTurn + 1u;
    EXPECT_FALSE(voyabon::duel::DuelConfig::fromJSON(badDraw).has_value());
}

TEST(DuelState, CreateDuelRejectsOutOfRangeConfig) {
    auto project = makeProject();
    auto config = makeConfig();
    config.hp = voyabon::duel::kMaxHp + 1u;

    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_FALSE(state.has_value());
    EXPECT_EQ(state.error().code, "out-of-range");
}

TEST(DuelRules, MultiEffectDamageResolvesWithoutOverflow) {
    voyabon::core::EffectRecord first("damage", nlohmann::json{{"amount", 3}});
    voyabon::core::EffectRecord second("damage", nlohmann::json{{"amount", 4}});
    voyabon::core::CardDefinition multi("fireball", "Fireball", 1, {first, second});
    auto project = makeProject(multi);
    auto config = makeConfig();

    EXPECT_EQ(voyabon::duel::damageDealtByCard(project, "fireball"), 7);

    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());
    auto action = voyabon::duel::chooseAction(*state, project);
    auto next = voyabon::duel::applyAction(*state, action, project);
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(next->players[1].hp, 20 - 7);
}

TEST(DuelConfigLoader, RejectsSingleDamageAboveBound) {
    voyabon::core::EffectRecord huge("damage",
                                     nlohmann::json{{"amount", voyabon::duel::kMaxDamage + 1}});
    voyabon::core::CardDefinition card("fireball", "Fireball", 1, {huge});
    auto project = makeProject(card);
    auto config = makeConfig();

    auto errors = voyabon::duel::validateDuelConfig(project, config);
    ASSERT_FALSE(errors.empty());
    EXPECT_EQ(errors.front().code, "invalid-type");
}

TEST(DuelConfigLoader, RejectsDamageSumAboveBound) {
    const std::int64_t half = voyabon::duel::kMaxDamage / 2 + 1;
    voyabon::core::EffectRecord first("damage", nlohmann::json{{"amount", half}});
    voyabon::core::EffectRecord second("damage", nlohmann::json{{"amount", half}});
    voyabon::core::CardDefinition card("fireball", "Fireball", 1, {first, second});
    auto project = makeProject(card);
    auto config = makeConfig();

    auto errors = voyabon::duel::validateDuelConfig(project, config);
    bool sawRangeError = false;
    for (const auto& error : errors) {
        if (error.code == "out-of-range") sawRangeError = true;
    }
    EXPECT_TRUE(sawRangeError);
}

TEST(DuelRules, ApplyActionRejectsDamageSumAboveBound) {
    // Defense in depth: even an unvalidated project cannot overflow the sum.
    const std::int64_t half = voyabon::duel::kMaxDamage / 2 + 1;
    voyabon::core::EffectRecord first("damage", nlohmann::json{{"amount", half}});
    voyabon::core::EffectRecord second("damage", nlohmann::json{{"amount", half}});
    voyabon::core::CardDefinition card("fireball", "Fireball", 1, {first, second});
    auto project = makeProject(card);
    auto config = makeConfig();

    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());
    auto action = voyabon::duel::chooseAction(*state, project);
    auto next = voyabon::duel::applyAction(*state, action, project);
    ASSERT_FALSE(next.has_value());
    EXPECT_EQ(next.error().code, "out-of-range");
}

}  // namespace

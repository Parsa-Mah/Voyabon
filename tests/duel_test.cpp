// voyabon-duel - CardForge duel game layer tests.
#include <gtest/gtest.h>

#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "voyabon/duel_config.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/effects.hpp"
#include "voyabon/formats.hpp"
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

voyabon::duel::DuelConfig makeConfig(const std::vector<std::string>& deckIds = {"deck-1",
                                                                                "deck-2"}) {
    voyabon::duel::DuelConfig config;
    config.hp = 20;
    config.startingHand = 4;
    config.drawPerTurn = 1;
    // Mana-neutral default for the legacy duel tests: enough mana for the
    // cost-4 Fireball every turn, with no ramp (the old "cost is a tie-break"
    // behavior). Mana-specific tests below build their own config.
    config.startingMana = 4;
    config.manaPerTurn = 0;
    config.manaCap = 4;
    config.deckIds = deckIds;
    return config;
}

/// A two-card project for mana tests: cheap Spark (1 mana, 2 damage) followed
/// by Fireball (4 mana, 6 damage). Deck order fixes the dealt hand.
voyabon::core::Project makeManaProject() {
    voyabon::core::EffectRecord sparkEffect("damage", nlohmann::json{{"amount", 2}});
    voyabon::core::CardDefinition spark("spark", "Spark", 1, {sparkEffect});
    voyabon::core::EffectRecord fireEffect("damage", nlohmann::json{{"amount", 6}});
    voyabon::core::CardDefinition fire("fireball", "Fireball", 4, {fireEffect});
    voyabon::core::MatchConfig matchConfig{2, 64};
    voyabon::core::Deck deck1("deck-1", {{"spark", 1}, {"fireball", 1}});
    voyabon::core::Deck deck2("deck-2", {{"spark", 1}, {"fireball", 1}});
    return voyabon::core::Project("CardForge", "0.1.0", {spark, fire}, matchConfig, {deck1, deck2});
}

/// Mana config: player 1 opens with 1 mana, +1 per turn, capped at 10.
voyabon::duel::DuelConfig makeManaConfig() {
    voyabon::duel::DuelConfig config;
    config.hp = 20;
    config.startingHand = 2;
    config.drawPerTurn = 0;
    config.startingMana = 1;
    config.manaPerTurn = 1;
    config.manaCap = 10;
    config.deckIds = {"deck-1", "deck-2"};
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
        for (const auto& instance : player.hand)
            ids.insert(instance.instanceId);
        for (const auto& instance : player.deck)
            ids.insert(instance.instanceId);
    }
    EXPECT_EQ(ids.size(), 16u);
    EXPECT_TRUE(ids.count(1));
    EXPECT_TRUE(ids.count(16));

    // Player 1's first turn has begun (mana ramped and refilled); player 2
    // has not started a turn yet.
    EXPECT_EQ(state->players[0].mana, 4u);
    EXPECT_EQ(state->players[0].maxMana, 4u);
    EXPECT_EQ(state->players[0].turnsTaken, 1u);
    EXPECT_EQ(state->players[1].mana, 0u);
    EXPECT_EQ(state->players[1].maxMana, 0u);
    EXPECT_EQ(state->players[1].turnsTaken, 0u);
}

TEST(DuelState, SeedHashMatchesCore) {
    auto project = makeProject();
    auto config = makeConfig();

    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    const std::uint64_t expected =
        voyabon::core::fnv1a64(voyabon::core::canonicalDeckString(project));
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

    auto legal = voyabon::duel::getLegalActions(*state, project);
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
    // A card the policy will play (draw 1) lets both players cycle through
    // their decks and hands; the match then ends cleanly as a stalemate.
    // Zero-impact cards are now deliberately not played (EV-40 policy).
    voyabon::core::CardDefinition plain(
        "plain", "Plain", 0, {voyabon::core::EffectRecord("draw", nlohmann::json{{"amount", 1}})});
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

// --- Mana economy (Phase 2 / EV-38) -----------------------------------------

TEST(ManaEconomy, CreateDuelStartsWithRampedMana) {
    auto project = makeManaProject();
    auto config = makeManaConfig();

    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    EXPECT_EQ(state->startingMana, 1u);
    EXPECT_EQ(state->manaPerTurn, 1u);
    EXPECT_EQ(state->manaCap, 10u);

    EXPECT_EQ(state->players[0].turnsTaken, 1u);
    EXPECT_EQ(state->players[0].maxMana, 1u);
    EXPECT_EQ(state->players[0].mana, 1u);
    EXPECT_EQ(state->players[1].turnsTaken, 0u);
    EXPECT_EQ(state->players[1].maxMana, 0u);
    EXPECT_EQ(state->players[1].mana, 0u);
}

TEST(ManaEconomy, LegalActionsOnlyIncludeAffordableCards) {
    auto project = makeManaProject();
    auto config = makeManaConfig();  // 1 mana: Spark (1) affordable, Fireball (4) not

    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());
    ASSERT_EQ(state->players[0].hand.size(), 2u);

    auto legal = voyabon::duel::getLegalActions(*state, project);
    ASSERT_EQ(legal.size(), 2u);  // Spark + end turn
    EXPECT_EQ(legal.back().type, voyabon::duel::DuelActionType::EndTurn);
    for (const auto& action : legal) {
        if (action.type == voyabon::duel::DuelActionType::PlayCard) {
            EXPECT_EQ(action.cardId, "spark");
        }
    }
}

TEST(ManaEconomy, ApplyActionRejectsUnaffordablePlay) {
    auto project = makeProject();    // Fireball costs 4
    auto config = makeManaConfig();  // 1 mana
    config.startingHand = 2;

    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    voyabon::duel::DuelAction play;
    play.type = voyabon::duel::DuelActionType::PlayCard;
    play.cardId = "fireball";
    play.instanceId = state->players[0].hand.front().instanceId;

    auto next = voyabon::duel::applyAction(*state, play, project);
    ASSERT_FALSE(next.has_value());
    EXPECT_EQ(next.error().code, "insufficient-mana");
}

TEST(ManaEconomy, PlayingACardSpendsMana) {
    auto project = makeManaProject();
    auto config = makeManaConfig();

    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    voyabon::duel::DuelAction play;
    play.type = voyabon::duel::DuelActionType::PlayCard;
    play.cardId = "spark";
    play.instanceId = state->players[0].hand.front().instanceId;

    auto next = voyabon::duel::applyAction(*state, play, project);
    ASSERT_TRUE(next.has_value());

    // The actor spent Spark's 1 mana; their pool does not refill until their
    // own next turn begins.
    EXPECT_EQ(next->players[0].mana, 0u);
    EXPECT_EQ(next->players[0].maxMana, 1u);
    // The new current player's first turn has begun: 1 mana.
    EXPECT_EQ(next->players[1].mana, 1u);
}

TEST(ManaEconomy, TurnStartRefillsAndRampsMana) {
    auto project = makeManaProject();
    auto config = makeManaConfig();
    config.startingHand = 0;  // no cards needed; end turns only

    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    auto endTurn = voyabon::duel::DuelAction{};  // EndTurn by default
    auto first = voyabon::duel::applyAction(*state, endTurn, project);
    ASSERT_TRUE(first.has_value());
    // Player 2's first turn: 1 mana.
    EXPECT_EQ(first->players[1].turnsTaken, 1u);
    EXPECT_EQ(first->players[1].mana, 1u);

    auto second = voyabon::duel::applyAction(*first, endTurn, project);
    ASSERT_TRUE(second.has_value());
    // Player 1's second turn: ceiling grew to 2 and the pool refilled.
    EXPECT_EQ(second->players[0].turnsTaken, 2u);
    EXPECT_EQ(second->players[0].maxMana, 2u);
    EXPECT_EQ(second->players[0].mana, 2u);
}

TEST(ManaEconomy, ManaCapIsEnforced) {
    auto project = makeManaProject();
    auto config = makeManaConfig();
    config.startingHand = 0;
    config.manaCap = 3;

    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    auto endTurn = voyabon::duel::DuelAction{};
    for (int i = 0; i < 12; ++i) {
        auto next = voyabon::duel::applyAction(*state, endTurn, project);
        ASSERT_TRUE(next.has_value());
        state = *next;
        for (const auto& player : state->players) {
            EXPECT_LE(player.maxMana, 3u);
            EXPECT_LE(player.mana, 3u);
        }
    }
    // Both players are at the cap after enough turns.
    EXPECT_EQ(state->players[0].maxMana, 3u);
    EXPECT_EQ(state->players[1].maxMana, 3u);
}

TEST(ManaEconomy, PolicyPrefersHighestDamageAffordable) {
    auto project = makeManaProject();
    auto config = makeManaConfig();
    config.startingMana = 4;
    config.manaPerTurn = 0;
    config.manaCap = 4;  // both Spark (2) and Fireball (6) are affordable

    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    auto action = voyabon::duel::chooseAction(*state, project);
    EXPECT_EQ(action.type, voyabon::duel::DuelActionType::PlayCard);
    EXPECT_EQ(action.cardId, "fireball");
}

TEST(ManaEconomy, PolicyEndsTurnWhenNothingIsAffordable) {
    auto project = makeProject();    // Fireball only, cost 4
    auto config = makeManaConfig();  // 1 mana

    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    auto action = voyabon::duel::chooseAction(*state, project);
    EXPECT_EQ(action.type, voyabon::duel::DuelActionType::EndTurn);
}

TEST(ManaEconomy, MatchCompletesUnderManaRules) {
    auto project = makeManaProject();
    auto config = makeManaConfig();
    config.startingHand = 2;
    config.hp = 8;  // Spark (2) + Fireball (6) is lethal by turn 4

    auto summary = voyabon::duel::runDuel(project, config);
    ASSERT_TRUE(summary.ok);
    EXPECT_EQ(summary.reason, "eliminated");
    // No play in the replay could have been unaffordable: applyAction would
    // have returned an error and runDuel would have failed.
    EXPECT_GT(summary.replay.size(), 0u);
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
    // Mana fields are optional and default to 1 / 1 / 10.
    EXPECT_EQ(loaded->startingMana, 1u);
    EXPECT_EQ(loaded->manaPerTurn, 1u);
    EXPECT_EQ(loaded->manaCap, 10u);
    EXPECT_EQ(loaded->deckIds, std::vector<std::string>({"deck-1", "deck-2"}));
}

TEST(DuelConfigLoader, ParsesExplicitManaFields) {
    nlohmann::json json = {
        {"hp", 20},
        {"starting_hand", 4},
        {"draw_per_turn", 1},
        {"starting_mana", 3},
        {"mana_per_turn", 2},
        {"mana_cap", 12},
        {"deck_ids", nlohmann::json::array({"deck-1", "deck-2"})},
    };
    auto loaded = voyabon::duel::DuelConfig::fromJSON(json);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(loaded->startingMana, 3u);
    EXPECT_EQ(loaded->manaPerTurn, 2u);
    EXPECT_EQ(loaded->manaCap, 12u);

    auto jsonOut = loaded->toJSON();
    EXPECT_EQ(jsonOut.at("starting_mana").get<std::uint32_t>(), 3u);
    EXPECT_EQ(jsonOut.at("mana_per_turn").get<std::uint32_t>(), 2u);
    EXPECT_EQ(jsonOut.at("mana_cap").get<std::uint32_t>(), 12u);
}

TEST(DuelConfigLoader, RejectsOutOfRangeManaFields) {
    nlohmann::json base = {
        {"hp", 20},
        {"starting_hand", 4},
        {"draw_per_turn", 1},
        {"deck_ids", nlohmann::json::array({"deck-1", "deck-2"})},
    };

    auto negativeStart = base;
    negativeStart["starting_mana"] = -1;
    EXPECT_FALSE(voyabon::duel::DuelConfig::fromJSON(negativeStart).has_value());

    auto zeroCap = base;
    zeroCap["mana_cap"] = 0;
    EXPECT_FALSE(voyabon::duel::DuelConfig::fromJSON(zeroCap).has_value());

    auto huge = base;
    huge["mana_per_turn"] = voyabon::duel::kMaxMana + 1u;
    EXPECT_FALSE(voyabon::duel::DuelConfig::fromJSON(huge).has_value());

    auto boundary = base;
    boundary["starting_mana"] = voyabon::duel::kMaxMana;
    boundary["mana_per_turn"] = 0;
    boundary["mana_cap"] = voyabon::duel::kMaxMana;
    auto loaded = voyabon::duel::DuelConfig::fromJSON(boundary);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(loaded->manaCap, voyabon::duel::kMaxMana);
}

TEST(DuelConfigLoader, RejectsMalformedFields) {
    nlohmann::json missing = {{"hp", 20}};
    auto loaded2 = voyabon::duel::DuelConfig::fromJSON(missing);
    EXPECT_FALSE(loaded2.has_value());

    nlohmann::json badHp = {{"hp", 0},
                            {"starting_hand", 4},
                            {"draw_per_turn", 1},
                            {"deck_ids", nlohmann::json::array({"deck-1", "deck-2"})}};
    auto loaded3 = voyabon::duel::DuelConfig::fromJSON(badHp);
    EXPECT_FALSE(loaded3.has_value());

    nlohmann::json badDecks = {{"hp", 20},
                               {"starting_hand", 4},
                               {"draw_per_turn", 1},
                               {"deck_ids", nlohmann::json::array({"deck-1"})}};
    auto loaded4 = voyabon::duel::DuelConfig::fromJSON(badDecks);
    EXPECT_TRUE(loaded4.has_value());  // fromJSON checks shape only; count checks later
}

TEST(DuelConfigLoader, RejectsUnknownEffectTypes) {
    // The duel layer rejects cards whose effects it cannot interpret.
    auto project = makeProject();
    voyabon::core::EffectRecord freezeEffect("freeze", nlohmann::json{{"amount", 5}});
    voyabon::core::CardDefinition card("freeze", "Freeze", 1, {freezeEffect});
    project.cards = {card};
    voyabon::core::Deck deck("deck-1", {{"freeze", 4}});
    voyabon::core::Deck deck2("deck-2", {{"freeze", 4}});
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
    // Play directly: chooseAction() refuses an invalid card (score 0), so the
    // defense-in-depth path is applyAction itself.
    voyabon::duel::DuelAction action;
    action.type = voyabon::duel::DuelActionType::PlayCard;
    action.cardId = "fireball";
    action.instanceId = state->players[0].hand.front().instanceId;
    auto next = voyabon::duel::applyAction(*state, action, project);
    ASSERT_FALSE(next.has_value());
    EXPECT_EQ(next.error().code, "out-of-range");
}

// --- Effect system: heal, draw, targeting (Phase 2 / EV-40) ------------------

namespace {

voyabon::core::EffectRecord makeEffect(const std::string& type, std::int32_t amount,
                                       const std::string& target = "") {
    nlohmann::json payload{{"amount", amount}};
    if (!target.empty()) payload["target"] = target;
    return voyabon::core::EffectRecord(type, std::move(payload));
}

/// Two-card project: player 1 draws from deck-1, player 2 from deck-2.
/// Matches are short (ticks cap at 64) so scripted tests never spin.
voyabon::core::Project makeDuoProject(const voyabon::core::CardDefinition& card1,
                                      const voyabon::core::CardDefinition& card2,
                                      std::uint32_t quantity = 8) {
    voyabon::core::MatchConfig matchConfig{2, 64};
    voyabon::core::Deck deck1("deck-1", {{card1.id, quantity}});
    voyabon::core::Deck deck2("deck-2", {{card2.id, quantity}});
    return voyabon::core::Project("CardForge", "0.1.0", {card1, card2}, matchConfig,
                                  {deck1, deck2});
}

voyabon::duel::DuelConfig makeEffectConfig(std::uint32_t hp = 20) {
    voyabon::duel::DuelConfig config;
    config.hp = hp;
    config.startingHand = 1;
    config.drawPerTurn = 0;
    config.startingMana = 0;
    config.manaPerTurn = 0;
    config.manaCap = 1;
    config.deckIds = {"deck-1", "deck-2"};
    return config;
}

voyabon::duel::DuelAction playFirstInHand(const voyabon::duel::DuelState& state) {
    voyabon::duel::DuelAction action;
    action.type = voyabon::duel::DuelActionType::PlayCard;
    action.cardId = state.players[0].hand.front().cardId;
    action.instanceId = state.players[0].hand.front().instanceId;
    return action;
}

}  // namespace

TEST(Effects, LegacyDamagePayloadDefaultsToEnemy) {
    const auto card = fireball();  // { "amount": 6 } with no target
    auto project = makeProject(card);
    EXPECT_EQ(voyabon::duel::damageDealtByCard(project, "fireball"), 6);

    const auto summary = voyabon::duel::cardEffectSummary(project, "fireball");
    EXPECT_EQ(summary.damage, 6);
    EXPECT_EQ(summary.heal, 0);
    EXPECT_EQ(summary.draw, 0);
}

TEST(Effects, HealCapsAtMaxHp) {
    voyabon::core::CardDefinition mend("mend", "Mend", 0, {makeEffect("heal", 5, "self")});
    voyabon::core::CardDefinition spark("spark", "Spark", 0, {makeEffect("damage", 2)});
    auto project = makeDuoProject(mend, spark);
    auto config = makeEffectConfig();
    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());
    ASSERT_EQ(state->players[0].hp, 20);
    ASSERT_EQ(state->players[0].maxMana, 0u);  // cost 0, so playable anyway

    // A heal at full HP never overheals the match's HP ceiling.
    auto next = voyabon::duel::applyAction(*state, playFirstInHand(*state), project);
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(next->players[0].hp, 20);
}

TEST(Effects, HealRestoresMissingHpAndEffectsApplyInSourceOrder) {
    // 5 self-damage then 4 self-heal, in source order: 20 -> 15 -> 19.
    voyabon::core::CardDefinition ritual(
        "ritual", "Ritual", 0, {makeEffect("damage", 5, "self"), makeEffect("heal", 4, "self")});
    voyabon::core::CardDefinition spark("spark", "Spark", 0, {makeEffect("damage", 2)});
    auto project = makeDuoProject(ritual, spark);
    auto config = makeEffectConfig();
    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    auto next = voyabon::duel::applyAction(*state, playFirstInHand(*state), project);
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(next->players[0].hp, 19);
    EXPECT_EQ(next->players[1].hp, 20);
}

TEST(Effects, DrawEffectPullsFromTheTargetDeck) {
    voyabon::core::CardDefinition insight("insight", "Insight", 0, {makeEffect("draw", 3, "self")});
    voyabon::core::CardDefinition spark("spark", "Spark", 0, {makeEffect("damage", 2)});
    auto project = makeDuoProject(insight, spark);
    auto config = makeEffectConfig();
    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());
    ASSERT_EQ(state->players[0].hand.size(), 1u);
    ASSERT_EQ(state->players[0].deck.size(), 7u);

    auto next = voyabon::duel::applyAction(*state, playFirstInHand(*state), project);
    ASSERT_TRUE(next.has_value());
    // Played card leaves hand, three are drawn, drawPerTurn is 0.
    EXPECT_EQ(next->players[0].hand.size(), 3u);
    EXPECT_EQ(next->players[0].deck.size(), 4u);
}

TEST(Effects, DrawCanTargetTheEnemy) {
    voyabon::core::CardDefinition gift("gift", "Gift", 0, {makeEffect("draw", 2, "enemy")});
    voyabon::core::CardDefinition spark("spark", "Spark", 0, {makeEffect("damage", 2)});
    auto project = makeDuoProject(gift, spark);
    auto config = makeEffectConfig();
    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());
    ASSERT_EQ(state->players[1].hand.size(), 1u);

    auto next = voyabon::duel::applyAction(*state, playFirstInHand(*state), project);
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(next->players[0].hand.size(), 0u);
    EXPECT_EQ(next->players[1].hand.size(), 3u);
}

TEST(Effects, SelfDamageCanLoseTheMatch) {
    voyabon::core::CardDefinition recoil("recoil", "Recoil", 0, {makeEffect("damage", 30, "self")});
    voyabon::core::CardDefinition spark("spark", "Spark", 0, {makeEffect("damage", 2)});
    auto project = makeDuoProject(recoil, spark);
    auto config = makeEffectConfig();
    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    auto next = voyabon::duel::applyAction(*state, playFirstInHand(*state), project);
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(next->players[0].hp, 0);
    EXPECT_EQ(next->winner, 1);  // the self-destructing player loses
}

TEST(Effects, DamageDealtByCardCountsOnlyEnemyTargets) {
    voyabon::core::CardDefinition mixed(
        "mixed", "Mixed", 0, {makeEffect("damage", 4, "enemy"), makeEffect("damage", 3, "self")});
    auto project = makeDuoProject(mixed, fireball());
    EXPECT_EQ(voyabon::duel::damageDealtByCard(project, "mixed"), 4);
    EXPECT_EQ(voyabon::duel::cardEffectSummary(project, "mixed").damage, 4);
}

TEST(Effects, PolicyPlaysADrawCardInsteadOfEndingTurn) {
    voyabon::core::CardDefinition insight("insight", "Insight", 0, {makeEffect("draw", 1, "self")});
    voyabon::core::CardDefinition spark("spark", "Spark", 0, {makeEffect("damage", 2)});
    auto project = makeDuoProject(insight, spark);
    auto config = makeEffectConfig();
    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    auto action = voyabon::duel::chooseAction(*state, project);
    EXPECT_EQ(action.type, voyabon::duel::DuelActionType::PlayCard);
    EXPECT_EQ(action.cardId, "insight");
}

TEST(Effects, PolicySkipsAWastedHealAtFullHp) {
    voyabon::core::CardDefinition mend("mend", "Mend", 0, {makeEffect("heal", 5, "self")});
    voyabon::core::CardDefinition spark("spark", "Spark", 0, {makeEffect("damage", 2)});
    auto project = makeDuoProject(mend, spark);
    auto config = makeEffectConfig();
    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    auto action = voyabon::duel::chooseAction(*state, project);
    EXPECT_EQ(action.type, voyabon::duel::DuelActionType::EndTurn);
}

TEST(Effects, ReplayEntriesCarryHealAndDrawTotals) {
    voyabon::core::CardDefinition siphon("siphon", "Siphon", 0,
                                         {makeEffect("damage", 3, "enemy"),
                                          makeEffect("heal", 4, "self"),
                                          makeEffect("draw", 1, "self")});
    auto project = makeDuoProject(siphon, siphon);
    auto config = makeEffectConfig(/*hp=*/9);

    auto summary = voyabon::duel::runDuel(project, config);
    ASSERT_TRUE(summary.ok);
    ASSERT_FALSE(summary.replay.empty());
    const auto& first = summary.replay.front();
    ASSERT_EQ(first.action, "play");
    EXPECT_EQ(first.damage, 3);
    EXPECT_EQ(first.heal, 4);
    EXPECT_EQ(first.draw, 1);

    const auto json = first.toJSON();
    EXPECT_EQ(json.at("damage").get<int>(), 3);
    EXPECT_EQ(json.at("heal").get<int>(), 4);
    EXPECT_EQ(json.at("draw").get<int>(), 1);
}

TEST(Effects, StateSerializationRoundTripsMaxHp) {
    auto project = makeProject();
    auto config = makeConfig();
    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());

    auto parsed = voyabon::duel::DuelState::fromJSON(state->toJSON());
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->maxHp, state->maxHp);
}

TEST(Effects, ValidationAcceptsHealAndDraw) {
    voyabon::core::CardDefinition mend("mend", "Mend", 1, {makeEffect("heal", 4, "self")});
    voyabon::core::CardDefinition insight("insight", "Insight", 1, {makeEffect("draw", 2, "self")});
    auto project = makeDuoProject(mend, insight);
    auto config = makeEffectConfig();
    config.startingMana = 1;
    config.manaCap = 4;

    auto errors = voyabon::duel::validateDuelConfig(project, config);
    EXPECT_TRUE(errors.empty());
}

TEST(Effects, ValidationRejectsUnknownTargets) {
    voyabon::core::CardDefinition odd("odd", "Odd", 1, {makeEffect("damage", 3, "ally")});
    auto project = makeDuoProject(odd, fireball());

    auto errors = voyabon::duel::validateDuelConfig(project, makeConfig());
    ASSERT_FALSE(errors.empty());
    EXPECT_EQ(errors.front().code, "invalid-target");
}

TEST(Effects, ValidationRejectsNonStringTarget) {
    nlohmann::json payload{{"amount", 3}, {"target", 7}};
    voyabon::core::CardDefinition odd("odd", "Odd", 1,
                                      {voyabon::core::EffectRecord("damage", payload)});
    auto project = makeDuoProject(odd, fireball());

    auto errors = voyabon::duel::validateDuelConfig(project, makeConfig());
    ASSERT_FALSE(errors.empty());
    EXPECT_EQ(errors.front().code, "invalid-target");
}

// --- Interaction model: priority/stack, instant timing, triggers, continuous
// --- (Phase 12 P12.2, EV-144) ------------------------------------------------

namespace {

voyabon::core::CardDefinition delayed(voyabon::core::CardDefinition card,
                                      const std::string& timing) {
    card.timing = timing;
    return card;
}

voyabon::core::EffectRecord makeTrigger(
    const std::string& when, const std::string& subject,
    const std::vector<voyabon::core::EffectRecord>& nested) {
    nlohmann::json payload = nlohmann::json::object();
    payload["when"] = when;
    if (subject != "self") payload["subject"] = subject;
    nlohmann::json effects = nlohmann::json::array();
    for (const auto& effect : nested) effects.push_back(effect.toJSON());
    payload["effects"] = std::move(effects);
    return voyabon::core::EffectRecord("trigger", std::move(payload));
}

voyabon::core::EffectRecord makeContinuous(const std::string& stat, std::int32_t amount,
                                           const std::string& target = "") {
    nlohmann::json payload{{"stat", stat}, {"amount", amount}};
    if (!target.empty()) payload["target"] = target;
    return voyabon::core::EffectRecord("continuous", std::move(payload));
}

voyabon::duel::DuelConfig makeInteractionConfig(std::uint32_t hp = 20,
                                                std::uint32_t startingHand = 1,
                                                std::uint32_t drawPerTurn = 0) {
    voyabon::duel::DuelConfig config;
    config.hp = hp;
    config.startingHand = startingHand;
    config.drawPerTurn = drawPerTurn;
    config.startingMana = 0;
    config.manaPerTurn = 0;
    config.manaCap = 1;
    config.deckIds = {"deck-1", "deck-2"};
    return config;
}

voyabon::core::Project makeInteractionProject(std::vector<voyabon::core::CardDefinition> cards,
                                              std::vector<voyabon::core::Deck> decks,
                                              std::uint64_t maxTicks = 64) {
    voyabon::core::MatchConfig matchConfig{2, maxTicks};
    return voyabon::core::Project("CardForge", "0.1.0", std::move(cards), matchConfig,
                                  std::move(decks));
}

voyabon::duel::DuelAction playFromHand(const voyabon::duel::DuelState& state, int player,
                                       const std::string& cardId) {
    for (const auto& instance : state.players[player].hand) {
        if (instance.cardId == cardId) {
            return {voyabon::duel::DuelActionType::PlayCard, instance.cardId,
                    instance.instanceId};
        }
    }
    return {};
}

voyabon::duel::DuelAction playFirstFromHand(const voyabon::duel::DuelState& state, int player) {
    const auto& instance = state.players[player].hand.front();
    return {voyabon::duel::DuelActionType::PlayCard, instance.cardId, instance.instanceId};
}

}  // namespace

TEST(Interaction, DefaultTimingIsOmittedFromCanonicalJsonAndValidated) {
    // Pin the legacy canonical card bytes: additive timing must not perturb them.
    const std::string legacyText =
        R"({"cost":1,"effects":[{"payload":{"amount":2},"type":"damage"}],"id":"spark","name":"Spark"})";
    auto legacyCard = voyabon::core::CardDefinition::fromJSON(nlohmann::json::parse(legacyText));
    ASSERT_TRUE(legacyCard.has_value());
    EXPECT_EQ(legacyCard->timing, "sorcery");
    EXPECT_EQ(legacyCard->toJSON().dump(), legacyText);

    auto plain = fireball();
    plain.timing = "sorcery";
    auto plainJson = plain.toJSON();
    EXPECT_FALSE(plainJson.contains("timing"));

    auto instant = delayed(fireball(), "instant");
    auto instantJson = instant.toJSON();
    ASSERT_TRUE(instantJson.contains("timing"));
    EXPECT_EQ(instantJson["timing"].get<std::string>(), "instant");
    auto parsed = voyabon::core::CardDefinition::fromJSON(instantJson);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->timing, "instant");
    EXPECT_EQ(parsed->toJSON().dump(), instantJson.dump());

    auto bad = delayed(fireball(), "flash");
    auto result = voyabon::duel::parseCardEffects(bad);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, "invalid-timing");
    EXPECT_TRUE(voyabon::duel::parseCardEffects(instant).has_value());
}

TEST(Interaction, ValidationAcceptsNewEffectShapesAndRejectsMalformed) {
    auto combo = voyabon::core::CardDefinition(
        "combo", "Combo", 1,
        {makeEffect("damage", 2, "enemy"),
         makeTrigger("card_played", "enemy", {makeEffect("heal", 1, "self")}),
         makeContinuous("damage", -1, "enemy")});
    auto project = makeDuoProject(combo, fireball());
    EXPECT_TRUE(voyabon::duel::validateDuelConfig(project, makeConfig()).empty());

    // Trigger shape errors.
    auto badWhen = voyabon::duel::parseEffect(voyabon::core::EffectRecord(
        "trigger", nlohmann::json{{"when", "on_play"},
                                  {"effects", nlohmann::json::array({makeEffect("draw", 1).toJSON()})}}));
    ASSERT_FALSE(badWhen.has_value());
    EXPECT_EQ(badWhen.error().code, "invalid-type");
    EXPECT_EQ(badWhen.error().context.value("field", std::string()), "when");

    auto badSubject = voyabon::duel::parseEffect(voyabon::core::EffectRecord(
        "trigger", nlohmann::json{{"when", "turn_start"},
                                  {"subject", "ally"},
                                  {"effects", nlohmann::json::array({makeEffect("draw", 1).toJSON()})}}));
    ASSERT_FALSE(badSubject.has_value());
    EXPECT_EQ(badSubject.error().code, "invalid-target");

    auto missingEffects = voyabon::duel::parseEffect(
        voyabon::core::EffectRecord("trigger", nlohmann::json{{"when", "turn_start"}}));
    ASSERT_FALSE(missingEffects.has_value());
    EXPECT_EQ(missingEffects.error().code, "missing-required-field");

    auto nestedContinuous = voyabon::duel::parseEffect(voyabon::core::EffectRecord(
        "trigger", nlohmann::json{{"when", "turn_start"},
                                  {"effects", nlohmann::json::array(
                                                  {makeContinuous("damage", 1, "enemy").toJSON()})}}));
    ASSERT_FALSE(nestedContinuous.has_value());
    EXPECT_EQ(nestedContinuous.error().code, "invalid-type");

    // Continuous shape errors.
    auto badStat = voyabon::duel::parseEffect(
        voyabon::core::EffectRecord("continuous", nlohmann::json{{"stat", "mana"}, {"amount", 1}}));
    ASSERT_FALSE(badStat.has_value());
    EXPECT_EQ(badStat.error().code, "invalid-type");

    auto zeroAmount = voyabon::duel::parseEffect(
        voyabon::core::EffectRecord("continuous", nlohmann::json{{"stat", "damage"}, {"amount", 0}}));
    ASSERT_FALSE(zeroAmount.has_value());
    EXPECT_EQ(zeroAmount.error().code, "invalid-type");

    auto badTarget = voyabon::duel::parseEffect(voyabon::core::EffectRecord(
        "continuous", nlohmann::json{{"stat", "damage"}, {"amount", 1}, {"target", "ally"}}));
    ASSERT_FALSE(badTarget.has_value());
    EXPECT_EQ(badTarget.error().code, "invalid-target");

    // Nested trigger effects count toward the per-card cumulative bounds.
    const std::int64_t half = voyabon::duel::kMaxDamage / 2 + 1;
    auto hugeTrigger = voyabon::core::CardDefinition(
        "huge", "Huge", 0,
        {makeTrigger("turn_start", "self", {makeEffect("damage", static_cast<std::int32_t>(half))}),
         makeTrigger("card_played", "self",
                     {makeEffect("damage", static_cast<std::int32_t>(half))})});
    auto hugeProject = makeDuoProject(hugeTrigger, fireball());
    auto hugeErrors = voyabon::duel::validateDuelConfig(hugeProject, makeConfig());
    bool sawOutOfRange = false;
    for (const auto& error : hugeErrors) {
        if (error.code == "out-of-range") sawOutOfRange = true;
    }
    EXPECT_TRUE(sawOutOfRange);

    // Declared summary counts top-level immediate effects only.
    EXPECT_EQ(voyabon::duel::cardEffectSummary(project, "combo").damage, 2);
    EXPECT_EQ(voyabon::duel::cardEffectSummary(project, "combo").heal, 0);
}

TEST(Interaction, InstantRespondsToSorceryAndStackResolvesLifo) {
    auto bolt = voyabon::core::CardDefinition(
        "bolt", "Bolt", 0, {makeEffect("damage", 10, "enemy")});
    auto aegis = delayed(voyabon::core::CardDefinition(
                             "aegis", "Aegis", 0, {makeEffect("heal", 8, "self")}),
                         "instant");
    auto project = makeInteractionProject(
        {bolt, aegis},
        {voyabon::core::Deck("deck-1", {{"bolt", 1}}),
         voyabon::core::Deck("deck-2", {{"aegis", 1}})});
    auto config = makeInteractionConfig(/*hp=*/12, /*startingHand=*/1, /*drawPerTurn=*/0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());

    auto afterBolt = voyabon::duel::applyAction(*initial, playFirstFromHand(*initial, 0), project);
    ASSERT_TRUE(afterBolt.has_value());
    EXPECT_EQ(afterBolt->tickCount, 1u);
    EXPECT_EQ(afterBolt->winner, -1);
    ASSERT_EQ(afterBolt->stack.size(), 1u);
    EXPECT_EQ(afterBolt->stack.back().kind, voyabon::duel::StackItem::Kind::Card);
    EXPECT_EQ(afterBolt->stack.back().cardId, "bolt");
    EXPECT_EQ(afterBolt->priorityPlayer, 1);
    EXPECT_EQ(afterBolt->consecutivePasses, 0u);
    EXPECT_TRUE(afterBolt->turnCompletionPending);
    EXPECT_EQ(afterBolt->players[1].hp, 12);
    EXPECT_EQ(afterBolt->players[1].hand.size(), 1u);

    // Response window: only the priority holder's affordable instant + pass.
    auto legal = voyabon::duel::getLegalActions(*afterBolt, project);
    ASSERT_EQ(legal.size(), 2u);
    EXPECT_EQ(legal[0].type, voyabon::duel::DuelActionType::PlayCard);
    EXPECT_EQ(legal[0].cardId, "aegis");
    EXPECT_EQ(legal[1].type, voyabon::duel::DuelActionType::PassPriority);
    EXPECT_EQ(voyabon::duel::chooseAction(*afterBolt, project).type,
              voyabon::duel::DuelActionType::PassPriority);  // wasted heal scores 0

    auto afterAegis =
        voyabon::duel::applyAction(*afterBolt, playFirstFromHand(*afterBolt, 1), project);
    ASSERT_TRUE(afterAegis.has_value());
    EXPECT_EQ(afterAegis->tickCount, 2u);
    EXPECT_EQ(afterAegis->winner, -1);
    EXPECT_TRUE(afterAegis->stack.empty());
    EXPECT_TRUE(afterAegis->players[0].hand.empty());
    EXPECT_TRUE(afterAegis->players[1].hand.empty());
    // LIFO: Aegis (wasted at full HP) resolved before Bolt -> P2 ends at 2, not 10.
    EXPECT_EQ(afterAegis->players[1].hp, 2);
    EXPECT_EQ(afterAegis->players[0].hp, 12);
    ASSERT_EQ(afterAegis->players[0].played.size(), 1u);
    ASSERT_EQ(afterAegis->players[1].played.size(), 1u);
    EXPECT_EQ(afterAegis->players[0].played[0].cardId, "bolt");
    EXPECT_EQ(afterAegis->players[1].played[0].cardId, "aegis");
    EXPECT_EQ(afterAegis->currentPlayer, 1);
    EXPECT_EQ(afterAegis->priorityPlayer, 1);
}

TEST(Interaction, ExplicitPassIsATickAndAutoPassResolvesAfterOpponent) {
    auto bolt = voyabon::core::CardDefinition(
        "bolt", "Bolt", 0, {makeEffect("damage", 10, "enemy")});
    auto aegis = delayed(voyabon::core::CardDefinition(
                             "aegis", "Aegis", 0, {makeEffect("heal", 8, "self")}),
                         "instant");
    auto project = makeInteractionProject(
        {bolt, aegis},
        {voyabon::core::Deck("deck-1", {{"bolt", 1}}),
         voyabon::core::Deck("deck-2", {{"aegis", 1}})});
    auto config = makeInteractionConfig(12, 1, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());
    auto afterBolt = voyabon::duel::applyAction(*initial, playFirstFromHand(*initial, 0), project);
    ASSERT_TRUE(afterBolt.has_value());

    // P2 explicitly passes; P1 has no instant, so the implicit pass resolves
    // Bolt and completes the turn within the same action.
    voyabon::duel::DuelAction pass{voyabon::duel::DuelActionType::PassPriority, "", 0};
    auto afterPass = voyabon::duel::applyAction(*afterBolt, pass, project);
    ASSERT_TRUE(afterPass.has_value());
    EXPECT_EQ(afterPass->tickCount, 2u);
    EXPECT_EQ(afterPass->winner, -1);
    EXPECT_TRUE(afterPass->stack.empty());
    EXPECT_EQ(afterPass->players[1].hp, 2);
    EXPECT_EQ(afterPass->players[1].hand.size(), 1u);  // Aegis was never played
    EXPECT_EQ(afterPass->currentPlayer, 1);

    // Passing with an empty stack is illegal.
    auto illegal = voyabon::duel::applyAction(*afterPass, pass, project);
    ASSERT_FALSE(illegal.has_value());
    EXPECT_EQ(illegal.error().code, "invalid-action");
}

TEST(Interaction, BothPlayersPassExplicitlyInSequence) {
    auto bolt = voyabon::core::CardDefinition(
        "bolt", "Bolt", 0, {makeEffect("damage", 10, "enemy")});
    auto quicken = delayed(
        voyabon::core::CardDefinition("quicken", "Quicken", 0, {makeEffect("heal", 1, "self")}),
        "instant");
    auto aegis = delayed(voyabon::core::CardDefinition(
                             "aegis", "Aegis", 0, {makeEffect("heal", 8, "self")}),
                         "instant");
    auto project = makeInteractionProject(
        {bolt, quicken, aegis},
        {voyabon::core::Deck("deck-1", {{"bolt", 1}, {"quicken", 1}}),
         voyabon::core::Deck("deck-2", {{"aegis", 2}})});
    auto config = makeInteractionConfig(12, 2, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());

    auto afterBolt = voyabon::duel::applyAction(*initial, playFromHand(*initial, 0, "bolt"), project);
    ASSERT_TRUE(afterBolt.has_value());
    ASSERT_EQ(afterBolt->stack.size(), 1u);
    EXPECT_EQ(afterBolt->priorityPlayer, 1);

    // P2 passes: P1 has an affordable instant, so priority stops at P1 with
    // one consecutive pass recorded.
    voyabon::duel::DuelAction pass{voyabon::duel::DuelActionType::PassPriority, "", 0};
    auto p2Pass = voyabon::duel::applyAction(*afterBolt, pass, project);
    ASSERT_TRUE(p2Pass.has_value());
    EXPECT_EQ(p2Pass->tickCount, 2u);
    ASSERT_EQ(p2Pass->stack.size(), 1u);
    EXPECT_EQ(p2Pass->priorityPlayer, 0);
    EXPECT_EQ(p2Pass->consecutivePasses, 1u);
    EXPECT_EQ(p2Pass->players[1].hp, 12);

    // P1 passes too: second consecutive pass resolves Bolt and completes the turn.
    auto p1Pass = voyabon::duel::applyAction(*p2Pass, pass, project);
    ASSERT_TRUE(p1Pass.has_value());
    EXPECT_EQ(p1Pass->tickCount, 3u);
    EXPECT_TRUE(p1Pass->stack.empty());
    EXPECT_EQ(p1Pass->players[1].hp, 2);
    EXPECT_EQ(p1Pass->players[1].hand.size(), 2u);  // both Aegis copies stayed in hand
    EXPECT_EQ(p1Pass->currentPlayer, 1);
}

TEST(Interaction, SorceryCannotBePlayedWhileStackIsNonEmpty) {
    auto bolt = voyabon::core::CardDefinition(
        "bolt", "Bolt", 0, {makeEffect("damage", 10, "enemy")});
    auto aegis = delayed(voyabon::core::CardDefinition(
                             "aegis", "Aegis", 0, {makeEffect("heal", 8, "self")}),
                         "instant");
    auto mend = voyabon::core::CardDefinition("mend", "Mend", 0, {makeEffect("heal", 3, "self")});
    auto project = makeInteractionProject(
        {bolt, aegis, mend},
        {voyabon::core::Deck("deck-1", {{"bolt", 1}}),
         voyabon::core::Deck("deck-2", {{"aegis", 1}, {"mend", 1}})});
    auto config = makeInteractionConfig(12, 2, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());
    auto afterBolt = voyabon::duel::applyAction(*initial, playFromHand(*initial, 0, "bolt"), project);
    ASSERT_TRUE(afterBolt.has_value());

    auto legal = voyabon::duel::getLegalActions(*afterBolt, project);
    ASSERT_EQ(legal.size(), 2u);
    for (const auto& action : legal) {
        if (action.type == voyabon::duel::DuelActionType::PlayCard) {
            EXPECT_EQ(action.cardId, "aegis");
        }
    }

    auto illegal = voyabon::duel::applyAction(*afterBolt, playFromHand(*afterBolt, 1, "mend"),
                                              project);
    ASSERT_FALSE(illegal.has_value());
    EXPECT_EQ(illegal.error().code, "invalid-action");
    EXPECT_EQ(illegal.error().context.value("reason", std::string()), "timing");
    EXPECT_EQ(illegal.error().context.value("card_id", std::string()), "mend");
}

TEST(Interaction, UnaffordableInstantAutoPassesAndLegacyActionCompletes) {
    auto bolt = voyabon::core::CardDefinition(
        "bolt", "Bolt", 0, {makeEffect("damage", 10, "enemy")});
    auto ice = delayed(voyabon::core::CardDefinition(
                           "ice", "Ice", 2, {makeEffect("heal", 4, "self")}),
                       "instant");
    auto project = makeInteractionProject(
        {bolt, ice},
        {voyabon::core::Deck("deck-1", {{"bolt", 1}}),
         voyabon::core::Deck("deck-2", {{"ice", 1}})});
    auto config = makeInteractionConfig(12, 1, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());

    // P2 has no affordable instant: both passes are implicit, no extra ticks.
    auto next = voyabon::duel::applyAction(*initial, playFirstFromHand(*initial, 0), project);
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(next->tickCount, 1u);
    EXPECT_TRUE(next->stack.empty());
    EXPECT_EQ(next->players[1].hp, 2);
    EXPECT_EQ(next->players[1].hand.size(), 1u);
    EXPECT_EQ(next->currentPlayer, 1);
}

TEST(Interaction, ResponseInstantKillingActivePlayerEndsMatchBeforeOriginalResolves) {
    auto big = voyabon::core::CardDefinition("big", "Big", 0, {makeEffect("damage", 10, "enemy")});
    auto ping = delayed(voyabon::core::CardDefinition(
                            "ping", "Ping", 0, {makeEffect("damage", 5, "enemy")}),
                        "instant");
    auto project = makeInteractionProject(
        {big, ping},
        {voyabon::core::Deck("deck-1", {{"big", 1}}),
         voyabon::core::Deck("deck-2", {{"ping", 1}})});
    auto config = makeInteractionConfig(5, 1, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());
    auto afterBig = voyabon::duel::applyAction(*initial, playFirstFromHand(*initial, 0), project);
    ASSERT_TRUE(afterBig.has_value());

    auto afterPing =
        voyabon::duel::applyAction(*afterBig, playFirstFromHand(*afterBig, 1), project);
    ASSERT_TRUE(afterPing.has_value());
    EXPECT_EQ(afterPing->winner, 1);
    EXPECT_EQ(afterPing->players[0].hp, 0);
    EXPECT_EQ(afterPing->players[1].hp, 5);
    EXPECT_TRUE(afterPing->stack.empty());
    EXPECT_TRUE(afterPing->players[0].played.empty());  // Big never resolved
    ASSERT_EQ(afterPing->players[1].played.size(), 1u);
    EXPECT_EQ(afterPing->players[1].played[0].cardId, "ping");
    EXPECT_EQ(afterPing->tickCount, 2u);
}

TEST(Interaction, TurnStartTriggerFiresOnlyForMatchingController) {
    auto font = voyabon::core::CardDefinition(
        "font", "Font", 0, {makeTrigger("turn_start", "self", {makeEffect("draw", 1, "self")})});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {font, idle},
        {voyabon::core::Deck("deck-1", {{"font", 3}}),
         voyabon::core::Deck("deck-2", {{"idle", 3}})});
    auto config = makeInteractionConfig(20, 1, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());
    ASSERT_EQ(initial->players[0].hand.size(), 1u);
    ASSERT_EQ(initial->players[0].deck.size(), 2u);

    // P1 plays Font: it resolves into played; when P2's turn begins, self scope
    // does not match P2, so no trigger fires.
    auto afterFont =
        voyabon::duel::applyAction(*initial, playFromHand(*initial, 0, "font"), project);
    ASSERT_TRUE(afterFont.has_value());
    EXPECT_EQ(afterFont->currentPlayer, 1);
    EXPECT_TRUE(afterFont->stack.empty());
    EXPECT_EQ(afterFont->players[0].hand.size(), 0u);
    EXPECT_EQ(afterFont->players[0].deck.size(), 2u);
    EXPECT_EQ(afterFont->players[0].played.size(), 1u);

    // P2 ends the turn; when P1's turn begins, P1's Font trigger draws one.
    auto afterEnd = voyabon::duel::applyAction(*afterFont, voyabon::duel::DuelAction{}, project);
    ASSERT_TRUE(afterEnd.has_value());
    EXPECT_EQ(afterEnd->currentPlayer, 0);
    EXPECT_TRUE(afterEnd->stack.empty());
    EXPECT_EQ(afterEnd->tickCount, 2u);
    ASSERT_EQ(afterEnd->players[0].hand.size(), 1u);
    EXPECT_EQ(afterEnd->players[0].hand[0].cardId, "font");
    EXPECT_EQ(afterEnd->players[0].deck.size(), 1u);
}

TEST(Interaction, CardPlayedTriggerFiresForEnemyCard) {
    auto watcher = voyabon::core::CardDefinition(
        "watcher", "Watcher", 0,
        {makeTrigger("card_played", "enemy", {makeEffect("damage", 1, "enemy")})});
    auto poke = voyabon::core::CardDefinition("poke", "Poke", 0, {});
    auto project = makeInteractionProject(
        {watcher, poke},
        {voyabon::core::Deck("deck-1", {{"watcher", 1}}),
         voyabon::core::Deck("deck-2", {{"poke", 2}})});
    auto config = makeInteractionConfig(20, 1, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());

    auto afterWatcher =
        voyabon::duel::applyAction(*initial, playFromHand(*initial, 0, "watcher"), project);
    ASSERT_TRUE(afterWatcher.has_value());
    ASSERT_EQ(afterWatcher->currentPlayer, 1);
    ASSERT_EQ(afterWatcher->players[1].hand.size(), 1u);

    auto afterPoke =
        voyabon::duel::applyAction(*afterWatcher, playFirstFromHand(*afterWatcher, 1), project);
    ASSERT_TRUE(afterPoke.has_value());
    EXPECT_EQ(afterPoke->players[1].hp, 19);  // watcher trigger resolved before Poke
    ASSERT_EQ(afterPoke->players[1].played.size(), 1u);
    EXPECT_EQ(afterPoke->players[1].played[0].cardId, "poke");
    EXPECT_EQ(afterPoke->players[0].played.size(), 1u);
    EXPECT_TRUE(afterPoke->stack.empty());
    EXPECT_EQ(afterPoke->currentPlayer, 0);
}

TEST(Interaction, DamageTakenTriggerFiresOnActualHpLoss) {
    auto thorns = voyabon::core::CardDefinition(
        "thorns", "Thorns", 0,
        {makeTrigger("damage_taken", "self", {makeEffect("damage", 1, "enemy")})});
    auto shock = voyabon::core::CardDefinition("shock", "Shock", 0,
                                               {makeEffect("damage", 3, "enemy")});
    auto project = makeInteractionProject(
        {thorns, shock},
        {voyabon::core::Deck("deck-1", {{"thorns", 2}}),
         voyabon::core::Deck("deck-2", {{"shock", 2}})});
    auto config = makeInteractionConfig(20, 2, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());

    auto t1 = voyabon::duel::applyAction(*initial, playFromHand(*initial, 0, "thorns"), project);
    ASSERT_TRUE(t1.has_value());
    auto t2 = voyabon::duel::applyAction(*t1, playFromHand(*t1, 1, "shock"), project);
    ASSERT_TRUE(t2.has_value());
    EXPECT_EQ(t2->players[0].hp, 17);
    EXPECT_EQ(t2->players[1].hp, 19);  // thorns trigger dealt 1 back
    EXPECT_TRUE(t2->stack.empty());
    EXPECT_EQ(t2->currentPlayer, 0);
}

TEST(Interaction, SameEventTriggersResolveActivePlayerFirst) {
    auto retaliate = voyabon::core::CardDefinition(
        "retaliate", "Retaliate", 0,
        {makeTrigger("damage_taken", "any", {makeEffect("damage", 5, "enemy")})});
    auto zap = voyabon::core::CardDefinition("zap", "Zap", 0, {makeEffect("damage", 1, "enemy")});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {retaliate, zap, idle},
        {voyabon::core::Deck("deck-1", {{"retaliate", 1}, {"idle", 1}}),
         voyabon::core::Deck("deck-2", {{"retaliate", 1}, {"zap", 1}})});
    auto config = makeInteractionConfig(5, 2, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());

    // P1 plays Retaliate; P2 plays Retaliate; P1 passes; P2 plays Zap at P1.
    auto s1 = voyabon::duel::applyAction(*initial, playFromHand(*initial, 0, "retaliate"), project);
    ASSERT_TRUE(s1.has_value());
    auto s2 = voyabon::duel::applyAction(*s1, playFromHand(*s1, 1, "retaliate"), project);
    ASSERT_TRUE(s2.has_value());
    auto s3 = voyabon::duel::applyAction(*s2, voyabon::duel::DuelAction{}, project);
    ASSERT_TRUE(s3.has_value());
    auto s4 = voyabon::duel::applyAction(*s3, playFromHand(*s3, 1, "zap"), project);
    ASSERT_TRUE(s4.has_value());

    // P2 (active) controls the trigger that resolves first, killing P1 before
    // P1's trigger can resolve; P2 keeps full 5 HP.
    EXPECT_EQ(s4->winner, 1);
    EXPECT_EQ(s4->players[0].hp, 0);
    EXPECT_EQ(s4->players[1].hp, 5);
    EXPECT_TRUE(s4->stack.empty());
}

TEST(Interaction, TriggersWaitForTheResolvingEffectBatchToFinish) {
    auto watcher = voyabon::core::CardDefinition(
        "watcher", "Watcher", 0,
        {makeTrigger("damage_taken", "enemy", {makeEffect("heal", 10, "self")})});
    auto sting = voyabon::core::CardDefinition(
        "sting", "Sting", 0,
        {makeEffect("damage", 2, "enemy"), makeEffect("damage", 5, "self")});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {watcher, sting, idle},
        {voyabon::core::Deck("deck-1", {{"watcher", 1}, {"sting", 1}}),
         voyabon::core::Deck("deck-2", {{"idle", 2}})});
    auto config = makeInteractionConfig(20, 2, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());

    auto s1 = voyabon::duel::applyAction(*initial, playFromHand(*initial, 0, "watcher"), project);
    ASSERT_TRUE(s1.has_value());
    auto s2 = voyabon::duel::applyAction(*s1, voyabon::duel::DuelAction{}, project);
    ASSERT_TRUE(s2.has_value());
    auto s3 = voyabon::duel::applyAction(*s2, playFromHand(*s2, 0, "sting"), project);
    ASSERT_TRUE(s3.has_value());

    // Sting resolves damage 2 then self-damage 5 (P1 20 -> 15); only then does
    // Watcher's trigger heal P1 back to the 20 HP cap. Interleaving the trigger
    // after the first effect would leave P1 at 15.
    EXPECT_EQ(s3->players[1].hp, 18);
    EXPECT_EQ(s3->players[0].hp, 20);
    EXPECT_TRUE(s3->stack.empty());
}

TEST(Interaction, TriggerChainExhaustsResolutionBudgetWithStructuredError) {
    auto loop = voyabon::core::CardDefinition(
        "loop", "Loop", 0,
        {makeTrigger("damage_taken", "self", {makeEffect("damage", 1, "self")})});
    auto poke = voyabon::core::CardDefinition("poke", "Poke", 0, {makeEffect("damage", 1, "self")});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {loop, poke, idle},
        {voyabon::core::Deck("deck-1", {{"loop", 1}, {"poke", 1}}),
         voyabon::core::Deck("deck-2", {{"idle", 2}})});
    auto config = makeInteractionConfig(10'000, 2, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());

    auto s1 = voyabon::duel::applyAction(*initial, playFromHand(*initial, 0, "loop"), project);
    ASSERT_TRUE(s1.has_value());
    auto s2 = voyabon::duel::applyAction(*s1, voyabon::duel::DuelAction{}, project);
    ASSERT_TRUE(s2.has_value());
    auto result = voyabon::duel::applyAction(*s2, playFromHand(*s2, 0, "poke"), project);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, "resolution-limit-exceeded");
    EXPECT_EQ(result.error().context.value("limit", 0u),
              voyabon::duel::kMaxResolutionSteps);
}

TEST(Interaction, ContinuousModifiersScopeStackAndDoNotAffectOwnCard) {
    auto blade = voyabon::core::CardDefinition(
        "blade", "Blade", 0,
        {makeContinuous("damage", 1, "enemy"), makeEffect("damage", 2, "enemy")});
    auto spark = voyabon::core::CardDefinition("spark", "Spark", 0,
                                               {makeEffect("damage", 2, "enemy")});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {blade, spark, idle},
        {voyabon::core::Deck("deck-1", {{"blade", 1}, {"spark", 1}}),
         voyabon::core::Deck("deck-2", {{"idle", 2}})});
    auto config = makeInteractionConfig(20, 2, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());

    auto s1 = voyabon::duel::applyAction(*initial, playFromHand(*initial, 0, "blade"), project);
    ASSERT_TRUE(s1.has_value());
    EXPECT_EQ(s1->players[1].hp, 18);  // own continuous not active during resolution
    auto s2 = voyabon::duel::applyAction(*s1, voyabon::duel::DuelAction{}, project);
    ASSERT_TRUE(s2.has_value());
    auto s3 = voyabon::duel::applyAction(*s2, playFromHand(*s2, 0, "spark"), project);
    ASSERT_TRUE(s3.has_value());
    EXPECT_EQ(s3->players[1].hp, 15);  // Spark 2 + Blade +1 = 3
}

TEST(Interaction, ContinuousEffectsStackAdditivelyAndHonorTargetScope) {
    auto banner = voyabon::core::CardDefinition("banner", "Banner", 0,
                                                {makeContinuous("damage", 1, "enemy")});
    auto spark = voyabon::core::CardDefinition("spark", "Spark", 0,
                                               {makeEffect("damage", 2, "enemy")});
    auto mercy = voyabon::core::CardDefinition("mercy", "Mercy", 0,
                                               {makeContinuous("heal", 2, "self")});
    auto backlash = voyabon::core::CardDefinition("backlash", "Backlash", 0,
                                                  {makeEffect("damage", 5, "self")});
    auto mend = voyabon::core::CardDefinition("mend", "Mend", 0,
                                              {makeEffect("heal", 3, "self")});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {banner, spark, mercy, backlash, mend, idle},
        {voyabon::core::Deck(
             "deck-1", {{"banner", 1}, {"spark", 1}, {"mercy", 1}, {"backlash", 1}, {"mend", 1}}),
         voyabon::core::Deck("deck-2", {{"idle", 2}})});
    auto config = makeInteractionConfig(20, 5, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());

    auto traded = voyabon::duel::applyAction(*initial, playFromHand(*initial, 0, "banner"),
                                             project);  // tick 1
    ASSERT_TRUE(traded.has_value());
    traded = voyabon::duel::applyAction(*traded, voyabon::duel::DuelAction{}, project);  // tick 2
    ASSERT_TRUE(traded.has_value());
    traded = voyabon::duel::applyAction(*traded, playFromHand(*traded, 0, "spark"),
                                        project);  // tick 3
    ASSERT_TRUE(traded.has_value());
    EXPECT_EQ(traded->players[1].hp, 17);  // 2 + 1 enemy-scoped damage
    traded = voyabon::duel::applyAction(*traded, voyabon::duel::DuelAction{}, project);  // tick 4
    ASSERT_TRUE(traded.has_value());
    traded = voyabon::duel::applyAction(*traded, playFromHand(*traded, 0, "mercy"),
                                        project);  // tick 5
    ASSERT_TRUE(traded.has_value());
    traded = voyabon::duel::applyAction(*traded, voyabon::duel::DuelAction{}, project);  // tick 6
    ASSERT_TRUE(traded.has_value());
    traded = voyabon::duel::applyAction(*traded, playFromHand(*traded, 0, "backlash"),
                                        project);  // tick 7
    ASSERT_TRUE(traded.has_value());
    EXPECT_EQ(traded->players[0].hp, 15);  // enemy-scoped damage modifier ignored self damage
    traded = voyabon::duel::applyAction(*traded, voyabon::duel::DuelAction{}, project);  // tick 8
    ASSERT_TRUE(traded.has_value());
    traded = voyabon::duel::applyAction(*traded, playFromHand(*traded, 0, "mend"),
                                        project);  // tick 9
    ASSERT_TRUE(traded.has_value());
    EXPECT_EQ(traded->players[0].hp, 20);  // 3 heal + 2 self-scoped modifier = 5
    EXPECT_EQ(traded->players[1].hp, 17);
}

TEST(Interaction, ContinuousModifiersStackAndClampToZeroWithoutTriggeringDamage) {
    auto weaken = voyabon::core::CardDefinition("weaken", "Weaken", 0,
                                                {makeContinuous("damage", -5, "enemy")});
    auto banner = voyabon::core::CardDefinition("banner", "Banner", 0,
                                                {makeContinuous("damage", 1, "enemy")});
    auto spark = voyabon::core::CardDefinition("spark", "Spark", 0,
                                               {makeEffect("damage", 2, "enemy")});
    auto spare = voyabon::core::CardDefinition("spare", "Spare", 0, {});
    auto watcher = voyabon::core::CardDefinition(
        "watcher", "Watcher", 0,
        {makeTrigger("damage_taken", "enemy", {makeEffect("draw", 1, "self")})});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {weaken, banner, spark, spare, watcher, idle},
        {voyabon::core::Deck("deck-1",
                             {{"weaken", 1}, {"watcher", 1}, {"banner", 1}, {"spark", 1},
                              {"spare", 1}}),
         voyabon::core::Deck("deck-2", {{"idle", 2}})});
    auto config = makeInteractionConfig(20, 4, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());
    ASSERT_EQ(initial->players[0].hand.size(), 4u);
    ASSERT_EQ(initial->players[0].deck.size(), 1u);

    // P1: Weaken (-5), Watcher, Banner (+1), Spark (2). Net modifier is -4.
    auto s = voyabon::duel::applyAction(*initial, playFromHand(*initial, 0, "weaken"), project);
    ASSERT_TRUE(s.has_value());
    s = voyabon::duel::applyAction(*s, voyabon::duel::DuelAction{}, project);
    ASSERT_TRUE(s.has_value());
    s = voyabon::duel::applyAction(*s, playFromHand(*s, 0, "watcher"), project);
    ASSERT_TRUE(s.has_value());
    s = voyabon::duel::applyAction(*s, voyabon::duel::DuelAction{}, project);
    ASSERT_TRUE(s.has_value());
    s = voyabon::duel::applyAction(*s, playFromHand(*s, 0, "banner"), project);
    ASSERT_TRUE(s.has_value());
    s = voyabon::duel::applyAction(*s, voyabon::duel::DuelAction{}, project);
    ASSERT_TRUE(s.has_value());
    s = voyabon::duel::applyAction(*s, playFromHand(*s, 0, "spark"), project);
    ASSERT_TRUE(s.has_value());

    // 2 + (-5 + 1) = -2 -> clamped to 0: P2 takes no damage and no
    // damage_taken event fires (Watcher did not draw the spare card).
    EXPECT_EQ(s->players[1].hp, 20);
    EXPECT_EQ(s->players[0].hp, 20);
    EXPECT_EQ(s->players[0].deck.size(), 1u);
    EXPECT_EQ(s->players[0].hand.size(), 0u);
    EXPECT_TRUE(s->stack.empty());
}

TEST(Interaction, ContinuousModifierAppliesToTriggeredEffects) {
    auto banner = voyabon::core::CardDefinition("banner", "Banner", 0,
                                                {makeContinuous("damage", 1, "enemy")});
    auto thorns = voyabon::core::CardDefinition(
        "thorns", "Thorns", 0,
        {makeTrigger("damage_taken", "self", {makeEffect("damage", 1, "enemy")})});
    auto shock = voyabon::core::CardDefinition("shock", "Shock", 0,
                                               {makeEffect("damage", 1, "enemy")});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {banner, thorns, shock, idle},
        {voyabon::core::Deck("deck-1", {{"banner", 1}, {"thorns", 1}}),
         voyabon::core::Deck("deck-2", {{"shock", 1}, {"idle", 1}})});
    auto config = makeInteractionConfig(20, 2, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());

    auto s = voyabon::duel::applyAction(*initial, playFromHand(*initial, 0, "banner"), project);
    ASSERT_TRUE(s.has_value());
    s = voyabon::duel::applyAction(*s, voyabon::duel::DuelAction{}, project);
    ASSERT_TRUE(s.has_value());
    s = voyabon::duel::applyAction(*s, playFromHand(*s, 0, "thorns"), project);
    ASSERT_TRUE(s.has_value());
    s = voyabon::duel::applyAction(*s, playFromHand(*s, 1, "shock"), project);
    ASSERT_TRUE(s.has_value());
    EXPECT_EQ(s->players[0].hp, 19);  // shock 1
    EXPECT_EQ(s->players[1].hp, 18);  // thorns trigger 1 + banner 1
}

TEST(Interaction, ContinuousSumIsOrderIndependentForExtremeModifiers) {
    auto bigPlus = voyabon::core::CardDefinition(
        "big-plus", "Big Plus", 0, {makeContinuous("damage", 600'000, "enemy")});
    auto bigMinus = voyabon::core::CardDefinition(
        "big-minus", "Big Minus", 0, {makeContinuous("damage", -500'000, "enemy")});
    auto spark = voyabon::core::CardDefinition("spark", "Spark", 0,
                                               {makeEffect("damage", 1, "enemy")});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto makeHammer = [&](const std::vector<voyabon::core::Deck::Entry>& handEntries) {
        return makeInteractionProject(
            {bigPlus, bigMinus, spark, idle},
            {voyabon::core::Deck("deck-1", handEntries),
             voyabon::core::Deck("deck-2", {{"idle", 4}})});
    };
    auto config = makeInteractionConfig(voyabon::duel::kMaxHp, 4, 0);

    const auto runOrder = [&](const voyabon::core::Project& project,
                              const std::vector<std::string>& playOrder) {
        auto state = voyabon::duel::createDuel(project, config);
        EXPECT_TRUE(state.has_value());
        if (!state.has_value()) return std::int32_t{-1};
        for (const auto& cardId : playOrder) {
            if (state->currentPlayer != 0) {
                auto end = voyabon::duel::applyAction(*state, voyabon::duel::DuelAction{},
                                                      project);
                EXPECT_TRUE(end.has_value());
                if (!end.has_value()) return std::int32_t{-1};
                state = *end;
            }
            auto play = voyabon::duel::applyAction(*state, playFromHand(*state, 0, cardId),
                                                   project);
            EXPECT_TRUE(play.has_value()) << play.error().message;
            if (!play.has_value()) return std::int32_t{-1};
            state = *play;
        }
        return state->players[1].hp;
    };

    const auto orderA = makeHammer({{"big-plus", 2}, {"big-minus", 1}, {"spark", 1}});
    const auto orderB = makeHammer({{"big-minus", 1}, {"big-plus", 2}, {"spark", 1}});
    const auto hpA =
        runOrder(orderA, {"big-plus", "big-plus", "big-minus", "spark"});
    const auto hpB =
        runOrder(orderB, {"big-minus", "big-plus", "big-plus", "spark"});
    constexpr std::int32_t expectedHp = 1'000'000 - (600'000 + 600'000 - 500'000 + 1);
    EXPECT_EQ(hpA, expectedHp);
    EXPECT_EQ(hpB, expectedHp);
}

TEST(Interaction, MalformedPlayerCountsAreRejectedSafely) {
    auto card = voyabon::core::CardDefinition(
        "bolt", "Bolt", 0, {voyabon::core::EffectRecord("damage", nlohmann::json{{"amount", 1}})});
    voyabon::core::MatchConfig matchConfig{2, 16};
    auto project = voyabon::core::Project("CardForge", "0.1.0", {card}, matchConfig,
                                          {voyabon::core::Deck("deck-1", {{"bolt", 1}}),
                                           voyabon::core::Deck("deck-2", {{"bolt", 1}})});
    auto state = voyabon::duel::createDuel(project, makeInteractionConfig(10, 1, 0));
    ASSERT_TRUE(state.has_value());

    voyabon::duel::DuelState onePlayer = *state;
    onePlayer.players.resize(1);
    EXPECT_TRUE(voyabon::duel::getLegalActions(onePlayer, project).empty());
    EXPECT_EQ(voyabon::duel::chooseAction(onePlayer, project).type,
              voyabon::duel::DuelActionType::EndTurn);

    voyabon::duel::DuelState threePlayers = *state;
    threePlayers.players.push_back(state->players[0]);
    threePlayers.players[2].id = "player-3";
    EXPECT_TRUE(voyabon::duel::getLegalActions(threePlayers, project).empty());
    EXPECT_EQ(voyabon::duel::chooseAction(threePlayers, project).type,
              voyabon::duel::DuelActionType::EndTurn);
}

TEST(Interaction, StateSerializationOmitsLegacyFieldsAndRoundTripsStack) {
    auto bolt = voyabon::core::CardDefinition("bolt", "Bolt", 0, {makeEffect("damage", 10, "enemy")});
    auto aegis = delayed(voyabon::core::CardDefinition(
                             "aegis", "Aegis", 0, {makeEffect("heal", 8, "self")}),
                         "instant");
    auto project = makeInteractionProject(
        {bolt, aegis},
        {voyabon::core::Deck("deck-1", {{"bolt", 1}}),
         voyabon::core::Deck("deck-2", {{"aegis", 1}})});
    auto config = makeInteractionConfig(12, 1, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());

    const auto initialJson = initial->toJSON();
    EXPECT_FALSE(initialJson.contains("stack"));
    EXPECT_FALSE(initialJson.contains("priority_player"));
    EXPECT_FALSE(initialJson.contains("passes"));
    EXPECT_FALSE(initialJson.contains("turn_pending"));
    auto legacyRead = voyabon::duel::DuelState::fromJSON(initialJson);
    ASSERT_TRUE(legacyRead.has_value());
    EXPECT_TRUE(legacyRead->stack.empty());
    EXPECT_EQ(legacyRead->priorityPlayer, legacyRead->currentPlayer);
    EXPECT_EQ(legacyRead->consecutivePasses, 0u);
    EXPECT_FALSE(legacyRead->turnCompletionPending);
    EXPECT_EQ(legacyRead->toJSON().dump(), initialJson.dump());

    auto afterBolt = voyabon::duel::applyAction(*initial, playFirstFromHand(*initial, 0), project);
    ASSERT_TRUE(afterBolt.has_value());
    const auto stackJson = afterBolt->toJSON();
    ASSERT_TRUE(stackJson.contains("stack"));
    EXPECT_EQ(stackJson["stack"].size(), 1u);
    EXPECT_TRUE(stackJson.contains("priority_player"));
    EXPECT_TRUE(stackJson.contains("passes"));
    EXPECT_TRUE(stackJson.contains("turn_pending"));

    auto parsed = voyabon::duel::DuelState::fromJSON(stackJson);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->toJSON().dump(), stackJson.dump());
    auto nextA = voyabon::duel::applyAction(*afterBolt, playFirstFromHand(*afterBolt, 1), project);
    auto nextB = voyabon::duel::applyAction(*parsed, playFirstFromHand(*parsed, 1), project);
    ASSERT_TRUE(nextA.has_value());
    ASSERT_TRUE(nextB.has_value());
    EXPECT_EQ(nextA->toJSON().dump(), nextB->toJSON().dump());

    // Malformed stack states return structured errors.
    auto badKind = stackJson;
    badKind["stack"][0]["kind"] = "ability";
    auto badKindResult = voyabon::duel::DuelState::fromJSON(badKind);
    ASSERT_FALSE(badKindResult.has_value());
    EXPECT_EQ(badKindResult.error().code, "invalid-type");

    auto badController = stackJson;
    badController["stack"][0]["controller"] = 9;
    auto badControllerResult = voyabon::duel::DuelState::fromJSON(badController);
    ASSERT_FALSE(badControllerResult.has_value());
    EXPECT_EQ(badControllerResult.error().code, "invalid-state");

    auto hugeController = stackJson;
    hugeController["stack"][0]["controller"] = std::numeric_limits<std::uint64_t>::max();
    auto hugeControllerResult = voyabon::duel::DuelState::fromJSON(hugeController);
    ASSERT_FALSE(hugeControllerResult.has_value());
    EXPECT_EQ(hugeControllerResult.error().code, "out-of-range");

    auto hugePasses = stackJson;
    hugePasses["passes"] = std::numeric_limits<std::uint64_t>::max();
    auto hugePassesResult = voyabon::duel::DuelState::fromJSON(hugePasses);
    ASSERT_FALSE(hugePassesResult.has_value());
    EXPECT_EQ(hugePassesResult.error().code, "invalid-type");

    // Direct in-memory states are validated before stack resolution too.
    voyabon::duel::DuelState badMemory = *afterBolt;
    badMemory.stack[0].controller = 7;
    auto badMemoryResult =
        voyabon::duel::applyAction(badMemory, voyabon::duel::DuelAction{}, project);
    ASSERT_FALSE(badMemoryResult.has_value());
    EXPECT_EQ(badMemoryResult.error().code, "invalid-state");

    auto missingPasses = stackJson;
    missingPasses.erase("passes");
    auto missingPassesResult = voyabon::duel::DuelState::fromJSON(missingPasses);
    ASSERT_FALSE(missingPassesResult.has_value());
    EXPECT_EQ(missingPassesResult.error().code, "missing-required-field");

    auto hugeStack = stackJson;
    hugeStack["stack"] = nlohmann::json::array();
    for (std::size_t i = 0; i < voyabon::duel::kMaxStackItems + 1; ++i) {
        hugeStack["stack"].push_back(stackJson["stack"][0]);
    }
    auto hugeResult = voyabon::duel::DuelState::fromJSON(hugeStack);
    ASSERT_FALSE(hugeResult.has_value());
    EXPECT_EQ(hugeResult.error().code, "out-of-range");
}

TEST(Interaction, PolicyRunWithInstantsOptsDeterministicAndLogsPasses) {
    auto bolt = voyabon::core::CardDefinition("bolt", "Bolt", 0, {makeEffect("damage", 2, "enemy")});
    auto ward = delayed(voyabon::core::CardDefinition(
                            "ward", "Ward", 0, {makeEffect("heal", 4, "self")}),
                        "instant");
    std::vector<voyabon::core::Deck::Entry> entries{{"bolt", 2}, {"ward", 2}, {"bolt", 4}};
    auto project = makeInteractionProject(
        {bolt, ward},
        {voyabon::core::Deck("deck-1", entries), voyabon::core::Deck("deck-2", entries)});
    auto config = makeInteractionConfig(10, 4, 1);

    auto first = voyabon::duel::runDuel(project, config);
    auto second = voyabon::duel::runDuel(project, config);
    ASSERT_TRUE(first.ok);
    ASSERT_TRUE(second.ok);
    EXPECT_EQ(first.toJSON().dump(), second.toJSON().dump());
    EXPECT_EQ(first.reason, "eliminated");
    ASSERT_GT(first.replay.size(), 1u);
    bool sawPass = false;
    std::uint64_t expectedTick = 1;
    for (const auto& entry : first.replay) {
        EXPECT_EQ(entry.tick, expectedTick);
        ++expectedTick;
        if (entry.action == "pass") sawPass = true;
    }
    EXPECT_TRUE(sawPass);
    EXPECT_EQ(first.state.tickCount, first.replay.size());
}

// --- Board entities, targeting, and zones (Phase 12 P12.3, EV-145) ---------

namespace {

voyabon::core::CardDefinition entityCard(std::string id, std::int32_t health,
                                         std::int32_t cost = 0,
                                         std::vector<voyabon::core::EffectRecord> effects = {}) {
    voyabon::core::CardDefinition card(std::move(id), "Entity", cost, std::move(effects));
    card.kind = "entity";
    card.health = health;
    return card;
}

voyabon::core::EffectRecord makeTargetEffect(const std::string& type, std::int32_t amount,
                                             const std::string& target) {
    return voyabon::core::EffectRecord(
        type, nlohmann::json{{"amount", amount}, {"target", target}});
}

voyabon::core::EffectRecord makeDestroyLike(const std::string& type, const std::string& target) {
    nlohmann::json payload = nlohmann::json::object();
    if (target != "enemy_entity") payload["target"] = target;
    return voyabon::core::EffectRecord(type, std::move(payload));
}

voyabon::duel::DuelState baseBoardState(const voyabon::core::Project& project,
                                        const voyabon::duel::DuelConfig& config) {
    auto created = voyabon::duel::createDuel(project, config);
    if (!created.has_value()) return {};
    voyabon::duel::DuelState state = *created;
    for (auto& player : state.players) {
        player.hand.clear();
        player.deck.clear();
        player.board.clear();
        player.played.clear();
        player.graveyard.clear();
        player.exile.clear();
        player.discard.clear();
        player.sideboard.clear();
    }
    state.players[0].mana = 10;
    state.players[0].maxMana = 10;
    return state;
}

}  // namespace

TEST(BoardEntities, CardKindHealthCanonicalAndValidated) {
    auto plain = fireball();
    auto plainJson = plain.toJSON();
    EXPECT_FALSE(plainJson.contains("kind"));
    EXPECT_FALSE(plainJson.contains("health"));

    auto sentinel = entityCard("sentinel", 3, 2);
    auto entityJson = sentinel.toJSON();
    ASSERT_TRUE(entityJson.contains("kind"));
    ASSERT_TRUE(entityJson.contains("health"));
    EXPECT_EQ(entityJson["kind"].get<std::string>(), "entity");
    EXPECT_EQ(entityJson["health"].get<int>(), 3);
    auto roundTrip = voyabon::core::CardDefinition::fromJSON(entityJson);
    ASSERT_TRUE(roundTrip.has_value());
    EXPECT_EQ(roundTrip->kind, "entity");
    EXPECT_EQ(roundTrip->health, 3);
    EXPECT_EQ(roundTrip->toJSON().dump(), entityJson.dump());

    auto badKind = sentinel;
    badKind.kind = "creature";
    auto badKindResult = voyabon::duel::parseCardEffects(badKind);
    ASSERT_FALSE(badKindResult.has_value());
    EXPECT_EQ(badKindResult.error().code, "invalid-kind");

    auto missingHealth = sentinel;
    missingHealth.health = 0;
    auto missingResult = voyabon::duel::parseCardEffects(missingHealth);
    ASSERT_FALSE(missingResult.has_value());
    EXPECT_EQ(missingResult.error().code, "invalid-health");

    auto spellWithHealth = plain;
    spellWithHealth.health = 2;
    auto spellResult = voyabon::duel::parseCardEffects(spellWithHealth);
    ASSERT_FALSE(spellResult.has_value());
    EXPECT_EQ(spellResult.error().code, "invalid-health");

    auto hugeHealth = sentinel;
    hugeHealth.health = voyabon::duel::kMaxEntityHealth + 1;
    auto hugeResult = voyabon::duel::parseCardEffects(hugeHealth);
    ASSERT_FALSE(hugeResult.has_value());
    EXPECT_EQ(hugeResult.error().code, "invalid-health");
    EXPECT_TRUE(voyabon::duel::parseCardEffects(sentinel).has_value());

    auto badJson = entityJson;
    badJson["health"] = -1;
    EXPECT_FALSE(voyabon::core::CardDefinition::fromJSON(badJson).has_value());
    auto badJsonKind = entityJson;
    badJsonKind["kind"] = 7;
    EXPECT_FALSE(voyabon::core::CardDefinition::fromJSON(badJsonKind).has_value());
}

TEST(BoardEntities, EntityCardEntersBoardAndStaticTriggerFiresFromBoard) {
    auto sentinel = entityCard(
        "sentinel", 3, 0,
        {makeTrigger("turn_start", "self", {makeEffect("damage", 1, "enemy")})});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {sentinel, idle},
        {voyabon::core::Deck("deck-1", {{"sentinel", 1}}),
         voyabon::core::Deck("deck-2", {{"idle", 2}})});
    auto config = makeInteractionConfig(20, 1, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());

    auto afterSentinel = voyabon::duel::applyAction(
        *initial, playFromHand(*initial, 0, "sentinel"), project);
    ASSERT_TRUE(afterSentinel.has_value()) << afterSentinel.error().toJSON().dump();
    EXPECT_EQ(afterSentinel->tickCount, 1u);
    EXPECT_TRUE(afterSentinel->players[0].played.empty());
    ASSERT_EQ(afterSentinel->players[0].board.size(), 1u);
    EXPECT_EQ(afterSentinel->players[0].board[0].cardId, "sentinel");
    EXPECT_EQ(afterSentinel->players[0].board[0].health, 3);
    EXPECT_EQ(afterSentinel->players[0].board[0].instanceId,
              initial->players[0].hand[0].instanceId);
    EXPECT_EQ(afterSentinel->currentPlayer, 1);
    // P2's turn started, but the controller-scoped trigger does not match P2.
    EXPECT_EQ(afterSentinel->players[1].hp, 20);

    // P2 ends the turn; P1's turn_start fires the board trigger for 1 damage.
    auto afterEnd = voyabon::duel::applyAction(
        *afterSentinel, voyabon::duel::DuelAction{voyabon::duel::DuelActionType::EndTurn}, project);
    ASSERT_TRUE(afterEnd.has_value());
    EXPECT_EQ(afterEnd->currentPlayer, 0);
    EXPECT_EQ(afterEnd->players[1].hp, 19);
    EXPECT_TRUE(afterEnd->stack.empty());
}

TEST(BoardEntities, EntityDamageHealDestroyAndExileZones) {
    auto golem = entityCard("golem", 3);
    auto lash = voyabon::core::CardDefinition(
        "lash", "Lash", 0, {makeTargetEffect("damage", 2, "enemy_entity")});
    auto mend = voyabon::core::CardDefinition(
        "mend", "Mend", 0, {makeTargetEffect("heal", 2, "self_entity")});
    auto sunder = voyabon::core::CardDefinition(
        "sunder", "Sunder", 0, {makeDestroyLike("destroy", "enemy_entity")});
    auto banish = voyabon::core::CardDefinition(
        "banish", "Banish", 0, {makeDestroyLike("exile", "enemy_entity")});
    auto project = voyabon::core::Project(
        "CardForge", "0.1.0", {golem, lash, mend, sunder, banish},
        voyabon::core::MatchConfig{2, 32},
        {voyabon::core::Deck("deck-1", {{"golem", 1}}),
         voyabon::core::Deck("deck-2", {{"golem", 1}})});
    auto config = makeInteractionConfig(20, 1, 0);

    // Damage an enemy entity (3 -> 1) via an explicit target action.
    {
        auto state = baseBoardState(project, config);
        state.players[0].hand = {{101, "lash"}};
        state.players[1].board = {{201, "golem", 3}};
        auto actions = voyabon::duel::getLegalActions(state, project);
        ASSERT_EQ(actions.size(), 2u);  // one targeted play + end turn
        EXPECT_EQ(actions[0].cardId, "lash");
        EXPECT_EQ(actions[0].targetInstanceId, 201u);
        auto after = voyabon::duel::applyAction(state, actions[0], project);
        ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
        ASSERT_EQ(after->players[1].board.size(), 1u);
        EXPECT_EQ(after->players[1].board[0].health, 1);
        EXPECT_TRUE(after->players[1].graveyard.empty());
    }

    // Lethal entity damage destroys it into the controller's graveyard, and
    // its static abilities stop applying.
    {
        auto state = baseBoardState(project, config);
        state.players[0].hand = {{101, "lash"}};
        state.players[1].board = {{201, "golem", 1}};
        auto after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "lash", 101, 201}, project);
        ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
        EXPECT_TRUE(after->players[1].board.empty());
        ASSERT_EQ(after->players[1].graveyard.size(), 1u);
        EXPECT_EQ(after->players[1].graveyard[0].instanceId, 201u);
        EXPECT_EQ(after->players[1].graveyard[0].cardId, "golem");
    }

    // Heal an own entity, capped at the card definition's health.
    {
        auto state = baseBoardState(project, config);
        state.players[0].hand = {{101, "mend"}};
        state.players[0].board = {{201, "golem", 1}};
        auto after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "mend", 101, 201}, project);
        ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
        ASSERT_EQ(after->players[0].board.size(), 1u);
        EXPECT_EQ(after->players[0].board[0].health, 3);

        auto fullState = state;
        fullState.players[0].board[0].health = 3;
        auto fullHeal = voyabon::duel::applyAction(
            fullState, {voyabon::duel::DuelActionType::PlayCard, "mend", 101, 201}, project);
        ASSERT_TRUE(fullHeal.has_value());
        EXPECT_EQ(fullHeal->players[0].board[0].health, 3);
    }

    // Destroy moves the entity to the graveyard; exile moves it to exile.
    {
        auto state = baseBoardState(project, config);
        state.players[0].hand = {{101, "sunder"}, {102, "banish"}};
        state.players[1].board = {{201, "golem", 3}, {202, "golem", 3}};
        auto afterDestroy = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "sunder", 101, 201}, project);
        ASSERT_TRUE(afterDestroy.has_value()) << afterDestroy.error().toJSON().dump();
        EXPECT_EQ(afterDestroy->players[1].board.size(), 1u);
        EXPECT_EQ(afterDestroy->players[1].board[0].instanceId, 202u);
        ASSERT_EQ(afterDestroy->players[1].graveyard.size(), 1u);
        EXPECT_EQ(afterDestroy->players[1].graveyard[0].instanceId, 201u);

        auto state2 = baseBoardState(project, config);
        state2.players[0].hand = {{102, "banish"}};
        state2.players[1].board = {{201, "golem", 3}};
        auto afterExile = voyabon::duel::applyAction(
            state2, {voyabon::duel::DuelActionType::PlayCard, "banish", 102, 201}, project);
        ASSERT_TRUE(afterExile.has_value()) << afterExile.error().toJSON().dump();
        EXPECT_TRUE(afterExile->players[1].board.empty());
        EXPECT_TRUE(afterExile->players[1].graveyard.empty());
        ASSERT_EQ(afterExile->players[1].exile.size(), 1u);
        EXPECT_EQ(afterExile->players[1].exile[0].instanceId, 201u);
    }
}

TEST(BoardEntities, ExplicitTargetingValidationAndFizzle) {
    auto golem = entityCard("golem", 3);
    auto lash = entityCard("lash", 1, 0, {makeTargetEffect("damage", 5, "enemy_entity")});
    lash.kind = "spell";
    lash.health = 0;
    lash.timing = "instant";
    auto banishSelf = voyabon::core::CardDefinition(
        "banish", "Banish", 0, {makeDestroyLike("exile", "self_entity")});
    banishSelf.timing = "instant";
    auto spark = voyabon::core::CardDefinition(
        "spark", "Spark", 0, {makeEffect("damage", 2, "enemy")});
    auto project = voyabon::core::Project(
        "CardForge", "0.1.0", {golem, lash, banishSelf, spark},
        voyabon::core::MatchConfig{2, 32},
        {voyabon::core::Deck("deck-1", {{"golem", 1}}),
         voyabon::core::Deck("deck-2", {{"golem", 1}})});
    auto config = makeInteractionConfig(20, 1, 0);

    // A target-requiring card is illegal without enemy board entities; each
    // enemy entity yields one legal play action in board order.
    {
        auto state = baseBoardState(project, config);
        state.players[0].hand = {{101, "lash"}, {102, "spark"}};
        auto actions = voyabon::duel::getLegalActions(state, project);
        bool sawLash = false;
        bool sawSpark = false;
        bool sawEnd = false;
        for (const auto& action : actions) {
            if (action.type == voyabon::duel::DuelActionType::PlayCard) {
                if (action.cardId == "lash") sawLash = true;
                if (action.cardId == "spark") {
                    sawSpark = true;
                    EXPECT_EQ(action.targetInstanceId, 0u);
                }
            } else if (action.type == voyabon::duel::DuelActionType::EndTurn) {
                sawEnd = true;
            }
        }
        EXPECT_FALSE(sawLash);
        EXPECT_TRUE(sawSpark);
        EXPECT_TRUE(sawEnd);

        state.players[1].board = {{201, "golem", 3}, {202, "golem", 3}};
        actions = voyabon::duel::getLegalActions(state, project);
        std::vector<std::uint32_t> lashTargets;
        for (const auto& action : actions) {
            if (action.type == voyabon::duel::DuelActionType::PlayCard &&
                action.cardId == "lash") {
                lashTargets.push_back(action.targetInstanceId);
            }
        }
        ASSERT_EQ(lashTargets.size(), 2u);
        EXPECT_EQ(lashTargets[0], 201u);
        EXPECT_EQ(lashTargets[1], 202u);
    }

    // Missing, unknown, or spurious target ids are structured errors.
    {
        auto state = baseBoardState(project, config);
        state.players[0].hand = {{101, "lash"}};
        state.players[1].board = {{201, "golem", 3}};
        auto missing = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "lash", 101, 0}, project);
        ASSERT_FALSE(missing.has_value());
        EXPECT_EQ(missing.error().code, "invalid-target");

        auto wrong = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "lash", 101, 999}, project);
        ASSERT_FALSE(wrong.has_value());
        EXPECT_EQ(wrong.error().code, "invalid-target");

        auto spuriousState = baseBoardState(project, config);
        spuriousState.players[0].hand = {{102, "spark"}};
        auto spurious = voyabon::duel::applyAction(
            spuriousState, {voyabon::duel::DuelActionType::PlayCard, "spark", 102, 201}, project);
        ASSERT_FALSE(spurious.has_value());
        EXPECT_EQ(spurious.error().code, "invalid-target");
    }

    // A card may not mix self_entity and enemy_entity immediate targets.
    {
        auto mixed = voyabon::core::CardDefinition(
            "mixed", "Mixed", 0,
            {makeTargetEffect("damage", 1, "self_entity"),
             makeTargetEffect("damage", 1, "enemy_entity")});
        auto result = voyabon::duel::parseCardEffects(mixed);
        ASSERT_FALSE(result.has_value());
        EXPECT_EQ(result.error().code, "invalid-target");
    }

    // Target fizzles when it leaves the board before the effect resolves:
    // P1 plays a targeted instant, P2 responds by exiling their own golem, and
    // the LIFO resolution then leaves P1's effect with no target.
    {
        auto state = baseBoardState(project, config);
        state.players[0].hand = {{101, "lash"}};
        state.players[1].hand = {{102, "banish"}};
        state.players[1].board = {{201, "golem", 3}};
        auto afterLash = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "lash", 101, 201}, project);
        ASSERT_TRUE(afterLash.has_value()) << afterLash.error().toJSON().dump();
        ASSERT_EQ(afterLash->stack.size(), 1u);
        EXPECT_EQ(afterLash->priorityPlayer, 1);
        EXPECT_EQ(afterLash->stack.back().targetInstanceId, 201u);

        auto actions = voyabon::duel::getLegalActions(*afterLash, project);
        bool sawBanish = false;
        for (const auto& action : actions) {
            if (action.type == voyabon::duel::DuelActionType::PlayCard &&
                action.cardId == "banish") {
                EXPECT_EQ(action.targetInstanceId, 201u);
                sawBanish = true;
            }
        }
        ASSERT_TRUE(sawBanish);
        auto afterBanish = voyabon::duel::applyAction(
            *afterLash, {voyabon::duel::DuelActionType::PlayCard, "banish", 102, 201}, project);
        ASSERT_TRUE(afterBanish.has_value()) << afterBanish.error().toJSON().dump();
        EXPECT_TRUE(afterBanish->stack.empty());
        EXPECT_TRUE(afterBanish->players[1].board.empty());
        ASSERT_EQ(afterBanish->players[1].exile.size(), 1u);
        EXPECT_EQ(afterBanish->players[1].exile[0].instanceId, 201u);
        EXPECT_EQ(afterBanish->players[1].hp, 20);
        EXPECT_TRUE(afterBanish->players[1].graveyard.empty());
    }
}

TEST(BoardEntities, DiscardMovesNewestCardsToDiscardZone) {
    auto forbid = voyabon::core::CardDefinition(
        "forbid", "Forbid", 0,
        {voyabon::core::EffectRecord("discard", nlohmann::json{{"amount", 2}})});
    auto selfDiscard = voyabon::core::CardDefinition(
        "self_discard", "Self Discard", 0,
        {voyabon::core::EffectRecord("discard",
                                     nlohmann::json{{"amount", 5}, {"target", "self"}})});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = voyabon::core::Project(
        "CardForge", "0.1.0", {forbid, selfDiscard, idle},
        voyabon::core::MatchConfig{2, 32},
        {voyabon::core::Deck("deck-1", {{"idle", 1}}),
         voyabon::core::Deck("deck-2", {{"idle", 1}})});
    auto config = makeInteractionConfig(20, 1, 0);
    auto state = baseBoardState(project, config);
    state.players[0].hand = {{101, "forbid"}};
    state.players[1].hand = {{201, "idle"}, {202, "idle"}, {203, "idle"}};
    auto after = voyabon::duel::applyAction(
        state, {voyabon::duel::DuelActionType::PlayCard, "forbid", 101}, project);
    ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
    ASSERT_EQ(after->players[1].hand.size(), 1u);
    EXPECT_EQ(after->players[1].hand[0].instanceId, 201u);
    ASSERT_EQ(after->players[1].discard.size(), 2u);
    EXPECT_EQ(after->players[1].discard[0].instanceId, 203u);
    EXPECT_EQ(after->players[1].discard[1].instanceId, 202u);
    EXPECT_EQ(voyabon::duel::cardEffectSummary(project, "forbid").discard, 2);

    auto selfState = baseBoardState(project, config);
    selfState.players[0].hand = {{101, "self_discard"}, {102, "idle"}};
    auto selfAfter = voyabon::duel::applyAction(
        selfState, {voyabon::duel::DuelActionType::PlayCard, "self_discard", 101}, project);
    ASSERT_TRUE(selfAfter.has_value()) << selfAfter.error().toJSON().dump();
    EXPECT_TRUE(selfAfter->players[0].hand.empty());
    ASSERT_EQ(selfAfter->players[0].discard.size(), 1u);
    EXPECT_EQ(selfAfter->players[0].discard[0].instanceId, 102u);
}

TEST(BoardEntities, SelfDiscardPolicyScoresPostPlayHandCount) {
    auto tax = voyabon::core::CardDefinition(
        "tax", "Tax", 0,
        {makeEffect("damage", 1, "enemy"),
         voyabon::core::EffectRecord("discard",
                                     nlohmann::json{{"amount", 2}, {"target", "self"}})});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = voyabon::core::Project(
        "CardForge", "0.1.0", {tax, idle}, voyabon::core::MatchConfig{2, 32},
        {voyabon::core::Deck("deck-1", {{"idle", 1}}),
         voyabon::core::Deck("deck-2", {{"idle", 1}})});
    auto state = baseBoardState(project, makeInteractionConfig(20, 1, 0));
    state.players[0].mana = 0;
    state.players[0].hand = {{101, "tax"}, {102, "idle"}};

    // Old scoring used the pre-play hand size (2), giving 2 - 2 = 0 and
    // passing; the post-play hand has one card, so 2 - 1 = 1 and the policy plays.
    const auto chosen = voyabon::duel::chooseAction(state, project);
    ASSERT_EQ(chosen.type, voyabon::duel::DuelActionType::PlayCard);
    EXPECT_EQ(chosen.cardId, "tax");
    EXPECT_EQ(chosen.instanceId, 101u);
    auto after = voyabon::duel::applyAction(state, chosen, project);
    ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
    EXPECT_EQ(after->players[1].hp, 19);
    EXPECT_TRUE(after->players[0].hand.empty());
    ASSERT_EQ(after->players[0].discard.size(), 1u);
    EXPECT_EQ(after->players[0].discard[0].instanceId, 102u);
}

TEST(Expressiveness, EffectCapBoundsDestroyAndExileCounts) {
    std::vector<voyabon::core::EffectRecord> destroys;
    destroys.reserve(voyabon::duel::kMaxCardEffects + 1);
    for (std::size_t i = 0; i <= voyabon::duel::kMaxCardEffects; ++i) {
        destroys.push_back(makeDestroyLike("destroy", "enemy_entity"));
    }
    auto tooManyDestroy = voyabon::core::CardDefinition("destroyer", "Destroyer", 0, destroys);
    auto destroyResult = voyabon::duel::parseCardEffects(tooManyDestroy);
    ASSERT_FALSE(destroyResult.has_value());
    EXPECT_EQ(destroyResult.error().code, "too-many-effects");

    std::vector<voyabon::core::EffectRecord> exiles;
    exiles.reserve(voyabon::duel::kMaxCardEffects + 1);
    for (std::size_t i = 0; i <= voyabon::duel::kMaxCardEffects; ++i) {
        exiles.push_back(makeDestroyLike("exile", "enemy_entity"));
    }
    auto tooManyExile = voyabon::core::CardDefinition("exiler", "Exiler", 0, exiles);
    auto exileResult = voyabon::duel::parseCardEffects(tooManyExile);
    ASSERT_FALSE(exileResult.has_value());
    EXPECT_EQ(exileResult.error().code, "too-many-effects");

    std::vector<voyabon::core::EffectRecord> atCap(
        voyabon::duel::kMaxCardEffects, makeDestroyLike("destroy", "enemy_entity"));
    auto maxCard = voyabon::core::CardDefinition("destroyer", "Destroyer", 0, atCap);
    EXPECT_TRUE(voyabon::duel::parseCardEffects(maxCard).has_value());
    EXPECT_TRUE(voyabon::core::CardDefinition::fromJSON(maxCard.toJSON()).has_value());
    auto jsonCapped = voyabon::core::CardDefinition::fromJSON(tooManyDestroy.toJSON());
    ASSERT_FALSE(jsonCapped.has_value());
    EXPECT_EQ(jsonCapped.error().code, "too-many-effects");

    // Condition-nested destroy/exile effects count toward the same cap.
    std::vector<voyabon::core::EffectRecord> nestedDestroy;
    nestedDestroy.reserve(voyabon::duel::kMaxCardEffects);
    for (std::size_t i = 0; i < voyabon::duel::kMaxCardEffects; ++i) {
        nestedDestroy.push_back(makeDestroyLike("destroy", "enemy_entity"));
    }
    nlohmann::json nestedPayload = nlohmann::json::array();
    for (const auto& effect : nestedDestroy) nestedPayload.push_back(effect.toJSON());
    auto conditionWithCap = voyabon::core::CardDefinition(
        "nested_cap", "Nested Cap", 0,
        {voyabon::core::EffectRecord(
            "condition", nlohmann::json{{"check", "self_controls_entity"},
                                        {"effects", nestedPayload}})});
    EXPECT_TRUE(voyabon::duel::parseCardEffects(conditionWithCap).has_value());
    auto twoConditions = voyabon::core::CardDefinition(
        "nested_over", "Nested Over", 0,
        {voyabon::core::EffectRecord(
             "condition", nlohmann::json{{"check", "self_controls_entity"},
                                         {"effects", nestedPayload}}),
         voyabon::core::EffectRecord(
             "condition", nlohmann::json{{"check", "enemy_controls_entity"},
                                         {"effects", nlohmann::json::array(
                                                         {makeDestroyLike("exile", "enemy_entity")
                                                              .toJSON()})}})});
    auto nestedOverResult = voyabon::duel::parseCardEffects(twoConditions);
    ASSERT_FALSE(nestedOverResult.has_value());
    EXPECT_EQ(nestedOverResult.error().code, "too-many-effects");
}

TEST(BoardEntities, SideboardLoadsIntoStateAndAffectsSeed) {
    auto card = voyabon::core::CardDefinition(
        "spark", "Spark", 0, {makeEffect("damage", 2, "enemy")});
    auto base = voyabon::core::Deck("deck-1", {{"spark", 2}});
    auto withSideboard =
        voyabon::core::Deck("deck-1", {{"spark", 2}}, {{"spark", 3}});
    auto otherDeck = voyabon::core::Deck("deck-2", {{"spark", 2}});
    auto projectWithout = voyabon::core::Project(
        "CardForge", "0.1.0", {card}, voyabon::core::MatchConfig{2, 32}, {base, otherDeck});
    auto projectWith = voyabon::core::Project(
        "CardForge", "0.1.0", {card}, voyabon::core::MatchConfig{2, 32},
        {withSideboard, otherDeck});
    EXPECT_NE(voyabon::core::canonicalDeckString(projectWithout),
              voyabon::core::canonicalDeckString(projectWith));

    auto config = makeInteractionConfig(20, 1, 0);
    auto initial = voyabon::duel::createDuel(projectWith, config);
    ASSERT_TRUE(initial.has_value());
    ASSERT_EQ(initial->players[0].sideboard.size(), 3u);
    EXPECT_EQ(initial->players[0].sideboard[0].instanceId, 3u);
    EXPECT_EQ(initial->players[0].sideboard[1].instanceId, 4u);
    EXPECT_EQ(initial->players[0].sideboard[2].instanceId, 5u);
    EXPECT_EQ(initial->players[0].hand.size(), 1u);
    EXPECT_EQ(initial->players[0].deck.size(), 1u);
    EXPECT_TRUE(initial->players[1].sideboard.empty());

    auto json = initial->toJSON();
    ASSERT_TRUE(json["players"][0].contains("sideboard"));
    EXPECT_EQ(json["players"][0]["sideboard"].size(), 3u);
    auto roundTrip = voyabon::duel::DuelState::fromJSON(json);
    ASSERT_TRUE(roundTrip.has_value());
    EXPECT_EQ(roundTrip->toJSON().dump(), json.dump());
}

TEST(BoardEntities, StateSerializationOmitsEmptyZonesAndRoundTripsBoard) {
    auto golem = entityCard("golem", 3);
    auto lash = voyabon::core::CardDefinition(
        "lash", "Lash", 0, {makeTargetEffect("damage", 2, "enemy_entity")});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = voyabon::core::Project(
        "CardForge", "0.1.0", {golem, lash, idle}, voyabon::core::MatchConfig{2, 32},
        {voyabon::core::Deck("deck-1", {{"golem", 1}}),
         voyabon::core::Deck("deck-2", {{"idle", 1}})});
    auto config = makeInteractionConfig(20, 1, 0);
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());
    const auto initialJson = initial->toJSON();
    for (const char* field : {"board", "graveyard", "exile", "discard", "sideboard"}) {
        EXPECT_FALSE(initialJson["players"][0].contains(field)) << field;
    }

    auto state = baseBoardState(project, config);
    state.players[0].hand = {{101, "lash"}};
    state.players[1].board = {{201, "golem", 3}};
    auto after = voyabon::duel::applyAction(
        state, {voyabon::duel::DuelActionType::PlayCard, "lash", 101, 201}, project);
    ASSERT_TRUE(after.has_value());
    // The lash is a main-phase spell: it resolves into played, the target
    // board now holds the damaged entity, and the target id was on the stack
    // while resolving.
    auto json = after->toJSON();
    ASSERT_TRUE(json["players"][1].contains("board"));
    EXPECT_EQ(json["players"][1]["board"][0]["health"].get<int>(), 1);
    auto parsed = voyabon::duel::DuelState::fromJSON(json);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->toJSON().dump(), json.dump());

    // Stack target_id is emitted only while nonzero and survives round-trip.
    auto midStackState = baseBoardState(project, config);
    midStackState.players[0].hand = {{101, "lash"}};
    midStackState.players[0].mana = 10;
    midStackState.players[1].board = {{201, "golem", 3}};
    // Give P2 an instant so P1's instant lash stays on the stack.
    auto instantIdle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    instantIdle.timing = "instant";
    auto stackProject = voyabon::core::Project(
        "CardForge", "0.1.0", {golem, lash, instantIdle}, voyabon::core::MatchConfig{2, 32},
        {voyabon::core::Deck("deck-1", {{"golem", 1}}),
         voyabon::core::Deck("deck-2", {{"golem", 1}})});
    auto instantLash = lash;
    instantLash.timing = "instant";
    stackProject.cards[1] = instantLash;
    midStackState.players[1].hand = {{202, "idle"}};
    auto stacked = voyabon::duel::applyAction(
        midStackState, {voyabon::duel::DuelActionType::PlayCard, "lash", 101, 201}, stackProject);
    ASSERT_TRUE(stacked.has_value()) << stacked.error().toJSON().dump();
    ASSERT_EQ(stacked->stack.size(), 1u);
    const auto stackJson = stacked->toJSON();
    ASSERT_TRUE(stackJson.contains("stack"));
    EXPECT_EQ(stackJson["stack"][0]["target_id"].get<std::uint32_t>(), 201u);
    auto stackParsed = voyabon::duel::DuelState::fromJSON(stackJson);
    ASSERT_TRUE(stackParsed.has_value());
    EXPECT_EQ(stackParsed->toJSON().dump(), stackJson.dump());

    // Malformed board/zone fields return structured errors.
    auto badBoard = json;
    badBoard["players"][1]["board"][0]["health"] = 0;
    auto badBoardResult = voyabon::duel::DuelState::fromJSON(badBoard);
    ASSERT_FALSE(badBoardResult.has_value());
    EXPECT_EQ(badBoardResult.error().code, "invalid-type");

    auto duplicateBoard = json;
    duplicateBoard["players"][1]["board"].push_back(json["players"][1]["board"][0]);
    auto dupResult = voyabon::duel::DuelState::fromJSON(duplicateBoard);
    ASSERT_FALSE(dupResult.has_value());
    EXPECT_EQ(dupResult.error().code, "invalid-state");

    auto zeroIdBoard = json;
    zeroIdBoard["players"][1]["board"][0]["instance_id"] = 0;
    auto zeroIdResult = voyabon::duel::DuelState::fromJSON(zeroIdBoard);
    ASSERT_FALSE(zeroIdResult.has_value());
    EXPECT_EQ(zeroIdResult.error().code, "out-of-range");

    auto crossBoardDuplicate = json;
    crossBoardDuplicate["players"][0]["board"] =
        nlohmann::json::array({json["players"][1]["board"][0]});
    auto crossBoardResult = voyabon::duel::DuelState::fromJSON(crossBoardDuplicate);
    ASSERT_FALSE(crossBoardResult.has_value());
    EXPECT_EQ(crossBoardResult.error().code, "invalid-state");

    auto zeroHandId = json;
    zeroHandId["players"][0]["hand"] =
        nlohmann::json::array({nlohmann::json{{"card_id", "golem"}, {"instance_id", 0}}});
    auto zeroHandResult = voyabon::duel::DuelState::fromJSON(zeroHandId);
    ASSERT_FALSE(zeroHandResult.has_value());
    EXPECT_EQ(zeroHandResult.error().code, "out-of-range");

    auto zeroStackId = stackJson;
    zeroStackId["stack"][0]["instance_id"] = 0;
    auto zeroStackResult = voyabon::duel::DuelState::fromJSON(zeroStackId);
    ASSERT_FALSE(zeroStackResult.has_value());
    EXPECT_EQ(zeroStackResult.error().code, "out-of-range");

    auto badZone = json;
    badZone["players"][1]["graveyard"] = "none";
    auto badZoneResult = voyabon::duel::DuelState::fromJSON(badZone);
    ASSERT_FALSE(badZoneResult.has_value());
    EXPECT_EQ(badZoneResult.error().code, "invalid-type");

    auto tooMany = json;
    tooMany["players"][1]["board"] = nlohmann::json::array();
    for (std::size_t i = 0; i <= voyabon::duel::kMaxBoardEntities; ++i) {
        tooMany["players"][1]["board"].push_back(
            nlohmann::json{{"card_id", "golem"}, {"health", 3}, {"instance_id", i + 1}});
    }
    auto tooManyResult = voyabon::duel::DuelState::fromJSON(tooMany);
    ASSERT_FALSE(tooManyResult.has_value());
    EXPECT_EQ(tooManyResult.error().code, "out-of-range");
}

TEST(BoardEntities, ContinuousModifierFromBoardAndDeterministicPolicy) {
    auto lord = entityCard("lord", 2, 0, {makeContinuous("damage", 1, "enemy")});
    auto spark = voyabon::core::CardDefinition(
        "spark", "Spark", 0, {makeEffect("damage", 2, "enemy")});
    auto lash = voyabon::core::CardDefinition(
        "lash", "Lash", 0, {makeTargetEffect("damage", 2, "enemy_entity")});
    auto golem = entityCard("golem", 3);
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = voyabon::core::Project(
        "CardForge", "0.1.0", {lord, spark, golem, idle}, voyabon::core::MatchConfig{2, 8},
        {voyabon::core::Deck("deck-1", {{"golem", 1}, {"spark", 1}}),
         voyabon::core::Deck("deck-2", {{"golem", 1}, {"idle", 1}})});
    auto config = makeInteractionConfig(20, 2, 0);
    config.manaPerTurn = 0;
    config.manaCap = 10;
    auto state = baseBoardState(project, config);
    state.players[0].board = {{301, "lord", 2}};
    state.players[0].hand = {{101, "spark"}};
    auto after = voyabon::duel::applyAction(
        state, {voyabon::duel::DuelActionType::PlayCard, "spark", 101}, project);
    ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
    // Spark's 2 damage plus the board lord's +1 continuous modifier.
    EXPECT_EQ(after->players[1].hp, 17);

    // Deterministic full run: the policy plays entities and chooses a target
    // for entity-targeting cards; replay entries carry the chosen target id.
    auto runProject = voyabon::core::Project(
        "CardForge", "0.1.0", {golem, spark, lash, idle}, voyabon::core::MatchConfig{2, 12},
        {voyabon::core::Deck("deck-1", {{"golem", 1}, {"lash", 1}}),
         voyabon::core::Deck("deck-2", {{"golem", 1}, {"idle", 1}})});
    auto runConfig = makeInteractionConfig(20, 2, 0);
    runConfig.manaCap = 10;
    const auto first = voyabon::duel::runDuel(runProject, runConfig);
    const auto second = voyabon::duel::runDuel(runProject, runConfig);
    ASSERT_TRUE(first.ok);
    ASSERT_TRUE(second.ok);
    EXPECT_EQ(first.toJSON().dump(), second.toJSON().dump());
    bool sawEntityPlay = false;
    bool sawTargetedPlay = false;
    for (const auto& entry : first.replay) {
        if (entry.action == "play" && (entry.cardId == "golem" || entry.cardId == "lord")) {
            sawEntityPlay = true;
        }
        if (entry.targetInstanceId != 0) sawTargetedPlay = true;
    }
    EXPECT_TRUE(sawEntityPlay);
    EXPECT_TRUE(sawTargetedPlay);
}



// --- Card expressiveness: conditions, alternative costs, keywords (P12.4) ---

namespace {

voyabon::core::EffectRecord makeCondition(const std::string& check,
                                          std::int32_t value,
                                          const std::vector<voyabon::core::EffectRecord>& nested,
                                          bool withValue = true) {
    nlohmann::json payload;
    payload["check"] = check;
    if (withValue) payload["value"] = value;
    nlohmann::json effects = nlohmann::json::array();
    for (const auto& effect : nested) effects.push_back(effect.toJSON());
    payload["effects"] = std::move(effects);
    return voyabon::core::EffectRecord("condition", std::move(payload));
}

voyabon::core::EffectRecord makeKeyword(const std::string& name, std::int32_t amount = 0) {
    nlohmann::json payload{{"name", name}};
    if (name == "ward") payload["amount"] = amount;
    return voyabon::core::EffectRecord("keyword", std::move(payload));
}

voyabon::duel::DuelState conditionState(const voyabon::core::Project& project) {
    auto config = makeInteractionConfig(20, 1, 0);
    auto state = baseBoardState(project, config);
    for (auto& player : state.players) {
        player.hp = 20;
        player.mana = 0;
        player.maxMana = 0;
    }
    state.currentPlayer = 0;
    state.priorityPlayer = 0;
    state.stack.clear();
    return state;
}

}  // namespace

TEST(Expressiveness, ConditionChecksEvaluateAgainstResolutionState) {
    auto low_hp = voyabon::core::CardDefinition(
        "low_hp", "Low HP", 0,
        {makeCondition("self_hp_at_most", 10, {makeEffect("damage", 3, "enemy")})});
    auto enemy_low = voyabon::core::CardDefinition(
        "enemy_low", "Enemy Low", 0,
        {makeCondition("enemy_hp_at_most", 5, {makeEffect("damage", 4, "enemy")})});
    auto own_entity = voyabon::core::CardDefinition(
        "own_entity", "Own Entity", 0,
        {makeCondition("self_controls_entity", 0, {makeEffect("draw", 1, "self")}, false)});
    auto enemy_entity = voyabon::core::CardDefinition(
        "enemy_entity", "Enemy Entity", 0,
        {makeCondition("enemy_controls_entity", 0, {makeEffect("damage", 2, "enemy")}, false)});
    auto own_hand = voyabon::core::CardDefinition(
        "own_hand", "Own Hand", 0,
        {makeCondition("self_hand_at_least", 1, {makeEffect("heal", 4, "self")})});
    auto enemy_hand = voyabon::core::CardDefinition(
        "enemy_hand", "Enemy Hand", 0,
        {makeCondition("enemy_hand_at_least", 2, {makeEffect("damage", 2, "enemy")})});
    auto golem = entityCard("golem", 2);
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {low_hp, enemy_low, own_entity, enemy_entity, own_hand, enemy_hand, golem, idle},
        {voyabon::core::Deck("deck-1", {{"idle", 4}}),
         voyabon::core::Deck("deck-2", {{"idle", 4}})});

    // self_hp_at_most: false at 12, true at 10.
    {
        auto state = conditionState(project);
        state.players[0].hand = {{101, "low_hp"}};
        state.players[0].hp = 12;
        auto after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "low_hp", 101}, project);
        ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
        EXPECT_EQ(after->players[1].hp, 20);
        state.players[0].hp = 10;
        after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "low_hp", 101}, project);
        ASSERT_TRUE(after.has_value());
        EXPECT_EQ(after->players[1].hp, 17);
    }

    // enemy_hp_at_most: false at 6, true at 5.
    {
        auto state = conditionState(project);
        state.players[0].hand = {{101, "enemy_low"}};
        state.players[1].hp = 6;
        auto after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "enemy_low", 101}, project);
        ASSERT_TRUE(after.has_value());
        EXPECT_EQ(after->players[1].hp, 6);
        state.players[1].hp = 5;
        after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "enemy_low", 101}, project);
        ASSERT_TRUE(after.has_value());
        EXPECT_EQ(after->players[1].hp, 1);
    }

    // self_controls_entity gates a draw.
    {
        auto state = conditionState(project);
        state.players[0].hand = {{101, "own_entity"}};
        state.players[0].deck = {{200, "idle"}};
        auto after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "own_entity", 101}, project);
        ASSERT_TRUE(after.has_value());
        EXPECT_TRUE(after->players[0].hand.empty());
        state.players[0].board = {{301, "golem", 2}};
        after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "own_entity", 101}, project);
        ASSERT_TRUE(after.has_value());
        EXPECT_EQ(after->players[0].hand.size(), 1u);
    }

    // enemy_controls_entity gates enemy damage.
    {
        auto state = conditionState(project);
        state.players[0].hand = {{101, "enemy_entity"}};
        auto after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "enemy_entity", 101}, project);
        ASSERT_TRUE(after.has_value());
        EXPECT_EQ(after->players[1].hp, 20);
        state.players[1].board = {{401, "golem", 2}};
        after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "enemy_entity", 101}, project);
        ASSERT_TRUE(after.has_value());
        EXPECT_EQ(after->players[1].hp, 18);
    }

    // self_hand_at_least counts the hand after the played card leaves it.
    {
        auto state = conditionState(project);
        state.players[0].hand = {{101, "own_hand"}};
        state.players[0].hp = 10;
        auto after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "own_hand", 101}, project);
        ASSERT_TRUE(after.has_value());
        EXPECT_EQ(after->players[0].hp, 10);
        state.players[0].hand = {{101, "own_hand"}, {102, "idle"}};
        after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "own_hand", 101}, project);
        ASSERT_TRUE(after.has_value());
        EXPECT_EQ(after->players[0].hp, 14);
    }

    // enemy_hand_at_least gates damage.
    {
        auto state = conditionState(project);
        state.players[0].hand = {{101, "enemy_hand"}};
        state.players[1].hand = {{201, "idle"}};
        auto after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "enemy_hand", 101}, project);
        ASSERT_TRUE(after.has_value());
        EXPECT_EQ(after->players[1].hp, 20);
        state.players[1].hand = {{201, "idle"}, {202, "idle"}};
        after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "enemy_hand", 101}, project);
        ASSERT_TRUE(after.has_value());
        EXPECT_EQ(after->players[1].hp, 18);
    }
}

TEST(Expressiveness, ConditionNestedEntityTargetsAndSummary) {
    auto trap = voyabon::core::CardDefinition(
        "trap", "Trap", 0,
        {makeCondition("enemy_hp_at_most", 10,
                       {makeTargetEffect("damage", 2, "enemy_entity")})});
    auto golem = entityCard("golem", 3);
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {trap, golem, idle},
        {voyabon::core::Deck("deck-1", {{"idle", 4}}),
         voyabon::core::Deck("deck-2", {{"idle", 4}})});

    auto parsed = voyabon::duel::parseCardEffects(trap);
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toJSON().dump();
    const auto target = voyabon::duel::cardEntityTarget(*parsed);
    ASSERT_TRUE(target.has_value());
    EXPECT_EQ(*target, voyabon::duel::EffectTarget::EnemyEntity);
    const auto totals = voyabon::duel::sumEffects(*parsed);
    EXPECT_EQ(totals.entityDamage, 2);
    const auto summary = voyabon::duel::cardEffectSummary(project, "trap");
    EXPECT_EQ(summary.entityDamage, 2);

    // No enemy entity: the card has no legal play action.
    auto state = conditionState(project);
    state.players[0].hand = {{101, "trap"}};
    auto actions = voyabon::duel::getLegalActions(state, project);
    for (const auto& action : actions) {
        EXPECT_NE(action.type, voyabon::duel::DuelActionType::PlayCard);
    }

    // Enemy entity present: legal action targets it and applies damage when true.
    state.players[1].hp = 8;
    state.players[1].board = {{401, "golem", 3}};
    actions = voyabon::duel::getLegalActions(state, project);
    ASSERT_EQ(actions.size(), 2u);
    EXPECT_EQ(actions[0].type, voyabon::duel::DuelActionType::PlayCard);
    EXPECT_EQ(actions[0].targetInstanceId, 401u);
    auto after = voyabon::duel::applyAction(state, actions[0], project);
    ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
    ASSERT_EQ(after->players[1].board.size(), 1u);
    EXPECT_EQ(after->players[1].board[0].health, 1);

    // False condition skips the nested entity damage.
    state.players[1].hp = 11;  // enemy_hp_at_most 10 is now false
    after = voyabon::duel::applyAction(state, actions[0], project);
    ASSERT_TRUE(after.has_value());
    ASSERT_EQ(after->players[1].board.size(), 1u);
    EXPECT_EQ(after->players[1].board[0].health, 3);
}

TEST(Expressiveness, ConditionValidationAndBounds) {
    auto plainCard = [](std::vector<voyabon::core::EffectRecord> effects) {
        return voyabon::core::CardDefinition("test", "Test", 0, std::move(effects));
    };

    // Valid condition parses and preserves nested effects.
    auto valid = voyabon::duel::parseCardEffects(plainCard(
        {makeCondition("self_hp_at_most", 10, {makeEffect("damage", 2, "enemy")})}));
    ASSERT_TRUE(valid.has_value()) << valid.error().toJSON().dump();
    ASSERT_EQ(valid->size(), 1u);
    EXPECT_EQ((*valid)[0].type, voyabon::duel::EffectType::Condition);
    EXPECT_EQ((*valid)[0].conditionCheck, voyabon::duel::ConditionCheck::SelfHpAtMost);
    EXPECT_EQ((*valid)[0].conditionValue, 10);
    ASSERT_EQ((*valid)[0].conditionEffects.size(), 1u);

    auto badCheck = voyabon::duel::parseCardEffects(plainCard(
        {voyabon::core::EffectRecord(
            "condition", nlohmann::json{{"check", "always"}, {"effects", nlohmann::json::array()}})}));
    ASSERT_FALSE(badCheck.has_value());
    EXPECT_EQ(badCheck.error().code, "invalid-type");

    auto missingEffects = voyabon::duel::parseCardEffects(plainCard(
        {voyabon::core::EffectRecord(
            "condition", nlohmann::json{{"check", "self_controls_entity"}})}));
    ASSERT_FALSE(missingEffects.has_value());
    EXPECT_EQ(missingEffects.error().code, "missing-required-field");

    auto emptyEffects = voyabon::duel::parseCardEffects(plainCard(
        {voyabon::core::EffectRecord(
            "condition", nlohmann::json{{"check", "self_controls_entity"},
                                        {"effects", nlohmann::json::array()}})}));
    ASSERT_FALSE(emptyEffects.has_value());
    EXPECT_EQ(emptyEffects.error().code, "missing-required-field");

    auto missingValue = voyabon::duel::parseCardEffects(plainCard(
        {makeCondition("self_hp_at_most", 0,
                       {makeEffect("damage", 1, "enemy")}, /*withValue=*/false)}));
    ASSERT_FALSE(missingValue.has_value());
    EXPECT_EQ(missingValue.error().code, "invalid-type");

    auto valueOnControls = voyabon::duel::parseCardEffects(plainCard(
        {makeCondition("self_controls_entity", 3,
                       {makeEffect("draw", 1, "self")}, /*withValue=*/true)}));
    ASSERT_FALSE(valueOnControls.has_value());
    EXPECT_EQ(valueOnControls.error().code, "invalid-type");

    auto valueOutOfRange = voyabon::duel::parseCardEffects(plainCard(
        {makeCondition("self_hp_at_most", -1, {makeEffect("damage", 1, "enemy")})}));
    ASSERT_FALSE(valueOutOfRange.has_value());
    EXPECT_EQ(valueOutOfRange.error().code, "out-of-range");

    auto nestedTrigger = voyabon::duel::parseCardEffects(plainCard(
        {makeCondition("self_controls_entity", 0,
                       {makeTrigger("turn_start", "self", {makeEffect("draw", 1, "self")})},
                       false)}));
    ASSERT_FALSE(nestedTrigger.has_value());
    EXPECT_EQ(nestedTrigger.error().code, "invalid-type");

    auto nestedCondition = voyabon::duel::parseCardEffects(plainCard(
        {makeCondition("self_controls_entity", 0,
                       {makeCondition("self_hp_at_most", 5,
                                      {makeEffect("damage", 1, "enemy")})},
                       false)}));
    ASSERT_FALSE(nestedCondition.has_value());
    EXPECT_EQ(nestedCondition.error().code, "invalid-type");

    auto nestedKeyword = voyabon::duel::parseCardEffects(plainCard(
        {makeCondition("self_controls_entity", 0, {makeKeyword("lifesteal")}, false)}));
    ASSERT_FALSE(nestedKeyword.has_value());
    EXPECT_EQ(nestedKeyword.error().code, "invalid-type");

    // Cumulative bounds include condition-nested effects.
    const std::int32_t half = voyabon::duel::kMaxDamage / 2 + 1;
    auto overBound = voyabon::duel::parseCardEffects(plainCard(
        {makeEffect("damage", half, "enemy"),
         makeCondition("self_hp_at_most", 10, {makeEffect("damage", half, "enemy")})}));
    ASSERT_FALSE(overBound.has_value());
    EXPECT_EQ(overBound.error().code, "out-of-range");

    // Mixed entity scopes across top-level and condition effects are rejected.
    auto mixed = voyabon::duel::parseCardEffects(plainCard(
        {makeTargetEffect("damage", 1, "self_entity"),
         makeCondition("self_hp_at_most", 10,
                       {makeTargetEffect("damage", 1, "enemy_entity")})}));
    ASSERT_FALSE(mixed.has_value());
    EXPECT_EQ(mixed.error().code, "invalid-target");
}

TEST(Expressiveness, AlternativeCostPaymentsChargedAtPlayTime) {
    auto blood = voyabon::core::CardDefinition(
        "blood", "Blood", 4, {makeEffect("damage", 6, "enemy")});
    blood.alternativeCost = nlohmann::json{{"type", "life"}, {"amount", 3}};
    auto toll = voyabon::core::CardDefinition(
        "toll", "Toll", 4, {makeEffect("draw", 1, "self")});
    toll.alternativeCost = nlohmann::json{{"type", "discard"}, {"amount", 1}};
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {blood, toll, idle},
        {voyabon::core::Deck("deck-1", {{"idle", 4}}),
         voyabon::core::Deck("deck-2", {{"idle", 4}})});

    // Life payment: HP decreases, mana is untouched, effects resolve.
    {
        auto state = conditionState(project);
        state.players[0].hp = 10;
        state.players[0].mana = 0;
        state.players[0].hand = {{101, "blood"}};
        voyabon::duel::DuelAction action{voyabon::duel::DuelActionType::PlayCard, "blood", 101, 0,
                                         true};
        EXPECT_TRUE(action.toJSON().contains("alternative_cost"));
        auto after = voyabon::duel::applyAction(state, action, project);
        ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
        EXPECT_EQ(after->players[0].hp, 7);
        EXPECT_EQ(after->players[0].mana, 0u);
        EXPECT_EQ(after->players[1].hp, 14);
    }

    // Paying life must leave the player above 0 HP.
    {
        auto state = conditionState(project);
        state.players[0].hp = 3;
        state.players[0].hand = {{101, "blood"}};
        auto after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "blood", 101, 0, true}, project);
        ASSERT_FALSE(after.has_value());
        EXPECT_EQ(after.error().code, "insufficient-resource");
        state.players[0].hp = 4;
        after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "blood", 101, 0, true}, project);
        ASSERT_TRUE(after.has_value());
        EXPECT_EQ(after->players[0].hp, 1);
    }

    // Discard payment: discards the newest other hand card, draws from deck.
    {
        auto state = conditionState(project);
        state.players[0].mana = 0;
        state.players[0].hand = {{101, "toll"}, {102, "idle"}};
        state.players[0].deck = {{201, "idle"}};
        auto after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "toll", 101, 0, true}, project);
        ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
        EXPECT_EQ(after->players[0].mana, 0u);
        ASSERT_EQ(after->players[0].discard.size(), 1u);
        EXPECT_EQ(after->players[0].discard[0].instanceId, 102u);
        ASSERT_EQ(after->players[0].hand.size(), 1u);
        EXPECT_EQ(after->players[0].hand[0].instanceId, 201u);

        // No other card to discard: rejected.
        state.players[0].hand = {{101, "toll"}};
        auto denied = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "toll", 101, 0, true}, project);
        ASSERT_FALSE(denied.has_value());
        EXPECT_EQ(denied.error().code, "insufficient-resource");
    }

    // Requesting an alternative cost on a card that has none is rejected.
    {
        auto state = conditionState(project);
        state.players[0].hand = {{101, "idle"}};
        auto denied = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "idle", 101, 0, true}, project);
        ASSERT_FALSE(denied.has_value());
        EXPECT_EQ(denied.error().code, "invalid-action");
    }

    // Canonical JSON omits the field for legacy cards and round-trips it.
    EXPECT_FALSE(idle.toJSON().contains("alternative_cost"));
    const auto bloodJson = blood.toJSON();
    ASSERT_TRUE(bloodJson.contains("alternative_cost"));
    auto roundTrip = voyabon::core::CardDefinition::fromJSON(bloodJson);
    ASSERT_TRUE(roundTrip.has_value());
    EXPECT_EQ(roundTrip->alternativeCost.dump(),
              nlohmann::json({{"type", "life"}, {"amount", 3}}).dump());
    auto badType = bloodJson;
    badType["alternative_cost"] = "life";
    EXPECT_FALSE(voyabon::core::CardDefinition::fromJSON(badType).has_value());
}

TEST(Expressiveness, AlternativeCostLegalityAndPolicyPreference) {
    auto blood = voyabon::core::CardDefinition(
        "blood", "Blood", 4, {makeEffect("damage", 6, "enemy")});
    blood.alternativeCost = nlohmann::json{{"type", "life"}, {"amount", 3}};
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {blood, idle},
        {voyabon::core::Deck("deck-1", {{"idle", 4}}),
         voyabon::core::Deck("deck-2", {{"idle", 4}})});

    // Mana unaffordable, life affordable: exactly one alternative play action.
    {
        auto state = conditionState(project);
        state.players[0].hp = 10;
        state.players[0].mana = 0;
        state.players[0].hand = {{101, "blood"}};
        auto actions = voyabon::duel::getLegalActions(state, project);
        ASSERT_EQ(actions.size(), 2u);
        EXPECT_EQ(actions[0].type, voyabon::duel::DuelActionType::PlayCard);
        EXPECT_TRUE(actions[0].alternativeCost);
        auto chosen = voyabon::duel::chooseAction(state, project);
        EXPECT_EQ(chosen.type, voyabon::duel::DuelActionType::PlayCard);
        EXPECT_TRUE(chosen.alternativeCost);
    }

    // Both payments legal: getLegalActions emits mana then alternative and the
    // policy prefers the mana payment.
    {
        auto state = conditionState(project);
        state.players[0].hp = 10;
        state.players[0].mana = 4;
        state.players[0].hand = {{101, "blood"}};
        auto actions = voyabon::duel::getLegalActions(state, project);
        ASSERT_EQ(actions.size(), 3u);  // mana play, alt play, end turn
        EXPECT_FALSE(actions[0].alternativeCost);
        EXPECT_TRUE(actions[1].alternativeCost);
        auto chosen = voyabon::duel::chooseAction(state, project);
        EXPECT_EQ(chosen.type, voyabon::duel::DuelActionType::PlayCard);
        EXPECT_FALSE(chosen.alternativeCost);
    }

    // Life not payable and mana not payable: no play action at all.
    {
        auto state = conditionState(project);
        state.players[0].hp = 3;
        state.players[0].mana = 0;
        state.players[0].hand = {{101, "blood"}};
        auto actions = voyabon::duel::getLegalActions(state, project);
        ASSERT_EQ(actions.size(), 1u);
        EXPECT_EQ(actions[0].type, voyabon::duel::DuelActionType::EndTurn);
    }
}

TEST(Expressiveness, WardReducesEntityDamageButNotDestroyOrExile) {
    auto warden = entityCard("warden", 5, 0, {makeKeyword("ward", 2)});
    auto lash = voyabon::core::CardDefinition(
        "lash", "Lash", 0, {makeTargetEffect("damage", 3, "enemy_entity")});
    auto tiny = voyabon::core::CardDefinition(
        "tiny", "Tiny", 0, {makeTargetEffect("damage", 1, "enemy_entity")});
    auto huge = voyabon::core::CardDefinition(
        "huge", "Huge", 0, {makeTargetEffect("damage", 7, "enemy_entity")});
    auto sunder = voyabon::core::CardDefinition(
        "sunder", "Sunder", 0, {makeDestroyLike("destroy", "enemy_entity")});
    auto project = makeInteractionProject(
        {warden, lash, tiny, huge, sunder},
        {voyabon::core::Deck("deck-1", {{"lash", 4}}),
         voyabon::core::Deck("deck-2", {{"warden", 4}})});
    auto config = makeInteractionConfig(20, 1, 0);

    auto state = baseBoardState(project, config);
    state.players[0].hand = {{101, "lash"}};
    state.players[1].board = {{201, "warden", 5}};
    auto after = voyabon::duel::applyAction(
        state, {voyabon::duel::DuelActionType::PlayCard, "lash", 101, 201}, project);
    ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
    ASSERT_EQ(after->players[1].board.size(), 1u);
    EXPECT_EQ(after->players[1].board[0].health, 4);  // 3 damage - 2 ward

    state.players[0].hand = {{102, "tiny"}};
    after = voyabon::duel::applyAction(
        state, {voyabon::duel::DuelActionType::PlayCard, "tiny", 102, 201}, project);
    ASSERT_TRUE(after.has_value());
    ASSERT_EQ(after->players[1].board.size(), 1u);
    EXPECT_EQ(after->players[1].board[0].health, 5);  // 1 - 2 clamps to 0

    state.players[0].hand = {{103, "huge"}};
    after = voyabon::duel::applyAction(
        state, {voyabon::duel::DuelActionType::PlayCard, "huge", 103, 201}, project);
    ASSERT_TRUE(after.has_value());
    // 5 health - (7 - 2) = 0, so the entity moves to the graveyard.
    EXPECT_TRUE(after->players[1].board.empty());
    ASSERT_EQ(after->players[1].graveyard.size(), 1u);

    // Destroy ignores ward entirely.
    state.players[0].hand = {{104, "sunder"}};
    after = voyabon::duel::applyAction(
        state, {voyabon::duel::DuelActionType::PlayCard, "sunder", 104, 201}, project);
    ASSERT_TRUE(after.has_value());
    EXPECT_TRUE(after->players[1].board.empty());
    ASSERT_EQ(after->players[1].graveyard.size(), 1u);
}

TEST(Expressiveness, HexproofBlocksOpponentEntityTargetingOnly) {
    auto shade = entityCard("shade", 2, 0, {makeKeyword("hexproof")});
    auto golem = entityCard("golem", 3);
    auto lash = voyabon::core::CardDefinition(
        "lash", "Lash", 0, {makeTargetEffect("damage", 2, "enemy_entity")});
    auto mend = voyabon::core::CardDefinition(
        "mend", "Mend", 0, {makeTargetEffect("heal", 2, "self_entity")});
    auto project = makeInteractionProject(
        {shade, golem, lash, mend},
        {voyabon::core::Deck("deck-1", {{"lash", 4}}),
         voyabon::core::Deck("deck-2", {{"golem", 4}})});
    auto config = makeInteractionConfig(20, 1, 0);

    auto state = baseBoardState(project, config);
    state.players[0].hand = {{101, "lash"}};
    state.players[1].board = {{201, "shade", 2}, {202, "golem", 3}};
    auto actions = voyabon::duel::getLegalActions(state, project);
    ASSERT_EQ(actions.size(), 2u);  // one valid target + end turn
    EXPECT_EQ(actions[0].targetInstanceId, 202u);

    auto denied = voyabon::duel::applyAction(
        state, {voyabon::duel::DuelActionType::PlayCard, "lash", 101, 201}, project);
    ASSERT_FALSE(denied.has_value());
    EXPECT_EQ(denied.error().code, "invalid-target");
    EXPECT_EQ(denied.error().context.value("reason", std::string{}), "hexproof");

    // Only hexproof enemy entities: the card is not a legal action.
    state.players[1].board = {{201, "shade", 2}};
    actions = voyabon::duel::getLegalActions(state, project);
    ASSERT_EQ(actions.size(), 1u);
    EXPECT_EQ(actions[0].type, voyabon::duel::DuelActionType::EndTurn);

    // Self-entity effects may still target the controller's own hexproof entity.
    state.players[0].hand = {{102, "mend"}};
    state.players[1].board.clear();
    state.players[0].board = {{301, "shade", 1}};
    actions = voyabon::duel::getLegalActions(state, project);
    ASSERT_EQ(actions.size(), 2u);
    auto healed = voyabon::duel::applyAction(state, actions[0], project);
    ASSERT_TRUE(healed.has_value()) << healed.error().toJSON().dump();
    ASSERT_EQ(healed->players[0].board.size(), 1u);
    EXPECT_EQ(healed->players[0].board[0].health, 2);
}

TEST(Expressiveness, LifestealHealsByActualPlayerDamageDealt) {
    auto drain = voyabon::core::CardDefinition(
        "drain", "Drain", 0, {makeEffect("damage", 5, "enemy"), makeKeyword("lifesteal")});
    auto recoil = voyabon::core::CardDefinition(
        "recoil", "Recoil", 0, {makeEffect("damage", 3, "self"), makeKeyword("lifesteal")});
    auto leech = entityCard("leech", 2, 0,
                            {makeKeyword("lifesteal"),
                             makeTrigger("turn_start", "self", {makeEffect("damage", 2, "enemy")})});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {drain, recoil, leech, idle},
        {voyabon::core::Deck("deck-1", {{"idle", 4}}),
         voyabon::core::Deck("deck-2", {{"idle", 4}})});
    auto config = makeInteractionConfig(20, 1, 0);

    // Actual HP lost (3), not the declared 5 damage, is healed.
    {
        auto state = baseBoardState(project, config);
        state.players[0].hp = 10;
        state.players[0].hand = {{101, "drain"}};
        state.players[1].hp = 3;
        auto after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "drain", 101}, project);
        ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
        EXPECT_EQ(after->players[1].hp, 0);
        EXPECT_EQ(after->players[0].hp, 13);
        EXPECT_EQ(after->winner, 0);
    }

    // Healing caps at max HP.
    {
        auto state = baseBoardState(project, config);
        state.players[0].hp = 19;
        state.players[0].hand = {{101, "drain"}};
        auto after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "drain", 101}, project);
        ASSERT_TRUE(after.has_value());
        EXPECT_EQ(after->players[0].hp, 20);
        EXPECT_EQ(after->players[1].hp, 15);
    }

    // Self-damage never triggers lifesteal.
    {
        auto state = baseBoardState(project, config);
        state.players[0].hp = 10;
        state.players[0].hand = {{101, "recoil"}};
        auto after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, "recoil", 101}, project);
        ASSERT_TRUE(after.has_value());
        EXPECT_EQ(after->players[0].hp, 7);
    }

    // Triggered ability sourced from a board entity with lifesteal heals too.
    {
        auto state = baseBoardState(project, config);
        state.players[0].hp = 10;
        state.players[0].board = {{301, "leech", 2}};
        state.currentPlayer = 1;
        state.priorityPlayer = 1;
        auto after = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::EndTurn}, project);
        ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
        EXPECT_EQ(after->players[0].hp, 12);
        EXPECT_EQ(after->players[1].hp, 18);
    }
}

TEST(Expressiveness, KeywordAndAlternativeCostValidation) {
    auto entity = entityCard("entity", 3);
    auto spell = voyabon::core::CardDefinition("spell", "Spell", 0, {});

    auto wardOnEntity = entity;
    wardOnEntity.effects.push_back(makeKeyword("ward", 1));
    EXPECT_TRUE(voyabon::duel::parseCardEffects(wardOnEntity).has_value());
    auto hexproofOnEntity = entity;
    hexproofOnEntity.effects.push_back(makeKeyword("hexproof"));
    EXPECT_TRUE(voyabon::duel::parseCardEffects(hexproofOnEntity).has_value());

    auto wardOnSpell = spell;
    wardOnSpell.effects.push_back(makeKeyword("ward", 1));
    auto wardResult = voyabon::duel::parseCardEffects(wardOnSpell);
    ASSERT_FALSE(wardResult.has_value());
    EXPECT_EQ(wardResult.error().code, "invalid-keyword");

    auto hexproofOnSpell = spell;
    hexproofOnSpell.effects.push_back(makeKeyword("hexproof"));
    auto hexResult = voyabon::duel::parseCardEffects(hexproofOnSpell);
    ASSERT_FALSE(hexResult.has_value());
    EXPECT_EQ(hexResult.error().code, "invalid-keyword");

    auto lifestealOnSpell = spell;
    lifestealOnSpell.effects.push_back(makeKeyword("lifesteal"));
    EXPECT_TRUE(voyabon::duel::parseCardEffects(lifestealOnSpell).has_value());

    auto duplicate = entity;
    duplicate.effects = {makeKeyword("ward", 1), makeKeyword("ward", 2)};
    auto duplicateResult = voyabon::duel::parseCardEffects(duplicate);
    ASSERT_FALSE(duplicateResult.has_value());
    EXPECT_EQ(duplicateResult.error().code, "invalid-keyword");

    auto unknownKeyword = voyabon::core::CardDefinition(
        "bad", "Bad", 0, {voyabon::core::EffectRecord("keyword", nlohmann::json{{"name", "flying"}})});
    auto unknownResult = voyabon::duel::parseCardEffects(unknownKeyword);
    ASSERT_FALSE(unknownResult.has_value());
    EXPECT_EQ(unknownResult.error().code, "invalid-keyword");

    auto missingWardAmount = voyabon::core::CardDefinition(
        "bad", "Bad", 0, {voyabon::core::EffectRecord("keyword", nlohmann::json{{"name", "ward"}})});
    ASSERT_FALSE(voyabon::duel::parseCardEffects(missingWardAmount).has_value());

    auto zeroWard = entity;
    zeroWard.effects = {makeKeyword("ward", 0)};
    auto zeroResult = voyabon::duel::parseCardEffects(zeroWard);
    ASSERT_FALSE(zeroResult.has_value());
    EXPECT_EQ(zeroResult.error().code, "invalid-keyword");

    auto lifestealAmount = voyabon::core::CardDefinition(
        "bad", "Bad", 0,
        {voyabon::core::EffectRecord("keyword",
                                     nlohmann::json{{"name", "lifesteal"}, {"amount", 1}})});
    auto lifestealResult = voyabon::duel::parseCardEffects(lifestealAmount);
    ASSERT_FALSE(lifestealResult.has_value());
    EXPECT_EQ(lifestealResult.error().code, "invalid-keyword");

    // Alternative-cost validation.
    auto badCost = [](nlohmann::json cost) {
        voyabon::core::CardDefinition card("card", "Card", 1, {});
        card.alternativeCost = std::move(cost);
        return voyabon::duel::parseCardEffects(card);
    };
    for (const auto& cost : {nlohmann::json::object({{"type", "mana"}, {"amount", 1}}),
                             nlohmann::json::object({{"type", "life"}}),
                             nlohmann::json::object({{"type", "life"}, {"amount", 0}}),
                             nlohmann::json::object({{"type", "life"}, {"amount", 1'000'001}}),
                             nlohmann::json::object({{"type", "discard"}, {"amount", 1'000'001}}),
                             nlohmann::json("life")}) {
        auto result = badCost(cost);
        ASSERT_FALSE(result.has_value()) << "unexpectedly accepted " << cost.dump();
        EXPECT_EQ(result.error().code, "invalid-alternative-cost");
    }
    EXPECT_TRUE(badCost(nlohmann::json{{"type", "life"}, {"amount", 1'000'000}}).has_value());
    EXPECT_TRUE(badCost(nlohmann::json{{"type", "discard"}, {"amount", 2}}).has_value());
}


TEST(Expressiveness, ConditionNestedEffectsResolveInOrderAndCountBound) {
    nlohmann::json nested = nlohmann::json::array(
        {makeEffect("damage", 2, "self").toJSON(), makeEffect("heal", 4, "self").toJSON()});
    auto ordered = voyabon::core::CardDefinition(
        "ordered", "Ordered", 0,
        {voyabon::core::EffectRecord(
            "condition", nlohmann::json{{"check", "self_hp_at_most"}, {"value", 20},
                                        {"effects", nested}})});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {ordered, idle},
        {voyabon::core::Deck("deck-1", {{"idle", 4}}),
         voyabon::core::Deck("deck-2", {{"idle", 4}})});
    auto state = conditionState(project);
    state.players[0].hp = 19;
    state.players[0].hand = {{101, "ordered"}};
    auto after = voyabon::duel::applyAction(
        state, {voyabon::duel::DuelActionType::PlayCard, "ordered", 101}, project);
    ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
    // 19 -> damage 2 -> 17 -> heal 4 -> 20 (capped). Reversed order would end at 18.
    EXPECT_EQ(after->players[0].hp, 20);

    nlohmann::json tooMany = nlohmann::json::array();
    for (int i = 0; i < 65; ++i) {
        tooMany.push_back(makeEffect("damage", 1, "enemy").toJSON());
    }
    auto oversized = voyabon::core::CardDefinition(
        "oversized", "Oversized", 0,
        {voyabon::core::EffectRecord(
            "condition", nlohmann::json{{"check", "self_controls_entity"},
                                        {"effects", tooMany}})});
    auto result = voyabon::duel::parseCardEffects(oversized);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, "out-of-range");
}

TEST(Expressiveness, LifeAlternativeCostDoesNotTriggerDamageTaken) {
    auto blood = voyabon::core::CardDefinition(
        "blood", "Blood", 4, {makeEffect("damage", 2, "enemy")});
    blood.alternativeCost = nlohmann::json{{"type", "life"}, {"amount", 3}};
    auto watcher = voyabon::core::CardDefinition(
        "watcher", "Watcher", 0,
        {makeTrigger("damage_taken", "self", {makeEffect("damage", 1, "enemy")})});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {blood, watcher, idle},
        {voyabon::core::Deck("deck-1", {{"idle", 4}}),
         voyabon::core::Deck("deck-2", {{"idle", 4}})});
    auto state = conditionState(project);
    state.players[0].hp = 10;
    state.players[0].played = {{301, "watcher"}};
    state.players[0].hand = {{101, "blood"}};
    auto after = voyabon::duel::applyAction(
        state, {voyabon::duel::DuelActionType::PlayCard, "blood", 101, 0, true}, project);
    ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
    EXPECT_EQ(after->players[0].hp, 7);
    EXPECT_EQ(after->players[1].hp, 18);  // blood 2 damage only; life payment is not damage
}

TEST(Expressiveness, DiscardAlternativeCostDiscardsNewestMultipleCards) {
    auto toll = voyabon::core::CardDefinition(
        "toll", "Toll", 4, {makeEffect("draw", 1, "self")});
    toll.alternativeCost = nlohmann::json{{"type", "discard"}, {"amount", 2}};
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    auto project = makeInteractionProject(
        {toll, idle},
        {voyabon::core::Deck("deck-1", {{"idle", 4}}),
         voyabon::core::Deck("deck-2", {{"idle", 4}})});
    auto state = conditionState(project);
    state.players[0].mana = 0;
    state.players[0].hand = {{101, "toll"}, {102, "idle"}, {103, "idle"}};
    state.players[0].deck = {{201, "idle"}};
    auto after = voyabon::duel::applyAction(
        state, {voyabon::duel::DuelActionType::PlayCard, "toll", 101, 0, true}, project);
    ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
    EXPECT_EQ(after->players[0].mana, 0u);
    ASSERT_EQ(after->players[0].discard.size(), 2u);
    EXPECT_EQ(after->players[0].discard[0].instanceId, 103u);  // newest first
    EXPECT_EQ(after->players[0].discard[1].instanceId, 102u);
    ASSERT_EQ(after->players[0].hand.size(), 1u);
    EXPECT_EQ(after->players[0].hand[0].instanceId, 201u);

    // Only one other card in hand is not enough for discard 2.
    state.players[0].hand = {{101, "toll"}, {102, "idle"}};
    auto denied = voyabon::duel::applyAction(
        state, {voyabon::duel::DuelActionType::PlayCard, "toll", 101, 0, true}, project);
    ASSERT_FALSE(denied.has_value());
    EXPECT_EQ(denied.error().code, "insufficient-resource");
}

TEST(Expressiveness, HexproofBlocksDestroyExileAndNestedConditionTargets) {
    auto shade = entityCard("shade", 2, 0, {makeKeyword("hexproof")});
    auto golem = entityCard("golem", 2);
    auto sunder = voyabon::core::CardDefinition(
        "sunder", "Sunder", 0, {makeDestroyLike("destroy", "enemy_entity")});
    auto banish = voyabon::core::CardDefinition(
        "banish", "Banish", 0, {makeDestroyLike("exile", "enemy_entity")});
    auto trap = voyabon::core::CardDefinition(
        "trap", "Trap", 0,
        {makeCondition("enemy_hp_at_most", 20,
                       {makeTargetEffect("damage", 1, "enemy_entity")})});
    auto project = makeInteractionProject(
        {shade, golem, sunder, banish, trap},
        {voyabon::core::Deck("deck-1", {{"sunder", 4}}),
         voyabon::core::Deck("deck-2", {{"golem", 4}})});
    auto config = makeInteractionConfig(20, 1, 0);

    auto state = baseBoardState(project, config);
    state.players[1].board = {{201, "shade", 2}, {202, "golem", 2}};
    for (const auto& card : {"sunder", "banish", "trap"}) {
        state.players[0].hand = {{101, card}};
        auto actions = voyabon::duel::getLegalActions(state, project);
        ASSERT_EQ(actions.size(), 2u) << card;
        EXPECT_EQ(actions[0].type, voyabon::duel::DuelActionType::PlayCard);
        EXPECT_EQ(actions[0].targetInstanceId, 202u) << card;
        auto denied = voyabon::duel::applyAction(
            state, {voyabon::duel::DuelActionType::PlayCard, card, 101, 201}, project);
        ASSERT_FALSE(denied.has_value()) << card;
        EXPECT_EQ(denied.error().code, "invalid-target");
        EXPECT_EQ(denied.error().context.value("reason", std::string{}), "hexproof");
    }

    // With only a hexproof enemy entity none of the cards is a legal play.
    state.players[1].board = {{201, "shade", 2}};
    for (const auto& card : {"sunder", "banish", "trap"}) {
        state.players[0].hand = {{101, card}};
        auto actions = voyabon::duel::getLegalActions(state, project);
        ASSERT_EQ(actions.size(), 1u) << card;
        EXPECT_EQ(actions[0].type, voyabon::duel::DuelActionType::EndTurn);
    }
}

TEST(MatchOutcome, BoardTurnStartTriggersPreventPrematureStalemate) {
    auto sentinel = entityCard(
        "sentinel", 2, 0,
        {makeTrigger("turn_start", "self", {makeEffect("damage", 1, "enemy")})});
    auto idle = voyabon::core::CardDefinition("idle", "Idle", 0, {});
    // P2 has an empty deck and no hand; P1 plays sentinel and then both players
    // are empty. The board turn_start trigger must keep the match alive until
    // it kills P2 instead of reporting a stalemate.
    auto project = makeInteractionProject(
        {sentinel, idle},
        {voyabon::core::Deck("deck-1", {{"sentinel", 1}}), voyabon::core::Deck("deck-2", {})});
    project.matchConfig.maxTicks = 16;
    auto config = makeInteractionConfig(2, 1, 0);  // P2 has 2 HP: two triggers to die
    auto summary = voyabon::duel::runDuel(project, config, voyabon::duel::DuelRunHook{},
                                          std::uint64_t{7});
    ASSERT_TRUE(summary.ok) << summary.error.toJSON().dump();
    EXPECT_EQ(summary.reason, "eliminated");
    EXPECT_EQ(summary.winner, "player-1");
    EXPECT_EQ(summary.state.players[1].hp, 0);
    ASSERT_EQ(summary.state.players[0].board.size(), 1u);

    // Direct helper checks: empty board stalemates; a pending stack, an active
    // turn_start board trigger, or a played-pile trigger keeps the match going.
    auto emptyProject = makeInteractionProject(
        {idle}, {voyabon::core::Deck("deck-1", {{"idle", 1}}),
                 voyabon::core::Deck("deck-2", {{"idle", 1}})});
    auto state = baseBoardState(emptyProject, makeInteractionConfig(20, 1, 0));
    EXPECT_EQ(voyabon::duel::matchOutcome(state, emptyProject),
              voyabon::duel::MatchOutcome::Stalemate);

    auto withBoard = state;
    withBoard.players[0].board = {{301, "sentinel", 2}};
    EXPECT_EQ(voyabon::duel::matchOutcome(withBoard, project),
              voyabon::duel::MatchOutcome::InProgress);

    auto withPlayed = state;
    withPlayed.players[0].played = {{301, "sentinel"}};
    EXPECT_EQ(voyabon::duel::matchOutcome(withPlayed, project),
              voyabon::duel::MatchOutcome::InProgress);

    auto withStack = state;
    withStack.stack.push_back(
        voyabon::duel::StackItem{voyabon::duel::StackItem::Kind::Card, 0, "sentinel", 1, 0, 0});
    withStack.priorityPlayer = 0;
    EXPECT_EQ(voyabon::duel::matchOutcome(withStack, project),
              voyabon::duel::MatchOutcome::InProgress);

    withStack.winner = 0;
    EXPECT_EQ(voyabon::duel::matchOutcome(withStack, project),
              voyabon::duel::MatchOutcome::Eliminated);
    withStack.winner = -1;
    withStack.tickCount = project.matchConfig.maxTicks;
    EXPECT_EQ(voyabon::duel::matchOutcome(withStack, project),
              voyabon::duel::MatchOutcome::MaxTicks);
}

// --- Phase 17 G-09: deterministic AI opponent policies -----------------------

TEST(AiPolicy, JsonRoundTripAndValidation) {
    using voyabon::duel::AiArchetype;
    using voyabon::duel::AiDifficulty;
    using voyabon::duel::AiPersonality;
    using voyabon::duel::AiPolicy;

    AiPolicy policy{AiDifficulty::Hard, AiPersonality::Defensive, AiArchetype::Control};
    const nlohmann::json json = policy.toJSON();
    EXPECT_EQ(json["difficulty"], "hard");
    EXPECT_EQ(json["personality"], "defensive");
    EXPECT_EQ(json["archetype"], "control");
    auto parsed = AiPolicy::fromJSON(json);
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toJSON().dump();
    EXPECT_EQ(*parsed, policy);

    AiPolicy defaults;
    EXPECT_TRUE(defaults.isLegacyEquivalent());
    EXPECT_EQ(defaults.toJSON().dump(),
              R"({"archetype":"midrange","difficulty":"normal","personality":"balanced"})");
    auto parsedDefaults = AiPolicy::fromJSON(defaults.toJSON());
    ASSERT_TRUE(parsedDefaults.has_value());
    EXPECT_EQ(*parsedDefaults, defaults);

    auto badDifficulty = AiPolicy::fromJSON(nlohmann::json{
        {"difficulty", "godlike"}, {"personality", "balanced"}, {"archetype", "midrange"}});
    ASSERT_FALSE(badDifficulty.has_value());
    EXPECT_EQ(badDifficulty.error().code, "invalid-type");
    auto badPersonality = AiPolicy::fromJSON(nlohmann::json{
        {"difficulty", "normal"}, {"personality", "shy"}, {"archetype", "midrange"}});
    ASSERT_FALSE(badPersonality.has_value());
    EXPECT_EQ(badPersonality.error().code, "invalid-type");
    auto badArchetype = AiPolicy::fromJSON(nlohmann::json{
        {"difficulty", "normal"}, {"personality", "balanced"}, {"archetype", "combo"}});
    ASSERT_FALSE(badArchetype.has_value());
    EXPECT_EQ(badArchetype.error().code, "invalid-type");
    auto missing = AiPolicy::fromJSON(nlohmann::json{{"difficulty", "normal"}});
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, "missing-required-field");
    auto notObject = AiPolicy::fromJSON(nlohmann::json::array());
    ASSERT_FALSE(notObject.has_value());
    EXPECT_EQ(notObject.error().code, "invalid-type");

    EXPECT_STREQ(voyabon::duel::aiDifficultyName(AiDifficulty::Easy), "easy");
    EXPECT_STREQ(voyabon::duel::aiPersonalityName(AiPersonality::Aggressive), "aggressive");
    EXPECT_STREQ(voyabon::duel::aiArchetypeName(AiArchetype::Control), "control");
    EXPECT_EQ(voyabon::duel::parseAiDifficultyName("hard"), AiDifficulty::Hard);
    EXPECT_EQ(voyabon::duel::parseAiPersonalityName("balanced"), AiPersonality::Balanced);
    EXPECT_EQ(voyabon::duel::parseAiArchetypeName("aggro"), AiArchetype::Aggro);
    EXPECT_FALSE(voyabon::duel::parseAiDifficultyName("bogus").has_value());
    EXPECT_FALSE(voyabon::duel::parseAiPersonalityName("bogus").has_value());
    EXPECT_FALSE(voyabon::duel::parseAiArchetypeName("bogus").has_value());
}

TEST(AiPolicy, DefaultPolicyMatchesLegacyChooseActionAndRunDuel) {
    auto project = makeProject();
    auto config = makeConfig();
    auto state = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(state.has_value());
    int steps = 0;
    while (voyabon::duel::matchOutcome(*state, project) ==
               voyabon::duel::MatchOutcome::InProgress &&
           steps++ < 200) {
        const auto legacy = voyabon::duel::chooseAction(*state, project);
        const auto ai = voyabon::duel::chooseAiAction(*state, project, voyabon::duel::AiPolicy{});
        EXPECT_EQ(ai.toJSON().dump(), legacy.toJSON().dump());
        auto next = voyabon::duel::applyAction(*state, legacy, project);
        ASSERT_TRUE(next.has_value());
        state = *next;
    }
    EXPECT_EQ(voyabon::duel::matchOutcome(*state, project),
              voyabon::duel::MatchOutcome::Eliminated);

    // Independent legacy-weight golden checks (no shared scorer): damage 2x,
    // self-damage 2x, effective heal 1x, enemy heal 1x, draw 1x, enemy draw
    // 1x, entity impact 2x, entity heal 1x, discard 1x, board health 1x.
    auto strike =
        voyabon::core::CardDefinition("strike", "Strike", 1, {makeEffect("damage", 4, "enemy")});
    auto mixed = voyabon::core::CardDefinition(
        "mixed", "Mixed", 1, {makeEffect("damage", 5, "enemy"), makeEffect("damage", 4, "self")});
    auto mend = voyabon::core::CardDefinition("mend", "Mend", 1, {makeEffect("heal", 5, "self")});
    auto insight =
        voyabon::core::CardDefinition("insight", "Insight", 1, {makeEffect("draw", 2, "self")});
    auto gift = voyabon::core::CardDefinition(
        "gift", "Gift", 1, {makeEffect("draw", 1, "self"), makeEffect("draw", 1, "enemy")});
    auto enemyHeal = voyabon::core::CardDefinition("enemyheal", "Enemy Heal", 1,
                                                   {makeEffect("heal", 4, "enemy")});
    auto ping =
        voyabon::core::CardDefinition("ping", "Ping", 1, {makeEffect("damage", 1, "enemy")});
    auto discard =
        voyabon::core::CardDefinition("discard", "Discard", 1, {makeEffect("discard", 4, "enemy")});
    auto sunder = voyabon::core::CardDefinition("sunder", "Sunder", 1,
                                                {makeDestroyLike("destroy", "enemy_entity")});
    auto smash = voyabon::core::CardDefinition("smash", "Smash", 1,
                                               {makeTargetEffect("damage", 2, "enemy_entity")});
    auto repair = voyabon::core::CardDefinition("repair", "Repair", 1,
                                                {makeTargetEffect("heal", 3, "self_entity")});
    auto golem = entityCard("golem", 4, 0);
    auto summon = entityCard("summon", 5, 1);
    auto goldenProject =
        makeInteractionProject({strike, mixed, mend, insight, gift, enemyHeal, ping, discard,
                                sunder, smash, repair, golem, summon},
                               {voyabon::core::Deck("deck-1", {{"strike", 2}}),
                                voyabon::core::Deck("deck-2", {{"ping", 2}})});
    auto goldenConfig = makeInteractionConfig(20, 0, 0);
    goldenConfig.startingMana = 1;
    goldenConfig.manaPerTurn = 0;
    goldenConfig.manaCap = 1;
    auto golden = voyabon::duel::createDuel(goldenProject, goldenConfig);
    ASSERT_TRUE(golden.has_value());
    auto goldenState = *golden;
    goldenState.players[0].hp = 10;  // missing 10 HP
    goldenState.players[1].hp = 10;  // missing 10 HP (enemy-heal penalty)
    goldenState.players[1].hand = {{701, "ping"}, {702, "ping"}, {703, "ping"}, {704, "ping"}};
    const auto expectChosen = [&](std::vector<const char*> hand, const char* expectedCard,
                                  std::uint32_t expectedTarget = 0) {
        goldenState.players[0].hand.clear();
        std::uint32_t id = 100;
        for (const char* cardId : hand) {
            goldenState.players[0].hand.emplace_back(id++, cardId);
        }
        const auto chosen = voyabon::duel::chooseAction(goldenState, goldenProject);
        const auto chosenDefault =
            voyabon::duel::chooseAiAction(goldenState, goldenProject, voyabon::duel::AiPolicy{});
        EXPECT_EQ(chosenDefault.toJSON().dump(), chosen.toJSON().dump());
        if (expectedCard == nullptr || std::string(expectedCard) == "end_turn") {
            EXPECT_EQ(chosen.type, voyabon::duel::DuelActionType::EndTurn);
            return;
        }
        EXPECT_EQ(chosen.cardId, expectedCard) << std::string(hand[0]);
        EXPECT_EQ(chosen.targetInstanceId, expectedTarget);
    };
    expectChosen({"strike", "mend"}, "strike");    // damage 8 > heal 5
    expectChosen({"mixed", "strike"}, "strike");   // mixed 10-8=2 < 8
    expectChosen({"insight", "gift"}, "insight");  // draw 2 > 1-1=0
    expectChosen({"gift"}, "end_turn");            // score 0 skipped
    expectChosen({"enemyheal"}, "end_turn");       // enemy heal penalty
    expectChosen({"summon", "ping"}, "summon");    // board 5 > damage 2
    expectChosen({"discard", "ping"}, "discard");  // discard 4 > damage 2
    goldenState.players[1].board = {{801, "golem", 4}};
    expectChosen({"sunder", "ping"}, "sunder", 801);  // destroy 2x4=8 > 2
    expectChosen({"smash", "ping"}, "smash", 801);    // damage 2x2=4 > 2
    goldenState.players[1].board.clear();
    goldenState.players[0].board = {{802, "golem", 1}};
    expectChosen({"repair", "ping"}, "repair", 802);  // heal 3 > damage 2
    goldenState.players[0].board.clear();

    voyabon::duel::DuelRunOptions options;
    options.aiPolicies[0] = voyabon::duel::AiPolicy{};
    options.aiPolicies[1] = voyabon::duel::AiPolicy{};
    const auto legacy = voyabon::duel::runDuel(project, config);
    const auto explicitDefault = voyabon::duel::runDuel(
        project, config, voyabon::duel::DuelRunHook{}, std::nullopt, options);
    ASSERT_TRUE(legacy.ok);
    ASSERT_TRUE(explicitDefault.ok);
    EXPECT_EQ(legacy.toJSON().dump(), explicitDefault.toJSON().dump());
}

TEST(AiPolicy, PersonalityAndArchetypeWeightsChangeChoices) {
    using voyabon::duel::AiArchetype;
    using voyabon::duel::AiDifficulty;
    using voyabon::duel::AiPersonality;
    using voyabon::duel::AiPolicy;
    auto burn =
        voyabon::core::CardDefinition("burn", "Burn", 1, {makeEffect("damage", 3, "enemy")});
    auto mend = voyabon::core::CardDefinition("mend", "Mend", 1, {makeEffect("heal", 3, "self")});
    auto project =
        makeInteractionProject({burn, mend}, {voyabon::core::Deck("deck-1", {{"burn", 2}}),
                                              voyabon::core::Deck("deck-2", {{"burn", 2}})});
    auto config = makeInteractionConfig(20, 0, 0);
    config.startingMana = 1;
    config.manaPerTurn = 0;
    config.manaCap = 1;
    auto created = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(created.has_value());
    auto state = *created;
    state.players[0].hand = {{101, "burn"}, {102, "mend"}};
    state.players[0].mana = 1;
    state.players[0].hp = 10;  // missing 10 HP: all 3 heal is effective

    const auto chosenCard = [&](AiPolicy policy) {
        const auto action = voyabon::duel::chooseAiAction(state, project, policy);
        EXPECT_EQ(action.type, voyabon::duel::DuelActionType::PlayCard);
        return action.cardId;
    };
    // Baseline balanced/midrange: damage 6 vs heal 3 -> burn.
    EXPECT_EQ(chosenCard(AiPolicy{}), "burn");
    // Defensive raises heal weight to 2 and lowers damage: heal 6 vs damage 3.
    EXPECT_EQ(
        chosenCard(AiPolicy{AiDifficulty::Normal, AiPersonality::Defensive, AiArchetype::Midrange}),
        "mend");
    // Control lowers damage and raises heal: heal 6 vs damage 3.
    EXPECT_EQ(
        chosenCard(AiPolicy{AiDifficulty::Normal, AiPersonality::Balanced, AiArchetype::Control}),
        "mend");
    // Aggressive personalities outweigh control's defensive bias.
    EXPECT_EQ(
        chosenCard(AiPolicy{AiDifficulty::Normal, AiPersonality::Aggressive, AiArchetype::Control}),
        "burn");
    // Aggro keeps damage high (plus the low-cost bonus).
    EXPECT_EQ(
        chosenCard(AiPolicy{AiDifficulty::Normal, AiPersonality::Balanced, AiArchetype::Aggro}),
        "burn");
    // Deterministic on repeat.
    const AiPolicy defensive{AiDifficulty::Normal, AiPersonality::Defensive, AiArchetype::Midrange};
    EXPECT_EQ(voyabon::duel::chooseAiAction(state, project, defensive).cardId, "mend");
}

TEST(AiPolicy, EasyYieldsOnEveryThirdTickAndPrefersCheapestPlay) {
    using voyabon::duel::AiArchetype;
    using voyabon::duel::AiDifficulty;
    using voyabon::duel::AiPersonality;
    using voyabon::duel::AiPolicy;
    auto cheap =
        voyabon::core::CardDefinition("cheap", "Cheap", 1, {makeEffect("damage", 1, "enemy")});
    auto big = voyabon::core::CardDefinition("big", "Big", 2, {makeEffect("damage", 5, "enemy")});
    auto project =
        makeInteractionProject({cheap, big}, {voyabon::core::Deck("deck-1", {{"cheap", 2}}),
                                              voyabon::core::Deck("deck-2", {{"cheap", 2}})});
    auto config = makeInteractionConfig(20, 0, 0);
    config.startingMana = 2;
    config.manaPerTurn = 0;
    config.manaCap = 2;
    auto created = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(created.has_value());
    auto state = *created;
    state.players[0].hand = {{101, "cheap"}, {102, "big"}};
    state.players[0].mana = 2;

    const AiPolicy normal{};
    const AiPolicy easy{AiDifficulty::Easy, AiPersonality::Balanced, AiArchetype::Midrange};
    // Normal picks the higher score (big: 10 vs cheap: 2).
    EXPECT_EQ(voyabon::duel::chooseAiAction(state, project, normal).cardId, "big");
    // Easy prefers the cheapest positive play on non-mistake ticks.
    state.tickCount = 1;
    EXPECT_EQ(voyabon::duel::chooseAiAction(state, project, easy).cardId, "cheap");
    // Easy yields on tickCount % 3 == 0 (including tick 0).
    state.tickCount = 0;
    EXPECT_EQ(voyabon::duel::chooseAiAction(state, project, easy).type,
              voyabon::duel::DuelActionType::EndTurn);
    state.tickCount = 3;
    EXPECT_EQ(voyabon::duel::chooseAiAction(state, project, easy).type,
              voyabon::duel::DuelActionType::EndTurn);

    // Easy yields (PassPriority) in a response window on a mistake tick while
    // normal plays the affordable instant.
    auto flash = delayed(
        voyabon::core::CardDefinition("flash", "Flash", 0, {makeEffect("damage", 2, "enemy")}),
        "instant");
    auto responseProject =
        makeInteractionProject({flash}, {voyabon::core::Deck("deck-1", {{"flash", 2}}),
                                         voyabon::core::Deck("deck-2", {{"flash", 2}})});
    auto responseCreated =
        voyabon::duel::createDuel(responseProject, makeInteractionConfig(20, 0, 0));
    ASSERT_TRUE(responseCreated.has_value());
    auto responseState = *responseCreated;
    responseState.players[0].hand = {{501, "flash"}};
    responseState.stack.push_back(
        voyabon::duel::StackItem{voyabon::duel::StackItem::Kind::Card, 0, "flash", 999, 0, 0});
    responseState.priorityPlayer = 0;
    responseState.tickCount = 3;
    EXPECT_EQ(voyabon::duel::chooseAiAction(responseState, responseProject, easy).type,
              voyabon::duel::DuelActionType::PassPriority);
    EXPECT_EQ(voyabon::duel::chooseAiAction(responseState, responseProject, normal).type,
              voyabon::duel::DuelActionType::PlayCard);
}

TEST(AiPolicy, HardLookaheadAvoidsImmediateOpponentLethal) {
    using voyabon::duel::AiArchetype;
    using voyabon::duel::AiDifficulty;
    using voyabon::duel::AiPersonality;
    using voyabon::duel::AiPolicy;
    auto strike =
        voyabon::core::CardDefinition("strike", "Strike", 1, {makeEffect("damage", 3, "enemy")});
    auto mend = voyabon::core::CardDefinition("mend", "Mend", 1, {makeEffect("heal", 5, "self")});
    auto bolt =
        voyabon::core::CardDefinition("bolt", "Bolt", 1, {makeEffect("damage", 10, "enemy")});
    auto project = makeInteractionProject({strike, mend, bolt},
                                          {voyabon::core::Deck("deck-1", {{"strike", 2}}),
                                           voyabon::core::Deck("deck-2", {{"bolt", 2}})});
    auto config = makeInteractionConfig(20, 0, 0);
    config.startingMana = 1;
    config.manaPerTurn = 0;
    config.manaCap = 1;
    auto created = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(created.has_value());
    auto state = *created;
    state.players[0].hand = {{101, "strike"}, {102, "mend"}};
    state.players[0].mana = 1;
    state.players[0].hp = 10;
    state.players[1].hp = 10;
    state.players[1].hand = {{201, "bolt"}};

    // Greedy adjacent score prefers strike (6) over mend (5); hard lookahead
    // sees that strike lets the opponent's Bolt kill us next turn while mend
    // survives.
    const AiPolicy normal{};
    EXPECT_EQ(voyabon::duel::chooseAiAction(state, project, normal).cardId, "strike");
    const AiPolicy hard{AiDifficulty::Hard, AiPersonality::Balanced, AiArchetype::Midrange};
    EXPECT_EQ(voyabon::duel::chooseAiAction(state, project, hard).cardId, "mend");
    EXPECT_EQ(voyabon::duel::chooseAiAction(state, project, hard).cardId, "mend");

    // Hard policies also run end-to-end deterministically through runDuel.
    auto fireballProject = makeProject();
    auto fireballConfig = makeConfig();
    voyabon::duel::DuelRunOptions options;
    options.aiPolicies[0] =
        AiPolicy{AiDifficulty::Hard, AiPersonality::Aggressive, AiArchetype::Aggro};
    options.aiPolicies[1] =
        AiPolicy{AiDifficulty::Hard, AiPersonality::Defensive, AiArchetype::Control};
    const auto first =
        voyabon::duel::runDuel(fireballProject, fireballConfig, voyabon::duel::DuelRunHook{},
                               std::uint64_t{4242}, options);
    const auto second =
        voyabon::duel::runDuel(fireballProject, fireballConfig, voyabon::duel::DuelRunHook{},
                               std::uint64_t{4242}, options);
    ASSERT_TRUE(first.ok) << first.error.toJSON().dump();
    ASSERT_TRUE(second.ok) << second.error.toJSON().dump();
    EXPECT_EQ(first.toJSON().dump(), second.toJSON().dump());
    EXPECT_FALSE(first.reason.empty());

    // Mixed policies: seat 0 uses hard AI while seat 1 stays on legacy greedy.
    voyabon::duel::DuelRunOptions mixedOptions;
    mixedOptions.aiPolicies[0] =
        AiPolicy{AiDifficulty::Hard, AiPersonality::Defensive, AiArchetype::Control};
    const auto mixedFirst =
        voyabon::duel::runDuel(fireballProject, fireballConfig, voyabon::duel::DuelRunHook{},
                               std::uint64_t{4242}, mixedOptions);
    const auto mixedSecond =
        voyabon::duel::runDuel(fireballProject, fireballConfig, voyabon::duel::DuelRunHook{},
                               std::uint64_t{4242}, mixedOptions);
    ASSERT_TRUE(mixedFirst.ok) << mixedFirst.error.toJSON().dump();
    ASSERT_TRUE(mixedSecond.ok) << mixedSecond.error.toJSON().dump();
    EXPECT_EQ(mixedFirst.toJSON().dump(), mixedSecond.toJSON().dump());

    // Hard candidate cap: 24 legal plays still yield a bounded deterministic
    // legal action (top 16 immediate-score candidates).
    auto sparkCard =
        voyabon::core::CardDefinition("spark", "Spark", 0, {makeEffect("damage", 1, "enemy")});
    auto bigHandProject =
        makeInteractionProject({sparkCard}, {voyabon::core::Deck("deck-1", {{"spark", 2}}),
                                             voyabon::core::Deck("deck-2", {{"spark", 2}})});
    auto bigHandCreated =
        voyabon::duel::createDuel(bigHandProject, makeInteractionConfig(20, 0, 0));
    ASSERT_TRUE(bigHandCreated.has_value());
    auto bigHandState = *bigHandCreated;
    for (std::uint32_t index = 0; index < 24; ++index) {
        bigHandState.players[0].hand.emplace_back(1000 + index, "spark");
    }
    const auto cappedFirst = voyabon::duel::chooseAiAction(bigHandState, bigHandProject, hard);
    const auto cappedSecond = voyabon::duel::chooseAiAction(bigHandState, bigHandProject, hard);
    EXPECT_EQ(cappedFirst.toJSON().dump(), cappedSecond.toJSON().dump());
    EXPECT_EQ(cappedFirst.type, voyabon::duel::DuelActionType::PlayCard);
    bool cappedLegal = false;
    for (const auto& legal : voyabon::duel::getLegalActions(bigHandState, bigHandProject)) {
        if (legal.toJSON().dump() == cappedFirst.toJSON().dump()) cappedLegal = true;
    }
    EXPECT_TRUE(cappedLegal);
}


// --- Phase 18 G-08 meta formats ---------------------------------------------

voyabon::core::Project makeMetaProject() {
    using voyabon::core::CardDefinition;
    using voyabon::core::Deck;
    using voyabon::core::EffectRecord;
    using voyabon::core::Project;
    CardDefinition spark("spark", "Spark", 1, {EffectRecord("damage", {{"amount", 2}})});
    CardDefinition fireball("fireball", "Fireball", 4, {EffectRecord("damage", {{"amount", 6}})});
    CardDefinition mend("mend", "Mend", 2, {EffectRecord("heal", {{"amount", 4}})});
    CardDefinition guard("guard", "Guard", 3, {}, {}, "sorcery", "entity", 5);
    Deck deckA("deck-a", {{"spark", 4}, {"fireball", 2}, {"guard", 2}},
               {{"mend", 2}, {"fireball", 1}});
    Deck deckB("deck-b", {{"spark", 4}, {"guard", 2}, {"mend", 2}}, {{"fireball", 2}});
    Deck deckC("deck-c", {{"spark", 6}, {"mend", 2}}, {{"guard", 1}});
    return Project("Meta", "0.1.0", {spark, fireball, mend, guard}, {2, 64}, {deckA, deckB, deckC});
}

template <typename Errors> bool hasErrorCode(const Errors& errors, const std::string& code) {
    for (const auto& error : errors) {
        if (error.code == code) return true;
    }
    return false;
}

std::uint32_t entryQuantity(const std::vector<voyabon::core::Deck::Entry>& entries,
                            const std::string& cardId) {
    for (const auto& entry : entries) {
        if (entry.cardId == cardId) return entry.quantity;
    }
    return 0;
}

TEST(Formats, RulesJsonAndDeckValidation) {
    auto project = makeMetaProject();
    auto rules = voyabon::duel::FormatRules{};
    EXPECT_TRUE(voyabon::duel::validateDeckForFormat(project, project.decks[0], rules).valid);

    rules.minMainDeck = 8;
    rules.maxMainDeck = 8;
    rules.maxCopiesPerCard = 2;
    rules.maxSideboard = 3;
    rules.bannedCards = {"fireball"};
    const auto validation = voyabon::duel::validateDeckForFormat(project, project.decks[0], rules);
    EXPECT_FALSE(validation.valid);
    EXPECT_TRUE(hasErrorCode(validation.errors, "banned-card"));
    EXPECT_TRUE(hasErrorCode(validation.errors, "too-many-copies"));
    EXPECT_FALSE(validation.toJSON().at("valid").get<bool>());
    EXPECT_EQ(validation.toJSON().at("errors").size(), validation.errors.size());

    const auto json = rules.toJSON();
    EXPECT_EQ(json.at("banned_cards").at(0).get<std::string>(), "fireball");
    const auto parsed = voyabon::duel::FormatRules::fromJSON(json);
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toJSON().dump();
    EXPECT_EQ(parsed->toJSON().dump(), json.dump());

    // Strict parse failures.
    EXPECT_EQ(voyabon::duel::FormatRules::fromJSON(nlohmann::json::array()).error().code,
              "invalid-type");
    EXPECT_EQ(voyabon::duel::FormatRules::fromJSON({{"min_main_deck", -1}}).error().code,
              "invalid-type");
    EXPECT_EQ(voyabon::duel::FormatRules::fromJSON({{"max_main_deck", 7}, {"min_main_deck", 8}})
                  .error()
                  .code,
              "invalid-argument");
    EXPECT_EQ(
        voyabon::duel::FormatRules::fromJSON({{"banned_cards", {"spark", "spark"}}}).error().code,
        "duplicate-id");
    EXPECT_EQ(voyabon::duel::FormatRules::fromJSON({{"banned_cards", {1}}}).error().code,
              "invalid-type");
    EXPECT_EQ(
        voyabon::duel::FormatRules::fromJSON(
            {{"max_sideboard_swaps", voyabon::duel::kMaxFormatSideboardSwaps + 1}})
            .error()
            .code,
        "out-of-range");

    // Size bounds and unknown/duplicate card checks.
    auto bounds = voyabon::duel::FormatRules{};
    bounds.minMainDeck = 9;
    bounds.maxMainDeck = 9;
    bounds.maxSideboard = 2;
    const auto bounded = voyabon::duel::validateDeckForFormat(project, project.decks[0], bounds);
    EXPECT_TRUE(hasErrorCode(bounded.errors, "deck-too-small"));
    EXPECT_TRUE(hasErrorCode(bounded.errors, "sideboard-too-large"));
    voyabon::core::Deck synthetic("deck-a", {{"ghost", 1}, {"spark", 2}, {"spark", 2}});
    const auto syntheticValidation =
        voyabon::duel::validateDeckForFormat(project, synthetic, voyabon::duel::FormatRules{});
    EXPECT_FALSE(syntheticValidation.valid);
    EXPECT_TRUE(hasErrorCode(syntheticValidation.errors, "unknown-card"));
    EXPECT_TRUE(hasErrorCode(syntheticValidation.errors, "duplicate-id"));

    // Default rules cover every loader-legal upper bound, including 100,000
    // copies of one card in each zone (200,000 combined).
    voyabon::core::Deck large("deck-large", {{"spark", 100000}}, {{"spark", 100000}});
    EXPECT_TRUE(
        voyabon::duel::validateDeckForFormat(project, large, voyabon::duel::FormatRules{}).valid);
}

TEST(Formats, SideboardPlansApplyAndValidate) {
    auto project = makeMetaProject();
    const auto& baseDeck = project.decks[0];

    const auto plan = voyabon::duel::SideboardPlan::fromJSON(
        {{"swaps", {{{"card_out", "fireball"}, {"card_in", "mend"}, {"quantity", 2}}}}});
    ASSERT_TRUE(plan.has_value()) << plan.error().toJSON().dump();
    EXPECT_EQ(plan->toJSON().at("swaps").size(), 1u);

    const auto swapped = voyabon::duel::applySideboard(baseDeck, *plan);
    ASSERT_TRUE(swapped.has_value()) << swapped.error().toJSON().dump();
    EXPECT_EQ(swapped->id, "deck-a");
    EXPECT_EQ(entryQuantity(swapped->cards, "fireball"), 0u);
    EXPECT_EQ(entryQuantity(swapped->cards, "mend"), 2u);
    EXPECT_EQ(entryQuantity(swapped->sideboard, "fireball"), 3u);
    EXPECT_EQ(entryQuantity(swapped->sideboard, "mend"), 0u);
    // The registered deck is never mutated.
    EXPECT_EQ(entryQuantity(baseDeck.cards, "fireball"), 2u);
    EXPECT_EQ(entryQuantity(baseDeck.sideboard, "mend"), 2u);

    // Rules: swap cap and resulting copy limit / banned card.
    auto rules = voyabon::duel::FormatRules{};
    rules.maxSideboardSwaps = 1;
    const auto capped = voyabon::duel::applySideboard(baseDeck, *plan, &rules);
    EXPECT_FALSE(capped.has_value());
    EXPECT_EQ(capped.error().code, "too-many-swaps");
    rules.maxSideboardSwaps = 2;
    rules.maxCopiesPerCard = 2;
    const auto copies = voyabon::duel::applySideboard(baseDeck, *plan, &rules);
    EXPECT_FALSE(copies.has_value());
    EXPECT_EQ(copies.error().code, "too-many-copies");
    rules.maxCopiesPerCard = voyabon::duel::FormatRules{}.maxCopiesPerCard;
    rules.bannedCards = {"mend"};
    const auto banned = voyabon::duel::applySideboard(baseDeck, *plan, &rules);
    EXPECT_FALSE(banned.has_value());
    EXPECT_EQ(banned.error().code, "banned-card");

    // Insufficient cards in either zone.
    voyabon::duel::SideboardPlan tooManyOut;
    tooManyOut.swaps.push_back({"fireball", "mend", 3});
    EXPECT_EQ(voyabon::duel::applySideboard(baseDeck, tooManyOut).error().code,
              "insufficient-cards");
    voyabon::duel::SideboardPlan missingIn;
    missingIn.swaps.push_back({"fireball", "guard", 1});
    EXPECT_EQ(voyabon::duel::applySideboard(baseDeck, missingIn).error().code,
              "insufficient-cards");

    // Strict JSON parsing.
    EXPECT_EQ(voyabon::duel::SideboardSwap::fromJSON({{"card_out", "spark"}, {"card_in", "spark"}})
                  .error()
                  .code,
              "invalid-swap");
    EXPECT_EQ(voyabon::duel::SideboardSwap::fromJSON(
                  {{"card_out", "spark"}, {"card_in", "mend"}, {"quantity", 0}})
                  .error()
                  .code,
              "out-of-range");
    EXPECT_EQ(voyabon::duel::SideboardPlan::fromJSON(nlohmann::json::object()).error().code,
              "missing-required-field");
    const auto badPlan = voyabon::duel::SideboardPlan::fromJSON(
        {{"swaps", {{{"card_out", "spark"}, {"card_in", "mend"}, {"quantity", 0}}}}});
    ASSERT_FALSE(badPlan.has_value());
    EXPECT_EQ(badPlan.error().code, "out-of-range");
    EXPECT_EQ(badPlan.error().context.at("swap").get<std::size_t>(), 0u);
    EXPECT_EQ(badPlan.error().context.at("field").get<std::string>(), "swaps[0]");
    EXPECT_EQ(voyabon::duel::SideboardSwap::fromJSON(
                  {{"card_out", "spark"}, {"card_in", "mend"}, {"quantity", "1"}})
                  .error()
                  .code,
              "invalid-type");
}

TEST(Formats, SeriesBestOfThreeAndSideboards) {
    auto project = makeMetaProject();
    auto config = makeConfig({"deck-a", "deck-b"});

    voyabon::duel::SeriesOptions options;
    options.bestOf = 3;
    const auto first = voyabon::duel::runSeries(project, config, options);
    ASSERT_TRUE(first.has_value()) << first.error().toJSON().dump();
    EXPECT_TRUE(first->ok);
    EXPECT_EQ(first->bestOf, 3u);
    ASSERT_FALSE(first->games.empty());
    EXPECT_LE(first->games.size(), 3u);
    EXPECT_LE(first->wins[0] + first->wins[1], first->games.size());
    std::set<std::uint64_t> seeds;
    for (std::size_t index = 0; index < first->games.size(); ++index) {
        const auto& game = first->games[index];
        EXPECT_EQ(game.game, index);
        EXPECT_TRUE(seeds.insert(game.seedHash).second);
        if (game.winnerSeat >= 0) {
            EXPECT_EQ(game.winner, config.deckIds[static_cast<std::size_t>(game.winnerSeat)]);
        } else {
            EXPECT_EQ(game.winner, "draw");
        }
    }
    if (first->winnerSeat >= 0) {
        EXPECT_EQ(first->winner, config.deckIds[static_cast<std::size_t>(first->winnerSeat)]);
        EXPECT_EQ(first->wins[static_cast<std::size_t>(first->winnerSeat)], 2u);
    } else {
        EXPECT_EQ(first->winner, "draw");
        EXPECT_EQ(first->games.size(), 3u);
    }
    const auto second = voyabon::duel::runSeries(project, config, options);
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(first->toJSON().dump(), second->toJSON().dump());

    // A series ends as soon as a seat reaches a majority (2-0 sweep).
    auto lethalProject = makeProject(fireball(25, 4));
    auto lethalConfig = makeConfig();
    voyabon::duel::SeriesOptions lethalOptions;
    lethalOptions.bestOf = 3;
    const auto lethal = voyabon::duel::runSeries(lethalProject, lethalConfig, lethalOptions);
    ASSERT_TRUE(lethal.has_value()) << lethal.error().toJSON().dump();
    EXPECT_EQ(lethal->games.size(), 2u);
    EXPECT_EQ(lethal->winnerSeat, 0);
    EXPECT_EQ(lethal->winner, "deck-1");
    EXPECT_EQ(lethal->wins[0], 2u);
    EXPECT_EQ(lethal->wins[1], 0u);

    // Best-of-1 with no sideboard matches runDuel's default seed/result.
    voyabon::duel::SeriesOptions single;
    const auto singleResult = voyabon::duel::runSeries(project, config, single);
    ASSERT_TRUE(singleResult.has_value());
    ASSERT_EQ(singleResult->games.size(), 1u);
    const auto legacy = voyabon::duel::runDuel(project, config);
    ASSERT_TRUE(legacy.ok);
    EXPECT_EQ(singleResult->games[0].ticks, legacy.state.tickCount);
    EXPECT_EQ(singleResult->games[0].reason, legacy.reason);
    EXPECT_EQ(singleResult->games[0].finalChecksum, voyabon::duel::stateChecksum(legacy.state));
    EXPECT_EQ(singleResult->games[0].seedHash,
              voyabon::core::fnv1a64(voyabon::core::canonicalDeckString(project)));

    // Sideboard plans apply per game index; invalid plans report seat+game.
    voyabon::duel::SeriesOptions withPlans;
    withPlans.bestOf = 3;
    withPlans.sideboards[0].resize(2);
    withPlans.sideboards[0][1].swaps.push_back({"fireball", "mend", 1});
    const auto planned = voyabon::duel::runSeries(project, config, withPlans);
    ASSERT_TRUE(planned.has_value()) << planned.error().toJSON().dump();
    EXPECT_TRUE(planned->ok);
    ASSERT_GE(first->games.size(), 2u);
    ASSERT_GE(planned->games.size(), 2u);
    EXPECT_EQ(planned->games[0].finalChecksum, first->games[0].finalChecksum);
    EXPECT_NE(planned->games[1].finalChecksum, first->games[1].finalChecksum);

    voyabon::duel::SeriesOptions invalidPlan;
    invalidPlan.bestOf = 3;
    invalidPlan.sideboards[0].resize(2);
    invalidPlan.sideboards[0][1].swaps.push_back({"fireball", "mend", 5});
    const auto invalid = voyabon::duel::runSeries(project, config, invalidPlan);
    ASSERT_FALSE(invalid.has_value());
    EXPECT_EQ(invalid.error().code, "insufficient-cards");
    EXPECT_EQ(invalid.error().context.at("seat").get<int>(), 0);
    EXPECT_EQ(invalid.error().context.at("game").get<int>(), 1);

    // Options and format-rule errors.
    voyabon::duel::SeriesOptions evenBestOf;
    evenBestOf.bestOf = 2;
    EXPECT_EQ(voyabon::duel::runSeries(project, config, evenBestOf).error().code,
              "invalid-argument");
    voyabon::duel::SeriesOptions tooManyPlans;
    tooManyPlans.bestOf = 1;
    tooManyPlans.sideboards[0].resize(2);
    EXPECT_EQ(voyabon::duel::runSeries(project, config, tooManyPlans).error().code,
              "invalid-argument");
    voyabon::duel::SeriesOptions strict;
    strict.formatRules = voyabon::duel::FormatRules{};
    strict.formatRules->minMainDeck = 9;
    strict.formatRules->maxMainDeck = 9;
    EXPECT_EQ(voyabon::duel::runSeries(project, config, strict).error().code, "deck-too-small");

    // Tick-capped non-elimination games are bounded draws, not crashes.
    auto shortProject = makeMetaProject();
    shortProject.matchConfig.maxTicks = 1;
    const auto draw =
        voyabon::duel::runSeries(shortProject, config, voyabon::duel::SeriesOptions{});
    ASSERT_TRUE(draw.has_value()) << draw.error().toJSON().dump();
    EXPECT_EQ(draw->winner, "draw");
    EXPECT_EQ(draw->winnerSeat, -1);
    EXPECT_EQ(draw->wins[0] + draw->wins[1], 0u);
    EXPECT_EQ(draw->games[0].reason, "max_ticks");
}

TEST(Formats, SealedPoolsDeterministicAndBounded) {
    auto project = makeMetaProject();
    voyabon::duel::SealedOptions options;
    options.seed = 123;
    options.seats = 2;
    options.packsPerSeat = 3;
    options.cardsPerPack = 5;
    options.cardCopiesPerPack = 2;
    const auto first = voyabon::duel::generateSealedPools(project, options);
    ASSERT_TRUE(first.has_value()) << first.error().toJSON().dump();
    EXPECT_EQ(first->seed, 123u);
    EXPECT_EQ(first->pools.size(), 2u);
    for (std::size_t seat = 0; seat < first->pools.size(); ++seat) {
        const auto& pool = first->pools[seat];
        EXPECT_EQ(pool.seat, seat);
        EXPECT_EQ(pool.total(), 15u);
        std::string previous;
        for (const auto& entry : pool.cards) {
            EXPECT_GT(entry.quantity, 0u);
            EXPECT_GT(entry.cardId, previous);
            previous = entry.cardId;
            bool known = false;
            for (const auto& card : project.cards)
                known = known || card.id == entry.cardId;
            EXPECT_TRUE(known);
        }
    }
    const auto second = voyabon::duel::generateSealedPools(project, options);
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(first->toJSON().dump(), second->toJSON().dump());
    auto otherSeed = options;
    otherSeed.seed = 124;
    const auto different = voyabon::duel::generateSealedPools(project, otherSeed);
    ASSERT_TRUE(different.has_value());
    EXPECT_NE(first->toJSON().dump(), different->toJSON().dump());

    auto defaultSeed = options;
    defaultSeed.seed = std::nullopt;
    const auto seeded = voyabon::duel::generateSealedPools(project, defaultSeed);
    ASSERT_TRUE(seeded.has_value());
    EXPECT_EQ(seeded->seed, voyabon::core::fnv1a64(voyabon::core::canonicalDeckString(project)));

    auto badSeats = options;
    badSeats.seats = 0;
    EXPECT_EQ(voyabon::duel::generateSealedPools(project, badSeats).error().code, "out-of-range");
    auto tooBigPack = options;
    tooBigPack.cardsPerPack = 9;  // sheet has 4 cards * 2 copies = 8
    EXPECT_EQ(voyabon::duel::generateSealedPools(project, tooBigPack).error().code,
              "insufficient-card-pool");
    auto tooManyPacks = options;
    tooManyPacks.packsPerSeat = voyabon::duel::kMaxLimitedPacksPerSeat + 1;
    EXPECT_EQ(voyabon::duel::generateSealedPools(project, tooManyPacks).error().code,
              "out-of-range");

    voyabon::core::Project emptyProject("Empty", "0.1.0", {}, {2, 8}, {});
    const auto empty = voyabon::duel::generateSealedPools(emptyProject, options);
    EXPECT_EQ(empty.error().code, "missing-required-field");
}

TEST(Formats, DraftPoolsDeterministicAndBounded) {
    auto project = makeMetaProject();
    voyabon::duel::DraftOptions options;
    options.seed = 777;
    options.seats = 2;
    options.packsPerSeat = 2;
    options.cardsPerPack = 4;
    options.cardCopiesPerPack = 2;
    const auto first = voyabon::duel::runDraft(project, options);
    ASSERT_TRUE(first.has_value()) << first.error().toJSON().dump();
    EXPECT_EQ(first->seed, 777u);
    EXPECT_EQ(first->pools.size(), 2u);
    for (const auto& pool : first->pools) {
        EXPECT_EQ(pool.total(), 8u);
        std::string previous;
        for (const auto& entry : pool.cards) {
            EXPECT_GT(entry.cardId, previous);
            previous = entry.cardId;
        }
    }
    const auto second = voyabon::duel::runDraft(project, options);
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(first->toJSON().dump(), second->toJSON().dump());
    auto otherSeed = options;
    otherSeed.seed = 778;
    const auto different = voyabon::duel::runDraft(project, otherSeed);
    ASSERT_TRUE(different.has_value());
    EXPECT_NE(first->toJSON().dump(), different->toJSON().dump());

    // Conservation: with one pack per seat, the opened packs are the same as a
    // single-pack sealed draw, and every card in them is drafted.
    voyabon::duel::DraftOptions singlePack = options;
    singlePack.packsPerSeat = 1;
    const auto drafted = voyabon::duel::runDraft(project, singlePack);
    ASSERT_TRUE(drafted.has_value());
    voyabon::duel::SealedOptions sealedShape;
    sealedShape.seed = options.seed;
    sealedShape.seats = options.seats;
    sealedShape.packsPerSeat = 1;
    sealedShape.cardsPerPack = options.cardsPerPack;
    sealedShape.cardCopiesPerPack = options.cardCopiesPerPack;
    const auto opened = voyabon::duel::generateSealedPools(project, sealedShape);
    ASSERT_TRUE(opened.has_value());
    std::map<std::string, std::uint64_t> draftedCounts;
    std::map<std::string, std::uint64_t> openedCounts;
    for (const auto& pool : drafted->pools) {
        for (const auto& entry : pool.cards) draftedCounts[entry.cardId] += entry.quantity;
    }
    for (const auto& pool : opened->pools) {
        for (const auto& entry : pool.cards) openedCounts[entry.cardId] += entry.quantity;
    }
    EXPECT_EQ(draftedCounts, openedCounts);

    auto tooManySeats = options;
    tooManySeats.seats = voyabon::duel::kMaxLimitedSeats + 1;
    EXPECT_EQ(voyabon::duel::runDraft(project, tooManySeats).error().code, "out-of-range");
    auto emptyDeckSize = options;
    emptyDeckSize.cardsPerPack = 0;
    EXPECT_EQ(voyabon::duel::runDraft(project, emptyDeckSize).error().code, "out-of-range");
}

TEST(Formats, LimitedDeckBuilderRanksCardsAndHonorsRules) {
    auto project = makeMetaProject();
    voyabon::duel::LimitedPool pool;
    pool.seat = 0;
    pool.cards = {{"spark", 2}, {"fireball", 1}, {"guard", 1}, {"mend", 1}};

    const auto three = voyabon::duel::buildLimitedDeck(project, pool, "limited", 3);
    ASSERT_TRUE(three.has_value()) << three.error().toJSON().dump();
    EXPECT_EQ(three->id, "limited");
    EXPECT_TRUE(three->sideboard.empty());
    ASSERT_EQ(three->cards.size(), 3u);
    // Pick value ranking: fireball (34), guard (17), mend (16), spark (10).
    EXPECT_EQ(three->cards[0].cardId, "fireball");
    EXPECT_EQ(three->cards[1].cardId, "guard");
    EXPECT_EQ(three->cards[2].cardId, "mend");
    EXPECT_EQ(entryQuantity(three->cards, "spark"), 0u);

    const auto all = voyabon::duel::buildLimitedDeck(project, pool, "limited-all", 0);
    ASSERT_TRUE(all.has_value());
    EXPECT_EQ(entryQuantity(all->cards, "spark"), 2u);
    EXPECT_EQ(entryQuantity(all->cards, "fireball"), 1u);
    EXPECT_EQ(entryQuantity(all->cards, "guard"), 1u);
    EXPECT_EQ(entryQuantity(all->cards, "mend"), 1u);

    const auto tooLarge = voyabon::duel::buildLimitedDeck(project, pool, "too-large", 6);
    EXPECT_EQ(tooLarge.error().code, "insufficient-pool");

    auto rules = voyabon::duel::FormatRules{};
    rules.maxMainDeck = 2;
    const auto capped = voyabon::duel::buildLimitedDeck(project, pool, "capped", 0, &rules);
    ASSERT_TRUE(capped.has_value()) << capped.error().toJSON().dump();
    EXPECT_EQ(capped->cards.size(), 2u);
    EXPECT_EQ(capped->cards[0].cardId, "fireball");
    EXPECT_EQ(capped->cards[1].cardId, "guard");

    auto bannedRules = voyabon::duel::FormatRules{};
    bannedRules.bannedCards = {"fireball"};
    const auto banned = voyabon::duel::buildLimitedDeck(project, pool, "banned", 1, &bannedRules);
    ASSERT_FALSE(banned.has_value());
    EXPECT_EQ(banned.error().code, "banned-card");

    auto minRules = voyabon::duel::FormatRules{};
    minRules.minMainDeck = 4;
    minRules.maxMainDeck = 4;
    const auto tooSmall = voyabon::duel::buildLimitedDeck(project, pool, "small", 3, &minRules);
    EXPECT_EQ(tooSmall.error().code, "deck-too-small");

    voyabon::duel::LimitedPool badPool;
    badPool.cards = {{"ghost", 1}};
    EXPECT_EQ(voyabon::duel::buildLimitedDeck(project, badPool, "bad", 1).error().code,
              "unknown-card");
    voyabon::duel::LimitedPool duplicatePool;
    duplicatePool.cards = {{"spark", 1}, {"spark", 1}};
    EXPECT_EQ(voyabon::duel::buildLimitedDeck(project, duplicatePool, "dup", 1).error().code,
              "duplicate-id");
    EXPECT_EQ(voyabon::duel::buildLimitedDeck(project, pool, "Bad Id", 1).error().code,
              "invalid-id");
    voyabon::duel::LimitedPool emptyCardPool;
    emptyCardPool.cards = {{"", 1}};
    EXPECT_EQ(voyabon::duel::buildLimitedDeck(project, emptyCardPool, "empty-card", 1)
                  .error()
                  .code,
              "invalid-type");
    EXPECT_EQ(voyabon::duel::buildLimitedDeck(project, voyabon::duel::LimitedPool{}, "empty", 1)
                  .error()
                  .code,
              "insufficient-pool");
}

TEST(Formats, TournamentRoundRobinStandingsAndValidation) {
    auto project = makeMetaProject();
    auto config = makeConfig({"deck-a", "deck-b"});

    voyabon::duel::TournamentOptions options;
    options.bestOf = 1;
    const auto first = voyabon::duel::runTournament(project, config, options);
    ASSERT_TRUE(first.has_value()) << first.error().toJSON().dump();
    EXPECT_TRUE(first->ok);
    EXPECT_EQ(first->bestOf, 1u);
    EXPECT_EQ(first->matches.size(), 6u);  // 3 decks * 2 ordered opponents
    std::set<std::string> pairs;
    for (const auto& match : first->matches) {
        EXPECT_NE(match.deckA, match.deckB);
        EXPECT_TRUE(pairs.insert(match.deckA + ">" + match.deckB).second);
        EXPECT_TRUE(match.series.ok);
    }
    EXPECT_EQ(first->standings.size(), 3u);
    std::uint32_t matchWins = 0;
    std::uint32_t matchLosses = 0;
    std::uint32_t gameWins = 0;
    std::uint32_t gameLosses = 0;
    for (const auto& standing : first->standings) {
        matchWins += standing.matchWins;
        matchLosses += standing.matchLosses;
        gameWins += standing.gameWins;
        gameLosses += standing.gameLosses;
    }
    EXPECT_EQ(matchWins, matchLosses);
    EXPECT_EQ(gameWins, gameLosses);
    EXPECT_EQ(first->champion, first->standings.front().deckId);
    for (std::size_t index = 1; index < first->standings.size(); ++index) {
        EXPECT_GE(first->standings[index - 1].matchWins, first->standings[index].matchWins);
    }
    const auto second = voyabon::duel::runTournament(project, config, options);
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(first->toJSON().dump(), second->toJSON().dump());

    // Explicit deck subset plays both seat orientations.
    options.deckIds = {"deck-a", "deck-b"};
    options.bestOf = 3;
    const auto subset = voyabon::duel::runTournament(project, config, options);
    ASSERT_TRUE(subset.has_value()) << subset.error().toJSON().dump();
    EXPECT_EQ(subset->matches.size(), 2u);
    EXPECT_EQ(subset->matches[0].deckA, "deck-a");
    EXPECT_EQ(subset->matches[0].deckB, "deck-b");
    EXPECT_EQ(subset->matches[1].deckA, "deck-b");
    EXPECT_EQ(subset->matches[1].deckB, "deck-a");

    // Validation failures.
    auto invalid = options;
    invalid.deckIds = {"deck-a"};
    EXPECT_EQ(voyabon::duel::runTournament(project, config, invalid).error().code,
              "invalid-argument");
    invalid.deckIds = {"deck-a", "deck-a"};
    EXPECT_EQ(voyabon::duel::runTournament(project, config, invalid).error().code, "duplicate-id");
    invalid.deckIds = {"deck-a", "ghost"};
    EXPECT_EQ(voyabon::duel::runTournament(project, config, invalid).error().code, "unknown-deck");
    auto even = options;
    even.bestOf = 2;
    EXPECT_EQ(voyabon::duel::runTournament(project, config, even).error().code, "invalid-argument");
    auto strict = options;
    strict.formatRules = voyabon::duel::FormatRules{};
    strict.formatRules->minMainDeck = 10;
    strict.formatRules->maxMainDeck = 10;
    EXPECT_EQ(voyabon::duel::runTournament(project, config, strict).error().code, "deck-too-small");
}

}  // namespace

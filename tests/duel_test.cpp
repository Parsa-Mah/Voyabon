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

}  // namespace

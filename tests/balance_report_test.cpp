// voyabon-balance - deterministic balance report tests (post-v1.0 Phase 4, P4.2).
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "voyabon/balance.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/project.hpp"
#include "voyabon/replay.hpp"

namespace {

namespace balance = voyabon::balance;
namespace core = voyabon::core;
namespace duel = voyabon::duel;
namespace replay = voyabon::replay;

namespace fs = std::filesystem;

duel::DuelState makeState(std::uint64_t tick) {
    duel::DuelState state;
    state.tickCount = tick;
    state.maxHp = 20;

    duel::DuelPlayer first;
    first.id = "player-1";
    first.hp = 20;
    first.mana = 1;
    first.maxMana = 1;

    duel::DuelPlayer second;
    second.id = "player-2";
    second.hp = 20;
    second.mana = 1;
    second.maxMana = 1;

    state.players = {std::move(first), std::move(second)};
    return state;
}

duel::ReplayEntry play(std::string player, std::string card, std::int32_t damage = 0,
                       std::int32_t heal = 0, std::int32_t draw = 0) {
    duel::ReplayEntry entry;
    entry.action = "play";
    entry.player = std::move(player);
    entry.cardId = std::move(card);
    entry.damage = damage;
    entry.heal = heal;
    entry.draw = draw;
    return entry;
}

replay::MatchResult makeResult(std::uint32_t index, std::string winner, std::string reason,
                               std::uint64_t ticks, std::vector<duel::ReplayEntry> entries,
                               bool ok = true) {
    replay::MatchResult result;
    result.matchIndex = index;
    result.matchId = "match-" + std::to_string(index);
    result.seedHash = index;
    result.checksum = index;
    result.summary.ok = ok;
    result.summary.state = makeState(ticks);
    result.summary.winner = std::move(winner);
    result.summary.reason = std::move(reason);
    result.summary.replay = std::move(entries);
    return result;
}

core::Project makeProject() {
    core::Project project;
    project.name = "CardForge";
    project.version = "1.0.0";
    project.matchConfig = core::MatchConfig{2, 1000};
    return project;
}

duel::DuelConfig makeConfig() {
    duel::DuelConfig config;
    config.deckIds = {"aggro", "control"};
    return config;
}

replay::SimulationResult makeSimulation() {
    replay::SimulationResult simulation;
    simulation.projectName = "CardForge";
    simulation.matches = 3;
    simulation.jobs = 2;
    simulation.totalActions = 4;
    simulation.allOk = true;
    simulation.results.push_back(makeResult(0, "player-1", "eliminated", 10,
                                            {play("player-1", "fireball", 6),
                                             play("player-2", "mend", 0, 5)}));
    simulation.results.push_back(makeResult(1, "player-2", "eliminated", 20,
                                            {play("player-1", "insight", 0, 0, 1),
                                             play("player-2", "fireball", 6)}));
    simulation.results.push_back(makeResult(2, "timeout", "timeout", 30, {}));
    return simulation;
}

fs::path freshTempDir() {
    const fs::path dir = fs::temp_directory_path() / "voyabon-balance-report-tests";
    std::error_code error;
    fs::remove_all(dir, error);
    fs::create_directories(dir, error);
    return dir;
}

TEST(BalanceReport, AggregatesPlayersCardsAndDistributions) {
    const auto project = makeProject();
    const auto config = makeConfig();
    const auto simulation = makeSimulation();

    const auto report = balance::buildBalanceReport(project, config, simulation);

    EXPECT_EQ(report.formatVersion, balance::kBalanceReportFormatVersion);
    EXPECT_EQ(report.project, "CardForge");
    EXPECT_EQ(report.projectVersion, "1.0.0");
    EXPECT_EQ(report.matches, 3u);
    EXPECT_EQ(report.jobs, 2u);
    EXPECT_TRUE(report.allOk);
    EXPECT_EQ(report.failedMatches, 0u);
    EXPECT_EQ(report.totalActions, 4u);
    EXPECT_EQ(report.totalTicks, 60u);
    EXPECT_EQ(report.averageTicksMilli, 20000u);

    ASSERT_EQ(report.winners.size(), 3u);
    EXPECT_EQ(report.winners.at("player-1"), 1u);
    EXPECT_EQ(report.winners.at("player-2"), 1u);
    EXPECT_EQ(report.winners.at("timeout"), 1u);
    ASSERT_EQ(report.reasons.size(), 2u);
    EXPECT_EQ(report.reasons.at("eliminated"), 2u);
    EXPECT_EQ(report.reasons.at("timeout"), 1u);

    ASSERT_EQ(report.players.size(), 2u);
    const auto& first = report.players.at("player-1");
    EXPECT_EQ(first.deckId, "aggro");
    EXPECT_EQ(first.matches, 3u);
    EXPECT_EQ(first.wins, 1u);
    EXPECT_EQ(first.damage, 6);
    EXPECT_EQ(first.heal, 0);
    EXPECT_EQ(first.draw, 1);

    const auto& second = report.players.at("player-2");
    EXPECT_EQ(second.deckId, "control");
    EXPECT_EQ(second.matches, 3u);
    EXPECT_EQ(second.wins, 1u);
    EXPECT_EQ(second.damage, 6);
    EXPECT_EQ(second.heal, 5);
    EXPECT_EQ(second.draw, 0);

    ASSERT_EQ(report.cards.size(), 3u);
    const auto& fireball = report.cards.at("fireball");
    EXPECT_EQ(fireball.plays, 2u);
    EXPECT_EQ(fireball.damage, 12);
    EXPECT_EQ(report.cards.at("mend").plays, 1u);
    EXPECT_EQ(report.cards.at("mend").heal, 5);
    EXPECT_EQ(report.cards.at("insight").draw, 1);

    EXPECT_NE(report.summary.find("3 matches"), std::string::npos);
    EXPECT_NE(report.summary.find("avg 20.000 ticks"), std::string::npos);
}

TEST(BalanceReport, ComputesWilsonIntervalsAndSampleWarnings) {
    const auto report =
        balance::buildBalanceReport(makeProject(), makeConfig(), makeSimulation());

    ASSERT_EQ(report.players.size(), 2u);
    const auto& first = report.players.at("player-1");
    EXPECT_EQ(first.matches, 3u);
    EXPECT_EQ(first.wins, 1u);
    EXPECT_EQ(first.winRateMilli, 333u);
    EXPECT_LT(first.winRateLowMilli, first.winRateMilli);
    EXPECT_GT(first.winRateHighMilli, first.winRateMilli);
    EXPECT_GE(first.winRateLowMilli, 50u);
    EXPECT_LE(first.winRateLowMilli, 75u);
    EXPECT_GE(first.winRateHighMilli, 775u);
    EXPECT_LE(first.winRateHighMilli, 805u);
    EXPECT_TRUE(first.lowSample);
    ASSERT_FALSE(report.warnings.empty());
    EXPECT_EQ(report.warnings.front(), "low_sample_size");
    EXPECT_NE(report.summary.find("low_sample_size"), std::string::npos);

    // 400 matches with a 50% rate is the reliability boundary: the interval is
    // roughly +/-5% and the warning disappears.
    replay::SimulationResult large;
    large.matches = 400;
    large.jobs = 1;
    for (std::uint32_t index = 0; index < 400; ++index) {
        large.results.push_back(makeResult(index, index % 2 == 0 ? "player-1" : "player-2",
                                           "eliminated", 10, {}));
    }
    const auto reliable = balance::buildBalanceReport(makeProject(), makeConfig(), large);
    const auto& reliablePlayer = reliable.players.at("player-1");
    EXPECT_EQ(reliablePlayer.matches, 400u);
    EXPECT_EQ(reliablePlayer.wins, 200u);
    EXPECT_EQ(reliablePlayer.winRateMilli, 500u);
    EXPECT_GE(reliablePlayer.winRateLowMilli, 445u);
    EXPECT_LE(reliablePlayer.winRateLowMilli, 460u);
    EXPECT_GE(reliablePlayer.winRateHighMilli, 540u);
    EXPECT_LE(reliablePlayer.winRateHighMilli, 555u);
    EXPECT_FALSE(reliablePlayer.lowSample);
    EXPECT_TRUE(reliable.warnings.empty());
}

TEST(BalanceReport, JSONIsDeterministicAndRoundTrips) {
    const auto report =
        balance::buildBalanceReport(makeProject(), makeConfig(), makeSimulation());

    const auto first = report.toJSON();
    const auto second = report.toJSON();
    EXPECT_EQ(first.dump(), second.dump());
    EXPECT_EQ(first.at("format_version").get<std::uint32_t>(), 4u);
    EXPECT_FALSE(first.contains("jobs"));
    EXPECT_EQ(first.at("win_rate_confidence_permille").get<std::uint32_t>(), 950u);
    EXPECT_EQ(first.at("players").at("player-1").at("win_rate_milli").get<std::uint32_t>(), 333u);
    EXPECT_TRUE(first.at("players").at("player-1").at("low_sample").get<bool>());
    EXPECT_EQ(first.at("warnings").at(0).get<std::string>(), "low_sample_size");
    EXPECT_EQ(first.at("winners").at("player-1").get<std::uint64_t>(), 1u);
    EXPECT_EQ(first.at("cards").at("fireball").at("plays").get<std::uint64_t>(), 2u);

    const fs::path dir = freshTempDir();
    const fs::path reportPath = dir / "reports" / "balance.json";
    const auto wrote = balance::writeBalanceReport(reportPath, report);
    ASSERT_TRUE(wrote.has_value()) << wrote.error().message;
    ASSERT_TRUE(fs::exists(reportPath));

    const auto loaded = balance::readBalanceReport(reportPath);
    ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
    EXPECT_EQ(loaded->toJSON().dump(), report.toJSON().dump());

    fs::remove_all(dir);
}

TEST(BalanceReport, RejectsUnsupportedVersionsAndMalformedFiles) {
    const auto report =
        balance::buildBalanceReport(makeProject(), makeConfig(), makeSimulation());
    auto newer = report.toJSON();
    newer["format_version"] = 5;
    const auto unsupported = balance::balanceReportFromJSON(newer);
    ASSERT_FALSE(unsupported.has_value());
    EXPECT_EQ(unsupported.error().code, "unsupported-report-version");

    const fs::path dir = freshTempDir();
    const fs::path badPath = dir / "bad.json";
    {
        std::ofstream out(badPath, std::ios::binary);
        out << "not json";
    }
    const auto bad = balance::readBalanceReport(badPath);
    ASSERT_FALSE(bad.has_value());
    EXPECT_EQ(bad.error().code, "invalid-report");

    auto wrongVersion = report.toJSON();
    wrongVersion["format_version"] = "two";
    const auto badVersion = balance::balanceReportFromJSON(wrongVersion);
    ASSERT_FALSE(badVersion.has_value());
    EXPECT_EQ(badVersion.error().code, "invalid-report");
    EXPECT_EQ(badVersion.error().context.value("field", std::string()), "format_version");

    auto wrongCount = report.toJSON();
    wrongCount["winners"]["player-1"] = "many";
    const auto badCount = balance::balanceReportFromJSON(wrongCount);
    ASSERT_FALSE(badCount.has_value());
    EXPECT_EQ(badCount.error().code, "invalid-report");
    EXPECT_EQ(badCount.error().context.value("field", std::string()), "winners.player-1");

    auto wrongBool = report.toJSON();
    wrongBool["all_ok"] = "yes";
    const auto badBool = balance::balanceReportFromJSON(wrongBool);
    ASSERT_FALSE(badBool.has_value());
    EXPECT_EQ(badBool.error().code, "invalid-report");
    EXPECT_EQ(badBool.error().context.value("field", std::string()), "all_ok");

    fs::remove_all(dir);
}

TEST(BalanceReport, ComparisonUsesSignedDeltas) {
    const auto report =
        balance::buildBalanceReport(makeProject(), makeConfig(), makeSimulation());

    balance::BalanceReport current = report;
    current.matches = 4;
    current.averageTicksMilli = 25000;
    current.totalActions = 10;
    current.winners["player-1"] = 3;
    current.winners.erase("player-2");
    current.players["player-1"].wins = 3;
    current.cards["fireball"].plays = 3;

    const auto delta = balance::compareBalance(report, current);

    EXPECT_TRUE(delta.comparable);
    EXPECT_EQ(delta.baselineMatches, 3u);
    EXPECT_EQ(delta.currentMatches, 4u);
    EXPECT_EQ(delta.averageTicksDeltaMilli, 5000);
    EXPECT_EQ(delta.totalActionsDelta, 6);
    EXPECT_EQ(delta.winnerDeltas.at("player-1"), 2);
    EXPECT_EQ(delta.winnerDeltas.at("player-2"), -1);
    EXPECT_EQ(delta.winnerDeltas.at("timeout"), 0);
    EXPECT_EQ(delta.playerWinDeltas.at("player-1"), 2);
    EXPECT_EQ(delta.cardPlayDeltas.at("fireball"), 1);
    EXPECT_EQ(delta.cardDamageDeltas.at("fireball"), 0);

    current.project = "Other";
    EXPECT_FALSE(balance::compareBalance(report, current).comparable);
}

TEST(BalanceReport, SensitivityRunsLeaveOneCardOutDeterministically) {
    core::Project project;
    project.name = "Sensitivity";
    project.version = "1.0.0";
    project.matchConfig = core::MatchConfig{2, 200};
    project.cards = {
        core::CardDefinition("strike", "Strike", 1,
                             {core::EffectRecord("damage", nlohmann::json{{"amount", 3}})}),
        core::CardDefinition("mend", "Mend", 1,
                             {core::EffectRecord("heal", nlohmann::json{{"amount", 3}})})};
    core::Deck aggro;
    aggro.id = "aggro";
    aggro.cards.emplace_back("strike", 10);
    core::Deck control;
    control.id = "control";
    control.cards.emplace_back("mend", 10);
    project.decks = {std::move(aggro), std::move(control)};

    duel::DuelConfig config;
    config.hp = 10;
    config.startingHand = 2;
    config.drawPerTurn = 1;
    config.startingMana = 1;
    config.manaPerTurn = 1;
    config.manaCap = 3;
    config.deckIds = {"aggro", "control"};

    const auto report = balance::runCardSensitivity(project, config, 12, 1);
    ASSERT_TRUE(report.has_value()) << report.error().message;
    EXPECT_EQ(report->project, "Sensitivity");
    EXPECT_EQ(report->matchesPerVariant, 12u);
    EXPECT_EQ(report->variants, 2u);
    ASSERT_EQ(report->cards.size(), 2u);
    for (const auto& card : report->cards) {
        EXPECT_EQ(card.baselineMatches, 12u);
        EXPECT_EQ(card.variantMatches, 12u);
        EXPECT_GE(card.deltaMilli, -1000);
        EXPECT_LE(card.deltaMilli, 1000);
        EXPECT_TRUE(card.lowSample);  // 12 < kMinReliableBalanceMatches
    }
    EXPECT_NE(report->summary.find("one-card variants"), std::string::npos);

    const auto again = balance::runCardSensitivity(project, config, 12, 1);
    ASSERT_TRUE(again.has_value()) << again.error().message;
    EXPECT_EQ(report->toJSON().dump(), again->toJSON().dump());

    const auto selected = balance::runCardSensitivity(project, config, 8, 1, {"mend"});
    ASSERT_TRUE(selected.has_value()) << selected.error().message;
    EXPECT_EQ(selected->variants, 1u);
    ASSERT_EQ(selected->cards.size(), 1u);
    EXPECT_EQ(selected->cards.front().cardId, "mend");
    EXPECT_EQ(selected->cards.front().deckId, "control");

    const auto missing = balance::runCardSensitivity(project, config, 8, 1, {"missing"});
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, "invalid-card");

    fs::remove_all(freshTempDir());
}

TEST(BalanceReport, AggregatesEntityAndZoneEffectTotals) {
    replay::SimulationResult simulation;
    simulation.matches = 1;
    simulation.jobs = 1;
    simulation.totalActions = 2;
    simulation.allOk = true;
    auto result = makeResult(0, "player-1", "eliminated", 2, {});
    duel::ReplayEntry lash;
    lash.action = "play";
    lash.player = "player-1";
    lash.cardId = "lash";
    lash.entityDamage = 2;
    duel::ReplayEntry sunder;
    sunder.action = "play";
    sunder.player = "player-1";
    sunder.cardId = "sunder";
    sunder.destroy = 1;
    duel::ReplayEntry forbid;
    forbid.action = "play";
    forbid.player = "player-2";
    forbid.cardId = "forbid";
    forbid.discard = 1;
    result.summary.replay = {lash, sunder, forbid};
    simulation.results.push_back(result);

    const auto report = balance::buildBalanceReport(makeProject(), makeConfig(), simulation);
    EXPECT_EQ(report.formatVersion, 4u);
    const auto& lashStats = report.cards.at("lash");
    EXPECT_EQ(lashStats.entityDamage, 2);
    EXPECT_EQ(report.cards.at("sunder").destroy, 1);
    EXPECT_EQ(report.cards.at("forbid").discard, 1);
    EXPECT_EQ(report.players.at("player-1").entityDamage, 2);
    EXPECT_EQ(report.players.at("player-1").destroy, 1);
    EXPECT_EQ(report.players.at("player-2").discard, 1);

    const auto json = report.toJSON();
    EXPECT_EQ(json.at("format_version").get<std::uint32_t>(), 4u);
    EXPECT_EQ(json.at("cards").at("lash").at("entity_damage").get<std::int64_t>(), 2);
    EXPECT_EQ(json.at("players").at("player-2").at("discard").get<std::int64_t>(), 1);

    // Legacy v3 reports omit the new totals and load with zero defaults.
    auto legacy = report.toJSON();
    legacy["format_version"] = 3;
    for (auto& [key, value] : legacy["players"].items()) {
        for (const char* field : {"entity_damage", "entity_heal", "destroy", "exile", "discard"}) {
            value.erase(field);
        }
    }
    for (auto& [key, value] : legacy["cards"].items()) {
        for (const char* field : {"entity_damage", "entity_heal", "destroy", "exile", "discard"}) {
            value.erase(field);
        }
    }
    auto loaded = balance::balanceReportFromJSON(legacy);
    ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
    EXPECT_EQ(loaded->formatVersion, 4u);
    EXPECT_EQ(loaded->cards.at("lash").entityDamage, 0);
    EXPECT_EQ(loaded->players.at("player-1").destroy, 0);
}

TEST(BalanceReport, ComparisonIncludesEntityAndZoneDeltas) {
    replay::SimulationResult baselineSim;
    baselineSim.matches = 1;
    baselineSim.jobs = 1;
    baselineSim.totalActions = 1;
    baselineSim.allOk = true;
    auto baselineResult = makeResult(0, "player-1", "eliminated", 2, {});
    duel::ReplayEntry lash;
    lash.action = "play";
    lash.player = "player-1";
    lash.cardId = "lash";
    lash.entityDamage = 1;
    lash.entityHeal = 1;
    lash.destroy = 1;
    lash.exile = 1;
    lash.discard = 1;
    baselineResult.summary.replay = {lash};
    baselineSim.results.push_back(baselineResult);

    replay::SimulationResult currentSim = baselineSim;
    currentSim.results[0].summary.replay[0].entityDamage = 3;
    currentSim.results[0].summary.replay[0].entityHeal = 0;
    currentSim.results[0].summary.replay[0].destroy = 2;
    currentSim.results[0].summary.replay[0].exile = 0;
    currentSim.results[0].summary.replay[0].discard = 4;

    const auto baseline = balance::buildBalanceReport(makeProject(), makeConfig(), baselineSim);
    const auto current = balance::buildBalanceReport(makeProject(), makeConfig(), currentSim);
    const auto delta = balance::compareBalance(baseline, current);

    EXPECT_EQ(delta.playerEntityDamageDeltas.at("player-1"), 2);
    EXPECT_EQ(delta.playerEntityHealDeltas.at("player-1"), -1);
    EXPECT_EQ(delta.playerDestroyDeltas.at("player-1"), 1);
    EXPECT_EQ(delta.playerExileDeltas.at("player-1"), -1);
    EXPECT_EQ(delta.playerDiscardDeltas.at("player-1"), 3);
    EXPECT_EQ(delta.cardEntityDamageDeltas.at("lash"), 2);
    EXPECT_EQ(delta.cardEntityHealDeltas.at("lash"), -1);
    EXPECT_EQ(delta.cardDestroyDeltas.at("lash"), 1);
    EXPECT_EQ(delta.cardExileDeltas.at("lash"), -1);
    EXPECT_EQ(delta.cardDiscardDeltas.at("lash"), 3);

    const auto json = delta.toJSON();
    EXPECT_EQ(json.at("player_entity_damage_deltas").at("player-1").get<std::int64_t>(), 2);
    EXPECT_EQ(json.at("player_entity_heal_deltas").at("player-1").get<std::int64_t>(), -1);
    EXPECT_EQ(json.at("player_destroy_deltas").at("player-1").get<std::int64_t>(), 1);
    EXPECT_EQ(json.at("player_exile_deltas").at("player-1").get<std::int64_t>(), -1);
    EXPECT_EQ(json.at("player_discard_deltas").at("player-1").get<std::int64_t>(), 3);
    EXPECT_EQ(json.at("card_entity_damage_deltas").at("lash").get<std::int64_t>(), 2);
    EXPECT_EQ(json.at("card_entity_heal_deltas").at("lash").get<std::int64_t>(), -1);
    EXPECT_EQ(json.at("card_destroy_deltas").at("lash").get<std::int64_t>(), 1);
    EXPECT_EQ(json.at("card_exile_deltas").at("lash").get<std::int64_t>(), -1);
    EXPECT_EQ(json.at("card_discard_deltas").at("lash").get<std::int64_t>(), 3);
}

TEST(BalanceReport, LegacyV1AndV2ReportsLoadWithDefaultsAndRecomputedStats) {
    // Minimal v1 report: no format_version, no v2 interval/low-sample fields,
    // no v3 removal of jobs, and no v4 entity/zone totals.
    const nlohmann::json v1 = {
        {"project", "CardForge"},
        {"version", "1.0.0"},
        {"matches", 4},
        {"jobs", 2},
        {"all_ok", true},
        {"failed_matches", 0},
        {"total_actions", 8},
        {"total_ticks", 40},
        {"average_ticks_milli", 10000},
        {"winners", {{"player-1", 2}, {"player-2", 2}}},
        {"reasons", {{"eliminated", 4}}},
        {"players",
         {{"player-1",
           {{"deck", "aggro"},
            {"matches", 4},
            {"wins", 2},
            {"damage", 6},
            {"heal", 2},
            {"draw", 1}}},
          {"player-2",
           {{"deck", "control"},
            {"matches", 4},
            {"wins", 2},
            {"damage", 4},
            {"heal", 1},
            {"draw", 0}}}}},
        {"cards",
         {{"fireball",
           {{"plays", 3}, {"damage", 6}, {"heal", 0}, {"draw", 0}}}}},
        {"summary", "CardForge: 4 matches"},
    };
    auto loadedV1 = balance::balanceReportFromJSON(v1);
    ASSERT_TRUE(loadedV1.has_value()) << loadedV1.error().message;
    EXPECT_EQ(loadedV1->formatVersion, 4u);
    EXPECT_EQ(loadedV1->jobs, 2u);
    EXPECT_EQ(loadedV1->players.at("player-1").winRateMilli, 500u);
    EXPECT_GT(loadedV1->players.at("player-1").winRateLowMilli, 0u);
    EXPECT_LT(loadedV1->players.at("player-1").winRateLowMilli, 500u);
    EXPECT_GT(loadedV1->players.at("player-1").winRateHighMilli, 500u);
    EXPECT_LE(loadedV1->players.at("player-1").winRateHighMilli, 1000u);
    EXPECT_TRUE(loadedV1->players.at("player-1").lowSample);
    ASSERT_FALSE(loadedV1->warnings.empty());
    EXPECT_EQ(loadedV1->warnings.front(), "low_sample_size");
    EXPECT_EQ(loadedV1->players.at("player-1").entityDamage, 0);
    EXPECT_EQ(loadedV1->players.at("player-2").discard, 0);
    EXPECT_EQ(loadedV1->cards.at("fireball").destroy, 0);
    EXPECT_EQ(loadedV1->cards.at("fireball").exile, 0);
    EXPECT_EQ(loadedV1->cards.at("fireball").discard, 0);

    // Minimal v2 report carries format_version and stale interval fields; the
    // reader recomputes the derived values deterministically.
    nlohmann::json v2 = v1;
    v2["format_version"] = 2;
    v2["players"]["player-1"]["win_rate_milli"] = 999;
    v2["players"]["player-1"]["win_rate_low_milli"] = 999;
    v2["players"]["player-1"]["win_rate_high_milli"] = 999;
    v2["players"]["player-1"]["low_sample"] = false;
    v2["warnings"] = nlohmann::json::array({"stale_warning"});
    auto loadedV2 = balance::balanceReportFromJSON(v2);
    ASSERT_TRUE(loadedV2.has_value()) << loadedV2.error().message;
    EXPECT_EQ(loadedV2->formatVersion, 4u);
    EXPECT_EQ(loadedV2->players.at("player-1").winRateMilli, 500u);
    EXPECT_LT(loadedV2->players.at("player-1").winRateLowMilli, 500u);
    EXPECT_GT(loadedV2->players.at("player-1").winRateHighMilli, 500u);
    EXPECT_TRUE(loadedV2->players.at("player-1").lowSample);
    ASSERT_FALSE(loadedV2->warnings.empty());
    EXPECT_EQ(loadedV2->warnings.front(), "low_sample_size");
    EXPECT_EQ(loadedV2->players.at("player-1").entityHeal, 0);
    EXPECT_EQ(loadedV2->cards.at("fireball").entityDamage, 0);
}

}  // namespace

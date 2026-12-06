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

TEST(BalanceReport, JSONIsDeterministicAndRoundTrips) {
    const auto report =
        balance::buildBalanceReport(makeProject(), makeConfig(), makeSimulation());

    const auto first = report.toJSON();
    const auto second = report.toJSON();
    EXPECT_EQ(first.dump(), second.dump());
    EXPECT_EQ(first.at("format_version").get<std::uint32_t>(), 1u);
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
    newer["format_version"] = 2;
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

}  // namespace

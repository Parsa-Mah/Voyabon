// voyabon-replay - Milestone 4 backend tests.
// Covers: JSONL archive (streaming events, checkpoint cadence, duplicate
// guard), checkpoint+tail seeking (byte-identical to full replay), mass
// simulation (scheduling-independent aggregates, determinism).
#include <gtest/gtest.h>

#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "voyabon/duel_config.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/replay.hpp"

namespace {

voyabon::core::CardDefinition fireball(std::int32_t amount = 6, std::int32_t cost = 4) {
    voyabon::core::EffectRecord effect("damage", nlohmann::json{{"amount", amount}});
    return voyabon::core::CardDefinition("fireball", "Fireball", cost, {effect});
}

/// The canonical 8-card CardForge project (mirrors projects/cardforge/).
voyabon::core::Project makeProject() {
    voyabon::core::MatchConfig matchConfig{2, 32};
    voyabon::core::Deck deck1("deck-1", {{"fireball", 8}});
    voyabon::core::Deck deck2("deck-2", {{"fireball", 8}});
    return voyabon::core::Project("CardForge", "0.1.0", {fireball()}, matchConfig, {deck1, deck2});
}

voyabon::duel::DuelConfig makeConfig() {
    voyabon::duel::DuelConfig config;
    config.hp = 20;
    config.startingHand = 4;
    config.drawPerTurn = 1;
    // Mana-neutral: these replay tests care about archive/seek mechanics, not
    // the mana curve. Enough mana for the cost-4 Fireball every turn keeps the
    // historical 7-tick match and the event-count expectations below stable.
    config.startingMana = 4;
    config.manaPerTurn = 0;
    config.manaCap = 4;
    config.deckIds = {"deck-1", "deck-2"};
    return config;
}

std::filesystem::path makeTempLog(const std::string& testName) {
    auto dir = std::filesystem::temp_directory_path() / "voyabon-replay-tests";
    std::filesystem::create_directories(dir);
    return dir / ("log-" + testName + ".jsonl");
}

std::vector<const nlohmann::json*> eventsFor(const std::vector<nlohmann::json>& events,
                                             const std::string& matchId, const std::string& type) {
    std::vector<const nlohmann::json*> out;
    for (const auto& event : events) {
        if (event.value("match_id", std::string{}) != matchId) continue;
        if (type.empty() || event.value("type", std::string{}) == type) out.push_back(&event);
    }
    return out;
}

}  // namespace

// --- Archive ─────────────────────────────────────────────────────────────────

TEST(ReplayArchive, ArchiveProducesStreamingLog) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("archive");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath);
    auto& summary = outcome.summary;
    ASSERT_TRUE(summary.ok);

    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());

    const auto& eventsVec = *events;
    EXPECT_EQ(eventsVec.size(), 1u + summary.state.tickCount + 1u);

    const auto matchStarts = eventsFor(eventsVec, eventsVec[0]["match_id"], "match_start");
    EXPECT_EQ(matchStarts.size(), 1u);
    EXPECT_EQ(eventsVec[0]["initial_state"]["tick_count"], 0);

    const auto matchEnds = eventsFor(eventsVec, eventsVec[0]["match_id"], "match_end");
    ASSERT_EQ(matchEnds.size(), 1u);
    EXPECT_EQ((*matchEnds[0])["tick"], summary.state.tickCount);
    EXPECT_EQ((*matchEnds[0])["winner"], summary.winner);
    EXPECT_EQ((*matchEnds[0])["reason"], summary.reason);

    // Action lines carry player, tick, action type.
    const auto actions = eventsFor(eventsVec, eventsVec[0]["match_id"], "action");
    ASSERT_EQ(actions.size(), summary.state.tickCount);
    for (std::size_t i = 0; i < actions.size(); ++i) {
        EXPECT_EQ((*actions[i])["tick"], i + 1u);
        EXPECT_TRUE((*actions[i]).contains("player"));
        EXPECT_TRUE((*actions[i]).contains("action"));
    }

    std::filesystem::remove(logPath);
}

TEST(ReplayArchive, CheckpointCadenceEvery8Ticks) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("cadence");
    std::filesystem::remove(logPath);

    voyabon::duel::DuelSummary summary;
    {
        voyabon::replay::JsonlLogWriter writer(logPath);
        summary = voyabon::replay::runAndLogMatch(
            project, config, "cadence-test", 0, writer, 2357655889036554453,
            2 /* tiny interval to exercise many checkpoints */);
    }  // writer closes the file here
    ASSERT_TRUE(summary.ok);

    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());
    const auto checkpoints = eventsFor(*events, "cadence-test", "checkpoint");
    const std::uint64_t finalTick = summary.state.tickCount;
    EXPECT_EQ(checkpoints.size(), finalTick / 2u);

    std::filesystem::remove(logPath);
}

TEST(ReplayArchive, RefusesDuplicateMatchId) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("dup");
    std::filesystem::remove(logPath);

    auto first = voyabon::replay::archiveMatch(project, config, logPath);
    ASSERT_TRUE(first.summary.ok);

    auto second = voyabon::replay::archiveMatch(project, config, logPath);
    EXPECT_FALSE(second.summary.ok);
    EXPECT_EQ(second.summary.error.code, "duplicate-match");

    std::filesystem::remove(logPath);
}

// --- Seek ─────────────────────────────────────────────────────────────────────

TEST(ReplaySeek, SeekMatchesFullReplayForAllTicks) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("seek");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath);
    auto& summary = outcome.summary;
    ASSERT_TRUE(summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());
    const std::string actualMatchId = events->at(0)["match_id"].get<std::string>();

    const std::uint64_t finalTick = summary.state.tickCount;
    for (std::uint64_t target = 0; target <= finalTick; ++target) {
        auto state = voyabon::replay::seekTo(*events, project, actualMatchId, target);
        ASSERT_TRUE(state.has_value()) << "seek failed at tick " << target;

        // Compare against full replay from tick 0 (no checkpoints).
        auto full = voyabon::duel::createDuel(project, config);
        ASSERT_TRUE(full.has_value());
        for (std::uint64_t t = 0; t < target; ++t) {
            auto action = voyabon::duel::chooseAction(*full, project);
            auto next = voyabon::duel::applyAction(*full, action, project);
            ASSERT_TRUE(next.has_value());
            *full = *next;
        }
        EXPECT_EQ(state->toJSON().dump(), full->toJSON().dump())
            << "seek at tick " << target << " differs from full replay";
    }

    // The un-checkpointed seek must also agree with the archived final state.
    auto archived = voyabon::replay::seekTo(*events, project, actualMatchId, finalTick);
    ASSERT_TRUE(archived.has_value());
    EXPECT_EQ(archived->toJSON().dump(), summary.state.toJSON().dump());

    std::filesystem::remove(logPath);
}

TEST(ReplaySeek, SeekErrorsOnMissingMatchAndBeyondEnd) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("seek-errors");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath);
    auto& summary = outcome.summary;
    ASSERT_TRUE(summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());

    // Missing match.
    auto missing = voyabon::replay::seekTo(*events, project, "no-such-match", 2);
    EXPECT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, "not-found");

    // Beyond match end.
    auto beyond = voyabon::replay::seekTo(*events, project, events->at(0)["match_id"], 99);
    EXPECT_FALSE(beyond.has_value());
    EXPECT_EQ(beyond.error().code, "out-of-range");

    std::filesystem::remove(logPath);
}

// --- Mass simulation ─────────────────────────────────────────────────────────

TEST(ReplaySim, AggregatesAreSchedulingIndependent) {
    auto project = makeProject();
    auto config = makeConfig();

    auto sequential = voyabon::replay::runSimulation(project, config, 6, 1);
    auto parallel = voyabon::replay::runSimulation(project, config, 6, 3);

    ASSERT_EQ(sequential.matches, 6u);
    ASSERT_EQ(parallel.matches, 6u);
    // `jobs` is intentionally different (the whole point of parallel runs),
    // so compare everything else.
    auto seqJson = sequential.toJSON();
    seqJson.erase("jobs");
    auto parJson = parallel.toJSON();
    parJson.erase("jobs");
    EXPECT_EQ(seqJson.dump(), parJson.dump());
    EXPECT_TRUE(sequential.allOk);
    EXPECT_EQ(sequential.totalActions, parallel.totalActions);
    EXPECT_EQ(sequential.jobs, 1u);
    EXPECT_EQ(parallel.jobs, 3u);

    // Per-match checksums are identical across scheduling (index-ordered).
    for (std::uint32_t i = 0; i < 6; ++i) {
        EXPECT_EQ(sequential.results[i].checksum, parallel.results[i].checksum);
        EXPECT_EQ(sequential.results[i].summary.winner, parallel.results[i].summary.winner);
    }
}

TEST(ReplaySim, SeedOverrideIsDeterministic) {
    auto project = makeProject();
    auto config = makeConfig();

    auto once = voyabon::replay::runSimulation(project, config, 3, 1, std::nullopt, 42);
    auto twice = voyabon::replay::runSimulation(project, config, 3, 1, std::nullopt, 42);
    EXPECT_EQ(once.toJSON().dump(), twice.toJSON().dump());

    // Same seeds -> same checksums; every match uses the override, so all are equal.
    for (const auto& r : once.results) {
        EXPECT_EQ(r.seedHash, 42u);
        EXPECT_EQ(r.checksum, once.results[0].checksum);
    }
}

TEST(ReplaySim, ParallelAggregateMatchesSequentialWithUnevenDistribution) {
    // 17 matches over 4 workers exercises uneven job distribution; the
    // aggregate must be identical to the sequential run (D-01).
    auto project = makeProject();
    auto config = makeConfig();

    auto sequential = voyabon::replay::runSimulation(project, config, 17, 1);
    auto parallel = voyabon::replay::runSimulation(project, config, 17, 4);

    EXPECT_EQ(sequential.totalActions, parallel.totalActions);
    EXPECT_EQ(sequential.allOk, parallel.allOk);
    ASSERT_EQ(sequential.results.size(), parallel.results.size());
    for (std::size_t i = 0; i < sequential.results.size(); ++i) {
        EXPECT_EQ(sequential.results[i].checksum, parallel.results[i].checksum);
    }
}

TEST(ReplayArchive, MatchStartCarriesFormatVersion) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("format-version");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath);
    ASSERT_TRUE(outcome.summary.ok);

    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());
    ASSERT_FALSE(events->empty());
    EXPECT_EQ(events->at(0)["type"].get<std::string>(), "match_start");
    EXPECT_EQ(events->at(0)["format_version"].get<std::uint64_t>(),
              voyabon::replay::kReplayFormatVersion);

    std::filesystem::remove(logPath);
}

TEST(ReplaySeek, MissingFormatVersionRejectedAsPreMana) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("format-version-missing");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath);
    ASSERT_TRUE(outcome.summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());
    const std::string matchId = events->at(0)["match_id"].get<std::string>();
    events->at(0).erase("format_version");  // simulate a pre-versioning log (v1)

    // Version 1 predates the mana economy: its state snapshots have no mana
    // fields and its actions assume cost does not gate playability, so seek
    // rejects it instead of silently reinterpreting it.
    auto state =
        voyabon::replay::seekTo(*events, project, matchId, outcome.summary.state.tickCount);
    ASSERT_FALSE(state.has_value());
    EXPECT_EQ(state.error().code, "unsupported-format-version");

    std::filesystem::remove(logPath);
}

TEST(ReplaySeek, FutureFormatVersionRejected) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("format-version-future");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath);
    ASSERT_TRUE(outcome.summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());
    const std::string matchId = events->at(0)["match_id"].get<std::string>();
    events->at(0)["format_version"] = voyabon::replay::kReplayFormatVersion + 1;

    auto state = voyabon::replay::seekTo(*events, project, matchId, 0);
    ASSERT_FALSE(state.has_value());
    EXPECT_EQ(state.error().code, "unsupported-format-version");

    std::filesystem::remove(logPath);
}

TEST(ReplayList, ListsArchivedMatchWithOutcome) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("list");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath);
    ASSERT_TRUE(outcome.summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());

    auto matches = voyabon::replay::listMatches(*events);
    ASSERT_TRUE(matches.has_value()) << matches.error().message;
    ASSERT_EQ(matches->size(), 1u);
    const auto& info = matches->front();
    EXPECT_EQ(info.matchId, outcome.matchId);
    EXPECT_TRUE(info.ended);
    EXPECT_TRUE(info.ok);
    EXPECT_EQ(info.endTick, outcome.summary.state.tickCount);
    EXPECT_EQ(info.winner, outcome.summary.winner);
    EXPECT_EQ(info.reason, outcome.summary.reason);
    EXPECT_EQ(info.formatVersion, voyabon::replay::kReplayFormatVersion);

    std::filesystem::remove(logPath);
}

TEST(ReplayList, RejectsOldAndFutureFormatVersions) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("list-version");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath);
    ASSERT_TRUE(outcome.summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());

    auto future = *events;
    future.at(0)["format_version"] = voyabon::replay::kReplayFormatVersion + 1;
    const auto futureResult = voyabon::replay::listMatches(future);
    ASSERT_FALSE(futureResult.has_value());
    EXPECT_EQ(futureResult.error().code, "unsupported-format-version");

    auto old = *events;
    old.at(0).erase("format_version");
    const auto oldResult = voyabon::replay::listMatches(old);
    ASSERT_FALSE(oldResult.has_value());
    EXPECT_EQ(oldResult.error().code, "unsupported-format-version");

    std::filesystem::remove(logPath);
}

TEST(ReplayList, ListsSimulatedMatchesSortedByIndex) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("list-sim");
    std::filesystem::remove(logPath);

    auto result = voyabon::replay::runSimulation(project, config, 4, 2, logPath);
    ASSERT_TRUE(result.allOk);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());

    auto matches = voyabon::replay::listMatches(*events);
    ASSERT_TRUE(matches.has_value()) << matches.error().message;
    ASSERT_EQ(matches->size(), 4u);
    for (std::size_t i = 0; i < matches->size(); ++i) {
        EXPECT_EQ(matches->at(i).matchIndex, static_cast<std::uint32_t>(i));
        EXPECT_TRUE(matches->at(i).ended);
        EXPECT_EQ(matches->at(i).matchId, result.results.at(i).matchId);
    }

    std::filesystem::remove(logPath);
}

TEST(ReplaySim, LogsPerMatchEvents) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("sim");
    std::filesystem::remove(logPath);

    auto result = voyabon::replay::runSimulation(project, config, 4, 2, logPath, std::nullopt,
                                                 2 /* tiny interval */);
    ASSERT_TRUE(result.allOk);

    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());

    std::set<std::string> matchIds;
    for (const auto& event : *events) {
        if (event.value("type", std::string{}) == "match_start") {
            matchIds.insert(event["match_id"].get<std::string>());
        }
    }
    EXPECT_EQ(matchIds.size(), 4u);
    for (const auto& id : matchIds) {
        EXPECT_EQ(eventsFor(*events, id, "match_start").size(), 1u);
        EXPECT_EQ(eventsFor(*events, id, "match_end").size(), 1u);
        EXPECT_EQ(eventsFor(*events, id, "action").size(), 7u);  // 7 ticks per match
    }

    std::filesystem::remove(logPath);
}

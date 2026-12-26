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

/// Synthetic 8-fireball project for replay mechanics (not a mirror of projects/cardforge/).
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
    // `jobs` is host-dependent metadata and is omitted from the deterministic
    // report, so both runs serialize byte-identically.
    const auto seqJson = sequential.toJSON();
    const auto parJson = parallel.toJSON();
    EXPECT_FALSE(seqJson.contains("jobs"));
    EXPECT_FALSE(parJson.contains("jobs"));
    EXPECT_EQ(seqJson.dump(), parJson.dump());
    EXPECT_TRUE(sequential.allOk);
    EXPECT_EQ(sequential.totalActions, parallel.totalActions);
    EXPECT_EQ(sequential.jobs, 1u);
    EXPECT_EQ(parallel.jobs, 3u);
    // 64-bit checksums use exact hex strings for cross-language clients.
    ASSERT_EQ(seqJson["match_checksums"].size(), 6u);
    EXPECT_EQ(seqJson["match_checksums"][0].get<std::string>(),
              voyabon::core::formatHashHex(sequential.results[0].checksum));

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

TEST(ReplayList, RejectsMalformedFieldTypesWithStructuredErrors) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("list-malformed");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath);
    ASSERT_TRUE(outcome.summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());

    auto badIndex = *events;
    badIndex.at(0)["match_index"] = "not-a-number";
    const auto indexResult = voyabon::replay::listMatches(badIndex);
    ASSERT_FALSE(indexResult.has_value());
    EXPECT_EQ(indexResult.error().code, "invalid-type");
    EXPECT_EQ(indexResult.error().context.value("field", std::string()), "match_index");

    auto badId = *events;
    badId.at(0)["match_id"] = 7;
    const auto idResult = voyabon::replay::listMatches(badId);
    ASSERT_FALSE(idResult.has_value());
    EXPECT_EQ(idResult.error().code, "invalid-type");
    EXPECT_EQ(idResult.error().context.value("field", std::string()), "match_id");

    auto badEnd = *events;
    for (auto& event : badEnd) {
        if (event.contains("type") && event["type"] == "match_end") {
            event["tick"] = "bad";
        }
    }
    const auto endResult = voyabon::replay::listMatches(badEnd);
    ASSERT_FALSE(endResult.has_value());
    EXPECT_EQ(endResult.error().code, "invalid-type");
    EXPECT_EQ(endResult.error().context.value("field", std::string()), "tick");

    auto badAction = *events;
    bool changedAction = false;
    for (auto& event : badAction) {
        if (event.contains("type") && event["type"] == "action") {
            event["action"] = 7;
            changedAction = true;
            break;
        }
    }
    ASSERT_TRUE(changedAction);
    const auto diagnosis =
        voyabon::replay::verifyReplayChecksums(badAction, project, outcome.matchId);
    ASSERT_FALSE(diagnosis.has_value());
    EXPECT_EQ(diagnosis.error().code, "invalid-type");
    EXPECT_EQ(diagnosis.error().context.value("field", std::string()), "action");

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

// --- Per-tick checksums and divergence (Q-14) ---------------------------------

TEST(ReplayChecksum, StableAndStateSensitive) {
    auto project = makeProject();
    auto config = makeConfig();
    auto initial = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(initial.has_value());

    const auto checksum = voyabon::duel::stateChecksum(*initial);
    auto copy = *initial;
    EXPECT_EQ(checksum, voyabon::duel::stateChecksum(copy));
    EXPECT_EQ(voyabon::duel::stateChecksumHex(*initial),
              voyabon::core::formatHashHex(checksum));

    auto action = voyabon::duel::chooseAction(*initial, project);
    auto next = voyabon::duel::applyAction(*initial, action, project);
    ASSERT_TRUE(next.has_value());
    EXPECT_NE(checksum, voyabon::duel::stateChecksum(*next));
}

TEST(ReplayArchive, WritesV3ChecksumsAndVerifies) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("checksums-v3");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath);
    ASSERT_TRUE(outcome.summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());

    auto starts = eventsFor(*events, outcome.matchId, "match_start");
    auto actions = eventsFor(*events, outcome.matchId, "action");
    auto checkpoints = eventsFor(*events, outcome.matchId, "checkpoint");
    auto ends = eventsFor(*events, outcome.matchId, "match_end");
    ASSERT_EQ(starts.size(), 1u);
    ASSERT_FALSE(actions.empty());
    ASSERT_EQ(ends.size(), 1u);
    EXPECT_TRUE(starts.front()->contains("initial_checksum"));
    for (const auto* action : actions) EXPECT_TRUE(action->contains("state_checksum"));
    for (const auto* checkpoint : checkpoints) {
        EXPECT_TRUE(checkpoint->contains("state_checksum"));
    }
    EXPECT_TRUE(ends.front()->contains("final_checksum"));

    auto diagnosis = voyabon::replay::verifyReplayChecksums(*events, project, outcome.matchId);
    ASSERT_TRUE(diagnosis.has_value()) << diagnosis.error().message;
    EXPECT_TRUE(diagnosis->ok);
    EXPECT_TRUE(diagnosis->checksumVerified);
    EXPECT_EQ(diagnosis->reason, "none");
    EXPECT_EQ(diagnosis->ticksCompared, actions.size());

    std::filesystem::remove(logPath);
}

TEST(ReplaySeek, RejectsTamperedV3Checksum) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("checksums-tamper-seek");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath);
    ASSERT_TRUE(outcome.summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());
    std::uint64_t tamperedTick = 0;
    bool tampered = false;
    for (auto& event : *events) {
        if (event.value("type", std::string{}) != "action") continue;
        if (event.value("match_id", std::string{}) != outcome.matchId) continue;
        tamperedTick = event.value("tick", std::uint64_t{0});
        event["state_checksum"] = "0x0000000000000000";
        tampered = true;
        break;
    }
    ASSERT_TRUE(tampered);

    auto state = voyabon::replay::seekTo(*events, project, outcome.matchId, tamperedTick);
    ASSERT_FALSE(state.has_value());
    EXPECT_EQ(state.error().code, "checksum-mismatch");
    EXPECT_EQ(state.error().context.value("tick", std::uint64_t{0}), tamperedTick);

    auto diagnosis = voyabon::replay::verifyReplayChecksums(*events, project, outcome.matchId);
    ASSERT_TRUE(diagnosis.has_value());
    EXPECT_FALSE(diagnosis->ok);
    EXPECT_EQ(diagnosis->reason, "checksum");
    EXPECT_EQ(diagnosis->firstDivergentTick, tamperedTick);

    std::filesystem::remove(logPath);
}

TEST(ReplaySeek, ReadsV2LogsWithoutChecksums) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("checksums-v2");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath);
    ASSERT_TRUE(outcome.summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());
    for (auto& event : *events) {
        event.erase("initial_checksum");
        event.erase("state_checksum");
        event.erase("final_checksum");
    }
    events->at(0)["format_version"] = 2;

    // Legacy numeric seed_hash in v2/v3 logs stays readable alongside hex
    // match_start and state snapshots in v4.
    ASSERT_TRUE(events->at(0)["seed_hash"].is_string());
    const auto seed = voyabon::core::hashFromHex(events->at(0)["seed_hash"].get<std::string>());
    ASSERT_TRUE(seed.has_value());
    events->at(0)["seed_hash"] = *seed;
    events->at(0)["initial_state"]["seed_hash"] = *seed;
    for (auto& event : *events) {
        if (!event.contains("type") || event["type"] != "checkpoint") continue;
        if (event.contains("state") && event["state"].is_object()) {
            event["state"]["seed_hash"] = *seed;
        }
    }

    auto state = voyabon::replay::seekTo(*events, project, outcome.matchId,
                                         outcome.summary.state.tickCount);
    ASSERT_TRUE(state.has_value()) << state.error().message;
    EXPECT_EQ(state->seedHash, outcome.summary.state.seedHash);
    EXPECT_EQ(state->toJSON()["seed_hash"], voyabon::core::formatHashHex(state->seedHash));

    auto listed = voyabon::replay::listMatches(*events);
    ASSERT_TRUE(listed.has_value()) << listed.error().message;
    ASSERT_EQ(listed->size(), 1u);
    EXPECT_EQ(listed->front().seedHash, outcome.summary.state.seedHash);

    auto diagnosis = voyabon::replay::verifyReplayChecksums(*events, project, outcome.matchId);
    ASSERT_TRUE(diagnosis.has_value());
    EXPECT_TRUE(diagnosis->ok);
    EXPECT_FALSE(diagnosis->checksumVerified);

    std::filesystem::remove(logPath);
}

TEST(ReplayFormat, SequentialMatchesRegardJobCountAsMetadata) {
    auto project = makeProject();
    auto config = makeConfig();
    auto oneWorker = voyabon::replay::runSimulation(project, config, 4, 1);
    auto threeWorkers = voyabon::replay::runSimulation(project, config, 4, 3);
    EXPECT_EQ(oneWorker.toJSON().dump(), threeWorkers.toJSON().dump());
}

TEST(ReplayFormat, V3NumericSeedLogsKeepVerifyingWithV4Reader) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("v3-numeric-seed");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath);
    ASSERT_TRUE(outcome.summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());
    auto& start = events->at(0);
    ASSERT_TRUE(start.contains("seed_hash") && start["seed_hash"].is_string());
    const auto seed = voyabon::core::hashFromHex(start["seed_hash"].get<std::string>());
    ASSERT_TRUE(seed.has_value());
    start["seed_hash"] = *seed;
    start["format_version"] = 3;
    start["initial_state"]["seed_hash"] = *seed;
    for (auto& event : *events) {
        if (event.value("type", std::string{}) == "checkpoint" &&
            event.contains("state") && event["state"].is_object()) {
            event["state"]["seed_hash"] = *seed;
        }
    }

    auto diagnosis = voyabon::replay::verifyReplayChecksums(*events, project, outcome.matchId);
    ASSERT_TRUE(diagnosis.has_value()) << diagnosis.error().message;
    EXPECT_TRUE(diagnosis->ok);
    EXPECT_TRUE(diagnosis->checksumVerified);
    EXPECT_EQ(diagnosis->formatVersion, 3u);

    auto state = voyabon::replay::seekTo(*events, project, outcome.matchId,
                                         outcome.summary.state.tickCount);
    ASSERT_TRUE(state.has_value()) << state.error().message;
    EXPECT_EQ(state->seedHash, outcome.summary.state.seedHash);

    std::filesystem::remove(logPath);
}

TEST(ReplayDiagnose, CompareIdenticalLogs) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logA = makeTempLog("checksums-compare-a");
    auto logB = makeTempLog("checksums-compare-b");
    std::filesystem::remove(logA);
    std::filesystem::remove(logB);

    auto outcomeA = voyabon::replay::archiveMatch(project, config, logA);
    auto outcomeB = voyabon::replay::archiveMatch(project, config, logB);
    ASSERT_TRUE(outcomeA.summary.ok);
    ASSERT_TRUE(outcomeB.summary.ok);
    auto eventsA = voyabon::replay::readLog(logA);
    auto eventsB = voyabon::replay::readLog(logB);
    ASSERT_TRUE(eventsA.has_value());
    ASSERT_TRUE(eventsB.has_value());

    auto diagnosis = voyabon::replay::compareReplays(*eventsA, project, outcomeA.matchId,
                                                     *eventsB, outcomeB.matchId);
    ASSERT_TRUE(diagnosis.has_value()) << diagnosis.error().message;
    EXPECT_TRUE(diagnosis->ok);
    EXPECT_EQ(diagnosis->reason, "none");
    EXPECT_EQ(diagnosis->ticksCompared, eventsFor(*eventsA, outcomeA.matchId, "action").size());
    EXPECT_EQ(diagnosis->checksumA, diagnosis->checksumB);

    std::filesystem::remove(logA);
    std::filesystem::remove(logB);
}

TEST(ReplayDiagnose, CompareDetectsFirstDivergentAction) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logA = makeTempLog("checksums-diverge-a");
    auto logB = makeTempLog("checksums-diverge-b");
    std::filesystem::remove(logA);
    std::filesystem::remove(logB);

    auto outcomeA = voyabon::replay::archiveMatch(project, config, logA);
    auto outcomeB = voyabon::replay::archiveMatch(project, config, logB);
    ASSERT_TRUE(outcomeA.summary.ok);
    ASSERT_TRUE(outcomeB.summary.ok);
    auto eventsA = voyabon::replay::readLog(logA);
    auto eventsB = voyabon::replay::readLog(logB);
    ASSERT_TRUE(eventsA.has_value());
    ASSERT_TRUE(eventsB.has_value());

    // Flip one action to end_turn in B: both are legal, states diverge, and the
    // action identity mismatch is reported at that tick. Checksums from the
    // original action no longer describe the mutated history, so drop them
    // from that point on and relabel B as a v2 fixture (where missing checksum
    // fields are allowed) so compareReplays still replays and compares states.
    eventsB->at(0)["format_version"] = 2;
    std::uint64_t changedTick = 0;
    bool changed = false;
    bool dropChecksums = false;
    for (auto& event : *eventsB) {
        if (event.value("match_id", std::string{}) != outcomeB.matchId) continue;
        if (dropChecksums) event.erase("state_checksum");
        if (changed) continue;
        if (event.value("type", std::string{}) != "action") continue;
        if (event.value("action", std::string{}) != "play") continue;
        changedTick = event.value("tick", std::uint64_t{0});
        event["action"] = "end_turn";
        event.erase("card_id");
        event.erase("instance_id");
        event.erase("state_checksum");
        dropChecksums = true;
        changed = true;
    }
    ASSERT_TRUE(changed);

    auto diagnosis = voyabon::replay::compareReplays(*eventsA, project, outcomeA.matchId,
                                                     *eventsB, outcomeB.matchId);
    ASSERT_TRUE(diagnosis.has_value()) << diagnosis.error().message;
    EXPECT_FALSE(diagnosis->ok);
    EXPECT_EQ(diagnosis->reason, "action");
    EXPECT_EQ(diagnosis->firstDivergentTick, changedTick);
    EXPECT_TRUE(diagnosis->stateA.is_object());
    EXPECT_TRUE(diagnosis->stateB.is_object());
    EXPECT_TRUE(diagnosis->actionA.is_object());
    EXPECT_TRUE(diagnosis->actionB.is_object());

    std::filesystem::remove(logA);
    std::filesystem::remove(logB);
}

TEST(ReplayDiagnose, CompareDetectsLengthMismatch) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logA = makeTempLog("checksums-length-a");
    auto logB = makeTempLog("checksums-length-b");
    std::filesystem::remove(logA);
    std::filesystem::remove(logB);

    auto outcomeA = voyabon::replay::archiveMatch(project, config, logA);
    auto outcomeB = voyabon::replay::archiveMatch(project, config, logB);
    ASSERT_TRUE(outcomeA.summary.ok);
    ASSERT_TRUE(outcomeB.summary.ok);
    auto eventsA = voyabon::replay::readLog(logA);
    auto eventsB = voyabon::replay::readLog(logB);
    ASSERT_TRUE(eventsA.has_value());
    ASSERT_TRUE(eventsB.has_value());

    // Drop the final action from B; the common prefix still matches.
    for (auto it = eventsB->rbegin(); it != eventsB->rend(); ++it) {
        if (it->value("type", std::string{}) == "action") {
            eventsB->erase(std::next(it).base());
            break;
        }
    }

    auto diagnosis = voyabon::replay::compareReplays(*eventsA, project, outcomeA.matchId,
                                                     *eventsB, outcomeB.matchId);
    ASSERT_TRUE(diagnosis.has_value()) << diagnosis.error().message;
    EXPECT_FALSE(diagnosis->ok);
    EXPECT_EQ(diagnosis->reason, "length");

    std::filesystem::remove(logA);
    std::filesystem::remove(logB);
}

// --- Interaction model replay v5 (Phase 12 P12.2, EV-144) ---------------------

namespace {

voyabon::core::Project makeInteractionProject() {
    auto bolt = voyabon::core::CardDefinition(
        "bolt", "Bolt", 0,
        {voyabon::core::EffectRecord("damage", nlohmann::json{{"amount", 2}})});
    auto ward = voyabon::core::CardDefinition(
        "ward", "Ward", 0,
        {voyabon::core::EffectRecord("heal", nlohmann::json{{"amount", 4}})});
    ward.timing = "instant";
    voyabon::core::MatchConfig matchConfig{2, 64};
    std::vector<voyabon::core::Deck::Entry> entries{{"bolt", 2}, {"ward", 2}, {"bolt", 4}};
    voyabon::core::Deck deck1("deck-1", entries);
    voyabon::core::Deck deck2("deck-2", entries);
    return voyabon::core::Project("CardForge", "0.1.0", {bolt, ward}, matchConfig, {deck1, deck2});
}

voyabon::duel::DuelConfig makeInteractionConfig() {
    voyabon::duel::DuelConfig config;
    config.hp = 10;
    config.startingHand = 4;
    config.drawPerTurn = 1;
    config.startingMana = 0;
    config.manaPerTurn = 0;
    config.manaCap = 1;
    config.deckIds = {"deck-1", "deck-2"};
    return config;
}

}  // namespace

TEST(ReplayInteraction, V5ArchiveWithPassesSeeksEveryTickAndVerifies) {
    auto project = makeInteractionProject();
    auto config = makeInteractionConfig();
    auto logPath = makeTempLog("interaction-v5");
    std::filesystem::remove(logPath);

    // Checkpoint every tick so mid-stack states are archived and restored.
    auto outcome = voyabon::replay::archiveMatch(project, config, logPath, std::nullopt, 1);
    ASSERT_TRUE(outcome.summary.ok) << outcome.summary.error.message;
    EXPECT_EQ(outcome.summary.reason, "eliminated");
    ASSERT_GT(outcome.summary.state.tickCount, 3u);

    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());
    const auto& eventsVec = *events;
    ASSERT_EQ(eventsVec.at(0)["format_version"].get<std::uint64_t>(),
              voyabon::replay::kReplayFormatVersion);
    EXPECT_EQ(eventsVec.at(0)["format_version"].get<std::uint64_t>(), 7u);

    const auto actions = eventsFor(eventsVec, outcome.matchId, "action");
    ASSERT_EQ(actions.size(), outcome.summary.state.tickCount);
    bool sawPass = false;
    for (const auto* action : actions) {
        if ((*action)["action"].get<std::string>() == "pass") {
            sawPass = true;
            ASSERT_TRUE(action->contains("player"));
            EXPECT_FALSE(action->contains("card_id"));
        }
    }
    EXPECT_TRUE(sawPass);

    bool sawStackCheckpoint = false;
    for (const auto* checkpoint : eventsFor(eventsVec, outcome.matchId, "checkpoint")) {
        if (checkpoint->contains("state") && (*checkpoint)["state"].is_object() &&
            (*checkpoint)["state"].contains("stack")) {
            sawStackCheckpoint = true;
            EXPECT_TRUE((*checkpoint)["state"].contains("priority_player"));
            EXPECT_TRUE((*checkpoint)["state"].contains("passes"));
            EXPECT_TRUE((*checkpoint)["state"].contains("turn_pending"));
        }
    }
    EXPECT_TRUE(sawStackCheckpoint);

    // Seek must match a full replay from tick 0 for every tick, including
    // checkpoints taken while the stack is non-empty.
    const std::uint64_t finalTick = outcome.summary.state.tickCount;
    for (std::uint64_t target = 0; target <= finalTick; ++target) {
        auto state = voyabon::replay::seekTo(eventsVec, project, outcome.matchId, target);
        ASSERT_TRUE(state.has_value()) << "seek failed at tick " << target << ": "
                                       << state.error().message;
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

    auto diagnosis = voyabon::replay::verifyReplayChecksums(eventsVec, project, outcome.matchId);
    ASSERT_TRUE(diagnosis.has_value()) << diagnosis.error().message;
    EXPECT_TRUE(diagnosis->ok);
    EXPECT_TRUE(diagnosis->checksumVerified);
    EXPECT_EQ(diagnosis->formatVersion, 7u);

    auto listed = voyabon::replay::listMatches(eventsVec);
    ASSERT_TRUE(listed.has_value()) << listed.error().message;
    ASSERT_EQ(listed->size(), 1u);
    EXPECT_EQ(listed->front().formatVersion, 7u);

    std::filesystem::remove(logPath);
}

TEST(ReplayInteraction, V5InteractionLogsRemainReadableVerifiableAndSeekable) {
    auto project = makeInteractionProject();
    auto config = makeInteractionConfig();
    auto logPath = makeTempLog("interaction-v5-readable");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath, std::nullopt, 1);
    ASSERT_TRUE(outcome.summary.ok) << outcome.summary.error.message;
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());

    // The archived v7 interaction log contains only v5 vocabulary (pass
    // actions, stack/priority checkpoints, no board/zone/target or
    // alternative_cost markers), so declaring it v5 must remain fully readable.
    auto v5 = *events;
    v5.at(0)["format_version"] = 5;
    auto diagnosis = voyabon::replay::verifyReplayChecksums(v5, project, outcome.matchId);
    ASSERT_TRUE(diagnosis.has_value()) << diagnosis.error().message;
    EXPECT_TRUE(diagnosis->ok);
    EXPECT_TRUE(diagnosis->checksumVerified);
    EXPECT_EQ(diagnosis->formatVersion, 5u);

    auto listed = voyabon::replay::listMatches(v5);
    ASSERT_TRUE(listed.has_value()) << listed.error().message;
    ASSERT_EQ(listed->size(), 1u);
    EXPECT_EQ(listed->front().formatVersion, 5u);

    std::uint64_t stackCheckpointTick = 0;
    bool sawStackCheckpoint = false;
    for (const auto& event : v5) {
        if (event.value("type", std::string{}) == "checkpoint" &&
            event.contains("state") && event["state"].is_object() &&
            event["state"].contains("stack") && event["state"]["stack"].is_array() &&
            !event["state"]["stack"].empty()) {
            stackCheckpointTick = event.value("tick", std::uint64_t{0});
            sawStackCheckpoint = true;
            break;
        }
    }
    ASSERT_TRUE(sawStackCheckpoint);

    auto state = voyabon::replay::seekTo(v5, project, outcome.matchId, stackCheckpointTick);
    ASSERT_TRUE(state.has_value()) << state.error().message;
    auto full = voyabon::duel::createDuel(project, config);
    ASSERT_TRUE(full.has_value());
    for (std::uint64_t tick = 0; tick < stackCheckpointTick; ++tick) {
        auto action = voyabon::duel::chooseAction(*full, project);
        auto next = voyabon::duel::applyAction(*full, action, project);
        ASSERT_TRUE(next.has_value());
        *full = *next;
    }
    EXPECT_EQ(state->toJSON().dump(), full->toJSON().dump());

    std::filesystem::remove(logPath);
}

TEST(ReplayInteraction, V4LegacyLogsRemainReadableAndVerifiable) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("v4-legacy-readable");
    std::filesystem::remove(logPath);

    auto outcome =
        voyabon::replay::archiveMatch(project, config, logPath, std::nullopt, 2);
    ASSERT_TRUE(outcome.summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());
    ASSERT_FALSE(events->at(0)["initial_state"].contains("stack"));
    bool sawCheckpoint = false;
    for (const auto& event : *events) {
        if (event.value("type", std::string{}) == "checkpoint") {
            sawCheckpoint = true;
            EXPECT_FALSE(event["state"].contains("stack"));
            EXPECT_FALSE(event["state"].contains("priority_player"));
        }
        if (event.value("type", std::string{}) == "action") {
            EXPECT_NE(event.value("action", std::string{}), "pass");
        }
    }
    EXPECT_TRUE(sawCheckpoint);

    // A legacy log written by the previous format version: hex seed_hash,
    // v4 action vocabulary, legacy stack-free checkpoints. It must verify and
    // seek through checkpoint state.
    events->at(0)["format_version"] = 4;
    auto diagnosis = voyabon::replay::verifyReplayChecksums(*events, project, outcome.matchId);
    ASSERT_TRUE(diagnosis.has_value()) << diagnosis.error().message;
    EXPECT_TRUE(diagnosis->ok);
    EXPECT_TRUE(diagnosis->checksumVerified);
    EXPECT_EQ(diagnosis->formatVersion, 4u);

    for (std::uint64_t tick = 0; tick <= outcome.summary.state.tickCount; ++tick) {
        auto state = voyabon::replay::seekTo(*events, project, outcome.matchId, tick);
        ASSERT_TRUE(state.has_value()) << "seek failed at tick " << tick << ": "
                                       << state.error().message;
    }
    auto state = voyabon::replay::seekTo(*events, project, outcome.matchId,
                                         outcome.summary.state.tickCount);
    ASSERT_TRUE(state.has_value()) << state.error().message;
    EXPECT_EQ(state->toJSON().dump(), outcome.summary.state.toJSON().dump());

    auto listed = voyabon::replay::listMatches(*events);
    ASSERT_TRUE(listed.has_value()) << listed.error().message;
    ASSERT_EQ(listed->size(), 1u);
    EXPECT_EQ(listed->front().formatVersion, 4u);

    std::filesystem::remove(logPath);
}

TEST(ReplayInteraction, V5MissingChecksumFieldsFailVerification) {
    auto project = makeInteractionProject();
    auto config = makeInteractionConfig();
    auto logPath = makeTempLog("interaction-checksums");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath, std::nullopt, 2);
    ASSERT_TRUE(outcome.summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());

    auto missingAction = *events;
    for (auto& event : missingAction) {
        if (event.value("type", std::string{}) == "action") {
            event.erase("state_checksum");
            break;
        }
    }
    auto diagnosis =
        voyabon::replay::verifyReplayChecksums(missingAction, project, outcome.matchId);
    ASSERT_TRUE(diagnosis.has_value()) << diagnosis.error().message;
    EXPECT_FALSE(diagnosis->ok);
    EXPECT_EQ(diagnosis->reason, "checksum");
    auto seek = voyabon::replay::seekTo(missingAction, project, outcome.matchId, 1);
    ASSERT_FALSE(seek.has_value());
    EXPECT_EQ(seek.error().code, "invalid-state");

    auto missingFinal = *events;
    for (auto& event : missingFinal) {
        if (event.value("type", std::string{}) == "match_end") {
            event.erase("final_checksum");
        }
    }
    auto finalDiagnosis =
        voyabon::replay::verifyReplayChecksums(missingFinal, project, outcome.matchId);
    ASSERT_TRUE(finalDiagnosis.has_value());
    EXPECT_FALSE(finalDiagnosis->ok);
    EXPECT_EQ(finalDiagnosis->reason, "checksum");

    auto missingInitial = *events;
    missingInitial.at(0).erase("initial_checksum");
    auto initialSeek =
        voyabon::replay::seekTo(missingInitial, project, outcome.matchId, 0);
    ASSERT_FALSE(initialSeek.has_value());
    EXPECT_EQ(initialSeek.error().code, "invalid-state");
    auto initialDiagnosis =
        voyabon::replay::verifyReplayChecksums(missingInitial, project, outcome.matchId);
    ASSERT_TRUE(initialDiagnosis.has_value());
    EXPECT_FALSE(initialDiagnosis->ok);
    EXPECT_EQ(initialDiagnosis->reason, "checksum");

    std::filesystem::remove(logPath);
}

TEST(ReplayInteraction, V5VocabularyIsRejectedInOlderDeclaredFormats) {
    auto project = makeInteractionProject();
    auto config = makeInteractionConfig();
    auto logPath = makeTempLog("v5-vocabulary-v4");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath, std::nullopt, 1);
    ASSERT_TRUE(outcome.summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());

    // A v4 log containing a pass action is not silently reinterpreted.
    auto passInV4 = *events;
    passInV4.at(0)["format_version"] = 4;
    auto passResult = voyabon::replay::verifyReplayChecksums(passInV4, project, outcome.matchId);
    ASSERT_FALSE(passResult.has_value());
    EXPECT_EQ(passResult.error().code, "unsupported-format-version");

    // Interaction state fields in an older log's initial_state/checkpoint are rejected.
    auto initialStackInV4 = *events;
    initialStackInV4.at(0)["format_version"] = 4;
    initialStackInV4.at(0)["initial_state"]["stack"] = nlohmann::json::array();
    auto initialResult = voyabon::replay::seekTo(initialStackInV4, project, outcome.matchId, 0);
    ASSERT_FALSE(initialResult.has_value());
    EXPECT_EQ(initialResult.error().code, "unsupported-format-version");

    auto legacyProject = makeProject();
    auto legacyConfig = makeConfig();
    auto legacyLogPath = makeTempLog("v4-checkpoint-stack");
    std::filesystem::remove(legacyLogPath);
    auto legacyOutcome = voyabon::replay::archiveMatch(legacyProject, legacyConfig,
                                                       legacyLogPath, std::nullopt, 1);
    ASSERT_TRUE(legacyOutcome.summary.ok);
    auto legacyEvents = voyabon::replay::readLog(legacyLogPath);
    ASSERT_TRUE(legacyEvents.has_value());
    legacyEvents->at(0)["format_version"] = 4;
    bool mutatedCheckpoint = false;
    std::uint64_t mutatedTick = 0;
    for (auto& event : *legacyEvents) {
        if (event.value("type", std::string{}) == "checkpoint") {
            event["state"]["stack"] = nlohmann::json::array();
            mutatedTick = event.value("tick", std::uint64_t{0});
            mutatedCheckpoint = true;
            break;
        }
    }
    ASSERT_TRUE(mutatedCheckpoint);
    auto checkpointResult = voyabon::replay::seekTo(*legacyEvents, legacyProject,
                                                    legacyOutcome.matchId, mutatedTick);
    ASSERT_FALSE(checkpointResult.has_value());
    EXPECT_EQ(checkpointResult.error().code, "unsupported-format-version");

    std::filesystem::remove(logPath);
    std::filesystem::remove(legacyLogPath);
}

// --- Board entities, targeting, zones (Phase 12 P12.3, EV-145) --------------

namespace {

voyabon::core::CardDefinition zoneEntity(const std::string& id, std::int32_t health) {
    voyabon::core::CardDefinition card(id, id, 0, {});
    card.kind = "entity";
    card.health = health;
    return card;
}

voyabon::core::CardDefinition zoneLash() {
    auto card = voyabon::core::CardDefinition(
        "lash", "Lash", 0,
        {voyabon::core::EffectRecord(
            "damage", nlohmann::json{{"amount", 1}, {"target", "enemy_entity"}})});
    card.timing = "instant";
    return card;
}

voyabon::core::Project makeZoneProject() {
    auto sentinel = zoneEntity("sentinel", 2);
    auto lash = zoneLash();
    voyabon::core::Deck deck1("deck-1", {{"sentinel", 2}, {"lash", 2}}, {{"sentinel", 1}});
    voyabon::core::Deck deck2("deck-2", {{"sentinel", 2}, {"lash", 2}});
    return voyabon::core::Project("CardForge", "0.1.0", {sentinel, lash},
                                  voyabon::core::MatchConfig{2, 24}, {deck1, deck2});
}

}  // namespace

TEST(ReplayZones, V6ArchiveWithBoardEntitiesTargetsAndZonesSeeksAndVerifies) {
    auto project = makeZoneProject();
    voyabon::duel::DuelConfig config;
    config.hp = 10;
    config.startingHand = 4;
    config.drawPerTurn = 0;
    config.startingMana = 2;
    config.manaPerTurn = 0;
    config.manaCap = 2;
    config.deckIds = {"deck-1", "deck-2"};
    auto logPath = makeTempLog("zones-v6");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath, std::nullopt, 1);
    ASSERT_TRUE(outcome.summary.ok) << outcome.summary.error.message;
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());
    const auto& eventsVec = *events;
    EXPECT_EQ(eventsVec.at(0)["format_version"].get<std::uint64_t>(), 7u);
    EXPECT_TRUE(eventsVec.at(0)["initial_state"]["players"][0].contains("sideboard"));

    bool sawTargetedPlay = false;
    bool sawTargetedStackCheckpoint = false;
    bool sawBoardCheckpoint = false;
    bool sawGraveyardCheckpoint = false;
    for (const auto* action : eventsFor(eventsVec, outcome.matchId, "action")) {
        if ((*action).value("action", std::string{}) == "play" &&
            action->contains("target_id")) {
            EXPECT_GT((*action)["target_id"].get<std::uint64_t>(), 0u);
            EXPECT_TRUE(action->contains("entity_damage"));
            sawTargetedPlay = true;
        }
    }
    for (const auto* checkpoint : eventsFor(eventsVec, outcome.matchId, "checkpoint")) {
        const auto& state = (*checkpoint)["state"];
        for (const auto& player : state["players"]) {
            if (player.contains("board") && !player["board"].empty()) sawBoardCheckpoint = true;
            if (player.contains("graveyard") && !player["graveyard"].empty()) {
                sawGraveyardCheckpoint = true;
            }
        }
        if (state.contains("stack") && !state["stack"].empty()) {
            for (const auto& item : state["stack"]) {
                if (item.value("kind", std::string{}) == "card" && item.contains("target_id")) {
                    sawTargetedStackCheckpoint = true;
                }
            }
        }
    }
    EXPECT_TRUE(sawTargetedPlay);
    EXPECT_TRUE(sawBoardCheckpoint);
    EXPECT_TRUE(sawGraveyardCheckpoint);
    EXPECT_TRUE(sawTargetedStackCheckpoint);

    // Seek must reconstruct the exact state at every tick, including board
    // and graveyard snapshots.
    const std::uint64_t finalTick = outcome.summary.state.tickCount;
    for (std::uint64_t target = 0; target <= finalTick; ++target) {
        auto state = voyabon::replay::seekTo(eventsVec, project, outcome.matchId, target);
        ASSERT_TRUE(state.has_value()) << "seek failed at tick " << target << ": "
                                       << state.error().message;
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

    auto diagnosis = voyabon::replay::verifyReplayChecksums(eventsVec, project, outcome.matchId);
    ASSERT_TRUE(diagnosis.has_value()) << diagnosis.error().message;
    EXPECT_TRUE(diagnosis->ok);
    EXPECT_TRUE(diagnosis->checksumVerified);
    EXPECT_EQ(diagnosis->formatVersion, 7u);

    auto listed = voyabon::replay::listMatches(eventsVec);
    ASSERT_TRUE(listed.has_value()) << listed.error().message;
    ASSERT_EQ(listed->size(), 1u);
    EXPECT_EQ(listed->front().formatVersion, 7u);

    std::filesystem::remove(logPath);
}

TEST(ReplayZones, V5LegacyLogsRemainReadableAndNewVocabularyRejected) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("v5-legacy-zones");
    std::filesystem::remove(logPath);
    auto outcome =
        voyabon::replay::archiveMatch(project, config, logPath, std::nullopt, 2);
    ASSERT_TRUE(outcome.summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());

    // A legacy log relabeled v5 has no board/zone/target fields and remains
    // readable, verifiable, and seekable.
    auto v5 = *events;
    v5.at(0)["format_version"] = 5;
    auto diagnosis = voyabon::replay::verifyReplayChecksums(v5, project, outcome.matchId);
    ASSERT_TRUE(diagnosis.has_value()) << diagnosis.error().message;
    EXPECT_TRUE(diagnosis->ok);
    EXPECT_TRUE(diagnosis->checksumVerified);
    EXPECT_EQ(diagnosis->formatVersion, 5u);
    auto listed = voyabon::replay::listMatches(v5);
    ASSERT_TRUE(listed.has_value());
    EXPECT_EQ(listed->front().formatVersion, 5u);
    auto finalState = voyabon::replay::seekTo(v5, project, outcome.matchId,
                                              outcome.summary.state.tickCount);
    ASSERT_TRUE(finalState.has_value()) << finalState.error().message;
    EXPECT_EQ(finalState->toJSON().dump(), outcome.summary.state.toJSON().dump());

    // Board/zone fields in a v5 initial state are rejected, not reinterpreted.
    auto zoneInV5 = *events;
    zoneInV5.at(0)["format_version"] = 5;
    zoneInV5.at(0)["initial_state"]["players"][0]["board"] = nlohmann::json::array();
    auto zoneResult = voyabon::replay::seekTo(zoneInV5, project, outcome.matchId, 0);
    ASSERT_FALSE(zoneResult.has_value());
    EXPECT_EQ(zoneResult.error().code, "unsupported-format-version");

    // target_id in a v5 action is rejected.
    auto targetInV5 = *events;
    targetInV5.at(0)["format_version"] = 5;
    bool mutated = false;
    for (auto& event : targetInV5) {
        if (event.value("type", std::string{}) == "action" &&
            event.value("action", std::string{}) == "play") {
            event["target_id"] = 1;
            mutated = true;
            break;
        }
    }
    ASSERT_TRUE(mutated);
    auto targetDiagnosis =
        voyabon::replay::verifyReplayChecksums(targetInV5, project, outcome.matchId);
    ASSERT_FALSE(targetDiagnosis.has_value());
    EXPECT_EQ(targetDiagnosis.error().code, "unsupported-format-version");

    // Board/zone fields in a v5 checkpoint are rejected, not reinterpreted.
    auto checkpointBoardInV5 = *events;
    checkpointBoardInV5.at(0)["format_version"] = 5;
    std::uint64_t checkpointTick = 0;
    bool mutatedCheckpoint = false;
    for (auto& event : checkpointBoardInV5) {
        if (event.value("type", std::string{}) == "checkpoint") {
            event["state"]["players"][0]["board"] = nlohmann::json::array();
            checkpointTick = event.value("tick", std::uint64_t{0});
            mutatedCheckpoint = true;
            break;
        }
    }
    ASSERT_TRUE(mutatedCheckpoint);
    auto checkpointBoardResult = voyabon::replay::seekTo(checkpointBoardInV5, project,
                                                         outcome.matchId, checkpointTick);
    ASSERT_FALSE(checkpointBoardResult.has_value());
    EXPECT_EQ(checkpointBoardResult.error().code, "unsupported-format-version");

    // target_id on a v5 stack item (initial_state or checkpoint) requires v6.
    const nlohmann::json stackWithTarget = nlohmann::json::array(
        {nlohmann::json{{"kind", "card"},
                        {"controller", 0},
                        {"card_id", "fireball"},
                        {"instance_id", 1},
                        {"target_id", 1}}});
    auto stackTargetInV5Initial = *events;
    stackTargetInV5Initial.at(0)["format_version"] = 5;
    stackTargetInV5Initial.at(0)["initial_state"]["stack"] = stackWithTarget;
    auto initialStackTarget =
        voyabon::replay::seekTo(stackTargetInV5Initial, project, outcome.matchId, 0);
    ASSERT_FALSE(initialStackTarget.has_value());
    EXPECT_EQ(initialStackTarget.error().code, "unsupported-format-version");

    auto stackTargetInV5Checkpoint = *events;
    stackTargetInV5Checkpoint.at(0)["format_version"] = 5;
    bool mutatedStackCheckpoint = false;
    for (auto& event : stackTargetInV5Checkpoint) {
        if (event.value("type", std::string{}) == "checkpoint") {
            event["state"]["stack"] = stackWithTarget;
            mutatedStackCheckpoint = true;
            break;
        }
    }
    ASSERT_TRUE(mutatedStackCheckpoint);
    auto checkpointStackTarget =
        voyabon::replay::seekTo(stackTargetInV5Checkpoint, project, outcome.matchId,
                                checkpointTick);
    ASSERT_FALSE(checkpointStackTarget.has_value());
    EXPECT_EQ(checkpointStackTarget.error().code, "unsupported-format-version");

    // v6 action-summary fields are not accepted in a declared v5 log.
    auto summaryFieldInV5 = *events;
    summaryFieldInV5.at(0)["format_version"] = 5;
    bool mutatedSummaryField = false;
    for (auto& event : summaryFieldInV5) {
        if (event.value("type", std::string{}) == "action" &&
            event.value("action", std::string{}) == "play") {
            event["entity_damage"] = 1;
            mutatedSummaryField = true;
            break;
        }
    }
    ASSERT_TRUE(mutatedSummaryField);
    auto summaryDiagnosis =
        voyabon::replay::verifyReplayChecksums(summaryFieldInV5, project, outcome.matchId);
    ASSERT_FALSE(summaryDiagnosis.has_value());
    EXPECT_EQ(summaryDiagnosis.error().code, "unsupported-format-version");
    auto summaryListed = voyabon::replay::listMatches(summaryFieldInV5);
    ASSERT_FALSE(summaryListed.has_value());
    EXPECT_EQ(summaryListed.error().code, "unsupported-format-version");

    std::filesystem::remove(logPath);
}

TEST(ReplayZones, V6TargetIdMalformedBoundsAndNonPlayAreRejected) {
    auto project = makeProject();
    auto config = makeConfig();
    auto logPath = makeTempLog("v6-malformed-target");
    std::filesystem::remove(logPath);
    auto outcome =
        voyabon::replay::archiveMatch(project, config, logPath, std::nullopt, 2);
    ASSERT_TRUE(outcome.summary.ok);
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());

    // v6 target_id outside uint32 range is an invalid-type error.
    auto outOfRange = *events;
    outOfRange.at(0)["format_version"] = 6;
    bool mutatedPlay = false;
    for (auto& event : outOfRange) {
        if (event.value("type", std::string{}) == "action" &&
            event.value("action", std::string{}) == "play") {
            event["target_id"] = std::uint64_t{4'294'967'296ull};
            mutatedPlay = true;
            break;
        }
    }
    ASSERT_TRUE(mutatedPlay);
    auto boundsResult = voyabon::replay::verifyReplayChecksums(outOfRange, project,
                                                               outcome.matchId);
    ASSERT_FALSE(boundsResult.has_value());
    EXPECT_EQ(boundsResult.error().code, "invalid-type");
    EXPECT_EQ(boundsResult.error().context.value("field", std::string{}), "target_id");
    auto boundsListed = voyabon::replay::listMatches(outOfRange);
    ASSERT_FALSE(boundsListed.has_value());
    EXPECT_EQ(boundsListed.error().code, "invalid-type");
    auto boundsSeek = voyabon::replay::seekTo(outOfRange, project, outcome.matchId, 0);
    ASSERT_FALSE(boundsSeek.has_value());
    EXPECT_EQ(boundsSeek.error().code, "invalid-type");

    // A non-integer target_id is rejected the same way.
    auto wrongType = *events;
    wrongType.at(0)["format_version"] = 6;
    bool mutatedWrongType = false;
    for (auto& event : wrongType) {
        if (event.value("type", std::string{}) == "action" &&
            event.value("action", std::string{}) == "play") {
            event["target_id"] = "one";
            mutatedWrongType = true;
            break;
        }
    }
    ASSERT_TRUE(mutatedWrongType);
    auto typeResult = voyabon::replay::verifyReplayChecksums(wrongType, project,
                                                             outcome.matchId);
    ASSERT_FALSE(typeResult.has_value());
    EXPECT_EQ(typeResult.error().code, "invalid-type");
    EXPECT_EQ(typeResult.error().context.value("field", std::string{}), "target_id");

    // target_id on a non-play action is rejected even in v6/v7.
    auto nonPlay = *events;
    nonPlay.at(0)["format_version"] = 6;
    bool mutatedNonPlay = false;
    for (auto& event : nonPlay) {
        if (event.value("type", std::string{}) == "action") {
            event["action"] = "end_turn";
            event.erase("card_id");
            event.erase("instance_id");
            event["target_id"] = 1;
            mutatedNonPlay = true;
            break;
        }
    }
    ASSERT_TRUE(mutatedNonPlay);
    auto nonPlayResult = voyabon::replay::verifyReplayChecksums(nonPlay, project,
                                                                outcome.matchId);
    ASSERT_FALSE(nonPlayResult.has_value());
    EXPECT_EQ(nonPlayResult.error().code, "invalid-type");
    EXPECT_EQ(nonPlayResult.error().context.value("field", std::string{}), "target_id");
    auto nonPlayListed = voyabon::replay::listMatches(nonPlay);
    ASSERT_FALSE(nonPlayListed.has_value());
    EXPECT_EQ(nonPlayListed.error().code, "invalid-type");
    auto nonPlaySeek = voyabon::replay::seekTo(nonPlay, project, outcome.matchId, 0);
    ASSERT_FALSE(nonPlaySeek.has_value());
    EXPECT_EQ(nonPlaySeek.error().code, "invalid-type");

    std::filesystem::remove(logPath);
}

TEST(ReplayZones, V6BoardZoneTargetArchiveRemainsReadableAsDeclaredV6) {
    auto project = makeZoneProject();
    voyabon::duel::DuelConfig config;
    config.hp = 10;
    config.startingHand = 4;
    config.drawPerTurn = 0;
    config.startingMana = 2;
    config.manaPerTurn = 0;
    config.manaCap = 2;
    config.deckIds = {"deck-1", "deck-2"};
    auto logPath = makeTempLog("zones-v6-readable");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath, std::nullopt, 1);
    ASSERT_TRUE(outcome.summary.ok) << outcome.summary.error.message;
    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());

    // The zone project has no alternative_cost markers, so the archived log is
    // valid v6 vocabulary (board/zones, target_id, sideboard). Declaring v6 must
    // remain readable, verifiable, and seekable.
    auto v6 = *events;
    v6.at(0)["format_version"] = 6;
    auto diagnosis = voyabon::replay::verifyReplayChecksums(v6, project, outcome.matchId);
    ASSERT_TRUE(diagnosis.has_value()) << diagnosis.error().message;
    EXPECT_TRUE(diagnosis->ok);
    EXPECT_TRUE(diagnosis->checksumVerified);
    EXPECT_EQ(diagnosis->formatVersion, 6u);

    auto listed = voyabon::replay::listMatches(v6);
    ASSERT_TRUE(listed.has_value()) << listed.error().message;
    ASSERT_EQ(listed->size(), 1u);
    EXPECT_EQ(listed->front().formatVersion, 6u);

    auto state = voyabon::replay::seekTo(v6, project, outcome.matchId,
                                         outcome.summary.state.tickCount);
    ASSERT_TRUE(state.has_value()) << state.error().message;
    EXPECT_EQ(state->toJSON().dump(), outcome.summary.state.toJSON().dump());

    std::filesystem::remove(logPath);
}


// --- Card expressiveness replay v7 (Phase 12 P12.4, EV-146) -----------------

namespace {

voyabon::core::Project makeExpressivenessProject() {
    voyabon::core::CardDefinition blast(
        "blast", "Blast", 4,
        {voyabon::core::EffectRecord("damage", nlohmann::json{{"amount", 5}})});
    blast.alternativeCost = nlohmann::json{{"type", "life"}, {"amount", 2}};
    voyabon::core::Deck deck1("deck-1", {{"blast", 2}});
    voyabon::core::Deck deck2("deck-2", {{"blast", 2}});
    return voyabon::core::Project("CardForge", "0.1.0", {blast},
                                  voyabon::core::MatchConfig{2, 32}, {deck1, deck2});
}

voyabon::duel::DuelConfig makeExpressivenessConfig() {
    voyabon::duel::DuelConfig config;
    config.hp = 10;
    config.startingHand = 2;
    config.drawPerTurn = 0;
    config.startingMana = 0;
    config.manaPerTurn = 0;
    config.manaCap = 1;
    config.deckIds = {"deck-1", "deck-2"};
    return config;
}

}  // namespace

TEST(ReplayExpressiveness, V7AlternativeCostArchiveSeeksAndVerifies) {
    auto project = makeExpressivenessProject();
    auto config = makeExpressivenessConfig();
    auto logPath = makeTempLog("expressiveness-v7");
    std::filesystem::remove(logPath);

    auto outcome = voyabon::replay::archiveMatch(project, config, logPath);
    ASSERT_TRUE(outcome.summary.ok) << outcome.summary.error.message;
    EXPECT_EQ(outcome.summary.reason, "eliminated");
    EXPECT_EQ(outcome.summary.state.tickCount, 3u);  // alternate life payments until lethal

    auto events = voyabon::replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());
    const auto& eventsVec = *events;
    ASSERT_EQ(eventsVec.at(0)["format_version"].get<std::uint64_t>(),
              voyabon::replay::kReplayFormatVersion);
    EXPECT_EQ(eventsVec.at(0)["format_version"].get<std::uint64_t>(), 7u);

    const auto actions = eventsFor(eventsVec, outcome.matchId, "action");
    ASSERT_EQ(actions.size(), outcome.summary.state.tickCount);
    for (const auto* action : actions) {
        ASSERT_EQ((*action)["action"].get<std::string>(), "play");
        EXPECT_TRUE((*action)["alternative_cost"].get<bool>());
        EXPECT_EQ((*action)["alternative_cost"].get<bool>(), true);
    }

    // Seek must reconstruct every tick, including paid-life states.
    const std::uint64_t finalTick = outcome.summary.state.tickCount;
    for (std::uint64_t target = 0; target <= finalTick; ++target) {
        auto state = voyabon::replay::seekTo(eventsVec, project, outcome.matchId, target);
        ASSERT_TRUE(state.has_value()) << "seek failed at tick " << target << ": "
                                       << state.error().message;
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

    auto diagnosis = voyabon::replay::verifyReplayChecksums(eventsVec, project, outcome.matchId);
    ASSERT_TRUE(diagnosis.has_value()) << diagnosis.error().message;
    EXPECT_TRUE(diagnosis->ok);
    EXPECT_TRUE(diagnosis->checksumVerified);
    EXPECT_EQ(diagnosis->formatVersion, 7u);

    auto listed = voyabon::replay::listMatches(eventsVec);
    ASSERT_TRUE(listed.has_value()) << listed.error().message;
    ASSERT_EQ(listed->size(), 1u);
    EXPECT_EQ(listed->front().formatVersion, 7u);

    std::filesystem::remove(logPath);
}

TEST(ReplayExpressiveness, V6LegacyLogsRemainReadableAndV7VocabularyIsRejected) {
    auto legacyProject = makeProject();
    auto legacyConfig = makeConfig();
    auto legacyLogPath = makeTempLog("v6-legacy-expressive");
    std::filesystem::remove(legacyLogPath);
    auto legacyOutcome = voyabon::replay::archiveMatch(legacyProject, legacyConfig,
                                                       legacyLogPath, std::nullopt, 2);
    ASSERT_TRUE(legacyOutcome.summary.ok);
    auto legacyEvents = voyabon::replay::readLog(legacyLogPath);
    ASSERT_TRUE(legacyEvents.has_value());

    // A legacy log relabeled v6 has no alternative_cost markers and remains
    // readable, verifiable, and seekable.
    auto v6 = *legacyEvents;
    v6.at(0)["format_version"] = 6;
    auto diagnosis = voyabon::replay::verifyReplayChecksums(v6, legacyProject,
                                                            legacyOutcome.matchId);
    ASSERT_TRUE(diagnosis.has_value()) << diagnosis.error().message;
    EXPECT_TRUE(diagnosis->ok);
    EXPECT_TRUE(diagnosis->checksumVerified);
    EXPECT_EQ(diagnosis->formatVersion, 6u);
    auto listed = voyabon::replay::listMatches(v6);
    ASSERT_TRUE(listed.has_value());
    EXPECT_EQ(listed->front().formatVersion, 6u);
    auto finalState = voyabon::replay::seekTo(v6, legacyProject, legacyOutcome.matchId,
                                              legacyOutcome.summary.state.tickCount);
    ASSERT_TRUE(finalState.has_value()) << finalState.error().message;
    EXPECT_EQ(finalState->toJSON().dump(), legacyOutcome.summary.state.toJSON().dump());

    // alternative_cost in a v6 action is rejected, not reinterpreted.
    auto expressiveProject = makeExpressivenessProject();
    auto expressiveConfig = makeExpressivenessConfig();
    auto expressiveLogPath = makeTempLog("v6-vocabulary-expressive");
    std::filesystem::remove(expressiveLogPath);
    auto expressiveOutcome = voyabon::replay::archiveMatch(expressiveProject, expressiveConfig,
                                                           expressiveLogPath);
    ASSERT_TRUE(expressiveOutcome.summary.ok);
    auto expressiveEvents = voyabon::replay::readLog(expressiveLogPath);
    ASSERT_TRUE(expressiveEvents.has_value());

    auto altInV6 = *expressiveEvents;
    altInV6.at(0)["format_version"] = 6;
    auto altDiagnosis = voyabon::replay::verifyReplayChecksums(altInV6, expressiveProject,
                                                               expressiveOutcome.matchId);
    ASSERT_FALSE(altDiagnosis.has_value());
    EXPECT_EQ(altDiagnosis.error().code, "unsupported-format-version");
    auto altSeek = voyabon::replay::seekTo(altInV6, expressiveProject,
                                           expressiveOutcome.matchId, 1);
    ASSERT_FALSE(altSeek.has_value());
    EXPECT_EQ(altSeek.error().code, "unsupported-format-version");

    // The version gate is a preflight over every action, so listMatches,
    // seeking to tick 0 (before any action is replayed), and compareReplays
    // reject the same v6 log instead of accepting or misdiagnosing it.
    auto altListed = voyabon::replay::listMatches(altInV6);
    ASSERT_FALSE(altListed.has_value());
    EXPECT_EQ(altListed.error().code, "unsupported-format-version");
    auto altSeekZero = voyabon::replay::seekTo(altInV6, expressiveProject,
                                               expressiveOutcome.matchId, 0);
    ASSERT_FALSE(altSeekZero.has_value());
    EXPECT_EQ(altSeekZero.error().code, "unsupported-format-version");
    auto altCompare = voyabon::replay::compareReplays(
        altInV6, expressiveProject, expressiveOutcome.matchId, altInV6,
        expressiveOutcome.matchId);
    ASSERT_FALSE(altCompare.has_value());
    EXPECT_EQ(altCompare.error().code, "unsupported-format-version");

    // alternative_cost on a non-play action in a v6 log is a vocabulary error;
    // in a v7 log it is a type error.
    auto nonPlayInV6 = *legacyEvents;
    nonPlayInV6.at(0)["format_version"] = 6;
    bool mutatedV6 = false;
    for (auto& event : nonPlayInV6) {
        if (event.value("type", std::string{}) == "action") {
            event["action"] = "end_turn";
            event.erase("card_id");
            event.erase("instance_id");
            event["alternative_cost"] = true;
            mutatedV6 = true;
            break;
        }
    }
    ASSERT_TRUE(mutatedV6);
    auto v6NonPlay = voyabon::replay::verifyReplayChecksums(nonPlayInV6, legacyProject,
                                                            legacyOutcome.matchId);
    ASSERT_FALSE(v6NonPlay.has_value());
    EXPECT_EQ(v6NonPlay.error().code, "unsupported-format-version");

    // alternative_cost on a non-play action is rejected as a type error.
    auto nonPlay = *legacyEvents;
    bool mutated = false;
    for (auto& event : nonPlay) {
        if (event.value("type", std::string{}) == "action") {
            event["action"] = "end_turn";
            event.erase("card_id");
            event.erase("instance_id");
            event["alternative_cost"] = true;
            mutated = true;
            break;
        }
    }
    ASSERT_TRUE(mutated);
    auto nonPlayResult = voyabon::replay::verifyReplayChecksums(nonPlay, legacyProject,
                                                                legacyOutcome.matchId);
    ASSERT_FALSE(nonPlayResult.has_value());
    EXPECT_EQ(nonPlayResult.error().code, "invalid-type");

    std::filesystem::remove(legacyLogPath);
    std::filesystem::remove(expressiveLogPath);
}

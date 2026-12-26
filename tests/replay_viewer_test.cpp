// voyabon-gui - headless replay viewer tests (post-v1.0 Phase 4, P4.4).
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "replay_viewer.hpp"
#include "voyabon/project_session.hpp"
#include "voyabon/replay.hpp"

namespace {

namespace fs = std::filesystem;
namespace core = voyabon::core;
namespace duel = voyabon::duel;
namespace gui = voyabon::gui;
namespace replay = voyabon::replay;

fs::path cardforgeProject() {
    return fs::path(__FILE__).parent_path().parent_path() / "projects" / "cardforge";
}

fs::path freshTempDir() {
    const fs::path dir = fs::temp_directory_path() / "voyabon-replay-viewer-tests";
    std::error_code error;
    fs::remove_all(dir, error);
    fs::create_directories(dir, error);
    return dir;
}

TEST(ReplayViewer, OpensListsSeeksAndSteps) {
    const auto session = duel::loadProjectSession(cardforgeProject());
    ASSERT_TRUE(session.valid)
        << (session.errors.empty() ? "invalid" : session.errors.front().message);
    ASSERT_TRUE(session.project.has_value());
    ASSERT_TRUE(session.config.has_value());

    const fs::path dir = freshTempDir();
    const fs::path logPath = dir / "archive.jsonl";
    const auto archived =
        replay::archiveMatch(*session.project, *session.config, logPath, std::uint64_t{12345});
    ASSERT_TRUE(archived.summary.ok) << archived.summary.error.message;

    gui::ReplayViewer viewer;
    ASSERT_TRUE(viewer.open(*session.project, logPath)) << viewer.error();
    ASSERT_EQ(viewer.matches().size(), 1u);
    const auto& info = viewer.matches().front();
    EXPECT_EQ(info.matchId, archived.matchId);
    EXPECT_GT(info.endTick, 0u);

    ASSERT_TRUE(viewer.select(info.matchId)) << viewer.error();
    EXPECT_EQ(viewer.tick(), 0u);
    ASSERT_NE(viewer.state(), nullptr);

    auto events = replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());
    auto expected = replay::seekTo(*events, *session.project, info.matchId, 4);
    ASSERT_TRUE(expected.has_value());
    ASSERT_TRUE(viewer.seek(4)) << viewer.error();
    EXPECT_EQ(viewer.tick(), 4u);
    ASSERT_NE(viewer.state(), nullptr);
    EXPECT_EQ(viewer.state()->toJSON().dump(), expected->toJSON().dump());

    ASSERT_TRUE(viewer.step(1)) << viewer.error();
    EXPECT_EQ(viewer.tick(), 5u);
    ASSERT_TRUE(viewer.step(-100)) << viewer.error();
    EXPECT_EQ(viewer.tick(), 0u);
    ASSERT_TRUE(viewer.step(1'000'000)) << viewer.error();
    EXPECT_EQ(viewer.tick(), info.endTick);

    const auto actions = viewer.actionsUpTo(info.endTick);
    EXPECT_FALSE(actions.empty());
    EXPECT_TRUE(viewer.actionsUpTo(0).empty());

    ASSERT_TRUE(viewer.selectComparison(info.matchId)) << viewer.error();
    ASSERT_TRUE(viewer.seekComparison(2)) << viewer.error();
    EXPECT_EQ(viewer.comparisonTick(), 2u);
    ASSERT_NE(viewer.comparisonState(), nullptr);
    viewer.clearComparison();
    EXPECT_EQ(viewer.comparisonMatch(), nullptr);
    EXPECT_EQ(viewer.comparisonState(), nullptr);

    fs::remove_all(dir);
}

TEST(ReplayViewer, ListsMultipleArchivedMatches) {
    const auto session = duel::loadProjectSession(cardforgeProject());
    ASSERT_TRUE(session.valid);
    ASSERT_TRUE(session.project.has_value());
    ASSERT_TRUE(session.config.has_value());

    const fs::path dir = freshTempDir();
    const fs::path logPath = dir / "archive.jsonl";
    const auto first =
        replay::archiveMatch(*session.project, *session.config, logPath, std::uint64_t{111});
    const auto second =
        replay::archiveMatch(*session.project, *session.config, logPath, std::uint64_t{222});
    ASSERT_TRUE(first.summary.ok);
    ASSERT_TRUE(second.summary.ok);

    gui::ReplayViewer viewer;
    ASSERT_TRUE(viewer.open(*session.project, logPath)) << viewer.error();
    EXPECT_EQ(viewer.matches().size(), 2u);

    ASSERT_TRUE(viewer.select(first.matchId));
    ASSERT_TRUE(viewer.selectComparison(second.matchId));
    EXPECT_NE(viewer.selectedMatch(), nullptr);
    EXPECT_NE(viewer.comparisonMatch(), nullptr);
    fs::remove_all(dir);
}

TEST(ReplayViewer, ReportsMissingAndEmptyLogs) {
    const auto session = duel::loadProjectSession(cardforgeProject());
    ASSERT_TRUE(session.valid);
    ASSERT_TRUE(session.project.has_value());

    gui::ReplayViewer missing;
    EXPECT_FALSE(missing.open(*session.project, "/tmp/voyabon-replay-viewer-missing.jsonl"));
    EXPECT_FALSE(missing.error().empty());

    const fs::path dir = freshTempDir();
    const fs::path emptyPath = dir / "empty.jsonl";
    {
        std::ofstream out(emptyPath);
    }
    gui::ReplayViewer empty;
    EXPECT_FALSE(empty.open(*session.project, emptyPath));
    EXPECT_FALSE(empty.error().empty());
    fs::remove_all(dir);
}


TEST(ReplayViewer, ExposesAlternativeCostAndRejectsMalformedOrV6Markers) {
    const auto session = duel::loadProjectSession(cardforgeProject());
    ASSERT_TRUE(session.valid)
        << (session.errors.empty() ? "invalid" : session.errors.front().message);
    ASSERT_TRUE(session.project.has_value());
    ASSERT_TRUE(session.config.has_value());

    const fs::path dir = freshTempDir();
    const fs::path logPath = dir / "archive.jsonl";
    const auto archived = replay::archiveMatch(*session.project, *session.config, logPath);
    ASSERT_TRUE(archived.summary.ok) << archived.summary.error.message;

    gui::ReplayViewer viewer;
    ASSERT_TRUE(viewer.open(*session.project, logPath)) << viewer.error();
    ASSERT_EQ(viewer.matches().size(), 1u);
    ASSERT_TRUE(viewer.select(viewer.matches().front().matchId)) << viewer.error();
    const auto actions = viewer.actionsUpTo(viewer.matches().front().endTick);
    bool sawAlternative = false;
    for (const auto& action : actions) {
        if (action.alternativeCost) sawAlternative = true;
    }
    EXPECT_TRUE(sawAlternative);

    auto events = replay::readLog(logPath);
    ASSERT_TRUE(events.has_value());
    const auto writeLog = [](const fs::path& path, const std::vector<nlohmann::json>& values) {
        std::ofstream out(path, std::ios::binary);
        for (const auto& value : values) out << value.dump() << "\n";
    };

    // A non-boolean alternative_cost is rejected cleanly instead of throwing.
    auto malformed = *events;
    bool mutated = false;
    for (auto& event : malformed) {
        if (event.value("type", std::string{}) == "action" &&
            event.value("action", std::string{}) == "play") {
            event["alternative_cost"] = "yes";
            mutated = true;
            break;
        }
    }
    ASSERT_TRUE(mutated);
    const fs::path malformedPath = dir / "malformed.jsonl";
    writeLog(malformedPath, malformed);
    gui::ReplayViewer bad;
    EXPECT_FALSE(bad.open(*session.project, malformedPath));
    EXPECT_FALSE(bad.error().empty());

    // A v6-declared log carrying the v7 marker is rejected at open time.
    auto wrongVersion = *events;
    wrongVersion.at(0)["format_version"] = 6;
    const fs::path v6Path = dir / "v6.jsonl";
    writeLog(v6Path, wrongVersion);
    gui::ReplayViewer old;
    EXPECT_FALSE(old.open(*session.project, v6Path));
    EXPECT_FALSE(old.error().empty());

    // Malformed target_id values are validated before the display-only cast.
    auto overflowTarget = *events;
    bool mutatedTarget = false;
    for (auto& event : overflowTarget) {
        if (event.value("type", std::string{}) == "action" &&
            event.value("action", std::string{}) == "play") {
            event["target_id"] = std::uint64_t{4'294'967'296ull};
            mutatedTarget = true;
            break;
        }
    }
    ASSERT_TRUE(mutatedTarget);
    const fs::path overflowPath = dir / "overflow-target.jsonl";
    writeLog(overflowPath, overflowTarget);
    gui::ReplayViewer overflow;
    EXPECT_FALSE(overflow.open(*session.project, overflowPath));
    EXPECT_FALSE(overflow.error().empty());

    auto stringTarget = *events;
    bool mutatedStringTarget = false;
    for (auto& event : stringTarget) {
        if (event.value("type", std::string{}) == "action" &&
            event.value("action", std::string{}) == "play") {
            event["target_id"] = "one";
            mutatedStringTarget = true;
            break;
        }
    }
    ASSERT_TRUE(mutatedStringTarget);
    const fs::path stringPath = dir / "string-target.jsonl";
    writeLog(stringPath, stringTarget);
    gui::ReplayViewer wrongType;
    EXPECT_FALSE(wrongType.open(*session.project, stringPath));
    EXPECT_FALSE(wrongType.error().empty());

    auto negativeTarget = *events;
    bool mutatedNegative = false;
    for (auto& event : negativeTarget) {
        if (event.value("type", std::string{}) == "action" &&
            event.value("action", std::string{}) == "play") {
            event["target_id"] = -1;
            mutatedNegative = true;
            break;
        }
    }
    ASSERT_TRUE(mutatedNegative);
    const fs::path negativePath = dir / "negative-target.jsonl";
    writeLog(negativePath, negativeTarget);
    gui::ReplayViewer negative;
    EXPECT_FALSE(negative.open(*session.project, negativePath));
    EXPECT_FALSE(negative.error().empty());

    auto nonPlayTarget = *events;
    bool mutatedNonPlay = false;
    for (auto& event : nonPlayTarget) {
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
    const fs::path nonPlayPath = dir / "nonplay-target.jsonl";
    writeLog(nonPlayPath, nonPlayTarget);
    gui::ReplayViewer nonPlay;
    EXPECT_FALSE(nonPlay.open(*session.project, nonPlayPath));
    EXPECT_FALSE(nonPlay.error().empty());

    fs::remove_all(dir);
}

}  // namespace

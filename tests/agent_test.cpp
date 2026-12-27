// voyabon-agent - in-process build-play-read-fix loop tests (M6c).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "voyabon/agent.hpp"

namespace {

namespace fs = std::filesystem;

static int testCounter = 0;

fs::path uniqueRootDir(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-agent-test-" + std::to_string(++testCounter) + "-" + tag);
}

void writeFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << content;
}

constexpr const char* kFireballJson = R"({
  "cost": 4,
  "effects": [ { "payload": { "amount": 6 }, "type": "damage" } ],
  "id": "fireball",
  "name": "Fireball"
})";

/// A complete, loadable CardForge-like project (one damage card, two decks,
/// a duel.json). Callers may delete/replace files to exercise failures.
fs::path makeDuelProject(const std::string& tag) {
    auto root = uniqueRootDir(tag);
    writeFile(root / "project.json", R"({ "name": "TestGame", "version": "0.1.0" })");
    writeFile(root / "match_config.json", R"({ "players": 2, "max_ticks": 32 })");
    writeFile(root / "cards" / "fireball.json", kFireballJson);
    writeFile(root / "decks" / "deck-1.json",
              R"({ "id": "deck-1", "cards": [ { "card": "fireball", "quantity": 8 } ] })");
    writeFile(root / "decks" / "deck-2.json",
              R"({ "id": "deck-2", "cards": [ { "card": "fireball", "quantity": 8 } ] })");
    writeFile(root / "duel.json",
              R"({ "hp": 20, "starting_hand": 4, "draw_per_turn": 1,
                   "deck_ids": ["deck-1", "deck-2"] })");
    return root;
}

bool hasDiagnostic(const voyabon::agent::CheckReport& report, const std::string& severity,
                   voyabon::agent::CheckStage stage, const std::string& code) {
    for (const auto& diagnostic : report.diagnostics) {
        if (diagnostic.severity == severity && diagnostic.stage == stage &&
            diagnostic.code == code) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST(AgentCheck, RunsFullLoopOnValidProject) {
    auto root = makeDuelProject("valid");

    auto report = voyabon::agent::checkProject(root);

    EXPECT_TRUE(report.ok);
    EXPECT_TRUE(report.valid);
    EXPECT_EQ(report.projectName, "TestGame");

    EXPECT_TRUE(report.compile.ran);
    EXPECT_TRUE(report.compile.ok);
    EXPECT_EQ(report.compile.detail.at("cards").get<std::size_t>(), 0u);  // no .dsl

    EXPECT_TRUE(report.load.ok);
    EXPECT_EQ(report.load.detail.at("cards").get<std::size_t>(), 1u);
    EXPECT_EQ(report.load.detail.at("decks").get<std::size_t>(), 2u);

    EXPECT_TRUE(report.validate.ok);
    EXPECT_TRUE(report.simulate.ok);
    ASSERT_TRUE(report.summary.has_value());
    EXPECT_EQ(report.summary->winner, "player-1");
    EXPECT_EQ(report.summary->reason, "eliminated");

    EXPECT_TRUE(
        hasDiagnostic(report, "info", voyabon::agent::CheckStage::Simulate, "match-complete"));

    auto json = report.toJSON();
    EXPECT_TRUE(json.at("ok").get<bool>());
    EXPECT_TRUE(json.at("valid").get<bool>());
    EXPECT_TRUE(json.contains("summary"));

    fs::remove_all(root);
}

TEST(AgentCheck, CompilesDslSourceBeforeValidating) {
    auto root = makeDuelProject("compile");
    fs::remove(root / "cards" / "fireball.json");
    writeFile(root / "cards" / "fireball.dsl",
              "card fireball\nname Fireball\ncost 4\neffect damage 6 to enemy\n");

    auto report = voyabon::agent::checkProject(root);

    EXPECT_TRUE(report.ok);
    EXPECT_TRUE(report.compile.ok);
    EXPECT_EQ(report.compile.detail.at("cards").get<std::size_t>(), 1u);
    EXPECT_EQ(report.compile.detail.at("files").get<std::size_t>(), 1u);
    EXPECT_TRUE(fs::exists(root / "cards" / "fireball.json"));
    EXPECT_TRUE(report.load.ok);
    EXPECT_TRUE(report.simulate.ok);

    fs::remove_all(root);
}

TEST(AgentCheck, CompilesAndSimulatesInteractionDsl) {
    auto root = makeDuelProject("interaction");
    fs::remove(root / "cards" / "fireball.json");
    writeFile(root / "cards" / "fireball.dsl",
              "card fireball\n"
              "name Fireball\n"
              "timing instant\n"
              "cost 1\n"
              "effect damage 3 to enemy\n"
              "trigger turn_start for self draw 1 to self\n"
              "continuous damage +1 to enemy\n");
    writeFile(root / "duel.json",
              R"({ "hp": 8, "starting_hand": 4, "draw_per_turn": 1,
                   "deck_ids": ["deck-1", "deck-2"] })");

    auto report = voyabon::agent::checkProject(root);
    EXPECT_TRUE(report.ok);
    EXPECT_TRUE(report.compile.ok);
    EXPECT_TRUE(report.load.ok);
    EXPECT_TRUE(report.validate.ok);
    EXPECT_TRUE(report.simulate.ok);
    ASSERT_TRUE(report.summary.has_value());
    EXPECT_EQ(report.summary->reason, "eliminated");
    EXPECT_TRUE(
        hasDiagnostic(report, "info", voyabon::agent::CheckStage::Simulate, "match-complete"));

    const std::string cardJson =
        [&] {
            std::ifstream in(root / "cards" / "fireball.json", std::ios::binary);
            return std::string((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        }();
    EXPECT_NE(cardJson.find("\"timing\": \"instant\""), std::string::npos);
    EXPECT_NE(cardJson.find("\"type\": \"trigger\""), std::string::npos);
    EXPECT_NE(cardJson.find("\"type\": \"continuous\""), std::string::npos);

    fs::remove_all(root);
}

TEST(AgentCheck, CompileErrorsStopTheLoopAndWriteNothing) {
    auto root = makeDuelProject("compile-error");
    fs::remove(root / "cards" / "fireball.json");
    writeFile(root / "cards" / "fireball.dsl", "card fireball\ncost nope\n");

    auto report = voyabon::agent::checkProject(root);

    EXPECT_FALSE(report.ok);
    EXPECT_FALSE(report.valid);
    EXPECT_TRUE(report.compile.ran);
    EXPECT_FALSE(report.compile.ok);
    EXPECT_FALSE(report.load.ran);
    EXPECT_FALSE(report.simulate.ran);
    EXPECT_TRUE(
        hasDiagnostic(report, "error", voyabon::agent::CheckStage::Compile, "invalid-argument"));
    EXPECT_FALSE(fs::exists(root / "cards" / "fireball.json"));

    fs::remove_all(root);
}

TEST(AgentCheck, LoadErrorsStopTheLoop) {
    auto root = makeDuelProject("load-error");
    writeFile(root / "project.json", R"({ "version": "0.1.0" })");  // missing name

    voyabon::agent::CheckOptions options;
    options.compile = false;  // isolate the load stage
    auto report = voyabon::agent::checkProject(root, options);

    EXPECT_FALSE(report.ok);
    EXPECT_FALSE(report.valid);
    EXPECT_TRUE(report.load.ran);
    EXPECT_FALSE(report.load.ok);
    EXPECT_FALSE(report.validate.ran);
    EXPECT_FALSE(report.simulate.ran);
    EXPECT_TRUE(
        hasDiagnostic(report, "error", voyabon::agent::CheckStage::Load, "missing-required-field"));

    fs::remove_all(root);
}

TEST(AgentCheck, DuelValidationErrorsStopTheLoop) {
    auto root = makeDuelProject("duel-error");
    // The core schema accepts any effect record; only the duel layer rejects
    // unsupported types. This isolates the validate stage.
    writeFile(root / "cards" / "fireball.json", R"({
      "cost": 4,
      "effects": [ { "payload": { "amount": 6 }, "type": "freeze" } ],
      "id": "fireball",
      "name": "Fireball"
    })");

    voyabon::agent::CheckOptions options;
    options.compile = false;
    auto report = voyabon::agent::checkProject(root, options);

    EXPECT_FALSE(report.ok);
    EXPECT_TRUE(report.load.ok);
    EXPECT_TRUE(report.validate.ran);
    EXPECT_FALSE(report.validate.ok);
    EXPECT_FALSE(report.simulate.ran);
    EXPECT_TRUE(report.hasErrors());

    fs::remove_all(root);
}

TEST(AgentCheck, MissingDuelConfigIsAnErrorWhenSimulating) {
    auto root = makeDuelProject("no-duel");
    fs::remove(root / "duel.json");

    voyabon::agent::CheckOptions options;
    options.compile = false;
    auto report = voyabon::agent::checkProject(root, options);

    EXPECT_FALSE(report.ok);
    EXPECT_TRUE(report.load.ok);
    EXPECT_FALSE(report.validate.ok);
    EXPECT_FALSE(report.simulate.ran);
    EXPECT_TRUE(hasDiagnostic(report, "error", voyabon::agent::CheckStage::Validate,
                              "missing-duel-config"));

    fs::remove_all(root);
}

TEST(AgentCheck, MissingDuelConfigIsFineWithoutSimulation) {
    auto root = makeDuelProject("no-duel-skip");
    fs::remove(root / "duel.json");

    voyabon::agent::CheckOptions options;
    options.compile = false;
    options.simulate = false;
    auto report = voyabon::agent::checkProject(root, options);

    EXPECT_TRUE(report.ok);
    EXPECT_TRUE(report.valid);
    EXPECT_TRUE(report.validate.ok);
    EXPECT_FALSE(report.simulate.ran);
    EXPECT_TRUE(
        hasDiagnostic(report, "info", voyabon::agent::CheckStage::Validate, "no-duel-config"));

    fs::remove_all(root);
}

TEST(AgentCheck, UndecidedMatchIsAWarningNotAnError) {
    auto root = makeDuelProject("undecided");
    writeFile(root / "match_config.json", R"({ "players": 2, "max_ticks": 1 })");

    auto report = voyabon::agent::checkProject(root);

    EXPECT_TRUE(report.ok);
    EXPECT_TRUE(report.simulate.ok);
    ASSERT_TRUE(report.summary.has_value());
    EXPECT_EQ(report.summary->reason, "max_ticks");
    EXPECT_TRUE(
        hasDiagnostic(report, "warning", voyabon::agent::CheckStage::Simulate, "undecided-match"));

    fs::remove_all(root);
}

TEST(AgentCheck, ReportIsDeterministic) {
    auto root = makeDuelProject("deterministic");

    auto first = voyabon::agent::checkProject(root);
    auto second = voyabon::agent::checkProject(root);

    EXPECT_EQ(first.toJSON().dump(2), second.toJSON().dump(2));

    fs::remove_all(root);
}

TEST(AgentCheck, MissingProjectPathFailsCleanly) {
    auto root = uniqueRootDir("missing");
    fs::remove_all(root);

    auto report = voyabon::agent::checkProject(root);

    EXPECT_FALSE(report.ok);
    EXPECT_FALSE(report.valid);
    EXPECT_TRUE(report.compile.ran);
    EXPECT_FALSE(report.compile.ok);
    EXPECT_FALSE(report.load.ran);
    EXPECT_TRUE(
        hasDiagnostic(report, "error", voyabon::agent::CheckStage::Compile, "missing-directory"));
}

TEST(AgentCheck, CampaignValidationIsReported) {
    auto root = makeDuelProject("campaign");
    writeFile(root / "campaign.json",
              R"({ "format_version": 1,
                   "starting_unlocks": { "cards": ["fireball"], "decks": ["deck-1"] },
                   "stages": [ { "id": "stage-1", "name": "Opening",
                                 "opponent_deck": "deck-1" } ] })");
    auto valid = voyabon::agent::checkProject(root);
    EXPECT_TRUE(valid.ok);
    EXPECT_TRUE(valid.validate.ok);
    EXPECT_EQ(valid.validate.detail.at("campaign").get<bool>(), true);
    EXPECT_TRUE(
        hasDiagnostic(valid, "info", voyabon::agent::CheckStage::Validate, "campaign-validated"));

    writeFile(root / "campaign.json",
              R"({ "format_version": 1, "stages": [ { "id": "stage-1", "name": "Bad",
                   "opponent_deck": "missing" } ] })");
    auto invalid = voyabon::agent::checkProject(root);
    EXPECT_FALSE(invalid.ok);
    EXPECT_FALSE(invalid.validate.ok);
    EXPECT_TRUE(
        hasDiagnostic(invalid, "error", voyabon::agent::CheckStage::Validate, "unknown-deck"));
}

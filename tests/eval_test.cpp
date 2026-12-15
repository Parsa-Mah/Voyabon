// voyabon-eval - transcript-based agent eval tests (P5.5).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include <nlohmann/json.hpp>

#include "voyabon/eval.hpp"
#include "voyabon/skills.hpp"

namespace {

namespace fs = std::filesystem;
using nlohmann::json;

static int testCounter = 0;

fs::path uniqueRootDir(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-eval-test-" + std::to_string(++testCounter) + "-" + tag);
}

void writeJson(const fs::path& path, const json& value) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << value.dump(2) << "\n";
}

json baseSuite(const json& task) {
    return json{{"format_version", 1},
                {"name", "test-suite"},
                {"version", "1"},
                {"transcripts", "transcripts"},
                {"tasks", json::array({task})}};
}

json baseTask(const std::string& id) {
    return json{{"id", id},
                {"prompt", "Do the task."},
                {"allowed_tools", json::array({"check_project", "get_skill"})},
                {"required_tools", json::array({"check_project"})},
                {"max_turns", 8},
                {"max_tokens", 5000},
                {"expect_check_pass", true}};
}

json baseTranscript(const std::string& taskId) {
    return json{
        {"format_version", 1},
        {"task", taskId},
        {"model", "fixture"},
        {"tokens", 1200},
        {"turns", 3},
        {"calls",
         json::array({json{{"tool", "check_project"}, {"arguments", {{"simulate", false}}}}})},
        {"check", {{"ran", true}, {"ok", true}}}};
}

std::pair<voyabon::eval::Suite, voyabon::eval::EvaluateOptions>
makeCase(const std::string& tag, const json& suiteJson, const json& transcript) {
    const fs::path root = uniqueRootDir(tag);
    writeJson(root / "suite.json", suiteJson);
    writeJson(root / "transcripts" / (transcript["task"].get<std::string>() + ".json"),
              transcript);
    auto suite = voyabon::eval::Suite::load(root / "suite.json");
    if (!suite.has_value()) {
        ADD_FAILURE() << suite.error().message;
        return {voyabon::eval::Suite{}, voyabon::eval::EvaluateOptions{}};
    }
    voyabon::eval::EvaluateOptions options;
    options.transcriptDirectory = root / "transcripts";
    return {std::move(*suite), std::move(options)};
}

TEST(Eval, SchemaValidatorChecksTypesRequiredAndBounds) {
    const json schema = {
        {"type", "object"},
        {"required", json::array({"id"})},
        {"properties",
         {{"id", {{"type", "string"}, {"minLength", 1}}},
          {"cost", {{"type", "integer"}, {"minimum", 0}}}}},
    };
    EXPECT_TRUE(voyabon::eval::validateSchema({{"id", "spark"}, {"cost", 2}}, schema).ok);

    const auto missing = voyabon::eval::validateSchema({{"cost", 2}}, schema);
    EXPECT_FALSE(missing.ok);
    ASSERT_EQ(missing.violations.size(), 1u);
    EXPECT_NE(missing.violations[0].path.find("id"), std::string::npos);

    EXPECT_FALSE(voyabon::eval::validateSchema({{"id", ""}, {"cost", 2}}, schema).ok);
    EXPECT_FALSE(voyabon::eval::validateSchema({{"id", "spark"}, {"cost", -1}}, schema).ok);
    EXPECT_FALSE(voyabon::eval::validateSchema({{"id", "spark"}, {"cost", 1.5}}, schema).ok);
}

TEST(Eval, SchemaValidatorChecksArraysEnumAndItems) {
    const json schema = {
        {"type", "object"},
        {"required", json::array({"effects"})},
        {"properties",
         {{"effects",
           {{"type", "array"},
            {"maxItems", 2},
            {"items",
             {{"type", "object"},
              {"required", json::array({"type"})},
              {"properties",
               {{"type", {{"type", "string"}, {"enum", json::array({"damage", "heal"})}}}}}}}}}}},
    };
    EXPECT_TRUE(voyabon::eval::validateSchema(
                    {{"effects", json::array({{{"type", "damage"}}})}}, schema)
                    .ok);
    EXPECT_FALSE(voyabon::eval::validateSchema(
                     {{"effects", json::array({{{"type", "draw"}}})}}, schema)
                     .ok);
    EXPECT_FALSE(voyabon::eval::validateSchema(
                     {{"effects", json::array({{{"type", "damage"}}, {{"type", "heal"}},
                                               {{"type", "heal"}}})}},
                     schema)
                     .ok);
}

TEST(Eval, ValidTranscriptPasses) {
    auto [suite, options] =
        makeCase("pass", baseSuite(baseTask("task-a")), baseTranscript("task-a"));
    auto report = voyabon::eval::evaluate(suite, options);
    ASSERT_TRUE(report.has_value()) << report.error().message;
    EXPECT_TRUE(report->ok());
    EXPECT_TRUE(report->heldOutOk());
    ASSERT_EQ(report->tasks.size(), 1u);
    EXPECT_TRUE(report->tasks[0].passed);
    EXPECT_TRUE(report->tasks[0].schemaValid);
    EXPECT_TRUE(report->tasks[0].requiredToolsUsed);
    EXPECT_TRUE(report->tasks[0].checkPassed);
}

TEST(Eval, InvalidSchemaAndDisallowedToolsFail) {
    json task = baseTask("task-b");
    task["allowed_tools"] = json::array({"check_project"});
    task["required_tools"] = json::array({"check_project"});
    task["expect_check_pass"] = nullptr;
    json transcript = baseTranscript("task-b");
    transcript["calls"] = json::array({
        json{{"tool", "run_simulation"}, {"arguments", {{"matches", 0}}}},
        json{{"tool", "not_a_tool"}, {"arguments", json::object()}},
    });
    auto [suite, options] = makeCase("invalid", baseSuite(task), transcript);
    auto report = voyabon::eval::evaluate(suite, options);
    ASSERT_TRUE(report.has_value()) << report.error().message;
    ASSERT_EQ(report->tasks.size(), 1u);
    const auto& result = report->tasks[0];
    EXPECT_FALSE(result.passed);
    EXPECT_EQ(result.unknownToolCalls, 1u);
    EXPECT_EQ(result.disallowedToolCalls, 1u);
    EXPECT_FALSE(result.schemaValid);
    EXPECT_FALSE(result.requiredToolsUsed);
    EXPECT_FALSE(result.toolsAllowed);
}

TEST(Eval, CheckExpectationAndSkillPresenceFail) {
    json task = baseTask("task-c");
    task["skill"] = "missing-skill";
    task["expect_check_pass"] = true;
    json transcript = baseTranscript("task-c");
    transcript["check"]["ok"] = false;
    auto [suite, options] = makeCase("check", baseSuite(task), transcript);

    auto emptyCatalog = voyabon::skills::Catalog::load({});
    ASSERT_TRUE(emptyCatalog.has_value());
    options.skills = &*emptyCatalog;

    auto report = voyabon::eval::evaluate(suite, options);
    ASSERT_TRUE(report.has_value()) << report.error().message;
    const auto& result = report->tasks[0];
    EXPECT_FALSE(result.passed);
    EXPECT_FALSE(result.skillFound);
    EXPECT_FALSE(result.checkPassed);
}

TEST(Eval, BudgetsAndMissingTokenDataFail) {
    json task = baseTask("task-d");
    task["max_tokens"] = 100;
    task["max_turns"] = 2;
    json transcript = baseTranscript("task-d");
    transcript["tokens"] = 150;
    transcript["turns"] = 3;
    auto [suite, options] = makeCase("budget", baseSuite(task), transcript);
    auto report = voyabon::eval::evaluate(suite, options);
    ASSERT_TRUE(report.has_value()) << report.error().message;
    EXPECT_FALSE(report->tasks[0].tokensWithinBudget);
    EXPECT_FALSE(report->tasks[0].turnsWithinBudget);

    json missing = baseTranscript("task-d");
    missing.erase("tokens");
    auto [suite2, options2] = makeCase("budget-missing", baseSuite(task), missing);
    auto report2 = voyabon::eval::evaluate(suite2, options2);
    ASSERT_TRUE(report2.has_value()) << report2.error().message;
    EXPECT_FALSE(report2->tasks[0].tokensRecorded);
    EXPECT_FALSE(report2->tasks[0].tokensWithinBudget);
}

TEST(Eval, HeldOutFailureBreaksTheGate) {
    json visible = baseTask("visible");
    json heldOut = baseTask("held-out");
    heldOut["held_out"] = true;
    json suiteJson = baseSuite(visible);
    suiteJson["tasks"].push_back(heldOut);

    const fs::path root = uniqueRootDir("held-out");
    writeJson(root / "suite.json", suiteJson);
    writeJson(root / "transcripts" / "visible.json", baseTranscript("visible"));
    json failing = baseTranscript("held-out");
    failing["check"]["ok"] = false;
    writeJson(root / "transcripts" / "held-out.json", failing);

    auto suite = voyabon::eval::Suite::load(root / "suite.json");
    ASSERT_TRUE(suite.has_value()) << suite.error().message;
    voyabon::eval::EvaluateOptions options;
    options.transcriptDirectory = root / "transcripts";
    auto report = voyabon::eval::evaluate(*suite, options);
    ASSERT_TRUE(report.has_value()) << report.error().message;
    EXPECT_FALSE(report->ok());
    EXPECT_FALSE(report->heldOutOk());
    EXPECT_EQ(report->total, 2u);
    EXPECT_EQ(report->passed, 1u);
    EXPECT_EQ(report->heldOutTotal, 1u);
    EXPECT_EQ(report->heldOutPassed, 0u);
}

TEST(Eval, RejectsDuplicateTaskIds) {
    json task = baseTask("duplicate");
    json suiteJson = baseSuite(task);
    suiteJson["tasks"].push_back(task);
    const fs::path root = uniqueRootDir("duplicate-suite");
    writeJson(root / "suite.json", suiteJson);

    auto suite = voyabon::eval::Suite::load(root / "suite.json");
    ASSERT_FALSE(suite.has_value());
    EXPECT_EQ(suite.error().code, "eval-task-invalid");
}

TEST(Eval, RejectsMalformedSuiteFieldTypesWithStructuredErrors) {
    const fs::path root = uniqueRootDir("malformed-suite");
    writeJson(root / "suite.json", json{{"format_version", "1"}, {"name", "bad"}});
    auto badVersion = voyabon::eval::Suite::load(root / "suite.json");
    ASSERT_FALSE(badVersion.has_value());
    EXPECT_EQ(badVersion.error().code, "eval-suite-invalid");
    EXPECT_NE(badVersion.error().message.find("format_version"), std::string::npos);

    json suiteJson = baseSuite(baseTask("task-a"));
    suiteJson["tasks"][0]["held_out"] = "yes";
    writeJson(root / "suite.json", suiteJson);
    auto badTask = voyabon::eval::Suite::load(root / "suite.json");
    ASSERT_FALSE(badTask.has_value());
    EXPECT_EQ(badTask.error().code, "eval-task-invalid");

    suiteJson = baseSuite(baseTask("task-a"));
    suiteJson["tasks"][0]["max_turns"] = "eight";
    writeJson(root / "suite.json", suiteJson);
    auto badTurns = voyabon::eval::Suite::load(root / "suite.json");
    ASSERT_FALSE(badTurns.has_value());
    EXPECT_EQ(badTurns.error().code, "eval-task-invalid");

    fs::remove_all(root);
}

TEST(Eval, RejectsMalformedTranscriptFieldTypesWithStructuredErrors) {
    const fs::path root = uniqueRootDir("malformed-transcript");
    json transcript = baseTranscript("task-a");
    transcript["format_version"] = "1";
    writeJson(root / "transcript.json", transcript);
    auto badVersion = voyabon::eval::Transcript::load(root / "transcript.json");
    ASSERT_FALSE(badVersion.has_value());
    EXPECT_EQ(badVersion.error().code, "eval-transcript-invalid");

    transcript = baseTranscript("task-a");
    transcript["tokens"] = "many";
    writeJson(root / "transcript.json", transcript);
    auto badTokens = voyabon::eval::Transcript::load(root / "transcript.json");
    ASSERT_FALSE(badTokens.has_value());
    EXPECT_EQ(badTokens.error().code, "eval-transcript-invalid");

    transcript = baseTranscript("task-a");
    transcript["check"]["ran"] = "yes";
    writeJson(root / "transcript.json", transcript);
    auto badCheck = voyabon::eval::Transcript::load(root / "transcript.json");
    ASSERT_FALSE(badCheck.has_value());
    EXPECT_EQ(badCheck.error().code, "eval-transcript-invalid");

    fs::remove_all(root);
}

TEST(Eval, ShippedBaselinePasses) {
    const fs::path root = VOYABON_SOURCE_DIR;
    auto suite = voyabon::eval::Suite::load(root / "evals" / "cardforge-baseline.json");
    ASSERT_TRUE(suite.has_value()) << suite.error().message;

    auto skills = voyabon::skills::Catalog::load(
        voyabon::skills::defaultRoots(root / "projects" / "cardforge", root));
    ASSERT_TRUE(skills.has_value()) << skills.error().message;

    voyabon::eval::EvaluateOptions options;
    options.transcriptDirectory = root / "evals" / "transcripts";
    options.tools = voyabon::eval::defaultToolCatalog();
    options.skills = &*skills;
    auto report = voyabon::eval::evaluate(*suite, options);
    ASSERT_TRUE(report.has_value()) << report.error().message;
    EXPECT_TRUE(report->ok()) << report->toJSON().dump(2);
    EXPECT_TRUE(report->heldOutOk()) << report->toJSON().dump(2);
    EXPECT_EQ(report->total, 5u);
}

} // namespace

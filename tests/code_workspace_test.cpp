// voyabon-gui - headless Code workspace model tests (P5.4).
#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

#include "code_workspace.hpp"

namespace {

namespace fs = std::filesystem;

static int testCounter = 0;

fs::path uniqueRootDir(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-code-workspace-" + std::to_string(++testCounter) + "-" + tag);
}

void writeFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << content;
}

fs::path makeProject(const std::string& tag, const std::string& dsl = "valid") {
    auto root = uniqueRootDir(tag);
    fs::create_directories(root / "cards");
    fs::create_directories(root / "decks");
    writeFile(root / "project.json", R"({ "name": "CodeWorkspace", "version": "0.1.0" })");
    writeFile(root / "match_config.json", R"({ "players": 2, "max_ticks": 16 })");
    writeFile(root / "duel.json",
              R"({ "hp": 20, "starting_hand": 2, "draw_per_turn": 1,
                   "deck_ids": ["aggro", "aggro"] })");
    writeFile(root / "cards" / "spark.json",
              R"({ "id": "spark", "name": "Spark", "cost": 1,
                   "effects": [ { "type": "damage", "payload": { "amount": 2 } } ] })");
    writeFile(root / "cards" / "spark.dsl",
              dsl == "valid" ? "card spark\ncost 1\neffect damage 2 to enemy\n"
                             : "card spark\ncost nope\n");
    writeFile(root / "decks" / "aggro.json",
              R"({ "id": "aggro", "cards": [ { "card": "spark", "quantity": 4 } ] })");
    writeFile(root / "campaign.json",
              R"({ "format_version": 1, "starting_unlocks": { "cards": ["spark"],
                   "decks": ["aggro"] },
                   "stages": [ { "id": "stage-1", "name": "One",
                                 "opponent_deck": "aggro" } ] })");
    return root;
}

bool hasFile(const voyabon::gui::CodeWorkspace& workspace, const std::string& path) {
    for (const auto& file : workspace.files()) {
        if (file.relativePath == path) return true;
    }
    return false;
}

}  // namespace

TEST(CodeWorkspace, RefreshFilesFindsPlaintextProjectTree) {
    const auto root = makeProject("files");
    writeFile(root / "templates" / "standard.json", R"({ "id": "standard" })");
    writeFile(root / "assets" / "images" / "art.png", "not-an-image");
    writeFile(root / "assets" / ".cache" / "thumbnails" / "art.png", "cached");

    voyabon::gui::CodeWorkspace workspace;
    ASSERT_TRUE(workspace.refreshFiles(root));

    EXPECT_TRUE(hasFile(workspace, "project.json"));
    EXPECT_TRUE(hasFile(workspace, "match_config.json"));
    EXPECT_TRUE(hasFile(workspace, "duel.json"));
    EXPECT_TRUE(hasFile(workspace, "campaign.json"));
    EXPECT_TRUE(hasFile(workspace, "cards/spark.dsl"));
    EXPECT_TRUE(hasFile(workspace, "cards/spark.json"));
    EXPECT_TRUE(hasFile(workspace, "decks/aggro.json"));
    EXPECT_TRUE(hasFile(workspace, "templates/standard.json"));
    EXPECT_TRUE(hasFile(workspace, "assets/images/art.png"));
    EXPECT_FALSE(hasFile(workspace, "assets/.cache/thumbnails/art.png"));

    workspace.fileFilter = "card";
    const auto filtered = workspace.filteredFiles();
    EXPECT_FALSE(filtered.empty());
    for (const auto* file : filtered) {
        EXPECT_NE(file->relativePath.find("card"), std::string::npos);
    }

    fs::remove_all(root);
}

TEST(CodeWorkspace, SelectFileIsBoundedToScannedFiles) {
    const auto root = makeProject("selection");
    voyabon::gui::CodeWorkspace workspace;
    ASSERT_TRUE(workspace.refreshFiles(root));

    workspace.selectFile("cards/spark.dsl");
    EXPECT_EQ(workspace.selectedFile(), "cards/spark.dsl");
    EXPECT_EQ(workspace.selectedAbsolutePath(root).lexically_normal(),
              (root / "cards" / "spark.dsl").lexically_normal());

    workspace.selectFile("../../escape.dsl");
    EXPECT_EQ(workspace.selectedFile(), "cards/spark.dsl");

    fs::remove_all(root);
}

TEST(CodeWorkspace, RefreshDiagnosticsUsesCompilerLinesAndRelativePaths) {
    const auto root = makeProject("diagnostics", "invalid");
    voyabon::gui::CodeWorkspace workspace;

    ASSERT_TRUE(workspace.refreshDiagnostics(root));
    EXPECT_TRUE(workspace.hasDiagnosticsRun());
    ASSERT_EQ(workspace.errorCount(), 1u);
    EXPECT_EQ(workspace.diagnostics()[0].file, "cards/spark.dsl");
    EXPECT_EQ(workspace.diagnostics()[0].line, 2u);
    EXPECT_EQ(workspace.diagnostics()[0].code, "invalid-argument");

    workspace.diagnosticFilter = "cost";
    EXPECT_EQ(workspace.filteredDiagnostics().size(), 1u);
    workspace.diagnosticFilter = "not-present";
    EXPECT_TRUE(workspace.filteredDiagnostics().empty());
    EXPECT_FALSE(workspace.log().empty());

    fs::remove_all(root);
}

TEST(CodeWorkspace, ApiExplorerLoadsManifestMethodsAndSchemas) {
    voyabon::gui::CodeWorkspace workspace;
    ASSERT_TRUE(workspace.refreshApi());
    EXPECT_GT(workspace.methods().size(), 10u);

    workspace.apiFilter = "card";
    EXPECT_FALSE(workspace.filteredMethods().empty());
    workspace.selectMethod("card.list");
    ASSERT_NE(workspace.selectedMethod(), nullptr);
    EXPECT_EQ(workspace.selectedMethod()->permission, "read");
    EXPECT_NE(workspace.selectedMethodJson().find("card.list"), std::string::npos);

    ASSERT_TRUE(workspace.loadSchema("card"));
    EXPECT_EQ(workspace.schemaKind(), "card");
    EXPECT_NE(workspace.schemaJson().find("properties"), std::string::npos);
    EXPECT_TRUE(workspace.schemaError().empty());
    const auto& kinds = voyabon::gui::CodeWorkspace::schemaKinds();
    EXPECT_NE(std::find(kinds.begin(), kinds.end(), "campaign"), kinds.end());
    ASSERT_TRUE(workspace.loadSchema("campaign"));
    EXPECT_EQ(workspace.schemaKind(), "campaign");
    EXPECT_NE(workspace.schemaJson().find("starting_unlocks"), std::string::npos);

    EXPECT_FALSE(workspace.loadSchema("bogus"));
    EXPECT_FALSE(workspace.schemaError().empty());
}

TEST(CodeWorkspace, SimulationRunsInBackgroundAndAggregates) {
    const auto root = makeProject("simulation");
    voyabon::gui::CodeWorkspace workspace;
    ASSERT_TRUE(workspace.refreshFiles(root));

    workspace.startSimulation(root, 4, 1);
    EXPECT_TRUE(workspace.simulationBusy());
    workspace.wait();

    EXPECT_FALSE(workspace.simulationBusy());
    ASSERT_NE(workspace.simulation(), nullptr);
    const auto summary = workspace.simulationSummary();
    EXPECT_EQ(summary.matches, 4u);
    EXPECT_EQ(summary.failures, 0u);
    EXPECT_GT(summary.totalActions, 0u);
    EXPECT_FALSE(summary.winners.empty());
    EXPECT_TRUE(workspace.simulationError().empty());
    EXPECT_NE(workspace.simulationStatus().find("finished"), std::string::npos);

    workspace.clearSimulation();
    EXPECT_EQ(workspace.simulation(), nullptr);

    fs::remove_all(root);
}

TEST(CodeWorkspace, CheckAndLogStayBoundedAndDeterministic) {
    voyabon::gui::CodeWorkspace workspace;
    voyabon::agent::CheckReport report;
    report.ok = true;
    report.compile = {true, true, nlohmann::json::object()};
    report.load = {true, true, nlohmann::json::object()};
    report.validate = {true, true, nlohmann::json::object()};
    report.simulate = {true, true, nlohmann::json::object()};
    workspace.recordCheck(report);

    ASSERT_EQ(workspace.log().size(), 1u);
    EXPECT_EQ(workspace.log()[0].sequence, 1u);
    EXPECT_EQ(workspace.log()[0].kind, "check");
    EXPECT_NE(workspace.log()[0].message.find("check ok"), std::string::npos);

    for (std::size_t i = 0; i < voyabon::gui::kMaxCodeLogEntries + 10; ++i) {
        workspace.recordInfo("info", "entry");
    }
    EXPECT_EQ(workspace.log().size(), voyabon::gui::kMaxCodeLogEntries);
    workspace.clearLog();
    EXPECT_TRUE(workspace.log().empty());
}

TEST(CodeWorkspace, EditorCommandHelpersQuoteAndSubstitute) {
    EXPECT_EQ(voyabon::gui::CodeWorkspace::resolveEditor("vis", "ed"), "vis");
    EXPECT_EQ(voyabon::gui::CodeWorkspace::resolveEditor("", "ed"), "ed");
    EXPECT_EQ(voyabon::gui::CodeWorkspace::resolveEditor(nullptr, nullptr), "");

#ifdef _WIN32
    EXPECT_EQ(voyabon::gui::CodeWorkspace::quoteShellArgument("plain"), "\"plain\"");
    EXPECT_EQ(voyabon::gui::CodeWorkspace::quoteShellArgument("it's"), "\"it's\"");
    EXPECT_EQ(voyabon::gui::CodeWorkspace::editorInvocation("code {}", "/tmp/a b.dsl"),
              "code \"/tmp/a b.dsl\"");
    EXPECT_EQ(voyabon::gui::CodeWorkspace::editorInvocation("code -g", "/tmp/a.dsl"),
              "code -g \"/tmp/a.dsl\"");
#else
    EXPECT_EQ(voyabon::gui::CodeWorkspace::quoteShellArgument("plain"),
              "'plain'");
    EXPECT_EQ(voyabon::gui::CodeWorkspace::quoteShellArgument("it's"),
              "'it'\\''s'");
    EXPECT_EQ(voyabon::gui::CodeWorkspace::editorInvocation("code {}", "/tmp/a b.dsl"),
              "code '/tmp/a b.dsl'");
    EXPECT_EQ(voyabon::gui::CodeWorkspace::editorInvocation("code -g", "/tmp/a.dsl"),
              "code -g '/tmp/a.dsl'");
#endif
    EXPECT_EQ(voyabon::gui::CodeWorkspace::editorInvocation("", "/tmp/a.dsl"), "");
}

TEST(CodeWorkspace, OpenWithoutEditorFailsWithoutSpawning) {
    const auto root = makeProject("editor");
    voyabon::gui::CodeWorkspace workspace;
    ASSERT_TRUE(workspace.refreshFiles(root));
    workspace.selectFile("cards/spark.dsl");
    workspace.editorCommand.clear();

    EXPECT_FALSE(workspace.openSelectedInEditor(root));
    EXPECT_NE(workspace.error().find("editor command"), std::string::npos);
    EXPECT_FALSE(workspace.log().empty());

    workspace.editorCommand = "true";
    EXPECT_FALSE(workspace.openInEditor(root, "../escape.dsl"));
    EXPECT_NE(workspace.error().find("invalid"), std::string::npos);

    fs::remove_all(root);
}

TEST(CodeWorkspace, GateShortcutsAreCuratedAndNonEmpty) {
    const auto& gates = voyabon::gui::CodeWorkspace::gateCommands();
    ASSERT_FALSE(gates.empty());
    bool sawVerify = false;
    for (const auto& gate : gates) {
        EXPECT_FALSE(gate.name.empty());
        EXPECT_FALSE(gate.command.empty());
        EXPECT_FALSE(gate.description.empty());
        if (gate.command == "./verify.sh") sawVerify = true;
    }
    EXPECT_TRUE(sawVerify);
}

// voyabon-gui - headless card editor model tests (Phase 4, EV-49).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "editor_model.hpp"
#include "voyabon/loader.hpp"

namespace {

namespace fs = std::filesystem;

static int testCounter = 0;

fs::path uniqueRootDir(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-editor-test-" + std::to_string(++testCounter) + "-" + tag);
}

void writeFile(const fs::path& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << content;
}

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
}

fs::path makeProject(const std::string& tag) {
    const auto root = uniqueRootDir(tag);
    fs::create_directories(root / "cards");
    fs::create_directories(root / "decks");
    writeFile(root / "project.json", R"({ "name": "EditorTest", "version": "0.1.0" })");
    writeFile(root / "match_config.json", R"({ "players": 2, "max_ticks": 100 })");
    writeFile(root / "cards" / "spark.json",
              R"({ "id": "spark", "name": "Spark", "cost": 1,
                   "effects": [ { "type": "damage", "payload": { "amount": 2 } } ] })");
    writeFile(root / "decks" / "aggro.json",
              R"({ "id": "aggro", "cards": [ { "card": "spark", "quantity": 4 } ] })");
    return root;
}

voyabon::core::Project loadProject(const fs::path& root) {
    auto loaded = voyabon::core::loadProject(root);
    EXPECT_TRUE(loaded.valid);
    EXPECT_TRUE(loaded.project.has_value());
    return *loaded.project;
}

bool hasErrorCode(const std::vector<voyabon::core::ErrorRecord>& errors, const std::string& code) {
    for (const auto& error : errors) {
        if (error.code == code) return true;
    }
    return false;
}

}  // namespace

TEST(CardEditor, BeginTracksDirtyAndUndoRedo) {
    const auto root = makeProject("undo");
    const auto project = loadProject(root);

    voyabon::gui::CardEditor editor;
    editor.begin(project.cards[0]);
    EXPECT_TRUE(editor.active());
    EXPECT_FALSE(editor.isNew());
    EXPECT_FALSE(editor.dirty());
    EXPECT_FALSE(editor.canUndo());
    EXPECT_FALSE(editor.canRedo());

    editor.setName("Spark+");
    EXPECT_TRUE(editor.dirty());
    EXPECT_TRUE(editor.canUndo());
    EXPECT_EQ(editor.card().name, "Spark+");

    ASSERT_TRUE(editor.undo());
    EXPECT_EQ(editor.card().name, "Spark");
    EXPECT_FALSE(editor.dirty());
    EXPECT_TRUE(editor.canRedo());

    ASSERT_TRUE(editor.redo());
    EXPECT_EQ(editor.card().name, "Spark+");
    EXPECT_TRUE(editor.dirty());

    fs::remove_all(root);
}

TEST(CardEditor, EffectEditsUseDefaultsAndBounds) {
    const auto root = makeProject("effects");
    const auto project = loadProject(root);

    voyabon::gui::CardEditor editor;
    editor.begin(project.cards[0]);
    editor.addEffect();
    ASSERT_EQ(editor.card().effects.size(), 2u);
    EXPECT_EQ(editor.card().effects[1].type, "damage");
    EXPECT_EQ(editor.card().effects[1].payload.at("amount").get<int>(), 1);
    EXPECT_FALSE(editor.card().effects[1].payload.contains("target"));

    editor.setEffectType(1, "heal");
    editor.setEffectAmount(1, 3);
    EXPECT_EQ(editor.card().effects[1].payload.at("amount").get<int>(), 3);
    EXPECT_FALSE(editor.card().effects[1].payload.contains("target"));

    editor.setEffectTarget(1, "enemy");
    EXPECT_EQ(editor.card().effects[1].payload.at("target").get<std::string>(), "enemy");
    editor.setEffectTarget(1, "self");
    EXPECT_FALSE(editor.card().effects[1].payload.contains("target"));

    editor.removeEffect(1);
    ASSERT_EQ(editor.card().effects.size(), 1u);
    EXPECT_TRUE(editor.undo());
    EXPECT_EQ(editor.card().effects.size(), 2u);

    fs::remove_all(root);
}

TEST(CardEditor, ValidationRejectsBadFieldsAndEffects) {
    const auto root = makeProject("validation");
    const auto project = loadProject(root);

    voyabon::gui::CardEditor editor;
    editor.begin(project.cards[0]);
    editor.setName("");
    editor.setCost(-1);
    editor.setEffectAmount(0, 0);

    const auto validation = editor.validate();
    EXPECT_FALSE(validation.valid);
    EXPECT_TRUE(hasErrorCode(validation.errors, "missing-required-field"));
    EXPECT_TRUE(hasErrorCode(validation.errors, "invalid-argument"));

    fs::remove_all(root);
}

TEST(CardEditor, SaveWritesCanonicalCardAndReloads) {
    const auto root = makeProject("save");
    const auto project = loadProject(root);

    voyabon::gui::CardEditor editor;
    editor.begin(project.cards[0]);
    editor.setName("Spark Prime");
    editor.setCost(2);
    editor.setEffectAmount(0, 4);

    const auto errors = editor.save(root, project);
    EXPECT_TRUE(errors.empty()) << (errors.empty() ? "" : errors.front().message);
    EXPECT_FALSE(editor.dirty());
    EXPECT_FALSE(fs::exists(root / "cards" / "spark.json.tmp"));

    const auto reloaded = voyabon::core::loadProject(root);
    ASSERT_TRUE(reloaded.valid);
    ASSERT_EQ(reloaded.project->cards.size(), 1u);
    EXPECT_EQ(reloaded.project->cards[0].name, "Spark Prime");
    EXPECT_EQ(reloaded.project->cards[0].cost, 2);
    EXPECT_EQ(reloaded.project->cards[0].effects[0].payload.at("amount").get<int>(), 4);

    fs::remove_all(root);
}

TEST(CardEditor, InvalidDraftDoesNotTouchTheFile) {
    const auto root = makeProject("invalid-save");
    const auto project = loadProject(root);
    const auto before = readFile(root / "cards" / "spark.json");

    voyabon::gui::CardEditor editor;
    editor.begin(project.cards[0]);
    editor.setEffectAmount(0, 0);
    const auto errors = editor.save(root, project);
    EXPECT_TRUE(hasErrorCode(errors, "invalid-type"));
    EXPECT_EQ(readFile(root / "cards" / "spark.json"), before);

    fs::remove_all(root);
}

TEST(CardEditor, NewCardSavesAndRejectsDuplicateIds) {
    const auto root = makeProject("new");
    const auto project = loadProject(root);

    voyabon::gui::CardEditor editor;
    editor.beginNew("mend", "Mend");
    EXPECT_TRUE(editor.isNew());
    EXPECT_TRUE(editor.dirty());
    editor.setCost(2);
    editor.addEffect();
    editor.setEffectType(0, "heal");
    editor.setEffectAmount(0, 3);

    const auto errors = editor.save(root, project);
    EXPECT_TRUE(errors.empty()) << (errors.empty() ? "" : errors.front().message);
    EXPECT_FALSE(editor.isNew());
    EXPECT_FALSE(editor.dirty());

    const auto reloaded = voyabon::core::loadProject(root);
    ASSERT_TRUE(reloaded.valid);
    ASSERT_EQ(reloaded.project->cards.size(), 2u);

    voyabon::gui::CardEditor duplicateEditor;
    duplicateEditor.beginNew("spark", "Duplicate");
    duplicateEditor.setCost(1);
    const auto duplicateErrors = duplicateEditor.save(root, *reloaded.project);
    EXPECT_TRUE(hasErrorCode(duplicateErrors, "duplicate-id"));
    EXPECT_FALSE(fs::exists(root / "cards" / "spark.json.tmp"));

    fs::remove_all(root);
}

TEST(CardEditor, DiscardRevertsExistingAndClearsNew) {
    const auto root = makeProject("discard");
    const auto project = loadProject(root);

    voyabon::gui::CardEditor editor;
    editor.begin(project.cards[0]);
    editor.setName("Changed");
    editor.discard();
    EXPECT_TRUE(editor.active());
    EXPECT_EQ(editor.card().name, "Spark");
    EXPECT_FALSE(editor.dirty());

    editor.beginNew("new-card", "New");
    editor.discard();
    EXPECT_FALSE(editor.active());

    fs::remove_all(root);
}

TEST(CardEditor, HistoryIsBounded) {
    const auto root = makeProject("history");
    const auto project = loadProject(root);

    voyabon::gui::CardEditor editor;
    editor.begin(project.cards[0]);
    for (int i = 0; i < 80; ++i) {
        editor.setCost(i);
    }
    std::size_t undone = 0;
    while (editor.undo()) ++undone;
    EXPECT_EQ(undone, voyabon::gui::kMaxEditorHistory);

    fs::remove_all(root);
}

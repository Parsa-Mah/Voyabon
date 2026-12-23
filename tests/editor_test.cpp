// voyabon-gui - headless card editor model tests (Phase 4, EV-49).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "editor_model.hpp"
#include "voyabon/api.hpp"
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
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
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

TEST(CardEditor, VisualOverridesAreLayerScopedAndUndoable) {
    const auto root = makeProject("visual-overrides");
    const auto project = loadProject(root);

    voyabon::gui::CardEditor editor;
    editor.begin(project.cards[0]);
    EXPECT_FALSE(editor.hasVisualOverrides("title"));
    EXPECT_FALSE(editor.visualOverride("title", "color").has_value());

    editor.setVisualOverride("title", "color", "#ff0000");
    editor.setVisualOverride("title", "font_size", 30);
    EXPECT_TRUE(editor.hasVisualOverrides("title"));
    ASSERT_TRUE(editor.visualOverride("title", "color").has_value());
    EXPECT_EQ(editor.visualOverride("title", "color")->get<std::string>(), "#ff0000");
    EXPECT_TRUE(editor.dirty());

    ASSERT_TRUE(editor.undo());
    EXPECT_TRUE(editor.hasVisualOverrides("title"));
    EXPECT_FALSE(editor.visualOverride("title", "font_size").has_value());
    ASSERT_TRUE(editor.undo());
    EXPECT_FALSE(editor.hasVisualOverrides("title"));
    ASSERT_TRUE(editor.redo());
    ASSERT_TRUE(editor.redo());
    EXPECT_TRUE(editor.hasVisualOverrides("title"));

    editor.clearVisualOverride("title", "color");
    EXPECT_TRUE(editor.hasVisualOverrides("title"));
    EXPECT_FALSE(editor.visualOverride("title", "color").has_value());
    editor.clearVisualOverrides("title");
    EXPECT_FALSE(editor.hasVisualOverrides("title"));
    EXPECT_TRUE(editor.card().visual.overrides.empty());

    editor.setVisualOverride("art", "fit", "contain");
    editor.setVisualOverride("title", "align", "right");
    EXPECT_EQ(editor.card().visual.overrides.size(), 2u);
    editor.clearAllVisualOverrides();
    EXPECT_TRUE(editor.card().visual.overrides.empty());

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

TEST(CardEditor, TimingAndInteractionEffectsAreTypeAware) {
    const auto root = makeProject("interaction");
    const auto project = loadProject(root);

    voyabon::gui::CardEditor editor;
    editor.begin(project.cards[0]);
    editor.setTiming("instant");
    EXPECT_TRUE(editor.dirty());
    EXPECT_TRUE(editor.validate().valid);
    ASSERT_TRUE(editor.undo());
    EXPECT_EQ(editor.card().timing, "sorcery");

    editor.setTiming("flash");
    const auto badTiming = editor.validate();
    EXPECT_FALSE(badTiming.valid);
    EXPECT_TRUE(hasErrorCode(badTiming.errors, "invalid-timing"));
    ASSERT_TRUE(editor.undo());

    voyabon::core::CardDefinition card("aura", "Aura", 1);
    card.effects.push_back(voyabon::core::EffectRecord(
        "continuous", nlohmann::json{{"stat", "damage"}, {"amount", 1}, {"target", "self"}}));
    card.effects.push_back(voyabon::core::EffectRecord(
        "trigger",
        nlohmann::json{{"when", "damage_taken"},
                       {"effects",
                        nlohmann::json::array(
                            {voyabon::core::EffectRecord(
                                 "damage", nlohmann::json{{"amount", 1}, {"target", "enemy"}})
                                 .toJSON()})}}));
    editor.begin(card);
    EXPECT_TRUE(editor.validate().valid);

    // Continuous scopes use self/enemy/any with default "any".
    editor.setEffectTarget(0, "self");
    EXPECT_EQ(editor.card().effects[0].payload.at("target").get<std::string>(), "self");
    editor.setEffectTarget(0, "any");
    EXPECT_FALSE(editor.card().effects[0].payload.contains("target"));
    editor.setEffectTarget(0, "enemy");
    EXPECT_EQ(editor.card().effects[0].payload.at("target").get<std::string>(), "enemy");

    // Trigger payloads are never rewritten by amount/target/type helpers unless
    // converted explicitly.
    const std::string triggerJson = editor.card().effects[1].toJSON().dump();
    editor.setEffectTarget(1, "enemy");
    editor.setEffectAmount(1, 5);
    EXPECT_EQ(editor.card().effects[1].toJSON().dump(), triggerJson);
    EXPECT_TRUE(editor.validate().valid);

    editor.setEffectType(0, "damage");
    EXPECT_EQ(editor.card().effects[0].type, "damage");
    EXPECT_EQ(editor.card().effects[0].payload.at("amount").get<int>(), 1);
    EXPECT_FALSE(editor.card().effects[0].payload.contains("stat"));
    EXPECT_FALSE(editor.card().effects[0].payload.contains("target"));
    EXPECT_TRUE(editor.validate().valid);

    editor.setEffectType(0, "continuous");
    EXPECT_EQ(editor.card().effects[0].type, "continuous");
    EXPECT_EQ(editor.card().effects[0].payload.at("stat").get<std::string>(), "damage");
    EXPECT_EQ(editor.card().effects[0].payload.at("amount").get<int>(), 1);
    EXPECT_TRUE(editor.validate().valid);

    editor.setEffectType(1, "continuous");
    EXPECT_TRUE(editor.validate().valid);
    ASSERT_TRUE(editor.undo());
    EXPECT_EQ(editor.card().effects[1].toJSON().dump(), triggerJson);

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

TEST(CardEditor, SaveRejectsConcurrentUpdateWithVersionMismatch) {
    const auto root = makeProject("card-etag");
    const auto project = loadProject(root);

    voyabon::gui::CardEditor editor;
    editor.begin(project.cards[0]);
    editor.setName("Mine");

    // Another writer updates the card after the GUI loaded it.
    voyabon::api::Client client(root);
    auto current = client.getCard("spark");
    ASSERT_TRUE(current.has_value()) << current.error().firstMessage();
    auto external = current->card;
    external.name = "External";
    auto updated = client.updateCard(external, current->etag);
    ASSERT_TRUE(updated.has_value()) << updated.error().firstMessage();

    const auto errors = editor.save(root, project);
    EXPECT_TRUE(hasErrorCode(errors, "version-mismatch"));
    const auto after = voyabon::core::loadProject(root);
    ASSERT_TRUE(after.valid);
    EXPECT_EQ(after.project->cards[0].name, "External");

    // Re-begin from the current card and save succeeds with the fresh ETag.
    editor.begin(after.project->cards[0]);
    editor.setName("Mine");
    EXPECT_TRUE(editor.save(root, *after.project).empty());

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
    while (editor.undo())
        ++undone;
    EXPECT_EQ(undone, voyabon::gui::kMaxEditorHistory);

    fs::remove_all(root);
}

TEST(DeckEditor, AddIncrementEditAndDiscard) {
    const auto root = makeProject("deck-edit");
    const auto project = loadProject(root);

    voyabon::gui::DeckEditor editor;
    editor.begin(project.decks[0]);
    EXPECT_TRUE(editor.active());
    EXPECT_FALSE(editor.dirty());
    ASSERT_EQ(editor.deck().cards.size(), 1u);
    EXPECT_EQ(editor.deck().cards[0].quantity, 4u);

    editor.addCard("spark");
    ASSERT_EQ(editor.deck().cards.size(), 1u);
    EXPECT_EQ(editor.deck().cards[0].quantity, 5u);
    EXPECT_TRUE(editor.dirty());

    editor.setQuantity("spark", 7);
    EXPECT_EQ(editor.deck().cards[0].quantity, 7u);
    editor.setQuantityAt(0, 8);
    EXPECT_EQ(editor.deck().cards[0].quantity, 8u);

    editor.addCard("ghost");
    EXPECT_FALSE(editor.validate(project).valid);
    editor.removeCard("ghost");
    EXPECT_TRUE(editor.validate(project).valid);

    editor.discard();
    EXPECT_FALSE(editor.dirty());
    EXPECT_EQ(editor.deck().cards[0].quantity, 4u);

    fs::remove_all(root);
}

TEST(DeckEditor, SaveRejectsConcurrentUpdateWithVersionMismatch) {
    const auto root = makeProject("deck-etag");
    const auto project = loadProject(root);

    voyabon::gui::DeckEditor editor;
    editor.begin(project.decks[0]);
    editor.setQuantity("spark", 7);

    voyabon::api::Client client(root);
    auto current = client.getDeck("aggro");
    ASSERT_TRUE(current.has_value()) << current.error().firstMessage();
    auto external = current->deck;
    external.cards[0].quantity = 2;
    auto updated = client.updateDeck(external, current->etag);
    ASSERT_TRUE(updated.has_value()) << updated.error().firstMessage();

    const auto errors = editor.save(root, project);
    EXPECT_TRUE(hasErrorCode(errors, "version-mismatch"));
    auto after = voyabon::core::loadProject(root);
    ASSERT_TRUE(after.valid);
    EXPECT_EQ(after.project->decks[0].cards[0].quantity, 2u);

    editor.begin(after.project->decks[0]);
    editor.setQuantity("spark", 7);
    EXPECT_TRUE(editor.save(root, *after.project).empty());
    after = voyabon::core::loadProject(root);
    ASSERT_TRUE(after.valid);
    EXPECT_EQ(after.project->decks[0].cards[0].quantity, 7u);

    fs::remove_all(root);
}

TEST(DeckEditor, SaveWritesDeckAtomicallyAndReloads) {
    const auto root = makeProject("deck-save");
    writeFile(root / "cards" / "mend.json",
              R"({ "id": "mend", "name": "Mend", "cost": 1,
                   "effects": [ { "type": "heal", "payload": { "amount": 2 } } ] })");
    const auto project = loadProject(root);

    voyabon::gui::DeckEditor editor;
    editor.begin(project.decks[0]);
    editor.setQuantity("spark", 3);
    editor.addCard("mend");
    editor.setQuantity("mend", 2);

    const auto errors = editor.save(root, project);
    EXPECT_TRUE(errors.empty()) << (errors.empty() ? "" : errors.front().message);
    EXPECT_FALSE(editor.dirty());
    EXPECT_FALSE(fs::exists(root / "decks" / "aggro.json.tmp"));

    const auto reloaded = voyabon::core::loadProject(root);
    ASSERT_TRUE(reloaded.valid);
    ASSERT_EQ(reloaded.project->decks.size(), 1u);
    const auto& deck = reloaded.project->decks[0];
    ASSERT_EQ(deck.cards.size(), 2u);
    bool foundSpark = false;
    bool foundMend = false;
    for (const auto& entry : deck.cards) {
        if (entry.cardId == "spark") {
            foundSpark = true;
            EXPECT_EQ(entry.quantity, 3u);
        }
        if (entry.cardId == "mend") {
            foundMend = true;
            EXPECT_EQ(entry.quantity, 2u);
        }
    }
    EXPECT_TRUE(foundSpark);
    EXPECT_TRUE(foundMend);

    fs::remove_all(root);
}

TEST(DeckEditor, InvalidDeckDoesNotTouchTheFile) {
    const auto root = makeProject("deck-invalid");
    const auto project = loadProject(root);
    const auto before = readFile(root / "decks" / "aggro.json");

    voyabon::gui::DeckEditor editor;
    editor.begin(project.decks[0]);
    editor.removeCard("spark");
    const auto errors = editor.save(root, project);
    EXPECT_TRUE(hasErrorCode(errors, "missing-required-field"));
    EXPECT_EQ(readFile(root / "decks" / "aggro.json"), before);
    EXPECT_FALSE(fs::exists(root / "decks" / "aggro.json.tmp"));

    fs::remove_all(root);
}

TEST(DeckEditor, SaveFindsSourceByDeckIdNotFilename) {
    const auto root = makeProject("deck-rename");
    fs::rename(root / "decks" / "aggro.json", root / "decks" / "custom-name.json");
    const auto project = loadProject(root);

    voyabon::gui::DeckEditor editor;
    editor.begin(project.decks[0]);
    editor.setQuantity("spark", 6);
    const auto errors = editor.save(root, project);
    EXPECT_TRUE(errors.empty()) << (errors.empty() ? "" : errors.front().message);

    EXPECT_TRUE(fs::exists(root / "decks" / "custom-name.json"));
    EXPECT_FALSE(fs::exists(root / "decks" / "aggro.json"));
    const auto reloaded = voyabon::core::loadProject(root);
    ASSERT_TRUE(reloaded.valid);
    ASSERT_EQ(reloaded.project->decks.size(), 1u);
    EXPECT_EQ(reloaded.project->decks[0].cards[0].quantity, 6u);

    fs::remove_all(root);
}

TEST(CardEditor, EntityKindHealthAndZoneEffectsAreTypeAware) {
    const auto root = makeProject("zone-editor");
    const auto project = loadProject(root);
    voyabon::gui::CardEditor editor;
    editor.begin(project.cards[0]);

    editor.setKind("entity");
    EXPECT_EQ(editor.card().kind, "entity");
    EXPECT_EQ(editor.card().health, 1);
    EXPECT_TRUE(editor.validate().valid);
    editor.setHealth(3);
    EXPECT_EQ(editor.card().health, 3);
    EXPECT_TRUE(editor.validate().valid);

    editor.setEffectType(0, "destroy");
    EXPECT_EQ(editor.card().effects[0].type, "destroy");
    EXPECT_TRUE(editor.card().effects[0].payload.empty());
    EXPECT_TRUE(editor.validate().valid);
    editor.setEffectTarget(0, "self_entity");
    EXPECT_EQ(editor.card().effects[0].payload.at("target").get<std::string>(), "self_entity");
    EXPECT_TRUE(editor.validate().valid);

    editor.setEffectType(0, "damage");
    EXPECT_EQ(editor.card().effects[0].type, "damage");
    EXPECT_EQ(editor.card().effects[0].payload.at("amount").get<int>(), 1);
    editor.setEffectTarget(0, "enemy_entity");
    EXPECT_EQ(editor.card().effects[0].payload.at("target").get<std::string>(), "enemy_entity");
    EXPECT_TRUE(editor.validate().valid);

    editor.setEffectType(0, "discard");
    EXPECT_EQ(editor.card().effects[0].type, "discard");
    EXPECT_FALSE(editor.card().effects[0].payload.contains("target"));
    editor.setEffectTarget(0, "self");
    EXPECT_EQ(editor.card().effects[0].payload.at("target").get<std::string>(), "self");
    EXPECT_TRUE(editor.validate().valid);

    // Invalid drafts validate with structured errors and can be undone.
    editor.setKind("dragon");
    EXPECT_FALSE(editor.validate().valid);
    EXPECT_TRUE(hasErrorCode(editor.validate().errors, "invalid-kind"));
    ASSERT_TRUE(editor.undo());
    EXPECT_EQ(editor.card().kind, "entity");
    editor.setHealth(0);
    EXPECT_FALSE(editor.validate().valid);
    EXPECT_TRUE(hasErrorCode(editor.validate().errors, "invalid-health"));
    ASSERT_TRUE(editor.undo());
    EXPECT_EQ(editor.card().health, 3);

    fs::remove_all(root);
}

TEST(DeckEditor, PreservesSideboardAndValidatesSideboardReferences) {
    const auto root = makeProject("deck-sideboard");
    writeFile(root / "decks" / "aggro.json",
              R"({ "id": "aggro", "cards": [ { "card": "spark", "quantity": 4 } ],
                   "sideboard": [ { "card": "spark", "quantity": 2 } ] })");
    const auto project = loadProject(root);
    ASSERT_EQ(project.decks[0].sideboard.size(), 1u);

    voyabon::gui::DeckEditor editor;
    editor.begin(project.decks[0]);
    editor.setQuantity("spark", 3);
    const auto errors = editor.save(root, project);
    EXPECT_TRUE(errors.empty()) << (errors.empty() ? "" : errors.front().message);
    const auto reloaded = voyabon::core::loadProject(root);
    ASSERT_TRUE(reloaded.valid);
    ASSERT_EQ(reloaded.project->decks[0].sideboard.size(), 1u);
    EXPECT_EQ(reloaded.project->decks[0].sideboard[0].quantity, 2u);

    fs::remove_all(root);
}

TEST(CardEditor, DestroyExileIgnoreAmountAndInvalidSideboardsReportField) {
    const auto root = makeProject("zone-guards");
    const auto project = loadProject(root);
    voyabon::gui::CardEditor editor;
    editor.begin(project.cards[0]);
    editor.setEffectType(0, "destroy");
    editor.setEffectAmount(0, 5);
    EXPECT_TRUE(editor.card().effects[0].payload.empty());
    EXPECT_TRUE(editor.validate().valid);
    editor.setEffectType(0, "exile");
    editor.setEffectAmount(0, 5);
    EXPECT_TRUE(editor.card().effects[0].payload.empty());
    EXPECT_TRUE(editor.validate().valid);

    voyabon::gui::DeckEditor deckEditor;
    deckEditor.begin(project.decks[0]);
    deckEditor.addSideboardCard("ghost");
    auto validation = deckEditor.validate(project);
    EXPECT_FALSE(validation.valid);
    bool sawSideboardReference = false;
    for (const auto& error : validation.errors) {
        if (error.code == "unresolvable-reference" &&
            error.context.value("field", std::string()) == "sideboard") {
            sawSideboardReference = true;
        }
    }
    EXPECT_TRUE(sawSideboardReference);

    deckEditor.removeSideboardCard("ghost");
    deckEditor.addSideboardCard("spark");
    deckEditor.setSideboardQuantity("spark", 0);
    validation = deckEditor.validate(project);
    EXPECT_FALSE(validation.valid);
    bool sawSideboardRange = false;
    for (const auto& error : validation.errors) {
        if (error.code == "out-of-range" &&
            error.context.value("field", std::string()) == "sideboard") {
            sawSideboardRange = true;
        }
    }
    EXPECT_TRUE(sawSideboardRange);

    fs::remove_all(root);
}


TEST(CardEditor, AlternativeCostConditionAndKeywordEditing) {
    const auto root = makeProject("expressive-editor");
    const auto project = loadProject(root);
    voyabon::gui::CardEditor editor;
    editor.begin(project.cards[0]);

    editor.setKind("entity");
    editor.setHealth(4);
    editor.setAlternativeCost(nlohmann::json{{"type", "life"}, {"amount", 2}});
    EXPECT_EQ(editor.card().alternativeCost.at("type").get<std::string>(), "life");
    EXPECT_TRUE(editor.validate().valid);

    editor.setEffectType(0, "keyword");
    EXPECT_EQ(editor.card().effects[0].type, "keyword");
    EXPECT_EQ(editor.card().effects[0].payload.at("name").get<std::string>(), "lifesteal");
    editor.setEffectAmount(0, 5);  // guarded no-op for structured types
    EXPECT_FALSE(editor.card().effects[0].payload.contains("amount"));
    EXPECT_TRUE(editor.validate().valid);

    editor.setEffectType(0, "condition");
    EXPECT_EQ(editor.card().effects[0].type, "condition");
    EXPECT_EQ(editor.card().effects[0].payload.at("check").get<std::string>(),
              "self_hp_at_most");
    EXPECT_TRUE(editor.validate().valid);

    // Invalid alternative cost validates with a structured error and undo.
    editor.setAlternativeCost(nlohmann::json{{"type", "mana"}, {"amount", 1}});
    EXPECT_FALSE(editor.validate().valid);
    EXPECT_TRUE(hasErrorCode(editor.validate().errors, "invalid-alternative-cost"));
    ASSERT_TRUE(editor.undo());
    EXPECT_EQ(editor.card().alternativeCost.at("type").get<std::string>(), "life");

    editor.setAlternativeCost(nlohmann::json::object());
    EXPECT_TRUE(editor.card().alternativeCost.empty());
    EXPECT_TRUE(editor.validate().valid);

    fs::remove_all(root);
}

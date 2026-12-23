// voyabon-gui - headless template editor + card composer tests (EV-63).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "template_editor.hpp"
#include "voyabon/gui/card_composer.hpp"
#include "voyabon/api.hpp"

namespace {

namespace fs = std::filesystem;

static int testCounter = 0;

fs::path uniqueRootDir(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-template-editor-" + std::to_string(++testCounter) + "-" + tag);
}

void writeFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

fs::path makeProject(const std::string& tag) {
    const auto root = uniqueRootDir(tag);
    fs::create_directories(root / "cards");
    fs::create_directories(root / "decks");
    writeFile(root / "project.json", R"({ "name": "TemplateEditorTest", "version": "0.1.0" })");
    writeFile(root / "match_config.json", R"({ "players": 2, "max_ticks": 64 })");
    writeFile(root / "cards" / "spark.json",
              R"({ "id": "spark", "name": "Spark", "cost": 1,
                   "effects": [ { "type": "damage", "payload": { "amount": 2 } } ] })");
    writeFile(root / "decks" / "aggro.json",
              R"({ "id": "aggro", "cards": [ { "card": "spark", "quantity": 4 } ] })");
    return root;
}

voyabon::api::CardTemplate minimalTemplate() {
    voyabon::api::CardTemplate cardTemplate;
    cardTemplate.id = "standard";
    cardTemplate.name = "Standard";
    cardTemplate.canvasWidth = 400;
    cardTemplate.canvasHeight = 560;

    voyabon::api::TemplateLayer art;
    art.id = "art";
    art.kind = voyabon::api::TemplateLayerKind::Art;
    art.rect = {16, 16, 368, 240};
    cardTemplate.layers.push_back(art);

    voyabon::api::TemplateLayer title;
    title.id = "title";
    title.kind = voyabon::api::TemplateLayerKind::Title;
    title.rect = {24, 280, 352, 40};
    title.fontSize = 28;
    title.color = "#ffffff";
    cardTemplate.layers.push_back(title);
    return cardTemplate;
}

}  // namespace

TEST(CardComposer, ComposesCardLayersAndDiagnostics) {
    auto cardTemplate = minimalTemplate();

    voyabon::api::TemplateLayer cost;
    cost.id = "cost";
    cost.kind = voyabon::api::TemplateLayerKind::Cost;
    cost.rect = {330, 16, 48, 48};
    cost.background = "#2255cc";
    cost.align = "center";
    cost.fontSize = 24;
    cardTemplate.layers.push_back(cost);

    voyabon::api::TemplateLayer effects;
    effects.id = "effects";
    effects.kind = voyabon::api::TemplateLayerKind::Effects;
    effects.rect = {24, 330, 352, 160};
    effects.fontSize = 18;
    effects.maxLines = 1;
    cardTemplate.layers.push_back(effects);

    voyabon::api::TemplateLayer footer;
    footer.id = "footer";
    footer.kind = voyabon::api::TemplateLayerKind::Footer;
    footer.rect = {24, 520, 352, 20};
    footer.text = "{name} / {id} / {cost}";
    footer.align = "center";
    cardTemplate.layers.push_back(footer);

    voyabon::core::CardDefinition card(
        "spark", "Spark", 3,
        {voyabon::core::EffectRecord("damage", nlohmann::json{{"amount", 2}})});
    card.visual.artAssetId = "spark-art";

    const auto resolve = [](const std::string& id) -> std::string {
        if (id == "spark-art") return "/tmp/spark-art.png";
        return {};
    };
    const auto plan = voyabon::gui::composeCard(cardTemplate, card, resolve);
    EXPECT_EQ(plan.width, 400);
    EXPECT_EQ(plan.height, 560);
    ASSERT_EQ(plan.primitives.size(), 5u);
    EXPECT_EQ(plan.primitives[0].kind, voyabon::gui::CardPrimitiveKind::Image);
    EXPECT_EQ(plan.primitives[0].assetPath, "/tmp/spark-art.png");
    EXPECT_EQ(plan.primitives[1].text, "Spark");
    EXPECT_EQ(plan.primitives[2].text, "3");
    EXPECT_EQ(plan.primitives[3].text, "- 2 damage -> enemy");
    EXPECT_EQ(plan.primitives[4].text, "Spark / spark / 3");
    EXPECT_TRUE(plan.ok()) << (plan.diagnostics.empty() ? "" : plan.diagnostics[0]);

    card.visual.artAssetId.clear();
    const auto missing = voyabon::gui::composeCard(cardTemplate, card, resolve);
    ASSERT_FALSE(missing.ok());
    EXPECT_NE(missing.diagnostics[0].find("missing-art"), std::string::npos);

    voyabon::core::CardDefinition longCard(
        "long", "Long", 1,
        {voyabon::core::EffectRecord("damage", nlohmann::json{{"amount", 1}}),
         voyabon::core::EffectRecord("heal", nlohmann::json{{"amount", 1}})});
    longCard.visual.artAssetId = "spark-art";
    const auto overflow = voyabon::gui::composeCard(cardTemplate, longCard, resolve);
    bool hasOverflow = false;
    for (const auto& diagnostic : overflow.diagnostics) {
        if (diagnostic.find("text-overflow") != std::string::npos) hasOverflow = true;
    }
    EXPECT_TRUE(hasOverflow);
}

TEST(CardComposer, EffectLinesCoverTimingTriggerAndContinuous) {
    voyabon::core::CardDefinition card("reactive", "Reactive", 2);
    card.timing = "instant";
    card.effects.push_back(voyabon::core::EffectRecord(
        "trigger",
        nlohmann::json{
            {"when", "turn_start"},
            {"subject", "enemy"},
            {"effects",
             nlohmann::json::array(
                 {voyabon::core::EffectRecord(
                      "damage", nlohmann::json{{"amount", 2}, {"target", "enemy"}})
                      .toJSON(),
                  voyabon::core::EffectRecord(
                      "draw", nlohmann::json{{"amount", 1}, {"target", "enemy"}})
                      .toJSON()})}}));
    card.effects.push_back(voyabon::core::EffectRecord(
        "continuous", nlohmann::json{{"stat", "heal"}, {"amount", -2}, {"target", "self"}}));
    card.effects.push_back(voyabon::core::EffectRecord(
        "damage", nlohmann::json{{"amount", 3}, {"target", "enemy"}}));

    const auto lines = voyabon::gui::effectLines(card);
    ASSERT_EQ(lines.size(), 4u);
    EXPECT_EQ(lines[0], "- instant");
    EXPECT_EQ(lines[1],
              "- trigger turn_start (enemy): 2 damage -> enemy + draw 1 -> enemy");
    EXPECT_EQ(lines[2], "- continuous heal -2 -> self");
    EXPECT_EQ(lines[3], "- 3 damage -> enemy");

    // Default sorcery timing stays implicit and nested target defaults are used.
    voyabon::core::CardDefinition plain(
        "plain", "Plain", 1,
        {voyabon::core::EffectRecord(
            "trigger",
            nlohmann::json{{"when", "turn_start"},
                           {"effects",
                            nlohmann::json::array(
                                {voyabon::core::EffectRecord(
                                     "heal", nlohmann::json{{"amount", 1}})
                                     .toJSON()})}})});
    const auto plainLines = voyabon::gui::effectLines(plain);
    ASSERT_EQ(plainLines.size(), 1u);
    EXPECT_EQ(plainLines[0], "- trigger turn_start: 1 heal -> self");
}

TEST(CardComposer, ResolvesAnchoredLayerRects) {
    auto cardTemplate = minimalTemplate();
    voyabon::api::TemplateLayer cost;
    cost.id = "cost";
    cost.kind = voyabon::api::TemplateLayerKind::Cost;
    cost.rect = {400, 560, 54, 54};
    cost.anchor = "bottom-right";
    cost.background = "#2255cc";
    cardTemplate.layers.push_back(cost);

    voyabon::core::CardDefinition card("spark", "Spark", 2);
    card.visual.artAssetId = "art";
    const auto resolve = [](const std::string& id) -> std::string {
        return id.empty() ? std::string{} : "/tmp/" + id + ".png";
    };
    const auto plan = voyabon::gui::composeCard(cardTemplate, card, resolve);
    ASSERT_EQ(plan.primitives.size(), 3u);
    EXPECT_EQ(plan.primitives[2].x, 346);
    EXPECT_EQ(plan.primitives[2].y, 506);
}

TEST(CardComposer, AppliesPerCardOverridesAndParsesColors) {
    auto cardTemplate = minimalTemplate();
    voyabon::core::CardDefinition card("spark", "Spark", 1);
    card.visual.artAssetId = "art";
    card.visual.overrides = nlohmann::json{
        {"title",
         {{"text", "Override Title"},
          {"color", "#ff0000"},
          {"font", "title-font"},
          {"font_size", 36},
          {"align", "right"},
          {"corner_radius", 9}}},
        {"art", {{"asset", "alternate-art"}, {"fit", "contain"}, {"corner_radius", 3}}}};

    const auto resolve = [](const std::string& id) -> std::string {
        return id.empty() ? std::string{} : "/tmp/" + id;
    };
    const auto plan = voyabon::gui::composeCard(cardTemplate, card, resolve);
    ASSERT_GE(plan.primitives.size(), 2u);
    EXPECT_EQ(plan.primitives[0].assetId, "alternate-art");
    EXPECT_EQ(plan.primitives[0].fit, "contain");
    EXPECT_EQ(plan.primitives[0].cornerRadius, 3);
    EXPECT_EQ(plan.primitives[1].text, "Override Title");
    EXPECT_EQ(plan.primitives[1].color.r, 255);
    EXPECT_EQ(plan.primitives[1].color.g, 0);
    EXPECT_EQ(plan.primitives[1].color.b, 0);
    EXPECT_EQ(plan.primitives[1].fontAssetId, "title-font");
    EXPECT_EQ(plan.primitives[1].fontAssetPath, "/tmp/title-font");
    EXPECT_EQ(plan.primitives[1].fontSize, 36);
    EXPECT_EQ(plan.primitives[1].align, "right");
    EXPECT_EQ(plan.primitives[1].cornerRadius, 9);

    const auto color = voyabon::gui::parseColor("#11223344");
    EXPECT_EQ(color.r, 0x11);
    EXPECT_EQ(color.g, 0x22);
    EXPECT_EQ(color.b, 0x33);
    EXPECT_EQ(color.a, 0x44);
}

TEST(TemplateEditor, EditSaveAndNewTemplate) {
    const auto root = makeProject("save");
    voyabon::api::Client client(root);
    auto created = client.createTemplate(minimalTemplate());
    ASSERT_TRUE(created.has_value()) << created.error().firstMessage();

    voyabon::gui::TemplateEditor editor;
    editor.begin(*created);
    EXPECT_TRUE(editor.active());
    EXPECT_FALSE(editor.dirty());

    editor.setName("Standard Prime");
    EXPECT_TRUE(editor.dirty());
    auto errors = editor.save(root);
    EXPECT_TRUE(errors.empty()) << errors.front().message;
    EXPECT_FALSE(editor.dirty());
    EXPECT_EQ(editor.cardTemplate().name, "Standard Prime");
    EXPECT_FALSE(editor.etag().empty());

    auto fetched = client.getTemplate("standard");
    ASSERT_TRUE(fetched.has_value()) << fetched.error().firstMessage();
    EXPECT_EQ(fetched->cardTemplate.name, "Standard Prime");

    editor.beginNew("new-template", "New Template");
    EXPECT_TRUE(editor.isNew());
    EXPECT_TRUE(editor.dirty());
    EXPECT_TRUE(editor.validate().empty());
    errors = editor.save(root);
    EXPECT_TRUE(errors.empty()) << (errors.empty() ? "" : errors.front().message);
    EXPECT_FALSE(editor.isNew());
    EXPECT_TRUE(fs::exists(root / "templates" / "new-template.json"));

    editor.setName("Changed");
    EXPECT_TRUE(editor.dirty());
    editor.discard();
    EXPECT_FALSE(editor.dirty());
    EXPECT_EQ(editor.cardTemplate().name, "New Template");

    fs::remove_all(root);
}

TEST(TemplateEditor, RejectsInvalidLayerAndCanvas) {
    const auto root = makeProject("invalid");
    voyabon::gui::TemplateEditor editor;
    editor.beginNew("bad", "Bad");
    editor.setCanvas(10, 10);
    auto errors = editor.validate();
    ASSERT_FALSE(errors.empty());
    EXPECT_EQ(errors.front().code, "out-of-range");

    editor.setCanvas(400, 560);
    editor.setLayerRect(0, {390, 0, 100, 100});
    errors = editor.validate();
    ASSERT_FALSE(errors.empty());
    EXPECT_EQ(errors.front().code, "out-of-range");

    editor.setLayerRect(0, {16, 16, 100, 100});
    editor.setLayerId(1, "ART");
    errors = editor.validate();
    ASSERT_FALSE(errors.empty());
    EXPECT_EQ(errors.front().code, "invalid-id");

    fs::remove_all(root);
}

TEST(CardComposer, EffectLinesCoverEntitiesAndZoneEffects) {
    voyabon::core::CardDefinition sentinel("sentinel", "Sentinel", 2);
    sentinel.kind = "entity";
    sentinel.health = 3;
    sentinel.timing = "instant";
    sentinel.effects.push_back(voyabon::core::EffectRecord(
        "destroy", nlohmann::json::object()));
    sentinel.effects.push_back(voyabon::core::EffectRecord(
        "discard", nlohmann::json{{"amount", 1}}));
    sentinel.effects.push_back(voyabon::core::EffectRecord(
        "exile", nlohmann::json{{"target", "self_entity"}}));
    sentinel.effects.push_back(voyabon::core::EffectRecord(
        "damage", nlohmann::json{{"amount", 2}, {"target", "enemy_entity"}}));
    sentinel.effects.push_back(voyabon::core::EffectRecord(
        "heal", nlohmann::json{{"amount", 1}, {"target", "self_entity"}}));

    const auto lines = voyabon::gui::effectLines(sentinel);
    ASSERT_EQ(lines.size(), 7u);
    EXPECT_EQ(lines[0], "- entity hp 3");
    EXPECT_EQ(lines[1], "- instant");
    EXPECT_EQ(lines[2], "- destroy -> enemy_entity");
    EXPECT_EQ(lines[3], "- discard 1");
    EXPECT_EQ(lines[4], "- exile -> self_entity");
    EXPECT_EQ(lines[5], "- 2 damage -> enemy_entity");
    EXPECT_EQ(lines[6], "- 1 heal -> self_entity");
    for (const auto& line : lines) {
        EXPECT_EQ(line.find("discard 1 -> self"), std::string::npos);
    }
}


TEST(CardComposer, EffectLinesCoverConditionsKeywordsAndAlternativeCost) {
    voyabon::core::CardDefinition card("guard", "Guard", 3);
    card.kind = "entity";
    card.health = 4;
    card.alternativeCost = nlohmann::json{{"type", "life"}, {"amount", 2}};
    card.effects.push_back(voyabon::core::EffectRecord(
        "keyword", nlohmann::json{{"name", "ward"}, {"amount", 1}}));
    card.effects.push_back(voyabon::core::EffectRecord(
        "keyword", nlohmann::json{{"name", "hexproof"}}));
    card.effects.push_back(voyabon::core::EffectRecord(
        "condition", nlohmann::json{
                         {"check", "enemy_hp_at_most"},
                         {"value", 8},
                         {"effects",
                          nlohmann::json::array(
                              {voyabon::core::EffectRecord(
                                   "damage",
                                   nlohmann::json{{"amount", 2}, {"target", "enemy"}})
                                   .toJSON()})}}));

    const auto lines = voyabon::gui::effectLines(card);
    ASSERT_EQ(lines.size(), 5u);
    EXPECT_EQ(lines[0], "- entity hp 4");
    EXPECT_EQ(lines[1], "- alt cost: life 2");
    EXPECT_EQ(lines[2], "- ward 1");
    EXPECT_EQ(lines[3], "- hexproof");
    EXPECT_EQ(lines[4], "- if enemy_hp_at_most 8: 2 damage -> enemy");
}

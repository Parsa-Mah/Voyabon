// voyabon-api - card visual template tests (EV-63).
#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "stb_image_write.h"
#include "voyabon/api.hpp"

namespace {

namespace fs = std::filesystem;

static int testCounter = 0;

fs::path uniqueRootDir(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-template-test-" + std::to_string(++testCounter) + "-" + tag);
}

void writeFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

bool writePng(const fs::path& path, int width, int height) {
    fs::create_directories(path.parent_path());
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4, 0xC0);
    for (std::size_t i = 3; i < pixels.size(); i += 4)
        pixels[i] = 0xFF;
    return stbi_write_png(path.string().c_str(), width, height, 4, pixels.data(), width * 4) != 0;
}

fs::path makeProject(const std::string& tag) {
    const auto root = uniqueRootDir(tag);
    fs::create_directories(root / "cards");
    fs::create_directories(root / "decks");
    writeFile(root / "project.json", R"({ "name": "TemplateTest", "version": "0.1.0" })");
    writeFile(root / "match_config.json", R"({ "players": 2, "max_ticks": 64 })");
    writeFile(root / "cards" / "spark.json",
              R"({ "id": "spark", "name": "Spark", "cost": 1,
                   "effects": [ { "type": "damage", "payload": { "amount": 2 } } ] })");
    writeFile(root / "decks" / "aggro.json",
              R"({ "id": "aggro", "cards": [ { "card": "spark", "quantity": 4 } ] })");
    return root;
}

voyabon::api::CardTemplate makeTemplate(const std::string& frameAsset,
                                        const std::string& fontAsset) {
    voyabon::api::CardTemplate cardTemplate;
    cardTemplate.id = "standard";
    cardTemplate.name = "Standard Card";
    cardTemplate.canvasWidth = 400;
    cardTemplate.canvasHeight = 560;
    cardTemplate.background = "#10151c";

    voyabon::api::TemplateLayer art;
    art.id = "art";
    art.kind = voyabon::api::TemplateLayerKind::Art;
    art.rect = {16, 48, 368, 240};
    art.cornerRadius = 12;
    cardTemplate.layers.push_back(art);

    if (!frameAsset.empty()) {
        voyabon::api::TemplateLayer frame;
        frame.id = "frame";
        frame.kind = voyabon::api::TemplateLayerKind::Frame;
        frame.rect = {0, 0, 400, 560};
        frame.assetId = frameAsset;
        frame.nineSlice = {12, 12, 12, 12};
        cardTemplate.layers.push_back(frame);
    }

    voyabon::api::TemplateLayer title;
    title.id = "title";
    title.kind = voyabon::api::TemplateLayerKind::Title;
    title.rect = {24, 304, 352, 38};
    title.fontAssetId = fontAsset;
    title.fontSize = 28;
    title.color = "#f2f5f8";
    cardTemplate.layers.push_back(title);

    voyabon::api::TemplateLayer cost;
    cost.id = "cost";
    cost.kind = voyabon::api::TemplateLayerKind::Cost;
    cost.rect = {326, 12, 54, 54};
    cost.background = "#2c5bd8";
    cost.cornerRadius = 27;
    cost.fontAssetId = fontAsset;
    cost.fontSize = 26;
    cost.align = "center";
    cardTemplate.layers.push_back(cost);

    voyabon::api::TemplateLayer effects;
    effects.id = "effects";
    effects.kind = voyabon::api::TemplateLayerKind::Effects;
    effects.rect = {24, 356, 352, 150};
    effects.fontAssetId = fontAsset;
    effects.fontSize = 18;
    effects.color = "#cfd6df";
    effects.maxLines = 6;
    cardTemplate.layers.push_back(effects);

    voyabon::api::TemplateLayer footer;
    footer.id = "footer";
    footer.kind = voyabon::api::TemplateLayerKind::Footer;
    footer.rect = {24, 520, 352, 20};
    footer.fontAssetId = fontAsset;
    footer.fontSize = 13;
    footer.text = "VOYABON";
    footer.align = "center";
    cardTemplate.layers.push_back(footer);
    return cardTemplate;
}

}  // namespace

TEST(CardTemplate, CreateListGetUpdateDelete) {
    const auto root = makeProject("crud");
    voyabon::api::Client client(root);

    const auto frame = root / "incoming" / "frame.png";
    const auto font = root / "incoming" / "title.ttf";
    ASSERT_TRUE(writePng(frame, 64, 64));
    writeFile(font, std::string("\x00\x01\x00\x00", 4) + std::string(16, '\0'));

    auto frameAsset = client.importAsset(frame);
    ASSERT_TRUE(frameAsset.has_value()) << frameAsset.error().firstMessage();
    auto fontAsset = client.importAsset(font);
    ASSERT_TRUE(fontAsset.has_value()) << fontAsset.error().firstMessage();

    auto created = client.createTemplate(makeTemplate(frameAsset->asset.id, fontAsset->asset.id));
    ASSERT_TRUE(created.has_value()) << created.error().firstMessage();
    EXPECT_EQ(created->cardTemplate.id, "standard");
    EXPECT_TRUE(fs::exists(created->file));

    auto listed = client.listTemplates();
    ASSERT_TRUE(listed.has_value()) << listed.error().firstMessage();
    ASSERT_EQ(listed->size(), 1u);
    EXPECT_EQ((*listed)[0].etag, created->etag);

    auto fetched = client.getTemplate("standard");
    ASSERT_TRUE(fetched.has_value()) << fetched.error().firstMessage();

    voyabon::api::CardTemplate changed = fetched->cardTemplate;
    changed.name = "Standard Prime";
    changed.layers[1].cornerRadius = 20;
    auto updated = client.updateTemplate(changed, fetched->etag);
    ASSERT_TRUE(updated.has_value()) << updated.error().firstMessage();
    EXPECT_EQ(updated->cardTemplate.name, "Standard Prime");
    EXPECT_NE(updated->etag, fetched->etag);

    auto stale = client.updateTemplate(changed, fetched->etag);
    ASSERT_FALSE(stale.has_value());
    EXPECT_EQ(stale.error().first()->code, "version-mismatch");

    auto deleted = client.deleteTemplate("standard", false, updated->etag);
    ASSERT_TRUE(deleted.has_value()) << deleted.error().firstMessage();
    EXPECT_TRUE(client.listTemplates()->empty());

    fs::remove_all(root);
}

TEST(CardTemplate, ValidatesShapeAndAssetReferences) {
    const auto root = makeProject("validate");
    voyabon::api::Client client(root);

    const auto frame = root / "incoming" / "frame.png";
    ASSERT_TRUE(writePng(frame, 64, 64));
    auto frameAsset = client.importAsset(frame);
    ASSERT_TRUE(frameAsset.has_value()) << frameAsset.error().firstMessage();

    auto valid = makeTemplate(frameAsset->asset.id, "");
    auto created = client.createTemplate(valid);
    ASSERT_TRUE(created.has_value()) << created.error().firstMessage();

    voyabon::api::CardTemplate missingAsset = valid;
    missingAsset.id = "missing-asset";
    missingAsset.layers[1].assetId = "does-not-exist";
    auto missing = client.createTemplate(missingAsset);
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().first()->code, "unresolvable-reference");

    voyabon::api::CardTemplate wrongKind = valid;
    wrongKind.id = "wrong-kind";
    wrongKind.layers[1].assetId = frameAsset->asset.id;
    wrongKind.layers[2].fontAssetId = frameAsset->asset.id;
    auto kind = client.createTemplate(wrongKind);
    ASSERT_FALSE(kind.has_value());
    EXPECT_EQ(kind.error().first()->code, "asset-kind-mismatch");

    voyabon::api::CardTemplate outside = valid;
    outside.id = "outside";
    outside.layers[0].rect = {390, 0, 100, 100};
    auto outOfRange = client.createTemplate(outside);
    ASSERT_FALSE(outOfRange.has_value());
    EXPECT_EQ(outOfRange.error().first()->code, "out-of-range");

    voyabon::api::CardTemplate duplicate = valid;
    duplicate.id = "duplicate-kind";
    voyabon::api::TemplateLayer secondTitle = duplicate.layers[2];
    secondTitle.id = "title-2";
    duplicate.layers.push_back(secondTitle);
    auto duplicateKind = client.createTemplate(duplicate);
    ASSERT_FALSE(duplicateKind.has_value());
    EXPECT_EQ(duplicateKind.error().first()->code, "duplicate-kind");

    voyabon::api::CardTemplate noLayers = valid;
    noLayers.id = "no-layers";
    noLayers.layers.clear();
    auto empty = client.createTemplate(noLayers);
    ASSERT_FALSE(empty.has_value());
    EXPECT_EQ(empty.error().first()->code, "missing-required-field");

    fs::remove_all(root);
}

TEST(CardTemplate, CardReferencesGuardDeletion) {
    const auto root = makeProject("references");
    voyabon::api::Client client(root);
    auto created = client.createTemplate(makeTemplate("", ""));
    ASSERT_TRUE(created.has_value()) << created.error().firstMessage();

    auto card = client.getCard("spark");
    ASSERT_TRUE(card.has_value()) << card.error().firstMessage();
    auto edited = card->card;
    edited.visual.templateId = "standard";
    auto updated = client.updateCard(edited, card->etag);
    ASSERT_TRUE(updated.has_value()) << updated.error().firstMessage();

    auto references = client.templateReferences("standard");
    ASSERT_TRUE(references.has_value()) << references.error().firstMessage();
    ASSERT_EQ(references->size(), 1u);
    EXPECT_EQ((*references)[0].id, "spark");
    EXPECT_EQ((*references)[0].field, "visual.template");

    auto refused = client.deleteTemplate("standard");
    ASSERT_FALSE(refused.has_value());
    EXPECT_EQ(refused.error().first()->code, "template-in-use");

    auto forced = client.deleteTemplate("standard", true);
    ASSERT_TRUE(forced.has_value()) << forced.error().firstMessage();
    EXPECT_TRUE(client.listTemplates()->empty());

    fs::remove_all(root);
}

TEST(CardTemplate, ResolvesAnchoredLayerRects) {
    const auto root = makeProject("anchors");
    voyabon::api::Client client(root);
    auto cardTemplate = makeTemplate("", "");
    for (auto& layer : cardTemplate.layers) {
        if (layer.kind == voyabon::api::TemplateLayerKind::Cost) {
            layer.rect = {400, 560, 54, 54};
            layer.anchor = "bottom-right";
        }
    }

    auto created = client.createTemplate(cardTemplate);
    ASSERT_TRUE(created.has_value()) << created.error().firstMessage();
    const voyabon::api::TemplateLayer* stored = nullptr;
    for (const auto& layer : created->cardTemplate.layers) {
        if (layer.kind == voyabon::api::TemplateLayerKind::Cost) stored = &layer;
    }
    ASSERT_NE(stored, nullptr);
    EXPECT_EQ(stored->anchor, "bottom-right");
    const auto resolved = voyabon::api::resolveLayerRect(*stored, 400, 560);
    EXPECT_EQ(resolved.x, 346);
    EXPECT_EQ(resolved.y, 506);

    auto invalid = cardTemplate;
    invalid.id = "invalid-anchor";
    for (auto& layer : invalid.layers) {
        if (layer.kind == voyabon::api::TemplateLayerKind::Cost) layer.anchor = "diagonal";
    }
    auto rejected = client.createTemplate(invalid);
    ASSERT_FALSE(rejected.has_value());
    EXPECT_EQ(rejected.error().first()->code, "invalid-type");

    fs::remove_all(root);
}

TEST(CardTemplate, SchemaExportsTemplateDefinition) {
    voyabon::api::Client client(".");
    auto schema = client.schema("template");
    ASSERT_TRUE(schema.has_value());
    EXPECT_EQ((*schema)["title"], "Voyabon card visual template");

    auto bundle = client.schema("all");
    ASSERT_TRUE(bundle.has_value());
    EXPECT_TRUE((*bundle)["$defs"].contains("card_template"));

    auto manifest = voyabon::api::Client::describe();
    bool hasCreate = false;
    for (const auto& method : manifest["methods"]) {
        if (method["name"] == "template.create") hasCreate = true;
    }
    EXPECT_TRUE(hasCreate);
}

// voyabon-gui - headless asset browser model tests (EV-62).
#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "asset_browser.hpp"
#include "stb_image_write.h"
#include "voyabon/api.hpp"

namespace {

namespace fs = std::filesystem;

static int testCounter = 0;

fs::path uniqueRootDir(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-asset-browser-" + std::to_string(++testCounter) + "-" + tag);
}

void writeFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

bool writePng(const fs::path& path, int width, int height, std::uint8_t seed) {
    fs::create_directories(path.parent_path());
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4, 0);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t index = (static_cast<std::size_t>(y) * width + x) * 4;
            pixels[index + 0] = static_cast<unsigned char>(seed + x * 8);
            pixels[index + 1] = static_cast<unsigned char>(seed + y * 8);
            pixels[index + 2] = 0x50;
            pixels[index + 3] = 0xFF;
        }
    }
    return stbi_write_png(path.string().c_str(), width, height, 4, pixels.data(), width * 4) != 0;
}

fs::path makeProject(const std::string& tag) {
    const auto root = uniqueRootDir(tag);
    fs::create_directories(root / "cards");
    fs::create_directories(root / "decks");
    writeFile(root / "project.json", R"({ "name": "BrowserTest", "version": "0.1.0" })");
    writeFile(root / "match_config.json", R"({ "players": 2, "max_ticks": 64 })");
    writeFile(root / "cards" / "spark.json",
              R"({ "id": "spark", "name": "Spark", "cost": 1,
                   "effects": [ { "type": "damage", "payload": { "amount": 2 } } ] })");
    writeFile(root / "decks" / "aggro.json",
              R"({ "id": "aggro", "cards": [ { "card": "spark", "quantity": 4 } ] })");
    return root;
}

}  // namespace

TEST(AssetBrowser, RefreshListsAssetsAndFilters) {
    const auto root = makeProject("refresh");
    const auto fire = root / "incoming" / "fire.png";
    const auto shield = root / "incoming" / "shield.png";
    ASSERT_TRUE(writePng(fire, 4, 4, 1));
    ASSERT_TRUE(writePng(shield, 4, 4, 2));

    voyabon::api::Client client(root);
    voyabon::api::AssetImportOptions fireOptions;
    fireOptions.tags = {"fire", "spell"};
    auto importedFire = client.importAsset(fire, fireOptions);
    ASSERT_TRUE(importedFire.has_value()) << importedFire.error().firstMessage();
    voyabon::api::AssetImportOptions shieldOptions;
    shieldOptions.tags = {"ui"};
    auto importedShield = client.importAsset(shield, shieldOptions);
    ASSERT_TRUE(importedShield.has_value()) << importedShield.error().firstMessage();

    voyabon::gui::AssetBrowser browser;
    ASSERT_TRUE(browser.refresh(root)) << browser.error();
    EXPECT_EQ(browser.assets().size(), 2u);
    ASSERT_EQ(browser.filtered().size(), 2u);

    browser.filter() = "fire";
    ASSERT_EQ(browser.filtered().size(), 1u);
    EXPECT_EQ(browser.filtered()[0]->asset.id, importedFire->asset.id);

    browser.filter() = "spell";
    ASSERT_EQ(browser.filtered().size(), 1u);
    browser.filter() = "ui";
    ASSERT_EQ(browser.filtered().size(), 1u);
    EXPECT_EQ(browser.filtered()[0]->asset.id, importedShield->asset.id);

    browser.filter().clear();
    ASSERT_TRUE(browser.select(importedFire->asset.id));
    EXPECT_EQ(browser.selectedId(), importedFire->asset.id);
    ASSERT_NE(browser.selected(), nullptr);
    EXPECT_FALSE(browser.metadataDirty());
    EXPECT_EQ(browser.draft().tags, "fire, spell");

    fs::remove_all(root);
}

TEST(AssetBrowser, SaveMetadataUpdatesCatalog) {
    const auto root = makeProject("save");
    const auto source = root / "incoming" / "art.png";
    ASSERT_TRUE(writePng(source, 4, 4, 3));

    voyabon::api::Client client(root);
    auto imported = client.importAsset(source);
    ASSERT_TRUE(imported.has_value()) << imported.error().firstMessage();

    voyabon::gui::AssetBrowser browser;
    ASSERT_TRUE(browser.refresh(root)) << browser.error();
    ASSERT_TRUE(browser.select(imported->asset.id));
    browser.draft().tags = "z, \vtrimmed\f, a, z";
    browser.draft().license = "CC-BY-4.0";
    browser.draft().source = "incoming/art.png";
    EXPECT_TRUE(browser.metadataDirty());

    std::string message;
    ASSERT_TRUE(browser.saveMetadata(message)) << message;
    EXPECT_FALSE(browser.metadataDirty());
    ASSERT_NE(browser.selected(), nullptr);
    EXPECT_EQ(browser.selected()->asset.tags,
              (std::vector<std::string>{"a", "trimmed", "z"}));
    EXPECT_EQ(browser.selected()->asset.license, "CC-BY-4.0");
    EXPECT_EQ(browser.selected()->asset.source, "incoming/art.png");

    browser.discardMetadata();
    EXPECT_FALSE(browser.metadataDirty());

    fs::remove_all(root);
}

TEST(AssetBrowser, ImportAndThumbnailThroughBrowser) {
    const auto root = makeProject("import");
    const auto source = root / "incoming" / "wide art.png";
    ASSERT_TRUE(writePng(source, 32, 16, 4));

    voyabon::gui::AssetBrowser browser;
    ASSERT_TRUE(browser.refresh(root)) << browser.error();
    EXPECT_TRUE(browser.assets().empty());

    browser.importForm().source = source.string();
    browser.importForm().id = "wide-art";
    browser.importForm().tags = "card, art";
    browser.importForm().license = "CC0-1.0";
    std::string message;
    ASSERT_TRUE(browser.importAsset(message)) << message;
    EXPECT_EQ(browser.assets().size(), 1u);
    ASSERT_NE(browser.selected(), nullptr);
    EXPECT_EQ(browser.selected()->asset.id, "wide-art");
    EXPECT_TRUE(browser.importForm().source.empty());

    std::string thumbnailError;
    const auto* thumbnail = browser.thumbnail("wide-art", 32, thumbnailError);
    ASSERT_NE(thumbnail, nullptr) << thumbnailError;
    EXPECT_TRUE(fs::exists(thumbnail->file));
    const auto* again = browser.thumbnail("wide-art", 32, thumbnailError);
    EXPECT_EQ(again, thumbnail);

    fs::remove_all(root);
}

TEST(AssetBrowser, DeleteRefusesReferencesUnlessForced) {
    const auto root = makeProject("references");
    const auto source = root / "incoming" / "spark-art.png";
    ASSERT_TRUE(writePng(source, 8, 8, 5));

    voyabon::api::Client client(root);
    auto imported = client.importAsset(source);
    ASSERT_TRUE(imported.has_value()) << imported.error().firstMessage();
    auto card = client.getCard("spark");
    ASSERT_TRUE(card.has_value()) << card.error().firstMessage();
    auto edited = card->card;
    edited.visual.artAssetId = imported->asset.id;
    edited.visual.overrides = nlohmann::json{{"title", {{"asset", imported->asset.id}}}};
    ASSERT_TRUE(client.updateCard(edited, card->etag).has_value());

    voyabon::gui::AssetBrowser browser;
    ASSERT_TRUE(browser.refresh(root)) << browser.error();
    ASSERT_TRUE(browser.select(imported->asset.id));
    ASSERT_EQ(browser.references().size(), 2u);
    EXPECT_EQ(browser.references()[0].id, "spark");
    EXPECT_EQ(browser.references()[0].field, "visual.art");
    EXPECT_EQ(browser.references()[1].field, "visual.overrides.title.asset");

    std::string message;
    EXPECT_FALSE(browser.removeSelected(false, message));
    EXPECT_EQ(browser.assets().size(), 1u);
    EXPECT_FALSE(browser.error().empty());

    EXPECT_TRUE(browser.removeSelected(true, message)) << message;
    EXPECT_TRUE(browser.assets().empty());
    EXPECT_EQ(browser.selectedId(), "");

    fs::remove_all(root);
}

TEST(AssetBrowser, ReportsMissingAssetReferences) {
    const auto root = makeProject("missing");
    writeFile(root / "cards" / "spark.json",
              R"({ "id": "spark", "name": "Spark", "cost": 1,
                   "visual": { "art": "missing-art", "template": "missing-template" },
                   "effects": [ { "type": "damage", "payload": { "amount": 2 } } ] })");

    voyabon::gui::AssetBrowser browser;
    ASSERT_TRUE(browser.refresh(root)) << browser.error();
    ASSERT_EQ(browser.diagnostics().size(), 2u);
    EXPECT_EQ(browser.diagnostics()[0].code, "missing-asset");
    EXPECT_EQ(browser.diagnostics()[0].cardId, "spark");
    EXPECT_EQ(browser.diagnostics()[0].assetId, "missing-art");
    EXPECT_EQ(browser.diagnostics()[1].code, "missing-template");
    EXPECT_EQ(browser.diagnostics()[1].assetId, "missing-template");

    fs::remove_all(root);
}

TEST(AssetBrowser, ReportsMissingOverrideAndTemplateAssetReferences) {
    const auto root = makeProject("missing-overrides");
    writeFile(root / "cards" / "spark.json",
              R"({ "id": "spark", "name": "Spark", "cost": 1,
                   "visual": { "template": "standard",
                               "overrides": { "title": { "asset": "missing-override",
                                                         "font": "missing-font" } } },
                   "effects": [ { "type": "damage", "payload": { "amount": 2 } } ] })");
    writeFile(root / "templates" / "standard.json",
              R"({ "id": "standard", "name": "Standard",
                   "canvas": { "width": 400, "height": 560 },
                   "layers": [
                     { "id": "frame", "kind": "frame",
                       "rect": { "x": 0, "y": 0, "width": 400, "height": 560 },
                       "asset": "missing-frame" },
                     { "id": "title", "kind": "title",
                       "rect": { "x": 16, "y": 24, "width": 368, "height": 48 },
                       "font": "missing-template-font" }
                   ] })");

    voyabon::gui::AssetBrowser browser;
    ASSERT_TRUE(browser.refresh(root)) << browser.error();
    ASSERT_EQ(browser.diagnostics().size(), 4u);
    EXPECT_EQ(browser.diagnostics()[0].code, "missing-asset");
    EXPECT_EQ(browser.diagnostics()[0].assetId, "missing-override");
    EXPECT_EQ(browser.diagnostics()[1].code, "missing-asset");
    EXPECT_EQ(browser.diagnostics()[1].assetId, "missing-font");
    EXPECT_EQ(browser.diagnostics()[2].code, "missing-asset");
    EXPECT_EQ(browser.diagnostics()[2].assetId, "missing-frame");
    EXPECT_EQ(browser.diagnostics()[3].code, "missing-font");
    EXPECT_EQ(browser.diagnostics()[3].assetId, "missing-template-font");

    fs::remove_all(root);
}

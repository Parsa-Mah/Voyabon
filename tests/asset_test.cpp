// voyabon-api - asset pipeline tests (Phase 3 foundation).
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
           ("voyabon-asset-test-" + std::to_string(++testCounter) + "-" + tag);
}

void writeFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

bool writePng(const fs::path& path, int width, int height, std::uint8_t seed) {
    fs::create_directories(path.parent_path());
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4, 0);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t index = (static_cast<std::size_t>(y) * width + x) * 4;
            pixels[index + 0] = static_cast<unsigned char>(seed + x * 16);
            pixels[index + 1] = static_cast<unsigned char>(seed + y * 16);
            pixels[index + 2] = 0x40;
            pixels[index + 3] = 0xFF;
        }
    }
    return stbi_write_png(path.string().c_str(), width, height, 4, pixels.data(), width * 4) != 0;
}

fs::path makeProject(const std::string& tag) {
    const auto root = uniqueRootDir(tag);
    fs::create_directories(root / "cards");
    fs::create_directories(root / "decks");
    writeFile(root / "project.json", R"({ "name": "AssetTest", "version": "0.1.0" })");
    writeFile(root / "match_config.json", R"({ "players": 2, "max_ticks": 64 })");
    writeFile(root / "cards" / "spark.json",
              R"({ "id": "spark", "name": "Spark", "cost": 1,
                   "effects": [ { "type": "damage", "payload": { "amount": 2 } } ] })");
    writeFile(root / "decks" / "aggro.json",
              R"({ "id": "aggro", "cards": [ { "card": "spark", "quantity": 4 } ] })");
    return root;
}

}  // namespace

TEST(AssetPipeline, ImportWritesDeterministicSidecar) {
    const auto root = makeProject("import");
    const auto source = root / "incoming" / "My Art.png";
    ASSERT_TRUE(writePng(source, 4, 2, 10));

    voyabon::api::Client client(root);
    voyabon::api::AssetImportOptions options;
    options.tags = {"ui", "art", "ui", "\vtrimmed\f"};
    options.license = "CC0-1.0";

    auto imported = client.importAsset(source, options);
    ASSERT_TRUE(imported.has_value()) << imported.error().firstMessage();
    EXPECT_EQ(imported->asset.id, "my-art");
    EXPECT_EQ(imported->asset.kind, voyabon::api::AssetKind::Image);
    EXPECT_EQ(imported->asset.file.generic_string(), "assets/images/my-art.png");
    EXPECT_EQ(imported->asset.contentHash.size(), 18u);
    EXPECT_EQ(imported->asset.bytes, fs::file_size(root / "assets/images/my-art.png"));
    ASSERT_TRUE(imported->asset.image.has_value());
    EXPECT_EQ(imported->asset.image->width, 4u);
    EXPECT_EQ(imported->asset.image->height, 2u);
    EXPECT_EQ(imported->asset.image->channels, 4u);
    EXPECT_EQ(imported->asset.tags, (std::vector<std::string>{"art", "trimmed", "ui"}));
    EXPECT_EQ(imported->asset.license, "CC0-1.0");
    EXPECT_TRUE(fs::exists(imported->metaFile));
    EXPECT_TRUE(fs::exists(imported->filePath));

    auto again = client.importAsset(source, options);
    ASSERT_TRUE(again.has_value()) << again.error().firstMessage();
    EXPECT_EQ(again->etag, imported->etag);

    auto assets = client.listAssets();
    ASSERT_TRUE(assets.has_value()) << assets.error().firstMessage();
    ASSERT_EQ(assets->size(), 1u);
    EXPECT_EQ((*assets)[0].asset.id, "my-art");

    auto schema = client.schema("asset");
    ASSERT_TRUE(schema.has_value());
    EXPECT_EQ((*schema)["title"], "Voyabon asset metadata sidecar");

    auto bundle = client.schema("all");
    ASSERT_TRUE(bundle.has_value());
    EXPECT_TRUE((*bundle)["$defs"].contains("asset"));

    fs::remove_all(root);
}

TEST(AssetPipeline, ImportRejectsDuplicateIdsAndUnsupportedTypes) {
    const auto root = makeProject("import-errors");
    const auto first = root / "incoming" / "art.png";
    const auto second = root / "incoming" / "other.png";
    ASSERT_TRUE(writePng(first, 2, 2, 1));
    ASSERT_TRUE(writePng(second, 3, 3, 2));

    voyabon::api::Client client(root);
    voyabon::api::AssetImportOptions firstOptions;
    firstOptions.id = "shared";
    auto imported = client.importAsset(first, firstOptions);
    ASSERT_TRUE(imported.has_value()) << imported.error().firstMessage();

    voyabon::api::AssetImportOptions secondOptions;
    secondOptions.id = "shared";
    auto duplicate = client.importAsset(second, secondOptions);
    ASSERT_FALSE(duplicate.has_value());
    EXPECT_EQ(duplicate.error().first()->code, "asset-exists");

    const auto textFile = root / "incoming" / "notes.txt";
    writeFile(textFile, "not an asset");
    auto unsupported = client.importAsset(textFile);
    ASSERT_FALSE(unsupported.has_value());
    EXPECT_EQ(unsupported.error().first()->code, "unsupported-asset-type");

    fs::remove_all(root);
}

TEST(AssetPipeline, UpdateMetadataUsesEtag) {
    const auto root = makeProject("update");
    const auto source = root / "incoming" / "art.png";
    ASSERT_TRUE(writePng(source, 2, 2, 3));

    voyabon::api::Client client(root);
    auto imported = client.importAsset(source);
    ASSERT_TRUE(imported.has_value()) << imported.error().firstMessage();

    voyabon::api::AssetMetadataPatch patch;
    patch.tags = {"z", "a"};
    patch.license = "CC-BY-4.0";
    patch.source = "original/art.png";
    auto updated = client.updateAsset(imported->asset.id, patch, imported->etag);
    ASSERT_TRUE(updated.has_value()) << updated.error().firstMessage();
    EXPECT_EQ(updated->asset.tags, (std::vector<std::string>{"a", "z"}));
    EXPECT_NE(updated->etag, imported->etag);

    auto stale = client.updateAsset(imported->asset.id, patch, imported->etag);
    ASSERT_FALSE(stale.has_value());
    EXPECT_EQ(stale.error().first()->code, "version-mismatch");

    const auto sidecar = nlohmann::json::parse(readFile(updated->metaFile));
    EXPECT_EQ(sidecar["license"], "CC-BY-4.0");
    EXPECT_EQ(sidecar["source"], "original/art.png");

    fs::remove_all(root);
}

TEST(AssetPipeline, ReimportReplacesBinaryAndPreservesMetadata) {
    const auto root = makeProject("reimport");
    const auto first = root / "incoming" / "art.png";
    const auto second = root / "incoming" / "art-v2.png";
    ASSERT_TRUE(writePng(first, 4, 2, 5));
    ASSERT_TRUE(writePng(second, 2, 4, 6));

    voyabon::api::Client client(root);
    voyabon::api::AssetImportOptions options;
    options.tags = {"card-art"};
    options.license = "CC0-1.0";
    auto imported = client.importAsset(first, options);
    ASSERT_TRUE(imported.has_value()) << imported.error().firstMessage();

    auto reimported = client.reimportAsset(imported->asset.id, second, imported->etag);
    ASSERT_TRUE(reimported.has_value()) << reimported.error().firstMessage();
    EXPECT_EQ(reimported->asset.id, imported->asset.id);
    EXPECT_EQ(reimported->asset.tags, imported->asset.tags);
    EXPECT_EQ(reimported->asset.license, imported->asset.license);
    EXPECT_NE(reimported->asset.contentHash, imported->asset.contentHash);
    ASSERT_TRUE(reimported->asset.image.has_value());
    EXPECT_EQ(reimported->asset.image->width, 2u);
    EXPECT_EQ(reimported->asset.image->height, 4u);

    const auto font = root / "incoming" / "font.ttf";
    writeFile(font, std::string("\x00\x01\x00\x00", 4) + std::string(16, '\0'));
    auto kindMismatch = client.reimportAsset(imported->asset.id, font, reimported->etag);
    ASSERT_FALSE(kindMismatch.has_value());
    EXPECT_EQ(kindMismatch.error().first()->code, "asset-kind-mismatch");

    fs::remove_all(root);
}

TEST(AssetPipeline, CardVisualsReferenceAssetsAndGuardDeletion) {
    const auto root = makeProject("references");
    const auto source = root / "incoming" / "spark-art.png";
    ASSERT_TRUE(writePng(source, 4, 4, 7));

    voyabon::api::Client client(root);
    auto imported = client.importAsset(source);
    ASSERT_TRUE(imported.has_value()) << imported.error().firstMessage();

    voyabon::api::CardTemplate cardTemplate;
    cardTemplate.id = "standard";
    cardTemplate.name = "Standard";
    voyabon::api::TemplateLayer artLayer;
    artLayer.id = "art";
    artLayer.kind = voyabon::api::TemplateLayerKind::Art;
    artLayer.rect = {0, 0, 400, 300};
    cardTemplate.layers.push_back(artLayer);

    voyabon::api::TemplateLayer frameLayer;
    frameLayer.id = "frame";
    frameLayer.kind = voyabon::api::TemplateLayerKind::Frame;
    frameLayer.rect = {0, 0, 400, 560};
    frameLayer.assetId = imported->asset.id;
    cardTemplate.layers.push_back(frameLayer);

    voyabon::api::TemplateLayer titleLayer;
    titleLayer.id = "title";
    titleLayer.kind = voyabon::api::TemplateLayerKind::Title;
    titleLayer.rect = {20, 320, 360, 40};
    titleLayer.fontSize = 28;
    cardTemplate.layers.push_back(titleLayer);
    auto createdTemplate = client.createTemplate(cardTemplate);
    ASSERT_TRUE(createdTemplate.has_value()) << createdTemplate.error().firstMessage();

    auto card = client.getCard("spark");
    ASSERT_TRUE(card.has_value()) << card.error().firstMessage();
    voyabon::core::CardDefinition updatedCard = card->card;
    updatedCard.visual.artAssetId = "missing-art";
    auto unresolved = client.updateCard(updatedCard, card->etag);
    ASSERT_FALSE(unresolved.has_value());
    EXPECT_EQ(unresolved.error().first()->code, "unresolvable-reference");

    updatedCard.visual.artAssetId = imported->asset.id;
    updatedCard.visual.templateId = "missing-template";
    auto missingTemplate = client.updateCard(updatedCard, card->etag);
    ASSERT_FALSE(missingTemplate.has_value());
    EXPECT_EQ(missingTemplate.error().first()->code, "unresolvable-reference");

    updatedCard.visual.templateId = "standard";
    updatedCard.visual.overrides = nlohmann::json{{"title", {{"asset", "missing-override"}}}};
    auto missingOverride = client.updateCard(updatedCard, card->etag);
    ASSERT_FALSE(missingOverride.has_value());
    EXPECT_EQ(missingOverride.error().first()->code, "unresolvable-reference");

    updatedCard.visual.overrides = nlohmann::json{{"title", {{"asset", imported->asset.id}}}};
    auto updated = client.updateCard(updatedCard, card->etag);
    ASSERT_TRUE(updated.has_value()) << updated.error().firstMessage();
    EXPECT_EQ(updated->card.visual.artAssetId, imported->asset.id);

    const auto cardJson = nlohmann::json::parse(readFile(root / "cards" / "spark.json"));
    ASSERT_TRUE(cardJson.contains("visual"));
    EXPECT_EQ(cardJson["visual"]["art"], imported->asset.id);
    EXPECT_EQ(cardJson["visual"]["template"], "standard");
    EXPECT_EQ(cardJson["visual"]["overrides"]["title"]["asset"], imported->asset.id);

    auto references = client.assetReferences(imported->asset.id);
    ASSERT_TRUE(references.has_value()) << references.error().firstMessage();
    ASSERT_EQ(references->size(), 3u);
    EXPECT_EQ((*references)[0].kind, "card");
    EXPECT_EQ((*references)[0].id, "spark");
    EXPECT_EQ((*references)[0].field, "visual.art");
    EXPECT_EQ((*references)[1].kind, "card");
    EXPECT_EQ((*references)[1].field, "visual.overrides.title.asset");
    EXPECT_EQ((*references)[2].kind, "template");
    EXPECT_EQ((*references)[2].id, "standard");

    auto refused = client.deleteAsset(imported->asset.id);
    ASSERT_FALSE(refused.has_value());
    EXPECT_EQ(refused.error().first()->code, "asset-in-use");

    auto forced = client.deleteAsset(imported->asset.id, true);
    ASSERT_TRUE(forced.has_value()) << forced.error().firstMessage();
    EXPECT_FALSE(fs::exists(imported->filePath));
    EXPECT_FALSE(fs::exists(imported->metaFile));

    fs::remove_all(root);
}

TEST(AssetPipeline, ThumbnailIsDeterministicAndCached) {
    const auto root = makeProject("thumbnail");
    const auto source = root / "incoming" / "wide.png";
    ASSERT_TRUE(writePng(source, 32, 16, 9));

    voyabon::api::Client client(root);
    auto imported = client.importAsset(source);
    ASSERT_TRUE(imported.has_value()) << imported.error().firstMessage();

    auto first = client.thumbnail(imported->asset.id, 16);
    ASSERT_TRUE(first.has_value()) << first.error().firstMessage();
    EXPECT_EQ(first->width, 16u);
    EXPECT_EQ(first->height, 8u);
    EXPECT_TRUE(fs::exists(first->file));
    EXPECT_EQ(first->file.parent_path().filename().string(), "thumbnails");

    const std::string firstBytes = readFile(first->file);
    auto second = client.thumbnail(imported->asset.id, 16);
    ASSERT_TRUE(second.has_value()) << second.error().firstMessage();
    EXPECT_EQ(second->file, first->file);
    EXPECT_EQ(second->etag, first->etag);
    EXPECT_EQ(readFile(second->file), firstBytes);

    auto missing = client.thumbnail("does-not-exist");
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().first()->code, "asset-not-found");

    // Deleting without a templates/ directory must not treat the missing
    // directory as an error.
    auto deleted = client.deleteAsset(imported->asset.id);
    ASSERT_TRUE(deleted.has_value()) << deleted.error().firstMessage();
    EXPECT_FALSE(fs::exists(imported->filePath));

    fs::remove_all(root);
}

TEST(AssetPipeline, BrokenSidecarIsReportedInsteadOfSkipped) {
    const auto root = makeProject("broken");
    const auto source = root / "incoming" / "art.png";
    ASSERT_TRUE(writePng(source, 2, 2, 11));

    voyabon::api::Client client(root);
    auto imported = client.importAsset(source);
    ASSERT_TRUE(imported.has_value()) << imported.error().firstMessage();

    auto sidecar = nlohmann::json::parse(readFile(imported->metaFile));
    sidecar["content_hash"] = "0x0000000000000000";
    writeFile(imported->metaFile, sidecar.dump(2) + "\n");

    auto fetched = client.getAsset(imported->asset.id);
    ASSERT_FALSE(fetched.has_value());
    EXPECT_EQ(fetched.error().first()->code, "asset-hash-mismatch");

    fs::remove_all(root);
}

TEST(AssetPipeline, FontImportValidatesMagicBytes) {
    const auto root = makeProject("font");
    const auto goodFont = root / "incoming" / "title.ttf";
    writeFile(goodFont, std::string("\x00\x01\x00\x00", 4) + std::string(16, '\0'));

    voyabon::api::Client client(root);
    auto imported = client.importAsset(goodFont);
    ASSERT_TRUE(imported.has_value()) << imported.error().firstMessage();
    EXPECT_EQ(imported->asset.kind, voyabon::api::AssetKind::Font);
    EXPECT_FALSE(imported->asset.image.has_value());
    EXPECT_EQ(imported->asset.file.generic_string(), "assets/fonts/title.ttf");

    auto thumbnail = client.thumbnail(imported->asset.id);
    ASSERT_FALSE(thumbnail.has_value());
    EXPECT_EQ(thumbnail.error().first()->code, "thumbnail-unsupported");

    const auto badFont = root / "incoming" / "broken.ttf";
    writeFile(badFont, "not a font");
    auto rejected = client.importAsset(badFont);
    ASSERT_FALSE(rejected.has_value());
    EXPECT_EQ(rejected.error().first()->code, "invalid-font");

    fs::remove_all(root);
}

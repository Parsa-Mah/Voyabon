// voyabon-api - deterministic player package tests (Phase 10 P10.1).
#include <gtest/gtest.h>

#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "stb_image_write.h"
#include "voyabon/api.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/player.hpp"
#include "voyabon/replay.hpp"
#include "voyabon/version.hpp"

namespace {

namespace fs = std::filesystem;

fs::path uniqueRoot(const std::string& tag) {
    const fs::path root = fs::temp_directory_path() / ("voyabon-package-test-" + tag);
    std::error_code error;
    fs::remove_all(root, error);
    fs::create_directories(root, error);
    // macOS temp paths live behind the /var -> /private/var symlink while the
    // package code canonicalizes them; return the canonical root so path
    // comparisons match.
    std::error_code canonicalError;
    const fs::path canonical = fs::weakly_canonical(root, canonicalError);
    if (canonicalError || canonical.empty()) return root;
    return canonical;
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

bool writePng(const fs::path& path, int width, int height) {
    fs::create_directories(path.parent_path());
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4, 0xff);
    return stbi_write_png(path.string().c_str(), width, height, 4, pixels.data(), width * 4) != 0;
}

fs::path makeProject(const std::string& tag, bool withDuel = true, bool withArt = false) {
    const fs::path root = uniqueRoot(tag) / "src" / (tag + "_project");
    writeFile(root / "project.json", R"({ "name": "PackageTest", "version": "0.2.0" })");
    writeFile(root / "match_config.json", R"({ "players": 2, "max_ticks": 32 })");
    if (withDuel) {
        writeFile(root / "duel.json",
                  R"({ "hp": 20, "starting_hand": 2, "draw_per_turn": 1,
                       "deck_ids": ["aggro", "aggro"] })");
    }
    std::string cardJson = R"({ "id": "spark", "name": "Spark", "cost": 1,
        "effects": [ { "type": "damage", "payload": { "amount": 2 } } ])";
    if (withArt) cardJson += R"(, "visual": { "art": "art" })";
    cardJson += " }";
    writeFile(root / "cards" / "spark.json", cardJson);
    writeFile(root / "decks" / "aggro.json",
              R"({ "id": "aggro", "cards": [ { "card": "spark", "quantity": 4 } ] })");
    return root;
}

fs::path makePlayerStub(const fs::path& root) {
    const fs::path player = root / "tool" / "voyabon-player";
    writeFile(player, "#!/bin/sh\nexit 0\n");
    return player;
}

std::map<std::string, std::string> snapshotTree(const fs::path& root) {
    std::map<std::string, std::string> snapshot;
    if (!fs::exists(root)) return snapshot;
    for (fs::recursive_directory_iterator it(root), end; it != end; ++it) {
        if (!it->is_regular_file()) continue;
        const std::string relative = it->path().lexically_relative(root).generic_string();
        snapshot[relative] = readFile(it->path());
    }
    return snapshot;
}

std::string importArt(voyabon::api::Client& client, const fs::path& root) {
    const fs::path source = root / "incoming" / "art.png";
    EXPECT_TRUE(writePng(source, 3, 2));
    voyabon::api::AssetImportOptions options;
    options.id = "art";
    auto imported = client.importAsset(source, options);
    EXPECT_TRUE(imported.has_value()) << imported.error().firstMessage();
    auto thumb = client.thumbnail("art", 32);
    EXPECT_TRUE(thumb.has_value()) << thumb.error().firstMessage();
    return "art";
}

TEST(Package, BuildsDeterministicPackageWithManifestAndCopiesAssets) {
    const fs::path project = makeProject("build", true, true);
    const fs::path outputRoot = project.parent_path().parent_path() / "build";
    const fs::path playerStub = makePlayerStub(project.parent_path().parent_path());
    voyabon::api::Client client(project);
    importArt(client, project);

    const auto before = snapshotTree(project);
    voyabon::api::PackageOptions options;
    options.outputRoot = outputRoot;
    options.playerBinary = playerStub;
    auto first = client.buildPackage(options);
    ASSERT_TRUE(first.has_value()) << first.error().toJSON().dump();

    const fs::path packageDir = outputRoot / "build_project";
    EXPECT_EQ(first->directory, packageDir);
    EXPECT_EQ(first->manifestPath, packageDir / "build-manifest.json");
    EXPECT_EQ(first->playerPath, packageDir / "bin" / "voyabon-player");
    EXPECT_EQ(first->projectName, "PackageTest");
    EXPECT_EQ(first->engineVersion, voyabon::core::kEngineVersion);
    EXPECT_EQ(first->platform, std::string(voyabon::platform::targetPlatform()));
    EXPECT_EQ(first->arch, std::string(voyabon::platform::targetArchitecture()));
    EXPECT_TRUE(fs::exists(packageDir / "project" / "project.json"));
    EXPECT_TRUE(fs::exists(packageDir / "project" / "cards" / "spark.json"));
    EXPECT_TRUE(fs::exists(packageDir / "project" / "assets" / "images" / "art.png"));
    EXPECT_TRUE(fs::exists(packageDir / "project" / "assets" / "images" / "art.png.meta.json"));
    EXPECT_FALSE(fs::exists(packageDir / "project" / "assets" / ".cache"));
    EXPECT_TRUE(fs::exists(packageDir / "bin" / "voyabon-player"));
    EXPECT_FALSE(fs::exists(packageDir / "project" / ".voyabon"));

    // Project documents are untouched; the output lives only under build/.
    EXPECT_EQ(snapshotTree(project), before);

    const std::string manifestText = readFile(first->manifestPath);
    const auto manifest = nlohmann::json::parse(manifestText);
    EXPECT_EQ(manifest["format_version"], 1);
    EXPECT_EQ(manifest["engine_version"], voyabon::core::kEngineVersion);
    EXPECT_EQ(manifest["project"]["name"], "PackageTest");
    EXPECT_EQ(manifest["project"]["version"], "0.2.0");
    EXPECT_EQ(manifest["project"]["content_hash"], first->projectContentHash);
    EXPECT_EQ(first->projectContentHash.size(), 18u);
    EXPECT_EQ(manifest["target"]["platform"], std::string(voyabon::platform::targetPlatform()));
    EXPECT_EQ(manifest["target"]["arch"], std::string(voyabon::platform::targetArchitecture()));
    const auto loaded = voyabon::duel::loadProjectSession(project);
    ASSERT_TRUE(loaded.valid);
    ASSERT_TRUE(loaded.config.has_value());
    const std::uint64_t expectedSeed =
        voyabon::replay::deriveMatchSeed(voyabon::replay::projectSeedHash(*loaded.project), 0);
    EXPECT_EQ(manifest["duel"]["seed_hash"], voyabon::core::formatHashHex(expectedSeed));
    EXPECT_EQ(manifest["duel"]["config"]["hp"], loaded.config->hp);
    EXPECT_EQ(manifest["duel"]["config"]["starting_hand"], loaded.config->startingHand);
    EXPECT_EQ(manifest["layout"]["player"], "bin/voyabon-player");
    EXPECT_EQ(manifest["layout"]["project"], "project");
    const std::string lowerManifest = [&] {
        std::string lower = manifestText;
        for (char& c : lower)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return lower;
    }();
    EXPECT_EQ(lowerManifest.find("timestamp"), std::string::npos);
    EXPECT_EQ(lowerManifest.find("created_at"), std::string::npos);

    // Repeated build produces identical manifest bytes and content hash.
    auto second = client.buildPackage(options);
    ASSERT_TRUE(second.has_value()) << second.error().toJSON().dump();
    EXPECT_EQ(second->projectContentHash, first->projectContentHash);
    EXPECT_EQ(second->seedHash, first->seedHash);
    EXPECT_EQ(readFile(second->manifestPath), manifestText);

    // The player model loads the package, and its fixed-seed checksum equals
    // the CLI simulation checksum on the packaged project.
    const auto playerLoaded = voyabon::player::loadPlayerProject(packageDir);
    ASSERT_TRUE(playerLoaded.valid)
        << (playerLoaded.errors.empty() ? "invalid" : playerLoaded.errors.front().message);
    EXPECT_EQ(playerLoaded.packageRoot, packageDir);
    ASSERT_TRUE(playerLoaded.project.has_value());
    ASSERT_TRUE(playerLoaded.config.has_value());
    const auto run = voyabon::player::runDeterministic(*playerLoaded.project, *playerLoaded.config);
    ASSERT_TRUE(run.ok);
    const auto simulation =
        voyabon::replay::runSimulation(*playerLoaded.project, *playerLoaded.config, 1, 1);
    ASSERT_TRUE(simulation.results[0].summary.ok);
    EXPECT_EQ(run.matchChecksum, simulation.results[0].checksum);
}

TEST(Package, RejectsMissingDuelAndMissingAssetReferences) {
    const fs::path noDuel = makeProject("no-duel", false);
    voyabon::api::Client noDuelClient(noDuel);
    voyabon::api::PackageOptions options;
    options.outputRoot = noDuel.parent_path().parent_path() / "build";
    options.playerBinary = makePlayerStub(noDuel.parent_path().parent_path());
    auto missingDuel = noDuelClient.buildPackage(options);
    ASSERT_FALSE(missingDuel.has_value());
    EXPECT_EQ(missingDuel.error().first()->code, "missing-duel-config");

    const fs::path missingAssetProject = makeProject("missing-asset", true, true);
    voyabon::api::Client missingAssetClient(missingAssetProject);
    options.outputRoot = missingAssetProject.parent_path().parent_path() / "build";
    options.playerBinary = makePlayerStub(missingAssetProject.parent_path().parent_path());
    auto missingAsset = missingAssetClient.buildPackage(options);
    ASSERT_FALSE(missingAsset.has_value());
    EXPECT_EQ(missingAsset.error().first()->code, "missing-asset");

    // Importing the asset fixes the reference, but removing its binary must
    // still fail packaging with a structured asset error.
    importArt(missingAssetClient, missingAssetProject);
    auto fixed = missingAssetClient.buildPackage(options);
    ASSERT_TRUE(fixed.has_value()) << fixed.error().toJSON().dump();
    fs::remove(missingAssetProject / "assets" / "images" / "art.png");
    auto missingBinary = missingAssetClient.buildPackage(options);
    ASSERT_FALSE(missingBinary.has_value());
    EXPECT_EQ(missingBinary.error().first()->code, "asset-file-not-found");
}

TEST(Package, RejectsMissingPlayerAndNonBuildOutputRoot) {
    const fs::path project = makeProject("args");
    voyabon::api::Client client(project);
    voyabon::api::PackageOptions options;
    options.outputRoot = project.parent_path().parent_path() / "build";
    options.playerBinary = project.parent_path().parent_path() / "missing-player";
    auto missingPlayer = client.buildPackage(options);
    ASSERT_FALSE(missingPlayer.has_value());
    EXPECT_EQ(missingPlayer.error().first()->code, "player-binary-not-found");

    options.playerBinary = makePlayerStub(project.parent_path().parent_path());
    options.outputRoot = project.parent_path().parent_path() / "dist";
    auto badRoot = client.buildPackage(options);
    ASSERT_FALSE(badRoot.has_value());
    EXPECT_EQ(badRoot.error().first()->code, "invalid-output-root");
    EXPECT_FALSE(fs::exists(options.outputRoot));
}

}  // namespace

TEST(Package, CopiesCampaignDocumentAndRejectsInvalidCampaign) {
    const fs::path project = makeProject("campaign_package", true, false);
    const fs::path root = project.parent_path().parent_path();
    const fs::path outputRoot = root / "build";
    const fs::path playerStub = makePlayerStub(root);
    const std::string campaign = R"({
        "format_version": 1,
        "starting_unlocks": { "cards": ["spark"], "decks": ["aggro"] },
        "stages": [
            { "id": "stage-1", "name": "Stage One", "opponent_deck": "aggro",
              "rewards": { "cards": ["spark"], "decks": ["aggro"] } }
        ]
    })";
    writeFile(project / "campaign.json", campaign);

    voyabon::api::Client client(project);
    auto loaded = voyabon::player::loadPlayerProject(project);
    ASSERT_TRUE(loaded.valid) << (loaded.errors.empty() ? "invalid"
                                                        : loaded.errors.front().message);
    ASSERT_TRUE(loaded.campaign.has_value());
    ASSERT_EQ(loaded.campaign->stages.size(), 1u);
    EXPECT_EQ(loaded.campaign->stages[0].id, "stage-1");

    const auto before = snapshotTree(project);
    voyabon::api::PackageOptions options;
    options.outputRoot = outputRoot;
    options.playerBinary = playerStub;
    auto packaged = client.buildPackage(options);
    ASSERT_TRUE(packaged.has_value()) << packaged.error().toJSON().dump();
    const fs::path packagedCampaign = packaged->directory / "project" / "campaign.json";
    ASSERT_TRUE(fs::exists(packagedCampaign));
    EXPECT_EQ(readFile(packagedCampaign), campaign);
    EXPECT_EQ(snapshotTree(project), before);

    auto packagedLoad = voyabon::player::loadPlayerProject(packaged->directory);
    ASSERT_TRUE(packagedLoad.valid)
        << (packagedLoad.errors.empty() ? "invalid" : packagedLoad.errors.front().message);
    ASSERT_TRUE(packagedLoad.campaign.has_value());
    EXPECT_EQ(packagedLoad.campaign->stages.size(), 1u);

    // An invalid campaign fails validation and packaging with structured errors.
    writeFile(project / "campaign.json",
              R"({ "format_version": 1, "stages": [ { "id": "stage-1", "name": "Bad",
                   "opponent_deck": "missing" } ] })");
    voyabon::api::Client invalidClient(project);
    const auto summary = invalidClient.inspect();
    EXPECT_FALSE(summary.valid);
    bool sawUnknownDeck = false;
    for (const auto& error : summary.errors) {
        if (error.code == "unknown-deck") sawUnknownDeck = true;
    }
    EXPECT_TRUE(sawUnknownDeck);
    auto rejected = invalidClient.buildPackage(options);
    ASSERT_FALSE(rejected.has_value());
    ASSERT_FALSE(rejected.error().errors.empty());
    EXPECT_EQ(rejected.error().first()->code, "unknown-deck");
}

TEST(Package, RejectsSymlinkedOutputRootWithoutModifyingProject) {
    const fs::path project = makeProject("symlink_output", true, false);
    const fs::path root = project.parent_path().parent_path();
    const fs::path playerStub = makePlayerStub(root);
    std::error_code symlinkError;
    fs::create_directory_symlink(root / "src", root / "build", symlinkError);
    if (symlinkError) {
        GTEST_SKIP() << "directory symlinks are unavailable: " << symlinkError.message();
    }
    const auto before = snapshotTree(project);
    voyabon::api::Client client(project);
    voyabon::api::PackageOptions options;
    options.outputRoot = root / "build";
    options.playerBinary = playerStub;
    auto result = client.buildPackage(options);
    ASSERT_FALSE(result.has_value());
    ASSERT_FALSE(result.error().errors.empty());
    EXPECT_EQ(result.error().first()->code, "symlink-not-allowed");
    EXPECT_EQ(snapshotTree(project), before);
}

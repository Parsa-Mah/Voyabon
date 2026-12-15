// voyabon-core - JSON project loader + validation tests.
#include <gtest/gtest.h>

#include <fstream>
#include <filesystem>
#include <string>

#include "voyabon/loader.hpp"

namespace {

namespace fs = std::filesystem;

static int testCounter = 0;

fs::path uniqueRootDir(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-test-" + std::to_string(++testCounter) + "-" + tag);
}

fs::path validProjectTree() {
    auto root = uniqueRootDir("valid");
    fs::create_directories(root / "cards");
    fs::create_directories(root / "decks");

    auto write = [](const fs::path& path, const std::string& content) {
        std::ofstream out(path);
        out << content;
    };

    write(root / "project.json", R"({ "name": "TestGame", "version": "0.1.0" })");
    write(root / "cards" / "fireball.json",
          R"({ "id": "fireball", "name": "Fireball", "cost": 2,
               "effects": [ { "type": "damage", "payload": { "amount": 131072 } } ] })");
    write(root / "match_config.json", R"({ "players": 2, "max_ticks": 100 })");
    write(root / "decks" / "deck-1.json",
          R"({ "id": "deck-1", "cards": [ { "card": "fireball", "quantity": 4 } ] })");

    return root;
}

fs::path projectWithCards(const std::string& cardContent,
                          const std::string& cardFilename = "card.json") {
    auto root = uniqueRootDir("cards");
    fs::create_directories(root / "cards");
    fs::create_directories(root / "decks");

    std::ofstream(root / "project.json") << R"({ "name": "TestGame", "version": "0.1.0" })";
    std::ofstream(root / "match_config.json") << R"({ "players": 2, "max_ticks": 100 })";
    std::ofstream(root / "cards" / cardFilename) << cardContent;
    std::ofstream(root / "decks" / "deck-1.json")
        << R"({ "id": "deck-1", "cards": [ { "card": "fireball", "quantity": 4 } ] })";

    return root;
}

TEST(ProjectLoader, ValidProjectLoadsAndValidates) {
    auto root = validProjectTree();
    auto result = voyabon::core::loadProject(root);

    EXPECT_EQ(result.errors.size(), 0u);
    EXPECT_TRUE(result.valid);
    ASSERT_TRUE(result.project.has_value());
    EXPECT_EQ(result.project->name, "TestGame");
    EXPECT_EQ(result.project->version, "0.1.0");
    EXPECT_EQ(result.project->cards.size(), 1u);
    EXPECT_EQ(result.project->cards[0].id, "fireball");
    EXPECT_EQ(result.project->cards[0].cost, 2);
    EXPECT_EQ(result.project->matchConfig.players, 2u);
    EXPECT_EQ(result.project->matchConfig.maxTicks, 100u);
    EXPECT_EQ(result.project->decks.size(), 1u);
    EXPECT_EQ(result.project->decks[0].id, "deck-1");
    EXPECT_EQ(result.project->decks[0].cards[0].cardId, "fireball");
    EXPECT_EQ(result.project->decks[0].cards[0].quantity, 4u);

    fs::remove_all(root);
}

TEST(ProjectLoader, MissingProjectJsonRejected) {
    auto root = uniqueRootDir("missing-project");
    fs::create_directories(root / "cards");
    fs::create_directories(root / "decks");

    auto result = voyabon::core::loadProject(root);

    EXPECT_FALSE(result.valid);
    EXPECT_FALSE(result.project.has_value());
    bool sawMissingProject = false;
    for (const auto& error : result.errors) {
        if (error.code == "missing-directory" &&
            error.message.find("project.json") != std::string::npos) {
            sawMissingProject = true;
        }
    }
    EXPECT_TRUE(sawMissingProject);

    fs::remove_all(root);
}

TEST(ProjectLoader, InvalidJsonCardRejected) {
    auto root = projectWithCards("{ this is not json", "broken.json");

    auto result = voyabon::core::loadProject(root);

    EXPECT_FALSE(result.valid);
    bool sawInvalidJson = false;
    for (const auto& error : result.errors) {
        if (error.code == "invalid-json") sawInvalidJson = true;
    }
    EXPECT_TRUE(sawInvalidJson);

    fs::remove_all(root);
}

TEST(ProjectLoader, MissingCardFieldRejected) {
    auto root = projectWithCards(R"({ "id": "fireball", "name": "Fireball" })");  // no cost

    auto result = voyabon::core::loadProject(root);

    EXPECT_FALSE(result.valid);
    bool sawCostError = false;
    for (const auto& error : result.errors) {
        if (error.code == "missing-required-field" &&
            error.message.find("cost") != std::string::npos) {
            sawCostError = true;
        }
    }
    EXPECT_TRUE(sawCostError);

    fs::remove_all(root);
}

TEST(ProjectLoader, UnresolvableDeckReferenceRejected) {
    auto root =
        projectWithCards(R"({ "id": "fireball", "name": "Fireball", "cost": 2, "effects": [] })");

    // deck references a card that does not exist
    std::ofstream(root / "decks" / "deck-1.json")
        << R"({ "id": "deck-1", "cards": [ { "card": "nonexistent", "quantity": 4 } ] })";

    auto result = voyabon::core::loadProject(root);

    EXPECT_FALSE(result.valid);
    bool sawUnresolvable = false;
    for (const auto& error : result.errors) {
        if (error.code == "unresolvable-reference") sawUnresolvable = true;
    }
    EXPECT_TRUE(sawUnresolvable);

    fs::remove_all(root);
}

TEST(ProjectLoader, TraversalCardIdRejected) {
    auto root = projectWithCards(
        R"({ "id": "../pwn", "name": "Evil", "cost": 1, "effects": [] })", "evil.json");

    auto result = voyabon::core::loadProject(root);

    EXPECT_FALSE(result.valid);
    bool sawInvalidId = false;
    for (const auto& error : result.errors) {
        if (error.code == "invalid-card-id") sawInvalidId = true;
    }
    EXPECT_TRUE(sawInvalidId);

    fs::remove_all(root);
}

TEST(ProjectLoader, UnsafeCardFilenameRejected) {
    auto root = projectWithCards(
        R"({ "id": "fireball", "name": "Fireball", "cost": 2, "effects": [] })",
        "Bad Name.json");

    auto result = voyabon::core::loadProject(root);

    EXPECT_FALSE(result.valid);
    bool sawInvalidFilename = false;
    for (const auto& error : result.errors) {
        if (error.code == "invalid-card-filename") sawInvalidFilename = true;
    }
    EXPECT_TRUE(sawInvalidFilename);

    fs::remove_all(root);
}

TEST(ProjectLoader, DuplicateCardIdRejected) {
    auto root = uniqueRootDir("duplicate-cards");
    fs::create_directories(root / "cards");
    fs::create_directories(root / "decks");

    std::ofstream(root / "project.json") << R"({ "name": "TestGame", "version": "0.1.0" })";
    std::ofstream(root / "match_config.json") << R"({ "players": 2, "max_ticks": 100 })";
    std::ofstream(root / "cards" / "a.json")
        << R"({ "id": "fireball", "name": "A", "cost": 1, "effects": [] })";
    std::ofstream(root / "cards" / "b.json")
        << R"({ "id": "fireball", "name": "B", "cost": 1, "effects": [] })";
    std::ofstream(root / "decks" / "deck-1.json")
        << R"({ "id": "deck-1", "cards": [ { "card": "fireball", "quantity": 4 } ] })";

    auto result = voyabon::core::loadProject(root);

    EXPECT_FALSE(result.valid);
    bool sawDuplicate = false;
    for (const auto& error : result.errors) {
        if (error.code == "duplicate-id") sawDuplicate = true;
    }
    EXPECT_TRUE(sawDuplicate);

    fs::remove_all(root);
}

TEST(ProjectLoader, MissingFormatVersionDefaultsToOne) {
    auto root = validProjectTree();  // project.json has no format_version
    auto result = voyabon::core::loadProject(root);

    ASSERT_TRUE(result.valid);
    ASSERT_TRUE(result.project.has_value());
    EXPECT_EQ(result.project->formatVersion, 1u);

    fs::remove_all(root);
}

TEST(ProjectLoader, FutureFormatVersionRejected) {
    auto root = validProjectTree();
    std::ofstream(root / "project.json")
        << R"({ "format_version": 2, "name": "TestGame", "version": "0.1.0" })";

    auto result = voyabon::core::loadProject(root);

    EXPECT_FALSE(result.valid);
    bool sawVersionError = false;
    for (const auto& error : result.errors) {
        if (error.code == "unsupported-format-version") sawVersionError = true;
    }
    EXPECT_TRUE(sawVersionError);

    fs::remove_all(root);
}

TEST(ProjectLoader, ExplicitFormatVersionOneAccepted) {
    auto root = validProjectTree();
    std::ofstream(root / "project.json")
        << R"({ "format_version": 1, "name": "TestGame", "version": "0.1.0" })";

    auto result = voyabon::core::loadProject(root);

    ASSERT_TRUE(result.valid);
    ASSERT_TRUE(result.project.has_value());
    EXPECT_EQ(result.project->formatVersion, 1u);

    fs::remove_all(root);
}

TEST(ProjectLoader, MissingMatchConfigRejected) {
    auto root = uniqueRootDir("missing-config");
    fs::create_directories(root / "cards");
    fs::create_directories(root / "decks");

    std::ofstream(root / "project.json") << R"({ "name": "TestGame", "version": "0.1.0" })";
    std::ofstream(root / "cards" / "fireball.json")
        << R"({ "id": "fireball", "name": "Fireball", "cost": 2, "effects": [] })";
    std::ofstream(root / "decks" / "deck-1.json")
        << R"({ "id": "deck-1", "cards": [ { "card": "fireball", "quantity": 1 } ] })";

    auto result = voyabon::core::loadProject(root);

    EXPECT_FALSE(result.valid);
    bool sawMatchError = false;
    for (const auto& error : result.errors) {
        if (error.message.find("match_config") != std::string::npos) sawMatchError = true;
    }
    EXPECT_TRUE(sawMatchError);

    fs::remove_all(root);
}

}  // namespace

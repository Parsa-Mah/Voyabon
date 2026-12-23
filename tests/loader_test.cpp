// voyabon-core - JSON project loader + validation tests.
#include <gtest/gtest.h>

#include <fstream>
#include <filesystem>
#include <string>
#include <system_error>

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

TEST(ProjectLoader, OversizedCardFileRejected) {
    const std::string huge(4 * 1024 * 1024 + 1, ' ');
    auto root = projectWithCards(
        R"({ "id": "fireball", "name": "Fireball", "cost": 2, "effects": [] })");
    std::ofstream out(root / "cards" / "card.json", std::ios::binary | std::ios::trunc);
    out << "{ \"id\": \"fireball\", \"name\": \"Fireball\", \"cost\": 2, \"effects\": [], "
           "\"pad\": \""
        << huge << "\" }";
    out.close();

    auto result = voyabon::core::loadProject(root);

    EXPECT_FALSE(result.valid);
    bool sawTooLarge = false;
    for (const auto& error : result.errors) {
        if (error.code == "file-too-large") sawTooLarge = true;
    }
    EXPECT_TRUE(sawTooLarge);

    fs::remove_all(root);
}

#if !defined(_WIN32)
TEST(ProjectLoader, SymlinkedProjectFilesAndDirectoriesRejected) {
    auto root = validProjectTree();
    const fs::path outside = root.parent_path() / (root.filename().string() + "-outside");
    std::error_code error;
    fs::create_directories(outside, error);
    ASSERT_FALSE(error) << error.message();

    // A symlinked card file is rejected rather than followed.
    const fs::path outsideCard = outside / "fireball.json";
    {
        std::ofstream out(outsideCard);
        out << R"({ "id": "fireball", "name": "Fireball", "cost": 2, "effects": [] })";
    }
    fs::remove(root / "cards" / "fireball.json");
    fs::create_symlink(outsideCard, root / "cards" / "fireball.json", error);
    ASSERT_FALSE(error) << error.message();
    auto cardLinkResult = voyabon::core::loadProject(root);
    EXPECT_FALSE(cardLinkResult.valid);
    bool sawCardLink = false;
    for (const auto& record : cardLinkResult.errors) {
        if (record.code == "symlink-not-allowed") sawCardLink = true;
    }
    EXPECT_TRUE(sawCardLink);
    fs::remove(root / "cards" / "fireball.json");

    // A symlinked cards/ directory is rejected without scanning outside.
    fs::remove_all(root / "cards");
    const fs::path outsideCards = outside / "cards";
    fs::create_directories(outsideCards, error);
    ASSERT_FALSE(error) << error.message();
    {
        std::ofstream out(outsideCards / "fireball.json");
        out << R"({ "id": "fireball", "name": "Fireball", "cost": 2, "effects": [] })";
    }
    fs::create_directory_symlink(outsideCards, root / "cards", error);
    ASSERT_FALSE(error) << error.message();
    auto directoryLinkResult = voyabon::core::loadProject(root);
    EXPECT_FALSE(directoryLinkResult.valid);
    bool sawDirectoryLink = false;
    for (const auto& record : directoryLinkResult.errors) {
        if (record.code == "symlink-not-allowed") sawDirectoryLink = true;
    }
    EXPECT_TRUE(sawDirectoryLink);

    fs::remove_all(outside, error);
    fs::remove_all(root, error);
}
#endif



TEST(ProjectLoader, DeckSideboardParsesAndValidatesReferences) {
    auto root = validProjectTree();
    {
        std::ofstream out(root / "decks" / "deck-1.json");
        out << R"({ "id": "deck-1",
                    "cards": [ { "card": "fireball", "quantity": 4 } ],
                    "sideboard": [ { "card": "fireball", "quantity": 2 } ] })";
    }
    auto valid = voyabon::core::loadProject(root);
    ASSERT_TRUE(valid.valid);
    ASSERT_EQ(valid.project->decks.size(), 1u);
    ASSERT_EQ(valid.project->decks[0].sideboard.size(), 1u);
    EXPECT_EQ(valid.project->decks[0].sideboard[0].cardId, "fireball");
    EXPECT_EQ(valid.project->decks[0].sideboard[0].quantity, 2u);

    {
        std::ofstream out(root / "decks" / "deck-1.json");
        out << R"({ "id": "deck-1",
                    "cards": [ { "card": "fireball", "quantity": 4 } ],
                    "sideboard": [ { "card": "ghost", "quantity": 1 } ] })";
    }
    auto unknown = voyabon::core::loadProject(root);
    EXPECT_FALSE(unknown.valid);
    bool sawReference = false;
    for (const auto& error : unknown.errors) {
        if (error.code == "unresolvable-reference" &&
            error.context.value("field", std::string()) == "sideboard") {
            sawReference = true;
        }
    }
    EXPECT_TRUE(sawReference);

    {
        std::ofstream out(root / "decks" / "deck-1.json");
        out << R"({ "id": "deck-1",
                    "cards": [ { "card": "fireball", "quantity": 4 } ],
                    "sideboard": [ { "card": "fireball", "quantity": 1 },
                                   { "card": "fireball", "quantity": 1 } ] })";
    }
    auto duplicate = voyabon::core::loadProject(root);
    EXPECT_FALSE(duplicate.valid);
    bool sawDuplicate = false;
    for (const auto& error : duplicate.errors) {
        if (error.code == "duplicate-id" &&
            error.context.value("field", std::string()) == "sideboard") {
            sawDuplicate = true;
        }
    }
    EXPECT_TRUE(sawDuplicate);

    {
        std::ofstream out(root / "decks" / "deck-1.json");
        out << R"({ "id": "deck-1",
                    "cards": [ { "card": "fireball", "quantity": 4 } ],
                    "sideboard": "none" })";
    }
    auto wrongType = voyabon::core::loadProject(root);
    EXPECT_FALSE(wrongType.valid);
    bool sawType = false;
    for (const auto& error : wrongType.errors) {
        if (error.code == "invalid-type" &&
            error.context.value("field", std::string()) == "sideboard") {
            sawType = true;
        }
    }
    EXPECT_TRUE(sawType);
    fs::remove_all(root);
}

TEST(ProjectLoader, CardKindAndHealthLoadStructurallyAndRejectInvalidTypes) {
    auto root = projectWithCards(
        R"({ "id": "fireball", "name": "Fireball", "cost": 2, "kind": "entity",
             "health": 3, "effects": [] })");
    auto valid = voyabon::core::loadProject(root);
    ASSERT_TRUE(valid.valid);
    ASSERT_EQ(valid.project->cards.size(), 1u);
    EXPECT_EQ(valid.project->cards[0].kind, "entity");
    EXPECT_EQ(valid.project->cards[0].health, 3);

    auto badHealth = projectWithCards(
        R"({ "id": "fireball", "name": "Fireball", "cost": 2, "kind": "entity",
             "health": "three", "effects": [] })");
    auto invalid = voyabon::core::loadProject(badHealth);
    EXPECT_FALSE(invalid.valid);
    bool sawHealth = false;
    for (const auto& error : invalid.errors) {
        if (error.code == "invalid-type" &&
            error.context.value("field", std::string()) == "health") {
            sawHealth = true;
        }
    }
    EXPECT_TRUE(sawHealth);
    fs::remove_all(root);
    fs::remove_all(badHealth);
}


TEST(ProjectLoader, CardAlternativeCostLoadsStructurallyAndRejectsInvalidTypes) {
    auto root = projectWithCards(
        R"({ "id": "fireball", "name": "Fireball", "cost": 2,
             "alternative_cost": { "type": "life", "amount": 2 }, "effects": [] })");
    auto valid = voyabon::core::loadProject(root);
    ASSERT_TRUE(valid.valid);
    ASSERT_EQ(valid.project->cards.size(), 1u);
    EXPECT_EQ(valid.project->cards[0].alternativeCost.at("type").get<std::string>(), "life");
    EXPECT_EQ(valid.project->cards[0].alternativeCost.at("amount").get<int>(), 2);
    EXPECT_TRUE(valid.project->cards[0].toJSON().contains("alternative_cost"));

    auto legacy = projectWithCards(
        R"({ "id": "fireball", "name": "Fireball", "cost": 2, "effects": [] })");
    auto legacyLoaded = voyabon::core::loadProject(legacy);
    ASSERT_TRUE(legacyLoaded.valid);
    EXPECT_FALSE(legacyLoaded.project->cards[0].toJSON().contains("alternative_cost"));

    auto bad = projectWithCards(
        R"({ "id": "fireball", "name": "Fireball", "cost": 2,
             "alternative_cost": "life", "effects": [] })");
    auto invalid = voyabon::core::loadProject(bad);
    EXPECT_FALSE(invalid.valid);
    bool sawAlternative = false;
    for (const auto& error : invalid.errors) {
        if (error.code == "invalid-type" &&
            error.context.value("field", std::string()) == "alternative_cost") {
            sawAlternative = true;
        }
    }
    EXPECT_TRUE(sawAlternative);

    // The exported card schema requires non-empty type + integer amount;
    // core loading enforces the same structural contract (empty objects are
    // not silently treated as absent).
    auto emptyCost = projectWithCards(
        R"({ "id": "fireball", "name": "Fireball", "cost": 2,
             "alternative_cost": {}, "effects": [] })");
    auto invalidEmpty = voyabon::core::loadProject(emptyCost);
    EXPECT_FALSE(invalidEmpty.valid);
    bool sawEmpty = false;
    for (const auto& error : invalidEmpty.errors) {
        if (error.code == "missing-required-field" &&
            error.context.value("field", std::string()) == "alternative_cost.type") {
            sawEmpty = true;
        }
    }
    EXPECT_TRUE(sawEmpty);

    auto malformedFields = projectWithCards(
        R"({ "id": "fireball", "name": "Fireball", "cost": 2,
             "alternative_cost": { "type": 5, "amount": "two" }, "effects": [] })");
    auto invalidFields = voyabon::core::loadProject(malformedFields);
    EXPECT_FALSE(invalidFields.valid);
    bool sawMalformedType = false;
    for (const auto& error : invalidFields.errors) {
        if (error.code == "missing-required-field" &&
            error.context.value("field", std::string()) == "alternative_cost.type") {
            sawMalformedType = true;
        }
    }
    EXPECT_TRUE(sawMalformedType);

    auto badAmount = projectWithCards(
        R"({ "id": "fireball", "name": "Fireball", "cost": 2,
             "alternative_cost": { "type": "life", "amount": 0 }, "effects": [] })");
    auto invalidAmount = voyabon::core::loadProject(badAmount);
    EXPECT_FALSE(invalidAmount.valid);
    bool sawBadAmount = false;
    for (const auto& error : invalidAmount.errors) {
        if (error.code == "invalid-type" &&
            error.context.value("field", std::string()) == "alternative_cost.amount") {
            sawBadAmount = true;
        }
    }
    EXPECT_TRUE(sawBadAmount);

    fs::remove_all(root);
    fs::remove_all(legacy);
    fs::remove_all(bad);
    fs::remove_all(emptyCost);
    fs::remove_all(malformedFields);
    fs::remove_all(badAmount);
}

}  // namespace

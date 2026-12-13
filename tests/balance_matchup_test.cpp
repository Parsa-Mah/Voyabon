// voyabon-balance - seat-balanced matchup matrix tests (post-v1.0 Phase 4, P4.5).
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "voyabon/balance.hpp"
#include "voyabon/duel_config.hpp"
#include "voyabon/project.hpp"

namespace {

namespace balance = voyabon::balance;
namespace core = voyabon::core;
namespace duel = voyabon::duel;

namespace fs = std::filesystem;

core::EffectRecord effect(const std::string& type, std::int64_t amount) {
    return core::EffectRecord{type, nlohmann::json{{"amount", amount}}};
}

core::Project makeProject() {
    core::Project project;
    project.name = "MatchupTest";
    project.version = "1.0.0";
    project.matchConfig = core::MatchConfig{2, 64};
    project.cards.emplace_back("fireball", "Fireball", 4,
                               std::vector<core::EffectRecord>{effect("damage", 6)});
    project.cards.emplace_back("mend", "Mend", 2,
                               std::vector<core::EffectRecord>{effect("heal", 5)});
    project.cards.emplace_back("insight", "Insight", 1,
                               std::vector<core::EffectRecord>{effect("draw", 1)});
    project.decks.emplace_back("aggro", std::vector<core::Deck::Entry>{{"fireball", 8}});
    project.decks.emplace_back(
        "midrange", std::vector<core::Deck::Entry>{{"fireball", 4}, {"mend", 4}});
    project.decks.emplace_back("control",
                               std::vector<core::Deck::Entry>{{"mend", 6}, {"insight", 2}});
    return project;
}

duel::DuelConfig makeConfig() {
    duel::DuelConfig config;
    config.hp = 20;
    config.startingHand = 4;
    config.drawPerTurn = 1;
    config.startingMana = 4;
    config.manaPerTurn = 0;
    config.manaCap = 4;
    config.deckIds = {"aggro", "control"};
    return config;
}

const balance::MatchupCell* findCell(const balance::MatchupReport& report,
                                     const std::string& row, const std::string& column) {
    for (const auto& cell : report.cells) {
        if (cell.rowDeck == row && cell.columnDeck == column) return &cell;
    }
    return nullptr;
}

fs::path freshTempDir() {
    const fs::path dir = fs::temp_directory_path() / "voyabon-matchup-tests";
    std::error_code error;
    fs::remove_all(dir, error);
    fs::create_directories(dir, error);
    return dir;
}

TEST(MatchupMatrix, TwoDeckMatrixIsSeatBalancedAndDeterministic) {
    const auto project = makeProject();
    const auto config = makeConfig();

    balance::MatchupOptions options;
    options.matchesPerOrientation = 2;
    options.deckIds = {"aggro", "control"};

    const auto first = balance::runMatchupMatrix(project, config, options);
    ASSERT_TRUE(first.has_value()) << first.error().message;
    EXPECT_TRUE(first->allOk);
    EXPECT_EQ(first->totalMatches, 4u);
    ASSERT_EQ(first->cells.size(), 2u);
    EXPECT_EQ(first->decks, (std::vector<std::string>{"aggro", "control"}));

    const auto* left = findCell(*first, "aggro", "control");
    const auto* right = findCell(*first, "control", "aggro");
    ASSERT_NE(left, nullptr);
    ASSERT_NE(right, nullptr);
    EXPECT_EQ(left->matches, 4u);
    EXPECT_EQ(right->matches, 4u);
    EXPECT_EQ(left->rowWins, right->columnWins);
    EXPECT_EQ(left->columnWins, right->rowWins);
    EXPECT_EQ(left->rowWins + left->columnWins + left->timeouts, left->matches);
    EXPECT_EQ(left->averageTicksMilli, right->averageTicksMilli);
    EXPECT_EQ(first->deckMatches.at("aggro"), 4u);
    EXPECT_EQ(first->deckMatches.at("control"), 4u);

    const auto second = balance::runMatchupMatrix(project, config, options);
    ASSERT_TRUE(second.has_value()) << second.error().message;
    EXPECT_EQ(first->toJSON().dump(), second->toJSON().dump());
}

TEST(MatchupMatrix, MirrorsAreOptionalAndExcludedFromDeckRates) {
    const auto project = makeProject();
    const auto config = makeConfig();

    balance::MatchupOptions options;
    options.matchesPerOrientation = 1;
    options.deckIds = {"aggro", "midrange"};
    options.includeMirrors = true;

    const auto report = balance::runMatchupMatrix(project, config, options);
    ASSERT_TRUE(report.has_value()) << report.error().message;
    EXPECT_EQ(report->totalMatches, 1u * 2u + 1u * 2u);
    ASSERT_EQ(report->cells.size(), 4u);
    EXPECT_NE(findCell(*report, "aggro", "aggro"), nullptr);
    EXPECT_NE(findCell(*report, "midrange", "midrange"), nullptr);
    EXPECT_EQ(report->deckMatches.at("aggro"), 2u);
    EXPECT_EQ(report->deckMatches.at("midrange"), 2u);
}

TEST(MatchupMatrix, ThreeDeckMatrixHasSixOrderedCells) {
    const auto project = makeProject();
    const auto config = makeConfig();

    balance::MatchupOptions options;
    options.matchesPerOrientation = 1;

    const auto report = balance::runMatchupMatrix(project, config, options);
    ASSERT_TRUE(report.has_value()) << report.error().message;
    EXPECT_EQ(report->decks.size(), 3u);
    EXPECT_EQ(report->totalMatches, 6u);
    EXPECT_EQ(report->cells.size(), 6u);
    EXPECT_EQ(report->deckMatches.at("aggro"), 4u);
    EXPECT_EQ(report->deckMatches.at("control"), 4u);
    EXPECT_EQ(report->deckMatches.at("midrange"), 4u);
}

TEST(MatchupMatrix, RejectsInvalidOptions) {
    const auto project = makeProject();
    const auto config = makeConfig();

    balance::MatchupOptions unknown;
    unknown.deckIds = {"aggro", "ghost"};
    const auto unknownResult = balance::runMatchupMatrix(project, config, unknown);
    ASSERT_FALSE(unknownResult.has_value());
    EXPECT_EQ(unknownResult.error().code, "unknown-deck");

    balance::MatchupOptions noMatches;
    noMatches.matchesPerOrientation = 0;
    const auto noMatchesResult = balance::runMatchupMatrix(project, config, noMatches);
    ASSERT_FALSE(noMatchesResult.has_value());
    EXPECT_EQ(noMatchesResult.error().code, "invalid-matchup");

    balance::MatchupOptions singleDeck;
    singleDeck.deckIds = {"aggro"};
    const auto singleResult = balance::runMatchupMatrix(project, config, singleDeck);
    ASSERT_FALSE(singleResult.has_value());
    EXPECT_EQ(singleResult.error().code, "invalid-matchup");

    balance::MatchupOptions tooLarge;
    tooLarge.matchesPerOrientation = 10;
    tooLarge.maxMatches = 1;
    const auto tooLargeResult = balance::runMatchupMatrix(project, config, tooLarge);
    ASSERT_FALSE(tooLargeResult.has_value());
    EXPECT_EQ(tooLargeResult.error().code, "matchup-too-large");
}

TEST(MatchupMatrix, ReportWritesAtomically) {
    const auto project = makeProject();
    const auto config = makeConfig();

    balance::MatchupOptions options;
    options.matchesPerOrientation = 1;
    options.deckIds = {"aggro", "control"};

    const auto report = balance::runMatchupMatrix(project, config, options);
    ASSERT_TRUE(report.has_value()) << report.error().message;

    const fs::path dir = freshTempDir();
    const fs::path path = dir / "reports" / "matchup.json";
    ASSERT_TRUE(balance::writeMatchupReport(path, *report).has_value());
    ASSERT_TRUE(fs::exists(path));

    std::ifstream in(path);
    nlohmann::json json;
    in >> json;
    EXPECT_EQ(json.at("format_version").get<std::uint32_t>(), 1u);
    EXPECT_EQ(json.at("cells").size(), 2u);
    EXPECT_EQ(json.at("total_matches").get<std::uint64_t>(), 2u);
    in.close();  // Windows cannot remove the tree while the read handle is open.

    fs::remove_all(dir);
}

}  // namespace

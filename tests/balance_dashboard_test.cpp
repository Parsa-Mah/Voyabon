// voyabon-gui - headless balance dashboard model tests (post-v1.0 Phase 4, P4.3).
#include <cstdint>
#include <filesystem>
#include <system_error>

#include <gtest/gtest.h>

#include "balance_dashboard.hpp"
#include "voyabon/balance.hpp"

namespace {

namespace fs = std::filesystem;
namespace balance = voyabon::balance;
namespace gui = voyabon::gui;

fs::path cardforgeProject() {
    return fs::path(__FILE__).parent_path().parent_path() / "projects" / "cardforge";
}

fs::path freshTempDir() {
    const fs::path dir = fs::temp_directory_path() / "voyabon-balance-dashboard-tests";
    std::error_code error;
    fs::remove_all(dir, error);
    fs::create_directories(dir, error);
    return dir;
}

TEST(BalanceDashboard, RunsPollsExportsAndCompares) {
    const fs::path dir = freshTempDir();
    const fs::path reportPath = dir / "reports" / "balance.json";

    gui::BalanceDashboard dashboard;
    dashboard.start(cardforgeProject(), 2, 1);
    EXPECT_TRUE(dashboard.busy());
    dashboard.wait();

    EXPECT_FALSE(dashboard.busy());
    ASSERT_TRUE(dashboard.hasReport()) << dashboard.error();
    EXPECT_TRUE(dashboard.error().empty());
    EXPECT_EQ(dashboard.report()->matches, 2u);
    EXPECT_EQ(dashboard.report()->project, "CardForge");
    EXPECT_EQ(dashboard.delta(), nullptr);

    dashboard.start(cardforgeProject(), 2, 1);
    dashboard.wait();
    ASSERT_TRUE(dashboard.hasReport());
    ASSERT_NE(dashboard.delta(), nullptr);
    ASSERT_NE(dashboard.comparisonBaseline(), nullptr);
    EXPECT_EQ(dashboard.comparisonBaseline()->matches, 2u);
    EXPECT_TRUE(dashboard.delta()->comparable);

    ASSERT_TRUE(dashboard.exportReport(reportPath)) << dashboard.error();
    ASSERT_TRUE(fs::exists(reportPath));
    const auto loaded = balance::readBalanceReport(reportPath);
    ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
    EXPECT_EQ(loaded->toJSON().dump(), dashboard.report()->toJSON().dump());

    ASSERT_TRUE(dashboard.loadBaseline(reportPath)) << dashboard.error();
    ASSERT_NE(dashboard.baseline(), nullptr);
    EXPECT_EQ(dashboard.baseline()->matches, 2u);
    ASSERT_NE(dashboard.delta(), nullptr);
    EXPECT_TRUE(dashboard.delta()->comparable);

    fs::remove_all(dir);
}

TEST(BalanceDashboard, RunsAndExportsMatchupMatrix) {
    const fs::path dir = freshTempDir();
    const fs::path reportPath = dir / "reports" / "matchup.json";

    gui::BalanceDashboard dashboard;
    balance::MatchupOptions options;
    options.matchesPerOrientation = 1;
    dashboard.startMatchup(cardforgeProject(), options);
    EXPECT_TRUE(dashboard.matchupBusy());
    dashboard.wait();

    EXPECT_FALSE(dashboard.matchupBusy());
    ASSERT_TRUE(dashboard.hasMatchup()) << dashboard.matchupError();
    EXPECT_TRUE(dashboard.matchupError().empty());
    EXPECT_EQ(dashboard.matchupReport()->decks.size(), 2u);
    EXPECT_EQ(dashboard.matchupReport()->cells.size(), 2u);
    EXPECT_EQ(dashboard.matchupReport()->totalMatches, 2u);

    ASSERT_TRUE(dashboard.exportMatchup(reportPath)) << dashboard.matchupError();
    ASSERT_TRUE(fs::exists(reportPath));

    fs::remove_all(dir);
}

TEST(BalanceDashboard, ReportsStructuredErrors) {
    gui::BalanceDashboard badProject;
    badProject.start("/tmp/voyabon-dashboard-missing-project", 1, 1);
    badProject.wait();
    EXPECT_FALSE(badProject.busy());
    EXPECT_FALSE(badProject.hasReport());
    EXPECT_FALSE(badProject.error().empty());

    gui::BalanceDashboard badMatches;
    badMatches.start(cardforgeProject(), 0, 1);
    EXPECT_FALSE(badMatches.busy());
    EXPECT_FALSE(badMatches.error().empty());
}

}  // namespace

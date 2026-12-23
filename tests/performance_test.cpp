// voyabon-performance - Phase 5 performance budgets (EV-54).
//
// These are regression guards, not microbenchmarks: they run deterministic
// workloads from the showcase project and fail only on a gross regression.
// Budgets are deliberately generous so sanitizer builds and loaded machines
// stay green; the measured values are recorded for inspection.
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>

#include "voyabon/project_session.hpp"
#include "voyabon/replay.hpp"

namespace {

namespace fs = std::filesystem;

using Clock = std::chrono::steady_clock;

double elapsedMilliseconds(Clock::time_point start) {
    const auto elapsed = Clock::now() - start;
    return std::chrono::duration<double, std::milli>(elapsed).count();
}

std::string perfProjectPath() {
    const char* path = std::getenv("PERF_PROJECT");
    return path != nullptr ? std::string(path) : std::string();
}

/// The workspace can live on a slow WSL drive; copy the showcase to the local
/// temp filesystem so the budget measures the loader, not 9p file I/O. Each
/// call gets a unique directory so parallel test processes cannot collide.
fs::path localProjectCopy(const std::string& source) {
    static std::atomic<int> counter{0};
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path destination =
        fs::temp_directory_path() /
        ("voyabon-perf-project-" + std::to_string(stamp) + "-" +
         std::to_string(counter.fetch_add(1)));
    std::error_code error;
    fs::remove_all(destination, error);
    error.clear();
    fs::copy(source, destination,
             fs::copy_options::recursive | fs::copy_options::overwrite_existing, error);
    if (error) return {};
    return destination;
}

}  // namespace

TEST(Performance, ProjectLoadBudget) {
    const std::string projectPath = perfProjectPath();
    ASSERT_FALSE(projectPath.empty()) << "PERF_PROJECT is not set";
    const fs::path local = localProjectCopy(projectPath);
    ASSERT_FALSE(local.empty()) << "could not copy the project to the temp filesystem";

    constexpr int kIterations = 200;
    // Hosted windows-2025 runners take ~1.1-1.2 s for 200 loads; keep the
    // gross-regression budget generous enough for loaded CI machines.
    constexpr double kBudgetMs = 4000.0;

    bool allValid = true;
    const auto start = Clock::now();
    for (int i = 0; i < kIterations; ++i) {
        const auto session = voyabon::duel::loadProjectSession(local);
        if (!session.valid || !session.project.has_value() || !session.config.has_value()) {
            allValid = false;
            break;
        }
    }
    const double milliseconds = elapsedMilliseconds(start);

    RecordProperty("iterations", kIterations);
    RecordProperty("elapsed_ms", static_cast<int>(milliseconds));
    RecordProperty("budget_ms", static_cast<int>(kBudgetMs));
    EXPECT_TRUE(allValid);
    EXPECT_LT(milliseconds, kBudgetMs) << kIterations << " project loads took " << milliseconds
                                       << " ms (budget " << kBudgetMs << " ms)";

    std::error_code ignored;
    fs::remove_all(local, ignored);
}

TEST(Performance, MassSimulationThroughputBudget) {
    const std::string projectPath = perfProjectPath();
    ASSERT_FALSE(projectPath.empty()) << "PERF_PROJECT is not set";
    const fs::path local = localProjectCopy(projectPath);
    ASSERT_FALSE(local.empty()) << "could not copy the project to the temp filesystem";

    const auto session = voyabon::duel::loadProjectSession(local);
    ASSERT_TRUE(session.valid);
    ASSERT_TRUE(session.project.has_value());
    ASSERT_TRUE(session.config.has_value());

    constexpr std::uint32_t kMatches = 64;
    constexpr std::uint32_t kJobs = 2;
    constexpr double kBudgetMs = 2000.0;

    const auto start = Clock::now();
    const auto result =
        voyabon::replay::runSimulation(*session.project, *session.config, kMatches, kJobs);
    const double milliseconds = elapsedMilliseconds(start);
    const double matchesPerSecond = milliseconds > 0.0 ? kMatches * 1000.0 / milliseconds : 0.0;

    RecordProperty("matches", static_cast<int>(kMatches));
    RecordProperty("elapsed_ms", static_cast<int>(milliseconds));
    RecordProperty("matches_per_second", static_cast<int>(matchesPerSecond));
    RecordProperty("budget_ms", static_cast<int>(kBudgetMs));
    EXPECT_TRUE(result.allOk);
    ASSERT_EQ(result.matches, kMatches);
    EXPECT_GT(result.totalActions, 0u);
    EXPECT_LT(milliseconds, kBudgetMs)
        << kMatches << " matches took " << milliseconds << " ms (budget " << kBudgetMs << " ms)";

    std::error_code ignored;
    fs::remove_all(local, ignored);
}

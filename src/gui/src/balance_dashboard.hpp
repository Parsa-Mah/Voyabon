// voyabon-gui - headless balance dashboard model (post-v1.0 Phase 4, P4.3).
//
// The dashboard owns one background balance run, one matchup run, the last
// report, and an optional baseline (a previously exported report or the
// previous run). It has no ImGui/SDL dependency, so the run/poll/export/
// compare behavior is testable without a display. Project mutation remains in
// the typed API.
#pragma once

#include <cstdint>
#include <filesystem>
#include <future>
#include <optional>
#include <string>

#include "voyabon/api.hpp"
#include "voyabon/balance.hpp"

namespace voyabon::gui {

/// GUI-side cap for one interactive run (CLI/API allow the full 1M cap).
inline constexpr std::uint32_t kMaxDashboardMatches = 4096;

class BalanceDashboard {
public:
    /// Start a background run against the saved project. Returns immediately;
    /// poll() publishes the result. Rejected while another balance run is in
    /// flight; matchup runs are independent.
    void start(const std::filesystem::path& projectPath, std::uint32_t matches,
               std::uint32_t jobs,
               std::optional<std::filesystem::path> logPath = std::nullopt);

    /// Start a background matchup matrix run (independent of the balance run).
    void startMatchup(const std::filesystem::path& projectPath,
                      const balance::MatchupOptions& options);

    /// Publish finished runs. Safe to call every frame.
    void poll();

    /// Block until the current run(s) finish (tests/headless callers).
    void wait();

    bool busy() const { return future_.has_value() || matchupFuture_.has_value(); }
    bool balanceBusy() const { return future_.has_value(); }
    bool matchupBusy() const { return matchupFuture_.has_value(); }
    bool hasReport() const { return report_.has_value(); }
    bool hasMatchup() const { return matchupReport_.has_value(); }
    const balance::BalanceReport* report() const { return report_ ? &*report_ : nullptr; }
    const balance::BalanceDelta* delta() const { return delta_ ? &*delta_ : nullptr; }
    const balance::BalanceReport* baseline() const { return baseline_ ? &*baseline_ : nullptr; }
    const balance::BalanceReport* previous() const { return previous_ ? &*previous_ : nullptr; }
    const balance::BalanceReport* comparisonBaseline() const {
        return baseline_ ? &*baseline_ : (previous_ ? &*previous_ : nullptr);
    }
    const balance::MatchupReport* matchupReport() const {
        return matchupReport_ ? &*matchupReport_ : nullptr;
    }
    const std::string& error() const { return error_; }
    const std::string& status() const { return status_; }
    const std::string& matchupError() const { return matchupError_; }
    const std::string& matchupStatus() const { return matchupStatus_; }

    /// Load an exported report as the explicit baseline. Recomputes the delta
    /// when a current report is already present.
    bool loadBaseline(const std::filesystem::path& path);

    /// Atomically write the current report (JSON) to `path`.
    bool exportReport(const std::filesystem::path& path);

    /// Atomically write the current matchup report (JSON) to `path`.
    bool exportMatchup(const std::filesystem::path& path);

    void clearReport();
    void clearMatchup();

    // UI-owned options, shared by the panel and tests.
    std::uint32_t matches = 64;
    std::uint32_t jobs = 0;
    std::string reportPath;
    std::string baselinePath;
    bool writeLog = false;
    std::string logPath;

    std::uint32_t matchupMatches = 8;
    bool matchupMirrors = false;
    std::string matchupReportPath;

private:
    void updateDelta();

    std::optional<std::future<api::Result<balance::BalanceReport>>> future_;
    std::optional<std::future<api::Result<balance::MatchupReport>>> matchupFuture_;
    std::optional<balance::BalanceReport> report_;
    std::optional<balance::BalanceReport> previous_;
    std::optional<balance::BalanceReport> baseline_;
    std::optional<balance::BalanceDelta> delta_;
    std::optional<balance::MatchupReport> matchupReport_;
    std::string error_;
    std::string status_;
    std::string matchupError_;
    std::string matchupStatus_;
};

}  // namespace voyabon::gui

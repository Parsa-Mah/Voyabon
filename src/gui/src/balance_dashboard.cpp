// voyabon-gui - headless balance dashboard model implementation.
#include "balance_dashboard.hpp"

#include <chrono>
#include <exception>
#include <utility>

namespace voyabon::gui {

void BalanceDashboard::start(const std::filesystem::path& projectPath, std::uint32_t matchCount,
                             std::uint32_t jobCount,
                             std::optional<std::filesystem::path> logPath) {
    if (future_.has_value()) {
        error_ = "a balance run is already in progress";
        return;
    }
    if (projectPath.empty()) {
        error_ = "no project path";
        return;
    }
    if (matchCount == 0 || matchCount > kMaxDashboardMatches) {
        error_ = "matches must be in [1, 4096]";
        return;
    }

    error_.clear();
    status_ = "running...";
    future_.emplace(std::async(std::launch::async,
                               [projectPath, matchCount, jobCount, logPath]() {
                                   api::Client client(projectPath);
                                   return client.balance(matchCount, jobCount, std::nullopt,
                                                         logPath);
                               }));
}

void BalanceDashboard::startMatchup(const std::filesystem::path& projectPath,
                                    const balance::MatchupOptions& options) {
    if (matchupFuture_.has_value()) {
        matchupError_ = "a matchup run is already in progress";
        return;
    }
    if (projectPath.empty()) {
        matchupError_ = "no project path";
        return;
    }

    matchupError_.clear();
    matchupStatus_ = "running matrix...";
    matchupFuture_.emplace(std::async(
        std::launch::async, [projectPath, options]() {
            api::Client client(projectPath);
            return client.matchup(options);
        }));
}

void BalanceDashboard::poll() {
    if (future_.has_value() &&
        future_->wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        api::Result<balance::BalanceReport> result = [&]() {
            try {
                return future_->get();
            } catch (const std::exception& error) {
                return api::Result<balance::BalanceReport>(
                    std::unexpected(api::ApiError::make("balance-error", error.what())));
            }
        }();
        future_.reset();

        if (!result.has_value()) {
            error_ = result.error().firstMessage();
            status_.clear();
        } else {
            previous_ = report_;
            report_ = std::move(*result);
            error_.clear();
            status_ = "report ready";
            updateDelta();
        }
    }

    if (matchupFuture_.has_value() &&
        matchupFuture_->wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        api::Result<balance::MatchupReport> result = [&]() {
            try {
                return matchupFuture_->get();
            } catch (const std::exception& error) {
                return api::Result<balance::MatchupReport>(
                    std::unexpected(api::ApiError::make("matchup-error", error.what())));
            }
        }();
        matchupFuture_.reset();

        if (!result.has_value()) {
            matchupError_ = result.error().firstMessage();
            matchupStatus_.clear();
        } else {
            matchupReport_ = std::move(*result);
            matchupError_.clear();
            matchupStatus_ = "matrix ready";
        }
    }
}

void BalanceDashboard::wait() {
    if (future_.has_value()) future_->wait();
    if (matchupFuture_.has_value()) matchupFuture_->wait();
    poll();
}

void BalanceDashboard::updateDelta() {
    const balance::BalanceReport* base = comparisonBaseline();
    if (base == nullptr || !report_.has_value()) {
        delta_.reset();
        return;
    }
    delta_ = balance::compareBalance(*base, *report_);
}

bool BalanceDashboard::loadBaseline(const std::filesystem::path& path) {
    auto loaded = balance::readBalanceReport(path);
    if (!loaded.has_value()) {
        error_ = loaded.error().message;
        return false;
    }
    baseline_ = std::move(*loaded);
    baselinePath = path.string();
    error_.clear();
    status_ = "baseline loaded";
    updateDelta();
    return true;
}

bool BalanceDashboard::exportReport(const std::filesystem::path& path) {
    if (!report_.has_value()) {
        error_ = "no report to export";
        return false;
    }
    auto wrote = balance::writeBalanceReport(path, *report_);
    if (!wrote.has_value()) {
        error_ = wrote.error().message;
        return false;
    }
    reportPath = path.string();
    error_.clear();
    status_ = "report written to " + path.string();
    return true;
}

bool BalanceDashboard::exportMatchup(const std::filesystem::path& path) {
    if (!matchupReport_.has_value()) {
        matchupError_ = "no matchup report to export";
        return false;
    }
    auto wrote = balance::writeMatchupReport(path, *matchupReport_);
    if (!wrote.has_value()) {
        matchupError_ = wrote.error().message;
        return false;
    }
    matchupReportPath = path.string();
    matchupError_.clear();
    matchupStatus_ = "matrix written to " + path.string();
    return true;
}

void BalanceDashboard::clearReport() {
    report_.reset();
    previous_.reset();
    delta_.reset();
    error_.clear();
    status_.clear();
}

void BalanceDashboard::clearMatchup() {
    matchupReport_.reset();
    matchupError_.clear();
    matchupStatus_.clear();
}

}  // namespace voyabon::gui

// voyabon-cli - project, replay, simulation, and balance commands.
#include "cli_internal.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/api.hpp"
#include "voyabon/platform.hpp"

namespace voyabon::cli {

int schemaCommand(const std::string& kind) {
    voyabon::api::Client client(".");
    auto schema = client.schema(kind);
    if (!schema.has_value()) {
        std::cout << "error: " << schema.error().firstMessage() << "\n";
        return 2;
    }
    std::cout << schema->dump(2) << std::endl;
    return 0;
}

int validateCommand(const std::string& projectPath) {
    voyabon::api::Client client(projectPath);
    const auto summary = client.inspect();

    nlohmann::json output = nlohmann::json::object();
    output["valid"] = summary.valid;
    output["errors"] = nlohmann::json::array();
    for (const auto& error : summary.errors)
        output["errors"].push_back(error.toJSON());
    std::cout << output.dump(2) << std::endl;
    return summary.valid ? 0 : 1;
}

int initCommand(const std::string& directory, const std::string& name) {
    auto result = voyabon::api::initProject(directory, name);
    if (!result.has_value()) {
        std::cout << errorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << result->toJSON().dump(2) << std::endl;
    return 0;
}

int compileCommand(const std::string& projectPath) {
    voyabon::api::Client client(projectPath);
    auto result = client.compile();
    if (!result.has_value()) {
        std::cout << errorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << result->toJSON().dump(2) << std::endl;
    return result->valid ? 0 : 1;
}

int checkCommand(const std::string& projectPath, bool compile, bool simulate) {
    voyabon::api::Client client(projectPath);
    voyabon::agent::CheckOptions options;
    options.compile = compile;
    options.simulate = simulate;

    auto report = client.check(options);
    if (!report.has_value()) {
        std::cout << errorOutput(report.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << report->toJSON().dump(2) << std::endl;
    return report->ok ? 0 : 1;
}

int runCommand(const std::string& projectPath) {
    voyabon::api::Client client(projectPath);
    auto summary = client.run();
    if (!summary.has_value()) {
        std::cout << errorOutput(summary.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << summary->toJSON().dump(2) << std::endl;
    return summary->ok ? 0 : 1;
}

std::filesystem::path defaultPlayerBinary() {
    auto executable = voyabon::platform::currentExecutablePath();
    if (!executable.has_value()) return {};
    const std::filesystem::path directory = executable->parent_path();
    const std::string filename = "voyabon-player" + executable->extension().string();
    const std::vector<std::filesystem::path> candidates = {
        directory / filename,
        directory.parent_path() / "player" / filename,
    };
    std::error_code error;
    for (const auto& candidate : candidates) {
        if (std::filesystem::is_regular_file(candidate, error) && !error) return candidate;
        error.clear();
    }
    return candidates.front();
}

int buildCommand(const std::string& projectPath, const std::string& playerPath) {
    voyabon::api::Client client(projectPath);
    voyabon::api::PackageOptions options;
    options.outputRoot = "build";
    options.playerBinary =
        playerPath.empty() ? defaultPlayerBinary() : std::filesystem::path(playerPath);
    auto result = client.buildPackage(options);
    if (!result.has_value()) {
        std::cout << errorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }
    nlohmann::json output = result->toJSON();
    output["valid"] = true;
    std::cout << output.dump(2) << std::endl;
    return 0;
}

std::string defaultLogPath() {
    return "replays.jsonl";
}

int archiveCommand(const std::string& projectPath, const std::string& logPath) {
    voyabon::api::Client client(projectPath);
    auto outcome = client.archive(logPath);
    if (!outcome.has_value()) {
        std::cout << errorOutput(outcome.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json output = nlohmann::json::object();
    output["valid"] = outcome->summary.ok;
    output["match_id"] = outcome->matchId;
    output["archive"] = logPath;
    if (!outcome->summary.ok) {
        output["errors"] = nlohmann::json::array({outcome->summary.error.toJSON()});
    } else {
        output["winner"] = outcome->summary.winner;
        output["reason"] = outcome->summary.reason;
        output["turn_count"] = outcome->summary.state.tickCount;
    }
    std::cout << output.dump(2) << std::endl;
    return outcome->summary.ok ? 0 : 1;
}

int replayCommand(const std::string& logPath, const std::string& projectPath,
                  const std::string& matchId, std::uint64_t toTick) {
    voyabon::api::Client client(projectPath);
    auto state = client.replay(logPath, matchId, toTick);
    if (!state.has_value()) {
        std::cout << errorOutput(state.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json output = nlohmann::json::object();
    output["valid"] = true;
    output["match_id"] = matchId;
    output["to_tick"] = toTick;
    output["state"] = state->toJSON();
    std::cout << output.dump(2) << std::endl;
    return 0;
}

int replayVerifyCommand(const std::string& logPath, const std::string& projectPath,
                        const std::string& matchId) {
    voyabon::api::Client client(projectPath);
    auto diagnosis = client.diagnoseReplay(logPath, matchId);
    if (!diagnosis.has_value()) {
        std::cout << errorOutput(diagnosis.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json output = diagnosis->toJSON();
    output["valid"] = diagnosis->ok;
    output["project"] = projectPath;
    output["log"] = logPath;
    std::cout << output.dump(2) << std::endl;
    return diagnosis->ok ? 0 : 1;
}

int replayDiffCommand(const std::string& logPath, const std::string& otherLogPath,
                      const std::string& projectPath, const std::string& matchId,
                      const std::string& otherMatchId) {
    voyabon::api::Client client(projectPath);
    auto diagnosis = client.diagnoseReplay(logPath, matchId, otherLogPath, otherMatchId);
    if (!diagnosis.has_value()) {
        std::cout << errorOutput(diagnosis.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json output = diagnosis->toJSON();
    output["valid"] = diagnosis->ok;
    output["project"] = projectPath;
    output["log"] = logPath;
    output["other_log"] = otherLogPath;
    std::cout << output.dump(2) << std::endl;
    return diagnosis->ok ? 0 : 1;
}

int simulateCommand(const std::string& projectPath, std::uint32_t matches, std::uint32_t jobs,
                    const std::string& logPath) {
    voyabon::api::Client client(projectPath);
    const auto logOption =
        logPath.empty() ? std::nullopt : std::optional<std::filesystem::path>(logPath);

    auto started = std::chrono::steady_clock::now();
    auto result = client.simulate(matches, jobs, std::nullopt, logOption);
    auto elapsed = std::chrono::steady_clock::now() - started;

    if (!result.has_value()) {
        std::cout << errorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json output = result->toJSON();
    output["valid"] = result->allOk;
    std::cout << output.dump(2) << std::endl;

    const double seconds = std::chrono::duration<double>(elapsed).count();
    if (result->matches > 0 && seconds > 0.0) {
        std::cerr << "throughput: " << (result->matches / seconds) << " matches/sec "
                  << "(" << result->totalActions << " actions in " << seconds << "s)" << std::endl;
    }
    return result->allOk ? 0 : 1;
}

int balanceCommand(const std::string& projectPath, std::uint32_t matches, std::uint32_t jobs,
                   const std::string& baselinePath, const std::string& reportPath,
                   const std::string& logPath) {
    voyabon::api::Client client(projectPath);
    const auto logOption =
        logPath.empty() ? std::nullopt : std::optional<std::filesystem::path>(logPath);

    auto report = client.balance(matches, jobs, std::nullopt, logOption);
    if (!report.has_value()) {
        std::cout << errorOutput(report.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json output = report->toJSON();
    if (!baselinePath.empty()) {
        auto baseline = voyabon::balance::readBalanceReport(baselinePath);
        if (!baseline.has_value()) {
            std::cout << errorOutput(voyabon::api::ApiError(baseline.error())).dump(2) << std::endl;
            return 1;
        }
        output["comparison"] = voyabon::balance::compareBalance(*baseline, *report).toJSON();
    }
    if (!reportPath.empty()) {
        auto wrote = voyabon::balance::writeBalanceReport(reportPath, *report);
        if (!wrote.has_value()) {
            std::cout << errorOutput(voyabon::api::ApiError(wrote.error())).dump(2) << std::endl;
            return 1;
        }
        output["report"] = reportPath;
    }

    std::cout << output.dump(2) << std::endl;
    return report->allOk ? 0 : 1;
}

int matchupCommand(const std::string& projectPath, const voyabon::balance::MatchupOptions& options,
                   const std::string& reportPath) {
    voyabon::api::Client client(projectPath);
    auto report = client.matchup(options);
    if (!report.has_value()) {
        std::cout << errorOutput(report.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json output = report->toJSON();
    if (!reportPath.empty()) {
        auto wrote = voyabon::balance::writeMatchupReport(reportPath, *report);
        if (!wrote.has_value()) {
            std::cout << errorOutput(voyabon::api::ApiError(wrote.error())).dump(2) << std::endl;
            return 1;
        }
        output["report"] = reportPath;
    }

    std::cout << output.dump(2) << std::endl;
    return report->allOk ? 0 : 1;
}

int sensitivityCommand(const std::string& projectPath, std::uint32_t matches, std::uint32_t jobs,
                       const std::vector<std::string>& cardIds) {
    voyabon::api::Client client(projectPath);
    auto report = client.sensitivity(matches, jobs, cardIds);
    if (!report.has_value()) {
        std::cout << errorOutput(report.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << report->toJSON().dump(2) << std::endl;
    return report->allOk ? 0 : 1;
}

int indexCommand(const std::string& projectPath) {
    voyabon::api::Client client(projectPath);
    auto index = client.projectIndex();
    if (!index.has_value()) {
        std::cout << errorOutput(index.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << index->toJSON().dump(2) << std::endl;
    return index->ok() ? 0 : 1;
}

namespace {

int printFileError(const std::string& code, const std::string& message) {
    nlohmann::json output = nlohmann::json::object();
    output["valid"] = false;
    output["errors"] = nlohmann::json::array({nlohmann::json{
        {"code", code}, {"message", message}, {"context", nlohmann::json::object()}}});
    std::cout << output.dump(2) << std::endl;
    return 1;
}

bool loadFormatRulesFile(const std::string& path, std::optional<voyabon::duel::FormatRules>& rules,
                         std::string& error) {
    rules.reset();
    if (path.empty()) return true;
    auto json = readJsonFile(path, error);
    if (!json.has_value()) return false;
    auto parsed = voyabon::duel::FormatRules::fromJSON(*json);
    if (!parsed.has_value()) {
        error = parsed.error().message;
        return false;
    }
    rules = *parsed;
    return true;
}

bool loadSideboardsFile(const std::string& path,
                        std::array<std::vector<voyabon::duel::SideboardPlan>, 2>& sideboards,
                        std::string& error) {
    if (path.empty()) return true;
    auto json = readJsonFile(path, error);
    if (!json.has_value()) return false;
    if (!json->is_array() || json->size() != 2) {
        error = "sideboards file must be a JSON array of two seat plan arrays";
        return false;
    }
    for (std::size_t seat = 0; seat < 2; ++seat) {
        const auto& plans = (*json)[seat];
        if (!plans.is_array()) {
            error = "sideboards[" + std::to_string(seat) + "] must be an array";
            return false;
        }
        for (std::size_t index = 0; index < plans.size(); ++index) {
            auto plan = voyabon::duel::SideboardPlan::fromJSON(plans[index]);
            if (!plan.has_value()) {
                error = "sideboards[" + std::to_string(seat) + "][" + std::to_string(index) +
                        "]: " + plan.error().message;
                return false;
            }
            sideboards[seat].push_back(std::move(*plan));
        }
    }
    return true;
}

}  // namespace

int formatCheckCommand(const std::string& projectPath, const std::string& deckId,
                       const std::string& rulesPath) {
    std::optional<voyabon::duel::FormatRules> rules;
    std::string error;
    if (!loadFormatRulesFile(rulesPath, rules, error)) {
        return printFileError("invalid-format-rules", error);
    }
    voyabon::api::Client client(projectPath);
    auto validation =
        client.validateDeckFormat(deckId, rules.value_or(voyabon::duel::FormatRules{}));
    if (!validation.has_value()) {
        std::cout << errorOutput(validation.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << validation->toJSON().dump(2) << std::endl;
    return validation->valid ? 0 : 1;
}

int seriesCommand(const std::string& projectPath, std::uint32_t bestOf,
                  std::optional<std::uint64_t> seed, const std::string& rulesPath,
                  const std::string& sideboardsPath) {
    voyabon::duel::SeriesOptions options;
    options.bestOf = bestOf;
    options.seedHashOverride = seed;
    std::string error;
    if (!loadFormatRulesFile(rulesPath, options.formatRules, error)) {
        return printFileError("invalid-format-rules", error);
    }
    if (!loadSideboardsFile(sideboardsPath, options.sideboards, error)) {
        return printFileError("invalid-sideboards", error);
    }
    voyabon::api::Client client(projectPath);
    auto result = client.runSeries(options);
    if (!result.has_value()) {
        std::cout << errorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << result->toJSON().dump(2) << std::endl;
    return result->ok ? 0 : 1;
}

int sealedCommand(const std::string& projectPath, const voyabon::duel::SealedOptions& options) {
    voyabon::api::Client client(projectPath);
    auto result = client.sealedPools(options);
    if (!result.has_value()) {
        std::cout << errorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << result->toJSON().dump(2) << std::endl;
    return 0;
}

int draftCommand(const std::string& projectPath, const voyabon::duel::DraftOptions& options) {
    voyabon::api::Client client(projectPath);
    auto result = client.draftPools(options);
    if (!result.has_value()) {
        std::cout << errorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << result->toJSON().dump(2) << std::endl;
    return 0;
}

int tournamentCommand(const std::string& projectPath, std::uint32_t bestOf,
                      std::optional<std::uint64_t> seed, const std::string& rulesPath,
                      const std::vector<std::string>& deckIds) {
    voyabon::duel::TournamentOptions options;
    options.bestOf = bestOf;
    options.seedHashOverride = seed;
    options.deckIds = deckIds;
    std::string error;
    if (!loadFormatRulesFile(rulesPath, options.formatRules, error)) {
        return printFileError("invalid-format-rules", error);
    }
    voyabon::api::Client client(projectPath);
    auto result = client.runTournament(options);
    if (!result.has_value()) {
        std::cout << errorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }
    std::cout << result->toJSON().dump(2) << std::endl;
    return result->ok ? 0 : 1;
}

}  // namespace voyabon::cli

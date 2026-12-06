// voyabon-balance - seat-balanced matchup matrix implementation.
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "voyabon/balance.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/rules.hpp"

namespace voyabon::balance {
namespace {

struct PairOutcome {
    std::uint64_t matches = 0;
    std::uint64_t rowWins = 0;
    std::uint64_t columnWins = 0;
    std::uint64_t timeouts = 0;
    std::uint64_t failed = 0;
    std::uint64_t totalTicks = 0;
    bool allOk = true;
};

std::expected<PairOutcome, core::ErrorRecord> runPair(const core::Project& project,
                                                      const duel::DuelConfig& baseConfig,
                                                      const std::string& rowDeck,
                                                      const std::string& columnDeck,
                                                      std::uint32_t matches, std::uint32_t jobs,
                                                      std::uint64_t seed) {
    duel::DuelConfig config = baseConfig;
    config.deckIds = {rowDeck, columnDeck};

    const auto errors = duel::validateDuelConfig(project, config);
    if (!errors.empty()) {
        return std::unexpected(core::ErrorRecord(
            "invalid-matchup",
            "deck pairing is not valid: " + rowDeck + " vs " + columnDeck + ": " +
                errors.front().message,
            nlohmann::json{{"row_deck", rowDeck},
                           {"column_deck", columnDeck},
                           {"underlying_code", errors.front().code}}));
    }

    const auto simulation = replay::runSimulation(project, config, matches, jobs, std::nullopt,
                                                  seed);
    PairOutcome outcome;
    outcome.matches = simulation.matches;
    outcome.allOk = simulation.allOk;
    for (const auto& result : simulation.results) {
        outcome.totalTicks += result.summary.state.tickCount;
        if (!result.summary.ok) {
            ++outcome.failed;
            continue;
        }
        if (result.summary.winner == "player-1") {
            ++outcome.rowWins;
        } else if (result.summary.winner == "player-2") {
            ++outcome.columnWins;
        } else {
            ++outcome.timeouts;
        }
    }
    return outcome;
}

std::uint64_t pairSeed(std::uint64_t projectSeed, const std::string& row,
                       const std::string& column, std::uint32_t orientation) {
    return core::fnv1a64("matchup|" + core::formatHashHex(projectSeed) + "|" + row + "|" +
                         column + "|" + std::to_string(orientation));
}

std::string formatRate(std::uint64_t wins, std::uint64_t matches) {
    if (matches == 0) return "n/a";
    const std::uint64_t perMille = (wins * 1000) / matches;
    return std::to_string(perMille / 10) + "." + std::to_string(perMille % 10) + "%";
}

std::expected<MatchupReport, core::ErrorRecord>
matchupError(const std::string& code, const std::string& message,
             nlohmann::json context = nlohmann::json({})) {
    return std::unexpected(core::ErrorRecord(code, message, std::move(context)));
}

}  // namespace

nlohmann::json MatchupCell::toJSON() const {
    return nlohmann::json{{"row_deck", rowDeck},
                          {"column_deck", columnDeck},
                          {"matches", matches},
                          {"row_wins", rowWins},
                          {"column_wins", columnWins},
                          {"timeouts", timeouts},
                          {"average_ticks_milli", averageTicksMilli}};
}

nlohmann::json MatchupReport::toJSON() const {
    nlohmann::json cellsJson = nlohmann::json::array();
    for (const auto& cell : cells) cellsJson.push_back(cell.toJSON());

    nlohmann::json json = nlohmann::json::object();
    json["format_version"] = formatVersion;
    json["project"] = project;
    json["version"] = projectVersion;
    json["decks"] = decks;
    json["matches_per_orientation"] = matchesPerOrientation;
    json["total_matches"] = totalMatches;
    json["failed_matches"] = failedMatches;
    json["all_ok"] = allOk;
    json["deck_wins"] = deckWins;
    json["deck_matches"] = deckMatches;
    json["cells"] = std::move(cellsJson);
    json["summary"] = summary;
    return json;
}

std::expected<MatchupReport, core::ErrorRecord>
runMatchupMatrix(const core::Project& project, const duel::DuelConfig& config,
                 const MatchupOptions& options) {
    if (project.matchConfig.players != 2) {
        return matchupError("unsupported-players",
                            "matchup matrices require a two-player duel configuration",
                            nlohmann::json{{"players", project.matchConfig.players}});
    }
    if (options.matchesPerOrientation == 0 ||
        options.matchesPerOrientation > kMaxMatchupMatchesPerOrientation) {
        return matchupError(
            "invalid-matchup",
            "'matchesPerOrientation' must be in [1, 10000]",
            nlohmann::json{{"matches_per_orientation", options.matchesPerOrientation}});
    }
    if (options.maxMatches == 0) {
        return matchupError("invalid-matchup", "'maxMatches' must be >= 1");
    }

    std::set<std::string> projectDeckIds;
    for (const auto& deck : project.decks) projectDeckIds.insert(deck.id);

    std::set<std::string> selected;
    if (options.deckIds.empty()) {
        selected = projectDeckIds;
    } else {
        for (const auto& deckId : options.deckIds) {
            if (projectDeckIds.find(deckId) == projectDeckIds.end()) {
                return matchupError("unknown-deck", "unknown deck id: " + deckId,
                                    nlohmann::json{{"deck_id", deckId}});
            }
            if (!selected.insert(deckId).second) {
                return matchupError("invalid-matchup", "duplicate deck id: " + deckId,
                                    nlohmann::json{{"deck_id", deckId}});
            }
        }
    }

    std::vector<std::string> decks(selected.begin(), selected.end());
    if (decks.empty()) {
        return matchupError("invalid-matchup", "the project has no decks");
    }
    if (decks.size() < 2 && !options.includeMirrors) {
        return matchupError("invalid-matchup",
                            "matchup needs at least two decks unless mirrors are enabled");
    }

    const std::uint64_t deckCount = decks.size();
    const std::uint64_t pairs = deckCount * (deckCount - 1) / 2;
    const std::uint64_t total =
        pairs * 2 * options.matchesPerOrientation +
        (options.includeMirrors ? deckCount * options.matchesPerOrientation : 0);
    const std::uint64_t cap = std::min(options.maxMatches, kMaxMatchupTotalMatches);
    if (total > cap) {
        return matchupError("matchup-too-large",
                            "matchup would run more matches than the configured cap",
                            nlohmann::json{{"total_matches", total}, {"max_matches", cap}});
    }

    const std::uint64_t projectSeed = core::fnv1a64(core::canonicalDeckString(project));

    MatchupReport report;
    report.project = project.name;
    report.projectVersion = project.version;
    report.decks = decks;
    report.matchesPerOrientation = options.matchesPerOrientation;

    auto addDeckOutcome = [&](const std::string& deck, const PairOutcome& outcome,
                              std::uint64_t wins) {
        report.deckMatches[deck] += outcome.matches;
        report.deckWins[deck] += wins;
    };

    for (std::size_t i = 0; i < decks.size(); ++i) {
        for (std::size_t j = i + 1; j < decks.size(); ++j) {
            const std::string& left = decks[i];
            const std::string& right = decks[j];

            const auto first = runPair(project, config, left, right,
                                       options.matchesPerOrientation, options.jobs,
                                       pairSeed(projectSeed, left, right, 0));
            if (!first.has_value()) return std::unexpected(first.error());
            const auto second = runPair(project, config, right, left,
                                        options.matchesPerOrientation, options.jobs,
                                        pairSeed(projectSeed, right, left, 1));
            if (!second.has_value()) return std::unexpected(second.error());

            report.totalMatches += first->matches + second->matches;
            report.failedMatches += first->failed + second->failed;
            report.allOk = report.allOk && first->allOk && second->allOk;

            MatchupCell leftCell;
            leftCell.rowDeck = left;
            leftCell.columnDeck = right;
            leftCell.matches = first->matches + second->matches;
            leftCell.rowWins = first->rowWins + second->columnWins;
            leftCell.columnWins = first->columnWins + second->rowWins;
            leftCell.timeouts = first->timeouts + second->timeouts;
            leftCell.totalTicks = first->totalTicks + second->totalTicks;
            if (leftCell.matches > 0) {
                leftCell.averageTicksMilli =
                    (leftCell.totalTicks * 1000) / leftCell.matches;
            }
            report.cells.push_back(leftCell);

            MatchupCell rightCell;
            rightCell.rowDeck = right;
            rightCell.columnDeck = left;
            rightCell.matches = leftCell.matches;
            rightCell.rowWins = leftCell.columnWins;
            rightCell.columnWins = leftCell.rowWins;
            rightCell.timeouts = leftCell.timeouts;
            rightCell.totalTicks = leftCell.totalTicks;
            rightCell.averageTicksMilli = leftCell.averageTicksMilli;
            report.cells.push_back(rightCell);

            addDeckOutcome(left, *first, first->rowWins);
            addDeckOutcome(left, *second, second->columnWins);
            addDeckOutcome(right, *first, first->columnWins);
            addDeckOutcome(right, *second, second->rowWins);
        }
    }

    if (options.includeMirrors) {
        for (const auto& deck : decks) {
            const auto mirror = runPair(project, config, deck, deck,
                                        options.matchesPerOrientation, options.jobs,
                                        pairSeed(projectSeed, deck, deck, 2));
            if (!mirror.has_value()) return std::unexpected(mirror.error());

            report.totalMatches += mirror->matches;
            report.failedMatches += mirror->failed;
            report.allOk = report.allOk && mirror->allOk;

            MatchupCell cell;
            cell.rowDeck = deck;
            cell.columnDeck = deck;
            cell.matches = mirror->matches;
            cell.rowWins = mirror->rowWins;
            cell.columnWins = mirror->columnWins;
            cell.timeouts = mirror->timeouts;
            cell.totalTicks = mirror->totalTicks;
            if (cell.matches > 0) {
                cell.averageTicksMilli = (cell.totalTicks * 1000) / cell.matches;
            }
            report.cells.push_back(cell);
        }
    }

    std::sort(report.cells.begin(), report.cells.end(),
              [](const MatchupCell& left, const MatchupCell& right) {
                  if (left.rowDeck != right.rowDeck) return left.rowDeck < right.rowDeck;
                  return left.columnDeck < right.columnDeck;
              });

    std::ostringstream summary;
    summary << report.project << ": " << decks.size() << " decks, "
            << report.matchesPerOrientation << " matches per orientation, "
            << report.totalMatches << " total";
    for (const auto& deck : decks) {
        summary << "; " << deck << " "
                << formatRate(report.deckWins[deck], report.deckMatches[deck]);
    }
    report.summary = summary.str();
    return report;
}

std::expected<void, core::ErrorRecord>
writeMatchupReport(const std::filesystem::path& path, const MatchupReport& report) {
    if (path.empty()) {
        return std::unexpected(
            core::ErrorRecord("write-error", "matchup report path must not be empty"));
    }

    std::error_code error;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), error);
        if (error) {
            return std::unexpected(core::ErrorRecord(
                "write-error", "cannot create report directory: " + error.message(),
                nlohmann::json{{"directory", path.parent_path().string()}}));
        }
    }

    const std::filesystem::path temp = path.string() + ".tmp";
    const std::string text = report.toJSON().dump(2) + "\n";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            return std::unexpected(core::ErrorRecord("write-error", "cannot open temp report",
                                                     nlohmann::json{{"file", temp.string()}}));
        }
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out.good()) {
            out.close();
            std::error_code ignored;
            std::filesystem::remove(temp, ignored);
            return std::unexpected(core::ErrorRecord("write-error", "cannot write temp report",
                                                     nlohmann::json{{"file", temp.string()}}));
        }
    }

    std::filesystem::rename(temp, path, error);
    if (error) {
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
        return std::unexpected(core::ErrorRecord(
            "write-error", "cannot replace report: " + error.message(),
            nlohmann::json{{"file", path.string()}}));
    }
    return {};
}

}  // namespace voyabon::balance

// voyabon-balance - deterministic one-card sensitivity analysis (Q-18).
//
// Each variant removes one copy of a card from one deck and reruns the match
// budget against the same project. The baseline is run once. All statistics
// are integer-backed so results stay byte-identical across builds.
#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "voyabon/balance.hpp"

namespace voyabon::balance {
namespace {

using core::ErrorRecord;

std::uint32_t rateMilli(std::uint64_t wins, std::uint64_t matches) {
    if (matches == 0) return 0;
    return static_cast<std::uint32_t>((wins * 1000 + matches / 2) / matches);
}

std::expected<SensitivityReport, ErrorRecord>
sensitivityError(const std::string& code, const std::string& message,
                 nlohmann::json context = nlohmann::json::object()) {
    return std::unexpected(ErrorRecord(code, message, std::move(context)));
}

void deckWinRate(const BalanceReport& report, const std::string& deckId, std::uint64_t& wins,
                 std::uint64_t& matches) {
    wins = 0;
    matches = 0;
    for (const auto& [playerId, stats] : report.players) {
        if (stats.deckId != deckId) continue;
        wins += stats.wins;
        matches += stats.matches;
    }
}

std::string largestDeltaLabel(const std::vector<CardSensitivity>& cards) {
    std::string label;
    std::int64_t largest = -1;
    for (const auto& card : cards) {
        const std::int64_t magnitude = card.deltaMilli < 0 ? -card.deltaMilli : card.deltaMilli;
        if (magnitude > largest) {
            largest = magnitude;
            label = card.cardId + "/" + card.deckId;
        }
    }
    return label;
}

}  // namespace

nlohmann::json CardSensitivity::toJSON() const {
    return nlohmann::json{{"card", cardId},
                          {"deck", deckId},
                          {"baseline_matches", baselineMatches},
                          {"baseline_wins", baselineWins},
                          {"baseline_win_rate_milli", baselineWinRateMilli},
                          {"variant_matches", variantMatches},
                          {"variant_wins", variantWins},
                          {"variant_win_rate_milli", variantWinRateMilli},
                          {"delta_milli", deltaMilli},
                          {"low_sample", lowSample}};
}

nlohmann::json SensitivityReport::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["format_version"] = formatVersion;
    json["project"] = project;
    json["version"] = projectVersion;
    json["matches_per_variant"] = matchesPerVariant;
    // `jobs` is host-dependent scheduling metadata and is deliberately omitted
    // from deterministic reports.
    json["variants"] = variants;
    json["all_ok"] = allOk;
    json["valid"] = allOk;
    json["win_rate_confidence_permille"] = kWinRateConfidencePermille;
    nlohmann::json cardJson = nlohmann::json::array();
    for (const auto& card : cards) cardJson.push_back(card.toJSON());
    json["cards"] = std::move(cardJson);
    json["summary"] = summary;
    return json;
}

std::expected<SensitivityReport, core::ErrorRecord>
runCardSensitivity(const core::Project& project, const duel::DuelConfig& config,
                   std::uint32_t matches, std::uint32_t jobs,
                   const std::vector<std::string>& cardIds) {
    if (matches == 0 || matches > kMaxBalanceMatches) {
        return sensitivityError("invalid-argument", "'matches' must be in [1, 1000000]",
                                nlohmann::json{{"field", "matches"}, {"value", matches}});
    }

    // Every card that appears in at least one deck, with the decks that use it.
    std::map<std::string, std::vector<std::string>> cardDecks;
    std::set<std::string> projectCards;
    for (const auto& card : project.cards) projectCards.insert(card.id);
    for (const auto& deck : project.decks) {
        for (const auto& entry : deck.cards) {
            if (entry.quantity == 0) continue;
            auto& decks = cardDecks[entry.cardId];
            if (std::find(decks.begin(), decks.end(), deck.id) == decks.end()) {
                decks.push_back(deck.id);
            }
        }
    }
    for (auto& [cardId, decks] : cardDecks) std::sort(decks.begin(), decks.end());

    std::vector<std::string> selected;
    if (cardIds.empty()) {
        for (const auto& [cardId, decks] : cardDecks) selected.push_back(cardId);
    } else {
        std::set<std::string> seen;
        for (const auto& cardId : cardIds) {
            if (!seen.insert(cardId).second) continue;
            if (!projectCards.count(cardId)) {
                return sensitivityError("invalid-card", "card '" + cardId + "' does not exist",
                                        nlohmann::json{{"card", cardId}});
            }
            if (!cardDecks.count(cardId)) {
                return sensitivityError(
                    "card-not-in-deck",
                    "card '" + cardId + "' is not used by any deck, so it has no variant",
                    nlohmann::json{{"card", cardId}});
            }
            selected.push_back(cardId);
        }
    }
    // Canonical order regardless of whether the selection was explicit.
    std::sort(selected.begin(), selected.end());

    std::uint64_t variants = 0;
    for (const auto& cardId : selected) variants += cardDecks.at(cardId).size();
    if (selected.size() > kMaxSensitivityCards) {
        return sensitivityError(
            "too-many-cards",
            "one-card sensitivity is limited to " + std::to_string(kMaxSensitivityCards) +
                " cards per run",
            nlohmann::json{{"cards", selected.size()}, {"maximum", kMaxSensitivityCards}});
    }
    if (variants * matches > kMaxSensitivityTotalMatches) {
        return sensitivityError(
            "too-many-matches",
            "variant matches exceed the sensitivity cap (" +
                std::to_string(kMaxSensitivityTotalMatches) + ")",
            nlohmann::json{{"variants", variants},
                           {"matches_per_variant", matches},
                           {"maximum", kMaxSensitivityTotalMatches}});
    }

    const BalanceReport baseline = runBalance(project, config, matches, jobs);

    SensitivityReport report;
    report.project = project.name;
    report.projectVersion = project.version;
    report.matchesPerVariant = matches;
    report.jobs = baseline.jobs;
    report.variants = static_cast<std::uint32_t>(variants);
    report.allOk = baseline.allOk;
    report.cards.reserve(static_cast<std::size_t>(variants));

    for (const auto& cardId : selected) {
        for (const auto& deckId : cardDecks.at(cardId)) {
            std::uint64_t baselineWins = 0;
            std::uint64_t baselineMatches = 0;
            deckWinRate(baseline, deckId, baselineWins, baselineMatches);

            core::Project variant = project;
            bool removed = false;
            for (auto& deck : variant.decks) {
                if (deck.id != deckId) continue;
                for (auto entry = deck.cards.begin(); entry != deck.cards.end(); ++entry) {
                    if (entry->cardId != cardId) continue;
                    if (entry->quantity > 1) {
                        --entry->quantity;
                    } else {
                        deck.cards.erase(entry);
                    }
                    removed = true;
                    break;
                }
                break;
            }
            if (!removed) continue;  // should not happen: cardDecks was built from the project

            const BalanceReport variantReport = runBalance(variant, config, matches, jobs);
            std::uint64_t variantWins = 0;
            std::uint64_t variantMatches = 0;
            deckWinRate(variantReport, deckId, variantWins, variantMatches);

            CardSensitivity result;
            result.cardId = cardId;
            result.deckId = deckId;
            result.baselineMatches = baselineMatches;
            result.baselineWins = baselineWins;
            result.baselineWinRateMilli = rateMilli(baselineWins, baselineMatches);
            result.variantMatches = variantMatches;
            result.variantWins = variantWins;
            result.variantWinRateMilli = rateMilli(variantWins, variantMatches);
            result.deltaMilli = static_cast<std::int64_t>(result.variantWinRateMilli) -
                                static_cast<std::int64_t>(result.baselineWinRateMilli);
            result.lowSample = matches < kMinReliableBalanceMatches;
            report.allOk = report.allOk && variantReport.allOk;
            report.cards.push_back(std::move(result));
        }
    }

    // selected/cardDecks are already sorted by card id and deck id.
    std::ostringstream summary;
    summary << report.project << ": " << report.cards.size() << " one-card variants x "
            << matches << " matches";
    if (!report.cards.empty()) {
        summary << "; largest |delta| " << largestDeltaLabel(report.cards);
    }
    if (matches < kMinReliableBalanceMatches) {
        summary << "; warning: low_sample_size (below " << kMinReliableBalanceMatches
                << " matches)";
    }
    report.summary = summary.str();
    return report;
}

}  // namespace voyabon::balance

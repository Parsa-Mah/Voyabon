// voyabon-balance - headless deck and balance analysis (post-v1.0 Phase 4).
//
// The balance layer is a read-only analysis library: it never mutates project
// state and has no ImGui dependency. The GUI, CLI, and API are adapters over
// the same deterministic results. All statistics are integer-backed so report
// output stays byte-identical across runs and builds.
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/duel_config.hpp"
#include "voyabon/error_record.hpp"
#include "voyabon/project.hpp"
#include "voyabon/replay.hpp"

namespace voyabon::balance {

/// Deck analysis format version. Bump when the JSON shape changes.
/// Version 2 (Phase 12 P12.3, EV-145) adds entity/zone-effect totals.
inline constexpr std::uint32_t kDeckAnalysisFormatVersion = 2;

/// Balance report format version. Bump when the JSON shape changes.
///
/// Version 2 adds per-player win-rate confidence intervals, the low-sample
/// flag, and report warnings. Version 3 removes host-dependent `jobs`
/// metadata from deterministic reports. Version 4 (Phase 12 P12.3, EV-145)
/// adds board-entity/zone effect totals; versions 1-3 reports are still
/// readable and missing new totals default to zero.
inline constexpr std::uint32_t kBalanceReportFormatVersion = 4;

/// Confidence level for Wilson win-rate intervals (integer permille).
inline constexpr std::uint32_t kWinRateConfidencePermille = 950;

/// Below this many matches, win-rate point estimates have a wide interval and
/// reports carry the "low_sample_size" warning. 400 matches is roughly a
/// +/-5% margin at 95% confidence for a rate near 50%.
inline constexpr std::uint32_t kMinReliableBalanceMatches = 400;

/// Hard cap for one headless balance run (mirrors the MCP mass-simulation cap).
inline constexpr std::uint32_t kMaxBalanceMatches = 1'000'000;

/// Aggregate view of one deck: quantity-weighted mana curve and declared
/// effect totals. Unknown card ids are reported, not silently dropped.
struct DeckAnalysis {
    std::string deckId;
    std::uint64_t totalCards = 0;     // every declared quantity, including missing cards
    std::uint64_t resolvedCards = 0;  // quantities resolved to a known card
    std::uint64_t uniqueCards = 0;    // distinct known card ids
    std::int32_t minCost = 0;         // known cards only; 0 when none resolve
    std::int32_t maxCost = 0;
    std::int64_t averageCostMilli = 0;  // quantity-weighted average * 1000
    std::map<std::int32_t, std::uint64_t> costHistogram;  // cost -> quantity
    std::int64_t damage = 0;  // declared enemy-targeted damage, weighted
    std::int64_t heal = 0;    // declared self-targeted heal, weighted
    std::int64_t draw = 0;    // declared draw, weighted
    std::uint64_t entityCards = 0;  // declared entity cards, weighted
    std::int64_t entityHealth = 0;  // declared entity health, weighted
    std::int64_t entityDamage = 0;  // declared enemy board entity damage, weighted
    std::int64_t entityHeal = 0;    // declared own board entity heal, weighted
    std::int64_t destroy = 0;       // declared enemy board entity destroy effects
    std::int64_t exile = 0;         // declared enemy board entity exile effects
    std::int64_t discard = 0;       // declared enemy discard amount, weighted
    std::vector<std::string> missingCards;  // sorted, unique

    bool empty() const { return totalCards == 0; }

    nlohmann::json toJSON() const;
};

/// Analyze a parsed deck against a parsed project. Pure: same inputs produce
/// identical output. Duplicate entries for the same card are aggregated.
DeckAnalysis analyzeDeck(const core::Project& project, const core::Deck& deck);

// --- Balance reports ---------------------------------------------------------

/// Per-player aggregate from one mass simulation.
struct PlayerBalance {
    std::string playerId;
    std::string deckId;
    std::uint64_t matches = 0;
    std::uint64_t wins = 0;
    std::uint32_t winRateMilli = 0;      // wins / matches * 1000
    std::uint32_t winRateLowMilli = 0;   // Wilson 95% lower bound
    std::uint32_t winRateHighMilli = 0;  // Wilson 95% upper bound
    bool lowSample = false;              // matches < kMinReliableBalanceMatches
    std::int64_t damage = 0;  // declared enemy damage from played cards
    std::int64_t heal = 0;
    std::int64_t draw = 0;
    std::int64_t entityDamage = 0;  // enemy board entity damage from played cards
    std::int64_t entityHeal = 0;    // own board entity heal from played cards
    std::int64_t destroy = 0;       // enemy board entity destroy effects
    std::int64_t exile = 0;         // enemy board entity exile effects
    std::int64_t discard = 0;       // enemy player discard amount

    nlohmann::json toJSON() const;
};

/// Per-card aggregate from one mass simulation.
struct CardBalance {
    std::string cardId;
    std::uint64_t plays = 0;
    std::int64_t damage = 0;  // effect totals recorded by the run loop
    std::int64_t heal = 0;
    std::int64_t draw = 0;
    std::int64_t entityDamage = 0;
    std::int64_t entityHeal = 0;
    std::int64_t destroy = 0;
    std::int64_t exile = 0;
    std::int64_t discard = 0;

    nlohmann::json toJSON() const;
};

/// Deterministic, machine-readable summary of a mass simulation. Counts and
/// integer statistics only: no wall-clock, no floating point, stable ordering.
struct BalanceReport {
    std::uint32_t formatVersion = kBalanceReportFormatVersion;
    std::string project;
    std::string projectVersion;
    std::uint32_t matches = 0;
    std::uint32_t jobs = 0;
    bool allOk = true;
    std::uint64_t failedMatches = 0;
    std::uint64_t totalActions = 0;
    std::uint64_t totalTicks = 0;
    std::uint64_t averageTicksMilli = 0;  // mean final tick count * 1000
    std::map<std::string, std::uint64_t> winners;  // player id or "timeout"/"unknown"
    std::map<std::string, std::uint64_t> reasons;  // "eliminated"/"max_ticks"/...
    std::map<std::string, PlayerBalance> players;
    std::map<std::string, CardBalance> cards;
    std::vector<std::string> warnings;  // deterministic codes, e.g. "low_sample_size"
    std::string summary;                // compact AI-facing text summary

    nlohmann::json toJSON() const;
};

/// Aggregate one simulation result. Pure and deterministic.
BalanceReport buildBalanceReport(const core::Project& project, const duel::DuelConfig& config,
                                 const replay::SimulationResult& simulation);

/// Run a mass simulation and build its balance report. Inputs are assumed to
/// be validated (the typed API enforces matches/jobs bounds and project load).
BalanceReport runBalance(const core::Project& project, const duel::DuelConfig& config,
                         std::uint32_t matches, std::uint32_t jobs,
                         std::optional<std::uint64_t> seedHashOverride = std::nullopt,
                         std::optional<std::filesystem::path> logPath = std::nullopt);

/// Difference between a baseline and a current report (current - baseline).
/// Missing keys are treated as zero; zero deltas are retained for stable
/// machine-readable output. P12.3 entity/zone totals have dedicated delta maps;
/// per-player/card heal and draw totals remain report-only (not diffed here).
struct BalanceDelta {
    std::string project;
    bool comparable = true;  // false when project/version differ
    std::uint32_t baselineMatches = 0;
    std::uint32_t currentMatches = 0;
    std::int64_t averageTicksDeltaMilli = 0;
    std::int64_t totalActionsDelta = 0;
    std::map<std::string, std::int64_t> winnerDeltas;
    std::map<std::string, std::int64_t> reasonDeltas;
    std::map<std::string, std::int64_t> playerWinDeltas;
    std::map<std::string, std::int64_t> playerDamageDeltas;
    std::map<std::string, std::int64_t> playerEntityDamageDeltas;
    std::map<std::string, std::int64_t> playerEntityHealDeltas;
    std::map<std::string, std::int64_t> playerDestroyDeltas;
    std::map<std::string, std::int64_t> playerExileDeltas;
    std::map<std::string, std::int64_t> playerDiscardDeltas;
    std::map<std::string, std::int64_t> cardPlayDeltas;
    std::map<std::string, std::int64_t> cardDamageDeltas;
    std::map<std::string, std::int64_t> cardEntityDamageDeltas;
    std::map<std::string, std::int64_t> cardEntityHealDeltas;
    std::map<std::string, std::int64_t> cardDestroyDeltas;
    std::map<std::string, std::int64_t> cardExileDeltas;
    std::map<std::string, std::int64_t> cardDiscardDeltas;

    nlohmann::json toJSON() const;
};

BalanceDelta compareBalance(const BalanceReport& baseline, const BalanceReport& current);

// --- One-card sensitivity ----------------------------------------------------

/// One-card sensitivity format version. Bump when the JSON shape changes.
/// Version 2 removes host-dependent `jobs` metadata from deterministic output.
inline constexpr std::uint32_t kCardSensitivityFormatVersion = 2;

/// Hard caps for one leave-one-card-out analysis. Every variant reruns the
/// full match budget, so the total work is variants * matches.
inline constexpr std::uint32_t kMaxSensitivityCards = 64;
inline constexpr std::uint64_t kMaxSensitivityTotalMatches = 100'000;

/// One leave-one-card-out variant: remove a single copy of `cardId` from
/// `deckId` and compare that deck's win rate against the unmodified baseline.
/// Seeds change with deck contents, so treat the delta as a deterministic
/// paired experiment, not a causal proof.
struct CardSensitivity {
    std::string cardId;
    std::string deckId;
    std::uint64_t baselineMatches = 0;
    std::uint64_t baselineWins = 0;
    std::uint32_t baselineWinRateMilli = 0;
    std::uint64_t variantMatches = 0;
    std::uint64_t variantWins = 0;
    std::uint32_t variantWinRateMilli = 0;
    std::int64_t deltaMilli = 0;  // variant - baseline
    bool lowSample = false;

    nlohmann::json toJSON() const;
};

struct SensitivityReport {
    std::uint32_t formatVersion = kCardSensitivityFormatVersion;
    std::string project;
    std::string projectVersion;
    std::uint32_t matchesPerVariant = 0;
    std::uint32_t jobs = 0;
    std::uint32_t variants = 0;
    bool allOk = true;
    std::vector<CardSensitivity> cards;  // sorted by cardId, then deckId
    std::string summary;

    nlohmann::json toJSON() const;
};

/// Run one baseline plus one leave-one-card-out run per (card, deck) pair.
/// `cardIds` empty selects every card used by at least one deck. Results are
/// integer-only and deterministic; the total-match cap is enforced before any
/// simulation starts.
std::expected<SensitivityReport, core::ErrorRecord>
runCardSensitivity(const core::Project& project, const duel::DuelConfig& config,
                   std::uint32_t matches, std::uint32_t jobs,
                   const std::vector<std::string>& cardIds = {});

/// Parse, load, and atomically write report JSON. Report files are derived
/// artifacts: writers create the parent directory and replace the target only
/// after a complete write. Newer report versions are rejected.
std::expected<BalanceReport, core::ErrorRecord>
balanceReportFromJSON(const nlohmann::json& json);
std::expected<BalanceReport, core::ErrorRecord>
readBalanceReport(const std::filesystem::path& path);
std::expected<void, core::ErrorRecord>
writeBalanceReport(const std::filesystem::path& path, const BalanceReport& report);

// --- Matchup matrix ----------------------------------------------------------

inline constexpr std::uint32_t kMatchupReportFormatVersion = 1;
inline constexpr std::uint64_t kMaxMatchupTotalMatches = 100'000;
inline constexpr std::uint32_t kMaxMatchupMatchesPerOrientation = 10'000;

struct MatchupOptions {
    std::uint32_t matchesPerOrientation = 16;
    std::uint32_t jobs = 0;
    std::vector<std::string> deckIds;  // empty = every deck in the project
    bool includeMirrors = false;
    std::uint64_t maxMatches = kMaxMatchupTotalMatches;
};

/// One ordered deck pairing. Both seat orientations are aggregated, so
/// `matches` is twice `matchesPerOrientation` for an off-diagonal cell.
struct MatchupCell {
    std::string rowDeck;
    std::string columnDeck;
    std::uint64_t matches = 0;
    std::uint64_t rowWins = 0;
    std::uint64_t columnWins = 0;
    std::uint64_t timeouts = 0;
    std::uint64_t totalTicks = 0;
    std::uint64_t averageTicksMilli = 0;

    nlohmann::json toJSON() const;
};

struct MatchupReport {
    std::uint32_t formatVersion = kMatchupReportFormatVersion;
    std::string project;
    std::string projectVersion;
    std::vector<std::string> decks;  // sorted
    std::uint32_t matchesPerOrientation = 0;
    std::uint64_t totalMatches = 0;
    std::uint64_t failedMatches = 0;
    bool allOk = true;
    std::vector<MatchupCell> cells;
    std::map<std::string, std::uint64_t> deckWins;
    std::map<std::string, std::uint64_t> deckMatches;
    std::string summary;

    nlohmann::json toJSON() const;
};

/// Run every unordered deck pair in both seat orientations and aggregate a
/// seat-balanced matrix. Mirrors are opt-in. Invalid options/decks are
/// structured errors; the total-match cap is enforced before running.
std::expected<MatchupReport, core::ErrorRecord>
runMatchupMatrix(const core::Project& project, const duel::DuelConfig& config,
                 const MatchupOptions& options);

/// Atomically write a matchup report; same path semantics as reports.
std::expected<void, core::ErrorRecord>
writeMatchupReport(const std::filesystem::path& path, const MatchupReport& report);

}  // namespace voyabon::balance

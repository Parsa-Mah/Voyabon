// voyabon-duel - deterministic meta formats (Phase 18, G-08): deck format rules,
// sideboard plans, best-of-N series, sealed/draft limited pools, and
// round-robin tournaments.
//
// Everything in this module is pure, integer-only, and deterministic: the same
// project + options always produce byte-identical JSON and game outcomes. It
// never mutates project documents, never edits bundled content, and does not
// change duel rules, duel state/checksums, replay/project/duel-config formats,
// or existing single-match behavior.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/duel_config.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/error_record.hpp"
#include "voyabon/project.hpp"

namespace voyabon::duel {

/// Hardening bounds for meta-format inputs.
inline constexpr std::uint32_t kMaxSeriesBestOf = 9;
inline constexpr std::uint32_t kMaxTournamentDecks = 16;
inline constexpr std::uint32_t kMaxLimitedSeats = 8;
inline constexpr std::uint32_t kMaxLimitedPacksPerSeat = 16;
inline constexpr std::uint32_t kMaxLimitedCardsPerPack = 64;
inline constexpr std::uint32_t kMaxLimitedCardCopiesPerPack = 64;
inline constexpr std::uint32_t kMaxFormatCopiesPerCard =
    static_cast<std::uint32_t>(core::kMaxDeckQuantity * 2);
inline constexpr std::uint32_t kMaxFormatSideboardSwaps =
    static_cast<std::uint32_t>(core::kMaxDeckSize);

// --- Format rules ------------------------------------------------------------

/// Deck-legality rules for a meta format. The default rules are permissive and
/// aligned with core upper bounds (max main/sideboard size, per-zone quantity,
/// and swap total) so pre-G-08 decks stay legal unless a tighter format is
/// requested; `minMainDeck = 0` is looser than the loader's non-empty
/// main-deck rule. `maxCopiesPerCard` caps the combined main-deck + sideboard
/// count for one card id. `bannedCards` may not appear in either zone.
/// `maxSideboardSwaps` caps the total cards swapped per plan.
struct FormatRules {
    std::uint32_t minMainDeck = 0;
    std::uint32_t maxMainDeck = static_cast<std::uint32_t>(core::kMaxDeckSize);
    std::uint32_t maxCopiesPerCard = kMaxFormatCopiesPerCard;
    std::uint32_t maxSideboard = static_cast<std::uint32_t>(core::kMaxDeckSize);
    std::uint32_t maxSideboardSwaps = kMaxFormatSideboardSwaps;
    std::vector<std::string> bannedCards;

    nlohmann::json toJSON() const;
    static std::expected<FormatRules, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// Result of validating one deck against a FormatRules. `valid` is false when
/// any errors were collected; every error is a structured ErrorRecord.
struct FormatValidation {
    bool valid = true;
    std::vector<core::ErrorRecord> errors;

    nlohmann::json toJSON() const;
};

/// Validate a deck against format rules: card references, quantities, main
/// deck size bounds, combined main+sideboard copy limits, sideboard size, and
/// banned cards. Errors are returned in deterministic deck order.
FormatValidation validateDeckForFormat(const core::Project& project, const core::Deck& deck,
                                       const FormatRules& rules);

// --- Sideboards --------------------------------------------------------------

/// One pre-game sideboard swap: `quantity` copies of `cardOut` leave the main
/// deck for the sideboard while the same number of `cardIn` copies enter the
/// main deck from the sideboard. `cardOut != cardIn`, `quantity >= 1`.
struct SideboardSwap {
    std::string cardOut;
    std::string cardIn;
    std::uint32_t quantity = 1;

    nlohmann::json toJSON() const;
    static std::expected<SideboardSwap, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// Ordered list of swaps applied to a registered deck for one game. Plans are
/// always relative to the registered deck; they never mutate it.
struct SideboardPlan {
    std::vector<SideboardSwap> swaps;

    nlohmann::json toJSON() const;
    static std::expected<SideboardPlan, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// Apply a sideboard plan to a copy of `deck`. Entry order in the affected
/// zones is preserved where possible (new ids append in swap order) so draw
/// order changes stay deterministic and minimal. When `rules` is non-null the
/// plan's total swap count must respect `maxSideboardSwaps` and the resulting
/// deck must pass validateDeckForFormat.
std::expected<core::Deck, core::ErrorRecord> applySideboard(const core::Deck& deck,
                                                            const SideboardPlan& plan,
                                                            const FormatRules* rules = nullptr);

// --- Best-of-N series --------------------------------------------------------

/// One completed game inside a series. `winnerSeat` is -1 for a non-elimination
/// result (timeout/stalemate), otherwise 0 or 1. `winner` is the winning
/// registered deck id, or "draw" when `winnerSeat < 0`.
struct SeriesGameResult {
    std::uint32_t game = 0;  // 0-based
    std::string winner;
    std::int32_t winnerSeat = -1;
    std::string reason;  // "eliminated" | "max_ticks" | "stalemate"
    std::uint64_t ticks = 0;
    std::uint64_t seedHash = 0;
    std::uint64_t finalChecksum = 0;

    nlohmann::json toJSON() const;
};

/// Result of a best-of-N series. `games` stops as soon as a seat reaches a
/// majority (or after `bestOf` games when draws/timeouts prevent a majority,
/// in which case `winnerSeat` is -1 and `winner` is "draw").
struct SeriesResult {
    bool ok = false;
    core::ErrorRecord error;
    std::uint32_t bestOf = 1;
    std::array<std::uint32_t, 2> wins{0, 0};
    std::int32_t winnerSeat = -1;
    std::string winner;  // winning registered deck id, or "draw"
    std::vector<SeriesGameResult> games;

    nlohmann::json toJSON() const;
};

/// Options for runSeries. `bestOf` must be odd in [1, kMaxSeriesBestOf].
/// `sideboards[seat][game]` is applied to that seat's registered deck for the
/// 0-based game index when present; every supplied plan is validated up front.
/// Game 0 uses the series base seed (matching runDuel's default seed when no
/// override is given); later games derive a distinct deterministic seed from
/// the base seed and game index. With no sideboards, a best-of-1 series
/// produces the same game result as runDuel(project, config, ...).
struct SeriesOptions {
    std::uint32_t bestOf = 1;
    std::array<std::vector<SideboardPlan>, 2> sideboards{};
    DuelRunOptions runOptions{};
    std::optional<std::uint64_t> seedHashOverride;
    std::optional<FormatRules> formatRules;
};

std::expected<SeriesResult, core::ErrorRecord> runSeries(const core::Project& project,
                                                         const DuelConfig& config,
                                                         const SeriesOptions& options = {});

// --- Sealed and draft limited formats ---------------------------------------

/// A player's limited card pool: card id -> owned quantity, sorted by card id.
struct LimitedPool {
    std::uint32_t seat = 0;  // 0-based
    std::vector<core::Deck::Entry> cards;

    std::uint64_t total() const;
    nlohmann::json toJSON() const;
};

/// Options for generateSealedPools. Each seat opens `packsPerSeat` packs; each
/// pack draws `cardsPerPack` cards without replacement from a deterministic
/// shuffled sheet containing every project card `cardCopiesPerPack` times.
/// `seed` nullopt uses the project seed hash. Packs are numbered seat-major
/// (pack index = seat * packsPerSeat + packInSeat).
struct SealedOptions {
    std::optional<std::uint64_t> seed;
    std::uint32_t seats = 2;
    std::uint32_t packsPerSeat = 6;
    std::uint32_t cardsPerPack = 15;
    std::uint32_t cardCopiesPerPack = 4;
};

struct SealedResult {
    std::uint64_t seed = 0;  // effective seed
    std::uint32_t seats = 0;
    std::uint32_t packsPerSeat = 0;
    std::uint32_t cardsPerPack = 0;
    std::vector<LimitedPool> pools;

    nlohmann::json toJSON() const;
};

std::expected<SealedResult, core::ErrorRecord>
generateSealedPools(const core::Project& project, const SealedOptions& options = {});

/// Options for runDraft. Each round every seat opens one freshly shuffled pack;
/// seats pick one card at a time (all seats pick from their current pack, then
/// packs pass to the next seat) until the pack is empty. Picks maximize the
/// documented deterministic card pick value, ties broken by smallest card id.
struct DraftOptions {
    std::optional<std::uint64_t> seed;
    std::uint32_t seats = 2;
    std::uint32_t packsPerSeat = 3;
    std::uint32_t cardsPerPack = 15;
    std::uint32_t cardCopiesPerPack = 4;
};

struct DraftResult {
    std::uint64_t seed = 0;  // effective seed
    std::uint32_t seats = 0;
    std::uint32_t packsPerSeat = 0;
    std::uint32_t cardsPerPack = 0;
    std::vector<LimitedPool> pools;

    nlohmann::json toJSON() const;
};

std::expected<DraftResult, core::ErrorRecord> runDraft(const core::Project& project,
                                                       const DraftOptions& options = {});

/// Deterministically build a main deck from a limited pool. Candidate cards are
/// ranked by the same pick value used by runDraft (highest first, smallest card
/// id breaks ties); `mainDeckSize` 0 means all available pool cards (capped by
/// rules.maxMainDeck when rules are given). The resulting deck has no
/// sideboard, sorted entries, and passes `rules` when provided.
std::expected<core::Deck, core::ErrorRecord>
buildLimitedDeck(const core::Project& project, const LimitedPool& pool, const std::string& deckId,
                 std::uint32_t mainDeckSize = 0, const FormatRules* rules = nullptr);

// --- Tournament rules -------------------------------------------------------

/// Options for runTournament. `deckIds` empty means every project deck sorted
/// by id. The tournament is an ordered-pair (double) round-robin: every ordered
/// pair (deckA seat 0, deckB seat 1), a != b, plays one best-of-`bestOf` series
/// with a deterministically derived per-pair seed. `formatRules` validates
/// every entered deck before play.
struct TournamentOptions {
    std::uint32_t bestOf = 1;
    std::vector<std::string> deckIds;
    DuelRunOptions runOptions{};
    std::optional<std::uint64_t> seedHashOverride;
    std::optional<FormatRules> formatRules;
};

struct TournamentMatch {
    std::uint32_t index = 0;
    std::string deckA;  // seat 0
    std::string deckB;  // seat 1
    SeriesResult series;

    nlohmann::json toJSON() const;
};

/// One deck's standings. Ranking is matchWins descending, (gameWins -
/// gameLosses) descending, gameWins descending, then deckId ascending.
struct TournamentStanding {
    std::string deckId;
    std::uint32_t matchWins = 0;
    std::uint32_t matchLosses = 0;
    std::uint32_t matchDraws = 0;
    std::uint32_t gameWins = 0;
    std::uint32_t gameLosses = 0;
    std::uint32_t gameDraws = 0;

    nlohmann::json toJSON() const;
};

struct TournamentResult {
    bool ok = false;
    core::ErrorRecord error;
    std::uint32_t bestOf = 1;
    std::vector<TournamentMatch> matches;
    std::vector<TournamentStanding> standings;
    std::string champion;

    nlohmann::json toJSON() const;
};

std::expected<TournamentResult, core::ErrorRecord>
runTournament(const core::Project& project, const DuelConfig& config,
              const TournamentOptions& options = {});

}  // namespace voyabon::duel

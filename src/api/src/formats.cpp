// voyabon-api - meta-format queries (Phase 18, G-08).
#include <optional>
#include <string>
#include <utility>

#include "internal.hpp"
#include "voyabon/api.hpp"

namespace voyabon::api {
namespace {

ApiError deckNotFound(const std::string& deckId) {
    return ApiError::make("unknown-deck", "no deck with id '" + deckId + "' in the project",
                          nlohmann::json{{"deck", deckId}});
}

}  // namespace

Result<duel::FormatValidation> Client::validateDeckFormat(const std::string& deckId,
                                                          const duel::FormatRules& rules) const {
    auto loaded = detail::requireSession(projectPath_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    const core::Deck* deck = detail::findDeck(*loaded->project, deckId);
    if (deck == nullptr) return std::unexpected(deckNotFound(deckId));
    return duel::validateDeckForFormat(*loaded->project, *deck, rules);
}

Result<core::Deck> Client::previewSideboard(const std::string& deckId,
                                            const duel::SideboardPlan& plan,
                                            const std::optional<duel::FormatRules>& rules) const {
    auto loaded = detail::requireSession(projectPath_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    const core::Deck* deck = detail::findDeck(*loaded->project, deckId);
    if (deck == nullptr) return std::unexpected(deckNotFound(deckId));
    auto swapped = duel::applySideboard(*deck, plan, rules ? &*rules : nullptr);
    if (!swapped.has_value()) return std::unexpected(ApiError(swapped.error()));
    if (rules.has_value()) {
        // Project-aware validation also rules out unknown card references in a
        // hand-built plan; normal project decks are already known-valid.
        const auto validation = duel::validateDeckForFormat(*loaded->project, *swapped, *rules);
        if (!validation.valid) return std::unexpected(ApiError(validation.errors));
    }
    return *swapped;
}

Result<duel::SeriesResult> Client::runSeries(const duel::SeriesOptions& options) const {
    auto loaded = detail::requireDuelSession(projectPath_, "series");
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    auto result = duel::runSeries(*loaded->project, *loaded->config, options);
    if (!result.has_value()) return std::unexpected(ApiError(result.error()));
    return *result;
}

Result<duel::SealedResult> Client::sealedPools(const duel::SealedOptions& options) const {
    auto loaded = detail::requireSession(projectPath_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    auto result = duel::generateSealedPools(*loaded->project, options);
    if (!result.has_value()) return std::unexpected(ApiError(result.error()));
    return *result;
}

Result<duel::DraftResult> Client::draftPools(const duel::DraftOptions& options) const {
    auto loaded = detail::requireSession(projectPath_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    auto result = duel::runDraft(*loaded->project, options);
    if (!result.has_value()) return std::unexpected(ApiError(result.error()));
    return *result;
}

Result<core::Deck> Client::buildLimitedDeck(const duel::LimitedPool& pool,
                                            const std::string& deckId, std::uint32_t mainDeckSize,
                                            const std::optional<duel::FormatRules>& rules) const {
    auto loaded = detail::requireSession(projectPath_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    auto deck = duel::buildLimitedDeck(*loaded->project, pool, deckId, mainDeckSize,
                                       rules ? &*rules : nullptr);
    if (!deck.has_value()) return std::unexpected(ApiError(deck.error()));
    return *deck;
}

Result<duel::TournamentResult> Client::runTournament(const duel::TournamentOptions& options) const {
    auto loaded = detail::requireDuelSession(projectPath_, "tournament");
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    auto result = duel::runTournament(*loaded->project, *loaded->config, options);
    if (!result.has_value()) return std::unexpected(ApiError(result.error()));
    return *result;
}

}  // namespace voyabon::api

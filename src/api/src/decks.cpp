// voyabon-api - deck services (typed update, validation, atomic writes).
#include <algorithm>
#include <filesystem>
#include <utility>

#include "internal.hpp"
#include "voyabon/api.hpp"

namespace voyabon::api {
namespace {

namespace fs = std::filesystem;

std::string deckEtag(const core::Deck& deck) {
    return contentEtag(deckToJSON(deck));
}

Result<DeckView> makeDeckView(const fs::path& projectPath, const core::Deck& deck) {
    auto file = detail::findDeckFile(projectPath, deck.id);
    if (!file.has_value()) return std::unexpected(file.error());
    return DeckView{deck, deckEtag(deck), *file};
}

}  // namespace

Result<std::vector<DeckView>> Client::listDecks() const {
    auto loaded = detail::requireSession(projectPath_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());

    std::vector<DeckView> decks;
    decks.reserve(loaded->project->decks.size());
    for (const auto& deck : loaded->project->decks) {
        auto view = makeDeckView(projectPath_, deck);
        if (!view.has_value()) return std::unexpected(view.error());
        decks.push_back(std::move(*view));
    }
    std::sort(decks.begin(), decks.end(),
              [](const DeckView& a, const DeckView& b) { return a.deck.id < b.deck.id; });
    return decks;
}

Result<DeckView> Client::getDeck(const std::string& id) const {
    auto loaded = detail::requireSession(projectPath_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    const auto* deck = detail::findDeck(*loaded->project, id);
    if (deck == nullptr) {
        return std::unexpected(ApiError::make("deck-not-found",
                                              "deck '" + id + "' not found in this project",
                                              nlohmann::json{{"id", id}}));
    }
    return makeDeckView(projectPath_, *deck);
}

Result<DeckView> Client::updateDeck(const core::Deck& deck,
                                    const std::optional<std::string>& expectedEtag) {
    auto loaded = detail::requireSession(projectPath_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());

    const auto* existing = detail::findDeck(*loaded->project, deck.id);
    if (existing == nullptr) {
        return std::unexpected(ApiError::make("deck-not-found",
                                              "deck '" + deck.id + "' not found in this project",
                                              nlohmann::json{{"id", deck.id}}));
    }
    if (expectedEtag.has_value()) {
        const std::string actual = deckEtag(*existing);
        if (*expectedEtag != actual) {
            return std::unexpected(detail::versionMismatch(*expectedEtag, actual));
        }
    }

    auto validation = detail::validateDeck(deck, *loaded->project);
    if (!validation.has_value()) return std::unexpected(validation.error());

    auto file = detail::findDeckFile(projectPath_, deck.id);
    if (!file.has_value()) return std::unexpected(file.error());

    std::string text;
    try {
        text = deckToJSON(deck).dump(2) + "\n";
    } catch (const std::exception& e) {
        return std::unexpected(
            ApiError::make("serialize-error", std::string("cannot serialize deck: ") + e.what()));
    }

    auto written = detail::writeFileAtomic(*file, text);
    if (!written.has_value()) return std::unexpected(written.error());

    auto valid =
        detail::requireProjectValid(projectPath_, "project no longer validates after update_deck");
    if (!valid.has_value()) return std::unexpected(valid.error());
    const auto* updated = detail::findDeck(*valid->project, deck.id);
    if (updated == nullptr) {
        return std::unexpected(ApiError::make("deck-not-found",
                                              "deck '" + deck.id + "' not found after update",
                                              nlohmann::json{{"id", deck.id}}));
    }
    return DeckView{*updated, deckEtag(*updated), *file};
}

}  // namespace voyabon::api

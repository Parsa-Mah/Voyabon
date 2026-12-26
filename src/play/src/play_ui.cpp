// voyabon-play-scene - headless runtime game UI model (Phase 14 P14.2).
#include "voyabon/play_ui.hpp"

#include <algorithm>
#include <utility>

namespace voyabon::play {
namespace {

const core::Deck* findDeck(const core::Project& project, const std::string& id) {
    if (id.empty()) {
        return nullptr;
    }
    for (const auto& deck : project.decks) {
        if (deck.id == id && !deck.id.empty()) {
            return &deck;
        }
    }
    return nullptr;
}

std::string firstDeckId(const core::Project& project) {
    for (const auto& deck : project.decks) {
        if (!deck.id.empty()) {
            return deck.id;
        }
    }
    return {};
}

std::uint64_t sumDeckEntries(const std::vector<core::Deck::Entry>& entries) {
    std::uint64_t total = 0;
    for (const auto& entry : entries) {
        total += entry.quantity;
    }
    return total;
}

}  // namespace

std::string deckSummaryLabel(const std::string& id, std::uint64_t cardCount,
                             std::uint64_t sideboardCount) {
    std::string label = id.empty() ? std::string{"(unnamed)"} : id;
    label += " (" + std::to_string(cardCount) + (cardCount == 1 ? " card" : " cards");
    if (sideboardCount > 0) {
        label += ", sb " + std::to_string(sideboardCount);
    }
    label += ")";
    return label;
}

std::string deckOptionLabel(const core::Deck& deck) {
    return deckSummaryLabel(deck.id, sumDeckEntries(deck.cards), sumDeckEntries(deck.sideboard));
}

std::size_t deckOptionPageCount(std::size_t deckCount) {
    return std::max<std::size_t>(1, (deckCount + kDeckOptionsPerPage - 1) / kDeckOptionsPerPage);
}

std::size_t clampDeckPage(std::size_t page, std::size_t deckCount) {
    return std::min(page, deckOptionPageCount(deckCount) - 1);
}

void initPlayUiState(PlayUiState& ui, const core::Project& project,
                     const duel::DuelConfig& config) {
    const std::string fallback = firstDeckId(project);
    std::string configPlayer = config.deckIds.size() > 0 ? config.deckIds[0] : std::string{};
    std::string configOpponent = config.deckIds.size() > 1 ? config.deckIds[1] : std::string{};
    if (findDeck(project, configPlayer) == nullptr) {
        configPlayer = fallback;
    }
    if (findDeck(project, configOpponent) == nullptr) {
        configOpponent = !configPlayer.empty() ? configPlayer : fallback;
    }
    if (findDeck(project, ui.playerDeckId) == nullptr) {
        ui.playerDeckId = configPlayer;
    }
    if (findDeck(project, ui.opponentDeckId) == nullptr) {
        ui.opponentDeckId = configOpponent;
    }
    ui.deckPage = clampDeckPage(ui.deckPage, project.decks.size());
}

duel::DuelConfig applyPlayUiDecks(const duel::DuelConfig& base, const core::Project& project,
                                  const PlayUiState& ui) {
    duel::DuelConfig config = base;
    if (config.deckIds.size() > 0 && findDeck(project, ui.playerDeckId) != nullptr) {
        config.deckIds[0] = ui.playerDeckId;
    }
    if (config.deckIds.size() > 1 && findDeck(project, ui.opponentDeckId) != nullptr) {
        config.deckIds[1] = ui.opponentDeckId;
    }
    return config;
}

PlayUiKeyStep routePlayUiKey(PlayUiState& ui, bool pickerActive, PlayUiKey key) {
    PlayUiKeyStep step;
    switch (key) {
        case PlayUiKey::Escape:
            if (pickerActive) {
                step.pickerCancel = true;
                return step;
            }
            if (ui.screen == PlayUiScreen::MainMenu) {
                step.quit = true;
                return step;
            }
            ui.screen = PlayUiScreen::MainMenu;
            step.screenChanged = true;
            return step;
        case PlayUiKey::Restart:
            step.restartMatch = true;
            step.pickerCancel = true;
            return step;
    }
    return step;
}

PlayUiStep routePlayUiControl(const core::Project& project, PlayUiState& ui, PlayUiControl control,
                              std::uint32_t value) {
    PlayUiStep step;
    switch (control) {
        case PlayUiControl::None:
            return step;
        case PlayUiControl::StartMatch:
            if ((ui.screen != PlayUiScreen::MainMenu && ui.screen != PlayUiScreen::DeckSelect) ||
                project.decks.empty()) {
                return step;
            }
            step.handled = true;
            step.effect = PlayUiEffect::StartMatch;
            return step;
        case PlayUiControl::OpenDeckSelect:
            if (ui.screen != PlayUiScreen::MainMenu) {
                return step;
            }
            ui.screen = PlayUiScreen::DeckSelect;
            ui.deckPage = clampDeckPage(ui.deckPage, project.decks.size());
            step.handled = true;
            return step;
        case PlayUiControl::OpenSettings:
            if (ui.screen != PlayUiScreen::MainMenu) {
                return step;
            }
            ui.screen = PlayUiScreen::Settings;
            step.handled = true;
            return step;
        case PlayUiControl::Quit:
            if (ui.screen != PlayUiScreen::MainMenu) {
                return step;
            }
            step.handled = true;
            step.effect = PlayUiEffect::Quit;
            return step;
        case PlayUiControl::Back:
            if (ui.screen != PlayUiScreen::DeckSelect && ui.screen != PlayUiScreen::Settings) {
                return step;
            }
            ui.screen = PlayUiScreen::MainMenu;
            step.handled = true;
            return step;
        case PlayUiControl::DeckPlayer:
        case PlayUiControl::DeckOpponent: {
            if (ui.screen != PlayUiScreen::DeckSelect || value >= project.decks.size()) {
                return step;
            }
            const std::string& id = project.decks[value].id;
            if (id.empty()) {
                return step;
            }
            if (control == PlayUiControl::DeckPlayer) {
                ui.playerDeckId = id;
            } else {
                ui.opponentDeckId = id;
            }
            step.handled = true;
            return step;
        }
        case PlayUiControl::DeckPrevPage:
        case PlayUiControl::DeckNextPage: {
            if (ui.screen != PlayUiScreen::DeckSelect) {
                return step;
            }
            const std::size_t pages = deckOptionPageCount(project.decks.size());
            if (pages <= 1) {
                return step;
            }
            const std::size_t current = clampDeckPage(ui.deckPage, project.decks.size());
            const std::size_t next = control == PlayUiControl::DeckNextPage
                                         ? std::min(current + 1, pages - 1)
                                         : (current == 0 ? std::size_t{0} : current - 1);
            if (next == current) {
                return step;
            }
            ui.deckPage = next;
            step.handled = true;
            return step;
        }
        case PlayUiControl::Menu:
            if (ui.screen != PlayUiScreen::Playing) {
                return step;
            }
            ui.screen = PlayUiScreen::MainMenu;
            step.handled = true;
            return step;
        case PlayUiControl::NewMatch:
            if (ui.screen != PlayUiScreen::Playing || project.decks.empty()) {
                return step;
            }
            step.handled = true;
            step.effect = PlayUiEffect::StartMatch;
            return step;
        case PlayUiControl::MainMenu:
            if (ui.screen != PlayUiScreen::Playing) {
                return step;
            }
            ui.screen = PlayUiScreen::MainMenu;
            step.handled = true;
            return step;
        case PlayUiControl::QualityOption:
            if (ui.screen != PlayUiScreen::Settings || value > 2) {
                return step;
            }
            ui.settings.qualityTier = static_cast<render2d::QualityTier>(value);
            step.handled = true;
            return step;
        case PlayUiControl::HintsOption:
            if (ui.screen != PlayUiScreen::Settings || value > 1) {
                return step;
            }
            ui.settings.showHudHints = value != 0;
            step.handled = true;
            return step;
    }
    return step;
}

}  // namespace voyabon::play

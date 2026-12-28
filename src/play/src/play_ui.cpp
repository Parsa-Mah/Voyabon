// voyabon-play-scene - headless runtime game UI model (Phase 14 P14.2; Phase 15
// adds profile-progress screens, campaign/collection views, and locked decks;
// Phase 19 adds the tutorial screen and guided practice coach).
#include "voyabon/play_ui.hpp"

#include <algorithm>
#include <string_view>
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

std::uint64_t sumDeckEntries(const std::vector<core::Deck::Entry>& entries) {
    std::uint64_t total = 0;
    for (const auto& entry : entries) {
        total += entry.quantity;
    }
    return total;
}

std::size_t pageCount(std::size_t count, std::size_t perPage) {
    if (count == 0 || perPage == 0) return 1;
    return std::max<std::size_t>(1, (count + perPage - 1) / perPage);
}

std::size_t clampPageValue(std::size_t page, std::size_t count, std::size_t perPage) {
    return std::min(page, pageCount(count, perPage) - 1);
}

std::size_t stepPage(std::size_t current, std::size_t count, std::size_t perPage, bool next,
                     bool& moved) {
    const std::size_t pages = pageCount(count, perPage);
    const std::size_t clamped = clampPageValue(current, count, perPage);
    if (pages <= 1) {
        moved = false;
        return clamped;
    }
    const std::size_t target =
        next ? std::min(clamped + 1, pages - 1) : (clamped == 0 ? std::size_t{0} : clamped - 1);
    moved = target != clamped;
    return target;
}

}  // namespace

bool isDeckLocked(const PlayUiState& ui, const std::string& deckId) {
    return std::find(ui.progress.lockedDeckIds.begin(), ui.progress.lockedDeckIds.end(), deckId) !=
           ui.progress.lockedDeckIds.end();
}

bool hasPlayableDeck(const core::Project& project, const PlayUiState& ui) {
    for (const auto& deck : project.decks) {
        if (!deck.id.empty() && !isDeckLocked(ui, deck.id)) return true;
    }
    return false;
}

namespace {

bool stageDeckAvailable(const core::Project& project, const PlayUiState& ui,
                        const PlayUiStage& stage) {
    if (!stage.playerDeckId.empty()) {
        bool exists = false;
        for (const auto& deck : project.decks) {
            if (!deck.id.empty() && deck.id == stage.playerDeckId) {
                exists = true;
                break;
            }
        }
        return exists && !isDeckLocked(ui, stage.playerDeckId);
    }
    return hasPlayableDeck(project, ui);
}

}  // namespace

std::string_view tutorialPageTitle(std::size_t page) {
    const std::size_t index = std::min(page, kTutorialPageCount - 1);
    switch (index) {
        case 0:
            return "Goal and turn basics";
        case 1:
            return "Playing cards and pickers";
        case 2:
            return "Priority, stack, and turn flow";
        default:
            return "Practice and progression";
    }
}

std::string_view tutorialPageBody(std::size_t page) {
    const std::size_t index = std::min(page, kTutorialPageCount - 1);
    switch (index) {
        case 0:
            return "Reduce your opponent's HP to 0 before they reduce yours. Each turn you draw "
                   "cards and your mana refills up to the turn's mana ceiling set by the duel "
                   "configuration. Click a highlighted card in your hand to play it for its mana "
                   "cost; playing a card ends your main phase once its effects resolve.";
        case 1:
            return "Some cards offer an alternative cost (pay life or discard) or need a target. "
                   "Clicking such a card opens a picker: choose the cost or target, or press "
                   "Cancel to keep your mana. Board entities stay in play with their own HP and "
                   "can be targeted later.";
        case 2:
            return "Playing a card from your main phase ends your turn once its effects resolve; "
                   "if the stack is non-empty, play an instant to answer or press Pass Priority "
                   "to let spells resolve. Press End Turn to pass without playing a card. The "
                   "opponent is played by the deterministic AI in seat 1.";
        default:
            return "Start Practice begins a guided match with your selected decks. Follow the "
                   "tutorial coach bar, then win the match or leave early. Practice does not "
                   "change profile stats or unlocks; regular wins unlock cards, decks, and "
                   "campaign stages saved to your profile in the standalone player.";
    }
}

std::string_view tutorialCoachText(PlayUiTutorialStep step) {
    switch (step) {
        case PlayUiTutorialStep::None:
            return {};
        case PlayUiTutorialStep::PlayCard:
            return "Click a highlighted card in your hand, or End Turn.";
        case PlayUiTutorialStep::OpponentTurn:
            return "Opponent's turn - wait or respond with an instant.";
        case PlayUiTutorialStep::Finish:
            return "Keep playing to win, or choose Exit.";
    }
    return {};
}

void beginPlayUiTutorialPractice(PlayUiState& ui) {
    ui.tutorial.active = true;
    ui.tutorial.step = PlayUiTutorialStep::PlayCard;
    ui.screen = PlayUiScreen::Playing;
}

void exitPlayUiTutorialPractice(PlayUiState& ui) {
    ui.tutorial.active = false;
    ui.tutorial.step = PlayUiTutorialStep::None;
}

void finishPlayUiTutorialPractice(PlayUiState& ui) {
    ui.tutorial.active = false;
    ui.tutorial.step = PlayUiTutorialStep::None;
    ui.tutorial.completed = true;
}

void notePlayUiTutorialCardPlayed(PlayUiState& ui) {
    if (ui.tutorial.active && ui.tutorial.step == PlayUiTutorialStep::PlayCard) {
        ui.tutorial.step = PlayUiTutorialStep::OpponentTurn;
    }
}

void notePlayUiTutorialEndTurn(PlayUiState& ui) {
    if (ui.tutorial.active && ui.tutorial.step == PlayUiTutorialStep::PlayCard) {
        ui.tutorial.step = PlayUiTutorialStep::OpponentTurn;
    }
}

void notePlayUiTutorialHumanTurn(PlayUiState& ui) {
    if (ui.tutorial.active && ui.tutorial.step == PlayUiTutorialStep::OpponentTurn) {
        ui.tutorial.step = PlayUiTutorialStep::Finish;
    }
}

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
    return pageCount(deckCount, kDeckOptionsPerPage);
}

std::size_t clampDeckPage(std::size_t page, std::size_t deckCount) {
    return clampPageValue(page, deckCount, kDeckOptionsPerPage);
}

std::size_t collectionPageCount(std::size_t cardCount) {
    return pageCount(cardCount, kCollectionCardsPerPage);
}

std::size_t clampCollectionPage(std::size_t page, std::size_t cardCount) {
    return clampPageValue(page, cardCount, kCollectionCardsPerPage);
}

std::size_t campaignStagePageCount(std::size_t stageCount) {
    return pageCount(stageCount, kCampaignStagesPerPage);
}

std::size_t clampStagePage(std::size_t page, std::size_t stageCount) {
    return clampPageValue(page, stageCount, kCampaignStagesPerPage);
}

void initPlayUiState(PlayUiState& ui, const core::Project& project,
                     const duel::DuelConfig& config) {
    const auto isUsable = [&](const std::string& id) {
        return findDeck(project, id) != nullptr && !isDeckLocked(ui, id);
    };
    std::string fallback;
    for (const auto& deck : project.decks) {
        if (!deck.id.empty() && !isDeckLocked(ui, deck.id)) {
            fallback = deck.id;
            break;
        }
    }
    std::string configPlayer = config.deckIds.size() > 0 ? config.deckIds[0] : std::string{};
    std::string configOpponent = config.deckIds.size() > 1 ? config.deckIds[1] : std::string{};
    if (!isUsable(configPlayer)) configPlayer = fallback;
    if (!isUsable(configOpponent)) configOpponent = !configPlayer.empty() ? configPlayer : fallback;
    if (!isUsable(ui.playerDeckId)) ui.playerDeckId = configPlayer;
    if (!isUsable(ui.opponentDeckId)) ui.opponentDeckId = configOpponent;
    ui.deckPage = clampDeckPage(ui.deckPage, project.decks.size());
    ui.collectionPage = clampCollectionPage(ui.collectionPage, ui.progress.collection.size());
    ui.stagePage = clampStagePage(ui.stagePage, ui.progress.stages.size());
}

duel::DuelConfig applyPlayUiDecks(const duel::DuelConfig& base, const core::Project& project,
                                  const PlayUiState& ui) {
    duel::DuelConfig config = base;
    const auto isUsable = [&](const std::string& id) {
        return findDeck(project, id) != nullptr && !isDeckLocked(ui, id);
    };
    if (config.deckIds.size() > 0 && isUsable(ui.playerDeckId)) {
        config.deckIds[0] = ui.playerDeckId;
    }
    if (config.deckIds.size() > 1 && isUsable(ui.opponentDeckId)) {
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
            if (ui.screen == PlayUiScreen::Playing && ui.tutorial.active) {
                exitPlayUiTutorialPractice(ui);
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
                !hasPlayableDeck(project, ui)) {
                return step;
            }
            exitPlayUiTutorialPractice(ui);
            step.handled = true;
            step.effect = PlayUiEffect::StartMatch;
            return step;
        case PlayUiControl::ContinueMatch:
            if (ui.screen != PlayUiScreen::MainMenu || !ui.progress.hasSave) {
                return step;
            }
            exitPlayUiTutorialPractice(ui);
            step.handled = true;
            step.effect = PlayUiEffect::ContinueMatch;
            return step;
        case PlayUiControl::OpenDeckSelect:
            if (ui.screen != PlayUiScreen::MainMenu) {
                return step;
            }
            ui.screen = PlayUiScreen::DeckSelect;
            ui.deckPage = clampDeckPage(ui.deckPage, project.decks.size());
            step.handled = true;
            return step;
        case PlayUiControl::OpenCampaign:
            if (ui.screen != PlayUiScreen::MainMenu || !ui.progress.hasCampaign) {
                return step;
            }
            ui.screen = PlayUiScreen::Campaign;
            ui.stagePage = clampStagePage(ui.stagePage, ui.progress.stages.size());
            step.handled = true;
            return step;
        case PlayUiControl::OpenCollection:
            if (ui.screen != PlayUiScreen::MainMenu || ui.progress.collection.empty()) {
                return step;
            }
            ui.screen = PlayUiScreen::Collection;
            ui.collectionPage =
                clampCollectionPage(ui.collectionPage, ui.progress.collection.size());
            step.handled = true;
            return step;
        case PlayUiControl::OpenSettings:
            if (ui.screen != PlayUiScreen::MainMenu) {
                return step;
            }
            ui.screen = PlayUiScreen::Settings;
            step.handled = true;
            return step;
        case PlayUiControl::OpenTutorial:
            if (ui.screen != PlayUiScreen::MainMenu) {
                return step;
            }
            ui.tutorial.page = std::min(ui.tutorial.page, kTutorialPageCount - 1);
            ui.screen = PlayUiScreen::Tutorial;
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
            if (ui.screen != PlayUiScreen::DeckSelect && ui.screen != PlayUiScreen::Settings &&
                ui.screen != PlayUiScreen::Campaign && ui.screen != PlayUiScreen::Collection &&
                ui.screen != PlayUiScreen::Tutorial) {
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
            if (id.empty() || isDeckLocked(ui, id)) {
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
            bool moved = false;
            const std::size_t next =
                stepPage(ui.deckPage, project.decks.size(), kDeckOptionsPerPage,
                         control == PlayUiControl::DeckNextPage, moved);
            if (!moved) return step;
            ui.deckPage = next;
            step.handled = true;
            return step;
        }
        case PlayUiControl::CampaignStage: {
            if (ui.screen != PlayUiScreen::Campaign || value >= ui.progress.stages.size()) {
                return step;
            }
            const PlayUiStage& stage = ui.progress.stages[value];
            if ((!stage.available && !stage.completed) || stage.id.empty() ||
                !stageDeckAvailable(project, ui, stage)) {
                return step;
            }
            step.handled = true;
            step.effect = PlayUiEffect::StartCampaignStage;
            step.stageId = stage.id;
            return step;
        }
        case PlayUiControl::CampaignPrevPage:
        case PlayUiControl::CampaignNextPage: {
            if (ui.screen != PlayUiScreen::Campaign) {
                return step;
            }
            bool moved = false;
            const std::size_t next =
                stepPage(ui.stagePage, ui.progress.stages.size(), kCampaignStagesPerPage,
                         control == PlayUiControl::CampaignNextPage, moved);
            if (!moved) return step;
            ui.stagePage = next;
            step.handled = true;
            return step;
        }
        case PlayUiControl::CollectionPrevPage:
        case PlayUiControl::CollectionNextPage: {
            if (ui.screen != PlayUiScreen::Collection) {
                return step;
            }
            bool moved = false;
            const std::size_t next =
                stepPage(ui.collectionPage, ui.progress.collection.size(), kCollectionCardsPerPage,
                         control == PlayUiControl::CollectionNextPage, moved);
            if (!moved) return step;
            ui.collectionPage = next;
            step.handled = true;
            return step;
        }
        case PlayUiControl::Menu:
            if (ui.screen != PlayUiScreen::Playing) {
                return step;
            }
            exitPlayUiTutorialPractice(ui);
            ui.screen = PlayUiScreen::MainMenu;
            step.handled = true;
            return step;
        case PlayUiControl::NewMatch:
            if (ui.screen != PlayUiScreen::Playing || !hasPlayableDeck(project, ui)) {
                return step;
            }
            exitPlayUiTutorialPractice(ui);
            step.handled = true;
            step.effect = PlayUiEffect::StartMatch;
            return step;
        case PlayUiControl::MainMenu:
            if (ui.screen != PlayUiScreen::Playing) {
                return step;
            }
            exitPlayUiTutorialPractice(ui);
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
        case PlayUiControl::DifficultyOption:
            if (ui.screen != PlayUiScreen::Settings || value > 2) {
                return step;
            }
            ui.settings.opponentAi.difficulty = static_cast<duel::AiDifficulty>(value);
            step.handled = true;
            return step;
        case PlayUiControl::PersonalityOption:
            if (ui.screen != PlayUiScreen::Settings || value > 2) {
                return step;
            }
            ui.settings.opponentAi.personality = static_cast<duel::AiPersonality>(value);
            step.handled = true;
            return step;
        case PlayUiControl::ArchetypeOption:
            if (ui.screen != PlayUiScreen::Settings || value > 2) {
                return step;
            }
            ui.settings.opponentAi.archetype = static_cast<duel::AiArchetype>(value);
            step.handled = true;
            return step;
        case PlayUiControl::TutorialNextPage:
        case PlayUiControl::TutorialPrevPage: {
            if (ui.screen != PlayUiScreen::Tutorial) {
                return step;
            }
            const std::size_t page = std::min(ui.tutorial.page, kTutorialPageCount - 1);
            if (control == PlayUiControl::TutorialNextPage) {
                if (page + 1 >= kTutorialPageCount) {
                    ui.tutorial.page = page;
                    return step;
                }
                ui.tutorial.page = page + 1;
            } else {
                if (page == 0) {
                    ui.tutorial.page = page;
                    return step;
                }
                ui.tutorial.page = page - 1;
            }
            step.handled = true;
            return step;
        }
        case PlayUiControl::StartTutorialMatch:
            if (ui.screen != PlayUiScreen::Tutorial || !hasPlayableDeck(project, ui)) {
                return step;
            }
            step.handled = true;
            step.effect = PlayUiEffect::StartTutorialMatch;
            return step;
        case PlayUiControl::FinishTutorial:
            if (ui.screen != PlayUiScreen::Tutorial) {
                return step;
            }
            ui.tutorial.completed = true;
            ui.tutorial.active = false;
            ui.tutorial.step = PlayUiTutorialStep::None;
            ui.screen = PlayUiScreen::MainMenu;
            step.handled = true;
            return step;
        case PlayUiControl::TutorialExit:
            if (ui.screen != PlayUiScreen::Playing || !ui.tutorial.active) {
                return step;
            }
            exitPlayUiTutorialPractice(ui);
            ui.screen = PlayUiScreen::Tutorial;
            step.handled = true;
            return step;
    }
    return step;
}

}  // namespace voyabon::play

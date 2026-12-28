// voyabon-play-scene - headless runtime game UI model (Phase 14 P14.2).
//
// Game-content runtime UI screens and hit routing shared by the GUI Play
// viewport and voyabon-player: main menu, deck select, settings, and the
// in-match HUD/menu controls. All state here is presentation-only (screen,
// deck ids, UI settings); starting a match still goes through the adapter's
// duel::createDuel/applyAction path and no project document is written.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "voyabon/ai.hpp"
#include "voyabon/duel_config.hpp"
#include "voyabon/project.hpp"
#include "voyabon/render2d/paper.hpp"

namespace voyabon::play {

/// Deck rows shown per page in the deck-select screen.
inline constexpr std::size_t kDeckOptionsPerPage = 5;
/// Collection cards shown per page in the collection screen.
inline constexpr std::size_t kCollectionCardsPerPage = 8;
/// Campaign stages shown per page in the campaign screen.
inline constexpr std::size_t kCampaignStagesPerPage = 5;
/// Lesson pages shown on the tutorial screen.
inline constexpr std::size_t kTutorialPageCount = 4;

enum class PlayUiScreen : std::uint8_t {
    MainMenu,
    DeckSelect,
    Campaign,
    Collection,
    Settings,
    Tutorial,
    Playing
};

/// Guided coach steps for an active tutorial practice match (presentation-only;
/// never part of duel state or match saves).
enum class PlayUiTutorialStep : std::uint8_t {
    None,
    PlayCard,      // human should play a highlighted card or end the turn
    OpponentTurn,  // AI opponent is acting; wait or respond with an instant
    Finish         // one full round completed; free play until the match ends
};

/// Headless tutorial/onboarding state shared by GUI Play and the player.
/// `completed` is onboarding progress (persisted by the standalone player's
/// profile; session-only in GUI Play); `active` and `step` track a practice
/// match. Lesson page is clamped to `kTutorialPageCount` when rendered.
struct PlayUiTutorial {
    std::size_t page = 0;
    bool completed = false;
    bool active = false;
    PlayUiTutorialStep step = PlayUiTutorialStep::None;
};

/// Presentation-only runtime settings (in-memory; never game state). The
/// quality tier is applied to render2d lighting settings by the adapters;
/// HUD hints toggle the control-reminder line drawn by the Play scene; the
/// opponent AI policy drives the deterministic seat-1 AI opponent (Phase 17).
struct PlayUiSettings {
    render2d::QualityTier qualityTier = render2d::QualityTier::Medium;
    bool showHudHints = true;
    duel::AiPolicy opponentAi;
};

/// One campaign stage row for the runtime Campaign screen (presentation copy;
/// the adapter fills it from the project campaign document + player profile).
struct PlayUiStage {
    std::string id;
    std::string name;
    std::string opponentDeckId;
    std::string playerDeckId;  // optional fixed player deck
    std::string rewardsLabel;  // preformatted reward summary
    bool completed = false;
    bool available = false;  // next playable stage (not completed)
};

/// One collection row for the runtime Collection screen.
struct PlayUiCollectionEntry {
    std::string id;
    std::string name;
    bool unlocked = false;
};

/// Presentation-only meta-progression summary supplied by the player adapter.
/// The default (all empty/false) keeps non-profile callers (GUI Play and
/// existing tests) on the original menu/deck screens.
struct PlayUiProgress {
    std::string playerName;
    std::uint64_t matchesPlayed = 0;
    std::uint64_t matchesWon = 0;
    std::size_t unlockedCards = 0;
    std::size_t totalCards = 0;
    std::size_t unlockedDecks = 0;
    std::size_t totalDecks = 0;
    bool hasSave = false;  // an autosave is loadable (Continue on MainMenu)
    bool hasCampaign = false;
    std::vector<std::string> lockedDeckIds;  // deck ids currently locked
    std::vector<PlayUiStage> stages;
    std::vector<PlayUiCollectionEntry> collection;
    std::string notice;  // optional short status/reward line on MainMenu
};

/// Adapter-owned runtime UI state. The default screen is Playing so existing
/// Play scene callers keep rendering the match/HUD; the standalone player
/// explicitly starts on MainMenu.
struct PlayUiState {
    PlayUiScreen screen = PlayUiScreen::Playing;
    std::string playerDeckId;
    std::string opponentDeckId;
    std::size_t deckPage = 0;
    std::size_t collectionPage = 0;
    std::size_t stagePage = 0;
    PlayUiSettings settings;
    PlayUiProgress progress;
    PlayUiTutorial tutorial;
};

/// Runtime UI controls carried by PlaySceneHitKind::RuntimeUi hits.
enum class PlayUiControl : std::uint32_t {
    None = 0,
    StartMatch,
    ContinueMatch,
    OpenDeckSelect,
    OpenCampaign,
    OpenCollection,
    OpenSettings,
    OpenTutorial,
    Quit,
    Back,
    DeckPlayer,    // uiValue = project.decks index
    DeckOpponent,  // uiValue = project.decks index
    DeckPrevPage,
    DeckNextPage,
    CampaignStage,  // uiValue = progress.stages index
    CampaignPrevPage,
    CampaignNextPage,
    CollectionPrevPage,
    CollectionNextPage,
    Menu,               // HUD Menu button
    NewMatch,           // match-over HUD button
    MainMenu,           // match-over HUD button
    QualityOption,      // uiValue = 0 Low, 1 Medium, 2 High
    HintsOption,        // uiValue = 0 Off, 1 On
    DifficultyOption,   // uiValue = 0 Easy, 1 Normal, 2 Hard
    PersonalityOption,  // uiValue = 0 Aggressive, 1 Balanced, 2 Defensive
    ArchetypeOption,    // uiValue = 0 Aggro, 1 Midrange, 2 Control
    TutorialPrevPage,
    TutorialNextPage,
    StartTutorialMatch,  // Tutorial screen: start a guided practice match
    FinishTutorial,      // Tutorial screen: mark onboarding done and return to menu
    TutorialExit,        // Playing coach bar: leave practice and return to Tutorial
};

/// Adapter-owned effect requested by a handled runtime UI control.
enum class PlayUiEffect : std::uint8_t {
    None,
    StartMatch,
    StartTutorialMatch,
    StartCampaignStage,
    ContinueMatch,
    Quit
};

struct PlayUiStep {
    bool handled = false;
    PlayUiEffect effect = PlayUiEffect::None;
    std::string stageId;  // StartCampaignStage: selected campaign stage id
};

/// Headless player keyboard actions (SDL-level key repeat is ignored by the
/// player before routing).
enum class PlayUiKey : std::uint8_t { Escape, Restart };

/// Result of routing one player key against the current screen/picker state.
struct PlayUiKeyStep {
    bool quit = false;           // Escape on MainMenu
    bool pickerCancel = false;   // active picker canceled, or Restart
    bool restartMatch = false;   // Restart requests a fresh match
    bool screenChanged = false;  // Escape returned to MainMenu
};

/// Routes a player key: Escape cancels an active picker (screen unchanged),
/// otherwise returns to MainMenu from any other screen, or requests quit on
/// MainMenu. Restart requests a fresh match and cancels the picker; screen is
/// left unchanged so adapters can commit it to Playing only after a match is
/// created successfully. Never mutates duel/project state.
PlayUiKeyStep routePlayUiKey(PlayUiState& ui, bool pickerActive, PlayUiKey key);

/// Stable deck option labels shared by the toolkit screens and tests:
/// "<id> (<N> card[s][, sb M])"; an empty id renders as "(unnamed)" and the
/// sideboard suffix appears only when non-zero.
std::string deckSummaryLabel(const std::string& id, std::uint64_t cardCount,
                             std::uint64_t sideboardCount);
std::string deckOptionLabel(const core::Deck& deck);

/// Seeds/repairs the deck selection from the project + base config while
/// preserving a still-valid unlocked selection, clamps deck/collection/stage
/// pages, and leaves screen/settings unchanged. Unknown or locked selections
/// fall back to the first unlocked deck (empty when none are unlocked). Never
/// mutates project/config.
void initPlayUiState(PlayUiState& ui, const core::Project& project, const duel::DuelConfig& config);

/// True when `deckId` is listed in the progress locked deck ids.
bool isDeckLocked(const PlayUiState& ui, const std::string& deckId);
/// True when the project has at least one non-empty deck that is not locked.
bool hasPlayableDeck(const core::Project& project, const PlayUiState& ui);

/// Returns a copy of `base` with the valid, unlocked selected player/opponent
/// deck ids applied to deckIds[0..1]. Unknown/locked/empty selections and slots
/// beyond the first two keep the base config values. Never mutates project/base.
duel::DuelConfig applyPlayUiDecks(const duel::DuelConfig& base, const core::Project& project,
                                  const PlayUiState& ui);

/// Tutorial lesson page copy and coach line (pure copy, deterministic). Page
/// indices past the end clamp to the last page; an inactive/None step yields an
/// empty coach string. Starting first practice is an adapter effect; the
/// helpers below only mutate presentation state.
std::string_view tutorialPageTitle(std::size_t page);
std::string_view tutorialPageBody(std::size_t page);
std::string_view tutorialCoachText(PlayUiTutorialStep step);

/// Marks a practice match active on the Playing screen with step PlayCard.
/// Adapters call this only after a tutorial match was created successfully.
void beginPlayUiTutorialPractice(PlayUiState& ui);
/// Leaves a tutorial practice match without marking onboarding complete.
void exitPlayUiTutorialPractice(PlayUiState& ui);
/// Marks tutorial practice complete (active=false, completed=true).
void finishPlayUiTutorialPractice(PlayUiState& ui);
/// Safe no-ops unless tutorial practice is active: a card played from PlayCard
/// (the main phase auto-completes the turn once the stack empties) or End Turn
/// moves the coach to OpponentTurn; OpponentTurn moves to Finish when control
/// returns for the human main phase.
void notePlayUiTutorialCardPlayed(PlayUiState& ui);
void notePlayUiTutorialEndTurn(PlayUiState& ui);
void notePlayUiTutorialHumanTurn(PlayUiState& ui);

/// Page count (at least 1) and clamped page for the deck-select list.
std::size_t deckOptionPageCount(std::size_t deckCount);
std::size_t clampDeckPage(std::size_t page, std::size_t deckCount);
std::size_t collectionPageCount(std::size_t cardCount);
std::size_t clampCollectionPage(std::size_t page, std::size_t cardCount);
std::size_t campaignStagePageCount(std::size_t stageCount);
std::size_t clampStagePage(std::size_t page, std::size_t stageCount);

/// Routes one runtime UI control click deterministically against the current
/// screen. Stale/wrong-screen controls and locked deck/stage selections are
/// ignored (handled=false). StartMatch/NewMatch ask the adapter to start a fresh
/// match with applyPlayUiDecks(); StartTutorialMatch asks the adapter to start
/// a fresh match in guided tutorial practice (the adapter calls
/// beginPlayUiTutorialPractice only after match creation succeeds);
/// StartCampaignStage asks for a campaign match (`stageId` set); ContinueMatch
/// asks the adapter to restore the autosave. Opening the tutorial screen,
/// paging lesson pages, FinishTutorial (marks onboarding done + MainMenu), and
/// TutorialExit (leaves practice + Tutorial screen) update presentation state
/// directly. On match start success the adapter moves PlayUiState to Playing.
/// The model never mutates duel state itself. Start/NewMatch/StartTutorialMatch
/// are ignored when the project has no unlocked decks.
PlayUiStep routePlayUiControl(const core::Project& project, PlayUiState& ui, PlayUiControl control,
                              std::uint32_t value);

}  // namespace voyabon::play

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
#include <vector>

#include "voyabon/duel_config.hpp"
#include "voyabon/project.hpp"
#include "voyabon/render2d/paper.hpp"

namespace voyabon::play {

/// Deck rows shown per page in the deck-select screen.
inline constexpr std::size_t kDeckOptionsPerPage = 5;

enum class PlayUiScreen : std::uint8_t { MainMenu, DeckSelect, Settings, Playing };

/// Presentation-only runtime settings (in-memory; never game state). The
/// quality tier is applied to render2d lighting settings by the adapters;
/// HUD hints toggle the control-reminder line drawn by the Play scene.
struct PlayUiSettings {
    render2d::QualityTier qualityTier = render2d::QualityTier::Medium;
    bool showHudHints = true;
};

/// Adapter-owned runtime UI state. The default screen is Playing so existing
/// Play scene callers keep rendering the match/HUD; the standalone player
/// explicitly starts on MainMenu.
struct PlayUiState {
    PlayUiScreen screen = PlayUiScreen::Playing;
    std::string playerDeckId;
    std::string opponentDeckId;
    std::size_t deckPage = 0;
    PlayUiSettings settings;
};

/// Runtime UI controls carried by PlaySceneHitKind::RuntimeUi hits.
enum class PlayUiControl : std::uint32_t {
    None = 0,
    StartMatch,
    OpenDeckSelect,
    OpenSettings,
    Quit,
    Back,
    DeckPlayer,    // uiValue = project.decks index
    DeckOpponent,  // uiValue = project.decks index
    DeckPrevPage,
    DeckNextPage,
    Menu,           // HUD Menu button
    NewMatch,       // match-over HUD button
    MainMenu,       // match-over HUD button
    QualityOption,  // uiValue = 0 Low, 1 Medium, 2 High
    HintsOption,    // uiValue = 0 Off, 1 On
};

/// Adapter-owned effect requested by a handled runtime UI control.
enum class PlayUiEffect : std::uint8_t { None, StartMatch, Quit };

struct PlayUiStep {
    bool handled = false;
    PlayUiEffect effect = PlayUiEffect::None;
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
/// preserving a still-valid selection, clamps the deck page, and leaves the
/// screen/settings unchanged. Never mutates project/config.
void initPlayUiState(PlayUiState& ui, const core::Project& project, const duel::DuelConfig& config);

/// Returns a copy of `base` with the valid selected player/opponent deck ids
/// applied to deckIds[0..1]. Unknown/empty selections and slots beyond the
/// first two keep the base config values. Never mutates project/base.
duel::DuelConfig applyPlayUiDecks(const duel::DuelConfig& base, const core::Project& project,
                                  const PlayUiState& ui);

/// Page count (at least 1) and clamped page for the deck-select list.
std::size_t deckOptionPageCount(std::size_t deckCount);
std::size_t clampDeckPage(std::size_t page, std::size_t deckCount);

/// Routes one runtime UI control click deterministically against the current
/// screen. Stale/wrong-screen controls are ignored (handled=false). StartMatch
/// effects (from MainMenu/DeckSelect) and NewMatch (from Playing) ask the
/// adapter to start a fresh match with applyPlayUiDecks(); on success the
/// adapter moves the PlayUiState to the Playing screen. The model never mutates
/// duel state itself. Start/NewMatch are ignored when the project has no decks.
PlayUiStep routePlayUiControl(const core::Project& project, PlayUiState& ui, PlayUiControl control,
                              std::uint32_t value);

}  // namespace voyabon::play

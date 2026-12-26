// voyabon-play-scene - read-only Play presentation layer (Phase 8a M8.2 Section E).
//
// Bridges project image assets, the headless card composer (gui::CardRenderPlan),
// and a read-only duel snapshot to render2d::DrawList records. Nothing in this
// module mutates project, card, deck, or duel state; all actions stay in the
// typed API / duel rules layer.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include "voyabon/card_template.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/gui/card_composer.hpp"
#include "voyabon/play_interaction.hpp"
#include "voyabon/play_ui.hpp"
#include "voyabon/project.hpp"
#include "voyabon/render2d/draw_list.hpp"
#include "voyabon/render2d/gpu_device.hpp"

namespace voyabon::play {

struct ImageTexture {
    render2d::TextureHandle handle;
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    bool valid() const { return handle.valid() && width > 0 && height > 0; }
};

/// Decodes project image assets with stb_image and uploads RGBA8 textures through
/// GpuDevice on demand. Entries are invalidated by file last-write time;
/// clear()/destruction destroys uploaded textures, so the device must outlive
/// the cache.
class ImageTextureCache {
public:
    explicit ImageTextureCache(render2d::GpuDevice& device);
    ~ImageTextureCache();

    ImageTextureCache(const ImageTextureCache&) = delete;
    ImageTextureCache& operator=(const ImageTextureCache&) = delete;

    /// Returns a cached or newly uploaded texture, or nullptr on a missing or
    /// undecodable file or a failed upload. Never throws. The returned pointer
    /// stays valid until clear(), destruction, or a later load() of the same
    /// path whose file timestamp changed; copy the handle/fields if it must
    /// outlive such a reload.
    const ImageTexture* load(const std::filesystem::path& path);
    void clear();
    const std::string& lastError() const { return lastError_; }

private:
    struct Entry {
        ImageTexture texture;
        std::filesystem::file_time_type modified{};
    };

    render2d::GpuDevice& device_;
    std::unordered_map<std::string, Entry> entries_;
    std::string lastError_;
};

struct CardPlanDrawResult {
    std::size_t sprites = 0;
    std::size_t quads = 0;
    std::size_t textDraws = 0;
    std::vector<std::string> diagnostics;
};

/// Appends a card render plan to `list`, contain-fitted (uniform scale, centered)
/// into `destination`, in plan order on `layer`. Renders the background, rects,
/// images (cover/contain and 3x3 nine-slice), and wrapped/aligned bitmap text
/// lines through the embedded pixel font. Missing textures produce placeholder
/// outlines and stable diagnostics. `cornerRadius` and circular badges are drawn
/// as square quads in M8.2 (the locked shader set has no shape/SDF pass).
CardPlanDrawResult appendCardPlan(render2d::DrawList& list, const gui::CardRenderPlan& plan,
                                  const render2d::Rect& destination, ImageTextureCache& textures,
                                  std::uint32_t layer = 0);

// --- read-only Play snapshot -------------------------------------------------

struct PlaySceneCard {
    std::uint32_t instanceId = 0;
    std::string cardId;
    bool playable = false;
    std::vector<PlayActionChoice> playOptions;  // legal PlayCard actions (acting player)
};

struct PlaySceneBoardEntity {
    std::uint32_t instanceId = 0;
    std::string cardId;
    std::int32_t health = 0;
    std::int32_t maxHealth = 0;
};

struct PlayScenePlayer {
    std::string id;
    std::int32_t hp = 0;
    std::int32_t maxHp = 0;
    std::uint32_t mana = 0;
    std::uint32_t maxMana = 0;
    std::size_t deckSize = 0;
    std::size_t playedSize = 0;
    std::size_t boardSize = 0;
    std::size_t graveyardSize = 0;
    std::size_t exileSize = 0;
    std::size_t discardSize = 0;
    std::size_t sideboardSize = 0;
    std::vector<PlaySceneCard> hand;
    std::vector<PlaySceneBoardEntity> board;
};

/// Project deck entry captured in a read-only snapshot for the runtime
/// deck-select/menu summaries (project order, never mutated).
struct PlaySceneDeck {
    std::string id;
    std::uint64_t cardCount = 0;
    std::uint64_t sideboardCount = 0;
};

/// Stable read-only presentation copy of the duel state. Built from
/// ViewportState/PlayerState's project + duel fields without mutating either.
struct PlaySceneSnapshot {
    std::string projectName;
    std::string projectVersion;
    std::uint64_t tick = 0;
    std::int32_t currentPlayer = -1;  // active turn player
    std::int32_t actingPlayer = -1;   // priority holder (equals currentPlayer in main phase)
    std::size_t stackSize = 0;
    bool matchOver = false;
    std::string outcome;  // "player-1 wins", "max_ticks", "stalemate"; empty in progress
    std::vector<PlayScenePlayer> players;
    std::vector<PlaySceneDeck> decks;
};

/// Captures a read-only Play snapshot from the current project + duel state.
/// Playability comes from duel::getLegalActions(); the duel state is unchanged.
PlaySceneSnapshot capturePlayScene(const core::Project& project, const duel::DuelState& duel);

struct PlaySceneContent {
    const core::Project* project = nullptr;
    const std::vector<api::TemplateView>* templates = nullptr;
    gui::AssetPathResolver resolveAsset;
};

struct PlaySceneOptions {
    /// Virtual scene target size in pixels; the 640x360 design layout is
    /// contain-scaled and centered into this size. Pixel-perfect integer
    /// composition is handled by Renderer2D/CompositeLayout.
    std::uint32_t virtualWidth = 640;
    std::uint32_t virtualHeight = 360;
    /// UI-only picker state passed in by the adapter; the scene never mutates
    /// the duel state and draws the mode/target overlay while active.
    PlayPicker picker;
    /// UI-only runtime screen/state passed in by the adapter (main menu, deck
    /// select, settings, or Playing + HUD). Defaults to the Playing screen so
    /// callers without runtime UI options keep rendering the match/HUD.
    PlayUiState ui;
};

enum class PlaySceneHitKind : std::uint8_t {
    Card,             // playable hand card (instanceId)
    EndTurn,          // End Turn / Pass Priority button
    BoardEntity,      // highlighted board entity target (instanceId)
    PlayMode,         // mode-picker button (instanceId card, alternativeCost)
    PlayTarget,       // hidden-target page button (instanceId target)
    PlayTargetPage,   // hidden-target page prev/next (pageDelta)
    PlayPickerBlock,  // modal picker panel background (blocks click-through)
    PlayCancel,       // picker Cancel button
    RuntimeUi,        // runtime UI toolkit control (uiControl/uiValue)
};

struct PlaySceneHitTarget {
    render2d::Rect rect;  // virtual-screen pixels
    PlaySceneHitKind kind = PlaySceneHitKind::EndTurn;
    std::uint32_t instanceId = 0;  // hand card / board entity / play mode card / target
    bool alternativeCost = false;  // PlayMode: mana (false) or alternative cost (true)
    std::int32_t pageDelta = 0;    // PlayTargetPage: -1 previous, +1 next
    PlayUiControl uiControl = PlayUiControl::None;  // RuntimeUi control id
    std::uint32_t uiValue = 0;                      // RuntimeUi value (deck index/mode/value)
};

/// Returns the topmost (last-registered) hit target containing `scenePoint`,
/// or nullptr. Shared by the GUI Play viewport and `voyabon-player` so modal
/// picker buttons/blockers always win over underlying cards consistently.
const PlaySceneHitTarget* playSceneHitAt(const std::vector<PlaySceneHitTarget>& hits,
                                         render2d::Vec2 scenePoint);

struct PlaySceneResult {
    std::vector<PlaySceneHitTarget> hitTargets;
    std::vector<std::string> diagnostics;
    std::size_t cardsDrawn = 0;
    std::size_t boardCardsDrawn = 0;
    std::size_t sprites = 0;
    std::size_t textDraws = 0;
};

/// Clears `list`, sets its camera to `options.virtualWidth x virtualHeight`
/// (pixel-perfect), and appends the read-only Play scene for `options.ui`:
/// - Playing: background, player HUD panels drawn through the runtime UI
///   toolkit (HP/mana bars and counts, turn/priority/outcome status, HUD
///   Menu/End Turn/Pass Priority/match-over buttons, optional hint line), the
///   acting (priority) player's hand plus both players' board entities as
///   cards (composed card plans when templates are available, built-in
///   fallback cards otherwise), playable dim/highlight overlays, and the
///   picker overlays when `options.picker` is active.
/// - MainMenu / DeckSelect / Settings: the runtime UI screen drawn through
///   the toolkit (buttons/rows/pager/options) with deterministic hit targets.
/// Runtime UI hits are PlaySceneHitKind::RuntimeUi (route them through
/// routePlayUiControl); hit targets let a direct-swapchain or ImGui view route
/// clicks back through the rules API. This function never mutates state.
PlaySceneResult buildPlayScene(const PlaySceneSnapshot& snapshot, const PlaySceneContent& content,
                               ImageTextureCache& textures, render2d::DrawList& list,
                               const PlaySceneOptions& options = {});

/// Routes one non-EndTurn Play scene hit target through the shared picker:
/// Card opens mode/target or returns an immediate action; BoardEntity/PlayTarget
/// choose the target; PlayMode chooses the mode; PlayTargetPage scrolls the
/// hidden-target page; PlayCancel resets the picker. EndTurn is adapter-owned
/// (EndTurn/PassPriority) and RuntimeUi controls are routed through
/// routePlayUiControl; both return handled=false here.
PlayPickerStep routePlaySceneHit(const core::Project& project, const duel::DuelState& duel,
                                 PlayPicker& picker, const PlaySceneHitTarget& hit);

}  // namespace voyabon::play

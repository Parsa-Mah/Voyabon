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
};

enum class PlaySceneHitKind : std::uint8_t { Card, EndTurn };

struct PlaySceneHitTarget {
    render2d::Rect rect;  // virtual-screen pixels
    PlaySceneHitKind kind = PlaySceneHitKind::EndTurn;
    std::uint32_t instanceId = 0;  // PlayCard instance for Kind::Card
};

struct PlaySceneResult {
    std::vector<PlaySceneHitTarget> hitTargets;
    std::vector<std::string> diagnostics;
    std::size_t cardsDrawn = 0;
    std::size_t sprites = 0;
    std::size_t textDraws = 0;
};

/// Clears `list`, sets its camera to `options.virtualWidth x virtualHeight`
/// (pixel-perfect), and appends the read-only Play table/card scene: background,
/// player panels with HP/mana bars and counts, current-turn/priority/outcome
/// line, the acting (priority) player's hand (composed card plans when templates
/// are available, built-in fallback cards otherwise), playable dim/highlight
/// overlays, and an End Turn / Pass Priority button. Hit targets let a
/// direct-swapchain view route clicks back through the rules API; this function
/// never mutates state.
PlaySceneResult buildPlayScene(const PlaySceneSnapshot& snapshot, const PlaySceneContent& content,
                               ImageTextureCache& textures, render2d::DrawList& list,
                               const PlaySceneOptions& options = {});

}  // namespace voyabon::play

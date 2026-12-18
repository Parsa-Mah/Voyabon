// voyabon-gui - render2d Play viewport for the editor (M8.3).
//
// Renders the read-only Play scene through voyabon-play-scene into an
// offscreen RGBA8 texture and exposes its backend-native id so the Play
// workspace can show it with ImGui::Image (nearest sampling). The class is
// SDL-free and works with NullDevice in headless tests; it never mutates
// project/duel state, and hit routing stays in the caller through the viewport
// rules-API boundary.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "voyabon/play_scene.hpp"
#include "voyabon/render2d/gpu_device.hpp"
#include "voyabon/render2d/renderer.hpp"

namespace voyabon::gui {

struct PlayImageViewport {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    bool valid() const { return width > 0.0f && height > 0.0f; }
};

/// Computes the display rect for the scene inside the available region:
/// integer scaling (nearest-neighbor pixel-perfect) when at least 1x fits,
/// otherwise a fractional contain fit. Invalid inputs return an invalid rect.
PlayImageViewport computePlayImageViewport(float availableWidth, float availableHeight,
                                           float sceneWidth, float sceneHeight);

/// Maps a screen point relative to the image origin into virtual scene
/// coordinates. Returns std::nullopt outside the displayed image.
std::optional<render2d::Vec2> mapPlayImagePoint(const PlayImageViewport& viewport,
                                                render2d::Vec2 screenPoint, float sceneWidth,
                                                float sceneHeight);

/// Returns the topmost (last-drawn) hit target under a virtual-scene point.
const play::PlaySceneHitTarget* playSceneHitAt(const std::vector<play::PlaySceneHitTarget>& hits,
                                               render2d::Vec2 scenePoint);

struct PlayViewFrame {
    bool ok = false;
    std::string error;
    render2d::TextureHandle target;
    std::uintptr_t textureId = 0;  // native texture id for ImGui::Image (0 on NullDevice)
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<play::PlaySceneHitTarget> hitTargets;
    std::size_t cardsDrawn = 0;
    std::size_t sprites = 0;
    std::size_t textDraws = 0;
    std::uint32_t drawCalls = 0;
};

/// Owns the offscreen Play target, the render2d renderer, and the play-scene
/// image texture cache for the editor viewport. Construct with the device that
/// outlives this object; destroy before the device.
class PlayView {
public:
    explicit PlayView(render2d::GpuDevice& device);
    ~PlayView();

    PlayView(const PlayView&) = delete;
    PlayView& operator=(const PlayView&) = delete;

    /// Builds the current Play scene from the read-only snapshot/content and
    /// renders it into the owned offscreen target. Returns the frame metadata
    /// and hit targets; on failure ok is false and error is filled.
    PlayViewFrame render(const play::PlaySceneSnapshot& snapshot,
                         const play::PlaySceneContent& content,
                         const play::PlaySceneOptions& options = {});

private:
    bool ensureTarget(std::uint32_t width, std::uint32_t height);

    render2d::GpuDevice& device_;
    render2d::Renderer2D renderer_;
    play::ImageTextureCache textures_;
    render2d::TextureHandle target_;
    std::uint32_t targetWidth_ = 0;
    std::uint32_t targetHeight_ = 0;
};

}  // namespace voyabon::gui

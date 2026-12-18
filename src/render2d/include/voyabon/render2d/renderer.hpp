// voyabon-render2d - Renderer2D facade.
//
// Renderer2D owns the headless frame flow: build the CPU mesh, ensure the
// low-resolution scene target, record the scene pass and nearest composite
// pass, and report deterministic counters/layout. The SDL_GPU backend and
// shader/pixel pass land behind GpuDevice; public headers stay SDL-free.
#pragma once

#include <cstdint>

#include "voyabon/render2d/batcher.hpp"
#include "voyabon/render2d/composite_layout.hpp"
#include "voyabon/render2d/gpu_device.hpp"
#include "voyabon/render2d/mobile.hpp"

namespace voyabon::render2d {

struct RenderOptions {
    /// Scene pass clear color.
    Color clearColor = Color::black();
    /// Composite clear color for letterbox/pillarbox bars.
    Color letterboxColor = Color::black();
    /// Optional caller-owned scene target. When invalid, Renderer2D creates and
    /// reuses an owned RGBA8 target sized to the virtual viewport.
    TextureHandle sceneTarget;
    /// Paper-tier quality tier and ambient lighting baseline.
    LightingSettings lighting;
    /// Optional safe-area insets in physical pixels (mobile notch/cutout).
    /// When non-zero and valid, the virtual scene is letterboxed inside the
    /// safe area while the full output still clears; invalid insets fall back
    /// to the regular full-output layout.
    SafeAreaInsets safeArea;
};

struct RenderStats {
    BatchStats batches;
    std::uint32_t drawCalls = 0;
    CompositeLayout composite;
    LightingStats lighting;
};

class Renderer2D {
public:
    explicit Renderer2D(GpuDevice& device);
    ~Renderer2D();

    Renderer2D(const Renderer2D&) = delete;
    Renderer2D& operator=(const Renderer2D&) = delete;

    /// Uses the draw list's own camera and default render options.
    RenderStats render(const DrawList& list, const FrameDesc& frame);
    RenderStats render(const DrawList& list, const Camera2D& camera, const FrameDesc& frame);
    RenderStats render(const DrawList& list, const Camera2D& camera, const FrameDesc& frame,
                       const RenderOptions& options);

    const QuadBatcher& batcher() const { return batcher_; }
    /// Owned scene target handle (kNoTexture before the first render or after a
    /// render using a caller-supplied target).
    TextureHandle sceneTarget() const { return sceneTarget_; }
    std::uint32_t sceneWidth() const { return sceneWidth_; }
    std::uint32_t sceneHeight() const { return sceneHeight_; }
    /// Drops the owned scene target (mobile background/low-memory cleanup, or
    /// explicit size reset). The next render recreates it on demand.
    void releaseSceneTarget();

private:
    TextureHandle ensureSceneTarget(std::uint32_t width, std::uint32_t height);

    GpuDevice& device_;
    QuadBatcher batcher_;
    TextureHandle sceneTarget_;
    std::uint32_t sceneWidth_ = 0;
    std::uint32_t sceneHeight_ = 0;
};

}  // namespace voyabon::render2d

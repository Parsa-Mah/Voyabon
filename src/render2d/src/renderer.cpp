#include "voyabon/render2d/renderer.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace voyabon::render2d {
namespace {

std::uint32_t virtualDimension(float value) {
    if (!std::isfinite(value) || value <= 0.0f) {
        return 1;
    }
    const float rounded = std::ceil(value);
    if (rounded > static_cast<float>(std::numeric_limits<std::uint32_t>::max())) {
        return 1;
    }
    return std::max<std::uint32_t>(1, static_cast<std::uint32_t>(rounded));
}

}  // namespace

Renderer2D::Renderer2D(GpuDevice& device) : device_(device) {}

Renderer2D::~Renderer2D() {
    if (sceneTarget_.valid()) {
        device_.destroyTexture(sceneTarget_);
        sceneTarget_ = kNoTexture;
    }
}

RenderStats Renderer2D::render(const DrawList& list, const FrameDesc& frame) {
    return render(list, list.camera(), frame, RenderOptions{});
}

RenderStats Renderer2D::render(const DrawList& list, const Camera2D& camera,
                               const FrameDesc& frame) {
    return render(list, camera, frame, RenderOptions{});
}

RenderStats Renderer2D::render(const DrawList& list, const Camera2D& camera, const FrameDesc& frame,
                               const RenderOptions& options) {
    batcher_.build(list, camera);
    LightingStats lightingStats;
    const LightingDesc lighting = prepareLighting(list, camera, options.lighting, &lightingStats);

    const std::uint32_t virtualWidth = virtualDimension(camera.viewport.x);
    const std::uint32_t virtualHeight = virtualDimension(camera.viewport.y);
    CompositeLayout layout =
        computeCompositeLayout(frame.width, frame.height, virtualWidth, virtualHeight);
    if (!options.safeArea.isZero()) {
        CompositeLayout safeLayout = computeMobileCompositeLayout(
            frame.width, frame.height, options.safeArea, virtualWidth, virtualHeight);
        if (safeLayout.valid()) {
            layout = safeLayout;
        }
    }
    const TextureHandle scene = options.sceneTarget.valid()
                                    ? options.sceneTarget
                                    : ensureSceneTarget(virtualWidth, virtualHeight);

    device_.beginFrame(frame);
    ScenePassDesc scenePass;
    scenePass.target = scene;
    scenePass.width = virtualWidth;
    scenePass.height = virtualHeight;
    scenePass.format = TextureFormat::RGBA8;
    scenePass.clearColor = options.clearColor;
    scenePass.lighting = lighting;
    device_.beginScenePass(scenePass);
    device_.submitBatches(batcher_.data());
    device_.endScenePass();

    CompositePassDesc compositePass;
    compositePass.source = scene;
    compositePass.target = frame.target;
    compositePass.layout = layout;
    compositePass.clearColor = options.letterboxColor;
    device_.composite(compositePass);
    device_.endFrame();

    RenderStats stats;
    stats.batches = batcher_.stats();
    stats.drawCalls = static_cast<std::uint32_t>(batcher_.data().batches.size());
    stats.composite = layout;
    stats.lighting = lightingStats;
    return stats;
}

void Renderer2D::releaseSceneTarget() {
    if (sceneTarget_.valid()) {
        device_.destroyTexture(sceneTarget_);
    }
    sceneTarget_ = kNoTexture;
    sceneWidth_ = 0;
    sceneHeight_ = 0;
}

TextureHandle Renderer2D::ensureSceneTarget(std::uint32_t width, std::uint32_t height) {
    if (sceneTarget_.valid() && sceneWidth_ == width && sceneHeight_ == height) {
        return sceneTarget_;
    }
    if (sceneTarget_.valid()) {
        device_.destroyTexture(sceneTarget_);
        sceneTarget_ = kNoTexture;
        sceneWidth_ = 0;
        sceneHeight_ = 0;
    }
    TextureDesc desc;
    desc.width = width;
    desc.height = height;
    desc.format = TextureFormat::RGBA8;
    desc.usage = TextureUsage::SampledRenderTarget;
    sceneTarget_ = device_.createTexture(desc, nullptr);
    if (sceneTarget_.valid()) {
        sceneWidth_ = width;
        sceneHeight_ = height;
    }
    return sceneTarget_;
}

}  // namespace voyabon::render2d

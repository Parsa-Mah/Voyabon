// voyabon-gui - render2d Play viewport implementation (M8.3).
#include "play_view.hpp"

#include <algorithm>
#include <cmath>

#include "voyabon/render2d/draw_list.hpp"

namespace voyabon::gui {

PlayImageViewport computePlayImageViewport(float availableWidth, float availableHeight,
                                           float sceneWidth, float sceneHeight) {
    PlayImageViewport viewport;
    if (!std::isfinite(availableWidth) || !std::isfinite(availableHeight) ||
        !std::isfinite(sceneWidth) || !std::isfinite(sceneHeight) || availableWidth <= 0.0f ||
        availableHeight <= 0.0f || sceneWidth <= 0.0f || sceneHeight <= 0.0f) {
        return viewport;
    }
    const float integerScale =
        std::floor(std::min(availableWidth / sceneWidth, availableHeight / sceneHeight));
    if (integerScale >= 1.0f) {
        viewport.width = sceneWidth * integerScale;
        viewport.height = sceneHeight * integerScale;
        return viewport;
    }
    const float fitScale = std::min(availableWidth / sceneWidth, availableHeight / sceneHeight);
    viewport.width = sceneWidth * fitScale;
    viewport.height = sceneHeight * fitScale;
    return viewport;
}

std::optional<render2d::Vec2> mapPlayImagePoint(const PlayImageViewport& viewport,
                                                render2d::Vec2 screenPoint, float sceneWidth,
                                                float sceneHeight) {
    if (!viewport.valid() || !std::isfinite(sceneWidth) || !std::isfinite(sceneHeight) ||
        sceneWidth <= 0.0f || sceneHeight <= 0.0f) {
        return std::nullopt;
    }
    if (screenPoint.x < 0.0f || screenPoint.y < 0.0f || screenPoint.x > viewport.width ||
        screenPoint.y > viewport.height) {
        return std::nullopt;
    }
    return render2d::Vec2{screenPoint.x / viewport.width * sceneWidth,
                          screenPoint.y / viewport.height * sceneHeight};
}

const play::PlaySceneHitTarget* playSceneHitAt(const std::vector<play::PlaySceneHitTarget>& hits,
                                               render2d::Vec2 scenePoint) {
    for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
        if (it->rect.contains(scenePoint)) {
            return &*it;
        }
    }
    return nullptr;
}

PlayView::PlayView(render2d::GpuDevice& device)
    : device_(device), renderer_(device), textures_(device) {}

PlayView::~PlayView() {
    if (target_.valid()) {
        device_.destroyTexture(target_);
        target_ = render2d::kNoTexture;
    }
}

bool PlayView::ensureTarget(std::uint32_t width, std::uint32_t height) {
    if (target_.valid() && targetWidth_ == width && targetHeight_ == height) {
        return true;
    }
    if (target_.valid()) {
        device_.destroyTexture(target_);
        target_ = render2d::kNoTexture;
        targetWidth_ = 0;
        targetHeight_ = 0;
    }
    render2d::TextureDesc desc;
    desc.width = width;
    desc.height = height;
    desc.format = render2d::TextureFormat::RGBA8;
    desc.usage = render2d::TextureUsage::SampledRenderTarget;
    target_ = device_.createTexture(desc, nullptr);
    if (!target_.valid()) {
        return false;
    }
    targetWidth_ = width;
    targetHeight_ = height;
    return true;
}

PlayViewFrame PlayView::render(const play::PlaySceneSnapshot& snapshot,
                               const play::PlaySceneContent& content,
                               const play::PlaySceneOptions& options) {
    PlayViewFrame frame;
    if (options.virtualWidth == 0 || options.virtualHeight == 0) {
        frame.error = "invalid Play view virtual size";
        return frame;
    }
    frame.width = options.virtualWidth;
    frame.height = options.virtualHeight;
    if (!ensureTarget(frame.width, frame.height)) {
        frame.error = "cannot create the Play view target texture";
        return frame;
    }

    render2d::DrawList list;
    const play::PlaySceneResult scene =
        play::buildPlayScene(snapshot, content, textures_, list, options);
    frame.cardsDrawn = scene.cardsDrawn;
    frame.sprites = scene.sprites;
    frame.textDraws = scene.textDraws;
    frame.hitTargets = scene.hitTargets;
    if (list.empty()) {
        frame.error = scene.diagnostics.empty() ? "empty Play scene" : scene.diagnostics.front();
        return frame;
    }

    render2d::RenderOptions renderOptions;
    renderOptions.clearColor = render2d::Color::black();
    renderOptions.letterboxColor = render2d::Color::black();
    const render2d::FrameDesc target{frame.width, frame.height, target_};
    const render2d::RenderStats stats =
        renderer_.render(list, list.camera(), target, renderOptions);
    frame.target = target_;
    frame.drawCalls = stats.drawCalls;
    frame.textureId = device_.nativeTextureId(target_);
    frame.ok = target_.valid();
    if (!frame.ok) {
        frame.error = "Play view render failed";
    }
    return frame;
}

}  // namespace voyabon::gui

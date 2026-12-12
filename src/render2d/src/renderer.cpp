#include "voyabon/render2d/renderer.hpp"

namespace voyabon::render2d {

Renderer2D::Renderer2D(GpuDevice& device) : device_(device) {}

RenderStats Renderer2D::render(const DrawList& list, const FrameDesc& frame) {
    return render(list, list.camera(), frame);
}

RenderStats Renderer2D::render(const DrawList& list, const Camera2D& camera,
                               const FrameDesc& frame) {
    batcher_.build(list, camera);

    device_.beginFrame(frame);
    device_.submitBatches(batcher_.data());
    device_.endFrame();

    RenderStats stats;
    stats.batches = batcher_.stats();
    stats.drawCalls = static_cast<std::uint32_t>(batcher_.data().batches.size());
    return stats;
}

}  // namespace voyabon::render2d

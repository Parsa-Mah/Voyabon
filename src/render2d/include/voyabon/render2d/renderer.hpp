// voyabon-render2d - Renderer2D facade.
//
// M8.1 owns only the headless frame flow: build the CPU mesh, submit it to the
// device, and report deterministic counters. M8.2 adds the SDL_GPU backend and
// the low-resolution pixel pass behind the same boundary.
#pragma once

#include <cstdint>

#include "voyabon/render2d/batcher.hpp"
#include "voyabon/render2d/gpu_device.hpp"

namespace voyabon::render2d {

struct RenderStats {
    BatchStats batches;
    std::uint32_t drawCalls = 0;
};

class Renderer2D {
public:
    explicit Renderer2D(GpuDevice& device);

    /// Uses the draw list's own camera.
    RenderStats render(const DrawList& list, const FrameDesc& frame);
    RenderStats render(const DrawList& list, const Camera2D& camera, const FrameDesc& frame);

    const QuadBatcher& batcher() const { return batcher_; }

private:
    GpuDevice& device_;
    QuadBatcher batcher_;
};

}  // namespace voyabon::render2d

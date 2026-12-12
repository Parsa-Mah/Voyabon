// voyabon-render2d - GPU backend boundary.
//
// Public headers never expose SDL types. M8.1 only needs frame submission and
// vertex/index batches; texture, sampler, and pipeline creation arrive with the
// SDL_GPU backend in M8.2.
#pragma once

#include <cstdint>

#include "voyabon/render2d/batcher.hpp"

namespace voyabon::render2d {

struct FrameDesc {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    /// Invalid means the swapchain; valid means an offscreen target.
    TextureHandle target;
};

class GpuDevice {
public:
    virtual ~GpuDevice() = default;

    virtual void beginFrame(const FrameDesc& frame) = 0;
    /// Vertices/indices are in virtual-screen pixels and painter's order.
    virtual void submitBatches(const BatchData& batches) = 0;
    virtual void endFrame() = 0;
};

}  // namespace voyabon::render2d

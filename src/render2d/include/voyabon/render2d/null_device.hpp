// voyabon-render2d - headless command-capture device.
//
// NullDevice keeps the full batch stream so tests can assert exact vertices,
// indices, batch breaks, and deterministic hashes without a window or GPU.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "voyabon/render2d/gpu_device.hpp"

namespace voyabon::render2d {

std::uint64_t hashVertexData(const std::vector<Vertex>& vertices);
std::uint64_t hashIndexData(const std::vector<std::uint32_t>& indices);

struct NullFrame {
    FrameDesc frame;
    BatchData data;
    std::uint64_t vertexHash = 0;
    std::uint64_t indexHash = 0;
    std::size_t submissionCount = 0;
};

class NullDevice final : public GpuDevice {
public:
    void beginFrame(const FrameDesc& frame) override;
    void submitBatches(const BatchData& batches) override;
    void endFrame() override;

    void reset();

    const NullFrame& lastFrame() const { return lastFrame_; }
    bool inFrame() const { return inFrame_; }
    /// False after an out-of-order begin/submit/end call. A test failure is more
    /// useful than silently accepting an invalid frame sequence.
    bool valid() const { return valid_; }
    std::size_t frameCount() const { return frameCount_; }

private:
    NullFrame lastFrame_;
    bool inFrame_ = false;
    bool valid_ = true;
    std::size_t frameCount_ = 0;
};

}  // namespace voyabon::render2d

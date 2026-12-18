// voyabon-render2d - headless command-capture device.
//
// NullDevice keeps the full batch stream and pass descriptors so tests can
// assert exact vertices, indices, batch breaks, resource lifecycles, pass
// order, and deterministic hashes without a window or GPU.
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
    bool hasScenePass = false;
    bool hasCompositePass = false;
    ScenePassDesc scene;
    CompositePassDesc composite;
};

struct NullTextureInfo {
    TextureHandle handle;
    TextureDesc desc;
    std::uint64_t contentHash = 0;
    bool alive = false;
};

struct NullPipelineInfo {
    PipelineHandle handle;
    PipelineDesc desc;
    bool alive = false;
};

class NullDevice final : public GpuDevice {
public:
    /// The command-capture device models every defined format (RGBA8 + ASTC4x4).
    bool supportsTextureFormat(TextureFormat format) const override;
    TextureHandle createTexture(const TextureDesc& desc,
                                const std::uint8_t* pixels = nullptr) override;
    void destroyTexture(TextureHandle texture) override;

    PipelineHandle createPipeline(const PipelineDesc& desc) override;
    void destroyPipeline(PipelineHandle pipeline) override;

    void beginFrame(const FrameDesc& frame) override;
    void beginScenePass(const ScenePassDesc& pass) override;
    void submitBatches(const BatchData& batches) override;
    void endScenePass() override;
    void composite(const CompositePassDesc& pass) override;
    void endFrame() override;

    void reset();

    const NullFrame& lastFrame() const { return lastFrame_; }
    bool inFrame() const { return inFrame_; }
    /// False after an out-of-order call or invalid resource/pass descriptor. A
    /// test failure is more useful than silently accepting an invalid sequence.
    bool valid() const { return valid_; }
    std::size_t frameCount() const { return frameCount_; }

    std::size_t liveTextureCount() const;
    std::size_t livePipelineCount() const;
    bool hasTexture(TextureHandle texture) const;
    bool hasPipeline(PipelineHandle pipeline) const;
    const NullTextureInfo* textureInfo(TextureHandle texture) const;
    const NullPipelineInfo* pipelineInfo(PipelineHandle pipeline) const;

private:
    NullFrame lastFrame_;
    std::vector<NullTextureInfo> textures_;
    std::vector<NullPipelineInfo> pipelines_;
    bool inFrame_ = false;
    bool scenePassOpen_ = false;
    bool scenePassDone_ = false;
    bool compositeDone_ = false;
    bool valid_ = true;
    std::size_t frameCount_ = 0;
};

}  // namespace voyabon::render2d

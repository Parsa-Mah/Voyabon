#include "voyabon/render2d/null_device.hpp"

#include <bit>

namespace voyabon::render2d {
namespace {

constexpr std::uint64_t kFnvOffset = 14695981039346656037ull;
constexpr std::uint64_t kFnvPrime = 1099511628211ull;

void hashWord(std::uint64_t& hash, std::uint32_t word) {
    for (int shift = 0; shift < 32; shift += 8) {
        hash ^= static_cast<std::uint8_t>((word >> shift) & 0xFFu);
        hash *= kFnvPrime;
    }
}

void hashFloat(std::uint64_t& hash, float value) {
    hashWord(hash, std::bit_cast<std::uint32_t>(value));
}

std::uint64_t hashBytes(const std::uint8_t* data, std::size_t size) {
    std::uint64_t hash = kFnvOffset;
    for (std::size_t index = 0; index < size; ++index) {
        hash ^= data[index];
        hash *= kFnvPrime;
    }
    return hash;
}

}  // namespace

std::uint64_t hashVertexData(const std::vector<Vertex>& vertices) {
    std::uint64_t hash = kFnvOffset;
    for (const Vertex& vertex : vertices) {
        hashFloat(hash, vertex.x);
        hashFloat(hash, vertex.y);
        hashFloat(hash, vertex.u);
        hashFloat(hash, vertex.v);
        hashWord(hash, vertex.color);
    }
    return hash;
}

std::uint64_t hashIndexData(const std::vector<std::uint32_t>& indices) {
    std::uint64_t hash = kFnvOffset;
    for (std::uint32_t index : indices) {
        hashWord(hash, index);
    }
    return hash;
}

bool NullDevice::supportsTextureFormat(TextureFormat format) const {
    return format == TextureFormat::RGBA8 || format == TextureFormat::ASTC4x4;
}

TextureHandle NullDevice::createTexture(const TextureDesc& desc, const std::uint8_t* pixels) {
    if (!desc.valid() || (desc.usage == TextureUsage::Sampled && pixels == nullptr) ||
        (desc.format != TextureFormat::RGBA8 && desc.usage != TextureUsage::Sampled)) {
        valid_ = false;
        return kNoTexture;
    }
    const std::uint64_t byteSize = textureFormatByteSize(desc.format, desc.width, desc.height);
    const std::uint64_t contentHash =
        pixels != nullptr ? hashBytes(pixels, static_cast<std::size_t>(byteSize)) : 0;
    const auto id = static_cast<std::uint32_t>(textures_.size() + 1);
    const TextureHandle handle{id};
    textures_.push_back({handle, desc, contentHash, true});
    return handle;
}

void NullDevice::destroyTexture(TextureHandle texture) {
    const auto index = static_cast<std::size_t>(texture.id);
    if (!texture.valid() || index > textures_.size() || !textures_[index - 1].alive) {
        valid_ = false;
        return;
    }
    textures_[index - 1].alive = false;
}

PipelineHandle NullDevice::createPipeline(const PipelineDesc& desc) {
    if (desc.kind == PipelineKind::Composite && desc.targetFormat != TextureFormat::RGBA8) {
        // Only the RGBA8 baseline format is defined in M8.2.
        return kNoPipeline;
    }
    const auto id = static_cast<std::uint32_t>(pipelines_.size() + 1);
    const PipelineHandle handle{id};
    pipelines_.push_back({handle, desc, true});
    return handle;
}

void NullDevice::destroyPipeline(PipelineHandle pipeline) {
    const auto index = static_cast<std::size_t>(pipeline.id);
    if (!pipeline.valid() || index > pipelines_.size() || !pipelines_[index - 1].alive) {
        valid_ = false;
        return;
    }
    pipelines_[index - 1].alive = false;
}

void NullDevice::beginFrame(const FrameDesc& frame) {
    if (inFrame_) {
        valid_ = false;
    }
    inFrame_ = true;
    scenePassOpen_ = false;
    scenePassDone_ = false;
    compositeDone_ = false;
    lastFrame_ = {};
    lastFrame_.frame = frame;
}

void NullDevice::beginScenePass(const ScenePassDesc& pass) {
    if (!inFrame_ || scenePassOpen_ || scenePassDone_ || compositeDone_ || !pass.valid() ||
        !hasTexture(pass.target)) {
        valid_ = false;
        return;
    }
    scenePassOpen_ = true;
    lastFrame_.hasScenePass = true;
    lastFrame_.scene = pass;
}

void NullDevice::submitBatches(const BatchData& batches) {
    if (!inFrame_ || !scenePassOpen_) {
        valid_ = false;
        return;
    }

    const std::size_t baseVertex = lastFrame_.data.vertices.size();
    const std::size_t baseIndex = lastFrame_.data.indices.size();

    lastFrame_.data.vertices.insert(lastFrame_.data.vertices.end(), batches.vertices.begin(),
                                    batches.vertices.end());
    for (std::uint32_t index : batches.indices) {
        lastFrame_.data.indices.push_back(static_cast<std::uint32_t>(baseVertex) + index);
    }
    for (const Batch& batch : batches.batches) {
        Batch shifted = batch;
        shifted.firstIndex = static_cast<std::uint32_t>(baseIndex) + batch.firstIndex;
        lastFrame_.data.batches.push_back(shifted);
    }
    ++lastFrame_.submissionCount;
}

void NullDevice::endScenePass() {
    if (!inFrame_ || !scenePassOpen_) {
        valid_ = false;
        return;
    }
    scenePassOpen_ = false;
    scenePassDone_ = true;
}

void NullDevice::composite(const CompositePassDesc& pass) {
    if (!inFrame_ || !scenePassDone_ || compositeDone_ || !pass.valid() ||
        !hasTexture(pass.source) || (pass.target.valid() && !hasTexture(pass.target))) {
        valid_ = false;
        return;
    }
    compositeDone_ = true;
    lastFrame_.hasCompositePass = true;
    lastFrame_.composite = pass;
}

void NullDevice::endFrame() {
    if (!inFrame_ || scenePassOpen_ || !scenePassDone_ || !compositeDone_) {
        valid_ = false;
        return;
    }
    inFrame_ = false;
    ++frameCount_;
    lastFrame_.vertexHash = hashVertexData(lastFrame_.data.vertices);
    lastFrame_.indexHash = hashIndexData(lastFrame_.data.indices);
}

void NullDevice::reset() {
    lastFrame_ = {};
    textures_.clear();
    pipelines_.clear();
    inFrame_ = false;
    scenePassOpen_ = false;
    scenePassDone_ = false;
    compositeDone_ = false;
    valid_ = true;
    frameCount_ = 0;
}

std::size_t NullDevice::liveTextureCount() const {
    std::size_t count = 0;
    for (const NullTextureInfo& texture : textures_) {
        if (texture.alive) {
            ++count;
        }
    }
    return count;
}

std::size_t NullDevice::livePipelineCount() const {
    std::size_t count = 0;
    for (const NullPipelineInfo& pipeline : pipelines_) {
        if (pipeline.alive) {
            ++count;
        }
    }
    return count;
}

bool NullDevice::hasTexture(TextureHandle texture) const {
    const auto index = static_cast<std::size_t>(texture.id);
    return texture.valid() && index <= textures_.size() && textures_[index - 1].alive;
}

bool NullDevice::hasPipeline(PipelineHandle pipeline) const {
    const auto index = static_cast<std::size_t>(pipeline.id);
    return pipeline.valid() && index <= pipelines_.size() && pipelines_[index - 1].alive;
}

const NullTextureInfo* NullDevice::textureInfo(TextureHandle texture) const {
    const auto index = static_cast<std::size_t>(texture.id);
    if (!texture.valid() || index > textures_.size()) {
        return nullptr;
    }
    return &textures_[index - 1];
}

const NullPipelineInfo* NullDevice::pipelineInfo(PipelineHandle pipeline) const {
    const auto index = static_cast<std::size_t>(pipeline.id);
    if (!pipeline.valid() || index > pipelines_.size()) {
        return nullptr;
    }
    return &pipelines_[index - 1];
}

}  // namespace voyabon::render2d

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

void NullDevice::beginFrame(const FrameDesc& frame) {
    if (inFrame_) {
        valid_ = false;
    }
    inFrame_ = true;
    lastFrame_ = {};
    lastFrame_.frame = frame;
}

void NullDevice::submitBatches(const BatchData& batches) {
    if (!inFrame_) {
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

void NullDevice::endFrame() {
    if (!inFrame_) {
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
    inFrame_ = false;
    valid_ = true;
    frameCount_ = 0;
}

}  // namespace voyabon::render2d

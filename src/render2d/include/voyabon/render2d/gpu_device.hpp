// voyabon-render2d - GPU backend boundary.
//
// Public headers never expose SDL types. The boundary owns texture and
// pipeline resource lifecycles plus the ordered frame passes: one scene pass
// into a low-resolution RGBA8 target, then one nearest-sampled composite pass
// into the swapchain (invalid target handle) or an offscreen target.
#pragma once

#include <cstdint>

#include "voyabon/render2d/batcher.hpp"
#include "voyabon/render2d/composite_layout.hpp"
#include "voyabon/render2d/paper.hpp"

namespace voyabon::render2d {

/// Sampled texture formats. RGBA8 is the universal baseline on every backend.
/// ASTC4x4 is the optional mobile compressed format (4x4 blocks, 16 bytes per
/// block, block-aligned dimensions, sampled-only; no render-target usage).
enum class TextureFormat : std::uint8_t { RGBA8 = 0, ASTC4x4 = 1 };

inline constexpr const char* textureFormatName(TextureFormat format) {
    switch (format) {
        case TextureFormat::RGBA8:
            return "rgba8";
        case TextureFormat::ASTC4x4:
            return "astc4x4";
    }
    return "unknown";
}

/// Payload size in bytes for a tightly packed texture of `format` and size.
/// RGBA8 is width * height * 4. ASTC4x4 requires width and height multiples of
/// 4 and is (width / 4) * (height / 4) * 16. Returns 0 for invalid sizes.
inline constexpr std::uint64_t textureFormatByteSize(TextureFormat format, std::uint32_t width,
                                                     std::uint32_t height) {
    if (width == 0 || height == 0) {
        return 0;
    }
    switch (format) {
        case TextureFormat::RGBA8:
            return static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) * 4U;
        case TextureFormat::ASTC4x4:
            if (width % 4U != 0 || height % 4U != 0) {
                return 0;
            }
            return static_cast<std::uint64_t>(width / 4U) *
                   static_cast<std::uint64_t>(height / 4U) * 16U;
    }
    return 0;
}

enum class TextureUsage : std::uint8_t {
    Sampled = 0,
    RenderTarget = 1,
    SampledRenderTarget = 2,
};

struct TextureDesc {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    TextureFormat format = TextureFormat::RGBA8;
    TextureUsage usage = TextureUsage::Sampled;

    bool valid() const { return textureFormatByteSize(format, width, height) > 0; }
    friend bool operator==(const TextureDesc&, const TextureDesc&) = default;
};

enum class PipelineKind : std::uint8_t { Sprite = 0, Composite = 1 };

struct PipelineDesc {
    PipelineKind kind = PipelineKind::Sprite;
    MaterialId material = MaterialId::Unlit;
    BlendMode blend = BlendMode::Alpha;
    TextureFormat targetFormat = TextureFormat::RGBA8;

    friend bool operator==(const PipelineDesc&, const PipelineDesc&) = default;
};

struct PipelineHandle {
    std::uint32_t id = 0;

    constexpr bool valid() const { return id != 0; }
    friend constexpr bool operator==(PipelineHandle, PipelineHandle) = default;
    friend constexpr auto operator<=>(PipelineHandle, PipelineHandle) = default;
};

inline constexpr PipelineHandle kNoPipeline{};

struct FrameDesc {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    /// Invalid means the swapchain; valid means an offscreen target.
    TextureHandle target;
};

struct ScenePassDesc {
    TextureHandle target;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    TextureFormat format = TextureFormat::RGBA8;
    Color clearColor = Color::black();
    /// Paper-tier forward lighting state in virtual-screen pixels. The default
    /// has no active lights and plain ambient-only Lit behavior.
    LightingDesc lighting;

    bool valid() const { return target.valid() && width > 0 && height > 0 && lighting.valid(); }
};

struct CompositePassDesc {
    /// Low-resolution scene texture to sample with nearest filtering.
    TextureHandle source;
    /// Invalid means the swapchain; valid means an offscreen target.
    TextureHandle target;
    CompositeLayout layout;
    /// Letterbox/pillarbox clear color.
    Color clearColor = Color::black();

    bool valid() const { return source.valid() && layout.valid(); }
};

class GpuDevice {
public:
    virtual ~GpuDevice() = default;

    /// Reports whether sampled textures of `format` can be created on this
    /// device. RGBA8 is always supported; ASTC4x4 depends on the backend/driver.
    virtual bool supportsTextureFormat(TextureFormat format) const {
        return format == TextureFormat::RGBA8;
    }

    /// Creates a texture resource. For sampled textures `pixels` must point to
    /// `textureFormatByteSize(desc.format, width, height)` bytes (row-major,
    /// top-left origin; ASTC4x4 is packed 4x4 blocks and sampled-only); render
    /// targets may pass nullptr and must use RGBA8. Returns kNoTexture on
    /// failure.
    virtual TextureHandle createTexture(const TextureDesc& desc,
                                        const std::uint8_t* pixels = nullptr) = 0;
    virtual void destroyTexture(TextureHandle texture) = 0;

    /// Optional backend-native texture identifier for presentation layers such
    /// as ImGui::Image (for SDL_GPU this is the SDL_GPUTexture* value). Returns
    /// 0 for headless devices or invalid handles; the handle still belongs to
    /// the device and stays valid until destroyTexture()/device destruction.
    virtual std::uintptr_t nativeTextureId(TextureHandle texture) const {
        (void)texture;
        return 0;
    }

    virtual PipelineHandle createPipeline(const PipelineDesc& desc) = 0;
    virtual void destroyPipeline(PipelineHandle pipeline) = 0;

    virtual void beginFrame(const FrameDesc& frame) = 0;
    /// Scene pass: clears `target` and receives indexed sprite/text batches.
    virtual void beginScenePass(const ScenePassDesc& pass) = 0;
    /// Vertices/indices are in virtual-screen pixels and painter's order.
    virtual void submitBatches(const BatchData& batches) = 0;
    virtual void endScenePass() = 0;
    /// Composite pass: nearest-samples `source` into `layout.viewport` of the
    /// pass target (or the swapchain when the target handle is invalid).
    virtual void composite(const CompositePassDesc& pass) = 0;
    virtual void endFrame() = 0;
};

}  // namespace voyabon::render2d

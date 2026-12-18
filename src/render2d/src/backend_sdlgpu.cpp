#include "voyabon/render2d/sdlgpu_device.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "render2d_shaders.hpp"
#include "voyabon/render2d/batcher.hpp"
#include "voyabon/render2d/font.hpp"

namespace voyabon::render2d {
namespace {

constexpr SDL_GPUShaderFormat kRequestedShaderFormats =
    SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXBC | SDL_GPU_SHADERFORMAT_DXIL |
    SDL_GPU_SHADERFORMAT_MSL;

constexpr SDL_GPUTextureFormat kSceneFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

constexpr std::uint32_t kInitialBufferBytes = 4096;
constexpr std::uint32_t kBufferAlignment = 256;

std::uint32_t alignBytes(std::uint32_t value, std::uint32_t alignment) {
    return (value + alignment - 1U) & ~(alignment - 1U);
}

SDL_FColor toFColor(Color color) {
    return SDL_FColor{static_cast<float>(color.r) / 255.0f, static_cast<float>(color.g) / 255.0f,
                      static_cast<float>(color.b) / 255.0f, static_cast<float>(color.a) / 255.0f};
}

SDL_GPUTextureFormat toSdlFormat(TextureFormat format) {
    switch (format) {
        case TextureFormat::RGBA8:
            return kSceneFormat;
        case TextureFormat::ASTC4x4:
            return SDL_GPU_TEXTUREFORMAT_ASTC_4x4_UNORM;
    }
    return SDL_GPU_TEXTUREFORMAT_INVALID;
}

std::string sdlError(const char* context) {
    const char* detail = SDL_GetError();
    std::string result = context;
    if (detail != nullptr && *detail != '\0') {
        result += ": ";
        result += detail;
    }
    return result;
}

std::string shaderFormatName(SDL_GPUShaderFormat format) {
    if (format == SDL_GPU_SHADERFORMAT_SPIRV) {
        return "spirv";
    }
    if (format == SDL_GPU_SHADERFORMAT_DXBC) {
        return "dxbc";
    }
    if (format == SDL_GPU_SHADERFORMAT_DXIL) {
        return "dxil";
    }
    if (format == SDL_GPU_SHADERFORMAT_MSL) {
        return "msl";
    }
    return "none";
}

struct ShaderBlob {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
};

enum class ShaderId : std::uint8_t {
    SpriteVertex,
    SpriteFragment,
    MaskedFragment,
    LitFragment,
    CompositeVertex,
    CompositeFragment,
};

ShaderBlob selectShaderBlob(ShaderId id, SDL_GPUShaderFormat format) {
    using namespace shader_data;
    if (format == SDL_GPU_SHADERFORMAT_SPIRV) {
        switch (id) {
            case ShaderId::SpriteVertex:
                return {sprite_vert_spirv, sprite_vert_spirv_size};
            case ShaderId::SpriteFragment:
                return {sprite_frag_spirv, sprite_frag_spirv_size};
            case ShaderId::MaskedFragment:
                return {masked_frag_spirv, masked_frag_spirv_size};
            case ShaderId::LitFragment:
                return {lit_frag_spirv, lit_frag_spirv_size};
            case ShaderId::CompositeVertex:
                return {composite_vert_spirv, composite_vert_spirv_size};
            case ShaderId::CompositeFragment:
                return {composite_frag_spirv, composite_frag_spirv_size};
        }
    }
    if (format == SDL_GPU_SHADERFORMAT_DXBC) {
        switch (id) {
            case ShaderId::SpriteVertex:
                return {sprite_vert_dxbc, sprite_vert_dxbc_size};
            case ShaderId::SpriteFragment:
                return {sprite_frag_dxbc, sprite_frag_dxbc_size};
            case ShaderId::MaskedFragment:
                return {masked_frag_dxbc, masked_frag_dxbc_size};
            case ShaderId::LitFragment:
                return {lit_frag_dxbc, lit_frag_dxbc_size};
            case ShaderId::CompositeVertex:
                return {composite_vert_dxbc, composite_vert_dxbc_size};
            case ShaderId::CompositeFragment:
                return {composite_frag_dxbc, composite_frag_dxbc_size};
        }
    }
    if (format == SDL_GPU_SHADERFORMAT_DXIL) {
        switch (id) {
            case ShaderId::SpriteVertex:
                return {sprite_vert_dxil, sprite_vert_dxil_size};
            case ShaderId::SpriteFragment:
                return {sprite_frag_dxil, sprite_frag_dxil_size};
            case ShaderId::MaskedFragment:
                return {masked_frag_dxil, masked_frag_dxil_size};
            case ShaderId::LitFragment:
                return {lit_frag_dxil, lit_frag_dxil_size};
            case ShaderId::CompositeVertex:
                return {composite_vert_dxil, composite_vert_dxil_size};
            case ShaderId::CompositeFragment:
                return {composite_frag_dxil, composite_frag_dxil_size};
        }
    }
    if (format == SDL_GPU_SHADERFORMAT_MSL) {
        switch (id) {
            case ShaderId::SpriteVertex:
                return {sprite_vert_msl, sprite_vert_msl_size};
            case ShaderId::SpriteFragment:
                return {sprite_frag_msl, sprite_frag_msl_size};
            case ShaderId::MaskedFragment:
                return {masked_frag_msl, masked_frag_msl_size};
            case ShaderId::LitFragment:
                return {lit_frag_msl, lit_frag_msl_size};
            case ShaderId::CompositeVertex:
                return {composite_vert_msl, composite_vert_msl_size};
            case ShaderId::CompositeFragment:
                return {composite_frag_msl, composite_frag_msl_size};
        }
    }
    return {};
}

SDL_GPUColorTargetBlendState makeBlendState(BlendMode mode) {
    SDL_GPUColorTargetBlendState blend{};
    blend.enable_color_write_mask = false;
    blend.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G |
                             SDL_GPU_COLORCOMPONENT_B | SDL_GPU_COLORCOMPONENT_A;
    blend.color_blend_op = SDL_GPU_BLENDOP_ADD;
    blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    switch (mode) {
        case BlendMode::Opaque:
            blend.enable_blend = false;
            blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
            blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
            break;
        case BlendMode::Alpha:
            blend.enable_blend = true;
            blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
            blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            break;
        case BlendMode::Additive:
            blend.enable_blend = true;
            blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
            blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            break;
    }
    return blend;
}

std::uint64_t pipelineKey(const PipelineDesc& desc, SDL_GPUTextureFormat targetFormat) {
    return static_cast<std::uint64_t>(desc.kind) |
           (static_cast<std::uint64_t>(desc.material) << 8U) |
           (static_cast<std::uint64_t>(desc.blend) << 16U) |
           (static_cast<std::uint64_t>(targetFormat) << 32U);
}

struct alignas(16) SpriteUniforms {
    float viewport[4] = {1.0f, 1.0f, 0.0f, 0.0f};
};

struct alignas(16) LightingUniforms {
    float ambientAndEnabled[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float lightParams[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float lightPosRadius[kMaxForwardLights][4] = {};
    float lightColor[kMaxForwardLights][4] = {};
};

static_assert(sizeof(LightingUniforms) == 288,
              "LightingUniforms must match the std140 cbuffer layout in lit.frag.hlsl");

LightingUniforms packLighting(const LightingDesc& lighting) {
    LightingUniforms uniforms;
    uniforms.ambientAndEnabled[0] = static_cast<float>(lighting.ambientColor.r) / 255.0f;
    uniforms.ambientAndEnabled[1] = static_cast<float>(lighting.ambientColor.g) / 255.0f;
    uniforms.ambientAndEnabled[2] = static_cast<float>(lighting.ambientColor.b) / 255.0f;
    uniforms.ambientAndEnabled[3] = lighting.enabled ? 1.0f : 0.0f;
    const std::uint32_t count = std::min(lighting.lightCount, kMaxForwardLights);
    uniforms.lightParams[0] = static_cast<float>(count);
    for (std::uint32_t index = 0; index < count; ++index) {
        const ForwardLight& light = lighting.lights[index];
        uniforms.lightPosRadius[index][0] = light.screenPosition.x;
        uniforms.lightPosRadius[index][1] = light.screenPosition.y;
        uniforms.lightPosRadius[index][2] = light.radius;
        uniforms.lightPosRadius[index][3] = light.global ? 1.0f : 0.0f;
        uniforms.lightColor[index][0] = static_cast<float>(light.color.r) / 255.0f;
        uniforms.lightColor[index][1] = static_cast<float>(light.color.g) / 255.0f;
        uniforms.lightColor[index][2] = static_cast<float>(light.color.b) / 255.0f;
        uniforms.lightColor[index][3] = light.intensity;
    }
    return uniforms;
}

}  // namespace

struct SdlGpuDevice::Impl {
    struct TextureEntry {
        SDL_GPUTexture* texture = nullptr;
        TextureDesc desc;
        bool alive = false;
    };

    struct PipelineEntry {
        SDL_GPUGraphicsPipeline* pipeline = nullptr;
        PipelineDesc desc;
        SDL_GPUTextureFormat targetFormat = kSceneFormat;
        bool alive = false;
    };

    enum class FrameStage : std::uint8_t { Idle, InFrame, SceneOpen, SceneDone, CompositeDone };

    SDL_GPUDevice* device = nullptr;
    SDL_Window* window = nullptr;
    SDL_GPUTextureFormat swapchainFormat = SDL_GPU_TEXTUREFORMAT_INVALID;
    std::uint32_t swapchainWidth = 0;
    std::uint32_t swapchainHeight = 0;
    bool ownsVideo = false;

    SdlGpuDeviceInfo info;
    std::string error;

    SDL_GPUShaderFormat shaderFormat = SDL_GPU_SHADERFORMAT_INVALID;
    std::string entrypoint = "main";
    SDL_GPUShader* spriteVertexShader = nullptr;
    SDL_GPUShader* spriteFragmentShader = nullptr;
    SDL_GPUShader* maskedFragmentShader = nullptr;
    SDL_GPUShader* litFragmentShader = nullptr;
    SDL_GPUShader* compositeVertexShader = nullptr;
    SDL_GPUShader* compositeFragmentShader = nullptr;
    SDL_GPUSampler* nearestSampler = nullptr;
    SDL_GPUTexture* whiteTexture = nullptr;
    SDL_GPUTexture* flatNormalTexture = nullptr;
    SDL_GPUTexture* fontTexture = nullptr;
    TextureDesc fontDesc;

    std::vector<TextureEntry> textures;
    std::vector<PipelineEntry> pipelines;
    std::unordered_map<std::uint64_t, std::uint32_t> pipelineCache;

    FrameStage stage = FrameStage::Idle;
    bool frameActive = false;
    bool frameAborted = false;
    bool frameSkipped = false;
    FrameDesc frameDesc;
    SDL_GPUCommandBuffer* command = nullptr;
    SDL_GPUTexture* frameTarget = nullptr;
    SDL_GPUTextureFormat frameTargetFormat = kSceneFormat;
    std::uint32_t frameTargetWidth = 0;
    std::uint32_t frameTargetHeight = 0;
    bool frameTargetIsSwapchain = false;
    SDL_GPUTexture* swapchainTexture = nullptr;
    ScenePassDesc scenePass;
    SDL_GPUTexture* sceneTexture = nullptr;

    std::vector<Vertex> frameVertices;
    std::vector<std::uint32_t> frameIndices;
    std::vector<Batch> frameBatches;

    SDL_GPUBuffer* vertexBuffer = nullptr;
    std::uint32_t vertexBufferCapacity = 0;
    SDL_GPUBuffer* indexBuffer = nullptr;
    std::uint32_t indexBufferCapacity = 0;
    SDL_GPUTransferBuffer* uploadTransfer = nullptr;
    std::uint32_t uploadTransferCapacity = 0;
    std::uint64_t frameCount = 0;

    ~Impl() { cleanup(); }

    bool fail(const std::string& message) {
        if (error.empty()) {
            error = message;
        }
        return false;
    }

    void cleanup() {
        if (command != nullptr) {
            SDL_CancelGPUCommandBuffer(command);
            command = nullptr;
        }
        if (device != nullptr) {
            SDL_WaitForGPUIdle(device);
            if (window != nullptr) {
                SDL_ReleaseWindowFromGPUDevice(device, window);
                window = nullptr;
            }
            for (PipelineEntry& entry : pipelines) {
                if (entry.alive && entry.pipeline != nullptr) {
                    SDL_ReleaseGPUGraphicsPipeline(device, entry.pipeline);
                }
                entry.alive = false;
                entry.pipeline = nullptr;
            }
            pipelines.clear();
            pipelineCache.clear();
            releaseShader(spriteVertexShader);
            releaseShader(spriteFragmentShader);
            releaseShader(maskedFragmentShader);
            releaseShader(litFragmentShader);
            releaseShader(compositeVertexShader);
            releaseShader(compositeFragmentShader);
            for (TextureEntry& entry : textures) {
                if (entry.alive && entry.texture != nullptr) {
                    SDL_ReleaseGPUTexture(device, entry.texture);
                }
                entry.alive = false;
                entry.texture = nullptr;
            }
            textures.clear();
            if (whiteTexture != nullptr) {
                SDL_ReleaseGPUTexture(device, whiteTexture);
                whiteTexture = nullptr;
            }
            if (flatNormalTexture != nullptr) {
                SDL_ReleaseGPUTexture(device, flatNormalTexture);
                flatNormalTexture = nullptr;
            }
            if (fontTexture != nullptr) {
                SDL_ReleaseGPUTexture(device, fontTexture);
                fontTexture = nullptr;
            }
            if (vertexBuffer != nullptr) {
                SDL_ReleaseGPUBuffer(device, vertexBuffer);
                vertexBuffer = nullptr;
            }
            if (indexBuffer != nullptr) {
                SDL_ReleaseGPUBuffer(device, indexBuffer);
                indexBuffer = nullptr;
            }
            if (uploadTransfer != nullptr) {
                SDL_ReleaseGPUTransferBuffer(device, uploadTransfer);
                uploadTransfer = nullptr;
            }
            if (nearestSampler != nullptr) {
                SDL_ReleaseGPUSampler(device, nearestSampler);
                nearestSampler = nullptr;
            }
            SDL_DestroyGPUDevice(device);
            device = nullptr;
        }
        if (ownsVideo) {
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
            ownsVideo = false;
        }
    }

    void releaseShader(SDL_GPUShader*& shader) {
        if (shader != nullptr && device != nullptr) {
            SDL_ReleaseGPUShader(device, shader);
        }
        shader = nullptr;
    }

    SDL_GPUShader* createShader(ShaderId id, SDL_GPUShaderStage stage, std::uint32_t samplers,
                                std::uint32_t uniformBuffers) {
        const ShaderBlob blob = selectShaderBlob(id, shaderFormat);
        if (blob.data == nullptr || blob.size == 0) {
            fail("render2d sdlgpu: missing embedded shader artifact");
            return nullptr;
        }
        SDL_GPUShaderCreateInfo create{};
        create.code = blob.data;
        create.code_size = blob.size;
        create.entrypoint = entrypoint.c_str();
        create.format = shaderFormat;
        create.stage = stage;
        create.num_samplers = samplers;
        create.num_uniform_buffers = uniformBuffers;
        create.num_storage_textures = 0;
        create.num_storage_buffers = 0;
        SDL_GPUShader* shader = SDL_CreateGPUShader(device, &create);
        if (shader == nullptr) {
            fail(sdlError("SDL_CreateGPUShader"));
        }
        return shader;
    }

    bool uploadTexture(SDL_GPUTexture* texture, std::uint32_t width, std::uint32_t height,
                       TextureFormat format, const std::uint8_t* pixels) {
        const std::uint64_t byteSize = textureFormatByteSize(format, width, height);
        if (byteSize == 0 || byteSize > std::numeric_limits<std::uint32_t>::max()) {
            return fail("render2d sdlgpu: texture upload size out of range");
        }
        const std::size_t byteCount = static_cast<std::size_t>(byteSize);
        SDL_GPUTransferBufferCreateInfo transferInfo{};
        transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        transferInfo.size = static_cast<Uint32>(byteCount);
        SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device, &transferInfo);
        if (transfer == nullptr) {
            return fail(sdlError("SDL_CreateGPUTransferBuffer (texture upload)"));
        }
        void* mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
        if (mapped == nullptr) {
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            return fail(sdlError("SDL_MapGPUTransferBuffer (texture upload)"));
        }
        std::memcpy(mapped, pixels, byteCount);
        SDL_UnmapGPUTransferBuffer(device, transfer);

        SDL_GPUCommandBuffer* uploadCommand = SDL_AcquireGPUCommandBuffer(device);
        if (uploadCommand == nullptr) {
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            return fail(sdlError("SDL_AcquireGPUCommandBuffer (texture upload)"));
        }
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(uploadCommand);
        if (copy == nullptr) {
            SDL_CancelGPUCommandBuffer(uploadCommand);
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            return fail(sdlError("SDL_BeginGPUCopyPass (texture upload)"));
        }
        SDL_GPUTextureTransferInfo source{};
        source.transfer_buffer = transfer;
        source.offset = 0;
        // Compressed block layouts are tightly packed (0/0 tells SDL to use
        // the upload region dimensions); uncompressed rows stay explicit.
        if (format == TextureFormat::ASTC4x4) {
            source.pixels_per_row = 0;
            source.rows_per_layer = 0;
        } else {
            source.pixels_per_row = width;
            source.rows_per_layer = height;
        }
        SDL_GPUTextureRegion destination{};
        destination.texture = texture;
        destination.mip_level = 0;
        destination.layer = 0;
        destination.x = 0;
        destination.y = 0;
        destination.z = 0;
        destination.w = width;
        destination.h = height;
        destination.d = 1;
        SDL_UploadToGPUTexture(copy, &source, &destination, false);
        SDL_EndGPUCopyPass(copy);
        if (!SDL_SubmitGPUCommandBuffer(uploadCommand)) {
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            return fail(sdlError("SDL_SubmitGPUCommandBuffer (texture upload)"));
        }
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        return true;
    }

    SDL_GPUTexture* createSdlTexture(std::uint32_t width, std::uint32_t height,
                                     TextureFormat format, SDL_GPUTextureUsageFlags usage) {
        SDL_GPUTextureCreateInfo create{};
        create.type = SDL_GPU_TEXTURETYPE_2D;
        create.format = toSdlFormat(format);
        create.usage = usage;
        create.width = width;
        create.height = height;
        create.layer_count_or_depth = 1;
        create.num_levels = 1;
        create.sample_count = SDL_GPU_SAMPLECOUNT_1;
        SDL_GPUTexture* texture = SDL_CreateGPUTexture(device, &create);
        if (texture == nullptr) {
            fail(sdlError("SDL_CreateGPUTexture"));
        }
        return texture;
    }

    bool createInternalTexture(std::uint32_t width, std::uint32_t height,
                               const std::uint8_t* pixels, SDL_GPUTexture*& outTexture,
                               const char* label) {
        outTexture =
            createSdlTexture(width, height, TextureFormat::RGBA8, SDL_GPU_TEXTUREUSAGE_SAMPLER);
        if (outTexture == nullptr) {
            fail(std::string("render2d sdlgpu: cannot create ") + label);
            return false;
        }
        if (!uploadTexture(outTexture, width, height, TextureFormat::RGBA8, pixels)) {
            return false;
        }
        return true;
    }

    bool init(const SdlGpuDeviceOptions& options) {
        if (!SDL_WasInit(SDL_INIT_VIDEO)) {
            if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
                return fail(sdlError("SDL_InitSubSystem(SDL_INIT_VIDEO)"));
            }
            ownsVideo = true;
        }
        device = SDL_CreateGPUDevice(kRequestedShaderFormats, options.debug, nullptr);
        if (device == nullptr) {
            return fail(sdlError("SDL_CreateGPUDevice"));
        }

        const char* driver = SDL_GetGPUDeviceDriver(device);
        if (driver != nullptr) {
            info.driver = driver;
        }
        const SDL_PropertiesID properties = SDL_GetGPUDeviceProperties(device);
        if (properties != 0) {
            const auto readString = [properties](const char* key) -> std::string {
                const char* value = SDL_GetStringProperty(properties, key, nullptr);
                return value != nullptr ? std::string(value) : std::string();
            };
            info.deviceName = readString(SDL_PROP_GPU_DEVICE_NAME_STRING);
            info.driverVersion = readString(SDL_PROP_GPU_DEVICE_DRIVER_VERSION_STRING);
        }

        const SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device);
        if ((formats & SDL_GPU_SHADERFORMAT_SPIRV) != 0) {
            shaderFormat = SDL_GPU_SHADERFORMAT_SPIRV;
        } else if ((formats & SDL_GPU_SHADERFORMAT_DXBC) != 0) {
            shaderFormat = SDL_GPU_SHADERFORMAT_DXBC;
        } else if ((formats & SDL_GPU_SHADERFORMAT_DXIL) != 0) {
            shaderFormat = SDL_GPU_SHADERFORMAT_DXIL;
        } else if ((formats & SDL_GPU_SHADERFORMAT_MSL) != 0) {
            shaderFormat = SDL_GPU_SHADERFORMAT_MSL;
        } else {
            return fail("render2d sdlgpu: GPU device supports no committed shader format");
        }
        info.shaderFormat = shaderFormatName(shaderFormat);
        entrypoint = shaderFormat == SDL_GPU_SHADERFORMAT_MSL ? "main0" : "main";

        spriteVertexShader = createShader(ShaderId::SpriteVertex, SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
        if (spriteVertexShader == nullptr) {
            return false;
        }
        spriteFragmentShader =
            createShader(ShaderId::SpriteFragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
        if (spriteFragmentShader == nullptr) {
            return false;
        }
        maskedFragmentShader =
            createShader(ShaderId::MaskedFragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
        if (maskedFragmentShader == nullptr) {
            return false;
        }
        litFragmentShader = createShader(ShaderId::LitFragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 2, 1);
        if (litFragmentShader == nullptr) {
            return false;
        }
        compositeVertexShader =
            createShader(ShaderId::CompositeVertex, SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
        if (compositeVertexShader == nullptr) {
            return false;
        }
        compositeFragmentShader =
            createShader(ShaderId::CompositeFragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
        if (compositeFragmentShader == nullptr) {
            return false;
        }

        SDL_GPUSamplerCreateInfo samplerInfo{};
        samplerInfo.min_filter = SDL_GPU_FILTER_NEAREST;
        samplerInfo.mag_filter = SDL_GPU_FILTER_NEAREST;
        samplerInfo.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        samplerInfo.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        samplerInfo.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        samplerInfo.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        nearestSampler = SDL_CreateGPUSampler(device, &samplerInfo);
        if (nearestSampler == nullptr) {
            return fail(sdlError("SDL_CreateGPUSampler"));
        }

        constexpr std::uint8_t kWhitePixel[4] = {255, 255, 255, 255};
        if (!createInternalTexture(1, 1, kWhitePixel, whiteTexture, "white fallback texture")) {
            return false;
        }
        constexpr std::uint8_t kFlatNormalPixel[4] = {128, 128, 255, 255};
        if (!createInternalTexture(1, 1, kFlatNormalPixel, flatNormalTexture,
                                   "flat normal fallback texture")) {
            return false;
        }
        const BitmapFont& font = embeddedPixelFont();
        const std::vector<std::uint8_t>& fontPixels = embeddedPixelFontAtlasPixels();
        const std::size_t expectedFontBytes =
            static_cast<std::size_t>(font.atlasWidth) * font.atlasHeight * 4U;
        if (!font.valid() || fontPixels.size() != expectedFontBytes) {
            return fail("render2d sdlgpu: embedded font atlas is invalid");
        }
        fontDesc.width = font.atlasWidth;
        fontDesc.height = font.atlasHeight;
        fontDesc.format = TextureFormat::RGBA8;
        fontDesc.usage = TextureUsage::Sampled;
        if (!createInternalTexture(font.atlasWidth, font.atlasHeight, fontPixels.data(),
                                   fontTexture, "embedded font atlas")) {
            return false;
        }
        return true;
    }

    bool resolveTexture(TextureHandle handle, SDL_GPUTexture*& texture, TextureDesc& desc) const {
        if (handle == kEmbeddedPixelFontTexture) {
            texture = fontTexture;
            desc = fontDesc;
            return texture != nullptr;
        }
        if (!handle.valid()) {
            return false;
        }
        const std::size_t index = static_cast<std::size_t>(handle.id - 1U);
        if (index >= textures.size() || !textures[index].alive ||
            textures[index].texture == nullptr) {
            return false;
        }
        texture = textures[index].texture;
        desc = textures[index].desc;
        return true;
    }

    std::uintptr_t nativeTextureId(TextureHandle handle) const {
        SDL_GPUTexture* texture = nullptr;
        TextureDesc desc;
        if (!resolveTexture(handle, texture, desc) || texture == nullptr) {
            return 0;
        }
        return reinterpret_cast<std::uintptr_t>(texture);
    }

    bool hasSamplerUsage(TextureUsage usage) const {
        return usage == TextureUsage::Sampled || usage == TextureUsage::SampledRenderTarget;
    }

    bool hasRenderTargetUsage(TextureUsage usage) const {
        return usage == TextureUsage::RenderTarget || usage == TextureUsage::SampledRenderTarget;
    }

    bool ensureBuffer(SDL_GPUBuffer*& buffer, std::uint32_t& capacity, std::uint32_t needed,
                      SDL_GPUBufferUsageFlags usage, const char* label) {
        if (needed == 0) {
            return true;
        }
        if (buffer != nullptr && capacity >= needed) {
            return true;
        }
        std::uint32_t newCapacity = std::max(needed, std::max(kInitialBufferBytes, capacity * 2U));
        if (newCapacity < needed) {
            newCapacity = needed;
        }
        if (buffer != nullptr) {
            SDL_ReleaseGPUBuffer(device, buffer);
            buffer = nullptr;
            capacity = 0;
        }
        SDL_GPUBufferCreateInfo create{};
        create.usage = usage;
        create.size = newCapacity;
        buffer = SDL_CreateGPUBuffer(device, &create);
        if (buffer == nullptr) {
            return fail(std::string(sdlError("SDL_CreateGPUBuffer")) + " (" + label + ")");
        }
        capacity = newCapacity;
        return true;
    }

    bool ensureUploadTransfer(std::uint32_t needed) {
        if (needed == 0) {
            return true;
        }
        if (uploadTransfer != nullptr && uploadTransferCapacity >= needed) {
            return true;
        }
        std::uint32_t newCapacity =
            std::max(needed, std::max(kInitialBufferBytes, uploadTransferCapacity * 2U));
        if (newCapacity < needed) {
            newCapacity = needed;
        }
        if (uploadTransfer != nullptr) {
            SDL_ReleaseGPUTransferBuffer(device, uploadTransfer);
            uploadTransfer = nullptr;
            uploadTransferCapacity = 0;
        }
        SDL_GPUTransferBufferCreateInfo create{};
        create.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        create.size = newCapacity;
        uploadTransfer = SDL_CreateGPUTransferBuffer(device, &create);
        if (uploadTransfer == nullptr) {
            return fail(sdlError("SDL_CreateGPUTransferBuffer (frame upload)"));
        }
        uploadTransferCapacity = newCapacity;
        return true;
    }

    bool uploadFrameGeometry() {
        if (frameIndices.empty()) {
            return true;
        }
        const std::size_t vertexBytesSize = frameVertices.size() * sizeof(Vertex);
        const std::size_t indexBytesSize = frameIndices.size() * sizeof(std::uint32_t);
        if (vertexBytesSize > std::numeric_limits<std::uint32_t>::max() ||
            indexBytesSize > std::numeric_limits<std::uint32_t>::max() ||
            vertexBytesSize + indexBytesSize > std::numeric_limits<std::uint32_t>::max()) {
            return fail("render2d sdlgpu: frame geometry exceeds 32-bit buffer limits");
        }
        const auto vertexBytes = static_cast<std::uint32_t>(vertexBytesSize);
        const auto indexBytes = static_cast<std::uint32_t>(indexBytesSize);
        if (!ensureBuffer(vertexBuffer, vertexBufferCapacity, vertexBytes,
                          SDL_GPU_BUFFERUSAGE_VERTEX, "vertex buffer")) {
            return false;
        }
        if (!ensureBuffer(indexBuffer, indexBufferCapacity, indexBytes, SDL_GPU_BUFFERUSAGE_INDEX,
                          "index buffer")) {
            return false;
        }
        if (!ensureUploadTransfer(alignBytes(vertexBytes + indexBytes, kBufferAlignment))) {
            return false;
        }
        void* mapped = SDL_MapGPUTransferBuffer(device, uploadTransfer, true);
        if (mapped == nullptr) {
            return fail(sdlError("SDL_MapGPUTransferBuffer (frame upload)"));
        }
        auto* bytes = static_cast<std::uint8_t*>(mapped);
        if (vertexBytes != 0) {
            std::memcpy(bytes, frameVertices.data(), vertexBytes);
        }
        if (indexBytes != 0) {
            std::memcpy(bytes + vertexBytes, frameIndices.data(), indexBytes);
        }
        SDL_UnmapGPUTransferBuffer(device, uploadTransfer);

        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(command);
        if (copy == nullptr) {
            return fail(sdlError("SDL_BeginGPUCopyPass (frame upload)"));
        }
        if (vertexBytes != 0) {
            SDL_GPUTransferBufferLocation source{};
            source.transfer_buffer = uploadTransfer;
            source.offset = 0;
            SDL_GPUBufferRegion destination{};
            destination.buffer = vertexBuffer;
            destination.offset = 0;
            destination.size = vertexBytes;
            SDL_UploadToGPUBuffer(copy, &source, &destination, true);
        }
        if (indexBytes != 0) {
            SDL_GPUTransferBufferLocation source{};
            source.transfer_buffer = uploadTransfer;
            source.offset = vertexBytes;
            SDL_GPUBufferRegion destination{};
            destination.buffer = indexBuffer;
            destination.offset = 0;
            destination.size = indexBytes;
            SDL_UploadToGPUBuffer(copy, &source, &destination, true);
        }
        SDL_EndGPUCopyPass(copy);
        return true;
    }

    bool createGraphicsPipeline(PipelineDesc desc, SDL_GPUTextureFormat targetFormat,
                                SDL_GPUGraphicsPipeline*& outPipeline) {
        SDL_GPUGraphicsPipelineCreateInfo create{};
        create.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        create.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        create.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        create.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        create.rasterizer_state.enable_depth_clip = false;
        create.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
        create.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_ALWAYS;
        create.depth_stencil_state.enable_depth_test = false;
        create.depth_stencil_state.enable_depth_write = false;
        create.depth_stencil_state.enable_stencil_test = false;

        SDL_GPUColorTargetDescription colorTarget{};
        colorTarget.format = targetFormat;
        colorTarget.blend_state = desc.kind == PipelineKind::Composite
                                      ? makeBlendState(BlendMode::Opaque)
                                      : makeBlendState(desc.blend);
        create.target_info.num_color_targets = 1;
        create.target_info.color_target_descriptions = &colorTarget;
        create.target_info.has_depth_stencil_target = false;

        SDL_GPUVertexBufferDescription vertexBufferDescription{};
        SDL_GPUVertexAttribute attributes[3];
        if (desc.kind == PipelineKind::Sprite) {
            create.vertex_shader = spriteVertexShader;
            switch (desc.material) {
                case MaterialId::Unlit:
                case MaterialId::Translucent:
                    create.fragment_shader = spriteFragmentShader;
                    break;
                case MaterialId::Masked:
                    create.fragment_shader = maskedFragmentShader;
                    break;
                case MaterialId::Lit:
                    create.fragment_shader = litFragmentShader;
                    break;
            }
            vertexBufferDescription.slot = 0;
            vertexBufferDescription.pitch = sizeof(Vertex);
            vertexBufferDescription.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
            vertexBufferDescription.instance_step_rate = 0;
            attributes[0].location = 0;
            attributes[0].buffer_slot = 0;
            attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
            attributes[0].offset = static_cast<std::uint32_t>(offsetof(Vertex, x));
            attributes[1].location = 1;
            attributes[1].buffer_slot = 0;
            attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
            attributes[1].offset = static_cast<std::uint32_t>(offsetof(Vertex, u));
            attributes[2].location = 2;
            attributes[2].buffer_slot = 0;
            attributes[2].format = SDL_GPU_VERTEXELEMENTFORMAT_UINT;
            attributes[2].offset = static_cast<std::uint32_t>(offsetof(Vertex, color));
            create.vertex_input_state.vertex_buffer_descriptions = &vertexBufferDescription;
            create.vertex_input_state.num_vertex_buffers = 1;
            create.vertex_input_state.vertex_attributes = attributes;
            create.vertex_input_state.num_vertex_attributes = 3;
        } else {
            create.vertex_shader = compositeVertexShader;
            create.fragment_shader = compositeFragmentShader;
            create.vertex_input_state.vertex_buffer_descriptions = nullptr;
            create.vertex_input_state.num_vertex_buffers = 0;
            create.vertex_input_state.vertex_attributes = nullptr;
            create.vertex_input_state.num_vertex_attributes = 0;
        }

        outPipeline = SDL_CreateGPUGraphicsPipeline(device, &create);
        if (outPipeline == nullptr) {
            return fail(sdlError("SDL_CreateGPUGraphicsPipeline"));
        }
        return true;
    }

    SDL_GPUGraphicsPipeline* ensurePipeline(const PipelineDesc& desc,
                                            SDL_GPUTextureFormat targetFormat) {
        const std::uint64_t key = pipelineKey(desc, targetFormat);
        const auto cached = pipelineCache.find(key);
        if (cached != pipelineCache.end()) {
            const std::size_t index = static_cast<std::size_t>(cached->second - 1U);
            if (index < pipelines.size() && pipelines[index].alive &&
                pipelines[index].pipeline != nullptr) {
                return pipelines[index].pipeline;
            }
        }
        SDL_GPUGraphicsPipeline* pipeline = nullptr;
        if (!createGraphicsPipeline(desc, targetFormat, pipeline)) {
            return nullptr;
        }
        const auto id = static_cast<std::uint32_t>(pipelines.size() + 1U);
        pipelines.push_back(PipelineEntry{pipeline, desc, targetFormat, true});
        pipelineCache[key] = id;
        return pipeline;
    }

    PipelineHandle registerPipeline(const PipelineDesc& desc) {
        const SDL_GPUTextureFormat targetFormat = toSdlFormat(desc.targetFormat);
        SDL_GPUGraphicsPipeline* pipeline = nullptr;
        if (!createGraphicsPipeline(desc, targetFormat, pipeline)) {
            return kNoPipeline;
        }
        const auto id = static_cast<std::uint32_t>(pipelines.size() + 1U);
        pipelines.push_back(PipelineEntry{pipeline, desc, targetFormat, true});
        return PipelineHandle{id};
    }

    bool supportsTextureFormat(TextureFormat format) const {
        if (device == nullptr) {
            return format == TextureFormat::RGBA8;
        }
        const SDL_GPUTextureFormat sdlFormat = toSdlFormat(format);
        if (sdlFormat == SDL_GPU_TEXTUREFORMAT_INVALID) {
            return false;
        }
        return SDL_GPUTextureSupportsFormat(device, sdlFormat, SDL_GPU_TEXTURETYPE_2D,
                                            SDL_GPU_TEXTUREUSAGE_SAMPLER);
    }

    TextureHandle createTexture(const TextureDesc& desc, const std::uint8_t* pixels) {
        if (!desc.valid()) {
            fail("render2d sdlgpu: invalid texture descriptor");
            return kNoTexture;
        }
        if (desc.format != TextureFormat::RGBA8 && desc.usage != TextureUsage::Sampled) {
            fail("render2d sdlgpu: compressed textures are sampled-only");
            return kNoTexture;
        }
        if (desc.usage == TextureUsage::Sampled && pixels == nullptr) {
            fail("render2d sdlgpu: sampled texture requires pixel data");
            return kNoTexture;
        }
        if (desc.format != TextureFormat::RGBA8 && !supportsTextureFormat(desc.format)) {
            fail(std::string("render2d sdlgpu: unsupported sampled texture format '") +
                 textureFormatName(desc.format) + "'");
            return kNoTexture;
        }
        SDL_GPUTextureUsageFlags usage = 0;
        switch (desc.usage) {
            case TextureUsage::Sampled:
                usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
                break;
            case TextureUsage::RenderTarget:
                usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
                break;
            case TextureUsage::SampledRenderTarget:
                usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
                break;
        }
        SDL_GPUTexture* texture = createSdlTexture(desc.width, desc.height, desc.format, usage);
        if (texture == nullptr) {
            return kNoTexture;
        }
        if (pixels != nullptr) {
            if (!uploadTexture(texture, desc.width, desc.height, desc.format, pixels)) {
                SDL_ReleaseGPUTexture(device, texture);
                return kNoTexture;
            }
        }
        if (textures.size() + 1U >= kEmbeddedPixelFontTexture.id) {
            SDL_ReleaseGPUTexture(device, texture);
            fail("render2d sdlgpu: texture handle space exhausted");
            return kNoTexture;
        }
        const auto id = static_cast<std::uint32_t>(textures.size() + 1U);
        const TextureHandle handle{id};
        textures.push_back(TextureEntry{texture, desc, true});
        return handle;
    }

    void destroyTexture(TextureHandle texture) {
        if (texture == kEmbeddedPixelFontTexture) {
            fail("render2d sdlgpu: cannot destroy the reserved embedded font texture");
            return;
        }
        if (!texture.valid()) {
            fail("render2d sdlgpu: invalid texture handle");
            return;
        }
        const std::size_t index = static_cast<std::size_t>(texture.id - 1U);
        if (index >= textures.size() || !textures[index].alive) {
            fail("render2d sdlgpu: invalid or destroyed texture handle");
            return;
        }
        SDL_ReleaseGPUTexture(device, textures[index].texture);
        textures[index].texture = nullptr;
        textures[index].alive = false;
    }

    void destroyPipeline(PipelineHandle handle) {
        if (!handle.valid()) {
            fail("render2d sdlgpu: invalid pipeline handle");
            return;
        }
        const std::size_t index = static_cast<std::size_t>(handle.id - 1U);
        if (index >= pipelines.size() || !pipelines[index].alive) {
            fail("render2d sdlgpu: invalid or destroyed pipeline handle");
            return;
        }
        const PipelineEntry& entry = pipelines[index];
        const std::uint64_t key = pipelineKey(entry.desc, entry.targetFormat);
        const auto cached = pipelineCache.find(key);
        if (cached != pipelineCache.end() && cached->second == handle.id) {
            pipelineCache.erase(cached);
        }
        if (entry.pipeline != nullptr) {
            SDL_ReleaseGPUGraphicsPipeline(device, entry.pipeline);
        }
        pipelines[index].pipeline = nullptr;
        pipelines[index].alive = false;
    }

    void resetFrameState() {
        stage = FrameStage::Idle;
        frameActive = false;
        frameAborted = false;
        frameSkipped = false;
        frameDesc = {};
        command = nullptr;
        frameTarget = nullptr;
        frameTargetFormat = kSceneFormat;
        frameTargetWidth = 0;
        frameTargetHeight = 0;
        frameTargetIsSwapchain = false;
        swapchainTexture = nullptr;
        scenePass = {};
        sceneTexture = nullptr;
        frameVertices.clear();
        frameIndices.clear();
        frameBatches.clear();
    }

    bool beginFrame(const FrameDesc& frame) {
        if (frameActive) {
            return fail("render2d sdlgpu: beginFrame called while a frame is active");
        }
        frameActive = true;
        frameAborted = false;
        frameSkipped = false;
        frameDesc = frame;
        stage = FrameStage::InFrame;
        frameVertices.clear();
        frameIndices.clear();
        frameBatches.clear();

        command = SDL_AcquireGPUCommandBuffer(device);
        if (command == nullptr) {
            frameAborted = true;
            fail(sdlError("SDL_AcquireGPUCommandBuffer"));
            return false;
        }

        if (frame.target.valid()) {
            SDL_GPUTexture* texture = nullptr;
            TextureDesc desc;
            if (!resolveTexture(frame.target, texture, desc) || !hasRenderTargetUsage(desc.usage)) {
                frameAborted = true;
                SDL_CancelGPUCommandBuffer(command);
                command = nullptr;
                fail("render2d sdlgpu: frame target is not a live render target");
                return false;
            }
            frameTarget = texture;
            frameTargetFormat = kSceneFormat;
            frameTargetWidth = desc.width;
            frameTargetHeight = desc.height;
            frameTargetIsSwapchain = false;
            swapchainTexture = nullptr;
            return true;
        }

        if (window == nullptr || swapchainFormat == SDL_GPU_TEXTUREFORMAT_INVALID) {
            frameAborted = true;
            SDL_CancelGPUCommandBuffer(command);
            command = nullptr;
            fail("render2d sdlgpu: swapchain frame requires an attached window");
            return false;
        }
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        if (!SDL_WaitAndAcquireGPUSwapchainTexture(command, window, &swapchainTexture, &width,
                                                   &height)) {
            frameAborted = true;
            SDL_CancelGPUCommandBuffer(command);
            command = nullptr;
            swapchainTexture = nullptr;
            fail(sdlError("SDL_WaitAndAcquireGPUSwapchainTexture"));
            return false;
        }
        if (swapchainTexture == nullptr || width == 0 || height == 0) {
            // Window minimized or zero-sized: skip this frame cleanly.
            frameSkipped = true;
            SDL_CancelGPUCommandBuffer(command);
            command = nullptr;
            swapchainTexture = nullptr;
            return true;
        }
        frameTarget = swapchainTexture;
        frameTargetFormat = swapchainFormat;
        frameTargetWidth = width;
        frameTargetHeight = height;
        frameTargetIsSwapchain = true;
        swapchainWidth = width;
        swapchainHeight = height;
        return true;
    }

    bool beginScenePass(const ScenePassDesc& pass) {
        if (!frameActive || stage != FrameStage::InFrame) {
            return fail("render2d sdlgpu: beginScenePass called out of order");
        }
        stage = FrameStage::SceneOpen;
        scenePass = pass;
        sceneTexture = nullptr;
        frameVertices.clear();
        frameIndices.clear();
        frameBatches.clear();
        if (frameAborted || frameSkipped) {
            return false;
        }
        if (!pass.valid() || pass.format != TextureFormat::RGBA8) {
            frameAborted = true;
            return fail("render2d sdlgpu: invalid scene pass descriptor");
        }
        SDL_GPUTexture* texture = nullptr;
        TextureDesc desc;
        if (!resolveTexture(pass.target, texture, desc) || !hasRenderTargetUsage(desc.usage)) {
            frameAborted = true;
            return fail("render2d sdlgpu: scene target is not a live render target");
        }
        if (desc.width != pass.width || desc.height != pass.height) {
            frameAborted = true;
            return fail("render2d sdlgpu: scene pass size does not match target texture");
        }
        sceneTexture = texture;
        return true;
    }

    void submitBatches(const BatchData& batches) {
        if (!frameActive || stage != FrameStage::SceneOpen) {
            fail("render2d sdlgpu: submitBatches called outside a scene pass");
            return;
        }
        if (frameAborted || frameSkipped) {
            return;
        }
        const std::uint64_t baseVertex = frameVertices.size();
        const std::uint64_t baseIndex = frameIndices.size();
        if (baseVertex + batches.vertices.size() > std::numeric_limits<std::uint32_t>::max() ||
            baseIndex + batches.indices.size() > std::numeric_limits<std::uint32_t>::max()) {
            frameAborted = true;
            fail("render2d sdlgpu: frame geometry exceeds 32-bit limits");
            return;
        }
        for (std::uint32_t index : batches.indices) {
            if (index >= batches.vertices.size()) {
                frameAborted = true;
                fail("render2d sdlgpu: batch index is out of range");
                return;
            }
        }
        for (const Batch& batch : batches.batches) {
            if (batch.firstIndex > batches.indices.size() ||
                batch.indexCount > batches.indices.size() - batch.firstIndex) {
                frameAborted = true;
                fail("render2d sdlgpu: batch range is out of bounds");
                return;
            }
        }
        frameVertices.insert(frameVertices.end(), batches.vertices.begin(), batches.vertices.end());
        for (std::uint32_t index : batches.indices) {
            frameIndices.push_back(static_cast<std::uint32_t>(baseVertex) + index);
        }
        for (const Batch& batch : batches.batches) {
            Batch shifted = batch;
            shifted.firstIndex = static_cast<std::uint32_t>(baseIndex) + batch.firstIndex;
            frameBatches.push_back(shifted);
        }
    }

    bool renderScene() {
        struct DrawBatch {
            const Batch* batch = nullptr;
            SDL_GPUTexture* texture = nullptr;
            SDL_GPUTexture* normalTexture = nullptr;
            SDL_GPUGraphicsPipeline* pipeline = nullptr;
        };
        std::vector<DrawBatch> draws;
        draws.reserve(frameBatches.size());
        bool hasLitDraws = false;
        for (const Batch& batch : frameBatches) {
            if (batch.indexCount == 0) {
                continue;
            }
            SDL_GPUTexture* texture = whiteTexture;
            if (batch.texture.valid()) {
                TextureDesc desc;
                if (!resolveTexture(batch.texture, texture, desc) || !hasSamplerUsage(desc.usage)) {
                    return fail("render2d sdlgpu: batch references an invalid texture");
                }
            }
            SDL_GPUTexture* normalTexture = nullptr;
            if (batch.material == MaterialId::Lit) {
                hasLitDraws = true;
                if (batch.normalTexture.valid()) {
                    TextureDesc normalDesc;
                    if (!resolveTexture(batch.normalTexture, normalTexture, normalDesc) ||
                        !hasSamplerUsage(normalDesc.usage)) {
                        return fail(
                            "render2d sdlgpu: lit batch references an invalid normal texture");
                    }
                } else {
                    normalTexture = flatNormalTexture;
                }
            }
            PipelineDesc pipelineDesc;
            pipelineDesc.kind = PipelineKind::Sprite;
            pipelineDesc.material = batch.material;
            pipelineDesc.blend = batch.blend;
            pipelineDesc.targetFormat = TextureFormat::RGBA8;
            SDL_GPUGraphicsPipeline* pipeline = ensurePipeline(pipelineDesc, kSceneFormat);
            if (pipeline == nullptr) {
                return false;
            }
            draws.push_back(DrawBatch{&batch, texture, normalTexture, pipeline});
        }

        if (!uploadFrameGeometry()) {
            return false;
        }

        SpriteUniforms uniforms;
        uniforms.viewport[0] = static_cast<float>(scenePass.width);
        uniforms.viewport[1] = static_cast<float>(scenePass.height);
        SDL_PushGPUVertexUniformData(command, 0, &uniforms, sizeof(uniforms));
        if (hasLitDraws) {
            const LightingUniforms lightingUniforms = packLighting(scenePass.lighting);
            SDL_PushGPUFragmentUniformData(command, 0, &lightingUniforms, sizeof(lightingUniforms));
        }

        SDL_GPUColorTargetInfo target{};
        target.texture = sceneTexture;
        target.clear_color = toFColor(scenePass.clearColor);
        target.load_op = SDL_GPU_LOADOP_CLEAR;
        target.store_op = SDL_GPU_STOREOP_STORE;
        target.cycle = true;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(command, &target, 1, nullptr);
        if (pass == nullptr) {
            return fail(sdlError("SDL_BeginGPURenderPass (scene)"));
        }
        if (!draws.empty()) {
            SDL_GPUBufferBinding vertexBinding{};
            vertexBinding.buffer = vertexBuffer;
            vertexBinding.offset = 0;
            SDL_BindGPUVertexBuffers(pass, 0, &vertexBinding, 1);
            SDL_GPUBufferBinding indexBinding{};
            indexBinding.buffer = indexBuffer;
            indexBinding.offset = 0;
            SDL_BindGPUIndexBuffer(pass, &indexBinding, SDL_GPU_INDEXELEMENTSIZE_32BIT);

            SDL_GPUGraphicsPipeline* boundPipeline = nullptr;
            SDL_GPUTexture* boundTexture = nullptr;
            SDL_GPUTexture* boundNormalTexture = nullptr;
            Uint32 boundSamplerCount = 0;
            for (const DrawBatch& draw : draws) {
                const Uint32 samplerCount = draw.batch->material == MaterialId::Lit ? 2U : 1U;
                if (draw.pipeline != boundPipeline) {
                    SDL_BindGPUGraphicsPipeline(pass, draw.pipeline);
                    boundPipeline = draw.pipeline;
                    boundTexture = nullptr;
                    boundNormalTexture = nullptr;
                    boundSamplerCount = 0;
                }
                if (draw.texture != boundTexture || draw.normalTexture != boundNormalTexture ||
                    samplerCount != boundSamplerCount) {
                    SDL_GPUTextureSamplerBinding bindings[2]{};
                    bindings[0].texture = draw.texture;
                    bindings[0].sampler = nearestSampler;
                    bindings[1].texture =
                        draw.normalTexture != nullptr ? draw.normalTexture : flatNormalTexture;
                    bindings[1].sampler = nearestSampler;
                    SDL_BindGPUFragmentSamplers(pass, 0, bindings, samplerCount);
                    boundTexture = draw.texture;
                    boundNormalTexture = samplerCount == 2U ? bindings[1].texture : nullptr;
                    boundSamplerCount = samplerCount;
                }
                SDL_DrawGPUIndexedPrimitives(pass, draw.batch->indexCount, 1,
                                             draw.batch->firstIndex, 0, 0);
            }
        }
        SDL_EndGPURenderPass(pass);
        return true;
    }

    bool endScenePass() {
        if (!frameActive || stage != FrameStage::SceneOpen) {
            return fail("render2d sdlgpu: endScenePass called out of order");
        }
        stage = FrameStage::SceneDone;
        if (frameAborted || frameSkipped) {
            return false;
        }
        if (!renderScene()) {
            frameAborted = true;
            return false;
        }
        return true;
    }

    bool composite(const CompositePassDesc& pass) {
        if (!frameActive || stage != FrameStage::SceneDone) {
            return fail("render2d sdlgpu: composite called out of order");
        }
        stage = FrameStage::CompositeDone;
        if (frameAborted || frameSkipped) {
            return false;
        }
        if (!pass.valid()) {
            frameAborted = true;
            return fail("render2d sdlgpu: invalid composite pass descriptor");
        }
        if (frameTargetIsSwapchain && pass.target.valid()) {
            frameAborted = true;
            return fail("render2d sdlgpu: composite target does not match swapchain frame");
        }
        if (!frameTargetIsSwapchain && pass.target != frameDesc.target) {
            frameAborted = true;
            return fail("render2d sdlgpu: composite target does not match offscreen frame");
        }

        SDL_GPUTexture* sourceTexture = nullptr;
        TextureDesc sourceDesc;
        if (!resolveTexture(pass.source, sourceTexture, sourceDesc) ||
            !hasSamplerUsage(sourceDesc.usage)) {
            frameAborted = true;
            return fail("render2d sdlgpu: composite source is not a live sampled texture");
        }

        SDL_GPUTexture* outputTexture = frameTarget;
        SDL_GPUTextureFormat outputFormat = frameTargetFormat;
        std::uint32_t outputWidth = frameTargetWidth;
        std::uint32_t outputHeight = frameTargetHeight;
        if (outputTexture == nullptr) {
            frameAborted = true;
            return fail("render2d sdlgpu: composite has no output target");
        }
        if (pass.layout.outputWidth != outputWidth || pass.layout.outputHeight != outputHeight) {
            frameAborted = true;
            return fail("render2d sdlgpu: composite layout size does not match output target");
        }
        const int viewportX = static_cast<int>(std::lround(pass.layout.viewport.x));
        const int viewportY = static_cast<int>(std::lround(pass.layout.viewport.y));
        const int viewportWidth = static_cast<int>(std::lround(pass.layout.viewport.width));
        const int viewportHeight = static_cast<int>(std::lround(pass.layout.viewport.height));
        if (viewportX < 0 || viewportY < 0 || viewportWidth <= 0 || viewportHeight <= 0 ||
            viewportX + viewportWidth > static_cast<int>(outputWidth) ||
            viewportY + viewportHeight > static_cast<int>(outputHeight)) {
            frameAborted = true;
            return fail("render2d sdlgpu: composite viewport is out of bounds");
        }

        PipelineDesc pipelineDesc;
        pipelineDesc.kind = PipelineKind::Composite;
        pipelineDesc.material = MaterialId::Unlit;
        pipelineDesc.blend = BlendMode::Opaque;
        pipelineDesc.targetFormat = TextureFormat::RGBA8;
        SDL_GPUGraphicsPipeline* pipeline = ensurePipeline(pipelineDesc, outputFormat);
        if (pipeline == nullptr) {
            frameAborted = true;
            return false;
        }

        SDL_GPUColorTargetInfo target{};
        target.texture = outputTexture;
        target.clear_color = toFColor(pass.clearColor);
        target.load_op = SDL_GPU_LOADOP_CLEAR;
        target.store_op = SDL_GPU_STOREOP_STORE;
        target.cycle = !frameTargetIsSwapchain;
        SDL_GPURenderPass* renderPass = SDL_BeginGPURenderPass(command, &target, 1, nullptr);
        if (renderPass == nullptr) {
            frameAborted = true;
            return fail(sdlError("SDL_BeginGPURenderPass (composite)"));
        }
        SDL_GPUViewport viewport{};
        viewport.x = static_cast<float>(viewportX);
        viewport.y = static_cast<float>(viewportY);
        viewport.w = static_cast<float>(viewportWidth);
        viewport.h = static_cast<float>(viewportHeight);
        viewport.min_depth = 0.0f;
        viewport.max_depth = 1.0f;
        SDL_SetGPUViewport(renderPass, &viewport);
        SDL_Rect scissor{viewportX, viewportY, viewportWidth, viewportHeight};
        SDL_SetGPUScissor(renderPass, &scissor);
        SDL_BindGPUGraphicsPipeline(renderPass, pipeline);
        SDL_GPUTextureSamplerBinding binding{};
        binding.texture = sourceTexture;
        binding.sampler = nearestSampler;
        SDL_BindGPUFragmentSamplers(renderPass, 0, &binding, 1);
        SDL_DrawGPUPrimitives(renderPass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(renderPass);
        return true;
    }

    bool endFrame() {
        if (!frameActive || stage != FrameStage::CompositeDone) {
            if (frameActive) {
                fail("render2d sdlgpu: endFrame called before composite");
                if (command != nullptr) {
                    SDL_CancelGPUCommandBuffer(command);
                    command = nullptr;
                }
                resetFrameState();
            } else {
                fail("render2d sdlgpu: endFrame called without beginFrame");
            }
            return false;
        }
        bool succeeded = true;
        if (frameAborted || frameSkipped) {
            if (command != nullptr) {
                SDL_CancelGPUCommandBuffer(command);
                command = nullptr;
            }
            succeeded = false;
        } else {
            if (command == nullptr) {
                fail("render2d sdlgpu: missing command buffer at endFrame");
                succeeded = false;
            } else if (!SDL_SubmitGPUCommandBuffer(command)) {
                command = nullptr;
                fail(sdlError("SDL_SubmitGPUCommandBuffer"));
                succeeded = false;
            } else {
                command = nullptr;
                ++frameCount;
            }
        }
        resetFrameState();
        return succeeded;
    }

    bool attachWindow(void* sdlWindow, std::string* errorOut) {
        if (frameActive) {
            fail("render2d sdlgpu: cannot attach a window during a frame");
            return false;
        }
        if (device == nullptr) {
            fail("render2d sdlgpu: device is not initialized");
            return false;
        }
        if (sdlWindow == nullptr) {
            fail("render2d sdlgpu: attachWindow requires a window");
            return false;
        }
        if (window == sdlWindow) {
            return true;
        }
        if (window != nullptr) {
            fail("render2d sdlgpu: a window is already attached");
            return false;
        }
        auto* sdl = static_cast<SDL_Window*>(sdlWindow);
        if (!SDL_ClaimWindowForGPUDevice(device, sdl)) {
            return fail(sdlError("SDL_ClaimWindowForGPUDevice"));
        }
        if (!SDL_SetGPUSwapchainParameters(device, sdl, SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
                                           SDL_GPU_PRESENTMODE_VSYNC)) {
            SDL_ReleaseWindowFromGPUDevice(device, sdl);
            return fail(sdlError("SDL_SetGPUSwapchainParameters"));
        }
        const SDL_GPUTextureFormat format = SDL_GetGPUSwapchainTextureFormat(device, sdl);
        if (format == SDL_GPU_TEXTUREFORMAT_INVALID) {
            SDL_ReleaseWindowFromGPUDevice(device, sdl);
            return fail("render2d sdlgpu: swapchain texture format is unavailable");
        }
        int width = 0;
        int height = 0;
        if (SDL_GetWindowSizeInPixels(sdl, &width, &height)) {
            swapchainWidth = static_cast<std::uint32_t>(std::max(0, width));
            swapchainHeight = static_cast<std::uint32_t>(std::max(0, height));
        }
        window = sdl;
        swapchainFormat = format;
        (void)errorOut;
        return true;
    }

    void detachWindow() {
        if (frameActive) {
            fail("render2d sdlgpu: cannot detach a window during a frame");
            return;
        }
        if (window != nullptr && device != nullptr) {
            SDL_ReleaseWindowFromGPUDevice(device, window);
        }
        window = nullptr;
        swapchainFormat = SDL_GPU_TEXTUREFORMAT_INVALID;
        swapchainWidth = 0;
        swapchainHeight = 0;
    }

    bool downloadTexture(TextureHandle handle, std::vector<std::uint8_t>& rgbaPixels,
                         std::string* errorOut) {
        if (frameActive) {
            fail("render2d sdlgpu: cannot download a texture during a frame");
            if (errorOut != nullptr) {
                *errorOut = error;
            }
            return false;
        }
        if (device == nullptr) {
            fail("render2d sdlgpu: device is not initialized");
            if (errorOut != nullptr) {
                *errorOut = error;
            }
            return false;
        }
        SDL_GPUTexture* texture = nullptr;
        TextureDesc desc;
        if (handle == kEmbeddedPixelFontTexture || !handle.valid() ||
            !resolveTexture(handle, texture, desc)) {
            fail("render2d sdlgpu: downloadTexture references an invalid texture");
            if (errorOut != nullptr) {
                *errorOut = error;
            }
            return false;
        }
        const std::size_t byteCount =
            static_cast<std::size_t>(desc.width) * static_cast<std::size_t>(desc.height) * 4U;
        if (byteCount == 0 || byteCount > std::numeric_limits<std::uint32_t>::max()) {
            fail("render2d sdlgpu: download size is out of range");
            if (errorOut != nullptr) {
                *errorOut = error;
            }
            return false;
        }
        SDL_GPUTransferBufferCreateInfo transferInfo{};
        transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        transferInfo.size = static_cast<Uint32>(byteCount);
        SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device, &transferInfo);
        if (transfer == nullptr) {
            fail(sdlError("SDL_CreateGPUTransferBuffer (download)"));
            if (errorOut != nullptr) {
                *errorOut = error;
            }
            return false;
        }
        SDL_GPUCommandBuffer* downloadCommand = SDL_AcquireGPUCommandBuffer(device);
        if (downloadCommand == nullptr) {
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            fail(sdlError("SDL_AcquireGPUCommandBuffer (download)"));
            if (errorOut != nullptr) {
                *errorOut = error;
            }
            return false;
        }
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(downloadCommand);
        if (copy == nullptr) {
            SDL_CancelGPUCommandBuffer(downloadCommand);
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            fail(sdlError("SDL_BeginGPUCopyPass (download)"));
            if (errorOut != nullptr) {
                *errorOut = error;
            }
            return false;
        }
        SDL_GPUTextureRegion region{};
        region.texture = texture;
        region.mip_level = 0;
        region.layer = 0;
        region.x = 0;
        region.y = 0;
        region.z = 0;
        region.w = desc.width;
        region.h = desc.height;
        region.d = 1;
        SDL_GPUTextureTransferInfo destination{};
        destination.transfer_buffer = transfer;
        destination.offset = 0;
        destination.pixels_per_row = desc.width;
        destination.rows_per_layer = desc.height;
        SDL_DownloadFromGPUTexture(copy, &region, &destination);
        SDL_EndGPUCopyPass(copy);
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(downloadCommand);
        if (fence == nullptr) {
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            fail(sdlError("SDL_SubmitGPUCommandBufferAndAcquireFence (download)"));
            if (errorOut != nullptr) {
                *errorOut = error;
            }
            return false;
        }
        const bool waited = SDL_WaitForGPUFences(device, true, &fence, 1);
        SDL_ReleaseGPUFence(device, fence);
        if (!waited) {
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            fail(sdlError("SDL_WaitForGPUFences (download)"));
            if (errorOut != nullptr) {
                *errorOut = error;
            }
            return false;
        }
        const void* mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
        if (mapped == nullptr) {
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            fail(sdlError("SDL_MapGPUTransferBuffer (download)"));
            if (errorOut != nullptr) {
                *errorOut = error;
            }
            return false;
        }
        rgbaPixels.resize(byteCount);
        std::memcpy(rgbaPixels.data(), mapped, byteCount);
        SDL_UnmapGPUTransferBuffer(device, transfer);
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        return true;
    }

    bool waitIdle(std::string* errorOut) {
        if (device == nullptr) {
            fail("render2d sdlgpu: device is not initialized");
            if (errorOut != nullptr) {
                *errorOut = error;
            }
            return false;
        }
        if (!SDL_WaitForGPUIdle(device)) {
            fail(sdlError("SDL_WaitForGPUIdle"));
            if (errorOut != nullptr) {
                *errorOut = error;
            }
            return false;
        }
        return true;
    }
};

SdlGpuDevice::SdlGpuDevice(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

SdlGpuDevice::~SdlGpuDevice() = default;

std::unique_ptr<SdlGpuDevice> SdlGpuDevice::create(const SdlGpuDeviceOptions& options,
                                                   std::string* error) {
    auto impl = std::make_unique<Impl>();
    if (!impl->init(options)) {
        if (error != nullptr) {
            *error = impl->error;
        }
        return nullptr;
    }
    return std::unique_ptr<SdlGpuDevice>(new SdlGpuDevice(std::move(impl)));
}

bool SdlGpuDevice::supportsTextureFormat(TextureFormat format) const {
    return impl_->supportsTextureFormat(format);
}

TextureHandle SdlGpuDevice::createTexture(const TextureDesc& desc, const std::uint8_t* pixels) {
    return impl_->createTexture(desc, pixels);
}

void SdlGpuDevice::destroyTexture(TextureHandle texture) {
    impl_->destroyTexture(texture);
}

std::uintptr_t SdlGpuDevice::nativeTextureId(TextureHandle texture) const {
    return impl_->nativeTextureId(texture);
}

void* SdlGpuDevice::nativeDevice() const {
    return impl_->device;
}

PipelineHandle SdlGpuDevice::createPipeline(const PipelineDesc& desc) {
    return impl_->registerPipeline(desc);
}

void SdlGpuDevice::destroyPipeline(PipelineHandle pipeline) {
    impl_->destroyPipeline(pipeline);
}

void SdlGpuDevice::beginFrame(const FrameDesc& frame) {
    (void)impl_->beginFrame(frame);
}

void SdlGpuDevice::beginScenePass(const ScenePassDesc& pass) {
    (void)impl_->beginScenePass(pass);
}

void SdlGpuDevice::submitBatches(const BatchData& batches) {
    impl_->submitBatches(batches);
}

void SdlGpuDevice::endScenePass() {
    (void)impl_->endScenePass();
}

void SdlGpuDevice::composite(const CompositePassDesc& pass) {
    (void)impl_->composite(pass);
}

void SdlGpuDevice::endFrame() {
    (void)impl_->endFrame();
}

bool SdlGpuDevice::attachWindow(void* sdlWindow, std::string* error) {
    const bool result = impl_->attachWindow(sdlWindow, error);
    if (!result && error != nullptr && error->empty()) {
        *error = impl_->error;
    }
    return result;
}

void SdlGpuDevice::detachWindow() {
    impl_->detachWindow();
}

bool SdlGpuDevice::hasSwapchain() const {
    return impl_->window != nullptr;
}

std::uint32_t SdlGpuDevice::swapchainWidth() const {
    return impl_->swapchainWidth;
}

std::uint32_t SdlGpuDevice::swapchainHeight() const {
    return impl_->swapchainHeight;
}

bool SdlGpuDevice::downloadTexture(TextureHandle texture, std::vector<std::uint8_t>& rgbaPixels,
                                   std::string* error) {
    return impl_->downloadTexture(texture, rgbaPixels, error);
}

bool SdlGpuDevice::waitIdle(std::string* error) {
    return impl_->waitIdle(error);
}

const SdlGpuDeviceInfo& SdlGpuDevice::info() const {
    return impl_->info;
}

const std::string& SdlGpuDevice::lastError() const {
    return impl_->error;
}

bool SdlGpuDevice::ok() const {
    return impl_->error.empty();
}

}  // namespace voyabon::render2d

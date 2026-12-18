// voyabon-render2d - optional SDL_GPU backend.
//
// Public header stays SDL-free: the implementation is a PIMPL around the
// SDL_GPU device, swapchain, shaders, pipelines, samplers, and buffers. Link
// the separate voyabon-render2d-sdlgpu target to use it; the headless
// voyabon-render2d library and NullDevice remain SDL-free.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "voyabon/render2d/gpu_device.hpp"

namespace voyabon::render2d {

struct SdlGpuDeviceInfo {
    std::string driver;
    std::string deviceName;
    std::string driverVersion;
    std::string shaderFormat;
};

struct SdlGpuDeviceOptions {
    bool debug = false;
};

class SdlGpuDevice final : public GpuDevice {
public:
    /// Creates an SDL_GPU device (Vulkan, D3D12, or Metal) using the committed
    /// SPIR-V/DXBC/DXIL/MSL artifacts selected from SDL_GetGPUShaderFormats().
    /// Returns nullptr and fills `error` when no supported GPU device exists.
    static std::unique_ptr<SdlGpuDevice> create(const SdlGpuDeviceOptions& options = {},
                                                std::string* error = nullptr);
    ~SdlGpuDevice() override;

    SdlGpuDevice(const SdlGpuDevice&) = delete;
    SdlGpuDevice& operator=(const SdlGpuDevice&) = delete;
    SdlGpuDevice(SdlGpuDevice&&) = delete;
    SdlGpuDevice& operator=(SdlGpuDevice&&) = delete;

    bool supportsTextureFormat(TextureFormat format) const override;
    TextureHandle createTexture(const TextureDesc& desc,
                                const std::uint8_t* pixels = nullptr) override;
    void destroyTexture(TextureHandle texture) override;
    std::uintptr_t nativeTextureId(TextureHandle texture) const override;

    /// Backend-native SDL_GPUDevice* (as void* so this header stays SDL-free)
    /// for sharing the device with presentation layers such as ImGui. The
    /// device stays owned by this object and is destroyed in its destructor.
    void* nativeDevice() const;

    PipelineHandle createPipeline(const PipelineDesc& desc) override;
    void destroyPipeline(PipelineHandle pipeline) override;

    void beginFrame(const FrameDesc& frame) override;
    void beginScenePass(const ScenePassDesc& pass) override;
    void submitBatches(const BatchData& batches) override;
    void endScenePass() override;
    void composite(const CompositePassDesc& pass) override;
    void endFrame() override;

    /// Claims an SDL_Window* (passed as void* so this header stays SDL-free)
    /// for direct-swapchain presentation. The window must outlive the device
    /// or be detached first. Returns false and fills `error` on failure.
    bool attachWindow(void* sdlWindow, std::string* error = nullptr);
    void detachWindow();
    bool hasSwapchain() const;
    std::uint32_t swapchainWidth() const;
    std::uint32_t swapchainHeight() const;

    /// Synchronously copies an offscreen texture back to row-major RGBA8
    /// pixels. Intended for GPU smoke tests and readback diagnostics.
    bool downloadTexture(TextureHandle texture, std::vector<std::uint8_t>& rgbaPixels,
                         std::string* error = nullptr);
    bool waitIdle(std::string* error = nullptr);

    const SdlGpuDeviceInfo& info() const;
    const std::string& lastError() const;
    bool ok() const;

private:
    struct Impl;
    explicit SdlGpuDevice(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

}  // namespace voyabon::render2d

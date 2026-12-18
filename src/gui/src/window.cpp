// voyabon-gui - SDL3 + Dear ImGui window bootstrap implementation (D-08 split).
//
// M8.3 editor integration: the editor renders through SDL_GPU and the Dear
// ImGui SDL_GPU3 backend on the same device as voyabon-render2d/play-scene.
// Asset thumbnails and the Play workspace viewport are SDL_GPUTexture-backed;
// there is no SDL_Renderer fallback (device creation failures report a clear
// error).
#include "window.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <utility>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>

#include "asset_fonts.hpp"
#include "asset_textures.hpp"
#include "play_view.hpp"
#include "render.hpp"
#include "viewport.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/render2d/sdlgpu_device.hpp"

namespace voyabon::gui {
namespace {

const std::string& editorIniPath() {
    static const std::string path = [] {
        const auto configDir = voyabon::platform::userConfigDirectory("voyabon");
        std::filesystem::path dir = configDir.has_value() ? *configDir : std::filesystem::path(".");
        std::error_code error;
        std::filesystem::create_directories(dir, error);
        return (dir / "editor.ini").string();
    }();
    return path;
}

void releaseWindow(SDL_GPUDevice* device, SDL_Window* window) {
    SDL_ReleaseWindowFromGPUDevice(device, window);
    SDL_DestroyWindow(window);
}

}  // namespace

int runWindowed(LoadedProject loaded, const std::string& initialWorkspace) {
    ViewportState viewport;
    viewport.projectPath = loaded.path;
    viewport.project = std::move(*loaded.project);
    viewport.config = std::move(*loaded.config);
    restart(viewport);
    if (!viewport.error.empty()) {
        std::cerr << "error: " << viewport.error << "\n";
        return 1;
    }
    if (!initialWorkspace.empty()) {
        const auto workspace = workspaceFromName(initialWorkspace);
        if (!workspace.has_value()) {
            std::cerr << "error: unknown workspace '" << initialWorkspace
                      << "' (expected home, art, design, code, ai-ops, or play)\n";
            return 2;
        }
        setWorkspace(viewport, *workspace);
    }
    // Populate the diagnostics pane once (read-only: no DSL compile on open).
    runCheck(viewport, /*compile=*/false);

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "error: SDL_Init: " << SDL_GetError() << "\n";
        return 1;
    }

    std::string gpuError;
    std::unique_ptr<render2d::SdlGpuDevice> gpu = render2d::SdlGpuDevice::create({}, &gpuError);
    if (gpu == nullptr) {
        std::cerr << "error: SDL_GPU device unavailable: " << gpuError << "\n";
        SDL_Quit();
        return 1;
    }
    auto* device = static_cast<SDL_GPUDevice*>(gpu->nativeDevice());

    const float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    SDL_Window* window = SDL_CreateWindow(
        "Voyabon - CardForge Editor", static_cast<int>(1280 * scale), static_cast<int>(860 * scale),
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (window == nullptr) {
        std::cerr << "error: SDL_CreateWindow: " << SDL_GetError() << "\n";
        gpu.reset();
        SDL_Quit();
        return 1;
    }
    if (!SDL_ClaimWindowForGPUDevice(device, window)) {
        std::cerr << "error: SDL_ClaimWindowForGPUDevice: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(window);
        gpu.reset();
        SDL_Quit();
        return 1;
    }
    if (!SDL_SetGPUSwapchainParameters(device, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
                                       SDL_GPU_PRESENTMODE_VSYNC)) {
        std::cerr << "warning: SDL_SetGPUSwapchainParameters: " << SDL_GetError() << "\n";
    }
    const SDL_GPUTextureFormat swapchainFormat = SDL_GetGPUSwapchainTextureFormat(device, window);
    if (swapchainFormat == SDL_GPU_TEXTUREFORMAT_INVALID) {
        std::cerr << "error: swapchain texture format is unavailable\n";
        releaseWindow(device, window);
        gpu.reset();
        SDL_Quit();
        return 1;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.IniFilename = editorIniPath().c_str();  // per-user layout, outside the repo
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.ScaleAllSizes(scale);
    style.FontScaleDpi = scale;

    if (!ImGui_ImplSDL3_InitForSDLGPU(window)) {
        std::cerr << "error: ImGui_ImplSDL3_InitForSDLGPU failed\n";
        ImGui::DestroyContext();
        releaseWindow(device, window);
        gpu.reset();
        SDL_Quit();
        return 1;
    }
    ImGui_ImplSDLGPU3_InitInfo initInfo;
    initInfo.Device = device;
    initInfo.ColorTargetFormat = swapchainFormat;
    initInfo.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
    initInfo.SwapchainComposition = SDL_GPU_SWAPCHAINCOMPOSITION_SDR;
    initInfo.PresentMode = SDL_GPU_PRESENTMODE_VSYNC;
    if (!ImGui_ImplSDLGPU3_Init(&initInfo)) {
        std::cerr << "error: ImGui_ImplSDLGPU3_Init failed\n";
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        releaseWindow(device, window);
        gpu.reset();
        SDL_Quit();
        return 1;
    }

    int exitCode = 0;
    {
        AssetTextureCache textures(gpu.get());
        AssetFontCache fonts;
        PlayView playView(*gpu);

        bool running = true;
        while (running) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                ImGui_ImplSDL3_ProcessEvent(&event);
                if (event.type == SDL_EVENT_QUIT) {
                    running = false;
                }
                if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                    event.window.windowID == SDL_GetWindowID(window)) {
                    running = false;
                }
            }
            if (!running) {
                break;
            }
            if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
                SDL_Delay(10);
                continue;
            }

            ImGui_ImplSDLGPU3_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();

            drawViewport(viewport, textures, fonts, &playView);

            ImGui::Render();
            ImDrawData* drawData = ImGui::GetDrawData();
            const bool zeroSized =
                drawData->DisplaySize.x <= 0.0f || drawData->DisplaySize.y <= 0.0f;

            SDL_GPUCommandBuffer* commandBuffer = SDL_AcquireGPUCommandBuffer(device);
            if (commandBuffer == nullptr) {
                std::cerr << "error: SDL_AcquireGPUCommandBuffer: " << SDL_GetError() << "\n";
                exitCode = 1;
                break;
            }
            SDL_GPUTexture* swapchainTexture = nullptr;
            if (!SDL_WaitAndAcquireGPUSwapchainTexture(commandBuffer, window, &swapchainTexture,
                                                       nullptr, nullptr)) {
                std::cerr << "error: SDL_WaitAndAcquireGPUSwapchainTexture: " << SDL_GetError()
                          << "\n";
                SDL_CancelGPUCommandBuffer(commandBuffer);
                exitCode = 1;
                break;
            }
            if (swapchainTexture != nullptr && !zeroSized) {
                // Mandatory before the render pass: upload ImGui vertex/index data.
                ImGui_ImplSDLGPU3_PrepareDrawData(drawData, commandBuffer);
                SDL_GPUColorTargetInfo target{};
                target.texture = swapchainTexture;
                target.clear_color = SDL_FColor{0.08f, 0.09f, 0.11f, 1.0f};
                target.load_op = SDL_GPU_LOADOP_CLEAR;
                target.store_op = SDL_GPU_STOREOP_STORE;
                SDL_GPURenderPass* renderPass =
                    SDL_BeginGPURenderPass(commandBuffer, &target, 1, nullptr);
                ImGui_ImplSDLGPU3_RenderDrawData(drawData, commandBuffer, renderPass);
                SDL_EndGPURenderPass(renderPass);
            }
            if (!SDL_SubmitGPUCommandBuffer(commandBuffer)) {
                std::cerr << "error: SDL_SubmitGPUCommandBuffer: " << SDL_GetError() << "\n";
                exitCode = 1;
                break;
            }
        }
        SDL_WaitForGPUIdle(device);
        textures.clear();
    }
    ImGui_ImplSDLGPU3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    releaseWindow(device, window);
    gpu.reset();
    SDL_Quit();
    return exitCode;
}

}  // namespace voyabon::gui

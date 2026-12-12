// Voyabon 2D renderer - M8.0 SDL_GPU/ImGui spike (Phase 8a, EV-95).
//
// Proves the Phase 8a presentation path before the headless renderer library
// exists (M8.1):
//
//   SDL_GPU device + claimed window + swapchain
//     -> offscreen low-resolution RGBA8 target (cleared each frame)
//     -> Dear ImGui SDL_GPU3 backend
//     -> nearest-sampled ImGui::Image composite
//
// This is a diagnostic executable, not the renderer. It deliberately uses
// ImGui's embedded SPIR-V shaders; the custom sprite/composite pipelines and
// the shader toolchain decision belong to M8.1/M8.2. It never touches project
// or duel state and does not write editor layout state.
//
// Usage:
//   voyabon-render2d-spike [--probe] [--verify] [--frames N] [--size WxH]
//                          [--game-size WxH] [--debug]
//
// --probe creates only the GPU device and prints driver/shader formats (no
// window needed). --verify runs a headless GPU smoke: it renders the
// nearest-sampled composite into an offscreen target, downloads a few pixels,
// and asserts the quad was drawn. --frames renders a bounded number of frames
// and exits; the default runs until the window is closed.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <SDL3/SDL.h>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>

namespace {

struct Options {
    bool probe = false;
    bool verify = false;
    bool debug = false;
    int frames = 0;
    int width = 1280;
    int height = 720;
    int gameWidth = 480;
    int gameHeight = 270;
};

void printUsage() {
    std::printf(
        "voyabon-render2d-spike - M8.0 SDL_GPU/ImGui spike\n"
        "Usage: voyabon-render2d-spike [options]\n"
        "  --probe            Create the GPU device, print backend info, exit\n"
        "  --verify           Headless GPU smoke: composite + pixel readback\n"
        "  --frames N         Render N frames, then exit (0 = until window close)\n"
        "  --size WxH         Window size in points (default 1280x720)\n"
        "  --game-size WxH    Offscreen target size (default 480x270)\n"
        "  --debug            Enable SDL_GPU debug mode\n"
        "  --help             Show this help\n");
}

bool parseSize(const char* text, int& width, int& height) {
    int parsedWidth = 0;
    int parsedHeight = 0;
    if (text == nullptr ||
        std::sscanf(text, "%dx%d", &parsedWidth, &parsedHeight) != 2 ||
        parsedWidth <= 0 || parsedHeight <= 0) {
        return false;
    }
    width = parsedWidth;
    height = parsedHeight;
    return true;
}

constexpr SDL_GPUShaderFormat kShaderFormats = SDL_GPU_SHADERFORMAT_SPIRV |
                                              SDL_GPU_SHADERFORMAT_DXIL |
                                              SDL_GPU_SHADERFORMAT_MSL |
                                              SDL_GPU_SHADERFORMAT_METALLIB;

std::string shaderFormatNames(SDL_GPUShaderFormat formats) {
    std::string names;
    const auto add = [&names, formats](SDL_GPUShaderFormat flag, const char* name) {
        if ((formats & flag) == 0) {
            return;
        }
        if (!names.empty()) {
            names += ',';
        }
        names += name;
    };
    add(SDL_GPU_SHADERFORMAT_SPIRV, "spirv");
    add(SDL_GPU_SHADERFORMAT_DXBC, "dxbc");
    add(SDL_GPU_SHADERFORMAT_DXIL, "dxil");
    add(SDL_GPU_SHADERFORMAT_MSL, "msl");
    add(SDL_GPU_SHADERFORMAT_METALLIB, "metallib");
    return names.empty() ? "none" : names;
}

void printDeviceProperties(SDL_GPUDevice* device) {
    const SDL_PropertiesID properties = SDL_GetGPUDeviceProperties(device);
    if (properties == 0) {
        return;
    }
    const auto print = [properties](const char* property, const char* label) {
        const char* value = SDL_GetStringProperty(properties, property, nullptr);
        if (value != nullptr && *value != '\0') {
            std::printf("%s=%s\n", label, value);
        }
    };
    print(SDL_PROP_GPU_DEVICE_NAME_STRING, "gpu.device.name");
    print(SDL_PROP_GPU_DEVICE_DRIVER_NAME_STRING, "gpu.device.driver_name");
    print(SDL_PROP_GPU_DEVICE_DRIVER_VERSION_STRING, "gpu.device.driver_version");
}

const char* textureFormatName(SDL_GPUTextureFormat format) {    switch (format) {
        case SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM:
            return "R8G8B8A8_UNORM";
        case SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB:
            return "R8G8B8A8_UNORM_SRGB";
        case SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM:
            return "B8G8R8A8_UNORM";
        case SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB:
            return "B8G8R8A8_UNORM_SRGB";
        default:
            return "other";
    }
}

int fail(const char* what) {
    std::fprintf(stderr, "error: %s: %s\n", what, SDL_GetError());
    return 1;
}

// Headless GPU smoke (no window): clear a game texture to green, composite it
// through the ImGui SDL_GPU3 backend into a readback texture cleared to blue
// with the nearest sampler, then download the center pixel and assert the
// green quad replaced the blue clear. This proves the backend pipeline, the
// offscreen target, the nearest composite, and the texture download path.
bool runVerify(SDL_GPUDevice* device, int width, int height) {
    const auto targetWidth = static_cast<Uint32>(width);
    const auto targetHeight = static_cast<Uint32>(height);
    constexpr SDL_GPUTextureFormat targetFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

    SDL_GPUTextureCreateInfo textureInfo{};
    textureInfo.type = SDL_GPU_TEXTURETYPE_2D;
    textureInfo.format = targetFormat;
    textureInfo.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    textureInfo.width = targetWidth;
    textureInfo.height = targetHeight;
    textureInfo.layer_count_or_depth = 1;
    textureInfo.num_levels = 1;
    textureInfo.sample_count = SDL_GPU_SAMPLECOUNT_1;

    SDL_GPUTexture* gameTexture = SDL_CreateGPUTexture(device, &textureInfo);
    textureInfo.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    SDL_GPUTexture* readbackTexture = SDL_CreateGPUTexture(device, &textureInfo);
    if (gameTexture == nullptr || readbackTexture == nullptr) {
        fail("SDL_CreateGPUTexture (verify)");
        if (gameTexture != nullptr) {
            SDL_ReleaseGPUTexture(device, gameTexture);
        }
        if (readbackTexture != nullptr) {
            SDL_ReleaseGPUTexture(device, readbackTexture);
        }
        return false;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
    io.DeltaTime = 1.0F / 60.0F;
    ImGui::StyleColorsDark();

    ImGui_ImplSDLGPU3_InitInfo initInfo{};
    initInfo.Device = device;
    initInfo.ColorTargetFormat = targetFormat;
    initInfo.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
    if (!ImGui_ImplSDLGPU3_Init(&initInfo)) {
        std::fprintf(stderr, "error: ImGui_ImplSDLGPU3_Init failed (verify)\n");
        ImGui::DestroyContext();
        SDL_ReleaseGPUTexture(device, gameTexture);
        SDL_ReleaseGPUTexture(device, readbackTexture);
        return false;
    }

    ImGui_ImplSDLGPU3_NewFrame();
    ImGui::NewFrame();
    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    drawList->AddCallback(ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest, nullptr);
    drawList->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(gameTexture)),
                       ImVec2(0.0F, 0.0F), ImVec2(static_cast<float>(width),
                                                  static_cast<float>(height)));
    drawList->AddCallback(ImGui::GetPlatformIO().DrawCallback_ResetRenderState, nullptr);
    ImGui::Render();
    ImDrawData* drawData = ImGui::GetDrawData();

    bool ok = true;
    SDL_GPUTransferBuffer* transfer = nullptr;
    SDL_GPUCommandBuffer* commandBuffer = SDL_AcquireGPUCommandBuffer(device);
    if (commandBuffer == nullptr) {
        std::fprintf(stderr, "error: SDL_AcquireGPUCommandBuffer (verify): %s\n",
                     SDL_GetError());
        ok = false;
    }

    if (ok) {
        SDL_GPUColorTargetInfo gameTarget{};
        gameTarget.texture = gameTexture;
        gameTarget.clear_color = SDL_FColor{0.0F, 1.0F, 0.0F, 1.0F};
        gameTarget.load_op = SDL_GPU_LOADOP_CLEAR;
        gameTarget.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* renderPass =
            SDL_BeginGPURenderPass(commandBuffer, &gameTarget, 1, nullptr);
        SDL_EndGPURenderPass(renderPass);

        ImGui_ImplSDLGPU3_PrepareDrawData(drawData, commandBuffer);

        SDL_GPUColorTargetInfo readTarget{};
        readTarget.texture = readbackTexture;
        readTarget.clear_color = SDL_FColor{0.0F, 0.0F, 1.0F, 1.0F};
        readTarget.load_op = SDL_GPU_LOADOP_CLEAR;
        readTarget.store_op = SDL_GPU_STOREOP_STORE;
        renderPass = SDL_BeginGPURenderPass(commandBuffer, &readTarget, 1, nullptr);
        ImGui_ImplSDLGPU3_RenderDrawData(drawData, commandBuffer, renderPass);
        SDL_EndGPURenderPass(renderPass);

        SDL_GPUTransferBufferCreateInfo transferInfo{};
        transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        transferInfo.size = targetWidth * targetHeight * 4;
        transfer = SDL_CreateGPUTransferBuffer(device, &transferInfo);
        if (transfer == nullptr) {
            fail("SDL_CreateGPUTransferBuffer (verify)");
            SDL_CancelGPUCommandBuffer(commandBuffer);
            commandBuffer = nullptr;
            ok = false;
        }
    }

    if (ok) {
        SDL_GPUCopyPass* copyPass = SDL_BeginGPUCopyPass(commandBuffer);
        SDL_GPUTextureRegion region{};
        region.texture = readbackTexture;
        region.w = targetWidth;
        region.h = targetHeight;
        region.d = 1;
        SDL_GPUTextureTransferInfo destination{};
        destination.transfer_buffer = transfer;
        SDL_DownloadFromGPUTexture(copyPass, &region, &destination);
        SDL_EndGPUCopyPass(copyPass);

        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commandBuffer);
        commandBuffer = nullptr;
        if (fence == nullptr) {
            fail("SDL_SubmitGPUCommandBufferAndAcquireFence (verify)");
            ok = false;
        } else {
            const bool waited = SDL_WaitForGPUFences(device, true, &fence, 1);
            SDL_ReleaseGPUFence(device, fence);
            if (!waited) {
                fail("SDL_WaitForGPUFences (verify)");
                ok = false;
            }
        }
    }

    if (ok) {
        const auto* pixels = static_cast<const unsigned char*>(
            SDL_MapGPUTransferBuffer(device, transfer, false));
        if (pixels == nullptr) {
            fail("SDL_MapGPUTransferBuffer (verify)");
            ok = false;
        } else {
            const std::size_t centerIndex =
                (static_cast<std::size_t>(targetHeight / 2U) * targetWidth +
                 targetWidth / 2U) *
                4U;
            const int red = pixels[centerIndex + 0U];
            const int green = pixels[centerIndex + 1U];
            const int blue = pixels[centerIndex + 2U];
            SDL_UnmapGPUTransferBuffer(device, transfer);
            std::printf("gpu.verify.center=%d,%d,%d\n", red, green, blue);
            ok = green >= 247 && red <= 8 && blue <= 8;
        }
    }

    if (commandBuffer != nullptr) {
        SDL_CancelGPUCommandBuffer(commandBuffer);
    }
    if (transfer != nullptr) {
        SDL_ReleaseGPUTransferBuffer(device, transfer);
    }
    ImGui_ImplSDLGPU3_Shutdown();
    ImGui::DestroyContext();
    SDL_ReleaseGPUTexture(device, gameTexture);
    SDL_ReleaseGPUTexture(device, readbackTexture);
    std::printf("gpu.verify.ok=%s\n", ok ? "true" : "false");
    return ok;
}

}  // namespace

int main(int argc, char** argv) {
    Options options;
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "--probe") {
            options.probe = true;
        } else if (argument == "--verify") {
            options.verify = true;
        } else if (argument == "--debug") {
            options.debug = true;
        } else if (argument == "--frames" && index + 1 < argc) {
            options.frames = std::atoi(argv[++index]);
        } else if (argument == "--size" && index + 1 < argc) {
            if (!parseSize(argv[++index], options.width, options.height)) {
                std::fprintf(stderr, "error: invalid --size (expected WxH)\n");
                return 2;
            }
        } else if (argument == "--game-size" && index + 1 < argc) {
            if (!parseSize(argv[++index], options.gameWidth, options.gameHeight)) {
                std::fprintf(stderr, "error: invalid --game-size (expected WxH)\n");
                return 2;
            }
        } else if (argument == "--help" || argument == "-h") {
            printUsage();
            return 0;
        } else {
            std::fprintf(stderr, "error: unknown argument '%s'\n", argument.c_str());
            printUsage();
            return 2;
        }
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return fail("SDL_Init");
    }

    SDL_GPUDevice* device = SDL_CreateGPUDevice(kShaderFormats, options.debug, nullptr);
    if (device == nullptr) {
        fail("SDL_CreateGPUDevice");
        SDL_Quit();
        return 1;
    }

    const char* driver = SDL_GetGPUDeviceDriver(device);
    const std::string formats = shaderFormatNames(SDL_GetGPUShaderFormats(device));
    std::printf("gpu.device.driver=%s\n", driver != nullptr ? driver : "unknown");
    std::printf("gpu.device.shader_formats=%s\n", formats.c_str());
    printDeviceProperties(device);

    if (options.verify) {
        const bool verified = runVerify(device, options.gameWidth, options.gameHeight);
        SDL_DestroyGPUDevice(device);
        SDL_Quit();
        return verified ? 0 : 1;
    }

    if (options.probe) {
        SDL_DestroyGPUDevice(device);
        SDL_Quit();
        return 0;
    }

    const float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    SDL_Window* window = SDL_CreateWindow(
        "Voyabon render2d - M8.0 spike", static_cast<int>(options.width * scale),
        static_cast<int>(options.height * scale),
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (window == nullptr) {
        fail("SDL_CreateWindow");
        SDL_DestroyGPUDevice(device);
        SDL_Quit();
        return 1;
    }

    if (!SDL_ClaimWindowForGPUDevice(device, window)) {
        fail("SDL_ClaimWindowForGPUDevice");
        SDL_DestroyWindow(window);
        SDL_DestroyGPUDevice(device);
        SDL_Quit();
        return 1;
    }
    if (!SDL_SetGPUSwapchainParameters(device, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
                                       SDL_GPU_PRESENTMODE_VSYNC)) {
        std::fprintf(stderr, "warning: SDL_SetGPUSwapchainParameters: %s\n", SDL_GetError());
    }
    const SDL_GPUTextureFormat swapchainFormat =
        SDL_GetGPUSwapchainTextureFormat(device, window);
    std::printf("gpu.swapchain.format=%s\n", textureFormatName(swapchainFormat));

    SDL_GPUTextureCreateInfo gameTextureInfo{};
    gameTextureInfo.type = SDL_GPU_TEXTURETYPE_2D;
    gameTextureInfo.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    gameTextureInfo.usage =
        SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    gameTextureInfo.width = static_cast<Uint32>(options.gameWidth);
    gameTextureInfo.height = static_cast<Uint32>(options.gameHeight);
    gameTextureInfo.layer_count_or_depth = 1;
    gameTextureInfo.num_levels = 1;
    gameTextureInfo.sample_count = SDL_GPU_SAMPLECOUNT_1;

    SDL_GPUTexture* gameTexture = SDL_CreateGPUTexture(device, &gameTextureInfo);
    if (gameTexture == nullptr) {
        fail("SDL_CreateGPUTexture");
        SDL_ReleaseWindowFromGPUDevice(device, window);
        SDL_DestroyWindow(window);
        SDL_DestroyGPUDevice(device);
        SDL_Quit();
        return 1;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;  // This spike must not write editor layout state.
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.ScaleAllSizes(scale);
    style.FontScaleDpi = scale;

    if (!ImGui_ImplSDL3_InitForSDLGPU(window)) {
        std::fprintf(stderr, "error: ImGui_ImplSDL3_InitForSDLGPU failed\n");
        ImGui::DestroyContext();
        SDL_ReleaseGPUTexture(device, gameTexture);
        SDL_ReleaseWindowFromGPUDevice(device, window);
        SDL_DestroyWindow(window);
        SDL_DestroyGPUDevice(device);
        SDL_Quit();
        return 1;
    }

    ImGui_ImplSDLGPU3_InitInfo initInfo{};
    initInfo.Device = device;
    initInfo.ColorTargetFormat = swapchainFormat;
    initInfo.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
    initInfo.SwapchainComposition = SDL_GPU_SWAPCHAINCOMPOSITION_SDR;
    initInfo.PresentMode = SDL_GPU_PRESENTMODE_VSYNC;
    if (!ImGui_ImplSDLGPU3_Init(&initInfo)) {
        std::fprintf(stderr, "error: ImGui_ImplSDLGPU3_Init failed\n");
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        SDL_ReleaseGPUTexture(device, gameTexture);
        SDL_ReleaseWindowFromGPUDevice(device, window);
        SDL_DestroyWindow(window);
        SDL_DestroyGPUDevice(device);
        SDL_Quit();
        return 1;
    }

    bool running = true;
    std::uint64_t frame = 0;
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
        if (options.frames > 0 && frame >= static_cast<std::uint64_t>(options.frames)) {
            break;
        }
        if ((SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) != 0) {
            SDL_Delay(10);
            continue;
        }

        ImGui_ImplSDLGPU3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(16.0F, 16.0F), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(620.0F, 460.0F), ImGuiCond_FirstUseEver);
        ImGui::Begin("Voyabon render2d - M8.0 spike");
        ImGui::Text("driver: %s", driver != nullptr ? driver : "unknown");
        ImGui::Text("swapchain format: %s", textureFormatName(swapchainFormat));
        ImGui::Text("offscreen: %dx%d RGBA8 (nearest composite)", options.gameWidth,
                    options.gameHeight);
        ImGui::Text("frame: %llu", static_cast<unsigned long long>(frame));
        ImGui::Text("FPS: %.1f", static_cast<double>(io.Framerate));
        ImGui::Separator();

        const ImVec2 available = ImGui::GetContentRegionAvail();
        float imageWidth = available.x;
        float imageHeight = imageWidth * static_cast<float>(options.gameHeight) /
                            static_cast<float>(options.gameWidth);
        if (imageHeight > available.y && available.y > 0.0F) {
            imageHeight = available.y;
            imageWidth = imageHeight * static_cast<float>(options.gameWidth) /
                         static_cast<float>(options.gameHeight);
        }
        if (imageWidth > 0.0F && imageHeight > 0.0F) {
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            drawList->AddCallback(ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest,
                                  nullptr);
            ImGui::Image(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(gameTexture)),
                         ImVec2(imageWidth, imageHeight));
            drawList->AddCallback(ImGui::GetPlatformIO().DrawCallback_ResetRenderState,
                                  nullptr);
        }
        ImGui::End();

        ImGui::Render();
        ImDrawData* drawData = ImGui::GetDrawData();
        const bool zeroSized =
            drawData->DisplaySize.x <= 0.0F || drawData->DisplaySize.y <= 0.0F;

        SDL_GPUCommandBuffer* commandBuffer = SDL_AcquireGPUCommandBuffer(device);
        if (commandBuffer == nullptr) {
            std::fprintf(stderr, "error: SDL_AcquireGPUCommandBuffer: %s\n", SDL_GetError());
            running = false;
            break;
        }

        SDL_GPUTexture* swapchainTexture = nullptr;
        if (!SDL_WaitAndAcquireGPUSwapchainTexture(commandBuffer, window, &swapchainTexture,
                                                   nullptr, nullptr)) {
            fail("SDL_WaitAndAcquireGPUSwapchainTexture");
            SDL_CancelGPUCommandBuffer(commandBuffer);
            running = false;
            break;
        }

        // Offscreen clear: the animated color proves the sampled target is live
        // and that the nearest composite refreshes every frame.
        const float phase = static_cast<float>(frame % 240U) / 240.0F;
        SDL_GPUColorTargetInfo gameTarget{};
        gameTarget.texture = gameTexture;
        gameTarget.clear_color =
            SDL_FColor{0.10F + 0.30F * phase, 0.16F, 0.35F - 0.20F * phase, 1.0F};
        gameTarget.load_op = SDL_GPU_LOADOP_CLEAR;
        gameTarget.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* renderPass =
            SDL_BeginGPURenderPass(commandBuffer, &gameTarget, 1, nullptr);
        SDL_EndGPURenderPass(renderPass);

        if (swapchainTexture != nullptr && !zeroSized) {
            // Mandatory: upload ImGui vertex/index data before the render pass.
            ImGui_ImplSDLGPU3_PrepareDrawData(drawData, commandBuffer);

            SDL_GPUColorTargetInfo swapchainTarget{};
            swapchainTarget.texture = swapchainTexture;
            swapchainTarget.clear_color = SDL_FColor{0.06F, 0.06F, 0.08F, 1.0F};
            swapchainTarget.load_op = SDL_GPU_LOADOP_CLEAR;
            swapchainTarget.store_op = SDL_GPU_STOREOP_STORE;
            renderPass = SDL_BeginGPURenderPass(commandBuffer, &swapchainTarget, 1, nullptr);
            ImGui_ImplSDLGPU3_RenderDrawData(drawData, commandBuffer, renderPass);
            SDL_EndGPURenderPass(renderPass);
        }

        if (!SDL_SubmitGPUCommandBuffer(commandBuffer)) {
            std::fprintf(stderr, "error: SDL_SubmitGPUCommandBuffer: %s\n", SDL_GetError());
            running = false;
            break;
        }
        ++frame;
    }

    SDL_WaitForGPUIdle(device);
    ImGui_ImplSDL3_Shutdown();
    ImGui_ImplSDLGPU3_Shutdown();
    ImGui::DestroyContext();
    SDL_ReleaseGPUTexture(device, gameTexture);
    SDL_ReleaseWindowFromGPUDevice(device, window);
    SDL_DestroyGPUDevice(device);
    SDL_DestroyWindow(window);
    SDL_Quit();

    std::printf("gpu.spike.frames=%llu\n", static_cast<unsigned long long>(frame));
    return 0;
}

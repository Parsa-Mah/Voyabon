// voyabon-gui - SDL3 + Dear ImGui window bootstrap implementation (D-08 split).
#include "window.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <utility>

#include <SDL3/SDL.h>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include "asset_fonts.hpp"
#include "asset_textures.hpp"
#include "render.hpp"
#include "viewport.hpp"
#include "voyabon/platform.hpp"

namespace voyabon::gui {
namespace {

const std::string& editorIniPath() {
    static const std::string path = [] {
        const auto configDir = voyabon::platform::userConfigDirectory("voyabon");
        std::filesystem::path dir = configDir.has_value()
                                        ? *configDir
                                        : std::filesystem::path(".");
        std::error_code error;
        std::filesystem::create_directories(dir, error);
        return (dir / "editor.ini").string();
    }();
    return path;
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

    const float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    SDL_Window* window = SDL_CreateWindow(
        "Voyabon - CardForge Editor", static_cast<int>(1280 * scale), static_cast<int>(860 * scale),
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (window == nullptr) {
        std::cerr << "error: SDL_CreateWindow: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }
    SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
    if (renderer == nullptr) {
        std::cerr << "error: SDL_CreateRenderer: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderVSync(renderer, 1);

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

    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);
    AssetTextureCache textures(renderer);
    AssetFontCache fonts;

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
        if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
            SDL_Delay(10);
            continue;
        }

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        drawViewport(viewport, textures, fonts);

        ImGui::Render();
        SDL_SetRenderScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
        SDL_SetRenderDrawColorFloat(renderer, 0.08f, 0.09f, 0.11f, 1.0f);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
    }

    textures.clear();  // SDL textures must die before the renderer
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}

}  // namespace voyabon::gui

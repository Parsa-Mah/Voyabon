// voyabon-player - direct-swapchain render2d Play view (Phase 8a M8.2 Section E;
// the default and only windowed view since M8.3).
//
// Read-only presentation over the duel rules API: captures a PlaySceneSnapshot,
// builds the render2d DrawList through voyabon-play-scene, and presents it to
// the window swapchain with SdlGpuDevice + Renderer2D. Clicks are routed back
// through legalActions()/applyPlayerAction(); no project document is written.
#include <optional>
#include <string>

#include "voyabon/player.hpp"

#if defined(VOYABON_PLAYER_RENDER2D) && VOYABON_PLAYER_RENDER2D

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

#include "voyabon/api.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/play_scene.hpp"
#include "voyabon/render2d/composite_layout.hpp"
#include "voyabon/render2d/mobile.hpp"
#include "voyabon/render2d/paper.hpp"
#include "voyabon/render2d/renderer.hpp"
#include "voyabon/render2d/sdlgpu_device.hpp"

namespace voyabon::player {
namespace {

std::optional<int> failRender2d(std::string* error, const std::string& message) {
    if (error != nullptr) {
        *error = message;
    }
    return std::nullopt;
}

// Mobile app lifecycle events must be handled in an SDL event-watch callback
// (EV-135). The callback only updates the thread-safe lifecycle state; the
// render loop performs the actual GPU/cache cleanup on the main thread.
bool SDLCALL watchMobileLifecycle(void* userdata, SDL_Event* event) {
    auto* lifecycle = static_cast<render2d::MobileLifecycle*>(userdata);
    if (lifecycle == nullptr || event == nullptr) {
        return true;
    }
    switch (event->type) {
        case SDL_EVENT_TERMINATING:
            lifecycle->onTerminating();
            break;
        case SDL_EVENT_LOW_MEMORY:
            lifecycle->onLowMemory();
            break;
        case SDL_EVENT_WILL_ENTER_BACKGROUND:
        case SDL_EVENT_DID_ENTER_BACKGROUND:
            lifecycle->onWillEnterBackground();
            break;
        case SDL_EVENT_WILL_ENTER_FOREGROUND:
            lifecycle->onWillEnterForeground();
            break;
        case SDL_EVENT_DID_ENTER_FOREGROUND:
            lifecycle->onDidEnterForeground();
            break;
        default:
            break;
    }
    return true;
}

}  // namespace

bool render2dBackendAvailable() {
    return true;
}

std::optional<int> runRender2dWindowed(const LoadedProject& loaded, std::string* error) {
    if (!loaded.valid || !loaded.project.has_value() || !loaded.config.has_value()) {
        return failRender2d(error, "project is not valid");
    }

    PlayerState state;
    const std::uint64_t fixedSeed = fixedMatchSeed(*loaded.project);
    if (!beginMatch(state, *loaded.project, *loaded.config, fixedSeed)) {
        return failRender2d(error, state.error.empty() ? "cannot start match" : state.error);
    }

    // Templates/assets are read-only inputs to the scene; malformed optional
    // metadata degrades to the built-in fallback cards instead of failing.
    api::Client client(loaded.path);
    std::vector<api::TemplateView> templates;
    if (auto listed = client.listTemplates(); listed.has_value()) {
        templates = std::move(*listed);
    }
    std::unordered_map<std::string, std::string> assetPaths;
    if (auto assets = client.listAssets(); assets.has_value()) {
        for (const auto& view : *assets) {
            assetPaths.emplace(view.asset.id, view.filePath.string());
        }
    }
    const gui::AssetPathResolver resolveAsset = [&assetPaths](const std::string& assetId) {
        const auto found = assetPaths.find(assetId);
        return found == assetPaths.end() ? std::string{} : found->second;
    };

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return failRender2d(error, std::string("SDL_Init: ") + SDL_GetError());
    }
    const std::string title = "Voyabon Player - " + loaded.project->name;
    SDL_WindowFlags windowFlags = SDL_WINDOW_HIGH_PIXEL_DENSITY;
#if defined(__ANDROID__) || defined(SDL_PLATFORM_IOS)
    windowFlags |= SDL_WINDOW_FULLSCREEN;
#else
    windowFlags |= SDL_WINDOW_RESIZABLE;
#endif
    SDL_Window* window = SDL_CreateWindow(title.c_str(), 1280, 720, windowFlags);
    if (window == nullptr) {
        const std::string message = std::string("SDL_CreateWindow: ") + SDL_GetError();
        SDL_Quit();
        return failRender2d(error, message);
    }

    std::string createError;
    std::unique_ptr<render2d::SdlGpuDevice> device =
        render2d::SdlGpuDevice::create({}, &createError);
    if (device == nullptr) {
        SDL_DestroyWindow(window);
        SDL_Quit();
        return failRender2d(error, "SdlGpuDevice::create: " + createError);
    }
    std::string attachError;
    if (!device->attachWindow(window, &attachError)) {
        const std::string message = attachError.empty() ? device->lastError() : attachError;
        device.reset();
        SDL_DestroyWindow(window);
        SDL_Quit();
        return failRender2d(error, "attachWindow: " + message);
    }

    int exitCode = 0;
    {
        render2d::Renderer2D renderer(*device);
        play::ImageTextureCache textures(*device);
        render2d::DrawList drawList;
        play::PlaySceneOptions sceneOptions;
        render2d::CompositeLayout lastComposite;
        std::vector<play::PlaySceneHitTarget> lastHits;
        play::PlayPicker picker;
        play::PlayUiState uiState;
        uiState.screen = play::PlayUiScreen::MainMenu;
        play::initPlayUiState(uiState, *loaded.project, *loaded.config);
        bool hasLastComposite = false;
        bool running = true;
        render2d::MobileLifecycle lifecycle;
        SDL_AddEventWatch(watchMobileLifecycle, &lifecycle);

        // Starts a fresh match with the runtime UI deck selection; the player
        // remains read-only over project documents and every state change goes
        // through beginMatch -> duel::createDuel.
        const auto startSelectedMatch = [&]() {
            const duel::DuelConfig selected =
                play::applyPlayUiDecks(*loaded.config, state.project, uiState);
            PlayerState fresh = state;
            if (!beginMatch(fresh, *loaded.project, selected, fixedSeed)) {
                state.error = fresh.error;
                std::cerr << "error: match start failed: " << state.error << "\n";
                return false;
            }
            state = std::move(fresh);
            uiState.screen = play::PlayUiScreen::Playing;
            picker.cancel();
            lastHits.clear();
            return true;
        };

        const auto activateAt = [&](std::optional<render2d::Vec2> virtualPoint) {
            if (!virtualPoint.has_value() || !hasLastComposite) {
                return;
            }
            const play::PlaySceneHitTarget* hit = play::playSceneHitAt(lastHits, *virtualPoint);
            if (hit == nullptr) {
                return;
            }
            // Queued input events in the same poll must not reuse stale hit
            // geometry after the first activation.
            const play::PlaySceneHitTarget routed = *hit;
            lastHits.clear();
            if (routed.kind == play::PlaySceneHitKind::RuntimeUi) {
                const play::PlayUiStep uiStep = play::routePlayUiControl(
                    state.project, uiState, routed.uiControl, routed.uiValue);
                if (uiStep.handled) {
                    picker.cancel();
                    if (uiStep.effect == play::PlayUiEffect::StartMatch) {
                        startSelectedMatch();
                    } else if (uiStep.effect == play::PlayUiEffect::Quit) {
                        running = false;
                    }
                }
            } else if (uiState.screen == play::PlayUiScreen::Playing) {
                if (routed.kind == play::PlaySceneHitKind::EndTurn) {
                    const auto type = state.duel.stack.empty() ? duel::DuelActionType::EndTurn
                                                               : duel::DuelActionType::PassPriority;
                    if (applyPlayerAction(state, duel::DuelAction{type, {}, 0})) {
                        picker.cancel();
                    }
                } else {
                    const play::PlayPickerStep step =
                        play::routePlaySceneHit(state.project, state.duel, picker, routed);
                    if (step.action.has_value() && applyPlayerAction(state, *step.action)) {
                        picker.cancel();
                    }
                }
            }
        };

        while (running) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (!running) {
                    break;
                }
                if (event.type == SDL_EVENT_QUIT) {
                    running = false;
                    lastHits.clear();
                    break;
                } else if (event.type == SDL_EVENT_KEY_DOWN) {
                    // Ignore SDL key repeat so holding Escape cannot quit from
                    // the pause menu and holding R does not restart repeatedly.
                    if (event.key.repeat) {
                        continue;
                    }
                    if (event.key.key == SDLK_ESCAPE) {
                        const play::PlayUiKeyStep keyStep =
                            play::routePlayUiKey(uiState, picker.active(), play::PlayUiKey::Escape);
                        if (keyStep.quit) {
                            running = false;
                            lastHits.clear();
                            break;
                        }
                        if (keyStep.pickerCancel) {
                            picker.cancel();
                        }
                        if (keyStep.pickerCancel || keyStep.screenChanged) {
                            lastHits.clear();
                        }
                    } else if (event.key.key == SDLK_R) {
                        const play::PlayUiKeyStep keyStep = play::routePlayUiKey(
                            uiState, picker.active(), play::PlayUiKey::Restart);
                        if (keyStep.pickerCancel) {
                            picker.cancel();
                        }
                        if (keyStep.restartMatch) {
                            startSelectedMatch();
                        }
                        lastHits.clear();
                        hasLastComposite = false;
                    }
                } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                           event.button.button == SDL_BUTTON_LEFT) {
                    int logicalWidth = 0;
                    int logicalHeight = 0;
                    SDL_GetWindowSize(window, &logicalWidth, &logicalHeight);
                    if (logicalWidth > 0 && logicalHeight > 0) {
                        activateAt(render2d::mapLogicalPointToVirtual(
                            render2d::Vec2{event.button.x, event.button.y},
                            static_cast<std::uint32_t>(logicalWidth),
                            static_cast<std::uint32_t>(logicalHeight), lastComposite));
                    }
                } else if (event.type == SDL_EVENT_FINGER_DOWN) {
                    // SDL3 touch coordinates are normalized to 0..1 of the window;
                    // map them through the same composite layout as mouse input.
                    activateAt(render2d::mapNormalizedPointToVirtual(
                        render2d::Vec2{event.tfinger.x, event.tfinger.y}, lastComposite));
                }
                if (!running) {
                    lastHits.clear();
                    break;
                }
            }
            if (!running) {
                break;
            }

            if (lifecycle.consumeResourceRelease()) {
                textures.clear();
                renderer.releaseSceneTarget();
                lastHits.clear();
                hasLastComposite = false;
            }
            if (lifecycle.terminated()) {
                running = false;
                break;
            }
            if (!lifecycle.renderAllowed()) {
                SDL_Delay(16);
                continue;
            }

            int pixelWidth = 0;
            int pixelHeight = 0;
            SDL_GetWindowSizeInPixels(window, &pixelWidth, &pixelHeight);
            if (pixelWidth <= 0 || pixelHeight <= 0) {
                SDL_Delay(10);
                continue;
            }

            const play::PlaySceneSnapshot snapshot =
                play::capturePlayScene(state.project, state.duel);
            play::PlaySceneContent content;
            content.project = &state.project;
            content.templates = &templates;
            content.resolveAsset = resolveAsset;
            play::PlaySceneOptions options = sceneOptions;
            options.picker = picker;
            options.ui = uiState;
            const play::PlaySceneResult scene =
                play::buildPlayScene(snapshot, content, textures, drawList, options);

            render2d::RenderOptions renderOptions;
            renderOptions.clearColor = render2d::Color::black();
            renderOptions.letterboxColor = render2d::Color::black();
            renderOptions.lighting.qualityTier = uiState.settings.qualityTier;
            SDL_Rect safeRect{};
            int windowWidth = 0;
            int windowHeight = 0;
            if (SDL_GetWindowSafeArea(window, &safeRect) &&
                SDL_GetWindowSize(window, &windowWidth, &windowHeight)) {
                if (const auto insets = render2d::safeAreaInsetsFromWindowRect(
                        windowWidth, windowHeight, safeRect.x, safeRect.y, safeRect.w, safeRect.h,
                        static_cast<std::uint32_t>(pixelWidth),
                        static_cast<std::uint32_t>(pixelHeight))) {
                    renderOptions.safeArea = *insets;
                }
            }
            const render2d::FrameDesc frame{static_cast<std::uint32_t>(pixelWidth),
                                            static_cast<std::uint32_t>(pixelHeight),
                                            render2d::kNoTexture};
            const render2d::RenderStats stats =
                renderer.render(drawList, drawList.camera(), frame, renderOptions);
            if (!device->ok()) {
                std::cerr << "error: render2d frame failed: " << device->lastError() << "\n";
                exitCode = 1;
                running = false;
                break;
            }
            lastComposite = stats.composite;
            hasLastComposite = lastComposite.valid();
            lastHits = scene.hitTargets;
        }
        SDL_RemoveEventWatch(watchMobileLifecycle, &lifecycle);
    }

    device->detachWindow();
    device.reset();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return exitCode;
}

}  // namespace voyabon::player

#else  // !VOYABON_PLAYER_RENDER2D

namespace voyabon::player {

bool render2dBackendAvailable() {
    return false;
}

std::optional<int> runRender2dWindowed(const LoadedProject& loaded, std::string* error) {
    (void)loaded;
    if (error != nullptr) {
        *error = "built without the optional SDL_GPU render2d backend";
    }
    return std::nullopt;
}

}  // namespace voyabon::player

#endif

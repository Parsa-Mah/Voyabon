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
#include <iterator>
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
    return runRender2dWindowed(loaded, PlayerRunOptions{}, error);
}

std::optional<int> runRender2dWindowed(const LoadedProject& loaded, const PlayerRunOptions& options,
                                       std::string* error) {
    if (!loaded.valid || !loaded.project.has_value() || !loaded.config.has_value()) {
        return failRender2d(error, "project is not valid");
    }
    const core::Project& project = *loaded.project;
    const duel::CampaignDefinition* campaign =
        loaded.campaign.has_value() ? &*loaded.campaign : nullptr;

    PlayerState state;
    const std::uint64_t fixedSeed = fixedMatchSeed(project);
    if (!beginMatch(state, project, *loaded.config, fixedSeed)) {
        return failRender2d(error, state.error.empty() ? "cannot start match" : state.error);
    }

    // Player-local persistence (Phase 15 / G-06). Project documents remain
    // read-only; profile and saves live under the player data root.
    std::optional<PlayerStore> playerStore;
    PlayerProfile profile;
    profile.projectName = project.name;
    bool profileWritable = false;
    std::string initialNotice;
    {
        std::filesystem::path dataRoot;
        bool haveDataRoot = false;
        if (options.dataRoot.has_value() && !options.dataRoot->empty()) {
            dataRoot = *options.dataRoot;
            haveDataRoot = true;
        } else {
            auto root = defaultPlayerDataRoot();
            if (root.has_value()) {
                dataRoot = *root;
                haveDataRoot = true;
            } else {
                std::cerr << "warning: player persistence unavailable: "
                          << root.error().toJSON().dump() << "\n";
                initialNotice = "Persistence unavailable";
            }
        }
        if (haveDataRoot) {
            const std::filesystem::path projectScope =
                loaded.packageRoot.empty() ? loaded.path : loaded.packageRoot;
            auto resolvedRoot = resolvePlayerDataRoot(projectScope, dataRoot);
            if (!resolvedRoot.has_value()) {
                std::cerr << "warning: player data root rejected: "
                          << resolvedRoot.error().toJSON().dump() << "\n";
                initialNotice = resolvedRoot.error().code == "data-root-inside-project"
                                    ? "Persistence disabled: data directory is inside the project"
                                    : "Persistence disabled: invalid data directory";
            } else {
                auto opened = PlayerStore::open(*resolvedRoot, project.name);
                if (opened.has_value()) {
                    playerStore = *opened;
                    auto loadedProfile = playerStore->loadProfile();
                    if (loadedProfile.has_value()) {
                        profile = *loadedProfile;
                        profileWritable = true;
                    } else {
                        std::cerr
                            << "warning: player profile not loaded (profile writes disabled): "
                            << loadedProfile.error().toJSON().dump() << "\n";
                        profile = playerStore->defaultProfile();
                        initialNotice = "Profile not loaded: profile writes disabled";
                    }
                } else {
                    std::cerr << "warning: player store unavailable: "
                              << opened.error().toJSON().dump() << "\n";
                    initialNotice = "Persistence unavailable";
                }
            }
        }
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
    const std::string title = "Voyabon Player - " + project.name;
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
        uiState.settings.qualityTier = static_cast<render2d::QualityTier>(
            std::min<std::uint8_t>(profile.settings.qualityTier, 2));
        uiState.settings.showHudHints = profile.settings.showHudHints;
        uiState.playerDeckId = profile.playerDeckId;
        uiState.opponentDeckId = profile.opponentDeckId;
        uiState.settings.opponentAi = profile.settings.opponentAi;
        uiState.tutorial.completed = profile.tutorialCompleted;

        const auto joinIds = [](const std::vector<std::string>& ids) {
            std::string text;
            for (std::size_t index = 0; index < ids.size(); ++index) {
                if (index > 0) text += ", ";
                text += ids[index];
            }
            return text;
        };
        const auto syncProfileFromUi = [&]() {
            profile.settings.qualityTier = static_cast<std::uint8_t>(uiState.settings.qualityTier);
            profile.settings.showHudHints = uiState.settings.showHudHints;
            profile.settings.opponentAi = uiState.settings.opponentAi;
            profile.playerDeckId = uiState.playerDeckId;
            profile.opponentDeckId = uiState.opponentDeckId;
            profile.tutorialCompleted = uiState.tutorial.completed;
        };
        const auto saveProfileQuiet = [&]() -> bool {
            if (!playerStore.has_value()) return true;
            if (!profileWritable) return false;
            auto written = playerStore->saveProfile(profile);
            if (!written.has_value()) {
                std::cerr << "error: cannot save player profile: "
                          << written.error().toJSON().dump() << "\n";
                return false;
            }
            return true;
        };
        const auto persistProfileIfChanged = [&]() -> bool {
            PlayerProfile updated = profile;
            updated.settings.qualityTier = static_cast<std::uint8_t>(uiState.settings.qualityTier);
            updated.settings.showHudHints = uiState.settings.showHudHints;
            updated.settings.opponentAi = uiState.settings.opponentAi;
            updated.playerDeckId = uiState.playerDeckId;
            updated.opponentDeckId = uiState.opponentDeckId;
            updated.tutorialCompleted = uiState.tutorial.completed;
            const bool changed = updated.settings.qualityTier != profile.settings.qualityTier ||
                                 updated.settings.showHudHints != profile.settings.showHudHints ||
                                 updated.settings.opponentAi != profile.settings.opponentAi ||
                                 updated.playerDeckId != profile.playerDeckId ||
                                 updated.opponentDeckId != profile.opponentDeckId ||
                                 updated.tutorialCompleted != profile.tutorialCompleted;
            profile = std::move(updated);
            return changed ? saveProfileQuiet() : true;
        };
        const auto autosaveLoadable = [&]() -> bool {
            if (!playerStore.has_value()) return false;
            return isMatchSaveLoadable(*playerStore, project, campaign, profile, kAutosaveSlot);
        };
        const auto refreshProgress = [&](const std::string& notice) {
            play::PlayUiProgress progress;
            const UnlockState unlocks = resolveUnlocks(project, campaign, profile);
            progress.playerName = profile.playerName;
            progress.matchesPlayed = profile.matchesPlayed;
            progress.matchesWon = profile.matchesWon;
            progress.unlockedCards = unlocks.cards.size();
            progress.totalCards = project.cards.size();
            progress.totalDecks = project.decks.size();
            progress.hasSave = autosaveLoadable();
            progress.hasCampaign = campaign != nullptr;
            for (const auto& deck : project.decks) {
                if (!deck.id.empty() && !isDeckPlayable(project, campaign, profile, deck.id)) {
                    progress.lockedDeckIds.push_back(deck.id);
                }
            }
            progress.unlockedDecks = progress.totalDecks - progress.lockedDeckIds.size();
            if (campaign != nullptr) {
                for (std::size_t index = 0; index < campaign->stages.size(); ++index) {
                    const duel::CampaignStage& stage = campaign->stages[index];
                    play::PlayUiStage uiStage;
                    uiStage.id = stage.id;
                    uiStage.name = stage.name;
                    uiStage.opponentDeckId = stage.opponentDeckId;
                    uiStage.playerDeckId = stage.playerDeckId;
                    uiStage.completed = std::binary_search(profile.completedStages.begin(),
                                                           profile.completedStages.end(), stage.id);
                    uiStage.available =
                        !uiStage.completed && isStageUnlocked(*campaign, profile, index);
                    if (stage.rewards.cards.empty() && stage.rewards.decks.empty()) {
                        uiStage.rewardsLabel = "no rewards";
                    } else {
                        std::string rewards = "rewards:";
                        if (!stage.rewards.cards.empty()) {
                            rewards += " cards " + joinIds(stage.rewards.cards);
                        }
                        if (!stage.rewards.decks.empty()) {
                            if (!stage.rewards.cards.empty()) rewards += ";";
                            rewards += " decks " + joinIds(stage.rewards.decks);
                        }
                        uiStage.rewardsLabel = std::move(rewards);
                    }
                    progress.stages.push_back(std::move(uiStage));
                }
            }
            std::vector<const core::CardDefinition*> cards;
            cards.reserve(project.cards.size());
            for (const auto& card : project.cards)
                cards.push_back(&card);
            std::sort(cards.begin(), cards.end(),
                      [](const auto* a, const auto* b) { return a->id < b->id; });
            for (const core::CardDefinition* card : cards) {
                play::PlayUiCollectionEntry entry;
                entry.id = card->id;
                entry.name = card->name.empty() ? card->id : card->name;
                entry.unlocked = unlocks.isCardUnlocked(card->id);
                progress.collection.push_back(std::move(entry));
            }
            progress.notice = notice;
            uiState.progress = std::move(progress);
            play::initPlayUiState(uiState, project, *loaded.config);
        };
        const auto saveAutosave = [&]() -> bool {
            if (!playerStore.has_value() || state.matchOver) return false;
            auto save = captureMatchSave(state, kAutosaveSlot);
            if (!save.has_value()) {
                std::cerr << "error: cannot capture autosave: " << save.error().toJSON().dump()
                          << "\n";
                return false;
            }
            auto written = playerStore->saveMatch(*save);
            if (!written.has_value()) {
                std::cerr << "error: cannot write autosave: " << written.error().toJSON().dump()
                          << "\n";
                return false;
            }
            return true;
        };
        const auto advanceOpponentAi = [&]() -> bool {
            if (!state.active || state.matchOver) return true;
            const AiOpponentRun aiRun = runOpponentAi(state, uiState.settings.opponentAi);
            if (!aiRun.ok) {
                state.error = aiRun.error;
                uiState.progress.notice = "Opponent AI failed: " + aiRun.error;
                std::cerr << "error: opponent AI failed: " << aiRun.error << "\n";
                return false;
            }
            return true;
        };

        bool hasLastComposite = false;
        bool running = true;
        bool matchResultApplied = false;
        render2d::MobileLifecycle lifecycle;
        SDL_AddEventWatch(watchMobileLifecycle, &lifecycle);
        refreshProgress(initialNotice);

        const auto finishMatch = [&]() {
            const ProgressionUpdate update =
                applyMatchOutcome(profile, project, campaign, state.campaignStageId, state.duel);
            std::string notice;
            if (update.stageCompleted) {
                notice = "Stage completed: " + update.completedStageId;
                if (!update.unlockedCards.empty()) {
                    notice += " | cards: " + joinIds(update.unlockedCards);
                }
                if (!update.unlockedDecks.empty()) {
                    notice += " | decks: " + joinIds(update.unlockedDecks);
                }
            } else if (update.playerWon) {
                notice = "Victory";
            } else {
                notice = "Match finished";
            }
            syncProfileFromUi();
            const bool saved = saveProfileQuiet();
            if (!saved) {
                notice += " | progress not saved: autosave kept";
            } else if (playerStore.has_value()) {
                auto removed = playerStore->deleteMatch(kAutosaveSlot);
                if (!removed.has_value()) {
                    std::cerr << "error: cannot clear autosave: " << removed.error().toJSON().dump()
                              << "\n";
                    notice += " | autosave cleanup failed";
                }
            }
            refreshProgress(notice);
        };
        const auto finishTutorialMatch = [&]() {
            play::finishPlayUiTutorialPractice(uiState);
            syncProfileFromUi();
            const bool saved = saveProfileQuiet();
            std::string notice = "Tutorial complete";
            if (!saved) {
                notice += " | progress not saved";
            }
            refreshProgress(notice);
        };
        const auto afterAction = [&]() {
            if (state.matchOver) {
                if (!matchResultApplied) {
                    matchResultApplied = true;
                    if (uiState.tutorial.active) {
                        finishTutorialMatch();
                    } else {
                        finishMatch();
                    }
                }
            } else if (uiState.tutorial.active) {
                // Tutorial practice is never autosaved and does not change
                // match stats; onboarding completes when the match ends.
            } else {
                const bool saved = saveAutosave();
                uiState.progress.hasSave = saved && autosaveLoadable();
            }
        };
        const auto syncTutorialTurn = [&]() {
            if (!uiState.tutorial.active || state.matchOver) return;
            // Only a real human main phase (not a stack-response priority window)
            // finishes the opponent-turn coach step.
            if (state.duel.stack.empty() && state.duel.currentPlayer == kHumanSeat &&
                duel::actingPlayerIndex(state.duel) == kHumanSeat) {
                play::notePlayUiTutorialHumanTurn(uiState);
            }
        };

        // Starts a fresh match with the runtime UI deck selection (and an
        // optional campaign stage override); the player remains read-only over
        // project documents and every state change goes through beginMatch ->
        // duel::createDuel.
        const auto failMatchStart = [&](const std::string& message) {
            state.error = message;
            uiState.progress.notice = "Match start failed: " + message;
            std::cerr << "error: match start failed: " << state.error << "\n";
            return false;
        };
        const auto startSelectedMatch = [&](const std::string& stageId, bool tutorial) {
            duel::DuelConfig selected = play::applyPlayUiDecks(*loaded.config, project, uiState);
            if (!stageId.empty()) {
                if (campaign == nullptr) {
                    return failMatchStart("campaign is unavailable for this project");
                }
                const auto stageIt = std::find_if(
                    campaign->stages.begin(), campaign->stages.end(),
                    [&](const duel::CampaignStage& stage) { return stage.id == stageId; });
                if (stageIt == campaign->stages.end()) {
                    return failMatchStart("unknown campaign stage");
                }
                const std::size_t stageIndex =
                    static_cast<std::size_t>(std::distance(campaign->stages.begin(), stageIt));
                if (!isStageUnlocked(*campaign, profile, stageIndex)) {
                    return failMatchStart("campaign stage is locked");
                }
                if (selected.deckIds.size() > 0 && !stageIt->playerDeckId.empty()) {
                    selected.deckIds[0] = stageIt->playerDeckId;
                }
                if (selected.deckIds.size() > 1) {
                    selected.deckIds[1] = stageIt->opponentDeckId;
                }
            }
            if (selected.deckIds.empty() ||
                !isDeckPlayable(project, campaign, profile, selected.deckIds[0])) {
                return failMatchStart("selected player deck is locked or unavailable");
            }
            PlayerState previous = state;
            PlayerState fresh = state;
            if (!beginMatch(fresh, project, selected, fixedSeed)) {
                return failMatchStart("cannot create match");
            }
            fresh.campaignStageId = stageId;
            state = std::move(fresh);
            if (!advanceOpponentAi()) {
                const std::string message = state.error;
                state = std::move(previous);
                return failMatchStart(message);
            }
            if (tutorial) {
                play::beginPlayUiTutorialPractice(uiState);
            } else {
                play::exitPlayUiTutorialPractice(uiState);
                uiState.screen = play::PlayUiScreen::Playing;
            }
            picker.cancel();
            lastHits.clear();
            matchResultApplied = false;
            persistProfileIfChanged();
            if (tutorial) {
                if (state.matchOver) {
                    matchResultApplied = true;
                    finishTutorialMatch();
                    return true;
                }
                refreshProgress("");
                return true;
            }
            const bool saved = saveAutosave();
            refreshProgress(saved ? "" : "Autosave unavailable");
            return true;
        };

        const auto continueFromAutosave = [&]() {
            if (!playerStore.has_value()) {
                refreshProgress("Save unavailable");
                return false;
            }
            auto save = playerStore->loadMatch(kAutosaveSlot);
            if (!save.has_value()) {
                std::cerr << "error: cannot load autosave: " << save.error().toJSON().dump()
                          << "\n";
                refreshProgress("Load failed: " + save.error().code);
                return false;
            }
            if (!save->campaignStageId.empty()) {
                if (campaign == nullptr) {
                    refreshProgress("Load failed: campaign-unavailable");
                    return false;
                }
                const auto stageIt = std::find_if(campaign->stages.begin(), campaign->stages.end(),
                                                  [&](const duel::CampaignStage& stage) {
                                                      return stage.id == save->campaignStageId;
                                                  });
                if (stageIt == campaign->stages.end()) {
                    refreshProgress("Load failed: campaign-stage-unavailable");
                    return false;
                }
                const std::size_t stageIndex =
                    static_cast<std::size_t>(std::distance(campaign->stages.begin(), stageIt));
                if (!isStageUnlocked(*campaign, profile, stageIndex)) {
                    refreshProgress("Load failed: campaign-stage-locked");
                    return false;
                }
            }
            auto restored = restoreMatchSave(project, *save);
            if (!restored.has_value()) {
                std::cerr << "error: cannot restore autosave: " << restored.error().toJSON().dump()
                          << "\n";
                refreshProgress("Load failed: " + restored.error().code);
                return false;
            }
            state = std::move(*restored);
            if (!advanceOpponentAi()) {
                refreshProgress(uiState.progress.notice);
                return false;
            }
            play::exitPlayUiTutorialPractice(uiState);
            uiState.screen = play::PlayUiScreen::Playing;
            picker.cancel();
            lastHits.clear();
            matchResultApplied = false;
            refreshProgress({});
            // Handles both an AI-finished match (progression once) and the
            // normal non-terminal case (persist the AI-advanced state).
            afterAction();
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
                const bool tutorialWasCompleted = uiState.tutorial.completed;
                const play::PlayUiStep uiStep = play::routePlayUiControl(
                    state.project, uiState, routed.uiControl, routed.uiValue);
                if (uiStep.handled) {
                    picker.cancel();
                    switch (uiStep.effect) {
                        case play::PlayUiEffect::StartMatch:
                            startSelectedMatch({}, false);
                            break;
                        case play::PlayUiEffect::StartTutorialMatch:
                            startSelectedMatch({}, true);
                            break;
                        case play::PlayUiEffect::StartCampaignStage:
                            startSelectedMatch(uiStep.stageId, false);
                            break;
                        case play::PlayUiEffect::ContinueMatch:
                            continueFromAutosave();
                            break;
                        case play::PlayUiEffect::Quit:
                            running = false;
                            break;
                        case play::PlayUiEffect::None:
                            break;
                    }
                    const bool startedTutorial =
                        uiStep.effect == play::PlayUiEffect::StartTutorialMatch;
                    const bool profileSaved = persistProfileIfChanged();
                    if (!startedTutorial && !tutorialWasCompleted && uiState.tutorial.completed) {
                        refreshProgress(profileSaved ? "Tutorial complete"
                                                     : "Tutorial complete | progress not saved");
                    }
                }
            } else if (uiState.screen == play::PlayUiScreen::Playing) {
                // Human input is only accepted on the human seat; the AI
                // opponent auto-plays seat 1 after every state change.
                if (state.matchOver || duel::actingPlayerIndex(state.duel) != kHumanSeat) {
                    return;
                }
                if (routed.kind == play::PlaySceneHitKind::EndTurn) {
                    const auto type = state.duel.stack.empty() ? duel::DuelActionType::EndTurn
                                                               : duel::DuelActionType::PassPriority;
                    if (applyPlayerAction(state, duel::DuelAction{type, {}, 0})) {
                        picker.cancel();
                        if (uiState.tutorial.active && type == duel::DuelActionType::EndTurn) {
                            play::notePlayUiTutorialEndTurn(uiState);
                        }
                        if (!advanceOpponentAi()) {
                            refreshProgress(uiState.progress.notice);
                            return;
                        }
                        syncTutorialTurn();
                        afterAction();
                    }
                } else {
                    const play::PlayPickerStep step =
                        play::routePlaySceneHit(state.project, state.duel, picker, routed);
                    if (step.action.has_value() && applyPlayerAction(state, *step.action)) {
                        picker.cancel();
                        if (uiState.tutorial.active && !step.action->cardId.empty()) {
                            play::notePlayUiTutorialCardPlayed(uiState);
                        }
                        if (!advanceOpponentAi()) {
                            refreshProgress(uiState.progress.notice);
                            return;
                        }
                        syncTutorialTurn();
                        afterAction();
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
                            const bool tutorialActive =
                                uiState.screen == play::PlayUiScreen::Playing &&
                                uiState.tutorial.active;
                            startSelectedMatch(uiState.screen == play::PlayUiScreen::Playing
                                                   ? state.campaignStageId
                                                   : std::string{},
                                               tutorialActive);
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
            play::PlaySceneOptions frameSceneOptions = sceneOptions;
            frameSceneOptions.picker = picker;
            frameSceneOptions.ui = uiState;
            const play::PlaySceneResult scene =
                play::buildPlayScene(snapshot, content, textures, drawList, frameSceneOptions);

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
    return runRender2dWindowed(loaded, PlayerRunOptions{}, error);
}

std::optional<int> runRender2dWindowed(const LoadedProject& loaded, const PlayerRunOptions& options,
                                       std::string* error) {
    (void)loaded;
    (void)options;
    if (error != nullptr) {
        *error = "built without the optional SDL_GPU render2d backend";
    }
    return std::nullopt;
}

}  // namespace voyabon::player

#endif

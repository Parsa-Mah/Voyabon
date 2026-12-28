// voyabon-gui - headless render2d Play viewport tests (Phase 8a M8.3).
#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "play_view.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/play_scene.hpp"
#include "voyabon/render2d/null_device.hpp"

namespace {

namespace core = voyabon::core;
namespace duel = voyabon::duel;
namespace r2d = voyabon::render2d;
namespace play = voyabon::play;
namespace gui = voyabon::gui;

core::Project makeProject() {
    core::Project project;
    project.name = "PlayViewTest";
    project.version = "0.1.0";
    project.matchConfig = core::MatchConfig{2, 16};
    core::CardDefinition spark("spark", "Spark", 1,
                               {core::EffectRecord("damage", nlohmann::json{{"amount", 2}})});
    core::CardDefinition mend("mend", "Mend", 2,
                              {core::EffectRecord("heal", nlohmann::json{{"amount", 3}})});
    project.cards = {spark, mend};
    core::Deck deck("aggro");
    deck.cards = {core::Deck::Entry("spark", 1), core::Deck::Entry("mend", 1)};
    project.decks = {deck};
    return project;
}

duel::DuelConfig makeConfig() {
    duel::DuelConfig config;
    config.hp = 20;
    config.startingHand = 2;
    config.drawPerTurn = 1;
    config.startingMana = 1;
    config.manaPerTurn = 1;
    config.manaCap = 10;
    config.deckIds = {"aggro", "aggro"};
    return config;
}

}  // namespace

TEST(PlayView, ComputesPixelPerfectImageLayoutAndMapsClicks) {
    // 2x integer scale when two whole scene copies fit.
    const gui::PlayImageViewport doubled =
        gui::computePlayImageViewport(1300.0f, 760.0f, 640.0f, 360.0f);
    ASSERT_TRUE(doubled.valid());
    EXPECT_FLOAT_EQ(doubled.width, 1280.0f);
    EXPECT_FLOAT_EQ(doubled.height, 720.0f);

    // Falls back to 1x integer scaling when 2x does not fit.
    const gui::PlayImageViewport single =
        gui::computePlayImageViewport(1280.0f, 700.0f, 640.0f, 360.0f);
    ASSERT_TRUE(single.valid());
    EXPECT_FLOAT_EQ(single.width, 640.0f);
    EXPECT_FLOAT_EQ(single.height, 360.0f);

    // Below the virtual resolution uses a fractional contain fit.
    const gui::PlayImageViewport small =
        gui::computePlayImageViewport(320.0f, 180.0f, 640.0f, 360.0f);
    ASSERT_TRUE(small.valid());
    EXPECT_FLOAT_EQ(small.width, 320.0f);
    EXPECT_FLOAT_EQ(small.height, 180.0f);

    EXPECT_FALSE(gui::computePlayImageViewport(0.0f, 100.0f, 640.0f, 360.0f).valid());
    EXPECT_FALSE(gui::computePlayImageViewport(100.0f, 100.0f, 0.0f, 360.0f).valid());

    const auto center = gui::mapPlayImagePoint(doubled, {640.0f, 360.0f}, 640.0f, 360.0f);
    ASSERT_TRUE(center.has_value());
    EXPECT_FLOAT_EQ(center->x, 320.0f);
    EXPECT_FLOAT_EQ(center->y, 180.0f);
    EXPECT_FALSE(gui::mapPlayImagePoint(doubled, {-1.0f, 0.0f}, 640.0f, 360.0f).has_value());

    // Hit lookup is topmost-first (last drawn wins).
    play::PlaySceneHitTarget bottom;
    bottom.rect = {10.0f, 10.0f, 50.0f, 50.0f};
    bottom.kind = play::PlaySceneHitKind::Card;
    bottom.instanceId = 7;
    play::PlaySceneHitTarget top = bottom;
    top.kind = play::PlaySceneHitKind::EndTurn;
    top.instanceId = 0;
    const std::vector<play::PlaySceneHitTarget> hits{bottom, top};
    const auto* found = gui::playSceneHitAt(hits, {20.0f, 20.0f});
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->kind, play::PlaySceneHitKind::EndTurn);
    EXPECT_EQ(gui::playSceneHitAt(hits, {200.0f, 200.0f}), nullptr);
}

TEST(PlayView, RendersReadOnlySceneThroughGpuDeviceBoundary) {
    const core::Project project = makeProject();
    const duel::DuelConfig config = makeConfig();
    auto created = duel::createDuel(project, config, 91);
    ASSERT_TRUE(created.has_value());
    const duel::DuelState duelState = *created;
    const std::uint64_t before = duel::stateChecksum(duelState);

    r2d::NullDevice device;
    std::size_t texturesWithView = 0;
    {
        gui::PlayView view(device);
        play::PlaySceneContent content;
        content.project = &project;
        const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, duelState);

        const gui::PlayViewFrame first = view.render(snapshot, content);
        ASSERT_TRUE(first.ok) << first.error;
        EXPECT_EQ(first.width, 640u);
        EXPECT_EQ(first.height, 360u);
        EXPECT_TRUE(first.target.valid());
        EXPECT_EQ(first.textureId, 0u);  // NullDevice exposes no native texture id
        EXPECT_EQ(first.cardsDrawn, 2u);
        EXPECT_GT(first.textDraws, 10u);
        EXPECT_GT(first.drawCalls, 0u);
        EXPECT_EQ(first.hitTargets.size(), 3u);
        EXPECT_TRUE(device.valid());
        EXPECT_EQ(device.frameCount(), 1u);
        const std::uint64_t vertexHash = device.lastFrame().vertexHash;
        const std::uint64_t indexHash = device.lastFrame().indexHash;

        // Rendering twice is deterministic and does not mutate duel state.
        const gui::PlayViewFrame second = view.render(snapshot, content);
        ASSERT_TRUE(second.ok) << second.error;
        EXPECT_EQ(device.lastFrame().vertexHash, vertexHash);
        EXPECT_EQ(device.lastFrame().indexHash, indexHash);
        EXPECT_EQ(second.hitTargets.size(), first.hitTargets.size());
        EXPECT_EQ(duel::stateChecksum(duelState), before);
        EXPECT_EQ(device.frameCount(), 2u);
        texturesWithView = device.liveTextureCount();
        EXPECT_GE(texturesWithView, 1u);
    }
    // PlayView's destructor releases the offscreen target; the device survives.
    EXPECT_LT(device.liveTextureCount(), texturesWithView);
    EXPECT_TRUE(device.valid());
}

TEST(PlayView, RendersPickerOverlayDeterministicallyAndRoutesModeHits) {
    core::Project project = makeProject();
    project.cards[1].alternativeCost = nlohmann::json{{"type", "life"}, {"amount", 2}};
    duel::DuelConfig config = makeConfig();
    config.startingMana = 2;
    config.manaCap = 2;
    auto created = duel::createDuel(project, config, 5);
    ASSERT_TRUE(created.has_value()) << created.error().toJSON().dump();
    duel::DuelState duel = *created;
    const std::uint64_t before = duel::stateChecksum(duel);
    ASSERT_EQ(duel.players[0].hand.size(), 2u);
    std::uint32_t mendInstance = 0;
    for (const auto& instance : duel.players[0].hand) {
        if (instance.cardId == "mend") {
            mendInstance = instance.instanceId;
        }
    }
    ASSERT_NE(mendInstance, 0u);

    const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, duel);
    play::PlayPicker picker;
    play::PlayPickerStep step = play::clickPlayCard(project, duel, picker, mendInstance);
    ASSERT_TRUE(step.handled);
    ASSERT_EQ(picker.stage, play::PlayPickerStage::ChoosingMode);
    EXPECT_FALSE(step.action.has_value());

    r2d::NullDevice device;
    {
        gui::PlayView view(device);
        play::PlaySceneContent content;
        content.project = &project;
        play::PlaySceneOptions options;
        options.picker = picker;
        const gui::PlayViewFrame first = view.render(snapshot, content, options);
        ASSERT_TRUE(first.ok) << first.error;
        int modeHits = 0;
        bool sawAlt = false;
        bool sawCancel = false;
        const play::PlaySceneHitTarget* altHit = nullptr;
        for (const play::PlaySceneHitTarget& hit : first.hitTargets) {
            if (hit.kind == play::PlaySceneHitKind::PlayMode) {
                ++modeHits;
                if (hit.alternativeCost) {
                    sawAlt = true;
                    altHit = &hit;
                }
            } else if (hit.kind == play::PlaySceneHitKind::PlayCancel) {
                sawCancel = true;
            }
        }
        EXPECT_EQ(modeHits, 2);
        EXPECT_TRUE(sawAlt);
        EXPECT_TRUE(sawCancel);
        ASSERT_NE(altHit, nullptr);
        const std::uint64_t vertexHash = device.lastFrame().vertexHash;
        const std::uint64_t indexHash = device.lastFrame().indexHash;

        const gui::PlayViewFrame second = view.render(snapshot, content, options);
        ASSERT_TRUE(second.ok) << second.error;
        EXPECT_EQ(device.lastFrame().vertexHash, vertexHash);
        EXPECT_EQ(device.lastFrame().indexHash, indexHash);
        EXPECT_EQ(second.hitTargets.size(), first.hitTargets.size());
        EXPECT_EQ(duel::stateChecksum(duel), before);

        // Mend has no entity target: choosing the alternative mode resolves
        // immediately through the shared router.
        step = play::routePlaySceneHit(project, duel, picker, *altHit);
        EXPECT_TRUE(step.handled);
        ASSERT_TRUE(step.action.has_value());
        EXPECT_EQ(step.action->cardId, "mend");
        EXPECT_EQ(step.action->instanceId, mendInstance);
        EXPECT_TRUE(step.action->alternativeCost);
        EXPECT_FALSE(picker.active());
    }
    EXPECT_TRUE(device.valid());
}

TEST(PlayView, RendersRuntimeUiScreensDeterministically) {
    const core::Project project = makeProject();
    const duel::DuelConfig config = makeConfig();
    auto created = duel::createDuel(project, config, 17);
    ASSERT_TRUE(created.has_value()) << created.error().toJSON().dump();
    const std::uint64_t checksum = duel::stateChecksum(*created);

    r2d::NullDevice device;
    gui::PlayView view(device);
    play::PlaySceneContent content;
    content.project = &project;
    const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, *created);
    play::PlayUiState uiState;
    play::initPlayUiState(uiState, project, config);
    uiState.screen = play::PlayUiScreen::MainMenu;
    play::PlaySceneOptions options;
    options.ui = uiState;

    const gui::PlayViewFrame menuFirst = view.render(snapshot, content, options);
    ASSERT_TRUE(menuFirst.ok) << menuFirst.error;
    EXPECT_EQ(menuFirst.width, 640u);
    EXPECT_EQ(menuFirst.height, 360u);
    EXPECT_GT(menuFirst.textDraws, 0u);
    EXPECT_EQ(menuFirst.cardsDrawn, 0u);
    int mainMenuButtons = 0;
    for (const play::PlaySceneHitTarget& hit : menuFirst.hitTargets) {
        ASSERT_EQ(hit.kind, play::PlaySceneHitKind::RuntimeUi);
        switch (hit.uiControl) {
            case play::PlayUiControl::StartMatch:
            case play::PlayUiControl::OpenTutorial:
            case play::PlayUiControl::OpenDeckSelect:
            case play::PlayUiControl::OpenSettings:
            case play::PlayUiControl::Quit:
                ++mainMenuButtons;
                break;
            default:
                break;
        }
    }
    EXPECT_EQ(mainMenuButtons, 5);
    const std::uint64_t vertexHash = device.lastFrame().vertexHash;
    const std::uint64_t indexHash = device.lastFrame().indexHash;
    const gui::PlayViewFrame menuSecond = view.render(snapshot, content, options);
    ASSERT_TRUE(menuSecond.ok) << menuSecond.error;
    EXPECT_EQ(device.lastFrame().vertexHash, vertexHash);
    EXPECT_EQ(device.lastFrame().indexHash, indexHash);
    EXPECT_EQ(menuSecond.hitTargets.size(), menuFirst.hitTargets.size());
    EXPECT_EQ(duel::stateChecksum(*created), checksum);

    uiState.screen = play::PlayUiScreen::DeckSelect;
    options.ui = uiState;
    const gui::PlayViewFrame decks = view.render(snapshot, content, options);
    ASSERT_TRUE(decks.ok) << decks.error;
    bool sawDeckPlayer = false;
    bool sawDeckOpponent = false;
    bool sawBack = false;
    bool sawStart = false;
    for (const play::PlaySceneHitTarget& hit : decks.hitTargets) {
        ASSERT_EQ(hit.kind, play::PlaySceneHitKind::RuntimeUi);
        if (hit.uiControl == play::PlayUiControl::DeckPlayer && hit.uiValue == 0) {
            sawDeckPlayer = true;
        } else if (hit.uiControl == play::PlayUiControl::DeckOpponent && hit.uiValue == 0) {
            sawDeckOpponent = true;
        } else if (hit.uiControl == play::PlayUiControl::Back) {
            sawBack = true;
        } else if (hit.uiControl == play::PlayUiControl::StartMatch) {
            sawStart = true;
        }
    }
    EXPECT_TRUE(sawDeckPlayer);
    EXPECT_TRUE(sawDeckOpponent);
    EXPECT_TRUE(sawBack);
    EXPECT_TRUE(sawStart);
    // The single-deck project disables both pager buttons (no hits emitted).
    EXPECT_EQ(decks.hitTargets.size(), 4u);

    uiState.screen = play::PlayUiScreen::Settings;
    options.ui = uiState;
    const gui::PlayViewFrame settings = view.render(snapshot, content, options);
    ASSERT_TRUE(settings.ok) << settings.error;
    int qualityHits = 0;
    int hintHits = 0;
    int settingsBack = 0;
    for (const play::PlaySceneHitTarget& hit : settings.hitTargets) {
        ASSERT_EQ(hit.kind, play::PlaySceneHitKind::RuntimeUi);
        if (hit.uiControl == play::PlayUiControl::QualityOption) ++qualityHits;
        if (hit.uiControl == play::PlayUiControl::HintsOption) ++hintHits;
        if (hit.uiControl == play::PlayUiControl::Back) ++settingsBack;
    }
    EXPECT_EQ(qualityHits, 3);
    EXPECT_EQ(hintHits, 2);
    EXPECT_EQ(settingsBack, 1);

    // Quality tier setting flows into renderer lighting options.
    uiState.settings.qualityTier = r2d::QualityTier::High;
    options.ui = uiState;
    const gui::PlayViewFrame highSettings = view.render(snapshot, content, options);
    ASSERT_TRUE(highSettings.ok) << highSettings.error;
    EXPECT_EQ(device.lastFrame().scene.lighting.qualityTier, r2d::QualityTier::High);
    uiState.settings.qualityTier = r2d::QualityTier::Low;
    options.ui = uiState;
    const gui::PlayViewFrame lowSettings = view.render(snapshot, content, options);
    ASSERT_TRUE(lowSettings.ok) << lowSettings.error;
    EXPECT_EQ(device.lastFrame().scene.lighting.qualityTier, r2d::QualityTier::Low);

    // Tutorial screen renders through the same toolkit path; Start Practice
    // and the guided coach bar are exposed as runtime UI hits.
    uiState.screen = play::PlayUiScreen::Tutorial;
    options.ui = uiState;
    const gui::PlayViewFrame tutorial = view.render(snapshot, content, options);
    ASSERT_TRUE(tutorial.ok) << tutorial.error;
    EXPECT_EQ(tutorial.cardsDrawn, 0u);
    bool sawTutorialBack = false;
    bool sawTutorialNext = false;
    bool sawTutorialDone = false;
    bool sawTutorialStart = false;
    for (const play::PlaySceneHitTarget& hit : tutorial.hitTargets) {
        ASSERT_EQ(hit.kind, play::PlaySceneHitKind::RuntimeUi);
        if (hit.uiControl == play::PlayUiControl::Back) sawTutorialBack = true;
        if (hit.uiControl == play::PlayUiControl::TutorialNextPage) sawTutorialNext = true;
        if (hit.uiControl == play::PlayUiControl::FinishTutorial) sawTutorialDone = true;
        if (hit.uiControl == play::PlayUiControl::StartTutorialMatch) sawTutorialStart = true;
    }
    EXPECT_TRUE(sawTutorialBack);
    EXPECT_TRUE(sawTutorialNext);
    EXPECT_TRUE(sawTutorialDone);
    EXPECT_TRUE(sawTutorialStart);
    const std::uint64_t tutorialVertexHash = device.lastFrame().vertexHash;
    const std::uint64_t tutorialIndexHash = device.lastFrame().indexHash;
    const gui::PlayViewFrame tutorialAgain = view.render(snapshot, content, options);
    ASSERT_TRUE(tutorialAgain.ok) << tutorialAgain.error;
    EXPECT_EQ(device.lastFrame().vertexHash, tutorialVertexHash);
    EXPECT_EQ(device.lastFrame().indexHash, tutorialIndexHash);

    play::beginPlayUiTutorialPractice(uiState);
    options.ui = uiState;
    const gui::PlayViewFrame practice = view.render(snapshot, content, options);
    ASSERT_TRUE(practice.ok) << practice.error;
    bool sawTutorialExit = false;
    for (const play::PlaySceneHitTarget& hit : practice.hitTargets) {
        if (hit.kind == play::PlaySceneHitKind::RuntimeUi &&
            hit.uiControl == play::PlayUiControl::TutorialExit) {
            sawTutorialExit = true;
        }
    }
    EXPECT_TRUE(sawTutorialExit);
    EXPECT_EQ(duel::stateChecksum(*created), checksum);
}

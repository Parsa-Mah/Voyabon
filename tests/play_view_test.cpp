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
        EXPECT_EQ(first.hitTargets.size(), 2u);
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

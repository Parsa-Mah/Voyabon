// voyabon-play-scene - headless Play scene producer and card adapter tests
// (Phase 8a M8.2 Section E).
#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "stb_image_write.h"
#include "voyabon/api.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/gui/card_composer.hpp"
#include "voyabon/play_scene.hpp"
#include "voyabon/render2d/batcher.hpp"
#include "voyabon/render2d/font.hpp"
#include "voyabon/render2d/null_device.hpp"
#include "voyabon/render2d/renderer.hpp"

namespace {

namespace fs = std::filesystem;
namespace core = voyabon::core;
namespace duel = voyabon::duel;
namespace r2d = voyabon::render2d;
namespace play = voyabon::play;
namespace gui = voyabon::gui;
namespace api = voyabon::api;

int testCounter = 0;

fs::path makeTempDir(const std::string& tag) {
    const fs::path root = fs::temp_directory_path() /
                          ("voyabon-play-scene-test-" + std::to_string(++testCounter) + "-" + tag);
    std::error_code error;
    fs::remove_all(root, error);
    fs::create_directories(root, error);
    return root;
}

bool writePng(const fs::path& path, int width, int height, std::uint8_t seed) {
    fs::create_directories(path.parent_path());
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4, 0);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t index = (static_cast<std::size_t>(y) * width + x) * 4;
            pixels[index + 0] = static_cast<unsigned char>(seed + x * 8);
            pixels[index + 1] = static_cast<unsigned char>(seed + y * 8);
            pixels[index + 2] = 0x60;
            pixels[index + 3] = 0xFF;
        }
    }
    return stbi_write_png(path.string().c_str(), width, height, 4, pixels.data(), width * 4) != 0;
}

core::Project makeProject(std::uint64_t maxTicks = 16) {
    core::Project project;
    project.name = "PlaySceneTest";
    project.version = "0.1.0";
    project.matchConfig = core::MatchConfig{2, maxTicks};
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

std::vector<const r2d::SpriteDraw*> spritesIn(const r2d::DrawList& list) {
    std::vector<const r2d::SpriteDraw*> sprites;
    for (const auto& item : list.items()) {
        if (const auto* sprite = std::get_if<r2d::SpriteDraw>(&item.draw)) {
            sprites.push_back(sprite);
        }
    }
    return sprites;
}

std::vector<const r2d::QuadDraw*> quadsIn(const r2d::DrawList& list) {
    std::vector<const r2d::QuadDraw*> quads;
    for (const auto& item : list.items()) {
        if (const auto* quad = std::get_if<r2d::QuadDraw>(&item.draw)) {
            quads.push_back(quad);
        }
    }
    return quads;
}

std::vector<const r2d::TextDraw*> textsIn(const r2d::DrawList& list) {
    std::vector<const r2d::TextDraw*> texts;
    for (const auto& item : list.items()) {
        if (const auto* text = std::get_if<r2d::TextDraw>(&item.draw)) {
            texts.push_back(text);
        }
    }
    return texts;
}

std::uint64_t batchHash(const r2d::DrawList& list) {
    r2d::QuadBatcher batcher;
    batcher.build(list, list.camera());
    return r2d::hashVertexData(batcher.data().vertices) ^
           (r2d::hashIndexData(batcher.data().indices) << 1U);
}

}  // namespace

TEST(PlaySceneImageCache, LoadsCachesAndClearsPng) {
    const fs::path root = makeTempDir("cache");
    const fs::path image = root / "art.png";
    ASSERT_TRUE(writePng(image, 7, 3, 1));

    r2d::NullDevice device;
    {
        play::ImageTextureCache cache(device);
        const play::ImageTexture* first = cache.load(image);
        ASSERT_NE(first, nullptr) << cache.lastError();
        const r2d::TextureHandle firstHandle = first->handle;
        EXPECT_TRUE(first->valid());
        EXPECT_EQ(first->width, 7u);
        EXPECT_EQ(first->height, 3u);
        EXPECT_TRUE(cache.lastError().empty());
        const r2d::NullTextureInfo* info = device.textureInfo(first->handle);
        ASSERT_NE(info, nullptr);
        EXPECT_EQ(info->desc.width, 7u);
        EXPECT_EQ(info->desc.height, 3u);
        EXPECT_EQ(info->desc.usage, r2d::TextureUsage::Sampled);
        EXPECT_TRUE(info->alive);

        const play::ImageTexture* again = cache.load(image);
        EXPECT_EQ(again, first);
        EXPECT_EQ(device.liveTextureCount(), 1u);

        EXPECT_EQ(cache.load(root / "missing.png"), nullptr);
        EXPECT_FALSE(cache.lastError().empty());
        EXPECT_TRUE(device.valid());

        // Rewriting the file with a new mtime invalidates and destroys the old handle.
        ASSERT_TRUE(writePng(image, 4, 4, 9));
        std::error_code timeError;
        const auto future = fs::last_write_time(image, timeError) + std::chrono::seconds(2);
        ASSERT_FALSE(timeError);
        fs::last_write_time(image, future, timeError);
        ASSERT_FALSE(timeError);
        const play::ImageTexture* changed = cache.load(image);
        ASSERT_NE(changed, nullptr);
        // Reloading the same path invalidates the old entry pointer, so compare
        // against the copied handle rather than dereferencing `first`.
        EXPECT_NE(changed->handle.id, firstHandle.id);
        EXPECT_EQ(changed->width, 4u);
        EXPECT_EQ(changed->height, 4u);
        EXPECT_EQ(device.liveTextureCount(), 1u);

        cache.clear();
        EXPECT_EQ(device.liveTextureCount(), 0u);
        const play::ImageTexture* reloaded = cache.load(image);
        ASSERT_NE(reloaded, nullptr);
        EXPECT_EQ(device.liveTextureCount(), 1u);
    }
    EXPECT_EQ(device.liveTextureCount(), 0u);
    EXPECT_TRUE(device.valid());
    fs::remove_all(root);
}

TEST(CardPlanDrawList, RendersImagesNineSliceAndPlaceholders) {
    const fs::path root = makeTempDir("card-image");
    const fs::path texturePath = root / "frame.png";
    ASSERT_TRUE(writePng(texturePath, 12, 6, 3));

    r2d::NullDevice device;
    play::ImageTextureCache cache(device);

    gui::CardRenderPlan plan;
    plan.width = 200;
    plan.height = 100;
    plan.background = gui::Rgba{10, 20, 30, 255};

    gui::CardPrimitive nine;
    nine.kind = gui::CardPrimitiveKind::Image;
    nine.x = 10;
    nine.y = 10;
    nine.width = 180;
    nine.height = 80;
    nine.assetId = "frame";
    nine.assetPath = texturePath.string();
    nine.nineSlice.left = 2;
    nine.nineSlice.right = 2;
    nine.nineSlice.top = 2;
    nine.nineSlice.bottom = 2;
    plan.primitives.push_back(nine);

    r2d::DrawList list;
    const gui::CardRenderPlan emptyPlan;
    const play::CardPlanDrawResult invalid =
        play::appendCardPlan(list, emptyPlan, {0, 0, 10, 10}, cache);
    EXPECT_FALSE(invalid.diagnostics.empty());
    EXPECT_TRUE(list.empty());

    const play::CardPlanDrawResult result =
        play::appendCardPlan(list, plan, {0.0f, 0.0f, 400.0f, 200.0f}, cache);
    EXPECT_TRUE(result.diagnostics.empty());
    EXPECT_EQ(result.sprites, 9u);
    EXPECT_EQ(result.quads, 5u);
    EXPECT_EQ(spritesIn(list).size(), 9u);
    EXPECT_EQ(quadsIn(list).size(), 5u);

    const std::vector<const r2d::SpriteDraw*> sprites = spritesIn(list);
    const play::ImageTexture* cached = cache.load(texturePath);
    ASSERT_NE(cached, nullptr);
    bool foundTopLeft = false;
    bool foundCenter = false;
    bool foundBottomRight = false;
    for (const r2d::SpriteDraw* sprite : sprites) {
        EXPECT_EQ(sprite->texture, cached->handle);
        EXPECT_FLOAT_EQ(sprite->origin.x, 0.0f);
        EXPECT_FLOAT_EQ(sprite->origin.y, 0.0f);
        EXPECT_FLOAT_EQ(sprite->textureSize.x, 12.0f);
        EXPECT_FLOAT_EQ(sprite->textureSize.y, 6.0f);
        if (sprite->source.x == 0.0f && sprite->source.y == 0.0f) {
            foundTopLeft = true;
            EXPECT_FLOAT_EQ(sprite->source.width, 2.0f);
            EXPECT_FLOAT_EQ(sprite->source.height, 2.0f);
            EXPECT_FLOAT_EQ(sprite->destination.x, 20.0f);
            EXPECT_FLOAT_EQ(sprite->destination.y, 20.0f);
            EXPECT_FLOAT_EQ(sprite->destination.width, 4.0f);
            EXPECT_FLOAT_EQ(sprite->destination.height, 4.0f);
        }
        if (sprite->source.x == 2.0f && sprite->source.y == 2.0f) {
            foundCenter = true;
            EXPECT_FLOAT_EQ(sprite->source.width, 8.0f);
            EXPECT_FLOAT_EQ(sprite->source.height, 2.0f);
            EXPECT_FLOAT_EQ(sprite->destination.x, 24.0f);
            EXPECT_FLOAT_EQ(sprite->destination.y, 24.0f);
            EXPECT_FLOAT_EQ(sprite->destination.width, 352.0f);
            EXPECT_FLOAT_EQ(sprite->destination.height, 152.0f);
        }
        if (sprite->source.x == 10.0f && sprite->source.y == 4.0f) {
            foundBottomRight = true;
            EXPECT_FLOAT_EQ(sprite->destination.right(), 380.0f);
            EXPECT_FLOAT_EQ(sprite->destination.bottom(), 180.0f);
        }
    }
    EXPECT_TRUE(foundTopLeft);
    EXPECT_TRUE(foundCenter);
    EXPECT_TRUE(foundBottomRight);

    gui::CardRenderPlan fitPlan;
    fitPlan.width = 100;
    fitPlan.height = 100;
    gui::CardPrimitive cover;
    cover.kind = gui::CardPrimitiveKind::Image;
    cover.x = 0;
    cover.y = 0;
    cover.width = 100;
    cover.height = 100;
    cover.assetId = "cover";
    cover.assetPath = texturePath.string();
    cover.fit = "cover";
    fitPlan.primitives.push_back(cover);
    gui::CardPrimitive contain = cover;
    contain.assetId = "contain";
    contain.fit = "contain";
    contain.x = 0;
    contain.y = 0;
    fitPlan.primitives.push_back(contain);

    r2d::DrawList fitList;
    const play::CardPlanDrawResult fitResult =
        play::appendCardPlan(fitList, fitPlan, {0.0f, 0.0f, 100.0f, 100.0f}, cache);
    ASSERT_TRUE(fitResult.diagnostics.empty());
    const std::vector<const r2d::SpriteDraw*> fitSprites = spritesIn(fitList);
    ASSERT_EQ(fitSprites.size(), 2u);
    // Cover crops the 2:1 texture to the square destination.
    EXPECT_FLOAT_EQ(fitSprites[0]->source.width, 6.0f);
    EXPECT_FLOAT_EQ(fitSprites[0]->source.x, 3.0f);
    EXPECT_FLOAT_EQ(fitSprites[0]->source.height, 6.0f);
    EXPECT_FLOAT_EQ(fitSprites[0]->destination.width, 100.0f);
    EXPECT_FLOAT_EQ(fitSprites[0]->destination.height, 100.0f);
    // Contain letterboxes the full source into the 100x100 rectangle.
    EXPECT_FLOAT_EQ(fitSprites[1]->source.width, 12.0f);
    EXPECT_FLOAT_EQ(fitSprites[1]->source.height, 6.0f);
    EXPECT_FLOAT_EQ(fitSprites[1]->destination.y, 25.0f);
    EXPECT_FLOAT_EQ(fitSprites[1]->destination.height, 50.0f);

    gui::CardRenderPlan missingPlan;
    missingPlan.width = 50;
    missingPlan.height = 50;
    gui::CardPrimitive missing;
    missing.kind = gui::CardPrimitiveKind::Image;
    missing.x = 0;
    missing.y = 0;
    missing.width = 50;
    missing.height = 50;
    missing.assetId = "missing";
    missing.assetPath = (root / "missing.png").string();
    missingPlan.primitives.push_back(missing);
    r2d::DrawList missingList;
    const play::CardPlanDrawResult missingResult =
        play::appendCardPlan(missingList, missingPlan, {0.0f, 0.0f, 50.0f, 50.0f}, cache);
    EXPECT_EQ(missingResult.sprites, 0u);
    ASSERT_FALSE(missingResult.diagnostics.empty());
    EXPECT_NE(missingResult.diagnostics[0].find("missing-texture"), std::string::npos);
    EXPECT_NE(missingResult.diagnostics[0].find("missing.png"), std::string::npos);
    EXPECT_GT(missingResult.quads, 0u);

    fs::remove_all(root);
}

TEST(CardPlanDrawList, WrapsAlignsAndTruncatesText) {
    r2d::NullDevice device;
    play::ImageTextureCache cache(device);

    gui::CardRenderPlan plan;
    plan.width = 200;
    plan.height = 100;
    gui::CardPrimitive text;
    text.kind = gui::CardPrimitiveKind::Text;
    text.x = 10;
    text.y = 10;
    text.width = 60;
    text.height = 40;
    text.fontSize = 16;
    text.color = gui::Rgba{255, 0, 0, 255};
    text.align = "center";
    text.maxLines = 2;
    text.text = "hello world again";
    plan.primitives.push_back(text);

    r2d::DrawList list;
    const play::CardPlanDrawResult result =
        play::appendCardPlan(list, plan, {0.0f, 0.0f, 200.0f, 100.0f}, cache);
    EXPECT_TRUE(result.diagnostics.empty());
    EXPECT_EQ(result.textDraws, 2u);
    const std::vector<const r2d::TextDraw*> texts = textsIn(list);
    ASSERT_EQ(texts.size(), 2u);
    EXPECT_EQ(texts[0]->text, "hello");
    EXPECT_EQ(texts[1]->text, "world");
    EXPECT_EQ(texts[0]->font, r2d::kEmbeddedPixelFont);
    EXPECT_FLOAT_EQ(texts[0]->scale, 2.0f);
    EXPECT_FLOAT_EQ(texts[0]->position.x, 10.0f);
    EXPECT_FLOAT_EQ(texts[0]->position.y, 10.0f);
    EXPECT_FLOAT_EQ(texts[1]->position.x, 10.0f);
    EXPECT_FLOAT_EQ(texts[1]->position.y, 26.0f);
    EXPECT_EQ(texts[0]->color.r, 255u);
    EXPECT_EQ(texts[0]->color.g, 0u);
    EXPECT_EQ(texts[0]->color.a, 255u);

    gui::CardRenderPlan rightPlan;
    rightPlan.width = 200;
    rightPlan.height = 100;
    gui::CardPrimitive right = text;
    right.x = 20;
    right.y = 5;
    right.width = 80;
    right.height = 20;
    right.maxLines = 1;
    right.lineSpacing = 4;
    right.align = "right";
    right.text = "ab";
    right.fontSize = 8;
    rightPlan.primitives.push_back(right);
    r2d::DrawList rightList;
    const play::CardPlanDrawResult rightResult =
        play::appendCardPlan(rightList, rightPlan, {0.0f, 0.0f, 200.0f, 100.0f}, cache);
    ASSERT_EQ(rightResult.textDraws, 1u);
    const std::vector<const r2d::TextDraw*> rightTexts = textsIn(rightList);
    ASSERT_EQ(rightTexts.size(), 1u);
    // local scale 1.0; advance 6 per char => width 12; right-aligned at 20+80-12.
    EXPECT_FLOAT_EQ(rightTexts[0]->scale, 1.0f);
    EXPECT_FLOAT_EQ(rightTexts[0]->position.x, 88.0f);
    EXPECT_FLOAT_EQ(rightTexts[0]->position.y, 5.0f);

    // Square centered cost badge centers its single line vertically.
    gui::CardRenderPlan centerPlan;
    centerPlan.width = 100;
    centerPlan.height = 100;
    gui::CardPrimitive badge = text;
    badge.x = 40;
    badge.y = 40;
    badge.width = 20;
    badge.height = 20;
    badge.fontSize = 8;
    badge.maxLines = 1;
    badge.text = "7";
    centerPlan.primitives.push_back(badge);
    r2d::DrawList centerList;
    const play::CardPlanDrawResult centerResult =
        play::appendCardPlan(centerList, centerPlan, {0.0f, 0.0f, 100.0f, 100.0f}, cache);
    ASSERT_EQ(centerResult.textDraws, 1u);
    const std::vector<const r2d::TextDraw*> centerTexts = textsIn(centerList);
    ASSERT_EQ(centerTexts.size(), 1u);
    EXPECT_FLOAT_EQ(centerTexts[0]->position.y, 46.0f);
    EXPECT_FLOAT_EQ(centerTexts[0]->position.x, 47.0f);
}

TEST(PlaySceneSnapshot, CapturesReadOnlyDuelState) {
    core::Project project = makeProject();
    duel::DuelConfig config = makeConfig();
    auto created = duel::createDuel(project, config, 12345);
    ASSERT_TRUE(created.has_value()) << created.error().toJSON().dump();
    const duel::DuelState duel = *created;
    const std::uint64_t before = duel::stateChecksum(duel);

    const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, duel);
    EXPECT_EQ(duel::stateChecksum(duel), before);
    EXPECT_EQ(snapshot.projectName, "PlaySceneTest");
    EXPECT_EQ(snapshot.projectVersion, "0.1.0");
    EXPECT_EQ(snapshot.tick, 0u);
    EXPECT_EQ(snapshot.currentPlayer, 0);
    EXPECT_FALSE(snapshot.matchOver);
    EXPECT_TRUE(snapshot.outcome.empty());
    ASSERT_EQ(snapshot.players.size(), 2u);
    EXPECT_EQ(snapshot.players[0].id, "player-1");
    EXPECT_EQ(snapshot.players[0].hp, 20);
    EXPECT_EQ(snapshot.players[0].maxHp, 20);
    EXPECT_EQ(snapshot.players[0].mana, 1u);
    EXPECT_EQ(snapshot.players[0].maxMana, 1u);
    EXPECT_EQ(snapshot.players[0].deckSize, 0u);
    ASSERT_EQ(snapshot.players[0].hand.size(), 2u);
    ASSERT_EQ(snapshot.players[1].hand.size(), 2u);
    int playableCurrent = 0;
    for (const play::PlaySceneCard& card : snapshot.players[0].hand) {
        if (card.playable) {
            ++playableCurrent;
        }
    }
    EXPECT_EQ(playableCurrent, 1);  // Spark (cost 1) is playable; Mend (cost 2) is not.
    for (const play::PlaySceneCard& card : snapshot.players[1].hand) {
        EXPECT_FALSE(card.playable);
    }
    const std::vector<duel::DuelAction> legal = duel::getLegalActions(duel, project);
    int legalPlays = 0;
    for (const auto& action : legal) {
        if (action.type == duel::DuelActionType::PlayCard) {
            ++legalPlays;
        }
    }
    EXPECT_EQ(playableCurrent, legalPlays);

    duel::DuelState won = duel;
    won.winner = 1;
    const play::PlaySceneSnapshot wonSnapshot = play::capturePlayScene(project, won);
    EXPECT_TRUE(wonSnapshot.matchOver);
    EXPECT_EQ(wonSnapshot.outcome, "player-2 wins");
    for (const auto& player : wonSnapshot.players) {
        for (const auto& card : player.hand) {
            EXPECT_FALSE(card.playable);
        }
    }

    duel::DuelState timedOut = duel;
    timedOut.tickCount = project.matchConfig.maxTicks;
    const play::PlaySceneSnapshot timeoutSnapshot = play::capturePlayScene(project, timedOut);
    EXPECT_TRUE(timeoutSnapshot.matchOver);
    EXPECT_EQ(timeoutSnapshot.outcome, "max_ticks");

    duel::DuelState empty = duel;
    for (auto& player : empty.players) {
        player.hand.clear();
        player.deck.clear();
    }
    const play::PlaySceneSnapshot emptySnapshot = play::capturePlayScene(project, empty);
    EXPECT_TRUE(emptySnapshot.matchOver);
    EXPECT_EQ(emptySnapshot.outcome, "stalemate");

    // A board entity with a turn_start trigger keeps an otherwise empty match
    // alive; it must not be reported as a stalemate.
    core::CardDefinition sentinel(
        "sentinel", "Sentinel", 1,
        {core::EffectRecord(
            "trigger",
            nlohmann::json{
                {"when", "turn_start"},
                {"effects",
                 nlohmann::json::array(
                     {core::EffectRecord("damage", nlohmann::json{{"amount", 1}}).toJSON()})}})});
    sentinel.kind = "entity";
    sentinel.health = 2;
    core::Project triggerProject = project;
    triggerProject.cards.push_back(sentinel);
    duel::DuelState withTrigger = empty;
    withTrigger.players[0].board = {{301, "sentinel", 2}};
    const play::PlaySceneSnapshot triggerSnapshot =
        play::capturePlayScene(triggerProject, withTrigger);
    EXPECT_FALSE(triggerSnapshot.matchOver);
    EXPECT_TRUE(triggerSnapshot.outcome.empty());
}

TEST(PlaySceneSnapshot, MultiTargetEntityCardOffersExplicitPickerTargets) {
    core::Project project = makeProject(16);
    core::CardDefinition golem("golem", "Golem", 0);
    golem.kind = "entity";
    golem.health = 2;
    core::CardDefinition lash(
        "lash", "Lash", 0,
        {core::EffectRecord("damage", nlohmann::json{{"amount", 5}, {"target", "enemy_entity"}})});
    project.cards.push_back(golem);
    project.cards.push_back(lash);
    project.decks = {core::Deck("deck", {{"lash", 1}})};
    duel::DuelConfig config = makeConfig();
    config.startingMana = 0;
    config.manaPerTurn = 0;
    config.manaCap = 1;
    config.startingHand = 1;
    config.drawPerTurn = 0;
    config.deckIds = {"deck", "deck"};
    auto created = duel::createDuel(project, config);
    ASSERT_TRUE(created.has_value());
    duel::DuelState state = *created;
    state.players[0].hand = {{101, "lash"}};
    state.players[1].board = {{201, "golem", 2}, {202, "golem", 2}};

    const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, state);
    EXPECT_FALSE(snapshot.matchOver);
    ASSERT_EQ(snapshot.players[0].hand.size(), 1u);
    EXPECT_TRUE(snapshot.players[0].hand[0].playable);
    EXPECT_EQ(snapshot.players[1].boardSize, 2u);

    r2d::NullDevice device;
    play::ImageTextureCache cache(device);
    r2d::DrawList list;
    play::PlaySceneContent content;
    content.project = &project;
    const play::PlaySceneResult result = play::buildPlayScene(snapshot, content, cache, list);
    bool sawCardHit = false;
    for (const play::PlaySceneHitTarget& hit : result.hitTargets) {
        if (hit.kind == play::PlaySceneHitKind::Card && hit.instanceId == 101u) sawCardHit = true;
    }
    EXPECT_TRUE(sawCardHit);

    const auto actions = duel::getLegalActions(state, project);
    std::vector<std::uint32_t> targets;
    for (const auto& action : actions) {
        if (action.type == duel::DuelActionType::PlayCard) {
            targets.push_back(action.targetInstanceId);
        }
    }
    ASSERT_EQ(targets.size(), 2u);
    EXPECT_EQ(targets[0], 201u);
    EXPECT_EQ(targets[1], 202u);

    // This Lash has a single cost mode and two legal entity targets: clicking
    // it opens ChoosingTarget directly (skipping the mode picker), and all
    // targets are visible so hidden-target paging is a no-op.
    play::PlayPicker picker;
    play::PlayPickerStep step = play::clickPlayCard(project, state, picker, 101u);
    EXPECT_TRUE(step.handled);
    EXPECT_FALSE(step.action.has_value());
    EXPECT_EQ(picker.stage, play::PlayPickerStage::ChoosingTarget);
    EXPECT_FALSE(picker.alternativeCost);
    EXPECT_FALSE(play::scrollPlayTargets(project, state, picker, 1));

    // Choosing the second target returns its exact PlayCard action; applying it
    // through the rules API destroys target #202.
    step = play::choosePlayTarget(project, state, picker, 202u);
    EXPECT_TRUE(step.handled);
    ASSERT_TRUE(step.action.has_value());
    EXPECT_EQ(step.action->targetInstanceId, 202u);
    EXPECT_FALSE(picker.active());
    auto after = duel::applyAction(state, *step.action, project);
    ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
    ASSERT_EQ(after->players[1].board.size(), 1u);
    EXPECT_EQ(after->players[1].graveyard.size(), 1u);
    EXPECT_EQ(after->players[1].graveyard[0].instanceId, 202u);
}

TEST(PlaySceneBuilder, BuildsFallbackTableSceneAndRoutesHits) {
    core::Project project = makeProject(2);
    duel::DuelConfig config = makeConfig();
    auto created = duel::createDuel(project, config, 77);
    ASSERT_TRUE(created.has_value());
    duel::DuelState duel = *created;
    const std::uint64_t before = duel::stateChecksum(duel);

    r2d::NullDevice device;
    play::ImageTextureCache cache(device);
    r2d::DrawList list;
    play::PlaySceneContent content;
    content.project = &project;

    const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, duel);
    const play::PlaySceneResult result = play::buildPlayScene(snapshot, content, cache, list);
    EXPECT_EQ(duel::stateChecksum(duel), before);
    EXPECT_TRUE(result.diagnostics.empty());
    EXPECT_EQ(result.cardsDrawn, 2u);
    EXPECT_EQ(result.sprites, 0u);
    EXPECT_GT(result.textDraws, 10u);
    const r2d::Camera2D& camera = list.camera();
    EXPECT_FLOAT_EQ(camera.viewport.x, 640.0f);
    EXPECT_FLOAT_EQ(camera.viewport.y, 360.0f);
    EXPECT_FLOAT_EQ(camera.position.x, 320.0f);
    EXPECT_FLOAT_EQ(camera.position.y, 180.0f);
    EXPECT_TRUE(camera.pixelPerfect);
    EXPECT_FALSE(list.empty());

    // One playable Spark card + End Turn.
    ASSERT_EQ(result.hitTargets.size(), 2u);
    bool foundCardHit = false;
    bool foundEndTurn = false;
    for (const play::PlaySceneHitTarget& hit : result.hitTargets) {
        EXPECT_TRUE(hit.rect.valid());
        if (hit.kind == play::PlaySceneHitKind::Card) {
            foundCardHit = true;
            EXPECT_EQ(hit.instanceId, snapshot.players[0].hand[0].instanceId);
        } else if (hit.kind == play::PlaySceneHitKind::EndTurn) {
            foundEndTurn = true;
        }
    }
    EXPECT_TRUE(foundCardHit);
    EXPECT_TRUE(foundEndTurn);

    // Deterministic vertex/index stream across rebuilds.
    r2d::DrawList secondList;
    const play::PlaySceneResult second = play::buildPlayScene(snapshot, content, cache, secondList);
    EXPECT_EQ(batchHash(list), batchHash(secondList));
    EXPECT_EQ(second.hitTargets.size(), result.hitTargets.size());

    // Render through Renderer2D + NullDevice (integer scale 2 at 1280x720).
    {
        r2d::Renderer2D renderer(device);
        const r2d::RenderStats stats =
            renderer.render(list, list.camera(), r2d::FrameDesc{1280, 720, r2d::kNoTexture});
        EXPECT_TRUE(device.valid());
        EXPECT_TRUE(device.lastFrame().hasScenePass);
        EXPECT_TRUE(device.lastFrame().hasCompositePass);
        EXPECT_TRUE(stats.composite.valid());
        EXPECT_TRUE(stats.composite.integerScale);
        EXPECT_FLOAT_EQ(stats.composite.scale, 2.0f);
        EXPECT_EQ(stats.composite.outputWidth, 1280u);
        EXPECT_EQ(stats.composite.outputHeight, 720u);
        EXPECT_GT(stats.drawCalls, 0u);
    }

    // End Turn goes through the rules API, then the scene shows player 2's turn.
    auto next =
        duel::applyAction(duel, duel::DuelAction{duel::DuelActionType::EndTurn, {}, 0}, project);
    ASSERT_TRUE(next.has_value());
    duel = *next;
    const play::PlaySceneSnapshot afterEnd = play::capturePlayScene(project, duel);
    EXPECT_EQ(afterEnd.tick, 1u);
    EXPECT_EQ(afterEnd.currentPlayer, 1);
    r2d::DrawList afterList;
    const play::PlaySceneResult after = play::buildPlayScene(afterEnd, content, cache, afterList);
    EXPECT_EQ(after.cardsDrawn, 2u);
    EXPECT_FALSE(after.hitTargets.empty());

    // Match end by tick cap: no hit targets and a result line replaces the turn line.
    next = duel::applyAction(duel, duel::DuelAction{duel::DuelActionType::EndTurn, {}, 0}, project);
    ASSERT_TRUE(next.has_value());
    duel = *next;
    const play::PlaySceneSnapshot finished = play::capturePlayScene(project, duel);
    ASSERT_TRUE(finished.matchOver);
    EXPECT_EQ(finished.outcome, "max_ticks");
    r2d::DrawList overList;
    const play::PlaySceneResult over = play::buildPlayScene(finished, content, cache, overList);
    EXPECT_TRUE(over.hitTargets.empty());
    EXPECT_FALSE(overList.empty());

    // Scaling to a larger virtual target keeps hit targets inside that target.
    r2d::DrawList bigList;
    play::PlaySceneOptions bigOptions;
    bigOptions.virtualWidth = 1280;
    bigOptions.virtualHeight = 720;
    const play::PlaySceneResult big =
        play::buildPlayScene(snapshot, content, cache, bigList, bigOptions);
    EXPECT_FLOAT_EQ(bigList.camera().viewport.x, 1280.0f);
    ASSERT_EQ(big.hitTargets.size(), 2u);
    for (const play::PlaySceneHitTarget& hit : big.hitTargets) {
        EXPECT_GE(hit.rect.x, 0.0f);
        EXPECT_GE(hit.rect.y, 0.0f);
        EXPECT_LE(hit.rect.right(), 1280.0f);
        EXPECT_LE(hit.rect.bottom(), 720.0f);
    }

    play::PlaySceneOptions invalid;
    invalid.virtualWidth = 0;
    r2d::DrawList invalidList;
    const play::PlaySceneResult invalidResult =
        play::buildPlayScene(snapshot, content, cache, invalidList, invalid);
    EXPECT_FALSE(invalidResult.diagnostics.empty());
    EXPECT_TRUE(invalidList.empty());
}

TEST(PlaySceneSnapshot, ResponseWindowShowsPriorityHandAndPassAction) {
    core::Project project;
    project.name = "PlaySceneInteraction";
    project.version = "0.1.0";
    project.matchConfig = core::MatchConfig{2, 32};
    core::CardDefinition bolt("bolt", "Bolt", 0,
                              {core::EffectRecord("damage", nlohmann::json{{"amount", 2}})});
    core::CardDefinition ward("ward", "Ward", 0,
                              {core::EffectRecord("heal", nlohmann::json{{"amount", 3}})});
    ward.timing = "instant";
    project.cards = {bolt, ward};
    project.decks = {core::Deck("deck-a", {{"bolt", 4}}), core::Deck("deck-b", {{"ward", 4}})};
    duel::DuelConfig config;
    config.hp = 10;
    config.startingHand = 1;
    config.drawPerTurn = 0;
    config.startingMana = 0;
    config.manaPerTurn = 0;
    config.manaCap = 1;
    config.deckIds = {"deck-a", "deck-b"};

    auto created = duel::createDuel(project, config, 17);
    ASSERT_TRUE(created.has_value()) << created.error().toJSON().dump();
    const duel::DuelState initial = *created;

    r2d::NullDevice device;
    play::ImageTextureCache cache(device);
    play::PlaySceneContent content;
    content.project = &project;

    const play::PlaySceneSnapshot mainSnapshot = play::capturePlayScene(project, initial);
    EXPECT_EQ(mainSnapshot.currentPlayer, 0);
    EXPECT_EQ(mainSnapshot.actingPlayer, 0);
    EXPECT_EQ(mainSnapshot.stackSize, 0u);
    EXPECT_TRUE(mainSnapshot.players[0].hand[0].playable);
    EXPECT_FALSE(mainSnapshot.players[1].hand[0].playable);
    {
        r2d::DrawList list;
        const play::PlaySceneResult result =
            play::buildPlayScene(mainSnapshot, content, cache, list);
        bool sawEndTurn = false;
        for (const r2d::TextDraw* text : textsIn(list)) {
            if (text->text == "End Turn") sawEndTurn = true;
        }
        EXPECT_TRUE(sawEndTurn);
        ASSERT_EQ(result.hitTargets.size(), 2u);
    }

    // P1 plays Bolt; P2 holds priority with an affordable instant.
    duel::DuelAction playBolt{duel::DuelActionType::PlayCard, initial.players[0].hand[0].cardId,
                              initial.players[0].hand[0].instanceId};
    auto afterBolt = duel::applyAction(initial, playBolt, project);
    ASSERT_TRUE(afterBolt.has_value());
    ASSERT_EQ(afterBolt->stack.size(), 1u);
    ASSERT_EQ(afterBolt->priorityPlayer, 1);

    const play::PlaySceneSnapshot response = play::capturePlayScene(project, *afterBolt);
    EXPECT_EQ(response.currentPlayer, 0);
    EXPECT_EQ(response.actingPlayer, 1);
    EXPECT_EQ(response.stackSize, 1u);
    EXPECT_TRUE(response.players[0].hand.empty());
    ASSERT_EQ(response.players[1].hand.size(), 1u);
    EXPECT_TRUE(response.players[1].hand[0].playable);

    r2d::DrawList responseList;
    const play::PlaySceneResult responseResult =
        play::buildPlayScene(response, content, cache, responseList);
    EXPECT_EQ(responseResult.cardsDrawn, 1u);  // Priority holder's Ward is rendered.
    ASSERT_EQ(responseResult.hitTargets.size(), 2u);
    bool sawWardHit = false;
    bool sawPassHit = false;
    for (const play::PlaySceneHitTarget& hit : responseResult.hitTargets) {
        if (hit.kind == play::PlaySceneHitKind::Card) {
            EXPECT_EQ(hit.instanceId, response.players[1].hand[0].instanceId);
            sawWardHit = true;
        } else {
            sawPassHit = true;
        }
    }
    EXPECT_TRUE(sawWardHit);
    EXPECT_TRUE(sawPassHit);

    const std::vector<duel::DuelAction> legal = duel::getLegalActions(*afterBolt, project);
    bool legalWard = false;
    bool legalPass = false;
    for (const auto& action : legal) {
        if (action.type == duel::DuelActionType::PlayCard && action.cardId == "ward") {
            legalWard = true;
        }
        if (action.type == duel::DuelActionType::PassPriority) legalPass = true;
    }
    EXPECT_TRUE(legalWard);
    EXPECT_TRUE(legalPass);

    bool sawPassLabel = false;
    bool sawPriority = false;
    bool sawStack = false;
    bool sawInstant = false;
    for (const r2d::TextDraw* text : textsIn(responseList)) {
        if (text->text == "Pass Priority") sawPassLabel = true;
        if (text->text.find("priority: player-2") != std::string::npos) sawPriority = true;
        if (text->text.find("stack 1") != std::string::npos) sawStack = true;
        if (text->text.find("- instant") != std::string::npos) sawInstant = true;
    }
    EXPECT_TRUE(sawPassLabel);
    EXPECT_TRUE(sawPriority);
    EXPECT_TRUE(sawStack);
    EXPECT_TRUE(sawInstant);

    // Empty hands/decks with a pending stack are not a stalemate yet.
    duel::DuelState pendingOnly = *afterBolt;
    for (auto& player : pendingOnly.players) {
        player.hand.clear();
        player.deck.clear();
    }
    const play::PlaySceneSnapshot pendingSnapshot = play::capturePlayScene(project, pendingOnly);
    EXPECT_FALSE(pendingSnapshot.matchOver);
}

TEST(PlaySceneBuilder, ComposesTemplateCardsWithNineSliceAssets) {
    const fs::path root = makeTempDir("template");
    const fs::path framePath = root / "frame.png";
    ASSERT_TRUE(writePng(framePath, 9, 9, 5));

    core::Project project = makeProject();
    for (auto& card : project.cards) {
        card.visual.templateId = "tpl";
    }
    api::CardTemplate cardTemplate;
    cardTemplate.id = "tpl";
    cardTemplate.name = "Template";
    cardTemplate.canvasWidth = 100;
    cardTemplate.canvasHeight = 140;
    cardTemplate.background = "#303a48";
    api::TemplateLayer frame;
    frame.id = "frame";
    frame.kind = api::TemplateLayerKind::Image;
    frame.rect = {4, 4, 92, 80};
    frame.assetId = "frame-asset";
    frame.nineSlice.left = 3;
    frame.nineSlice.right = 3;
    frame.nineSlice.top = 3;
    frame.nineSlice.bottom = 3;
    api::TemplateLayer title;
    title.id = "title";
    title.kind = api::TemplateLayerKind::Title;
    title.rect = {8, 90, 84, 20};
    title.fontSize = 12;
    title.color = "#ffffff";
    title.align = "center";
    cardTemplate.layers = {frame, title};
    api::TemplateView view;
    view.cardTemplate = cardTemplate;
    const std::vector<api::TemplateView> templates = {view};

    duel::DuelConfig config = makeConfig();
    auto created = duel::createDuel(project, config, 99);
    ASSERT_TRUE(created.has_value());
    const duel::DuelState duel = *created;

    r2d::NullDevice device;
    play::ImageTextureCache cache(device);
    r2d::DrawList list;
    play::PlaySceneContent content;
    content.project = &project;
    content.templates = &templates;
    content.resolveAsset = [&framePath](const std::string& assetId) {
        return assetId == "frame-asset" ? framePath.string() : std::string{};
    };
    const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, duel);
    const play::PlaySceneResult result = play::buildPlayScene(snapshot, content, cache, list);
    EXPECT_TRUE(result.diagnostics.empty());
    EXPECT_EQ(result.cardsDrawn, 2u);
    EXPECT_GE(result.sprites, 18u);   // 9 slices per composed hand card.
    EXPECT_GE(result.textDraws, 2u);  // One title line per composed card.
    const std::vector<const r2d::SpriteDraw*> sprites = spritesIn(list);
    ASSERT_FALSE(sprites.empty());
    EXPECT_EQ(cache.load(framePath)->handle, sprites.front()->texture);
    EXPECT_EQ(device.liveTextureCount(), 1u);
    EXPECT_TRUE(device.valid());

    // Missing template falls back to the built-in card and reports a diagnostic.
    project.cards[0].visual.templateId = "missing-template";
    content.templates = &templates;
    r2d::DrawList fallbackList;
    const play::PlaySceneSnapshot fallbackSnapshot = play::capturePlayScene(project, duel);
    const play::PlaySceneResult fallback =
        play::buildPlayScene(fallbackSnapshot, content, cache, fallbackList);
    bool foundMissingTemplate = false;
    for (const auto& diagnostic : fallback.diagnostics) {
        if (diagnostic.find("missing-template") != std::string::npos) {
            foundMissingTemplate = true;
        }
    }
    EXPECT_TRUE(foundMissingTemplate);
    EXPECT_GT(fallback.cardsDrawn, 0u);

    fs::remove_all(root);
}

TEST(PlaySceneSnapshot, CapturesBoardAndZoneCounts) {
    core::Project project = makeProject();
    auto created = duel::createDuel(project, makeConfig(), 77);
    ASSERT_TRUE(created.has_value());
    duel::DuelState duel = *created;
    duel.players[0].board = {{101, "spark", 2}};
    duel.players[0].graveyard = {{102, "spark"}};
    duel.players[0].exile = {{103, "mend"}};
    duel.players[0].discard = {{104, "spark"}, {105, "mend"}};
    duel.players[0].sideboard = {{106, "spark"}};

    const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, duel);
    ASSERT_EQ(snapshot.players.size(), 2u);
    EXPECT_EQ(snapshot.players[0].boardSize, 1u);
    EXPECT_EQ(snapshot.players[0].graveyardSize, 1u);
    EXPECT_EQ(snapshot.players[0].exileSize, 1u);
    EXPECT_EQ(snapshot.players[0].discardSize, 2u);
    EXPECT_EQ(snapshot.players[0].sideboardSize, 1u);
    EXPECT_EQ(snapshot.players[1].boardSize, 0u);

    r2d::NullDevice device;
    play::ImageTextureCache cache(device);
    r2d::DrawList list;
    play::PlaySceneContent content;
    content.project = &project;
    const play::PlaySceneResult result = play::buildPlayScene(snapshot, content, cache, list);
    EXPECT_FALSE(list.empty());
    bool sawCounts = false;
    for (const r2d::TextDraw* text : textsIn(list)) {
        if (text->text.find("board 1") != std::string::npos &&
            text->text.find("grave 1") != std::string::npos) {
            sawCounts = true;
        }
    }
    EXPECT_TRUE(sawCounts);
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(PlaySceneBuilder, FallbackCardTextShowsExpressiveEffectsAndAccents) {
    core::Project project;
    project.name = "Expressive";
    project.version = "0.1.0";
    project.matchConfig = core::MatchConfig{2, 16};

    core::CardDefinition guard("guard", "Guard", 3);
    guard.kind = "entity";
    guard.health = 4;
    guard.alternativeCost = nlohmann::json{{"type", "life"}, {"amount", 2}};
    guard.effects.push_back(
        core::EffectRecord("keyword", nlohmann::json{{"name", "ward"}, {"amount", 1}}));

    core::CardDefinition execute("execute", "Execute", 2);
    execute.effects.push_back(core::EffectRecord(
        "condition",
        nlohmann::json{
            {"check", "self_hp_at_most"},
            {"value", 5},
            {"effects",
             nlohmann::json::array(
                 {core::EffectRecord("damage", nlohmann::json{{"amount", 2}, {"target", "enemy"}})
                      .toJSON()})}}));
    project.cards = {guard, execute};
    core::Deck deck("deck");
    deck.cards = {core::Deck::Entry("execute", 1), core::Deck::Entry("guard", 1)};
    project.decks = {deck};

    duel::DuelConfig config;
    config.hp = 20;
    config.startingHand = 2;
    config.drawPerTurn = 0;
    config.startingMana = 3;
    config.manaPerTurn = 0;
    config.manaCap = 3;
    config.deckIds = {"deck", "deck"};
    auto created = duel::createDuel(project, config);
    ASSERT_TRUE(created.has_value());

    r2d::NullDevice device;
    play::ImageTextureCache cache(device);
    r2d::DrawList list;
    play::PlaySceneContent content;
    content.project = &project;
    const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, *created);
    const play::PlaySceneResult result = play::buildPlayScene(snapshot, content, cache, list);
    EXPECT_TRUE(result.diagnostics.empty());
    EXPECT_EQ(result.cardsDrawn, 2u);

    bool sawConditionText = false;
    bool sawWardText = false;
    bool sawAltCostText = false;
    for (const r2d::TextDraw* text : textsIn(list)) {
        if (text->text.find("if self_hp_at_most") != std::string::npos) sawConditionText = true;
        if (text->text.find("ward 1") != std::string::npos) sawWardText = true;
        if (text->text.find("alt cost: life 2") != std::string::npos) sawAltCostText = true;
    }
    EXPECT_TRUE(sawConditionText);
    EXPECT_TRUE(sawWardText);
    EXPECT_TRUE(sawAltCostText);

    bool sawConditionAccent = false;
    bool sawKeywordAccent = false;
    for (const r2d::DrawItem& item : list.items()) {
        const auto* quad = std::get_if<r2d::QuadDraw>(&item.draw);
        if (quad == nullptr) continue;
        if (quad->color.r == 140 && quad->color.g == 224 && quad->color.b == 209) {
            sawConditionAccent = true;
        }
        if (quad->color.r == 250 && quad->color.g == 219 && quad->color.b == 140) {
            sawKeywordAccent = true;
        }
    }
    EXPECT_TRUE(sawConditionAccent);
    EXPECT_TRUE(sawKeywordAccent);
}

namespace {

core::Project makePickerProject() {
    core::Project project = makeProject(32);
    core::CardDefinition golem("golem", "Golem", 0);
    golem.kind = "entity";
    golem.health = 3;
    core::CardDefinition lash(
        "lash", "Lash", 2,
        {core::EffectRecord("damage", nlohmann::json{{"amount", 2}, {"target", "enemy_entity"}})});
    lash.alternativeCost = nlohmann::json{{"type", "life"}, {"amount", 2}};
    core::CardDefinition greed("greed", "Greed", 2,
                               {core::EffectRecord("heal", nlohmann::json{{"amount", 2}})});
    greed.alternativeCost = nlohmann::json{{"type", "discard"}, {"amount", 1}};
    core::CardDefinition huge("huge", "Huge", 10,
                              {core::EffectRecord("heal", nlohmann::json{{"amount", 1}})});
    core::CardDefinition giant("giant", "Sentinel", 3);
    giant.kind = "entity";
    giant.health = 12;
    project.cards.push_back(golem);
    project.cards.push_back(lash);
    project.cards.push_back(greed);
    project.cards.push_back(huge);
    project.cards.push_back(giant);
    return project;
}

duel::DuelState makePickerDuel(const core::Project& project, std::uint32_t startingMana = 2) {
    duel::DuelConfig config = makeConfig();
    config.startingMana = startingMana;
    config.manaPerTurn = 0;
    config.manaCap = 10;
    auto created = duel::createDuel(project, config, 55);
    EXPECT_TRUE(created.has_value()) << (created ? "" : created.error().toJSON().dump());
    return created.has_value() ? *created : duel::DuelState{};
}

const play::PlaySceneHitTarget* findHit(const std::vector<play::PlaySceneHitTarget>& hits,
                                        play::PlaySceneHitKind kind, std::uint32_t instanceId = 0,
                                        std::optional<bool> alternativeCost = std::nullopt) {
    for (const auto& hit : hits) {
        if (hit.kind != kind) continue;
        if (instanceId != 0 && hit.instanceId != instanceId) continue;
        if (alternativeCost.has_value() && hit.alternativeCost != *alternativeCost) continue;
        return &hit;
    }
    return nullptr;
}

}  // namespace

TEST(PlayInteraction, BuildsChoiceLabelsAndPickerFlow) {
    const core::Project project = makePickerProject();
    duel::DuelState duel = makePickerDuel(project);
    duel.players[0].hand = {{101, "lash"}, {102, "greed"}, {103, "spark"}, {104, "huge"}};
    duel.players[1].board = {{201, "golem", 3}, {202, "golem", 3}};
    const std::uint64_t before = duel::stateChecksum(duel);

    const std::vector<play::PlayActionChoice> choices = play::legalPlayChoices(project, duel);
    EXPECT_EQ(duel::stateChecksum(duel), before);
    // Lash: mana 201/202 then alt 201/202; Greed: mana, alt; Spark: mana; Huge: none.
    ASSERT_EQ(choices.size(), 7u);
    EXPECT_EQ(choices[0].action.cardId, "lash");
    EXPECT_EQ(choices[0].modeLabel, "Mana 2");
    EXPECT_EQ(choices[0].targetLabel, "Golem #201 (HP 3/3)");
    EXPECT_EQ(choices[0].label, "Mana 2 -> Golem #201 (HP 3/3)");
    EXPECT_EQ(choices[1].action.targetInstanceId, 202u);
    EXPECT_EQ(choices[1].label, "Mana 2 -> Golem #202 (HP 3/3)");
    EXPECT_EQ(choices[2].action.alternativeCost, true);
    EXPECT_EQ(choices[2].modeLabel, "Pay 2 life");
    EXPECT_EQ(choices[2].label, "Pay 2 life -> Golem #201 (HP 3/3)");
    EXPECT_EQ(choices[4].action.cardId, "greed");
    EXPECT_EQ(choices[4].modeLabel, "Mana 2");
    EXPECT_EQ(choices[4].label, "Mana 2");
    EXPECT_TRUE(choices[5].action.alternativeCost);
    EXPECT_EQ(choices[5].modeLabel, "Discard 1");
    EXPECT_EQ(choices[6].action.cardId, "spark");

    const std::vector<play::PlayModeChoice> lashModes = play::playModeChoices(choices, 101);
    ASSERT_EQ(lashModes.size(), 2u);
    EXPECT_FALSE(lashModes[0].alternativeCost);
    EXPECT_EQ(lashModes[0].label, "Mana 2");
    EXPECT_TRUE(lashModes[1].alternativeCost);
    EXPECT_EQ(lashModes[1].label, "Pay 2 life");
    const std::vector<play::PlayModeChoice> greedModes = play::playModeChoices(choices, 102);
    ASSERT_EQ(greedModes.size(), 2u);
    EXPECT_EQ(greedModes[1].label, "Discard 1");
    EXPECT_TRUE(play::playModeChoices(choices, 103).size() == 1u);

    const std::vector<play::PlayTargetChoice> lashManaTargets =
        play::playTargetChoices(choices, 101, false);
    ASSERT_EQ(lashManaTargets.size(), 2u);
    EXPECT_EQ(lashManaTargets[0].instanceId, 201u);
    EXPECT_EQ(lashManaTargets[1].label, "Golem #202 (HP 3/3)");
    EXPECT_EQ(play::playTargetChoices(choices, 102, false).size(), 0u);

    play::PlayPicker picker;
    // A single legal action applies immediately.
    play::PlayPickerStep step = play::clickPlayCard(project, duel, picker, 103);
    EXPECT_TRUE(step.handled);
    ASSERT_TRUE(step.action.has_value());
    EXPECT_EQ(step.action->cardId, "spark");
    EXPECT_FALSE(step.action->alternativeCost);
    EXPECT_FALSE(picker.active());

    // An unaffordable card has no legal action and does not open the picker.
    step = play::clickPlayCard(project, duel, picker, 104);
    EXPECT_FALSE(step.handled);
    EXPECT_FALSE(step.action.has_value());
    EXPECT_FALSE(picker.active());

    // Lash opens ChoosingMode; a target click in the wrong stage is ignored.
    step = play::clickPlayCard(project, duel, picker, 101);
    EXPECT_TRUE(step.handled);
    EXPECT_FALSE(step.action.has_value());
    EXPECT_EQ(picker.stage, play::PlayPickerStage::ChoosingMode);
    EXPECT_EQ(picker.cardInstanceId, 101u);
    step = play::choosePlayTarget(project, duel, picker, 201);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(picker.stage, play::PlayPickerStage::ChoosingMode);

    // Lash has entity targets: choosing mana moves to ChoosingTarget.
    step = play::choosePlayMode(project, duel, picker, false);
    EXPECT_TRUE(step.handled);
    EXPECT_FALSE(step.action.has_value());
    EXPECT_EQ(picker.stage, play::PlayPickerStage::ChoosingTarget);
    EXPECT_FALSE(picker.alternativeCost);

    // An illegal target leaves the picker open; a legal one completes it.
    step = play::choosePlayTarget(project, duel, picker, 999);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(picker.stage, play::PlayPickerStage::ChoosingTarget);
    step = play::choosePlayTarget(project, duel, picker, 202);
    EXPECT_TRUE(step.handled);
    ASSERT_TRUE(step.action.has_value());
    EXPECT_EQ(step.action->cardId, "lash");
    EXPECT_EQ(step.action->instanceId, 101u);
    EXPECT_EQ(step.action->targetInstanceId, 202u);
    EXPECT_FALSE(step.action->alternativeCost);
    EXPECT_FALSE(picker.active());

    // The alternative life mode also offers both targets.
    ASSERT_TRUE(play::clickPlayCard(project, duel, picker, 101).handled);
    step = play::choosePlayMode(project, duel, picker, true);
    EXPECT_TRUE(step.handled);
    EXPECT_FALSE(step.action.has_value());
    EXPECT_EQ(picker.stage, play::PlayPickerStage::ChoosingTarget);
    EXPECT_TRUE(picker.alternativeCost);
    step = play::choosePlayTarget(project, duel, picker, 201);
    EXPECT_TRUE(step.handled);
    ASSERT_TRUE(step.action.has_value());
    EXPECT_TRUE(step.action->alternativeCost);
    EXPECT_EQ(step.action->targetInstanceId, 201u);

    // Greed's alternative discard cost is a single non-targeted action: mode
    // selection resolves it immediately.
    ASSERT_TRUE(play::clickPlayCard(project, duel, picker, 102).handled);
    EXPECT_EQ(picker.stage, play::PlayPickerStage::ChoosingMode);
    step = play::choosePlayMode(project, duel, picker, true);
    EXPECT_TRUE(step.handled);
    ASSERT_TRUE(step.action.has_value());
    EXPECT_EQ(step.action->cardId, "greed");
    EXPECT_TRUE(step.action->alternativeCost);
    EXPECT_EQ(step.action->targetInstanceId, 0u);
    EXPECT_FALSE(picker.active());

    // A click with no legal play cancels any pending selection.
    ASSERT_TRUE(play::clickPlayCard(project, duel, picker, 101).handled);
    ASSERT_TRUE(picker.active());
    step = play::clickPlayCard(project, duel, picker, 104);
    EXPECT_FALSE(step.handled);
    EXPECT_FALSE(picker.active());
    EXPECT_EQ(picker.cardInstanceId, 0u);
    EXPECT_EQ(picker.page, 0u);

    // Routing EndTurn is adapter-owned and does not touch the picker.
    play::PlaySceneHitTarget endTurn;
    endTurn.kind = play::PlaySceneHitKind::EndTurn;
    step = play::routePlaySceneHit(project, duel, picker, endTurn);
    EXPECT_FALSE(step.handled);
    EXPECT_FALSE(step.action.has_value());
    EXPECT_EQ(duel::stateChecksum(duel), before);

    // Applying a selected action changes state only through the rules API; the
    // opponent has no instant response, so the stack resolves immediately and
    // Lash's 2 damage leaves target #202 at 1 HP.
    const duel::DuelAction chosen{duel::DuelActionType::PlayCard, "lash", 101u, 202u, false};
    auto after = duel::applyAction(duel, chosen, project);
    ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
    ASSERT_EQ(after->players[1].board.size(), 2u);
    EXPECT_EQ(after->players[1].board[0].instanceId, 201u);
    EXPECT_EQ(after->players[1].board[0].health, 3);
    EXPECT_EQ(after->players[1].board[1].instanceId, 202u);
    EXPECT_EQ(after->players[1].board[1].health, 1);
    EXPECT_NE(duel::stateChecksum(*after), before);
}

TEST(PlayInteraction, HiddenTargetsAndPaging) {
    const core::Project project = makePickerProject();
    duel::DuelState duel = makePickerDuel(project);
    duel.players[0].hand = {{101, "lash"}};
    duel.players[1].board.clear();
    for (std::uint32_t index = 0; index < 13; ++index) {
        duel.players[1].board.push_back({201 + index, "golem", 3});
    }

    const std::vector<play::PlayActionChoice> choices = play::legalPlayChoices(project, duel);
    ASSERT_EQ(choices.size(), 26u);  // 2 modes x 13 targets.
    const std::vector<std::uint32_t> visible = play::visibleBoardEntityIds(duel);
    ASSERT_EQ(visible.size(), 5u);
    EXPECT_EQ(visible.front(), 201u);
    EXPECT_EQ(visible.back(), 205u);
    const std::vector<play::PlayTargetChoice> hidden =
        play::hiddenPlayTargets(choices, visible, 101, false);
    ASSERT_EQ(hidden.size(), 8u);
    EXPECT_EQ(hidden.front().instanceId, 206u);
    EXPECT_EQ(hidden.back().instanceId, 213u);
    EXPECT_EQ(hidden.front().label, "Golem #206 (HP 3/3)");

    play::PlayPicker picker;
    play::PlayPickerStep step = play::clickPlayCard(project, duel, picker, 101);
    ASSERT_TRUE(step.handled);
    ASSERT_EQ(picker.stage, play::PlayPickerStage::ChoosingMode);
    step = play::choosePlayMode(project, duel, picker, false);
    ASSERT_TRUE(step.handled);
    ASSERT_EQ(picker.stage, play::PlayPickerStage::ChoosingTarget);
    EXPECT_EQ(picker.page, 0u);
    EXPECT_TRUE(play::scrollPlayTargets(project, duel, picker, -1));
    EXPECT_EQ(picker.page, 0u);
    EXPECT_TRUE(play::scrollPlayTargets(project, duel, picker, 1));
    EXPECT_EQ(picker.page, 1u);
    EXPECT_TRUE(play::scrollPlayTargets(project, duel, picker, 1));
    EXPECT_EQ(picker.page, 1u);
    picker.cancel();
    EXPECT_EQ(picker.page, 0u);
    EXPECT_FALSE(play::scrollPlayTargets(project, duel, picker, 1));
}

TEST(PlayScenePicker, ModeAndTargetOverlaysRouteHits) {
    const core::Project project = makePickerProject();
    duel::DuelState duel = makePickerDuel(project);
    duel.players[0].hand = {{101, "lash"}, {102, "greed"}};
    duel.players[1].board = {{201, "golem", 3}, {202, "golem", 3}};
    const std::uint64_t before = duel::stateChecksum(duel);

    const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, duel);
    EXPECT_EQ(duel::stateChecksum(duel), before);
    ASSERT_EQ(snapshot.players[1].board.size(), 2u);
    EXPECT_EQ(snapshot.players[1].board[0].instanceId, 201u);
    EXPECT_EQ(snapshot.players[1].board[0].cardId, "golem");
    EXPECT_EQ(snapshot.players[1].board[0].health, 3);
    EXPECT_EQ(snapshot.players[1].board[0].maxHealth, 3);
    ASSERT_EQ(snapshot.players[0].hand.size(), 2u);
    EXPECT_TRUE(snapshot.players[0].hand[0].playable);
    EXPECT_EQ(snapshot.players[0].hand[0].playOptions.size(), 4u);

    r2d::NullDevice device;
    play::ImageTextureCache cache(device);
    play::PlaySceneContent content;
    content.project = &project;

    // Idle scene: board entity cards render with HP badges, not as hit targets.
    {
        r2d::DrawList list;
        const play::PlaySceneResult scene = play::buildPlayScene(snapshot, content, cache, list);
        EXPECT_TRUE(scene.diagnostics.empty());
        EXPECT_EQ(scene.cardsDrawn, 4u);
        EXPECT_EQ(scene.boardCardsDrawn, 2u);
        bool sawHealth = false;
        for (const r2d::TextDraw* text : textsIn(list)) {
            if (text->text == "HP 3/3") sawHealth = true;
        }
        EXPECT_TRUE(sawHealth);
        EXPECT_EQ(findHit(scene.hitTargets, play::PlaySceneHitKind::BoardEntity), nullptr);

        r2d::DrawList again;
        const play::PlaySceneResult second = play::buildPlayScene(snapshot, content, cache, again);
        EXPECT_EQ(batchHash(list), batchHash(again));
        EXPECT_EQ(second.hitTargets.size(), scene.hitTargets.size());

        // Routing a hand-card hit opens ChoosingMode for a multi-mode card.
        const play::PlaySceneHitTarget* card102 =
            findHit(scene.hitTargets, play::PlaySceneHitKind::Card, 102);
        ASSERT_NE(card102, nullptr);
        play::PlayPicker cardPicker;
        play::PlayPickerStep cardStep =
            play::routePlaySceneHit(project, duel, cardPicker, *card102);
        EXPECT_TRUE(cardStep.handled);
        EXPECT_FALSE(cardStep.action.has_value());
        EXPECT_EQ(cardPicker.stage, play::PlayPickerStage::ChoosingMode);
        EXPECT_EQ(cardPicker.cardInstanceId, 102u);
    }

    // Click Lash -> ChoosingMode scene renders mode buttons and Cancel.
    play::PlayPicker picker;
    play::PlayPickerStep step = play::clickPlayCard(project, duel, picker, 101);
    ASSERT_TRUE(step.handled);
    ASSERT_EQ(picker.stage, play::PlayPickerStage::ChoosingMode);
    {
        play::PlaySceneOptions options;
        options.picker = picker;
        r2d::DrawList list;
        const play::PlaySceneResult scene =
            play::buildPlayScene(snapshot, content, cache, list, options);
        EXPECT_EQ(scene.boardCardsDrawn, 2u);
        int modeHits = 0;
        bool sawMana = false;
        bool sawLife = false;
        bool sawCancel = false;
        for (const play::PlaySceneHitTarget& hit : scene.hitTargets) {
            EXPECT_TRUE(hit.rect.valid());
            if (hit.kind == play::PlaySceneHitKind::PlayMode) {
                ++modeHits;
                if (hit.alternativeCost) {
                    sawLife = true;
                } else {
                    sawMana = true;
                }
            } else if (hit.kind == play::PlaySceneHitKind::PlayCancel) {
                sawCancel = true;
            } else {
                EXPECT_NE(hit.kind, play::PlaySceneHitKind::BoardEntity);
            }
        }
        EXPECT_EQ(modeHits, 2);
        EXPECT_TRUE(sawMana);
        EXPECT_TRUE(sawLife);
        EXPECT_TRUE(sawCancel);
        bool sawManaLabel = false;
        bool sawLifeLabel = false;
        for (const r2d::TextDraw* text : textsIn(list)) {
            if (text->text == "Mana 2") sawManaLabel = true;
            if (text->text == "Pay 2 life") sawLifeLabel = true;
        }
        EXPECT_TRUE(sawManaLabel);
        EXPECT_TRUE(sawLifeLabel);

        // The modal panel background blocks click-through: its header point is
        // owned by the blocker (last hit) and routing it is a no-op that keeps
        // the mode picker open.
        const play::PlaySceneHitTarget* block =
            findHit(scene.hitTargets, play::PlaySceneHitKind::PlayPickerBlock);
        ASSERT_NE(block, nullptr);
        const r2d::Vec2 headerPoint{block->rect.x + 4.0f, block->rect.y + 4.0f};
        EXPECT_EQ(play::playSceneHitAt(scene.hitTargets, headerPoint), block);
        step = play::routePlaySceneHit(project, duel, picker, *block);
        EXPECT_TRUE(step.handled);
        EXPECT_FALSE(step.action.has_value());
        EXPECT_TRUE(picker.active());
        EXPECT_EQ(picker.stage, play::PlayPickerStage::ChoosingMode);

        const play::PlaySceneHitTarget* manaHit =
            findHit(scene.hitTargets, play::PlaySceneHitKind::PlayMode, 0, false);
        ASSERT_NE(manaHit, nullptr);
        // A stale/wrong-card mode hit is ignored without changing the picker.
        play::PlaySceneHitTarget wrongCard = *manaHit;
        wrongCard.instanceId = 999u;
        step = play::routePlaySceneHit(project, duel, picker, wrongCard);
        EXPECT_FALSE(step.handled);
        EXPECT_FALSE(step.action.has_value());
        EXPECT_EQ(picker.stage, play::PlayPickerStage::ChoosingMode);

        step = play::routePlaySceneHit(project, duel, picker, *manaHit);
        EXPECT_TRUE(step.handled);
        EXPECT_FALSE(step.action.has_value());
        EXPECT_EQ(picker.stage, play::PlayPickerStage::ChoosingTarget);
    }

    // Target scene highlights visible board entities and exposes Cancel.
    {
        play::PlaySceneOptions options;
        options.picker = picker;
        r2d::DrawList list;
        const play::PlaySceneResult scene =
            play::buildPlayScene(snapshot, content, cache, list, options);
        const play::PlaySceneHitTarget* hit201 =
            findHit(scene.hitTargets, play::PlaySceneHitKind::BoardEntity, 201);
        const play::PlaySceneHitTarget* hit202 =
            findHit(scene.hitTargets, play::PlaySceneHitKind::BoardEntity, 202);
        ASSERT_NE(hit201, nullptr);
        ASSERT_NE(hit202, nullptr);
        const play::PlaySceneHitTarget* cancelHit =
            findHit(scene.hitTargets, play::PlaySceneHitKind::PlayCancel);
        ASSERT_NE(cancelHit, nullptr);
        EXPECT_EQ(findHit(scene.hitTargets, play::PlaySceneHitKind::PlayMode), nullptr);
        // Topmost lookup keeps visible highlighted entity cards selectable.
        for (const play::PlaySceneHitTarget& hit : scene.hitTargets) {
            if (hit.kind != play::PlaySceneHitKind::BoardEntity) {
                continue;
            }
            const r2d::Vec2 center{hit.rect.x + hit.rect.width * 0.5f,
                                   hit.rect.y + hit.rect.height * 0.5f};
            const play::PlaySceneHitTarget* top = play::playSceneHitAt(scene.hitTargets, center);
            ASSERT_NE(top, nullptr);
            EXPECT_EQ(top->kind, play::PlaySceneHitKind::BoardEntity);
            EXPECT_EQ(top->instanceId, hit.instanceId);
        }
        bool sawPrompt = false;
        for (const r2d::TextDraw* text : textsIn(list)) {
            if (text->text == "Choose target for Lash (Mana 2)") sawPrompt = true;
        }
        EXPECT_TRUE(sawPrompt);

        // Cancel routing resets the picker; re-enter ChoosingTarget to apply a
        // target hit through the shared router.
        step = play::routePlaySceneHit(project, duel, picker, *cancelHit);
        EXPECT_TRUE(step.handled);
        EXPECT_FALSE(step.action.has_value());
        EXPECT_FALSE(picker.active());
        ASSERT_TRUE(play::clickPlayCard(project, duel, picker, 101).handled);
        ASSERT_TRUE(play::choosePlayMode(project, duel, picker, false).handled);
        ASSERT_EQ(picker.stage, play::PlayPickerStage::ChoosingTarget);

        step = play::routePlaySceneHit(project, duel, picker, *hit202);
        EXPECT_TRUE(step.handled);
        ASSERT_TRUE(step.action.has_value());
        EXPECT_EQ(step.action->cardId, "lash");
        EXPECT_EQ(step.action->targetInstanceId, 202u);
        EXPECT_FALSE(step.action->alternativeCost);
        EXPECT_FALSE(picker.active());
        EXPECT_EQ(duel::stateChecksum(duel), before);

        auto after = duel::applyAction(duel, *step.action, project);
        ASSERT_TRUE(after.has_value()) << after.error().toJSON().dump();
        ASSERT_EQ(after->players[1].board.size(), 2u);
        EXPECT_EQ(after->players[1].board[1].instanceId, 202u);
        EXPECT_EQ(after->players[1].board[1].health, 1);
        EXPECT_NE(duel::stateChecksum(*after), before);
    }

    // Greed mode overlay: a non-targeted mode hit applies immediately.
    step = play::clickPlayCard(project, duel, picker, 102);
    ASSERT_TRUE(step.handled);
    ASSERT_EQ(picker.stage, play::PlayPickerStage::ChoosingMode);
    {
        play::PlaySceneOptions options;
        options.picker = picker;
        r2d::DrawList list;
        const play::PlaySceneResult scene =
            play::buildPlayScene(snapshot, content, cache, list, options);
        const play::PlaySceneHitTarget* altHit =
            findHit(scene.hitTargets, play::PlaySceneHitKind::PlayMode, 0, true);
        ASSERT_NE(altHit, nullptr);
        step = play::routePlaySceneHit(project, duel, picker, *altHit);
        EXPECT_TRUE(step.handled);
        ASSERT_TRUE(step.action.has_value());
        EXPECT_EQ(step.action->cardId, "greed");
        EXPECT_TRUE(step.action->alternativeCost);
        EXPECT_EQ(step.action->targetInstanceId, 0u);
        EXPECT_FALSE(picker.active());
    }
    EXPECT_EQ(duel::stateChecksum(duel), before);
}

TEST(PlayScenePicker, HiddenTargetOverlayPagesAndRoutesTargets) {
    const core::Project project = makePickerProject();
    duel::DuelState duel = makePickerDuel(project);
    duel.players[0].hand = {{101, "lash"}};
    duel.players[0].board = {{301, "giant", 10}};
    duel.players[1].board.clear();
    for (std::uint32_t index = 0; index < 13; ++index) {
        duel.players[1].board.push_back({201 + index, "golem", 3});
    }

    play::PlayPicker picker;
    ASSERT_TRUE(play::clickPlayCard(project, duel, picker, 101).handled);
    ASSERT_TRUE(play::choosePlayMode(project, duel, picker, false).handled);
    ASSERT_EQ(picker.stage, play::PlayPickerStage::ChoosingTarget);

    const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, duel);
    r2d::NullDevice device;
    play::ImageTextureCache cache(device);
    play::PlaySceneContent content;
    content.project = &project;

    // Page 0: first five entities are clickable cards, the next six hidden
    // targets are on the overlay, and eight targets remain hidden in total.
    play::PlaySceneOptions options;
    options.picker = picker;
    r2d::DrawList list;
    const play::PlaySceneResult first =
        play::buildPlayScene(snapshot, content, cache, list, options);
    EXPECT_EQ(first.boardCardsDrawn, 6u);  // own giant + five visible enemy golems.
    EXPECT_EQ(first.cardsDrawn, 7u);       // plus Lash in hand.
    EXPECT_TRUE(first.diagnostics.empty());
    int visibleHits = 0;
    int hiddenHits = 0;
    for (const auto& hit : first.hitTargets) {
        if (hit.kind == play::PlaySceneHitKind::BoardEntity) {
            ++visibleHits;
            EXPECT_GE(hit.instanceId, 201u);
            EXPECT_LE(hit.instanceId, 205u);
        } else if (hit.kind == play::PlaySceneHitKind::PlayTarget) {
            ++hiddenHits;
            EXPECT_GE(hit.instanceId, 206u);
            EXPECT_LE(hit.instanceId, 211u);
        }
    }
    EXPECT_EQ(visibleHits, 5);
    EXPECT_EQ(hiddenHits, 6);
    const play::PlaySceneHitTarget* nextPage =
        findHit(first.hitTargets, play::PlaySceneHitKind::PlayTargetPage);
    ASSERT_NE(nextPage, nullptr);
    EXPECT_EQ(nextPage->pageDelta, 1);
    EXPECT_EQ(findHit(first.hitTargets, play::PlaySceneHitKind::PlayCancel) != nullptr, true);
    const play::PlaySceneHitTarget* hiddenBlock =
        findHit(first.hitTargets, play::PlaySceneHitKind::PlayPickerBlock);
    ASSERT_NE(hiddenBlock, nullptr);
    // The hidden-target panel sits below the board row (no overlap with any
    // visible selectable entity card) and its blocker owns the header area.
    for (const auto& hit : first.hitTargets) {
        if (hit.kind != play::PlaySceneHitKind::BoardEntity) {
            continue;
        }
        EXPECT_LE(hit.rect.bottom(), hiddenBlock->rect.y);
        const r2d::Vec2 center{hit.rect.x + hit.rect.width * 0.5f,
                               hit.rect.y + hit.rect.height * 0.5f};
        const play::PlaySceneHitTarget* top = play::playSceneHitAt(first.hitTargets, center);
        ASSERT_NE(top, nullptr);
        EXPECT_EQ(top->kind, play::PlaySceneHitKind::BoardEntity);
        EXPECT_EQ(top->instanceId, hit.instanceId);
    }
    EXPECT_EQ(play::playSceneHitAt(first.hitTargets,
                                   {hiddenBlock->rect.x + 4.0f, hiddenBlock->rect.y + 4.0f}),
              hiddenBlock);
    play::PlayPickerStep step = play::routePlaySceneHit(project, duel, picker, *hiddenBlock);
    EXPECT_TRUE(step.handled);
    EXPECT_FALSE(step.action.has_value());
    EXPECT_EQ(picker.stage, play::PlayPickerStage::ChoosingTarget);

    bool sawHiddenHeader = false;
    bool sawPage1 = false;
    bool sawOverflow = false;
    bool sawSentinel = false;
    bool sawGiantHealth = false;
    bool sawTruncatedHealth = false;
    for (const r2d::TextDraw* text : textsIn(list)) {
        if (text->text == "Hidden targets (1/2)") sawHiddenHeader = true;
        if (text->text == "page 1/2") sawPage1 = true;
        if (text->text == "+8") sawOverflow = true;
        if (text->text == "Sentinel") sawSentinel = true;
        if (text->text == "10/12") sawGiantHealth = true;
        if (text->text == "HP 10/1") sawTruncatedHealth = true;
    }
    EXPECT_TRUE(sawHiddenHeader);
    EXPECT_TRUE(sawPage1);
    EXPECT_TRUE(sawOverflow);
    EXPECT_TRUE(sawSentinel);
    EXPECT_TRUE(sawGiantHealth);
    EXPECT_FALSE(sawTruncatedHealth);
    r2d::DrawList duplicate;
    const play::PlaySceneResult duplicateScene =
        play::buildPlayScene(snapshot, content, cache, duplicate, options);
    EXPECT_EQ(batchHash(list), batchHash(duplicate));
    EXPECT_EQ(duplicateScene.hitTargets.size(), first.hitTargets.size());

    step = play::routePlaySceneHit(project, duel, picker, *nextPage);
    EXPECT_TRUE(step.handled);
    EXPECT_FALSE(step.action.has_value());
    EXPECT_EQ(picker.page, 1u);

    // Page 1: remaining hidden targets 212/213 plus the Prev page button.
    options.picker = picker;
    r2d::DrawList secondList;
    const play::PlaySceneResult second =
        play::buildPlayScene(snapshot, content, cache, secondList, options);
    int pageHiddenHits = 0;
    for (const auto& hit : second.hitTargets) {
        if (hit.kind == play::PlaySceneHitKind::PlayTarget) {
            ++pageHiddenHits;
            EXPECT_GE(hit.instanceId, 212u);
            EXPECT_LE(hit.instanceId, 213u);
        }
    }
    EXPECT_EQ(pageHiddenHits, 2);
    const play::PlaySceneHitTarget* prevPage =
        findHit(second.hitTargets, play::PlaySceneHitKind::PlayTargetPage);
    ASSERT_NE(prevPage, nullptr);
    EXPECT_EQ(prevPage->pageDelta, -1);
    bool sawSecondHeader = false;
    bool sawPage2 = false;
    for (const r2d::TextDraw* text : textsIn(secondList)) {
        if (text->text == "Hidden targets (2/2)") sawSecondHeader = true;
        if (text->text == "page 2/2") sawPage2 = true;
    }
    EXPECT_TRUE(sawSecondHeader);
    EXPECT_TRUE(sawPage2);

    // Prev paging routes back to page 0; scroll restores page 1.
    step = play::routePlaySceneHit(project, duel, picker, *prevPage);
    EXPECT_TRUE(step.handled);
    EXPECT_FALSE(step.action.has_value());
    EXPECT_EQ(picker.page, 0u);
    ASSERT_TRUE(play::scrollPlayTargets(project, duel, picker, 1));
    EXPECT_EQ(picker.page, 1u);

    const play::PlaySceneHitTarget* target213 =
        findHit(second.hitTargets, play::PlaySceneHitKind::PlayTarget, 213);
    ASSERT_NE(target213, nullptr);
    step = play::routePlaySceneHit(project, duel, picker, *target213);
    EXPECT_TRUE(step.handled);
    ASSERT_TRUE(step.action.has_value());
    EXPECT_EQ(step.action->cardId, "lash");
    EXPECT_EQ(step.action->targetInstanceId, 213u);
    EXPECT_FALSE(step.action->alternativeCost);
    EXPECT_FALSE(picker.active());
}

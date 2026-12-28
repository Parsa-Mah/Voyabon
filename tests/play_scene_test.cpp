// voyabon-play-scene - headless Play scene producer and card adapter tests
// (Phase 8a M8.2 Section E).
#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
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
#include "voyabon/runtime_ui.hpp"

namespace {

namespace fs = std::filesystem;
namespace core = voyabon::core;
namespace duel = voyabon::duel;
namespace r2d = voyabon::render2d;
namespace play = voyabon::play;
namespace gui = voyabon::gui;
namespace api = voyabon::api;
namespace ui = voyabon::ui;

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

const play::PlaySceneHitTarget* findRuntimeHit(const std::vector<play::PlaySceneHitTarget>& hits,
                                               play::PlayUiControl control,
                                               std::optional<std::uint32_t> value = std::nullopt) {
    for (const play::PlaySceneHitTarget& hit : hits) {
        if (hit.kind != play::PlaySceneHitKind::RuntimeUi || hit.uiControl != control) {
            continue;
        }
        if (value.has_value() && hit.uiValue != *value) {
            continue;
        }
        return &hit;
    }
    return nullptr;
}

bool hasText(const r2d::DrawList& list, const std::string& needle) {
    for (const r2d::TextDraw* text : textsIn(list)) {
        if (text->text == needle || text->text.find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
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

    // One playable Spark card + End Turn + HUD Menu button.
    ASSERT_EQ(result.hitTargets.size(), 3u);
    bool foundCardHit = false;
    bool foundEndTurn = false;
    bool foundMenu = false;
    for (const play::PlaySceneHitTarget& hit : result.hitTargets) {
        EXPECT_TRUE(hit.rect.valid());
        if (hit.kind == play::PlaySceneHitKind::Card) {
            foundCardHit = true;
            EXPECT_EQ(hit.instanceId, snapshot.players[0].hand[0].instanceId);
        } else if (hit.kind == play::PlaySceneHitKind::EndTurn) {
            foundEndTurn = true;
        } else if (hit.kind == play::PlaySceneHitKind::RuntimeUi) {
            EXPECT_EQ(hit.uiControl, play::PlayUiControl::Menu);
            foundMenu = true;
        }
    }
    EXPECT_TRUE(foundCardHit);
    EXPECT_TRUE(foundEndTurn);
    EXPECT_TRUE(foundMenu);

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

    // Match end by tick cap: Card/End Turn hits disappear and the HUD offers
    // New Match / Main Menu runtime buttons.
    next = duel::applyAction(duel, duel::DuelAction{duel::DuelActionType::EndTurn, {}, 0}, project);
    ASSERT_TRUE(next.has_value());
    duel = *next;
    const play::PlaySceneSnapshot finished = play::capturePlayScene(project, duel);
    ASSERT_TRUE(finished.matchOver);
    EXPECT_EQ(finished.outcome, "max_ticks");
    r2d::DrawList overList;
    const play::PlaySceneResult over = play::buildPlayScene(finished, content, cache, overList);
    ASSERT_EQ(over.hitTargets.size(), 3u);  // HUD Menu + New Match + Main Menu.
    bool sawNewMatch = false;
    bool sawMainMenu = false;
    bool sawOverMenu = false;
    for (const play::PlaySceneHitTarget& hit : over.hitTargets) {
        ASSERT_EQ(hit.kind, play::PlaySceneHitKind::RuntimeUi);
        if (hit.uiControl == play::PlayUiControl::NewMatch) sawNewMatch = true;
        if (hit.uiControl == play::PlayUiControl::MainMenu) sawMainMenu = true;
        if (hit.uiControl == play::PlayUiControl::Menu) sawOverMenu = true;
    }
    EXPECT_TRUE(sawNewMatch);
    EXPECT_TRUE(sawMainMenu);
    EXPECT_TRUE(sawOverMenu);
    EXPECT_FALSE(overList.empty());

    // Scaling to a larger virtual target keeps hit targets inside that target.
    r2d::DrawList bigList;
    play::PlaySceneOptions bigOptions;
    bigOptions.virtualWidth = 1280;
    bigOptions.virtualHeight = 720;
    const play::PlaySceneResult big =
        play::buildPlayScene(snapshot, content, cache, bigList, bigOptions);
    EXPECT_FLOAT_EQ(bigList.camera().viewport.x, 1280.0f);
    ASSERT_EQ(big.hitTargets.size(), 3u);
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
        ASSERT_EQ(result.hitTargets.size(), 3u);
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
    ASSERT_EQ(responseResult.hitTargets.size(), 3u);
    bool sawWardHit = false;
    bool sawPassHit = false;
    bool sawMenuHit = false;
    for (const play::PlaySceneHitTarget& hit : responseResult.hitTargets) {
        if (hit.kind == play::PlaySceneHitKind::Card) {
            EXPECT_EQ(hit.instanceId, response.players[1].hand[0].instanceId);
            sawWardHit = true;
        } else if (hit.kind == play::PlaySceneHitKind::EndTurn) {
            sawPassHit = true;
        } else if (hit.kind == play::PlaySceneHitKind::RuntimeUi) {
            EXPECT_EQ(hit.uiControl, play::PlayUiControl::Menu);
            sawMenuHit = true;
        }
    }
    EXPECT_TRUE(sawWardHit);
    EXPECT_TRUE(sawPassHit);
    EXPECT_TRUE(sawMenuHit);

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

TEST(RuntimeUiToolkit, LayoutsAndWidgetsRenderDeterministically) {
    const auto sameColor = [](const r2d::Color& color, std::uint8_t r, std::uint8_t g,
                              std::uint8_t b, std::uint8_t a) {
        return color.r == r && color.g == g && color.b == b && color.a == a;
    };
    const auto sameRect = [](const r2d::Rect& rect, float x, float y, float width, float height) {
        return rect.x == x && rect.y == y && rect.width == width && rect.height == height;
    };

    const r2d::Rect inset = ui::UiLayout::inset({10.0f, 20.0f, 200.0f, 100.0f},
                                                ui::UiInsets{5.0f, 10.0f, 15.0f, 20.0f});
    EXPECT_FLOAT_EQ(inset.x, 15.0f);
    EXPECT_FLOAT_EQ(inset.y, 30.0f);
    EXPECT_FLOAT_EQ(inset.width, 180.0f);
    EXPECT_FLOAT_EQ(inset.height, 70.0f);

    const r2d::Rect clamped =
        ui::UiLayout::inset({10.0f, 20.0f, 20.0f, 10.0f}, ui::UiInsets{50, 50, 50, 50});
    EXPECT_FLOAT_EQ(clamped.width, 0.0f);
    EXPECT_FLOAT_EQ(clamped.height, 0.0f);
    const r2d::Rect invalidBounds = ui::UiLayout::inset({0, 0, 0, 20}, ui::UiInsets{});
    EXPECT_FLOAT_EQ(invalidBounds.width, 0.0f);
    const r2d::Rect nanInset = ui::UiLayout::inset(
        {0.0f, 0.0f, 10.0f, 10.0f},
        ui::UiInsets{std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f, 0.0f});
    EXPECT_FLOAT_EQ(nanInset.width, 0.0f);
    EXPECT_FLOAT_EQ(nanInset.height, 0.0f);
    const r2d::Rect negativeInset =
        ui::UiLayout::inset({0.0f, 0.0f, 10.0f, 10.0f}, ui::UiInsets{-1.0f, 0.0f, 0.0f, 0.0f});
    EXPECT_FLOAT_EQ(negativeInset.width, 0.0f);

    const std::vector<r2d::Rect> columns =
        ui::UiLayout::columns({0.0f, 0.0f, 100.0f, 20.0f}, 3, 4.0f);
    ASSERT_EQ(columns.size(), 3u);
    EXPECT_NEAR(columns[0].width, 92.0f / 3.0f, 1e-4f);
    EXPECT_FLOAT_EQ(columns[0].x, 0.0f);
    EXPECT_NEAR(columns[1].x, columns[0].width + 4.0f, 1e-4f);
    EXPECT_NEAR(columns[2].right(), 100.0f, 1e-4f);
    EXPECT_FLOAT_EQ(columns[0].height, 20.0f);

    const std::vector<r2d::Rect> rows = ui::UiLayout::rows({5.0f, 5.0f, 40.0f, 50.0f}, 2, 10.0f);
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_FLOAT_EQ(rows[0].y, 5.0f);
    EXPECT_FLOAT_EQ(rows[0].height, 20.0f);
    EXPECT_FLOAT_EQ(rows[1].y, 35.0f);
    EXPECT_FLOAT_EQ(rows[1].width, 40.0f);
    EXPECT_TRUE(ui::UiLayout::columns({0, 0, 10, 10}, 0, 2.0f).empty());
    const std::vector<r2d::Rect> tight = ui::UiLayout::columns({3.0f, 4.0f, 10.0f, 8.0f}, 3, 10.0f);
    ASSERT_EQ(tight.size(), 3u);
    for (const r2d::Rect& cell : tight) {
        EXPECT_FLOAT_EQ(cell.x, 0.0f);
        EXPECT_FLOAT_EQ(cell.width, 0.0f);
        EXPECT_FLOAT_EQ(cell.height, 0.0f);
    }
    const auto negativeGap = ui::UiLayout::columns({0.0f, 0.0f, 100.0f, 20.0f}, 2, -1.0f);
    ASSERT_EQ(negativeGap.size(), 2u);
    EXPECT_FLOAT_EQ(negativeGap.front().width, 0.0f);
    const auto infiniteGap = ui::UiLayout::columns({0.0f, 0.0f, 100.0f, 20.0f}, 3,
                                                   std::numeric_limits<float>::infinity());
    ASSERT_EQ(infiniteGap.size(), 3u);
    for (const r2d::Rect& cell : infiniteGap) {
        EXPECT_FLOAT_EQ(cell.width, 0.0f);
        EXPECT_FLOAT_EQ(cell.height, 0.0f);
    }
    const auto nanBounds =
        ui::UiLayout::rows({std::numeric_limits<float>::quiet_NaN(), 0.0f, 10.0f, 10.0f}, 2, 1.0f);
    ASSERT_EQ(nanBounds.size(), 2u);
    EXPECT_FLOAT_EQ(nanBounds.back().width, 0.0f);

    const auto drawSample = [&](r2d::DrawList& list, std::vector<ui::UiHitTarget>& hits) {
        ui::UiCanvas canvas(list, 2.0f, 5.0f, 7.0f, 4u);
        const r2d::Rect mapped = canvas.map({10.0f, 20.0f, 40.0f, 12.0f});
        EXPECT_FLOAT_EQ(mapped.x, 25.0f);
        EXPECT_FLOAT_EQ(mapped.y, 47.0f);
        EXPECT_FLOAT_EQ(mapped.width, 80.0f);
        EXPECT_FLOAT_EQ(mapped.height, 24.0f);
        canvas.panel({10.0f, 20.0f, 40.0f, 12.0f}, r2d::Color::rgba(1, 2, 3),
                     r2d::Color::rgba(4, 5, 6));
        canvas.surface({100.0f, 20.0f, 50.0f, 30.0f}, true, true);
        canvas.bar({10.0f, 100.0f, 60.0f, 8.0f}, 0.5f, r2d::Color::rgba(196, 70, 76));
        canvas.bar({10.0f, 114.0f, 60.0f, 8.0f}, 4.0f, r2d::Color::rgba(64, 125, 210));
        canvas.bar({10.0f, 128.0f, 60.0f, 8.0f}, std::numeric_limits<float>::infinity(),
                   r2d::Color::rgba(80, 160, 220));
        canvas.bar({10.0f, 142.0f, 60.0f, 8.0f}, std::numeric_limits<float>::quiet_NaN(),
                   r2d::Color::rgba(200, 120, 80));
        canvas.label({0.0f, 0.0f, 80.0f, 10.0f}, "Hello", r2d::Color::rgba(235, 240, 247), 1.5f,
                     ui::UiAlign::Center, false, true);
        canvas.label({0.0f, 120.0f, 60.0f, 30.0f}, "one two three four five",
                     r2d::Color::rgba(160, 174, 194), 1.0f, ui::UiAlign::Left, true);
        canvas.label({0.0f, 180.0f, 80.0f, 10.0f}, "line\nbreak\x01",
                     r2d::Color::rgba(235, 240, 247), 1.0f);
        // Wrapped labels cap lines to the design height (8px => one line).
        canvas.label({0.0f, 210.0f, 60.0f, 8.0f}, "alpha beta gamma delta",
                     r2d::Color::rgba(100, 150, 200), 1.0f, ui::UiAlign::Left, true);
        canvas.button({10.0f, 10.0f, 60.0f, 20.0f}, "Play", ui::UiButtonState::Normal, 42, 7, hits);
        canvas.button({10.0f, 40.0f, 60.0f, 20.0f}, "Selected", ui::UiButtonState::Selected, 43, 8,
                      hits);
        canvas.button({10.0f, 70.0f, 60.0f, 20.0f}, "Disabled", ui::UiButtonState::Disabled, 44, 9,
                      hits);
    };

    r2d::DrawList first;
    std::vector<ui::UiHitTarget> hits;
    drawSample(first, hits);
    ASSERT_EQ(hits.size(), 2u);
    EXPECT_EQ(hits[0].id, 42u);
    EXPECT_EQ(hits[0].value, 7u);
    EXPECT_TRUE(sameRect(hits[0].rect, 25.0f, 27.0f, 120.0f, 40.0f));
    EXPECT_EQ(hits[1].id, 43u);
    EXPECT_EQ(hits[1].value, 8u);

    const std::vector<const r2d::QuadDraw*> quads = quadsIn(first);
    ASSERT_GE(quads.size(), 5u);
    bool sawPanelFill = false;
    bool sawHalfBarFill = false;
    bool sawClampedBarFill = false;
    bool sawInfiniteBarFill = false;
    bool sawNanBarFill = false;
    for (const r2d::QuadDraw* quad : quads) {
        EXPECT_EQ(quad->layer, 4u);
        if (sameColor(quad->color, 1, 2, 3, 255) &&
            sameRect(quad->rect, 25.0f, 47.0f, 80.0f, 24.0f)) {
            sawPanelFill = true;
        }
        if (sameColor(quad->color, 196, 70, 76, 255)) {
            EXPECT_FLOAT_EQ(quad->rect.width, 60.0f);
            sawHalfBarFill = true;
        }
        if (sameColor(quad->color, 64, 125, 210, 255)) {
            EXPECT_FLOAT_EQ(quad->rect.width, 120.0f);
            sawClampedBarFill = true;
        }
        if (sameColor(quad->color, 80, 160, 220, 255)) {
            EXPECT_FLOAT_EQ(quad->rect.width, 120.0f);
            sawInfiniteBarFill = true;
        }
        if (sameColor(quad->color, 200, 120, 80, 255)) {
            sawNanBarFill = true;
        }
    }
    EXPECT_TRUE(sawPanelFill);
    EXPECT_TRUE(sawHalfBarFill);
    EXPECT_TRUE(sawClampedBarFill);
    EXPECT_TRUE(sawInfiniteBarFill);
    EXPECT_FALSE(sawNanBarFill);

    const std::vector<const r2d::TextDraw*> texts = textsIn(first);
    bool sawHello = false;
    bool sawSanitized = false;
    int wrappedLines = 0;
    int heightCappedLines = 0;
    for (const r2d::TextDraw* text : texts) {
        EXPECT_EQ(text->layer, 4u);
        EXPECT_EQ(text->text.find('\n'), std::string::npos);
        EXPECT_EQ(text->text.find('\x01'), std::string::npos);
        if (text->text == "Hello") {
            sawHello = true;
            EXPECT_FLOAT_EQ(text->scale, 3.0f);
            EXPECT_GE(text->position.x, 5.0f);
            EXPECT_LE(text->position.x, 165.0f);
        }
        if (text->text == "line break ") {
            sawSanitized = true;
        }
        if (sameColor(text->color, 160, 174, 194, 255)) {
            ++wrappedLines;
            EXPECT_FLOAT_EQ(text->scale, 2.0f);
        }
        if (sameColor(text->color, 100, 150, 200, 255)) {
            ++heightCappedLines;
            EXPECT_FLOAT_EQ(text->scale, 2.0f);
        }
    }
    EXPECT_TRUE(sawHello);
    EXPECT_TRUE(sawSanitized);
    EXPECT_GE(wrappedLines, 2);
    EXPECT_EQ(heightCappedLines, 1);

    r2d::DrawList second;
    std::vector<ui::UiHitTarget> secondHits;
    drawSample(second, secondHits);
    EXPECT_EQ(batchHash(first), batchHash(second));
    ASSERT_EQ(secondHits.size(), hits.size());
    EXPECT_TRUE(sameRect(secondHits[0].rect, hits[0].rect.x, hits[0].rect.y, hits[0].rect.width,
                         hits[0].rect.height));

    r2d::DrawList none;
    ui::UiCanvas unusable(none, 0.0f, 0.0f, 0.0f, 0u);
    unusable.panel({0.0f, 0.0f, 10.0f, 10.0f}, r2d::Color::white(), r2d::Color::white());
    std::vector<ui::UiHitTarget> noHits;
    unusable.button({0.0f, 0.0f, 10.0f, 10.0f}, "x", ui::UiButtonState::Normal, 1, 1, noHits);
    EXPECT_TRUE(none.empty());
    EXPECT_TRUE(noHits.empty());

    r2d::DrawList nonFinite;
    ui::UiCanvas nanOffset(nonFinite, 1.0f, std::numeric_limits<float>::quiet_NaN(), 0.0f, 0u);
    nanOffset.panel({0.0f, 0.0f, 10.0f, 10.0f}, r2d::Color::white(), r2d::Color::white());
    nanOffset.label({0.0f, 0.0f, 10.0f, 10.0f}, "x", r2d::Color::white());
    std::vector<ui::UiHitTarget> nanHits;
    nanOffset.button({0.0f, 0.0f, 10.0f, 10.0f}, "x", ui::UiButtonState::Normal, 1, 1, nanHits);
    EXPECT_TRUE(nonFinite.empty());
    EXPECT_TRUE(nanHits.empty());
    EXPECT_FALSE(nanOffset.map({0.0f, 0.0f, 10.0f, 10.0f}).valid());

    // Single-line scene card/picker labels sanitize control/newline bytes too:
    // a card named with a newline must not split into extra batcher lines.
    core::Project cardProject;
    cardProject.name = "Sanitize";
    cardProject.version = "0.1.0";
    cardProject.matchConfig = core::MatchConfig{2, 16};
    core::CardDefinition named("spark", "Spark\nLine", 0,
                               {core::EffectRecord("damage", nlohmann::json{{"amount", 1}})});
    named.alternativeCost = nlohmann::json{{"type", "life"}, {"amount", 2}};
    cardProject.cards = {named};
    cardProject.decks = {core::Deck("deck", {{"spark", 2}})};
    duel::DuelConfig cardConfig;
    cardConfig.hp = 20;
    cardConfig.startingHand = 1;
    cardConfig.drawPerTurn = 0;
    cardConfig.startingMana = 1;
    cardConfig.manaPerTurn = 0;
    cardConfig.manaCap = 2;
    cardConfig.deckIds = {"deck", "deck"};
    auto cardDuel = duel::createDuel(cardProject, cardConfig, 3);
    ASSERT_TRUE(cardDuel.has_value()) << cardDuel.error().toJSON().dump();
    const play::PlaySceneSnapshot cardSnapshot = play::capturePlayScene(cardProject, *cardDuel);
    ASSERT_EQ(cardSnapshot.players[0].hand.size(), 1u);
    ASSERT_TRUE(cardSnapshot.players[0].hand[0].playable);
    play::PlayPicker cardPicker;
    ASSERT_TRUE(play::clickPlayCard(cardProject, *cardDuel, cardPicker,
                                    cardSnapshot.players[0].hand[0].instanceId)
                    .handled);
    ASSERT_EQ(cardPicker.stage, play::PlayPickerStage::ChoosingMode);
    r2d::NullDevice cardDevice;
    play::ImageTextureCache cardCache(cardDevice);
    play::PlaySceneContent cardContent;
    cardContent.project = &cardProject;
    play::PlaySceneOptions cardOptions;
    cardOptions.picker = cardPicker;
    r2d::DrawList cardList;
    play::buildPlayScene(cardSnapshot, cardContent, cardCache, cardList, cardOptions);
    bool sawSanitizedCard = false;
    for (const r2d::TextDraw* draw : textsIn(cardList)) {
        EXPECT_EQ(draw->text.find('\n'), std::string::npos);
        if (draw->text.find("Spark Line") != std::string::npos) {
            sawSanitizedCard = true;
        }
    }
    EXPECT_TRUE(sawSanitizedCard);
}

TEST(RuntimeUi, DeckSelectionStateConfigAndLabels) {
    core::Project project;
    project.name = "Decks";
    project.version = "0.1.0";
    project.matchConfig = core::MatchConfig{2, 16};
    project.cards = {core::CardDefinition("spark", "Spark", 0)};
    core::Deck deckA("a", {{"spark", 2}}, {{"spark", 1}});
    core::Deck deckB("b", {{"spark", 3}});
    project.decks = {deckA, deckB};

    EXPECT_EQ(play::deckOptionLabel(deckA), "a (2 cards, sb 1)");
    EXPECT_EQ(play::deckOptionLabel(deckB), "b (3 cards)");
    EXPECT_EQ(play::deckSummaryLabel("x", 1, 0), "x (1 card)");
    EXPECT_EQ(play::deckSummaryLabel("", 0, 0), "(unnamed) (0 cards)");
    EXPECT_EQ(play::deckOptionPageCount(0), 1u);
    EXPECT_EQ(play::deckOptionPageCount(5), 1u);
    EXPECT_EQ(play::deckOptionPageCount(6), 2u);
    EXPECT_EQ(play::deckOptionPageCount(11), 3u);
    EXPECT_EQ(play::clampDeckPage(9, 0), 0u);
    EXPECT_EQ(play::clampDeckPage(9, 5), 0u);
    EXPECT_EQ(play::clampDeckPage(9, 6), 1u);
    EXPECT_EQ(play::clampDeckPage(9, 11), 2u);

    duel::DuelConfig config;
    config.deckIds = {"a", "b"};
    play::PlayUiState ui;
    play::initPlayUiState(ui, project, config);
    EXPECT_EQ(ui.playerDeckId, "a");
    EXPECT_EQ(ui.opponentDeckId, "b");

    // Config deck ids not present in the project fall back to the first deck;
    // valid existing selections are preserved across init.
    duel::DuelConfig missing;
    missing.deckIds = {"missing", "b"};
    play::PlayUiState missingUi;
    play::initPlayUiState(missingUi, project, missing);
    EXPECT_EQ(missingUi.playerDeckId, "a");
    EXPECT_EQ(missingUi.opponentDeckId, "b");

    duel::DuelConfig single;
    single.deckIds = {"a"};
    play::PlayUiState singleUi;
    play::initPlayUiState(singleUi, project, single);
    EXPECT_EQ(singleUi.playerDeckId, "a");
    EXPECT_EQ(singleUi.opponentDeckId, "a");

    ui.playerDeckId = "b";
    ui.opponentDeckId = "b";
    ui.deckPage = 5;
    play::initPlayUiState(ui, project, config);
    EXPECT_EQ(ui.playerDeckId, "b");
    EXPECT_EQ(ui.opponentDeckId, "b");
    EXPECT_EQ(ui.deckPage, 0u);

    // applyPlayUiDecks copies the base config, applies valid selections to the
    // first two deck slots, falls back per slot, and leaves other slots alone.
    ui.playerDeckId = "b";
    ui.opponentDeckId = "a";
    const duel::DuelConfig selected = play::applyPlayUiDecks(config, project, ui);
    ASSERT_EQ(selected.deckIds.size(), 2u);
    EXPECT_EQ(selected.deckIds[0], "b");
    EXPECT_EQ(selected.deckIds[1], "a");
    EXPECT_EQ(config.deckIds[0], "a");
    EXPECT_EQ(config.deckIds[1], "b");

    ui.playerDeckId = "missing";
    ui.opponentDeckId = "a";
    const duel::DuelConfig fallback = play::applyPlayUiDecks(config, project, ui);
    EXPECT_EQ(fallback.deckIds[0], "a");
    EXPECT_EQ(fallback.deckIds[1], "a");

    duel::DuelConfig oneSlot;
    oneSlot.deckIds = {"a"};
    const duel::DuelConfig oneApplied = play::applyPlayUiDecks(oneSlot, project, ui);
    ASSERT_EQ(oneApplied.deckIds.size(), 1u);
    EXPECT_EQ(oneApplied.deckIds[0], "a");

    duel::DuelConfig threeSlots;
    threeSlots.deckIds = {"a", "b", "a"};
    ui.playerDeckId = "b";
    ui.opponentDeckId = "b";
    const duel::DuelConfig threeApplied = play::applyPlayUiDecks(threeSlots, project, ui);
    ASSERT_EQ(threeApplied.deckIds.size(), 3u);
    EXPECT_EQ(threeApplied.deckIds[0], "b");
    EXPECT_EQ(threeApplied.deckIds[1], "b");
    EXPECT_EQ(threeApplied.deckIds[2], "a");

    // Empty selections keep base configuration values.
    play::PlayUiState emptyUi;
    const duel::DuelConfig baseConfig = play::applyPlayUiDecks(config, project, emptyUi);
    EXPECT_EQ(baseConfig.deckIds[0], "a");
    EXPECT_EQ(baseConfig.deckIds[1], "b");
}

TEST(RuntimeUi, MainMenuDeckSelectAndSettingsFlow) {
    core::Project project = makeProject(16);
    project.decks.clear();
    for (std::uint32_t index = 0; index < 7; ++index) {
        core::Deck deck("deck-" + std::to_string(index));
        deck.cards = {core::Deck::Entry("spark", 4 + index)};
        if (index == 2) {
            deck.sideboard = {core::Deck::Entry("mend", 2)};
        }
        project.decks.push_back(deck);
    }
    duel::DuelConfig config = makeConfig();
    config.deckIds = {"deck-0", "deck-1"};
    auto created = duel::createDuel(project, config, 31);
    ASSERT_TRUE(created.has_value()) << created.error().toJSON().dump();
    const duel::DuelState duel = *created;
    const std::uint64_t checksum = duel::stateChecksum(duel);

    const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, duel);
    ASSERT_EQ(snapshot.decks.size(), 7u);
    EXPECT_EQ(snapshot.decks[2].id, "deck-2");
    EXPECT_EQ(snapshot.decks[2].cardCount, 6u);
    EXPECT_EQ(snapshot.decks[2].sideboardCount, 2u);

    play::PlayUiState ui;
    ui.screen = play::PlayUiScreen::MainMenu;
    play::initPlayUiState(ui, project, config);
    EXPECT_EQ(ui.playerDeckId, "deck-0");
    EXPECT_EQ(ui.opponentDeckId, "deck-1");

    r2d::NullDevice device;
    play::ImageTextureCache cache(device);
    play::PlaySceneContent content;
    content.project = &project;
    play::PlaySceneOptions options;
    const auto render = [&](r2d::DrawList& list) {
        options.ui = ui;
        return play::buildPlayScene(snapshot, content, cache, list, options);
    };

    // Main menu: Start Match / Deck Select / Settings / Quit + summaries.
    r2d::DrawList list;
    play::PlaySceneResult menu = render(list);
    EXPECT_EQ(menu.cardsDrawn, 0u);
    EXPECT_EQ(menu.hitTargets.size(), 5u);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::StartMatch), nullptr);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::OpenTutorial), nullptr);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::OpenDeckSelect), nullptr);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::OpenSettings), nullptr);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::Quit), nullptr);
    EXPECT_TRUE(hasText(list, "Voyabon"));
    EXPECT_TRUE(hasText(list, "PlaySceneTest 0.1.0"));
    EXPECT_TRUE(hasText(list, "Decks: deck-0 vs deck-1"));
    EXPECT_TRUE(hasText(list, "Start Match"));
    EXPECT_TRUE(hasText(list, "Tutorial"));
    EXPECT_TRUE(hasText(list, "New here? Open Tutorial to learn the basics."));
    EXPECT_TRUE(hasText(list, "Deck Select"));
    EXPECT_TRUE(hasText(list, "Settings"));
    EXPECT_TRUE(hasText(list, "Quit"));
    r2d::DrawList menuAgain;
    const play::PlaySceneResult menuSecond = render(menuAgain);
    EXPECT_EQ(batchHash(list), batchHash(menuAgain));
    ASSERT_EQ(menuSecond.hitTargets.size(), menu.hitTargets.size());

    // Wrong-screen/stale controls are ignored.
    play::PlayUiStep step =
        play::routePlayUiControl(project, ui, play::PlayUiControl::DeckPlayer, 2);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(ui.playerDeckId, "deck-0");
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::QualityOption, 2);
    EXPECT_FALSE(step.handled);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::Back, 0);
    EXPECT_FALSE(step.handled);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::NewMatch, 0);
    EXPECT_FALSE(step.handled);

    // Open Deck Select from the real hit target.
    const play::PlaySceneHitTarget* deckSelectHit =
        findRuntimeHit(menu.hitTargets, play::PlayUiControl::OpenDeckSelect);
    ASSERT_NE(deckSelectHit, nullptr);
    step = play::routePlayUiControl(project, ui, deckSelectHit->uiControl, deckSelectHit->uiValue);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(step.effect, play::PlayUiEffect::None);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::DeckSelect);

    r2d::DrawList deckList;
    const play::PlaySceneResult deckScene = render(deckList);
    EXPECT_EQ(deckScene.cardsDrawn, 0u);
    ASSERT_EQ(deckScene.hitTargets.size(), 13u);  // 5+5 rows + Next + Back + Start Match.
    EXPECT_EQ(findRuntimeHit(deckScene.hitTargets, play::PlayUiControl::DeckPlayer, 5), nullptr);
    EXPECT_EQ(findRuntimeHit(deckScene.hitTargets, play::PlayUiControl::DeckPrevPage), nullptr);
    ASSERT_NE(findRuntimeHit(deckScene.hitTargets, play::PlayUiControl::DeckNextPage), nullptr);
    ASSERT_NE(findRuntimeHit(deckScene.hitTargets, play::PlayUiControl::Back), nullptr);
    ASSERT_NE(findRuntimeHit(deckScene.hitTargets, play::PlayUiControl::StartMatch), nullptr);
    EXPECT_TRUE(hasText(deckList, "Deck Select"));
    EXPECT_TRUE(hasText(deckList, "Player 1 deck: deck-0"));
    EXPECT_TRUE(hasText(deckList, "Player 2 deck: deck-1"));
    EXPECT_TRUE(hasText(deckList, "deck-2 (6 cards, sb 2)"));
    EXPECT_TRUE(hasText(deckList, "page 1/2"));

    const play::PlaySceneHitTarget* deckPlayerHit =
        findRuntimeHit(deckScene.hitTargets, play::PlayUiControl::DeckPlayer, 2);
    ASSERT_NE(deckPlayerHit, nullptr);
    step = play::routePlayUiControl(project, ui, deckPlayerHit->uiControl, deckPlayerHit->uiValue);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.playerDeckId, "deck-2");
    const play::PlaySceneHitTarget* deckOpponentHit =
        findRuntimeHit(deckScene.hitTargets, play::PlayUiControl::DeckOpponent, 4);
    ASSERT_NE(deckOpponentHit, nullptr);
    step =
        play::routePlayUiControl(project, ui, deckOpponentHit->uiControl, deckOpponentHit->uiValue);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.opponentDeckId, "deck-4");
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::DeckPlayer, 99);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(ui.playerDeckId, "deck-2");

    // Page 2 shows the remaining two decks in each column; paging at a bound
    // is a stale/disabled control and ignored.
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::DeckPrevPage, 0);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(ui.deckPage, 0u);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::DeckNextPage, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.deckPage, 1u);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::DeckNextPage, 0);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(ui.deckPage, 1u);
    r2d::DrawList pageTwoList;
    const play::PlaySceneResult pageTwo = render(pageTwoList);
    ASSERT_NE(findRuntimeHit(pageTwo.hitTargets, play::PlayUiControl::DeckPlayer, 5), nullptr);
    ASSERT_NE(findRuntimeHit(pageTwo.hitTargets, play::PlayUiControl::DeckPlayer, 6), nullptr);
    ASSERT_NE(findRuntimeHit(pageTwo.hitTargets, play::PlayUiControl::DeckOpponent, 6), nullptr);
    EXPECT_EQ(findRuntimeHit(pageTwo.hitTargets, play::PlayUiControl::DeckNextPage), nullptr);
    ASSERT_NE(findRuntimeHit(pageTwo.hitTargets, play::PlayUiControl::DeckPrevPage), nullptr);
    EXPECT_TRUE(hasText(pageTwoList, "page 2/2"));
    EXPECT_TRUE(hasText(pageTwoList, "deck-5 (9 cards)"));
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::DeckPrevPage, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.deckPage, 0u);

    // Back returns to the menu; Start Match emits an effect and leaves the
    // screen for the adapter to commit to Playing after match creation succeeds.
    // The selections become the match config without touching the base config.
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::Back, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);
    ASSERT_TRUE(
        play::routePlayUiControl(project, ui, play::PlayUiControl::OpenDeckSelect, 0).handled);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::StartMatch, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(step.effect, play::PlayUiEffect::StartMatch);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::DeckSelect);
    ui.screen = play::PlayUiScreen::Playing;  // adapter commits after createDuel succeeds
    const duel::DuelConfig chosen = play::applyPlayUiDecks(config, project, ui);
    ASSERT_EQ(chosen.deckIds.size(), 2u);
    EXPECT_EQ(chosen.deckIds[0], "deck-2");
    EXPECT_EQ(chosen.deckIds[1], "deck-4");
    EXPECT_EQ(config.deckIds[0], "deck-0");
    EXPECT_EQ(config.deckIds[1], "deck-1");

    // Settings: quality tier and HUD hint options.
    ui.screen = play::PlayUiScreen::MainMenu;
    r2d::DrawList settingsMenuList;
    const play::PlaySceneResult settingsMenu = render(settingsMenuList);
    const play::PlaySceneHitTarget* settingsHit =
        findRuntimeHit(settingsMenu.hitTargets, play::PlayUiControl::OpenSettings);
    ASSERT_NE(settingsHit, nullptr);
    step = play::routePlayUiControl(project, ui, settingsHit->uiControl, settingsHit->uiValue);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::Settings);
    r2d::DrawList settingsList;
    const play::PlaySceneResult settings = render(settingsList);
    // Low/Medium/High + On/Off + Difficulty/Personality/Archetype rows + Back.
    ASSERT_EQ(settings.hitTargets.size(), 15u);
    for (std::uint32_t tier = 0; tier < 3; ++tier) {
        ASSERT_NE(findRuntimeHit(settings.hitTargets, play::PlayUiControl::QualityOption, tier),
                  nullptr);
        ASSERT_NE(findRuntimeHit(settings.hitTargets, play::PlayUiControl::DifficultyOption, tier),
                  nullptr);
        ASSERT_NE(findRuntimeHit(settings.hitTargets, play::PlayUiControl::PersonalityOption, tier),
                  nullptr);
        ASSERT_NE(findRuntimeHit(settings.hitTargets, play::PlayUiControl::ArchetypeOption, tier),
                  nullptr);
    }
    ASSERT_NE(findRuntimeHit(settings.hitTargets, play::PlayUiControl::HintsOption, 1), nullptr);
    ASSERT_NE(findRuntimeHit(settings.hitTargets, play::PlayUiControl::HintsOption, 0), nullptr);
    ASSERT_NE(findRuntimeHit(settings.hitTargets, play::PlayUiControl::Back), nullptr);
    EXPECT_TRUE(hasText(settingsList, "Settings"));
    EXPECT_TRUE(hasText(settingsList, "Quality"));
    EXPECT_TRUE(hasText(settingsList, "Low"));
    EXPECT_TRUE(hasText(settingsList, "Medium"));
    EXPECT_TRUE(hasText(settingsList, "High"));
    EXPECT_TRUE(hasText(settingsList, "HUD hints"));
    EXPECT_TRUE(hasText(settingsList, "AI difficulty"));
    EXPECT_TRUE(hasText(settingsList, "AI personality"));
    EXPECT_TRUE(hasText(settingsList, "AI archetype"));
    EXPECT_TRUE(hasText(settingsList, "Easy"));
    EXPECT_TRUE(hasText(settingsList, "Normal"));
    EXPECT_TRUE(hasText(settingsList, "Hard"));
    EXPECT_TRUE(hasText(settingsList, "Aggressive"));
    EXPECT_TRUE(hasText(settingsList, "Balanced"));
    EXPECT_TRUE(hasText(settingsList, "Defensive"));
    EXPECT_TRUE(hasText(settingsList, "Aggro"));
    EXPECT_TRUE(hasText(settingsList, "Midrange"));
    EXPECT_TRUE(hasText(settingsList, "Control"));
    EXPECT_TRUE(hasText(settingsList, "AI opponent"));

    step = play::routePlayUiControl(project, ui, play::PlayUiControl::QualityOption, 2);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.settings.qualityTier, r2d::QualityTier::High);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::QualityOption, 3);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(ui.settings.qualityTier, r2d::QualityTier::High);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::HintsOption, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_FALSE(ui.settings.showHudHints);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::HintsOption, 1);
    EXPECT_TRUE(step.handled);
    EXPECT_TRUE(ui.settings.showHudHints);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::HintsOption, 2);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(ui.settings.opponentAi, (duel::AiPolicy{}));
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::DifficultyOption, 2);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.settings.opponentAi.difficulty, duel::AiDifficulty::Hard);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::DifficultyOption, 3);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(ui.settings.opponentAi.difficulty, duel::AiDifficulty::Hard);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::PersonalityOption, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.settings.opponentAi.personality, duel::AiPersonality::Aggressive);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::PersonalityOption, 3);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(ui.settings.opponentAi.personality, duel::AiPersonality::Aggressive);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::ArchetypeOption, 2);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.settings.opponentAi.archetype, duel::AiArchetype::Control);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::ArchetypeOption, 3);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(ui.settings.opponentAi.archetype, duel::AiArchetype::Control);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::Back, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);

    // Stale settings control after leaving the screen is ignored.
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::QualityOption, 0);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(ui.settings.qualityTier, r2d::QualityTier::High);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::DifficultyOption, 0);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(ui.settings.opponentAi.difficulty, duel::AiDifficulty::Hard);
    EXPECT_EQ(duel::stateChecksum(duel), checksum);
}

TEST(RuntimeUi, HudAndMatchOverControlsRouteWithoutMutation) {
    core::Project project = makeProject(2);
    duel::DuelConfig config = makeConfig();
    auto created = duel::createDuel(project, config, 5);
    ASSERT_TRUE(created.has_value()) << created.error().toJSON().dump();
    duel::DuelState duel = *created;
    const std::uint64_t checksum = duel::stateChecksum(duel);

    r2d::NullDevice device;
    play::ImageTextureCache cache(device);
    play::PlaySceneContent content;
    content.project = &project;
    play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, duel);
    play::PlayUiState ui;
    play::initPlayUiState(ui, project, config);

    r2d::DrawList list;
    play::PlaySceneOptions options;
    options.ui = ui;
    const play::PlaySceneResult scene =
        play::buildPlayScene(snapshot, content, cache, list, options);
    ASSERT_EQ(scene.hitTargets.size(), 3u);  // Card + EndTurn + RuntimeUi Menu.
    ASSERT_NE(findRuntimeHit(scene.hitTargets, play::PlayUiControl::Menu), nullptr);
    EXPECT_EQ(findRuntimeHit(scene.hitTargets, play::PlayUiControl::NewMatch), nullptr);
    bool sawEndTurn = false;
    for (const play::PlaySceneHitTarget& hit : scene.hitTargets) {
        if (hit.kind == play::PlaySceneHitKind::EndTurn) {
            sawEndTurn = true;
        }
    }
    EXPECT_TRUE(sawEndTurn);

    EXPECT_TRUE(hasText(list, "PlaySceneTest 0.1.0"));
    EXPECT_TRUE(hasText(list, "tick 0"));
    EXPECT_TRUE(hasText(list, "player-1"));
    EXPECT_TRUE(hasText(list, "player-2"));
    EXPECT_TRUE(hasText(list, "HP 20/20"));
    EXPECT_TRUE(hasText(list, "Mana 1/1"));
    EXPECT_TRUE(hasText(list, "TURN"));
    EXPECT_TRUE(hasText(list, "turn: player-1"));
    EXPECT_TRUE(hasText(list, "hand 2"));
    EXPECT_TRUE(
        hasText(list, "Click a card to play; multi-cost or multi-target cards open a picker"));

    // HUD hints setting hides the reminder line deterministically.
    ui.settings.showHudHints = false;
    r2d::DrawList noHintsList;
    options.ui = ui;
    const play::PlaySceneResult noHints =
        play::buildPlayScene(snapshot, content, cache, noHintsList, options);
    EXPECT_FALSE(hasText(noHintsList, "Click a card to play"));
    EXPECT_NE(batchHash(list), batchHash(noHintsList));
    ui.settings.showHudHints = true;

    // In-progress Playing notices (e.g. opponent AI failures) render without
    // adding hit targets or changing playable geometry.
    ui.progress.notice = "Opponent AI failed: ai-action-limit";
    r2d::DrawList noticeList;
    options.ui = ui;
    const play::PlaySceneResult noticeScene =
        play::buildPlayScene(snapshot, content, cache, noticeList, options);
    EXPECT_TRUE(hasText(noticeList, "Opponent AI failed"));
    EXPECT_EQ(noticeScene.hitTargets.size(), scene.hitTargets.size());
    ui.progress.notice.clear();

    // Populated zone counts wrap inside the player panel instead of being
    // truncated; every zone token is present in the HUD text draws.
    duel::DuelState populated = duel;
    populated.players[0].board = {{301, "spark", 2}};
    populated.players[0].graveyard = {{302, "spark"}};
    populated.players[0].exile = {{303, "spark"}};
    populated.players[0].discard = {{304, "spark"}, {305, "spark"}};
    populated.players[0].sideboard = {{306, "spark"}};
    const play::PlaySceneSnapshot populatedSnapshot = play::capturePlayScene(project, populated);
    r2d::DrawList populatedList;
    options.ui = ui;
    play::buildPlayScene(populatedSnapshot, content, cache, populatedList, options);
    for (const char* token : {"board 1", "grave 1", "exile 1", "discard 2", "sb 1"}) {
        EXPECT_TRUE(hasText(populatedList, token)) << token;
    }
    int countsLines = 0;
    for (const r2d::TextDraw* text : textsIn(populatedList)) {
        const bool countsLine = text->text.find("hand 2") != std::string::npos ||
                                text->text.find("board 1") != std::string::npos ||
                                text->text.find("grave 1") != std::string::npos ||
                                text->text.find("exile 1") != std::string::npos;
        if (countsLine && text->color.r == 160 && text->color.g == 174 && text->color.b == 194) {
            ++countsLines;
            EXPECT_LE(text->text.size(), 47u);
        }
    }
    EXPECT_GE(countsLines, 2);  // wrapped across at least two lines

    // Menu HUD button opens the main menu; route the actual hit target.
    const play::PlaySceneHitTarget* menuHit =
        findRuntimeHit(scene.hitTargets, play::PlayUiControl::Menu);
    ASSERT_NE(menuHit, nullptr);
    play::PlayUiStep step =
        play::routePlayUiControl(project, ui, menuHit->uiControl, menuHit->uiValue);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(step.effect, play::PlayUiEffect::None);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);

    // Match-over HUD: result line + New Match / Main Menu buttons replace the
    // card/End Turn hits.
    ui.screen = play::PlayUiScreen::Playing;
    auto afterOne =
        duel::applyAction(duel, duel::DuelAction{duel::DuelActionType::EndTurn, "", 0}, project);
    ASSERT_TRUE(afterOne.has_value());
    auto afterTwo = duel::applyAction(
        *afterOne, duel::DuelAction{duel::DuelActionType::EndTurn, "", 0}, project);
    ASSERT_TRUE(afterTwo.has_value());
    const play::PlaySceneSnapshot overSnapshot = play::capturePlayScene(project, *afterTwo);
    ASSERT_TRUE(overSnapshot.matchOver);
    EXPECT_EQ(overSnapshot.outcome, "max_ticks");
    const std::uint64_t overChecksum = duel::stateChecksum(*afterTwo);
    r2d::DrawList overList;
    options.ui = ui;
    const play::PlaySceneResult over =
        play::buildPlayScene(overSnapshot, content, cache, overList, options);
    ASSERT_EQ(over.hitTargets.size(), 3u);  // HUD Menu + New Match + Main Menu.
    const play::PlaySceneHitTarget* newMatch =
        findRuntimeHit(over.hitTargets, play::PlayUiControl::NewMatch);
    const play::PlaySceneHitTarget* mainMenu =
        findRuntimeHit(over.hitTargets, play::PlayUiControl::MainMenu);
    ASSERT_NE(newMatch, nullptr);
    ASSERT_NE(mainMenu, nullptr);
    ASSERT_NE(findRuntimeHit(over.hitTargets, play::PlayUiControl::Menu), nullptr);
    EXPECT_TRUE(hasText(overList, "result: max_ticks"));

    step = play::routePlayUiControl(project, ui, newMatch->uiControl, newMatch->uiValue);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(step.effect, play::PlayUiEffect::StartMatch);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::Playing);
    step = play::routePlayUiControl(project, ui, mainMenu->uiControl, mainMenu->uiValue);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(step.effect, play::PlayUiEffect::None);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);
    step = play::routePlayUiControl(project, ui, newMatch->uiControl, newMatch->uiValue);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(duel::stateChecksum(*afterTwo), overChecksum);
    EXPECT_EQ(duel::stateChecksum(duel), checksum);
}

TEST(RuntimeUi, PlayerKeyRoutingAndDecklessGuards) {
    // Player keys route headlessly: Escape cancels a picker or returns to the
    // main menu (quitting on the main menu); Restart requests a fresh match and
    // leaves the screen for the adapter to commit to Playing on success.
    play::PlayUiState ui;
    ui.screen = play::PlayUiScreen::Playing;
    play::PlayUiKeyStep key = play::routePlayUiKey(ui, true, play::PlayUiKey::Escape);
    EXPECT_TRUE(key.pickerCancel);
    EXPECT_FALSE(key.quit);
    EXPECT_FALSE(key.screenChanged);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::Playing);

    key = play::routePlayUiKey(ui, false, play::PlayUiKey::Escape);
    EXPECT_TRUE(key.screenChanged);
    EXPECT_FALSE(key.pickerCancel);
    EXPECT_FALSE(key.quit);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);

    key = play::routePlayUiKey(ui, false, play::PlayUiKey::Escape);
    EXPECT_TRUE(key.quit);
    EXPECT_FALSE(key.screenChanged);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);

    ui.screen = play::PlayUiScreen::DeckSelect;
    key = play::routePlayUiKey(ui, false, play::PlayUiKey::Restart);
    EXPECT_TRUE(key.restartMatch);
    EXPECT_TRUE(key.pickerCancel);
    EXPECT_FALSE(key.screenChanged);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::DeckSelect);
    key = play::routePlayUiKey(ui, false, play::PlayUiKey::Escape);
    EXPECT_TRUE(key.screenChanged);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);
    ui.screen = play::PlayUiScreen::Settings;
    key = play::routePlayUiKey(ui, false, play::PlayUiKey::Escape);
    EXPECT_TRUE(key.screenChanged);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);

    // Deckless projects disable Start Match and reject start controls.
    core::Project emptyProject;
    emptyProject.name = "Empty";
    emptyProject.version = "0.1.0";
    play::PlayUiState emptyUi;
    emptyUi.screen = play::PlayUiScreen::MainMenu;
    play::PlayUiStep step =
        play::routePlayUiControl(emptyProject, emptyUi, play::PlayUiControl::StartMatch, 0);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(step.effect, play::PlayUiEffect::None);
    EXPECT_EQ(emptyUi.screen, play::PlayUiScreen::MainMenu);
    step = play::routePlayUiControl(emptyProject, emptyUi, play::PlayUiControl::OpenDeckSelect, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(emptyUi.screen, play::PlayUiScreen::DeckSelect);
    step = play::routePlayUiControl(emptyProject, emptyUi, play::PlayUiControl::StartMatch, 0);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(emptyUi.screen, play::PlayUiScreen::DeckSelect);

    r2d::NullDevice device;
    play::ImageTextureCache cache(device);
    play::PlaySceneContent content;
    content.project = &emptyProject;
    const play::PlaySceneSnapshot snapshot;
    play::PlaySceneOptions options;

    r2d::DrawList menuList;
    emptyUi.screen = play::PlayUiScreen::MainMenu;
    options.ui = emptyUi;
    const play::PlaySceneResult menu =
        play::buildPlayScene(snapshot, content, cache, menuList, options);
    // Tutorial / Deck Select / Settings / Quit; Start disabled.
    EXPECT_EQ(menu.hitTargets.size(), 4u);
    EXPECT_EQ(findRuntimeHit(menu.hitTargets, play::PlayUiControl::StartMatch), nullptr);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::OpenTutorial), nullptr);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::OpenDeckSelect), nullptr);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::OpenSettings), nullptr);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::Quit), nullptr);
    EXPECT_TRUE(hasText(menuList, "Start Match"));  // disabled label still drawn

    r2d::DrawList deckList;
    emptyUi.screen = play::PlayUiScreen::DeckSelect;
    options.ui = emptyUi;
    const play::PlaySceneResult deck =
        play::buildPlayScene(snapshot, content, cache, deckList, options);
    EXPECT_EQ(deck.hitTargets.size(), 1u);  // Back only; no rows, pager or Start Match.
    ASSERT_NE(findRuntimeHit(deck.hitTargets, play::PlayUiControl::Back), nullptr);
    EXPECT_EQ(findRuntimeHit(deck.hitTargets, play::PlayUiControl::StartMatch), nullptr);
    EXPECT_EQ(findRuntimeHit(deck.hitTargets, play::PlayUiControl::DeckPrevPage), nullptr);
    EXPECT_EQ(findRuntimeHit(deck.hitTargets, play::PlayUiControl::DeckNextPage), nullptr);
    EXPECT_TRUE(hasText(deckList, "(no decks)"));

    // Match-over HUD also disables New Match for a deckless snapshot while
    // keeping Main Menu/Menu controls available.
    play::PlaySceneSnapshot overSnapshot;
    overSnapshot.matchOver = true;
    overSnapshot.outcome = "max_ticks";
    emptyUi.screen = play::PlayUiScreen::Playing;
    options.ui = emptyUi;
    r2d::DrawList overList;
    const play::PlaySceneResult over =
        play::buildPlayScene(overSnapshot, content, cache, overList, options);
    EXPECT_EQ(over.hitTargets.size(), 2u);  // HUD Menu + Main Menu; New Match disabled.
    EXPECT_EQ(findRuntimeHit(over.hitTargets, play::PlayUiControl::NewMatch), nullptr);
    ASSERT_NE(findRuntimeHit(over.hitTargets, play::PlayUiControl::Menu), nullptr);
    ASSERT_NE(findRuntimeHit(over.hitTargets, play::PlayUiControl::MainMenu), nullptr);
}

TEST(RuntimeUi, ProfileCampaignCollectionAndLockedDeckScreens) {
    core::Project project = makeProject(16);
    core::CardDefinition sentinel("sentinel", "Sentinel", 1);
    sentinel.kind = "entity";
    sentinel.health = 2;
    project.cards.push_back(sentinel);
    core::Deck lockedDeck("locked-deck", {{"sentinel", 2}});
    project.decks.push_back(lockedDeck);

    duel::DuelConfig config = makeConfig();
    config.deckIds = {"aggro", "aggro"};
    auto created = duel::createDuel(project, config, 9);
    ASSERT_TRUE(created.has_value()) << created.error().toJSON().dump();
    const duel::DuelState duelState = *created;
    const std::uint64_t checksum = duel::stateChecksum(duelState);
    const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, duelState);

    play::PlayUiState ui;
    ui.screen = play::PlayUiScreen::MainMenu;
    ui.progress.playerName = "Ada";
    ui.progress.matchesPlayed = 2;
    ui.progress.matchesWon = 1;
    ui.progress.unlockedCards = 2;
    ui.progress.totalCards = 3;
    ui.progress.unlockedDecks = 1;
    ui.progress.totalDecks = 2;
    ui.progress.hasSave = true;
    ui.progress.hasCampaign = true;
    ui.progress.notice = "Stage completed: stage-0";
    ui.progress.lockedDeckIds = {"locked-deck"};
    for (std::size_t index = 0; index < 6; ++index) {
        play::PlayUiStage stage;
        stage.id = "stage-" + std::to_string(index);
        stage.name = "Stage " + std::to_string(index);
        stage.opponentDeckId = "aggro";
        stage.rewardsLabel = index == 0 ? "rewards: cards sentinel" : "no rewards";
        stage.completed = index == 0;
        stage.available = index == 1;
        ui.progress.stages.push_back(std::move(stage));
    }
    for (std::size_t index = 0; index < 9; ++index) {
        play::PlayUiCollectionEntry entry;
        entry.id = "card-" + std::to_string(index);
        entry.name = "Card " + std::to_string(index);
        entry.unlocked = index < 2;
        ui.progress.collection.push_back(std::move(entry));
    }
    play::initPlayUiState(ui, project, config);
    EXPECT_EQ(ui.playerDeckId, "aggro");
    EXPECT_EQ(ui.opponentDeckId, "aggro");

    r2d::NullDevice device;
    play::ImageTextureCache cache(device);
    play::PlaySceneContent content;
    content.project = &project;
    play::PlaySceneOptions options;
    const auto render = [&](r2d::DrawList& list) {
        options.ui = ui;
        return play::buildPlayScene(snapshot, content, cache, list, options);
    };

    // Main menu with a profile: Continue / Start / Deck Select / Campaign /
    // Collection / Settings / Quit and profile summary lines.
    r2d::DrawList menuList;
    const play::PlaySceneResult menu = render(menuList);
    EXPECT_EQ(menu.cardsDrawn, 0u);
    ASSERT_EQ(menu.hitTargets.size(), 8u);
    for (std::size_t i = 0; i < menu.hitTargets.size(); ++i) {
        const r2d::Rect& a = menu.hitTargets[i].rect;
        // All eight buttons fit above the notice (y=306) and footer (y=334).
        EXPECT_LE(a.y + a.height, 306.0f);
        for (std::size_t j = i + 1; j < menu.hitTargets.size(); ++j) {
            const r2d::Rect& b = menu.hitTargets[j].rect;
            const bool overlap = a.x < b.x + b.width && b.x < a.x + a.width &&
                                 a.y < b.y + b.height && b.y < a.y + a.height;
            EXPECT_FALSE(overlap);
        }
    }
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::ContinueMatch), nullptr);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::StartMatch), nullptr);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::OpenTutorial), nullptr);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::OpenDeckSelect), nullptr);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::OpenCampaign), nullptr);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::OpenCollection), nullptr);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::OpenSettings), nullptr);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::Quit), nullptr);
    EXPECT_TRUE(hasText(menuList, "Ada"));
    EXPECT_TRUE(hasText(menuList, "matches 2"));
    EXPECT_TRUE(hasText(menuList, "wins 1"));
    EXPECT_TRUE(hasText(menuList, "Cards 2/3"));
    EXPECT_TRUE(hasText(menuList, "Decks 1/2"));
    EXPECT_TRUE(hasText(menuList, "Campaign 1/6"));
    EXPECT_TRUE(hasText(menuList, "Stage completed: stage-0"));
    EXPECT_TRUE(hasText(menuList, "Continue"));
    EXPECT_TRUE(hasText(menuList, "Campaign"));
    EXPECT_TRUE(hasText(menuList, "Collection"));
    r2d::DrawList menuAgain;
    const play::PlaySceneResult menuSecond = render(menuAgain);
    EXPECT_EQ(batchHash(menuList), batchHash(menuAgain));
    ASSERT_EQ(menuSecond.hitTargets.size(), menu.hitTargets.size());

    // Stale/wrong-screen controls are ignored.
    play::PlayUiStep step =
        play::routePlayUiControl(project, ui, play::PlayUiControl::CampaignStage, 0);
    EXPECT_FALSE(step.handled);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::CollectionNextPage, 0);
    EXPECT_FALSE(step.handled);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::CampaignNextPage, 0);
    EXPECT_FALSE(step.handled);

    // Continue emits a load effect without changing the screen itself.
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::ContinueMatch, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(step.effect, play::PlayUiEffect::ContinueMatch);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);

    // Campaign screen: completed/available/locked rows, page 1/2 and paging.
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::OpenCampaign), nullptr);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::OpenCampaign, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::Campaign);
    r2d::DrawList campaignList;
    const play::PlaySceneResult campaignScene = render(campaignList);
    ASSERT_EQ(campaignScene.hitTargets.size(), 4u);  // 2 playable stages + Next + Back.
    ASSERT_NE(findRuntimeHit(campaignScene.hitTargets, play::PlayUiControl::CampaignStage, 0),
              nullptr);
    ASSERT_NE(findRuntimeHit(campaignScene.hitTargets, play::PlayUiControl::CampaignStage, 1),
              nullptr);
    EXPECT_EQ(findRuntimeHit(campaignScene.hitTargets, play::PlayUiControl::CampaignStage, 2),
              nullptr);
    ASSERT_NE(findRuntimeHit(campaignScene.hitTargets, play::PlayUiControl::CampaignNextPage),
              nullptr);
    EXPECT_EQ(findRuntimeHit(campaignScene.hitTargets, play::PlayUiControl::CampaignPrevPage),
              nullptr);
    ASSERT_NE(findRuntimeHit(campaignScene.hitTargets, play::PlayUiControl::Back), nullptr);
    EXPECT_TRUE(hasText(campaignList, "Stage 0 [completed]"));
    EXPECT_TRUE(hasText(campaignList, "Stage 1 [available]"));
    EXPECT_TRUE(hasText(campaignList, "Stage 2 [locked]"));
    EXPECT_TRUE(hasText(campaignList, "rewards: cards sentinel"));
    EXPECT_TRUE(hasText(campaignList, "no rewards"));
    EXPECT_TRUE(hasText(campaignList, "Replay"));
    EXPECT_TRUE(hasText(campaignList, "Play"));
    EXPECT_TRUE(hasText(campaignList, "Locked"));
    EXPECT_TRUE(hasText(campaignList, "page 1/2"));

    step = play::routePlayUiControl(project, ui, play::PlayUiControl::CampaignStage, 2);
    EXPECT_FALSE(step.handled);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::CampaignStage, 1);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(step.effect, play::PlayUiEffect::StartCampaignStage);
    EXPECT_EQ(step.stageId, "stage-1");
    EXPECT_EQ(ui.screen, play::PlayUiScreen::Campaign);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::CampaignNextPage, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.stagePage, 1u);
    r2d::DrawList campaignPageTwo;
    const play::PlaySceneResult campaignSecond = render(campaignPageTwo);
    ASSERT_EQ(campaignSecond.hitTargets.size(), 2u);  // Prev + Back; stage-5 locked.
    ASSERT_NE(findRuntimeHit(campaignSecond.hitTargets, play::PlayUiControl::CampaignPrevPage),
              nullptr);
    EXPECT_EQ(findRuntimeHit(campaignSecond.hitTargets, play::PlayUiControl::CampaignNextPage),
              nullptr);
    EXPECT_EQ(findRuntimeHit(campaignSecond.hitTargets, play::PlayUiControl::CampaignStage, 5),
              nullptr);
    EXPECT_TRUE(hasText(campaignPageTwo, "Stage 5 [locked]"));
    EXPECT_TRUE(hasText(campaignPageTwo, "page 2/2"));
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::CampaignPrevPage, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.stagePage, 0u);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::Back, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);

    // Collection screen: card unlock states, 8 cards per page, paging and Back.
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::OpenCollection, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::Collection);
    r2d::DrawList collectionList;
    const play::PlaySceneResult collectionScene = render(collectionList);
    ASSERT_EQ(collectionScene.hitTargets.size(), 2u);  // Next + Back.
    EXPECT_EQ(findRuntimeHit(collectionScene.hitTargets, play::PlayUiControl::CollectionPrevPage),
              nullptr);
    ASSERT_NE(findRuntimeHit(collectionScene.hitTargets, play::PlayUiControl::CollectionNextPage),
              nullptr);
    EXPECT_TRUE(hasText(collectionList, "2/3 cards unlocked"));
    EXPECT_TRUE(hasText(collectionList, "Card 0 (card-0)"));
    EXPECT_TRUE(hasText(collectionList, "unlocked"));
    EXPECT_TRUE(hasText(collectionList, "Card 7 (card-7)"));
    EXPECT_TRUE(hasText(collectionList, "locked"));
    EXPECT_FALSE(hasText(collectionList, "Card 8 (card-8)"));
    EXPECT_TRUE(hasText(collectionList, "page 1/2"));
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::CollectionNextPage, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.collectionPage, 1u);
    r2d::DrawList collectionPageTwo;
    const play::PlaySceneResult collectionSecond = render(collectionPageTwo);
    ASSERT_EQ(collectionSecond.hitTargets.size(), 2u);  // Prev + Back.
    ASSERT_NE(findRuntimeHit(collectionSecond.hitTargets, play::PlayUiControl::CollectionPrevPage),
              nullptr);
    EXPECT_EQ(findRuntimeHit(collectionSecond.hitTargets, play::PlayUiControl::CollectionNextPage),
              nullptr);
    EXPECT_TRUE(hasText(collectionPageTwo, "Card 8 (card-8)"));
    EXPECT_TRUE(hasText(collectionPageTwo, "page 2/2"));
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::Back, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);

    // Deck select disables/rejects locked decks; init/apply never select one.
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::OpenDeckSelect, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::DeckSelect);
    r2d::DrawList deckList;
    const play::PlaySceneResult deckScene = render(deckList);
    ASSERT_EQ(deckScene.hitTargets.size(), 4u);  // 2 unlocked rows + Back + Start Match.
    ASSERT_NE(findRuntimeHit(deckScene.hitTargets, play::PlayUiControl::DeckPlayer, 0), nullptr);
    EXPECT_EQ(findRuntimeHit(deckScene.hitTargets, play::PlayUiControl::DeckPlayer, 1), nullptr);
    EXPECT_EQ(findRuntimeHit(deckScene.hitTargets, play::PlayUiControl::DeckOpponent, 1), nullptr);
    ASSERT_NE(findRuntimeHit(deckScene.hitTargets, play::PlayUiControl::StartMatch), nullptr);
    EXPECT_TRUE(hasText(deckList, "locked-deck (2 cards) [locked]"));
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::DeckPlayer, 1);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(ui.playerDeckId, "aggro");
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::DeckOpponent, 1);
    EXPECT_FALSE(step.handled);
    EXPECT_EQ(ui.opponentDeckId, "aggro");
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::StartMatch, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(step.effect, play::PlayUiEffect::StartMatch);

    ui.playerDeckId = "locked-deck";
    ui.opponentDeckId = "locked-deck";
    play::initPlayUiState(ui, project, config);
    EXPECT_EQ(ui.playerDeckId, "aggro");
    EXPECT_EQ(ui.opponentDeckId, "aggro");
    ui.playerDeckId = "locked-deck";
    const duel::DuelConfig applied = play::applyPlayUiDecks(config, project, ui);
    EXPECT_EQ(applied.deckIds[0], "aggro");  // locked selection keeps base config
    EXPECT_TRUE(play::isDeckLocked(ui, "locked-deck"));
    EXPECT_TRUE(play::hasPlayableDeck(project, ui));

    // All decks locked: no playable deck, Start/NewMatch rejected/disabled,
    // locked selection repairs to empty, and Continue is hidden without a save.
    ui.progress.lockedDeckIds = {"aggro", "locked-deck"};
    ui.progress.hasSave = false;
    ui.playerDeckId = "aggro";
    ui.opponentDeckId = "aggro";
    ui.progress.unlockedDecks = 0;
    play::initPlayUiState(ui, project, config);
    EXPECT_TRUE(ui.playerDeckId.empty());
    EXPECT_TRUE(ui.opponentDeckId.empty());
    EXPECT_FALSE(play::hasPlayableDeck(project, ui));
    ui.screen = play::PlayUiScreen::MainMenu;
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::ContinueMatch, 0);
    EXPECT_FALSE(step.handled);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::StartMatch, 0);
    EXPECT_FALSE(step.handled);
    r2d::DrawList lockedMenuList;
    const play::PlaySceneResult lockedMenu = render(lockedMenuList);
    EXPECT_EQ(findRuntimeHit(lockedMenu.hitTargets, play::PlayUiControl::StartMatch), nullptr);
    EXPECT_EQ(findRuntimeHit(lockedMenu.hitTargets, play::PlayUiControl::ContinueMatch), nullptr);
    EXPECT_TRUE(hasText(lockedMenuList, "Start Match"));
    ui.screen = play::PlayUiScreen::DeckSelect;
    r2d::DrawList allLockedDeckList;
    const play::PlaySceneResult allLockedDeck = render(allLockedDeckList);
    ASSERT_EQ(allLockedDeck.hitTargets.size(), 1u);  // Back only.
    EXPECT_EQ(findRuntimeHit(allLockedDeck.hitTargets, play::PlayUiControl::StartMatch), nullptr);
    EXPECT_TRUE(hasText(allLockedDeckList, "locked-deck (2 cards) [locked]"));
    ui.screen = play::PlayUiScreen::Playing;
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::NewMatch, 0);
    EXPECT_FALSE(step.handled);

    // Match-over HUD disables New Match when all decks are locked and shows
    // the reward notice in the Playing screen (not only on the main menu).
    play::PlaySceneSnapshot overSnapshot = snapshot;
    overSnapshot.matchOver = true;
    overSnapshot.outcome = "max_ticks";
    ui.progress.notice = "Stage completed: stage-1 | cards: mend | decks: unlocked";
    r2d::DrawList lockedOverList;
    options.ui = ui;
    const play::PlaySceneResult lockedOver =
        play::buildPlayScene(overSnapshot, content, cache, lockedOverList, options);
    EXPECT_EQ(findRuntimeHit(lockedOver.hitTargets, play::PlayUiControl::NewMatch), nullptr);
    ASSERT_NE(findRuntimeHit(lockedOver.hitTargets, play::PlayUiControl::MainMenu), nullptr);
    EXPECT_TRUE(hasText(lockedOverList, "Stage completed: stage-1"));

    // Campaign rows with a locked fixed player_deck (or no playable deck at
    // all) are disabled ("No Deck") and rejected by the control route.
    play::PlayUiState lockedStageUi;
    lockedStageUi.screen = play::PlayUiScreen::Campaign;
    lockedStageUi.progress.hasCampaign = true;
    lockedStageUi.progress.lockedDeckIds = {"locked-deck"};
    play::PlayUiStage fixedStage;
    fixedStage.id = "fixed-stage";
    fixedStage.name = "Fixed Stage";
    fixedStage.opponentDeckId = "aggro";
    fixedStage.playerDeckId = "locked-deck";
    fixedStage.available = true;
    lockedStageUi.progress.stages.push_back(fixedStage);
    r2d::DrawList lockedStageList;
    options.ui = lockedStageUi;
    const play::PlaySceneResult lockedStageScene =
        play::buildPlayScene(snapshot, content, cache, lockedStageList, options);
    EXPECT_EQ(findRuntimeHit(lockedStageScene.hitTargets, play::PlayUiControl::CampaignStage, 0),
              nullptr);
    EXPECT_TRUE(hasText(lockedStageList, "No Deck"));
    step = play::routePlayUiControl(project, lockedStageUi, play::PlayUiControl::CampaignStage, 0);
    EXPECT_FALSE(step.handled);

    lockedStageUi.progress.lockedDeckIds = {"aggro", "locked-deck"};
    lockedStageUi.progress.stages[0].playerDeckId.clear();
    r2d::DrawList allLockedStageList;
    const play::PlaySceneResult allLockedStageScene =
        play::buildPlayScene(snapshot, content, cache, allLockedStageList, options);
    EXPECT_EQ(findRuntimeHit(allLockedStageScene.hitTargets, play::PlayUiControl::CampaignStage, 0),
              nullptr);
    EXPECT_TRUE(hasText(allLockedStageList, "No Deck"));
    step = play::routePlayUiControl(project, lockedStageUi, play::PlayUiControl::CampaignStage, 0);
    EXPECT_FALSE(step.handled);
    options.ui = ui;

    // Escape returns from Campaign/Collection to the main menu.
    ui.screen = play::PlayUiScreen::Campaign;
    play::PlayUiKeyStep key = play::routePlayUiKey(ui, false, play::PlayUiKey::Escape);
    EXPECT_TRUE(key.screenChanged);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);
    ui.screen = play::PlayUiScreen::Collection;
    key = play::routePlayUiKey(ui, false, play::PlayUiKey::Escape);
    EXPECT_TRUE(key.screenChanged);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);

    // Presentation-only guards never mutate the duel state.
    EXPECT_EQ(duel::stateChecksum(duelState), checksum);
}

TEST(RuntimeUi, TutorialScreenAndOnboardingFlow) {
    core::Project project = makeProject(16);
    duel::DuelConfig config = makeConfig();
    auto created = duel::createDuel(project, config, 11);
    ASSERT_TRUE(created.has_value()) << created.error().toJSON().dump();
    const duel::DuelState duelState = *created;
    const std::uint64_t checksum = duel::stateChecksum(duelState);
    const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, duelState);

    play::PlayUiState ui;
    ui.screen = play::PlayUiScreen::MainMenu;
    play::initPlayUiState(ui, project, config);
    EXPECT_FALSE(ui.tutorial.completed);
    EXPECT_FALSE(ui.tutorial.active);
    EXPECT_EQ(ui.tutorial.step, play::PlayUiTutorialStep::None);

    EXPECT_EQ(play::kTutorialPageCount, 4u);
    EXPECT_EQ(play::tutorialPageTitle(0), "Goal and turn basics");
    EXPECT_EQ(play::tutorialPageTitle(play::kTutorialPageCount + 3), "Practice and progression");
    EXPECT_FALSE(play::tutorialPageBody(1).empty());
    EXPECT_NE(play::tutorialPageBody(0).find("mana ceiling"), std::string_view::npos);
    EXPECT_NE(play::tutorialPageBody(2).find("Playing a card from your main phase ends your turn"),
              std::string_view::npos);
    EXPECT_NE(play::tutorialPageBody(3).find("Practice does not change profile stats or unlocks"),
              std::string_view::npos);
    EXPECT_EQ(play::tutorialCoachText(play::PlayUiTutorialStep::None), "");
    EXPECT_EQ(play::tutorialCoachText(play::PlayUiTutorialStep::PlayCard),
              "Click a highlighted card in your hand, or End Turn.");
    EXPECT_FALSE(play::tutorialCoachText(play::PlayUiTutorialStep::OpponentTurn).empty());

    r2d::NullDevice device;
    play::ImageTextureCache cache(device);
    play::PlaySceneContent content;
    content.project = &project;
    play::PlaySceneOptions options;
    const auto render = [&](r2d::DrawList& list) {
        options.ui = ui;
        return play::buildPlayScene(snapshot, content, cache, list, options);
    };

    // First-run MainMenu shows the Tutorial button and onboarding hint.
    r2d::DrawList menuList;
    const play::PlaySceneResult menu = render(menuList);
    ASSERT_NE(findRuntimeHit(menu.hitTargets, play::PlayUiControl::OpenTutorial), nullptr);
    EXPECT_TRUE(hasText(menuList, "New here? Open Tutorial to learn the basics."));
    EXPECT_EQ(findRuntimeHit(menu.hitTargets, play::PlayUiControl::StartTutorialMatch), nullptr);

    // Wrong-screen tutorial controls are ignored.
    play::PlayUiStep step =
        play::routePlayUiControl(project, ui, play::PlayUiControl::TutorialNextPage, 0);
    EXPECT_FALSE(step.handled);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::StartTutorialMatch, 0);
    EXPECT_FALSE(step.handled);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::TutorialExit, 0);
    EXPECT_FALSE(step.handled);

    step = play::routePlayUiControl(project, ui, play::PlayUiControl::OpenTutorial, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::Tutorial);
    r2d::DrawList tutorialList;
    const play::PlaySceneResult tutorial = render(tutorialList);
    ASSERT_EQ(tutorial.hitTargets.size(), 4u);  // Back, Next, Done, Start Practice.
    EXPECT_EQ(findRuntimeHit(tutorial.hitTargets, play::PlayUiControl::TutorialPrevPage), nullptr);
    ASSERT_NE(findRuntimeHit(tutorial.hitTargets, play::PlayUiControl::TutorialNextPage), nullptr);
    ASSERT_NE(findRuntimeHit(tutorial.hitTargets, play::PlayUiControl::FinishTutorial), nullptr);
    ASSERT_NE(findRuntimeHit(tutorial.hitTargets, play::PlayUiControl::StartTutorialMatch),
              nullptr);
    ASSERT_NE(findRuntimeHit(tutorial.hitTargets, play::PlayUiControl::Back), nullptr);
    for (std::size_t i = 0; i < tutorial.hitTargets.size(); ++i) {
        const r2d::Rect& a = tutorial.hitTargets[i].rect;
        EXPECT_GE(a.x, 0.0f);
        EXPECT_GE(a.y, 0.0f);
        EXPECT_LE(a.x + a.width, 640.0f);
        EXPECT_LE(a.y + a.height, 360.0f);
        for (std::size_t j = i + 1; j < tutorial.hitTargets.size(); ++j) {
            const r2d::Rect& b = tutorial.hitTargets[j].rect;
            const bool overlap = a.x < b.x + b.width && b.x < a.x + a.width &&
                                 a.y < b.y + b.height && b.y < a.y + a.height;
            EXPECT_FALSE(overlap);
        }
    }
    EXPECT_TRUE(hasText(tutorialList, "Tutorial"));
    EXPECT_TRUE(hasText(tutorialList, "onboarding in progress"));
    EXPECT_TRUE(hasText(tutorialList, "Goal and turn basics"));
    EXPECT_TRUE(hasText(tutorialList, "page 1/4"));
    EXPECT_TRUE(hasText(tutorialList, "Start Practice"));
    r2d::DrawList tutorialAgain;
    const play::PlaySceneResult tutorialSecond = render(tutorialAgain);
    EXPECT_EQ(batchHash(tutorialList), batchHash(tutorialAgain));
    EXPECT_EQ(tutorialSecond.hitTargets.size(), tutorial.hitTargets.size());

    // Paging via routed controls advances the lesson and respects bounds.
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::TutorialNextPage, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.tutorial.page, 1u);
    EXPECT_TRUE(
        play::routePlayUiControl(project, ui, play::PlayUiControl::TutorialPrevPage, 0).handled);
    EXPECT_EQ(ui.tutorial.page, 0u);
    EXPECT_FALSE(
        play::routePlayUiControl(project, ui, play::PlayUiControl::TutorialPrevPage, 0).handled);
    while (ui.tutorial.page + 1 < play::kTutorialPageCount) {
        ASSERT_TRUE(play::routePlayUiControl(project, ui, play::PlayUiControl::TutorialNextPage, 0)
                        .handled);
    }
    EXPECT_EQ(ui.tutorial.page, play::kTutorialPageCount - 1);
    EXPECT_FALSE(
        play::routePlayUiControl(project, ui, play::PlayUiControl::TutorialNextPage, 0).handled);
    r2d::DrawList lastPageList;
    const play::PlaySceneResult lastPage = render(lastPageList);
    EXPECT_EQ(findRuntimeHit(lastPage.hitTargets, play::PlayUiControl::TutorialNextPage), nullptr);
    ASSERT_NE(findRuntimeHit(lastPage.hitTargets, play::PlayUiControl::TutorialPrevPage), nullptr);
    EXPECT_TRUE(hasText(lastPageList, "Practice and progression"));
    EXPECT_TRUE(hasText(lastPageList, "page 4/4"));

    // Start Practice requests an adapter effect without changing the screen.
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::StartTutorialMatch, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(step.effect, play::PlayUiEffect::StartTutorialMatch);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::Tutorial);

    // Back returns to the menu without completing onboarding.
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::Back, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);
    EXPECT_FALSE(ui.tutorial.completed);

    // Done marks onboarding complete and returns to the menu; hint disappears.
    ASSERT_TRUE(
        play::routePlayUiControl(project, ui, play::PlayUiControl::OpenTutorial, 0).handled);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::FinishTutorial, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(step.effect, play::PlayUiEffect::None);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);
    EXPECT_TRUE(ui.tutorial.completed);
    r2d::DrawList completedMenuList;
    render(completedMenuList);
    EXPECT_FALSE(hasText(completedMenuList, "New here? Open Tutorial"));
    EXPECT_TRUE(hasText(completedMenuList, "runtime UI: menu / HUD / profile / campaign"));

    // Escape from Tutorial returns to the menu without changing completion.
    ui.tutorial.completed = false;
    ASSERT_TRUE(
        play::routePlayUiControl(project, ui, play::PlayUiControl::OpenTutorial, 0).handled);
    play::PlayUiKeyStep key = play::routePlayUiKey(ui, false, play::PlayUiKey::Escape);
    EXPECT_TRUE(key.screenChanged);
    EXPECT_FALSE(key.quit);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);
    EXPECT_FALSE(ui.tutorial.completed);

    // Deckless projects disable and reject Start Practice.
    core::Project emptyProject;
    emptyProject.name = "Empty";
    emptyProject.version = "0.1.0";
    play::PlayUiState emptyUi;
    emptyUi.screen = play::PlayUiScreen::Tutorial;
    step =
        play::routePlayUiControl(emptyProject, emptyUi, play::PlayUiControl::StartTutorialMatch, 0);
    EXPECT_FALSE(step.handled);
    play::PlaySceneOptions emptyOptions;
    emptyOptions.ui = emptyUi;
    const play::PlaySceneSnapshot emptySnapshot;
    play::PlaySceneContent emptyContent;
    r2d::DrawList emptyTutorialList;
    const play::PlaySceneResult emptyTutorial =
        play::buildPlayScene(emptySnapshot, emptyContent, cache, emptyTutorialList, emptyOptions);
    EXPECT_EQ(findRuntimeHit(emptyTutorial.hitTargets, play::PlayUiControl::StartTutorialMatch),
              nullptr);
    EXPECT_TRUE(hasText(emptyTutorialList, "Start Practice"));
    EXPECT_EQ(duel::stateChecksum(duelState), checksum);
}

TEST(RuntimeUi, TutorialPracticeCoachTransitionsAndExit) {
    core::Project project = makeProject(16);
    duel::DuelConfig config = makeConfig();
    auto created = duel::createDuel(project, config, 5);
    ASSERT_TRUE(created.has_value()) << created.error().toJSON().dump();
    const duel::DuelState duelState = *created;
    const std::uint64_t checksum = duel::stateChecksum(duelState);

    play::PlayUiState ui;
    ui.screen = play::PlayUiScreen::MainMenu;
    play::initPlayUiState(ui, project, config);
    // State helpers are no-ops unless a practice match is active.
    play::notePlayUiTutorialCardPlayed(ui);
    play::notePlayUiTutorialEndTurn(ui);
    play::notePlayUiTutorialHumanTurn(ui);
    EXPECT_FALSE(ui.tutorial.active);
    EXPECT_EQ(ui.tutorial.step, play::PlayUiTutorialStep::None);
    EXPECT_FALSE(ui.tutorial.completed);

    play::beginPlayUiTutorialPractice(ui);
    EXPECT_TRUE(ui.tutorial.active);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::Playing);
    EXPECT_EQ(ui.tutorial.step, play::PlayUiTutorialStep::PlayCard);

    r2d::NullDevice device;
    play::ImageTextureCache cache(device);
    play::PlaySceneContent content;
    content.project = &project;
    play::PlaySceneOptions options;
    const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, duelState);
    const auto render = [&](r2d::DrawList& list) {
        options.ui = ui;
        return play::buildPlayScene(snapshot, content, cache, list, options);
    };

    // Each coach step renders deterministically with the TutorialExit hit.
    const auto expectCoach = [&](play::PlayUiTutorialStep step) {
        ui.tutorial.step = step;
        r2d::DrawList list;
        const play::PlaySceneResult result = render(list);
        EXPECT_NE(findRuntimeHit(result.hitTargets, play::PlayUiControl::TutorialExit), nullptr);
        std::string combined;
        for (const r2d::TextDraw* draw : textsIn(list)) {
            if (!combined.empty()) combined += ' ';
            combined += draw->text;
        }
        EXPECT_NE(combined.find("Tutorial: " + std::string(play::tutorialCoachText(step))),
                  std::string::npos);
        r2d::DrawList again;
        render(again);
        EXPECT_EQ(batchHash(list), batchHash(again));
        return result.hitTargets.size();
    };
    const std::size_t activeHits = expectCoach(play::PlayUiTutorialStep::PlayCard);
    EXPECT_EQ(activeHits, 4u);  // Card + EndTurn + Menu + TutorialExit.
    EXPECT_EQ(expectCoach(play::PlayUiTutorialStep::OpponentTurn), activeHits);
    EXPECT_EQ(expectCoach(play::PlayUiTutorialStep::Finish), activeHits);
    EXPECT_EQ(duel::stateChecksum(duelState), checksum);
    ui.tutorial.step = play::PlayUiTutorialStep::PlayCard;

    // Coach state machine: a main-phase card play auto-completes the turn once
    // effects resolve, so PlayCard -> OpponentTurn -> Finish (human main phase).
    play::notePlayUiTutorialCardPlayed(ui);
    EXPECT_EQ(ui.tutorial.step, play::PlayUiTutorialStep::OpponentTurn);
    play::notePlayUiTutorialCardPlayed(ui);  // response plays do not skip opponent turn
    EXPECT_EQ(ui.tutorial.step, play::PlayUiTutorialStep::OpponentTurn);
    play::notePlayUiTutorialEndTurn(ui);  // no End Turn transition during opponent turn
    EXPECT_EQ(ui.tutorial.step, play::PlayUiTutorialStep::OpponentTurn);
    play::notePlayUiTutorialHumanTurn(ui);
    EXPECT_EQ(ui.tutorial.step, play::PlayUiTutorialStep::Finish);
    play::notePlayUiTutorialCardPlayed(ui);
    EXPECT_EQ(ui.tutorial.step, play::PlayUiTutorialStep::Finish);

    // TutorialExit leaves practice without marking completion and opens Tutorial.
    r2d::DrawList exitList;
    const play::PlaySceneResult exitScene = render(exitList);
    const play::PlaySceneHitTarget* exitHit =
        findRuntimeHit(exitScene.hitTargets, play::PlayUiControl::TutorialExit);
    ASSERT_NE(exitHit, nullptr);
    play::PlayUiStep step =
        play::routePlayUiControl(project, ui, exitHit->uiControl, exitHit->uiValue);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::Tutorial);
    EXPECT_FALSE(ui.tutorial.active);
    EXPECT_EQ(ui.tutorial.step, play::PlayUiTutorialStep::None);
    EXPECT_FALSE(ui.tutorial.completed);

    // Finishing practice marks completion; exiting early does not.
    play::beginPlayUiTutorialPractice(ui);
    play::finishPlayUiTutorialPractice(ui);
    EXPECT_FALSE(ui.tutorial.active);
    EXPECT_EQ(ui.tutorial.step, play::PlayUiTutorialStep::None);
    EXPECT_TRUE(ui.tutorial.completed);
    play::beginPlayUiTutorialPractice(ui);
    play::exitPlayUiTutorialPractice(ui);
    EXPECT_TRUE(ui.tutorial.completed);
    EXPECT_FALSE(ui.tutorial.active);

    // End Turn without a card still advances from PlayCard to OpponentTurn;
    // NewMatch clears active practice when it requests a fresh match.
    play::beginPlayUiTutorialPractice(ui);
    play::notePlayUiTutorialEndTurn(ui);
    EXPECT_EQ(ui.tutorial.step, play::PlayUiTutorialStep::OpponentTurn);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::NewMatch, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(step.effect, play::PlayUiEffect::StartMatch);
    EXPECT_FALSE(ui.tutorial.active);
    EXPECT_EQ(ui.tutorial.step, play::PlayUiTutorialStep::None);

    // initPlayUiState leaves tutorial state untouched, and Menu/Escape while
    // practicing clear active state while keeping completion.
    ui.tutorial.completed = false;
    ui.tutorial.page = 2;
    play::beginPlayUiTutorialPractice(ui);
    play::initPlayUiState(ui, project, config);
    EXPECT_EQ(ui.tutorial.page, 2u);
    EXPECT_TRUE(ui.tutorial.active);
    EXPECT_EQ(ui.tutorial.step, play::PlayUiTutorialStep::PlayCard);
    step = play::routePlayUiControl(project, ui, play::PlayUiControl::Menu, 0);
    EXPECT_TRUE(step.handled);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);
    EXPECT_FALSE(ui.tutorial.active);
    EXPECT_EQ(ui.tutorial.step, play::PlayUiTutorialStep::None);
    EXPECT_FALSE(ui.tutorial.completed);
    EXPECT_EQ(ui.tutorial.page, 2u);
    play::beginPlayUiTutorialPractice(ui);
    play::PlayUiKeyStep key = play::routePlayUiKey(ui, false, play::PlayUiKey::Escape);
    EXPECT_TRUE(key.screenChanged);
    EXPECT_EQ(ui.screen, play::PlayUiScreen::MainMenu);
    EXPECT_FALSE(ui.tutorial.active);
    EXPECT_EQ(ui.tutorial.step, play::PlayUiTutorialStep::None);
    EXPECT_FALSE(ui.tutorial.completed);
    EXPECT_EQ(duel::stateChecksum(duelState), checksum);
}

TEST(RuntimeUi, TutorialCoachHidesDuringPickerAndLayoutsStayDisjoint) {
    const core::Project project = makePickerProject();
    duel::DuelState duel = makePickerDuel(project);
    duel.players[0].hand = {{101, "lash"}, {102, "greed"}};
    duel.players[1].board = {{201, "golem", 3}, {202, "golem", 3}};
    const std::uint64_t checksum = duel::stateChecksum(duel);
    const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, duel);

    r2d::NullDevice device;
    play::ImageTextureCache cache(device);
    play::PlaySceneContent content;
    content.project = &project;
    play::PlayUiState ui;
    ui.screen = play::PlayUiScreen::Playing;
    const duel::DuelConfig pickerConfig = makeConfig();
    play::initPlayUiState(ui, project, pickerConfig);
    play::beginPlayUiTutorialPractice(ui);

    play::PlayPicker picker;
    ASSERT_TRUE(play::clickPlayCard(project, duel, picker, 101).handled);
    ASSERT_EQ(picker.stage, play::PlayPickerStage::ChoosingMode);

    play::PlaySceneOptions options;
    options.ui = ui;
    options.picker = picker;
    r2d::DrawList modeList;
    const play::PlaySceneResult modeScene =
        play::buildPlayScene(snapshot, content, cache, modeList, options);
    EXPECT_EQ(findRuntimeHit(modeScene.hitTargets, play::PlayUiControl::TutorialExit), nullptr);
    for (const play::PlaySceneHitTarget& hit : modeScene.hitTargets) {
        if (hit.kind == play::PlaySceneHitKind::RuntimeUi) {
            EXPECT_EQ(hit.uiControl, play::PlayUiControl::Menu);
        }
    }

    ASSERT_TRUE(play::choosePlayMode(project, duel, picker, false).handled);
    ASSERT_EQ(picker.stage, play::PlayPickerStage::ChoosingTarget);
    options.picker = picker;
    r2d::DrawList targetList;
    const play::PlaySceneResult targetScene =
        play::buildPlayScene(snapshot, content, cache, targetList, options);
    EXPECT_EQ(findRuntimeHit(targetScene.hitTargets, play::PlayUiControl::TutorialExit), nullptr);
    const play::PlaySceneHitTarget* cancel =
        findHit(targetScene.hitTargets, play::PlaySceneHitKind::PlayCancel);
    ASSERT_NE(cancel, nullptr);
    const auto overlaps = [](const r2d::Rect& a, const r2d::Rect& b) {
        return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height &&
               b.y < a.y + a.height;
    };
    for (const play::PlaySceneHitTarget& hit : targetScene.hitTargets) {
        if (hit.kind == play::PlaySceneHitKind::RuntimeUi) {
            EXPECT_FALSE(overlaps(hit.rect, cancel->rect));
            EXPECT_EQ(hit.uiControl, play::PlayUiControl::Menu);
        }
    }
    EXPECT_EQ(duel::stateChecksum(duel), checksum);
}

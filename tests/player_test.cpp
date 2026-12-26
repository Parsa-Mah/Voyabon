// voyabon-player - headless player model tests (Phase 10 P10.1).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

#include "voyabon/hash.hpp"
#include "voyabon/player.hpp"
#include "voyabon/replay.hpp"

namespace {

namespace fs = std::filesystem;
namespace core = voyabon::core;
namespace duel = voyabon::duel;
namespace player = voyabon::player;
namespace replay = voyabon::replay;

fs::path sourceProject() {
    return fs::path(VOYABON_SOURCE_DIR) / "projects" / "cardforge";
}

fs::path freshTempDir(const std::string& tag) {
    const fs::path root =
        fs::temp_directory_path() / ("voyabon-player-test-" + tag);
    std::error_code error;
    fs::remove_all(root, error);
    fs::create_directories(root, error);
    return root;
}

void writeFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

fs::path copyCardForge(const std::string& tag) {
    const fs::path root = freshTempDir(tag);
    fs::copy(sourceProject(), root / "cardforge",
             fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    return root / "cardforge";
}

fs::path makeMinimalProject(const std::string& tag, const std::string& cardVisual = {}) {
    const fs::path root = freshTempDir(tag) / "minimal";
    writeFile(root / "project.json", R"({ "name": "PlayerTest", "version": "0.1.0" })");
    writeFile(root / "match_config.json", R"({ "players": 2, "max_ticks": 16 })");
    writeFile(root / "duel.json",
              R"({ "hp": 20, "starting_hand": 2, "draw_per_turn": 1,
                   "deck_ids": ["aggro", "aggro"] })");
    std::string cardJson = R"({ "id": "spark", "name": "Spark", "cost": 1,
        "effects": [ { "type": "damage", "payload": { "amount": 2 } } ])";
    if (!cardVisual.empty()) cardJson += ", " + cardVisual;
    cardJson += " }";
    writeFile(root / "cards" / "spark.json", cardJson);
    writeFile(root / "decks" / "aggro.json",
              R"({ "id": "aggro", "cards": [ { "card": "spark", "quantity": 4 } ] })");
    return root;
}

}  // namespace

TEST(Player, LoadsShowcaseProject) {
    const auto loaded = player::loadPlayerProject(sourceProject());
    ASSERT_TRUE(loaded.valid)
        << (loaded.errors.empty() ? "invalid" : loaded.errors.front().message);
    ASSERT_TRUE(loaded.project.has_value());
    ASSERT_TRUE(loaded.config.has_value());
    EXPECT_EQ(loaded.project->name, "CardForge");
    EXPECT_TRUE(loaded.packageRoot.empty());
    EXPECT_EQ(loaded.path, sourceProject());
}

TEST(Player, MissingDuelIsStructuredError) {
    const fs::path project = copyCardForge("missing-duel");
    fs::remove(project / "duel.json");
    const auto loaded = player::loadPlayerProject(project);
    EXPECT_FALSE(loaded.valid);
    bool found = false;
    for (const auto& error : loaded.errors) {
        if (error.code == "missing-duel-config") found = true;
    }
    EXPECT_TRUE(found);
}

TEST(Player, MissingAssetIsStructuredError) {
    const fs::path project =
        makeMinimalProject("missing-asset", R"("visual": { "art": "not-here" })");
    const auto loaded = player::loadPlayerProject(project);
    EXPECT_FALSE(loaded.valid);
    bool found = false;
    for (const auto& error : loaded.errors) {
        if (error.code == "missing-asset") found = true;
    }
    EXPECT_TRUE(found);
}

TEST(Player, SidecarWithoutBinaryIsStructuredError) {
    const fs::path project =
        makeMinimalProject("missing-binary", R"("visual": { "art": "art1" })");
    writeFile(project / "assets" / "images" / "art1.png.meta.json",
              R"({ "format_version": 1, "id": "art1", "kind": "image",
                   "file": "assets/images/art1.png", "content_hash": "0x0000000000000000",
                   "bytes": 1, "image": { "format": "png", "width": 1, "height": 1,
                   "channels": 4 } })");
    const auto loaded = player::loadPlayerProject(project);
    EXPECT_FALSE(loaded.valid);
    bool found = false;
    for (const auto& error : loaded.errors) {
        if (error.code == "missing-asset") found = true;
    }
    EXPECT_TRUE(found);
}

TEST(Player, PackageDirectoryAutoDetection) {
    const fs::path project = copyCardForge("package");
    const fs::path packageRoot = freshTempDir("package-root");
    fs::copy(project, packageRoot / "project",
             fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    writeFile(packageRoot / "build-manifest.json",
              R"({ "format_version": 1, "engine_version": "1.0.0",
                   "layout": { "player": "bin/voyabon-player", "project": "project" } })");
    EXPECT_EQ(player::resolveProjectRoot(packageRoot), packageRoot / "project");
    const auto loaded = player::loadPlayerProject(packageRoot);
    ASSERT_TRUE(loaded.valid)
        << (loaded.errors.empty() ? "invalid" : loaded.errors.front().message);
    EXPECT_EQ(loaded.packageRoot, packageRoot);
    EXPECT_EQ(loaded.path, packageRoot / "project");
}

TEST(Player, PlayStateUsesRulesApiAndAdvancesTicks) {
    const auto loaded = player::loadPlayerProject(sourceProject());
    ASSERT_TRUE(loaded.valid);
    ASSERT_TRUE(loaded.project.has_value());
    ASSERT_TRUE(loaded.config.has_value());

    player::PlayerState state;
    ASSERT_TRUE(player::beginMatch(state, *loaded.project, *loaded.config));
    EXPECT_EQ(state.duel.tickCount, 0u);
    EXPECT_FALSE(state.matchOver);
    const auto actions = player::legalActions(state);
    ASSERT_FALSE(actions.empty());

    const auto action = duel::chooseAction(state.duel, *loaded.project);
    ASSERT_TRUE(player::applyPlayerAction(state, action));
    EXPECT_EQ(state.duel.tickCount, 1u);
    EXPECT_EQ(state.log.size(), 1u);
    EXPECT_TRUE(state.error.empty());

    // Illegal actions are rejected with a structured UI error, not a crash.
    duel::DuelAction unknown{duel::DuelActionType::PlayCard, "no-such-card", 999999};
    EXPECT_FALSE(player::applyPlayerAction(state, unknown));
    EXPECT_EQ(state.duel.tickCount, 1u);
    EXPECT_FALSE(state.error.empty());
}

TEST(Player, InstantResponseAndPassPriorityAreLogged) {
    core::Project project;
    project.name = "PlayerInteraction";
    project.version = "0.1.0";
    project.matchConfig = core::MatchConfig{2, 32};
    core::CardDefinition bolt("bolt", "Bolt", 0,
                              {core::EffectRecord("damage", nlohmann::json{{"amount", 2}})});
    core::CardDefinition ward("ward", "Ward", 0,
                              {core::EffectRecord("heal", nlohmann::json{{"amount", 3}})});
    ward.timing = "instant";
    project.cards = {bolt, ward};
    project.decks = {core::Deck("deck-a", {{"bolt", 4}}),
                     core::Deck("deck-b", {{"ward", 4}})};
    duel::DuelConfig config;
    config.hp = 10;
    config.startingHand = 1;
    config.drawPerTurn = 0;
    config.startingMana = 0;
    config.manaPerTurn = 0;
    config.manaCap = 1;
    config.deckIds = {"deck-a", "deck-b"};

    player::PlayerState state;
    ASSERT_TRUE(player::beginMatch(state, project, config, 23));
    const duel::DuelAction playBolt{
        duel::DuelActionType::PlayCard,
        state.duel.players[0].hand[0].cardId,
        state.duel.players[0].hand[0].instanceId};
    ASSERT_TRUE(player::applyPlayerAction(state, playBolt));
    ASSERT_EQ(state.log.size(), 1u);
    EXPECT_EQ(state.log[0].action, "play");
    EXPECT_EQ(state.log[0].player, "player-1");
    ASSERT_FALSE(state.duel.stack.empty());

    const auto actions = player::legalActions(state);
    bool sawPass = false;
    bool sawWard = false;
    duel::DuelAction wardAction;
    for (const auto& action : actions) {
        if (action.type == duel::DuelActionType::PassPriority) sawPass = true;
        if (action.type == duel::DuelActionType::PlayCard && action.cardId == "ward") {
            sawWard = true;
            wardAction = action;
        }
    }
    EXPECT_TRUE(sawPass);
    EXPECT_TRUE(sawWard);
    EXPECT_EQ(duel::chooseAction(state.duel, project).type,
              duel::DuelActionType::PassPriority);

    ASSERT_TRUE(player::applyPlayerAction(state, wardAction));
    ASSERT_EQ(state.log.size(), 2u);
    EXPECT_EQ(state.log[1].action, "play");
    EXPECT_EQ(state.log[1].cardId, "ward");
    EXPECT_EQ(state.log[1].player, "player-2");
    EXPECT_EQ(state.duel.tickCount, 2u);
    EXPECT_TRUE(state.duel.stack.empty());
    EXPECT_EQ(state.duel.players[1].hp, 8);

    // Explicit pass-action path.
    player::PlayerState passState;
    ASSERT_TRUE(player::beginMatch(passState, project, config, 23));
    const duel::DuelAction firstPlay{
        duel::DuelActionType::PlayCard,
        passState.duel.players[0].hand[0].cardId,
        passState.duel.players[0].hand[0].instanceId};
    ASSERT_TRUE(player::applyPlayerAction(passState, firstPlay));
    ASSERT_TRUE(player::applyPlayerAction(
        passState, duel::DuelAction{duel::DuelActionType::PassPriority, "", 0}));
    ASSERT_EQ(passState.log.size(), 2u);
    EXPECT_EQ(passState.log[1].action, "pass");
    EXPECT_EQ(passState.log[1].player, "player-2");
    EXPECT_EQ(passState.log[1].tick, 2u);
    EXPECT_EQ(passState.duel.tickCount, 2u);
    EXPECT_TRUE(passState.duel.stack.empty());
    EXPECT_EQ(passState.duel.players[1].hp, 8);
    EXPECT_EQ(passState.duel.currentPlayer, 1);
}

TEST(Player, FixedSeedChecksumMatchesCliSimulation) {
    const auto loaded = player::loadPlayerProject(sourceProject());
    ASSERT_TRUE(loaded.valid);
    ASSERT_TRUE(loaded.project.has_value());
    ASSERT_TRUE(loaded.config.has_value());

    const auto run = player::runDeterministic(*loaded.project, *loaded.config);
    ASSERT_TRUE(run.ok) << run.error.message;

    // Same path as `voyabon simulate --matches 1 --jobs 1`: review the
    // scheduling-independent per-match checksum (fnv1a64 of DuelSummary JSON).
    const auto simulation = replay::runSimulation(*loaded.project, *loaded.config, 1, 1);
    ASSERT_EQ(simulation.results.size(), 1u);
    ASSERT_TRUE(simulation.results[0].summary.ok);
    EXPECT_EQ(run.seedHash, simulation.results[0].seedHash);
    EXPECT_EQ(run.seedHash, player::fixedMatchSeed(*loaded.project));
    EXPECT_EQ(run.matchChecksum, simulation.results[0].checksum);
    EXPECT_EQ(run.summary.state.tickCount, simulation.results[0].summary.state.tickCount);
    EXPECT_EQ(run.summary.winner, simulation.results[0].summary.winner);
    EXPECT_EQ(run.summary.reason, simulation.results[0].summary.reason);

    const auto again = player::runDeterministic(*loaded.project, *loaded.config);
    EXPECT_EQ(run.matchChecksum, again.matchChecksum);

    const auto json = run.toJSON();
    EXPECT_EQ(json["match_checksum"], core::formatHashHex(run.matchChecksum));
    EXPECT_EQ(json["match_checksum_decimal"], std::to_string(run.matchChecksum));
    EXPECT_EQ(json["seed_hash"], core::formatHashHex(run.seedHash));
    EXPECT_EQ(json["total_actions"], run.summary.replay.size());
}

TEST(Player, AutoPicksFirstLegalEntityTargetWhenMultipleExist) {
    core::Project project;
    project.name = "PlayerTargets";
    project.version = "0.1.0";
    project.matchConfig = core::MatchConfig{2, 32};
    core::CardDefinition golem("golem", "Golem", 0);
    golem.kind = "entity";
    golem.health = 2;
    core::CardDefinition lash(
        "lash", "Lash", 0,
        {core::EffectRecord("damage", nlohmann::json{{"amount", 5}, {"target", "enemy_entity"}})});
    project.cards = {golem, lash};
    project.decks = {core::Deck("deck", {{"lash", 1}})};
    duel::DuelConfig config;
    config.hp = 20;
    config.startingHand = 1;
    config.drawPerTurn = 0;
    config.startingMana = 0;
    config.manaPerTurn = 0;
    config.manaCap = 1;
    config.deckIds = {"deck", "deck"};

    player::PlayerState state;
    ASSERT_TRUE(player::beginMatch(state, project, config, 7));
    state.duel.players[0].hand = {{101, "lash"}};
    state.duel.players[1].board = {{201, "golem", 2}, {202, "golem", 2}};

    const auto actions = player::legalActions(state);
    std::vector<std::uint32_t> targets;
    duel::DuelAction firstPlay;
    for (const auto& action : actions) {
        if (action.type == duel::DuelActionType::PlayCard) {
            targets.push_back(action.targetInstanceId);
            if (firstPlay.type != duel::DuelActionType::PlayCard || firstPlay.instanceId == 0) {
                firstPlay = action;
            }
        }
    }
    ASSERT_EQ(targets.size(), 2u);
    EXPECT_EQ(targets[0], 201u);
    EXPECT_EQ(targets[1], 202u);
    ASSERT_TRUE(player::applyPlayerAction(state, firstPlay));
    ASSERT_EQ(state.log.size(), 1u);
    EXPECT_EQ(state.log[0].targetInstanceId, 201u);
    ASSERT_EQ(state.duel.players[1].board.size(), 1u);
    EXPECT_EQ(state.duel.players[1].board[0].instanceId, 202u);
    EXPECT_EQ(state.duel.players[1].graveyard[0].instanceId, 201u);
}

TEST(Player, BoardTurnStartTriggerKeepsMatchOverFalse) {
    core::Project project;
    project.name = "PlayerTrigger";
    project.version = "0.1.0";
    project.matchConfig = core::MatchConfig{2, 16};
    core::CardDefinition sentinel(
        "sentinel", "Sentinel", 0,
        {core::EffectRecord(
            "trigger",
            nlohmann::json{
                {"when", "turn_start"},
                {"effects", nlohmann::json::array(
                                {core::EffectRecord("damage", nlohmann::json{{"amount", 1}})
                                     .toJSON()})}})});
    sentinel.kind = "entity";
    sentinel.health = 2;
    core::CardDefinition idle("idle", "Idle", 0, {});
    project.cards = {sentinel, idle};
    project.decks = {core::Deck("deck", {{"idle", 1}})};
    duel::DuelConfig config;
    config.hp = 20;
    config.startingHand = 0;
    config.drawPerTurn = 0;
    config.startingMana = 0;
    config.manaPerTurn = 0;
    config.manaCap = 1;
    config.deckIds = {"deck", "deck"};

    player::PlayerState state;
    ASSERT_TRUE(player::beginMatch(state, project, config, 7));
    state.duel.players[0].hand.clear();
    state.duel.players[0].deck.clear();
    state.duel.players[1].hand.clear();
    state.duel.players[1].deck.clear();
    state.duel.players[0].board = {{301, "sentinel", 2}};
    ASSERT_TRUE(player::applyPlayerAction(
        state, duel::DuelAction{duel::DuelActionType::EndTurn, "", 0}));
    // Player 2 ends the turn; player 1's board trigger fires and the empty
    // hands/decks do not mark the match over.
    ASSERT_TRUE(player::applyPlayerAction(
        state, duel::DuelAction{duel::DuelActionType::EndTurn, "", 0}));
    EXPECT_FALSE(state.matchOver);
    EXPECT_EQ(state.duel.players[1].hp, 19);
}

TEST(Player, SeedOverrideChangesSeededTieBreakAndIsReported) {
    const auto loaded = player::loadPlayerProject(sourceProject());
    ASSERT_TRUE(loaded.valid);
    ASSERT_TRUE(loaded.project.has_value());
    ASSERT_TRUE(loaded.config.has_value());

    const std::uint64_t explicitSeed = 12345;
    const auto run = player::runDeterministic(*loaded.project, *loaded.config, explicitSeed);
    ASSERT_TRUE(run.ok);
    EXPECT_EQ(run.seedHash, explicitSeed);
    EXPECT_EQ(run.toJSON()["seed_hash"], core::formatHashHex(explicitSeed));
    EXPECT_EQ(run.summary.state.seedHash, explicitSeed);
}

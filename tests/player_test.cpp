// voyabon-player - headless player model tests (Phase 10 P10.1).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

#include "voyabon/hash.hpp"
#include "voyabon/player.hpp"
#include "voyabon/project_session.hpp"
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
    // macOS temp paths live behind the /var -> /private/var symlink while the
    // player/package code canonicalizes them; return the canonical root so
    // path comparisons match.
    std::error_code canonicalError;
    const fs::path canonical = fs::weakly_canonical(root, canonicalError);
    if (canonicalError || canonical.empty()) return root;
    return canonical;
}

void writeFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

std::string readText(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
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

TEST(Player, ListsBothLegalEntityTargetsForExplicitSelection) {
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

TEST(Player, ProfileStorePersistsCanonicalProfileAndValidates) {
    const fs::path dataRoot = freshTempDir("profile-store") / "data";
    auto opened = player::PlayerStore::open(dataRoot, "PlayerTest");
    ASSERT_TRUE(opened.has_value()) << opened.error().message;
    player::PlayerStore store = *opened;

    auto defaults = store.loadProfile();
    ASSERT_TRUE(defaults.has_value()) << defaults.error().message;
    EXPECT_EQ(defaults->projectName, "PlayerTest");
    EXPECT_EQ(defaults->playerName, "Player");
    EXPECT_EQ(defaults->settings.qualityTier, 1);
    EXPECT_TRUE(defaults->settings.showHudHints);
    EXPECT_EQ(defaults->settings.opponentAi, player::PlayerSettings{}.opponentAi);
    EXPECT_TRUE(defaults->playerDeckId.empty());
    EXPECT_TRUE(defaults->opponentDeckId.empty());
    EXPECT_TRUE(defaults->completedStages.empty());
    EXPECT_EQ(defaults->matchesPlayed, 0u);
    EXPECT_EQ(defaults->matchesWon, 0u);
    EXPECT_FALSE(defaults->tutorialCompleted);
    EXPECT_FALSE(fs::exists(store.profilePath()));

    EXPECT_FALSE(store.hasMatch(player::kAutosaveSlot));
    auto missingSave = store.loadMatch(player::kAutosaveSlot);
    ASSERT_FALSE(missingSave.has_value());
    EXPECT_EQ(missingSave.error().code, "save-not-found");

    player::PlayerProfile profile = *defaults;
    profile.playerName = "Ada";
    profile.settings.qualityTier = 2;
    profile.settings.showHudHints = false;
    profile.settings.opponentAi = duel::AiPolicy{
        duel::AiDifficulty::Hard, duel::AiPersonality::Defensive, duel::AiArchetype::Control};
    profile.playerDeckId = "starter";
    profile.opponentDeckId = "other";
    profile.completedStages = {"stage-2", "stage-1"};
    profile.matchesPlayed = 3;
    profile.matchesWon = 2;
    profile.tutorialCompleted = true;
    ASSERT_TRUE(store.saveProfile(profile).has_value());
    EXPECT_TRUE(fs::exists(store.profilePath()));

    auto loaded = store.loadProfile();
    ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
    EXPECT_EQ(loaded->playerName, "Ada");
    EXPECT_EQ(loaded->settings.qualityTier, 2);
    EXPECT_FALSE(loaded->settings.showHudHints);
    EXPECT_EQ(loaded->settings.opponentAi,
              (duel::AiPolicy{duel::AiDifficulty::Hard, duel::AiPersonality::Defensive,
                              duel::AiArchetype::Control}));
    EXPECT_EQ(loaded->playerDeckId, "starter");
    EXPECT_EQ(loaded->opponentDeckId, "other");
    EXPECT_EQ(loaded->completedStages, (std::vector<std::string>{"stage-1", "stage-2"}));
    EXPECT_EQ(loaded->matchesPlayed, 3u);
    EXPECT_EQ(loaded->matchesWon, 2u);
    EXPECT_TRUE(loaded->tutorialCompleted);

    // Canonical bytes: repeated writes of the normalized profile are identical
    // and contain no wall-clock fields.
    const std::string firstBytes = readText(store.profilePath());
    ASSERT_TRUE(store.saveProfile(*loaded).has_value());
    EXPECT_EQ(readText(store.profilePath()), firstBytes);
    const nlohmann::json parsed = nlohmann::json::parse(firstBytes);
    EXPECT_EQ(parsed["format_version"], 1);
    EXPECT_EQ(parsed["progression"]["completed_stages"],
              (nlohmann::json::array({"stage-1", "stage-2"})));
    EXPECT_EQ(parsed["progression"]["tutorial_completed"], true);
    ASSERT_TRUE(parsed["settings"].contains("opponent_ai"));
    EXPECT_EQ(parsed["settings"]["opponent_ai"]["difficulty"], "hard");
    EXPECT_EQ(parsed["settings"]["opponent_ai"]["personality"], "defensive");
    EXPECT_EQ(parsed["settings"]["opponent_ai"]["archetype"], "control");

    // Invalid slots/roots/project bindings return structured errors.
    EXPECT_EQ(store.loadMatch("../bad").error().code, "invalid-slot");
    EXPECT_EQ(store.deleteMatch("bad/slot").error().code, "invalid-slot");
    EXPECT_FALSE(store.hasMatch("bad/slot"));
    EXPECT_FALSE(player::PlayerStore::open("", "PlayerTest").has_value());
    EXPECT_FALSE(player::PlayerStore::open(dataRoot, "").has_value());
    player::PlayerProfile wrongProject = *loaded;
    wrongProject.projectName = "OtherProject";
    auto wrongSave = store.saveProfile(wrongProject);
    ASSERT_FALSE(wrongSave.has_value());
    EXPECT_EQ(wrongSave.error().code, "project-mismatch");

    // Corrupt, newer, wrong-project, and malformed profiles are reported and
    // never silently replaced by a default.
    writeFile(store.profilePath(), "{not json");
    auto corrupt = store.loadProfile();
    ASSERT_FALSE(corrupt.has_value());
    EXPECT_EQ(corrupt.error().code, "invalid-json");
    EXPECT_EQ(readText(store.profilePath()), "{not json");

    nlohmann::json newer = parsed;
    newer["format_version"] = 2;
    writeFile(store.profilePath(), newer.dump(2));
    auto unsupported = store.loadProfile();
    ASSERT_FALSE(unsupported.has_value());
    EXPECT_EQ(unsupported.error().code, "unsupported-format-version");

    nlohmann::json otherProject = parsed;
    otherProject["project"] = "SomeoneElse";
    writeFile(store.profilePath(), otherProject.dump(2));
    auto mismatch = store.loadProfile();
    ASSERT_FALSE(mismatch.has_value());
    EXPECT_EQ(mismatch.error().code, "project-mismatch");

    nlohmann::json badQuality = parsed;
    badQuality["settings"]["quality_tier"] = 9;
    writeFile(store.profilePath(), badQuality.dump(2));
    auto badSettings = store.loadProfile();
    ASSERT_FALSE(badSettings.has_value());
    EXPECT_EQ(badSettings.error().code, "invalid-type");

    // Windows device names are rejected as slots even though they are safe ids.
    EXPECT_EQ(store.loadMatch("con").error().code, "invalid-slot");
    EXPECT_EQ(store.deleteMatch("COM1").error().code, "invalid-slot");
    EXPECT_EQ(store.saveMatch(player::MatchSave{}).error().code, "invalid-slot");

    // Data roots inside the project/package directory are refused; sibling roots
    // are canonicalized and accepted.
    const fs::path projectRoot = freshTempDir("data-root-project") / "proj";
    fs::create_directories(projectRoot);
    auto inside = player::resolvePlayerDataRoot(projectRoot, projectRoot / "player-data");
    ASSERT_FALSE(inside.has_value());
    EXPECT_EQ(inside.error().code, "data-root-inside-project");
    const fs::path sibling = freshTempDir("data-root-project") / "player-data";
    auto resolvedSibling = player::resolvePlayerDataRoot(projectRoot, sibling);
    ASSERT_TRUE(resolvedSibling.has_value()) << resolvedSibling.error().message;
    EXPECT_TRUE(resolvedSibling->is_absolute());

    // Valid core projects with long/control project names still persist.
    const std::string rawName = std::string(600, 'N') + "\nLine";
    auto rawStore = player::PlayerStore::open(freshTempDir("profile-raw") / "data", rawName);
    ASSERT_TRUE(rawStore.has_value()) << rawStore.error().message;
    player::PlayerProfile rawProfile = rawStore->defaultProfile();
    ASSERT_TRUE(rawStore->saveProfile(rawProfile).has_value());
    auto rawLoaded = rawStore->loadProfile();
    ASSERT_TRUE(rawLoaded.has_value()) << rawLoaded.error().message;
    EXPECT_EQ(rawLoaded->projectName, rawName);

    // Symlinked profile directories below the data root are rejected.
    const fs::path symlinkRoot = freshTempDir("profile-symlink");
    const fs::path symlinkDataRoot = symlinkRoot / "data";
    const fs::path outside = symlinkRoot / "outside";
    fs::create_directories(symlinkDataRoot);
    fs::create_directories(outside);
    std::error_code symlinkError;
    fs::create_directory_symlink(outside, symlinkDataRoot / "profiles", symlinkError);
    if (!symlinkError) {
        auto symlinkStore = player::PlayerStore::open(symlinkDataRoot, "PlayerTest");
        ASSERT_TRUE(symlinkStore.has_value());
        auto result = symlinkStore->saveProfile(symlinkStore->defaultProfile());
        ASSERT_FALSE(result.has_value());
        EXPECT_EQ(result.error().code, "symlink-not-allowed");
        EXPECT_TRUE(fs::is_empty(outside));
    }
}

TEST(Player, CampaignDefinitionValidatesAndTracksProgression) {
    const fs::path project = freshTempDir("campaign-project") / "proj";
    writeFile(project / "project.json", R"({ "name": "PlayerCampaign", "version": "0.1.0" })");
    writeFile(project / "match_config.json", R"({ "players": 2, "max_ticks": 16 })");
    writeFile(project / "duel.json",
              R"({ "hp": 20, "starting_hand": 1, "draw_per_turn": 0,
                   "deck_ids": ["starter", "starter"] })");
    writeFile(project / "cards" / "spark.json",
              R"({ "id": "spark", "name": "Spark", "cost": 1,
                   "effects": [ { "type": "damage", "payload": { "amount": 2 } } ] })");
    writeFile(project / "cards" / "mend.json",
              R"({ "id": "mend", "name": "Mend", "cost": 1,
                   "effects": [ { "type": "heal", "payload": { "amount": 2 } } ] })");
    writeFile(project / "cards" / "sentinel.json",
              R"({ "id": "sentinel", "name": "Sentinel", "cost": 1,
                   "effects": [ { "type": "heal", "payload": { "amount": 2 } } ] })");
    writeFile(project / "decks" / "starter.json",
              R"({ "id": "starter", "cards": [ { "card": "spark", "quantity": 4 } ] })");
    writeFile(project / "decks" / "unlocked.json",
              R"({ "id": "unlocked", "cards": [ { "card": "mend", "quantity": 4 } ] })");
    writeFile(project / "decks" / "endgame.json",
              R"({ "id": "endgame", "cards": [ { "card": "sentinel", "quantity": 4 } ] })");
    const std::string validCampaign = R"({
        "format_version": 1,
        "starting_unlocks": { "cards": ["spark"], "decks": ["starter"] },
        "stages": [
            { "id": "stage-1", "name": "Opening", "opponent_deck": "starter",
              "rewards": { "cards": ["mend", "sentinel"], "decks": ["unlocked"] } },
            { "id": "stage-2", "name": "Follow-up", "opponent_deck": "starter",
              "player_deck": "unlocked", "rewards": { "decks": ["endgame"] } }
        ]
    })";
    writeFile(project / "campaign.json", validCampaign);

    const auto loaded = player::loadPlayerProject(project);
    ASSERT_TRUE(loaded.valid) << (loaded.errors.empty() ? "invalid"
                                                        : loaded.errors.front().message);
    ASSERT_TRUE(loaded.project.has_value());
    ASSERT_TRUE(loaded.campaign.has_value());
    const duel::CampaignDefinition& campaign = *loaded.campaign;
    ASSERT_EQ(campaign.stages.size(), 2u);
    EXPECT_EQ(campaign.stages[0].id, "stage-1");
    EXPECT_EQ(campaign.stages[0].name, "Opening");
    EXPECT_EQ(campaign.stages[0].opponentDeckId, "starter");
    EXPECT_TRUE(campaign.stages[0].playerDeckId.empty());
    EXPECT_EQ(campaign.stages[0].rewards.cards, (std::vector<std::string>{"mend", "sentinel"}));
    EXPECT_EQ(campaign.stages[0].rewards.decks, (std::vector<std::string>{"unlocked"}));
    EXPECT_EQ(campaign.stages[1].playerDeckId, "unlocked");

    auto storeHandle = player::PlayerStore::open(freshTempDir("campaign-store"), "PlayerCampaign");
    ASSERT_TRUE(storeHandle.has_value());
    player::PlayerStore store = *storeHandle;
    player::PlayerProfile profile = store.defaultProfile();
    player::UnlockState unlocks = player::resolveUnlocks(*loaded.project, &campaign, profile);
    EXPECT_TRUE(unlocks.hasCampaign);
    EXPECT_EQ(unlocks.cards, (std::vector<std::string>{"spark"}));
    EXPECT_EQ(unlocks.decks, (std::vector<std::string>{"starter"}));
    EXPECT_TRUE(player::isDeckPlayable(*loaded.project, &campaign, profile, "starter"));
    EXPECT_FALSE(player::isDeckPlayable(*loaded.project, &campaign, profile, "unlocked"));
    EXPECT_FALSE(player::isDeckPlayable(*loaded.project, &campaign, profile, "endgame"));
    EXPECT_TRUE(player::isStageUnlocked(campaign, profile, 0));
    EXPECT_FALSE(player::isStageUnlocked(campaign, profile, 1));
    EXPECT_FALSE(player::isStageUnlocked(campaign, profile, 2));

    duel::DuelState win;
    duel::DuelPlayer first;
    first.id = "player-1";
    duel::DuelPlayer second;
    second.id = "player-2";
    win.players = {first, second};
    win.winner = 0;

    const player::ProgressionUpdate firstWin =
        player::applyMatchOutcome(profile, *loaded.project, &campaign, "stage-1", win);
    EXPECT_TRUE(firstWin.playerWon);
    EXPECT_TRUE(firstWin.stageCompleted);
    EXPECT_EQ(firstWin.completedStageId, "stage-1");
    EXPECT_EQ(firstWin.unlockedCards, (std::vector<std::string>{"mend", "sentinel"}));
    EXPECT_EQ(firstWin.unlockedDecks, (std::vector<std::string>{"unlocked"}));
    EXPECT_EQ(profile.matchesPlayed, 1u);
    EXPECT_EQ(profile.matchesWon, 1u);
    EXPECT_EQ(profile.completedStages, (std::vector<std::string>{"stage-1"}));
    unlocks = player::resolveUnlocks(*loaded.project, &campaign, profile);
    EXPECT_EQ(unlocks.cards, (std::vector<std::string>{"mend", "sentinel", "spark"}));
    EXPECT_EQ(unlocks.decks, (std::vector<std::string>{"starter", "unlocked"}));
    EXPECT_TRUE(player::isDeckPlayable(*loaded.project, &campaign, profile, "unlocked"));
    EXPECT_FALSE(player::isDeckPlayable(*loaded.project, &campaign, profile, "endgame"));
    EXPECT_TRUE(player::isStageUnlocked(campaign, profile, 1));

    // Replaying a completed stage counts the match but never re-grants rewards.
    const player::ProgressionUpdate replay =
        player::applyMatchOutcome(profile, *loaded.project, &campaign, "stage-1", win);
    EXPECT_FALSE(replay.stageCompleted);
    EXPECT_TRUE(replay.unlockedCards.empty());
    EXPECT_TRUE(replay.unlockedDecks.empty());
    EXPECT_EQ(profile.matchesPlayed, 2u);
    EXPECT_EQ(profile.matchesWon, 2u);
    EXPECT_EQ(profile.completedStages, (std::vector<std::string>{"stage-1"}));

    const player::ProgressionUpdate secondWin =
        player::applyMatchOutcome(profile, *loaded.project, &campaign, "stage-2", win);
    EXPECT_TRUE(secondWin.stageCompleted);
    EXPECT_TRUE(secondWin.unlockedCards.empty());
    EXPECT_EQ(secondWin.unlockedDecks, (std::vector<std::string>{"endgame"}));
    EXPECT_EQ(profile.completedStages, (std::vector<std::string>{"stage-1", "stage-2"}));
    EXPECT_TRUE(player::isDeckPlayable(*loaded.project, &campaign, profile, "endgame"));

    // Progress persists through the profile store.
    ASSERT_TRUE(store.saveProfile(profile).has_value());
    auto reloaded = store.loadProfile();
    ASSERT_TRUE(reloaded.has_value()) << reloaded.error().message;
    EXPECT_EQ(reloaded->completedStages, profile.completedStages);
    EXPECT_EQ(reloaded->matchesPlayed, 3u);
    EXPECT_EQ(reloaded->matchesWon, 3u);

    // Losses count matches without completing the stage.
    player::PlayerProfile loser = store.defaultProfile();
    duel::DuelState loss = win;
    loss.winner = 1;
    const player::ProgressionUpdate lossUpdate =
        player::applyMatchOutcome(loser, *loaded.project, &campaign, "stage-1", loss);
    EXPECT_FALSE(lossUpdate.playerWon);
    EXPECT_FALSE(lossUpdate.stageCompleted);
    EXPECT_TRUE(lossUpdate.unlockedCards.empty());
    EXPECT_EQ(loser.matchesPlayed, 1u);
    EXPECT_EQ(loser.matchesWon, 0u);
    EXPECT_TRUE(loser.completedStages.empty());

    // Without a campaign every card and deck is unlocked.
    const player::UnlockState open = player::resolveUnlocks(*loaded.project, nullptr, loser);
    EXPECT_FALSE(open.hasCampaign);
    EXPECT_EQ(open.cards, (std::vector<std::string>{"mend", "sentinel", "spark"}));
    EXPECT_EQ(open.decks, (std::vector<std::string>{"endgame", "starter", "unlocked"}));
    EXPECT_TRUE(player::isDeckPlayable(*loaded.project, nullptr, loser, "endgame"));

    // Out-of-order wins never complete a locked stage or grant its rewards.
    player::PlayerProfile outOfOrder = store.defaultProfile();
    const player::ProgressionUpdate skipped =
        player::applyMatchOutcome(outOfOrder, *loaded.project, &campaign, "stage-2", win);
    EXPECT_TRUE(skipped.playerWon);
    EXPECT_FALSE(skipped.stageCompleted);
    EXPECT_TRUE(skipped.unlockedCards.empty());
    EXPECT_TRUE(skipped.unlockedDecks.empty());
    EXPECT_TRUE(outOfOrder.completedStages.empty());
    EXPECT_EQ(outOfOrder.matchesPlayed, 1u);
    EXPECT_EQ(outOfOrder.matchesWon, 1u);

    // A deck is playable only when both the deck id and every referenced card
    // are unlocked.
    core::Project partial;
    partial.name = "Partial";
    partial.version = "0.1.0";
    partial.matchConfig = core::MatchConfig{2, 16};
    partial.cards = {core::CardDefinition("spark", "Spark", 0),
                     core::CardDefinition("mend", "Mend", 0)};
    partial.decks = {core::Deck("ok", {{"spark", 1}}),
                     core::Deck("mixed", {{"spark", 1}, {"mend", 1}})};
    duel::CampaignDefinition partialCampaign;
    partialCampaign.startingUnlocks.cards = {"spark"};
    partialCampaign.startingUnlocks.decks = {"ok", "mixed"};
    player::PlayerProfile partialProfile;
    partialProfile.projectName = "Partial";
    const player::UnlockState partialUnlocks =
        player::resolveUnlocks(partial, &partialCampaign, partialProfile);
    EXPECT_TRUE(player::isDeckPlayable(partial, &partialCampaign, partialProfile, "ok"));
    EXPECT_FALSE(player::isDeckPlayable(partial, &partialCampaign, partialProfile, "mixed"));
    EXPECT_TRUE(partialUnlocks.isDeckUnlocked("mixed"));
    EXPECT_FALSE(partialUnlocks.isCardUnlocked("mend"));

    // Continue availability is validated, not just file existence: locked or
    // unknown campaign stages make a save unloadable until unlocked.
    player::PlayerState stageState;
    ASSERT_TRUE(player::beginMatch(stageState, *loaded.project, *loaded.config, 11));
    stageState.campaignStageId = "stage-1";
    auto stageOneSave = player::captureMatchSave(stageState, "slot-1");
    ASSERT_TRUE(stageOneSave.has_value()) << stageOneSave.error().toJSON().dump();
    ASSERT_TRUE(store.saveMatch(*stageOneSave).has_value());
    EXPECT_TRUE(player::isMatchSaveLoadable(store, *loaded.project, &campaign,
                                            store.defaultProfile(), "slot-1"));
    stageState.campaignStageId = "stage-2";
    auto stageTwoSave = player::captureMatchSave(stageState, "slot-2");
    ASSERT_TRUE(stageTwoSave.has_value());
    ASSERT_TRUE(store.saveMatch(*stageTwoSave).has_value());
    EXPECT_FALSE(player::isMatchSaveLoadable(store, *loaded.project, &campaign,
                                             store.defaultProfile(), "slot-2"));
    player::PlayerProfile afterStageOne = store.defaultProfile();
    afterStageOne.completedStages = {"stage-1"};
    EXPECT_TRUE(
        player::isMatchSaveLoadable(store, *loaded.project, &campaign, afterStageOne, "slot-2"));
    EXPECT_FALSE(
        player::isMatchSaveLoadable(store, *loaded.project, nullptr, afterStageOne, "slot-2"));
    EXPECT_FALSE(player::isMatchSaveLoadable(store, *loaded.project, &campaign, afterStageOne,
                                             "missing-slot"));

    // Validation: malformed, newer, unknown references, duplicates, and empty
    // stage lists are structured errors from the shared project session.
    const auto expectCampaignError = [&](const std::string& text, const std::string& code) {
        writeFile(project / "campaign.json", text);
        const auto session = duel::loadProjectSession(project);
        EXPECT_FALSE(session.valid);
        EXPECT_TRUE(session.hasCampaign);
        EXPECT_FALSE(session.campaignValid);
        EXPECT_FALSE(session.campaign.has_value());
        bool found = false;
        for (const auto& error : session.campaignErrors) {
            if (error.code == code) found = true;
        }
        EXPECT_TRUE(found) << code << " missing for " << text << "\n"
                           << session.errors.front().toJSON().dump();
    };
    expectCampaignError(R"({ "format_version": 2, "stages": [] })", "unsupported-format-version");
    expectCampaignError(
        R"({ "stages": [ { "id": "s", "name": "S", "opponent_deck": "starter" } ] })",
        "missing-required-field");
    expectCampaignError(R"({ "format_version": 1, "stages": [] })", "missing-required-field");
    expectCampaignError(
        R"({ "format_version": 1, "stages": [ { "id": "s1", "name": "S",
             "opponent_deck": "missing" } ] })",
        "unknown-deck");
    expectCampaignError(
        R"({ "format_version": 1, "stages": [ { "id": "s1", "name": "S",
             "opponent_deck": "starter", "player_deck": "missing" } ] })",
        "unknown-deck");
    expectCampaignError(
        R"({ "format_version": 1, "stages": [ { "id": "s1", "name": "S",
             "opponent_deck": "starter", "rewards": { "cards": ["ghost"] } } ] })",
        "unknown-card");
    expectCampaignError(
        R"({ "format_version": 1, "starting_unlocks": { "decks": ["ghost"] },
             "stages": [ { "id": "s1", "name": "S", "opponent_deck": "starter" } ] })",
        "unknown-deck");
    expectCampaignError(
        R"({ "format_version": 1, "stages": [
             { "id": "dup", "name": "One", "opponent_deck": "starter" },
             { "id": "dup", "name": "Two", "opponent_deck": "starter" } ] })",
        "duplicate-id");
    expectCampaignError(
        R"({ "format_version": 1, "stages": [ { "id": "Bad Id", "name": "S",
             "opponent_deck": "starter" } ] })",
        "invalid-id");
    expectCampaignError(
        R"({ "format_version": 1, "stages": [ { "id": "s1", "name": "",
             "opponent_deck": "starter" } ] })",
        "invalid-type");
    expectCampaignError(R"({ "format_version": 18446744073709551615, "stages": [] })",
                        "invalid-type");
    expectCampaignError(
        R"({ "format_version": 1, "starting_unlocks": { "cards": ["spark", "spark"],
             "decks": ["starter"] },
             "stages": [ { "id": "s1", "name": "S", "opponent_deck": "starter" } ] })",
        "duplicate-id");
    expectCampaignError(
        R"({ "format_version": 1, "starting_unlocks": { "cards": ["spark"],
             "decks": ["starter"] },
             "stages": [ { "id": "s1", "name": "S", "opponent_deck": "starter",
                           "player_deck": "endgame" } ] })",
        "unplayable-deck");
    expectCampaignError(
        R"({ "format_version": 1, "stages": [ { "id": "s1", "name": "S",
             "opponent_deck": "starter" } ] })",
        "unplayable-deck");
    writeFile(project / "campaign.json", validCampaign);
    EXPECT_TRUE(duel::loadProjectSession(project).valid);
}

TEST(Player, MatchSaveRoundTripResumesDeterministically) {
    const auto loaded = player::loadPlayerProject(sourceProject());
    ASSERT_TRUE(loaded.valid);
    ASSERT_TRUE(loaded.project.has_value());
    ASSERT_TRUE(loaded.config.has_value());
    const auto storeHandle =
        player::PlayerStore::open(freshTempDir("match-save"), loaded.project->name);
    ASSERT_TRUE(storeHandle.has_value());
    player::PlayerStore store = *storeHandle;

    player::PlayerState state;
    ASSERT_TRUE(player::beginMatch(state, *loaded.project, *loaded.config, 77));
    for (int step = 0; step < 3; ++step) {
        const duel::DuelAction action = duel::chooseAction(state.duel, *loaded.project);
        ASSERT_TRUE(player::applyPlayerAction(state, action));
    }
    ASSERT_FALSE(state.matchOver);
    ASSERT_EQ(state.log.size(), 3u);
    state.campaignStageId = "stage-1";

    auto saved = player::captureMatchSave(state, player::kAutosaveSlot);
    ASSERT_TRUE(saved.has_value()) << saved.error().toJSON().dump();
    EXPECT_EQ(saved->projectName, loaded.project->name);
    EXPECT_EQ(saved->projectVersion, loaded.project->version);
    EXPECT_EQ(saved->projectHash, player::projectFingerprintHex(*loaded.project));
    EXPECT_EQ(saved->campaignStageId, "stage-1");
    const nlohmann::json saveJson = saved->toJSON();
    const std::string saveDump = saveJson.dump(2);

    auto reparsed = player::MatchSave::fromJSON(saveJson);
    ASSERT_TRUE(reparsed.has_value()) << reparsed.error().toJSON().dump();
    EXPECT_EQ(reparsed->toJSON().dump(2), saveDump);

    ASSERT_TRUE(store.saveMatch(*saved).has_value());
    EXPECT_TRUE(store.hasMatch(player::kAutosaveSlot));
    auto loadedSave = store.loadMatch(player::kAutosaveSlot);
    ASSERT_TRUE(loadedSave.has_value()) << loadedSave.error().toJSON().dump();
    EXPECT_EQ(loadedSave->toJSON().dump(2), saveDump);

    auto restored = player::restoreMatchSave(*loaded.project, *loadedSave);
    ASSERT_TRUE(restored.has_value()) << restored.error().toJSON().dump();
    EXPECT_EQ(restored->campaignStageId, "stage-1");
    EXPECT_EQ(duel::stateChecksum(restored->duel), duel::stateChecksum(state.duel));
    EXPECT_EQ(restored->log.size(), state.log.size());
    EXPECT_EQ(restored->config.toJSON().dump(), state.config.toJSON().dump());
    EXPECT_FALSE(restored->matchOver);
    EXPECT_TRUE(restored->active);

    // Resuming from the save produces byte-identical states and logs to
    // uninterrupted play for the same actions.
    for (int step = 0; step < 2 && !state.matchOver; ++step) {
        const duel::DuelAction action = duel::chooseAction(state.duel, *loaded.project);
        ASSERT_TRUE(player::applyPlayerAction(state, action));
        ASSERT_TRUE(player::applyPlayerAction(*restored, action));
        EXPECT_EQ(duel::stateChecksum(restored->duel), duel::stateChecksum(state.duel));
        ASSERT_EQ(restored->log.size(), state.log.size());
        EXPECT_EQ(restored->log.back().toJSON().dump(), state.log.back().toJSON().dump());
    }

    // isMatchSaveLoadable validates parsing/project identity/campaign stage.
    auto noStageSave = *saved;
    noStageSave.campaignStageId.clear();
    ASSERT_TRUE(store.saveMatch(noStageSave).has_value());
    EXPECT_TRUE(player::isMatchSaveLoadable(store, *loaded.project, nullptr,
                                            player::PlayerProfile{}, player::kAutosaveSlot));
    auto stagedSave = *saved;
    stagedSave.campaignStageId = "stage-1";
    ASSERT_TRUE(store.saveMatch(stagedSave).has_value());
    EXPECT_FALSE(player::isMatchSaveLoadable(store, *loaded.project, nullptr,
                                             player::PlayerProfile{}, player::kAutosaveSlot));
    writeFile(store.savePath(player::kAutosaveSlot), "{not json");
    EXPECT_FALSE(player::isMatchSaveLoadable(store, *loaded.project, nullptr,
                                             player::PlayerProfile{}, player::kAutosaveSlot));

    // A finished match is never captured or restored as an in-progress save.
    player::PlayerState finished = *restored;
    int guard = 0;
    while (!finished.matchOver && guard++ < 1000) {
        const duel::DuelAction action = duel::chooseAction(finished.duel, *loaded.project);
        ASSERT_TRUE(player::applyPlayerAction(finished, action));
    }
    ASSERT_TRUE(finished.matchOver);
    auto finishedCapture = player::captureMatchSave(finished, "finished");
    ASSERT_FALSE(finishedCapture.has_value());
    EXPECT_EQ(finishedCapture.error().code, "match-finished");
    player::MatchSave overSave = *loadedSave;
    overSave.slot = "finished";
    overSave.config = finished.config;
    overSave.duel = finished.duel;
    overSave.log = finished.log;
    auto overRestore = player::restoreMatchSave(*loaded.project, overSave);
    ASSERT_FALSE(overRestore.has_value());
    EXPECT_EQ(overRestore.error().code, "match-finished");

    // Delete is idempotent and removes the autosave.
    ASSERT_TRUE(store.deleteMatch(player::kAutosaveSlot).has_value());
    EXPECT_FALSE(store.hasMatch(player::kAutosaveSlot));
    ASSERT_TRUE(store.deleteMatch(player::kAutosaveSlot).has_value());
    auto gone = store.loadMatch(player::kAutosaveSlot);
    ASSERT_FALSE(gone.has_value());
    EXPECT_EQ(gone.error().code, "save-not-found");

    // Tampering with state without updating the checksum is detected.
    nlohmann::json tampered = saveJson;
    tampered["state"]["players"][0]["hp"] = tampered["state"]["players"][0]["hp"].get<int>() + 1;
    auto badChecksum = player::MatchSave::fromJSON(tampered);
    ASSERT_FALSE(badChecksum.has_value());
    EXPECT_EQ(badChecksum.error().code, "checksum-mismatch");

    // Config/state mismatch, log shape errors, and unsupported versions are
    // structured failures.
    nlohmann::json hugeChecksum = saveJson;
    hugeChecksum["state_checksum"] = std::string(4096, 'a');
    auto checksumError = player::MatchSave::fromJSON(hugeChecksum);
    ASSERT_FALSE(checksumError.has_value());
    EXPECT_EQ(checksumError.error().code, "invalid-type");
    EXPECT_LT(checksumError.error().context.dump().size(), 1024u);

    nlohmann::json badConfig = saveJson;
    badConfig["config"]["hp"] = badConfig["config"]["hp"].get<int>() + 1;
    auto configError = player::MatchSave::fromJSON(badConfig);
    ASSERT_FALSE(configError.has_value());
    EXPECT_EQ(configError.error().code, "invalid-save");

    nlohmann::json badLog = saveJson;
    badLog["log"].erase(badLog["log"].size() - 1);
    auto logError = player::MatchSave::fromJSON(badLog);
    ASSERT_FALSE(logError.has_value());
    EXPECT_EQ(logError.error().code, "invalid-log");

    nlohmann::json badLogAction = saveJson;
    badLogAction["log"][0]["action"] = "bogus";
    auto actionError = player::MatchSave::fromJSON(badLogAction);
    ASSERT_FALSE(actionError.has_value());
    EXPECT_EQ(actionError.error().code, "invalid-type");

    nlohmann::json badLogCard = saveJson;
    badLogCard["log"][0]["action"] = "play";
    badLogCard["log"][0].erase("card_id");
    auto cardError = player::MatchSave::fromJSON(badLogCard);
    ASSERT_FALSE(cardError.has_value());
    EXPECT_EQ(cardError.error().code, "missing-required-field");

    nlohmann::json newer = saveJson;
    newer["format_version"] = 2;
    auto newerError = player::MatchSave::fromJSON(newer);
    ASSERT_FALSE(newerError.has_value());
    EXPECT_EQ(newerError.error().code, "unsupported-format-version");

    // Project identity binding: version, name, or content changes invalidate a
    // save.
    core::Project wrongVersion = *loaded.project;
    wrongVersion.version = "9.9.9";
    auto versionMismatch = player::restoreMatchSave(wrongVersion, *reparsed);
    ASSERT_FALSE(versionMismatch.has_value());
    EXPECT_EQ(versionMismatch.error().code, "project-mismatch");

    core::Project wrongName = *loaded.project;
    wrongName.name = "OtherGame";
    auto nameMismatch = player::restoreMatchSave(wrongName, *reparsed);
    ASSERT_FALSE(nameMismatch.has_value());
    EXPECT_EQ(nameMismatch.error().code, "project-mismatch");

    core::Project changedCard = *loaded.project;
    ASSERT_FALSE(changedCard.cards.empty());
    changedCard.cards[0].cost += 1;
    auto contentMismatch = player::restoreMatchSave(changedCard, *reparsed);
    ASSERT_FALSE(contentMismatch.has_value());
    EXPECT_EQ(contentMismatch.error().code, "project-mismatch");

    // Store-bound checks: wrong project, invalid slots, slot mismatch on disk,
    // and malformed save JSON.
    player::MatchSave otherProject = *reparsed;
    otherProject.projectName = "OtherGame";
    auto wrongProject = store.saveMatch(otherProject);
    ASSERT_FALSE(wrongProject.has_value());
    EXPECT_EQ(wrongProject.error().code, "project-mismatch");
    auto badSlotSave = player::captureMatchSave(state, "bad/slot");
    ASSERT_FALSE(badSlotSave.has_value());
    EXPECT_EQ(badSlotSave.error().code, "invalid-slot");
    auto deviceSlotSave = player::captureMatchSave(state, "con");
    ASSERT_FALSE(deviceSlotSave.has_value());
    EXPECT_EQ(deviceSlotSave.error().code, "invalid-slot");
    player::PlayerState inactive;
    auto inactiveSave = player::captureMatchSave(inactive, "slot-1");
    ASSERT_FALSE(inactiveSave.has_value());
    EXPECT_EQ(inactiveSave.error().code, "no-active-match");
    EXPECT_EQ(store.loadMatch("../slot").error().code, "invalid-slot");

    nlohmann::json wrongSlotJson = saveJson;
    wrongSlotJson["slot"] = "slot-1";
    writeFile(store.savePath(player::kAutosaveSlot), wrongSlotJson.dump(2));
    auto wrongSlot = store.loadMatch(player::kAutosaveSlot);
    ASSERT_FALSE(wrongSlot.has_value());
    EXPECT_EQ(wrongSlot.error().code, "slot-mismatch");

    nlohmann::json otherProjectJson = saveJson;
    otherProjectJson["slot"] = "cross-project";
    otherProjectJson["project"]["name"] = "OtherGame";
    writeFile(store.savePath("cross-project"), otherProjectJson.dump(2));
    auto crossProject = store.loadMatch("cross-project");
    ASSERT_FALSE(crossProject.has_value());
    EXPECT_EQ(crossProject.error().code, "project-mismatch");

    writeFile(store.savePath("slot-1"), "{broken");
    auto corrupt = store.loadMatch("slot-1");
    ASSERT_FALSE(corrupt.has_value());
    EXPECT_EQ(corrupt.error().code, "invalid-json");

    // beginMatch always clears campaign context for a fresh match.
    player::PlayerState fresh = state;
    ASSERT_TRUE(player::beginMatch(fresh, *loaded.project, *loaded.config, 77));
    EXPECT_TRUE(fresh.campaignStageId.empty());
}

TEST(Player, LoaderRejectsSymlinkedProjectAndPackageDirectories) {
    const fs::path root = freshTempDir("loader-symlink");
    const fs::path outside = root / "outside";
    fs::create_directories(outside);
    writeFile(outside / "evil.json", R"({ "id": "evil" })");

    const fs::path project = makeMinimalProject("loader-symlink-project");
    std::error_code symlinkError;
    fs::create_directory_symlink(outside, project / "assets", symlinkError);
    if (symlinkError) {
        GTEST_SKIP() << "directory symlinks are unavailable: " << symlinkError.message();
    }
    const auto loadedAssets = player::loadPlayerProject(project);
    EXPECT_FALSE(loadedAssets.valid);
    bool sawAssetSymlink = false;
    for (const auto& error : loadedAssets.errors) {
        if (error.code == "symlink-not-allowed") sawAssetSymlink = true;
    }
    EXPECT_TRUE(sawAssetSymlink);

    const fs::path templateProject = makeMinimalProject("loader-symlink-templates");
    fs::create_directory_symlink(outside, templateProject / "templates", symlinkError);
    ASSERT_FALSE(symlinkError);
    const auto loadedTemplates = player::loadPlayerProject(templateProject);
    EXPECT_FALSE(loadedTemplates.valid);
    bool sawTemplateSymlink = false;
    for (const auto& error : loadedTemplates.errors) {
        if (error.code == "symlink-not-allowed") sawTemplateSymlink = true;
    }
    EXPECT_TRUE(sawTemplateSymlink);

    // Package layout.project symlinks outside the package are rejected.
    const fs::path packageRoot = root / "package";
    fs::create_directories(packageRoot);
    fs::create_directory_symlink(templateProject, packageRoot / "sub", symlinkError);
    ASSERT_FALSE(symlinkError);
    writeFile(packageRoot / "build-manifest.json",
              R"({ "format_version": 1, "engine_version": "1.0.0",
                   "layout": { "player": "bin/voyabon-player", "project": "sub" } })");
    const auto loadedPackage = player::loadPlayerProject(packageRoot);
    EXPECT_FALSE(loadedPackage.valid);
    bool sawManifestError = false;
    for (const auto& error : loadedPackage.errors) {
        if (error.code == "invalid-package-manifest") sawManifestError = true;
    }
    EXPECT_TRUE(sawManifestError);
}

TEST(Player, ProfileOpponentAiDefaultsAndValidates) {
    nlohmann::json legacy = nlohmann::json::parse(R"({
        "format_version": 1, "project": "P", "player_name": "A",
        "settings": { "quality_tier": 1, "show_hud_hints": true },
        "decks": { "player": "", "opponent": "" },
        "progression": { "completed_stages": [], "matches_played": 0, "matches_won": 0 }
    })");
    auto parsed = player::PlayerProfile::fromJSON(legacy);
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toJSON().dump();
    EXPECT_EQ(parsed->settings.opponentAi, (duel::AiPolicy{}));
    EXPECT_FALSE(parsed->toJSON()["settings"].contains("opponent_ai"));
    // Legacy settings serialize byte-identically (default policy omitted).
    const std::string legacySettingsDump = parsed->toJSON()["settings"].dump();
    EXPECT_EQ(legacySettingsDump, R"({"quality_tier":1,"show_hud_hints":true})");

    // An explicit legacy-equivalent object loads and canonicalizes back to the
    // omitted-default representation.
    nlohmann::json explicitDefault = legacy;
    explicitDefault["settings"]["opponent_ai"] = {
        {"difficulty", "normal"}, {"personality", "balanced"}, {"archetype", "midrange"}};
    auto normalized = player::PlayerProfile::fromJSON(explicitDefault);
    ASSERT_TRUE(normalized.has_value()) << normalized.error().toJSON().dump();
    EXPECT_EQ(normalized->settings.opponentAi, (duel::AiPolicy{}));
    EXPECT_EQ(normalized->toJSON()["settings"].dump(), legacySettingsDump);

    legacy["settings"]["opponent_ai"] = {
        {"difficulty", "easy"}, {"personality", "aggressive"}, {"archetype", "aggro"}};
    auto parsedAi = player::PlayerProfile::fromJSON(legacy);
    ASSERT_TRUE(parsedAi.has_value()) << parsedAi.error().toJSON().dump();
    EXPECT_EQ(parsedAi->settings.opponentAi,
              (duel::AiPolicy{duel::AiDifficulty::Easy, duel::AiPersonality::Aggressive,
                              duel::AiArchetype::Aggro}));
    EXPECT_EQ(parsedAi->toJSON()["settings"]["opponent_ai"].dump(),
              R"({"archetype":"aggro","difficulty":"easy","personality":"aggressive"})");

    nlohmann::json bad = legacy;
    bad["settings"]["opponent_ai"]["difficulty"] = "insane";
    auto badParsed = player::PlayerProfile::fromJSON(bad);
    ASSERT_FALSE(badParsed.has_value());
    EXPECT_EQ(badParsed.error().code, "invalid-type");
    EXPECT_EQ(badParsed.error().context.value("field", std::string()),
              "settings.opponent_ai.difficulty");
    EXPECT_EQ(badParsed.error().context.value("value", std::string()), "insane");

    nlohmann::json missing = legacy;
    missing["settings"]["opponent_ai"].erase("archetype");
    auto missingParsed = player::PlayerProfile::fromJSON(missing);
    ASSERT_FALSE(missingParsed.has_value());
    EXPECT_EQ(missingParsed.error().code, "missing-required-field");

    for (const auto& invalid :
         {nlohmann::json(nullptr), nlohmann::json::array(), nlohmann::json("normal")}) {
        nlohmann::json badShape = legacy;
        badShape["settings"]["opponent_ai"] = invalid;
        auto badShapeParsed = player::PlayerProfile::fromJSON(badShape);
        ASSERT_FALSE(badShapeParsed.has_value());
        EXPECT_EQ(badShapeParsed.error().code, "invalid-type");
    }
    nlohmann::json badField = legacy;
    badField["settings"]["opponent_ai"]["difficulty"] = 1;
    auto badFieldParsed = player::PlayerProfile::fromJSON(badField);
    ASSERT_FALSE(badFieldParsed.has_value());
    EXPECT_EQ(badFieldParsed.error().code, "invalid-type");
    nlohmann::json emptyField = legacy;
    emptyField["settings"]["opponent_ai"]["difficulty"] = "";
    auto emptyFieldParsed = player::PlayerProfile::fromJSON(emptyField);
    ASSERT_FALSE(emptyFieldParsed.has_value());
    EXPECT_EQ(emptyFieldParsed.error().code, "invalid-type");
}

TEST(Player, ProfileTutorialCompletionDefaultsAndValidates) {
    nlohmann::json legacy = nlohmann::json::parse(R"({
        "format_version": 1, "project": "P", "player_name": "A",
        "settings": { "quality_tier": 1, "show_hud_hints": true },
        "decks": { "player": "", "opponent": "" },
        "progression": { "completed_stages": [], "matches_played": 0, "matches_won": 0 }
    })");
    auto parsed = player::PlayerProfile::fromJSON(legacy);
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toJSON().dump();
    EXPECT_FALSE(parsed->tutorialCompleted);
    EXPECT_FALSE(parsed->toJSON()["progression"].contains("tutorial_completed"));
    // The default false is omitted so legacy profile bytes stay identical.
    EXPECT_EQ(parsed->toJSON()["progression"].dump(),
              R"({"completed_stages":[],"matches_played":0,"matches_won":0})");

    // Explicit false normalizes back to the omitted default.
    nlohmann::json explicitFalse = legacy;
    explicitFalse["progression"]["tutorial_completed"] = false;
    auto normalized = player::PlayerProfile::fromJSON(explicitFalse);
    ASSERT_TRUE(normalized.has_value()) << normalized.error().toJSON().dump();
    EXPECT_FALSE(normalized->tutorialCompleted);
    EXPECT_FALSE(normalized->toJSON()["progression"].contains("tutorial_completed"));

    nlohmann::json completed = legacy;
    completed["progression"]["tutorial_completed"] = true;
    auto parsedCompleted = player::PlayerProfile::fromJSON(completed);
    ASSERT_TRUE(parsedCompleted.has_value()) << parsedCompleted.error().toJSON().dump();
    EXPECT_TRUE(parsedCompleted->tutorialCompleted);
    EXPECT_EQ(parsedCompleted->toJSON()["progression"]["tutorial_completed"], true);
    EXPECT_EQ(
        parsedCompleted->toJSON()["progression"].dump(),
        R"({"completed_stages":[],"matches_played":0,"matches_won":0,"tutorial_completed":true})");

    for (const auto& invalid :
         {nlohmann::json(1), nlohmann::json(0), nlohmann::json("true"), nlohmann::json(nullptr),
          nlohmann::json::array(), nlohmann::json::object()}) {
        nlohmann::json bad = legacy;
        bad["progression"]["tutorial_completed"] = invalid;
        auto badParsed = player::PlayerProfile::fromJSON(bad);
        ASSERT_FALSE(badParsed.has_value());
        EXPECT_EQ(badParsed.error().code, "invalid-type");
        EXPECT_EQ(badParsed.error().context.value("field", std::string()),
                  "progression.tutorial_completed");
    }
}

TEST(Player, OpponentAiRunsDeterministicallyUntilHumanTurn) {
    const auto loaded = player::loadPlayerProject(sourceProject());
    ASSERT_TRUE(loaded.valid);
    ASSERT_TRUE(loaded.project.has_value());
    ASSERT_TRUE(loaded.config.has_value());
    const duel::AiPolicy policy{duel::AiDifficulty::Hard, duel::AiPersonality::Aggressive,
                                duel::AiArchetype::Aggro};
    const auto makeState = [&]() {
        player::PlayerState state;
        EXPECT_TRUE(player::beginMatch(state, *loaded.project, *loaded.config, 77));
        return state;
    };

    player::PlayerState first = makeState();
    ASSERT_EQ(duel::actingPlayerIndex(first.duel), player::kHumanSeat);
    auto idle = player::runOpponentAi(first, policy);
    EXPECT_TRUE(idle.ok);
    EXPECT_EQ(idle.actionsApplied, 0u);
    EXPECT_TRUE(first.log.empty());

    ASSERT_TRUE(
        player::applyPlayerAction(first, duel::DuelAction{duel::DuelActionType::EndTurn, "", 0}));
    const std::size_t beforeAi = first.log.size();
    auto run = player::runOpponentAi(first, policy);
    ASSERT_TRUE(run.ok) << run.error;
    EXPECT_GT(run.actionsApplied, 0u);
    EXPECT_EQ(first.log.size(), beforeAi + run.actionsApplied);
    EXPECT_EQ(run.matchOver, first.matchOver);
    if (!first.matchOver) {
        EXPECT_EQ(duel::actingPlayerIndex(first.duel), player::kHumanSeat);
    }

    // Same seed + human action + AI policy reproduces byte-identical state/log.
    player::PlayerState second = makeState();
    ASSERT_TRUE(
        player::applyPlayerAction(second, duel::DuelAction{duel::DuelActionType::EndTurn, "", 0}));
    auto runAgain = player::runOpponentAi(second, policy);
    ASSERT_TRUE(runAgain.ok) << runAgain.error;
    EXPECT_EQ(runAgain.actionsApplied, run.actionsApplied);
    EXPECT_EQ(duel::stateChecksum(second.duel), duel::stateChecksum(first.duel));
    ASSERT_EQ(second.log.size(), first.log.size());
    for (std::size_t index = 0; index < first.log.size(); ++index) {
        EXPECT_EQ(second.log[index].toJSON().dump(), first.log[index].toJSON().dump());
    }

    // The action cap is a structured error and leaves the state untouched.
    player::PlayerState capped = makeState();
    ASSERT_TRUE(
        player::applyPlayerAction(capped, duel::DuelAction{duel::DuelActionType::EndTurn, "", 0}));
    auto limited = player::runOpponentAi(capped, policy, 0);
    EXPECT_FALSE(limited.ok);
    EXPECT_EQ(limited.error, "ai-action-limit");
    EXPECT_EQ(capped.log.size(), 1u);

    player::PlayerState inactive;
    auto noMatch = player::runOpponentAi(inactive, policy);
    EXPECT_FALSE(noMatch.ok);
    EXPECT_EQ(noMatch.error, "no active match");

    // The supplied policy is actually used: on a tickCount % 3 == 0 decision
    // Easy yields EndTurn while the default policy plays Spark.
    const fs::path policyProject = makeMinimalProject("opponent-policy");
    const auto policyLoaded = player::loadPlayerProject(policyProject);
    ASSERT_TRUE(policyLoaded.valid);
    ASSERT_TRUE(policyLoaded.project.has_value());
    ASSERT_TRUE(policyLoaded.config.has_value());
    const auto makePolicyState = [&]() {
        player::PlayerState state;
        EXPECT_TRUE(player::beginMatch(state, *policyLoaded.project, *policyLoaded.config, 11));
        // Human end turn (tick 1, AI seat), AI end turn (tick 2, human seat),
        // human end turn (tick 3, AI seat).
        EXPECT_TRUE(player::applyPlayerAction(
            state, duel::DuelAction{duel::DuelActionType::EndTurn, "", 0}));
        EXPECT_TRUE(player::applyPlayerAction(
            state, duel::DuelAction{duel::DuelActionType::EndTurn, "", 0}));
        EXPECT_TRUE(player::applyPlayerAction(
            state, duel::DuelAction{duel::DuelActionType::EndTurn, "", 0}));
        return state;
    };
    player::PlayerState easyState = makePolicyState();
    ASSERT_EQ(easyState.duel.tickCount, 3u);
    ASSERT_EQ(duel::actingPlayerIndex(easyState.duel), player::kOpponentSeat);
    const auto easyRun = player::runOpponentAi(
        easyState, duel::AiPolicy{duel::AiDifficulty::Easy, duel::AiPersonality::Balanced,
                                  duel::AiArchetype::Midrange});
    ASSERT_TRUE(easyRun.ok) << easyRun.error;
    EXPECT_EQ(easyRun.actionsApplied, 1u);
    EXPECT_EQ(easyState.log.back().action, "end_turn");
    EXPECT_EQ(easyState.duel.players[0].hp, 20);

    player::PlayerState normalState = makePolicyState();
    const auto normalRun = player::runOpponentAi(normalState, duel::AiPolicy{});
    ASSERT_TRUE(normalRun.ok) << normalRun.error;
    EXPECT_GE(normalRun.actionsApplied, 1u);
    EXPECT_EQ(normalState.log.back().action, "play");
    EXPECT_LT(normalState.duel.players[0].hp, 20);
}

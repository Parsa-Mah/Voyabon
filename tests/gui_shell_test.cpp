// voyabon-gui - headless workspace preset tests (Phase 2 foundation).
#include <gtest/gtest.h>

#include "viewport.hpp"

namespace {

using voyabon::gui::ViewportState;
using voyabon::gui::Workspace;

TEST(Workspace, NamesAreStable) {
    EXPECT_STREQ(voyabon::gui::workspaceName(Workspace::Home), "Home");
    EXPECT_STREQ(voyabon::gui::workspaceName(Workspace::Art), "Art");
    EXPECT_STREQ(voyabon::gui::workspaceName(Workspace::Design), "Design");
    EXPECT_STREQ(voyabon::gui::workspaceName(Workspace::Code), "Code");
    EXPECT_STREQ(voyabon::gui::workspaceName(Workspace::AiOps), "AI Ops");
    EXPECT_STREQ(voyabon::gui::workspaceName(Workspace::Play), "Play");
}

TEST(Workspace, ParsesWorkspaceNames) {
    EXPECT_EQ(voyabon::gui::workspaceFromName("home"), Workspace::Home);
    EXPECT_EQ(voyabon::gui::workspaceFromName("art"), Workspace::Art);
    EXPECT_EQ(voyabon::gui::workspaceFromName("design"), Workspace::Design);
    EXPECT_EQ(voyabon::gui::workspaceFromName("code"), Workspace::Code);
    EXPECT_EQ(voyabon::gui::workspaceFromName("ai-ops"), Workspace::AiOps);
    EXPECT_EQ(voyabon::gui::workspaceFromName("aiops"), Workspace::AiOps);
    EXPECT_EQ(voyabon::gui::workspaceFromName("play"), Workspace::Play);
    EXPECT_FALSE(voyabon::gui::workspaceFromName("bogus").has_value());
}

TEST(Workspace, ArtPrioritizesAssetsAndPreview) {
    ViewportState viewport;
    voyabon::gui::setWorkspace(viewport, Workspace::Art);
    EXPECT_EQ(viewport.workspace, Workspace::Art);
    EXPECT_TRUE(viewport.showAssets);
    EXPECT_TRUE(viewport.showPreview);
    EXPECT_FALSE(viewport.showEditor);
    EXPECT_FALSE(viewport.showDuel);
    EXPECT_FALSE(viewport.showBalance);
    EXPECT_FALSE(viewport.showReplay);
}

TEST(Workspace, DesignShowsEditorAndPreview) {
    ViewportState viewport;
    voyabon::gui::setWorkspace(viewport, Workspace::Design);
    EXPECT_TRUE(viewport.showEditor);
    EXPECT_TRUE(viewport.showPreview);
    EXPECT_TRUE(viewport.showProject);
    EXPECT_TRUE(viewport.showBalance);
    EXPECT_TRUE(viewport.showReplay);
    EXPECT_FALSE(viewport.showAssets);
}

TEST(Workspace, PlayShowsDuelWithoutProjectSidebar) {
    ViewportState viewport;
    voyabon::gui::setWorkspace(viewport, Workspace::Play);
    EXPECT_TRUE(viewport.showDuel);
    EXPECT_TRUE(viewport.showPreview);
    EXPECT_FALSE(viewport.showProject);
    EXPECT_FALSE(viewport.showEditor);
    EXPECT_FALSE(viewport.showBalance);
    EXPECT_TRUE(viewport.showReplay);
}

TEST(Workspace, SwitchingResetsVisibility) {
    ViewportState viewport;
    voyabon::gui::setWorkspace(viewport, Workspace::AiOps);
    EXPECT_TRUE(viewport.showAiOps);
    EXPECT_TRUE(viewport.showConsole);
    EXPECT_FALSE(viewport.showEditor);

    voyabon::gui::setWorkspace(viewport, Workspace::Code);
    EXPECT_FALSE(viewport.showAiOps);
    EXPECT_FALSE(viewport.showBalance);
    EXPECT_FALSE(viewport.showReplay);
    EXPECT_FALSE(viewport.showEditor);
    EXPECT_FALSE(viewport.showConsole);
    EXPECT_FALSE(viewport.showDiagnostics);
    EXPECT_TRUE(viewport.showCode);
    EXPECT_TRUE(viewport.showProject);
}

TEST(Workspace, CodeShowsCodeWorkspaceInsteadOfCardEditor) {
    ViewportState viewport;
    voyabon::gui::setWorkspace(viewport, Workspace::Code);
    EXPECT_TRUE(viewport.showCode);
    EXPECT_TRUE(viewport.showProject);
    EXPECT_FALSE(viewport.showEditor);
    EXPECT_FALSE(viewport.showInspector);
    EXPECT_FALSE(viewport.showPreview);
    EXPECT_FALSE(viewport.showDiagnostics);
    EXPECT_FALSE(viewport.showBalance);
    EXPECT_FALSE(viewport.showReplay);
    EXPECT_FALSE(viewport.showAssets);
    EXPECT_FALSE(viewport.showAiOps);
    EXPECT_FALSE(viewport.showDuel);
    EXPECT_FALSE(viewport.showConsole);
}

TEST(ActionLogSummary, FormatsAllDeclaredOutcomesHeadlessly) {
    voyabon::gui::LogEntry entry;
    entry.action = "play";
    entry.damage = 2;
    entry.heal = 3;
    entry.draw = 1;
    entry.entityDamage = 4;
    entry.entityHeal = 5;
    entry.destroy = 1;
    entry.exile = 2;
    entry.discard = 3;
    entry.targetInstanceId = 77;
    entry.alternativeCost = true;
    EXPECT_EQ(voyabon::gui::formatActionOutcome(entry),
              "2 damage, 3 heal, draw 1, 4 entity damage, 5 entity heal, "
              "destroy 1, exile 2, discard 3, target #77, alt cost");

    voyabon::gui::LogEntry empty;
    empty.action = "play";
    EXPECT_EQ(voyabon::gui::formatActionOutcome(empty), "no immediate effect");
}

}  // namespace

TEST(PlayPickerState, ResetsOnRestartAndAppliedAction) {
    ViewportState viewport;
    voyabon::core::Project project;
    project.name = "PickerState";
    project.version = "0.1.0";
    project.matchConfig = voyabon::core::MatchConfig{2, 16};
    project.cards = {voyabon::core::CardDefinition("spark", "Spark", 0)};
    project.decks = {voyabon::core::Deck("deck", {{"spark", 1}})};
    voyabon::duel::DuelConfig config;
    config.hp = 20;
    config.startingHand = 1;
    config.drawPerTurn = 0;
    config.startingMana = 0;
    config.manaPerTurn = 0;
    config.manaCap = 1;
    config.deckIds = {"deck", "deck"};
    viewport.project = project;
    viewport.config = config;
    voyabon::gui::restart(viewport);
    ASSERT_TRUE(viewport.error.empty());

    viewport.playPicker.stage = voyabon::play::PlayPickerStage::ChoosingTarget;
    viewport.playPicker.cardInstanceId = 7;
    viewport.playPicker.alternativeCost = true;
    viewport.playPicker.page = 2;
    voyabon::gui::restart(viewport);
    EXPECT_FALSE(viewport.playPicker.active());
    EXPECT_EQ(viewport.playPicker.cardInstanceId, 0u);
    EXPECT_EQ(viewport.playPicker.page, 0u);

    viewport.playPicker.stage = voyabon::play::PlayPickerStage::ChoosingMode;
    viewport.playPicker.cardInstanceId = 9;
    ASSERT_TRUE(voyabon::gui::applyDuelAction(
        viewport, *viewport.project,
        voyabon::duel::DuelAction{voyabon::duel::DuelActionType::EndTurn, "", 0}));
    EXPECT_FALSE(viewport.playPicker.active());
    EXPECT_EQ(viewport.playPicker.cardInstanceId, 0u);
}

TEST(PlayUiState, RestartUsesSelectedDecksAndPreservesScreen) {
    ViewportState viewport;
    voyabon::core::Project project;
    project.name = "PlayUiState";
    project.version = "0.1.0";
    project.matchConfig = voyabon::core::MatchConfig{2, 16};
    project.cards = {voyabon::core::CardDefinition("spark", "Spark", 0),
                     voyabon::core::CardDefinition("mend", "Mend", 0)};
    project.decks = {voyabon::core::Deck("deck-a", {{"spark", 2}}),
                     voyabon::core::Deck("deck-b", {{"mend", 2}})};
    voyabon::duel::DuelConfig config;
    config.hp = 20;
    config.startingHand = 0;
    config.drawPerTurn = 0;
    config.startingMana = 0;
    config.manaPerTurn = 0;
    config.manaCap = 1;
    config.deckIds = {"deck-a", "deck-a"};
    viewport.project = project;
    viewport.config = config;
    voyabon::gui::restart(viewport);
    ASSERT_TRUE(viewport.error.empty());
    EXPECT_EQ(viewport.playUi.playerDeckId, "deck-a");
    EXPECT_EQ(viewport.playUi.opponentDeckId, "deck-a");

    viewport.playUi.playerDeckId = "deck-b";
    viewport.playUi.opponentDeckId = "deck-a";
    viewport.playUi.screen = voyabon::play::PlayUiScreen::MainMenu;
    viewport.playUi.settings.qualityTier = voyabon::render2d::QualityTier::High;
    viewport.playUi.settings.showHudHints = false;
    voyabon::gui::restart(viewport);
    ASSERT_TRUE(viewport.error.empty());
    EXPECT_EQ(viewport.playUi.screen, voyabon::play::PlayUiScreen::MainMenu);
    EXPECT_EQ(viewport.playUi.playerDeckId, "deck-b");
    EXPECT_EQ(viewport.playUi.opponentDeckId, "deck-a");
    EXPECT_EQ(viewport.playUi.settings.qualityTier, voyabon::render2d::QualityTier::High);
    EXPECT_FALSE(viewport.playUi.settings.showHudHints);
    ASSERT_EQ(viewport.duel.players.size(), 2u);
    ASSERT_FALSE(viewport.duel.players[0].deck.empty());
    for (const auto& instance : viewport.duel.players[0].deck) {
        EXPECT_EQ(instance.cardId, "mend");
    }
    ASSERT_FALSE(viewport.duel.players[1].deck.empty());
    for (const auto& instance : viewport.duel.players[1].deck) {
        EXPECT_EQ(instance.cardId, "spark");
    }
}

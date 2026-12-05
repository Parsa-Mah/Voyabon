// voyabon-gui - viewport rendering implementation (D-08 split).
#include "render.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>

#include <imgui.h>
#include <imgui_stdlib.h>

#include "card_view.hpp"
#include "viewport.hpp"

namespace voyabon::gui {
namespace {

const core::CardDefinition* findCard(const core::Project& project,
                                     const std::string& cardId) {
    for (const auto& card : project.cards) {
        if (card.id == cardId) return &card;
    }
    return nullptr;
}

ImVec4 severityColor(const std::string& severity) {
    if (severity == "error") return ImVec4(1.0f, 0.45f, 0.40f, 1.0f);
    if (severity == "warning") return ImVec4(0.95f, 0.80f, 0.30f, 1.0f);
    return ImVec4(0.55f, 0.75f, 0.95f, 1.0f);
}

void drawDiagnostics(ViewportState& viewport) {
    if (!ImGui::CollapsingHeader("Diagnostics - build-play-read-fix (M6c)",
                                 ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }

    if (ImGui::Button("Run check")) {
        runCheck(viewport, /*compile=*/false);
    }
    ImGui::SameLine();
    if (ImGui::Button("Compile + check")) {
        ImGui::OpenPopup("Compile from DSL?");
    }
    ImGui::SameLine();
    ImGui::TextDisabled(
        "(Run check never writes; Compile is confirmed separately)");

    if (ImGui::BeginPopupModal("Compile from DSL?", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped(
            "This rewrites cards/*.json from cards/*.dsl. Any unsaved card "
            "editor changes will be discarded.");
        if (ImGui::Button("Compile")) {
            runCheck(viewport, /*compile=*/true);
            if (viewport.check.compile.ok) {
                viewport.editor.clear();
                viewport.selectedCardId.clear();
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    if (!viewport.hasCheck) {
        ImGui::TextDisabled("not run yet");
        return;
    }

    const auto& report = viewport.check;
    ImGui::TextColored(report.ok ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f)
                                 : ImVec4(1.0f, 0.45f, 0.40f, 1.0f),
                       "%s", report.ok ? "ok" : "errors");
    ImGui::SameLine();
    ImGui::TextDisabled("| compile %s | load %s | validate %s | simulate %s",
                        report.compile.ran ? (report.compile.ok ? "ok" : "fail") : "skip",
                        report.load.ran ? (report.load.ok ? "ok" : "fail") : "skip",
                        report.validate.ran ? (report.validate.ok ? "ok" : "fail") : "skip",
                        report.simulate.ran ? (report.simulate.ok ? "ok" : "fail") : "skip");

    if (report.summary.has_value()) {
        ImGui::Text("match: winner %s (%s) after %llu tick(s)",
                    report.summary->winner.c_str(), report.summary->reason.c_str(),
                    static_cast<unsigned long long>(report.summary->state.tickCount));
    }

    ImGui::BeginChild("diagnostics-log", ImVec2(0.0f, 150.0f), ImGuiChildFlags_Borders);
    for (const auto& diagnostic : report.diagnostics) {
        ImGui::TextColored(severityColor(diagnostic.severity), "[%s/%s] %s: %s",
                           diagnostic.severity.c_str(),
                           agent::stageName(diagnostic.stage),
                           diagnostic.code.c_str(), diagnostic.message.c_str());
    }
    ImGui::EndChild();
}

std::optional<duel::DuelAction> drawPlayerPanel(
    ViewportState& viewport, const core::Project& project,
    const duel::DuelConfig& config, std::size_t index, bool matchOver) {
    std::optional<duel::DuelAction> pendingAction;
    auto& player = viewport.duel.players[index];
    const bool isCurrent = !matchOver &&
        static_cast<std::int32_t>(index) == viewport.duel.currentPlayer;

    ImGui::BeginGroup();
    ImGui::Text("%s%s", player.id.c_str(), isCurrent ? "   <- current turn" : "");
    ImGui::Separator();

    const float hpFraction = config.hp == 0
        ? 0.0f
        : static_cast<float>(player.hp) / static_cast<float>(config.hp);
    const std::string hpLabel =
        std::to_string(player.hp) + " / " + std::to_string(config.hp) + " HP";
    ImGui::ProgressBar(hpFraction, ImVec2(-1.0f, 0.0f), hpLabel.c_str());

    const float manaFraction = player.maxMana == 0
        ? 0.0f
        : static_cast<float>(player.mana) / static_cast<float>(player.maxMana);
    const std::string manaLabel =
        std::to_string(player.mana) + " / " + std::to_string(player.maxMana) + " mana";
    ImGui::ProgressBar(manaFraction, ImVec2(-1.0f, 0.0f), manaLabel.c_str());

    ImGui::Text("deck: %zu card(s)   played: %zu card(s)",
                player.deck.size(), player.played.size());
    ImGui::Separator();
    ImGui::Text("hand (%zu):", player.hand.size());
    const CardViewMetrics metrics = cardViewMetrics();
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float available = ImGui::GetContentRegionAvail().x;
    const int perRow = std::max(
        1, static_cast<int>((available + spacing) / (metrics.width + spacing)));
    for (std::size_t i = 0; i < player.hand.size(); ++i) {
        if (i % static_cast<std::size_t>(perRow) != 0) ImGui::SameLine();
        const auto& instance = player.hand[i];
        const auto* card = findCard(project, instance.cardId);
        if (card == nullptr) {
            ImGui::TextDisabled("%s (missing card)", instance.cardId.c_str());
            continue;
        }
        const bool affordable =
            static_cast<std::int64_t>(card->cost) <=
            static_cast<std::int64_t>(player.mana);
        if (!pendingAction &&
            drawCardView(*card, instance, isCurrent, affordable)) {
            pendingAction = duel::DuelAction{
                duel::DuelActionType::PlayCard, instance.cardId,
                instance.instanceId};
        }
    }
    if (player.hand.empty()) {
        ImGui::TextDisabled("(empty)");
    }
    ImGui::EndGroup();
    return pendingAction;
}

void selectCard(ViewportState& viewport, const core::CardDefinition& card) {
    if (viewport.editor.active() && viewport.editor.card().id == card.id) return;
    if (viewport.editor.active() && viewport.editor.dirty()) {
        viewport.uiMessage =
            "Save or discard the current card before selecting another.";
        return;
    }
    viewport.editor.begin(card);
    viewport.selectedCardId = card.id;
    viewport.uiMessage.clear();
}

void saveEditor(ViewportState& viewport) {
    const bool wasNew = viewport.editor.isNew();
    auto errors = viewport.editor.save(viewport.projectPath, *viewport.project);
    if (!errors.empty()) {
        viewport.uiMessage = errors.front().message;
        return;
    }
    const std::string id = viewport.editor.card().id;
    viewport.uiMessage = "saved cards/" + id + ".json";
    if (wasNew) viewport.uiMessage += " - add it to a deck to play it";
    if (reloadProject(viewport)) {
        runCheck(viewport, /*compile=*/false);
    } else {
        viewport.uiMessage += " (reload failed; see the rules error)";
    }
}

void selectDeck(ViewportState& viewport, const core::Deck& deck) {
    if (viewport.deckEditor.active() &&
        viewport.deckEditor.deck().id == deck.id) {
        // Pick up reloaded contents while there is nothing unsaved.
        if (!viewport.deckEditor.dirty()) viewport.deckEditor.begin(deck);
        return;
    }
    if (viewport.deckEditor.active() && viewport.deckEditor.dirty()) {
        viewport.uiMessage =
            "Save or discard the current deck before selecting another.";
        return;
    }
    viewport.deckEditor.begin(deck);
    viewport.selectedDeckId = deck.id;
    viewport.uiMessage.clear();
    if (findCard(*viewport.project, viewport.deckAddCardId) == nullptr) {
        viewport.deckAddCardId = viewport.project->cards.empty()
            ? std::string{}
            : viewport.project->cards.front().id;
    }
}

void saveDeck(ViewportState& viewport) {
    const std::string id = viewport.deckEditor.deck().id;
    auto errors =
        viewport.deckEditor.save(viewport.projectPath, *viewport.project);
    if (!errors.empty()) {
        viewport.uiMessage = errors.front().message;
        return;
    }
    viewport.uiMessage =
        "saved deck " + id + " - the duel restarted with the new deck";
    if (!reloadProject(viewport)) {
        viewport.uiMessage += " (reload failed; see the rules error)";
        return;
    }
    runCheck(viewport, /*compile=*/false);
}

void drawProjectPanel(ViewportState& viewport) {
    const auto& project = *viewport.project;

    ImGui::TextDisabled("PROJECT");
    ImGui::Text("%s", project.name.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("%s", project.version.c_str());
    ImGui::Separator();

    if (ImGui::Button("New card")) {
        viewport.newCardId = "new-card";
        viewport.newCardName = "New Card";
        ImGui::OpenPopup("New card");
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(viewport.editor.dirty());
    if (ImGui::Button("Reload")) {
        if (reloadProject(viewport)) {
            viewport.uiMessage = "project reloaded";
            runCheck(viewport, /*compile=*/false);
        }
    }
    ImGui::EndDisabled();

    if (ImGui::BeginPopupModal("New card", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::InputText("Id", &viewport.newCardId);
        ImGui::InputText("Name", &viewport.newCardName);

        bool duplicate = false;
        for (const auto& card : project.cards) {
            if (card.id == viewport.newCardId) duplicate = true;
        }
        if (!isValidCardId(viewport.newCardId)) {
            ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f),
                               "id must use lowercase letters, digits, '-', '_', "
                               "'.'; max 64 chars");
        } else if (duplicate) {
            ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f),
                               "id already exists");
        }

        ImGui::BeginDisabled(!isValidCardId(viewport.newCardId) || duplicate);
        if (ImGui::Button("Create")) {
            viewport.editor.beginNew(
                viewport.newCardId,
                viewport.newCardName.empty() ? viewport.newCardId
                                             : viewport.newCardName);
            viewport.selectedCardId = viewport.newCardId;
            viewport.uiMessage.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::Separator();
    ImGui::Text("Cards (%zu)", project.cards.size());
    if (viewport.editor.active() && viewport.editor.isNew()) {
        const std::string label =
            viewport.editor.card().name + "  (new)";
        ImGui::Selectable(label.c_str(), true);
    }
    for (const auto& card : project.cards) {
        const bool selected = card.id == viewport.selectedCardId;
        std::string label = card.name + "  (" + card.id + ")";
        if (viewport.editor.active() && viewport.editor.dirty() &&
            viewport.editor.card().id == card.id) {
            label += " *";
        }
        if (ImGui::Selectable(label.c_str(), selected)) selectCard(viewport, card);
    }

    ImGui::Separator();
    ImGui::Text("Decks (%zu)", project.decks.size());
    for (const auto& deck : project.decks) {
        std::uint64_t total = 0;
        for (const auto& entry : deck.cards) total += entry.quantity;
        std::string label = deck.id + "  (" + std::to_string(total) + " cards)";
        if (viewport.deckEditor.active() && viewport.deckEditor.dirty() &&
            viewport.deckEditor.deck().id == deck.id) {
            label += " *";
        }
        if (ImGui::Selectable(label.c_str(), deck.id == viewport.selectedDeckId)) {
            selectDeck(viewport, deck);
        }
    }

    if (!viewport.uiMessage.empty()) {
        ImGui::Separator();
        ImGui::TextWrapped("%s", viewport.uiMessage.c_str());
    }
}

void drawEditorPanel(ViewportState& viewport) {
    if (!viewport.editor.active()) {
        if (ImGui::CollapsingHeader("Card editor")) {
            ImGui::TextDisabled("Select a card in the project tree.");
        }
        return;
    }
    if (!ImGui::CollapsingHeader("Card editor",
                                 ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }

    auto& editor = viewport.editor;

    ImGui::Text("id: %s", editor.card().id.c_str());
    if (editor.isNew()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.50f, 0.80f, 1.0f, 1.0f), "(new)");
    }
    if (editor.dirty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f),
                           "unsaved changes");
    }

    std::string name = editor.card().name;
    if (ImGui::InputText("Name", &name)) editor.setName(name);

    int cost = editor.card().cost;
    if (ImGui::InputInt("Cost", &cost)) {
        editor.setCost(std::clamp(cost, 0, std::numeric_limits<std::int32_t>::max()));
    }

    ImGui::Separator();
    ImGui::Text("Effects (%zu)", editor.card().effects.size());
    std::optional<std::size_t> removeIndex;
    for (std::size_t i = 0; i < editor.card().effects.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        const std::string type = editor.card().effects[i].type;
        const int amount =
            editor.card().effects[i].payload.value("amount", 1);
        const std::string target = editor.card().effects[i].payload.value(
            "target", type == "damage" ? "enemy" : "self");

        ImGui::SetNextItemWidth(100.0f);
        if (ImGui::BeginCombo("Type", type.c_str())) {
            for (const char* option : {"damage", "heal", "draw"}) {
                if (ImGui::Selectable(option, type == option)) {
                    editor.setEffectType(i, option);
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(80.0f);
        int editAmount = amount;
        if (ImGui::InputInt("Amount", &editAmount)) {
            editor.setEffectAmount(i, editAmount);
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90.0f);
        if (ImGui::BeginCombo("Target", target.c_str())) {
            for (const char* option : {"self", "enemy"}) {
                if (ImGui::Selectable(option, target == option)) {
                    editor.setEffectTarget(i, option);
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove")) removeIndex = i;
        ImGui::PopID();
    }
    if (removeIndex.has_value()) editor.removeEffect(*removeIndex);

    ImGui::BeginDisabled(editor.card().effects.size() >= kMaxEditorEffects);
    if (ImGui::Button("Add effect")) editor.addEffect();
    ImGui::EndDisabled();

    ImGui::Separator();
    const auto currentValidation = editor.validate();
    ImGui::BeginDisabled(!editor.dirty() || !currentValidation.valid);
    if (ImGui::Button("Save card")) saveEditor(viewport);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!editor.dirty());
    if (ImGui::Button("Discard")) {
        editor.discard();
        if (!editor.active()) viewport.selectedCardId.clear();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!editor.canUndo());
    if (ImGui::Button("Undo")) editor.undo();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!editor.canRedo());
    if (ImGui::Button("Redo")) editor.redo();
    ImGui::EndDisabled();

    if (!ImGui::GetIO().WantTextInput && ImGui::GetIO().KeyCtrl) {
        if (ImGui::IsKeyPressed(ImGuiKey_Z)) editor.undo();
        if (ImGui::IsKeyPressed(ImGuiKey_Y)) editor.redo();
        if (ImGui::IsKeyPressed(ImGuiKey_S) && editor.dirty() &&
            currentValidation.valid) {
            saveEditor(viewport);
        }
    }

    for (std::size_t i = 0;
         i < currentValidation.errors.size() && i < 3; ++i) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s: %s",
                           currentValidation.errors[i].code.c_str(),
                           currentValidation.errors[i].message.c_str());
    }
}

void drawDeckPanel(ViewportState& viewport) {
    if (!viewport.deckEditor.active()) {
        if (ImGui::CollapsingHeader("Deck editor")) {
            ImGui::TextDisabled(
                "Select a deck in the project tree to add or remove cards.");
        }
        return;
    }
    if (!ImGui::CollapsingHeader("Deck editor",
                                 ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }

    auto& editor = viewport.deckEditor;
    const auto& project = *viewport.project;

    ImGui::Text("id: %s", editor.deck().id.c_str());
    if (editor.dirty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f),
                           "unsaved changes");
    }

    std::optional<std::size_t> removeIndex;
    for (std::size_t i = 0; i < editor.deck().cards.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        const auto& entry = editor.deck().cards[i];
        const auto* card = findCard(project, entry.cardId);
        ImGui::Text("%s (%s)", card != nullptr ? card->name.c_str() : "(missing)",
                    entry.cardId.c_str());
        ImGui::SameLine();
        ImGui::SetNextItemWidth(80.0f);
        int quantity = static_cast<int>(entry.quantity);
        if (ImGui::InputInt("Qty", &quantity)) {
            const int clamped = std::clamp(
                quantity, 1, static_cast<int>(core::kMaxDeckQuantity));
            editor.setQuantityAt(i, static_cast<std::uint32_t>(clamped));
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove")) removeIndex = i;
        ImGui::PopID();
    }
    if (removeIndex.has_value()) {
        const std::string cardId = editor.deck().cards[*removeIndex].cardId;
        editor.removeCard(cardId);
    }
    if (editor.deck().cards.empty()) {
        ImGui::TextDisabled("(empty - a deck needs at least one card entry)");
    }

    ImGui::Separator();
    const auto* addCard = findCard(project, viewport.deckAddCardId);
    const std::string currentLabel =
        addCard != nullptr
            ? addCard->name + " (" + addCard->id + ")"
            : std::string("select a card...");
    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::BeginCombo("Add card", currentLabel.c_str())) {
        for (const auto& card : project.cards) {
            const std::string label = card.name + " (" + card.id + ")";
            if (ImGui::Selectable(label.c_str(),
                                  card.id == viewport.deckAddCardId)) {
                viewport.deckAddCardId = card.id;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(addCard == nullptr);
    if (ImGui::Button("Add")) editor.addCard(viewport.deckAddCardId);
    ImGui::EndDisabled();

    ImGui::Separator();
    const auto validation = editor.validate(project);
    ImGui::BeginDisabled(!editor.dirty() || !validation.valid);
    if (ImGui::Button("Save deck")) saveDeck(viewport);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!editor.dirty());
    if (ImGui::Button("Discard deck")) editor.discard();
    ImGui::EndDisabled();

    for (std::size_t i = 0;
         i < validation.errors.size() && i < 3; ++i) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s: %s",
                           validation.errors[i].code.c_str(),
                           validation.errors[i].message.c_str());
    }
}

}  // namespace

void drawViewport(ViewportState& viewport) {
    const auto& project = *viewport.project;
    const auto& config = *viewport.config;
    const MatchOutcome outcome = matchOutcome(viewport.duel, project);
    const bool matchOver = outcome != MatchOutcome::InProgress;

    const ImGuiViewport* mainViewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(mainViewport->WorkPos);
    ImGui::SetNextWindowSize(mainViewport->WorkSize);
    const ImGuiWindowFlags windowFlags =
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("Voyabon viewport", nullptr, windowFlags);

    const float sidebarWidth = ImGui::GetFontSize() * 16.0f;
    ImGui::BeginChild("project-panel", ImVec2(sidebarWidth, 0.0f),
                      ImGuiChildFlags_Borders);
    drawProjectPanel(viewport);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("main-panel", ImVec2(0.0f, 0.0f));

    // Header: project identity + tick + turn/result.
    ImGui::Text("%s  %s", project.name.c_str(), project.version.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| tick %llu | %s",
                        static_cast<unsigned long long>(viewport.duel.tickCount),
                        matchOver ? outcomeLabel(outcome) : "in progress");
    if (matchOver) {
        ImGui::SameLine();
        if (outcome == MatchOutcome::Eliminated) {
            ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f), "| winner: %s",
                               viewport.duel.players[viewport.duel.winner].id.c_str());
        } else {
            ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "| result: %s",
                               outcomeLabel(outcome));
        }
    } else {
        ImGui::SameLine();
        ImGui::Text("| turn: %s",
                    viewport.duel.players[viewport.duel.currentPlayer].id.c_str());
    }
    ImGui::Separator();
    drawEditorPanel(viewport);
    drawDeckPanel(viewport);
    ImGui::Separator();

    // Two player panels side by side. A clicked card is applied after the
    // table is laid out: applying it mid-loop would replace DuelState while
    // the panel still holds references into it.
    std::optional<duel::DuelAction> pendingAction;
    if (ImGui::BeginTable("players", 2,
                          ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInnerV)) {
        for (std::size_t i = 0; i < viewport.duel.players.size(); ++i) {
            ImGui::TableNextColumn();
            if (auto action = drawPlayerPanel(viewport, project, config, i, matchOver)) {
                pendingAction = std::move(*action);
            }
        }
        ImGui::EndTable();
    }
    if (pendingAction.has_value()) {
        applyDuelAction(viewport, project, *pendingAction);
    }

    ImGui::Separator();

    // Play-mode controls: every change goes through the rules API.
    if (!matchOver) {
        if (ImGui::Button("End turn")) {
            applyDuelAction(viewport, project, duel::DuelAction{});
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(click a hand card above to play it)");
    } else {
        ImGui::TextDisabled("match over");
    }
    ImGui::SameLine();
    if (ImGui::Button("Restart")) {
        restart(viewport);
    }
    if (!viewport.error.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "rules error: %s",
                           viewport.error.c_str());
    }

    ImGui::Separator();
    drawDiagnostics(viewport);

    ImGui::Separator();
    ImGui::TextDisabled("action log (UI-only; game state changes only through applyAction)");
    ImGui::BeginChild("action-log", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    for (const auto& entry : viewport.log) {
        if (entry.action == "play") {
            std::string outcome = std::to_string(entry.damage) + " damage";
            if (entry.heal > 0) outcome += ", " + std::to_string(entry.heal) + " heal";
            if (entry.draw > 0) outcome += ", draw " + std::to_string(entry.draw);
            ImGui::Text("t%llu  %s  plays %s (%s)",
                        static_cast<unsigned long long>(entry.tick), entry.player.c_str(),
                        entry.cardId.c_str(), outcome.c_str());
        } else {
            ImGui::Text("t%llu  %s  ends turn",
                        static_cast<unsigned long long>(entry.tick), entry.player.c_str());
        }
    }
    if (viewport.log.empty()) {
        ImGui::TextDisabled("(no actions yet)");
    }
    // Keep the log pinned to the newest entry unless the user scrolled up.
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f) {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();  // action-log
    ImGui::EndChild();  // main-panel

    ImGui::End();
}

}  // namespace voyabon::gui

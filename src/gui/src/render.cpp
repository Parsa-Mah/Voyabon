// voyabon-gui - viewport rendering implementation (D-08 split).
#include "render.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include "asset_textures.hpp"
#include "card_view.hpp"
#include "viewport.hpp"
#include "voyabon/api.hpp"
#include "voyabon/editor.hpp"

namespace voyabon::gui {
namespace {

const core::CardDefinition* findCard(const core::Project& project, const std::string& cardId) {
    for (const auto& card : project.cards) {
        if (card.id == cardId) return &card;
    }
    return nullptr;
}

const core::Deck* findDeck(const core::Project& project, const std::string& deckId) {
    for (const auto& deck : project.decks) {
        if (deck.id == deckId) return &deck;
    }
    return nullptr;
}

editor::DocumentId cardDocumentId(const std::string& id) {
    return editor::DocumentId{editor::DocumentKind::Card, id};
}

editor::DocumentId deckDocumentId(const std::string& id) {
    return editor::DocumentId{editor::DocumentKind::Deck, id};
}

std::string cardEtag(const core::CardDefinition& card) {
    return api::contentEtag(card.toJSON());
}

std::string deckEtag(const core::Deck& deck) {
    return api::contentEtag(api::deckToJSON(deck));
}

std::string documentTitle(const core::CardDefinition& card) {
    return card.name + "  [" + card.id + "]";
}

std::string documentTitle(const core::Deck& deck) {
    return deck.id;
}

void openCardDocument(ViewportState& viewport, const core::CardDefinition& card,
                      bool isNew = false) {
    const auto id = cardDocumentId(card.id);
    if (auto* doc = viewport.documents.find(id)) {
        doc->title = documentTitle(card);
        if (!doc->dirty) doc->etag = cardEtag(card);
        if (isNew) doc->dirty = true;
        viewport.documents.activate(id);
        return;
    }
    viewport.documents.open(editor::DocumentInfo{id, documentTitle(card), cardEtag(card), isNew});
}

void openDeckDocument(ViewportState& viewport, const core::Deck& deck) {
    const auto id = deckDocumentId(deck.id);
    if (auto* doc = viewport.documents.find(id)) {
        doc->title = documentTitle(deck);
        if (!doc->dirty) doc->etag = deckEtag(deck);
        viewport.documents.activate(id);
        return;
    }
    viewport.documents.open(editor::DocumentInfo{id, documentTitle(deck), deckEtag(deck), false});
}

void syncDocumentState(ViewportState& viewport) {
    if (viewport.editor.active()) {
        const auto id = cardDocumentId(viewport.editor.card().id);
        auto* doc = viewport.documents.find(id);
        if (doc == nullptr) {
            openCardDocument(viewport, viewport.editor.card(), viewport.editor.isNew());
        } else {
            doc->dirty = viewport.editor.dirty();
            doc->title = documentTitle(viewport.editor.card());
            if (!doc->dirty) doc->etag = cardEtag(viewport.editor.card());
        }
    }
    if (viewport.deckEditor.active()) {
        const auto id = deckDocumentId(viewport.deckEditor.deck().id);
        auto* doc = viewport.documents.find(id);
        if (doc == nullptr) {
            openDeckDocument(viewport, viewport.deckEditor.deck());
        } else {
            doc->dirty = viewport.deckEditor.dirty();
            doc->title = documentTitle(viewport.deckEditor.deck());
            if (!doc->dirty) doc->etag = deckEtag(viewport.deckEditor.deck());
        }
    }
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
    ImGui::TextDisabled("(Run check never writes; Compile is confirmed separately)");

    if (ImGui::BeginPopupModal("Compile from DSL?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("This rewrites cards/*.json from cards/*.dsl. Any unsaved card "
                           "editor changes will be discarded.");
        if (ImGui::Button("Compile")) {
            runCheck(viewport, /*compile=*/true);
            if (viewport.check.compile.ok) {
                viewport.editor.clear();
                viewport.selectedCardId.clear();
                viewport.deckEditor.clear();
                viewport.selectedDeckId.clear();
                viewport.documents.clear();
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
        ImGui::Text("match: winner %s (%s) after %llu tick(s)", report.summary->winner.c_str(),
                    report.summary->reason.c_str(),
                    static_cast<unsigned long long>(report.summary->state.tickCount));
    }

    ImGui::BeginChild("diagnostics-log", ImVec2(0.0f, 150.0f), ImGuiChildFlags_Borders);
    for (const auto& diagnostic : report.diagnostics) {
        ImGui::TextColored(severityColor(diagnostic.severity), "[%s/%s] %s: %s",
                           diagnostic.severity.c_str(), agent::stageName(diagnostic.stage),
                           diagnostic.code.c_str(), diagnostic.message.c_str());
    }
    ImGui::EndChild();
}

std::optional<duel::DuelAction> drawPlayerPanel(ViewportState& viewport,
                                                const core::Project& project,
                                                const duel::DuelConfig& config, std::size_t index,
                                                bool matchOver) {
    std::optional<duel::DuelAction> pendingAction;
    auto& player = viewport.duel.players[index];
    const bool isCurrent =
        !matchOver && static_cast<std::int32_t>(index) == viewport.duel.currentPlayer;

    ImGui::BeginGroup();
    ImGui::Text("%s%s", player.id.c_str(), isCurrent ? "   <- current turn" : "");
    ImGui::Separator();

    const float hpFraction =
        config.hp == 0 ? 0.0f : static_cast<float>(player.hp) / static_cast<float>(config.hp);
    const std::string hpLabel =
        std::to_string(player.hp) + " / " + std::to_string(config.hp) + " HP";
    ImGui::ProgressBar(hpFraction, ImVec2(-1.0f, 0.0f), hpLabel.c_str());

    const float manaFraction =
        player.maxMana == 0 ? 0.0f
                            : static_cast<float>(player.mana) / static_cast<float>(player.maxMana);
    const std::string manaLabel =
        std::to_string(player.mana) + " / " + std::to_string(player.maxMana) + " mana";
    ImGui::ProgressBar(manaFraction, ImVec2(-1.0f, 0.0f), manaLabel.c_str());

    ImGui::Text("deck: %zu card(s)   played: %zu card(s)", player.deck.size(),
                player.played.size());
    ImGui::Separator();
    ImGui::Text("hand (%zu):", player.hand.size());
    const CardViewMetrics metrics = cardViewMetrics();
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float available = ImGui::GetContentRegionAvail().x;
    const int perRow =
        std::max(1, static_cast<int>((available + spacing) / (metrics.width + spacing)));
    for (std::size_t i = 0; i < player.hand.size(); ++i) {
        if (i % static_cast<std::size_t>(perRow) != 0) ImGui::SameLine();
        const auto& instance = player.hand[i];
        const auto* card = findCard(project, instance.cardId);
        if (card == nullptr) {
            ImGui::TextDisabled("%s (missing card)", instance.cardId.c_str());
            continue;
        }
        const bool affordable =
            static_cast<std::int64_t>(card->cost) <= static_cast<std::int64_t>(player.mana);
        if (!pendingAction && drawCardView(*card, instance, isCurrent, affordable)) {
            pendingAction = duel::DuelAction{duel::DuelActionType::PlayCard, instance.cardId,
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
    if (viewport.editor.active() && viewport.editor.card().id == card.id) {
        openCardDocument(viewport, card);
        return;
    }
    if (viewport.editor.active() && viewport.editor.dirty()) {
        viewport.uiMessage = "Save or discard the current card before selecting another.";
        return;
    }
    viewport.editor.begin(card);
    viewport.selectedCardId = card.id;
    viewport.uiMessage.clear();
    openCardDocument(viewport, card);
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
    openCardDocument(viewport, viewport.editor.card());
    if (auto* doc = viewport.documents.find(cardDocumentId(id))) {
        doc->dirty = false;
        doc->etag = cardEtag(viewport.editor.card());
    }
}

void selectDeck(ViewportState& viewport, const core::Deck& deck) {
    if (viewport.deckEditor.active() && viewport.deckEditor.deck().id == deck.id) {
        if (!viewport.deckEditor.dirty()) viewport.deckEditor.begin(deck);
        openDeckDocument(viewport, deck);
        return;
    }
    if (viewport.deckEditor.active() && viewport.deckEditor.dirty()) {
        viewport.uiMessage = "Save or discard the current deck before selecting another.";
        return;
    }
    viewport.deckEditor.begin(deck);
    viewport.selectedDeckId = deck.id;
    viewport.uiMessage.clear();
    if (findCard(*viewport.project, viewport.deckAddCardId) == nullptr) {
        viewport.deckAddCardId =
            viewport.project->cards.empty() ? std::string{} : viewport.project->cards.front().id;
    }
    openDeckDocument(viewport, deck);
}

void saveDeck(ViewportState& viewport) {
    const std::string id = viewport.deckEditor.deck().id;
    auto errors = viewport.deckEditor.save(viewport.projectPath, *viewport.project);
    if (!errors.empty()) {
        viewport.uiMessage = errors.front().message;
        return;
    }
    viewport.uiMessage = "saved deck " + id + " - the duel restarted with the new deck";
    if (!reloadProject(viewport)) {
        viewport.uiMessage += " (reload failed; see the rules error)";
        return;
    }
    runCheck(viewport, /*compile=*/false);
    openDeckDocument(viewport, viewport.deckEditor.deck());
    if (auto* doc = viewport.documents.find(deckDocumentId(id))) {
        doc->dirty = false;
        doc->etag = deckEtag(viewport.deckEditor.deck());
    }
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

    if (ImGui::BeginPopupModal("New card", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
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
            ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "id already exists");
        }

        ImGui::BeginDisabled(!isValidCardId(viewport.newCardId) || duplicate);
        if (ImGui::Button("Create")) {
            viewport.editor.beginNew(viewport.newCardId, viewport.newCardName.empty()
                                                             ? viewport.newCardId
                                                             : viewport.newCardName);
            viewport.selectedCardId = viewport.newCardId;
            viewport.uiMessage.clear();
            openCardDocument(viewport, viewport.editor.card(), /*isNew=*/true);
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
        const std::string label = viewport.editor.card().name + "  (new)";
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
        for (const auto& entry : deck.cards)
            total += entry.quantity;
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
    if (!ImGui::CollapsingHeader("Card editor", ImGuiTreeNodeFlags_DefaultOpen)) {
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
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "unsaved changes");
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
        const int amount = editor.card().effects[i].payload.value("amount", 1);
        const std::string target =
            editor.card().effects[i].payload.value("target", type == "damage" ? "enemy" : "self");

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
        if (ImGui::IsKeyPressed(ImGuiKey_S) && editor.dirty() && currentValidation.valid) {
            saveEditor(viewport);
        }
    }

    for (std::size_t i = 0; i < currentValidation.errors.size() && i < 3; ++i) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s: %s",
                           currentValidation.errors[i].code.c_str(),
                           currentValidation.errors[i].message.c_str());
    }
}

void drawDeckPanel(ViewportState& viewport) {
    if (!viewport.deckEditor.active()) {
        if (ImGui::CollapsingHeader("Deck editor")) {
            ImGui::TextDisabled("Select a deck in the project tree to add or remove cards.");
        }
        return;
    }
    if (!ImGui::CollapsingHeader("Deck editor", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }

    auto& editor = viewport.deckEditor;
    const auto& project = *viewport.project;

    ImGui::Text("id: %s", editor.deck().id.c_str());
    if (editor.dirty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "unsaved changes");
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
            const int clamped = std::clamp(quantity, 1, static_cast<int>(core::kMaxDeckQuantity));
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
    const std::string currentLabel = addCard != nullptr ? addCard->name + " (" + addCard->id + ")"
                                                        : std::string("select a card...");
    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::BeginCombo("Add card", currentLabel.c_str())) {
        for (const auto& card : project.cards) {
            const std::string label = card.name + " (" + card.id + ")";
            if (ImGui::Selectable(label.c_str(), card.id == viewport.deckAddCardId)) {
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

    for (std::size_t i = 0; i < validation.errors.size() && i < 3; ++i) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s: %s",
                           validation.errors[i].code.c_str(), validation.errors[i].message.c_str());
    }
}

}  // namespace

void drawHomePanel(ViewportState& viewport) {
    const auto& project = *viewport.project;
    ImGui::Text("%s  %s", project.name.c_str(), project.version.c_str());
    ImGui::TextDisabled("CardForge project - typed API + editor shell");
    ImGui::Separator();
    ImGui::Text("Cards: %zu    Decks: %zu", project.cards.size(), project.decks.size());
    ImGui::TextWrapped(
        "Select a card or deck in the Project panel to open a document tab. "
        "Use the Workspace menu to switch between Home, Art, Design, Code, AI Ops, and Play.");
    ImGui::Separator();
    if (ImGui::Button("Design workspace")) setWorkspace(viewport, Workspace::Design);
    ImGui::SameLine();
    if (ImGui::Button("Art workspace")) setWorkspace(viewport, Workspace::Art);
    ImGui::SameLine();
    if (ImGui::Button("Play")) setWorkspace(viewport, Workspace::Play);
    ImGui::Separator();
    ImGui::TextDisabled("Open documents: %zu", viewport.documents.documents().size());
}

ImTextureID textureId(const AssetTexture& texture) {
    return static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(texture.texture));
}

void drawAssetThumbnail(AssetBrowser& browser, AssetTextureCache& textures,
                        const api::AssetView& asset, float size) {
    if (asset.asset.kind != api::AssetKind::Image) {
        ImGui::Dummy(ImVec2(size, size));
        return;
    }
    std::string ignored;
    const api::AssetThumbnail* thumbnail =
        browser.thumbnail(asset.asset.id, static_cast<std::uint32_t>(size * 2.0f), ignored);
    const AssetTexture* texture = thumbnail != nullptr ? textures.load(thumbnail->file) : nullptr;
    if (texture != nullptr) {
        ImGui::Image(textureId(*texture), ImVec2(size, size));
    } else {
        ImGui::Dummy(ImVec2(size, size));
    }
}

void drawAssetCatalog(ViewportState& viewport, AssetTextureCache& textures) {
    auto& browser = viewport.assetBrowser;
    if (ImGui::Button("Refresh")) {
        browser.refresh(viewport.projectPath);
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##asset-filter", "Filter by id, tag, kind, license, source",
                             &browser.filter());

    const auto filtered = browser.filtered();
    ImGui::TextDisabled("%zu of %zu asset(s)", filtered.size(), browser.assets().size());
    ImGui::BeginChild("##asset-catalog", ImVec2(0.0f, 240.0f), ImGuiChildFlags_Borders);
    if (filtered.empty()) {
        ImGui::TextDisabled(browser.assets().empty()
                                ? "No assets yet. Import an image or font below."
                                : "No assets match the filter.");
    }
    const float thumbnailSize = 52.0f;
    for (const auto* asset : filtered) {
        ImGui::PushID(asset->asset.id.c_str());
        drawAssetThumbnail(browser, textures, *asset, thumbnailSize);
        ImGui::SameLine();

        std::string label = asset->asset.id + "  [" + api::assetKindName(asset->asset.kind) + "]";
        if (!asset->asset.tags.empty()) {
            label += "  ";
            for (std::size_t i = 0; i < asset->asset.tags.size(); ++i) {
                if (i > 0) label += ",";
                label += asset->asset.tags[i];
            }
        }
        const bool selected = browser.selectedId() == asset->asset.id;
        if (ImGui::Selectable(label.c_str(), selected, ImGuiSelectableFlags_AllowOverlap,
                              ImVec2(0.0f, thumbnailSize))) {
            browser.select(asset->asset.id);
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
}

void drawAssetImportForm(ViewportState& viewport) {
    auto& browser = viewport.assetBrowser;
    auto& form = browser.importForm();
    const ImGuiTreeNodeFlags flags = browser.assets().empty() ? ImGuiTreeNodeFlags_DefaultOpen : 0;
    if (!ImGui::CollapsingHeader("Import asset", flags)) return;

    ImGui::SetNextItemWidth(-90.0f);
    ImGui::InputTextWithHint("##asset-source", "Source image/font path", &form.source);
    ImGui::SameLine();
    if (ImGui::Button("Import", ImVec2(80.0f, 0.0f))) {
        std::string message;
        browser.importAsset(message);
    }
    ImGui::SetNextItemWidth(-90.0f);
    ImGui::InputTextWithHint("##asset-import-id", "Id (optional; slug from filename)", &form.id);
    ImGui::InputTextWithHint("##asset-import-tags", "Tags (comma-separated)", &form.tags);
    ImGui::InputTextWithHint("##asset-import-license", "License / attribution", &form.license);
    ImGui::InputTextWithHint("##asset-import-source", "Provenance note (optional)",
                             &form.sourceNote);
    ImGui::TextDisabled("Supported: png, jpeg, bmp, gif, tga, ttf, otf (max 64 MiB; "
                        "4096x4096 images).");
}

void drawAssetInspector(ViewportState& viewport, AssetTextureCache& textures) {
    auto& browser = viewport.assetBrowser;
    const api::AssetView* selected = browser.selected();
    if (selected == nullptr) {
        ImGui::SeparatorText("Asset inspector");
        ImGui::TextDisabled("Select an asset in the catalog.");
        return;
    }

    ImGui::SeparatorText("Asset inspector");
    ImGui::Text("%s  [%s]", selected->asset.id.c_str(), api::assetKindName(selected->asset.kind));
    if (browser.metadataDirty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "unsaved metadata");
    }

    if (selected->asset.kind == api::AssetKind::Image) {
        const AssetTexture* texture = textures.load(selected->filePath);
        if (texture != nullptr) {
            const float available = std::max(120.0f, ImGui::GetContentRegionAvail().x);
            const float maxWidth = std::min(available, 320.0f);
            const float maxHeight = 220.0f;
            const float scale = std::min({maxWidth / static_cast<float>(texture->width),
                                          maxHeight / static_cast<float>(texture->height), 1.0f});
            ImGui::Image(textureId(*texture),
                         ImVec2(texture->width * scale, texture->height * scale));
        } else {
            ImGui::TextDisabled("preview unavailable");
        }
    } else {
        ImGui::TextDisabled("Font preview uses the card-template renderer (next Phase 3 step).");
    }

    ImGui::Text("file: %s", selected->asset.file.generic_string().c_str());
    ImGui::Text("hash: %s   bytes: %llu", selected->asset.contentHash.c_str(),
                static_cast<unsigned long long>(selected->asset.bytes));
    if (selected->asset.image.has_value()) {
        const auto& image = *selected->asset.image;
        ImGui::Text("image: %s  %ux%u  %u channel(s)", image.format.c_str(), image.width,
                    image.height, image.channels);
    }

    ImGui::Separator();
    ImGui::InputTextWithHint("##asset-tags-edit", "Tags (comma-separated)", &browser.draft().tags);
    ImGui::InputTextWithHint("##asset-license-edit", "License / attribution",
                             &browser.draft().license);
    ImGui::InputTextWithHint("##asset-source-edit", "Provenance note", &browser.draft().source);

    const bool dirty = browser.metadataDirty();
    ImGui::BeginDisabled(!dirty);
    if (ImGui::Button("Save metadata")) {
        std::string message;
        browser.saveMetadata(message);
        if (!browser.error().empty()) viewport.uiMessage = browser.error();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!dirty);
    if (ImGui::Button("Discard metadata")) browser.discardMetadata();
    ImGui::EndDisabled();

    ImGui::Separator();
    ImGui::SetNextItemWidth(-100.0f);
    ImGui::InputTextWithHint("##asset-reimport-source", "Reimport source path",
                             &browser.reimportSource());
    ImGui::SameLine();
    if (ImGui::Button("Reimport")) {
        std::string message;
        browser.reimportSelected(message);
    }

    ImGui::Separator();
    if (ImGui::Button("Delete asset")) {
        browser.select(browser.selectedId());
        ImGui::OpenPopup("Delete asset?");
    }
    if (ImGui::BeginPopupModal("Delete asset?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const api::AssetView* current = browser.selected();
        if (current == nullptr) {
            ImGui::TextDisabled("No asset selected.");
        } else {
            ImGui::Text("Delete '%s'?", current->asset.id.c_str());
            if (!browser.references().empty()) {
                ImGui::TextColored(ImVec4(0.95f, 0.70f, 0.30f, 1.0f), "It is still referenced:");
                for (std::size_t i = 0; i < browser.references().size() && i < 8; ++i) {
                    const auto& ref = browser.references()[i];
                    ImGui::BulletText("%s %s (%s)", ref.kind.c_str(), ref.id.c_str(),
                                      ref.field.c_str());
                }
            }
            const bool force = !browser.references().empty();
            if (ImGui::Button(force ? "Force delete" : "Delete")) {
                std::string message;
                if (browser.removeSelected(force, message)) {
                    viewport.clearAssetTexturesRequested = true;
                }
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (!browser.references().empty()) {
        ImGui::SeparatorText("Referenced by");
        for (std::size_t i = 0; i < browser.references().size() && i < 12; ++i) {
            const auto& ref = browser.references()[i];
            ImGui::BulletText("%s %s  (%s)", ref.kind.c_str(), ref.id.c_str(), ref.field.c_str());
        }
    }
}

void drawAssetsPanel(ViewportState& viewport, AssetTextureCache& textures) {
    auto& browser = viewport.assetBrowser;

    // Texture clearing is deferred to the next frame: destroying a texture that
    // the current frame's draw list already references would be a use-after-free.
    if (viewport.clearAssetTexturesRequested) {
        textures.clear();
        viewport.clearAssetTexturesRequested = false;
    }
    if (!viewport.assetBrowserInitialized) {
        browser.refresh(viewport.projectPath);
        viewport.assetBrowserInitialized = true;
        textures.clear();
        viewport.assetBrowserPreviewId = browser.selectedId();
    } else if (viewport.assetBrowserPreviewId != browser.selectedId()) {
        textures.clear();
        viewport.assetBrowserPreviewId = browser.selectedId();
    }
    if (!browser.error().empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s", browser.error().c_str());
    }
    if (!browser.status().empty()) {
        ImGui::TextDisabled("%s", browser.status().c_str());
    }

    drawAssetCatalog(viewport, textures);
    drawAssetImportForm(viewport);
    drawAssetInspector(viewport, textures);

    if (!browser.diagnostics().empty()) {
        ImGui::SeparatorText("Missing references");
        for (const auto& diagnostic : browser.diagnostics()) {
            ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "[%s] %s",
                               diagnostic.code.c_str(), diagnostic.message.c_str());
        }
    }
}

void drawAiOpsPanel(ViewportState& viewport) {
    const auto manifest = api::Client::describe();
    const auto methodCount = manifest["methods"].is_array() ? manifest["methods"].size() : 0;
    ImGui::TextDisabled("AI OPERATIONS - Phase 5");
    ImGui::Separator();
    ImGui::Text("Typed API: v%d, %zu methods", manifest["api_version"].get<int>(), methodCount);
    ImGui::Text("MCP: 6 curated tools, allowlist + write gate + audit");
    ImGui::Text("Project: %s", viewport.projectPath.c_str());
    ImGui::Separator();
    ImGui::TextWrapped(
        "Agent sessions, scoped tokens, audit/approval queues, diffs, Skills, and code-mode "
        "sessions land in Phase 5. Until then, AI clients use the CLI and the same typed API.");
    ImGui::Separator();
    ImGui::BeginDisabled();
    ImGui::Button("Connect agent");
    ImGui::SameLine();
    ImGui::Button("Review pending writes");
    ImGui::EndDisabled();
}

void drawConsolePanel(ViewportState& viewport) {
    ImGui::TextDisabled("CONSOLE");
    if (!viewport.uiMessage.empty()) {
        ImGui::TextWrapped("%s", viewport.uiMessage.c_str());
    } else {
        ImGui::TextDisabled("(no messages)");
    }
    if (!viewport.error.empty()) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "rules error: %s",
                           viewport.error.c_str());
    }
    ImGui::Separator();
    ImGui::TextDisabled("Action log");
    ImGui::BeginChild("console-log", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    for (const auto& entry : viewport.log) {
        if (entry.action == "play") {
            std::string outcome = std::to_string(entry.damage) + " damage";
            if (entry.heal > 0) outcome += ", " + std::to_string(entry.heal) + " heal";
            if (entry.draw > 0) outcome += ", draw " + std::to_string(entry.draw);
            ImGui::Text("t%llu  %s  plays %s (%s)", static_cast<unsigned long long>(entry.tick),
                        entry.player.c_str(), entry.cardId.c_str(), outcome.c_str());
        } else {
            ImGui::Text("t%llu  %s  ends turn", static_cast<unsigned long long>(entry.tick),
                        entry.player.c_str());
        }
    }
    if (viewport.log.empty()) ImGui::TextDisabled("(no actions yet)");
    ImGui::EndChild();
}

void drawInspectorPanel(ViewportState& viewport) {
    ImGui::TextDisabled("INSPECTOR");
    ImGui::Separator();
    const auto& project = *viewport.project;
    if (const auto* card = findCard(project, viewport.selectedCardId)) {
        ImGui::Text("%s", card->name.c_str());
        ImGui::TextDisabled("id: %s", card->id.c_str());
        ImGui::Text("cost: %d", card->cost);
        ImGui::Text("effects: %zu", card->effects.size());
        for (const auto& effect : card->effects) {
            const auto amount = effect.payload.value("amount", std::int64_t{0});
            const std::string target =
                effect.payload.value("target", effect.type == "damage" ? "enemy" : "self");
            ImGui::BulletText("%s %lld -> %s", effect.type.c_str(), static_cast<long long>(amount),
                              target.c_str());
        }
        if (const auto* doc = viewport.documents.find(cardDocumentId(card->id))) {
            ImGui::Separator();
            ImGui::TextDisabled("document: %s", doc->dirty ? "dirty" : "clean");
            ImGui::TextDisabled("etag: %s", doc->etag.c_str());
        }
    } else if (const auto* deck = findDeck(project, viewport.selectedDeckId)) {
        std::uint64_t total = 0;
        for (const auto& entry : deck->cards)
            total += entry.quantity;
        ImGui::Text("Deck: %s", deck->id.c_str());
        ImGui::Text("entries: %zu    cards: %llu", deck->cards.size(),
                    static_cast<unsigned long long>(total));
        ImGui::Separator();
        for (const auto& entry : deck->cards) {
            ImGui::BulletText("%s x%u", entry.cardId.c_str(), entry.quantity);
        }
        if (const auto* doc = viewport.documents.find(deckDocumentId(deck->id))) {
            ImGui::Separator();
            ImGui::TextDisabled("document: %s", doc->dirty ? "dirty" : "clean");
        }
    } else {
        ImGui::TextDisabled("Select a card or deck.");
    }
    ImGui::Separator();
    ImGui::TextDisabled("Workspace: %s", workspaceName(viewport.workspace));
}

void drawPreviewPanel(ViewportState& viewport) {
    ImGui::TextDisabled("PREVIEW");
    ImGui::Separator();
    const auto& project = *viewport.project;
    if (const auto* card = findCard(project, viewport.selectedCardId)) {
        drawCardPreview(*card);
    } else if (const auto* deck = findDeck(project, viewport.selectedDeckId)) {
        ImGui::Text("Deck: %s", deck->id.c_str());
        for (const auto& entry : deck->cards) {
            const auto* card = findCard(project, entry.cardId);
            ImGui::Text("%s x%u", card != nullptr ? card->name.c_str() : entry.cardId.c_str(),
                        entry.quantity);
        }
    } else {
        ImGui::TextDisabled("Select a card or deck to preview it.");
    }
}

void drawDuelPanel(ViewportState& viewport) {
    const auto& project = *viewport.project;
    const auto& config = *viewport.config;
    const MatchOutcome outcome = matchOutcome(viewport.duel, project);
    const bool matchOver = outcome != MatchOutcome::InProgress;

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
        ImGui::Text("| turn: %s", viewport.duel.players[viewport.duel.currentPlayer].id.c_str());
    }
    ImGui::Separator();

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
    if (pendingAction.has_value()) applyDuelAction(viewport, project, *pendingAction);

    ImGui::Separator();
    if (!matchOver) {
        if (ImGui::Button("End turn")) applyDuelAction(viewport, project, duel::DuelAction{});
        ImGui::SameLine();
        ImGui::TextDisabled("(click a hand card above to play it)");
    } else {
        ImGui::TextDisabled("match over");
    }
    ImGui::SameLine();
    if (ImGui::Button("Restart")) restart(viewport);
    if (!viewport.error.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "rules error: %s",
                           viewport.error.c_str());
    }
    ImGui::Separator();
    ImGui::TextDisabled("action log (UI-only; game state changes only through applyAction)");
    ImGui::BeginChild("action-log", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    for (const auto& entry : viewport.log) {
        if (entry.action == "play") {
            std::string outcomeText = std::to_string(entry.damage) + " damage";
            if (entry.heal > 0) outcomeText += ", " + std::to_string(entry.heal) + " heal";
            if (entry.draw > 0) outcomeText += ", draw " + std::to_string(entry.draw);
            ImGui::Text("t%llu  %s  plays %s (%s)", static_cast<unsigned long long>(entry.tick),
                        entry.player.c_str(), entry.cardId.c_str(), outcomeText.c_str());
        } else {
            ImGui::Text("t%llu  %s  ends turn", static_cast<unsigned long long>(entry.tick),
                        entry.player.c_str());
        }
    }
    if (viewport.log.empty()) ImGui::TextDisabled("(no actions yet)");
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
}

void activateDocument(ViewportState& viewport, const editor::DocumentId& id) {
    auto* doc = viewport.documents.find(id);
    if (doc == nullptr) return;
    if (id.kind == editor::DocumentKind::Card && viewport.editor.active() &&
        viewport.editor.dirty() && viewport.editor.card().id != id.id) {
        viewport.uiMessage = "Save or discard the current card before switching documents.";
        return;
    }
    if (id.kind == editor::DocumentKind::Deck && viewport.deckEditor.active() &&
        viewport.deckEditor.dirty() && viewport.deckEditor.deck().id != id.id) {
        viewport.uiMessage = "Save or discard the current deck before switching documents.";
        return;
    }
    viewport.documents.activate(id);
    if (id.kind == editor::DocumentKind::Card) {
        if (const auto* card = findCard(*viewport.project, id.id)) {
            selectCard(viewport, *card);
        }
    } else if (id.kind == editor::DocumentKind::Deck) {
        if (const auto* deck = findDeck(*viewport.project, id.id)) {
            selectDeck(viewport, *deck);
        }
    }
}

void closeDocument(ViewportState& viewport, const editor::DocumentId& id) {
    const auto result = viewport.documents.close(id);
    if (result == editor::CloseResult::Dirty) {
        viewport.uiMessage = "Save or discard the document before closing it.";
        return;
    }
    if (result != editor::CloseResult::Closed) return;
    if (id.kind == editor::DocumentKind::Card && viewport.selectedCardId == id.id) {
        viewport.selectedCardId.clear();
        viewport.editor.clear();
    }
    if (id.kind == editor::DocumentKind::Deck && viewport.selectedDeckId == id.id) {
        viewport.selectedDeckId.clear();
        viewport.deckEditor.clear();
    }
    if (const auto* active = viewport.documents.active()) activateDocument(viewport, active->id);
}

void drawDocumentTabs(ViewportState& viewport) {
    ImGui::Begin("Editor");
    syncDocumentState(viewport);
    if (viewport.documents.empty()) {
        drawHomePanel(viewport);
        ImGui::End();
        return;
    }

    if (ImGui::BeginTabBar("##documents", ImGuiTabBarFlags_Reorderable)) {
        std::vector<editor::DocumentId> ids;
        ids.reserve(viewport.documents.documents().size());
        for (const auto& doc : viewport.documents.documents())
            ids.push_back(doc.id);

        const auto* active = viewport.documents.active();
        for (const auto& id : ids) {
            auto* doc = viewport.documents.find(id);
            if (doc == nullptr) continue;
            std::string label = doc->title;
            if (doc->dirty) label = "* " + label;
            const bool closable = !doc->dirty;
            bool open = true;
            const ImGuiTabItemFlags flags =
                (active != nullptr && active->id == id) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(label.c_str(), closable ? &open : nullptr, flags)) {
                if (active == nullptr || active->id != id) activateDocument(viewport, id);
                if (id.kind == editor::DocumentKind::Card) {
                    drawEditorPanel(viewport);
                } else if (id.kind == editor::DocumentKind::Deck) {
                    drawDeckPanel(viewport);
                } else {
                    ImGui::TextDisabled("No editor for this document type yet.");
                }
                ImGui::EndTabItem();
            }
            if (closable && !open) closeDocument(viewport, id);
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

void drawMenuBar(ViewportState& viewport) {
    if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Reload project")) {
            if (reloadProject(viewport)) {
                viewport.uiMessage = "project reloaded";
                runCheck(viewport, /*compile=*/false);
            }
        }
        if (ImGui::MenuItem("Reset layout")) viewport.resetLayoutRequested = true;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Workspace")) {
        const Workspace options[] = {Workspace::Home, Workspace::Art,   Workspace::Design,
                                     Workspace::Code, Workspace::AiOps, Workspace::Play};
        for (const auto option : options) {
            if (ImGui::MenuItem(workspaceName(option), nullptr, viewport.workspace == option)) {
                setWorkspace(viewport, option);
            }
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        ImGui::TextDisabled("Voyabon post-v1.0 Phase 2 editor shell");
        ImGui::TextDisabled("Typed API + MCP compatibility");
        ImGui::EndMenu();
    }
    ImGui::Separator();
    ImGui::TextDisabled("Workspace: %s", workspaceName(viewport.workspace));
    ImGui::EndMainMenuBar();
}

void buildLayout(ViewportState& viewport, ImGuiID dockspaceId) {
    const ImGuiViewport* mainViewport = ImGui::GetMainViewport();
    ImGui::DockBuilderRemoveNode(dockspaceId);
    ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspaceId, mainViewport->WorkSize);

    ImGuiID center = dockspaceId;
    ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.22f, nullptr, &center);
    ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.25f, nullptr, &center);
    ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.28f, nullptr, &center);
    ImGuiID leftBottom = ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.40f, nullptr, &left);

    ImGui::DockBuilderDockWindow("Project", left);
    ImGui::DockBuilderDockWindow("Assets", leftBottom);
    ImGui::DockBuilderDockWindow("Editor", center);
    ImGui::DockBuilderDockWindow("Duel", center);
    ImGui::DockBuilderDockWindow("AI Ops", center);
    ImGui::DockBuilderDockWindow("Preview", right);
    ImGui::DockBuilderDockWindow("Inspector", right);
    ImGui::DockBuilderDockWindow("Diagnostics", bottom);
    ImGui::DockBuilderDockWindow("Console", bottom);
    ImGui::DockBuilderFinish(dockspaceId);
    viewport.layoutInitialized = true;
    viewport.resetLayoutRequested = false;
}

void drawViewport(ViewportState& viewport, AssetTextureCache& textures) {
    syncDocumentState(viewport);
    drawMenuBar(viewport);

    const ImGuiID dockspaceId = ImGui::GetID("VoyabonDockSpace");
    ImGui::DockSpaceOverViewport(dockspaceId, ImGui::GetMainViewport(),
                                 ImGuiDockNodeFlags_PassthruCentralNode);
    if (!viewport.layoutInitialized || viewport.resetLayoutRequested) {
        buildLayout(viewport, dockspaceId);
    }

    if (viewport.showProject) {
        ImGui::Begin("Project");
        drawProjectPanel(viewport);
        ImGui::End();
    }
    if (viewport.showEditor) drawDocumentTabs(viewport);
    if (viewport.showInspector) {
        ImGui::Begin("Inspector");
        drawInspectorPanel(viewport);
        ImGui::End();
    }
    if (viewport.showPreview) {
        ImGui::Begin("Preview");
        drawPreviewPanel(viewport);
        ImGui::End();
    }
    if (viewport.showDiagnostics) {
        ImGui::Begin("Diagnostics");
        drawDiagnostics(viewport);
        ImGui::End();
    }
    if (viewport.showAssets) {
        ImGui::Begin("Assets");
        drawAssetsPanel(viewport, textures);
        ImGui::End();
    }
    if (viewport.showAiOps) {
        ImGui::Begin("AI Ops");
        drawAiOpsPanel(viewport);
        ImGui::End();
    }
    if (viewport.showDuel) {
        ImGui::Begin("Duel");
        drawDuelPanel(viewport);
        ImGui::End();
    }
    if (viewport.showConsole) {
        ImGui::Begin("Console");
        drawConsolePanel(viewport);
        ImGui::End();
    }
}

}  // namespace voyabon::gui

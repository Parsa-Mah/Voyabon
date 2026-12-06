// voyabon-gui - viewport rendering implementation (D-08 split).
#include "render.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include "asset_fonts.hpp"
#include "asset_textures.hpp"
#include "card_composer.hpp"
#include "card_view.hpp"
#include "viewport.hpp"
#include "voyabon/api.hpp"
#include "voyabon/editor.hpp"

namespace voyabon::gui {

bool drawCardPlan(const CardRenderPlan& plan, AssetTextureCache& textures, AssetFontCache& fonts,
                  float maxWidth, float maxHeight, const char* id, bool interactive = false,
                  bool dimmed = false);

void drawCardOverrideEditor(ViewportState& viewport, CardEditor& editor,
                            const api::TemplateView& templateView);

namespace {

std::map<std::string, UiItemBounds> g_uiItemBounds;

void recordUiItem(const char* label) {
    const ImVec2 minimum = ImGui::GetItemRectMin();
    const ImVec2 maximum = ImGui::GetItemRectMax();
    g_uiItemBounds[label] = UiItemBounds{minimum.x, minimum.y, maximum.x, maximum.y};
}

bool uiButton(const char* label, const ImVec2& size = ImVec2(0.0f, 0.0f)) {
    const bool clicked = ImGui::Button(label, size);
    recordUiItem(label);
    return clicked;
}

bool uiCheckbox(const char* label, bool* value) {
    const bool changed = ImGui::Checkbox(label, value);
    recordUiItem(label);
    return changed;
}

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

editor::DocumentId templateDocumentId(const std::string& id) {
    return editor::DocumentId{editor::DocumentKind::CardTemplate, id};
}

std::string templateTitle(const api::CardTemplate& cardTemplate) {
    return cardTemplate.name + "  [" + cardTemplate.id + "]";
}

const api::TemplateView* findTemplateView(const ViewportState& viewport, const std::string& id) {
    for (const auto& view : viewport.templates) {
        if (view.cardTemplate.id == id) return &view;
    }
    return nullptr;
}

void ensureAssetCatalog(ViewportState& viewport) {
    if (!viewport.assetBrowserInitialized) {
        viewport.assetBrowser.refresh(viewport.projectPath);
        viewport.assetBrowserInitialized = true;
    }
}

void ensureTemplateCatalog(ViewportState& viewport) {
    if (!viewport.templatesInitialized) refreshTemplates(viewport);
}

std::string resolveAssetPath(const ViewportState& viewport, const std::string& assetId) {
    for (const auto& view : viewport.assetBrowser.assets()) {
        if (view.asset.id == assetId) return view.filePath.string();
    }
    return {};
}

void openTemplateDocument(ViewportState& viewport, const api::CardTemplate& cardTemplate,
                          const std::string& etag, bool isNew = false) {
    const auto id = templateDocumentId(cardTemplate.id);
    if (auto* doc = viewport.documents.find(id)) {
        doc->title = templateTitle(cardTemplate);
        if (!doc->dirty && !etag.empty()) doc->etag = etag;
        if (isNew) doc->dirty = true;
        viewport.documents.activate(id);
        return;
    }
    viewport.documents.open(editor::DocumentInfo{id, templateTitle(cardTemplate), etag, isNew});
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
    if (viewport.templateEditor.active()) {
        const auto id = templateDocumentId(viewport.templateEditor.cardTemplate().id);
        auto* doc = viewport.documents.find(id);
        if (doc == nullptr) {
            openTemplateDocument(viewport, viewport.templateEditor.cardTemplate(),
                                 viewport.templateEditor.etag(), viewport.templateEditor.isNew());
        } else {
            doc->dirty = viewport.templateEditor.dirty();
            doc->title = templateTitle(viewport.templateEditor.cardTemplate());
            if (!doc->dirty) doc->etag = viewport.templateEditor.etag();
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

bool drawComposedHandCard(ViewportState& viewport, const api::CardTemplate& cardTemplate,
                          const core::CardDefinition& card, const CardViewMetrics& metrics,
                          bool playable, bool isCurrent, AssetTextureCache& textures,
                          AssetFontCache& fonts, std::uint32_t instanceId) {
    ensureAssetCatalog(viewport);
    const auto resolve = [&viewport](const std::string& assetId) {
        return resolveAssetPath(viewport, assetId);
    };
    const CardRenderPlan plan = composeCard(cardTemplate, card, resolve);
    const std::string id = "composed-hand-" + std::to_string(instanceId);
    const bool clicked = drawCardPlan(plan, textures, fonts, metrics.width, metrics.height,
                                      id.c_str(), playable, !playable);
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::Text("%s  (cost %d)", card.name.c_str(), card.cost);
        ImGui::TextDisabled("%s", card.id.c_str());
        ImGui::Separator();
        const auto lines = effectLines(card);
        if (lines.empty()) {
            ImGui::TextDisabled("no effects");
        } else {
            for (const auto& line : lines)
                ImGui::TextUnformatted(line.c_str());
        }
        if (!playable) {
            ImGui::TextColored(ImVec4(0.95f, 0.74f, 0.36f, 1.0f), "%s",
                               isCurrent ? "not enough mana" : "waiting for turn");
        }
        for (const auto& diagnostic : plan.diagnostics) {
            ImGui::TextColored(ImVec4(0.95f, 0.70f, 0.30f, 1.0f), "%s", diagnostic.c_str());
        }
        ImGui::EndTooltip();
    }
    return playable && clicked;
}

std::optional<duel::DuelAction> drawPlayerPanel(ViewportState& viewport,
                                                const core::Project& project,
                                                const duel::DuelConfig& config, std::size_t index,
                                                bool matchOver, AssetTextureCache& textures,
                                                AssetFontCache& fonts) {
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
        bool played = false;
        if (!pendingAction && !card->visual.templateId.empty()) {
            ensureTemplateCatalog(viewport);
            if (const auto* templateView = findTemplateView(viewport, card->visual.templateId)) {
                played = drawComposedHandCard(viewport, templateView->cardTemplate, *card, metrics,
                                              isCurrent && affordable, isCurrent, textures, fonts,
                                              instance.instanceId);
            }
        }
        if (!pendingAction && !played &&
            (card->visual.templateId.empty() ||
             findTemplateView(viewport, card->visual.templateId) == nullptr)) {
            played = drawCardView(*card, instance, isCurrent, affordable);
        }
        if (!pendingAction && played) {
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

void selectTemplate(ViewportState& viewport, const api::TemplateView& view) {
    if (viewport.templateEditor.active() &&
        viewport.templateEditor.cardTemplate().id == view.cardTemplate.id) {
        if (!viewport.templateEditor.dirty()) viewport.templateEditor.begin(view);
        viewport.selectedTemplateId = view.cardTemplate.id;
        viewport.showEditor = true;
        openTemplateDocument(viewport, view.cardTemplate, view.etag);
        return;
    }
    if (viewport.templateEditor.active() && viewport.templateEditor.dirty()) {
        viewport.uiMessage = "Save or discard the current template before selecting another.";
        return;
    }
    viewport.templateEditor.begin(view);
    viewport.selectedTemplateId = view.cardTemplate.id;
    viewport.templateLayerIndex = 0;
    viewport.showEditor = true;
    viewport.uiMessage.clear();
    openTemplateDocument(viewport, view.cardTemplate, view.etag);
}

void saveTemplate(ViewportState& viewport) {
    const bool wasNew = viewport.templateEditor.isNew();
    const std::string id = viewport.templateEditor.cardTemplate().id;
    auto errors = viewport.templateEditor.save(viewport.projectPath);
    if (!errors.empty()) {
        viewport.uiMessage = errors.front().message;
        return;
    }
    viewport.uiMessage = "saved templates/" + id + ".json";
    if (wasNew) viewport.uiMessage += " - assign it to a card in the card editor";
    refreshTemplates(viewport);
    viewport.selectedTemplateId = id;
    openTemplateDocument(viewport, viewport.templateEditor.cardTemplate(),
                         viewport.templateEditor.etag());
    if (auto* doc = viewport.documents.find(templateDocumentId(id))) {
        doc->dirty = false;
        doc->etag = viewport.templateEditor.etag();
    }
}

void discardTemplate(ViewportState& viewport) {
    const std::string id = viewport.templateEditor.cardTemplate().id;
    const bool wasNew = viewport.templateEditor.isNew();
    viewport.templateEditor.discard();
    if (wasNew && !viewport.templateEditor.active()) {
        viewport.documents.close(templateDocumentId(id), true);
        viewport.selectedTemplateId.clear();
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

    ImGui::SeparatorText("Visual bindings");
    ensureAssetCatalog(viewport);
    ensureTemplateCatalog(viewport);
    core::CardVisual visual = editor.card().visual;
    bool visualChanged = false;

    const api::TemplateView* boundTemplate =
        visual.templateId.empty() ? nullptr : findTemplateView(viewport, visual.templateId);
    const std::string templateLabel =
        visual.templateId.empty()
            ? "template: (none)"
            : "template: " + (boundTemplate != nullptr ? boundTemplate->cardTemplate.name + " (" +
                                                             visual.templateId + ")"
                                                       : visual.templateId + " (missing)");
    if (ImGui::BeginCombo("##card-template", templateLabel.c_str())) {
        if (ImGui::Selectable("(none)", visual.templateId.empty())) {
            visual.templateId.clear();
            visualChanged = true;
        }
        for (const auto& view : viewport.templates) {
            const std::string label = view.cardTemplate.name + " (" + view.cardTemplate.id + ")";
            if (ImGui::Selectable(label.c_str(), visual.templateId == view.cardTemplate.id)) {
                visual.templateId = view.cardTemplate.id;
                visualChanged = true;
            }
        }
        ImGui::EndCombo();
    }

    const api::AssetView* boundArt = nullptr;
    for (const auto& view : viewport.assetBrowser.assets()) {
        if (view.asset.id == visual.artAssetId) {
            boundArt = &view;
            break;
        }
    }
    const std::string artLabel =
        visual.artAssetId.empty()
            ? "art: (none)"
            : "art: " +
                  (boundArt != nullptr ? boundArt->asset.id : visual.artAssetId + " (missing)");
    if (ImGui::BeginCombo("##card-art", artLabel.c_str())) {
        if (ImGui::Selectable("(none)", visual.artAssetId.empty())) {
            visual.artAssetId.clear();
            visualChanged = true;
        }
        for (const auto& view : viewport.assetBrowser.assets()) {
            if (view.asset.kind != api::AssetKind::Image) continue;
            const std::string label = view.asset.id;
            if (ImGui::Selectable(label.c_str(), visual.artAssetId == view.asset.id)) {
                visual.artAssetId = view.asset.id;
                visualChanged = true;
            }
        }
        ImGui::EndCombo();
    }
    if (visualChanged) editor.setVisual(std::move(visual));
    ImGui::TextDisabled(
        "Visual bindings must reference imported assets/templates; save validates.");

    const std::string boundTemplateId = editor.card().visual.templateId;
    if (const auto* currentTemplate = findTemplateView(viewport, boundTemplateId)) {
        drawCardOverrideEditor(viewport, editor, *currentTemplate);
    } else if (boundTemplateId.empty()) {
        ImGui::TextDisabled("Bind a template to edit per-card overrides.");
    } else {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f),
                           "Template '%s' is missing; fix the binding to edit overrides.",
                           boundTemplateId.c_str());
    }

    ImGui::Separator();
    const auto currentValidation = editor.validate();
    ImGui::BeginDisabled(!editor.dirty() || !currentValidation.valid);
    if (uiButton("Save card")) saveEditor(viewport);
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

bool colorEdit(const char* label, std::string& text) {
    const Rgba value = parseColor(text);
    float components[4] = {value.r / 255.0f, value.g / 255.0f, value.b / 255.0f, value.a / 255.0f};
    if (!ImGui::ColorEdit4(label, components,
                           ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf)) {
        return false;
    }
    char buffer[16];
    const auto toByte = [](float component) {
        return static_cast<unsigned>(std::clamp(component, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    const unsigned red = toByte(components[0]);
    const unsigned green = toByte(components[1]);
    const unsigned blue = toByte(components[2]);
    const unsigned alpha = toByte(components[3]);
    if (alpha >= 255) {
        std::snprintf(buffer, sizeof(buffer), "#%02x%02x%02x", red, green, blue);
    } else {
        std::snprintf(buffer, sizeof(buffer), "#%02x%02x%02x%02x", red, green, blue, alpha);
    }
    text = buffer;
    return true;
}

const api::AssetView* findAssetView(const ViewportState& viewport, const std::string& id,
                                    api::AssetKind kind) {
    for (const auto& view : viewport.assetBrowser.assets()) {
        if (view.asset.id == id && view.asset.kind == kind) return &view;
    }
    return nullptr;
}

void drawAssetPicker(const char* label, const ViewportState& viewport, api::AssetKind kind,
                     std::string& value, bool allowNone) {
    std::string preview = value.empty() ? "(none)" : value;
    if (!value.empty() && findAssetView(viewport, value, kind) == nullptr) preview += " (missing)";
    if (!ImGui::BeginCombo(label, preview.c_str())) return;
    if (allowNone && ImGui::Selectable("(none)", value.empty())) value.clear();
    for (const auto& view : viewport.assetBrowser.assets()) {
        if (view.asset.kind != kind) continue;
        if (ImGui::Selectable(view.asset.id.c_str(), value == view.asset.id)) {
            value = view.asset.id;
        }
    }
    ImGui::EndCombo();
}

void drawCardOverrideEditor(ViewportState& viewport, CardEditor& editor,
                            const api::TemplateView& templateView) {
    const auto& cardTemplate = templateView.cardTemplate;
    const auto& card = editor.card();

    ImGui::SeparatorText("Per-card visual overrides");
    ImGui::TextDisabled(
        "Override template fields for this card only. Unchanged fields inherit the template.");
    if (!editor.card().visual.overrides.empty()) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear all")) editor.clearAllVisualOverrides();
    }

    ensureAssetCatalog(viewport);
    const auto overrideString = [&editor](const std::string& layerId, const std::string& key,
                                          const std::string& fallback) {
        const auto value = editor.visualOverride(layerId, key);
        if (value.has_value() && value->is_string()) return value->get<std::string>();
        return fallback;
    };
    const auto overrideInt = [&editor](const std::string& layerId, const std::string& key,
                                       int fallback) {
        const auto value = editor.visualOverride(layerId, key);
        if (value.has_value() && value->is_number_integer()) return value->get<int>();
        return fallback;
    };
    const auto inheritButton = [&editor](const std::string& layerId, const std::string& key) {
        if (!editor.visualOverride(layerId, key).has_value()) return;
        ImGui::SameLine();
        const std::string label = "inherit##" + key;
        if (ImGui::SmallButton(label.c_str())) editor.clearVisualOverride(layerId, key);
    };
    const auto hasBackground = [&editor](const std::string& layerId) {
        return editor.visualOverride(layerId, "background").has_value();
    };

    for (const auto& layer : cardTemplate.layers) {
        ImGui::PushID(layer.id.c_str());
        bool enabled = editor.hasVisualOverrides(layer.id);
        const std::string toggleLabel = "override###layer-" + layer.id;
        if (uiCheckbox(toggleLabel.c_str(), &enabled)) {
            if (!enabled) {
                editor.clearVisualOverrides(layer.id);
            } else if (layer.kind == api::TemplateLayerKind::Art) {
                editor.setVisualOverride(layer.id, "fit", layer.fit.empty() ? "cover" : layer.fit);
            } else if (layer.kind == api::TemplateLayerKind::Frame ||
                       layer.kind == api::TemplateLayerKind::Image) {
                if (!layer.assetId.empty()) {
                    editor.setVisualOverride(layer.id, "asset", layer.assetId);
                } else {
                    editor.setVisualOverride(layer.id, "corner_radius", layer.cornerRadius);
                }
            } else {
                editor.setVisualOverride(layer.id, "color", layer.color);
            }
        }
        ImGui::SameLine();
        ImGui::Text("%s  [%s]", layer.id.c_str(), api::templateLayerKindName(layer.kind));
        if (!enabled) {
            ImGui::PopID();
            continue;
        }

        ImGui::Indent();
        const bool textLayer = layer.kind == api::TemplateLayerKind::Title ||
                               layer.kind == api::TemplateLayerKind::Cost ||
                               layer.kind == api::TemplateLayerKind::Effects ||
                               layer.kind == api::TemplateLayerKind::Footer;
        const bool imageLayer = layer.kind == api::TemplateLayerKind::Art ||
                                layer.kind == api::TemplateLayerKind::Frame ||
                                layer.kind == api::TemplateLayerKind::Image;

        if (textLayer) {
            std::string color = overrideString(layer.id, "color", layer.color);
            if (colorEdit("color", color)) editor.setVisualOverride(layer.id, "color", color);
            inheritButton(layer.id, "color");

            bool background = hasBackground(layer.id);
            if (uiCheckbox("background###background", &background)) {
                if (background) {
                    editor.setVisualOverride(layer.id, "background",
                                             layer.background.empty() ? "#000000"
                                                                      : layer.background);
                } else {
                    editor.clearVisualOverride(layer.id, "background");
                }
            }
            if (background) {
                std::string value =
                    overrideString(layer.id, "background",
                                   layer.background.empty() ? "#000000" : layer.background);
                if (colorEdit("background color", value)) {
                    editor.setVisualOverride(layer.id, "background", value);
                }
            }

            const std::string inheritedFont =
                layer.fontAssetId.empty() ? "(default)" : layer.fontAssetId;
            const bool hasFont = editor.visualOverride(layer.id, "font").has_value();
            const std::string font = overrideString(layer.id, "font", layer.fontAssetId);
            const std::string fontLabel = hasFont ? font : "inherit: " + inheritedFont;
            if (ImGui::BeginCombo("font", fontLabel.c_str())) {
                if (ImGui::Selectable("(inherit)", !hasFont)) {
                    editor.clearVisualOverride(layer.id, "font");
                }
                for (const auto& assetView : viewport.assetBrowser.assets()) {
                    if (assetView.asset.kind != api::AssetKind::Font) continue;
                    if (ImGui::Selectable(assetView.asset.id.c_str(),
                                          hasFont && font == assetView.asset.id)) {
                        editor.setVisualOverride(layer.id, "font", assetView.asset.id);
                    }
                }
                ImGui::EndCombo();
            }

            int fontSize = overrideInt(layer.id, "font_size", layer.fontSize);
            if (ImGui::InputInt("font size", &fontSize)) {
                editor.setVisualOverride(layer.id, "font_size", std::clamp(fontSize, 1, 256));
            }
            inheritButton(layer.id, "font_size");

            const std::string inheritedAlign =
                layer.kind == api::TemplateLayerKind::Cost ? "center" : layer.align;
            const std::string align = overrideString(layer.id, "align", inheritedAlign);
            if (ImGui::BeginCombo("align", align.c_str())) {
                for (const char* option : {"left", "center", "right"}) {
                    if (ImGui::Selectable(option, align == option)) {
                        editor.setVisualOverride(layer.id, "align", option);
                    }
                }
                ImGui::EndCombo();
            }
            inheritButton(layer.id, "align");
        }

        if (layer.kind == api::TemplateLayerKind::Title) {
            const bool hasText = editor.visualOverride(layer.id, "text").has_value();
            std::string text = overrideString(layer.id, "text", card.name);
            if (ImGui::InputTextWithHint("title text", "inherit card name", &text)) {
                editor.setVisualOverride(layer.id, "text", text);
            }
            inheritButton(layer.id, "text");
            if (!hasText) ImGui::TextDisabled("showing card name");
        }

        if (layer.kind == api::TemplateLayerKind::Footer) {
            std::string text = overrideString(layer.id, "text", layer.text);
            if (ImGui::InputTextWithHint("footer text", "{name}, {id}, {cost}, {template}",
                                         &text)) {
                editor.setVisualOverride(layer.id, "text", text);
            }
            inheritButton(layer.id, "text");
        }

        if (layer.kind == api::TemplateLayerKind::Effects) {
            const bool hasText = editor.visualOverride(layer.id, "text").has_value();
            std::string text;
            if (hasText) {
                text = overrideString(layer.id, "text", "");
            } else {
                const auto lines = effectLines(card);
                for (std::size_t i = 0; i < lines.size(); ++i) {
                    if (i > 0) text += "\n";
                    text += lines[i];
                }
            }
            if (ImGui::InputTextMultiline("effect text", &text, ImVec2(-1.0f, 72.0f))) {
                editor.setVisualOverride(layer.id, "text", text);
            }
            inheritButton(layer.id, "text");
            if (!hasText) ImGui::TextDisabled("showing generated effect lines");

            int maxLines = overrideInt(layer.id, "max_lines", layer.maxLines);
            if (ImGui::InputInt("max lines", &maxLines)) {
                editor.setVisualOverride(layer.id, "max_lines", std::clamp(maxLines, 1, 64));
            }
            inheritButton(layer.id, "max_lines");
        }

        if (imageLayer) {
            const std::string inheritedAsset =
                layer.kind == api::TemplateLayerKind::Art ? card.visual.artAssetId : layer.assetId;
            const bool hasAsset = editor.visualOverride(layer.id, "asset").has_value();
            const std::string asset = overrideString(layer.id, "asset", inheritedAsset);
            const std::string assetLabel =
                hasAsset ? asset
                         : "inherit: " + (inheritedAsset.empty() ? "(none)" : inheritedAsset);
            if (ImGui::BeginCombo("asset", assetLabel.c_str())) {
                if (ImGui::Selectable("(inherit)", !hasAsset)) {
                    editor.clearVisualOverride(layer.id, "asset");
                }
                for (const auto& assetView : viewport.assetBrowser.assets()) {
                    if (assetView.asset.kind != api::AssetKind::Image) continue;
                    if (ImGui::Selectable(assetView.asset.id.c_str(),
                                          hasAsset && asset == assetView.asset.id)) {
                        editor.setVisualOverride(layer.id, "asset", assetView.asset.id);
                    }
                }
                ImGui::EndCombo();
            }

            if (layer.kind == api::TemplateLayerKind::Art) {
                const std::string fit = overrideString(layer.id, "fit", layer.fit);
                if (ImGui::BeginCombo("fit", fit.c_str())) {
                    for (const char* option : {"cover", "contain"}) {
                        if (ImGui::Selectable(option, fit == option)) {
                            editor.setVisualOverride(layer.id, "fit", option);
                        }
                    }
                    ImGui::EndCombo();
                }
                inheritButton(layer.id, "fit");
            }
        }

        if (imageLayer || layer.kind == api::TemplateLayerKind::Cost) {
            int cornerRadius = overrideInt(layer.id, "corner_radius", layer.cornerRadius);
            if (ImGui::InputInt("corner radius", &cornerRadius)) {
                editor.setVisualOverride(layer.id, "corner_radius",
                                         std::clamp(cornerRadius, 0, 512));
            }
            inheritButton(layer.id, "corner_radius");
        }

        if (ImGui::SmallButton("Reset layer overrides")) editor.clearVisualOverrides(layer.id);
        ImGui::Unindent();
        ImGui::PopID();
    }
}

void drawTemplateLayerEditor(ViewportState& viewport) {
    auto& editor = viewport.templateEditor;
    const auto& cardTemplate = editor.cardTemplate();
    if (cardTemplate.layers.empty()) {
        ImGui::TextDisabled("No layers. Add one below.");
        return;
    }
    viewport.templateLayerIndex = std::clamp(viewport.templateLayerIndex, 0,
                                             static_cast<int>(cardTemplate.layers.size()) - 1);
    const std::size_t index = static_cast<std::size_t>(viewport.templateLayerIndex);
    api::TemplateLayer layer = cardTemplate.layers[index];

    ImGui::SeparatorText("Layer");
    std::string id = layer.id;
    if (ImGui::InputText("id", &id)) editor.setLayerId(index, id);

    const char* kinds[] = {"art", "frame", "image", "title", "cost", "effects", "footer"};
    std::string kindText = api::templateLayerKindName(layer.kind);
    if (ImGui::BeginCombo("kind", kindText.c_str())) {
        for (const char* option : kinds) {
            if (ImGui::Selectable(option, kindText == option)) {
                if (auto kind = api::templateLayerKindFromString(option); kind.has_value()) {
                    editor.setLayerKind(index, *kind);
                }
            }
        }
        ImGui::EndCombo();
    }

    int rect[4] = {layer.rect.x, layer.rect.y, layer.rect.width, layer.rect.height};
    if (ImGui::InputInt4("rect x/y/w/h", rect)) {
        editor.setLayerRect(index, {std::max(0, rect[0]), std::max(0, rect[1]),
                                    std::max(1, rect[2]), std::max(1, rect[3])});
    }
    const char* anchors[] = {"top-left", "top",         "top-right", "left",        "center",
                             "right",    "bottom-left", "bottom",    "bottom-right"};
    if (ImGui::BeginCombo("anchor", layer.anchor.c_str())) {
        for (const char* option : anchors) {
            if (ImGui::Selectable(option, layer.anchor == option)) {
                editor.setLayerAnchor(index, option);
            }
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("anchor reinterprets rect x/y as the anchor point");

    std::string color = layer.color;
    if (colorEdit("color", color)) editor.setLayerColor(index, color);

    bool hasBackground = !layer.background.empty();
    if (ImGui::Checkbox("background", &hasBackground)) {
        editor.setLayerBackground(index, hasBackground ? "#000000" : "");
    }
    if (hasBackground) {
        std::string background = layer.background.empty() ? "#000000" : layer.background;
        if (colorEdit("bg color", background)) editor.setLayerBackground(index, background);
    }

    if (layer.kind == api::TemplateLayerKind::Art) {
        const char* fits[] = {"cover", "contain"};
        const std::string currentFit = layer.fit;
        if (ImGui::BeginCombo("fit", currentFit.c_str())) {
            for (const char* option : fits) {
                if (ImGui::Selectable(option, currentFit == option)) {
                    editor.setLayerFit(index, option);
                }
            }
            ImGui::EndCombo();
        }
    }

    if (layer.kind == api::TemplateLayerKind::Frame ||
        layer.kind == api::TemplateLayerKind::Image) {
        std::string asset = layer.assetId;
        drawAssetPicker("asset", viewport, api::AssetKind::Image, asset, false);
        if (asset != layer.assetId) editor.setLayerAsset(index, asset);
        int slice[4] = {layer.nineSlice.left, layer.nineSlice.right, layer.nineSlice.top,
                        layer.nineSlice.bottom};
        if (ImGui::InputInt4("nine-slice l/r/t/b", slice)) {
            editor.setLayerNineSlice(index, {std::max(0, slice[0]), std::max(0, slice[1]),
                                             std::max(0, slice[2]), std::max(0, slice[3])});
        }
    }

    const bool textLayer = layer.kind == api::TemplateLayerKind::Title ||
                           layer.kind == api::TemplateLayerKind::Cost ||
                           layer.kind == api::TemplateLayerKind::Effects ||
                           layer.kind == api::TemplateLayerKind::Footer;
    if (textLayer) {
        std::string font = layer.fontAssetId;
        drawAssetPicker("font", viewport, api::AssetKind::Font, font, true);
        if (font != layer.fontAssetId) editor.setLayerFont(index, font);

        int fontSize = layer.fontSize;
        if (ImGui::InputInt("font size", &fontSize)) {
            editor.setLayerFontSize(index, std::clamp(fontSize, 1, 256));
        }
        const char* aligns[] = {"left", "center", "right"};
        if (ImGui::BeginCombo("align", layer.align.c_str())) {
            for (const char* option : aligns) {
                if (ImGui::Selectable(option, layer.align == option)) {
                    editor.setLayerAlign(index, option);
                }
            }
            ImGui::EndCombo();
        }
        if (layer.kind == api::TemplateLayerKind::Footer) {
            std::string text = layer.text;
            if (ImGui::InputTextWithHint("text", "{name}, {id}, {cost}, {template}", &text)) {
                editor.setLayerText(index, text);
            }
        }
        if (layer.kind == api::TemplateLayerKind::Effects) {
            int maxLines = layer.maxLines;
            if (ImGui::InputInt("max lines", &maxLines)) {
                editor.setLayerMaxLines(index, std::clamp(maxLines, 1, 64));
            }
            int lineSpacing = layer.lineSpacing;
            if (ImGui::InputInt("line spacing", &lineSpacing)) {
                editor.setLayerLineSpacing(index, std::clamp(lineSpacing, 0, 64));
            }
        }
    }

    if (layer.kind == api::TemplateLayerKind::Art || layer.kind == api::TemplateLayerKind::Cost ||
        layer.kind == api::TemplateLayerKind::Frame ||
        layer.kind == api::TemplateLayerKind::Image) {
        int cornerRadius = layer.cornerRadius;
        if (ImGui::InputInt("corner radius", &cornerRadius)) {
            editor.setLayerCornerRadius(index, std::clamp(cornerRadius, 0, 512));
        }
    }
}

bool drawCardPlan(const CardRenderPlan& plan, AssetTextureCache& textures, AssetFontCache& fonts,
                  float maxWidth, float maxHeight, const char* id, bool interactive, bool dimmed) {
    const float scale = std::min({maxWidth / static_cast<float>(std::max(1, plan.width)),
                                  maxHeight / static_cast<float>(std::max(1, plan.height)), 1.5f});
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size(plan.width * scale, plan.height * scale);
    ImGui::PushID(id);
    const bool clicked = ImGui::InvisibleButton("##card-plan", size);
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();
    if (interactive && hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const ImVec2 end(origin.x + size.x, origin.y + size.y);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(origin, end, true);
    draw->AddRectFilled(
        origin, end,
        IM_COL32(plan.background.r, plan.background.g, plan.background.b, plan.background.a),
        6.0f * scale);
    draw->AddRect(origin, end, IM_COL32(255, 255, 255, 40), 6.0f * scale);

    for (const auto& primitive : plan.primitives) {
        const ImVec2 minimum(origin.x + primitive.x * scale, origin.y + primitive.y * scale);
        const ImVec2 maximum(minimum.x + primitive.width * scale,
                             minimum.y + primitive.height * scale);
        if (primitive.kind == CardPrimitiveKind::Image) {
            const AssetTexture* texture = textures.load(primitive.assetPath);
            if (texture == nullptr) {
                draw->AddRect(minimum, maximum, IM_COL32(150, 90, 90, 180), 4.0f * scale);
                continue;
            }
            const int left = std::max(0, primitive.nineSlice.left);
            const int right = std::max(0, primitive.nineSlice.right);
            const int top = std::max(0, primitive.nineSlice.top);
            const int bottom = std::max(0, primitive.nineSlice.bottom);
            const bool nineSlice = (left > 0 || right > 0 || top > 0 || bottom > 0) &&
                                   left + right < texture->width && top + bottom < texture->height;
            if (nineSlice) {
                const float sourceX[4] = {0.0f, static_cast<float>(left),
                                          static_cast<float>(texture->width - right),
                                          static_cast<float>(texture->width)};
                const float sourceY[4] = {0.0f, static_cast<float>(top),
                                          static_cast<float>(texture->height - bottom),
                                          static_cast<float>(texture->height)};
                const float destX[4] = {minimum.x, minimum.x + left * scale,
                                        maximum.x - right * scale, maximum.x};
                const float destY[4] = {minimum.y, minimum.y + top * scale,
                                        maximum.y - bottom * scale, maximum.y};
                for (int row = 0; row < 3; ++row) {
                    for (int column = 0; column < 3; ++column) {
                        if (destX[column + 1] <= destX[column] || destY[row + 1] <= destY[row]) {
                            continue;
                        }
                        draw->AddImage(static_cast<ImTextureID>(
                                           reinterpret_cast<std::intptr_t>(texture->texture)),
                                       ImVec2(destX[column], destY[row]),
                                       ImVec2(destX[column + 1], destY[row + 1]),
                                       ImVec2(sourceX[column] / texture->width,
                                              sourceY[row] / texture->height),
                                       ImVec2(sourceX[column + 1] / texture->width,
                                              sourceY[row + 1] / texture->height),
                                       IM_COL32_WHITE);
                    }
                }
                continue;
            }

            ImVec2 uv0(0.0f, 0.0f);
            ImVec2 uv1(1.0f, 1.0f);
            ImVec2 drawMinimum = minimum;
            ImVec2 drawMaximum = maximum;
            const float rectWidth = maximum.x - minimum.x;
            const float rectHeight = maximum.y - minimum.y;
            const float sourceAspect = static_cast<float>(texture->width) / texture->height;
            const float rectAspect = rectWidth / rectHeight;
            if (primitive.fit == "cover") {
                if (sourceAspect > rectAspect) {
                    const float visible = rectAspect / sourceAspect;
                    uv0.x = (1.0f - visible) * 0.5f;
                    uv1.x = uv0.x + visible;
                } else {
                    const float visible = sourceAspect / rectAspect;
                    uv0.y = (1.0f - visible) * 0.5f;
                    uv1.y = uv0.y + visible;
                }
            } else {
                if (sourceAspect > rectAspect) {
                    const float height = rectWidth / sourceAspect;
                    drawMinimum.y = minimum.y + (rectHeight - height) * 0.5f;
                    drawMaximum.y = drawMinimum.y + height;
                } else {
                    const float width = rectHeight * sourceAspect;
                    drawMinimum.x = minimum.x + (rectWidth - width) * 0.5f;
                    drawMaximum.x = drawMinimum.x + width;
                }
            }
            draw->AddImageRounded(
                static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(texture->texture)),
                drawMinimum, drawMaximum, uv0, uv1, IM_COL32_WHITE, primitive.cornerRadius * scale);
            continue;
        }

        if (primitive.hasBackground) {
            const ImU32 background = IM_COL32(primitive.background.r, primitive.background.g,
                                              primitive.background.b, primitive.background.a);
            if (primitive.width == primitive.height &&
                primitive.cornerRadius * 2 >= primitive.width) {
                draw->AddCircleFilled(
                    ImVec2((minimum.x + maximum.x) * 0.5f, (minimum.y + maximum.y) * 0.5f),
                    (maximum.x - minimum.x) * 0.5f, background);
            } else {
                draw->AddRectFilled(minimum, maximum, background, primitive.cornerRadius * scale);
            }
        }

        if (primitive.kind == CardPrimitiveKind::Text) {
            const ImU32 color = IM_COL32(primitive.color.r, primitive.color.g, primitive.color.b,
                                         primitive.color.a);
            const float fontSize = std::max(1.0f, primitive.fontSize * scale);
            const float lineHeight = fontSize + primitive.lineSpacing * scale;
            const float wrapWidth = std::max(1.0f, maximum.x - minimum.x);
            ImFont* font = ImGui::GetFont();
            if (!primitive.fontAssetPath.empty()) {
                if (ImFont* loaded = fonts.load(primitive.fontAssetPath, primitive.fontSize)) {
                    font = loaded;
                }
            }

            std::vector<std::string> lines;
            std::string current;
            for (const char c : primitive.text) {
                if (c == '\n') {
                    lines.push_back(current);
                    current.clear();
                } else {
                    current.push_back(c);
                }
            }
            lines.push_back(current);
            if (static_cast<int>(lines.size()) > primitive.maxLines) {
                lines.resize(static_cast<std::size_t>(primitive.maxLines));
            }
            float y = minimum.y;
            if (primitive.align == "center" && primitive.width == primitive.height) {
                const float total = lineHeight * static_cast<float>(lines.size());
                y = (minimum.y + maximum.y) * 0.5f - total * 0.5f;
            }
            draw->PushClipRect(minimum, maximum, true);
            for (const auto& line : lines) {
                const ImVec2 measured = font->CalcTextSizeA(
                    fontSize, std::numeric_limits<float>::max(), wrapWidth, line.c_str());
                float x = minimum.x;
                if (primitive.align == "center") x += (wrapWidth - measured.x) * 0.5f;
                if (primitive.align == "right") x += wrapWidth - measured.x;
                draw->AddText(font, fontSize, ImVec2(x, y), color, line.c_str(), nullptr,
                              wrapWidth);
                y += measured.y;
                if (y > maximum.y) break;
            }
            draw->PopClipRect();
        }
    }
    if (dimmed) {
        draw->AddRectFilled(origin, end, IM_COL32(0, 0, 0, 130), 6.0f * scale);
    }
    if (interactive && hovered) {
        draw->AddRect(origin, end, IM_COL32(150, 200, 255, 220), 6.0f * scale, 0, 2.5f);
    }
    draw->PopClipRect();
    return clicked;
}

void drawComposedCard(ViewportState& viewport, const api::CardTemplate& cardTemplate,
                      const core::CardDefinition& card, AssetTextureCache& textures,
                      AssetFontCache& fonts, float maxWidth, float maxHeight, const char* id) {
    ensureAssetCatalog(viewport);
    const auto resolve = [&viewport](const std::string& assetId) {
        return resolveAssetPath(viewport, assetId);
    };
    const CardRenderPlan plan = composeCard(cardTemplate, card, resolve);
    drawCardPlan(plan, textures, fonts, maxWidth, maxHeight, id);
    for (const auto& diagnostic : plan.diagnostics) {
        ImGui::TextColored(ImVec4(0.95f, 0.70f, 0.30f, 1.0f), "%s", diagnostic.c_str());
    }
}

void drawTemplateCatalog(ViewportState& viewport) {
    ensureTemplateCatalog(viewport);
    ImGui::SeparatorText("Card templates");
    ImGui::BeginDisabled(viewport.templateEditor.active() && viewport.templateEditor.dirty());
    if (ImGui::Button("New template")) {
        viewport.newTemplateId = "new-template";
        viewport.newTemplateName = "New Template";
        ImGui::OpenPopup("New template");
    }
    ImGui::EndDisabled();
    if (ImGui::BeginPopupModal("New template", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::InputText("id", &viewport.newTemplateId);
        ImGui::InputText("name", &viewport.newTemplateName);
        bool duplicate = false;
        for (const auto& view : viewport.templates) {
            if (view.cardTemplate.id == viewport.newTemplateId) duplicate = true;
        }
        if (!api::isValidCardId(viewport.newTemplateId)) {
            ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f),
                               "id must use lowercase letters, digits, '-', '_', '.'; max 64");
        } else if (duplicate) {
            ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "id already exists");
        }
        ImGui::BeginDisabled(duplicate || !api::isValidCardId(viewport.newTemplateId) ||
                             viewport.newTemplateName.empty());
        if (ImGui::Button("Create")) {
            viewport.templateEditor.beginNew(viewport.newTemplateId, viewport.newTemplateName);
            viewport.selectedTemplateId = viewport.newTemplateId;
            viewport.templateLayerIndex = 0;
            viewport.showEditor = true;
            openTemplateDocument(viewport, viewport.templateEditor.cardTemplate(), "",
                                 /*isNew=*/true);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    for (const auto& view : viewport.templates) {
        std::string label = view.cardTemplate.name + "  (" + view.cardTemplate.id + ")";
        if (viewport.templateEditor.active() && viewport.templateEditor.dirty() &&
            viewport.templateEditor.cardTemplate().id == view.cardTemplate.id) {
            label += " *";
        }
        if (ImGui::Selectable(label.c_str(), view.cardTemplate.id == viewport.selectedTemplateId)) {
            selectTemplate(viewport, view);
        }
    }
    if (viewport.templates.empty()) {
        ImGui::TextDisabled("No templates yet. Create one to compose card art.");
    }
}

void drawTemplateEditorPanel(ViewportState& viewport, AssetTextureCache& textures,
                             AssetFontCache& fonts) {
    auto& editor = viewport.templateEditor;
    if (!editor.active()) {
        ImGui::TextDisabled("Select a template in the Art workspace or create a new one.");
        return;
    }
    ensureAssetCatalog(viewport);
    ensureTemplateCatalog(viewport);

    const auto& cardTemplate = editor.cardTemplate();
    ImGui::Text("id: %s", cardTemplate.id.c_str());
    if (editor.isNew()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.50f, 0.80f, 1.0f, 1.0f), "(new)");
    }
    if (editor.dirty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "unsaved changes");
    }

    std::string name = cardTemplate.name;
    if (ImGui::InputText("name", &name)) editor.setName(name);
    int canvas[2] = {cardTemplate.canvasWidth, cardTemplate.canvasHeight};
    if (ImGui::InputInt2("canvas", canvas)) {
        editor.setCanvas(std::clamp(canvas[0], 64, 4096), std::clamp(canvas[1], 64, 4096));
    }
    std::string background = cardTemplate.background;
    if (colorEdit("canvas color", background)) editor.setBackground(background);

    const core::CardDefinition* previewCard = nullptr;
    if (!viewport.previewCardId.empty()) {
        previewCard = findCard(*viewport.project, viewport.previewCardId);
    }
    if (previewCard == nullptr && !viewport.selectedCardId.empty()) {
        previewCard = findCard(*viewport.project, viewport.selectedCardId);
    }
    if (previewCard == nullptr && !viewport.project->cards.empty()) {
        previewCard = &viewport.project->cards.front();
    }
    if (previewCard != nullptr) {
        ImGui::SeparatorText("Live preview");
        drawComposedCard(viewport, cardTemplate, *previewCard, textures, fonts, 280.0f, 392.0f,
                         "template-preview");
        ImGui::TextDisabled("preview card: %s", previewCard->name.c_str());
    } else {
        ImGui::TextDisabled("Add a card to preview this template.");
    }

    ImGui::SeparatorText("Layers");
    ImGui::BeginChild("##template-layers", ImVec2(0.0f, 150.0f), ImGuiChildFlags_Borders);
    for (std::size_t i = 0; i < cardTemplate.layers.size(); ++i) {
        const auto& layer = cardTemplate.layers[i];
        const std::string label = layer.id + "  [" + api::templateLayerKindName(layer.kind) + "]";
        if (ImGui::Selectable(label.c_str(), viewport.templateLayerIndex == static_cast<int>(i))) {
            viewport.templateLayerIndex = static_cast<int>(i);
        }
    }
    ImGui::EndChild();
    if (ImGui::BeginCombo("add layer", "add layer...")) {
        const api::TemplateLayerKind kinds[] = {
            api::TemplateLayerKind::Art,   api::TemplateLayerKind::Frame,
            api::TemplateLayerKind::Image, api::TemplateLayerKind::Title,
            api::TemplateLayerKind::Cost,  api::TemplateLayerKind::Effects,
            api::TemplateLayerKind::Footer};
        const auto hasKind = [&](api::TemplateLayerKind kind) {
            for (const auto& existing : cardTemplate.layers) {
                if (existing.kind == kind) return true;
            }
            return false;
        };
        for (const auto kind : kinds) {
            const bool singleton =
                kind == api::TemplateLayerKind::Art || kind == api::TemplateLayerKind::Title ||
                kind == api::TemplateLayerKind::Cost || kind == api::TemplateLayerKind::Effects ||
                kind == api::TemplateLayerKind::Footer;
            if (singleton && hasKind(kind)) continue;
            const std::string label = std::string("add ") + api::templateLayerKindName(kind);
            if (ImGui::Selectable(label.c_str())) {
                if (editor.addLayer(kind)) {
                    viewport.templateLayerIndex =
                        static_cast<int>(editor.cardTemplate().layers.size()) - 1;
                }
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(cardTemplate.layers.empty());
    if (ImGui::Button("Remove layer")) {
        editor.removeLayer(static_cast<std::size_t>(viewport.templateLayerIndex));
        viewport.templateLayerIndex =
            std::max(0, std::min(viewport.templateLayerIndex,
                                 static_cast<int>(editor.cardTemplate().layers.size()) - 1));
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(viewport.templateLayerIndex <= 0);
    if (ImGui::Button("Move up"))
        editor.moveLayer(static_cast<std::size_t>(viewport.templateLayerIndex), -1);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(viewport.templateLayerIndex + 1 >=
                         static_cast<int>(cardTemplate.layers.size()));
    if (ImGui::Button("Move down"))
        editor.moveLayer(static_cast<std::size_t>(viewport.templateLayerIndex), 1);
    ImGui::EndDisabled();

    drawTemplateLayerEditor(viewport);

    ImGui::Separator();
    const auto validation = editor.validate();
    ImGui::BeginDisabled(!editor.dirty() || !validation.empty());
    if (ImGui::Button("Save template")) saveTemplate(viewport);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!editor.dirty());
    if (ImGui::Button("Discard template")) discardTemplate(viewport);
    ImGui::EndDisabled();
    for (std::size_t i = 0; i < validation.size() && i < 4; ++i) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s: %s", validation[i].code.c_str(),
                           validation[i].message.c_str());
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
    drawTemplateCatalog(viewport);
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
    ImGui::Text("MCP: 16 curated tools, allowlist + write gate + audit");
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

void drawPreviewPanel(ViewportState& viewport, AssetTextureCache& textures, AssetFontCache& fonts) {
    ImGui::TextDisabled("PREVIEW");
    ImGui::Separator();
    ensureAssetCatalog(viewport);
    ensureTemplateCatalog(viewport);
    const auto& project = *viewport.project;

    const core::CardDefinition* card = nullptr;
    const std::string cardId =
        !viewport.previewCardId.empty() ? viewport.previewCardId : viewport.selectedCardId;
    if (!cardId.empty()) card = findCard(project, cardId);
    if (card == nullptr && !project.cards.empty()) card = &project.cards.front();

    if (!project.cards.empty()) {
        const std::string label = card != nullptr ? card->name + " (" + card->id + ")" : "(none)";
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::BeginCombo("##preview-card", label.c_str())) {
            for (const auto& candidate : project.cards) {
                const std::string option = candidate.name + " (" + candidate.id + ")";
                if (ImGui::Selectable(option.c_str(),
                                      card != nullptr && candidate.id == card->id)) {
                    viewport.previewCardId = candidate.id;
                    card = &candidate;
                }
            }
            ImGui::EndCombo();
        }
    }

    if (card != nullptr) {
        const api::CardTemplate* cardTemplate = nullptr;
        const std::string templateId = !viewport.previewTemplateId.empty()
                                           ? viewport.previewTemplateId
                                           : card->visual.templateId;
        if (viewport.templateEditor.active() &&
            viewport.templateEditor.cardTemplate().id == templateId) {
            cardTemplate = &viewport.templateEditor.cardTemplate();
        } else if (!templateId.empty()) {
            if (const auto* view = findTemplateView(viewport, templateId)) {
                cardTemplate = &view->cardTemplate;
            }
        }

        const std::string templateLabel = templateId.empty() ? "(auto from card)" : templateId;
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::BeginCombo("##preview-template", templateLabel.c_str())) {
            if (ImGui::Selectable("(auto from card)", viewport.previewTemplateId.empty())) {
                viewport.previewTemplateId.clear();
            }
            for (const auto& view : viewport.templates) {
                const std::string option =
                    view.cardTemplate.name + " (" + view.cardTemplate.id + ")";
                if (ImGui::Selectable(option.c_str(),
                                      viewport.previewTemplateId == view.cardTemplate.id)) {
                    viewport.previewTemplateId = view.cardTemplate.id;
                }
            }
            ImGui::EndCombo();
        }

        ImGui::Separator();
        if (cardTemplate != nullptr) {
            drawComposedCard(viewport, *cardTemplate, *card, textures, fonts, 320.0f, 448.0f,
                             "preview-card");
        } else {
            drawCardPreview(*card);
            ImGui::TextDisabled("No card template bound; using the draw-list preview.");
        }
    } else if (const auto* deck = findDeck(project, viewport.selectedDeckId)) {
        ImGui::Text("Deck: %s", deck->id.c_str());
        for (const auto& entry : deck->cards) {
            const auto* deckCard = findCard(project, entry.cardId);
            ImGui::Text("%s x%u",
                        deckCard != nullptr ? deckCard->name.c_str() : entry.cardId.c_str(),
                        entry.quantity);
        }
    } else {
        ImGui::TextDisabled("Select a card or deck to preview it.");
    }
}

void drawDuelPanel(ViewportState& viewport, AssetTextureCache& textures, AssetFontCache& fonts) {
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
            if (auto action =
                    drawPlayerPanel(viewport, project, config, i, matchOver, textures, fonts)) {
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
    if (id.kind == editor::DocumentKind::CardTemplate && viewport.templateEditor.active() &&
        viewport.templateEditor.dirty() && viewport.templateEditor.cardTemplate().id != id.id) {
        viewport.uiMessage = "Save or discard the current template before switching documents.";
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
    } else if (id.kind == editor::DocumentKind::CardTemplate) {
        if (const auto* view = findTemplateView(viewport, id.id)) {
            selectTemplate(viewport, *view);
        } else if (!viewport.templateEditor.active() ||
                   viewport.templateEditor.cardTemplate().id != id.id) {
            viewport.uiMessage = "Template not found; refresh the catalog.";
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
    if (id.kind == editor::DocumentKind::CardTemplate && viewport.selectedTemplateId == id.id) {
        viewport.selectedTemplateId.clear();
        viewport.templateEditor.clear();
    }
    if (const auto* active = viewport.documents.active()) activateDocument(viewport, active->id);
}

void drawDocumentTabs(ViewportState& viewport, AssetTextureCache& textures, AssetFontCache& fonts) {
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
                } else if (id.kind == editor::DocumentKind::CardTemplate) {
                    drawTemplateEditorPanel(viewport, textures, fonts);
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

void drawViewport(ViewportState& viewport, AssetTextureCache& textures, AssetFontCache& fonts) {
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
    if (viewport.showEditor) drawDocumentTabs(viewport, textures, fonts);
    if (viewport.showInspector) {
        ImGui::Begin("Inspector");
        drawInspectorPanel(viewport);
        ImGui::End();
    }
    if (viewport.showPreview) {
        ImGui::Begin("Preview");
        drawPreviewPanel(viewport, textures, fonts);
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
        drawDuelPanel(viewport, textures, fonts);
        ImGui::End();
    }
    if (viewport.showConsole) {
        ImGui::Begin("Console");
        drawConsolePanel(viewport);
        ImGui::End();
    }
}

std::optional<UiItemBounds> uiItemBoundsForTest(const std::string& label) {
    const auto found = g_uiItemBounds.find(label);
    if (found == g_uiItemBounds.end()) return std::nullopt;
    return found->second;
}

void clearUiItemBoundsForTest() {
    g_uiItemBounds.clear();
}

}  // namespace voyabon::gui

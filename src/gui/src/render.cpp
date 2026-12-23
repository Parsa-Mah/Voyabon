// voyabon-gui - viewport rendering implementation (D-08 split).
#include "render.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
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
#include "voyabon/gui/card_composer.hpp"
#include "card_view.hpp"
#include "code_workspace.hpp"
#include "play_view.hpp"
#include "viewport.hpp"
#include "voyabon/api.hpp"
#include "voyabon/balance.hpp"
#include "voyabon/editor.hpp"
#include "voyabon/play_scene.hpp"

namespace voyabon::gui {

bool drawCardPlan(const CardRenderPlan& plan, AssetTextureCache& textures, AssetFontCache& fonts,
                  float maxWidth, float maxHeight, const char* id, bool interactive = false,
                  bool dimmed = false);

void drawCardOverrideEditor(ViewportState& viewport, CardEditor& editor,
                            const api::TemplateView& templateView);

namespace {

std::map<std::string, UiItemBounds> g_uiItemBounds;

std::string safeJsonString(const nlohmann::json& object, const char* key,
                           const std::string& fallback) {
    if (!object.is_object()) return fallback;
    auto it = object.find(key);
    if (it == object.end() || !it->is_string()) return fallback;
    return it->get<std::string>();
}

std::int64_t safeJsonInteger(const nlohmann::json& object, const char* key,
                             std::int64_t fallback) {
    if (!object.is_object()) return fallback;
    auto it = object.find(key);
    if (it == object.end() || !it->is_number_integer()) return fallback;
    return it->get<std::int64_t>();
}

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

    const std::string timing = editor.card().timing;
    if (ImGui::BeginCombo("Timing", timing.c_str())) {
        for (const char* option : {"sorcery", "instant"}) {
            if (ImGui::Selectable(option, timing == option)) {
                editor.setTiming(option);
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndCombo();
    }

    const std::string kind = editor.card().kind;
    if (ImGui::BeginCombo("Kind", kind.c_str())) {
        for (const char* option : {"spell", "entity"}) {
            if (ImGui::Selectable(option, kind == option)) {
                editor.setKind(option);
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndCombo();
    }
    if (editor.card().kind == "entity") {
        int health = editor.card().health;
        if (ImGui::InputInt("Health", &health)) {
            editor.setHealth(std::clamp(health, 1, 1'000'000));
        }
    }
    if (editor.card().alternativeCost.is_object() && !editor.card().alternativeCost.empty()) {
        const std::string costType = safeJsonString(editor.card().alternativeCost, "type", "cost");
        const std::int64_t costAmount =
            safeJsonInteger(editor.card().alternativeCost, "amount", 0);
        ImGui::Text("Alternative cost: %s %lld", costType.c_str(),
                    static_cast<long long>(costAmount));
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove alt cost")) editor.setAlternativeCost(nlohmann::json::object());
    } else if (ImGui::SmallButton("Add life alt cost (2)")) {
        editor.setAlternativeCost(nlohmann::json{{"type", "life"}, {"amount", 2}});
    }

    ImGui::Separator();
    ImGui::Text("Effects (%zu)", editor.card().effects.size());
    std::optional<std::size_t> removeIndex;
    for (std::size_t i = 0; i < editor.card().effects.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        const std::string type = editor.card().effects[i].type;
        const bool immediate = type == "damage" || type == "heal" || type == "draw" ||
                               type == "destroy" || type == "exile" || type == "discard";
        if (!immediate) {
            // Trigger/continuous/condition/keyword payloads are structured
            // (nested effects, stat/scope, checks, keyword names); edit them in
            // JSON/DSL or convert via the type combo only for immediate rows. Keep the payload untouched here so the
            // GUI never writes stray amount/target keys that the parser ignores.
            core::CardDefinition single;
            single.effects.push_back(editor.card().effects[i]);
            const std::vector<std::string> lines = effectLines(single);
            const std::string summary = lines.empty() ? type : lines.front();
            ImGui::TextUnformatted(summary.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Remove")) removeIndex = i;
            ImGui::PopID();
            continue;
        }
        const bool hasAmount =
            type == "damage" || type == "heal" || type == "draw" || type == "discard";
        const int amount = editor.card().effects[i].payload.value("amount", 1);
        const std::string defaultTarget =
            (type == "damage" || type == "discard") ? "enemy"
            : (type == "destroy" || type == "exile") ? "enemy_entity"
                                                       : "self";
        const std::string target =
            editor.card().effects[i].payload.value("target", defaultTarget);

        ImGui::SetNextItemWidth(100.0f);
        if (ImGui::BeginCombo("Type", type.c_str())) {
            for (const char* option :
                 {"damage", "heal", "draw", "destroy", "exile", "discard"}) {
                if (ImGui::Selectable(option, type == option)) {
                    editor.setEffectType(i, option);
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (hasAmount) {
            ImGui::SetNextItemWidth(80.0f);
            int editAmount = amount;
            if (ImGui::InputInt("Amount", &editAmount)) {
                editor.setEffectAmount(i, editAmount);
            }
            ImGui::SameLine();
        }
        ImGui::SetNextItemWidth(110.0f);
        if (ImGui::BeginCombo("Target", target.c_str())) {
            const std::vector<const char*> targets =
                (type == "damage" || type == "heal")
                    ? std::vector<const char*>{"self", "enemy", "self_entity", "enemy_entity"}
                : (type == "destroy" || type == "exile")
                    ? std::vector<const char*>{"self_entity", "enemy_entity"}
                    : std::vector<const char*>{"self", "enemy"};
            for (const char* option : targets) {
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

std::string lowerAscii(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return text;
}

bool cardMatchesFilter(const core::CardDefinition& card, const std::string& filter) {
    if (filter.empty()) return true;
    const std::string needle = lowerAscii(filter);
    return lowerAscii(card.id).find(needle) != std::string::npos ||
           lowerAscii(card.name).find(needle) != std::string::npos;
}

/// Quantity-weighted mana curve, drawn with the ImGui draw list (no chart
/// dependency). Cost buckets above 15 collapse into one "15+" bar.
void drawManaCurve(const balance::DeckAnalysis& analysis) {
    ImGui::TextDisabled("Mana curve");
    if (analysis.costHistogram.empty()) {
        ImGui::TextDisabled("(no resolvable cards)");
        return;
    }

    constexpr int kMaxBucket = 15;
    std::array<std::uint64_t, kMaxBucket + 1> counts{};
    for (const auto& [cost, quantity] : analysis.costHistogram) {
        const int bucket = std::clamp(static_cast<int>(cost), 0, kMaxBucket);
        counts[static_cast<std::size_t>(bucket)] += quantity;
    }
    std::uint64_t peak = 0;
    for (const auto count : counts) peak = std::max(peak, count);

    const float barAreaHeight = 76.0f;
    const float labelHeight = 18.0f;
    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(width, barAreaHeight + labelHeight));

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float slotWidth = width / static_cast<float>(kMaxBucket + 1);
    const ImU32 barColor = ImGui::GetColorU32(ImGuiCol_PlotHistogram);
    const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);
    const ImU32 axisColor = ImGui::GetColorU32(ImGuiCol_Separator);
    const float baseline = origin.y + barAreaHeight;
    draw->AddLine(ImVec2(origin.x, baseline), ImVec2(origin.x + width, baseline), axisColor);

    for (int bucket = 0; bucket <= kMaxBucket; ++bucket) {
        const auto count = counts[static_cast<std::size_t>(bucket)];
        const float height = peak == 0 ? 0.0f
                                       : barAreaHeight * static_cast<float>(count) /
                                             static_cast<float>(peak);
        const float left = origin.x + slotWidth * static_cast<float>(bucket) + 1.0f;
        const float right = origin.x + slotWidth * static_cast<float>(bucket + 1) - 1.0f;
        if (height > 0.0f) {
            draw->AddRectFilled(ImVec2(left, baseline - height), ImVec2(right, baseline),
                                barColor, 2.0f);
        }
        if (count > 0 && slotWidth >= 18.0f) {
            const std::string label = std::to_string(count);
            const float textWidth = ImGui::CalcTextSize(label.c_str()).x;
            const float labelY = std::max(origin.y, baseline - height - 15.0f);
            draw->AddText(ImVec2((left + right - textWidth) * 0.5f, labelY), textColor,
                          label.c_str());
        }
        if (slotWidth >= 14.0f || bucket % 2 == 0) {
            const std::string label = bucket == kMaxBucket ? "15+" : std::to_string(bucket);
            const float textWidth = ImGui::CalcTextSize(label.c_str()).x;
            draw->AddText(ImVec2((left + right - textWidth) * 0.5f, baseline + 2.0f), textColor,
                          label.c_str());
        }
    }
}

void drawDistributionBars(const std::map<std::string, std::uint64_t>& counts,
                          std::uint64_t total) {
    if (counts.empty()) {
        ImGui::TextDisabled("(none)");
        return;
    }
    for (const auto& [label, count] : counts) {
        ImGui::PushID(label.c_str());
        ImGui::Text("%s", label.c_str());
        ImGui::SameLine(150.0f);
        const float fraction =
            total == 0 ? 0.0f : static_cast<float>(count) / static_cast<float>(total);
        char overlay[64];
        std::snprintf(overlay, sizeof(overlay), "%llu (%.1f%%)",
                      static_cast<unsigned long long>(count),
                      static_cast<double>(fraction) * 100.0);
        ImGui::ProgressBar(fraction, ImVec2(-1.0f, 16.0f), overlay);
        ImGui::PopID();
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
    const auto analysis = balance::analyzeDeck(project, editor.deck());

    ImGui::Text("id: %s", editor.deck().id.c_str());
    if (editor.dirty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "unsaved changes");
    }

    ImGui::Text("cards: %llu (%llu unique, %llu resolved)   avg cost: %.2f",
                static_cast<unsigned long long>(analysis.totalCards),
                static_cast<unsigned long long>(analysis.uniqueCards),
                static_cast<unsigned long long>(analysis.resolvedCards),
                static_cast<double>(analysis.averageCostMilli) / 1000.0);
    ImGui::Text("declared per deck: %lld enemy damage, %lld heal, %lld draw",
                static_cast<long long>(analysis.damage), static_cast<long long>(analysis.heal),
                static_cast<long long>(analysis.draw));
    if (analysis.entityCards > 0 || analysis.entityDamage > 0 || analysis.entityHeal > 0 ||
        analysis.destroy > 0 || analysis.exile > 0 || analysis.discard > 0) {
        ImGui::Text("entities: %llu (hp %lld)  entity dmg: %lld  entity heal: %lld",
                    static_cast<unsigned long long>(analysis.entityCards),
                    static_cast<long long>(analysis.entityHealth),
                    static_cast<long long>(analysis.entityDamage),
                    static_cast<long long>(analysis.entityHeal));
        ImGui::Text("zone effects: destroy %lld, exile %lld, discard %lld",
                    static_cast<long long>(analysis.destroy),
                    static_cast<long long>(analysis.exile),
                    static_cast<long long>(analysis.discard));
    }
    ImGui::Spacing();
    drawManaCurve(analysis);
    if (!analysis.missingCards.empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "missing card ids: %zu",
                           analysis.missingCards.size());
        for (std::size_t i = 0; i < analysis.missingCards.size() && i < 5; ++i) {
            ImGui::BulletText("%s", analysis.missingCards[i].c_str());
        }
    }

    ImGui::Separator();
    ImGui::TextDisabled("Contents");
    std::optional<std::size_t> removeIndex;
    for (std::size_t i = 0; i < editor.deck().cards.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        const auto& entry = editor.deck().cards[i];
        const auto* card = findCard(project, entry.cardId);
        ImGui::Text("%s (%s)", card != nullptr ? card->name.c_str() : "(missing)",
                    entry.cardId.c_str());
        if (card != nullptr) {
            ImGui::SameLine();
            ImGui::TextDisabled("cost %d", card->cost);
        }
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

    ImGui::SeparatorText("Sideboard");
    std::optional<std::string> removeSideboardCardId;
    for (std::size_t i = 0; i < editor.deck().sideboard.size(); ++i) {
        ImGui::PushID(static_cast<int>(1000 + i));
        const auto& entry = editor.deck().sideboard[i];
        const auto* card = findCard(project, entry.cardId);
        ImGui::Text("%s (%s)", card != nullptr ? card->name.c_str() : "(missing)",
                    entry.cardId.c_str());
        ImGui::SameLine();
        ImGui::SetNextItemWidth(80.0f);
        int quantity = static_cast<int>(entry.quantity);
        if (ImGui::InputInt("Qty", &quantity)) {
            const int clamped = std::clamp(quantity, 1, static_cast<int>(core::kMaxDeckQuantity));
            editor.setSideboardQuantity(entry.cardId, static_cast<std::uint32_t>(clamped));
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove")) removeSideboardCardId = entry.cardId;
        ImGui::PopID();
    }
    if (removeSideboardCardId.has_value()) {
        editor.removeSideboardCard(*removeSideboardCardId);
    }
    if (editor.deck().sideboard.empty()) {
        ImGui::TextDisabled("(no sideboard cards)");
    }

    ImGui::SeparatorText("Add card");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##deck-card-filter", "Search by name or id...",
                             &viewport.deckCardFilter);

    if (ImGui::BeginChild("deck-card-list", ImVec2(0.0f, 120.0f), ImGuiChildFlags_Borders)) {
        bool anyMatch = false;
        for (const auto& card : project.cards) {
            if (!cardMatchesFilter(card, viewport.deckCardFilter)) continue;
            anyMatch = true;
            const std::string label =
                card.name + " [" + card.id + "]  cost " + std::to_string(card.cost);
            if (ImGui::Selectable(label.c_str(), card.id == viewport.deckAddCardId,
                                  ImGuiSelectableFlags_AllowDoubleClick)) {
                viewport.deckAddCardId = card.id;
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                    editor.addCard(card.id);
                }
            }
        }
        if (!anyMatch) ImGui::TextDisabled("No cards match the filter.");
    }
    ImGui::EndChild();

    const auto* addCard = findCard(project, viewport.deckAddCardId);
    ImGui::TextDisabled("selected: %s",
                        addCard != nullptr ? (addCard->name + " (" + addCard->id + ")").c_str()
                                           : "(none)");
    ImGui::SameLine();
    ImGui::BeginDisabled(addCard == nullptr);
    if (ImGui::Button("Add")) editor.addCard(viewport.deckAddCardId);
    ImGui::SameLine();
    if (ImGui::Button("Add to sideboard")) editor.addSideboardCard(viewport.deckAddCardId);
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
    return static_cast<ImTextureID>(texture.nativeId);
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
                        draw->AddImage(textureId(*texture),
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
            draw->AddImageRounded(textureId(*texture), drawMinimum, drawMaximum, uv0, uv1,
                                  IM_COL32_WHITE, primitive.cornerRadius * scale);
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

namespace {

std::string jsonFieldText(const nlohmann::json& object, const char* key) {
    if (!object.is_object()) return {};
    const auto found = object.find(key);
    if (found == object.end() || !found->is_string()) return {};
    return found->get<std::string>();
}

std::string shortJson(const nlohmann::json& value, std::size_t limit = 120) {
    if (value.is_null()) return "null";
    std::string text = value.dump();
    std::replace(text.begin(), text.end(), '\n', ' ');
    if (text.size() > limit) text = text.substr(0, limit) + "...";
    return text;
}

std::string boundedText(std::string text, std::size_t limit = 32 * 1024) {
    if (text.size() <= limit) return text;
    text.resize(limit);
    text += "\n... (truncated)";
    return text;
}

void drawTextBlock(const char* id, const std::string& text, float height) {
    ImGui::BeginChild(id, ImVec2(0.0f, height), ImGuiChildFlags_Borders);
    ImGui::TextUnformatted(boundedText(text).c_str());
    ImGui::EndChild();
}

void drawJsonBlock(const char* id, const nlohmann::json& value, float height = 220.0f) {
    drawTextBlock(id, value.is_null() ? "null" : value.dump(2), height);
}

bool auditMatches(const AiOpsAuditEntry& entry, const std::string& filter) {
    if (filter.empty()) return true;
    const std::string needle = lowerAscii(filter);
    const auto matches = [&](const std::string& text) {
        return lowerAscii(text).find(needle) != std::string::npos;
    };
    return matches(entry.client) || matches(entry.tokenName) || matches(entry.method) ||
           matches(entry.decision) || matches(entry.outcome) || matches(entry.errorCode) ||
           matches(entry.approvalId);
}

void drawDiffJson(const nlohmann::json& diff) {
    if (!diff.is_object()) {
        drawJsonBlock("aiops-diff-raw", diff);
        return;
    }

    const std::string target = jsonFieldText(diff, "target");
    const std::string operation = jsonFieldText(diff, "operation");
    if (!target.empty()) ImGui::Text("Target: %s", target.c_str());
    if (!operation.empty()) ImGui::Text("Operation: %s", operation.c_str());

    if (diff.contains("summary") && diff.at("summary").is_object()) {
        ImGui::TextDisabled("Summary");
        for (auto it = diff.at("summary").begin(); it != diff.at("summary").end(); ++it) {
            ImGui::Text("  %s: %s", it.key().c_str(), shortJson(it.value(), 80).c_str());
        }
    }

    if (diff.contains("actions") && diff.at("actions").is_array() &&
        !diff.at("actions").empty()) {
        ImGui::TextDisabled("Changes");
        if (ImGui::BeginTable("aiops-approval-actions", 3,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Op");
            ImGui::TableSetupColumn("Path");
            ImGui::TableSetupColumn("Before -> after");
            ImGui::TableHeadersRow();
            for (const auto& action : diff.at("actions")) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(jsonFieldText(action, "op").c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(jsonFieldText(action, "path").c_str());
                ImGui::TableSetColumnIndex(2);
                std::string change;
                if (action.contains("before") && action.contains("after")) {
                    change = shortJson(action.at("before"), 60) + " -> " +
                             shortJson(action.at("after"), 60);
                } else if (action.contains("after")) {
                    change = shortJson(action.at("after"));
                } else if (action.contains("before")) {
                    change = shortJson(action.at("before"));
                }
                ImGui::TextUnformatted(change.c_str());
            }
            ImGui::EndTable();
        }
    }

    if (diff.contains("files") && diff.at("files").is_array() && !diff.at("files").empty()) {
        ImGui::TextDisabled("Files");
        if (ImGui::BeginTable("aiops-approval-files", 2,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Path");
            ImGui::TableSetupColumn("Status");
            ImGui::TableHeadersRow();
            for (const auto& file : diff.at("files")) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(jsonFieldText(file, "path").c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(jsonFieldText(file, "status").c_str());
            }
            ImGui::EndTable();
        }
        int nestedIndex = 0;
        for (const auto& file : diff.at("files")) {
            if (!file.contains("diff") || !file.at("diff").is_object()) continue;
            const std::string path = jsonFieldText(file, "path");
            ImGui::PushID(nestedIndex++);
            if (ImGui::TreeNodeEx(path.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
                drawDiffJson(file.at("diff"));
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }

    if (!diff.contains("summary") && !diff.contains("actions") && !diff.contains("files")) {
        drawJsonBlock("aiops-diff-raw", diff);
    }
}

void drawApprovalDiff(const AiOpsApproval& approval) {
    if (approval.diff.is_null()) {
        ImGui::TextDisabled(
            "Diff redacted: an admin token with read scope is required to review content.");
        return;
    }
    drawDiffJson(approval.diff);
}

void drawAiOpsApprovals(AiOpsConsole& ai) {
    if (!service::hasScope(ai.session().scopes, service::Scope::Admin)) {
        ImGui::TextWrapped(
            "Approvals require an admin token. Reconnect with a token created by "
            "`voyabon token create <project> --role admin`.");
        return;
    }

    const auto& states = AiOpsConsole::approvalStates();
    ImGui::SetNextItemWidth(160.0f);
    if (ImGui::BeginCombo("State", ai.approvalStateFilter.c_str())) {
        for (const auto& state : states) {
            const bool selected = ai.approvalStateFilter == state;
            if (ImGui::Selectable(state.c_str(), selected)) {
                ai.approvalStateFilter = state;
                ai.refreshApprovals();
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (uiButton("Refresh approvals")) ai.refreshApprovals();
    ImGui::SameLine();
    ImGui::TextDisabled("%zu listed, %llu pending", ai.approvals().size(),
                        static_cast<unsigned long long>(ai.status().pendingApprovals));

    if (!ai.error().empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s", ai.error().c_str());
    }

    ImGui::BeginChild("aiops-approval-list", ImVec2(360.0f, 0.0f), ImGuiChildFlags_Borders);
    for (const auto& approval : ai.approvals()) {
        const bool selected = ai.selectedApprovalId() == approval.id;
        const std::string label = approval.id + "  [" + approval.state + "]  " +
                                  approval.method + "  " + approval.tokenName;
        if (ImGui::Selectable(label.c_str(), selected)) ai.selectApproval(approval.id);
    }
    if (ai.approvals().empty()) ImGui::TextDisabled("(no approvals in this state)");
    ImGui::EndChild();
    ImGui::SameLine();

    ImGui::BeginChild("aiops-approval-detail", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    const auto& detail = ai.approvalDetail();
    if (!detail.has_value()) {
        ImGui::TextDisabled("Select a queued write to review its diff.");
    } else {
        ImGui::Text("Approval: %s", detail->id.c_str());
        ImGui::Text("State: %s    Method: %s", detail->state.c_str(),
                    detail->method.c_str());
        ImGui::Text("Client: %s %s    Token: %s (%s)", detail->clientName.c_str(),
                    detail->clientVersion.c_str(), detail->tokenName.c_str(),
                    detail->tokenRole.c_str());
        std::string scopes;
        for (const auto& scope : detail->requiredScopes) {
            if (!scopes.empty()) scopes += ", ";
            scopes += scope;
        }
        ImGui::Text("Required scopes: %s", scopes.c_str());
        ImGui::TextDisabled("Params hash: %s", detail->paramsHash.c_str());
        ImGui::Separator();
        drawApprovalDiff(*detail);

        if (detail->decision.is_object()) {
            ImGui::SeparatorText("Decision");
            ImGui::Text("Outcome: %s", jsonFieldText(detail->decision, "outcome").c_str());
            const std::string reason = jsonFieldText(detail->decision, "reason");
            if (!reason.empty()) ImGui::TextWrapped("Reason: %s", reason.c_str());
        }
        if (!detail->result.is_null()) {
            ImGui::SeparatorText("Result");
            drawJsonBlock("aiops-approval-result", detail->result, 120.0f);
        }
        if (!detail->error.is_null()) {
            ImGui::SeparatorText("Error");
            drawJsonBlock("aiops-approval-error", detail->error, 120.0f);
        }

        if (ai.requiresReReview()) {
            ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.30f, 1.0f),
                               "The project changed since this preview. Review the refreshed "
                               "diff, then approve again to execute the current snapshot.");
        }
        ImGui::Separator();
        ImGui::TextWrapped(
            "Approve executes this write exactly once through the service. Reject leaves the "
            "project unchanged.");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##aiops-reject-reason", "rejection reason (optional)",
                                 &ai.rejectReason);
        if (uiButton("Approve and execute")) {
            if (ai.approveSelected()) ai.rejectReason.clear();
        }
        ImGui::SameLine();
        if (uiButton("Reject")) {
            if (ai.rejectSelected(ai.rejectReason)) ai.rejectReason.clear();
        }
    }
    ImGui::EndChild();
}

void drawAiOpsAudit(AiOpsConsole& ai) {
    if (uiButton("Refresh audit")) ai.refreshAudit();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##aiops-audit-filter", "filter client, token, method, decision",
                             &ai.auditFilter);
    if (!ai.error().empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s", ai.error().c_str());
    }
    ImGui::TextDisabled("Read-only tail of %s", ai.auditPath().string().c_str());
    if (ImGui::BeginTable("aiops-audit", 5,
                          ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                              ImGuiTableFlags_ScrollY,
                          ImVec2(0.0f, -1.0f))) {
        ImGui::TableSetupColumn("Seq", ImGuiTableColumnFlags_WidthFixed, 50.0f);
        ImGui::TableSetupColumn("Decision", ImGuiTableColumnFlags_WidthFixed, 90.0f);
        ImGui::TableSetupColumn("Method");
        ImGui::TableSetupColumn("Token / client");
        ImGui::TableSetupColumn("Approval", ImGuiTableColumnFlags_WidthFixed, 110.0f);
        ImGui::TableHeadersRow();
        for (auto it = ai.audit().rbegin(); it != ai.audit().rend(); ++it) {
            if (!auditMatches(*it, ai.auditFilter)) continue;
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%llu", static_cast<unsigned long long>(it->seq));
            ImGui::TableSetColumnIndex(1);
            const bool bad = it->decision != "allowed" || it->outcome != "ok";
            if (bad) {
                ImGui::TextColored(ImVec4(0.95f, 0.55f, 0.40f, 1.0f), "%s/%s",
                                   it->decision.c_str(), it->outcome.c_str());
            } else {
                ImGui::Text("%s/%s", it->decision.c_str(), it->outcome.c_str());
            }
            ImGui::TableSetColumnIndex(2);
            ImGui::TextUnformatted(it->method.c_str());
            ImGui::TableSetColumnIndex(3);
            ImGui::Text("%s / %s", it->tokenName.c_str(), it->client.c_str());
            ImGui::TableSetColumnIndex(4);
            ImGui::TextUnformatted(it->approvalId.c_str());
        }
        ImGui::EndTable();
    }
}

void drawAiOpsSkills(AiOpsConsole& ai) {
    if (uiButton("Refresh skills")) ai.refreshSkills();
    ImGui::SameLine();
    ImGui::TextDisabled("%zu skill(s); read-only teaching content",
                        ai.skills().size());
    if (!ai.error().empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s", ai.error().c_str());
    }

    ImGui::BeginChild("aiops-skill-list", ImVec2(280.0f, 0.0f), ImGuiChildFlags_Borders);
    for (const auto& skill : ai.skills()) {
        const bool selected = ai.selectedSkill() != nullptr &&
                              ai.selectedSkill()->name == skill.name;
        const std::string label = skill.name + "  [" + skill.source + "]";
        if (ImGui::Selectable(label.c_str(), selected)) ai.selectSkill(skill.name);
    }
    if (ai.skills().empty()) ImGui::TextDisabled("(no skills found)");
    ImGui::EndChild();
    ImGui::SameLine();

    ImGui::BeginChild("aiops-skill-detail", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    const auto* skill = ai.selectedSkill();
    if (skill == nullptr) {
        ImGui::TextDisabled("Select a skill to read its instructions.");
    } else {
        ImGui::Text("%s", skill->name.c_str());
        ImGui::TextWrapped("%s", skill->description.c_str());
        ImGui::TextDisabled("source: %s    license: %s", skill->source.c_str(),
                            skill->license.c_str());
        if (!skill->allowedTools.empty()) {
            std::string tools;
            for (const auto& tool : skill->allowedTools) {
                if (!tools.empty()) tools += ", ";
                tools += tool;
            }
            ImGui::TextDisabled("allowed-tools hint: %s", tools.c_str());
        }
        ImGui::Separator();
        drawTextBlock("aiops-skill-body", skill->body, 300.0f);
        if (!skill->references.empty()) {
            ImGui::SeparatorText("References");
            for (const auto& reference : skill->references) {
                const std::string label = reference.name + " (" +
                                          std::to_string(reference.bytes) + " bytes)";
                if (ImGui::Button(label.c_str())) ai.loadReference(reference.name);
                ImGui::SameLine();
                ImGui::TextDisabled("%s", reference.title.c_str());
            }
        }
        if (!ai.referenceText().empty()) {
            ImGui::SeparatorText(ai.referenceName().c_str());
            drawTextBlock("aiops-skill-reference", ai.referenceText(), 220.0f);
        }
    }
    ImGui::EndChild();
}

void drawAiOpsEvals(AiOpsConsole& ai) {
    if (uiButton("Refresh suites")) ai.refreshEvalSuites();
    ImGui::SameLine();
    ImGui::TextDisabled("%zu suite(s); deterministic, no live model calls",
                        ai.evalSuites().size());
    if (!ai.error().empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s", ai.error().c_str());
    }

    ImGui::BeginChild("aiops-eval-list", ImVec2(320.0f, 0.0f), ImGuiChildFlags_Borders);
    for (const auto& suite : ai.evalSuites()) {
        const bool selected = suite.path.string() == ai.selectedEvalPath();
        const std::string label = suite.label() + "  (" + std::to_string(suite.tasks) +
                                  " tasks, " + std::to_string(suite.heldOut) + " held out)";
        if (ImGui::Selectable(label.c_str(), selected)) ai.selectEvalSuite(suite.path.string());
        if (!suite.error.empty()) {
            ImGui::TextColored(ImVec4(0.95f, 0.55f, 0.40f, 1.0f), "  %s", suite.error.c_str());
        }
    }
    if (ai.evalSuites().empty()) ImGui::TextDisabled("(no eval suites found)");
    ImGui::EndChild();
    ImGui::SameLine();

    ImGui::BeginChild("aiops-eval-detail", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    if (uiButton("Run selected suite")) ai.runSelectedEval();
    ImGui::TextWrapped(
        "The harness validates recorded transcripts against the MCP tool schemas, required "
        "tools, budgets, and check expectations. Fixture transcripts validate the harness, "
        "not model quality.");
    ImGui::Separator();
    if (!ai.evalReport().has_value()) {
        ImGui::TextDisabled("Select a suite and run it.");
    } else {
        const auto& report = *ai.evalReport();
        const bool gate = ai.evalGatePassed();
        ImGui::Text("%s: %zu/%zu tasks passed, held-out %zu/%zu", report.suite.c_str(),
                    report.passed, report.total, report.heldOutPassed, report.heldOutTotal);
        ImGui::SameLine();
        if (gate) {
            ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.55f, 1.0f), "GATE PASS");
        } else {
            ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "GATE FAIL");
        }
        if (ImGui::BeginTable("aiops-eval-tasks", 4,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_ScrollY,
                              ImVec2(0.0f, -1.0f))) {
            ImGui::TableSetupColumn("Task");
            ImGui::TableSetupColumn("Held out", ImGuiTableColumnFlags_WidthFixed, 70.0f);
            ImGui::TableSetupColumn("Result", ImGuiTableColumnFlags_WidthFixed, 70.0f);
            ImGui::TableSetupColumn("Failures");
            ImGui::TableHeadersRow();
            for (const auto& task : report.tasks) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(task.taskId.c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(task.heldOut ? "yes" : "no");
                ImGui::TableSetColumnIndex(2);
                if (task.passed) {
                    ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.55f, 1.0f), "pass");
                } else {
                    ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "fail");
                }
                ImGui::TableSetColumnIndex(3);
                std::string failures;
                for (const auto& failure : task.failures) {
                    if (!failures.empty()) failures += "; ";
                    failures += failure;
                }
                ImGui::TextWrapped("%s", failures.c_str());
            }
            ImGui::EndTable();
        }
    }
    ImGui::EndChild();
}

void drawAiOpsOverview(AiOpsConsole& ai) {
    ImGui::Text("Project: %s", ai.status().project.c_str());
    ImGui::Text("Endpoint: %s", ai.status().endpoint.c_str());
    ImGui::Text("MCP HTTP: %s", ai.status().mcpHttpEndpoint.empty()
                                    ? "disabled (start the service with --mcp-http)"
                                    : ai.status().mcpHttpEndpoint.c_str());
    ImGui::Text("Audit sequence: %llu",
                static_cast<unsigned long long>(ai.status().auditSeq));
    ImGui::TextDisabled(
        "Live per-client sessions are not exposed by the service; the audit tail shows client "
        "names and token identities.");
    ImGui::SeparatorText("Authority");
    ImGui::TextWrapped(
        "Scopes and approvals are enforced inside the service. Skills and resources are "
        "untrusted teaching content and can never grant a capability. Token creation and "
        "revocation remain in `voyabon token`; this panel never displays secrets.");
    ImGui::SeparatorText("Code mode");
    ImGui::TextWrapped(
        "Not implemented (P5.6). The planned runtime is server-side, capability-bound, and "
        "not a sandbox; the GUI will only show session status, never execute agent code.");
    ImGui::SeparatorText("Recent audit");
    for (auto it = ai.audit().rbegin(); it != ai.audit().rend(); ++it) {
        ImGui::Text("%llu  %s/%s  %s  %s",
                    static_cast<unsigned long long>(it->seq), it->decision.c_str(),
                    it->outcome.c_str(), it->method.c_str(), it->tokenName.c_str());
        if (it->seq + 5 < ai.audit().rbegin()->seq) break;
    }
}

}  // namespace

void drawAiOpsPanel(ViewportState& viewport) {
    auto& ai = viewport.aiOps;
    if (!viewport.aiOpsInitialized) {
        ai.initialize(viewport.projectPath);
        viewport.aiOpsInitialized = true;
    }

    ImGui::TextDisabled("AI OPERATIONS - P5.5 control plane");
    ImGui::Separator();
    ImGui::Text("Project: %s", viewport.projectPath.c_str());
    if (!ai.error().empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s", ai.error().c_str());
    } else if (!ai.statusMessage().empty()) {
        ImGui::TextDisabled("%s", ai.statusMessage().c_str());
    }

    if (!ai.connected()) {
        ImGui::TextWrapped(
            "AI clients use the typed API and MCP. This panel is the human review surface for "
            "the authenticated local service; it never runs agent code, embeds a model, or "
            "opens a second mutation path.");
        ImGui::SeparatorText("Connect to voyabon-service");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##aiops-socket", "service socket path", &ai.socketPath);
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##aiops-token", "service token (never persisted)",
                                 &ai.tokenInput, ImGuiInputTextFlags_Password);
        const char* envToken = std::getenv("VOYABON_TOKEN");
        if (envToken != nullptr && uiButton("Use VOYABON_TOKEN")) {
            ai.tokenInput = envToken;
        }
        if (envToken != nullptr) ImGui::SameLine();
        ImGui::BeginDisabled(ai.tokenInput.empty());
        if (uiButton("Connect")) ai.connect();
        ImGui::EndDisabled();
        ImGui::TextDisabled(
            "The approval queue needs an admin token. Create tokens with `voyabon token "
            "create`; the secret is shown once and is not stored by this panel.");
        ImGui::Separator();
        ImGui::TextDisabled(
            "External remote MCP/OAuth (P5.7) is deferred; server-side code mode (P5.6) is "
            "available through the service-hosted tools.");
        return;
    }

    ImGui::Text("Service %s  API %s  protocol %u  clients %llu  tokens %llu  pending %llu",
                ai.status().serviceVersion.c_str(), ai.status().apiVersion.c_str(),
                ai.status().protocolVersion,
                static_cast<unsigned long long>(ai.status().activeClients),
                static_cast<unsigned long long>(ai.status().tokens),
                static_cast<unsigned long long>(ai.status().pendingApprovals));
    std::string scopes;
    for (const auto scope : ai.session().scopes) {
        if (!scopes.empty()) scopes += ", ";
        scopes += service::scopeName(scope);
    }
    ImGui::Text("Token: %s  scopes: %s  approvals: %s", ai.session().tokenId.c_str(),
                scopes.c_str(), ai.session().approvalMode.c_str());
    if (uiButton("Refresh status")) ai.refreshStatus();
    ImGui::SameLine();
    if (uiButton("Disconnect")) ai.disconnect();
    ImGui::SameLine();
    ImGui::TextDisabled("%s", ai.status().endpoint.c_str());

    if (!ImGui::BeginTabBar("aiops-tabs")) return;

    if (ImGui::BeginTabItem("Overview")) {
        drawAiOpsOverview(ai);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Approvals")) {
        drawAiOpsApprovals(ai);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Audit")) {
        drawAiOpsAudit(ai);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Skills")) {
        drawAiOpsSkills(ai);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Evals")) {
        drawAiOpsEvals(ai);
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

void drawAiOpsTabForTest(ViewportState& viewport, const std::string& tab) {
    auto& ai = viewport.aiOps;
    if (!viewport.aiOpsInitialized) {
        ai.initialize(viewport.projectPath);
        viewport.aiOpsInitialized = true;
    }
    if (tab == "overview") {
        drawAiOpsOverview(ai);
    } else if (tab == "approvals") {
        drawAiOpsApprovals(ai);
    } else if (tab == "audit") {
        drawAiOpsAudit(ai);
    } else if (tab == "skills") {
        drawAiOpsSkills(ai);
    } else if (tab == "evals") {
        drawAiOpsEvals(ai);
    }
}

void drawCodePanel(ViewportState& viewport) {
    auto& code = viewport.codeWorkspace;
    if (!viewport.codeInitialized) {
        code.resolveEditorFromEnvironment();
        code.refreshFiles(viewport.projectPath);
        code.refreshApi();
        code.refreshDiagnostics(viewport.projectPath);
        viewport.codeInitialized = true;
    }
    code.poll();

    ImGui::TextDisabled("CODE - P5.4 external editor + DSL language server");
    ImGui::Separator();
    ImGui::Text("Project: %s", viewport.projectPath.c_str());
    ImGui::TextWrapped(
        "Edit cards/*.dsl in your editor and run `voyabon lsp` there for diagnostics, hover, and "
        "completion. This workspace uses the same compiler and typed API; there is no embedded "
        "editor and no second mutation path.");
    if (!code.status().empty()) ImGui::TextDisabled("%s", code.status().c_str());
    if (!code.error().empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "%s", code.error().c_str());
    }

    ImGui::SeparatorText("External editor");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##code-editor-command",
                             "editor command (VISUAL/EDITOR; use {} for the file path)",
                             &code.editorCommand);
    if (uiButton("Refresh workspace")) {
        code.refreshFiles(viewport.projectPath);
        code.refreshDiagnostics(viewport.projectPath);
        code.refreshApi();
    }
    ImGui::SameLine();
    if (uiButton("Open selected in editor")) code.openSelectedInEditor(viewport.projectPath);
    ImGui::SameLine();
    if (ImGui::Button("Open project root")) code.openInEditor(viewport.projectPath, "");
    if (code.selectedFile().empty()) {
        ImGui::TextDisabled("Select a file in the Files tab to open it.");
    } else {
        ImGui::TextDisabled("Selected: %s", code.selectedFile().c_str());
    }

    if (!ImGui::BeginTabBar("code-workspace-tabs")) return;

    if (ImGui::BeginTabItem("Files")) {
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##code-file-filter", "filter project files", &code.fileFilter);
        ImGui::BeginChild("code-file-list", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
        const auto files = code.filteredFiles();
        for (const auto* file : files) {
            const std::string label = file->relativePath + "  [" + file->category + "]";
            if (ImGui::Selectable(label.c_str(), code.selectedFile() == file->relativePath)) {
                code.selectFile(file->relativePath);
            }
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
                code.openInEditor(viewport.projectPath, file->relativePath);
            }
        }
        if (files.empty()) ImGui::TextDisabled("(no matching plaintext project files)");
        ImGui::EndChild();
        ImGui::TextDisabled(
            "Cards, decks, templates, and assets are read-only projections here; edits stay in "
            "the external editor and JSON remains canonical.");
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Diagnostics")) {
        if (uiButton("Refresh DSL diagnostics")) {
            code.refreshDiagnostics(viewport.projectPath);
        }
        ImGui::SameLine();
        if (!code.hasDiagnosticsRun()) {
            ImGui::TextDisabled("not run yet");
        } else if (code.errorCount() == 0) {
            ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f), "clean");
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "%zu error(s)",
                               code.errorCount());
        }
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##code-diagnostic-filter", "filter diagnostics",
                                 &code.diagnosticFilter);
        ImGui::BeginChild("code-diagnostic-list", ImVec2(0.0f, 0.0f),
                          ImGuiChildFlags_Borders);
        const auto diagnostics = code.filteredDiagnostics();
        for (const auto* diagnostic : diagnostics) {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "[%s] %s:%u",
                               diagnostic->code.c_str(), diagnostic->file.c_str(),
                               diagnostic->line);
            ImGui::SameLine();
            ImGui::TextWrapped("%s", diagnostic->message.c_str());
        }
        if (diagnostics.empty()) {
            ImGui::TextDisabled(code.hasDiagnosticsRun()
                                    ? "(no matching diagnostics)"
                                    : "Refresh to run the DSL compiler read-only.");
        }
        ImGui::EndChild();
        ImGui::TextDisabled(
            "Unsaved buffers participate in project checks when edited through `voyabon lsp`; "
            "this panel reports the saved tree.");
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("API")) {
        if (uiButton("Refresh API manifest")) code.refreshApi();
        ImGui::SameLine();
        ImGui::TextDisabled("%zu method(s)", code.methods().size());
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##code-api-filter", "filter methods, permissions, descriptions",
                                 &code.apiFilter);

        ImGui::BeginChild("code-api-methods", ImVec2(360.0f, 240.0f), ImGuiChildFlags_Borders);
        const auto methods = code.filteredMethods();
        for (const auto* method : methods) {
            const std::string label = method->name + "  (" + method->permission + ")";
            if (ImGui::Selectable(label.c_str(), code.selectedMethodName == method->name)) {
                code.selectMethod(method->name);
            }
        }
        if (methods.empty()) ImGui::TextDisabled("(no matching methods)");
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("code-api-detail", ImVec2(0.0f, 240.0f), ImGuiChildFlags_Borders);
        if (const auto* method = code.selectedMethod()) {
            ImGui::Text("%s", method->name.c_str());
            ImGui::TextDisabled("permission: %s | parameters: %zu", method->permission.c_str(),
                                method->parameterCount);
            ImGui::TextWrapped("%s", method->description.c_str());
            ImGui::Separator();
            ImGui::BeginChild("code-api-json", ImVec2(0.0f, 0.0f),
                              ImGuiChildFlags_Borders);
            ImGui::TextUnformatted(code.selectedMethodJson().c_str());
            ImGui::EndChild();
        } else {
            ImGui::TextDisabled("Select a method.");
        }
        ImGui::EndChild();

        ImGui::SeparatorText("JSON Schema explorer");
        if (ImGui::BeginCombo("##code-schema-kind",
                              code.schemaKind().empty() ? "choose a kind"
                                                        : code.schemaKind().c_str())) {
            for (const auto& kind : CodeWorkspace::schemaKinds()) {
                if (ImGui::Selectable(kind.c_str(), code.schemaKind() == kind)) {
                    code.loadSchema(kind);
                }
            }
            ImGui::EndCombo();
        }
        if (!code.schemaError().empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "%s",
                               code.schemaError().c_str());
        }
        if (!code.schemaJson().empty()) {
            ImGui::BeginChild("code-schema-json", ImVec2(0.0f, 240.0f),
                              ImGuiChildFlags_Borders);
            ImGui::TextUnformatted(code.schemaJson().c_str());
            ImGui::EndChild();
        }
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Run")) {
        drawDiagnostics(viewport);

        ImGui::SeparatorText("Mass simulation");
        const bool busy = code.simulationBusy();
        ImGui::BeginDisabled(busy);
        int matches = static_cast<int>(code.simulationMatches);
        ImGui::SetNextItemWidth(120.0f);
        if (ImGui::InputInt("Matches", &matches)) {
            code.simulationMatches = static_cast<std::uint32_t>(
                std::clamp(matches, 1, static_cast<int>(kMaxCodeSimulationMatches)));
        }
        ImGui::SameLine();
        int jobs = static_cast<int>(code.simulationJobs);
        ImGui::SetNextItemWidth(100.0f);
        if (ImGui::InputInt("Jobs", &jobs)) {
            code.simulationJobs = static_cast<std::uint32_t>(std::clamp(jobs, 0, 256));
        }
        ImGui::SameLine();
        if (uiButton("Run simulation")) {
            code.startSimulation(
                viewport.projectPath, code.simulationMatches, code.simulationJobs,
                code.simulationWriteLog && !code.simulationLogPath.empty()
                    ? std::optional<std::filesystem::path>(code.simulationLogPath)
                    : std::nullopt);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(busy || code.simulation() == nullptr);
        if (ImGui::Button("Clear simulation")) code.clearSimulation();
        ImGui::EndDisabled();

        ImGui::Checkbox("Write replay log", &code.simulationWriteLog);
        if (code.simulationWriteLog) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputTextWithHint("##code-simulation-log", "replay log path",
                                     &code.simulationLogPath);
        }

        if (busy) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "running...");
        }
        if (!code.simulationStatus().empty()) {
            ImGui::TextDisabled("%s", code.simulationStatus().c_str());
        }
        if (!code.simulationError().empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "%s",
                               code.simulationError().c_str());
        }
        if (code.simulation() != nullptr) {
            const auto summary = code.simulationSummary();
            ImGui::Text("matches: %u | failures: %u | actions: %llu | ticks: %llu",
                        summary.matches, summary.failures,
                        static_cast<unsigned long long>(summary.totalActions),
                        static_cast<unsigned long long>(summary.totalTicks));
            if (summary.matches > 0) {
                ImGui::SameLine();
                ImGui::TextDisabled("| avg ticks: %llu",
                                    static_cast<unsigned long long>(
                                        summary.totalTicks / summary.matches));
            }
            if (!summary.winners.empty()) {
                ImGui::SeparatorText("Winners");
                for (const auto& [winner, count] : summary.winners) {
                    ImGui::BulletText("%s: %llu", winner.c_str(),
                                      static_cast<unsigned long long>(count));
                }
            }
            if (!summary.reasons.empty()) {
                ImGui::SeparatorText("Reasons");
                for (const auto& [reason, count] : summary.reasons) {
                    ImGui::BulletText("%s: %llu", reason.c_str(),
                                      static_cast<unsigned long long>(count));
                }
            }
        }
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Gates")) {
        ImGui::TextWrapped(
            "Gate shortcuts copy the command to the clipboard; run it in the WSL terminal. The "
            "GUI does not spawn builds, so long gates never block or mutate the editor process. "
            "Build/link gates may not be able to relink a running voyabon-gui on Linux (ETXTBSY); "
            "close the GUI or run those gates before launching it.");
        ImGui::Separator();
        for (const auto& gate : CodeWorkspace::gateCommands()) {
            ImGui::PushID(gate.command.c_str());
            ImGui::Text("%s", gate.name.c_str());
            ImGui::TextDisabled("%s", gate.description.c_str());
            ImGui::TextUnformatted(gate.command.c_str());
            if (ImGui::SmallButton("Copy command")) {
                ImGui::SetClipboardText(gate.command.c_str());
                code.recordInfo("gate", "copied: " + gate.command);
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Log")) {
        if (ImGui::Button("Clear log")) code.clearLog();
        ImGui::SameLine();
        ImGui::TextDisabled("%zu entr(y/ies)", code.log().size());
        ImGui::BeginChild("code-activity-log", ImVec2(0.0f, 0.0f),
                          ImGuiChildFlags_Borders);
        for (const auto& entry : code.log()) {
            ImGui::Text("#%llu [%s] %s", static_cast<unsigned long long>(entry.sequence),
                        entry.kind.c_str(), entry.message.c_str());
        }
        if (code.log().empty()) ImGui::TextDisabled("(no activity yet)");
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.0f);
        ImGui::EndChild();
        ImGui::EndTabItem();
    }

    ImGui::EndTabBar();
}

std::string formatActionOutcome(const LogEntry& entry) {
    std::string outcome;
    const auto add = [&](const std::string& text) {
        if (!outcome.empty()) outcome += ", ";
        outcome += text;
    };
    if (entry.damage > 0) add(std::to_string(entry.damage) + " damage");
    if (entry.heal > 0) add(std::to_string(entry.heal) + " heal");
    if (entry.draw > 0) add("draw " + std::to_string(entry.draw));
    if (entry.entityDamage > 0) add(std::to_string(entry.entityDamage) + " entity damage");
    if (entry.entityHeal > 0) add(std::to_string(entry.entityHeal) + " entity heal");
    if (entry.destroy > 0) add("destroy " + std::to_string(entry.destroy));
    if (entry.exile > 0) add("exile " + std::to_string(entry.exile));
    if (entry.discard > 0) add("discard " + std::to_string(entry.discard));
    if (entry.targetInstanceId != 0) {
        add("target #" + std::to_string(entry.targetInstanceId));
    }
    if (entry.alternativeCost) add("alt cost");
    return outcome.empty() ? std::string("no immediate effect") : outcome;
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
        if (entry.action == "pass") {
            ImGui::Text("t%llu  %s  passes priority", static_cast<unsigned long long>(entry.tick),
                        entry.player.c_str());
        } else if (entry.action == "play") {
            const std::string outcome = formatActionOutcome(entry);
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

void drawBalancePanel(ViewportState& viewport) {
    auto& dashboard = viewport.balanceDashboard;
    dashboard.poll();

    ImGui::TextDisabled("BALANCE");
    ImGui::Separator();
    ImGui::TextWrapped("Runs against the saved project. Save card/deck edits before running.");

    if (dashboard.reportPath.empty()) {
        dashboard.reportPath =
            (std::filesystem::path(viewport.projectPath) / "reports" / "balance.json").string();
    }
    if (dashboard.logPath.empty()) {
        dashboard.logPath =
            (std::filesystem::path(viewport.projectPath) / "reports" / "balance.jsonl").string();
    }
    if (dashboard.matchupReportPath.empty()) {
        dashboard.matchupReportPath =
            (std::filesystem::path(viewport.projectPath) / "reports" / "matchup.json").string();
    }

    const bool busy = dashboard.busy();
    ImGui::BeginDisabled(busy);
    int matches = static_cast<int>(dashboard.matches);
    ImGui::SetNextItemWidth(110.0f);
    if (ImGui::InputInt("Matches", &matches)) {
        dashboard.matches = static_cast<std::uint32_t>(
            std::clamp(matches, 1, static_cast<int>(kMaxDashboardMatches)));
    }
    ImGui::SameLine();
    int jobs = static_cast<int>(dashboard.jobs);
    ImGui::SetNextItemWidth(90.0f);
    if (ImGui::InputInt("Jobs", &jobs)) {
        dashboard.jobs = static_cast<std::uint32_t>(std::clamp(jobs, 0, 256));
    }
    ImGui::SameLine();
    if (ImGui::Button("Run balance")) {
        dashboard.start(viewport.projectPath, dashboard.matches, dashboard.jobs,
                        dashboard.writeLog
                            ? std::optional<std::filesystem::path>(dashboard.logPath)
                            : std::nullopt);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(busy || !dashboard.hasReport());
    if (ImGui::Button("Clear report")) dashboard.clearReport();
    ImGui::EndDisabled();

    ImGui::Checkbox("Write replay log", &dashboard.writeLog);
    if (dashboard.writeLog) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##balance-log", "replay log path", &dashboard.logPath);
    }

    ImGui::TextDisabled("Report path");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##balance-report-path", &dashboard.reportPath);
    ImGui::TextDisabled("Baseline path");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##balance-baseline-path", &dashboard.baselinePath);
    ImGui::BeginDisabled(dashboard.baselinePath.empty());
    if (ImGui::Button("Load baseline")) dashboard.loadBaseline(dashboard.baselinePath);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!dashboard.hasReport() || dashboard.reportPath.empty());
    if (ImGui::Button("Export report")) dashboard.exportReport(dashboard.reportPath);
    ImGui::EndDisabled();

    if (busy) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "running...");
    }
    if (!dashboard.status().empty()) ImGui::TextDisabled("%s", dashboard.status().c_str());
    if (!dashboard.error().empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "%s", dashboard.error().c_str());
    }

    ImGui::SeparatorText("Matchup matrix");
    int matchupMatches = static_cast<int>(dashboard.matchupMatches);
    ImGui::SetNextItemWidth(110.0f);
    if (ImGui::InputInt("Per seat", &matchupMatches)) {
        dashboard.matchupMatches = static_cast<std::uint32_t>(std::clamp(
            matchupMatches, 1,
            static_cast<int>(balance::kMaxMatchupMatchesPerOrientation)));
    }
    ImGui::SameLine();
    ImGui::Checkbox("Mirrors", &dashboard.matchupMirrors);
    ImGui::SameLine();
    ImGui::BeginDisabled(busy);
    if (ImGui::Button("Run matrix")) {
        balance::MatchupOptions options;
        options.matchesPerOrientation = dashboard.matchupMatches;
        options.jobs = dashboard.jobs;
        options.includeMirrors = dashboard.matchupMirrors;
        dashboard.startMatchup(viewport.projectPath, options);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(dashboard.matchupBusy() || !dashboard.hasMatchup());
    if (ImGui::Button("Clear matrix")) dashboard.clearMatchup();
    ImGui::EndDisabled();

    ImGui::TextDisabled("Matrix report path");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##matchup-report-path", &dashboard.matchupReportPath);
    ImGui::BeginDisabled(!dashboard.hasMatchup() || dashboard.matchupReportPath.empty());
    if (ImGui::Button("Export matrix")) dashboard.exportMatchup(dashboard.matchupReportPath);
    ImGui::EndDisabled();
    if (dashboard.matchupBusy()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "running matrix...");
    }
    if (!dashboard.matchupStatus().empty()) {
        ImGui::TextDisabled("%s", dashboard.matchupStatus().c_str());
    }
    if (!dashboard.matchupError().empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "%s",
                           dashboard.matchupError().c_str());
    }

    if (const auto* matchup = dashboard.matchupReport()) {
        ImGui::TextWrapped("%s", matchup->summary.c_str());
        std::map<std::pair<std::string, std::string>, const balance::MatchupCell*> cells;
        for (const auto& cell : matchup->cells) {
            cells[{cell.rowDeck, cell.columnDeck}] = &cell;
        }
        const int columns = static_cast<int>(matchup->decks.size()) + 1;
        if (ImGui::BeginTable("matchup-matrix", columns,
                              ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_ScrollX)) {
            ImGui::TableSetupColumn("Deck");
            for (const auto& deck : matchup->decks) {
                ImGui::TableSetupColumn(deck.c_str());
            }
            ImGui::TableHeadersRow();
            for (const auto& row : matchup->decks) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%s", row.c_str());
                for (const auto& column : matchup->decks) {
                    ImGui::TableNextColumn();
                    const auto found = cells.find({row, column});
                    if (found == cells.end()) {
                        ImGui::TextDisabled(row == column ? "mirror" : "-");
                        continue;
                    }
                    const auto& cell = *found->second;
                    if (cell.matches == 0) {
                        ImGui::TextDisabled("n/a");
                        continue;
                    }
                    const double share = 100.0 * static_cast<double>(cell.rowWins) /
                                         static_cast<double>(cell.matches);
                    ImGui::Text("%.1f%%", share);
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s %llu - %llu %s, %llu timeouts, avg %.3f ticks",
                                          row.c_str(),
                                          static_cast<unsigned long long>(cell.rowWins),
                                          static_cast<unsigned long long>(cell.columnWins),
                                          column.c_str(),
                                          static_cast<unsigned long long>(cell.timeouts),
                                          static_cast<double>(cell.averageTicksMilli) / 1000.0);
                    }
                }
            }
            ImGui::EndTable();
        }
        if (matchup->failedMatches > 0) {
            ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "%llu failed matches",
                               static_cast<unsigned long long>(matchup->failedMatches));
        }
    }

    const auto* report = dashboard.report();
    if (report == nullptr) {
        ImGui::Separator();
        ImGui::TextDisabled("No balance report yet.");
        return;
    }

    ImGui::Separator();
    ImGui::TextWrapped("%s", report->summary.c_str());
    ImGui::TextDisabled("project %s %s | %u matches | %u jobs | %llu actions | avg %.3f ticks",
                        report->project.c_str(), report->projectVersion.c_str(), report->matches,
                        report->jobs, static_cast<unsigned long long>(report->totalActions),
                        static_cast<double>(report->averageTicksMilli) / 1000.0);

    ImGui::SeparatorText("Winners");
    drawDistributionBars(report->winners, report->matches);

    if (!report->reasons.empty()) {
        ImGui::SeparatorText("Reasons");
        if (ImGui::BeginTable("balance-reasons", 2,
                              ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("Reason");
            ImGui::TableSetupColumn("Count");
            ImGui::TableHeadersRow();
            for (const auto& [reason, count] : report->reasons) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%s", reason.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%llu", static_cast<unsigned long long>(count));
            }
            ImGui::EndTable();
        }
    }

    ImGui::SeparatorText("Players");
    if (ImGui::BeginTable("balance-players", 7,
                          ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Player");
        ImGui::TableSetupColumn("Deck");
        ImGui::TableSetupColumn("Wins");
        ImGui::TableSetupColumn("Matches");
        ImGui::TableSetupColumn("Damage");
        ImGui::TableSetupColumn("Heal");
        ImGui::TableSetupColumn("Draw");
        ImGui::TableHeadersRow();
        for (const auto& [id, stats] : report->players) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%s", id.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%s", stats.deckId.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%llu", static_cast<unsigned long long>(stats.wins));
            ImGui::TableNextColumn();
            ImGui::Text("%llu", static_cast<unsigned long long>(stats.matches));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(stats.damage));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(stats.heal));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(stats.draw));
        }
        ImGui::EndTable();
    }

    ImGui::SeparatorText("Cards");
    std::vector<const balance::CardBalance*> cardRows;
    cardRows.reserve(report->cards.size());
    for (const auto& [id, stats] : report->cards) cardRows.push_back(&stats);
    std::sort(cardRows.begin(), cardRows.end(),
              [](const balance::CardBalance* left, const balance::CardBalance* right) {
                  if (left->plays != right->plays) return left->plays > right->plays;
                  return left->cardId < right->cardId;
              });
    const std::size_t shownCards = std::min<std::size_t>(cardRows.size(), 50);
    if (ImGui::BeginTable("balance-cards", 5,
                          ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Card");
        ImGui::TableSetupColumn("Plays");
        ImGui::TableSetupColumn("Damage");
        ImGui::TableSetupColumn("Heal");
        ImGui::TableSetupColumn("Draw");
        ImGui::TableHeadersRow();
        for (std::size_t i = 0; i < shownCards; ++i) {
            const auto& stats = *cardRows[i];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%s", stats.cardId.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%llu", static_cast<unsigned long long>(stats.plays));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(stats.damage));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(stats.heal));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(stats.draw));
        }
        ImGui::EndTable();
    }
    if (cardRows.size() > shownCards) {
        ImGui::TextDisabled("... %zu more cards", cardRows.size() - shownCards);
    }

    if (const auto* delta = dashboard.delta()) {
        ImGui::SeparatorText("vs baseline");
        if (const auto* baseline = dashboard.comparisonBaseline()) {
            ImGui::TextDisabled("baseline: %u matches (%s)", baseline->matches,
                                dashboard.baseline() != nullptr ? "loaded file" : "previous run");
        }
        if (!delta->comparable) {
            ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f),
                               "Project or version differs from the baseline.");
        }
        ImGui::Text("average ticks: %+.3f",
                    static_cast<double>(delta->averageTicksDeltaMilli) / 1000.0);
        ImGui::Text("total actions: %+lld", static_cast<long long>(delta->totalActionsDelta));
        if (ImGui::BeginTable("balance-delta", 2,
                              ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("Key");
            ImGui::TableSetupColumn("Delta");
            ImGui::TableHeadersRow();
            for (const auto& [key, value] : delta->winnerDeltas) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("winner %s", key.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%+lld", static_cast<long long>(value));
            }
            for (const auto& [key, value] : delta->playerWinDeltas) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("wins %s", key.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%+lld", static_cast<long long>(value));
            }
            ImGui::EndTable();
        }
    }
}

void drawReplayState(const duel::DuelState& state, const core::Project& project) {
    ImGui::Text("tick %llu", static_cast<unsigned long long>(state.tickCount));
    if (state.winner >= 0 && static_cast<std::size_t>(state.winner) < state.players.size()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f), "winner: %s",
                           state.players[static_cast<std::size_t>(state.winner)].id.c_str());
    } else if (state.currentPlayer >= 0 &&
               static_cast<std::size_t>(state.currentPlayer) < state.players.size()) {
        ImGui::SameLine();
        ImGui::TextDisabled(
            "current: %s",
            state.players[static_cast<std::size_t>(state.currentPlayer)].id.c_str());
        if (!state.stack.empty() && state.priorityPlayer >= 0 &&
            static_cast<std::size_t>(state.priorityPlayer) < state.players.size()) {
            ImGui::SameLine();
            ImGui::TextDisabled(
                "priority: %s",
                state.players[static_cast<std::size_t>(state.priorityPlayer)].id.c_str());
        }
    }
    if (!state.stack.empty()) {
        std::string stackText = "stack " + std::to_string(state.stack.size()) + ":";
        for (auto it = state.stack.rbegin(); it != state.stack.rend(); ++it) {
            const auto* definition = findCard(project, it->cardId);
            stackText += " [" + (definition != nullptr ? definition->name : it->cardId) + "]";
        }
        ImGui::TextDisabled("%s", stackText.c_str());
    }

    for (const auto& player : state.players) {
        ImGui::SeparatorText(player.id.c_str());
        ImGui::Text("HP %d | mana %u/%u | hand %zu | deck %zu | played %zu", player.hp,
                    player.mana, player.maxMana, player.hand.size(), player.deck.size(),
                    player.played.size());
        if (!player.board.empty() || !player.graveyard.empty() || !player.exile.empty() ||
            !player.discard.empty() || !player.sideboard.empty()) {
            ImGui::TextDisabled("board %zu | grave %zu | exile %zu | discard %zu | sideboard %zu",
                                player.board.size(), player.graveyard.size(),
                                player.exile.size(), player.discard.size(),
                                player.sideboard.size());
        }
        for (const auto& entity : player.board) {
            const auto* definition = findCard(project, entity.cardId);
            std::string keywords;
            if (definition != nullptr) {
                for (const auto& effect : definition->effects) {
                    if (effect.type != "keyword") continue;
                    const std::string name = safeJsonString(effect.payload, "name", "");
                    if (name == "ward") {
                        keywords += " ward " + std::to_string(
                            safeJsonInteger(effect.payload, "amount", 0));
                    } else if (!name.empty()) {
                        keywords += " " + name;
                    }
                }
            }
            ImGui::BulletText("entity %s (%u) hp %d%s",
                              definition != nullptr ? definition->name.c_str()
                                                    : entity.cardId.c_str(),
                              entity.instanceId, entity.health, keywords.c_str());
        }
        for (const auto& card : player.hand) {
            const auto* definition = findCard(project, card.cardId);
            ImGui::BulletText("%s", definition != nullptr ? definition->name.c_str()
                                                          : card.cardId.c_str());
        }
    }
}

void drawReplayTickControls(const char* id, ReplayViewer& viewer, bool comparison) {
    const auto* match = comparison ? viewer.comparisonMatch() : viewer.selectedMatch();
    if (match == nullptr) return;

    const std::uint64_t current = comparison ? viewer.comparisonTick() : viewer.tick();
    const auto intMax = static_cast<std::uint64_t>(std::numeric_limits<int>::max());
    const int maxTick = static_cast<int>(std::min<std::uint64_t>(match->endTick, intMax));
    int sliderTick = static_cast<int>(std::min<std::uint64_t>(current, intMax));

    ImGui::PushID(id);
    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::SliderInt("##tick", &sliderTick, 0, std::max(1, maxTick))) {
        if (comparison) {
            viewer.seekComparison(static_cast<std::uint64_t>(sliderTick));
        } else {
            viewer.seek(static_cast<std::uint64_t>(sliderTick));
        }
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("-8")) {
        if (comparison) viewer.stepComparison(-8);
        else viewer.step(-8);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("-1")) {
        if (comparison) viewer.stepComparison(-1);
        else viewer.step(-1);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("+1")) {
        if (comparison) viewer.stepComparison(1);
        else viewer.step(1);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("+8")) {
        if (comparison) viewer.stepComparison(8);
        else viewer.step(8);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("End")) {
        if (comparison) viewer.seekComparison(match->endTick);
        else viewer.seek(match->endTick);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("tick %llu / %llu", static_cast<unsigned long long>(current),
                        static_cast<unsigned long long>(match->endTick));
    ImGui::PopID();
}

void drawReplayPanel(ViewportState& viewport) {
    auto& viewer = viewport.replayViewer;
    const auto& project = *viewport.project;

    ImGui::TextDisabled("REPLAY");
    ImGui::Separator();
    if (viewport.replayLogPath.empty()) {
        viewport.replayLogPath =
            (std::filesystem::path(viewport.projectPath) / "replays.jsonl").string();
    }

    ImGui::TextDisabled("Log path");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##replay-log-path", "JSONL archive path",
                             &viewport.replayLogPath);
    if (ImGui::Button("Open replay log")) {
        if (viewer.open(project, viewport.replayLogPath) && !viewer.matches().empty()) {
            viewer.select(viewer.matches().front().matchId);
        }
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(a balance run can write reports/balance.jsonl)");
    if (!viewer.error().empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "%s", viewer.error().c_str());
    }
    if (!viewer.isOpen()) {
        ImGui::Separator();
        ImGui::TextDisabled("Open a JSONL archive to list and step through matches.");
        return;
    }

    ImGui::SeparatorText("Matches");
    ImGui::BeginChild("replay-match-list", ImVec2(0.0f, 96.0f), ImGuiChildFlags_Borders);
    for (const auto& match : viewer.matches()) {
        std::string label = match.matchId;
        if (!match.winner.empty()) label += "  [" + match.winner + ", " + match.reason + "]";
        else label += "  [in progress]";
        label += "  end tick " + std::to_string(match.endTick);
        const bool selected = viewer.selectedMatch() != nullptr &&
                              viewer.selectedMatch()->matchId == match.matchId;
        if (ImGui::Selectable(label.c_str(), selected)) viewer.select(match.matchId);
    }
    ImGui::EndChild();

    const auto* comparison = viewer.comparisonMatch();
    ImGui::SetNextItemWidth(320.0f);
    if (ImGui::BeginCombo("Compare with", comparison != nullptr ? comparison->matchId.c_str()
                                                                : "(none)")) {
        if (ImGui::Selectable("(none)", comparison == nullptr)) viewer.clearComparison();
        for (const auto& match : viewer.matches()) {
            if (ImGui::Selectable(match.matchId.c_str(),
                                  comparison != nullptr &&
                                      comparison->matchId == match.matchId)) {
                viewer.selectComparison(match.matchId);
            }
        }
        ImGui::EndCombo();
    }

    ImGui::SeparatorText("Primary");
    drawReplayTickControls("primary", viewer, false);
    if (comparison != nullptr) {
        ImGui::SeparatorText("Comparison");
        drawReplayTickControls("comparison", viewer, true);
    }

    ImGui::SeparatorText("State");
    if (viewer.comparisonState() != nullptr) {
        if (ImGui::BeginTable("replay-states", 2,
                              ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (viewer.state() != nullptr) drawReplayState(*viewer.state(), project);
            ImGui::TableNextColumn();
            drawReplayState(*viewer.comparisonState(), project);
            ImGui::EndTable();
        }

        const auto* primary = viewer.state();
        const auto* other = viewer.comparisonState();
        if (primary != nullptr && other != nullptr) {
            ImGui::TextDisabled("Delta (comparison - primary):");
            const std::size_t count = std::min(primary->players.size(), other->players.size());
            for (std::size_t i = 0; i < count; ++i) {
                const auto& left = primary->players[i];
                const auto& right = other->players[i];
                ImGui::BulletText(
                    "%s: HP %+d, mana %+d, hand %+lld, deck %+lld, played %+lld", left.id.c_str(),
                    right.hp - left.hp, static_cast<int>(right.mana) - static_cast<int>(left.mana),
                    static_cast<long long>(right.hand.size()) -
                        static_cast<long long>(left.hand.size()),
                    static_cast<long long>(right.deck.size()) -
                        static_cast<long long>(left.deck.size()),
                    static_cast<long long>(right.played.size()) -
                        static_cast<long long>(left.played.size()));
            }
        }
    } else if (viewer.state() != nullptr) {
        drawReplayState(*viewer.state(), project);
    }

    ImGui::SeparatorText("Actions up to tick");
    const auto actions = viewer.actionsUpTo(viewer.tick());
    ImGui::BeginChild("replay-actions", ImVec2(0.0f, 150.0f), ImGuiChildFlags_Borders);
    const std::size_t first =
        actions.size() > 200 ? actions.size() - 200 : 0;
    for (std::size_t i = first; i < actions.size(); ++i) {
        const auto& action = actions[i];
        if (action.action == "play") {
            std::string text = "t" + std::to_string(action.tick) + "  " + action.player +
                               " plays " + action.cardId;
            if (action.targetInstanceId != 0) {
                text += "  -> #" + std::to_string(action.targetInstanceId);
            }
            if (action.alternativeCost) text += "  (alt cost)";
            if (action.damage != 0) text += "  " + std::to_string(action.damage) + " dmg";
            if (action.heal != 0) text += "  " + std::to_string(action.heal) + " heal";
            if (action.draw != 0) text += "  " + std::to_string(action.draw) + " draw";
            if (action.entityDamage != 0) {
                text += "  " + std::to_string(action.entityDamage) + " entity dmg";
            }
            if (action.entityHeal != 0) {
                text += "  " + std::to_string(action.entityHeal) + " entity heal";
            }
            if (action.destroy != 0) text += "  destroy " + std::to_string(action.destroy);
            if (action.exile != 0) text += "  exile " + std::to_string(action.exile);
            if (action.discard != 0) text += "  discard " + std::to_string(action.discard);
            ImGui::Text("%s", text.c_str());
        } else if (action.action == "pass") {
            ImGui::Text("t%llu  %s passes priority",
                        static_cast<unsigned long long>(action.tick), action.player.c_str());
        } else {
            ImGui::Text("t%llu  %s ends turn",
                        static_cast<unsigned long long>(action.tick), action.player.c_str());
        }
    }
    if (actions.empty()) ImGui::TextDisabled("(no actions yet)");
    ImGui::EndChild();
}

void drawInspectorPanel(ViewportState& viewport) {
    ImGui::TextDisabled("INSPECTOR");
    ImGui::Separator();
    const auto& project = *viewport.project;
    if (const auto* card = findCard(project, viewport.selectedCardId)) {
        ImGui::Text("%s", card->name.c_str());
        ImGui::TextDisabled("id: %s", card->id.c_str());
        ImGui::Text("cost: %d    timing: %s", card->cost, card->timing.c_str());
        const std::vector<std::string> lines = effectLines(*card);
        ImGui::Text("effects: %zu", lines.size() > (card->timing != "sorcery" ? 1u : 0u)
                                        ? card->effects.size()
                                        : 0u);
        for (const auto& line : lines) {
            ImGui::BulletText("%s", line.c_str());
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
        const auto analysis = balance::analyzeDeck(project, *deck);
        ImGui::Text("avg cost: %.2f", static_cast<double>(analysis.averageCostMilli) / 1000.0);
        ImGui::Text("enemy dmg: %lld    heal: %lld    draw: %lld",
                    static_cast<long long>(analysis.damage),
                    static_cast<long long>(analysis.heal),
                    static_cast<long long>(analysis.draw));
        if (analysis.entityCards > 0 || analysis.entityDamage > 0 || analysis.entityHeal > 0 ||
            analysis.destroy > 0 || analysis.exile > 0 || analysis.discard > 0) {
            ImGui::Text("entities: %llu (hp %lld)  entity dmg/heal: %lld/%lld",
                        static_cast<unsigned long long>(analysis.entityCards),
                        static_cast<long long>(analysis.entityHealth),
                        static_cast<long long>(analysis.entityDamage),
                        static_cast<long long>(analysis.entityHeal));
            ImGui::Text("destroy: %lld  exile: %lld  discard: %lld",
                        static_cast<long long>(analysis.destroy),
                        static_cast<long long>(analysis.exile),
                        static_cast<long long>(analysis.discard));
        }
        ImGui::Separator();
        for (const auto& entry : deck->cards) {
            ImGui::BulletText("%s x%u", entry.cardId.c_str(), entry.quantity);
        }
        if (!deck->sideboard.empty()) {
            ImGui::SeparatorText("Sideboard");
            for (const auto& entry : deck->sideboard) {
                ImGui::BulletText("%s x%u", entry.cardId.c_str(), entry.quantity);
            }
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
        if (!deck->sideboard.empty()) {
            ImGui::SeparatorText("Sideboard");
            for (const auto& entry : deck->sideboard) {
                const auto* deckCard = findCard(project, entry.cardId);
                ImGui::Text("%s x%u",
                            deckCard != nullptr ? deckCard->name.c_str() : entry.cardId.c_str(),
                            entry.quantity);
            }
        }
    } else {
        ImGui::TextDisabled("Select a card or deck to preview it.");
    }
}

void drawDuelPanel(ViewportState& viewport, PlayView* playView) {
    const auto& project = *viewport.project;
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
        if (!viewport.duel.stack.empty()) {
            ImGui::SameLine();
            const int priority = duel::actingPlayerIndex(viewport.duel);
            if (priority >= 0 &&
                priority < static_cast<int>(viewport.duel.players.size())) {
                ImGui::Text("| priority: %s | stack %zu",
                            viewport.duel.players[priority].id.c_str(),
                            viewport.duel.stack.size());
            }
        }
    }
    ImGui::Separator();

    // Play workspace game content: the read-only Play scene rendered by
    // voyabon-render2d into an offscreen RGBA8 texture, presented nearest-
    // sampled through ImGui. Clicks route back through the rules API.
    if (playView != nullptr) {
        ensureAssetCatalog(viewport);
        ensureTemplateCatalog(viewport);
        play::PlaySceneContent content;
        content.project = &project;
        content.templates = &viewport.templates;
        content.resolveAsset = [&viewport](const std::string& assetId) {
            return resolveAssetPath(viewport, assetId);
        };
        const play::PlaySceneSnapshot snapshot = play::capturePlayScene(project, viewport.duel);
        const PlayViewFrame frame = playView->render(snapshot, content);
        if (frame.ok && frame.textureId != 0) {
            const ImVec2 available = ImGui::GetContentRegionAvail();
            const PlayImageViewport layout =
                computePlayImageViewport(available.x, available.y, static_cast<float>(frame.width),
                                         static_cast<float>(frame.height));
            if (layout.valid()) {
                ImGui::PushID("play-scene");
                const bool clicked =
                    ImGui::InvisibleButton("##play-scene", ImVec2(layout.width, layout.height));
                const bool hovered = ImGui::IsItemHovered();
                ImGui::PopID();
                const ImVec2 origin = ImGui::GetItemRectMin();
                const ImVec2 corner(origin.x + layout.width, origin.y + layout.height);
                const ImVec2 mouse = ImGui::GetIO().MousePos;
                const std::optional<render2d::Vec2> scenePoint =
                    hovered || clicked
                        ? mapPlayImagePoint(
                              layout, render2d::Vec2{mouse.x - origin.x, mouse.y - origin.y},
                              static_cast<float>(frame.width), static_cast<float>(frame.height))
                        : std::nullopt;
                const play::PlaySceneHitTarget* hoverHit =
                    scenePoint.has_value() ? playSceneHitAt(frame.hitTargets, *scenePoint)
                                           : nullptr;
                if (hoverHit != nullptr) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                }
                ImDrawList* draw = ImGui::GetWindowDrawList();
                draw->AddCallback(ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest, nullptr);
                draw->AddImage(static_cast<ImTextureID>(frame.textureId), origin, corner);
                draw->AddCallback(ImGui::GetPlatformIO().DrawCallback_ResetRenderState, nullptr);
                draw->AddRect(origin, corner, IM_COL32(255, 255, 255, 40));
                if (clicked && hoverHit != nullptr) {
                    if (hoverHit->kind == play::PlaySceneHitKind::EndTurn) {
                        duel::DuelAction action{};
                        if (!viewport.duel.stack.empty()) {
                            action.type = duel::DuelActionType::PassPriority;
                        }
                        applyDuelAction(viewport, project, action);
                    } else {
                        for (const auto& action : duel::getLegalActions(viewport.duel, project)) {
                            if (action.type == duel::DuelActionType::PlayCard &&
                                action.instanceId == hoverHit->instanceId) {
                                applyDuelAction(viewport, project, action);
                                break;
                            }
                        }
                    }
                }
            }
        } else {
            ImGui::TextDisabled("render2d Play view unavailable%s%s",
                                frame.error.empty() ? "" : ": ", frame.error.c_str());
        }
    } else {
        ImGui::TextDisabled("render2d Play view unavailable (no GPU device)");
    }

    ImGui::Separator();
    if (!matchOver) {
        if (ImGui::Button(viewport.duel.stack.empty() ? "End turn" : "Pass priority")) {
            duel::DuelAction action{};
            if (!viewport.duel.stack.empty()) {
                action.type = duel::DuelActionType::PassPriority;
            }
            applyDuelAction(viewport, project, action);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(click a card in the Play view above to play it)");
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
        if (entry.action == "pass") {
            ImGui::Text("t%llu  %s  passes priority", static_cast<unsigned long long>(entry.tick),
                        entry.player.c_str());
        } else if (entry.action == "play") {
            const std::string outcomeText = formatActionOutcome(entry);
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
        ImGui::TextDisabled("Voyabon post-v1.0 Phase 5 P5.5");
        ImGui::TextDisabled("Typed API + MCP compatibility + AI Ops control plane");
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
    ImGui::DockBuilderDockWindow("Code", center);
    ImGui::DockBuilderDockWindow("Duel", center);
    ImGui::DockBuilderDockWindow("AI Ops", center);
    ImGui::DockBuilderDockWindow("Preview", right);
    ImGui::DockBuilderDockWindow("Inspector", right);
    ImGui::DockBuilderDockWindow("Diagnostics", bottom);
    ImGui::DockBuilderDockWindow("Console", bottom);
    ImGui::DockBuilderDockWindow("Balance", bottom);
    ImGui::DockBuilderDockWindow("Replay", bottom);
    ImGui::DockBuilderFinish(dockspaceId);
    viewport.layoutInitialized = true;
    viewport.resetLayoutRequested = false;
}

void drawViewport(ViewportState& viewport, AssetTextureCache& textures, AssetFontCache& fonts,
                  PlayView* playView) {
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
    if (viewport.showCode) {
        if (viewport.focusCodeRequested) {
            ImGui::SetNextWindowFocus();
            viewport.focusCodeRequested = false;
        }
        ImGui::Begin("Code");
        drawCodePanel(viewport);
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
    if (viewport.showBalance) {
        ImGui::Begin("Balance");
        drawBalancePanel(viewport);
        ImGui::End();
    }
    if (viewport.showReplay) {
        ImGui::Begin("Replay");
        drawReplayPanel(viewport);
        ImGui::End();
    }
    if (viewport.showAssets) {
        ImGui::Begin("Assets");
        drawAssetsPanel(viewport, textures);
        ImGui::End();
    }
    if (viewport.showAiOps) {
        if (viewport.focusAiOpsRequested) {
            ImGui::SetNextWindowFocus();
            viewport.focusAiOpsRequested = false;
        }
        ImGui::Begin("AI Ops");
        drawAiOpsPanel(viewport);
        ImGui::End();
    }
    if (viewport.showDuel) {
        ImGui::Begin("Duel");
        drawDuelPanel(viewport, playView);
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

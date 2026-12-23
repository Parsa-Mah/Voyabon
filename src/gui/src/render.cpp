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

#include "render_internal.hpp"
#include "voyabon/util.hpp"

namespace voyabon::gui {

std::map<std::string, UiItemBounds> g_uiItemBounds;

std::string safeJsonString(const nlohmann::json& object, const char* key,
                           const std::string& fallback) {
    return core::jsonOptionalStringField(object, key).value_or(fallback);
}

std::int64_t safeJsonInteger(const nlohmann::json& object, const char* key, std::int64_t fallback) {
    return core::jsonIntegerField(object, key, fallback);
}

void recordUiItem(const char* label) {
    const ImVec2 minimum = ImGui::GetItemRectMin();
    const ImVec2 maximum = ImGui::GetItemRectMax();
    g_uiItemBounds[label] = UiItemBounds{minimum.x, minimum.y, maximum.x, maximum.y};
}

bool uiButton(const char* label, const ImVec2& size) {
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
                          const std::string& etag, bool isNew) {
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

void openCardDocument(ViewportState& viewport, const core::CardDefinition& card, bool isNew) {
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

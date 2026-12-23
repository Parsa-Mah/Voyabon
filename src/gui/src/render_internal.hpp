// voyabon-gui - internal rendering helpers shared by the render split files.
#pragma once

#include <cstdint>
#include <map>
#include <string>

#include <imgui.h>
#include <nlohmann/json.hpp>

#include "asset_textures.hpp"
#include "render.hpp"
#include "viewport.hpp"
#include "voyabon/api.hpp"

namespace voyabon::gui {

std::string safeJsonString(const nlohmann::json& object, const char* key,
                           const std::string& fallback);
std::int64_t safeJsonInteger(const nlohmann::json& object, const char* key, std::int64_t fallback);
void recordUiItem(const char* label);
bool uiButton(const char* label, const ImVec2& size = ImVec2(0.0f, 0.0f));
bool uiCheckbox(const char* label, bool* value);

const core::CardDefinition* findCard(const core::Project& project, const std::string& cardId);
const core::Deck* findDeck(const core::Project& project, const std::string& deckId);
editor::DocumentId cardDocumentId(const std::string& id);
editor::DocumentId deckDocumentId(const std::string& id);
editor::DocumentId templateDocumentId(const std::string& id);
std::string templateTitle(const api::CardTemplate& cardTemplate);
const api::TemplateView* findTemplateView(const ViewportState& viewport, const std::string& id);
void ensureAssetCatalog(ViewportState& viewport);
void ensureTemplateCatalog(ViewportState& viewport);
std::string resolveAssetPath(const ViewportState& viewport, const std::string& assetId);
void openTemplateDocument(ViewportState& viewport, const api::CardTemplate& cardTemplate,
                          const std::string& etag, bool isNew = false);
void openCardDocument(ViewportState& viewport, const core::CardDefinition& card,
                      bool isNew = false);
void openDeckDocument(ViewportState& viewport, const core::Deck& deck);
void syncDocumentState(ViewportState& viewport);
void drawDiagnostics(ViewportState& viewport);
void selectCard(ViewportState& viewport, const core::CardDefinition& card);
void saveEditor(ViewportState& viewport);
void selectDeck(ViewportState& viewport, const core::Deck& deck);
void saveDeck(ViewportState& viewport);
void selectTemplate(ViewportState& viewport, const api::TemplateView& view);
void saveTemplate(ViewportState& viewport);
void discardTemplate(ViewportState& viewport);

void drawProjectPanel(ViewportState& viewport);
void drawEditorPanel(ViewportState& viewport);
void drawDeckPanel(ViewportState& viewport);
void drawDistributionBars(const std::map<std::string, std::uint64_t>& counts, std::uint64_t total);

void drawHomePanel(ViewportState& viewport);
ImTextureID textureId(const AssetTexture& texture);
void drawAssetCatalog(ViewportState& viewport, AssetTextureCache& textures);
void drawAssetImportForm(ViewportState& viewport);
void drawAssetInspector(ViewportState& viewport, AssetTextureCache& textures);
bool colorEdit(const char* label, std::string& text);
void drawAssetPicker(const char* label, const ViewportState& viewport, api::AssetKind kind,
                     std::string& value, bool allowNone);
void drawCardOverrideEditor(ViewportState& viewport, CardEditor& editor,
                            const api::TemplateView& templateView);
void drawComposedCard(ViewportState& viewport, const api::CardTemplate& cardTemplate,
                      const core::CardDefinition& card, AssetTextureCache& textures,
                      AssetFontCache& fonts, float maxWidth, float maxHeight, const char* id);
void drawTemplateCatalog(ViewportState& viewport);
void drawTemplateEditorPanel(ViewportState& viewport, AssetTextureCache& textures,
                             AssetFontCache& fonts);
void drawAssetsPanel(ViewportState& viewport, AssetTextureCache& textures);

void drawAiOpsPanel(ViewportState& viewport);
void drawCodePanel(ViewportState& viewport);
std::string formatActionOutcome(const LogEntry& entry);
void drawConsolePanel(ViewportState& viewport);
void drawBalancePanel(ViewportState& viewport);
void drawReplayPanel(ViewportState& viewport);
void drawInspectorPanel(ViewportState& viewport);
void drawPreviewPanel(ViewportState& viewport, AssetTextureCache& textures, AssetFontCache& fonts);
void drawDuelPanel(ViewportState& viewport, PlayView* playView);

}  // namespace voyabon::gui

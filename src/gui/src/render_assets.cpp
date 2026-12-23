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

}  // namespace voyabon::gui

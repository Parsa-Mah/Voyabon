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

bool drawCardPlan(const CardRenderPlan& plan, AssetTextureCache& textures, AssetFontCache& fonts,
                  float maxWidth, float maxHeight, const char* id, bool interactive = false,
                  bool dimmed = false);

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
                        draw->AddImage(textureId(*texture), ImVec2(destX[column], destY[row]),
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

}  // namespace voyabon::gui

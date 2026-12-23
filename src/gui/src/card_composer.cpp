// voyabon-gui - headless card visual composer implementation (EV-63).
#include "voyabon/gui/card_composer.hpp"

#include <algorithm>
#include <limits>
#include <string>

namespace voyabon::gui {
namespace {

std::int64_t integerField(const nlohmann::json& payload, const char* key,
                          std::int64_t fallback = 0) {
    auto it = payload.find(key);
    if (it == payload.end() || !it->is_number_integer()) return fallback;
    return it->get<std::int64_t>();
}

std::string stringField(const nlohmann::json& payload, const char* key,
                        const std::string& fallback) {
    auto it = payload.find(key);
    if (it == payload.end() || !it->is_string()) return fallback;
    return it->get<std::string>();
}

std::string immediateEffectText(const std::string& type, const nlohmann::json& payload) {
    const auto amount = integerField(payload, "amount");
    const std::string fallbackTarget =
        (type == "damage" || type == "discard") ? "enemy"
        : (type == "destroy" || type == "exile") ? "enemy_entity"
                                                  : "self";
    const std::string target = stringField(payload, "target", fallbackTarget);
    if (type == "draw") {
        return "draw " + std::to_string(amount) + (target == "self" ? "" : " -> " + target);
    }
    if (type == "discard") {
        const std::string shownDefault = target == "enemy" ? "" : " -> " + target;
        return "discard " + std::to_string(amount) + shownDefault;
    }
    if (type == "destroy" || type == "exile") {
        return type + " -> " + target;
    }
    if (type == "damage" || type == "heal") {
        return std::to_string(amount) + " " + type + " -> " + target;
    }
    return type;
}

std::string effectLine(const core::EffectRecord& effect) {
    if (effect.type == "trigger") {
        const std::string when = stringField(effect.payload, "when", "event");
        const std::string subject = stringField(effect.payload, "subject", "self");
        std::string summary = "trigger " + when;
        if (subject != "self") summary += " (" + subject + ")";
        std::string nestedText;
        auto effectsIt = effect.payload.find("effects");
        if (effectsIt != effect.payload.end() && effectsIt->is_array()) {
            for (const auto& nested : *effectsIt) {
                if (!nested.is_object()) continue;
                const auto typeIt = nested.find("type");
                if (typeIt == nested.end() || !typeIt->is_string()) continue;
                const auto payloadIt = nested.find("payload");
                const std::string item = immediateEffectText(
                    typeIt->get<std::string>(),
                    payloadIt != nested.end() && payloadIt->is_object() ? *payloadIt
                                                                         : nlohmann::json{});
                if (!nestedText.empty()) nestedText += " + ";
                nestedText += item;
            }
        }
        if (!nestedText.empty()) summary += ": " + nestedText;
        return summary;
    }
    if (effect.type == "continuous") {
        const std::string stat = stringField(effect.payload, "stat", "stat");
        const std::string scope = stringField(effect.payload, "target", "any");
        const auto amount = integerField(effect.payload, "amount");
        const std::string sign = amount >= 0 ? "+" : "";
        return "continuous " + stat + " " + sign + std::to_string(amount) + " -> " + scope;
    }
    if (effect.type == "condition") {
        const std::string check = stringField(effect.payload, "check", "condition");
        const bool needsValue = check == "self_hp_at_most" || check == "enemy_hp_at_most" ||
                                check == "self_hand_at_least" ||
                                check == "enemy_hand_at_least";
        std::string summary = "if " + check;
        if (needsValue) summary += " " + std::to_string(integerField(effect.payload, "value", 0));
        std::string nestedText;
        auto effectsIt = effect.payload.find("effects");
        if (effectsIt != effect.payload.end() && effectsIt->is_array()) {
            for (const auto& nested : *effectsIt) {
                if (!nested.is_object()) continue;
                const auto typeIt = nested.find("type");
                if (typeIt == nested.end() || !typeIt->is_string()) continue;
                const auto payloadIt = nested.find("payload");
                const std::string item = immediateEffectText(
                    typeIt->get<std::string>(),
                    payloadIt != nested.end() && payloadIt->is_object() ? *payloadIt
                                                                         : nlohmann::json{});
                if (!nestedText.empty()) nestedText += " + ";
                nestedText += item;
            }
        }
        if (!nestedText.empty()) summary += ": " + nestedText;
        return summary;
    }
    if (effect.type == "keyword") {
        const std::string name = stringField(effect.payload, "name", "keyword");
        if (name == "ward") {
            return "ward " + std::to_string(integerField(effect.payload, "amount", 0));
        }
        return name;
    }
    return immediateEffectText(effect.type, effect.payload);
}

std::string replaceTokens(std::string text, const core::CardDefinition& card,
                          const api::CardTemplate& cardTemplate) {
    const auto replaceAll = [&](const std::string& token, const std::string& value) {
        std::size_t position = 0;
        while ((position = text.find(token, position)) != std::string::npos) {
            text.replace(position, token.size(), value);
            position += value.size();
        }
    };
    replaceAll("{name}", card.name);
    replaceAll("{id}", card.id);
    replaceAll("{cost}", std::to_string(card.cost));
    replaceAll("{template}", cardTemplate.name);
    return text;
}

const nlohmann::json* layerOverride(const core::CardVisual& visual, const std::string& layerId,
                                    const std::string& kind) {
    if (!visual.overrides.is_object()) return nullptr;
    auto it = visual.overrides.find(layerId);
    if (it != visual.overrides.end() && it->is_object()) return &*it;
    it = visual.overrides.find(kind);
    if (it != visual.overrides.end() && it->is_object()) return &*it;
    return nullptr;
}

std::string overrideString(const nlohmann::json* overrides, const char* key,
                           const std::string& fallback) {
    if (overrides == nullptr) return fallback;
    auto it = overrides->find(key);
    if (it == overrides->end() || !it->is_string()) return fallback;
    return it->get<std::string>();
}

int overrideInt(const nlohmann::json* overrides, const char* key, int fallback) {
    if (overrides == nullptr) return fallback;
    auto it = overrides->find(key);
    if (it == overrides->end() || !it->is_number_integer()) return fallback;
    const auto value = it->get<std::int64_t>();
    if (value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max()) {
        return fallback;
    }
    return static_cast<int>(value);
}

}  // namespace

Rgba parseColor(const std::string& color, Rgba fallback) {
    if (color.size() != 7 && color.size() != 9) return fallback;
    if (color.front() != '#') return fallback;
    const auto hexValue = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    Rgba value;
    const auto readByte = [&](std::size_t offset, std::uint8_t& target) {
        const int high = hexValue(color[offset]);
        const int low = hexValue(color[offset + 1]);
        if (high < 0 || low < 0) return false;
        target = static_cast<std::uint8_t>(high * 16 + low);
        return true;
    };
    if (!readByte(1, value.r) || !readByte(3, value.g) || !readByte(5, value.b)) return fallback;
    if (color.size() == 9 && !readByte(7, value.a)) return fallback;
    return value;
}

std::vector<std::string> effectLines(const core::CardDefinition& card) {
    std::vector<std::string> lines;
    lines.reserve(card.effects.size() + 2);
    if (card.kind != "spell") {
        lines.push_back("- " + card.kind + " hp " + std::to_string(card.health));
    }
    if (card.timing != "sorcery") lines.push_back("- " + card.timing);
    if (card.alternativeCost.is_object() && !card.alternativeCost.empty()) {
        const std::string costType = stringField(card.alternativeCost, "type", "cost");
        const auto amount = integerField(card.alternativeCost, "amount");
        lines.push_back("- alt cost: " + costType + " " + std::to_string(amount));
    }
    for (const auto& effect : card.effects)
        lines.push_back("- " + effectLine(effect));
    return lines;
}

CardRenderPlan composeCard(const api::CardTemplate& cardTemplate, const core::CardDefinition& card,
                           const AssetPathResolver& resolveAsset) {
    CardRenderPlan plan;
    plan.width = cardTemplate.canvasWidth;
    plan.height = cardTemplate.canvasHeight;
    plan.background = parseColor(cardTemplate.background, Rgba{30, 36, 48, 255});

    for (const auto& layer : cardTemplate.layers) {
        const std::string kindName = api::templateLayerKindName(layer.kind);
        const nlohmann::json* overrides = layerOverride(card.visual, layer.id, kindName);

        const api::TemplateRect rect =
            api::resolveLayerRect(layer, cardTemplate.canvasWidth, cardTemplate.canvasHeight);
        CardPrimitive primitive;
        primitive.x = rect.x;
        primitive.y = rect.y;
        primitive.width = rect.width;
        primitive.height = rect.height;
        primitive.color = parseColor(overrideString(overrides, "color", layer.color));
        const std::string background = overrideString(overrides, "background", layer.background);
        if (!background.empty()) {
            primitive.background = parseColor(background);
            primitive.hasBackground = true;
        }
        primitive.cornerRadius =
            std::max(0, overrideInt(overrides, "corner_radius", layer.cornerRadius));
        primitive.fontSize = std::max(1, overrideInt(overrides, "font_size", layer.fontSize));
        primitive.align = overrideString(overrides, "align", layer.align);
        primitive.maxLines = std::max(1, overrideInt(overrides, "max_lines", layer.maxLines));
        primitive.lineSpacing = layer.lineSpacing;
        primitive.nineSlice = layer.nineSlice;
        primitive.fit = overrideString(overrides, "fit", layer.fit);

        switch (layer.kind) {
            case api::TemplateLayerKind::Art: {
                primitive.kind = CardPrimitiveKind::Image;
                primitive.assetId = overrideString(overrides, "asset", card.visual.artAssetId);
                if (primitive.assetId.empty()) {
                    plan.diagnostics.push_back("missing-art: card '" + card.id +
                                               "' has no art asset");
                    break;
                }
                primitive.assetPath = resolveAsset(primitive.assetId);
                if (primitive.assetPath.empty()) {
                    plan.diagnostics.push_back("missing-art: asset '" + primitive.assetId +
                                               "' not found");
                }
                break;
            }
            case api::TemplateLayerKind::Frame:
            case api::TemplateLayerKind::Image: {
                primitive.kind = CardPrimitiveKind::Image;
                primitive.assetId = overrideString(overrides, "asset", layer.assetId);
                primitive.assetPath = resolveAsset(primitive.assetId);
                if (primitive.assetId.empty() || primitive.assetPath.empty()) {
                    plan.diagnostics.push_back("missing-image: layer '" + layer.id + "' asset '" +
                                               primitive.assetId + "' not found");
                }
                break;
            }
            case api::TemplateLayerKind::Title: {
                primitive.kind = CardPrimitiveKind::Text;
                primitive.text = overrideString(overrides, "text", card.name);
                break;
            }
            case api::TemplateLayerKind::Cost: {
                primitive.kind = CardPrimitiveKind::Text;
                primitive.text = std::to_string(card.cost);
                primitive.align = overrideString(overrides, "align", "center");
                break;
            }
            case api::TemplateLayerKind::Effects: {
                primitive.kind = CardPrimitiveKind::Text;
                bool hasTextOverride = false;
                if (overrides != nullptr) {
                    const auto text = overrides->find("text");
                    if (text != overrides->end() && text->is_string()) {
                        primitive.text = text->get<std::string>();
                        hasTextOverride = true;
                    }
                }
                if (hasTextOverride) break;
                const auto lines = effectLines(card);
                if (lines.empty()) {
                    primitive.text = "no effects";
                } else {
                    for (std::size_t i = 0; i < lines.size(); ++i) {
                        if (i > 0) primitive.text += "\n";
                        primitive.text += lines[i];
                    }
                    if (static_cast<int>(lines.size()) > primitive.maxLines) {
                        plan.diagnostics.push_back("text-overflow: effects layer '" + layer.id +
                                                   "' has " + std::to_string(lines.size()) +
                                                   " lines, max " +
                                                   std::to_string(primitive.maxLines));
                    }
                }
                break;
            }
            case api::TemplateLayerKind::Footer: {
                primitive.kind = CardPrimitiveKind::Text;
                primitive.text = replaceTokens(overrideString(overrides, "text", layer.text), card,
                                               cardTemplate);
                break;
            }
        }

        const std::string fontAssetId = overrideString(overrides, "font", layer.fontAssetId);
        if (primitive.kind == CardPrimitiveKind::Text && !fontAssetId.empty()) {
            primitive.fontAssetId = fontAssetId;
            primitive.fontAssetPath = resolveAsset(fontAssetId);
            if (primitive.fontAssetPath.empty()) {
                plan.diagnostics.push_back("missing-font: asset '" + fontAssetId + "' not found");
            }
        }
        plan.primitives.push_back(std::move(primitive));
    }
    return plan;
}

}  // namespace voyabon::gui

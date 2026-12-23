// voyabon-gui - draw-list CardView implementation (Phase 4a, EV-48).
//
// No external assets: the card is a rounded rectangle, a cost badge, the card
// name, and one colored line per effect with its target. The widget reports a
// click; render.cpp applies it through the viewport boundary.
#include "card_view.hpp"

#include <cstdint>
#include <string>

#include <imgui.h>

namespace voyabon::gui {
namespace {

constexpr float kCardWidthEm = 9.0f;
constexpr float kCardHeightEm = 11.5f;

ImU32 color(const ImVec4& value, float alpha = 1.0f) {
    ImVec4 adjusted = value;
    adjusted.w *= alpha;
    return ImGui::GetColorU32(adjusted);
}

ImVec4 effectColor(const core::EffectRecord& effect) {
    if (effect.type == "damage") return ImVec4(0.95f, 0.48f, 0.42f, 1.0f);
    if (effect.type == "heal") return ImVec4(0.42f, 0.85f, 0.55f, 1.0f);
    if (effect.type == "draw") return ImVec4(0.45f, 0.72f, 0.98f, 1.0f);
    if (effect.type == "destroy") return ImVec4(0.98f, 0.36f, 0.34f, 1.0f);
    if (effect.type == "exile") return ImVec4(0.75f, 0.50f, 0.95f, 1.0f);
    if (effect.type == "discard") return ImVec4(0.92f, 0.62f, 0.35f, 1.0f);
    if (effect.type == "trigger") return ImVec4(0.86f, 0.72f, 0.98f, 1.0f);
    if (effect.type == "continuous") return ImVec4(0.95f, 0.82f, 0.45f, 1.0f);
    if (effect.type == "condition") return ImVec4(0.55f, 0.88f, 0.82f, 1.0f);
    if (effect.type == "keyword") return ImVec4(0.98f, 0.86f, 0.55f, 1.0f);
    return ImVec4(0.70f, 0.72f, 0.78f, 1.0f);
}

ImVec4 dominantEffectColor(const core::CardDefinition& card) {
    for (const auto& effect : card.effects) {
        if (effect.type == "damage" || effect.type == "heal" || effect.type == "draw" ||
            effect.type == "destroy" || effect.type == "exile" || effect.type == "discard" ||
            effect.type == "trigger" || effect.type == "continuous" ||
            effect.type == "condition" || effect.type == "keyword") {
            return effectColor(effect);
        }
    }
    return ImVec4(0.50f, 0.56f, 0.66f, 1.0f);
}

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

const char* statusText(bool playable, bool isCurrentPlayer) {
    if (playable) return "click to play";
    if (!isCurrentPlayer) return "waiting for turn";
    return "not enough mana";
}

ImVec4 statusColor(bool playable, bool isCurrentPlayer) {
    if (playable) return ImVec4(0.55f, 0.88f, 0.65f, 1.0f);
    if (!isCurrentPlayer) return ImVec4(0.58f, 0.62f, 0.70f, 1.0f);
    return ImVec4(0.95f, 0.74f, 0.36f, 1.0f);
}

}  // namespace

CardViewMetrics cardViewMetrics() {
    const float font = ImGui::GetFontSize();
    return CardViewMetrics{font * kCardWidthEm, font * kCardHeightEm};
}

static bool drawCardImpl(const core::CardDefinition& card, const core::CardInstance& instance,
                         bool isCurrentPlayer, bool affordable, bool preview) {
    const CardViewMetrics metrics = cardViewMetrics();
    const float font = ImGui::GetFontSize();
    const float pad = font * 0.60f;
    const float headerHeight = font * 2.85f;
    const float costRadius = font * 0.90f;
    const float rounding = font * 0.50f;
    const ImVec2 size(metrics.width, metrics.height);
    const bool playable = !preview && isCurrentPlayer && affordable;
    const float alpha = (preview || playable) ? 1.0f : 0.62f;

    ImGui::PushID(static_cast<int>(instance.instanceId));
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 end(origin.x + size.x, origin.y + size.y);
    ImGui::InvisibleButton("card", size);
    const bool hovered = ImGui::IsItemHovered();
    const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
    if (hovered && playable) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(ImVec2(origin.x - 2.0f, origin.y - 2.0f), ImVec2(end.x + 2.0f, end.y + 2.0f),
                       true);

    const ImU32 background = color(
        playable ? ImVec4(0.14f, 0.18f, 0.24f, 1.0f) : ImVec4(0.10f, 0.11f, 0.14f, 1.0f), alpha);
    const ImU32 border = color(
        playable ? ImVec4(0.42f, 0.62f, 0.95f, 1.0f) : ImVec4(0.28f, 0.30f, 0.36f, 1.0f), alpha);
    const ImU32 text = color(ImVec4(0.92f, 0.94f, 0.97f, 1.0f), alpha);
    const ImU32 dim = color(ImVec4(0.60f, 0.64f, 0.72f, 1.0f), alpha);
    const ImU32 accent = color(dominantEffectColor(card), alpha);
    const ImU32 bodyBand = color(ImVec4(0.07f, 0.08f, 0.10f, 1.0f), alpha);

    draw->AddRectFilled(origin, end, background, rounding);
    draw->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + font * 0.30f), accent,
                        rounding, ImDrawFlags_RoundCornersTop);
    draw->AddRectFilled(ImVec2(origin.x, origin.y + size.y - font * 1.75f), end, bodyBand, rounding,
                        ImDrawFlags_RoundCornersBottom);
    draw->AddRect(origin, end, border, rounding, 0, hovered && playable ? 2.5f : 1.5f);

    // Name, wrapped so it never runs under the cost badge.
    const float nameWidth = size.x - pad * 2.0f - costRadius * 2.0f - pad;
    const ImVec2 namePos(origin.x + pad, origin.y + pad);
    draw->AddText(ImGui::GetFont(), font, namePos, text, card.name.c_str(), nullptr, nameWidth);

    // Cost badge.
    const ImVec2 costCenter(origin.x + size.x - pad - costRadius, origin.y + pad + costRadius);
    const ImVec4 costColor =
        affordable ? ImVec4(0.28f, 0.52f, 0.92f, 1.0f) : ImVec4(0.64f, 0.34f, 0.30f, 1.0f);
    draw->AddCircleFilled(costCenter, costRadius, color(costColor, alpha));
    draw->AddCircle(costCenter, costRadius, border, 0, 1.0f);
    const std::string cost = std::to_string(card.cost);
    const ImVec2 costSize = ImGui::CalcTextSize(cost.c_str());
    draw->AddText(ImVec2(costCenter.x - costSize.x * 0.5f, costCenter.y - costSize.y * 0.5f), text,
                  cost.c_str());

    const float bodyTop = origin.y + headerHeight;
    draw->AddLine(ImVec2(origin.x + pad, bodyTop), ImVec2(origin.x + size.x - pad, bodyTop), border,
                  1.0f);

    // Effect lines (including an explicit timing line when non-default). Stop
    // before the footer and summarize any overflow.
    const float wrapWidth = size.x - pad * 2.0f;
    const float bodyBottom = origin.y + size.y - font * 1.95f;
    float y = bodyTop + pad * 0.65f;
    std::vector<std::string> headers;
    if (card.kind != "spell") {
        headers.push_back("- " + card.kind + " hp " + std::to_string(card.health));
    }
    if (card.timing != "sorcery") headers.push_back("- " + card.timing);
    if (card.alternativeCost.is_object() && !card.alternativeCost.empty()) {
        headers.push_back("- alt cost: " + stringField(card.alternativeCost, "type", "cost") + " " +
                          std::to_string(integerField(card.alternativeCost, "amount")));
    }
    const std::size_t totalLines = card.effects.size() + headers.size();
    std::size_t drawn = 0;
    for (; drawn < totalLines; ++drawn) {
        bool header = false;
        std::string line;
        if (drawn < headers.size()) {
            line = headers[drawn];
            header = true;
        } else {
            const core::EffectRecord* effect = &card.effects[drawn - headers.size()];
            line = "- " + effectLine(*effect);
        }
        const ImVec2 lineSize = ImGui::CalcTextSize(line.c_str(), nullptr, false, wrapWidth);
        if (y + lineSize.y > bodyBottom) break;
        const ImU32 lineColor =
            header ? accent
                   : color(effectColor(card.effects[drawn - headers.size()]), alpha);
        draw->AddText(ImGui::GetFont(), font, ImVec2(origin.x + pad, y), lineColor, line.c_str(),
                      nullptr, wrapWidth);
        y += lineSize.y + font * 0.10f;
    }
    if (totalLines == 0) {
        draw->AddText(ImVec2(origin.x + pad, y), dim, "no effects");
    } else if (drawn < totalLines) {
        const std::string more = "+" + std::to_string(totalLines - drawn) + " more";
        draw->AddText(ImVec2(origin.x + pad, y), dim, more.c_str());
    }

    // Footer status (hand cards only; previews stay neutral).
    const char* status = preview ? "" : statusText(playable, isCurrentPlayer);
    if (!preview) {
        draw->AddText(ImGui::GetFont(), font * 0.85f,
                      ImVec2(origin.x + pad, origin.y + size.y - font * 1.30f),
                      color(statusColor(playable, isCurrentPlayer), alpha), status);
    }

    // Hover: brighten the border and expose the full effect list.
    if (hovered && playable) {
        draw->AddRect(origin, end, color(ImVec4(0.66f, 0.82f, 1.0f, 1.0f)), rounding, 0, 2.5f);
    }
    draw->PopClipRect();

    if (hovered) {
        ImGui::BeginTooltip();
        ImGui::Text("%s  (cost %d)", card.name.c_str(), card.cost);
        ImGui::TextDisabled("%s", card.id.c_str());
        if (card.kind != "spell") {
            ImGui::TextColored(ImVec4(0.86f, 0.72f, 0.98f, 1.0f), "%s: health %d",
                               card.kind.c_str(), card.health);
        }
        if (card.timing != "sorcery") {
            ImGui::TextColored(ImVec4(0.86f, 0.72f, 0.98f, 1.0f), "timing: %s",
                               card.timing.c_str());
        }
        if (card.alternativeCost.is_object() && !card.alternativeCost.empty()) {
            ImGui::TextColored(ImVec4(0.86f, 0.72f, 0.98f, 1.0f), "alt cost: %s %lld",
                               stringField(card.alternativeCost, "type", "cost").c_str(),
                               static_cast<long long>(integerField(card.alternativeCost, "amount")));
        }
        ImGui::Separator();
        if (card.effects.empty()) {
            ImGui::TextDisabled("no effects");
        } else {
            for (const auto& effect : card.effects) {
                ImGui::TextColored(effectColor(effect), "%s", effectLine(effect).c_str());
            }
        }
        if (!preview) {
            ImGui::Separator();
            ImGui::TextColored(statusColor(playable, isCurrentPlayer), "%s", status);
        }
        ImGui::EndTooltip();
    }

    ImGui::PopID();
    return !preview && clicked && playable;
}

bool drawCardView(const core::CardDefinition& card, const core::CardInstance& instance,
                  bool isCurrentPlayer, bool affordable) {
    return drawCardImpl(card, instance, isCurrentPlayer, affordable, false);
}

void drawCardPreview(const core::CardDefinition& card) {
    drawCardImpl(card, core::CardInstance{0, card.id}, false, false, true);
}

}  // namespace voyabon::gui

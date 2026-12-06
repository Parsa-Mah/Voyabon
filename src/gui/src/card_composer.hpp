// voyabon-gui - headless card visual composer (EV-63).
//
// Turns a template + gameplay card + asset resolver into an ordered display
// plan. Rendering code draws the plan; tests can assert layout and diagnostics
// without ImGui, SDL, or a display.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "voyabon/api.hpp"
#include "voyabon/card_template.hpp"
#include "voyabon/types.hpp"

namespace voyabon::gui {

struct Rgba {
    std::uint8_t r = 255;
    std::uint8_t g = 255;
    std::uint8_t b = 255;
    std::uint8_t a = 255;
};

Rgba parseColor(const std::string& color, Rgba fallback = Rgba{});

enum class CardPrimitiveKind { Rect, Text, Image };

struct CardPrimitive {
    CardPrimitiveKind kind = CardPrimitiveKind::Rect;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    Rgba color{};
    Rgba background{};
    bool hasBackground = false;
    std::string text;
    std::string fontAssetId;
    std::string fontAssetPath;
    std::string assetId;
    std::string assetPath;
    int fontSize = 16;
    std::string align = "left";
    int cornerRadius = 0;
    int maxLines = 1;
    int lineSpacing = 0;
    api::TemplateNineSlice nineSlice;
    std::string fit = "cover";
};

struct CardRenderPlan {
    int width = 0;
    int height = 0;
    Rgba background{};
    std::vector<CardPrimitive> primitives;
    std::vector<std::string> diagnostics;

    bool ok() const { return diagnostics.empty(); }
};

using AssetPathResolver = std::function<std::string(const std::string& assetId)>;

/// Compose one card. `resolveAsset` returns a filesystem path for an asset id,
/// or an empty string when missing. Diagnostics are human-readable and stable.
CardRenderPlan composeCard(const api::CardTemplate& cardTemplate, const core::CardDefinition& card,
                           const AssetPathResolver& resolveAsset);

/// One display line per effect, matching the draw-list CardView format.
std::vector<std::string> effectLines(const core::CardDefinition& card);

}  // namespace voyabon::gui

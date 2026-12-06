// voyabon-api - card visual template model (post-v1.0 Phase 3, EV-63).
//
// A template is a deterministic, plain-JSON layout document under templates/.
// It describes a fixed canvas and ordered layers. Gameplay card data stays in
// cards/; a card references a template and an art asset by stable id.
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/error_record.hpp"

namespace voyabon::api {

inline constexpr std::uint32_t kCardTemplateFormatVersion = 1;
inline constexpr std::size_t kMaxTemplateLayers = 64;

struct TemplateRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    nlohmann::json toJSON() const;
    static std::expected<TemplateRect, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

struct TemplateNineSlice {
    int left = 0;
    int right = 0;
    int top = 0;
    int bottom = 0;

    bool empty() const;
    nlohmann::json toJSON() const;
    static std::expected<TemplateNineSlice, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

enum class TemplateLayerKind { Art, Frame, Image, Title, Cost, Effects, Footer };

const char* templateLayerKindName(TemplateLayerKind kind);
std::optional<TemplateLayerKind> templateLayerKindFromString(const std::string& text);

struct TemplateLayer {
    std::string id;
    TemplateLayerKind kind = TemplateLayerKind::Image;
    TemplateRect rect;                // top-left by default; anchor reinterprets x/y
    std::string anchor = "top-left";  // top-left|top|top-right|left|center|...|bottom-right
    std::string color = "#f0f0f0";    // text/fill/border color, #RRGGBB or #RRGGBBAA
    std::string background;           // optional fill behind text/cost
    std::string fontAssetId;          // optional font asset id
    int fontSize = 16;
    std::string align = "left";  // left | center | right
    std::string text;            // static text for footer/image labels
    std::string assetId;         // image/frame asset id; card art for Art
    TemplateNineSlice nineSlice;
    int cornerRadius = 0;
    int maxLines = 8;
    int lineSpacing = 4;
    std::string fit = "cover";  // cover | contain (Art layer)

    nlohmann::json toJSON() const;
    static std::expected<TemplateLayer, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// Anchor names: top-left, top, top-right, left, center, right, bottom-left,
/// bottom, bottom-right. The anchor reinterprets layer.rect.x/y as the anchor
/// point on the canvas (e.g. bottom-right places the layer's bottom-right corner
/// at rect.x/rect.y).
bool isValidTemplateAnchor(const std::string& anchor);
TemplateRect resolveLayerRect(const TemplateLayer& layer, int canvasWidth, int canvasHeight);

struct CardTemplate {
    std::uint32_t formatVersion = kCardTemplateFormatVersion;
    std::string id;
    std::string name;
    int canvasWidth = 400;
    int canvasHeight = 560;
    std::string background = "#1e2430";
    std::vector<TemplateLayer> layers;

    nlohmann::json toJSON() const;
    static std::expected<CardTemplate, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// A template plus its file/version metadata.
struct TemplateView {
    CardTemplate cardTemplate;
    std::string etag;  // content hash of canonical template JSON
    std::filesystem::path file;

    nlohmann::json toJSON() const;
};

}  // namespace voyabon::api

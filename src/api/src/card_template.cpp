// voyabon-api - card visual template model implementation (EV-63).
#include "voyabon/card_template.hpp"

#include <algorithm>
#include <cctype>
#include <set>

namespace voyabon::api {
namespace {

constexpr int kMinCanvas = 64;
constexpr int kMaxCanvas = 4096;
constexpr int kMaxTextLength = 512;
constexpr int kMaxFontSize = 256;
constexpr int kMaxCornerRadius = 512;

bool isSafeTemplateId(const std::string& id) {
    if (id.empty() || id.size() > 64 || id == "." || id == "..") return false;
    for (const char c : id) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
              c == '.')) {
            return false;
        }
    }
    return true;
}

bool isHexColor(const std::string& color) {
    if (color.size() != 7 && color.size() != 9) return false;
    if (color.front() != '#') return false;
    for (std::size_t i = 1; i < color.size(); ++i) {
        const char c = color[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
            return false;
        }
    }
    return true;
}

std::expected<int, core::ErrorRecord> readInt(const nlohmann::json& json, const char* key,
                                              const std::string& field, int minimum, int maximum,
                                              int fallback, bool required) {
    auto it = json.find(key);
    if (it == json.end()) {
        if (required) {
            return std::unexpected(core::ErrorRecord("missing-required-field",
                                                     "template requires integer '" + field + "'",
                                                     nlohmann::json{{"field", field}}));
        }
        return fallback;
    }
    if (!it->is_number_integer()) {
        return std::unexpected(core::ErrorRecord("invalid-type",
                                                 "template '" + field + "' must be an integer",
                                                 nlohmann::json{{"field", field}}));
    }
    const std::int64_t value = it->get<std::int64_t>();
    if (value < minimum || value > maximum) {
        return std::unexpected(core::ErrorRecord(
            "out-of-range",
            "template '" + field + "' must be in [" + std::to_string(minimum) + ", " +
                std::to_string(maximum) + "]",
            nlohmann::json{{"field", field}, {"minimum", minimum}, {"maximum", maximum}}));
    }
    return static_cast<int>(value);
}

std::expected<std::string, core::ErrorRecord> readString(const nlohmann::json& json,
                                                         const char* key, const std::string& field,
                                                         std::string fallback, bool required,
                                                         std::size_t maximum) {
    auto it = json.find(key);
    if (it == json.end()) {
        if (required) {
            return std::unexpected(core::ErrorRecord("missing-required-field",
                                                     "template requires string '" + field + "'",
                                                     nlohmann::json{{"field", field}}));
        }
        return fallback;
    }
    if (!it->is_string()) {
        return std::unexpected(core::ErrorRecord("invalid-type",
                                                 "template '" + field + "' must be a string",
                                                 nlohmann::json{{"field", field}}));
    }
    std::string value = it->get<std::string>();
    if (value.size() > maximum) {
        return std::unexpected(
            core::ErrorRecord("out-of-range", "template '" + field + "' is too long",
                              nlohmann::json{{"field", field}, {"maximum", maximum}}));
    }
    return value;
}

}  // namespace

nlohmann::json TemplateRect::toJSON() const {
    return nlohmann::json{{"height", height}, {"width", width}, {"x", x}, {"y", y}};
}

std::expected<TemplateRect, core::ErrorRecord> TemplateRect::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(core::ErrorRecord("invalid-type", "template rect must be an object",
                                                 nlohmann::json{{"field", "rect"}}));
    }
    auto x = readInt(json, "x", "rect.x", 0, 4096, 0, true);
    if (!x.has_value()) return std::unexpected(x.error());
    auto y = readInt(json, "y", "rect.y", 0, 4096, 0, true);
    if (!y.has_value()) return std::unexpected(y.error());
    auto width = readInt(json, "width", "rect.width", 1, 4096, 1, true);
    if (!width.has_value()) return std::unexpected(width.error());
    auto height = readInt(json, "height", "rect.height", 1, 4096, 1, true);
    if (!height.has_value()) return std::unexpected(height.error());

    TemplateRect rect;
    rect.x = *x;
    rect.y = *y;
    rect.width = *width;
    rect.height = *height;
    return rect;
}

bool TemplateNineSlice::empty() const {
    return left == 0 && right == 0 && top == 0 && bottom == 0;
}

nlohmann::json TemplateNineSlice::toJSON() const {
    return nlohmann::json{{"bottom", bottom}, {"left", left}, {"right", right}, {"top", top}};
}

std::expected<TemplateNineSlice, core::ErrorRecord>
TemplateNineSlice::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(core::ErrorRecord("invalid-type",
                                                 "template nine_slice must be an object",
                                                 nlohmann::json{{"field", "nine_slice"}}));
    }
    TemplateNineSlice slice;
    auto left = readInt(json, "left", "nine_slice.left", 0, 4096, 0, false);
    if (!left.has_value()) return std::unexpected(left.error());
    auto right = readInt(json, "right", "nine_slice.right", 0, 4096, 0, false);
    if (!right.has_value()) return std::unexpected(right.error());
    auto top = readInt(json, "top", "nine_slice.top", 0, 4096, 0, false);
    if (!top.has_value()) return std::unexpected(top.error());
    auto bottom = readInt(json, "bottom", "nine_slice.bottom", 0, 4096, 0, false);
    if (!bottom.has_value()) return std::unexpected(bottom.error());
    slice.left = *left;
    slice.right = *right;
    slice.top = *top;
    slice.bottom = *bottom;
    return slice;
}

const char* templateLayerKindName(TemplateLayerKind kind) {
    switch (kind) {
        case TemplateLayerKind::Art:
            return "art";
        case TemplateLayerKind::Frame:
            return "frame";
        case TemplateLayerKind::Image:
            return "image";
        case TemplateLayerKind::Title:
            return "title";
        case TemplateLayerKind::Cost:
            return "cost";
        case TemplateLayerKind::Effects:
            return "effects";
        case TemplateLayerKind::Footer:
            return "footer";
    }
    return "image";
}

std::optional<TemplateLayerKind> templateLayerKindFromString(const std::string& text) {
    if (text == "art") return TemplateLayerKind::Art;
    if (text == "frame") return TemplateLayerKind::Frame;
    if (text == "image") return TemplateLayerKind::Image;
    if (text == "title") return TemplateLayerKind::Title;
    if (text == "cost") return TemplateLayerKind::Cost;
    if (text == "effects") return TemplateLayerKind::Effects;
    if (text == "footer") return TemplateLayerKind::Footer;
    return std::nullopt;
}

bool isValidTemplateAnchor(const std::string& anchor) {
    static const char* const kAnchors[] = {"top-left",    "top",    "top-right",
                                           "left",        "center", "right",
                                           "bottom-left", "bottom", "bottom-right"};
    for (const char* candidate : kAnchors) {
        if (anchor == candidate) return true;
    }
    return false;
}

TemplateRect resolveLayerRect(const TemplateLayer& layer, int canvasWidth, int canvasHeight) {
    (void)canvasWidth;
    (void)canvasHeight;
    TemplateRect resolved = layer.rect;
    const std::string& anchor = layer.anchor;
    if (anchor.find("right") != std::string::npos) {
        resolved.x = layer.rect.x - layer.rect.width;
    } else if (anchor == "top" || anchor == "center" || anchor == "bottom") {
        resolved.x = layer.rect.x - layer.rect.width / 2;
    }
    if (anchor.find("bottom") != std::string::npos) {
        resolved.y = layer.rect.y - layer.rect.height;
    } else if (anchor == "left" || anchor == "right" || anchor == "center") {
        resolved.y = layer.rect.y - layer.rect.height / 2;
    }
    return resolved;
}

nlohmann::json TemplateLayer::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["id"] = id;
    json["kind"] = templateLayerKindName(kind);
    json["rect"] = rect.toJSON();
    if (anchor != "top-left") json["anchor"] = anchor;

    if (kind == TemplateLayerKind::Frame || kind == TemplateLayerKind::Image) {
        json["asset"] = assetId;
        if (!nineSlice.empty()) json["nine_slice"] = nineSlice.toJSON();
        if (cornerRadius > 0) json["corner_radius"] = cornerRadius;
        return json;
    }

    json["color"] = color;
    if (kind == TemplateLayerKind::Art) {
        json["fit"] = fit;
        if (cornerRadius > 0) json["corner_radius"] = cornerRadius;
        return json;
    }

    json["font_size"] = fontSize;
    json["align"] = align;
    if (!fontAssetId.empty()) json["font"] = fontAssetId;
    if (!background.empty()) json["background"] = background;
    if (!text.empty()) json["text"] = text;
    if (cornerRadius > 0) json["corner_radius"] = cornerRadius;
    if (kind == TemplateLayerKind::Effects) {
        json["max_lines"] = maxLines;
        json["line_spacing"] = lineSpacing;
    }
    return json;
}

std::expected<TemplateLayer, core::ErrorRecord>
TemplateLayer::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(core::ErrorRecord("invalid-type", "template layer must be an object",
                                                 nlohmann::json{{"field", "layers"}}));
    }

    TemplateLayer layer;
    auto id = readString(json, "id", "layer.id", "", true, 64);
    if (!id.has_value()) return std::unexpected(id.error());
    if (!isSafeTemplateId(*id)) {
        return std::unexpected(core::ErrorRecord(
            "invalid-id",
            "layer id must be lowercase letters, digits, '-', '_', '.', max 64 characters",
            nlohmann::json{{"field", "layer.id"}, {"id", *id}}));
    }
    layer.id = *id;

    auto kindText = readString(json, "kind", "layer.kind", "", true, 32);
    if (!kindText.has_value()) return std::unexpected(kindText.error());
    auto kind = templateLayerKindFromString(*kindText);
    if (!kind.has_value()) {
        return std::unexpected(core::ErrorRecord(
            "invalid-type", "layer kind must be art, frame, image, title, cost, effects, or footer",
            nlohmann::json{{"field", "layer.kind"}, {"kind", *kindText}}));
    }
    layer.kind = *kind;

    auto rectIt = json.find("rect");
    if (rectIt == json.end()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "template layer requires object 'rect'",
                                                 nlohmann::json{{"field", "layer.rect"}}));
    }
    auto rect = TemplateRect::fromJSON(*rectIt);
    if (!rect.has_value()) return std::unexpected(rect.error());
    layer.rect = *rect;

    auto anchor = readString(json, "anchor", "layer.anchor", "top-left", false, 16);
    if (!anchor.has_value()) return std::unexpected(anchor.error());
    if (!isValidTemplateAnchor(*anchor)) {
        return std::unexpected(
            core::ErrorRecord("invalid-type", "layer anchor is not a supported anchor name",
                              nlohmann::json{{"field", "layer.anchor"}, {"anchor", *anchor}}));
    }
    layer.anchor = *anchor;

    auto color = readString(json, "color", "layer.color", "#f0f0f0", false, 9);
    if (!color.has_value()) return std::unexpected(color.error());
    if (!isHexColor(*color)) {
        return std::unexpected(
            core::ErrorRecord("invalid-color", "layer color must be #RRGGBB or #RRGGBBAA",
                              nlohmann::json{{"field", "layer.color"}, {"color", *color}}));
    }
    layer.color = *color;

    auto background = readString(json, "background", "layer.background", "", false, 9);
    if (!background.has_value()) return std::unexpected(background.error());
    if (!background->empty() && !isHexColor(*background)) {
        return std::unexpected(core::ErrorRecord(
            "invalid-color", "layer background must be #RRGGBB or #RRGGBBAA",
            nlohmann::json{{"field", "layer.background"}, {"background", *background}}));
    }
    layer.background = *background;

    auto font = readString(json, "font", "layer.font", "", false, 64);
    if (!font.has_value()) return std::unexpected(font.error());
    if (!font->empty() && !isSafeTemplateId(*font)) {
        return std::unexpected(
            core::ErrorRecord("invalid-id", "layer font must be a safe asset id",
                              nlohmann::json{{"field", "layer.font"}, {"font", *font}}));
    }
    layer.fontAssetId = *font;

    auto fontSize = readInt(json, "font_size", "layer.font_size", 1, kMaxFontSize, 16, false);
    if (!fontSize.has_value()) return std::unexpected(fontSize.error());
    layer.fontSize = *fontSize;

    auto align = readString(json, "align", "layer.align", "left", false, 16);
    if (!align.has_value()) return std::unexpected(align.error());
    if (*align != "left" && *align != "center" && *align != "right") {
        return std::unexpected(
            core::ErrorRecord("invalid-type", "layer align must be left, center, or right",
                              nlohmann::json{{"field", "layer.align"}, {"align", *align}}));
    }
    layer.align = *align;

    auto text = readString(json, "text", "layer.text", "", false, kMaxTextLength);
    if (!text.has_value()) return std::unexpected(text.error());
    layer.text = *text;

    auto asset = readString(json, "asset", "layer.asset", "", false, 64);
    if (!asset.has_value()) return std::unexpected(asset.error());
    if (!asset->empty() && !isSafeTemplateId(*asset)) {
        return std::unexpected(
            core::ErrorRecord("invalid-id", "layer asset must be a safe asset id",
                              nlohmann::json{{"field", "layer.asset"}, {"asset", *asset}}));
    }
    layer.assetId = *asset;
    if ((layer.kind == TemplateLayerKind::Frame || layer.kind == TemplateLayerKind::Image) &&
        layer.assetId.empty()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "image/frame layers require 'asset'",
                                                 nlohmann::json{{"field", "layer.asset"}}));
    }

    auto sliceIt = json.find("nine_slice");
    if (sliceIt != json.end()) {
        auto slice = TemplateNineSlice::fromJSON(*sliceIt);
        if (!slice.has_value()) return std::unexpected(slice.error());
        layer.nineSlice = *slice;
    }

    auto cornerRadius =
        readInt(json, "corner_radius", "layer.corner_radius", 0, kMaxCornerRadius, 0, false);
    if (!cornerRadius.has_value()) return std::unexpected(cornerRadius.error());
    layer.cornerRadius = *cornerRadius;

    auto maxLines = readInt(json, "max_lines", "layer.max_lines", 1, 64, 8, false);
    if (!maxLines.has_value()) return std::unexpected(maxLines.error());
    layer.maxLines = *maxLines;

    auto lineSpacing = readInt(json, "line_spacing", "layer.line_spacing", 0, 64, 4, false);
    if (!lineSpacing.has_value()) return std::unexpected(lineSpacing.error());
    layer.lineSpacing = *lineSpacing;

    auto fit = readString(json, "fit", "layer.fit", "cover", false, 16);
    if (!fit.has_value()) return std::unexpected(fit.error());
    if (*fit != "cover" && *fit != "contain") {
        return std::unexpected(
            core::ErrorRecord("invalid-type", "layer fit must be cover or contain",
                              nlohmann::json{{"field", "layer.fit"}, {"fit", *fit}}));
    }
    layer.fit = *fit;
    return layer;
}

nlohmann::json CardTemplate::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["format_version"] = formatVersion;
    json["id"] = id;
    json["name"] = name;
    json["canvas"] = nlohmann::json{{"height", canvasHeight}, {"width", canvasWidth}};
    json["background"] = background;
    json["layers"] = nlohmann::json::array();
    for (const auto& layer : layers)
        json["layers"].push_back(layer.toJSON());
    return json;
}

std::expected<CardTemplate, core::ErrorRecord> CardTemplate::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(core::ErrorRecord("invalid-type", "card template must be an object",
                                                 nlohmann::json{{"expected", "object"}}));
    }

    CardTemplate cardTemplate;
    auto versionIt = json.find("format_version");
    if (versionIt != json.end()) {
        if (!versionIt->is_number_integer() || versionIt->get<std::int64_t>() < 1 ||
            static_cast<std::uint64_t>(versionIt->get<std::int64_t>()) >
                kCardTemplateFormatVersion) {
            return std::unexpected(
                core::ErrorRecord("unsupported-format-version",
                                  "template format_version is newer than this build supports",
                                  nlohmann::json{{"field", "format_version"}}));
        }
        cardTemplate.formatVersion = static_cast<std::uint32_t>(versionIt->get<std::int64_t>());
    }

    auto id = readString(json, "id", "id", "", true, 64);
    if (!id.has_value()) return std::unexpected(id.error());
    if (!isSafeTemplateId(*id)) {
        return std::unexpected(core::ErrorRecord(
            "invalid-id",
            "template id must be lowercase letters, digits, '-', '_', '.', max 64 characters",
            nlohmann::json{{"field", "id"}, {"id", *id}}));
    }
    cardTemplate.id = *id;

    auto name = readString(json, "name", "name", "", true, 128);
    if (!name.has_value()) return std::unexpected(name.error());
    if (name->empty()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "template name must not be empty",
                                                 nlohmann::json{{"field", "name"}}));
    }
    cardTemplate.name = *name;

    auto canvasIt = json.find("canvas");
    if (canvasIt == json.end() || !canvasIt->is_object()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "template requires object 'canvas'",
                                                 nlohmann::json{{"field", "canvas"}}));
    }
    auto width = readInt(*canvasIt, "width", "canvas.width", kMinCanvas, kMaxCanvas, 400, true);
    if (!width.has_value()) return std::unexpected(width.error());
    auto height = readInt(*canvasIt, "height", "canvas.height", kMinCanvas, kMaxCanvas, 560, true);
    if (!height.has_value()) return std::unexpected(height.error());
    cardTemplate.canvasWidth = *width;
    cardTemplate.canvasHeight = *height;

    auto background = readString(json, "background", "background", "#1e2430", false, 9);
    if (!background.has_value()) return std::unexpected(background.error());
    if (!isHexColor(*background)) {
        return std::unexpected(core::ErrorRecord(
            "invalid-color", "template background must be #RRGGBB or #RRGGBBAA",
            nlohmann::json{{"field", "background"}, {"background", *background}}));
    }
    cardTemplate.background = *background;

    auto layersIt = json.find("layers");
    if (layersIt == json.end() || !layersIt->is_array() || layersIt->empty()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "template requires a non-empty 'layers' array",
                                                 nlohmann::json{{"field", "layers"}}));
    }
    if (layersIt->size() > kMaxTemplateLayers) {
        return std::unexpected(core::ErrorRecord("too-many-layers",
                                                 "template may have at most " +
                                                     std::to_string(kMaxTemplateLayers) + " layers",
                                                 nlohmann::json{{"field", "layers"}}));
    }

    std::set<std::string> layerIds;
    std::set<TemplateLayerKind> singletonKinds;
    for (const auto& layerJson : *layersIt) {
        auto layer = TemplateLayer::fromJSON(layerJson);
        if (!layer.has_value()) return std::unexpected(layer.error());
        if (!layerIds.insert(layer->id).second) {
            return std::unexpected(
                core::ErrorRecord("duplicate-id", "duplicate template layer id: " + layer->id,
                                  nlohmann::json{{"field", "layers"}, {"id", layer->id}}));
        }
        const bool singleton =
            layer->kind == TemplateLayerKind::Art || layer->kind == TemplateLayerKind::Title ||
            layer->kind == TemplateLayerKind::Cost || layer->kind == TemplateLayerKind::Effects ||
            layer->kind == TemplateLayerKind::Footer;
        if (singleton && !singletonKinds.insert(layer->kind).second) {
            return std::unexpected(core::ErrorRecord(
                "duplicate-kind",
                "template may have only one " + std::string(templateLayerKindName(layer->kind)) +
                    " layer",
                nlohmann::json{{"field", "layers"}, {"kind", templateLayerKindName(layer->kind)}}));
        }
        const TemplateRect resolved =
            resolveLayerRect(*layer, cardTemplate.canvasWidth, cardTemplate.canvasHeight);
        if (resolved.x < 0 || resolved.y < 0 ||
            resolved.x + resolved.width > cardTemplate.canvasWidth ||
            resolved.y + resolved.height > cardTemplate.canvasHeight) {
            return std::unexpected(core::ErrorRecord(
                "out-of-range", "layer '" + layer->id + "' extends outside the template canvas",
                nlohmann::json{{"field", "layers"}, {"id", layer->id}}));
        }
        cardTemplate.layers.push_back(std::move(*layer));
    }
    return cardTemplate;
}

nlohmann::json TemplateView::toJSON() const {
    return nlohmann::json{
        {"template", cardTemplate.toJSON()}, {"etag", etag}, {"file", file.string()}};
}

}  // namespace voyabon::api

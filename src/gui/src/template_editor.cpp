// voyabon-gui - headless template editor model implementation (EV-63).
#include "template_editor.hpp"

#include <algorithm>
#include <set>
#include <utility>

namespace voyabon::gui {
namespace {

api::TemplateLayer defaultLayer(api::TemplateLayerKind kind, int canvasWidth, int canvasHeight,
                                const std::string& id) {
    api::TemplateLayer layer;
    layer.id = id;
    layer.kind = kind;

    const int margin = 16;
    const int innerWidth = std::max(1, canvasWidth - margin * 2);
    const int artHeight = std::max(1, canvasHeight * 2 / 5);
    switch (kind) {
        case api::TemplateLayerKind::Art:
            layer.rect = {margin, margin, innerWidth, artHeight};
            layer.cornerRadius = 12;
            break;
        case api::TemplateLayerKind::Frame:
            layer.rect = {0, 0, canvasWidth, canvasHeight};
            break;
        case api::TemplateLayerKind::Image:
            layer.rect = {margin, canvasHeight - artHeight - margin, innerWidth, artHeight};
            break;
        case api::TemplateLayerKind::Title:
            layer.rect = {24, artHeight + margin * 2, std::max(1, canvasWidth - 48), 38};
            layer.fontSize = 28;
            layer.color = "#f2f5f8";
            break;
        case api::TemplateLayerKind::Cost:
            layer.rect = {canvasWidth - 70, margin, 54, 54};
            layer.background = "#2c5bd8";
            layer.cornerRadius = 27;
            layer.fontSize = 26;
            layer.align = "center";
            break;
        case api::TemplateLayerKind::Effects:
            layer.rect = {24, artHeight + 72, std::max(1, canvasWidth - 48),
                          std::max(1, canvasHeight - artHeight - 112)};
            layer.fontSize = 18;
            layer.color = "#cfd6df";
            layer.maxLines = 6;
            break;
        case api::TemplateLayerKind::Footer:
            layer.rect = {24, canvasHeight - 36, std::max(1, canvasWidth - 48), 20};
            layer.fontSize = 13;
            layer.color = "#8e99a8";
            layer.align = "center";
            layer.text = "VOYABON";
            break;
    }
    return layer;
}

}  // namespace

void TemplateEditor::begin(const api::TemplateView& view) {
    draft_ = view.cardTemplate;
    baseline_ = view.cardTemplate;
    isNew_ = false;
    etag_ = view.etag;
    file_ = view.file;
}

void TemplateEditor::beginNew(std::string id, std::string name) {
    api::CardTemplate cardTemplate;
    cardTemplate.id = std::move(id);
    cardTemplate.name = std::move(name);
    cardTemplate.layers.push_back(defaultLayer(
        api::TemplateLayerKind::Art, cardTemplate.canvasWidth, cardTemplate.canvasHeight, "art"));
    cardTemplate.layers.push_back(defaultLayer(api::TemplateLayerKind::Title,
                                               cardTemplate.canvasWidth, cardTemplate.canvasHeight,
                                               "title"));
    cardTemplate.layers.push_back(defaultLayer(
        api::TemplateLayerKind::Cost, cardTemplate.canvasWidth, cardTemplate.canvasHeight, "cost"));
    cardTemplate.layers.push_back(defaultLayer(api::TemplateLayerKind::Effects,
                                               cardTemplate.canvasWidth, cardTemplate.canvasHeight,
                                               "effects"));
    cardTemplate.layers.push_back(defaultLayer(api::TemplateLayerKind::Footer,
                                               cardTemplate.canvasWidth, cardTemplate.canvasHeight,
                                               "footer"));
    draft_ = std::move(cardTemplate);
    baseline_ = api::CardTemplate{};
    isNew_ = true;
    etag_.clear();
    file_.clear();
}

void TemplateEditor::clear() {
    draft_.reset();
    baseline_ = api::CardTemplate{};
    isNew_ = false;
    etag_.clear();
    file_.clear();
}

bool TemplateEditor::dirty() const {
    if (!draft_.has_value()) return false;
    if (isNew_) return true;
    return draft_->toJSON().dump() != baseline_.toJSON().dump();
}

void TemplateEditor::discard() {
    if (!draft_.has_value()) return;
    if (isNew_) {
        clear();
        return;
    }
    draft_ = baseline_;
}

void TemplateEditor::setName(std::string name) {
    if (draft_.has_value()) draft_->name = std::move(name);
}

void TemplateEditor::setCanvas(int width, int height) {
    if (!draft_.has_value()) return;
    if (width > 0) draft_->canvasWidth = width;
    if (height > 0) draft_->canvasHeight = height;
}

void TemplateEditor::setBackground(std::string background) {
    if (draft_.has_value()) draft_->background = std::move(background);
}

api::TemplateLayer* TemplateEditor::layer(std::size_t index) {
    if (!draft_.has_value() || index >= draft_->layers.size()) return nullptr;
    return &draft_->layers[index];
}

std::string TemplateEditor::uniqueLayerId(const std::string& base) const {
    if (!draft_.has_value()) return base;
    std::set<std::string> ids;
    for (const auto& layer : draft_->layers)
        ids.insert(layer.id);
    if (ids.count(base) == 0) return base;
    for (int suffix = 2; suffix < 1000; ++suffix) {
        const std::string candidate = base + "-" + std::to_string(suffix);
        if (ids.count(candidate) == 0) return candidate;
    }
    return base;
}

bool TemplateEditor::addLayer(api::TemplateLayerKind kind) {
    if (!draft_.has_value() || draft_->layers.size() >= api::kMaxTemplateLayers) return false;
    const std::string id = uniqueLayerId(api::templateLayerKindName(kind));
    draft_->layers.push_back(defaultLayer(kind, draft_->canvasWidth, draft_->canvasHeight, id));
    return true;
}

void TemplateEditor::removeLayer(std::size_t index) {
    if (layer(index) == nullptr) return;
    draft_->layers.erase(draft_->layers.begin() + static_cast<std::ptrdiff_t>(index));
}

bool TemplateEditor::moveLayer(std::size_t index, int delta) {
    if (!draft_.has_value() || delta == 0) return false;
    const auto count = draft_->layers.size();
    if (index >= count) return false;
    const auto target = static_cast<std::ptrdiff_t>(index) + delta;
    if (target < 0 || target >= static_cast<std::ptrdiff_t>(count)) return false;
    std::swap(draft_->layers[index], draft_->layers[static_cast<std::size_t>(target)]);
    return true;
}

void TemplateEditor::setLayerId(std::size_t index, std::string id) {
    if (auto* target = layer(index)) target->id = std::move(id);
}

void TemplateEditor::setLayerKind(std::size_t index, api::TemplateLayerKind kind) {
    if (auto* target = layer(index)) target->kind = kind;
}

void TemplateEditor::setLayerRect(std::size_t index, api::TemplateRect rect) {
    if (auto* target = layer(index)) target->rect = rect;
}

void TemplateEditor::setLayerAnchor(std::size_t index, std::string anchor) {
    if (auto* target = layer(index)) target->anchor = std::move(anchor);
}

void TemplateEditor::setLayerColor(std::size_t index, std::string color) {
    if (auto* target = layer(index)) target->color = std::move(color);
}

void TemplateEditor::setLayerBackground(std::size_t index, std::string background) {
    if (auto* target = layer(index)) target->background = std::move(background);
}

void TemplateEditor::setLayerFont(std::size_t index, std::string fontAssetId) {
    if (auto* target = layer(index)) target->fontAssetId = std::move(fontAssetId);
}

void TemplateEditor::setLayerFontSize(std::size_t index, int fontSize) {
    if (auto* target = layer(index)) target->fontSize = fontSize;
}

void TemplateEditor::setLayerAlign(std::size_t index, std::string align) {
    if (auto* target = layer(index)) target->align = std::move(align);
}

void TemplateEditor::setLayerText(std::size_t index, std::string text) {
    if (auto* target = layer(index)) target->text = std::move(text);
}

void TemplateEditor::setLayerAsset(std::size_t index, std::string assetId) {
    if (auto* target = layer(index)) target->assetId = std::move(assetId);
}

void TemplateEditor::setLayerNineSlice(std::size_t index, api::TemplateNineSlice nineSlice) {
    if (auto* target = layer(index)) target->nineSlice = nineSlice;
}

void TemplateEditor::setLayerCornerRadius(std::size_t index, int cornerRadius) {
    if (auto* target = layer(index)) target->cornerRadius = cornerRadius;
}

void TemplateEditor::setLayerMaxLines(std::size_t index, int maxLines) {
    if (auto* target = layer(index)) target->maxLines = maxLines;
}

void TemplateEditor::setLayerLineSpacing(std::size_t index, int lineSpacing) {
    if (auto* target = layer(index)) target->lineSpacing = lineSpacing;
}

void TemplateEditor::setLayerFit(std::size_t index, std::string fit) {
    if (auto* target = layer(index)) target->fit = std::move(fit);
}

std::vector<core::ErrorRecord> TemplateEditor::validate() const {
    if (!draft_.has_value()) {
        return {core::ErrorRecord("no-document", "no template is being edited")};
    }
    auto parsed = api::CardTemplate::fromJSON(draft_->toJSON());
    if (!parsed.has_value()) return {parsed.error()};
    return {};
}

std::vector<core::ErrorRecord> TemplateEditor::save(const std::filesystem::path& projectPath) {
    auto errors = validate();
    if (!errors.empty()) return errors;

    api::Client client(projectPath);
    auto result = isNew_ ? client.createTemplate(*draft_) : client.updateTemplate(*draft_, etag_);
    if (!result.has_value()) return result.error().errors;

    draft_ = result->cardTemplate;
    baseline_ = result->cardTemplate;
    etag_ = result->etag;
    file_ = result->file;
    isNew_ = false;
    return {};
}

}  // namespace voyabon::gui

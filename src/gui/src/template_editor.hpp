// voyabon-gui - headless card visual template editor model (EV-63).
//
// Template editing mirrors CardEditor: one draft + baseline, dirty tracking,
// validation, and an API-backed atomic save. No ImGui/SDL dependency, so the
// behavior is testable without a display.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "voyabon/api.hpp"
#include "voyabon/card_template.hpp"
#include "voyabon/error_record.hpp"

namespace voyabon::gui {

class TemplateEditor {
public:
    void begin(const api::TemplateView& view);
    void beginNew(std::string id, std::string name);
    void clear();

    bool active() const { return draft_.has_value(); }
    bool isNew() const { return isNew_; }
    const api::CardTemplate& cardTemplate() const { return *draft_; }
    const std::string& etag() const { return etag_; }

    bool dirty() const;
    void discard();

    void setName(std::string name);
    void setCanvas(int width, int height);
    void setBackground(std::string background);

    bool addLayer(api::TemplateLayerKind kind);
    void removeLayer(std::size_t index);
    bool moveLayer(std::size_t index, int delta);

    void setLayerId(std::size_t index, std::string id);
    void setLayerKind(std::size_t index, api::TemplateLayerKind kind);
    void setLayerRect(std::size_t index, api::TemplateRect rect);
    void setLayerAnchor(std::size_t index, std::string anchor);
    void setLayerColor(std::size_t index, std::string color);
    void setLayerBackground(std::size_t index, std::string background);
    void setLayerFont(std::size_t index, std::string fontAssetId);
    void setLayerFontSize(std::size_t index, int fontSize);
    void setLayerAlign(std::size_t index, std::string align);
    void setLayerText(std::size_t index, std::string text);
    void setLayerAsset(std::size_t index, std::string assetId);
    void setLayerNineSlice(std::size_t index, api::TemplateNineSlice nineSlice);
    void setLayerCornerRadius(std::size_t index, int cornerRadius);
    void setLayerMaxLines(std::size_t index, int maxLines);
    void setLayerLineSpacing(std::size_t index, int lineSpacing);
    void setLayerFit(std::size_t index, std::string fit);

    /// Shape validation only; asset existence is checked by save().
    std::vector<core::ErrorRecord> validate() const;

    /// Validate and create/update through the typed API. On success the
    /// baseline and etag advance; on failure no file is changed.
    std::vector<core::ErrorRecord> save(const std::filesystem::path& projectPath);

private:
    api::TemplateLayer* layer(std::size_t index);
    std::string uniqueLayerId(const std::string& base) const;

    std::optional<api::CardTemplate> draft_;
    api::CardTemplate baseline_;
    bool isNew_ = false;
    std::string etag_;
    std::filesystem::path file_;
};

}  // namespace voyabon::gui

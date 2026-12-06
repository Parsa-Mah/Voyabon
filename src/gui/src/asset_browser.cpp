// voyabon-gui - headless asset browser model implementation (EV-62).
#include "asset_browser.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <string>
#include <utility>

namespace voyabon::gui {
namespace {

namespace fs = std::filesystem;

std::string trim(std::string text) {
    const auto notSpace = [](unsigned char c) { return std::isspace(c) == 0; };
    text.erase(text.begin(), std::find_if(text.begin(), text.end(), notSpace));
    text.erase(std::find_if(text.rbegin(), text.rend(), notSpace).base(), text.end());
    return text;
}

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::vector<std::string> parseTags(const std::string& text) {
    std::vector<std::string> tags;
    std::string current;
    for (const char c : text) {
        if (c == ',') {
            const std::string tag = trim(current);
            if (!tag.empty()) tags.push_back(tag);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    const std::string tag = trim(current);
    if (!tag.empty()) tags.push_back(tag);
    return tags;
}

std::string joinTags(const std::vector<std::string>& tags) {
    std::string text;
    for (const auto& tag : tags) {
        if (!text.empty()) text += ", ";
        text += tag;
    }
    return text;
}

bool sameTags(std::vector<std::string> left, const std::vector<std::string>& right) {
    std::sort(left.begin(), left.end());
    left.erase(std::unique(left.begin(), left.end()), left.end());
    return left == right;
}

bool containsCaseInsensitive(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return true;
    return lower(haystack).find(lower(needle)) != std::string::npos;
}

}  // namespace

nlohmann::json AssetDiagnostic::toJSON() const {
    return nlohmann::json{
        {"asset", assetId}, {"card", cardId}, {"code", code}, {"message", message}};
}

bool AssetBrowser::refresh(const std::filesystem::path& projectPath) {
    projectPath_ = projectPath;
    api::Client client(projectPath);
    auto assets = client.listAssets();
    if (!assets.has_value()) {
        error_ = assets.error().firstMessage();
        return false;
    }

    assets_ = std::move(*assets);
    error_.clear();
    thumbnails_.clear();

    if (selectedId_.empty() || findAsset(selectedId_) == nullptr) {
        clearSelection();
    } else if (!metadataDirty()) {
        syncDraft();
    }
    refreshReferences();
    computeDiagnostics();
    status_ = std::to_string(assets_.size()) + " asset(s)";
    return true;
}

std::vector<const api::AssetView*> AssetBrowser::filtered() const {
    std::vector<const api::AssetView*> result;
    for (const auto& asset : assets_) {
        const bool matches =
            containsCaseInsensitive(asset.asset.id, filter_) ||
            containsCaseInsensitive(api::assetKindName(asset.asset.kind), filter_) ||
            containsCaseInsensitive(joinTags(asset.asset.tags), filter_) ||
            containsCaseInsensitive(asset.asset.license, filter_) ||
            containsCaseInsensitive(asset.asset.source, filter_);
        if (matches) result.push_back(&asset);
    }
    return result;
}

const api::AssetView* AssetBrowser::findAsset(const std::string& id) const {
    for (const auto& asset : assets_) {
        if (asset.asset.id == id) return &asset;
    }
    return nullptr;
}

const api::AssetView* AssetBrowser::selected() const {
    return selectedId_.empty() ? nullptr : findAsset(selectedId_);
}

bool AssetBrowser::select(const std::string& id) {
    if (id.empty()) {
        clearSelection();
        return true;
    }
    if (findAsset(id) == nullptr) {
        error_ = "asset '" + id + "' is not in the catalog";
        return false;
    }
    selectedId_ = id;
    syncDraft();
    refreshReferences();
    error_.clear();
    return true;
}

void AssetBrowser::clearSelection() {
    selectedId_.clear();
    references_.clear();
    draft_ = AssetMetadataDraft{};
    reimportSource_.clear();
}

void AssetBrowser::syncDraft() {
    const api::AssetView* asset = selected();
    if (asset == nullptr) {
        draft_ = AssetMetadataDraft{};
        return;
    }
    draft_.tags = joinTags(asset->asset.tags);
    draft_.license = asset->asset.license;
    draft_.source = asset->asset.source;
    reimportSource_ = asset->asset.source;
}

bool AssetBrowser::metadataDirty() const {
    const api::AssetView* asset = selected();
    if (asset == nullptr) return false;
    return !sameTags(parseTags(draft_.tags), asset->asset.tags) ||
           draft_.license != asset->asset.license || draft_.source != asset->asset.source;
}

void AssetBrowser::discardMetadata() {
    syncDraft();
}

bool AssetBrowser::saveMetadata(std::string& message) {
    const api::AssetView* asset = selected();
    if (asset == nullptr) {
        message = "select an asset first";
        return false;
    }
    api::AssetMetadataPatch patch;
    patch.tags = parseTags(draft_.tags);
    patch.license = draft_.license;
    patch.source = draft_.source;

    api::Client client(projectPath_);
    auto updated = client.updateAsset(asset->asset.id, patch, asset->etag);
    if (!updated.has_value()) {
        error_ = updated.error().firstMessage();
        message = error_;
        return false;
    }
    const std::string id = asset->asset.id;
    refresh(projectPath_);
    select(id);
    status_ = "saved asset " + id;
    message = status_;
    return true;
}

bool AssetBrowser::importAsset(std::string& message) {
    if (importForm_.source.empty()) {
        error_ = "import requires a source path";
        message = error_;
        return false;
    }
    api::AssetImportOptions options;
    if (!importForm_.id.empty()) options.id = importForm_.id;
    options.tags = parseTags(importForm_.tags);
    options.license = importForm_.license;
    options.source = importForm_.sourceNote;

    api::Client client(projectPath_);
    auto imported = client.importAsset(importForm_.source, options);
    if (!imported.has_value()) {
        error_ = imported.error().firstMessage();
        message = error_;
        return false;
    }
    const std::string id = imported->asset.id;
    importForm_.source.clear();
    importForm_.id.clear();
    refresh(projectPath_);
    select(id);
    status_ = "imported asset " + id;
    message = status_;
    return true;
}

bool AssetBrowser::reimportSelected(std::string& message) {
    const api::AssetView* asset = selected();
    if (asset == nullptr) {
        message = "select an asset first";
        return false;
    }
    if (reimportSource_.empty()) {
        error_ = "reimport requires a source path";
        message = error_;
        return false;
    }
    api::Client client(projectPath_);
    auto reimported = client.reimportAsset(asset->asset.id, reimportSource_, asset->etag);
    if (!reimported.has_value()) {
        error_ = reimported.error().firstMessage();
        message = error_;
        return false;
    }
    const std::string id = asset->asset.id;
    refresh(projectPath_);
    select(id);
    status_ = "reimported asset " + id;
    message = status_;
    return true;
}

bool AssetBrowser::removeSelected(bool force, std::string& message) {
    const api::AssetView* asset = selected();
    if (asset == nullptr) {
        message = "select an asset first";
        return false;
    }
    api::Client client(projectPath_);
    auto removed = client.deleteAsset(asset->asset.id, force, asset->etag);
    if (!removed.has_value()) {
        error_ = removed.error().firstMessage();
        message = error_;
        return false;
    }
    const std::string id = asset->asset.id;
    clearSelection();
    refresh(projectPath_);
    status_ = "deleted asset " + id;
    message = status_;
    return true;
}

void AssetBrowser::refreshReferences() {
    references_.clear();
    if (selectedId_.empty()) return;
    api::Client client(projectPath_);
    auto references = client.assetReferences(selectedId_);
    if (references.has_value()) {
        references_ = std::move(*references);
    } else {
        error_ = references.error().firstMessage();
    }
}

void AssetBrowser::computeDiagnostics() {
    diagnostics_.clear();
    api::Client client(projectPath_);
    auto cards = client.listCards();
    if (!cards.has_value()) {
        diagnostics_.push_back(
            AssetDiagnostic{"card-load-error", cards.error().firstMessage(), "", ""});
        return;
    }

    std::set<std::string> assetIds;
    for (const auto& asset : assets_)
        assetIds.insert(asset.asset.id);
    auto templates = client.listTemplates();
    std::set<std::string> templateIds;
    if (templates.has_value()) {
        for (const auto& view : *templates)
            templateIds.insert(view.cardTemplate.id);
    } else {
        diagnostics_.push_back(
            AssetDiagnostic{"template-load-error", templates.error().firstMessage(), "", ""});
    }
    for (const auto& card : *cards) {
        if (!card.card.visual.artAssetId.empty() &&
            assetIds.count(card.card.visual.artAssetId) == 0) {
            diagnostics_.push_back(AssetDiagnostic{"missing-asset",
                                                   "card '" + card.card.id +
                                                       "' references missing art asset '" +
                                                       card.card.visual.artAssetId + "'",
                                                   card.card.id, card.card.visual.artAssetId});
        }
        if (!card.card.visual.templateId.empty() && templates.has_value() &&
            templateIds.count(card.card.visual.templateId) == 0) {
            diagnostics_.push_back(AssetDiagnostic{"missing-template",
                                                   "card '" + card.card.id +
                                                       "' references missing template '" +
                                                       card.card.visual.templateId + "'",
                                                   card.card.id, card.card.visual.templateId});
        }
        if (card.card.visual.overrides.is_object()) {
            for (const auto& [layerId, overrides] : card.card.visual.overrides.items()) {
                if (!overrides.is_object()) continue;
                for (const char* key : {"asset", "font"}) {
                    const auto value = overrides.find(key);
                    if (value == overrides.end() || !value->is_string()) continue;
                    const std::string assetId = value->get<std::string>();
                    if (assetId.empty() || assetIds.count(assetId) != 0) continue;
                    diagnostics_.push_back(
                        AssetDiagnostic{"missing-asset",
                                        "card '" + card.card.id + "' override '" + layerId + "." +
                                            key + "' references missing asset '" + assetId + "'",
                                        card.card.id, assetId});
                }
            }
        }
    }

    if (templates.has_value()) {
        for (const auto& view : *templates) {
            for (const auto& layer : view.cardTemplate.layers) {
                if (!layer.assetId.empty() && assetIds.count(layer.assetId) == 0) {
                    diagnostics_.push_back(AssetDiagnostic{
                        "missing-asset",
                        "template '" + view.cardTemplate.id + "' layer '" + layer.id +
                            "' references missing asset '" + layer.assetId + "'",
                        "", layer.assetId});
                }
                if (!layer.fontAssetId.empty() && assetIds.count(layer.fontAssetId) == 0) {
                    diagnostics_.push_back(AssetDiagnostic{
                        "missing-font",
                        "template '" + view.cardTemplate.id + "' layer '" + layer.id +
                            "' references missing font '" + layer.fontAssetId + "'",
                        "", layer.fontAssetId});
                }
            }
        }
    }
}

const api::AssetThumbnail* AssetBrowser::thumbnail(const std::string& id, std::uint32_t maxSize,
                                                   std::string& message) {
    const std::string key = id + "|" + std::to_string(maxSize);
    auto cached = thumbnails_.find(key);
    if (cached != thumbnails_.end()) return &cached->second;

    api::Client client(projectPath_);
    auto thumbnail = client.thumbnail(id, maxSize);
    if (!thumbnail.has_value()) {
        message = thumbnail.error().firstMessage();
        return nullptr;
    }
    auto inserted = thumbnails_.emplace(key, std::move(*thumbnail));
    return &inserted.first->second;
}

}  // namespace voyabon::gui

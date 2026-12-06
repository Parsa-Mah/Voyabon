// voyabon-gui - headless asset browser model (Phase 3, EV-62).
//
// Keeps the asset catalog, search/filter, selection, metadata draft, references,
// missing-reference diagnostics, and thumbnail paths. No ImGui or SDL here, so
// the workflow is testable without a display; render.cpp is the view.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "voyabon/api.hpp"

namespace voyabon::gui {

struct AssetImportForm {
    std::string source;
    std::string id;
    std::string tags;
    std::string license;
    std::string sourceNote;
};

struct AssetMetadataDraft {
    std::string tags;  // comma-separated UI text
    std::string license;
    std::string source;
};

struct AssetDiagnostic {
    std::string code;  // e.g. "missing-asset"
    std::string message;
    std::string cardId;
    std::string assetId;

    nlohmann::json toJSON() const;
};

class AssetBrowser {
public:
    /// Reload the catalog from disk (sidecars + references + diagnostics).
    /// Keeps the current selection when it still exists; errors are recorded.
    bool refresh(const std::filesystem::path& projectPath);

    const std::vector<api::AssetView>& assets() const { return assets_; }
    std::vector<const api::AssetView*> filtered() const;

    const std::string& filter() const { return filter_; }
    std::string& filter() { return filter_; }

    const std::string& selectedId() const { return selectedId_; }
    const api::AssetView* selected() const;
    bool select(const std::string& id);
    void clearSelection();

    const std::vector<api::AssetReference>& references() const { return references_; }
    const std::vector<AssetDiagnostic>& diagnostics() const { return diagnostics_; }

    AssetMetadataDraft& draft() { return draft_; }
    const AssetMetadataDraft& draft() const { return draft_; }
    bool metadataDirty() const;
    void discardMetadata();
    bool saveMetadata(std::string& message);

    AssetImportForm& importForm() { return importForm_; }
    const AssetImportForm& importForm() const { return importForm_; }
    bool importAsset(std::string& message);

    const std::string& reimportSource() const { return reimportSource_; }
    std::string& reimportSource() { return reimportSource_; }
    bool reimportSelected(std::string& message);

    bool removeSelected(bool force, std::string& message);

    /// Return a cached thumbnail view (API cache under assets/.cache/). On
    /// failure returns nullptr and fills `message`.
    const api::AssetThumbnail* thumbnail(const std::string& id, std::uint32_t maxSize,
                                         std::string& message);

    const std::string& status() const { return status_; }
    const std::string& error() const { return error_; }

private:
    void syncDraft();
    void refreshReferences();
    void computeDiagnostics();
    const api::AssetView* findAsset(const std::string& id) const;

    std::filesystem::path projectPath_;
    std::vector<api::AssetView> assets_;
    std::string filter_;
    std::string selectedId_;
    std::vector<api::AssetReference> references_;
    std::vector<AssetDiagnostic> diagnostics_;
    AssetMetadataDraft draft_;
    AssetImportForm importForm_;
    std::string reimportSource_;
    std::map<std::string, api::AssetThumbnail> thumbnails_;
    std::string status_;
    std::string error_;
};

}  // namespace voyabon::gui

// voyabon-api - card visual template services (EV-63).
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <system_error>
#include <utility>

#include "internal.hpp"
#include "voyabon/api.hpp"
#include "voyabon/card_template.hpp"
#include "voyabon/hash.hpp"

namespace voyabon::api {
namespace {

namespace fs = std::filesystem;

fs::path templatesDir(const fs::path& projectPath) {
    return projectPath / "templates";
}

fs::path templatePath(const fs::path& projectPath, const std::string& id) {
    return templatesDir(projectPath) / (id + ".json");
}

std::string templateEtag(const CardTemplate& cardTemplate) {
    return contentEtag(cardTemplate.toJSON());
}

TemplateView makeView(const fs::path& file, const CardTemplate& cardTemplate) {
    return TemplateView{cardTemplate, templateEtag(cardTemplate), file};
}

Result<CardTemplate> readTemplateFile(const fs::path& file) {
    std::ifstream in(file);
    if (!in.is_open()) {
        return std::unexpected(ApiError::make("read-error", "cannot open template file",
                                              nlohmann::json{{"file", file.string()}}));
    }
    nlohmann::json json;
    try {
        in >> json;
    } catch (const std::exception& e) {
        return std::unexpected(ApiError::make("invalid-json",
                                              std::string("invalid template JSON: ") + e.what(),
                                              nlohmann::json{{"file", file.string()}}));
    }
    auto parsed = CardTemplate::fromJSON(json);
    if (!parsed.has_value()) return std::unexpected(ApiError(parsed.error()));
    return *parsed;
}

Result<std::vector<TemplateView>> loadAllTemplates(const fs::path& projectPath) {
    const fs::path dir = templatesDir(projectPath);
    std::error_code error;
    if (!fs::exists(dir, error)) return std::vector<TemplateView>{};
    if (error || !fs::is_directory(dir, error)) {
        return std::unexpected(ApiError::make("invalid-type",
                                              "templates path is not a directory: " + dir.string(),
                                              nlohmann::json{{"file", dir.string()}}));
    }

    std::vector<TemplateView> templates;
    std::vector<core::ErrorRecord> errors;
    std::set<std::string> seenIds;
    for (fs::directory_iterator it(dir, error), end; !error && it != end; it.increment(error)) {
        if (!it->is_regular_file(error) || error || it->path().extension() != ".json") continue;
        auto parsed = readTemplateFile(it->path());
        if (!parsed.has_value()) {
            errors.insert(errors.end(), parsed.error().errors.begin(), parsed.error().errors.end());
            continue;
        }
        if (!seenIds.insert(parsed->id).second) {
            errors.emplace_back("duplicate-id", "duplicate template id: " + parsed->id,
                                nlohmann::json{{"id", parsed->id}, {"file", it->path().string()}});
            continue;
        }
        templates.push_back(makeView(it->path(), *parsed));
    }
    if (error) {
        errors.emplace_back("read-error", "cannot scan templates directory: " + error.message(),
                            nlohmann::json{{"file", dir.string()}});
    }
    if (!errors.empty()) return std::unexpected(ApiError(std::move(errors)));

    std::sort(templates.begin(), templates.end(), [](const TemplateView& a, const TemplateView& b) {
        return a.cardTemplate.id < b.cardTemplate.id;
    });
    return templates;
}

Result<TemplateView> findTemplate(const fs::path& projectPath, const std::string& id) {
    auto templates = loadAllTemplates(projectPath);
    if (!templates.has_value()) return std::unexpected(templates.error());
    for (const auto& view : *templates) {
        if (view.cardTemplate.id == id) return view;
    }
    return std::unexpected(ApiError::make("template-not-found",
                                          "template '" + id + "' not found in this project",
                                          nlohmann::json{{"id", id}}));
}

Result<void> validateTemplateAssets(const Client& client, const CardTemplate& cardTemplate) {
    std::map<std::string, Asset> assets;
    auto catalog = client.listAssets();
    if (!catalog.has_value()) return std::unexpected(catalog.error());
    for (auto& view : *catalog)
        assets.emplace(view.asset.id, std::move(view.asset));

    for (const auto& layer : cardTemplate.layers) {
        if (!layer.assetId.empty()) {
            auto it = assets.find(layer.assetId);
            if (it == assets.end()) {
                return std::unexpected(ApiError::make(
                    "unresolvable-reference",
                    "template layer '" + layer.id + "' references missing asset '" + layer.assetId +
                        "'",
                    nlohmann::json{
                        {"field", "layers"}, {"layer", layer.id}, {"asset", layer.assetId}}));
            }
            if (it->second.kind != AssetKind::Image) {
                return std::unexpected(ApiError::make(
                    "asset-kind-mismatch",
                    "template layer '" + layer.id + "' must reference an image asset",
                    nlohmann::json{
                        {"field", "layers"}, {"layer", layer.id}, {"asset", layer.assetId}}));
            }
        }
        if (!layer.fontAssetId.empty()) {
            auto it = assets.find(layer.fontAssetId);
            if (it == assets.end()) {
                return std::unexpected(ApiError::make(
                    "unresolvable-reference",
                    "template layer '" + layer.id + "' references missing font asset '" +
                        layer.fontAssetId + "'",
                    nlohmann::json{
                        {"field", "layers"}, {"layer", layer.id}, {"font", layer.fontAssetId}}));
            }
            if (it->second.kind != AssetKind::Font) {
                return std::unexpected(ApiError::make(
                    "asset-kind-mismatch",
                    "template layer '" + layer.id + "' must reference a font asset",
                    nlohmann::json{
                        {"field", "layers"}, {"layer", layer.id}, {"font", layer.fontAssetId}}));
            }
        }
    }
    return {};
}

Result<CardTemplate> checkShape(const CardTemplate& cardTemplate) {
    auto roundTrip = CardTemplate::fromJSON(cardTemplate.toJSON());
    if (!roundTrip.has_value()) return std::unexpected(ApiError(roundTrip.error()));
    return *roundTrip;
}

}  // namespace

Result<std::vector<TemplateView>> Client::listTemplates() const {
    return loadAllTemplates(projectPath_);
}

Result<TemplateView> Client::getTemplate(const std::string& id) const {
    return findTemplate(projectPath_, id);
}

Result<TemplateView> Client::createTemplate(const CardTemplate& cardTemplate) {
    auto shape = checkShape(cardTemplate);
    if (!shape.has_value()) return std::unexpected(shape.error());

    auto existing = findTemplate(projectPath_, cardTemplate.id);
    if (existing.has_value()) {
        return std::unexpected(
            ApiError::make("duplicate-id", "template id '" + cardTemplate.id + "' already exists",
                           nlohmann::json{{"id", cardTemplate.id}}));
    }
    if (existing.error().first() != nullptr &&
        existing.error().first()->code != "template-not-found") {
        return std::unexpected(existing.error());
    }

    auto assets = validateTemplateAssets(*this, cardTemplate);
    if (!assets.has_value()) return std::unexpected(assets.error());

    const fs::path dir = templatesDir(projectPath_);
    std::error_code error;
    fs::create_directories(dir, error);
    if (error) {
        return std::unexpected(
            ApiError::make("write-error", "cannot create templates directory: " + error.message(),
                           nlohmann::json{{"file", dir.string()}}));
    }
    const fs::path path = templatePath(projectPath_, cardTemplate.id);
    if (fs::exists(path, error)) {
        return std::unexpected(
            ApiError::make("duplicate-id", "a template file already exists: " + path.string(),
                           nlohmann::json{{"id", cardTemplate.id}, {"file", path.string()}}));
    }

    const std::string text = cardTemplate.toJSON().dump(2) + "\n";
    auto wrote = detail::writeFileAtomic(path, text);
    if (!wrote.has_value()) return std::unexpected(wrote.error());
    return makeView(path, cardTemplate);
}

Result<TemplateView> Client::updateTemplate(const CardTemplate& cardTemplate,
                                            const std::optional<std::string>& expectedEtag) {
    auto existing = findTemplate(projectPath_, cardTemplate.id);
    if (!existing.has_value()) return std::unexpected(existing.error());
    if (expectedEtag.has_value() && *expectedEtag != existing->etag) {
        return std::unexpected(detail::versionMismatch(*expectedEtag, existing->etag));
    }

    auto shape = checkShape(cardTemplate);
    if (!shape.has_value()) return std::unexpected(shape.error());
    auto assets = validateTemplateAssets(*this, cardTemplate);
    if (!assets.has_value()) return std::unexpected(assets.error());

    const std::string text = cardTemplate.toJSON().dump(2) + "\n";
    auto wrote = detail::writeFileAtomic(existing->file, text);
    if (!wrote.has_value()) return std::unexpected(wrote.error());
    return makeView(existing->file, cardTemplate);
}

Result<void> Client::deleteTemplate(const std::string& id, bool force,
                                    const std::optional<std::string>& expectedEtag) {
    auto existing = findTemplate(projectPath_, id);
    if (!existing.has_value()) return std::unexpected(existing.error());
    if (expectedEtag.has_value() && *expectedEtag != existing->etag) {
        return std::unexpected(detail::versionMismatch(*expectedEtag, existing->etag));
    }

    auto references = templateReferences(id);
    if (!references.has_value()) return std::unexpected(references.error());
    if (!references->empty() && !force) {
        nlohmann::json refs = nlohmann::json::array();
        for (const auto& reference : *references)
            refs.push_back(reference.toJSON());
        return std::unexpected(
            ApiError::make("template-in-use", "template '" + id + "' is referenced by cards",
                           nlohmann::json{{"id", id}, {"references", std::move(refs)}}));
    }

    std::error_code error;
    if (!fs::remove(existing->file, error) || error) {
        return std::unexpected(
            ApiError::make("delete-error", "cannot delete template file: " + error.message(),
                           nlohmann::json{{"id", id}, {"file", existing->file.string()}}));
    }
    return {};
}

Result<std::vector<AssetReference>> Client::templateReferences(const std::string& id) const {
    auto existing = findTemplate(projectPath_, id);
    if (!existing.has_value()) return std::unexpected(existing.error());

    std::vector<AssetReference> references;
    std::vector<core::ErrorRecord> errors;
    const fs::path cardsDir = projectPath_ / "cards";
    std::error_code error;
    if (fs::exists(cardsDir, error) && !error && fs::is_directory(cardsDir, error)) {
        for (fs::directory_iterator it(cardsDir, error), end; !error && it != end;
             it.increment(error)) {
            if (!it->is_regular_file(error) || error || it->path().extension() != ".json") continue;
            std::ifstream in(it->path());
            if (!in.is_open()) continue;
            nlohmann::json json;
            try {
                in >> json;
            } catch (const std::exception&) {
                continue;  // the project loader reports malformed card files
            }
            auto cardIdIt = json.find("id");
            const std::string cardId = cardIdIt != json.end() && cardIdIt->is_string()
                                           ? cardIdIt->get<std::string>()
                                           : it->path().stem().string();
            auto visualIt = json.find("visual");
            if (visualIt == json.end() || !visualIt->is_object()) continue;
            auto templateIt = visualIt->find("template");
            if (templateIt != visualIt->end() && templateIt->is_string() &&
                templateIt->get<std::string>() == id) {
                references.push_back(AssetReference{"card", cardId, "visual.template"});
            }
        }
    }
    if (error) {
        errors.emplace_back("read-error", "cannot scan cards directory: " + error.message(),
                            nlohmann::json{{"file", cardsDir.string()}});
    }
    if (!errors.empty()) return std::unexpected(ApiError(std::move(errors)));
    std::sort(references.begin(), references.end(),
              [](const AssetReference& a, const AssetReference& b) {
                  if (a.id != b.id) return a.id < b.id;
                  return a.field < b.field;
              });
    return references;
}

nlohmann::json detail::templateFileSchema() {
    const nlohmann::json rectSchema = {{"type", "object"},
                                       {"properties",
                                        {{"x", {{"type", "integer"}, {"minimum", 0}}},
                                         {"y", {{"type", "integer"}, {"minimum", 0}}},
                                         {"width", {{"type", "integer"}, {"minimum", 1}}},
                                         {"height", {{"type", "integer"}, {"minimum", 1}}}}},
                                       {"required", {"x", "y", "width", "height"}}};

    const nlohmann::json layerSchema = {
        {"type", "object"},
        {"properties",
         {{"id", {{"type", "string"}, {"maxLength", 64}}},
          {"kind",
           {{"type", "string"},
            {"enum", {"art", "frame", "image", "title", "cost", "effects", "footer"}}}},
          {"rect", rectSchema},
          {"anchor",
           {{"type", "string"},
            {"enum",
             {"top-left", "top", "top-right", "left", "center", "right", "bottom-left", "bottom",
              "bottom-right"}}}},
          {"color", {{"type", "string"}}},
          {"background", {{"type", "string"}}},
          {"font", {{"type", "string"}}},
          {"font_size", {{"type", "integer"}, {"minimum", 1}, {"maximum", 256}}},
          {"align", {{"type", "string"}, {"enum", {"left", "center", "right"}}}},
          {"text", {{"type", "string"}}},
          {"asset", {{"type", "string"}}},
          {"corner_radius", {{"type", "integer"}, {"minimum", 0}, {"maximum", 512}}},
          {"max_lines", {{"type", "integer"}, {"minimum", 1}, {"maximum", 64}}},
          {"line_spacing", {{"type", "integer"}, {"minimum", 0}, {"maximum", 64}}},
          {"fit", {{"type", "string"}, {"enum", {"cover", "contain"}}}}}},
        {"required", {"id", "kind", "rect"}}};

    return nlohmann::json{
        {"$schema", "https://json-schema.org/draft/2020-12/schema"},
        {"$id", "https://voyabon.dev/schema/card-template.json"},
        {"title", "Voyabon card visual template"},
        {"description",
         "A fixed-canvas template under templates/. Layers are ordered; assets and fonts are "
         "referenced by stable id. Cards bind a template and art asset through visual."},
        {"type", "object"},
        {"properties",
         {{"format_version", {{"type", "integer"}, {"minimum", 1}, {"maximum", 1}}},
          {"id",
           {{"type", "string"},
            {"minLength", 1},
            {"maxLength", 64},
            {"pattern", "^[a-z0-9._-]+$"}}},
          {"name", {{"type", "string"}, {"minLength", 1}, {"maxLength", 128}}},
          {"canvas",
           {{"type", "object"},
            {"properties",
             {{"width", {{"type", "integer"}, {"minimum", 64}, {"maximum", 4096}}},
              {"height", {{"type", "integer"}, {"minimum", 64}, {"maximum", 4096}}}}},
            {"required", {"width", "height"}}}},
          {"background", {{"type", "string"}, {"pattern", "^#([0-9a-fA-F]{6}|[0-9a-fA-F]{8})$"}}},
          {"layers",
           {{"type", "array"},
            {"minItems", 1},
            {"maxItems", kMaxTemplateLayers},
            {"items", layerSchema}}}}},
        {"required", {"id", "name", "canvas", "layers"}}};
}

}  // namespace voyabon::api

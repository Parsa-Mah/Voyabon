// voyabon-api - project-wide ID index and reference scan (Q-19).
//
// The index is deliberately tolerant: it scans raw project files so duplicate
// ids and broken references can be reported even when the typed loader refuses
// the project. It never mutates state.
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "internal.hpp"
#include "voyabon/api.hpp"

namespace voyabon::api {
namespace {

namespace fs = std::filesystem;
using core::ErrorRecord;

fs::path displayPath(const fs::path& projectPath, const fs::path& path) {
    const auto relative = path.lexically_relative(projectPath);
    const std::string text = relative.generic_string();
    if (!relative.empty() && text.rfind("..", 0) != 0) return relative;
    return path.lexically_normal();
}

std::expected<nlohmann::json, ErrorRecord> readJsonObject(const fs::path& projectPath,
                                                          const fs::path& file,
                                                          const std::string& kind) {
    const fs::path relative = file.lexically_relative(projectPath);
    auto text = detail::readProjectFileText(projectPath, relative, detail::kMaxProjectTextBytes,
                                             "project-index");
    if (!text.has_value()) {
        const core::ErrorRecord* first = text.error().first();
        const std::string code =
            first != nullptr && first->code == "path-denied" ? "symlink-not-allowed" : "read-error";
        return std::unexpected(ErrorRecord(code, "cannot open " + kind + " file",
                                           nlohmann::json{{"file", file.string()}}));
    }
    nlohmann::json json;
    try {
        json = nlohmann::json::parse(*text);
    } catch (const std::exception& error) {
        return std::unexpected(ErrorRecord(
            "invalid-json", "invalid " + kind + " JSON: " + error.what(),
            nlohmann::json{{"file", file.string()}}));
    }
    if (!json.is_object()) {
        return std::unexpected(ErrorRecord("invalid-type", kind + " file must be a JSON object",
                                           nlohmann::json{{"file", file.string()}}));
    }
    return json;
}

bool hasMetaSuffix(const fs::path& path) {
    static constexpr std::string_view kSuffix = ".meta.json";
    const std::string name = path.filename().string();
    return name.size() > kSuffix.size() &&
           name.compare(name.size() - kSuffix.size(), kSuffix.size(), kSuffix) == 0;
}

struct ScanOutput {
    std::vector<ProjectIndexEntry> entries;
    std::vector<ProjectIndexDuplicate> duplicates;
    std::vector<ErrorRecord> errors;
};

// Scans one project directory. `assetSidecars` switches to recursive
// *.meta.json discovery with the binary path taken from the sidecar `file`.
ScanOutput scanObjects(const fs::path& projectPath, const fs::path& directory,
                       const std::string& kind, bool assetSidecars) {
    ScanOutput output;
    std::error_code error;
    const fs::file_status directoryStatus = fs::symlink_status(directory, error);
    if (!error && directoryStatus.type() == fs::file_type::not_found) return output;
    if (error) return output;
    if (fs::is_symlink(directoryStatus)) {
        output.errors.emplace_back("symlink-not-allowed",
                                   kind + " directory must not be a symlink",
                                   nlohmann::json{{"file", directory.string()}});
        return output;
    }
    if (!fs::is_directory(directoryStatus)) {
        output.errors.emplace_back("invalid-type",
                                   kind + " path is not a directory: " + directory.string(),
                                   nlohmann::json{{"file", directory.string()}});
        return output;
    }

    std::map<std::string, std::vector<ProjectIndexEntry>> byId;
    if (assetSidecars) {
        for (fs::recursive_directory_iterator
                 it(directory, fs::directory_options::skip_permission_denied, error),
             end;
             !error && it != end; it.increment(error)) {
            std::error_code entryError;
            const fs::file_status status = fs::symlink_status(it->path(), entryError);
            if (entryError || fs::is_symlink(status)) continue;
            if (fs::is_directory(status)) {
                if (it->path().filename() == ".cache") it.disable_recursion_pending();
                continue;
            }
            if (!fs::is_regular_file(status)) continue;
            if (!hasMetaSuffix(it->path())) continue;
            auto json = readJsonObject(projectPath, it->path(), "asset sidecar");
            if (!json.has_value()) {
                output.errors.push_back(json.error());
                continue;
            }
            const auto idIt = json->find("id");
            if (idIt == json->end() || !idIt->is_string() || idIt->get<std::string>().empty()) {
                output.errors.emplace_back("invalid-id", "asset sidecar has no string 'id'",
                                           nlohmann::json{{"file", it->path().string()}});
                continue;
            }
            ProjectIndexEntry entry;
            entry.id = idIt->get<std::string>();
            entry.metaFile = displayPath(projectPath, it->path());
            const auto fileIt = json->find("file");
            if (fileIt != json->end() && fileIt->is_string()) {
                entry.file = displayPath(projectPath, fs::path(fileIt->get<std::string>()));
            }
            const auto kindIt = json->find("kind");
            if (kindIt != json->end() && kindIt->is_string()) {
                entry.kind = kindIt->get<std::string>();
            }
            byId[entry.id].push_back(std::move(entry));
        }
    } else {
        for (fs::directory_iterator it(directory, error), end; !error && it != end;
             it.increment(error)) {
            std::error_code entryError;
            const fs::file_status status = fs::symlink_status(it->path(), entryError);
            if (entryError || !fs::is_regular_file(status)) continue;
            if (it->path().extension() != ".json") continue;
            auto json = readJsonObject(projectPath, it->path(), kind);
            if (!json.has_value()) {
                output.errors.push_back(json.error());
                continue;
            }
            const auto idIt = json->find("id");
            if (idIt == json->end() || !idIt->is_string() || idIt->get<std::string>().empty()) {
                output.errors.emplace_back("invalid-id", kind + " file has no string 'id'",
                                           nlohmann::json{{"file", it->path().string()}});
                continue;
            }
            ProjectIndexEntry entry;
            entry.id = idIt->get<std::string>();
            entry.file = displayPath(projectPath, it->path());
            byId[entry.id].push_back(std::move(entry));
        }
    }
    if (error) {
        output.errors.emplace_back("read-error",
                                   "cannot scan " + kind + " directory: " + error.message(),
                                   nlohmann::json{{"file", directory.string()}});
    }

    for (auto& [id, entries] : byId) {
        if (entries.size() > 1) {
            ProjectIndexDuplicate duplicate;
            duplicate.kind = kind;
            duplicate.id = id;
            for (const auto& entry : entries) {
                duplicate.files.push_back(entry.metaFile.empty() ? entry.file : entry.metaFile);
            }
            std::sort(duplicate.files.begin(), duplicate.files.end(),
                      [](const fs::path& a, const fs::path& b) {
                          return a.generic_string() < b.generic_string();
                      });
            output.duplicates.push_back(std::move(duplicate));
        }
        for (auto& entry : entries) output.entries.push_back(std::move(entry));
    }
    std::sort(output.entries.begin(), output.entries.end(),
              [](const ProjectIndexEntry& a, const ProjectIndexEntry& b) {
                  if (a.id != b.id) return a.id < b.id;
                  return a.file.generic_string() < b.file.generic_string();
              });
    std::sort(output.duplicates.begin(), output.duplicates.end(),
              [](const ProjectIndexDuplicate& a, const ProjectIndexDuplicate& b) {
                  if (a.kind != b.kind) return a.kind < b.kind;
                  return a.id < b.id;
              });
    return output;
}

std::set<std::string> idSet(const std::vector<ProjectIndexEntry>& entries) {
    std::set<std::string> ids;
    for (const auto& entry : entries) ids.insert(entry.id);
    return ids;
}

void addReference(std::vector<ProjectIndexReference>& references,
                  const std::set<std::string>& targets, const std::string& sourceKind,
                  const std::string& sourceId, const std::string& field,
                  const std::string& targetKind, const std::string& targetId) {
    if (targetId.empty()) return;
    ProjectIndexReference reference;
    reference.kind = sourceKind;
    reference.id = sourceId;
    reference.field = field;
    reference.targetKind = targetKind;
    reference.targetId = targetId;
    reference.resolved = targets.count(targetId) > 0;
    references.push_back(std::move(reference));
}

void sortReferences(std::vector<ProjectIndexReference>& references) {
    std::sort(references.begin(), references.end(),
              [](const ProjectIndexReference& a, const ProjectIndexReference& b) {
                  if (a.kind != b.kind) return a.kind < b.kind;
                  if (a.id != b.id) return a.id < b.id;
                  if (a.field != b.field) return a.field < b.field;
                  if (a.targetKind != b.targetKind) return a.targetKind < b.targetKind;
                  return a.targetId < b.targetId;
              });
    references.erase(std::unique(references.begin(), references.end(),
                                 [](const ProjectIndexReference& a,
                                    const ProjectIndexReference& b) {
                                     return a.kind == b.kind && a.id == b.id &&
                                            a.field == b.field &&
                                            a.targetKind == b.targetKind &&
                                            a.targetId == b.targetId;
                                 }),
                     references.end());
}

std::string objectId(const nlohmann::json& json, const fs::path& file) {
    const auto idIt = json.find("id");
    if (idIt != json.end() && idIt->is_string()) return idIt->get<std::string>();
    return file.stem().string();
}

void collectCardReferences(const fs::path& projectPath,
                           const std::set<std::string>& assetIds,
                           const std::set<std::string>& templateIds,
                           std::vector<ProjectIndexReference>& references,
                           std::vector<ErrorRecord>& errors) {
    const fs::path cardsDir = projectPath / "cards";
    std::error_code error;
    if (!fs::is_directory(cardsDir, error) || error) return;
    for (fs::directory_iterator it(cardsDir, error), end; !error && it != end;
         it.increment(error)) {
        std::error_code entryError;
        const fs::file_status status = fs::symlink_status(it->path(), entryError);
        if (entryError || !fs::is_regular_file(status) || it->path().extension() != ".json")
            continue;
        auto json = readJsonObject(projectPath, it->path(), "card");
        if (!json.has_value()) {
            errors.push_back(json.error());
            continue;
        }
        const std::string id = objectId(*json, it->path());
        const auto visualIt = json->find("visual");
        if (visualIt == json->end() || !visualIt->is_object()) continue;
        if (const auto artIt = visualIt->find("art");
            artIt != visualIt->end() && artIt->is_string()) {
            addReference(references, assetIds, "card", id, "visual.art", "asset",
                         artIt->get<std::string>());
        }
        if (const auto templateIt = visualIt->find("template");
            templateIt != visualIt->end() && templateIt->is_string()) {
            addReference(references, templateIds, "card", id, "visual.template", "template",
                         templateIt->get<std::string>());
        }
        const auto overridesIt = visualIt->find("overrides");
        if (overridesIt == visualIt->end() || !overridesIt->is_object()) continue;
        for (const auto& [layerId, overrides] : overridesIt->items()) {
            if (!overrides.is_object()) continue;
            for (const char* key : {"asset", "font"}) {
                const auto value = overrides.find(key);
                if (value == overrides.end() || !value->is_string()) continue;
                addReference(references, assetIds, "card", id,
                             "visual.overrides." + layerId + "." + key, "asset",
                             value->get<std::string>());
            }
        }
    }
    if (error) {
        errors.emplace_back("read-error", "cannot scan cards directory: " + error.message(),
                            nlohmann::json{{"file", cardsDir.string()}});
    }
}

void collectDeckReferences(const fs::path& projectPath,
                           const std::set<std::string>& cardIds,
                           std::vector<ProjectIndexReference>& references,
                           std::vector<ErrorRecord>& errors) {
    const fs::path decksDir = projectPath / "decks";
    std::error_code error;
    if (!fs::is_directory(decksDir, error) || error) return;
    for (fs::directory_iterator it(decksDir, error), end; !error && it != end;
         it.increment(error)) {
        std::error_code entryError;
        const fs::file_status status = fs::symlink_status(it->path(), entryError);
        if (entryError || !fs::is_regular_file(status) || it->path().extension() != ".json")
            continue;
        auto json = readJsonObject(projectPath, it->path(), "deck");
        if (!json.has_value()) {
            errors.push_back(json.error());
            continue;
        }
        const std::string id = objectId(*json, it->path());
        for (const char* field : {"cards", "sideboard"}) {
            const auto entriesIt = json->find(field);
            if (entriesIt == json->end() || !entriesIt->is_array()) continue;
            for (std::size_t index = 0; index < entriesIt->size(); ++index) {
                const auto& entry = (*entriesIt)[index];
                if (!entry.is_object()) continue;
                const auto cardIt = entry.find("card");
                if (cardIt == entry.end() || !cardIt->is_string()) continue;
                addReference(references, cardIds, "deck", id,
                             std::string(field) + "[" + std::to_string(index) + "].card", "card",
                             cardIt->get<std::string>());
            }
        }
    }
    if (error) {
        errors.emplace_back("read-error", "cannot scan decks directory: " + error.message(),
                            nlohmann::json{{"file", decksDir.string()}});
    }
}

void collectTemplateReferences(const fs::path& projectPath,
                               const std::set<std::string>& assetIds,
                               std::vector<ProjectIndexReference>& references,
                               std::vector<ErrorRecord>& errors) {
    const fs::path templatesDir = projectPath / "templates";
    std::error_code error;
    if (!fs::is_directory(templatesDir, error) || error) return;
    for (fs::directory_iterator it(templatesDir, error), end; !error && it != end;
         it.increment(error)) {
        std::error_code entryError;
        const fs::file_status status = fs::symlink_status(it->path(), entryError);
        if (entryError || !fs::is_regular_file(status) || it->path().extension() != ".json")
            continue;
        auto json = readJsonObject(projectPath, it->path(), "template");
        if (!json.has_value()) {
            errors.push_back(json.error());
            continue;
        }
        const std::string id = objectId(*json, it->path());
        const auto layersIt = json->find("layers");
        if (layersIt == json->end() || !layersIt->is_array()) continue;
        for (std::size_t index = 0; index < layersIt->size(); ++index) {
            const auto& layer = (*layersIt)[index];
            if (!layer.is_object()) continue;
            for (const char* key : {"asset", "font"}) {
                const auto value = layer.find(key);
                if (value == layer.end() || !value->is_string()) continue;
                addReference(references, assetIds, "template", id,
                             "layers[" + std::to_string(index) + "]." + key, "asset",
                             value->get<std::string>());
            }
        }
    }
    if (error) {
        errors.emplace_back("read-error", "cannot scan templates directory: " + error.message(),
                            nlohmann::json{{"file", templatesDir.string()}});
    }
}

void collectDuelReferences(const fs::path& projectPath,
                           const std::set<std::string>& deckIds,
                           std::vector<ProjectIndexReference>& references,
                           std::vector<ErrorRecord>& errors) {
    const fs::path file = projectPath / "duel.json";
    std::error_code existsError;
    if (!fs::exists(file, existsError) || existsError) return;
    auto json = readJsonObject(projectPath, file, "duel config");
    if (!json.has_value()) {
        errors.push_back(json.error());
        return;
    }
    const auto decksIt = json->find("deck_ids");
    if (decksIt == json->end() || !decksIt->is_array()) return;
    for (std::size_t index = 0; index < decksIt->size(); ++index) {
        const auto& deck = (*decksIt)[index];
        if (!deck.is_string()) continue;
        addReference(references, deckIds, "duel", "duel",
                     "deck_ids[" + std::to_string(index) + "]", "deck",
                     deck.get<std::string>());
    }
}

void readProjectHeader(const fs::path& projectPath, ProjectIndex& index) {
    auto json = readJsonObject(projectPath, projectPath / "project.json", "project");
    if (!json.has_value()) {
        index.errors.push_back(json.error());
        return;
    }
    index.project = json->value("name", std::string{});
    index.version = json->value("version", std::string{});
}

}  // namespace

nlohmann::json ProjectIndexEntry::toJSON() const {
    nlohmann::json json{{"id", id}, {"file", file.generic_string()}};
    if (!metaFile.empty()) json["meta_file"] = metaFile.generic_string();
    if (!kind.empty()) json["kind"] = kind;
    return json;
}

nlohmann::json ProjectIndexDuplicate::toJSON() const {
    nlohmann::json filesJson = nlohmann::json::array();
    for (const auto& file : files) filesJson.push_back(file.generic_string());
    return nlohmann::json{{"kind", kind}, {"id", id}, {"files", std::move(filesJson)}};
}

nlohmann::json ProjectIndexReference::toJSON() const {
    return nlohmann::json{{"kind", kind},         {"id", id},
                          {"field", field},       {"target_kind", targetKind},
                          {"target_id", targetId}, {"resolved", resolved}};
}

bool ProjectIndex::ok() const {
    if (!duplicates.empty() || !errors.empty()) return false;
    for (const auto& reference : references) {
        if (!reference.resolved) return false;
    }
    return true;
}

nlohmann::json ProjectIndex::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["project"] = project;
    json["version"] = version;
    const auto entriesJson = [](const std::vector<ProjectIndexEntry>& entries) {
        nlohmann::json array = nlohmann::json::array();
        for (const auto& entry : entries) array.push_back(entry.toJSON());
        return array;
    };
    json["cards"] = entriesJson(cards);
    json["decks"] = entriesJson(decks);
    json["assets"] = entriesJson(assets);
    json["templates"] = entriesJson(templates);
    nlohmann::json duplicatesJson = nlohmann::json::array();
    for (const auto& duplicate : duplicates) duplicatesJson.push_back(duplicate.toJSON());
    json["duplicates"] = std::move(duplicatesJson);
    nlohmann::json referencesJson = nlohmann::json::array();
    for (const auto& reference : references) referencesJson.push_back(reference.toJSON());
    json["references"] = std::move(referencesJson);
    nlohmann::json errorsJson = nlohmann::json::array();
    for (const auto& error : errors) errorsJson.push_back(error.toJSON());
    json["errors"] = std::move(errorsJson);
    json["ok"] = ok();
    json["valid"] = ok();
    return json;
}

Result<ProjectIndex> Client::projectIndex() const {
    ProjectIndex index;
    readProjectHeader(projectPath_, index);

    auto cards = scanObjects(projectPath_, projectPath_ / "cards", "card", false);
    auto decks = scanObjects(projectPath_, projectPath_ / "decks", "deck", false);
    auto assets = scanObjects(projectPath_, projectPath_ / "assets", "asset", true);
    auto templates = scanObjects(projectPath_, projectPath_ / "templates", "template", false);

    index.cards = std::move(cards.entries);
    index.decks = std::move(decks.entries);
    index.assets = std::move(assets.entries);
    index.templates = std::move(templates.entries);
    for (auto* part : {&cards, &decks, &assets, &templates}) {
        index.duplicates.insert(index.duplicates.end(), part->duplicates.begin(),
                                part->duplicates.end());
        index.errors.insert(index.errors.end(), part->errors.begin(), part->errors.end());
    }
    std::sort(index.duplicates.begin(), index.duplicates.end(),
              [](const ProjectIndexDuplicate& a, const ProjectIndexDuplicate& b) {
                  if (a.kind != b.kind) return a.kind < b.kind;
                  return a.id < b.id;
              });

    const auto cardIds = idSet(index.cards);
    const auto deckIds = idSet(index.decks);
    const auto assetIds = idSet(index.assets);
    const auto templateIds = idSet(index.templates);

    collectCardReferences(projectPath_, assetIds, templateIds, index.references, index.errors);
    collectDeckReferences(projectPath_, cardIds, index.references, index.errors);
    collectTemplateReferences(projectPath_, assetIds, index.references, index.errors);
    collectDuelReferences(projectPath_, deckIds, index.references, index.errors);
    sortReferences(index.references);

    // Malformed files are findings, not a failed scan: callers inspect
    // errors/duplicates/references via ok().
    return index;
}

}  // namespace voyabon::api

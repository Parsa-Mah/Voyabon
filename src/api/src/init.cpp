// voyabon-api - project scaffolding (Phase 10 P10.2).
//
// `initProject()` writes the minimal valid, playable project tree used by
// `voyabon init <dir>`:
//   project.json, match_config.json, duel.json, cards/strike.json,
//   decks/starter.json
// It is a typed API operation so scaffolding does not bypass the single
// mutation path. Existing non-empty directories are never overwritten.
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "internal.hpp"
#include "voyabon/api.hpp"
#include "voyabon/platform.hpp"

namespace voyabon::api {
namespace {

namespace fs = std::filesystem;

ApiError initError(std::string code, std::string message, nlohmann::json context = {}) {
    return ApiError::make(std::move(code), std::move(message), std::move(context));
}

Result<void> writeProjectFile(const fs::path& root, const fs::path& relative,
                              const nlohmann::json& document) {
    std::string text;
    try {
        text = document.dump(2) + "\n";
    } catch (const std::exception& e) {
        return std::unexpected(initError("serialize-error",
                                         std::string("cannot serialize ") +
                                             relative.generic_string() + ": " + e.what(),
                                         nlohmann::json{{"file", relative.generic_string()}}));
    }
    auto written = detail::writeFileAtomic(root / relative, text);
    if (!written.has_value()) return std::unexpected(written.error());
    return {};
}

std::string defaultProjectName(const fs::path& directory) {
    const std::string name = platform::pathToUtf8(directory.lexically_normal().filename());
    if (name.empty() || name == "." || name == "..") return "Voyabon Project";
    return name;
}

}  // namespace

nlohmann::json InitResult::toJSON() const {
    nlohmann::json filesJson = nlohmann::json::array();
    for (const auto& file : files) filesJson.push_back(file.generic_string());
    return nlohmann::json{{"valid", true},
                          {"directory", platform::pathToUtf8(directory)},
                          {"name", name},
                          {"version", version},
                          {"files", std::move(filesJson)}};
}

Result<InitResult> initProject(const std::filesystem::path& directory, const std::string& name) {
    if (directory.empty()) {
        return std::unexpected(initError(
            "invalid-argument", "init requires a target directory",
            nlohmann::json{{"field", "directory"}}));
    }

    std::error_code statusError;
    const fs::file_status targetStatus = fs::symlink_status(directory, statusError);
    if (statusError && statusError != std::errc::no_such_file_or_directory) {
        return std::unexpected(initError(
            "invalid-path", "cannot inspect init target directory: " + statusError.message(),
            nlohmann::json{{"path", directory.generic_string()}}));
    }
    const bool targetExists =
        !statusError && targetStatus.type() != fs::file_type::not_found;
    if (targetExists) {
        if (fs::is_symlink(targetStatus)) {
            return std::unexpected(initError(
                "symlink-not-allowed", "init target must not be a symlink",
                nlohmann::json{{"path", directory.generic_string()}}));
        }
        if (!fs::is_directory(targetStatus)) {
            return std::unexpected(initError(
                "invalid-path", "init target exists and is not a directory",
                nlohmann::json{{"path", directory.generic_string()}}));
        }
        fs::directory_iterator it(directory, statusError);
        if (statusError) {
            return std::unexpected(initError(
                "invalid-path", "cannot read init target directory: " + statusError.message(),
                nlohmann::json{{"path", directory.generic_string()}}));
        }
        if (it != fs::directory_iterator()) {
            return std::unexpected(initError(
                "already-exists", "init target directory is not empty",
                nlohmann::json{{"path", directory.generic_string()}}));
        }
    }

    std::string projectName = name;
    if (projectName.empty()) projectName = defaultProjectName(directory);
    if (projectName.empty()) {
        return std::unexpected(initError(
            "invalid-argument", "project name must not be empty",
            nlohmann::json{{"field", "name"}}));
    }

    const std::string projectVersion = "0.1.0";
    const std::string cardId = "strike";
    const std::string deckId = "starter";

    const nlohmann::json projectJson{{"format_version", core::kProjectFormatVersion},
                                     {"name", projectName},
                                     {"version", projectVersion}};
    const nlohmann::json matchConfigJson{{"players", 2}, {"max_ticks", 32}};
    const nlohmann::json duelJson{{"hp", 20},
                                  {"starting_hand", 4},
                                  {"draw_per_turn", 1},
                                  {"starting_mana", 1},
                                  {"mana_per_turn", 1},
                                  {"mana_cap", 10},
                                  {"deck_ids", nlohmann::json::array({deckId, deckId})}};
    core::CardDefinition starter{cardId, "Strike", 1,
                                 {core::EffectRecord("damage", nlohmann::json{{"amount", 2}})}};
    const nlohmann::json cardJson = starter.toJSON();
    const nlohmann::json deckJson{
        {"id", deckId},
        {"cards", nlohmann::json::array(
                      {{{"card", cardId}, {"quantity", 10}}})}};

    auto created = platform::ensurePrivateDirectory(directory);
    if (!created.has_value()) {
        return std::unexpected(initError(
            "write-error", "cannot create project directory: " + created.error().message,
            nlohmann::json{{"path", directory.generic_string()},
                           {"error", created.error().message}}));
    }

    const std::vector<std::pair<fs::path, const nlohmann::json*>> documents = {
        {fs::path("project.json"), &projectJson},
        {fs::path("match_config.json"), &matchConfigJson},
        {fs::path("duel.json"), &duelJson},
        {fs::path("cards") / (cardId + ".json"), &cardJson},
        {fs::path("decks") / (deckId + ".json"), &deckJson},
    };
    InitResult result;
    for (const auto& [relative, document] : documents) {
        auto written = writeProjectFile(directory, relative, *document);
        if (!written.has_value()) return std::unexpected(written.error());
        result.files.push_back(relative);
    }

    const Client client(directory);
    auto valid = client.requireValid();
    if (!valid.has_value()) return std::unexpected(valid.error());

    result.directory = directory;
    result.name = projectName;
    result.version = projectVersion;
    return result;
}

}  // namespace voyabon::api

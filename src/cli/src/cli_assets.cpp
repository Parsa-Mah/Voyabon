// voyabon-cli - card template and asset commands.
#include "cli_internal.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/api.hpp"

namespace voyabon::cli {

std::optional<voyabon::api::CardTemplate> readTemplateFile(const std::string& path,
                                                           std::string& error) {
    std::error_code fileError;
    const auto size = std::filesystem::file_size(path, fileError);
    if (fileError || size > 8ull * 1024ull * 1024ull) {
        error = fileError ? "cannot stat template file: " + path
                          : "template file exceeds the 8 MiB limit";
        return std::nullopt;
    }
    std::ifstream in(path);
    if (!in.is_open()) {
        error = "cannot open template file: " + path;
        return std::nullopt;
    }
    nlohmann::json json;
    try {
        in >> json;
    } catch (const std::exception& exception) {
        error = std::string("invalid template JSON: ") + exception.what();
        return std::nullopt;
    }
    auto parsed = voyabon::api::CardTemplate::fromJSON(json);
    if (!parsed.has_value()) {
        error = parsed.error().message;
        return std::nullopt;
    }
    return *parsed;
}

int templateCommand(const std::string& projectPath, const std::string& subcommand,
                    const std::map<std::string, std::string>& values, bool force,
                    const std::vector<std::string>& allowedOptions) {
    for (const auto& [key, value] : values) {
        (void)value;
        bool allowed = false;
        for (const auto& name : allowedOptions) {
            if (key == name) {
                allowed = true;
                break;
            }
        }
        if (!allowed) {
            std::cout << "error: unknown template option '--" << key << "'\n";
            return 2;
        }
    }

    voyabon::api::Client client(projectPath);
    const auto valueFor = [&](const std::string& key) -> std::optional<std::string> {
        auto it = values.find(key);
        if (it == values.end()) return std::nullopt;
        return it->second;
    };

    if (subcommand == "list") {
        auto templates = client.listTemplates();
        if (!templates.has_value()) {
            std::cout << errorOutput(templates.error()).dump(2) << std::endl;
            return 1;
        }
        nlohmann::json output{{"valid", true}, {"templates", nlohmann::json::array()}};
        for (const auto& view : *templates)
            output["templates"].push_back(view.toJSON());
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    const auto id = valueFor("id");
    if ((subcommand == "get" || subcommand == "delete" || subcommand == "references") &&
        (!id.has_value() || id->empty())) {
        std::cout << "error: template " << subcommand << " requires --id\n";
        return 2;
    }

    if (subcommand == "get") {
        auto cardTemplate = client.getTemplate(*id);
        if (!cardTemplate.has_value()) {
            std::cout << errorOutput(cardTemplate.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"template", cardTemplate->toJSON()}}.dump(2)
                  << std::endl;
        return 0;
    }

    if (subcommand == "create" || subcommand == "update") {
        auto file = valueFor("file");
        if (!file.has_value() || file->empty()) {
            std::cout << "error: template " << subcommand << " requires --file\n";
            return 2;
        }
        std::string error;
        auto parsed = readTemplateFile(*file, error);
        if (!parsed.has_value()) {
            std::cout
                << errorOutput(voyabon::api::ApiError::make("invalid-template", error)).dump(2)
                << std::endl;
            return 1;
        }
        if (subcommand == "create") {
            auto created = client.createTemplate(*parsed);
            if (!created.has_value()) {
                std::cout << errorOutput(created.error()).dump(2) << std::endl;
                return 1;
            }
            std::cout << nlohmann::json{{"valid", true}, {"template", created->toJSON()}}.dump(2)
                      << std::endl;
        } else {
            auto updated = client.updateTemplate(*parsed, valueFor("etag"));
            if (!updated.has_value()) {
                std::cout << errorOutput(updated.error()).dump(2) << std::endl;
                return 1;
            }
            std::cout << nlohmann::json{{"valid", true}, {"template", updated->toJSON()}}.dump(2)
                      << std::endl;
        }
        return 0;
    }

    if (subcommand == "delete") {
        auto removed = client.deleteTemplate(*id, force, valueFor("etag"));
        if (!removed.has_value()) {
            std::cout << errorOutput(removed.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"deleted", *id}}.dump(2) << std::endl;
        return 0;
    }

    if (subcommand == "references") {
        auto references = client.templateReferences(*id);
        if (!references.has_value()) {
            std::cout << errorOutput(references.error()).dump(2) << std::endl;
            return 1;
        }
        nlohmann::json output{
            {"valid", true}, {"id", *id}, {"references", nlohmann::json::array()}};
        for (const auto& reference : *references) {
            output["references"].push_back(reference.toJSON());
        }
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    std::cout << "error: unknown template subcommand '" << subcommand << "'\n";
    printUsage();
    return 2;
}

int assetCommand(const std::string& projectPath, const std::string& subcommand,
                 const std::map<std::string, std::string>& values, bool force,
                 const std::vector<std::string>& allowedOptions) {
    for (const auto& [key, value] : values) {
        (void)value;
        bool allowed = false;
        for (const auto& name : allowedOptions) {
            if (key == name) {
                allowed = true;
                break;
            }
        }
        if (!allowed) {
            std::cout << "error: unknown asset option '--" << key << "'\n";
            return 2;
        }
    }

    voyabon::api::Client client(projectPath);
    const auto valueFor = [&](const std::string& key) -> std::optional<std::string> {
        auto it = values.find(key);
        if (it == values.end()) return std::nullopt;
        return it->second;
    };

    if (subcommand == "list") {
        auto assets = client.listAssets();
        if (!assets.has_value()) {
            std::cout << errorOutput(assets.error()).dump(2) << std::endl;
            return 1;
        }
        nlohmann::json output{{"valid", true}, {"assets", nlohmann::json::array()}};
        for (const auto& view : *assets)
            output["assets"].push_back(view.toJSON());
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    const auto id = valueFor("id");
    if (!id.has_value() || id->empty()) {
        std::cout << "error: asset " << subcommand << " requires --id\n";
        return 2;
    }

    if (subcommand == "get") {
        auto asset = client.getAsset(*id);
        if (!asset.has_value()) {
            std::cout << errorOutput(asset.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"asset", asset->toJSON()}}.dump(2)
                  << std::endl;
        return 0;
    }

    if (subcommand == "import") {
        auto source = valueFor("source");
        if (!source.has_value() || source->empty()) {
            std::cout << "error: asset import requires --source\n";
            return 2;
        }
        voyabon::api::AssetImportOptions options;
        if (id.has_value()) options.id = *id;
        if (auto tags = valueFor("tags"); tags.has_value()) options.tags = splitTags(*tags);
        if (auto license = valueFor("license"); license.has_value()) options.license = *license;
        if (auto note = valueFor("source-note"); note.has_value()) options.source = *note;
        auto asset = client.importAsset(*source, options);
        if (!asset.has_value()) {
            std::cout << errorOutput(asset.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"asset", asset->toJSON()}}.dump(2)
                  << std::endl;
        return 0;
    }

    if (subcommand == "update") {
        voyabon::api::AssetMetadataPatch patch;
        if (auto tags = valueFor("tags"); tags.has_value()) patch.tags = splitTags(*tags);
        if (auto license = valueFor("license"); license.has_value()) patch.license = *license;
        if (auto note = valueFor("source-note"); note.has_value()) patch.source = *note;
        auto asset = client.updateAsset(*id, patch, valueFor("etag"));
        if (!asset.has_value()) {
            std::cout << errorOutput(asset.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"asset", asset->toJSON()}}.dump(2)
                  << std::endl;
        return 0;
    }

    if (subcommand == "reimport") {
        auto source = valueFor("source");
        if (!source.has_value() || source->empty()) {
            std::cout << "error: asset reimport requires --source\n";
            return 2;
        }
        auto asset = client.reimportAsset(*id, *source, valueFor("etag"));
        if (!asset.has_value()) {
            std::cout << errorOutput(asset.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"asset", asset->toJSON()}}.dump(2)
                  << std::endl;
        return 0;
    }

    if (subcommand == "delete") {
        auto removed = client.deleteAsset(*id, force, valueFor("etag"));
        if (!removed.has_value()) {
            std::cout << errorOutput(removed.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"deleted", *id}}.dump(2) << std::endl;
        return 0;
    }

    if (subcommand == "references") {
        auto references = client.assetReferences(*id);
        if (!references.has_value()) {
            std::cout << errorOutput(references.error()).dump(2) << std::endl;
            return 1;
        }
        nlohmann::json output{
            {"valid", true}, {"id", *id}, {"references", nlohmann::json::array()}};
        for (const auto& reference : *references) {
            output["references"].push_back(reference.toJSON());
        }
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    if (subcommand == "thumbnail") {
        std::uint32_t size = 128;
        if (auto sizeText = valueFor("size");
            sizeText.has_value() && !parseUint32(*sizeText, size)) {
            std::cout << "error: --size must be an integer\n";
            return 2;
        }
        auto thumbnail = client.thumbnail(*id, size);
        if (!thumbnail.has_value()) {
            std::cout << errorOutput(thumbnail.error()).dump(2) << std::endl;
            return 1;
        }
        std::cout << nlohmann::json{{"valid", true}, {"thumbnail", thumbnail->toJSON()}}.dump(2)
                  << std::endl;
        return 0;
    }

    std::cout << "error: unknown asset subcommand '" << subcommand << "'\n";
    printUsage();
    return 2;
}

}  // namespace voyabon::cli

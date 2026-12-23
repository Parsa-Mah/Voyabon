// voyabon-cli - diff, merge, history, and export commands.
#include "cli_internal.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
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
#include "voyabon/platform.hpp"
#include "voyabon/service.hpp"

namespace voyabon::cli {

int diffCommand(const std::string& projectPath, const std::map<std::string, std::string>& values) {
    const std::vector<std::string> allowed = {"token", "socket", "listen", "path",  "from",
                                              "to",    "left",   "right",  "format"};
    for (const auto& [key, unused] : values) {
        (void)unused;
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
            std::cout << "error: unknown diff option '--" << key << "'\n";
            return 2;
        }
    }
    const auto valueFor = [&](const std::string& key) -> std::optional<std::string> {
        const auto found = values.find(key);
        if (found == values.end()) return std::nullopt;
        return found->second;
    };
    const auto path = valueFor("path");
    const auto left = valueFor("left");
    const auto right = valueFor("right");
    if (path.has_value() == (left.has_value() || right.has_value())) {
        std::cout << "error: diff requires either --path or both --left and --right\n";
        return 2;
    }
    if (left.has_value() != right.has_value()) {
        std::cout << "error: diff requires both --left and --right\n";
        return 2;
    }
    const std::string format = valueFor("format").value_or("json");
    if (format != "json" && format != "text") {
        std::cout << "error: --format must be json or text\n";
        return 2;
    }
    const std::string token = serviceTokenFor(values);
    if (token.empty()) {
        std::cout << "error: diff requires --token or VOYABON_TOKEN\n";
        return 2;
    }
    const auto endpoint = endpointFor(projectPath, values);
    if (!endpoint.valid) {
        std::cout << "error: --listen must be HOST:PORT with a valid port\n";
        return 2;
    }
    voyabon::service::ClientOptions options;
    options.socketPath = endpoint.socket;
    options.host = endpoint.host;
    options.port = endpoint.port;
    voyabon::service::Client client(options);
    auto connected = client.connect();
    if (!connected.has_value()) {
        std::cout << serviceErrorOutput(connected.error()).dump(2) << std::endl;
        return 1;
    }
    auto hello = client.hello(token, "voyabon-cli");
    if (!hello.has_value()) {
        std::cout << serviceErrorOutput(hello.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json params = nlohmann::json::object();
    std::string method;
    if (path.has_value()) {
        method = "object.diff";
        params["path"] = *path;
        if (auto from = valueFor("from"); from.has_value()) params["from"] = *from;
        if (auto to = valueFor("to"); to.has_value()) params["to"] = *to;
    } else {
        method = "project.diff";
        params["left"] = *left;
        params["right"] = *right;
    }
    auto result = client.call(method, params);
    if (!result.has_value()) {
        std::cout << serviceErrorOutput(result.error()).dump(2) << std::endl;
        return 1;
    }

    if (format == "json") {
        nlohmann::json output = *result;
        output["valid"] = true;
        output["method"] = method;
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    std::cout << "changed: " << (result->value("changed", false) ? "true" : "false") << "\n";
    if (result->contains("lines") && result->at("lines").is_array()) {
        for (const auto& line : result->at("lines")) {
            const std::string op = line.value("op", std::string());
            const std::string text = line.value("text", std::string());
            if (op == "add") {
                std::cout << "+ " << text << "\n";
            } else if (op == "remove") {
                std::cout << "- " << text << "\n";
            } else {
                std::cout << "  " << text << "\n";
            }
        }
    }
    if (result->contains("json_changes") && result->at("json_changes").is_array()) {
        for (const auto& change : result->at("json_changes")) {
            std::cout << "~ " << change.value("op", std::string()) << " "
                      << change.value("path", std::string());
            if (change.contains("before")) std::cout << " before=" << change.at("before").dump();
            if (change.contains("after")) std::cout << " after=" << change.at("after").dump();
            std::cout << "\n";
        }
    }
    return 0;
}

int mergeCommand(const std::string& projectPath, const std::map<std::string, std::string>& values) {
    const std::vector<std::string> allowed = {"base",  "local",  "remote", "path",
                                              "token", "socket", "listen"};
    for (const auto& [key, unused] : values) {
        (void)unused;
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
            std::cout << "error: unknown merge option '--" << key << "'\n";
            return 2;
        }
    }
    const auto valueFor = [&](const std::string& key) -> std::optional<std::string> {
        const auto found = values.find(key);
        if (found == values.end()) return std::nullopt;
        return found->second;
    };
    const auto basePath = valueFor("base");
    const auto localPath = valueFor("local");
    if (!basePath.has_value() || !localPath.has_value()) {
        std::cout << "error: merge requires --base FILE and --local FILE\n";
        return 2;
    }
    const auto remotePath = valueFor("remote");
    const auto documentPath = valueFor("path");
    if (remotePath.has_value() == documentPath.has_value()) {
        std::cout << "error: merge requires either --remote FILE or --path PATH\n";
        return 2;
    }

    std::string fileError;
    auto base = readJsonFile(*basePath, fileError);
    if (!base.has_value()) {
        std::cout << "error: " << fileError << "\n";
        return 2;
    }
    auto local = readJsonFile(*localPath, fileError);
    if (!local.has_value()) {
        std::cout << "error: " << fileError << "\n";
        return 2;
    }

    nlohmann::json result;
    if (remotePath.has_value()) {
        auto remote = readJsonFile(*remotePath, fileError);
        if (!remote.has_value()) {
            std::cout << "error: " << fileError << "\n";
            return 2;
        }
        auto merged = voyabon::api::mergeJsonDocuments(*base, *local, *remote);
        if (!merged.has_value()) {
            std::cout << errorOutput(merged.error()).dump(2) << std::endl;
            return 1;
        }
        result = merged->toJSON();
        result["mode"] = "local";
    } else {
        const std::string token = serviceTokenFor(values);
        if (token.empty()) {
            std::cout << "error: service merge requires --token or VOYABON_TOKEN\n";
            return 2;
        }
        const auto endpoint = endpointFor(projectPath, values);
        if (!endpoint.valid) {
            std::cout << "error: --listen must be HOST:PORT with a valid port\n";
            return 2;
        }
        voyabon::service::ClientOptions options;
        options.socketPath = endpoint.socket;
        options.host = endpoint.host;
        options.port = endpoint.port;
        voyabon::service::Client client(options);
        auto connected = client.connect();
        if (!connected.has_value()) {
            std::cout << serviceErrorOutput(connected.error()).dump(2) << std::endl;
            return 1;
        }
        auto hello = client.hello(token, "voyabon-cli");
        if (!hello.has_value()) {
            std::cout << serviceErrorOutput(hello.error()).dump(2) << std::endl;
            return 1;
        }
        auto response = client.call(
            "project.mergePreview",
            nlohmann::json{{"path", *documentPath}, {"base", *base}, {"local", *local}});
        if (!response.has_value()) {
            std::cout << serviceErrorOutput(response.error()).dump(2) << std::endl;
            return 1;
        }
        result = *response;
        result["mode"] = "service";
    }

    const bool clean = result.value("clean", false);
    result["valid"] = clean;
    std::cout << result.dump(2) << std::endl;
    return clean ? 0 : 1;
}

int historyCommand(const std::string& projectPath,
                   const std::map<std::string, std::string>& values) {
    const std::vector<std::string> allowed = {"path",      "asset", "limit",  "before", "format",
                                              "audit-log", "token", "socket", "listen"};
    for (const auto& [key, unused] : values) {
        (void)unused;
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
            std::cout << "error: unknown history option '--" << key << "'\n";
            return 2;
        }
    }
    const auto valueFor = [&](const std::string& key) -> std::optional<std::string> {
        const auto found = values.find(key);
        if (found == values.end()) return std::nullopt;
        return found->second;
    };
    const auto path = valueFor("path");
    const auto asset = valueFor("asset");
    if (path.has_value() && asset.has_value()) {
        std::cout << "error: history accepts either --path or --asset, not both\n";
        return 2;
    }
    if (path.has_value() && path->empty()) {
        std::cout << "error: --path must not be empty\n";
        return 2;
    }
    if (asset.has_value() && asset->empty()) {
        std::cout << "error: --asset must not be empty\n";
        return 2;
    }
    const std::string format = valueFor("format").value_or("json");
    if (format != "json" && format != "text") {
        std::cout << "error: --format must be json or text\n";
        return 2;
    }

    voyabon::service::DocumentHistoryQuery query;
    query.path = path.value_or("");
    query.asset = asset.value_or("");
    if (const auto limitText = valueFor("limit"); limitText.has_value()) {
        std::uint32_t limit = 0;
        if (!parseUint32(*limitText, limit) || limit < 1 ||
            limit > voyabon::service::kMaxDocumentHistoryEntries) {
            std::cout << "error: --limit must be 1.."
                      << voyabon::service::kMaxDocumentHistoryEntries << "\n";
            return 2;
        }
        query.limit = limit;
    }
    if (const auto beforeText = valueFor("before"); beforeText.has_value()) {
        if (!parseUint64(*beforeText, query.before) || query.before == 0) {
            std::cout << "error: --before must be a positive sequence number\n";
            return 2;
        }
    }

    const bool serviceMode =
        values.contains("token") || values.contains("socket") || values.contains("listen");
    nlohmann::json output;
    if (serviceMode) {
        if (values.contains("audit-log")) {
            std::cout << "error: --audit-log is only valid in local mode\n";
            return 2;
        }
        const std::string token = serviceTokenFor(values);
        if (token.empty()) {
            std::cout << "error: service history requires --token or VOYABON_TOKEN\n";
            return 2;
        }
        const auto endpoint = endpointFor(projectPath, values);
        if (!endpoint.valid) {
            std::cout << "error: --listen must be HOST:PORT with a valid port\n";
            return 2;
        }
        voyabon::service::ClientOptions options;
        options.socketPath = endpoint.socket;
        options.host = endpoint.host;
        options.port = endpoint.port;
        voyabon::service::Client client(options);
        auto connected = client.connect();
        if (!connected.has_value()) {
            std::cout << serviceErrorOutput(connected.error()).dump(2) << std::endl;
            return 1;
        }
        auto hello = client.hello(token, "voyabon-cli");
        if (!hello.has_value()) {
            std::cout << serviceErrorOutput(hello.error()).dump(2) << std::endl;
            return 1;
        }
        nlohmann::json params = nlohmann::json::object();
        if (!query.path.empty()) params["path"] = query.path;
        if (!query.asset.empty()) params["asset"] = query.asset;
        if (query.before != 0) params["before"] = query.before;
        if (query.limit != voyabon::service::kDefaultDocumentHistoryEntries) {
            params["limit"] = query.limit;
        }
        auto result = client.call("project.history", params);
        if (!result.has_value()) {
            std::cout << serviceErrorOutput(result.error()).dump(2) << std::endl;
            return 1;
        }
        output = *result;
        output["mode"] = "service";
    } else {
        const auto auditLog = valueFor("audit-log");
        const std::filesystem::path auditPath =
            auditLog.has_value() ? std::filesystem::path(*auditLog)
                                 : voyabon::service::defaultAuditPath(projectPath);
        auto result = voyabon::service::readDocumentHistory(auditPath, query);
        if (!result.has_value()) {
            std::cout << serviceErrorOutput(result.error()).dump(2) << std::endl;
            return 1;
        }
        output = *result;
        output["mode"] = "local";
    }
    output["valid"] = true;

    if (format == "json") {
        std::cout << output.dump(2) << std::endl;
        return 0;
    }

    const std::string target = !query.path.empty()    ? query.path
                               : !query.asset.empty() ? ("asset:" + query.asset)
                                                      : std::string("project");
    std::cout << "history target=" << target << " count=" << output.value("count", 0)
              << " truncated=" << (output.value("truncated", false) ? "true" : "false") << "\n";
    for (const auto& entry : output.at("entries")) {
        std::cout << "seq=" << entry.value("seq", 0ull)
                  << " change=" << entry.value("change", std::string());
        if (entry.contains("document")) {
            std::cout << " document=" << entry.at("document").get<std::string>();
        }
        if (entry.contains("asset")) {
            std::cout << " asset=" << entry.at("asset").get<std::string>();
        }
        std::cout << " decision=" << entry.value("decision", std::string())
                  << " outcome=" << entry.value("outcome", std::string());
        if (entry.contains("token")) {
            std::cout << " token=" << entry.at("token").value("name", std::string())
                      << " role=" << entry.at("token").value("role", std::string());
        }
        if (entry.contains("etag")) {
            std::cout << " etag=" << entry.at("etag").get<std::string>();
        }
        if (entry.contains("previous_etag")) {
            std::cout << " previous_etag=" << entry.at("previous_etag").get<std::string>();
        }
        if (entry.contains("approval_id")) {
            std::cout << " approval=" << entry.at("approval_id").get<std::string>();
        }
        if (entry.contains("error")) {
            std::cout << " error=" << entry.at("error").get<std::string>();
        }
        std::cout << "\n";
    }
    return 0;
}

std::expected<std::string, std::string> hexToBytes(std::string hex) {
    if (hex.size() >= 2 && hex[0] == '0' && (hex[1] == 'x' || hex[1] == 'X')) {
        hex.erase(0, 2);
    }
    if (hex.size() % 2 != 0) return std::unexpected("service returned odd-length hex");
    std::string bytes(hex.size() / 2, '\0');
    const auto digit = [](char character) -> int {
        if (character >= '0' && character <= '9') return character - '0';
        if (character >= 'a' && character <= 'f') return character - 'a' + 10;
        if (character >= 'A' && character <= 'F') return character - 'A' + 10;
        return -1;
    };
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        const int high = digit(hex[index * 2]);
        const int low = digit(hex[index * 2 + 1]);
        if (high < 0 || low < 0) return std::unexpected("service returned invalid hex");
        bytes[index] = static_cast<char>((high << 4) | low);
    }
    return bytes;
}

std::expected<std::string, std::string> documentBytes(const nlohmann::json& result) {
    if (result.contains("content") && result.at("content").is_string()) {
        return result.at("content").get<std::string>();
    }
    if (!result.contains("content_hex") || !result.at("content_hex").is_string()) {
        return std::unexpected("service returned no content");
    }
    return hexToBytes(result.at("content_hex").get<std::string>());
}

int exportCommand(const std::string& projectPath,
                  const std::map<std::string, std::string>& values) {
    const std::vector<std::string> allowed = {"token", "socket", "listen", "out", "path", "kind"};
    for (const auto& [key, unused] : values) {
        (void)unused;
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
            std::cout << "error: unknown export option '--" << key << "'\n";
            return 2;
        }
    }
    const auto valueFor = [&](const std::string& key) -> std::optional<std::string> {
        const auto found = values.find(key);
        if (found == values.end()) return std::nullopt;
        return found->second;
    };
    const auto out = valueFor("out");
    if (!out.has_value() || out->empty()) {
        std::cout << "error: export --plaintext requires --out DIR\n";
        return 2;
    }
    const std::string kind = valueFor("kind").value_or("project");
    if (kind != "project" && kind != "objects") {
        std::cout << "error: --kind must be project or objects\n";
        return 2;
    }
    const std::string token = serviceTokenFor(values);
    if (token.empty()) {
        std::cout << "error: export requires --token or VOYABON_TOKEN\n";
        return 2;
    }
    const auto endpoint = endpointFor(projectPath, values);
    if (!endpoint.valid) {
        std::cout << "error: --listen must be HOST:PORT with a valid port\n";
        return 2;
    }
    voyabon::service::ClientOptions options;
    options.socketPath = endpoint.socket;
    options.host = endpoint.host;
    options.port = endpoint.port;
    voyabon::service::Client client(options);
    auto connected = client.connect();
    if (!connected.has_value()) {
        std::cout << serviceErrorOutput(connected.error()).dump(2) << std::endl;
        return 1;
    }
    auto hello = client.hello(token, "voyabon-cli");
    if (!hello.has_value()) {
        std::cout << serviceErrorOutput(hello.error()).dump(2) << std::endl;
        return 1;
    }

    nlohmann::json listParams = nlohmann::json::object();
    if (auto path = valueFor("path"); path.has_value()) listParams["prefix"] = *path;
    const std::string listMethod = kind == "objects" ? "object.list" : "project.list";
    const std::string readMethod = kind == "objects" ? "object.read" : "project.read";
    auto listed = client.call(listMethod, listParams);
    if (!listed.has_value()) {
        std::cout << serviceErrorOutput(listed.error()).dump(2) << std::endl;
        return 1;
    }
    const auto& objects = listed->at("objects");
    const std::filesystem::path destination(*out);
    constexpr std::uint64_t kMaxExportBytes = 64ull << 20;
    std::error_code destinationError;
    const std::filesystem::file_status destinationStatus =
        std::filesystem::symlink_status(destination, destinationError);
    if (!destinationError && destinationStatus.type() != std::filesystem::file_type::not_found) {
        if (std::filesystem::is_symlink(destinationStatus)) {
            std::cout << "error: output directory must not be a symlink\n";
            return 1;
        }
        if (!std::filesystem::is_directory(destinationStatus)) {
            std::cout << "error: output path exists and is not a directory\n";
            return 1;
        }
    } else if (destinationError && destinationError != std::errc::no_such_file_or_directory) {
        std::cout << "error: cannot inspect output directory: " << destinationError.message()
                  << "\n";
        return 1;
    }
    auto ensured = voyabon::platform::ensurePrivateDirectory(destination);
    if (!ensured.has_value()) {
        std::cout << "error: cannot create output directory: " << ensured.error().message << "\n";
        return 1;
    }

    nlohmann::json exported = nlohmann::json::array();
    for (const auto& entry : objects) {
        const std::string path = entry.at("path").get<std::string>();
        if (!isSafeRelativePath(path)) {
            std::cout << "error: service returned an unsafe path: " << path << "\n";
            return 1;
        }
        auto resolvedTarget = voyabon::platform::resolveContainedPathNoFollow(
            destination, std::filesystem::path(path), true);
        if (!resolvedTarget.has_value()) {
            std::cout << "error: refusing unsafe output path " << path << ": "
                      << resolvedTarget.error().message << "\n";
            return 1;
        }
        const std::filesystem::path target = *resolvedTarget;
        std::string content;
        if (kind == "objects") {
            auto read = client.call(readMethod, nlohmann::json{{"path", path}});
            if (!read.has_value()) {
                std::cout << serviceErrorOutput(read.error()).dump(2) << std::endl;
                return 1;
            }
            auto bytes = documentBytes(*read);
            if (!bytes.has_value()) {
                std::cout << "error: " << bytes.error() << " for " << path << "\n";
                return 1;
            }
            content = std::move(*bytes);
        } else {
            std::uint64_t offset = 0;
            while (true) {
                auto read = client.call(
                    readMethod,
                    nlohmann::json{{"path", path}, {"offset", offset}, {"length", 1u << 20}});
                if (!read.has_value()) {
                    std::cout << serviceErrorOutput(read.error()).dump(2) << std::endl;
                    return 1;
                }
                if (!read->contains("content_hex") || !read->at("content_hex").is_string()) {
                    std::cout << "error: service returned no chunk for " << path << "\n";
                    return 1;
                }
                auto bytes = hexToBytes(read->at("content_hex").get<std::string>());
                if (!bytes.has_value()) {
                    std::cout << "error: " << bytes.error() << " for " << path << "\n";
                    return 1;
                }
                if (bytes->size() > kMaxExportBytes - content.size()) {
                    std::cout << "error: exported file exceeds the output cap for " << path << "\n";
                    return 1;
                }
                content.append(*bytes);
                if (read->value("eof", true)) break;
                const std::uint64_t count = read->value("length", 0ull);
                if (count == 0) {
                    std::cout << "error: service returned an empty chunk for " << path << "\n";
                    return 1;
                }
                offset += count;
            }
        }
        if (content.size() > kMaxExportBytes) {
            std::cout << "error: exported file exceeds the output cap for " << path << "\n";
            return 1;
        }
        auto written = voyabon::platform::writeFileAtomicBounded(
            target,
            std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(content.data()),
                                          content.size()),
            kMaxExportBytes, true);
        if (!written.has_value()) {
            std::cout << "error: cannot write " << target.string() << ": "
                      << written.error().message << "\n";
            return 1;
        }
        exported.push_back(path);
    }

    nlohmann::json output{{"valid", true},
                          {"kind", kind},
                          {"out", destination.string()},
                          {"exported", exported.size()},
                          {"files", std::move(exported)}};
    std::cout << output.dump(2) << std::endl;
    return 0;
}

}  // namespace voyabon::cli

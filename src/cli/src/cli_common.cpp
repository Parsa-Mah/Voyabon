// voyabon-cli - shared CLI argument and output helpers.
#include "cli_internal.hpp"

#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/api.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/service.hpp"

namespace voyabon::cli {

nlohmann::json errorOutput(const voyabon::api::ApiError& error) {
    nlohmann::json output = nlohmann::json::object();
    output["valid"] = false;
    output["errors"] = error.toJSON()["errors"];
    return output;
}

std::vector<std::string> splitTags(const std::string& text) {
    std::vector<std::string> tags;
    std::string current;
    for (const char c : text) {
        if (c == ',') {
            if (!current.empty()) tags.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) tags.push_back(current);
    return tags;
}

bool parseUint32(const std::string& text, std::uint32_t& value) {
    std::uint32_t parsed = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (error != std::errc{} || end != text.data() + text.size()) return false;
    value = parsed;
    return true;
}

bool parseUint64(const std::string& text, std::uint64_t& value) {
    std::uint64_t parsed = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (error != std::errc{} || end != text.data() + text.size()) return false;
    value = parsed;
    return true;
}

bool parseSeedText(const std::string& text, std::optional<std::uint64_t>& value) {
    if (text.empty()) return false;
    if (text.size() >= 2 && (text.substr(0, 2) == "0x" || text.substr(0, 2) == "0X")) {
        const auto parsed = voyabon::core::hashFromHex(text);
        if (!parsed.has_value()) return false;
        value = *parsed;
        return true;
    }
    std::uint64_t decimal = 0;
    if (parseUint64(text, decimal)) {
        value = decimal;
        return true;
    }
    const auto parsed = voyabon::core::hashFromHex(text);
    if (!parsed.has_value()) return false;
    value = *parsed;
    return true;
}

std::optional<nlohmann::json> readJsonFile(const std::string& path, std::string& error) {
    std::error_code fileError;
    const auto size = std::filesystem::file_size(path, fileError);
    if (fileError || size > 16ull * 1024ull * 1024ull) {
        error = fileError ? "cannot stat JSON file: " + path
                          : "JSON file exceeds the 16 MiB limit: " + path;
        return std::nullopt;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        error = "cannot open JSON file: " + path;
        return std::nullopt;
    }
    try {
        nlohmann::json json;
        in >> json;
        return json;
    } catch (const std::exception& exception) {
        error = std::string("invalid JSON in ") + path + ": " + exception.what();
        return std::nullopt;
    }
}

nlohmann::json serviceErrorOutput(const voyabon::service::ServiceError& error) {
    return nlohmann::json{{"valid", false}, {"error", error.toJSON()}};
}

std::filesystem::path stateDirFor(const std::map<std::string, std::string>& values) {
    const auto found = values.find("state-dir");
    return found == values.end() ? std::filesystem::path{} : std::filesystem::path(found->second);
}

ServiceEndpoint endpointFor(const std::string& projectPath,
                            const std::map<std::string, std::string>& values) {
    ServiceEndpoint endpoint;
    if (const auto socketIt = values.find("socket"); socketIt != values.end()) {
        endpoint.socket = socketIt->second;
        return endpoint;
    }
    if (const auto listenIt = values.find("listen"); listenIt != values.end()) {
        const std::string text = listenIt->second;
        const auto colon = text.rfind(':');
        const std::string portText = colon == std::string::npos ? text : text.substr(colon + 1);
        std::uint32_t port = 0;
        if (!parseUint32(portText, port) || port == 0 || port > 65535) {
            endpoint.valid = false;
            return endpoint;
        }
        endpoint.host = colon == std::string::npos ? "127.0.0.1" : text.substr(0, colon);
        endpoint.port = static_cast<std::uint16_t>(port);
        return endpoint;
    }
    endpoint.socket = voyabon::service::defaultSocketPath(projectPath);
    return endpoint;
}

bool isSafeRelativePath(const std::string& value) {
    const std::filesystem::path path(value);
    if (path.empty() || path.is_absolute()) return false;
    for (const auto& part : path) {
        if (part == ".." || part == "." || part.empty()) return false;
    }
    return true;
}

std::string serviceTokenFor(const std::map<std::string, std::string>& values) {
    const auto found = values.find("token");
    if (found != values.end()) return found->second;
    if (const char* env = std::getenv("VOYABON_TOKEN"); env != nullptr) return env;
    return {};
}

}  // namespace voyabon::cli

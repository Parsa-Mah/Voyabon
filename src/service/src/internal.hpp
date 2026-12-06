// voyabon-service - internal helpers shared by the service implementation.
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/api.hpp"
#include "voyabon/service.hpp"

namespace voyabon::service::detail {

ServiceError makeError(int code, std::string serviceCode, std::string message,
                       nlohmann::json data = nlohmann::json::object());
ServiceError fromApiError(const api::ApiError& error);

/// Stable FNV-1a hash of canonical params. Never store raw params in the audit
/// log; callers must redact secrets before hashing.
std::string paramsHash(const nlohmann::json& params);

std::string randomHex(std::size_t bytes);
bool constantTimeEquals(const std::string& a, const std::string& b);
std::filesystem::path canonicalProjectPath(const std::filesystem::path& path);

std::expected<void, ServiceError> ensurePrivateDirectory(const std::filesystem::path& path);
std::expected<void, ServiceError> writeFileAtomic0600(const std::filesystem::path& path,
                                                       const std::string& text);

/// Resolve a project-relative path and reject absolute/traversal escapes.
std::expected<std::filesystem::path, ServiceError>
resolveReadPath(const std::filesystem::path& projectRoot, const std::string& value);
std::expected<std::filesystem::path, ServiceError>
resolveWritePath(const std::filesystem::path& projectRoot, const std::string& value);
std::expected<std::filesystem::path, ServiceError>
resolveImportPath(const std::filesystem::path& projectRoot,
                  const std::vector<std::filesystem::path>& importRoots,
                  const std::string& value);

struct DispatchContext {
    std::filesystem::path projectPath;
    std::vector<std::filesystem::path> importRoots;
    std::uint32_t maxSimulationMatches = kDefaultMaxSimulationMatches;
    std::uint64_t activeClients = 0;
    std::uint64_t lastAuditSeq = 0;
    std::uint64_t tokenCount = 0;
    std::string endpoint;
};

using Handler = std::function<std::expected<nlohmann::json, ServiceError>(
    api::Client& client, const nlohmann::json& params, const DispatchContext& context)>;

struct MethodSpec {
    std::string name;
    std::vector<Scope> scopes;
    std::string description;
    bool handshake = false;
    Handler handler;
};

const std::vector<MethodSpec>& methods();
const MethodSpec* findMethod(const std::string& name);

std::expected<nlohmann::json, ServiceError>
dispatch(api::Client& client, const std::string& method, const nlohmann::json& params,
         const DispatchContext& context);

bool requiresScope(const MethodSpec& method, Scope scope);

/// Internal parameter-validation exception; dispatch converts it to a stable
/// `invalid-params` ServiceError. It never crosses the public service boundary.
struct ParamError {
    ServiceError error;
};

[[noreturn]] void paramError(std::string serviceCode, std::string message,
                             nlohmann::json data = nlohmann::json::object());

/// JSON parameter helpers with stable errors.
void requireObject(const nlohmann::json& value, const std::string& field);
std::string requireString(const nlohmann::json& params, const std::string& field,
                          bool allowEmpty = false);
std::optional<std::string> optionalString(const nlohmann::json& params,
                                          const std::string& field);
bool optionalBool(const nlohmann::json& params, const std::string& field, bool fallback);
std::uint32_t requireUint32(const nlohmann::json& params, const std::string& field,
                            std::uint32_t minimum, std::uint32_t maximum,
                            std::uint32_t fallback);
std::optional<std::uint64_t> optionalUint64(const nlohmann::json& params,
                                            const std::string& field);
std::vector<std::string> optionalStringArray(const nlohmann::json& params,
                                             const std::string& field);

template <typename T>
nlohmann::json toJsonArray(const std::vector<T>& values) {
    nlohmann::json array = nlohmann::json::array();
    for (const auto& value : values) array.push_back(value.toJSON());
    return array;
}

}  // namespace voyabon::service::detail

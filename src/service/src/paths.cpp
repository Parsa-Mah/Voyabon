// voyabon-service-client - default service paths and project path policy.
//
// Split out of server.cpp/vault_store.cpp/project_seal.cpp in AUD-P2-01 so the
// CLI and GUI can resolve service endpoints, audit logs, and history targets
// without linking the server, vault, QuickJS, or MCP HTTP libraries.
#include "path_policy.hpp"

#include <cstddef>
#include <filesystem>
#include <string_view>
#include <system_error>

#include "internal.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/platform.hpp"

namespace voyabon::service {
namespace {

namespace fs = std::filesystem;

std::string defaultStateRoot() {
    if (const auto env = platform::environmentVariable("VOYABON_STATE_DIR");
        env.has_value() && !env->empty()) {
        return *env;
    }
    if (const auto runtime = platform::userRuntimeDirectory("voyabon"); runtime.has_value()) {
        return platform::pathToUtf8(*runtime);
    }
    return platform::pathToUtf8(fs::current_path() / ".voyabon");
}

std::string projectHash(const fs::path& path) {
    return core::formatHashHex(core::fnv1a64(path.generic_string()));
}

}  // namespace

std::filesystem::path defaultSocketPath(const std::filesystem::path& projectPath) {
    const fs::path canonical = detail::canonicalProjectPath(projectPath);
    return fs::path(defaultStateRoot()) / (projectHash(canonical) + ".sock");
}

std::filesystem::path defaultAuditPath(const std::filesystem::path& projectPath) {
    return detail::canonicalProjectPath(projectPath) / ".voyabon" / "audit.jsonl";
}

namespace detail {
namespace {

constexpr std::size_t kMaxObjectPathBytes = 4096;
constexpr std::size_t kMaxPathSegmentBytes = 128;

}  // namespace

std::expected<std::string, ServiceError> canonicalObjectPath(const std::string& value) {
    if (value.empty() || value.size() > kMaxObjectPathBytes) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-object-path",
            "object path must be non-empty and at most 4096 characters",
            nlohmann::json{{"field", "path"}}));
    }
    // fs::path silently collapses "//" and drops a trailing separator, so
    // reject malformed separators before iterating components.
    if (value.front() == '/' || value.back() == '/' || value.find("//") != std::string::npos) {
        return std::unexpected(makeError(
            kRpcPathDenied, "invalid-object-path",
            "object path must use single '/' separators with no leading or trailing slash",
            nlohmann::json{{"path", value}}));
    }
    const fs::path input(value);
    std::string canonical;
    for (const auto& component : input) {
        const std::string segment = component.generic_string();
        if (segment.empty() || segment == "." || segment == "..") {
            return std::unexpected(makeError(
                kRpcPathDenied, "invalid-object-path",
                "object path has an empty, '.', or '..' segment",
                nlohmann::json{{"path", value}, {"segment", segment}}));
        }
        if (segment.size() > kMaxPathSegmentBytes) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-object-path",
                "an object path segment exceeds 128 characters",
                nlohmann::json{{"path", value}}));
        }
        for (const char character : segment) {
            const auto byte = static_cast<unsigned char>(character);
            const bool allowed = (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') ||
                                 (byte >= '0' && byte <= '9') || character == '.' ||
                                 character == '_' || character == '-';
            if (!allowed) {
                return std::unexpected(makeError(
                    kRpcPathDenied, "invalid-object-path",
                    "object path segments may only use letters, digits, '.', '_', and '-'",
                    nlohmann::json{{"path", value}, {"segment", segment}}));
            }
        }
        if (!canonical.empty()) canonical.push_back('/');
        canonical += segment;
    }
    if (canonical.empty()) {
        return std::unexpected(makeError(kRpcPathDenied, "invalid-object-path",
                                         "object path has no usable segment",
                                         nlohmann::json{{"path", value}}));
    }
    return canonical;
}

bool isSealableProjectPath(const std::string& path) {
    for (const char* name : kSealableFiles) {
        if (path == name) return true;
    }
    for (const char* name : kSealableDirectories) {
        const std::string_view directory(name);
        if (path.size() <= directory.size() + 1 ||
            path.compare(0, directory.size(), directory) != 0 ||
            path[directory.size()] != '/') {
            continue;
        }
        if (path.find("/.cache/") != std::string::npos ||
            (path.size() >= 8 && path.compare(path.size() - 8, 8, "/.cache") == 0)) {
            return false;
        }
        return true;
    }
    return false;
}

}  // namespace detail
}  // namespace voyabon::service

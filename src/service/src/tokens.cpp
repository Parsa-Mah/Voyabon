// voyabon-service - scopes, roles, tokens, and the per-project token store.
#include "voyabon/service.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <system_error>

#include "internal.hpp"
#include "voyabon/hash.hpp"

namespace voyabon::service {
namespace {

namespace fs = std::filesystem;

std::vector<Scope> canonicalScopes(std::vector<Scope> scopes) {
    std::vector<Scope> canonical;
    for (const Scope scope : {Scope::Read, Scope::Write, Scope::Simulate, Scope::Admin}) {
        if (std::find(scopes.begin(), scopes.end(), scope) != scopes.end()) {
            canonical.push_back(scope);
        }
    }
    return canonical;
}

std::string projectHash(const fs::path& projectPath) {
    return core::formatHashHex(core::fnv1a64(projectPath.generic_string()));
}

fs::path stateRoot(const fs::path& stateDir) {
    if (!stateDir.empty()) return stateDir;
    if (const char* env = std::getenv("VOYABON_STATE_DIR"); env != nullptr && *env != '\0') {
        return fs::path(env);
    }
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg != nullptr && *xdg != '\0') {
        return fs::path(xdg) / "voyabon";
    }
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return fs::path(home) / ".config" / "voyabon";
    }
    return fs::current_path() / ".voyabon";
}

std::expected<Scope, ServiceError> parseScope(const std::string& text) {
    if (const auto scope = scopeFromString(text); scope.has_value()) return *scope;
    return std::unexpected(detail::makeError(
        kRpcInvalidParams, "invalid-scope", "unknown scope: " + text,
        nlohmann::json{{"field", "scopes"}, {"value", text}}));
}

std::expected<std::vector<Scope>, ServiceError> parseScopes(const nlohmann::json& value) {
    if (!value.is_array() || value.empty()) {
        return std::unexpected(detail::makeError(kRpcInvalidParams, "invalid-scopes",
                                                 "'scopes' must be a non-empty array",
                                                 nlohmann::json{{"field", "scopes"}}));
    }
    std::vector<Scope> scopes;
    for (const auto& entry : value) {
        if (!entry.is_string()) {
            return std::unexpected(detail::makeError(kRpcInvalidParams, "invalid-scopes",
                                                     "every scope must be a string",
                                                     nlohmann::json{{"field", "scopes"}}));
        }
        auto parsed = parseScope(entry.get<std::string>());
        if (!parsed.has_value()) return std::unexpected(parsed.error());
        if (std::find(scopes.begin(), scopes.end(), *parsed) == scopes.end()) {
            scopes.push_back(*parsed);
        }
    }
    return canonicalScopes(std::move(scopes));
}

}  // namespace

const char* scopeName(Scope scope) {
    switch (scope) {
        case Scope::Read: return "read";
        case Scope::Write: return "write";
        case Scope::Simulate: return "simulate";
        case Scope::Admin: return "admin";
    }
    return "read";
}

std::optional<Scope> scopeFromString(const std::string& text) {
    if (text == "read") return Scope::Read;
    if (text == "write") return Scope::Write;
    if (text == "simulate") return Scope::Simulate;
    if (text == "admin") return Scope::Admin;
    return std::nullopt;
}

std::vector<std::string> scopeNames(const std::vector<Scope>& scopes) {
    std::vector<std::string> names;
    for (const Scope scope : canonicalScopes(scopes)) names.emplace_back(scopeName(scope));
    return names;
}

bool hasScope(const std::vector<Scope>& scopes, Scope scope) {
    return std::find(scopes.begin(), scopes.end(), scope) != scopes.end();
}

const char* approvalName(ApprovalMode mode) {
    return mode == ApprovalMode::Queue ? "queue" : "auto";
}

std::optional<ApprovalMode> approvalFromString(const std::string& text) {
    if (text == "auto") return ApprovalMode::Auto;
    if (text == "queue") return ApprovalMode::Queue;
    return std::nullopt;
}

std::optional<RolePreset> RolePreset::find(const std::string& name) {
    if (name == "artist") {
        return RolePreset{"artist", {Scope::Read, Scope::Write}, ApprovalMode::Auto};
    }
    if (name == "designer") {
        return RolePreset{"designer", {Scope::Read, Scope::Write, Scope::Simulate},
                          ApprovalMode::Auto};
    }
    if (name == "coder") {
        return RolePreset{"coder", {Scope::Read, Scope::Write, Scope::Simulate},
                          ApprovalMode::Auto};
    }
    if (name == "agent") {
        return RolePreset{"agent", {Scope::Read, Scope::Write, Scope::Simulate},
                          ApprovalMode::Queue};
    }
    if (name == "admin") {
        return RolePreset{"admin", {Scope::Read, Scope::Write, Scope::Simulate, Scope::Admin},
                          ApprovalMode::Auto};
    }
    return std::nullopt;
}

std::vector<std::string> RolePreset::names() {
    return {"artist", "designer", "coder", "agent", "admin"};
}

nlohmann::json ServiceError::toJSON() const {
    nlohmann::json dataOut = data.is_object() ? data : nlohmann::json{{"value", data}};
    dataOut["service_code"] = serviceCode;
    return nlohmann::json{{"code", code}, {"message", message}, {"data", std::move(dataOut)}};
}

nlohmann::json Token::toJSON(bool includeSecret) const {
    nlohmann::json json = nlohmann::json::object();
    json["id"] = id;
    json["name"] = name;
    if (includeSecret) json["secret"] = secret;
    if (!role.empty()) json["role"] = role;
    json["scopes"] = scopeNames(scopes);
    json["approval"] = approvalName(approval);
    json["created_seq"] = createdSeq;
    json["last_used_seq"] = lastUsedSeq;
    json["revoked"] = revoked;
    return json;
}

fs::path TokenStore::defaultPath(const fs::path& projectPath, const fs::path& stateDir) {
    const fs::path canonical = detail::canonicalProjectPath(projectPath);
    fs::path root = stateRoot(stateDir);
    std::error_code error;
    if (root.is_relative()) root = fs::absolute(root, error);
    return root / "services" / (projectHash(canonical) + ".json");
}

std::expected<TokenStore, ServiceError>
TokenStore::load(const fs::path& projectPath, const fs::path& stateDir) {
    std::error_code error;
    const fs::path canonical = detail::canonicalProjectPath(projectPath);
    if (!fs::is_directory(canonical, error) || error) {
        return std::unexpected(detail::makeError(
            kRpcInvalidParams, "project-not-found",
            "project directory does not exist: " + canonical.string(),
            nlohmann::json{{"file", canonical.string()}}));
    }

    TokenStore store;
    store.path_ = defaultPath(canonical, stateDir);
    store.projectPath_ = canonical;
    if (!fs::exists(store.path_, error) || error) {
        if (error) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "token-store-unreadable",
                "cannot inspect token store: " + store.path_.string(),
                nlohmann::json{{"file", store.path_.string()}}));
        }
        return store;
    }

    const auto size = fs::file_size(store.path_, error);
    if (error || size > 4ull * 1024ull * 1024ull) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "token-store-invalid",
            error ? "cannot stat token store" : "token store exceeds 4 MiB",
            nlohmann::json{{"file", store.path_.string()}}));
    }

    std::ifstream in(store.path_, std::ios::binary);
    if (!in.is_open()) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "token-store-unreadable",
            "cannot open token store: " + store.path_.string(),
            nlohmann::json{{"file", store.path_.string()}}));
    }
    nlohmann::json json;
    try {
        in >> json;
    } catch (const std::exception& exception) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "token-store-invalid",
            std::string("malformed token store: ") + exception.what(),
            nlohmann::json{{"file", store.path_.string()}}));
    }
    if (!json.is_object()) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "token-store-invalid", "token store must be a JSON object",
            nlohmann::json{{"file", store.path_.string()}}));
    }
    const auto storeVersion = json.find("format_version");
    if (storeVersion == json.end() || !storeVersion->is_number_integer() ||
        storeVersion->get<std::int64_t>() != 1) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "token-store-version", "unsupported token store format_version",
            nlohmann::json{{"file", store.path_.string()}}));
    }
    const auto storeProject = json.find("project");
    if (storeProject == json.end() || !storeProject->is_string() ||
        storeProject->get<std::string>() != canonical.generic_string()) {
        return std::unexpected(detail::makeError(
            kRpcUnauthorized, "token-store-project-mismatch",
            "token store belongs to a different project",
            nlohmann::json{{"file", store.path_.string()}}));
    }
    const auto tokensIt = json.find("tokens");
    if (tokensIt == json.end() || !tokensIt->is_array()) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "token-store-invalid", "token store is missing a tokens array",
            nlohmann::json{{"file", store.path_.string()}}));
    }
    for (const auto& entry : *tokensIt) {
        if (!entry.is_object()) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "token-store-invalid", "token entry must be an object",
                nlohmann::json{{"file", store.path_.string()}}));
        }
        const auto invalidEntry = [&](const std::string& message) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "token-store-invalid", message,
                nlohmann::json{{"file", store.path_.string()}}));
        };
        const auto readStringField = [&](const std::string& key, std::string& out) -> bool {
            const auto found = entry.find(key);
            if (found == entry.end() || found->is_null()) {
                out.clear();
                return true;
            }
            if (!found->is_string()) return false;
            out = found->get<std::string>();
            return true;
        };

        Token token;
        if (!readStringField("id", token.id) || !readStringField("name", token.name) ||
            !readStringField("secret", token.secret) || !readStringField("role", token.role)) {
            return invalidEntry("token entry has a non-string field");
        }
        if (token.id.empty() || token.secret.empty() || !entry.contains("scopes")) {
            return invalidEntry("token entry is missing id/secret/scopes");
        }
        auto scopes = parseScopes(entry.at("scopes"));
        if (!scopes.has_value()) {
            return invalidEntry("token entry has invalid scopes");
        }
        token.scopes = std::move(*scopes);
        std::string approval = "auto";
        if (!readStringField("approval", approval)) {
            return invalidEntry("token entry has a non-string approval");
        }
        const auto parsedApproval = approvalFromString(approval);
        if (!parsedApproval.has_value()) {
            return invalidEntry("token entry has invalid approval");
        }
        token.approval = *parsedApproval;
        for (const auto& [field, target] :
             std::initializer_list<std::pair<const char*, std::uint64_t*>>{
                 {"created_seq", &token.createdSeq}, {"last_used_seq", &token.lastUsedSeq}}) {
            const auto found = entry.find(field);
            if (found == entry.end() || found->is_null()) continue;
            if (!found->is_number_unsigned()) {
                return invalidEntry("token entry has a non-integer sequence field");
            }
            *target = found->get<std::uint64_t>();
        }
        const auto revoked = entry.find("revoked");
        if (revoked != entry.end() && !revoked->is_null()) {
            if (!revoked->is_boolean()) {
                return invalidEntry("token entry has a non-boolean revoked field");
            }
            token.revoked = revoked->get<bool>();
        }
        if (std::any_of(store.tokens_.begin(), store.tokens_.end(),
                        [&](const Token& existing) { return existing.id == token.id; })) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "token-store-invalid", "duplicate token id in store",
                nlohmann::json{{"file", store.path_.string()}, {"id", token.id}}));
        }
        store.nextCreatedSeq_ = std::max(store.nextCreatedSeq_, token.createdSeq + 1);
        store.tokens_.push_back(std::move(token));
    }
    return store;
}

std::expected<void, ServiceError> TokenStore::save() const {
    nlohmann::json tokens = nlohmann::json::array();
    for (const auto& token : tokens_) tokens.push_back(token.toJSON(true));
    const nlohmann::json document{{"format_version", 1},
                                  {"project", projectPath_.generic_string()},
                                  {"tokens", std::move(tokens)}};
    return detail::writeFileAtomic0600(path_, document.dump(2) + "\n");
}

std::expected<Token, ServiceError> TokenStore::create(std::string name,
                                                       std::vector<Scope> scopes,
                                                       ApprovalMode approval, std::string role) {
    scopes = canonicalScopes(std::move(scopes));
    if (scopes.empty()) {
        return std::unexpected(detail::makeError(kRpcInvalidParams, "invalid-scopes",
                                                 "a token needs at least one scope",
                                                 nlohmann::json{{"field", "scopes"}}));
    }
    if (name.empty()) name = "token";

    Token token;
    auto id = detail::randomHex(8);
    if (!id.has_value()) return std::unexpected(id.error());
    auto secret = detail::randomHex(32);
    if (!secret.has_value()) return std::unexpected(secret.error());
    token.id = "tok_" + *id;
    token.secret = "vbt_" + *secret;
    token.name = std::move(name);
    token.role = std::move(role);
    token.scopes = std::move(scopes);
    token.approval = approval;
    token.createdSeq = nextCreatedSeq_++;

    tokens_.push_back(token);
    auto saved = save();
    if (!saved.has_value()) {
        tokens_.pop_back();
        --nextCreatedSeq_;
        return std::unexpected(saved.error());
    }
    return token;
}

std::optional<Token> TokenStore::find(const std::string& id) const {
    for (const auto& token : tokens_) {
        if (token.id == id) return token;
    }
    return std::nullopt;
}

std::optional<Token> TokenStore::authenticate(const std::string& secret) const {
    for (const auto& token : tokens_) {
        if (token.revoked) continue;
        if (detail::constantTimeEquals(token.secret, secret)) return token;
    }
    return std::nullopt;
}

std::expected<void, ServiceError> TokenStore::revoke(const std::string& id) {
    for (auto& token : tokens_) {
        if (token.id != id) continue;
        if (token.revoked) return {};
        token.revoked = true;
        return save();
    }
    return std::unexpected(detail::makeError(kRpcInvalidParams, "token-not-found",
                                             "token not found: " + id,
                                             nlohmann::json{{"id", id}}));
}

std::expected<void, ServiceError> TokenStore::markUsed(const std::string& id,
                                                       std::uint64_t sequence) {
    for (auto& token : tokens_) {
        if (token.id != id) continue;
        if (sequence <= token.lastUsedSeq) return {};
        token.lastUsedSeq = sequence;
        return save();
    }
    return std::unexpected(detail::makeError(kRpcInvalidParams, "token-not-found",
                                             "token not found: " + id,
                                             nlohmann::json{{"id", id}}));
}

}  // namespace voyabon::service

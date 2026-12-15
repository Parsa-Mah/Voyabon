// voyabon-service - scopes, roles, tokens, and the per-project token store.
#include "voyabon/service.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <system_error>

#include "internal.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/platform.hpp"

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
    if (const auto env = platform::environmentVariable("VOYABON_STATE_DIR");
        env.has_value() && !env->empty()) {
        return platform::pathFromUtf8(*env);
    }
    if (const auto config = platform::userConfigDirectory("voyabon"); config.has_value()) {
        return *config;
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

fs::path tokenLockPath(const fs::path& storePath) {
    return fs::path(storePath.string() + ".lock");
}

std::expected<platform::FileLock, ServiceError>
acquireTokenLock(const fs::path& storePath, platform::LockMode mode) {
    const fs::path parent = storePath.parent_path();
    if (!parent.empty()) {
        auto ensured = platform::ensurePrivateDirectory(parent);
        if (!ensured.has_value()) {
            return std::unexpected(detail::makeError(
                kRpcInternalError, "token-store-lock-failed",
                "cannot create token-store directory: " + ensured.error().message,
                nlohmann::json{{"file", storePath.string()},
                               {"error", ensured.error().message}}));
        }
    }
    auto locked = platform::acquireFileLock(tokenLockPath(storePath), mode);
    if (!locked.has_value()) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "token-store-lock-failed",
            "cannot lock token store: " + locked.error().message,
            nlohmann::json{{"file", storePath.string()},
                           {"error", locked.error().message}}));
    }
    return std::move(*locked);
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
TokenStore::loadAt(const fs::path& canonical, const fs::path& storePath) {
    std::error_code error;
    TokenStore store;
    store.path_ = storePath;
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
    } catch (const std::exception&) {
        return std::unexpected(detail::makeError(kRpcInternalError, "token-store-invalid",
                                                 "malformed token store",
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
    const fs::path storePath = defaultPath(canonical, stateDir);
    const bool exists = fs::exists(storePath, error);
    if (error) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "token-store-unreadable",
            "cannot inspect token store: " + storePath.string(),
            nlohmann::json{{"file", storePath.string()}}));
    }
    if (!exists) return loadAt(canonical, storePath);
    auto locked = acquireTokenLock(storePath, platform::LockMode::Shared);
    if (!locked.has_value()) return std::unexpected(locked.error());
    return loadAt(canonical, storePath);
}

std::expected<void, ServiceError> TokenStore::saveUnlocked() const {
    nlohmann::json tokens = nlohmann::json::array();
    for (const auto& token : tokens_) tokens.push_back(token.toJSON(true));
    const nlohmann::json document{{"format_version", 1},
                                  {"project", projectPath_.generic_string()},
                                  {"tokens", std::move(tokens)}};
    return detail::writeFileAtomic0600(path_, document.dump(2) + "\n", 4ull * 1024ull * 1024ull);
}

std::expected<void, ServiceError> TokenStore::save() const {
    auto locked = acquireTokenLock(path_, platform::LockMode::Exclusive);
    if (!locked.has_value()) return std::unexpected(locked.error());
    return saveUnlocked();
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

    auto locked = acquireTokenLock(path_, platform::LockMode::Exclusive);
    if (!locked.has_value()) return std::unexpected(locked.error());
    auto loaded = loadAt(projectPath_, path_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    TokenStore& current = *loaded;
    token.createdSeq = current.nextCreatedSeq_++;
    current.tokens_.push_back(token);
    auto saved = current.saveUnlocked();
    if (!saved.has_value()) return std::unexpected(saved.error());
    *this = std::move(current);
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
    auto locked = acquireTokenLock(path_, platform::LockMode::Exclusive);
    if (!locked.has_value()) return std::unexpected(locked.error());
    auto loaded = loadAt(projectPath_, path_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    TokenStore& current = *loaded;
    for (auto& token : current.tokens_) {
        if (token.id != id) continue;
        if (token.revoked) {
            *this = std::move(current);
            return {};
        }
        token.revoked = true;
        auto saved = current.saveUnlocked();
        if (!saved.has_value()) return std::unexpected(saved.error());
        *this = std::move(current);
        return {};
    }
    return std::unexpected(detail::makeError(kRpcInvalidParams, "token-not-found",
                                             "token not found: " + id,
                                             nlohmann::json{{"id", id}}));
}

std::expected<void, ServiceError> TokenStore::markUsed(const std::string& id,
                                                       std::uint64_t sequence) {
    auto locked = acquireTokenLock(path_, platform::LockMode::Exclusive);
    if (!locked.has_value()) return std::unexpected(locked.error());
    auto loaded = loadAt(projectPath_, path_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    TokenStore& current = *loaded;
    for (auto& token : current.tokens_) {
        if (token.id != id) continue;
        // A concurrent revoke may have landed after this token authenticated;
        // reload under the lock and never clear the revoked flag.
        if (token.revoked || sequence <= token.lastUsedSeq) {
            *this = std::move(current);
            return {};
        }
        token.lastUsedSeq = sequence;
        auto saved = current.saveUnlocked();
        if (!saved.has_value()) return std::unexpected(saved.error());
        *this = std::move(current);
        return {};
    }
    return std::unexpected(detail::makeError(kRpcInvalidParams, "token-not-found",
                                             "token not found: " + id,
                                             nlohmann::json{{"id", id}}));
}

}  // namespace voyabon::service

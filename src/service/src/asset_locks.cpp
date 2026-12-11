// voyabon-service - persistent binary-asset reservations (Phase 7.2).
#include "asset_locks.hpp"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstring>
#include <fstream>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;

constexpr std::uint64_t kMaxAssetLockStoreBytes = 4ull << 20;
constexpr std::size_t kMaxAssetLocks = 4096;
constexpr std::size_t kMaxAssetIdLength = 64;
constexpr std::size_t kMaxNoteLength = 256;

struct AssetLockStore {
    fs::path path;
    fs::path projectPath;
    std::uint64_t nextSequence = 1;
    std::vector<AssetLockInfo> locks;
};

class AssetLockGuard {
public:
    static std::expected<AssetLockGuard, ServiceError>
    acquire(const fs::path& projectPath, bool exclusive) {
        const fs::path directory = assetLockStorePath(projectPath).parent_path();
        auto ensured = ensurePrivateDirectory(directory);
        if (!ensured.has_value()) return std::unexpected(ensured.error());
        const fs::path lockPath = directory / "asset-locks.lock";
        const int fd = ::open(lockPath.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        if (fd < 0) {
            return std::unexpected(makeError(
                kRpcInternalError, "asset-lock-store-failed",
                "cannot open the asset-lock store lock: " + lockPath.string(),
                nlohmann::json{{"file", lockPath.string()}, {"error", std::strerror(errno)}}));
        }
        (void)::fchmod(fd, 0600);
        const int operation = exclusive ? LOCK_EX : LOCK_SH;
        while (::flock(fd, operation) != 0) {
            if (errno == EINTR) continue;
            const std::string message = std::strerror(errno);
            ::close(fd);
            return std::unexpected(makeError(
                kRpcInternalError, "asset-lock-store-failed",
                "cannot lock the asset-lock store: " + message,
                nlohmann::json{{"file", lockPath.string()}, {"error", message}}));
        }
        AssetLockGuard guard;
        guard.fd_ = fd;
        return guard;
    }

    ~AssetLockGuard() {
        if (fd_ >= 0) ::close(fd_);
    }

    AssetLockGuard(AssetLockGuard&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }
    AssetLockGuard& operator=(AssetLockGuard&& other) noexcept {
        if (this == &other) return *this;
        if (fd_ >= 0) ::close(fd_);
        fd_ = other.fd_;
        other.fd_ = -1;
        return *this;
    }
    AssetLockGuard(const AssetLockGuard&) = delete;
    AssetLockGuard& operator=(const AssetLockGuard&) = delete;

private:
    AssetLockGuard() = default;
    int fd_ = -1;
};

bool isValidAssetId(const std::string& id) {
    if (id.empty() || id.size() > kMaxAssetIdLength) return false;
    for (const char character : id) {
        const unsigned char value = static_cast<unsigned char>(character);
        if (std::islower(value) == 0 && std::isdigit(value) == 0 && character != '-' &&
            character != '_' && character != '.') {
            return false;
        }
    }
    return true;
}

std::expected<void, ServiceError> validateNote(const std::string& note) {
    if (note.size() > kMaxNoteLength) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-note", "asset lock note exceeds 256 characters",
            nlohmann::json{{"field", "note"}, {"maximum", kMaxNoteLength}}));
    }
    for (const char character : note) {
        if (static_cast<unsigned char>(character) < 0x20) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-note",
                "asset lock notes must not contain control characters",
                nlohmann::json{{"field", "note"}}));
        }
    }
    return {};
}

const std::string& writerTokenId(const DispatchContext& context) {
    return context.writeOwnerTokenId.empty() ? context.tokenId : context.writeOwnerTokenId;
}

std::expected<bool, ServiceError> ownerIsActive(const DispatchContext& context,
                                                const std::string& tokenId) {
    auto store = TokenStore::load(context.projectPath, context.stateDir);
    if (!store.has_value()) return std::unexpected(store.error());
    const auto token = store->find(tokenId);
    return token.has_value() && !token->revoked;
}

std::expected<AssetLockStore, ServiceError> loadStore(const fs::path& projectPath) {
    AssetLockStore store;
    store.projectPath = canonicalProjectPath(projectPath);
    store.path = assetLockStorePath(store.projectPath);

    std::error_code error;
    if (!fs::exists(store.path, error) || error) {
        if (error) {
            return std::unexpected(makeError(
                kRpcInternalError, "asset-lock-store-unreadable",
                "cannot inspect the asset-lock store: " + store.path.string(),
                nlohmann::json{{"file", store.path.string()}}));
        }
        return store;
    }
    const fs::file_status linkStatus = fs::symlink_status(store.path, error);
    if (error || fs::is_symlink(linkStatus)) {
        return std::unexpected(makeError(
            kRpcInternalError, "asset-lock-store-invalid",
            "the asset-lock store must not be a symlink",
            nlohmann::json{{"file", store.path.string()}}));
    }
    const auto size = fs::file_size(store.path, error);
    if (error || size > kMaxAssetLockStoreBytes) {
        return std::unexpected(makeError(
            kRpcInternalError, "asset-lock-store-invalid",
            error ? "cannot stat the asset-lock store" : "asset-lock store exceeds 4 MiB",
            nlohmann::json{{"file", store.path.string()}}));
    }

    std::ifstream in(store.path, std::ios::binary);
    if (!in.is_open()) {
        return std::unexpected(makeError(
            kRpcInternalError, "asset-lock-store-unreadable",
            "cannot open the asset-lock store: " + store.path.string(),
            nlohmann::json{{"file", store.path.string()}}));
    }
    nlohmann::json json;
    try {
        in >> json;
    } catch (const std::exception& exception) {
        return std::unexpected(makeError(
            kRpcInternalError, "asset-lock-store-invalid",
            std::string("malformed asset-lock store: ") + exception.what(),
            nlohmann::json{{"file", store.path.string()}}));
    }
    if (!json.is_object()) {
        return std::unexpected(makeError(kRpcInternalError, "asset-lock-store-invalid",
                                         "asset-lock store must be a JSON object",
                                         nlohmann::json{{"file", store.path.string()}}));
    }
    const auto version = json.find("format_version");
    if (version == json.end() || !version->is_number_integer() ||
        version->get<std::int64_t>() != 1) {
        return std::unexpected(makeError(
            kRpcInternalError, "asset-lock-store-version",
            "unsupported asset-lock store format_version",
            nlohmann::json{{"file", store.path.string()}}));
    }
    const auto project = json.find("project");
    if (project == json.end() || !project->is_string() ||
        project->get<std::string>() != store.projectPath.generic_string()) {
        return std::unexpected(makeError(
            kRpcUnauthorized, "asset-lock-store-project-mismatch",
            "asset-lock store belongs to a different project",
            nlohmann::json{{"file", store.path.string()}}));
    }

    if (const auto next = json.find("next_sequence"); next != json.end()) {
        if (!next->is_number_unsigned() || next->get<std::uint64_t>() == 0) {
            return std::unexpected(makeError(
                kRpcInternalError, "asset-lock-store-invalid",
                "next_sequence must be a positive unsigned integer",
                nlohmann::json{{"file", store.path.string()}}));
        }
        store.nextSequence = next->get<std::uint64_t>();
    }

    const auto locks = json.find("locks");
    if (locks == json.end() || !locks->is_array()) {
        return std::unexpected(makeError(kRpcInternalError, "asset-lock-store-invalid",
                                         "asset-lock store is missing a locks array",
                                         nlohmann::json{{"file", store.path.string()}}));
    }
    if (locks->size() > kMaxAssetLocks) {
        return std::unexpected(makeError(kRpcInternalError, "asset-lock-store-invalid",
                                         "asset-lock store has too many locks",
                                         nlohmann::json{{"maximum", kMaxAssetLocks}}));
    }
    std::set<std::string> assets;
    std::set<std::uint64_t> sequences;
    for (const auto& entry : *locks) {
        if (!entry.is_object()) {
            return std::unexpected(makeError(kRpcInternalError, "asset-lock-store-invalid",
                                             "asset-lock entry must be an object"));
        }
        AssetLockInfo lock;
        try {
            lock.asset = entry.at("asset").get<std::string>();
            lock.tokenId = entry.at("token_id").get<std::string>();
            lock.tokenName = entry.value("token_name", std::string());
            lock.tokenRole = entry.value("token_role", std::string());
            lock.note = entry.value("note", std::string());
            lock.sequence = entry.at("sequence").get<std::uint64_t>();
        } catch (const nlohmann::json::exception&) {
            return std::unexpected(makeError(kRpcInternalError, "asset-lock-store-invalid",
                                             "asset-lock entry has invalid field types"));
        }
        if (!isValidAssetId(lock.asset) || lock.tokenId.empty() || lock.sequence == 0) {
            return std::unexpected(makeError(kRpcInternalError, "asset-lock-store-invalid",
                                             "asset-lock entry has invalid fields"));
        }
        if (!validateNote(lock.note).has_value()) {
            return std::unexpected(makeError(kRpcInternalError, "asset-lock-store-invalid",
                                             "asset-lock entry has an invalid note"));
        }
        if (!assets.insert(lock.asset).second) {
            return std::unexpected(makeError(kRpcInternalError, "asset-lock-store-invalid",
                                             "duplicate asset in asset-lock store",
                                             nlohmann::json{{"asset", lock.asset}}));
        }
        if (!sequences.insert(lock.sequence).second) {
            return std::unexpected(makeError(kRpcInternalError, "asset-lock-store-invalid",
                                             "duplicate sequence in asset-lock store"));
        }
        store.nextSequence = std::max(store.nextSequence, lock.sequence + 1);
        store.locks.push_back(std::move(lock));
    }
    std::sort(store.locks.begin(), store.locks.end(),
              [](const AssetLockInfo& a, const AssetLockInfo& b) { return a.asset < b.asset; });
    return store;
}

std::expected<void, ServiceError> saveStore(const AssetLockStore& store) {
    nlohmann::json locks = nlohmann::json::array();
    for (const auto& lock : store.locks) {
        locks.push_back(nlohmann::json{{"asset", lock.asset},
                                       {"token_id", lock.tokenId},
                                       {"token_name", lock.tokenName},
                                       {"token_role", lock.tokenRole},
                                       {"note", lock.note},
                                       {"sequence", lock.sequence}});
    }
    const nlohmann::json document{{"format_version", 1},
                                  {"project", store.projectPath.generic_string()},
                                  {"next_sequence", store.nextSequence},
                                  {"locks", std::move(locks)}};
    return writeFileAtomic0600(store.path, document.dump(2) + "\n");
}

std::optional<AssetLockInfo> findLock(const AssetLockStore& store, const std::string& assetId) {
    const auto found = std::find_if(store.locks.begin(), store.locks.end(),
                                    [&](const AssetLockInfo& lock) {
                                        return lock.asset == assetId;
                                    });
    if (found == store.locks.end()) return std::nullopt;
    return *found;
}

AssetLockInfo& findOrCreate(AssetLockStore& store, const std::string& assetId) {
    const auto found = std::find_if(store.locks.begin(), store.locks.end(),
                                    [&](const AssetLockInfo& lock) {
                                        return lock.asset == assetId;
                                    });
    if (found != store.locks.end()) return *found;
    AssetLockInfo lock;
    lock.asset = assetId;
    store.locks.push_back(std::move(lock));
    return store.locks.back();
}

ServiceError lockedError(const AssetLockInfo& lock) {
    return makeError(kRpcApiError, "asset-locked",
                     "asset '" + lock.asset + "' is locked by " +
                         (lock.tokenName.empty() ? lock.tokenId : lock.tokenName),
                     nlohmann::json{{"id", lock.asset}, {"lock", lock.toJSON()}});
}

ServiceError forbiddenError(const AssetLockInfo& lock, const std::string& message) {
    return makeError(kRpcForbidden, "asset-lock-forbidden", message,
                     nlohmann::json{{"id", lock.asset}, {"lock", lock.toJSON()}});
}

}  // namespace

nlohmann::json AssetLockInfo::toJSON() const {
    return nlohmann::json{{"asset", asset},
                          {"token_id", tokenId},
                          {"token_name", tokenName},
                          {"token_role", tokenRole},
                          {"note", note},
                          {"sequence", sequence},
                          {"stale", stale}};
}

fs::path assetLockStorePath(const fs::path& projectPath) {
    return canonicalProjectPath(projectPath) / ".voyabon" / "asset-locks.json";
}

std::expected<void, ServiceError> assertAssetUnlocked(const DispatchContext& context,
                                                      const std::string& assetId) {
    auto guard = AssetLockGuard::acquire(context.projectPath, false);
    if (!guard.has_value()) return std::unexpected(guard.error());
    auto store = loadStore(context.projectPath);
    if (!store.has_value()) return std::unexpected(store.error());
    const auto lock = findLock(*store, assetId);
    if (!lock.has_value()) return {};
    if (lock->tokenId == writerTokenId(context)) return {};

    auto active = ownerIsActive(context, lock->tokenId);
    if (!active.has_value()) return std::unexpected(active.error());
    if (*active) return std::unexpected(lockedError(*lock));
    return {};
}

std::expected<void, ServiceError>
enforceAssetLock(const std::string& method, const nlohmann::json& params,
                 const DispatchContext& context) {
    if (method != "asset.update" && method != "asset.reimport" && method != "asset.delete") {
        return {};
    }
    const auto id = optionalString(params, "id");
    if (!id.has_value()) return {};
    return assertAssetUnlocked(context, *id);
}

std::expected<nlohmann::json, ServiceError>
assetLock(api::Client& client, const nlohmann::json& params, const DispatchContext& context) {
    const std::string assetId = requireString(params, "id");
    auto asset = client.getAsset(assetId);
    if (!asset.has_value()) return std::unexpected(fromApiError(asset.error()));
    const auto note = optionalString(params, "note");
    if (note.has_value()) {
        auto valid = validateNote(*note);
        if (!valid.has_value()) return std::unexpected(valid.error());
    }
    const bool force = optionalBool(params, "force", false);

    auto guard = AssetLockGuard::acquire(context.projectPath, true);
    if (!guard.has_value()) return std::unexpected(guard.error());
    auto store = loadStore(context.projectPath);
    if (!store.has_value()) return std::unexpected(store.error());

    const std::string writer = writerTokenId(context);
    const auto existing = findLock(*store, assetId);
    const bool acquired = !existing.has_value() || existing->tokenId != writer;
    bool staleReplaced = false;
    bool replaced = false;
    if (existing.has_value() && existing->tokenId != writer) {
        auto active = ownerIsActive(context, existing->tokenId);
        if (!active.has_value()) return std::unexpected(active.error());
        if (*active && !force) return std::unexpected(lockedError(*existing));
        if (force && !hasScope(context.tokenScopes, Scope::Admin)) {
            return std::unexpected(forbiddenError(
                *existing, "breaking another token's asset lock requires the admin scope"));
        }
        staleReplaced = !*active;
        replaced = true;
    }

    AssetLockInfo& lock = findOrCreate(*store, assetId);
    if (existing.has_value() && existing->sequence != 0) {
        // Existing reservation: keep its acquisition sequence.
        lock.sequence = existing->sequence;
    } else {
        if (store->locks.size() > kMaxAssetLocks) {
            return std::unexpected(makeError(
                kRpcCapExceeded, "asset-lock-cap",
                "the project has too many asset reservations",
                nlohmann::json{{"maximum", kMaxAssetLocks}}));
        }
        lock.sequence = store->nextSequence++;
    }
    lock.tokenId = writer;
    lock.tokenName = context.tokenName;
    lock.tokenRole = context.tokenRole;
    if (note.has_value()) lock.note = *note;

    auto saved = saveStore(*store);
    if (!saved.has_value()) return std::unexpected(saved.error());
    return nlohmann::json{{"locked", true},
                          {"acquired", acquired},
                          {"refreshed", !acquired},
                          {"replaced", replaced},
                          {"stale_replaced", staleReplaced},
                          {"lock", lock.toJSON()}};
}

std::expected<nlohmann::json, ServiceError>
assetUnlock(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    const std::string assetId = requireString(params, "id");
    const bool force = optionalBool(params, "force", false);

    auto guard = AssetLockGuard::acquire(context.projectPath, true);
    if (!guard.has_value()) return std::unexpected(guard.error());
    auto store = loadStore(context.projectPath);
    if (!store.has_value()) return std::unexpected(store.error());
    const auto existing = findLock(*store, assetId);
    if (!existing.has_value()) {
        return nlohmann::json{{"locked", false}, {"released", false}, {"id", assetId}};
    }

    bool broken = false;
    bool stale = false;
    if (existing->tokenId != writerTokenId(context)) {
        auto active = ownerIsActive(context, existing->tokenId);
        if (!active.has_value()) return std::unexpected(active.error());
        stale = !*active;
        if (*active && !force) {
            return std::unexpected(forbiddenError(
                *existing, "only the lock owner or an admin can release this asset lock"));
        }
        if (force && !hasScope(context.tokenScopes, Scope::Admin)) {
            return std::unexpected(forbiddenError(
                *existing, "breaking another token's asset lock requires the admin scope"));
        }
        broken = *active;
    }

    store->locks.erase(std::remove_if(store->locks.begin(), store->locks.end(),
                                      [&](const AssetLockInfo& lock) {
                                          return lock.asset == assetId;
                                      }),
                       store->locks.end());
    auto saved = saveStore(*store);
    if (!saved.has_value()) return std::unexpected(saved.error());
    return nlohmann::json{{"locked", false},
                          {"released", true},
                          {"broken", broken},
                          {"stale", stale},
                          {"id", assetId}};
}

std::expected<nlohmann::json, ServiceError>
assetLockStatus(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    const auto requested = optionalString(params, "id");
    auto guard = AssetLockGuard::acquire(context.projectPath, false);
    if (!guard.has_value()) return std::unexpected(guard.error());
    auto store = loadStore(context.projectPath);
    if (!store.has_value()) return std::unexpected(store.error());

    auto tokens = TokenStore::load(context.projectPath, context.stateDir);
    if (!tokens.has_value()) return std::unexpected(tokens.error());
    const auto isActive = [&](const std::string& tokenId) {
        const auto token = tokens->find(tokenId);
        return token.has_value() && !token->revoked;
    };

    if (requested.has_value()) {
        const auto lock = findLock(*store, *requested);
        if (!lock.has_value()) {
            return nlohmann::json{{"locked", false}, {"id", *requested}};
        }
        AssetLockInfo view = *lock;
        view.stale = !isActive(view.tokenId);
        return nlohmann::json{{"locked", true}, {"id", *requested}, {"lock", view.toJSON()}};
    }

    nlohmann::json locks = nlohmann::json::array();
    for (auto lock : store->locks) {
        lock.stale = !isActive(lock.tokenId);
        locks.push_back(lock.toJSON());
    }
    const std::size_t count = locks.size();
    return nlohmann::json{{"locks", std::move(locks)},
                          {"count", count},
                          {"format_version", 1}};
}

}  // namespace voyabon::service::detail

// voyabon-service - persistent binary-asset reservations (Phase 7.2).
//
// Locks are advisory service state under `.voyabon/asset-locks.json`. They are
// never queued for approval: they only reserve an asset id for one token so
// concurrent editors do not silently replace binary content. The store is
// owner-only and uses a cross-process advisory lock file.
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "internal.hpp"

namespace voyabon::service::detail {

struct AssetLockInfo {
    std::string asset;
    std::string tokenId;
    std::string tokenName;
    std::string tokenRole;
    std::string note;
    std::uint64_t sequence = 0;
    bool stale = false;

    nlohmann::json toJSON() const;
};

std::filesystem::path assetLockStorePath(const std::filesystem::path& projectPath);

/// Reject an asset mutation when another active token holds the reservation.
std::expected<void, ServiceError> assertAssetUnlocked(const DispatchContext& context,
                                                      const std::string& assetId);

/// Enforcement hook for dispatch: covers asset.update/reimport/delete.
std::expected<void, ServiceError>
enforceAssetLock(const std::string& method, const nlohmann::json& params,
                 const DispatchContext& context);

std::expected<nlohmann::json, ServiceError>
assetLock(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
assetUnlock(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
assetLockStatus(api::Client& client, const nlohmann::json& params,
                const DispatchContext& context);

}  // namespace voyabon::service::detail

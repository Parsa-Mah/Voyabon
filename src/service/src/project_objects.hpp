// voyabon-service - project-document views, reads, and diffs (Phase 6).
//
// These methods expose the sealable project document set through the service.
// Sealed projects are read from `sealed/` and authenticated with the held key;
// unsealed projects are read from the project root. The typed API remains the
// write path.
#pragma once

#include <expected>

#include <nlohmann/json.hpp>

#include "internal.hpp"

namespace voyabon::service::detail {

std::expected<nlohmann::json, ServiceError>
projectList(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
projectRead(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
projectView(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
projectDiff(api::Client& client, const nlohmann::json& params, const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
projectMergePreview(api::Client& client, const nlohmann::json& params,
                    const DispatchContext& context);

}  // namespace voyabon::service::detail

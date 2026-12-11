// voyabon-service - durable asynchronous role handoffs (Phase 7.4).
//
// A handoff is advisory coordination state: it says which role should pick up
// a card/deck/template/asset next. It never grants scopes, locks an asset, or
// queues a project write; approvals and asset reservations remain the
// enforcement layer. Handoffs live in `.voyabon/handoffs.json` (owner-only,
// flock-guarded) and store only target metadata and short notes.
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>

#include <nlohmann/json.hpp>

#include "internal.hpp"

namespace voyabon::service::detail {

struct HandoffActor {
    std::string id;
    std::string name;
    std::string role;

    bool empty() const { return id.empty(); }
    nlohmann::json toJSON() const;
};

struct HandoffInfo {
    std::string id;
    std::uint64_t sequence = 0;
    std::string state;  // pending | accepted | declined | completed | cancelled
    std::string kind;   // card | deck | template | asset
    std::string targetId;
    std::string document;  // project-relative path for card/deck/template
    std::string asset;     // asset id for asset targets
    std::string etag;      // optional creator-supplied snapshot
    std::string toRole;
    std::string note;
    HandoffActor from;
    HandoffActor assignee;
    HandoffActor closedBy;
    std::string acceptNote;
    std::string closeNote;

    bool open() const { return state == "pending" || state == "accepted"; }
    nlohmann::json toJSON() const;
};

std::filesystem::path handoffStorePath(const std::filesystem::path& projectPath);

std::expected<nlohmann::json, ServiceError>
handoffCreate(api::Client& client, const nlohmann::json& params,
              const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
handoffList(api::Client& client, const nlohmann::json& params,
            const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
handoffGet(api::Client& client, const nlohmann::json& params,
           const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
handoffAccept(api::Client& client, const nlohmann::json& params,
              const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
handoffDecline(api::Client& client, const nlohmann::json& params,
               const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
handoffComplete(api::Client& client, const nlohmann::json& params,
                const DispatchContext& context);
std::expected<nlohmann::json, ServiceError>
handoffCancel(api::Client& client, const nlohmann::json& params,
              const DispatchContext& context);

}  // namespace voyabon::service::detail

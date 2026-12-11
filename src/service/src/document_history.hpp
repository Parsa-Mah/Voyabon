// voyabon-service - audit-backed document history (Phase 7.3).
//
// The audit log records change metadata for document writes: the semantic
// action, the project-relative document or asset id, the resulting etag, the
// actor, and the approval link. This module derives that metadata at request
// time and exposes the bounded, content-free history view through
// `project.history`. It never stores or returns document content, so sealed
// projects keep their plaintext out of `.voyabon/` history.
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>

#include <nlohmann/json.hpp>

#include "internal.hpp"

namespace voyabon::service::detail {

/// Content-free change metadata for one audit record.
struct ChangeTarget {
    std::string change;    // create/update/delete/import/reimport/compile/seal/unseal/handoff
    std::string document;  // project-relative path when known
    std::string asset;     // asset id when known
    std::string etag;      // resulting etag when the call succeeded
    std::string handoffId; // handoff id for handoff.* coordination calls
};

/// Derive the change metadata for an audited call. `result` is the successful
/// dispatch result, or null for denied/pending/failed calls. `apiRoot` is the
/// root the typed API served from (the sealed worktree while unlocked), used to
/// relativize absolute asset paths reported by the typed API.
ChangeTarget changeTargetFor(const std::string& method, const nlohmann::json& params,
                             const nlohmann::json* result,
                             const std::filesystem::path& apiRoot);

/// Fill missing document/asset fields from a write preview's `diff.target`.
/// This gives queued approvals (for example an asset import with an inferred
/// id) a concrete history target before execution. The preview target is
/// project-relative and contains no document content.
void applyPreviewTarget(const std::string& method, const nlohmann::json& previewDiff,
                        ChangeTarget& target);

std::expected<nlohmann::json, ServiceError>
projectHistory(api::Client& client, const nlohmann::json& params,
               const DispatchContext& context);

}  // namespace voyabon::service::detail

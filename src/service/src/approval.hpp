// voyabon-service - persistent approval queue and write previews (P5.2).
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "internal.hpp"
#include "voyabon/platform.hpp"

namespace voyabon::service::detail {

enum class ApprovalState { Pending, Executing, Approved, Rejected, Failed };

const char* approvalStateName(ApprovalState state);
std::optional<ApprovalState> approvalStateFromString(const std::string& text);

struct ApprovalDecision {
    std::string tokenId;
    std::string tokenName;
    std::string outcome;  // "approved" | "rejected"
    std::string reason;
};

struct ApprovalEntry {
    std::string id;  // apr_<sequence>
    std::uint64_t sequence = 0;
    std::string tokenId;
    std::string tokenName;
    std::string tokenRole;
    std::string client;
    std::string clientVersion;
    std::string method;
    std::vector<Scope> requiredScopes;
    // Content-free change metadata for the history view (Phase 7.3).
    std::string change;
    std::string document;
    std::string asset;
    std::string etag;
    nlohmann::json params = nlohmann::json::object();
    std::string paramsHash;
    nlohmann::json diff = nlohmann::json::object();
    nlohmann::json precondition = nlohmann::json::object();
    nlohmann::json executionParams = nlohmann::json::object();
    ApprovalState state = ApprovalState::Pending;
    std::optional<ApprovalDecision> decision;
    nlohmann::json result;
    nlohmann::json error;

    /// Public view: never includes raw params or execution params.
    nlohmann::json toViewJSON() const;
    /// Full persisted representation, including params needed for execution.
    nlohmann::json toStoreJSON() const;
    static std::expected<ApprovalEntry, ServiceError>
    fromStoreJSON(const nlohmann::json& json, const std::filesystem::path& projectPath);
};

struct WritePreview {
    nlohmann::json diff;
    nlohmann::json precondition;
    nlohmann::json executionParams;
};

/// Build a read-only structured preview for a write-class method. Returns an
/// error when the operation would fail before it starts (missing object,
/// duplicate id, invalid DSL, or an unavailable preview). Never mutates the
/// project or creates directories.
std::expected<WritePreview, ServiceError>
previewWrite(api::Client& client, const std::string& method, const nlohmann::json& params,
             const DispatchContext& context);

/// Reject a caller-supplied expectedEtag that does not match the preview's
/// current etag. Queued executions always use the snapshot etag.
std::expected<void, ServiceError>
checkPreviewEtag(const nlohmann::json& params, const WritePreview& preview);

std::filesystem::path approvalStorePath(const std::filesystem::path& projectPath);

/// Cross-process advisory lock for the approval store. Exclusive for
/// mutations, shared for reads.
class ApprovalLock {
public:
    static std::expected<ApprovalLock, ServiceError>
    acquire(const std::filesystem::path& projectPath, bool exclusive);
    ~ApprovalLock();

    ApprovalLock(ApprovalLock&& other) noexcept;
    ApprovalLock& operator=(ApprovalLock&& other) noexcept;
    ApprovalLock(const ApprovalLock&) = delete;
    ApprovalLock& operator=(const ApprovalLock&) = delete;

private:
    ApprovalLock() = default;
    platform::FileLock lock_;
};

class ApprovalStore {
public:
    static std::expected<ApprovalStore, ServiceError>
    load(const std::filesystem::path& projectPath);

    std::expected<void, ServiceError> save() const;

    std::optional<ApprovalEntry> find(const std::string& id) const;
    const std::vector<ApprovalEntry>& entries() const { return entries_; }
    std::vector<ApprovalEntry>& entries() { return entries_; }
    std::uint64_t pendingCount() const;
    std::uint64_t nextSequence() const { return nextSequence_; }

    /// Convert an `executing` entry left by a crashed service into `failed`
    /// with `execution-interrupted`. Returns the number of entries changed.
    std::uint64_t normalizeInterrupted();
    /// Drop the oldest decided entries until the total fits `maxEntries`.
    /// Pending/executing entries are never dropped.
    void prune(std::uint32_t maxEntries);

    std::uint64_t allocateSequence();

    /// Serialized size of the store document, used to keep the file under the
    /// load cap even when many large writes are queued.
    std::size_t serializedSize() const;

private:
    ApprovalStore() = default;
    nlohmann::json document() const;

    std::filesystem::path path_;
    std::filesystem::path projectPath_;
    std::vector<ApprovalEntry> entries_;
    std::uint64_t nextSequence_ = 1;
};

// --- operations -----------------------------------------------------------

/// Persist a queued write. The caller fills entry params/diff/precondition/
/// executionParams and identity/client fields; the store assigns id/sequence.
std::expected<ApprovalEntry, ServiceError>
enqueueApproval(const std::filesystem::path& projectPath, ApprovalEntry entry,
                std::uint32_t maxPending, std::uint32_t maxEntries);

std::expected<std::vector<ApprovalEntry>, ServiceError>
listApprovals(const std::filesystem::path& projectPath, const std::string& state,
              std::uint32_t limit, std::uint32_t offset);

std::expected<ApprovalEntry, ServiceError>
getApproval(const std::filesystem::path& projectPath, const std::string& id);

std::expected<ApprovalEntry, ServiceError>
approveApproval(api::Client& client, const DispatchContext& context, const std::string& id);

std::expected<ApprovalEntry, ServiceError>
rejectApproval(const DispatchContext& context, const std::string& id, const std::string& reason);

std::expected<std::uint64_t, ServiceError>
countPendingApprovals(const std::filesystem::path& projectPath);

std::expected<void, ServiceError>
recoverInterruptedApprovals(const std::filesystem::path& projectPath);

}  // namespace voyabon::service::detail

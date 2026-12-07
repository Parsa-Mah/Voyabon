// voyabon-gui - headless AI Ops control plane (post-v1.0 Phase 5, P5.5).
//
// AI Ops is not a chat panel and never runs agent code in the GUI process. It
// is a human review surface over the authenticated local service: client/token
// status, the approval queue and its structured diffs, the append-only audit
// trail, Agent Skills, and the deterministic transcript eval harness.
//
// The model has no ImGui/SDL dependency so all behavior is testable headless.
// The service remains the authority: every approval decision goes through
// `voyabon-service` with the connected token's admin scope. Skills and evals
// are read-only teaching artifacts; they cannot grant capabilities.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/eval.hpp"
#include "voyabon/service.hpp"
#include "voyabon/skills.hpp"

namespace voyabon::gui {

inline constexpr std::size_t kMaxAiOpsApprovals = 100;
inline constexpr std::size_t kMaxAiOpsAuditEntries = 200;
inline constexpr std::size_t kMaxAiOpsEvalSuites = 64;

/// Counters and endpoint metadata from `service.status`.
struct AiOpsServiceStatus {
    std::string project;
    std::string endpoint;
    std::string mcpHttpEndpoint;
    std::string serviceVersion;
    std::string apiVersion;
    std::uint32_t protocolVersion = 0;
    std::uint64_t activeClients = 0;
    std::uint64_t tokens = 0;
    std::uint64_t pendingApprovals = 0;
    std::uint64_t auditSeq = 0;
};

/// The authenticated identity of the connected control-plane client.
struct AiOpsSessionInfo {
    std::string tokenId;
    std::string project;
    std::string approvalMode;
    std::vector<service::Scope> scopes;
};

/// One approval-queue entry as returned by `approval.list`/`approval.get`.
/// The public view never contains raw write parameters, only the structured
/// diff and metadata needed for review.
struct AiOpsApproval {
    std::string id;
    std::uint64_t sequence = 0;
    std::string state;
    std::string method;
    std::string tokenName;
    std::string tokenRole;
    std::string clientName;
    std::string clientVersion;
    std::string paramsHash;
    std::vector<std::string> requiredScopes;
    nlohmann::json diff = nlohmann::json(nullptr);
    nlohmann::json decision = nlohmann::json(nullptr);
    nlohmann::json result = nlohmann::json(nullptr);
    nlohmann::json error = nlohmann::json(nullptr);

    static std::optional<AiOpsApproval> fromJSON(const nlohmann::json& json);
};

/// One audit record. No secrets or raw params are stored by the service.
struct AiOpsAuditEntry {
    std::uint64_t seq = 0;
    std::string client;
    std::string clientVersion;
    std::string tokenId;
    std::string tokenName;
    std::string method;
    std::vector<std::string> requiredScopes;
    std::string decision;
    std::string outcome;
    std::string errorCode;
    std::string approvalId;

    static std::optional<AiOpsAuditEntry> fromJSON(const nlohmann::json& json);
};

/// One discovered transcript eval suite.
struct AiOpsEvalSuite {
    std::filesystem::path path;
    std::string name;
    std::string version;
    std::size_t tasks = 0;
    std::size_t heldOut = 0;
    std::string error;  // non-empty when the suite file is invalid

    std::string label() const;
};

class AiOpsConsole {
public:
    AiOpsConsole() = default;

    // --- lifecycle --------------------------------------------------------
    /// Set the project, default socket/audit paths, and load local skills and
    /// eval suites. Does not connect to the service and never runs agent code.
    void initialize(const std::filesystem::path& projectPath);
    bool initialized() const { return initialized_; }
    const std::filesystem::path& projectPath() const { return projectPath_; }
    const std::filesystem::path& auditPath() const { return auditPath_; }

    // --- service connection ----------------------------------------------
    /// Connect to the local service at `socketPath` (default: the project's
    /// service socket) and authenticate with `tokenInput`. The token is used
    /// once for `service.hello`, never persisted, and cleared on success.
    bool connect();
    void disconnect();
    bool connected() const { return client_ != nullptr; }
    const AiOpsServiceStatus& status() const { return status_; }
    const AiOpsSessionInfo& session() const { return session_; }
    bool refreshStatus();

    // --- approvals --------------------------------------------------------
    static const std::vector<std::string>& approvalStates();
    bool refreshApprovals();
    const std::vector<AiOpsApproval>& approvals() const { return approvals_; }
    const std::string& selectedApprovalId() const { return selectedApprovalId_; }
    void selectApproval(const std::string& id);
    bool loadApproval();
    const std::optional<AiOpsApproval>& approvalDetail() const { return approvalDetail_; }
    bool approveSelected();
    bool rejectSelected(const std::string& reason = {});
    /// True after `approveSelected` saw a stale preview. The refreshed detail
    /// is shown and a second approve executes the current snapshot.
    bool requiresReReview() const { return requiresReReview_; }
    void clearReReview() { requiresReReview_ = false; }

    // --- audit ------------------------------------------------------------
    bool refreshAudit();
    const std::vector<AiOpsAuditEntry>& audit() const { return audit_; }
    /// Read the tail of an audit JSONL file. Missing files are empty, not an
    /// error; malformed lines are skipped. The newest `limit` records are kept.
    static std::vector<AiOpsAuditEntry> readAudit(const std::filesystem::path& path,
                                                  std::size_t limit,
                                                  std::string* error = nullptr);

    // --- Agent Skills (read-only) ---------------------------------------
    bool refreshSkills();
    bool skillsLoaded() const { return skills_.has_value(); }
    const std::vector<skills::Skill>& skills() const;
    const skills::Skill* selectedSkill() const;
    void selectSkill(const std::string& name);
    bool loadReference(const std::string& name);
    const std::string& referenceText() const { return referenceText_; }
    const std::string& referenceName() const { return referenceName_; }
    void clearReference();

    // --- transcript evals (deterministic, no model calls) ----------------
    bool refreshEvalSuites();
    bool evalSuitesLoaded() const { return evalSuitesLoaded_; }
    const std::vector<AiOpsEvalSuite>& evalSuites() const { return evalSuites_; }
    void selectEvalSuite(const std::string& path);
    const std::string& selectedEvalPath() const { return selectedEvalPath_; }
    bool runSelectedEval();
    const std::optional<eval::Report>& evalReport() const { return evalReport_; }
    bool evalGatePassed() const;

    // --- messages ---------------------------------------------------------
    const std::string& statusMessage() const { return statusMessage_; }
    const std::string& error() const { return error_; }
    void clearMessages();

    // UI-owned connection fields. The secret is only held until `connect()`.
    std::string socketPath;
    std::string tokenInput;
    std::string approvalStateFilter = "pending";
    std::string rejectReason;
    std::string auditFilter;

private:
    bool handleApprovalError(const service::ServiceError& error);
    void setError(const service::ServiceError& error);
    void clearClientState();

    bool initialized_ = false;
    std::filesystem::path projectPath_;
    std::filesystem::path auditPath_;
    std::unique_ptr<service::Client> client_;

    AiOpsServiceStatus status_;
    AiOpsSessionInfo session_;

    std::vector<AiOpsApproval> approvals_;
    std::string selectedApprovalId_;
    std::optional<AiOpsApproval> approvalDetail_;
    bool requiresReReview_ = false;

    std::vector<AiOpsAuditEntry> audit_;

    std::optional<skills::Catalog> skills_;
    std::string selectedSkillName_;
    std::string referenceName_;
    std::string referenceText_;

    bool evalSuitesLoaded_ = false;
    std::vector<AiOpsEvalSuite> evalSuites_;
    std::string selectedEvalPath_;
    std::optional<eval::Report> evalReport_;

    std::string statusMessage_;
    std::string error_;
};

}  // namespace voyabon::gui

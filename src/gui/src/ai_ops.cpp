// voyabon-gui - headless AI Ops control plane implementation (P5.5).
#include "ai_ops.hpp"

#include <algorithm>
#include <fstream>
#include <set>
#include <utility>

namespace voyabon::gui {

namespace {

namespace fs = std::filesystem;

std::string stringField(const nlohmann::json& object, const char* key) {
    if (!object.is_object()) return {};
    const auto found = object.find(key);
    if (found == object.end() || !found->is_string()) return {};
    return found->get<std::string>();
}

std::uint64_t uintField(const nlohmann::json& object, const char* key) {
    if (!object.is_object()) return 0;
    const auto found = object.find(key);
    if (found == object.end() || !found->is_number_unsigned()) return 0;
    return found->get<std::uint64_t>();
}

std::vector<std::string> stringArrayField(const nlohmann::json& object, const char* key) {
    std::vector<std::string> values;
    if (!object.is_object()) return values;
    const auto found = object.find(key);
    if (found == object.end() || !found->is_array()) return values;
    for (const auto& entry : *found) {
        if (entry.is_string()) values.push_back(entry.get<std::string>());
    }
    return values;
}

std::string serviceErrorMessage(const service::ServiceError& error) {
    std::string message = error.message.empty() ? "service request failed" : error.message;
    if (!error.serviceCode.empty()) message += " (" + error.serviceCode + ")";
    return message;
}

fs::path canonicalPath(const fs::path& path) {
    std::error_code error;
    const auto canonical = fs::weakly_canonical(path, error);
    return error ? path.lexically_normal() : canonical;
}

void addEvalRoot(std::vector<fs::path>& roots, std::set<std::string>& seen,
                 const fs::path& path) {
    std::error_code error;
    if (!fs::is_directory(path, error) || error) return;
    const auto canonical = canonicalPath(path);
    if (!seen.insert(canonical.string()).second) return;
    roots.push_back(canonical);
}

}  // namespace

std::optional<AiOpsApproval> AiOpsApproval::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) return std::nullopt;
    AiOpsApproval approval;
    approval.id = stringField(json, "id");
    if (approval.id.empty()) return std::nullopt;
    approval.sequence = uintField(json, "sequence");
    approval.state = stringField(json, "state");
    approval.method = stringField(json, "method");
    approval.paramsHash = stringField(json, "params_hash");
    approval.requiredScopes = stringArrayField(json, "required_scopes");
    if (json.contains("token") && json.at("token").is_object()) {
        approval.tokenName = stringField(json.at("token"), "name");
        approval.tokenRole = stringField(json.at("token"), "role");
    }
    if (json.contains("client") && json.at("client").is_object()) {
        approval.clientName = stringField(json.at("client"), "name");
        approval.clientVersion = stringField(json.at("client"), "version");
    }
    if (json.contains("diff")) approval.diff = json.at("diff");
    if (json.contains("decision")) approval.decision = json.at("decision");
    if (json.contains("result")) approval.result = json.at("result");
    if (json.contains("error")) approval.error = json.at("error");
    return approval;
}

std::optional<AiOpsAuditEntry> AiOpsAuditEntry::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) return std::nullopt;
    AiOpsAuditEntry entry;
    entry.seq = uintField(json, "seq");
    entry.client = stringField(json, "client");
    entry.clientVersion = stringField(json, "client_version");
    entry.tokenId = stringField(json, "token_id");
    entry.tokenName = stringField(json, "token_name");
    entry.method = stringField(json, "method");
    entry.requiredScopes = stringArrayField(json, "required_scopes");
    entry.decision = stringField(json, "decision");
    entry.outcome = stringField(json, "outcome");
    entry.errorCode = stringField(json, "error");
    entry.approvalId = stringField(json, "approval_id");
    return entry;
}

std::string AiOpsEvalSuite::label() const {
    const std::string fallback = path.filename().string();
    std::string text = name.empty() ? fallback : name;
    if (!version.empty()) text += " " + version;
    if (!error.empty()) text += " (invalid)";
    return text;
}

void AiOpsConsole::initialize(const std::filesystem::path& projectPath) {
    projectPath_ = canonicalPath(projectPath);
    auditPath_ = service::defaultAuditPath(projectPath_);
    if (socketPath.empty()) socketPath = service::defaultSocketPath(projectPath_).string();
    initialized_ = true;
    clearMessages();
    refreshSkills();
    refreshEvalSuites();
}

void AiOpsConsole::clearMessages() {
    statusMessage_.clear();
    error_.clear();
}

void AiOpsConsole::setError(const service::ServiceError& error) {
    error_ = serviceErrorMessage(error);
}

bool AiOpsConsole::connect() {
    clearMessages();
    if (!initialized_) {
        error_ = "AI Ops is not initialized";
        return false;
    }
    if (tokenInput.empty()) {
        error_ = "a service token is required (use `voyabon token create`)";
        return false;
    }
    const std::string token = tokenInput;
    if (client_ != nullptr) disconnect();

    const fs::path path =
        socketPath.empty() ? service::defaultSocketPath(projectPath_) : fs::path(socketPath);
    service::ClientOptions options;
    options.socketPath = path;
    auto client = std::make_unique<service::Client>(options);
    auto connected = client->connect();
    if (!connected.has_value()) {
        setError(connected.error());
        return false;
    }
    auto hello = client->hello(token, "voyabon-gui", service::kServiceVersion);
    if (!hello.has_value()) {
        setError(hello.error());
        return false;
    }

    client_ = std::move(client);
    socketPath = path.string();
    session_.tokenId = stringField(*hello, "client_id");
    session_.project = stringField(*hello, "project");
    session_.approvalMode = stringField(*hello, "approval");
    session_.scopes.clear();
    for (const auto& name : stringArrayField(*hello, "scopes")) {
        if (const auto scope = service::scopeFromString(name); scope.has_value()) {
            session_.scopes.push_back(*scope);
        }
    }
    tokenInput.clear();
    refreshStatus();
    refreshApprovals();
    refreshAudit();
    statusMessage_ = "connected to " + path.string();
    return true;
}

void AiOpsConsole::disconnect() {
    if (client_ != nullptr) {
        client_->close();
        client_.reset();
    }
    tokenInput.clear();
    clearClientState();
    statusMessage_ = "disconnected";
}

void AiOpsConsole::clearClientState() {
    status_ = AiOpsServiceStatus{};
    session_ = AiOpsSessionInfo{};
    approvals_.clear();
    selectedApprovalId_.clear();
    approvalDetail_.reset();
    requiresReReview_ = false;
    audit_.clear();
}

bool AiOpsConsole::refreshStatus() {
    clearMessages();
    if (client_ == nullptr) {
        error_ = "connect to the service first";
        return false;
    }
    auto result = client_->status();
    if (!result.has_value()) {
        setError(result.error());
        return false;
    }
    const nlohmann::json& json = *result;
    status_.project = stringField(json, "project");
    status_.endpoint = stringField(json, "endpoint");
    status_.mcpHttpEndpoint = stringField(json, "mcp_http_endpoint");
    status_.serviceVersion = stringField(json, "service_version");
    status_.apiVersion = stringField(json, "api_version");
    status_.protocolVersion = static_cast<std::uint32_t>(uintField(json, "protocol_version"));
    status_.activeClients = uintField(json, "active_clients");
    status_.tokens = uintField(json, "tokens");
    status_.pendingApprovals = uintField(json, "approvals_pending");
    status_.auditSeq = uintField(json, "audit_seq");
    statusMessage_ = "service status refreshed";
    return true;
}

const std::vector<std::string>& AiOpsConsole::approvalStates() {
    static const std::vector<std::string> states = {"all",    "pending", "executing",
                                                    "approved", "rejected", "failed"};
    return states;
}

bool AiOpsConsole::refreshApprovals() {
    clearMessages();
    if (client_ == nullptr) {
        error_ = "connect to the service first";
        return false;
    }
    if (!service::hasScope(session_.scopes, service::Scope::Admin)) {
        approvals_.clear();
        approvalDetail_.reset();
        selectedApprovalId_.clear();
        statusMessage_ = "the approval queue requires an admin token";
        return false;
    }
    nlohmann::json params = nlohmann::json::object();
    params["state"] = approvalStateFilter.empty() ? "all" : approvalStateFilter;
    params["limit"] = static_cast<std::uint32_t>(kMaxAiOpsApprovals);
    auto result = client_->approvalList(params);
    if (!result.has_value()) {
        approvals_.clear();
        approvalDetail_.reset();
        selectedApprovalId_.clear();
        setError(result.error());
        return false;
    }
    approvals_.clear();
    if (result->contains("approvals") && result->at("approvals").is_array()) {
        for (const auto& entry : result->at("approvals")) {
            if (auto approval = AiOpsApproval::fromJSON(entry); approval.has_value()) {
                approvals_.push_back(std::move(*approval));
            }
        }
    }
    if (result->contains("pending") && result->at("pending").is_number_unsigned()) {
        status_.pendingApprovals = result->at("pending").get<std::uint64_t>();
    }
    if (selectedApprovalId_.empty() && !approvals_.empty()) {
        selectedApprovalId_ = approvals_.front().id;
        approvalDetail_.reset();
    }
    if (!selectedApprovalId_.empty() && !approvalDetail_.has_value()) {
        (void)loadApproval();
    }
    statusMessage_ = std::to_string(approvals_.size()) + " approval(s) in state '" +
                     params["state"].get<std::string>() + "'";
    return true;
}

void AiOpsConsole::selectApproval(const std::string& id) {
    selectedApprovalId_ = id;
    approvalDetail_.reset();
    requiresReReview_ = false;
    if (client_ != nullptr && !id.empty()) (void)loadApproval();
}

bool AiOpsConsole::loadApproval() {
    clearMessages();
    if (client_ == nullptr) {
        error_ = "connect to the service first";
        return false;
    }
    if (selectedApprovalId_.empty()) {
        error_ = "select an approval first";
        return false;
    }
    auto result = client_->approvalGet(selectedApprovalId_);
    if (!result.has_value()) return handleApprovalError(result.error());
    if (!result->contains("approval")) {
        error_ = "invalid approval response";
        return false;
    }
    auto approval = AiOpsApproval::fromJSON(result->at("approval"));
    if (!approval.has_value()) {
        error_ = "invalid approval response";
        return false;
    }
    approvalDetail_ = std::move(*approval);
    requiresReReview_ = false;
    statusMessage_ = "approval " + selectedApprovalId_ + " loaded";
    return true;
}

bool AiOpsConsole::handleApprovalError(const service::ServiceError& error) {
    setError(error);
    if (!error.data.is_object()) return false;
    const auto found = error.data.find("approval");
    if (found == error.data.end() || !found->is_object()) return false;
    if (auto approval = AiOpsApproval::fromJSON(*found); approval.has_value()) {
        approvalDetail_ = std::move(*approval);
        requiresReReview_ = error.serviceCode == "approval-stale";
    }
    return false;
}

bool AiOpsConsole::approveSelected() {
    clearMessages();
    if (client_ == nullptr) {
        error_ = "connect to the service first";
        return false;
    }
    if (!approvalDetail_.has_value() && !loadApproval()) return false;
    if (!approvalDetail_.has_value()) {
        error_ = "select an approval first";
        return false;
    }
    if (approvalDetail_->state != "pending") {
        error_ = "only pending approvals can be approved";
        return false;
    }
    requiresReReview_ = false;
    auto result = client_->approvalApprove(approvalDetail_->id);
    if (!result.has_value()) return handleApprovalError(result.error());
    if (!result->contains("approval")) {
        error_ = "invalid approval response";
        return false;
    }
    auto approval = AiOpsApproval::fromJSON(result->at("approval"));
    if (!approval.has_value()) {
        error_ = "invalid approval response";
        return false;
    }
    approvalDetail_ = std::move(*approval);
    if (approvalDetail_->state == "failed") {
        std::string failure = "approval execution failed";
        if (approvalDetail_->error.is_object()) {
            const std::string message = stringField(approvalDetail_->error, "message");
            if (!message.empty()) failure = message;
        }
        refreshApprovals();
        refreshAudit();
        refreshStatus();
        error_ = failure;
        return false;
    }
    refreshApprovals();
    refreshAudit();
    refreshStatus();
    statusMessage_ = "approval " + approvalDetail_->id + " approved and executed";
    return true;
}

bool AiOpsConsole::rejectSelected(const std::string& reason) {
    clearMessages();
    if (client_ == nullptr) {
        error_ = "connect to the service first";
        return false;
    }
    if (!approvalDetail_.has_value() && !loadApproval()) return false;
    if (!approvalDetail_.has_value()) {
        error_ = "select an approval first";
        return false;
    }
    if (approvalDetail_->state != "pending") {
        error_ = "only pending approvals can be rejected";
        return false;
    }
    auto result = client_->approvalReject(approvalDetail_->id, reason);
    if (!result.has_value()) return handleApprovalError(result.error());
    if (!result->contains("approval")) {
        error_ = "invalid approval response";
        return false;
    }
    auto approval = AiOpsApproval::fromJSON(result->at("approval"));
    if (!approval.has_value()) {
        error_ = "invalid approval response";
        return false;
    }
    approvalDetail_ = std::move(*approval);
    requiresReReview_ = false;
    refreshApprovals();
    refreshAudit();
    refreshStatus();
    statusMessage_ = "approval " + approvalDetail_->id + " rejected";
    return true;
}

bool AiOpsConsole::refreshAudit() {
    clearMessages();
    if (auditPath_.empty()) {
        error_ = "no audit log path";
        return false;
    }
    std::string readError;
    audit_ = readAudit(auditPath_, kMaxAiOpsAuditEntries, &readError);
    if (!readError.empty()) {
        error_ = readError;
        return false;
    }
    statusMessage_ = std::to_string(audit_.size()) + " audit record(s)";
    return true;
}

std::vector<AiOpsAuditEntry> AiOpsConsole::readAudit(const std::filesystem::path& path,
                                                     std::size_t limit, std::string* error) {
    std::vector<AiOpsAuditEntry> entries;
    if (error != nullptr) error->clear();
    std::error_code fileError;
    const bool exists = fs::exists(path, fileError) && !fileError;
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        if (exists && error != nullptr) *error = "cannot read audit log: " + path.string();
        return entries;
    }
    std::string line;
    std::size_t skipped = 0;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        try {
            const auto json = nlohmann::json::parse(line);
            auto entry = AiOpsAuditEntry::fromJSON(json);
            if (!entry.has_value()) {
                ++skipped;
                continue;
            }
            entries.push_back(std::move(*entry));
            if (limit > 0 && entries.size() > limit) entries.erase(entries.begin());
        } catch (const std::exception&) {
            ++skipped;
        }
    }
    if (skipped > 0 && error != nullptr) {
        *error = "skipped " + std::to_string(skipped) + " malformed audit line(s)";
    }
    return entries;
}

bool AiOpsConsole::refreshSkills() {
    clearMessages();
    auto catalog = skills::Catalog::load(skills::defaultRoots(projectPath_));
    if (!catalog.has_value()) {
        skills_.reset();
        selectedSkillName_.clear();
        clearReference();
        error_ = "skills: " + catalog.error().code + ": " + catalog.error().message;
        return false;
    }
    skills_ = std::move(*catalog);
    if (!selectedSkillName_.empty() && skills_->find(selectedSkillName_) == nullptr) {
        selectedSkillName_.clear();
        clearReference();
    }
    statusMessage_ = std::to_string(skills_->skills().size()) + " skill(s) loaded";
    return true;
}

const std::vector<skills::Skill>& AiOpsConsole::skills() const {
    static const std::vector<skills::Skill> empty;
    return skills_.has_value() ? skills_->skills() : empty;
}

const skills::Skill* AiOpsConsole::selectedSkill() const {
    if (!skills_.has_value() || selectedSkillName_.empty()) return nullptr;
    return skills_->find(selectedSkillName_);
}

void AiOpsConsole::selectSkill(const std::string& name) {
    if (!skills_.has_value() || skills_->find(name) == nullptr) return;
    selectedSkillName_ = name;
    clearReference();
}

bool AiOpsConsole::loadReference(const std::string& name) {
    clearMessages();
    if (!skills_.has_value()) {
        error_ = "load skills first";
        return false;
    }
    if (selectedSkillName_.empty()) {
        error_ = "select a skill first";
        return false;
    }
    auto reference = skills_->readReference(selectedSkillName_, name);
    if (!reference.has_value()) {
        error_ = "reference: " + reference.error().code + ": " + reference.error().message;
        return false;
    }
    referenceName_ = name;
    referenceText_ = std::move(*reference);
    statusMessage_ = "loaded reference " + name;
    return true;
}

void AiOpsConsole::clearReference() {
    referenceName_.clear();
    referenceText_.clear();
}

bool AiOpsConsole::refreshEvalSuites() {
    clearMessages();
    std::vector<fs::path> roots;
    std::set<std::string> seen;
    fs::path current = projectPath_;
    for (int depth = 0; depth < 4 && !current.empty(); ++depth) {
        addEvalRoot(roots, seen, current / "evals");
        const fs::path parent = current.parent_path();
        if (parent == current) break;
        current = parent;
    }
    std::error_code pathError;
    const auto cwd = fs::current_path(pathError);
    if (!pathError) addEvalRoot(roots, seen, cwd / "evals");
    const auto installed = skills::installedSkillsRoot();
    if (!installed.empty()) addEvalRoot(roots, seen, installed.parent_path() / "evals");

    std::vector<fs::path> suites;
    for (const auto& root : roots) {
        std::vector<fs::path> files;
        std::error_code error;
        for (auto it = fs::directory_iterator(root, error);
             !error && it != fs::directory_iterator(); it.increment(error)) {
            if (!it->is_regular_file(error)) continue;
            if (it->path().extension() != ".json") continue;
            files.push_back(it->path());
        }
        std::sort(files.begin(), files.end());
        for (const auto& file : files) suites.push_back(file);
    }

    evalSuites_.clear();
    for (const auto& path : suites) {
        if (evalSuites_.size() >= kMaxAiOpsEvalSuites) break;
        AiOpsEvalSuite suite;
        suite.path = path;
        auto loaded = eval::Suite::load(path);
        if (!loaded.has_value()) {
            suite.name = path.stem().string();
            suite.error = loaded.error().code + ": " + loaded.error().message;
        } else {
            suite.name = loaded->name;
            suite.version = loaded->version;
            suite.tasks = loaded->tasks.size();
            for (const auto& task : loaded->tasks) {
                if (task.heldOut) ++suite.heldOut;
            }
        }
        evalSuites_.push_back(std::move(suite));
    }
    evalSuitesLoaded_ = true;
    if (!selectedEvalPath_.empty()) {
        const auto found = std::find_if(
            evalSuites_.begin(), evalSuites_.end(),
            [&](const AiOpsEvalSuite& suite) { return suite.path.string() == selectedEvalPath_; });
        if (found == evalSuites_.end()) selectedEvalPath_.clear();
    }
    if (selectedEvalPath_.empty() && !evalSuites_.empty()) {
        selectedEvalPath_ = evalSuites_.front().path.string();
    }
    evalReport_.reset();
    statusMessage_ = std::to_string(evalSuites_.size()) + " eval suite(s) found";
    return true;
}

void AiOpsConsole::selectEvalSuite(const std::string& path) {
    const auto found = std::find_if(
        evalSuites_.begin(), evalSuites_.end(),
        [&](const AiOpsEvalSuite& suite) { return suite.path.string() == path; });
    if (found == evalSuites_.end()) return;
    selectedEvalPath_ = found->path.string();
    evalReport_.reset();
}

bool AiOpsConsole::runSelectedEval() {
    clearMessages();
    const auto found = std::find_if(
        evalSuites_.begin(), evalSuites_.end(),
        [&](const AiOpsEvalSuite& suite) { return suite.path.string() == selectedEvalPath_; });
    if (found == evalSuites_.end()) {
        error_ = "select an eval suite first";
        return false;
    }
    if (!found->error.empty()) {
        error_ = "eval suite: " + found->error;
        return false;
    }
    auto suite = eval::Suite::load(found->path);
    if (!suite.has_value()) {
        error_ = "eval suite: " + suite.error().code + ": " + suite.error().message;
        return false;
    }
    if (!skills_.has_value()) (void)refreshSkills();
    eval::EvaluateOptions options;
    options.tools = eval::defaultToolCatalog();
    options.skills = skills_.has_value() ? &*skills_ : nullptr;
    options.transcriptDirectory =
        found->path.parent_path() / fs::path(suite->transcripts);
    auto report = eval::evaluate(*suite, options);
    if (!report.has_value()) {
        error_ = "eval: " + report.error().code + ": " + report.error().message;
        return false;
    }
    evalReport_ = std::move(*report);
    statusMessage_ = "eval: " + std::to_string(evalReport_->passed) + "/" +
                     std::to_string(evalReport_->total) + " passed, held-out " +
                     std::to_string(evalReport_->heldOutPassed) + "/" +
                     std::to_string(evalReport_->heldOutTotal);
    return true;
}

bool AiOpsConsole::evalGatePassed() const {
    return evalReport_.has_value() && evalReport_->ok() && evalReport_->heldOutOk();
}

}  // namespace voyabon::gui

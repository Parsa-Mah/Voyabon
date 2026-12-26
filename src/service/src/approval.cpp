// voyabon-service - persistent approval queue, previews, and decisions (P5.2).
#include "approval.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "asset_locks.hpp"
#include "diff.hpp"
#include "document_history.hpp"
#include "vault_store.hpp"
#include "voyabon/dsl.hpp"
#include "voyabon/effects.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/util.hpp"

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;

constexpr std::uint64_t kMaxApprovalStoreBytes = 16ull * 1024ull * 1024ull;
constexpr std::size_t kMaxDiffChanges = 500;
constexpr std::size_t kMaxRejectReason = 1024;

ServiceError approvalNotFound(const std::string& id) {
    return makeError(kRpcInvalidParams, "approval-not-found",
                     "approval not found: " + id, nlohmann::json{{"id", id}});
}

ServiceError alreadyDecided(const ApprovalEntry& entry) {
    return makeError(kRpcApprovalDecided, "approval-decided",
                     "approval has already been decided",
                     nlohmann::json{{"approval", entry.toViewJSON()}});
}

std::string relativeProjectPath(const fs::path& projectRoot, const fs::path& path) {
    std::error_code error;
    const fs::path relative = fs::relative(path, projectRoot, error);
    return error ? path.generic_string() : relative.generic_string();
}

std::expected<nlohmann::json, ServiceError> readJsonOrNull(const fs::path& path) {
    std::error_code error;
    if (!fs::is_regular_file(path, error) || error) return nlohmann::json(nullptr);
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return std::unexpected(makeError(kRpcInternalError, "read-failed",
                                         "cannot read " + path.string(),
                                         nlohmann::json{{"file", path.string()}}));
    }
    try {
        nlohmann::json json;
        in >> json;
        return json;
    } catch (const std::exception&) {
        return std::unexpected(makeError(kRpcInternalError, "invalid-json",
                                         "invalid JSON in approval state file",
                                         nlohmann::json{{"file", path.string()}}));
    }
}

std::string hashFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return "0x0";
    const std::string bytes((std::istreambuf_iterator<char>(in)),
                            std::istreambuf_iterator<char>());
    return core::formatHashHex(core::fnv1a64(bytes));
}

std::string cardsTreeHash(const fs::path& projectPath) {
    const fs::path cardsDir = projectPath / "cards";
    std::vector<fs::path> files;
    std::error_code error;
    if (fs::is_directory(cardsDir, error) && !error) {
        for (fs::directory_iterator it(cardsDir, error), end; !error && it != end;
             it.increment(error)) {
            if (!it->is_regular_file(error) || error) continue;
            const std::string extension = it->path().extension().string();
            if (extension != ".dsl" && extension != ".json") continue;
            files.push_back(it->path());
        }
    }
    std::sort(files.begin(), files.end(), [&](const fs::path& a, const fs::path& b) {
        return relativeProjectPath(projectPath, a) < relativeProjectPath(projectPath, b);
    });
    std::string aggregate;
    for (const auto& file : files) {
        aggregate += relativeProjectPath(projectPath, file);
        aggregate += ':';
        aggregate += hashFile(file);
        aggregate += '\n';
    }
    return core::formatHashHex(core::fnv1a64(aggregate));
}

std::expected<std::vector<std::string>, ServiceError>
normalizePreviewTags(const std::vector<std::string>& tags) {
    std::vector<std::string> normalized;
    normalized.reserve(tags.size());
    for (const auto& raw : tags) {
        const std::string tag = core::trimWhitespace(raw);
        if (tag.empty()) {
            return std::unexpected(makeError(kRpcInvalidParams, "invalid-tag",
                                             "asset tags must not be empty",
                                             nlohmann::json{{"field", "tags"}}));
        }
        if (tag.size() > 64) {
            return std::unexpected(makeError(kRpcInvalidParams, "invalid-tag",
                                             "asset tags must be at most 64 characters",
                                             nlohmann::json{{"field", "tags"}}));
        }
        for (const char c : tag) {
            if (static_cast<unsigned char>(c) < 0x20) {
                return std::unexpected(makeError(
                    kRpcInvalidParams, "invalid-tag",
                    "asset tags must not contain control characters",
                    nlohmann::json{{"field", "tags"}}));
            }
        }
        normalized.push_back(tag);
    }
    std::sort(normalized.begin(), normalized.end());
    normalized.erase(std::unique(normalized.begin(), normalized.end()), normalized.end());
    if (normalized.size() > 32) {
        return std::unexpected(makeError(kRpcInvalidParams, "too-many-tags",
                                         "an asset may have at most 32 tags",
                                         nlohmann::json{{"field", "tags"}}));
    }
    return normalized;
}

template <typename T>
std::expected<T, ServiceError> fromApi(std::expected<T, api::ApiError> result) {
    if (!result.has_value()) return std::unexpected(fromApiError(result.error()));
    return std::move(*result);
}

bool apiErrorHasCode(const api::ApiError& error, const std::string& code) {
    const core::ErrorRecord* first = error.first();
    return first != nullptr && first->code == code;
}

std::expected<WritePreview, ServiceError>
previewCompile(const DispatchContext& context, const nlohmann::json& executionParams) {
    auto compiled = dsl::compileProjectInMemory(documentRoot(context));
    if (!compiled.valid) {
        const std::string code =
            compiled.errors.empty() ? "compile-failed" : compiled.errors.front().code;
        const std::string message =
            compiled.errors.empty() ? "card sources did not compile"
                                    : compiled.errors.front().message;
        return std::unexpected(
            makeError(kRpcApiError, code, message, compiled.toJSON()));
    }

    nlohmann::json files = nlohmann::json::array();
    std::uint64_t added = 0;
    std::uint64_t modified = 0;
    std::uint64_t unchanged = 0;
    for (const auto& card : compiled.cards) {
        const std::string path = "cards/" + card.id + ".json";
        auto existing = readJsonOrNull(documentRoot(context) / path);
        if (!existing.has_value()) return std::unexpected(existing.error());
        const nlohmann::json after = card.toJSON();
        std::string status;
        if (existing->is_null()) {
            status = "added";
            ++added;
        } else if (*existing == after) {
            status = "unchanged";
            ++unchanged;
        } else {
            status = "modified";
            ++modified;
        }
        if (status == "unchanged") continue;
        files.push_back(nlohmann::json{
            {"path", path}, {"status", status},
            {"diff", diffJson(*existing, after, JsonDiffOptions{kMaxDiffChanges})}});
    }

    WritePreview preview;
    preview.diff = nlohmann::json{
        {"operation", "compile"},
        {"files", std::move(files)},
        {"summary", nlohmann::json{{"added", added},
                                   {"modified", modified},
                                   {"unchanged", unchanged}}}};
    preview.precondition =
        nlohmann::json{{"kind", "compile"}, {"hash", cardsTreeHash(documentRoot(context))}};
    preview.executionParams = executionParams;
    return preview;
}

std::expected<nlohmann::json, ServiceError>
previewReferences(const std::vector<api::AssetReference>& references) {
    nlohmann::json array = nlohmann::json::array();
    for (const auto& reference : references) array.push_back(reference.toJSON());
    return array;
}

bool compileRequested(const nlohmann::json& params) {
    const auto found = params.find("compile");
    if (found == params.end() || found->is_null() || !found->is_boolean()) return true;
    return found->get<bool>();
}

bool nonEmptyLogPath(const nlohmann::json& params) {
    const auto found = params.find("logPath");
    return found != params.end() && found->is_string() && !found->get<std::string>().empty();
}

std::string firstJsonString(const nlohmann::json& value, const std::string& key,
                            const std::string& fallback = "") {
    const auto found = value.find(key);
    if (found == value.end() || !found->is_string()) return fallback;
    return found->get<std::string>();
}

nlohmann::json targetDiff(nlohmann::json diff, const std::string& target) {
    diff["target"] = target;
    return diff;
}

std::expected<ApprovalEntry, ServiceError> findAndReplace(ApprovalStore& store,
                                                          const ApprovalEntry& entry) {
    for (auto& candidate : store.entries()) {
        if (candidate.id == entry.id) {
            candidate = entry;
            return entry;
        }
    }
    return std::unexpected(approvalNotFound(entry.id));
}

std::expected<std::uint64_t, ServiceError> appendAudit(const DispatchContext& context,
                                                       AuditRecord record) {
    if (!context.auditAppend) return std::uint64_t{0};
    return context.auditAppend(std::move(record));
}

AuditRecord entryAuditRecord(const ApprovalEntry& entry, const std::string& decision,
                             const std::string& outcome, const std::string& errorCode) {
    AuditRecord record;
    record.client = entry.client;
    record.clientVersion = entry.clientVersion;
    record.tokenId = entry.tokenId;
    record.tokenName = entry.tokenName;
    record.tokenRole = entry.tokenRole;
    record.method = entry.method;
    record.requiredScopes = entry.requiredScopes;
    record.decision = decision;
    record.outcome = outcome;
    record.errorCode = errorCode;
    record.paramsHash = entry.paramsHash;
    record.approvalId = entry.id;
    record.change = entry.change;
    record.document = entry.document;
    record.asset = entry.asset;
    record.etag = entry.etag;
    return record;
}

std::expected<void, ServiceError> persist(const ApprovalStore& store) { return store.save(); }

}  // namespace

// --- states ---------------------------------------------------------------

const char* approvalStateName(ApprovalState state) {
    switch (state) {
        case ApprovalState::Pending: return "pending";
        case ApprovalState::Executing: return "executing";
        case ApprovalState::Approved: return "approved";
        case ApprovalState::Rejected: return "rejected";
        case ApprovalState::Failed: return "failed";
    }
    return "pending";
}

std::optional<ApprovalState> approvalStateFromString(const std::string& text) {
    if (text == "pending") return ApprovalState::Pending;
    if (text == "executing") return ApprovalState::Executing;
    if (text == "approved") return ApprovalState::Approved;
    if (text == "rejected") return ApprovalState::Rejected;
    if (text == "failed") return ApprovalState::Failed;
    return std::nullopt;
}

// --- approval entry -------------------------------------------------------

nlohmann::json ApprovalEntry::toViewJSON() const {
    nlohmann::json view = nlohmann::json::object();
    view["id"] = id;
    view["sequence"] = sequence;
    view["state"] = approvalStateName(state);
    view["method"] = method;
    view["required_scopes"] = scopeNames(requiredScopes);
    view["token"] = nlohmann::json{
        {"id", tokenId}, {"name", tokenName}, {"role", tokenRole}};
    view["client"] = nlohmann::json{{"name", client}, {"version", clientVersion}};
    view["params_hash"] = paramsHash;
    view["diff"] = diff;
    if (!change.empty()) view["change"] = change;
    if (!document.empty()) view["document"] = document;
    if (!asset.empty()) view["asset"] = asset;
    if (!etag.empty()) view["etag"] = etag;
    if (decision.has_value()) {
        view["decision"] = nlohmann::json{
            {"by", nlohmann::json{{"id", decision->tokenId},
                                  {"name", decision->tokenName}}},
            {"outcome", decision->outcome},
            {"reason", decision->reason}};
    } else {
        view["decision"] = nullptr;
    }
    view["result"] = result.is_null() ? nlohmann::json(nullptr) : result;
    view["error"] = error.is_null() ? nlohmann::json(nullptr) : error;
    return view;
}

nlohmann::json ApprovalEntry::toStoreJSON() const {
    nlohmann::json stored = toViewJSON();
    stored["params"] = params;
    stored["execution_params"] = executionParams;
    stored["precondition"] = precondition;
    return stored;
}

std::expected<ApprovalEntry, ServiceError>
ApprovalEntry::fromStoreJSON(const nlohmann::json& json,
                             const std::filesystem::path& projectPath) {
    (void)projectPath;
    if (!json.is_object()) {
        return std::unexpected(makeError(kRpcInternalError, "approval-store-invalid",
                                         "approval entry must be an object"));
    }
    ApprovalEntry entry;
    const auto invalid = [](const std::string& message) {
        return std::unexpected(makeError(kRpcInternalError, "approval-store-invalid", message));
    };

    const auto idIt = json.find("id");
    if (idIt == json.end() || !idIt->is_string() || idIt->get<std::string>().empty()) {
        return invalid("approval entry is missing a string id");
    }
    entry.id = idIt->get<std::string>();
    entry.sequence = json.value("sequence", 0ull);
    if (entry.sequence == 0) return invalid("approval entry is missing a sequence");

    entry.tokenId = json.value("token_id", "");
    entry.tokenName = json.value("token_name", "");
    entry.tokenRole = json.value("token_role", "");
    if (json.contains("token") && json.at("token").is_object()) {
        entry.tokenId = firstJsonString(json.at("token"), "id", entry.tokenId);
        entry.tokenName = firstJsonString(json.at("token"), "name", entry.tokenName);
        entry.tokenRole = firstJsonString(json.at("token"), "role", entry.tokenRole);
    }
    entry.client = json.value("client_name", "");
    entry.clientVersion = json.value("client_version", "");
    if (json.contains("client") && json.at("client").is_object()) {
        entry.client = firstJsonString(json.at("client"), "name", entry.client);
        entry.clientVersion = firstJsonString(json.at("client"), "version", entry.clientVersion);
    }
    entry.method = json.value("method", "");
    if (entry.method.empty()) return invalid("approval entry is missing a method");
    entry.change = json.value("change", "");
    entry.document = json.value("document", "");
    entry.asset = json.value("asset", "");
    entry.etag = json.value("etag", "");

    if (json.contains("required_scopes") && json.at("required_scopes").is_array()) {
        for (const auto& scopeValue : json.at("required_scopes")) {
            if (!scopeValue.is_string()) return invalid("invalid required_scopes");
            const auto scope = scopeFromString(scopeValue.get<std::string>());
            if (!scope.has_value()) return invalid("unknown required scope");
            entry.requiredScopes.push_back(*scope);
        }
    }
    entry.paramsHash = json.value("params_hash", "");
    entry.diff = json.value("diff", nlohmann::json::object());
    entry.precondition = json.value("precondition", nlohmann::json::object());
    entry.params = json.value("params", nlohmann::json::object());
    entry.executionParams = json.value("execution_params", entry.params);
    entry.result = json.value("result", nlohmann::json(nullptr));
    entry.error = json.value("error", nlohmann::json(nullptr));

    const auto stateText = json.value("state", "pending");
    const auto state = approvalStateFromString(stateText);
    if (!state.has_value()) return invalid("unknown approval state: " + stateText);
    entry.state = *state;

    if (json.contains("decision") && json.at("decision").is_object()) {
        const auto& decisionJson = json.at("decision");
        ApprovalDecision decision;
        if (decisionJson.contains("by") && decisionJson.at("by").is_object()) {
            decision.tokenId = firstJsonString(decisionJson.at("by"), "id");
            decision.tokenName = firstJsonString(decisionJson.at("by"), "name");
        }
        decision.outcome = decisionJson.value("outcome", "");
        decision.reason = decisionJson.value("reason", "");
        entry.decision = std::move(decision);
    }
    return entry;
}

// --- store ----------------------------------------------------------------

fs::path approvalStorePath(const fs::path& projectPath) {
    return canonicalProjectPath(projectPath) / ".voyabon" / "approvals.json";
}

ApprovalLock::ApprovalLock(ApprovalLock&& other) noexcept = default;

ApprovalLock& ApprovalLock::operator=(ApprovalLock&& other) noexcept = default;

ApprovalLock::~ApprovalLock() = default;

std::expected<ApprovalLock, ServiceError>
ApprovalLock::acquire(const std::filesystem::path& projectPath, bool exclusive) {
    const fs::path directory = approvalStorePath(projectPath).parent_path();
    auto ensured = ensurePrivateDirectory(directory);
    if (!ensured.has_value()) return std::unexpected(ensured.error());

    const fs::path lockPath = directory / "approvals.lock";
    auto lockFile = platform::acquireFileLock(
        lockPath, exclusive ? platform::LockMode::Exclusive : platform::LockMode::Shared);
    if (!lockFile.has_value()) {
        return std::unexpected(makeError(
            kRpcInternalError, "approval-lock-failed",
            "cannot lock the approval store: " + lockFile.error().message,
            nlohmann::json{{"file", lockPath.string()}, {"error", lockFile.error().message}}));
    }
    ApprovalLock lock;
    lock.lock_ = std::move(*lockFile);
    return lock;
}

std::expected<ApprovalStore, ServiceError>
ApprovalStore::load(const std::filesystem::path& projectPath) {
    ApprovalStore store;
    store.projectPath_ = canonicalProjectPath(projectPath);
    store.path_ = approvalStorePath(store.projectPath_);

    std::error_code error;
    if (!fs::exists(store.path_, error) || error) {
        if (error) {
            return std::unexpected(makeError(
                kRpcInternalError, "approval-store-unreadable",
                "cannot inspect the approval store: " + store.path_.string(),
                nlohmann::json{{"file", store.path_.string()}}));
        }
        return store;
    }
    const auto size = fs::file_size(store.path_, error);
    if (error || size > kMaxApprovalStoreBytes) {
        return std::unexpected(makeError(
            kRpcInternalError, "approval-store-invalid",
            error ? "cannot stat the approval store" : "approval store exceeds 16 MiB",
            nlohmann::json{{"file", store.path_.string()}}));
    }

    std::ifstream in(store.path_, std::ios::binary);
    if (!in.is_open()) {
        return std::unexpected(makeError(
            kRpcInternalError, "approval-store-unreadable",
            "cannot open the approval store: " + store.path_.string(),
            nlohmann::json{{"file", store.path_.string()}}));
    }
    nlohmann::json json;
    try {
        in >> json;
    } catch (const std::exception&) {
        return std::unexpected(makeError(kRpcInternalError, "approval-store-invalid",
                                         "malformed approval store",
                                         nlohmann::json{{"file", store.path_.string()}}));
    }
    if (!json.is_object()) {
        return std::unexpected(makeError(kRpcInternalError, "approval-store-invalid",
                                         "approval store must be a JSON object",
                                         nlohmann::json{{"file", store.path_.string()}}));
    }
    const auto version = json.find("format_version");
    if (version == json.end() || !version->is_number_integer() ||
        version->get<std::int64_t>() != 1) {
        return std::unexpected(makeError(kRpcInternalError, "approval-store-version",
                                         "unsupported approval store format_version",
                                         nlohmann::json{{"file", store.path_.string()}}));
    }
    const auto project = json.find("project");
    if (project == json.end() || !project->is_string() ||
        project->get<std::string>() != store.projectPath_.generic_string()) {
        return std::unexpected(makeError(kRpcUnauthorized, "approval-store-project-mismatch",
                                         "approval store belongs to a different project",
                                         nlohmann::json{{"file", store.path_.string()}}));
    }

    const auto next = json.find("next_sequence");
    if (next != json.end()) {
        if (!next->is_number_unsigned() || next->get<std::uint64_t>() == 0) {
            return std::unexpected(makeError(kRpcInternalError, "approval-store-invalid",
                                             "next_sequence must be a positive unsigned integer",
                                             nlohmann::json{{"file", store.path_.string()}}));
        }
        store.nextSequence_ = next->get<std::uint64_t>();
    }

    const auto entries = json.find("entries");
    if (entries == json.end() || !entries->is_array()) {
        return std::unexpected(makeError(kRpcInternalError, "approval-store-invalid",
                                         "approval store is missing an entries array",
                                         nlohmann::json{{"file", store.path_.string()}}));
    }
    std::set<std::string> ids;
    for (const auto& entryJson : *entries) {
        std::expected<ApprovalEntry, ServiceError> entry =
            std::unexpected(makeError(kRpcInternalError, "approval-store-invalid",
                                      "cannot parse approval entry"));
        try {
            entry = ApprovalEntry::fromStoreJSON(entryJson, store.projectPath_);
        } catch (const nlohmann::json::exception&) {
            return std::unexpected(makeError(
                kRpcInternalError, "approval-store-invalid",
                "approval entry has invalid field types",
                nlohmann::json{{"file", store.path_.string()}}));
        }
        if (!entry.has_value()) return std::unexpected(entry.error());
        if (!ids.insert(entry->id).second) {
            return std::unexpected(makeError(kRpcInternalError, "approval-store-invalid",
                                             "duplicate approval id in store",
                                             nlohmann::json{{"id", entry->id}}));
        }
        store.nextSequence_ = std::max(store.nextSequence_, entry->sequence + 1);
        store.entries_.push_back(std::move(*entry));
    }
    std::sort(store.entries_.begin(), store.entries_.end(),
              [](const ApprovalEntry& a, const ApprovalEntry& b) {
                  return a.sequence < b.sequence;
              });
    return store;
}

std::expected<void, ServiceError> ApprovalStore::save() const {
    return writeFileAtomic0600(path_, document().dump(2) + "\n");
}

nlohmann::json ApprovalStore::document() const {
    nlohmann::json entries = nlohmann::json::array();
    for (const auto& entry : entries_) entries.push_back(entry.toStoreJSON());
    return nlohmann::json{{"format_version", 1},
                          {"project", projectPath_.generic_string()},
                          {"next_sequence", nextSequence_},
                          {"entries", std::move(entries)}};
}

std::size_t ApprovalStore::serializedSize() const {
    return document().dump(2).size();
}

std::optional<ApprovalEntry> ApprovalStore::find(const std::string& id) const {
    for (const auto& entry : entries_) {
        if (entry.id == id) return entry;
    }
    return std::nullopt;
}

std::uint64_t ApprovalStore::pendingCount() const {
    return static_cast<std::uint64_t>(std::count_if(
        entries_.begin(), entries_.end(), [](const ApprovalEntry& entry) {
            return entry.state == ApprovalState::Pending ||
                   entry.state == ApprovalState::Executing;
        }));
}

std::uint64_t ApprovalStore::normalizeInterrupted() {
    std::uint64_t changed = 0;
    for (auto& entry : entries_) {
        if (entry.state != ApprovalState::Executing) continue;
        entry.state = ApprovalState::Failed;
        entry.result = nullptr;
        entry.params = nlohmann::json::object();
        entry.executionParams = nlohmann::json::object();
        entry.error = makeError(
            kRpcInternalError, "execution-interrupted",
            "the service stopped while this approved write was executing; "
            "it was not retried",
            nlohmann::json{{"id", entry.id}})
                         .toJSON();
        ++changed;
    }
    return changed;
}

void ApprovalStore::prune(std::uint32_t maxEntries) {
    if (maxEntries == 0) return;
    while (entries_.size() > maxEntries) {
        auto victim = std::find_if(entries_.begin(), entries_.end(),
                                   [](const ApprovalEntry& entry) {
                                       return entry.state != ApprovalState::Pending &&
                                              entry.state != ApprovalState::Executing;
                                   });
        if (victim == entries_.end()) break;
        entries_.erase(victim);
    }
}

std::uint64_t ApprovalStore::allocateSequence() { return nextSequence_++; }

// --- operations -----------------------------------------------------------

std::expected<ApprovalEntry, ServiceError>
enqueueApproval(const std::filesystem::path& projectPath, ApprovalEntry entry,
                std::uint32_t maxPending, std::uint32_t maxEntries) {
    auto lock = ApprovalLock::acquire(projectPath, true);
    if (!lock.has_value()) return std::unexpected(lock.error());

    auto store = ApprovalStore::load(projectPath);
    if (!store.has_value()) return std::unexpected(store.error());
    if (store->normalizeInterrupted() > 0) {
        auto saved = persist(*store);
        if (!saved.has_value()) return std::unexpected(saved.error());
    }
    if (maxPending != 0 && store->pendingCount() >= maxPending) {
        return std::unexpected(makeError(
            kRpcCapExceeded, "approval-queue-full",
            "the approval queue is full; wait for a decision or raise the cap",
            nlohmann::json{{"pending", store->pendingCount()}, {"maximum", maxPending}}));
    }

    const std::uint64_t sequence = store->allocateSequence();
    entry.id = "apr_" + std::to_string(sequence);
    entry.sequence = sequence;
    entry.state = ApprovalState::Pending;
    store->entries().push_back(entry);
    store->prune(maxEntries);
    if (store->serializedSize() + 1024 > kMaxApprovalStoreBytes) {
        store->entries().pop_back();
        return std::unexpected(makeError(
            kRpcCapExceeded, "approval-store-full",
            "the approval store is near its size limit; decide or reject pending entries",
            nlohmann::json{{"maximum_bytes", kMaxApprovalStoreBytes}}));
    }
    auto saved = persist(*store);
    if (!saved.has_value()) return std::unexpected(saved.error());
    return entry;
}

std::expected<std::vector<ApprovalEntry>, ServiceError>
listApprovals(const std::filesystem::path& projectPath, const std::string& state,
              std::uint32_t limit, std::uint32_t offset) {
    std::optional<ApprovalState> wanted;
    if (state != "all") {
        wanted = approvalStateFromString(state);
        if (!wanted.has_value()) {
            return std::unexpected(makeError(kRpcInvalidParams, "invalid-state",
                                             "unknown approval state: " + state,
                                             nlohmann::json{{"state", state}}));
        }
    }

    auto lock = ApprovalLock::acquire(projectPath, false);
    if (!lock.has_value()) return std::unexpected(lock.error());
    auto store = ApprovalStore::load(projectPath);
    if (!store.has_value()) return std::unexpected(store.error());

    std::vector<ApprovalEntry> filtered;
    for (const auto& entry : store->entries()) {
        if (wanted.has_value() && entry.state != *wanted) continue;
        filtered.push_back(entry);
    }
    if (offset >= filtered.size()) return std::vector<ApprovalEntry>{};
    const std::uint32_t effectiveLimit = limit == 0 ? 50 : limit;
    const auto begin = filtered.begin() + static_cast<std::ptrdiff_t>(offset);
    const auto end = begin + static_cast<std::ptrdiff_t>(
                                 std::min<std::size_t>(effectiveLimit, filtered.end() - begin));
    return std::vector<ApprovalEntry>(begin, end);
}

std::expected<ApprovalEntry, ServiceError>
getApproval(const std::filesystem::path& projectPath, const std::string& id) {
    auto lock = ApprovalLock::acquire(projectPath, false);
    if (!lock.has_value()) return std::unexpected(lock.error());
    auto store = ApprovalStore::load(projectPath);
    if (!store.has_value()) return std::unexpected(store.error());
    auto entry = store->find(id);
    if (!entry.has_value()) return std::unexpected(approvalNotFound(id));
    return *entry;
}

std::expected<ApprovalEntry, ServiceError>
approveApproval(api::Client& client, const DispatchContext& context, const std::string& id) {
    // Hold the project mutation guard across preview recheck and execution so
    // the approval's preconditions stay atomic against concurrent writers.
    std::lock_guard<std::recursive_mutex> mutationGuard(projectMutationMutex());
    auto lock = ApprovalLock::acquire(context.projectPath, true);
    if (!lock.has_value()) return std::unexpected(lock.error());
    auto store = ApprovalStore::load(context.projectPath);
    if (!store.has_value()) return std::unexpected(store.error());
    if (store->normalizeInterrupted() > 0) {
        auto saved = persist(*store);
        if (!saved.has_value()) return std::unexpected(saved.error());
    }

    auto found = store->find(id);
    if (!found.has_value()) return std::unexpected(approvalNotFound(id));
    ApprovalEntry entry = *found;
    if (entry.state != ApprovalState::Pending) {
        return std::unexpected(alreadyDecided(entry));
    }

    auto tokens = TokenStore::load(context.projectPath, context.stateDir);
    if (!tokens.has_value()) return std::unexpected(tokens.error());
    const auto owner = tokens->find(entry.tokenId);
    if (!owner.has_value() || owner->revoked) {
        entry.state = ApprovalState::Failed;
        entry.result = nullptr;
        entry.error = makeError(kRpcUnauthorized, "owner-revoked",
                                "the token that submitted this approval is revoked or missing",
                                nlohmann::json{{"id", entry.tokenId}})
                          .toJSON();
        entry.params = nlohmann::json::object();
        entry.executionParams = nlohmann::json::object();
        auto replaced = findAndReplace(*store, entry);
        if (!replaced.has_value()) return std::unexpected(replaced.error());
        auto saved = persist(*store);
        if (!saved.has_value()) return std::unexpected(saved.error());
        (void)appendAudit(context, entryAuditRecord(entry, "denied", "failed", "owner-revoked"));
        return std::unexpected(makeError(
            kRpcUnauthorized, "owner-revoked",
            "the token that submitted this approval is revoked or missing",
            nlohmann::json{{"approval", entry.toViewJSON()}}));
    }

    DispatchContext ownerContext = context;
    ownerContext.writeOwnerTokenId = entry.tokenId;
    auto preview = previewWrite(client, entry.method, entry.executionParams, ownerContext);
    if (!preview.has_value()) {
        entry.state = ApprovalState::Failed;
        entry.result = nullptr;
        entry.error = preview.error().toJSON();
        entry.params = nlohmann::json::object();
        entry.executionParams = nlohmann::json::object();
        auto replaced = findAndReplace(*store, entry);
        if (!replaced.has_value()) return std::unexpected(replaced.error());
        auto saved = persist(*store);
        if (!saved.has_value()) return std::unexpected(saved.error());
        (void)appendAudit(context, entryAuditRecord(entry, "denied", "failed",
                                                    preview.error().serviceCode));
        return std::unexpected(preview.error());
    }

    if (preview->precondition != entry.precondition) {
        entry.diff = preview->diff;
        entry.precondition = preview->precondition;
        entry.executionParams = preview->executionParams;
        auto replaced = findAndReplace(*store, entry);
        if (!replaced.has_value()) return std::unexpected(replaced.error());
        auto saved = persist(*store);
        if (!saved.has_value()) return std::unexpected(saved.error());
        return std::unexpected(makeError(
            kRpcApprovalStale, "approval-stale",
            "the project changed since this preview was queued; review the refreshed diff",
            nlohmann::json{{"approval", entry.toViewJSON()}}));
    }

    entry.state = ApprovalState::Executing;
    entry.decision = ApprovalDecision{context.tokenId, context.tokenName, "approved", ""};
    auto replaced = findAndReplace(*store, entry);
    if (!replaced.has_value()) return std::unexpected(replaced.error());
    auto saved = persist(*store);
    if (!saved.has_value()) return std::unexpected(saved.error());

    auto executed = dispatch(client, entry.method, entry.executionParams, ownerContext);
    if (executed.has_value()) {
        entry.state = ApprovalState::Approved;
        entry.result = *executed;
        entry.error = nullptr;
        const auto target =
            changeTargetFor(entry.method, entry.params, &*executed, context.apiRoot);
        if (!target.change.empty()) entry.change = target.change;
        if (!target.document.empty()) entry.document = target.document;
        if (!target.asset.empty()) entry.asset = target.asset;
        entry.etag = target.etag;
    } else {
        entry.state = ApprovalState::Failed;
        entry.result = nullptr;
        entry.error = executed.error().toJSON();
    }
    entry.params = nlohmann::json::object();
    entry.executionParams = nlohmann::json::object();
    replaced = findAndReplace(*store, entry);
    if (!replaced.has_value()) return std::unexpected(replaced.error());
    saved = persist(*store);
    if (!saved.has_value()) return std::unexpected(saved.error());

    const std::string errorCode =
        executed.has_value() ? "" : executed.error().serviceCode;
    auto executionAudit = appendAudit(
        context, entryAuditRecord(entry, "allowed", executed.has_value() ? "ok" : "error",
                                  errorCode));
    if (!executionAudit.has_value()) return std::unexpected(executionAudit.error());
    return entry;
}

std::expected<ApprovalEntry, ServiceError>
rejectApproval(const DispatchContext& context, const std::string& id,
               const std::string& reason) {
    if (reason.size() > kMaxRejectReason) {
        return std::unexpected(makeError(kRpcInvalidParams, "invalid-reason",
                                         "reject reason is too long",
                                         nlohmann::json{{"maximum", kMaxRejectReason}}));
    }
    auto lock = ApprovalLock::acquire(context.projectPath, true);
    if (!lock.has_value()) return std::unexpected(lock.error());
    auto store = ApprovalStore::load(context.projectPath);
    if (!store.has_value()) return std::unexpected(store.error());
    if (store->normalizeInterrupted() > 0) {
        auto saved = persist(*store);
        if (!saved.has_value()) return std::unexpected(saved.error());
    }

    auto found = store->find(id);
    if (!found.has_value()) return std::unexpected(approvalNotFound(id));
    ApprovalEntry entry = *found;
    if (entry.state != ApprovalState::Pending) {
        return std::unexpected(alreadyDecided(entry));
    }

    entry.state = ApprovalState::Rejected;
    entry.result = nullptr;
    entry.error = nullptr;
    entry.decision = ApprovalDecision{context.tokenId, context.tokenName, "rejected", reason};
    entry.params = nlohmann::json::object();
    entry.executionParams = nlohmann::json::object();
    auto replaced = findAndReplace(*store, entry);
    if (!replaced.has_value()) return std::unexpected(replaced.error());
    auto saved = persist(*store);
    if (!saved.has_value()) return std::unexpected(saved.error());

    auto executionAudit =
        appendAudit(context, entryAuditRecord(entry, "denied", "rejected", ""));
    if (!executionAudit.has_value()) return std::unexpected(executionAudit.error());
    return entry;
}

std::expected<std::uint64_t, ServiceError>
countPendingApprovals(const std::filesystem::path& projectPath) {
    auto lock = ApprovalLock::acquire(projectPath, false);
    if (!lock.has_value()) return std::unexpected(lock.error());
    auto store = ApprovalStore::load(projectPath);
    if (!store.has_value()) return std::unexpected(store.error());
    return store->pendingCount();
}

std::expected<void, ServiceError>
recoverInterruptedApprovals(const std::filesystem::path& projectPath) {
    auto lock = ApprovalLock::acquire(projectPath, true);
    if (!lock.has_value()) return std::unexpected(lock.error());
    auto store = ApprovalStore::load(projectPath);
    if (!store.has_value()) return std::unexpected(store.error());
    if (store->normalizeInterrupted() == 0) return {};
    return store->save();
}

// --- previews -------------------------------------------------------------

std::expected<void, ServiceError>
checkPreviewEtag(const nlohmann::json& params, const WritePreview& preview) {
    const auto provided = params.find("expectedEtag");
    if (provided == params.end() || provided->is_null()) return {};
    if (!provided->is_string()) {
        return std::unexpected(makeError(kRpcInvalidParams, "invalid-type",
                                         "'expectedEtag' must be a string",
                                         nlohmann::json{{"field", "expectedEtag"}}));
    }
    const auto actual = preview.precondition.find("etag");
    if (actual == preview.precondition.end() || !actual->is_string()) return {};
    if (provided->get<std::string>() == actual->get<std::string>()) return {};
    return std::unexpected(makeError(
        kRpcApiError, "version-mismatch",
        "object changed since it was read (expected etag " + provided->get<std::string>() +
            ", actual " + actual->get<std::string>() + ")",
        nlohmann::json{{"expected", provided->get<std::string>()},
                       {"actual", actual->get<std::string>()}}));
}

std::expected<WritePreview, ServiceError>
previewWrite(api::Client& client, const std::string& method, const nlohmann::json& params,
             const DispatchContext& context) {
    try {
        const auto validateCardForPreview = [&](const core::CardDefinition& card)
            -> std::optional<ServiceError> {
            if (card.effects.size() > duel::kMaxCardEffects) {
                return makeError(
                    kRpcApiError, "too-many-effects",
                    "card '" + card.id + "' declares " + std::to_string(card.effects.size()) +
                        " effects; the maximum is " + std::to_string(duel::kMaxCardEffects),
                    nlohmann::json{{"id", card.id}, {"maximum", duel::kMaxCardEffects}});
            }
            std::error_code existsError;
            const bool hasDuelConfig =
                fs::exists(documentRoot(context) / "duel.json", existsError) && !existsError;
            if (!hasDuelConfig) return std::nullopt;
            auto parsed = duel::parseCardEffects(card);
            if (!parsed.has_value()) {
                return makeError(kRpcApiError, parsed.error().code, parsed.error().message,
                                 parsed.error().context.is_object()
                                     ? parsed.error().context
                                     : nlohmann::json::object());
            }
            return std::nullopt;
        };
        if (method == "card.create") {
            const core::CardDefinition card = parseCard(params);
            const std::string target = "cards/" + card.id + ".json";
            auto existing = client.getCard(card.id);
            if (existing.has_value()) {
                return std::unexpected(makeError(
                    kRpcApiError, "duplicate-id", "duplicate card id: " + card.id,
                    nlohmann::json{{"id", card.id}}));
            }
            if (!apiErrorHasCode(existing.error(), "card-not-found")) {
                return std::unexpected(fromApiError(existing.error()));
            }
            if (auto error = validateCardForPreview(card)) return std::unexpected(*error);
            WritePreview preview;
            preview.diff = targetDiff(
                diffJson(nullptr, card.toJSON(), JsonDiffOptions{kMaxDiffChanges}), target);
            preview.precondition = nlohmann::json{{"target", target}, {"exists", false}};
            preview.executionParams = nlohmann::json{{"card", card.toJSON()}};
            return preview;
        }

        if (method == "card.update" || method == "card.addEffect") {
            core::CardDefinition card;
            std::string id;
            std::optional<core::EffectRecord> effect;
            if (method == "card.update") {
                card = parseCard(params);
                id = card.id;
            } else {
                id = requireString(params, "cardId");
                effect = parseEffect(params);
            }
            auto current = fromApi(client.getCard(id));
            if (!current.has_value()) return std::unexpected(current.error());
            if (effect.has_value()) {
                if (current->card.effects.size() >= duel::kMaxCardEffects) {
                    return std::unexpected(makeError(
                        kRpcApiError, "too-many-effects",
                        "card '" + id + "' already has the maximum of " +
                            std::to_string(duel::kMaxCardEffects) + " effects",
                        nlohmann::json{{"id", id},
                                       {"maximum", duel::kMaxCardEffects}}));
                }
                card = current->card;
                card.effects.push_back(*effect);
            }
            if (auto error = validateCardForPreview(card)) return std::unexpected(*error);
            const std::string target = relativeProjectPath(documentRoot(context), current->file);
            WritePreview preview;
            preview.diff = targetDiff(
                diffJson(current->card.toJSON(), card.toJSON(),
                         JsonDiffOptions{kMaxDiffChanges}),
                target);
            preview.precondition = nlohmann::json{{"target", target},
                                                  {"etag", current->etag}};
            if (method == "card.update") {
                preview.executionParams = nlohmann::json{
                    {"card", card.toJSON()}, {"expectedEtag", current->etag}};
            } else {
                preview.executionParams = nlohmann::json{
                    {"cardId", id},
                    {"effect", effect->toJSON()},
                    {"expectedEtag", current->etag}};
            }
            return preview;
        }

        if (method == "card.delete") {
            const std::string id = requireString(params, "id");
            auto current = fromApi(client.getCard(id));
            if (!current.has_value()) return std::unexpected(current.error());
            const std::string target = relativeProjectPath(documentRoot(context), current->file);
            nlohmann::json references = nlohmann::json::array();
            auto decks = fromApi(client.listDecks());
            if (!decks.has_value()) return std::unexpected(decks.error());
            for (const auto& deck : *decks) {
                const auto hasCard = [&](const std::vector<core::Deck::Entry>& entries) {
                    for (const auto& entry : entries) {
                        if (entry.cardId == id) return true;
                    }
                    return false;
                };
                if (hasCard(deck.deck.cards)) {
                    references.push_back(nlohmann::json{{"kind", "deck"},
                                                        {"id", deck.deck.id},
                                                        {"field", "cards"}});
                } else if (hasCard(deck.deck.sideboard)) {
                    references.push_back(nlohmann::json{{"kind", "deck"},
                                                        {"id", deck.deck.id},
                                                        {"field", "sideboard"}});
                }
            }
            WritePreview preview;
            preview.diff = targetDiff(
                diffJson(current->card.toJSON(), nullptr,
                         JsonDiffOptions{kMaxDiffChanges}),
                target);
            if (!references.empty()) preview.diff["references"] = references;
            preview.precondition = nlohmann::json{{"target", target},
                                                  {"etag", current->etag}};
            preview.executionParams = nlohmann::json{
                {"id", id},
                {"force", optionalBool(params, "force", false)},
                {"expectedEtag", current->etag}};
            return preview;
        }

        if (method == "deck.update") {
            const core::Deck deck = parseDeck(params);
            auto current = fromApi(client.getDeck(deck.id));
            if (!current.has_value()) return std::unexpected(current.error());
            const std::string target = relativeProjectPath(documentRoot(context), current->file);
            WritePreview preview;
            preview.diff = targetDiff(
                diffJson(api::deckToJSON(current->deck), api::deckToJSON(deck),
                         JsonDiffOptions{kMaxDiffChanges}),
                target);
            preview.precondition = nlohmann::json{{"target", target},
                                                  {"etag", current->etag}};
            preview.executionParams = nlohmann::json{
                {"deck", api::deckToJSON(deck)}, {"expectedEtag", current->etag}};
            return preview;
        }

        if (method == "asset.import") {
            const std::string sourceValue = requireString(params, "source");
            auto sourcePath = resolveImportPath(documentRoot(context), context.importRoots,
                                               sourceValue);
            if (!sourcePath.has_value()) return std::unexpected(sourcePath.error());
            auto inspected = fromApi(client.inspectAssetSource(
                *sourcePath, optionalString(params, "id")));
            if (!inspected.has_value()) return std::unexpected(inspected.error());
            const api::AssetSourceInspection& source = *inspected;

            auto existing = client.getAsset(source.id);
            bool identical = false;
            if (existing.has_value()) {
                identical = existing->asset.kind == source.kind &&
                            existing->asset.contentHash == source.contentHash &&
                            existing->asset.bytes == source.bytes;
                if (!identical) {
                    return std::unexpected(makeError(
                        kRpcApiError, "asset-exists",
                        "asset id '" + source.id +
                            "' already exists with different content; use reimportAsset",
                        nlohmann::json{{"id", source.id},
                                       {"existing_hash", existing->asset.contentHash},
                                       {"new_hash", source.contentHash}}));
                }
            } else if (!apiErrorHasCode(existing.error(), "asset-not-found")) {
                return std::unexpected(fromApiError(existing.error()));
            }

            auto tags = normalizePreviewTags(optionalStringArray(params, "tags"));
            if (!tags.has_value()) return std::unexpected(tags.error());
            api::Asset asset;
            asset.id = source.id;
            asset.kind = source.kind;
            asset.file = source.file;
            asset.contentHash = source.contentHash;
            asset.bytes = source.bytes;
            asset.image = source.image;
            asset.source = optionalString(params, "source_note").value_or(
                sourcePath->string());
            asset.license = optionalString(params, "license").value_or("");
            asset.tags = *tags;

            WritePreview preview;
            const std::string target = source.file.generic_string();
            const nlohmann::json after =
                identical ? existing->asset.toJSON() : asset.toJSON();
            preview.diff = targetDiff(
                diffJson(identical ? existing->asset.toJSON() : nlohmann::json(nullptr), after,
                         JsonDiffOptions{kMaxDiffChanges}),
                target);
            preview.precondition = nlohmann::json{
                {"target", target},
                {"exists", identical},
                {"source_hash", source.contentHash}};
            if (identical) preview.precondition["etag"] = existing->etag;
            preview.executionParams = params;
            return preview;
        }

        if (method == "asset.update") {
            const std::string id = requireString(params, "id");
            auto current = fromApi(client.getAsset(id));
            if (!current.has_value()) return std::unexpected(current.error());
            auto unlocked = assertAssetUnlocked(context, id);
            if (!unlocked.has_value()) return std::unexpected(unlocked.error());
            const api::AssetMetadataPatch patch = parseAssetPatch(params);
            api::Asset asset = current->asset;
            nlohmann::json execution{{"id", id}, {"expectedEtag", current->etag}};
            if (patch.tags.has_value()) {
                auto tags = normalizePreviewTags(*patch.tags);
                if (!tags.has_value()) return std::unexpected(tags.error());
                asset.tags = *tags;
                execution["tags"] = *tags;
            }
            if (patch.license.has_value()) {
                asset.license = *patch.license;
                execution["license"] = *patch.license;
            }
            if (patch.source.has_value()) {
                asset.source = *patch.source;
                execution["source"] = *patch.source;
            }
            const std::string target =
                relativeProjectPath(documentRoot(context), current->metaFile);
            WritePreview preview;
            preview.diff =
                targetDiff(diffJson(current->asset.toJSON(), asset.toJSON(),
                                    JsonDiffOptions{kMaxDiffChanges}),
                           target);
            preview.precondition = nlohmann::json{{"target", target},
                                                  {"etag", current->etag}};
            preview.executionParams = std::move(execution);
            return preview;
        }

        if (method == "asset.reimport") {
            const std::string id = requireString(params, "id");
            const std::string sourceValue = requireString(params, "source");
            auto current = fromApi(client.getAsset(id));
            if (!current.has_value()) return std::unexpected(current.error());
            auto unlocked = assertAssetUnlocked(context, id);
            if (!unlocked.has_value()) return std::unexpected(unlocked.error());
            auto sourcePath = resolveImportPath(documentRoot(context), context.importRoots,
                                               sourceValue);
            if (!sourcePath.has_value()) return std::unexpected(sourcePath.error());
            auto inspected = fromApi(
                client.inspectAssetSource(*sourcePath, std::optional<std::string>(id)));
            if (!inspected.has_value()) return std::unexpected(inspected.error());
            if (inspected->kind != current->asset.kind) {
                return std::unexpected(makeError(
                    kRpcApiError, "asset-kind-mismatch",
                    "reimport source must have the same kind as asset '" + id + "'",
                    nlohmann::json{{"id", id},
                                   {"kind", api::assetKindName(current->asset.kind)}}));
            }
            api::Asset asset = current->asset;
            asset.file = inspected->file;
            asset.contentHash = inspected->contentHash;
            asset.bytes = inspected->bytes;
            asset.image = inspected->image;
            asset.source = sourcePath->string();

            const std::string target =
                relativeProjectPath(documentRoot(context), current->metaFile);
            WritePreview preview;
            preview.diff =
                targetDiff(diffJson(current->asset.toJSON(), asset.toJSON(),
                                    JsonDiffOptions{kMaxDiffChanges}),
                           target);
            preview.precondition = nlohmann::json{
                {"target", target},
                {"etag", current->etag},
                {"source_hash", inspected->contentHash}};
            preview.executionParams = nlohmann::json{
                {"id", id}, {"source", sourceValue}, {"expectedEtag", current->etag}};
            return preview;
        }

        if (method == "asset.delete") {
            const std::string id = requireString(params, "id");
            auto current = fromApi(client.getAsset(id));
            if (!current.has_value()) return std::unexpected(current.error());
            auto unlocked = assertAssetUnlocked(context, id);
            if (!unlocked.has_value()) return std::unexpected(unlocked.error());
            auto references = fromApi(client.assetReferences(id));
            if (!references.has_value()) return std::unexpected(references.error());
            auto referenceJson = previewReferences(*references);
            if (!referenceJson.has_value()) return std::unexpected(referenceJson.error());
            const std::string target =
                relativeProjectPath(documentRoot(context), current->metaFile);
            WritePreview preview;
            preview.diff = targetDiff(
                diffJson(current->asset.toJSON(), nullptr,
                         JsonDiffOptions{kMaxDiffChanges}),
                target);
            if (!referenceJson->empty()) preview.diff["references"] = *referenceJson;
            preview.precondition = nlohmann::json{{"target", target},
                                                  {"etag", current->etag}};
            preview.executionParams = nlohmann::json{
                {"id", id},
                {"force", optionalBool(params, "force", false)},
                {"expectedEtag", current->etag}};
            return preview;
        }

        if (method == "template.create") {
            const api::CardTemplate cardTemplate = parseTemplate(params);
            const std::string target = "templates/" + cardTemplate.id + ".json";
            auto existing = client.getTemplate(cardTemplate.id);
            if (existing.has_value()) {
                return std::unexpected(makeError(
                    kRpcApiError, "template-exists",
                    "template '" + cardTemplate.id + "' already exists",
                    nlohmann::json{{"id", cardTemplate.id}}));
            }
            if (!apiErrorHasCode(existing.error(), "template-not-found")) {
                return std::unexpected(fromApiError(existing.error()));
            }
            WritePreview preview;
            preview.diff = targetDiff(
                diffJson(nullptr, cardTemplate.toJSON(), JsonDiffOptions{kMaxDiffChanges}),
                target);
            preview.precondition = nlohmann::json{{"target", target}, {"exists", false}};
            preview.executionParams = nlohmann::json{{"template", cardTemplate.toJSON()}};
            return preview;
        }

        if (method == "template.update") {
            const api::CardTemplate cardTemplate = parseTemplate(params);
            auto current = fromApi(client.getTemplate(cardTemplate.id));
            if (!current.has_value()) return std::unexpected(current.error());
            const std::string target = relativeProjectPath(documentRoot(context), current->file);
            WritePreview preview;
            preview.diff = targetDiff(
                diffJson(current->cardTemplate.toJSON(), cardTemplate.toJSON(),
                         JsonDiffOptions{kMaxDiffChanges}),
                target);
            preview.precondition = nlohmann::json{{"target", target},
                                                  {"etag", current->etag}};
            preview.executionParams = nlohmann::json{
                {"template", cardTemplate.toJSON()}, {"expectedEtag", current->etag}};
            return preview;
        }

        if (method == "template.delete") {
            const std::string id = requireString(params, "id");
            auto current = fromApi(client.getTemplate(id));
            if (!current.has_value()) return std::unexpected(current.error());
            auto references = fromApi(client.templateReferences(id));
            if (!references.has_value()) return std::unexpected(references.error());
            auto referenceJson = previewReferences(*references);
            if (!referenceJson.has_value()) return std::unexpected(referenceJson.error());
            const std::string target = relativeProjectPath(documentRoot(context), current->file);
            WritePreview preview;
            preview.diff = targetDiff(
                diffJson(current->cardTemplate.toJSON(), nullptr,
                         JsonDiffOptions{kMaxDiffChanges}),
                target);
            if (!referenceJson->empty()) preview.diff["references"] = *referenceJson;
            preview.precondition = nlohmann::json{{"target", target},
                                                  {"etag", current->etag}};
            preview.executionParams = nlohmann::json{
                {"id", id},
                {"force", optionalBool(params, "force", false)},
                {"expectedEtag", current->etag}};
            return preview;
        }

        if (method == "authoring.compile") {
            return previewCompile(context, params);
        }

        if (method == "check.run") {
            if (!compileRequested(params)) {
                return std::unexpected(makeError(
                    kRpcInternalError, "approval-preview-unavailable",
                    "check.run is not a write when compile is false",
                    nlohmann::json{{"method", method}}));
            }
            auto compiled = previewCompile(context, params);
            if (!compiled.has_value()) return std::unexpected(compiled.error());
            WritePreview preview;
            preview.diff = nlohmann::json{{"operation", "check"},
                                          {"compile", compiled->diff}};
            preview.precondition = compiled->precondition;
            preview.executionParams = compiled->executionParams;
            return preview;
        }

        if (method == "simulation.massSimulate" || method == "simulation.balance" ||
            method == "simulation.archive") {
            const std::string logValue = requireString(params, "logPath");
            auto resolved = resolveWritePathDryRun(context.projectPath, logValue);
            if (!resolved.has_value()) return std::unexpected(resolved.error());
            const std::string target =
                relativeProjectPath(context.projectPath, *resolved);
            WritePreview preview;
            preview.diff = nlohmann::json{
                {"operation", method == "simulation.archive" ? "archive" : "log-append"},
                {"target", target}};
            if (params.contains("matches")) preview.diff["matches"] = params.at("matches");
            preview.precondition = nlohmann::json{{"kind", "append"}, {"target", target}};
            preview.executionParams = params;
            return preview;
        }

        if (method == "object.write" || method == "object.delete") {
            auto path = canonicalObjectPath(requireString(params, "path"));
            if (!path.has_value()) return std::unexpected(path.error());
            const fs::path target = sealedObjectPath(context.projectPath, *path);
            const std::string etag = sealedObjectEtag(target);
            nlohmann::json before = nlohmann::json{{"exists", etag != "0x0"}};
            if (etag != "0x0") before["etag"] = etag;
            WritePreview preview;
            if (method == "object.write") {
                auto content = objectContent(params);
                if (!content.has_value()) return std::unexpected(content.error());
                preview.diff = nlohmann::json{
                    {"operation", "object-write"},
                    {"target", *path},
                    {"before", std::move(before)},
                    {"after", nlohmann::json{{"exists", true}, {"bytes", content->size()}}}};
            } else {
                preview.diff = nlohmann::json{
                    {"operation", "object-delete"},
                    {"target", *path},
                    {"before", std::move(before)},
                    {"after", nlohmann::json{{"exists", false}}}};
            }
            preview.precondition = nlohmann::json{{"target", *path}, {"etag", etag}};
            preview.executionParams = params;
            return preview;
        }

        return std::unexpected(makeError(
            kRpcInternalError, "approval-preview-unavailable",
            "no approval preview is implemented for this write method",
            nlohmann::json{{"method", method}}));
    } catch (const ParamError& error) {
        return std::unexpected(error.error);
    } catch (const nlohmann::json::exception&) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-params",
            "invalid params for approval preview",
            nlohmann::json{{"method", method}}));
    } catch (const std::exception&) {
        return std::unexpected(makeError(
            kRpcInternalError, "preview-failed",
            "approval preview failed",
            nlohmann::json{{"method", method}}));
    }
}

bool requiresWriteForParams(const MethodSpec& method, const nlohmann::json& params) {
    // Vault lifecycle is admin-only setup; it is never queued because its
    // params contain a passphrase or recovery code that must not be persisted in
    // approvals.json.
    if (method.name.rfind("vault.", 0) == 0) return false;
    if (hasScope(method.scopes, Scope::Write)) return true;
    if (method.name == "check.run") return compileRequested(params);
    if (method.name == "simulation.massSimulate" || method.name == "simulation.balance") {
        return nonEmptyLogPath(params);
    }
    return false;
}

}  // namespace voyabon::service::detail

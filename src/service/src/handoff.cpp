// voyabon-service - durable asynchronous role handoffs (Phase 7.4).
#include "handoff.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <set>
#include <system_error>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include "vault_store.hpp"

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;

constexpr std::uint64_t kMaxHandoffStoreBytes = 4ull << 20;
constexpr std::size_t kMaxHandoffs = 4096;
constexpr std::size_t kMaxNoteLength = 256;
constexpr std::size_t kMaxEtagLength = 128;
constexpr std::uint32_t kDefaultListLimit = 100;
constexpr std::uint32_t kMaxListLimit = 500;

struct HandoffStore {
    fs::path path;
    fs::path projectPath;
    std::uint64_t nextSequence = 1;
    std::vector<HandoffInfo> handoffs;
};

class HandoffGuard {
public:
    static std::expected<HandoffGuard, ServiceError>
    acquire(const fs::path& projectPath, bool exclusive) {
        const fs::path directory = handoffStorePath(projectPath).parent_path();
        auto ensured = ensurePrivateDirectory(directory);
        if (!ensured.has_value()) return std::unexpected(ensured.error());
        const fs::path lockPath = directory / "handoffs.lock";
        const int fd = ::open(lockPath.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        if (fd < 0) {
            return std::unexpected(makeError(
                kRpcInternalError, "handoff-store-failed",
                "cannot open the handoff store lock: " + lockPath.string(),
                nlohmann::json{{"file", lockPath.string()}, {"error", std::strerror(errno)}}));
        }
        (void)::fchmod(fd, 0600);
        const int operation = exclusive ? LOCK_EX : LOCK_SH;
        while (::flock(fd, operation) != 0) {
            if (errno == EINTR) continue;
            const std::string message = std::strerror(errno);
            ::close(fd);
            return std::unexpected(makeError(
                kRpcInternalError, "handoff-store-failed",
                "cannot lock the handoff store: " + message,
                nlohmann::json{{"file", lockPath.string()}, {"error", message}}));
        }
        HandoffGuard guard;
        guard.fd_ = fd;
        return guard;
    }

    ~HandoffGuard() {
        if (fd_ >= 0) ::close(fd_);
    }

    HandoffGuard(HandoffGuard&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }
    HandoffGuard& operator=(HandoffGuard&& other) noexcept {
        if (this == &other) return *this;
        if (fd_ >= 0) ::close(fd_);
        fd_ = other.fd_;
        other.fd_ = -1;
        return *this;
    }
    HandoffGuard(const HandoffGuard&) = delete;
    HandoffGuard& operator=(const HandoffGuard&) = delete;

private:
    HandoffGuard() = default;
    int fd_ = -1;
};

bool validState(const std::string& state) {
    return state == "pending" || state == "accepted" || state == "declined" ||
           state == "completed" || state == "cancelled";
}

bool terminalState(const std::string& state) {
    return state == "declined" || state == "completed" || state == "cancelled";
}

bool validKind(const std::string& kind) {
    return kind == "card" || kind == "deck" || kind == "template" || kind == "asset";
}

bool validRole(const std::string& role) {
    return RolePreset::find(role).has_value();
}

ServiceError invalidText(const std::string& field, std::size_t maximum,
                         const std::string& reason) {
    return makeError(kRpcInvalidParams, "invalid-" + field,
                     reason + " (maximum " + std::to_string(maximum) + " characters)",
                     nlohmann::json{{"field", field}, {"maximum", maximum}});
}

std::expected<void, ServiceError> validateNote(const std::string& note,
                                               const std::string& field = "note") {
    if (note.size() > kMaxNoteLength) {
        return std::unexpected(invalidText(field, kMaxNoteLength,
                                           "the handoff " + field + " is too long"));
    }
    for (const unsigned char character : note) {
        if (std::iscntrl(character) != 0) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-" + field,
                "handoff " + field + " must not contain control characters",
                nlohmann::json{{"field", field}}));
        }
    }
    return {};
}

std::expected<void, ServiceError> validateEtag(const std::string& etag) {
    if (etag.empty()) return {};
    if (etag.size() > kMaxEtagLength) {
        return std::unexpected(invalidText("etag", kMaxEtagLength,
                                           "the handoff etag is too long"));
    }
    for (const unsigned char character : etag) {
        if (std::iscntrl(character) != 0 || std::isspace(character) != 0) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-etag",
                "handoff etag must not contain whitespace or control characters",
                nlohmann::json{{"field", "etag"}}));
        }
    }
    return {};
}

bool hasControlCharacter(const std::string& value) {
    for (const unsigned char character : value) {
        if (std::iscntrl(character) != 0) return true;
    }
    return false;
}

std::expected<std::string, ServiceError> targetDocument(const std::string& kind,
                                                        const std::string& targetId,
                                                        std::string& asset) {
    if (!validKind(kind)) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-kind",
            "handoff kind must be card, deck, template, or asset",
            nlohmann::json{{"field", "kind"}, {"value", kind}}));
    }
    if (!api::isValidCardId(targetId)) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-target-id",
            "handoff target id must use lowercase letters, digits, '-' or '_'",
            nlohmann::json{{"field", "id"}, {"value", targetId}}));
    }
    if (kind == "asset") {
        asset = targetId;
        return std::string();
    }
    std::string directory;
    if (kind == "card") directory = "cards/";
    if (kind == "deck") directory = "decks/";
    if (kind == "template") directory = "templates/";
    return directory + targetId + ".json";
}

HandoffActor actorFromContext(const DispatchContext& context) {
    return HandoffActor{context.tokenId, context.tokenName, context.tokenRole};
}

std::expected<HandoffActor, ServiceError> actorFromJson(const nlohmann::json& json,
                                                        const std::string& field,
                                                        bool required) {
    if (json.is_null() || (json.is_object() && json.empty())) {
        if (required) {
            return std::unexpected(makeError(
                kRpcInternalError, "handoff-store-invalid",
                "handoff store is missing " + field));
        }
        return HandoffActor{};
    }
    if (!json.is_object()) {
        return std::unexpected(makeError(
            kRpcInternalError, "handoff-store-invalid",
            "handoff store " + field + " must be an object"));
    }
    HandoffActor actor;
    try {
        actor.id = json.value("id", std::string());
        actor.name = json.value("name", std::string());
        actor.role = json.value("role", std::string());
    } catch (const nlohmann::json::exception&) {
        return std::unexpected(makeError(
            kRpcInternalError, "handoff-store-invalid",
            "handoff store " + field + " has invalid field types"));
    }
    if (required && actor.id.empty()) {
        return std::unexpected(makeError(
            kRpcInternalError, "handoff-store-invalid",
            "handoff store " + field + " is missing an id"));
    }
    if (hasControlCharacter(actor.id) || hasControlCharacter(actor.name) ||
        hasControlCharacter(actor.role)) {
        return std::unexpected(makeError(
            kRpcInternalError, "handoff-store-invalid",
            "handoff store " + field + " contains control characters"));
    }
    return actor;
}

std::optional<std::string> stateInvariantError(const HandoffInfo& info) {
    const bool accepted = info.state == "accepted";
    const bool completed = info.state == "completed";
    const bool declined = info.state == "declined";
    const bool cancelled = info.state == "cancelled";
    if (accepted && (info.assignee.empty() || !info.closedBy.empty())) {
        return "accepted handoff must have an assignee and no closer";
    }
    if (completed && (info.assignee.empty() || info.closedBy.empty())) {
        return "completed handoff must have an assignee and a closer";
    }
    if (declined && (!info.assignee.empty() || info.closedBy.empty())) {
        return "declined handoff must have no assignee and a closer";
    }
    if (cancelled && info.closedBy.empty()) {
        return "cancelled handoff must have a closer";
    }
    if (info.state == "pending" &&
        (!info.assignee.empty() || !info.closedBy.empty())) {
        return "pending handoff must not have an assignee or closer";
    }
    if (info.assignee.empty() && !info.acceptNote.empty()) {
        return "handoff accept note requires an assignee";
    }
    if (info.closedBy.empty() && !info.closeNote.empty()) {
        return "handoff close note requires a closer";
    }
    return std::nullopt;
}

std::expected<HandoffStore, ServiceError> loadStore(const fs::path& projectPath) {
    HandoffStore store;
    store.projectPath = canonicalProjectPath(projectPath);
    store.path = handoffStorePath(store.projectPath);

    std::error_code error;
    if (!fs::exists(store.path, error) || error) {
        if (error) {
            return std::unexpected(makeError(
                kRpcInternalError, "handoff-store-unreadable",
                "cannot inspect the handoff store: " + store.path.string(),
                nlohmann::json{{"file", store.path.string()}}));
        }
        return store;
    }
    const fs::file_status linkStatus = fs::symlink_status(store.path, error);
    if (error || fs::is_symlink(linkStatus)) {
        return std::unexpected(makeError(
            kRpcInternalError, "handoff-store-invalid",
            "the handoff store must not be a symlink",
            nlohmann::json{{"file", store.path.string()}}));
    }
    const auto size = fs::file_size(store.path, error);
    if (error || size > kMaxHandoffStoreBytes) {
        return std::unexpected(makeError(
            kRpcInternalError, "handoff-store-invalid",
            error ? "cannot stat the handoff store" : "handoff store exceeds 4 MiB",
            nlohmann::json{{"file", store.path.string()}}));
    }

    std::ifstream in(store.path, std::ios::binary);
    if (!in.is_open()) {
        return std::unexpected(makeError(
            kRpcInternalError, "handoff-store-unreadable",
            "cannot open the handoff store: " + store.path.string(),
            nlohmann::json{{"file", store.path.string()}}));
    }
    nlohmann::json json;
    try {
        in >> json;
    } catch (const std::exception& exception) {
        return std::unexpected(makeError(
            kRpcInternalError, "handoff-store-invalid",
            std::string("malformed handoff store: ") + exception.what(),
            nlohmann::json{{"file", store.path.string()}}));
    }
    if (!json.is_object()) {
        return std::unexpected(makeError(kRpcInternalError, "handoff-store-invalid",
                                         "handoff store must be a JSON object",
                                         nlohmann::json{{"file", store.path.string()}}));
    }
    const auto version = json.find("format_version");
    if (version == json.end() || !version->is_number_integer() ||
        version->get<std::int64_t>() != 1) {
        return std::unexpected(makeError(
            kRpcInternalError, "handoff-store-version",
            "unsupported handoff store format_version",
            nlohmann::json{{"file", store.path.string()}}));
    }
    const auto project = json.find("project");
    if (project == json.end() || !project->is_string() ||
        project->get<std::string>() != store.projectPath.generic_string()) {
        return std::unexpected(makeError(
            kRpcUnauthorized, "handoff-store-project-mismatch",
            "handoff store belongs to a different project",
            nlohmann::json{{"file", store.path.string()}}));
    }
    if (const auto next = json.find("next_sequence"); next != json.end()) {
        if (!next->is_number_unsigned() || next->get<std::uint64_t>() == 0) {
            return std::unexpected(makeError(
                kRpcInternalError, "handoff-store-invalid",
                "next_sequence must be a positive unsigned integer",
                nlohmann::json{{"file", store.path.string()}}));
        }
        store.nextSequence = next->get<std::uint64_t>();
    }
    const auto handoffs = json.find("handoffs");
    if (handoffs == json.end() || !handoffs->is_array()) {
        return std::unexpected(makeError(kRpcInternalError, "handoff-store-invalid",
                                         "handoff store is missing a handoffs array",
                                         nlohmann::json{{"file", store.path.string()}}));
    }
    if (handoffs->size() > kMaxHandoffs) {
        return std::unexpected(makeError(kRpcInternalError, "handoff-store-invalid",
                                         "handoff store has too many entries",
                                         nlohmann::json{{"maximum", kMaxHandoffs}}));
    }
    std::set<std::string> ids;
    std::set<std::uint64_t> sequences;
    std::set<std::string> openTargets;
    for (const auto& entry : *handoffs) {
        if (!entry.is_object()) {
            return std::unexpected(makeError(kRpcInternalError, "handoff-store-invalid",
                                             "handoff entry must be an object"));
        }
        HandoffInfo info;
        try {
            info.id = entry.at("id").get<std::string>();
            info.sequence = entry.at("sequence").get<std::uint64_t>();
            info.state = entry.at("state").get<std::string>();
            info.kind = entry.at("kind").get<std::string>();
            info.targetId = entry.at("target_id").get<std::string>();
            info.document = entry.value("document", std::string());
            info.asset = entry.value("asset", std::string());
            info.etag = entry.value("etag", std::string());
            info.toRole = entry.at("to_role").get<std::string>();
            info.note = entry.value("note", std::string());
            info.acceptNote = entry.value("accept_note", std::string());
            info.closeNote = entry.value("close_note", std::string());
            auto from = actorFromJson(entry.at("from"), "from", true);
            if (!from.has_value()) return std::unexpected(from.error());
            info.from = *from;
            auto assignee = actorFromJson(entry.value("assignee", nlohmann::json()),
                                          "assignee", false);
            if (!assignee.has_value()) return std::unexpected(assignee.error());
            info.assignee = *assignee;
            auto closedBy = actorFromJson(entry.value("closed_by", nlohmann::json()),
                                          "closed_by", false);
            if (!closedBy.has_value()) return std::unexpected(closedBy.error());
            info.closedBy = *closedBy;
        } catch (const nlohmann::json::exception&) {
            return std::unexpected(makeError(kRpcInternalError, "handoff-store-invalid",
                                             "handoff entry has invalid field types"));
        }
        if (info.id != "hnd_" + std::to_string(info.sequence) || info.sequence == 0) {
            return std::unexpected(makeError(kRpcInternalError, "handoff-store-invalid",
                                             "handoff entry has an invalid id or sequence"));
        }
        if (!validState(info.state) || !validKind(info.kind) ||
            !validRole(info.toRole) || !api::isValidCardId(info.targetId)) {
            return std::unexpected(makeError(kRpcInternalError, "handoff-store-invalid",
                                             "handoff entry has invalid fields"));
        }
        std::string expectedAsset;
        auto expectedDocument = targetDocument(info.kind, info.targetId, expectedAsset);
        if (!expectedDocument.has_value()) {
            return std::unexpected(makeError(kRpcInternalError, "handoff-store-invalid",
                                             "handoff entry has an invalid target"));
        }
        if (info.document != *expectedDocument || info.asset != expectedAsset) {
            return std::unexpected(makeError(kRpcInternalError, "handoff-store-invalid",
                                             "handoff entry target fields are inconsistent"));
        }
        if (!validateNote(info.note, "note").has_value() ||
            !validateNote(info.acceptNote, "accept_note").has_value() ||
            !validateNote(info.closeNote, "close_note").has_value() ||
            !validateEtag(info.etag).has_value()) {
            return std::unexpected(makeError(kRpcInternalError, "handoff-store-invalid",
                                             "handoff entry has an invalid note or etag"));
        }
        if (auto invariant = stateInvariantError(info); invariant.has_value()) {
            return std::unexpected(makeError(kRpcInternalError, "handoff-store-invalid",
                                             *invariant));
        }
        if (!ids.insert(info.id).second) {
            return std::unexpected(makeError(kRpcInternalError, "handoff-store-invalid",
                                             "duplicate handoff id in handoff store"));
        }
        if (!sequences.insert(info.sequence).second) {
            return std::unexpected(makeError(kRpcInternalError, "handoff-store-invalid",
                                             "duplicate sequence in handoff store"));
        }
        if (info.open()) {
            const std::string key = info.kind + ":" + info.targetId;
            if (!openTargets.insert(key).second) {
                return std::unexpected(makeError(
                    kRpcInternalError, "handoff-store-invalid",
                    "multiple open handoffs target the same object"));
            }
        }
        store.nextSequence = std::max(store.nextSequence, info.sequence + 1);
        store.handoffs.push_back(std::move(info));
    }
    std::sort(store.handoffs.begin(), store.handoffs.end(),
              [](const HandoffInfo& a, const HandoffInfo& b) {
                  return a.sequence < b.sequence;
              });
    return store;
}

std::expected<void, ServiceError> saveStore(const HandoffStore& store) {
    nlohmann::json handoffs = nlohmann::json::array();
    for (const auto& info : store.handoffs) {
        nlohmann::json entry{{"id", info.id},
                             {"sequence", info.sequence},
                             {"state", info.state},
                             {"kind", info.kind},
                             {"target_id", info.targetId},
                             {"document", info.document},
                             {"asset", info.asset},
                             {"etag", info.etag},
                             {"to_role", info.toRole},
                             {"note", info.note},
                             {"from", info.from.toJSON()},
                             {"accept_note", info.acceptNote},
                             {"close_note", info.closeNote}};
        if (!info.assignee.empty()) entry["assignee"] = info.assignee.toJSON();
        if (!info.closedBy.empty()) entry["closed_by"] = info.closedBy.toJSON();
        handoffs.push_back(std::move(entry));
    }
    const nlohmann::json document{{"format_version", 1},
                                  {"project", store.projectPath.generic_string()},
                                  {"next_sequence", store.nextSequence},
                                  {"handoffs", std::move(handoffs)}};
    const std::string text = document.dump(2) + "\n";
    if (text.size() > kMaxHandoffStoreBytes) {
        return std::unexpected(makeError(
            kRpcCapExceeded, "handoff-cap", "the handoff store would exceed 4 MiB",
            nlohmann::json{{"maximum", kMaxHandoffStoreBytes}}));
    }
    return writeFileAtomic0600(store.path, text);
}

std::optional<HandoffInfo*> findById(HandoffStore& store, const std::string& id) {
    const auto found = std::find_if(store.handoffs.begin(), store.handoffs.end(),
                                    [&](const HandoffInfo& info) { return info.id == id; });
    if (found == store.handoffs.end()) return std::nullopt;
    return &*found;
}

std::optional<HandoffInfo*> findOpenTarget(HandoffStore& store,
                                           const std::string& kind,
                                           const std::string& targetId) {
    const auto found = std::find_if(
        store.handoffs.begin(), store.handoffs.end(), [&](const HandoffInfo& info) {
            return info.open() && info.kind == kind && info.targetId == targetId;
        });
    if (found == store.handoffs.end()) return std::nullopt;
    return &*found;
}

ServiceError notFound(const std::string& id) {
    return makeError(kRpcInvalidParams, "handoff-not-found", "handoff not found: " + id,
                     nlohmann::json{{"id", id}});
}

ServiceError stateError(const HandoffInfo& info, const std::string& expected) {
    return makeError(kRpcApiError, "handoff-state",
                     "handoff " + info.id + " is " + info.state + ", expected " + expected,
                     nlohmann::json{{"id", info.id},
                                    {"state", info.state},
                                    {"expected", expected}});
}

ServiceError forbidden(const HandoffInfo& info, const std::string& message) {
    return makeError(kRpcForbidden, "handoff-forbidden", message,
                     nlohmann::json{{"id", info.id}, {"handoff", info.toJSON()}});
}

std::expected<std::string, ServiceError> requiredId(const nlohmann::json& params) {
    const std::string id = requireString(params, "id");
    if (id.rfind("hnd_", 0) != 0 || id.size() <= 4) {
        return std::unexpected(makeError(kRpcInvalidParams, "invalid-id",
                                         "handoff id must start with hnd_",
                                         nlohmann::json{{"field", "id"}, {"value", id}}));
    }
    return id;
}

std::expected<void, ServiceError> applyNote(const nlohmann::json& params,
                                            const char* field, std::string& target) {
    if (!params.contains(field)) return {};
    const auto found = params.find(field);
    if (!found->is_string()) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-type", std::string("'") + field + "' must be a string",
            nlohmann::json{{"field", field}}));
    }
    target = found->get<std::string>();
    return validateNote(target, field);
}

void pruneOldestTerminal(HandoffStore& store) {
    while (store.handoffs.size() >= kMaxHandoffs) {
        const auto found = std::find_if(store.handoffs.begin(), store.handoffs.end(),
                                        [](const HandoffInfo& info) {
                                            return terminalState(info.state);
                                        });
        if (found == store.handoffs.end()) break;
        store.handoffs.erase(found);
    }
}

bool isAdmin(const DispatchContext& context) {
    return hasScope(context.tokenScopes, Scope::Admin);
}

}  // namespace

nlohmann::json HandoffActor::toJSON() const {
    return nlohmann::json{{"id", id}, {"name", name}, {"role", role}};
}

nlohmann::json HandoffInfo::toJSON() const {
    nlohmann::json view{{"id", id},
                        {"sequence", sequence},
                        {"state", state},
                        {"open", open()},
                        {"kind", kind},
                        {"target_id", targetId},
                        {"to_role", toRole},
                        {"from", from.toJSON()}};
    if (!document.empty()) view["document"] = document;
    if (!asset.empty()) view["asset"] = asset;
    if (!etag.empty()) view["etag"] = etag;
    if (!note.empty()) view["note"] = note;
    if (!assignee.empty()) view["assignee"] = assignee.toJSON();
    if (!closedBy.empty()) view["closed_by"] = closedBy.toJSON();
    if (!acceptNote.empty()) view["accept_note"] = acceptNote;
    if (!closeNote.empty()) view["close_note"] = closeNote;
    return view;
}

fs::path handoffStorePath(const fs::path& projectPath) {
    return canonicalProjectPath(projectPath) / ".voyabon" / "handoffs.json";
}

std::expected<nlohmann::json, ServiceError>
handoffCreate(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    const std::string kind = requireString(params, "kind");
    const std::string targetId = requireString(params, "id");
    const std::string toRole = requireString(params, "to_role");
    if (!validKind(kind)) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-kind",
            "handoff kind must be card, deck, template, or asset",
            nlohmann::json{{"field", "kind"}, {"value", kind}}));
    }
    if (!api::isValidCardId(targetId)) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-target-id",
            "handoff target id must use lowercase letters, digits, '-' or '_'",
            nlohmann::json{{"field", "id"}, {"value", targetId}}));
    }
    if (!validRole(toRole)) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-role",
            "handoff to_role must be one of the configured roles",
            nlohmann::json{{"field", "to_role"}, {"value", toRole}}));
    }
    std::string asset;
    auto document = targetDocument(kind, targetId, asset);
    if (!document.has_value()) return std::unexpected(document.error());

    std::string note;
    auto valid = applyNote(params, "note", note);
    if (!valid.has_value()) return std::unexpected(valid.error());
    std::string etag;
    if (params.contains("etag")) {
        const auto found = params.find("etag");
        if (!found->is_string()) {
            return std::unexpected(makeError(kRpcInvalidParams, "invalid-type",
                                             "'etag' must be a string",
                                             nlohmann::json{{"field", "etag"}}));
        }
        etag = found->get<std::string>();
        auto checked = validateEtag(etag);
        if (!checked.has_value()) return std::unexpected(checked.error());
    }

    auto guard = HandoffGuard::acquire(context.projectPath, true);
    if (!guard.has_value()) return std::unexpected(guard.error());
    auto store = loadStore(context.projectPath);
    if (!store.has_value()) return std::unexpected(store.error());

    const auto existing = findOpenTarget(*store, kind, targetId);
    if (existing.has_value()) {
        return std::unexpected(makeError(
            kRpcApiError, "handoff-conflict",
            "the target already has an open handoff: " + (*existing)->id,
            nlohmann::json{{"id", (*existing)->id}, {"handoff", (*existing)->toJSON()}}));
    }
    if (store->handoffs.size() >= kMaxHandoffs) {
        pruneOldestTerminal(*store);
        if (store->handoffs.size() >= kMaxHandoffs) {
            return std::unexpected(makeError(
                kRpcCapExceeded, "handoff-cap", "the project has too many handoffs",
                nlohmann::json{{"maximum", kMaxHandoffs}}));
        }
    }

    HandoffInfo info;
    info.sequence = store->nextSequence++;
    info.id = "hnd_" + std::to_string(info.sequence);
    info.state = "pending";
    info.kind = kind;
    info.targetId = targetId;
    info.document = *document;
    info.asset = asset;
    info.etag = etag;
    info.toRole = toRole;
    info.note = note;
    info.from = actorFromContext(context);
    if (info.from.id.empty()) {
        return std::unexpected(makeError(kRpcUnauthorized, "handoff-identity-required",
                                         "a handoff requires an authenticated token"));
    }
    store->handoffs.push_back(info);
    auto saved = saveStore(*store);
    if (!saved.has_value()) return std::unexpected(saved.error());
    return nlohmann::json{{"handoff", info.toJSON()}};
}

std::expected<nlohmann::json, ServiceError>
handoffList(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    const std::string state = optionalString(params, "state").value_or("all");
    if (state != "all" && !validState(state)) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-state",
            "handoff state must be all, pending, accepted, declined, completed, or cancelled",
            nlohmann::json{{"field", "state"}, {"value", state}}));
    }
    const auto toRole = optionalString(params, "to_role");
    if (toRole.has_value() && !validRole(*toRole)) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-role",
            "handoff to_role must be one of the configured roles",
            nlohmann::json{{"field", "to_role"}, {"value", *toRole}}));
    }
    const bool mine = optionalBool(params, "mine", false);
    std::string path;
    if (params.contains("path")) {
        path = requireString(params, "path");
        auto canonical = canonicalObjectPath(path);
        if (!canonical.has_value()) return std::unexpected(canonical.error());
        path = *canonical;
    }
    std::string asset;
    if (params.contains("asset")) {
        asset = requireString(params, "asset");
        if (!api::isValidCardId(asset)) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-asset-id",
                "asset id must use lowercase letters, digits, '-' or '_'",
                nlohmann::json{{"field", "asset"}, {"value", asset}}));
        }
    }
    if (!path.empty() && !asset.empty()) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-target",
            "handoff list accepts either path or asset, not both",
            nlohmann::json{{"fields", nlohmann::json::array({"path", "asset"})}}));
    }
    const std::uint32_t limit =
        params.contains("limit")
            ? requireUint32(params, "limit", 1, kMaxListLimit, kDefaultListLimit)
            : kDefaultListLimit;
    const std::uint64_t before =
        params.contains("before") ? optionalUint64(params, "before").value_or(0) : 0;

    auto guard = HandoffGuard::acquire(context.projectPath, false);
    if (!guard.has_value()) return std::unexpected(guard.error());
    auto store = loadStore(context.projectPath);
    if (!store.has_value()) return std::unexpected(store.error());

    std::vector<const HandoffInfo*> matched;
    for (auto it = store->handoffs.rbegin(); it != store->handoffs.rend(); ++it) {
        const HandoffInfo& info = *it;
        if (before != 0 && info.sequence >= before) continue;
        if (state != "all" && info.state != state) continue;
        if (toRole.has_value() && info.toRole != *toRole) continue;
        if (mine && !(info.state == "pending" && info.toRole == context.tokenRole) &&
            info.assignee.id != context.tokenId) {
            continue;
        }
        if (!path.empty() && info.document != path) continue;
        if (!asset.empty() && info.asset != asset) continue;
        matched.push_back(&info);
    }
    const bool truncated = matched.size() > limit;
    nlohmann::json handoffs = nlohmann::json::array();
    const std::size_t count = std::min<std::size_t>(matched.size(), limit);
    for (std::size_t index = 0; index < count; ++index) {
        handoffs.push_back(matched[index]->toJSON());
    }
    nlohmann::json result{{"handoffs", std::move(handoffs)},
                          {"count", count},
                          {"limit", limit},
                          {"truncated", truncated},
                          {"state", state},
                          {"mine", mine}};
    if (toRole.has_value()) result["to_role"] = *toRole;
    if (!path.empty()) result["path"] = path;
    if (!asset.empty()) result["asset"] = asset;
    if (before != 0) result["before"] = before;
    return result;
}

std::expected<nlohmann::json, ServiceError>
handoffGet(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto id = requiredId(params);
    if (!id.has_value()) return std::unexpected(id.error());
    auto guard = HandoffGuard::acquire(context.projectPath, false);
    if (!guard.has_value()) return std::unexpected(guard.error());
    auto store = loadStore(context.projectPath);
    if (!store.has_value()) return std::unexpected(store.error());
    const auto info = findById(*store, *id);
    if (!info.has_value()) return std::unexpected(notFound(*id));
    return nlohmann::json{{"handoff", (*info)->toJSON()}};
}

std::expected<nlohmann::json, ServiceError>
handoffAccept(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto id = requiredId(params);
    if (!id.has_value()) return std::unexpected(id.error());
    std::string note;
    auto valid = applyNote(params, "note", note);
    if (!valid.has_value()) return std::unexpected(valid.error());
    const bool force = optionalBool(params, "force", false);

    auto guard = HandoffGuard::acquire(context.projectPath, true);
    if (!guard.has_value()) return std::unexpected(guard.error());
    auto store = loadStore(context.projectPath);
    if (!store.has_value()) return std::unexpected(store.error());
    auto info = findById(*store, *id);
    if (!info.has_value()) return std::unexpected(notFound(*id));
    if ((*info)->state != "pending") {
        return std::unexpected(stateError(**info, "pending"));
    }
    if (context.tokenRole != (*info)->toRole) {
        if (!force || !isAdmin(context)) {
            return std::unexpected(forbidden(
                **info, "only the target role or an admin with force can accept this handoff"));
        }
    }
    (*info)->state = "accepted";
    (*info)->assignee = actorFromContext(context);
    (*info)->acceptNote = note;
    auto saved = saveStore(*store);
    if (!saved.has_value()) return std::unexpected(saved.error());
    return nlohmann::json{{"handoff", (*info)->toJSON()}};
}

std::expected<nlohmann::json, ServiceError>
handoffDecline(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto id = requiredId(params);
    if (!id.has_value()) return std::unexpected(id.error());
    std::string note;
    auto valid = applyNote(params, "note", note);
    if (!valid.has_value()) return std::unexpected(valid.error());
    const bool force = optionalBool(params, "force", false);

    auto guard = HandoffGuard::acquire(context.projectPath, true);
    if (!guard.has_value()) return std::unexpected(guard.error());
    auto store = loadStore(context.projectPath);
    if (!store.has_value()) return std::unexpected(store.error());
    auto info = findById(*store, *id);
    if (!info.has_value()) return std::unexpected(notFound(*id));
    if ((*info)->state != "pending") {
        return std::unexpected(stateError(**info, "pending"));
    }
    if (context.tokenRole != (*info)->toRole) {
        if (!force || !isAdmin(context)) {
            return std::unexpected(forbidden(
                **info, "only the target role or an admin with force can decline this handoff"));
        }
    }
    (*info)->state = "declined";
    (*info)->closedBy = actorFromContext(context);
    (*info)->closeNote = note;
    auto saved = saveStore(*store);
    if (!saved.has_value()) return std::unexpected(saved.error());
    return nlohmann::json{{"handoff", (*info)->toJSON()}};
}

std::expected<nlohmann::json, ServiceError>
handoffComplete(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto id = requiredId(params);
    if (!id.has_value()) return std::unexpected(id.error());
    std::string note;
    auto valid = applyNote(params, "note", note);
    if (!valid.has_value()) return std::unexpected(valid.error());
    const bool force = optionalBool(params, "force", false);

    auto guard = HandoffGuard::acquire(context.projectPath, true);
    if (!guard.has_value()) return std::unexpected(guard.error());
    auto store = loadStore(context.projectPath);
    if (!store.has_value()) return std::unexpected(store.error());
    auto info = findById(*store, *id);
    if (!info.has_value()) return std::unexpected(notFound(*id));
    if ((*info)->state != "accepted") {
        return std::unexpected(stateError(**info, "accepted"));
    }
    if ((*info)->assignee.id != context.tokenId) {
        if (!force || !isAdmin(context)) {
            return std::unexpected(forbidden(
                **info, "only the assignee or an admin with force can complete this handoff"));
        }
    }
    (*info)->state = "completed";
    (*info)->closedBy = actorFromContext(context);
    (*info)->closeNote = note;
    auto saved = saveStore(*store);
    if (!saved.has_value()) return std::unexpected(saved.error());
    return nlohmann::json{{"handoff", (*info)->toJSON()}};
}

std::expected<nlohmann::json, ServiceError>
handoffCancel(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    auto id = requiredId(params);
    if (!id.has_value()) return std::unexpected(id.error());
    std::string note;
    auto valid = applyNote(params, "note", note);
    if (!valid.has_value()) return std::unexpected(valid.error());

    auto guard = HandoffGuard::acquire(context.projectPath, true);
    if (!guard.has_value()) return std::unexpected(guard.error());
    auto store = loadStore(context.projectPath);
    if (!store.has_value()) return std::unexpected(store.error());
    auto info = findById(*store, *id);
    if (!info.has_value()) return std::unexpected(notFound(*id));
    if (!(*info)->open()) {
        return std::unexpected(stateError(**info, "pending or accepted"));
    }
    const bool creator = (*info)->from.id == context.tokenId && (*info)->state == "pending";
    if (!creator && !isAdmin(context)) {
        return std::unexpected(forbidden(
            **info,
            "only the creator can cancel a pending handoff; an admin can cancel any open "
            "handoff"));
    }
    (*info)->state = "cancelled";
    (*info)->closedBy = actorFromContext(context);
    (*info)->closeNote = note;
    auto saved = saveStore(*store);
    if (!saved.has_value()) return std::unexpected(saved.error());
    return nlohmann::json{{"handoff", (*info)->toJSON()}};
}

}  // namespace voyabon::service::detail

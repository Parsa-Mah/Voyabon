// voyabon-service - audit-backed document history (Phase 7.3).
#include "document_history.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <map>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "project_seal.hpp"
#include "vault_store.hpp"

namespace voyabon::service::detail {
namespace {

namespace fs = std::filesystem;

// The audit log is append-only and may grow without bound. The history view
// scans a bounded window from the tail; older entries are reported through
// `truncated` instead of loading the whole file.
constexpr std::uint64_t kHistoryWindowBytes = 8ull << 20;
constexpr std::size_t kHistoryLineBytes = 1ull << 20;

std::string stringField(const nlohmann::json& value, const char* key) {
    if (!value.is_object()) return {};
    const auto found = value.find(key);
    if (found == value.end() || !found->is_string()) return {};
    return found->get<std::string>();
}

std::string nestedId(const nlohmann::json& value, const char* key) {
    const auto found = value.find(key);
    if (found == value.end() || !found->is_object()) return {};
    return stringField(*found, "id");
}

std::string objectPath(const char* directory, const std::string& id, const char* extension) {
    if (id.empty() || !api::isValidCardId(id)) return {};
    auto path = canonicalObjectPath(std::string(directory) + id + extension);
    return path.has_value() ? *path : std::string();
}

std::string resultField(const nlohmann::json* result, const char* key) {
    return result == nullptr ? std::string() : stringField(*result, key);
}

std::string relativePath(const std::string& value, const fs::path& root) {
    if (value.empty() || root.empty()) return {};
    std::error_code error;
    const fs::path relative = fs::relative(fs::path(value), root, error);
    if (error || relative.empty()) return {};
    auto canonical = canonicalObjectPath(relative.generic_string());
    return canonical.has_value() ? *canonical : std::string();
}

std::string cardId(const std::string& method, const nlohmann::json& params,
                   const nlohmann::json* result) {
    std::string id;
    if (method == "card.addEffect") {
        id = stringField(params, "cardId");
    } else if (method == "card.create" || method == "card.update") {
        id = nestedId(params, "card");
    } else {
        id = stringField(params, "id");
    }
    if (id.empty() && result != nullptr) id = nestedId(*result, "card");
    return id;
}

std::string nestedObjectId(const char* objectKey, const nlohmann::json& params,
                           const nlohmann::json* result) {
    std::string id = nestedId(params, objectKey);
    if (id.empty() && result != nullptr) id = nestedId(*result, objectKey);
    return id;
}

std::string assetId(const nlohmann::json& params, const nlohmann::json* result) {
    std::string id = stringField(params, "id");
    if (id.empty() && result != nullptr) id = nestedId(*result, "asset");
    return api::isValidCardId(id) ? id : std::string();
}

nlohmann::json historyEntry(const nlohmann::json& record) {
    nlohmann::json entry = nlohmann::json::object();
    entry["seq"] = record.at("seq");
    entry["method"] = stringField(record, "method");
    entry["change"] = stringField(record, "change");
    entry["decision"] = stringField(record, "decision");
    entry["outcome"] = stringField(record, "outcome");
    for (const char* key :
         {"document", "asset", "etag", "error", "approval_id", "handoff_id"}) {
        const std::string value = stringField(record, key);
        if (!value.empty()) entry[key] = value;
    }
    const std::string tokenId = stringField(record, "token_id");
    const std::string tokenName = stringField(record, "token_name");
    const std::string tokenRole = stringField(record, "token_role");
    if (!tokenId.empty() || !tokenName.empty() || !tokenRole.empty()) {
        entry["token"] = nlohmann::json{{"id", tokenId}, {"name", tokenName}, {"role", tokenRole}};
    }
    const std::string clientName = stringField(record, "client");
    const std::string clientVersion = stringField(record, "client_version");
    if (!clientName.empty() || !clientVersion.empty()) {
        entry["client"] =
            nlohmann::json{{"name", clientName}, {"version", clientVersion}};
    }
    return entry;
}

std::expected<void, ServiceError> validateQuery(DocumentHistoryQuery& query) {
    if (query.limit == 0 || query.limit > kMaxDocumentHistoryEntries) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-limit",
            "history limit must be 1.." + std::to_string(kMaxDocumentHistoryEntries),
            nlohmann::json{{"field", "limit"}, {"maximum", kMaxDocumentHistoryEntries}}));
    }
    if (!query.path.empty() && !query.asset.empty()) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-target",
            "history accepts either path or asset, not both",
            nlohmann::json{{"fields", nlohmann::json::array({"path", "asset"})}}));
    }
    if (!query.path.empty()) {
        auto canonical = canonicalObjectPath(query.path);
        if (!canonical.has_value()) return std::unexpected(canonical.error());
        if (!isSealableProjectPath(*canonical)) {
            return std::unexpected(makeError(
                kRpcPathDenied, "project-document-outside-seal-set",
                "path is not a sealable project document: " + *canonical,
                nlohmann::json{{"path", *canonical}}));
        }
        query.path = *canonical;
    }
    if (!query.asset.empty() && !api::isValidCardId(query.asset)) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-asset-id",
            "asset id must use lowercase letters, digits, '-' or '_'",
            nlohmann::json{{"field", "asset"}, {"value", query.asset}}));
    }
    return {};
}

}  // namespace

ChangeTarget changeTargetFor(const std::string& method, const nlohmann::json& params,
                             const nlohmann::json* result, const fs::path& apiRoot) {
    ChangeTarget target;
    if (method.rfind("handoff.", 0) == 0 && method != "handoff.list" &&
        method != "handoff.get") {
        const nlohmann::json* view = nullptr;
        if (result != nullptr && result->is_object()) {
            const auto found = result->find("handoff");
            if (found != result->end() && found->is_object()) view = &*found;
        }
        if (view != nullptr) {
            target.change = "handoff";
            target.document = stringField(*view, "document");
            target.asset = stringField(*view, "asset");
            target.etag = stringField(*view, "etag");
            target.handoffId = stringField(*view, "id");
        }
        return target;
    }
    if (method == "card.create") {
        target.change = "create";
        target.document = objectPath("cards/", cardId(method, params, result), ".json");
    } else if (method == "card.update" || method == "card.addEffect") {
        target.change = "update";
        target.document = objectPath("cards/", cardId(method, params, result), ".json");
    } else if (method == "card.delete") {
        target.change = "delete";
        target.document = objectPath("cards/", cardId(method, params, result), ".json");
    } else if (method == "deck.create") {
        target.change = "create";
        target.document =
            objectPath("decks/", nestedObjectId("deck", params, result), ".json");
    } else if (method == "deck.update") {
        target.change = "update";
        target.document =
            objectPath("decks/", nestedObjectId("deck", params, result), ".json");
    } else if (method == "deck.delete") {
        target.change = "delete";
        target.document = objectPath("decks/", stringField(params, "id"), ".json");
    } else if (method == "template.create") {
        target.change = "create";
        target.document =
            objectPath("templates/", nestedObjectId("template", params, result), ".json");
    } else if (method == "template.update") {
        target.change = "update";
        target.document =
            objectPath("templates/", nestedObjectId("template", params, result), ".json");
    } else if (method == "template.delete") {
        target.change = "delete";
        target.document = objectPath("templates/", stringField(params, "id"), ".json");
    } else if (method == "asset.import") {
        target.change = "import";
        target.asset = assetId(params, result);
        target.document = relativePath(resultField(result, "file"), apiRoot);
    } else if (method == "asset.update") {
        target.change = "update";
        target.asset = assetId(params, result);
        target.document = relativePath(resultField(result, "file"), apiRoot);
    } else if (method == "asset.reimport") {
        target.change = "reimport";
        target.asset = assetId(params, result);
        target.document = relativePath(resultField(result, "file"), apiRoot);
    } else if (method == "asset.delete") {
        target.change = "delete";
        target.asset = assetId(params, nullptr);
    } else if (method == "authoring.compile") {
        target.change = "compile";
    } else if (method == "project.seal") {
        target.change = "seal";
    } else if (method == "project.unseal") {
        target.change = "unseal";
    }
    if (result != nullptr) target.etag = resultField(result, "etag");
    return target;
}

void applyPreviewTarget(const std::string& method, const nlohmann::json& previewDiff,
                        ChangeTarget& target) {
    if (!previewDiff.is_object()) return;
    const auto found = previewDiff.find("target");
    if (found == previewDiff.end() || !found->is_string()) return;
    std::string targetPath = found->get<std::string>();
    // Asset previews target the metadata sidecar; history uses the binary path
    // so pending and executed entries share the same document.
    static constexpr std::string_view kMetaSuffix = ".meta.json";
    if (method.rfind("asset.", 0) == 0 && targetPath.size() > kMetaSuffix.size() &&
        targetPath.compare(targetPath.size() - kMetaSuffix.size(), kMetaSuffix.size(),
                           kMetaSuffix) == 0) {
        targetPath.resize(targetPath.size() - kMetaSuffix.size());
    }
    auto document = canonicalObjectPath(targetPath);
    if (!document.has_value()) return;
    if (target.document.empty()) target.document = *document;
    if (target.asset.empty() && method.rfind("asset.", 0) == 0) {
        const std::string stem = fs::path(*document).stem().string();
        if (api::isValidCardId(stem)) target.asset = stem;
    }
}

std::expected<nlohmann::json, ServiceError>
projectHistory(api::Client&, const nlohmann::json& params, const DispatchContext& context) {
    DocumentHistoryQuery query;
    query.limit = kDefaultDocumentHistoryEntries;
    const bool hasPath = params.contains("path");
    const bool hasAsset = params.contains("asset");
    if (hasPath && hasAsset) {
        return std::unexpected(makeError(
            kRpcInvalidParams, "invalid-target",
            "history accepts either path or asset, not both",
            nlohmann::json{{"fields", nlohmann::json::array({"path", "asset"})}}));
    }
    if (hasPath) {
        const auto found = params.find("path");
        if (!found->is_string() || found->get<std::string>().empty()) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-type", "'path' must be a non-empty string",
                nlohmann::json{{"field", "path"}}));
        }
        query.path = found->get<std::string>();
    }
    if (hasAsset) {
        const auto found = params.find("asset");
        if (!found->is_string() || found->get<std::string>().empty()) {
            return std::unexpected(makeError(
                kRpcInvalidParams, "invalid-type", "'asset' must be a non-empty string",
                nlohmann::json{{"field", "asset"}}));
        }
        query.asset = found->get<std::string>();
    }
    if (params.contains("limit")) {
        query.limit = requireUint32(params, "limit", 1, kMaxDocumentHistoryEntries,
                                    kDefaultDocumentHistoryEntries);
    }
    if (params.contains("before")) query.before = optionalUint64(params, "before").value_or(0);

    const fs::path auditPath = context.auditPath.empty()
                                   ? defaultAuditPath(context.projectPath)
                                   : context.auditPath;
    return readDocumentHistory(auditPath, query);
}

}  // namespace voyabon::service::detail

namespace voyabon::service {

std::expected<nlohmann::json, ServiceError>
readDocumentHistory(const std::filesystem::path& auditPath,
                    const DocumentHistoryQuery& query) {
    DocumentHistoryQuery validated = query;
    auto valid = detail::validateQuery(validated);
    if (!valid.has_value()) return std::unexpected(valid.error());

    nlohmann::json result = nlohmann::json{{"source", "audit"},
                                           {"present", false},
                                           {"entries", nlohmann::json::array()},
                                           {"count", 0},
                                           {"limit", validated.limit},
                                           {"truncated", false},
                                           {"skipped", 0}};
    if (!validated.path.empty()) result["path"] = validated.path;
    if (!validated.asset.empty()) result["asset"] = validated.asset;
    if (validated.before != 0) result["before"] = validated.before;

    std::error_code error;
    const bool exists = std::filesystem::exists(auditPath, error);
    std::ifstream in(auditPath, std::ios::binary);
    if (!in.is_open()) {
        if (!exists && !error) return result;
        return std::unexpected(detail::makeError(
            kRpcInternalError, "audit-unreadable", "cannot read the audit log",
            nlohmann::json{{"error", error.message()}}));
    }

    in.seekg(0, std::ios::end);
    const std::streamoff end = in.tellg();
    if (end < 0) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "audit-unreadable", "cannot size the audit log"));
    }
    const std::uint64_t size = static_cast<std::uint64_t>(end);
    const std::uint64_t start =
        size > detail::kHistoryWindowBytes ? size - detail::kHistoryWindowBytes : 0;
    in.seekg(static_cast<std::streamoff>(start));
    std::string window(static_cast<std::size_t>(size - start), '\0');
    if (!window.empty()) {
        in.read(window.data(), static_cast<std::streamsize>(window.size()));
    }
    if (!in && !in.eof()) {
        return std::unexpected(detail::makeError(
            kRpcInternalError, "audit-unreadable", "cannot read the audit log"));
    }
    window.resize(static_cast<std::size_t>(in.gcount()));

    // Drop a partial first line when the window starts mid-file, and a
    // partial (still-appending) last line without a newline.
    if (start > 0) {
        const std::size_t newline = window.find('\n');
        if (newline == std::string::npos) {
            window.clear();
        } else {
            window.erase(0, newline + 1);
        }
    }
    if (!window.empty() && window.back() != '\n') {
        const std::size_t newline = window.rfind('\n');
        if (newline == std::string::npos) {
            window.clear();
        } else {
            window.resize(newline + 1);
        }
    }

    std::vector<std::string_view> lines;
    std::size_t position = 0;
    while (position < window.size()) {
        std::size_t next = window.find('\n', position);
        if (next == std::string::npos) next = window.size();
        std::string_view line(window.data() + position, next - position);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (!line.empty()) lines.push_back(line);
        position = next + 1;
    }

    std::vector<nlohmann::json> collected;
    std::size_t skipped = 0;
    bool truncated = start > 0;
    for (auto it = lines.rbegin(); it != lines.rend(); ++it) {
        if (collected.size() >= validated.limit) {
            truncated = true;
            break;
        }
        if (it->size() > detail::kHistoryLineBytes) {
            ++skipped;
            continue;
        }
        nlohmann::json record;
        try {
            record = nlohmann::json::parse(*it);
        } catch (const nlohmann::json::exception&) {
            ++skipped;
            continue;
        }
        if (!record.is_object()) {
            ++skipped;
            continue;
        }
        if (detail::stringField(record, "change").empty()) continue;
        const auto sequence = record.find("seq");
        if (sequence == record.end() || !sequence->is_number_unsigned()) {
            ++skipped;
            continue;
        }
        const std::uint64_t seq = sequence->get<std::uint64_t>();
        if (validated.before != 0 && seq >= validated.before) continue;
        if (!validated.path.empty() &&
            detail::stringField(record, "document") != validated.path) {
            continue;
        }
        if (!validated.asset.empty() &&
            detail::stringField(record, "asset") != validated.asset) {
            continue;
        }
        collected.push_back(std::move(record));
    }

    // Rebuild the etag chain oldest-first, then return entries newest-first.
    std::map<std::string, std::string> lastEtag;
    std::vector<nlohmann::json> ascending;
    ascending.reserve(collected.size());
    for (auto it = collected.rbegin(); it != collected.rend(); ++it) {
        nlohmann::json entry = detail::historyEntry(*it);
        const std::string document = entry.value("document", std::string());
        const std::string asset = entry.value("asset", std::string());
        const std::string key = !document.empty() ? "d:" + document
                                : !asset.empty()  ? "a:" + asset
                                                  : std::string();
        // Handoffs are coordination events: their optional etag snapshot must
        // not advance or regress the content-etag chain.
        const bool contentChange = entry.value("change", std::string()) != "handoff";
        if (!key.empty() && contentChange) {
            const auto found = lastEtag.find(key);
            if (found != lastEtag.end()) entry["previous_etag"] = found->second;
            const std::string etag = entry.value("etag", std::string());
            if (entry.value("outcome", std::string()) == "ok" && !etag.empty()) {
                lastEtag[key] = etag;
            }
        }
        ascending.push_back(std::move(entry));
    }

    nlohmann::json entries = nlohmann::json::array();
    for (auto it = ascending.rbegin(); it != ascending.rend(); ++it) {
        entries.push_back(std::move(*it));
    }
    result["present"] = true;
    result["entries"] = std::move(entries);
    result["count"] = result["entries"].size();
    result["truncated"] = truncated;
    result["skipped"] = skipped;
    return result;
}

}  // namespace voyabon::service

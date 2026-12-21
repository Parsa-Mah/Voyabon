// voyabon-service-client - audit-backed document history reader (Phase 7.3).
//
// The read-only history projection is client-safe: `voyabon history` uses it
// locally and the service exposes the same deterministic view. Split from
// document_history.cpp in AUD-P2-01 so the CLI does not link the vault/server
// dependency graph just to read `.voyabon/audit.jsonl`.
#include "voyabon/service.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "internal.hpp"
#include "path_policy.hpp"
#include "voyabon/api.hpp"

namespace voyabon::service::detail {
namespace {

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

// voyabon-api - deterministic three-way JSON merge and conflict reporting.
#include <cstddef>
#include <expected>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "voyabon/api.hpp"

namespace voyabon::api {
namespace {

using json = nlohmann::json;

std::string pointerJoin(const std::string& path, const std::string& key) {
    std::string escaped;
    escaped.reserve(key.size());
    for (const char character : key) {
        if (character == '~') {
            escaped += "~0";
        } else if (character == '/') {
            escaped += "~1";
        } else {
            escaped.push_back(character);
        }
    }
    return path + "/" + escaped;
}

json presentValue(const json& value, bool present) {
    return present ? value : json(nullptr);
}

struct Merger {
    JsonMergeOptions options;
    JsonMergeResult result;

    void addConflict(const std::string& path, std::string reason, const json& base,
                     const json& local, const json& remote, bool basePresent,
                     bool localPresent, bool remotePresent) {
        if (result.conflicts.size() >= options.maxConflicts) {
            result.truncated = true;
            return;
        }
        JsonMergeConflict conflict;
        conflict.path = path;
        conflict.reason = std::move(reason);
        conflict.base = presentValue(base, basePresent);
        conflict.local = presentValue(local, localPresent);
        conflict.remote = presentValue(remote, remotePresent);
        conflict.basePresent = basePresent;
        conflict.localPresent = localPresent;
        conflict.remotePresent = remotePresent;
        result.conflicts.push_back(std::move(conflict));
    }

    std::expected<json, ApiError> merge(const json& base, const json& local, const json& remote,
                                        const std::string& path, std::size_t depth) {
        if (depth > options.maxDepth) {
            return std::unexpected(ApiError::make(
                "merge-too-deep", "JSON documents exceed the merge depth limit",
                json{{"path", path}, {"maximum", options.maxDepth}}));
        }
        if (local == remote) return local;
        if (local == base) return remote;
        if (remote == base) return local;
        if (base.is_object() && local.is_object() && remote.is_object()) {
            json merged = json::object();
            std::set<std::string> keys;
            for (const auto& item : base.items()) keys.insert(item.key());
            for (const auto& item : local.items()) keys.insert(item.key());
            for (const auto& item : remote.items()) keys.insert(item.key());
            for (const auto& key : keys) {
                const bool hasBase = base.contains(key);
                const bool hasLocal = local.contains(key);
                const bool hasRemote = remote.contains(key);
                const std::string childPath = pointerJoin(path, key);
                if (!hasLocal && !hasRemote) continue;
                if (!hasLocal) {
                    if (!hasBase) {
                        merged[key] = remote.at(key);
                        continue;
                    }
                    if (remote.at(key) == base.at(key)) continue;
                    addConflict(childPath, "delete-modify", base.at(key), json(nullptr),
                                remote.at(key), true, false, true);
                    continue;
                }
                if (!hasRemote) {
                    if (!hasBase) {
                        merged[key] = local.at(key);
                        continue;
                    }
                    if (local.at(key) == base.at(key)) continue;
                    addConflict(childPath, "delete-modify", base.at(key), local.at(key),
                                json(nullptr), true, true, false);
                    continue;
                }
                if (!hasBase) {
                    if (local.at(key) == remote.at(key)) {
                        merged[key] = local.at(key);
                    } else {
                        addConflict(childPath, "both-added", json(nullptr), local.at(key),
                                    remote.at(key), false, true, true);
                        merged[key] = local.at(key);
                    }
                    continue;
                }
                auto child = merge(base.at(key), local.at(key), remote.at(key), childPath,
                                   depth + 1);
                if (!child.has_value()) return std::unexpected(child.error());
                merged[key] = std::move(*child);
            }
            return merged;
        }

        std::string reason = "both-modified";
        if (base.is_array() && local.is_array() && remote.is_array()) {
            reason = "array-conflict";
        } else if (local.type() != remote.type()) {
            reason = "type-mismatch";
        }
        addConflict(path, std::move(reason), base, local, remote, true, true, true);
        return local;
    }
};

}  // namespace

nlohmann::json JsonMergeConflict::toJSON() const {
    return nlohmann::json{{"path", path},
                          {"reason", reason},
                          {"base", base},
                          {"local", local},
                          {"remote", remote},
                          {"base_present", basePresent},
                          {"local_present", localPresent},
                          {"remote_present", remotePresent}};
}

nlohmann::json JsonMergeResult::toJSON() const {
    nlohmann::json conflictArray = nlohmann::json::array();
    for (const auto& conflict : conflicts) conflictArray.push_back(conflict.toJSON());
    return nlohmann::json{{"clean", clean},
                          {"truncated", truncated},
                          {"merged", merged},
                          {"conflicts", std::move(conflictArray)}};
}

Result<JsonMergeResult> mergeJsonDocuments(const nlohmann::json& base,
                                           const nlohmann::json& local,
                                           const nlohmann::json& remote,
                                           const JsonMergeOptions& options) {
    Merger merger;
    merger.options = options;
    if (merger.options.maxConflicts == 0) merger.options.maxConflicts = 1;
    auto merged = merger.merge(base, local, remote, "", 0);
    if (!merged.has_value()) return std::unexpected(merged.error());
    merger.result.merged = std::move(*merged);
    merger.result.clean = merger.result.conflicts.empty() && !merger.result.truncated;
    return std::move(merger.result);
}

}  // namespace voyabon::api

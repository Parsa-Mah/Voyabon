// voyabon-service - deterministic structured JSON diffs for approval previews.
#include "diff.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace voyabon::service::detail {
namespace {

struct DiffState {
    std::vector<nlohmann::json> changes;
    std::uint64_t added = 0;
    std::uint64_t removed = 0;
    std::uint64_t changed = 0;
    bool truncated = false;
    std::size_t maxChanges = 500;
};

std::string childPath(const std::string& base, const std::string& key) {
    if (base.empty()) return key;
    return base + "." + key;
}

std::string indexPath(const std::string& base, std::size_t index) {
    return base + "[" + std::to_string(index) + "]";
}

void record(DiffState& state, std::string path, const char* op, const nlohmann::json* before,
            const nlohmann::json* after) {
    if (state.changes.size() >= state.maxChanges) {
        state.truncated = true;
        return;
    }
    nlohmann::json change{{"op", op}, {"path", std::move(path)}};
    if (before != nullptr) change["before"] = *before;
    if (after != nullptr) change["after"] = *after;
    state.changes.push_back(std::move(change));
    if (std::string(op) == "add") {
        ++state.added;
    } else if (std::string(op) == "remove") {
        ++state.removed;
    } else {
        ++state.changed;
    }
}

void walk(DiffState& state, const std::string& path, const nlohmann::json& before,
          const nlohmann::json& after) {
    if (before == after) return;
    if (state.truncated) return;

    const bool beforeNull = before.is_null();
    const bool afterNull = after.is_null();
    if (beforeNull != afterNull) {
        if (beforeNull) {
            record(state, path, "add", nullptr, &after);
        } else {
            record(state, path, "remove", &before, nullptr);
        }
        return;
    }

    if (before.is_object() && after.is_object()) {
        std::vector<std::string> keys;
        keys.reserve(before.size() + after.size());
        for (const auto& entry : before.items()) keys.push_back(entry.key());
        for (const auto& entry : after.items()) {
            if (!before.contains(entry.key())) keys.push_back(entry.key());
        }
        std::sort(keys.begin(), keys.end());
        keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
        for (const auto& key : keys) {
            const auto beforeIt = before.find(key);
            const auto afterIt = after.find(key);
            const std::string next = childPath(path, key);
            if (beforeIt == before.end()) {
                record(state, next, "add", nullptr, &*afterIt);
            } else if (afterIt == after.end()) {
                record(state, next, "remove", &*beforeIt, nullptr);
            } else {
                walk(state, next, *beforeIt, *afterIt);
            }
            if (state.truncated) return;
        }
        return;
    }

    if (before.is_array() && after.is_array()) {
        const std::size_t count = std::max(before.size(), after.size());
        for (std::size_t i = 0; i < count; ++i) {
            const std::string next = indexPath(path, i);
            if (i >= before.size()) {
                record(state, next, "add", nullptr, &after.at(i));
            } else if (i >= after.size()) {
                record(state, next, "remove", &before.at(i), nullptr);
            } else {
                walk(state, next, before.at(i), after.at(i));
            }
            if (state.truncated) return;
        }
        return;
    }

    record(state, path, "replace", &before, &after);
}

}  // namespace

nlohmann::json diffJson(const nlohmann::json& before, const nlohmann::json& after,
                        const JsonDiffOptions& options) {
    DiffState state;
    state.maxChanges = options.maxChanges == 0 ? 1 : options.maxChanges;
    walk(state, "", before, after);
    return nlohmann::json{
        {"actions", std::move(state.changes)},
        {"summary",
         nlohmann::json{{"added", state.added},
                        {"changed", state.changed},
                        {"removed", state.removed},
                        {"truncated", state.truncated}}}};
}

}  // namespace voyabon::service::detail

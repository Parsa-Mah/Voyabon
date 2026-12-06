// voyabon-service - deterministic structured JSON diffs for approval previews.
#pragma once

#include <cstddef>

#include <nlohmann/json.hpp>

namespace voyabon::service::detail {

struct JsonDiffOptions {
    std::size_t maxChanges = 500;
};

/// Compare two canonical JSON values and return a deterministic structured
/// diff:
///
///   { "summary": { "added": N, "removed": N, "changed": N, "truncated": bool },
///     "changes": [ { "path": "effects[0].amount", "op": "add|replace|remove",
///                    "before": ..., "after": ... } ] }
///
/// Objects are walked in sorted key order and arrays index-wise, so identical
/// inputs always produce byte-identical output. A null side means the whole
/// value was added or removed.
nlohmann::json diffJson(const nlohmann::json& before, const nlohmann::json& after,
                        const JsonDiffOptions& options = {});

}  // namespace voyabon::service::detail

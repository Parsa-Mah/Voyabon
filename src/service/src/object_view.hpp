// voyabon-service - deterministic code-like object views (Phase 6).
//
// Raw storage stays ciphertext. This module turns decrypted object bytes into a
// stable, line-oriented text projection plus the canonical JSON value, the
// inferred project-file schema, and schema/parse diagnostics with line/column
// locations. The projection is not a storage format.
#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "internal.hpp"

namespace voyabon::service::detail {

struct ObjectView {
    std::string path;
    std::string etag;
    std::uint64_t bytes = 0;
    bool textual = false;
    bool json = false;
    std::string schemaKind;
    nlohmann::json schema = nullptr;
    std::string text;
    std::string canonical;
    nlohmann::json value = nullptr;
    std::string contentHex;
    std::vector<nlohmann::json> diagnostics;

    nlohmann::json toJSON() const;
};

/// Infer the project-file schema kind from a canonical object path. Returns an
/// empty string when the path has no typed schema.
std::string schemaKindForPath(const std::string& path);

/// Build a view over decrypted object bytes. Never throws across this boundary.
std::expected<ObjectView, ServiceError>
buildObjectView(std::string path, std::string etag,
                std::span<const std::uint8_t> content);

}  // namespace voyabon::service::detail

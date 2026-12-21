// voyabon-service - project path policy shared by client and server.
//
// These helpers are pure path/metadata validation and must stay free of the
// vault, sealed-store, and server implementations so the lightweight
// voyabon-service-client library can validate history/sealable paths without
// pulling in the server dependency graph (AUD-P2-01).
#pragma once

#include <array>
#include <expected>
#include <string>

#include "voyabon/service.hpp"

namespace voyabon::service::detail {

/// The sealable project document set: fixed project files plus files under
/// these directories (excluding assets/.cache).
inline constexpr std::array<const char*, 3> kSealableFiles = {"duel.json",
                                                              "match_config.json",
                                                              "project.json"};
inline constexpr std::array<const char*, 4> kSealableDirectories = {"assets", "cards",
                                                                   "decks", "templates"};

/// Validate a virtual object path (no absolute paths, traversal, or odd
/// characters) and return its canonical generic form.
std::expected<std::string, ServiceError> canonicalObjectPath(const std::string& value);

/// True when a canonical project path is part of the sealable document set.
bool isSealableProjectPath(const std::string& path);

}  // namespace voyabon::service::detail

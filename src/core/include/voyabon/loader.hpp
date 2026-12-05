// voyabon-core - JSON project loader with schema validation.
// Loads and validates a project directory tree (see project.hpp). All errors
// are collected as structured records, never thrown across the API boundary.
// Malformed projects are rejected: validation failures are surfaced in
// ProjectLoadResult.errors and load() returns no project.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "voyabon/error_record.hpp"
#include "voyabon/project.hpp"

namespace voyabon::core {

struct ProjectLoadResult {
    bool valid;                       // true only when zero errors were collected
    std::optional<Project> project;   // set only when valid
    std::vector<ErrorRecord> errors;  // machine-readable validation records

    ProjectLoadResult() : valid(false) {}
};

/// Load and validate a project directory:
///   <path>/project.json
///   <path>/cards/*.json
///   <path>/match_config.json
///   <path>/decks/*.json
ProjectLoadResult loadProject(const std::filesystem::path& path);

}  // namespace voyabon::core

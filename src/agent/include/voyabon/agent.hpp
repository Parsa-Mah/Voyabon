// voyabon-agent - the in-process build-play-read-fix loop (M6c).
//
// An AI agent working inside the IDE needs to author content, run it
// headlessly, read structured diagnostics, and self-correct. This library
// packages that loop as one deterministic call:
//
//   compile DSL sources (optional)
//     -> load + validate the core project
//     -> validate the duel configuration
//     -> run one headless deterministic match
//     -> return a structured report (stage statuses + diagnostics + summary)
//
// Nothing here throws across the API boundary and nothing depends on the
// wall clock, the filesystem iteration order, or the GUI. The same project
// always produces byte-identical JSON, so an agent can diff reports across
// edit cycles. `voyabon check` is the CLI entry point; the viewport renders
// the same report in its diagnostics pane.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/duel_state.hpp"

namespace voyabon::agent {

/// Stage of the build-play-read-fix loop a diagnostic belongs to.
enum class CheckStage { Compile, Load, Validate, Simulate };

/// Stable machine-readable stage name ("compile" | "load" | "validate" | "simulate").
const char* stageName(CheckStage stage);

/// One structured diagnostic. `severity` is "error", "warning" or "info".
struct Diagnostic {
    std::string severity = "error";
    CheckStage stage = CheckStage::Load;
    std::string code;
    std::string message;
    nlohmann::json context = nlohmann::json::object();

    nlohmann::json toJSON() const;
};

/// Outcome of one stage: whether it ran, whether it succeeded, and a small
/// structured detail object (counts, match outcome, ...).
struct StageResult {
    bool ran = false;
    bool ok = false;
    nlohmann::json detail = nlohmann::json::object();

    nlohmann::json toJSON() const;
};

/// Options for a check run.
struct CheckOptions {
    /// Compile `cards/*.dsl` first (all-or-nothing writes, same as
    /// `voyabon compile`). Enabled by default: this is the authoring loop.
    bool compile = true;
    /// Run one headless match after validation. Enabled by default.
    bool simulate = true;
};

/// The full report produced by one build-play-read-fix iteration.
struct CheckReport {
    /// True when every requested stage succeeded and no error diagnostics
    /// were emitted. Warnings/info never clear this flag.
    bool ok = false;
    /// True when the project loaded and validated (core + duel config).
    bool valid = false;
    std::string projectPath;
    std::string projectName;

    StageResult compile;
    StageResult load;
    StageResult validate;
    StageResult simulate;

    std::vector<Diagnostic> diagnostics;

    /// Set when the simulate stage ran successfully (full replay included).
    std::optional<duel::DuelSummary> summary;

    bool hasErrors() const;

    nlohmann::json toJSON() const;
};

/// Run the in-process build-play-read-fix loop for a project directory.
///
/// Stages run in order and stop at the first fatal one (compile errors stop
/// before loading; load errors stop before validating; validation errors stop
/// before simulating). Every stage contributes structured diagnostics; the
/// report always serializes deterministically.
CheckReport checkProject(const std::filesystem::path& projectPath,
                         const CheckOptions& options = {});

}  // namespace voyabon::agent

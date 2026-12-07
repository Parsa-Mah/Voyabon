// voyabon-eval - transcript-based agent evals for the MCP/tool surface (P5.5).
//
// The harness evaluates recorded transcripts, not live model calls. That keeps
// the gate deterministic and lets tool/skill/description changes be compared
// against the same evidence. A transcript records the tool calls an agent made,
// the arguments it used, token/turn usage, and the final check result.
//
// Metrics: tool selection, input-schema validity, required-tool coverage,
// check pass, turn/token budgets, and skill presence. Held-out tasks are
// reported separately so a passing visible set cannot hide a held-out
// regression.
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/mcp.hpp"
#include "voyabon/skills.hpp"

namespace voyabon::eval {

struct EvalError {
    std::string code;
    std::string message;
    std::filesystem::path path;

    nlohmann::json toJSON() const;
};

/// One task in a suite.
struct Task {
    std::string id;
    std::string skill; // optional skill name
    std::string prompt;
    bool heldOut = false;
    std::vector<std::string> allowedTools;
    std::vector<std::string> requiredTools;
    std::uint32_t maxTurns = 0;  // 0 = unbounded
    std::uint64_t maxTokens = 0; // 0 = unbounded
    // true (default): a recorded check must pass; false: it must fail;
    // nullopt: check behavior is not part of this task.
    std::optional<bool> expectCheckPass = true;

    nlohmann::json toJSON() const;
};

/// One tool call in a recorded transcript.
struct ToolCall {
    std::string tool;
    nlohmann::json arguments = nlohmann::json::object();
    nlohmann::json result = nlohmann::json::object();
};

/// One recorded agent attempt at a task.
struct Transcript {
    std::string task;
    std::string model;
    bool tokensRecorded = false;
    std::uint64_t tokens = 0;
    std::uint32_t turns = 0;
    bool checkRan = false;
    bool checkOk = false;
    std::vector<ToolCall> calls;

    static std::expected<Transcript, EvalError> load(const std::filesystem::path& path);
};

/// One versioned eval suite.
struct Suite {
    std::string name;
    std::string version;
    std::string transcripts; // relative to the suite file unless overridden
    std::vector<Task> tasks;

    static std::expected<Suite, EvalError> load(const std::filesystem::path& path);
};

struct SchemaViolation {
    std::string path;
    std::string message;

    nlohmann::json toJSON() const;
};

struct SchemaResult {
    bool ok = true;
    std::vector<SchemaViolation> violations;
};

/// Validate a value against the focused JSON Schema subset used by MCP tool
/// input schemas (type, enum/const, properties/required, items, bounds,
/// min/max length, pattern, anyOf/oneOf). Unknown keywords are ignored.
SchemaResult validateSchema(const nlohmann::json& value, const nlohmann::json& schema,
                            const std::string& path = "$");

struct TaskResult {
    std::string taskId;
    std::string skill;
    bool heldOut = false;
    bool transcriptFound = false;
    bool passed = false;
    bool skillFound = true;
    bool toolsAllowed = true;
    bool requiredToolsUsed = true;
    bool schemaValid = true;
    bool checkPassed = true;
    bool checkConsidered = false;
    bool turnsWithinBudget = true;
    bool tokensWithinBudget = true;
    std::size_t calls = 0;
    std::size_t unknownToolCalls = 0;
    std::size_t disallowedToolCalls = 0;
    std::size_t schemaViolations = 0;
    bool tokensRecorded = false;
    std::uint64_t tokens = 0;
    std::uint32_t turns = 0;
    std::vector<std::string> failures;

    nlohmann::json toJSON() const;
};

struct Report {
    std::string suite;
    std::string version;
    std::vector<TaskResult> tasks;
    std::size_t total = 0;
    std::size_t passed = 0;
    std::size_t heldOutTotal = 0;
    std::size_t heldOutPassed = 0;

    bool ok() const { return passed == total; }
    bool heldOutOk() const { return heldOutPassed == heldOutTotal; }
    nlohmann::json toJSON() const;
};

struct EvaluateOptions {
    std::filesystem::path transcriptDirectory;
    std::vector<mcp::ToolMetadata> tools; // default: defaultToolCatalog()
    const skills::Catalog* skills = nullptr; // optional skill-presence check
};

/// The canonical MCP tool catalog (including skills tools) for schema checks.
std::vector<mcp::ToolMetadata> defaultToolCatalog();

std::expected<Report, EvalError> evaluate(const Suite& suite, const EvaluateOptions& options);

} // namespace voyabon::eval

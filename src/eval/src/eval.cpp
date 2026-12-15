#include "voyabon/eval.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <system_error>

namespace voyabon::eval {

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

constexpr std::size_t kMaxJsonBytes = 4 * 1024 * 1024;
constexpr std::size_t kMaxCalls = 256;
constexpr std::size_t kMaxSchemaDepth = 16;

EvalError makeError(std::string code, std::string message, fs::path path = {}) {
    return EvalError{std::move(code), std::move(message), std::move(path)};
}

std::expected<json, EvalError> loadJson(const fs::path& path) {
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (!ec && size > kMaxJsonBytes) {
        return std::unexpected(makeError("eval-file-too-large",
                                         "file exceeds " + std::to_string(kMaxJsonBytes) +
                                             " bytes",
                                         path));
    }
    std::ifstream stream(path, std::ios::binary);
    if (!stream) return std::unexpected(makeError("eval-file-read", "cannot open file", path));
    std::string text((std::istreambuf_iterator<char>(stream)),
                     std::istreambuf_iterator<char>());
    if (!stream.good() && !stream.eof()) {
        return std::unexpected(makeError("eval-file-read", "cannot read file", path));
    }
    if (text.size() > kMaxJsonBytes) {
        return std::unexpected(makeError("eval-file-too-large", "file is too large", path));
    }
    try {
        return json::parse(text);
    } catch (const std::exception& error) {
        return std::unexpected(
            makeError("eval-json-invalid", std::string("invalid JSON: ") + error.what(), path));
    }
}

bool isSafeId(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    for (char c : id) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') continue;
        return false;
    }
    return true;
}

std::expected<std::string, EvalError> optionalStringField(const json& object, const char* field,
                                                          std::string fallback,
                                                          const fs::path& path,
                                                          const std::string& code) {
    const auto it = object.find(field);
    if (it == object.end()) return fallback;
    if (!it->is_string()) {
        return std::unexpected(
            makeError(code, std::string("'") + field + "' must be a string", path));
    }
    return it->get<std::string>();
}

std::expected<bool, EvalError> optionalBoolField(const json& object, const char* field,
                                                 bool fallback, const fs::path& path,
                                                 const std::string& code) {
    const auto it = object.find(field);
    if (it == object.end()) return fallback;
    if (!it->is_boolean()) {
        return std::unexpected(
            makeError(code, std::string("'") + field + "' must be a boolean", path));
    }
    return it->get<bool>();
}

std::expected<std::uint64_t, EvalError> optionalUnsignedField(const json& object,
                                                              const char* field,
                                                              std::uint64_t fallback,
                                                              const fs::path& path,
                                                              const std::string& code) {
    const auto it = object.find(field);
    if (it == object.end()) return fallback;
    if (it->is_number_unsigned()) return it->get<std::uint64_t>();
    if (it->is_number_integer()) {
        const auto value = it->get<std::int64_t>();
        if (value >= 0) return static_cast<std::uint64_t>(value);
    }
    return std::unexpected(makeError(
        code, std::string("'") + field + "' must be a non-negative integer", path));
}

std::uint64_t jsonUnsignedValue(const json& value) {
    if (value.is_number_unsigned()) return value.get<std::uint64_t>();
    if (value.is_number_integer()) {
        const auto signedValue = value.get<std::int64_t>();
        if (signedValue >= 0) return static_cast<std::uint64_t>(signedValue);
    }
    return 0;
}

std::vector<std::string> stringArray(const json& value, bool& ok) {
    std::vector<std::string> result;
    if (!value.is_array()) {
        ok = false;
        return result;
    }
    for (const auto& entry : value) {
        if (!entry.is_string() || entry.get<std::string>().empty()) {
            ok = false;
            return result;
        }
        const auto text = entry.get<std::string>();
        if (std::find(result.begin(), result.end(), text) == result.end()) {
            result.push_back(text);
        }
    }
    return result;
}

std::string jsonType(const json& value) {
    if (value.is_null()) return "null";
    if (value.is_boolean()) return "boolean";
    if (value.is_string()) return "string";
    if (value.is_number_integer() || value.is_number_unsigned()) return "integer";
    if (value.is_number_float()) return "number";
    if (value.is_object()) return "object";
    if (value.is_array()) return "array";
    return "unknown";
}

bool typeMatches(const json& value, const std::string& type) {
    if (type == "object") return value.is_object();
    if (type == "array") return value.is_array();
    if (type == "string") return value.is_string();
    if (type == "integer") return value.is_number_integer() || value.is_number_unsigned();
    if (type == "number") return value.is_number();
    if (type == "boolean") return value.is_boolean();
    if (type == "null") return value.is_null();
    return true; // unknown type keyword: do not reject forward-compatible schemas
}

std::string childPath(const std::string& path, const std::string& key) {
    if (key.empty()) return path + "[\"\"]";
    const bool simple = std::all_of(key.begin(), key.end(), [](unsigned char c) {
        return std::isalnum(c) != 0 || c == '_' || c == '-';
    });
    if (simple) return path + "." + key;
    return path + "[\"" + key + "\"]";
}

void addViolation(std::vector<SchemaViolation>& violations, const std::string& path,
                  std::string message) {
    violations.push_back(SchemaViolation{path, std::move(message)});
}

/// Modern MCP tools bind the project in the service and strip `projectPath`
/// from the input schema. Evals validate that surface; a transcript may still
/// carry `projectPath` for legacy stdio, and the property remains allowed.
json evalSchema(const mcp::ToolMetadata& tool) {
    json schema = tool.inputSchema;
    if (!schema.is_object()) return schema;
    if (auto properties = schema.find("properties");
        properties != schema.end() && properties->is_object()) {
        properties->erase("projectPath");
    }
    if (auto required = schema.find("required");
        required != schema.end() && required->is_array()) {
        json filtered = json::array();
        for (const auto& value : *required) {
            if (value != "projectPath") filtered.push_back(value);
        }
        *required = std::move(filtered);
    }
    return schema;
}

void validateInto(const json& value, const json& schema, const std::string& path,
                  std::vector<SchemaViolation>& violations, std::size_t depth) {
    if (depth > kMaxSchemaDepth) {
        addViolation(violations, path, "schema nesting exceeds the supported depth");
        return;
    }
    if (schema.is_boolean()) {
        if (!schema.get<bool>()) addViolation(violations, path, "value is not allowed");
        return;
    }
    if (!schema.is_object()) return;

    if (schema.contains("type")) {
        bool matched = false;
        const auto& type = schema["type"];
        if (type.is_string()) {
            matched = typeMatches(value, type.get<std::string>());
        } else if (type.is_array()) {
            for (const auto& candidate : type) {
                if (candidate.is_string() &&
                    typeMatches(value, candidate.get<std::string>())) {
                    matched = true;
                    break;
                }
            }
        } else {
            matched = true; // malformed type keyword: do not reject
        }
        if (!matched) {
            addViolation(violations, path,
                         "expected type " + type.dump() + ", got " + jsonType(value));
            return;
        }
    }

    if (schema.contains("const") && value != schema["const"]) {
        addViolation(violations, path, "value does not match const");
    }
    if (schema.contains("enum") && schema["enum"].is_array()) {
        bool found = false;
        for (const auto& candidate : schema["enum"]) {
            if (value == candidate) {
                found = true;
                break;
            }
        }
        if (!found) addViolation(violations, path, "value is not in the enum");
    }

    if (schema.contains("allOf") && schema["allOf"].is_array()) {
        for (const auto& candidate : schema["allOf"]) {
            validateInto(value, candidate, path, violations, depth + 1);
        }
    }
    if (schema.contains("anyOf") && schema["anyOf"].is_array()) {
        bool matched = false;
        for (const auto& candidate : schema["anyOf"]) {
            std::vector<SchemaViolation> local;
            validateInto(value, candidate, path, local, depth + 1);
            if (local.empty()) {
                matched = true;
                break;
            }
        }
        if (!matched) addViolation(violations, path, "value does not match anyOf");
    }
    if (schema.contains("oneOf") && schema["oneOf"].is_array()) {
        std::size_t matches = 0;
        for (const auto& candidate : schema["oneOf"]) {
            std::vector<SchemaViolation> local;
            validateInto(value, candidate, path, local, depth + 1);
            if (local.empty()) ++matches;
        }
        if (matches != 1) {
            addViolation(violations, path, "value must match exactly one oneOf branch");
        }
    }

    if (value.is_object()) {
        if (schema.contains("required") && schema["required"].is_array()) {
            for (const auto& required : schema["required"]) {
                if (!required.is_string()) continue;
                const auto key = required.get<std::string>();
                if (!value.contains(key)) {
                    addViolation(violations, childPath(path, key), "required property is missing");
                }
            }
        }
        if (schema.contains("properties") && schema["properties"].is_object()) {
            for (const auto& [key, propertySchema] : schema["properties"].items()) {
                if (value.contains(key)) {
                    validateInto(value[key], propertySchema, childPath(path, key), violations,
                                 depth + 1);
                }
            }
        }
        if (schema.contains("additionalProperties") &&
            schema["additionalProperties"].is_boolean() &&
            !schema["additionalProperties"].get<bool>()) {
            std::set<std::string> known;
            if (schema.contains("properties") && schema["properties"].is_object()) {
                for (const auto& [key, unused] : schema["properties"].items()) {
                    (void)unused;
                    known.insert(key);
                }
            }
            for (const auto& [key, unused] : value.items()) {
                (void)unused;
                if (!known.contains(key)) {
                    addViolation(violations, childPath(path, key),
                                 "additional property is not allowed");
                }
            }
        }
    }

    if (value.is_array()) {
        if (schema.contains("minItems") && schema["minItems"].is_number_integer() &&
            value.size() < schema["minItems"].get<std::size_t>()) {
            addViolation(violations, path, "array has fewer than minItems");
        }
        if (schema.contains("maxItems") && schema["maxItems"].is_number_integer() &&
            value.size() > schema["maxItems"].get<std::size_t>()) {
            addViolation(violations, path, "array has more than maxItems");
        }
        if (schema.contains("items") && schema["items"].is_object()) {
            for (std::size_t i = 0; i < value.size(); ++i) {
                validateInto(value[i], schema["items"], path + "[" + std::to_string(i) + "]",
                             violations, depth + 1);
            }
        }
    }

    if (value.is_string()) {
        const auto text = value.get<std::string>();
        if (schema.contains("minLength") && schema["minLength"].is_number_integer() &&
            text.size() < schema["minLength"].get<std::size_t>()) {
            addViolation(violations, path, "string is shorter than minLength");
        }
        if (schema.contains("maxLength") && schema["maxLength"].is_number_integer() &&
            text.size() > schema["maxLength"].get<std::size_t>()) {
            addViolation(violations, path, "string is longer than maxLength");
        }
        if (schema.contains("pattern") && schema["pattern"].is_string()) {
            try {
                const std::regex pattern(schema["pattern"].get<std::string>());
                if (!std::regex_search(text, pattern)) {
                    addViolation(violations, path, "string does not match pattern");
                }
            } catch (const std::regex_error&) {
                addViolation(violations, path, "schema has an invalid pattern");
            }
        }
    }

    if (value.is_number()) {
        const auto number = value.get<double>();
        if (schema.contains("minimum") && schema["minimum"].is_number() &&
            number < schema["minimum"].get<double>()) {
            addViolation(violations, path, "number is below minimum");
        }
        if (schema.contains("maximum") && schema["maximum"].is_number() &&
            number > schema["maximum"].get<double>()) {
            addViolation(violations, path, "number is above maximum");
        }
        if (schema.contains("exclusiveMinimum") &&
            schema["exclusiveMinimum"].is_number() &&
            number <= schema["exclusiveMinimum"].get<double>()) {
            addViolation(violations, path, "number is not above exclusiveMinimum");
        }
        if (schema.contains("exclusiveMaximum") &&
            schema["exclusiveMaximum"].is_number() &&
            number >= schema["exclusiveMaximum"].get<double>()) {
            addViolation(violations, path, "number is not below exclusiveMaximum");
        }
    }
}

} // namespace

json EvalError::toJSON() const {
    json output{{"code", code}, {"message", message}};
    if (!path.empty()) output["path"] = path.string();
    return output;
}

json Task::toJSON() const {
    json output{{"id", id},
                {"prompt", prompt},
                {"held_out", heldOut},
                {"allowed_tools", allowedTools},
                {"required_tools", requiredTools},
                {"max_turns", maxTurns},
                {"max_tokens", maxTokens}};
    if (!skill.empty()) output["skill"] = skill;
    if (expectCheckPass.has_value()) {
        output["expect_check_pass"] = *expectCheckPass;
    } else {
        output["expect_check_pass"] = nullptr;
    }
    return output;
}

std::expected<Transcript, EvalError> Transcript::load(const fs::path& path) {
    auto document = loadJson(path);
    if (!document.has_value()) return std::unexpected(document.error());
    const json& root = *document;
    if (!root.is_object()) {
        return std::unexpected(makeError("eval-transcript-invalid", "transcript must be an object",
                                         path));
    }
    const auto formatIt = root.find("format_version");
    if (formatIt != root.end() &&
        !formatIt->is_number_integer() && !formatIt->is_number_unsigned()) {
        return std::unexpected(makeError(
            "eval-transcript-invalid", "'format_version' must be an integer", path));
    }
    const std::uint64_t format =
        formatIt == root.end() ? 0 : jsonUnsignedValue(*formatIt);
    if (format != 1) {
        const std::string shown =
            formatIt != root.end() && formatIt->is_number_integer() &&
                    !formatIt->is_number_unsigned() && formatIt->get<std::int64_t>() < 0
                ? std::to_string(formatIt->get<std::int64_t>())
                : std::to_string(format);
        return std::unexpected(makeError("eval-transcript-version",
                                         "unsupported transcript format_version: " + shown,
                                         path));
    }

    Transcript transcript;
    auto task = optionalStringField(root, "task", path.stem().string(), path,
                                    "eval-transcript-invalid");
    if (!task.has_value()) return std::unexpected(task.error());
    transcript.task = std::move(*task);
    auto model = optionalStringField(root, "model", "", path, "eval-transcript-invalid");
    if (!model.has_value()) return std::unexpected(model.error());
    transcript.model = std::move(*model);
    if (root.contains("tokens")) {
        auto tokens = optionalUnsignedField(root, "tokens", 0, path, "eval-transcript-invalid");
        if (!tokens.has_value()) return std::unexpected(tokens.error());
        transcript.tokens = *tokens;
        transcript.tokensRecorded = true;
    }
    if (root.contains("turns")) {
        auto turns = optionalUnsignedField(root, "turns", 0, path, "eval-transcript-invalid");
        if (!turns.has_value()) return std::unexpected(turns.error());
        if (*turns > 0xFFFFFFFFull) {
            return std::unexpected(makeError(
                "eval-transcript-invalid", "'turns' exceeds the supported range", path));
        }
        transcript.turns = static_cast<std::uint32_t>(*turns);
    }
    if (root.contains("calls")) {
        if (!root["calls"].is_array()) {
            return std::unexpected(
                makeError("eval-transcript-invalid", "'calls' must be an array", path));
        }
        if (root["calls"].size() > kMaxCalls) {
            return std::unexpected(
                makeError("eval-transcript-invalid", "too many calls in transcript", path));
        }
        for (const auto& entry : root["calls"]) {
            if (!entry.is_object() || !entry.contains("tool") || !entry["tool"].is_string() ||
                entry["tool"].get<std::string>().empty()) {
                return std::unexpected(makeError(
                    "eval-transcript-invalid", "each call requires a non-empty 'tool'", path));
            }
            ToolCall call;
            call.tool = entry["tool"].get<std::string>();
            if (entry.contains("arguments")) {
                if (!entry["arguments"].is_object()) {
                    return std::unexpected(makeError(
                        "eval-transcript-invalid", "'arguments' must be an object", path));
                }
                call.arguments = entry["arguments"];
            }
            if (entry.contains("result")) call.result = entry["result"];
            transcript.calls.push_back(std::move(call));
        }
    }
    if (root.contains("check")) {
        if (!root["check"].is_object()) {
            return std::unexpected(
                makeError("eval-transcript-invalid", "'check' must be an object", path));
        }
        auto ran = optionalBoolField(root["check"], "ran", true, path, "eval-transcript-invalid");
        if (!ran.has_value()) return std::unexpected(ran.error());
        auto ok = optionalBoolField(root["check"], "ok", false, path, "eval-transcript-invalid");
        if (!ok.has_value()) return std::unexpected(ok.error());
        transcript.checkRan = *ran;
        transcript.checkOk = *ok;
    }
    if (!root.contains("turns")) {
        transcript.turns = static_cast<std::uint32_t>(
            std::min<std::size_t>(transcript.calls.size(), 0xFFFFFFFFu));
    }
    return transcript;
}

std::expected<Suite, EvalError> Suite::load(const fs::path& path) {
    auto document = loadJson(path);
    if (!document.has_value()) return std::unexpected(document.error());
    const json& root = *document;
    if (!root.is_object()) {
        return std::unexpected(
            makeError("eval-suite-invalid", "suite must be an object", path));
    }
    const auto formatIt = root.find("format_version");
    if (formatIt != root.end() &&
        !formatIt->is_number_integer() && !formatIt->is_number_unsigned()) {
        return std::unexpected(makeError(
            "eval-suite-invalid", "'format_version' must be an integer", path));
    }
    const std::uint64_t format = formatIt == root.end() ? 0 : jsonUnsignedValue(*formatIt);
    if (format != 1) {
        const std::string shown =
            formatIt != root.end() && formatIt->is_number_integer() &&
                    !formatIt->is_number_unsigned() && formatIt->get<std::int64_t>() < 0
                ? std::to_string(formatIt->get<std::int64_t>())
                : std::to_string(format);
        return std::unexpected(makeError("eval-suite-version",
                                         "unsupported suite format_version: " + shown, path));
    }

    Suite suite;
    auto suiteName = optionalStringField(root, "name", "", path, "eval-suite-invalid");
    if (!suiteName.has_value()) return std::unexpected(suiteName.error());
    suite.name = std::move(*suiteName);
    auto version = optionalStringField(root, "version", "1", path, "eval-suite-invalid");
    if (!version.has_value()) return std::unexpected(version.error());
    suite.version = std::move(*version);
    auto transcripts =
        optionalStringField(root, "transcripts", "transcripts", path, "eval-suite-invalid");
    if (!transcripts.has_value()) return std::unexpected(transcripts.error());
    suite.transcripts = std::move(*transcripts);
    if (suite.name.empty()) {
        return std::unexpected(makeError("eval-suite-invalid", "suite 'name' is required", path));
    }
    if (!root.contains("tasks") || !root["tasks"].is_array() || root["tasks"].empty()) {
        return std::unexpected(
            makeError("eval-suite-invalid", "suite 'tasks' must be a non-empty array", path));
    }

    std::set<std::string> ids;
    for (const auto& entry : root["tasks"]) {
        if (!entry.is_object()) {
            return std::unexpected(
                makeError("eval-suite-invalid", "each task must be an object", path));
        }
        Task task;
        auto taskId = optionalStringField(entry, "id", "", path, "eval-task-invalid");
        if (!taskId.has_value()) return std::unexpected(taskId.error());
        task.id = std::move(*taskId);
        auto prompt = optionalStringField(entry, "prompt", "", path, "eval-task-invalid");
        if (!prompt.has_value()) return std::unexpected(prompt.error());
        task.prompt = std::move(*prompt);
        auto skill = optionalStringField(entry, "skill", "", path, "eval-task-invalid");
        if (!skill.has_value()) return std::unexpected(skill.error());
        task.skill = std::move(*skill);
        auto heldOut = optionalBoolField(entry, "held_out", false, path, "eval-task-invalid");
        if (!heldOut.has_value()) return std::unexpected(heldOut.error());
        task.heldOut = *heldOut;
        if (!isSafeId(task.id)) {
            return std::unexpected(makeError("eval-task-invalid",
                                             "invalid task id: '" + task.id + "'", path));
        }
        if (!ids.insert(task.id).second) {
            return std::unexpected(makeError("eval-task-invalid",
                                             "duplicate task id: " + task.id, path));
        }
        if (task.prompt.empty()) {
            return std::unexpected(
                makeError("eval-task-invalid", "task '" + task.id + "' needs a prompt", path));
        }
        if (entry.contains("allowed_tools")) {
            bool ok = true;
            task.allowedTools = stringArray(entry["allowed_tools"], ok);
            if (!ok) {
                return std::unexpected(makeError("eval-task-invalid",
                                                 "task '" + task.id +
                                                     "' has invalid allowed_tools",
                                                 path));
            }
        }
        if (entry.contains("required_tools")) {
            bool ok = true;
            task.requiredTools = stringArray(entry["required_tools"], ok);
            if (!ok) {
                return std::unexpected(makeError("eval-task-invalid",
                                                 "task '" + task.id +
                                                     "' has invalid required_tools",
                                                 path));
            }
        }
        for (const auto& required : task.requiredTools) {
            if (!task.allowedTools.empty() &&
                std::find(task.allowedTools.begin(), task.allowedTools.end(), required) ==
                    task.allowedTools.end()) {
                return std::unexpected(makeError(
                    "eval-task-invalid",
                    "task '" + task.id + "' requires disallowed tool " + required, path));
            }
        }
        if (entry.contains("max_turns")) {
            auto maxTurns =
                optionalUnsignedField(entry, "max_turns", 0, path, "eval-task-invalid");
            if (!maxTurns.has_value()) {
                return std::unexpected(makeError("eval-task-invalid",
                                                 "task '" + task.id +
                                                     "' has invalid max_turns",
                                                 path));
            }
            if (*maxTurns > 0xFFFFFFFFull) {
                return std::unexpected(makeError("eval-task-invalid",
                                                 "task '" + task.id +
                                                     "' has invalid max_turns",
                                                 path));
            }
            task.maxTurns = static_cast<std::uint32_t>(*maxTurns);
        }
        if (entry.contains("max_tokens")) {
            auto maxTokens =
                optionalUnsignedField(entry, "max_tokens", 0, path, "eval-task-invalid");
            if (!maxTokens.has_value()) {
                return std::unexpected(makeError("eval-task-invalid",
                                                 "task '" + task.id +
                                                     "' has invalid max_tokens",
                                                 path));
            }
            task.maxTokens = *maxTokens;
        }
        if (entry.contains("expect_check_pass")) {
            if (entry["expect_check_pass"].is_null()) {
                task.expectCheckPass = std::nullopt;
            } else if (entry["expect_check_pass"].is_boolean()) {
                task.expectCheckPass = entry["expect_check_pass"].get<bool>();
            } else {
                return std::unexpected(makeError("eval-task-invalid",
                                                 "task '" + task.id +
                                                     "' has invalid expect_check_pass",
                                                 path));
            }
        }
        suite.tasks.push_back(std::move(task));
    }
    return suite;
}

json SchemaViolation::toJSON() const {
    return json{{"path", path}, {"message", message}};
}

SchemaResult validateSchema(const json& value, const json& schema, const std::string& path) {
    SchemaResult result;
    validateInto(value, schema, path, result.violations, 0);
    result.ok = result.violations.empty();
    return result;
}

json TaskResult::toJSON() const {
    return json{{"task", taskId},
                {"skill", skill},
                {"held_out", heldOut},
                {"passed", passed},
                {"transcript_found", transcriptFound},
                {"skill_found", skillFound},
                {"tools_allowed", toolsAllowed},
                {"required_tools_used", requiredToolsUsed},
                {"schema_valid", schemaValid},
                {"check_passed", checkPassed},
                {"check_considered", checkConsidered},
                {"turns_within_budget", turnsWithinBudget},
                {"tokens_within_budget", tokensWithinBudget},
                {"calls", calls},
                {"unknown_tool_calls", unknownToolCalls},
                {"disallowed_tool_calls", disallowedToolCalls},
                {"schema_violations", schemaViolations},
                {"tokens_recorded", tokensRecorded},
                {"tokens", tokens},
                {"turns", turns},
                {"failures", failures}};
}

json Report::toJSON() const {
    json taskArray = json::array();
    for (const auto& task : tasks) taskArray.push_back(task.toJSON());
    const std::string summary =
        suite + ": " + std::to_string(passed) + "/" + std::to_string(total) +
        " tasks passed; held-out " + std::to_string(heldOutPassed) + "/" +
        std::to_string(heldOutTotal);
    return json{{"format_version", 1},
                {"suite", suite},
                {"version", version},
                {"ok", ok()},
                {"held_out_ok", heldOutOk()},
                {"total", total},
                {"passed", passed},
                {"failed", total - passed},
                {"held_out_total", heldOutTotal},
                {"held_out_passed", heldOutPassed},
                {"summary", summary},
                {"tasks", std::move(taskArray)}};
}

std::vector<mcp::ToolMetadata> defaultToolCatalog() {
    mcp::McpServer server(mcp::McpConfig{});
    mcp::registerDefaultTools(server);
    return server.toolCatalog();
}

std::expected<Report, EvalError> evaluate(const Suite& suite, const EvaluateOptions& options) {
    Report report;
    report.suite = suite.name;
    report.version = suite.version;

    std::map<std::string, json> toolSchemas;
    const auto tools = options.tools.empty() ? defaultToolCatalog() : options.tools;
    for (const auto& tool : tools) toolSchemas[tool.name] = evalSchema(tool);

    for (const auto& task : suite.tasks) {
        TaskResult result;
        result.taskId = task.id;
        result.skill = task.skill;
        result.heldOut = task.heldOut;

        if (!task.skill.empty() && options.skills != nullptr) {
            result.skillFound = options.skills->find(task.skill) != nullptr;
            if (!result.skillFound) {
                result.failures.push_back("skill not found: " + task.skill);
            }
        }

        const fs::path transcriptPath =
            options.transcriptDirectory / (task.id + ".json");
        auto transcript = Transcript::load(transcriptPath);
        if (!transcript.has_value()) {
            result.failures.push_back(transcript.error().message);
            result.passed = false;
            if (task.heldOut) {
                ++report.heldOutTotal;
            }
            ++report.total;
            report.tasks.push_back(std::move(result));
            continue;
        }

        result.transcriptFound = true;
        result.tokensRecorded = transcript->tokensRecorded;
        result.tokens = transcript->tokens;
        result.turns = transcript->turns;
        result.calls = transcript->calls.size();
        if (transcript->task != task.id) {
            result.failures.push_back("transcript task '" + transcript->task +
                                      "' does not match '" + task.id + "'");
        }

        std::set<std::string> used;
        for (const auto& call : transcript->calls) {
            used.insert(call.tool);
            const auto found = toolSchemas.find(call.tool);
            if (found == toolSchemas.end()) {
                ++result.unknownToolCalls;
                result.toolsAllowed = false;
                result.schemaValid = false;
                result.failures.push_back("unknown tool: " + call.tool);
                continue;
            }
            if (!task.allowedTools.empty() &&
                std::find(task.allowedTools.begin(), task.allowedTools.end(), call.tool) ==
                    task.allowedTools.end()) {
                ++result.disallowedToolCalls;
                result.toolsAllowed = false;
                result.failures.push_back("tool not allowed for task: " + call.tool);
            }
            const auto validation = validateSchema(call.arguments, found->second);
            if (!validation.ok) {
                ++result.schemaViolations;
                result.schemaValid = false;
                for (const auto& violation : validation.violations) {
                    result.failures.push_back("schema " + violation.path + ": " +
                                              violation.message);
                }
            }
        }

        for (const auto& required : task.requiredTools) {
            if (!used.contains(required)) {
                result.requiredToolsUsed = false;
                result.failures.push_back("required tool was not used: " + required);
            }
        }

        if (task.expectCheckPass.has_value()) {
            result.checkConsidered = true;
            if (!transcript->checkRan) {
                result.checkPassed = false;
                result.failures.push_back("transcript has no check result");
            } else if (transcript->checkOk != *task.expectCheckPass) {
                result.checkPassed = false;
                result.failures.push_back(*task.expectCheckPass
                                              ? "check did not pass"
                                              : "check unexpectedly passed");
            }
        }

        if (task.maxTurns > 0 && transcript->turns > task.maxTurns) {
            result.turnsWithinBudget = false;
            result.failures.push_back("turn budget exceeded: " + std::to_string(transcript->turns) +
                                      " > " + std::to_string(task.maxTurns));
        }
        if (task.maxTokens > 0) {
            if (!transcript->tokensRecorded) {
                result.tokensWithinBudget = false;
                result.failures.push_back("token usage is not recorded");
            } else if (transcript->tokens > task.maxTokens) {
                result.tokensWithinBudget = false;
                result.failures.push_back(
                    "token budget exceeded: " + std::to_string(transcript->tokens) + " > " +
                    std::to_string(task.maxTokens));
            }
        }

        result.passed = result.failures.empty();
        if (result.passed) ++report.passed;
        if (task.heldOut) {
            ++report.heldOutTotal;
            if (result.passed) ++report.heldOutPassed;
        }
        ++report.total;
        report.tasks.push_back(std::move(result));
    }
    return report;
}

} // namespace voyabon::eval

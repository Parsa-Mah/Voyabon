// voyabon-core - structured error records (machine-readable, AI-agent first).
// Every error produced by the core is a structured JSON record:
//   { "code": "...", "message": "...", "context": { ... } }
// Never raw exceptions or unstructured strings across API boundaries.
#pragma once

#include <string>
#include <utility>

#include <nlohmann/json.hpp>

namespace voyabon::core {

/// A single structured error, serializable to stable JSON.
struct ErrorRecord {
    std::string code;        // machine-readable code, e.g. "invalid-json"
    std::string message;     // human-readable explanation
    nlohmann::json context;  // structured context (object)

    ErrorRecord() : context(nlohmann::json({})) {}
    ErrorRecord(std::string code_in, std::string message_in,
                nlohmann::json context_in = nlohmann::json({}))
        : code(std::move(code_in)), message(std::move(message_in)), context(std::move(context_in)) {
    }

    nlohmann::json toJSON() const;
};

}  // namespace voyabon::core

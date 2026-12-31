// voyabon-runtime - internal helpers shared by runtime implementation units.
#pragma once

#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "voyabon/error_record.hpp"
#include "voyabon/fixed_point.hpp"

namespace voyabon::runtime::detail {

inline core::ErrorRecord makeError(std::string code, std::string message,
                                   nlohmann::json context = nlohmann::json::object()) {
    return core::ErrorRecord(std::move(code), std::move(message), std::move(context));
}

inline core::ErrorRecord overflowError(const char* operation, const std::string& message) {
    return makeError("runtime-overflow", std::string(operation) + ": " + message,
                     nlohmann::json{{"operation", operation}});
}

inline std::expected<core::Fixed, core::ErrorRecord>
checkedFixed(std::expected<core::Fixed, std::string> result, const char* operation) {
    if (!result.has_value()) {
        return std::unexpected(overflowError(operation, result.error()));
    }
    return *result;
}

}  // namespace voyabon::runtime::detail

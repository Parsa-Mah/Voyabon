// voyabon-service - bounded deterministic text/JSON diffs (Phase 6).
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace voyabon::service::detail {

struct ContentDiff {
    bool textual = false;
    bool json = false;
    bool truncated = false;
    bool jsonTruncated = false;
    std::vector<nlohmann::json> lines;
    std::vector<nlohmann::json> jsonChanges;
};

/// True when the bytes are valid UTF-8 text (tabs/newlines/CR included).
bool isTextualBytes(std::span<const std::uint8_t> bytes);

/// Parse an object/array JSON document, or return nullopt for other text.
std::optional<nlohmann::json> tryParseJson(const std::string& text);

/// Diff two plaintext buffers. Binary content sets `textual=false`; textual
/// content always gets line changes, and object/array JSON also gets
/// JSON-Pointer changes.
ContentDiff diffContent(std::span<const std::uint8_t> before,
                        std::span<const std::uint8_t> after);

}  // namespace voyabon::service::detail

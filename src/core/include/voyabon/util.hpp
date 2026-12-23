// voyabon-core - shared internal text, JSON-field, path, and bounded-write helpers.
//
// These helpers are used across the core/duel/API/service/vault/GUI layers so
// validators and write wrappers stay consistent (AUD-P2-03). They are not a
// mutation path; writes still route through the typed API or service and the
// platform layer.
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace voyabon::core {

/// Length of the well-formed UTF-8 sequence starting at `index`, or 0 when the
/// bytes there are invalid (bad lead byte, continuation, overlong form,
/// UTF-16 surrogate, or out-of-range code point).
std::size_t utf8SequenceLength(std::string_view text, std::size_t index);

/// True when `text` is well-formed UTF-8.
bool isValidUtf8(std::string_view text);

/// Replace invalid UTF-8 bytes with U+FFFD.
std::string sanitizeUtf8(std::string_view text);

/// Trim leading/trailing ASCII spaces, tabs, CR, and LF.
std::string trimAscii(std::string_view text);

/// Trim leading/trailing C-locale whitespace (space, tab, LF, VT, FF, CR).
std::string trimWhitespace(std::string_view text);

/// Lowercase ASCII letters in `text`.
std::string toLowerAscii(std::string_view text);

/// Case-insensitive ASCII prefix check.
bool startsWithIgnoreCase(std::string_view text, std::string_view prefix);

/// Lowercase hex with a "0x" prefix (canonical binary/content/key-id format).
std::string hexEncode(std::span<const std::uint8_t> bytes);

/// Decode optional "0x"/"0X"-prefixed hex. Returns std::nullopt for odd length
/// or non-hex characters; rejects `expectedBytes` mismatch when non-zero.
std::optional<std::vector<std::uint8_t>> hexDecode(std::string_view text,
                                                   std::size_t expectedBytes = 0);

/// Character offset (even) of the first non-hex byte pair in a prefix-stripped
/// hex string, or nullopt when every pair is valid. Used for stable error data.
std::optional<std::size_t> hexInvalidOffset(std::string_view text);

/// Best-effort normalized absolute path: weakly_canonical when possible, else
/// absolute lexically_normal, else the lexically_normal input.
std::filesystem::path normalizePath(const std::filesystem::path& path);

/// Non-throwing JSON field helpers for decoding untrusted/optional documents.
std::string jsonStringField(const nlohmann::json& object, const char* key);
std::optional<std::string> jsonOptionalStringField(const nlohmann::json& object, const char* key);
std::int64_t jsonIntegerField(const nlohmann::json& object, const char* key,
                              std::int64_t fallback = 0);
std::optional<std::int64_t> jsonOptionalIntegerField(const nlohmann::json& object, const char* key);
std::uint64_t jsonUnsignedField(const nlohmann::json& object, const char* key,
                                std::uint64_t fallback = 0);
std::vector<std::string> jsonStringArrayField(const nlohmann::json& object, const char* key);

/// View a string as bytes for bounded writes.
std::span<const std::uint8_t> asBytes(std::string_view text);

/// Module-neutral atomic write failure (maps platform errors after the fact).
struct AtomicWriteError {
    bool tooLarge = false;
    std::string code;
    std::string message;
    int nativeError = 0;
    std::uint64_t size = 0;
    std::uint64_t limit = 0;
};

/// Bounded atomic write over voyabon-platform. `maxBytes == 0` uses the
/// unbounded platform write; otherwise payloads larger than `maxBytes` fail
/// with `tooLarge` before touching the filesystem.
std::expected<void, AtomicWriteError> writeFileAtomic(const std::filesystem::path& path,
                                                      std::span<const std::uint8_t> bytes,
                                                      std::uint64_t maxBytes = 0,
                                                      bool createParents = true);

}  // namespace voyabon::core

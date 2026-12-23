// voyabon-core - shared internal text, JSON-field, path, and bounded-write helpers.
#include "voyabon/util.hpp"

#include <algorithm>
#include <cctype>
#include <exception>
#include <system_error>
#include <utility>

#include "voyabon/platform.hpp"

namespace voyabon::core {
namespace {

namespace fs = std::filesystem;

bool isAsciiSpace(char character) {
    return character == ' ' || character == '\t' || character == '\r' || character == '\n';
}

bool isLocaleWhitespace(char character) {
    return character == ' ' || character == '\t' || character == '\n' || character == '\v' ||
           character == '\f' || character == '\r';
}

}  // namespace

std::size_t utf8SequenceLength(std::string_view text, std::size_t index) {
    if (index >= text.size()) return 0;
    const auto lead = static_cast<unsigned char>(text[index]);
    if (lead <= 0x7F) return 1;

    std::size_t continuation = 0;
    std::uint32_t code = 0;
    if (lead >= 0xC2 && lead <= 0xDF) {
        continuation = 1;
        code = lead & 0x1F;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
        continuation = 2;
        code = lead & 0x0F;
    } else if (lead >= 0xF0 && lead <= 0xF4) {
        continuation = 3;
        code = lead & 0x07;
    } else {
        return 0;
    }
    if (index + continuation >= text.size()) return 0;

    for (std::size_t offset = 1; offset <= continuation; ++offset) {
        const auto byte = static_cast<unsigned char>(text[index + offset]);
        if ((byte & 0xC0) != 0x80) return 0;
        code = (code << 6) | (byte & 0x3F);
    }

    // Reject overlong encodings, UTF-16 surrogates, and out-of-range code points.
    if ((continuation == 1 && code < 0x80) || (continuation == 2 && code < 0x800) ||
        (continuation == 3 && code < 0x10000) || code > 0x10FFFF ||
        (code >= 0xD800 && code <= 0xDFFF)) {
        return 0;
    }
    return continuation + 1;
}

bool isValidUtf8(std::string_view text) {
    for (std::size_t index = 0; index < text.size();) {
        const auto length = utf8SequenceLength(text, index);
        if (length == 0) return false;
        index += length;
    }
    return true;
}

std::string sanitizeUtf8(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (std::size_t index = 0; index < text.size();) {
        const auto length = utf8SequenceLength(text, index);
        if (length == 0) {
            result += "\xEF\xBF\xBD";
            ++index;
        } else {
            result.append(text.data() + index, length);
            index += length;
        }
    }
    return result;
}

std::string trimAscii(std::string_view text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && isAsciiSpace(text[begin]))
        ++begin;
    while (end > begin && isAsciiSpace(text[end - 1]))
        --end;
    return std::string(text.substr(begin, end - begin));
}

std::string trimWhitespace(std::string_view text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && isLocaleWhitespace(text[begin])) ++begin;
    while (end > begin && isLocaleWhitespace(text[end - 1])) --end;
    return std::string(text.substr(begin, end - begin));
}

std::string toLowerAscii(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (const char raw : text) {
        const auto value = static_cast<unsigned char>(raw);
        if (value >= 'A' && value <= 'Z') {
            result.push_back(static_cast<char>(value - 'A' + 'a'));
        } else {
            result.push_back(raw);
        }
    }
    return result;
}

bool startsWithIgnoreCase(std::string_view text, std::string_view prefix) {
    if (prefix.size() > text.size()) return false;
    for (std::size_t index = 0; index < prefix.size(); ++index) {
        const auto left = static_cast<unsigned char>(text[index]);
        const auto right = static_cast<unsigned char>(prefix[index]);
        const auto lowerLeft = (left >= 'A' && left <= 'Z') ? left - 'A' + 'a' : left;
        const auto lowerRight = (right >= 'A' && right <= 'Z') ? right - 'A' + 'a' : right;
        if (lowerLeft != lowerRight) return false;
    }
    return true;
}

std::string hexEncode(std::span<const std::uint8_t> bytes) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string text = "0x";
    text.reserve(2 + bytes.size() * 2);
    for (const std::uint8_t byte : bytes) {
        text.push_back(kHex[byte >> 4]);
        text.push_back(kHex[byte & 0x0f]);
    }
    return text;
}

std::optional<std::vector<std::uint8_t>> hexDecode(std::string_view text,
                                                   std::size_t expectedBytes) {
    if (text.size() >= 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        text.remove_prefix(2);
    }
    if (text.size() % 2 != 0) return std::nullopt;
    const std::size_t bytes = text.size() / 2;
    if (expectedBytes != 0 && bytes != expectedBytes) return std::nullopt;
    const auto digit = [](char character) -> int {
        if (character >= '0' && character <= '9') return character - '0';
        if (character >= 'a' && character <= 'f') return character - 'a' + 10;
        if (character >= 'A' && character <= 'F') return character - 'A' + 10;
        return -1;
    };
    std::vector<std::uint8_t> decoded(bytes, 0);
    for (std::size_t index = 0; index < bytes; ++index) {
        const int high = digit(text[index * 2]);
        const int low = digit(text[index * 2 + 1]);
        if (high < 0 || low < 0) return std::nullopt;
        decoded[index] = static_cast<std::uint8_t>((high << 4) | low);
    }
    return decoded;
}

std::optional<std::size_t> hexInvalidOffset(std::string_view text) {
    const auto isHex = [](char character) {
        const auto value = static_cast<unsigned char>(character);
        return (value >= '0' && value <= '9') || (value >= 'a' && value <= 'f') ||
               (value >= 'A' && value <= 'F');
    };
    for (std::size_t index = 0; index + 1 < text.size(); index += 2) {
        if (!isHex(text[index]) || !isHex(text[index + 1])) return index;
    }
    if (text.size() % 2 != 0) return text.size() - 1;
    return std::nullopt;
}

fs::path normalizePath(const fs::path& path) {
    std::error_code error;
    const fs::path canonical = fs::weakly_canonical(path, error);
    if (!error) return canonical;
    const fs::path absolute = fs::absolute(path, error);
    return error ? path.lexically_normal() : absolute.lexically_normal();
}

std::string jsonStringField(const nlohmann::json& object, const char* key) {
    if (!object.is_object()) return {};
    const auto found = object.find(key);
    if (found == object.end() || !found->is_string()) return {};
    return found->get<std::string>();
}

std::optional<std::string> jsonOptionalStringField(const nlohmann::json& object, const char* key) {
    if (!object.is_object()) return std::nullopt;
    const auto found = object.find(key);
    if (found == object.end() || !found->is_string()) return std::nullopt;
    return found->get<std::string>();
}

std::int64_t jsonIntegerField(const nlohmann::json& object, const char* key,
                              std::int64_t fallback) {
    return jsonOptionalIntegerField(object, key).value_or(fallback);
}

std::optional<std::int64_t> jsonOptionalIntegerField(const nlohmann::json& object,
                                                     const char* key) {
    if (!object.is_object()) return std::nullopt;
    const auto found = object.find(key);
    if (found == object.end() || !found->is_number_integer()) return std::nullopt;
    try {
        return found->get<std::int64_t>();
    } catch (const nlohmann::json::exception&) {
        return std::nullopt;
    }
}

std::uint64_t jsonUnsignedField(const nlohmann::json& object, const char* key,
                                std::uint64_t fallback) {
    if (!object.is_object()) return fallback;
    const auto found = object.find(key);
    if (found == object.end() || !found->is_number_unsigned()) return fallback;
    try {
        return found->get<std::uint64_t>();
    } catch (const nlohmann::json::exception&) {
        return fallback;
    }
}

std::vector<std::string> jsonStringArrayField(const nlohmann::json& object, const char* key) {
    std::vector<std::string> values;
    if (!object.is_object()) return values;
    const auto found = object.find(key);
    if (found == object.end() || !found->is_array()) return values;
    for (const auto& entry : *found) {
        if (entry.is_string()) values.push_back(entry.get<std::string>());
    }
    return values;
}

std::span<const std::uint8_t> asBytes(std::string_view text) {
    return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
}

std::expected<void, AtomicWriteError> writeFileAtomic(const fs::path& path,
                                                      std::span<const std::uint8_t> bytes,
                                                      std::uint64_t maxBytes, bool createParents) {
    std::expected<void, platform::PlatformError> written =
        maxBytes == 0 ? platform::writeFileAtomic(path, bytes, createParents)
                      : platform::writeFileAtomicBounded(path, bytes, maxBytes, createParents);
    if (written.has_value()) return {};
    const auto& error = written.error();
    AtomicWriteError failure;
    failure.tooLarge = error.code == "too-large";
    failure.code = error.code;
    failure.message = error.message;
    failure.nativeError = error.nativeError;
    failure.size = error.size;
    failure.limit = error.limit == 0 ? maxBytes : error.limit;
    return std::unexpected(std::move(failure));
}

}  // namespace voyabon::core

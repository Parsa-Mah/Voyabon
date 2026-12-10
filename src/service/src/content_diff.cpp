// voyabon-service - bounded deterministic text/JSON diffs (Phase 6).
#include "content_diff.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace voyabon::service::detail {
namespace {

constexpr std::size_t kMaxDiffCells = 1'000'000;
constexpr std::size_t kMaxDiffLines = 10'000;
constexpr std::size_t kMaxJsonDiffEntries = 500;

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t newline = text.find('\n', start);
        if (newline == std::string::npos) {
            lines.push_back(text.substr(start));
            break;
        }
        lines.push_back(text.substr(start, newline - start));
        start = newline + 1;
    }
    return lines;
}

std::vector<nlohmann::json> diffLines(const std::vector<std::string>& before,
                                      const std::vector<std::string>& after, bool& truncated) {
    std::vector<nlohmann::json> changes;
    std::size_t prefix = 0;
    while (prefix < before.size() && prefix < after.size() && before[prefix] == after[prefix]) {
        ++prefix;
    }
    std::size_t suffix = 0;
    while (suffix < before.size() - prefix && suffix < after.size() - prefix &&
           before[before.size() - 1 - suffix] == after[after.size() - 1 - suffix]) {
        ++suffix;
    }
    const std::size_t beforeCount = before.size() - prefix - suffix;
    const std::size_t afterCount = after.size() - prefix - suffix;
    if (beforeCount == 0 && afterCount == 0) return changes;

    const auto append = [&](std::string_view op, const std::string& text) {
        if (changes.size() >= kMaxDiffLines) {
            truncated = true;
            return false;
        }
        changes.push_back(nlohmann::json{{"op", op}, {"text", text}});
        return true;
    };
    if (beforeCount == 0) {
        for (std::size_t index = 0; index < afterCount; ++index) {
            if (!append("add", after[prefix + index])) break;
        }
        return changes;
    }
    if (afterCount == 0) {
        for (std::size_t index = 0; index < beforeCount; ++index) {
            if (!append("remove", before[prefix + index])) break;
        }
        return changes;
    }
    if (beforeCount > kMaxDiffLines || afterCount > kMaxDiffLines ||
        beforeCount * afterCount > kMaxDiffCells) {
        for (std::size_t index = 0; index < beforeCount; ++index) {
            if (!append("remove", before[prefix + index])) return changes;
        }
        for (std::size_t index = 0; index < afterCount; ++index) {
            if (!append("add", after[prefix + index])) return changes;
        }
        return changes;
    }

    const std::size_t columns = afterCount + 1;
    std::vector<std::uint32_t> table((beforeCount + 1) * columns, 0);
    for (std::size_t i = beforeCount; i-- > 0;) {
        for (std::size_t j = afterCount; j-- > 0;) {
            if (before[prefix + i] == after[prefix + j]) {
                table[i * columns + j] = table[(i + 1) * columns + j + 1] + 1;
            } else {
                table[i * columns + j] =
                    std::max(table[(i + 1) * columns + j], table[i * columns + j + 1]);
            }
        }
    }
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < beforeCount && j < afterCount) {
        if (before[prefix + i] == after[prefix + j]) {
            ++i;
            ++j;
        } else if (table[(i + 1) * columns + j] >= table[i * columns + j + 1]) {
            if (!append("remove", before[prefix + i])) return changes;
            ++i;
        } else {
            if (!append("add", after[prefix + j])) return changes;
            ++j;
        }
    }
    while (i < beforeCount) {
        if (!append("remove", before[prefix + i])) return changes;
        ++i;
    }
    while (j < afterCount) {
        if (!append("add", after[prefix + j])) return changes;
        ++j;
    }
    return changes;
}

std::string jsonPointerToken(const std::string& key) {
    std::string token;
    token.reserve(key.size());
    for (const char character : key) {
        if (character == '~') {
            token += "~0";
        } else if (character == '/') {
            token += "~1";
        } else {
            token.push_back(character);
        }
    }
    return token;
}

std::string childPointer(const std::string& parent, const std::string& token) {
    return parent + "/" + token;
}

std::string jsonTypeName(const nlohmann::json& value) {
    return std::string(value.type_name());
}

void appendJsonChanges(const nlohmann::json& before, const nlohmann::json& after,
                       const std::string& path, std::vector<nlohmann::json>& changes,
                       bool& truncated) {
    if (changes.size() >= kMaxJsonDiffEntries) {
        truncated = true;
        return;
    }
    if (before == after) return;
    if (before.is_object() && after.is_object()) {
        for (auto it = before.begin(); it != before.end(); ++it) {
            const std::string child = childPointer(path, jsonPointerToken(it.key()));
            const auto found = after.find(it.key());
            if (found == after.end()) {
                if (changes.size() >= kMaxJsonDiffEntries) {
                    truncated = true;
                    return;
                }
                changes.push_back(
                    nlohmann::json{{"op", "remove"}, {"path", child}, {"before", it.value()}});
            } else {
                appendJsonChanges(it.value(), *found, child, changes, truncated);
                if (truncated) return;
            }
        }
        for (auto it = after.begin(); it != after.end(); ++it) {
            if (before.contains(it.key())) continue;
            if (changes.size() >= kMaxJsonDiffEntries) {
                truncated = true;
                return;
            }
            changes.push_back(nlohmann::json{
                {"op", "add"}, {"path", childPointer(path, jsonPointerToken(it.key()))},
                {"after", it.value()}});
        }
        return;
    }
    if (before.is_array() && after.is_array()) {
        const std::size_t common = std::min(before.size(), after.size());
        for (std::size_t index = 0; index < common; ++index) {
            appendJsonChanges(before[index], after[index],
                              childPointer(path, std::to_string(index)), changes, truncated);
            if (truncated) return;
        }
        for (std::size_t index = common; index < before.size(); ++index) {
            if (changes.size() >= kMaxJsonDiffEntries) {
                truncated = true;
                return;
            }
            changes.push_back(nlohmann::json{
                {"op", "remove"}, {"path", childPointer(path, std::to_string(index))},
                {"before", before[index]}});
        }
        for (std::size_t index = common; index < after.size(); ++index) {
            if (changes.size() >= kMaxJsonDiffEntries) {
                truncated = true;
                return;
            }
            changes.push_back(nlohmann::json{
                {"op", "add"}, {"path", childPointer(path, std::to_string(index))},
                {"after", after[index]}});
        }
        return;
    }
    nlohmann::json change{{"op", "replace"}, {"path", path}};
    if (before.is_primitive() && after.is_primitive()) {
        change["before"] = before;
        change["after"] = after;
    } else {
        change["before_type"] = jsonTypeName(before);
        change["after_type"] = jsonTypeName(after);
    }
    changes.push_back(std::move(change));
}

}  // namespace

bool isTextualBytes(std::span<const std::uint8_t> bytes) {
    std::size_t index = 0;
    while (index < bytes.size()) {
        const std::uint8_t lead = bytes[index];
        std::size_t extra = 0;
        std::uint32_t codePoint = 0;
        if (lead < 0x80) {
            if (lead == 0x00) return false;
            ++index;
            continue;
        }
        if ((lead & 0xe0) == 0xc0) {
            extra = 1;
            codePoint = lead & 0x1f;
        } else if ((lead & 0xf0) == 0xe0) {
            extra = 2;
            codePoint = lead & 0x0f;
        } else if ((lead & 0xf8) == 0xf0) {
            extra = 3;
            codePoint = lead & 0x07;
        } else {
            return false;
        }
        if (index + extra >= bytes.size()) return false;
        for (std::size_t offset = 1; offset <= extra; ++offset) {
            const std::uint8_t next = bytes[index + offset];
            if ((next & 0xc0) != 0x80) return false;
            codePoint = (codePoint << 6) | (next & 0x3f);
        }
        if ((extra == 1 && codePoint < 0x80) || (extra == 2 && codePoint < 0x800) ||
            (extra == 3 && codePoint < 0x10000) || codePoint > 0x10ffff ||
            (codePoint >= 0xd800 && codePoint <= 0xdfff)) {
            return false;
        }
        index += extra + 1;
    }
    return true;
}

std::optional<nlohmann::json> tryParseJson(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return std::nullopt;
    if (text[first] != '{' && text[first] != '[') return std::nullopt;
    try {
        return nlohmann::json::parse(text);
    } catch (const nlohmann::json::exception&) {
        return std::nullopt;
    }
}

ContentDiff diffContent(std::span<const std::uint8_t> before,
                        std::span<const std::uint8_t> after) {
    ContentDiff result;
    if (before.size() == after.size() &&
        std::equal(before.begin(), before.end(), after.begin())) {
        result.textual = isTextualBytes(before);
        return result;
    }
    result.textual = isTextualBytes(before) && isTextualBytes(after);
    if (!result.textual) return result;

    const std::string beforeText(reinterpret_cast<const char*>(before.data()), before.size());
    const std::string afterText(reinterpret_cast<const char*>(after.data()), after.size());
    result.lines = diffLines(splitLines(beforeText), splitLines(afterText), result.truncated);

    const auto beforeJson = tryParseJson(beforeText);
    const auto afterJson = tryParseJson(afterText);
    if (beforeJson.has_value() && afterJson.has_value()) {
        result.json = true;
        appendJsonChanges(*beforeJson, *afterJson, "", result.jsonChanges,
                          result.jsonTruncated);
    }
    return result;
}

}  // namespace voyabon::service::detail

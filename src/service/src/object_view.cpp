// voyabon-service - deterministic code-like object views (Phase 6).
#include "object_view.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <regex>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "voyabon/api.hpp"

namespace voyabon::service::detail {
namespace {

constexpr std::size_t kMaxDiagnostics = 100;

std::string hexBytes(std::span<const std::uint8_t> bytes) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string text = "0x";
    text.reserve(2 + bytes.size() * 2);
    for (const std::uint8_t byte : bytes) {
        text.push_back(kHex[byte >> 4]);
        text.push_back(kHex[byte & 0x0f]);
    }
    return text;
}

bool isValidUtf8(std::span<const std::uint8_t> bytes) {
    std::size_t index = 0;
    while (index < bytes.size()) {
        const std::uint8_t lead = bytes[index];
        std::size_t extra = 0;
        std::uint32_t codePoint = 0;
        if (lead < 0x80) {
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

std::pair<std::size_t, std::size_t> lineColumnAt(const std::string& text,
                                                 std::size_t offset) {
    offset = std::min(offset, text.size());
    std::size_t line = 1;
    std::size_t column = 1;
    for (std::size_t index = 0; index < offset; ++index) {
        if (text[index] == '\n') {
            ++line;
            column = 1;
        } else {
            ++column;
        }
    }
    return {line, column};
}

std::string jsonPointerUnescape(std::string_view token) {
    std::string result;
    result.reserve(token.size());
    for (std::size_t index = 0; index < token.size(); ++index) {
        if (token[index] == '~' && index + 1 < token.size()) {
            if (token[index + 1] == '0') {
                result.push_back('~');
                ++index;
                continue;
            }
            if (token[index + 1] == '1') {
                result.push_back('/');
                ++index;
                continue;
            }
        }
        result.push_back(token[index]);
    }
    return result;
}

std::size_t locationForPointer(const std::string& text, const std::string& pointer) {
    std::vector<std::string> tokens;
    std::size_t start = 0;
    while (start < pointer.size()) {
        const std::size_t slash = pointer.find('/', start + 1);
        const std::size_t end = slash == std::string::npos ? pointer.size() : slash;
        if (end > start + 1) tokens.push_back(jsonPointerUnescape(
            std::string_view(pointer).substr(start + 1, end - start - 1)));
        start = end;
    }
    for (auto it = tokens.rbegin(); it != tokens.rend(); ++it) {
        if (it->empty() || std::all_of(it->begin(), it->end(), [](char character) {
                return character >= '0' && character <= '9';
            })) {
            continue;
        }
        const std::string needle = "\"" + *it + "\"";
        const std::size_t found = text.find(needle);
        if (found != std::string::npos) return found;
    }
    return 0;
}

nlohmann::json diagnostic(const std::string& text, const std::string& code,
                          const std::string& pointer, std::string message) {
    const auto [line, column] = lineColumnAt(text, locationForPointer(text, pointer));
    return nlohmann::json{{"code", code},
                          {"column", column},
                          {"line", line},
                          {"message", std::move(message)},
                          {"path", pointer}};
}

const nlohmann::json* resolveRef(const nlohmann::json& root, const std::string& ref) {
    if (ref.empty() || ref.front() != '#') return nullptr;
    if (ref == "#") return &root;
    if (ref.size() < 3 || ref[1] != '/') return nullptr;
    const nlohmann::json* current = &root;
    std::size_t start = 1;
    while (start < ref.size()) {
        const std::size_t slash = ref.find('/', start + 1);
        const std::size_t end = slash == std::string::npos ? ref.size() : slash;
        const std::string token =
            jsonPointerUnescape(std::string_view(ref).substr(start + 1, end - start - 1));
        if (!current->is_object()) return nullptr;
        const auto found = current->find(token);
        if (found == current->end()) return nullptr;
        current = &*found;
        start = end;
    }
    return current;
}

std::string typeName(const nlohmann::json& value) {
    if (value.is_null()) return "null";
    if (value.is_boolean()) return "boolean";
    if (value.is_string()) return "string";
    if (value.is_number_integer() || value.is_number_unsigned()) return "integer";
    if (value.is_number_float()) return "number";
    if (value.is_array()) return "array";
    if (value.is_object()) return "object";
    return "unknown";
}

bool matchesType(const nlohmann::json& value, const std::string& type) {
    if (type == "object") return value.is_object();
    if (type == "array") return value.is_array();
    if (type == "string") return value.is_string();
    if (type == "integer") return value.is_number_integer() || value.is_number_unsigned();
    if (type == "number") return value.is_number();
    if (type == "boolean") return value.is_boolean();
    if (type == "null") return value.is_null();
    return true;
}

void appendDiagnostic(const std::string& text, std::vector<nlohmann::json>& diagnostics,
                      const std::string& code, const std::string& pointer,
                      std::string message) {
    if (diagnostics.size() >= kMaxDiagnostics) return;
    diagnostics.push_back(diagnostic(text, code, pointer, std::move(message)));
}

void validateNode(const nlohmann::json& value, const nlohmann::json& schema,
                  const nlohmann::json& root, const std::string& pointer,
                  const std::string& text, std::vector<nlohmann::json>& diagnostics,
                  std::size_t depth) {
    if (diagnostics.size() >= kMaxDiagnostics || depth > 64 || !schema.is_object()) return;

    if (const auto refIt = schema.find("$ref"); refIt != schema.end() && refIt->is_string()) {
        const nlohmann::json* target = resolveRef(root, refIt->get<std::string>());
        if (target != nullptr) {
            validateNode(value, *target, root, pointer, text, diagnostics, depth + 1);
        }
        return;
    }

    if (const auto typeIt = schema.find("type"); typeIt != schema.end()) {
        bool matched = false;
        if (typeIt->is_string()) {
            matched = matchesType(value, typeIt->get<std::string>());
        } else if (typeIt->is_array()) {
            for (const auto& entry : *typeIt) {
                if (entry.is_string() && matchesType(value, entry.get<std::string>())) {
                    matched = true;
                    break;
                }
            }
        } else {
            matched = true;
        }
        if (!matched) {
            appendDiagnostic(text, diagnostics, "schema-type", pointer,
                             "expected " + typeIt->dump() + ", got " + typeName(value));
            return;
        }
    }

    if (const auto enumIt = schema.find("enum"); enumIt != schema.end() && enumIt->is_array()) {
        bool found = false;
        for (const auto& entry : *enumIt) {
            if (entry == value) {
                found = true;
                break;
            }
        }
        if (!found) {
            appendDiagnostic(text, diagnostics, "schema-enum", pointer,
                             "value is not one of " + enumIt->dump());
        }
    }
    if (const auto constIt = schema.find("const"); constIt != schema.end() && *constIt != value) {
        appendDiagnostic(text, diagnostics, "schema-const", pointer,
                         "value does not equal the required constant");
    }

    if (value.is_number()) {
        if (const auto minimum = schema.find("minimum");
            minimum != schema.end() && minimum->is_number() && value < *minimum) {
            appendDiagnostic(text, diagnostics, "schema-minimum", pointer,
                             "value is below the minimum " + minimum->dump());
        }
        if (const auto maximum = schema.find("maximum");
            maximum != schema.end() && maximum->is_number() && value > *maximum) {
            appendDiagnostic(text, diagnostics, "schema-maximum", pointer,
                             "value is above the maximum " + maximum->dump());
        }
    }

    if (value.is_string()) {
        const std::string& stringValue = value.get_ref<const std::string&>();
        if (const auto minLength = schema.find("minLength");
            minLength != schema.end() && minLength->is_number_unsigned() &&
            stringValue.size() < minLength->get<std::size_t>()) {
            appendDiagnostic(text, diagnostics, "schema-min-length", pointer,
                             "string is shorter than " + minLength->dump() + " characters");
        }
        if (const auto maxLength = schema.find("maxLength");
            maxLength != schema.end() && maxLength->is_number_unsigned() &&
            stringValue.size() > maxLength->get<std::size_t>()) {
            appendDiagnostic(text, diagnostics, "schema-max-length", pointer,
                             "string is longer than " + maxLength->dump() + " characters");
        }
        if (const auto pattern = schema.find("pattern");
            pattern != schema.end() && pattern->is_string()) {
            try {
                const std::regex expression(pattern->get<std::string>());
                if (!std::regex_search(stringValue, expression)) {
                    appendDiagnostic(text, diagnostics, "schema-pattern", pointer,
                                     "string does not match pattern " + pattern->dump());
                }
            } catch (const std::regex_error&) {
                appendDiagnostic(text, diagnostics, "schema-invalid", pointer,
                                 "schema pattern is not a valid regular expression");
            }
        }
    }

    if (value.is_array()) {
        if (const auto minItems = schema.find("minItems");
            minItems != schema.end() && minItems->is_number_unsigned() &&
            value.size() < minItems->get<std::size_t>()) {
            appendDiagnostic(text, diagnostics, "schema-min-items", pointer,
                             "array has fewer than " + minItems->dump() + " items");
        }
        if (const auto maxItems = schema.find("maxItems");
            maxItems != schema.end() && maxItems->is_number_unsigned() &&
            value.size() > maxItems->get<std::size_t>()) {
            appendDiagnostic(text, diagnostics, "schema-max-items", pointer,
                             "array has more than " + maxItems->dump() + " items");
        }
        if (const auto items = schema.find("items");
            items != schema.end() && items->is_object()) {
            for (std::size_t index = 0; index < value.size(); ++index) {
                validateNode(value[index], *items, root,
                             pointer + "/" + std::to_string(index), text, diagnostics,
                             depth + 1);
            }
        }
    }

    if (value.is_object()) {
        if (const auto required = schema.find("required");
            required != schema.end() && required->is_array()) {
            for (const auto& name : *required) {
                if (!name.is_string()) continue;
                const std::string& key = name.get_ref<const std::string&>();
                if (!value.contains(key)) {
                    appendDiagnostic(text, diagnostics, "schema-required", pointer,
                                     "missing required property '" + key + "'");
                }
            }
        }
        const auto properties = schema.find("properties");
        if (properties != schema.end() && properties->is_object()) {
            for (auto it = properties->begin(); it != properties->end(); ++it) {
                const auto found = value.find(it.key());
                if (found == value.end()) continue;
                validateNode(*found, it.value(), root, pointer + "/" + it.key(), text,
                             diagnostics, depth + 1);
            }
        }
        if (const auto additional = schema.find("additionalProperties");
            additional != schema.end() && additional->is_boolean() &&
            !additional->get<bool>() && properties != schema.end() &&
            properties->is_object()) {
            for (auto it = value.begin(); it != value.end(); ++it) {
                if (!properties->contains(it.key())) {
                    appendDiagnostic(text, diagnostics, "schema-additional-property",
                                     pointer + "/" + it.key(),
                                     "property '" + it.key() + "' is not allowed");
                }
            }
        }
    }
}

}  // namespace

std::string schemaKindForPath(const std::string& path) {
    const auto hasPrefix = [&](std::string_view prefix) {
        return path.size() > prefix.size() && path.rfind(prefix, 0) == 0;
    };
    const auto hasSuffix = [&](std::string_view suffix) {
        return path.size() >= suffix.size() &&
               path.compare(path.size() - suffix.size(), suffix.size(), suffix) == 0;
    };
    if (path == "project.json") return "project";
    if (path == "match_config.json") return "match_config";
    if (path == "duel.json") return "duel";
    if (hasPrefix("cards/") && hasSuffix(".json")) return "card";
    if (hasPrefix("decks/") && hasSuffix(".json")) return "deck";
    if (hasPrefix("templates/") && hasSuffix(".json")) return "template";
    if (hasPrefix("assets/") && hasSuffix(".meta.json")) return "asset";
    return {};
}

nlohmann::json ObjectView::toJSON() const {
    nlohmann::json result{{"bytes", bytes},
                          {"canonical", canonical.empty() ? nlohmann::json(nullptr)
                                                         : nlohmann::json(canonical)},
                          {"diagnostics", diagnostics},
                          {"etag", etag},
                          {"json", json},
                          {"path", path},
                          {"schema", schema},
                          {"schema_kind", schemaKind.empty() ? nlohmann::json(nullptr)
                                                             : nlohmann::json(schemaKind)},
                          {"text", text.empty() ? nlohmann::json(nullptr)
                                                : nlohmann::json(text)},
                          {"textual", textual},
                          {"value", value}};
    if (!contentHex.empty()) result["content_hex"] = contentHex;
    return result;
}

std::expected<ObjectView, ServiceError>
buildObjectView(std::string path, std::string etag, std::span<const std::uint8_t> content) {
    ObjectView view;
    view.path = std::move(path);
    view.etag = std::move(etag);
    view.bytes = content.size();
    view.textual = isValidUtf8(content);

    const std::string text(reinterpret_cast<const char*>(content.data()), content.size());
    try {
        nlohmann::json parsed = nlohmann::json::parse(text);
        view.json = true;
        view.textual = true;
        view.value = parsed;
        view.text = parsed.dump(2) + "\n";
        view.canonical = parsed.dump();
        view.schemaKind = schemaKindForPath(view.path);
        if (!view.schemaKind.empty()) {
            auto schema = api::Client(".").schema(view.schemaKind);
            if (schema.has_value()) {
                view.schema = *schema;
                validateNode(parsed, *schema, *schema, "", view.text, view.diagnostics, 0);
            }
        }
        return view;
    } catch (const nlohmann::json::parse_error& error) {
        const std::size_t offset =
            error.byte == 0 ? 0 : std::min<std::size_t>(error.byte - 1, text.size());
        const auto [line, column] = lineColumnAt(text, offset);
        view.diagnostics.push_back(nlohmann::json{{"code", "invalid-json"},
                                                  {"column", column},
                                                  {"line", line},
                                                  {"message", error.what()},
                                                  {"path", ""}});
    } catch (const nlohmann::json::exception& error) {
        view.diagnostics.push_back(nlohmann::json{{"code", "invalid-json"},
                                                  {"column", 1},
                                                  {"line", 1},
                                                  {"message", error.what()},
                                                  {"path", ""}});
    }

    if (view.textual) {
        view.text = text;
    } else {
        view.contentHex = hexBytes(content);
    }
    return view;
}

}  // namespace voyabon::service::detail

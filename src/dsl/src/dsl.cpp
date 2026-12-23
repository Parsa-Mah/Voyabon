// voyabon-dsl - minimal declarative card DSL implementation (M6b).
#include "voyabon/dsl.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <system_error>
#include <utility>

#include "voyabon/platform.hpp"

namespace voyabon::dsl {

namespace {

namespace fs = std::filesystem;

constexpr std::uint64_t kMaxDslSourceBytes = 4ull << 20;
constexpr std::uint64_t kMaxCompiledCardBytes = 4ull << 20;

/// Length of the well-formed UTF-8 sequence starting at `i`, or 0 when the
/// bytes there are invalid (bad lead byte, bad continuation, overlong form,
/// UTF-16 surrogate, or out-of-range code point).
std::size_t utf8SequenceLength(const std::string& text, std::size_t i) {
    const auto lead = static_cast<unsigned char>(text[i]);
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
    if (i + continuation >= text.size()) return 0;

    for (std::size_t j = 1; j <= continuation; ++j) {
        const auto byte = static_cast<unsigned char>(text[i + j]);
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

bool isValidUtf8(const std::string& text) {
    for (std::size_t i = 0; i < text.size();) {
        const auto length = utf8SequenceLength(text, i);
        if (length == 0) return false;
        i += length;
    }
    return true;
}

/// Replace invalid bytes with U+FFFD so an error record is always dumpable.
/// The DSL rejects invalid source text up front; this also covers arbitrary
/// filesystem paths and any future free-form context.
std::string sanitizeUtf8(const std::string& text) {
    std::string result;
    result.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const auto length = utf8SequenceLength(text, i);
        if (length == 0) {
            result += "\xEF\xBF\xBD";
            ++i;
        } else {
            result.append(text, i, length);
            i += length;
        }
    }
    return result;
}

void addError(std::vector<core::ErrorRecord>& errors, const std::string& code,
              const std::string& message, const fs::path& file, std::size_t line = 0,
              const std::string& directive = "") {
    nlohmann::json context{{"file", sanitizeUtf8(file.string())}};
    if (line > 0) context["line"] = line;
    if (!directive.empty()) context["directive"] = sanitizeUtf8(directive);
    errors.emplace_back(core::ErrorRecord(code, sanitizeUtf8(message), std::move(context)));
}

/// Card ids double as JSON filenames, so keep them to a safe alphabet (same
/// rule as the MCP create_card tool): lowercase letters, digits, '-', '_', '.'
bool isSafeCardId(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    if (id == "." || id == "..") return false;
    for (const char c : id) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
              c == '.')) {
            return false;
        }
    }
    return true;
}

/// Parse a whole token as a base-10 integer. No leading '+', whitespace or
/// trailing characters are accepted.
bool parseInteger(const std::string& token, std::int64_t& value) {
    if (token.empty()) return false;
    const char* begin = token.data();
    const char* end = begin + token.size();
    auto [ptr, error] = std::from_chars(begin, end, value);
    return error == std::errc() && ptr == end;
}

/// Parse a signed integer token, also accepting an explicit leading '+'.
bool parseSignedInteger(const std::string& token, std::int64_t& value) {
    if (!token.empty() && token.front() == '+') {
        return token.size() > 1 && parseInteger(token.substr(1), value);
    }
    return parseInteger(token, value);
}

std::string trim(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::vector<std::string> tokenize(const std::string& line) {
    std::vector<std::string> tokens;
    std::istringstream stream(line);
    std::string token;
    while (stream >> token)
        tokens.push_back(token);
    return tokens;
}

std::string joinFrom(const std::vector<std::string>& tokens, std::size_t first) {
    std::string result;
    for (std::size_t i = first; i < tokens.size(); ++i) {
        if (!result.empty()) result.push_back(' ');
        result += tokens[i];
    }
    return result;
}

/// Parsed result of one immediate-effect token sequence (used by the `effect`
/// directive and by `condition` nested effects).
struct ImmediateTokens {
    bool ok = false;
    std::string code;
    std::string message;
    std::string type;
    nlohmann::json payload = nlohmann::json::object();
};

/// Parse `<type> ...` tokens starting at `start`. Shared by `effect` and
/// `condition <check> [value] <type> ...` so both accept the exact same
/// immediate-effect grammar and canonical default-target omission.
ImmediateTokens parseImmediateEffectTokens(const std::vector<std::string>& tokens,
                                           std::size_t start) {
    ImmediateTokens out;
    const auto fail = [&](const std::string& code, const std::string& message) {
        out.ok = false;
        out.code = code;
        out.message = message;
        return out;
    };
    if (tokens.size() < start + 2) {
        return fail("invalid-syntax",
                    "expected '<type> ...' (damage/heal/draw/destroy/exile/discard)");
    }
    const std::string& effectType = tokens[start];
    const std::size_t count = tokens.size() - start;
    auto at = [&](std::size_t offset) -> const std::string& { return tokens[start + offset]; };
    if (effectType == "destroy" || effectType == "exile") {
        if (count != 2) {
            return fail("invalid-syntax",
                        "expected '" + effectType + " <self_entity|enemy_entity>'");
        }
        const std::string& target = at(1);
        if (target != "self_entity" && target != "enemy_entity") {
            return fail("invalid-target",
                        effectType + " target must be 'self_entity' or 'enemy_entity'");
        }
        nlohmann::json payload = nlohmann::json::object();
        if (target != "enemy_entity") payload["target"] = target;
        out.ok = true;
        out.type = effectType;
        out.payload = std::move(payload);
        return out;
    }
    if (effectType == "discard") {
        if (count != 2 && !(count == 4 && at(2) == "to")) {
            return fail("invalid-syntax", "expected 'discard <amount> [to <self|enemy>]'");
        }
        std::int64_t amount = 0;
        const auto maxAmount =
            static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max());
        if (!parseInteger(at(1), amount) || amount < 1 || amount > maxAmount) {
            return fail("invalid-argument",
                        "discard amount must be an integer in [1, " +
                            std::to_string(maxAmount) + "]");
        }
        std::string target = "enemy";
        if (count == 4) {
            target = at(3);
            if (target != "self" && target != "enemy") {
                return fail("invalid-target", "discard target must be 'self' or 'enemy'");
            }
        }
        nlohmann::json payload{{"amount", amount}};
        if (target != "enemy") payload["target"] = target;
        out.ok = true;
        out.type = "discard";
        out.payload = std::move(payload);
        return out;
    }
    if (effectType != "damage" && effectType != "heal" && effectType != "draw") {
        return fail("unsupported-effect",
                    "supported effects are 'damage', 'heal', 'draw', 'destroy', 'exile' and "
                    "'discard'");
    }
    std::string target;
    if (effectType == "draw") {
        if (count == 2) {
            target = "self";
        } else if (count == 4 && at(2) == "to") {
            target = at(3);
        } else {
            return fail("invalid-syntax", "expected 'draw <amount> [to <self|enemy>]'");
        }
        if (target != "self" && target != "enemy") {
            return fail("invalid-target", "effect target must be 'self' or 'enemy'");
        }
    } else {
        if (count != 4 || at(2) != "to") {
            return fail("invalid-syntax",
                        "expected '" + effectType +
                            " <amount> to <self|enemy|self_entity|enemy_entity>'");
        }
        target = at(3);
        if (target != "self" && target != "enemy" && target != "self_entity" &&
            target != "enemy_entity") {
            return fail("invalid-target",
                        "effect target must be 'self', 'enemy', 'self_entity', or "
                        "'enemy_entity'");
        }
    }
    std::int64_t amount = 0;
    const auto maxAmount = static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max());
    if (!parseInteger(at(1), amount) || amount < 1 || amount > maxAmount) {
        return fail("invalid-argument",
                    effectType + " amount must be an integer in [1, " +
                        std::to_string(maxAmount) + "]");
    }
    // Omit the default target so pre-Phase-2 damage cards keep their canonical
    // bytes ({ "amount": N }) and semantics.
    const std::string defaultTarget = effectType == "damage" ? "enemy" : "self";
    nlohmann::json payload{{"amount", amount}};
    if (target != defaultTarget) payload["target"] = target;
    out.ok = true;
    out.type = effectType;
    out.payload = std::move(payload);
    return out;
}

/// Stable key for path matching: canonical when it exists, otherwise an
/// absolute lexically-normalized path.
fs::path normalizePath(const fs::path& path) {
    std::error_code error;
    auto canonical = fs::weakly_canonical(path, error);
    if (!error) return canonical;
    auto absolute = fs::absolute(path, error);
    return error ? path.lexically_normal() : absolute.lexically_normal();
}

}  // namespace

nlohmann::json CardCompileResult::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["valid"] = valid;
    json["card"] = card.has_value() ? card->toJSON() : nlohmann::json(nullptr);
    json["errors"] = nlohmann::json::array();
    for (const auto& error : errors)
        json["errors"].push_back(error.toJSON());
    return json;
}

CardCompileResult compileCardSource(const std::string& source,
                                    const std::filesystem::path& sourcePath) {
    CardCompileResult result;

    if (!isValidUtf8(source)) {
        addError(result.errors, "invalid-utf8", "card source must be valid UTF-8", sourcePath);
        return result;
    }

    bool cardDirectiveSeen = false;
    bool sawName = false;
    bool costDirectiveSeen = false;
    bool timingDirectiveSeen = false;
    bool kindDirectiveSeen = false;
    bool healthDirectiveSeen = false;
    std::string cardId;
    std::string cardName;
    std::int32_t cost = 0;
    std::string timing = "sorcery";
    std::string kind = "spell";
    std::int32_t health = 0;
    bool altCostSeen = false;
    nlohmann::json alternativeCost = nlohmann::json::object();
    std::vector<core::EffectRecord> effects;

    std::istringstream stream(source);
    std::string rawLine;
    std::size_t lineNumber = 0;
    while (std::getline(stream, rawLine)) {
        ++lineNumber;

        // Strip comments; a '#' anywhere starts a comment to end of line.
        const auto comment = rawLine.find('#');
        if (comment != std::string::npos) rawLine.erase(comment);
        const std::string line = trim(rawLine);
        if (line.empty()) continue;

        const auto tokens = tokenize(line);
        if (tokens.empty()) continue;
        const std::string& directive = tokens.front();

        if (directive == "card") {
            if (cardDirectiveSeen) {
                addError(result.errors, "duplicate-directive", "'card' may appear only once",
                         sourcePath, lineNumber, "card");
                continue;
            }
            cardDirectiveSeen = true;
            if (tokens.size() != 2) {
                addError(result.errors, "invalid-syntax", "expected 'card <id>'", sourcePath,
                         lineNumber, "card");
                continue;
            }
            if (!isSafeCardId(tokens[1])) {
                addError(result.errors, "invalid-card-id",
                         "'" + tokens[1] +
                             "' is not a safe card id (lowercase letters, digits, '-', '_', "
                             "'.'; max 64 chars)",
                         sourcePath, lineNumber, "card");
                continue;
            }
            cardId = tokens[1];
        } else if (directive == "name") {
            if (tokens.size() < 2) {
                addError(result.errors, "invalid-syntax", "expected 'name <display name>'",
                         sourcePath, lineNumber, "name");
                continue;
            }
            if (sawName) {
                addError(result.errors, "duplicate-directive", "'name' may appear only once",
                         sourcePath, lineNumber, "name");
                continue;
            }
            cardName = joinFrom(tokens, 1);
            sawName = true;
        } else if (directive == "cost") {
            if (costDirectiveSeen) {
                addError(result.errors, "duplicate-directive", "'cost' may appear only once",
                         sourcePath, lineNumber, "cost");
                continue;
            }
            costDirectiveSeen = true;
            if (tokens.size() != 2) {
                addError(result.errors, "invalid-syntax", "expected 'cost <integer>'", sourcePath,
                         lineNumber, "cost");
                continue;
            }
            std::int64_t parsed = 0;
            const auto maxCost =
                static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max());
            if (!parseInteger(tokens[1], parsed) || parsed < 0 || parsed > maxCost) {
                addError(result.errors, "invalid-argument",
                         "cost must be an integer in [0, " + std::to_string(maxCost) + "]",
                         sourcePath, lineNumber, "cost");
                continue;
            }
            cost = static_cast<std::int32_t>(parsed);
        } else if (directive == "timing") {
            if (timingDirectiveSeen) {
                addError(result.errors, "duplicate-directive", "'timing' may appear only once",
                         sourcePath, lineNumber, "timing");
                continue;
            }
            timingDirectiveSeen = true;
            if (tokens.size() != 2) {
                addError(result.errors, "invalid-syntax", "expected 'timing sorcery|instant'",
                         sourcePath, lineNumber, "timing");
                continue;
            }
            if (tokens[1] != "sorcery" && tokens[1] != "instant") {
                addError(result.errors, "invalid-argument",
                         "timing must be 'sorcery' or 'instant'", sourcePath, lineNumber,
                         "timing");
                continue;
            }
            timing = tokens[1];
        } else if (directive == "kind") {
            if (kindDirectiveSeen) {
                addError(result.errors, "duplicate-directive", "'kind' may appear only once",
                         sourcePath, lineNumber, "kind");
                continue;
            }
            kindDirectiveSeen = true;
            if (tokens.size() != 2) {
                addError(result.errors, "invalid-syntax", "expected 'kind spell|entity'",
                         sourcePath, lineNumber, "kind");
                continue;
            }
            if (tokens[1] != "spell" && tokens[1] != "entity") {
                addError(result.errors, "invalid-argument", "kind must be 'spell' or 'entity'",
                         sourcePath, lineNumber, "kind");
                continue;
            }
            kind = tokens[1];
        } else if (directive == "health") {
            if (healthDirectiveSeen) {
                addError(result.errors, "duplicate-directive", "'health' may appear only once",
                         sourcePath, lineNumber, "health");
                continue;
            }
            healthDirectiveSeen = true;
            if (tokens.size() != 2) {
                addError(result.errors, "invalid-syntax", "expected 'health <integer>'",
                         sourcePath, lineNumber, "health");
                continue;
            }
            std::int64_t parsed = 0;
            const auto maxHealth =
                static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max());
            if (!parseInteger(tokens[1], parsed) || parsed < 1 || parsed > maxHealth) {
                addError(result.errors, "invalid-argument",
                         "health must be an integer in [1, " + std::to_string(maxHealth) + "]",
                         sourcePath, lineNumber, "health");
                continue;
            }
            health = static_cast<std::int32_t>(parsed);
        } else if (directive == "effect") {
            // Effect grammar (EV-40; P12.3 adds entity targeting and zones):
            //   effect damage  <n> to self|enemy|self_entity|enemy_entity
            //   effect heal    <n> to self|enemy|self_entity|enemy_entity
            //   effect draw    <n> [to self|enemy]
            //   effect destroy self_entity|enemy_entity
            //   effect exile   self_entity|enemy_entity
            //   effect discard <n> [to self|enemy]
            auto parsedEffect = parseImmediateEffectTokens(tokens, 1);
            if (!parsedEffect.ok) {
                addError(result.errors, parsedEffect.code,
                         "effect " + parsedEffect.message, sourcePath, lineNumber, "effect");
                continue;
            }
            effects.emplace_back(std::move(parsedEffect.type), std::move(parsedEffect.payload));
        } else if (directive == "condition") {
            // condition <check> [value] <immediate effect...>
            // Closed checks: self_hp_at_most/enemy_hp_at_most (value 0..int32max),
            // self_controls_entity/enemy_controls_entity (no value),
            // self_hand_at_least/enemy_hand_at_least (value 0..int32max).
            if (tokens.size() < 4) {
                addError(result.errors, "invalid-syntax",
                         "expected 'condition <check> [value] <effect...>'", sourcePath,
                         lineNumber, "condition");
                continue;
            }
            const std::string& check = tokens[1];
            const bool needsValue = check == "self_hp_at_most" || check == "enemy_hp_at_most" ||
                                    check == "self_hand_at_least" ||
                                    check == "enemy_hand_at_least";
            const bool controlsCheck = check == "self_controls_entity" ||
                                       check == "enemy_controls_entity";
            if (!needsValue && !controlsCheck) {
                addError(result.errors, "invalid-argument",
                         "condition check must be self_hp_at_most, enemy_hp_at_most, "
                         "self_controls_entity, enemy_controls_entity, self_hand_at_least, or "
                         "enemy_hand_at_least",
                         sourcePath, lineNumber, "condition");
                continue;
            }
            std::size_t position = 2;
            std::int64_t value = 0;
            if (needsValue) {
                const auto maxValue =
                    static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max());
                if (!parseInteger(tokens[2], value) || value < 0 || value > maxValue) {
                    addError(result.errors, "invalid-argument",
                             "condition value must be an integer in [0, " +
                                 std::to_string(maxValue) + "]",
                             sourcePath, lineNumber, "condition");
                    continue;
                }
                position = 3;
            }
            if (position >= tokens.size()) {
                addError(result.errors, "invalid-syntax",
                         "expected 'condition <check> [value] <effect...>'", sourcePath,
                         lineNumber, "condition");
                continue;
            }
            auto parsedNested = parseImmediateEffectTokens(tokens, position);
            if (!parsedNested.ok) {
                addError(result.errors, parsedNested.code,
                         "condition effect " + parsedNested.message, sourcePath, lineNumber,
                         "condition");
                continue;
            }
            nlohmann::json nested = {{"type", std::move(parsedNested.type)},
                                     {"payload", std::move(parsedNested.payload)}};
            nlohmann::json payload{{"check", check}, {"effects", nlohmann::json::array({nested})}};
            if (needsValue) payload["value"] = value;
            effects.emplace_back("condition", std::move(payload));
        } else if (directive == "alt_cost") {
            // alt_cost life|discard <integer >= 1>
            if (altCostSeen) {
                addError(result.errors, "duplicate-directive", "'alt_cost' may appear only once",
                         sourcePath, lineNumber, "alt_cost");
                continue;
            }
            altCostSeen = true;
            if (tokens.size() != 3) {
                addError(result.errors, "invalid-syntax",
                         "expected 'alt_cost life|discard <integer>'", sourcePath, lineNumber,
                         "alt_cost");
                continue;
            }
            const std::string& type = tokens[1];
            std::int64_t amount = 0;
            const auto maxAmount =
                static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max());
            if ((type != "life" && type != "discard") || !parseInteger(tokens[2], amount) ||
                amount < 1 || amount > maxAmount) {
                addError(result.errors, "invalid-argument",
                         "alt_cost requires type 'life' or 'discard' and an amount in [1, " +
                             std::to_string(maxAmount) + "]",
                         sourcePath, lineNumber, "alt_cost");
                continue;
            }
            alternativeCost = nlohmann::json{{"type", type}, {"amount", amount}};
        } else if (directive == "keyword") {
            // keyword ward <n> | lifesteal | hexproof
            if (tokens.size() < 2) {
                addError(result.errors, "invalid-syntax",
                         "expected 'keyword ward <integer>' or 'keyword lifesteal|hexproof'",
                         sourcePath, lineNumber, "keyword");
                continue;
            }
            const std::string& name = tokens[1];
            if (name == "ward") {
                std::int64_t amount = 0;
                const auto maxAmount =
                    static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max());
                if (tokens.size() != 3 || !parseInteger(tokens[2], amount) || amount < 1 ||
                    amount > maxAmount) {
                    addError(result.errors, "invalid-argument",
                             "keyword ward requires an amount in [1, " +
                                 std::to_string(maxAmount) + "]",
                             sourcePath, lineNumber, "keyword");
                    continue;
                }
                effects.emplace_back(
                    "keyword", nlohmann::json{{"name", "ward"}, {"amount", amount}});
            } else if (name == "lifesteal" || name == "hexproof") {
                if (tokens.size() != 2) {
                    addError(result.errors, "invalid-syntax",
                             "keyword '" + name + "' does not accept an amount", sourcePath,
                             lineNumber, "keyword");
                    continue;
                }
                effects.emplace_back("keyword", nlohmann::json{{"name", name}});
            } else {
                addError(result.errors, "invalid-argument",
                         "keyword must be 'ward', 'lifesteal', or 'hexproof'", sourcePath,
                         lineNumber, "keyword");
                continue;
            }
        } else if (directive == "trigger") {
            // trigger <when> [for self|enemy|any] <damage|heal|draw> <n> [to <self|enemy>]
            if (tokens.size() < 4) {
                addError(result.errors, "invalid-syntax",
                         "expected 'trigger <when> [for <subject>] <effect> <amount> "
                         "[to <self|enemy>]'",
                         sourcePath, lineNumber, "trigger");
                continue;
            }
            const std::string& when = tokens[1];
            if (when != "card_played" && when != "turn_start" && when != "damage_taken") {
                addError(result.errors, "invalid-argument",
                         "trigger event must be 'card_played', 'turn_start', or 'damage_taken'",
                         sourcePath, lineNumber, "trigger");
                continue;
            }
            std::size_t position = 2;
            std::string subject = "self";
            if (tokens.size() > position && tokens[position] == "for") {
                if (tokens.size() <= position + 1) {
                    addError(result.errors, "invalid-syntax",
                             "expected 'for <self|enemy|any>' after the trigger event", sourcePath,
                             lineNumber, "trigger");
                    continue;
                }
                subject = tokens[position + 1];
                if (subject != "self" && subject != "enemy" && subject != "any") {
                    addError(result.errors, "invalid-target",
                             "trigger subject must be 'self', 'enemy', or 'any'", sourcePath,
                             lineNumber, "trigger");
                    continue;
                }
                position += 2;
            }
            if (tokens.size() < position + 2) {
                addError(result.errors, "invalid-syntax",
                         "expected 'trigger <when> [for <subject>] <effect> <amount> "
                         "[to <self|enemy>]'",
                         sourcePath, lineNumber, "trigger");
                continue;
            }
            const std::string& nestedType = tokens[position];
            if (nestedType != "damage" && nestedType != "heal" && nestedType != "draw") {
                addError(result.errors, "unsupported-effect",
                         "supported trigger effects are 'damage', 'heal' and 'draw'", sourcePath,
                         lineNumber, "trigger");
                continue;
            }
            std::string nestedTarget;
            if (nestedType == "draw") {
                if (tokens.size() == position + 2) {
                    nestedTarget = "self";
                } else if (tokens.size() == position + 4 && tokens[position + 2] == "to") {
                    nestedTarget = tokens[position + 3];
                } else {
                    addError(result.errors, "invalid-syntax",
                             "expected 'trigger ... draw <amount> [to <self|enemy>]'",
                             sourcePath, lineNumber, "trigger");
                    continue;
                }
            } else {
                if (tokens.size() != position + 4 || tokens[position + 2] != "to") {
                    addError(result.errors, "invalid-syntax",
                             "expected 'trigger ... " + nestedType +
                                 " <amount> to <self|enemy>'",
                             sourcePath, lineNumber, "trigger");
                    continue;
                }
                nestedTarget = tokens[position + 3];
            }
            if (nestedTarget != "self" && nestedTarget != "enemy") {
                addError(result.errors, "invalid-target",
                         "trigger effect target must be 'self' or 'enemy'", sourcePath, lineNumber,
                         "trigger");
                continue;
            }
            std::int64_t nestedAmount = 0;
            const auto maxAmount =
                static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max());
            if (!parseInteger(tokens[position + 1], nestedAmount) || nestedAmount < 1 ||
                nestedAmount > maxAmount) {
                addError(result.errors, "invalid-argument",
                         nestedType + " amount must be an integer in [1, " +
                             std::to_string(maxAmount) + "]",
                         sourcePath, lineNumber, "trigger");
                continue;
            }
            const std::string defaultTarget = nestedType == "damage" ? "enemy" : "self";
            nlohmann::json nestedPayload{{"amount", nestedAmount}};
            if (nestedTarget != defaultTarget) nestedPayload["target"] = nestedTarget;
            nlohmann::json nested = {{"type", nestedType}, {"payload", nestedPayload}};
            nlohmann::json payload{{"when", when}, {"effects", nlohmann::json::array({nested})}};
            if (subject != "self") payload["subject"] = subject;
            effects.emplace_back("trigger", std::move(payload));
        } else if (directive == "continuous") {
            // continuous <damage|heal|draw> <+/-n> [to self|enemy|any]
            if (tokens.size() != 3 && !(tokens.size() == 5 && tokens[3] == "to")) {
                addError(result.errors, "invalid-syntax",
                         "expected 'continuous <damage|heal|draw> <+/-amount> "
                         "[to <self|enemy|any>]'",
                         sourcePath, lineNumber, "continuous");
                continue;
            }
            const std::string& stat = tokens[1];
            if (stat != "damage" && stat != "heal" && stat != "draw") {
                addError(result.errors, "unsupported-effect",
                         "continuous stat must be 'damage', 'heal' or 'draw'", sourcePath,
                         lineNumber, "continuous");
                continue;
            }
            std::int64_t amount = 0;
            const auto maxAmount =
                static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max());
            if (!parseSignedInteger(tokens[2], amount) || amount == 0 ||
                amount < -maxAmount || amount > maxAmount) {
                addError(result.errors, "invalid-argument",
                         "continuous amount must be a non-zero integer in [-" +
                             std::to_string(maxAmount) + ", " + std::to_string(maxAmount) + "]",
                         sourcePath, lineNumber, "continuous");
                continue;
            }
            std::string target = "any";
            if (tokens.size() == 5) {
                target = tokens[4];
                if (target != "self" && target != "enemy" && target != "any") {
                    addError(result.errors, "invalid-target",
                             "continuous target must be 'self', 'enemy', or 'any'", sourcePath,
                             lineNumber, "continuous");
                    continue;
                }
            }
            nlohmann::json payload{{"stat", stat}, {"amount", amount}};
            if (target != "any") payload["target"] = target;
            effects.emplace_back("continuous", std::move(payload));
        } else {
            addError(result.errors, "unknown-directive", "unknown directive '" + directive + "'",
                     sourcePath, lineNumber, directive);
        }
    }

    if (!cardDirectiveSeen) {
        addError(result.errors, "missing-required-directive",
                 "card source requires a 'card <id>' directive", sourcePath);
    }
    if (!costDirectiveSeen) {
        addError(result.errors, "missing-required-directive",
                 "card source requires a 'cost <integer>' directive", sourcePath);
    }
    if (kind == "entity" && !healthDirectiveSeen) {
        addError(result.errors, "missing-required-directive",
                 "entity card source requires a 'health <integer>' directive", sourcePath);
    }
    if (kind != "entity" && healthDirectiveSeen) {
        addError(result.errors, "invalid-argument",
                 "'health' requires 'kind entity'", sourcePath);
    }

    if (result.errors.empty()) {
        result.card = core::CardDefinition(cardId, sawName ? cardName : cardId, cost,
                                           std::move(effects), core::CardVisual{}, timing, kind,
                                           health, std::move(alternativeCost));
        result.valid = true;
    }
    return result;
}

nlohmann::json ProjectCompileResult::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["valid"] = valid;
    json["cards"] = nlohmann::json::array();
    for (const auto& card : cards)
        json["cards"].push_back(card.toJSON());
    json["files"] = nlohmann::json::array();
    for (const auto& file : files)
        json["files"].push_back(file.generic_string());
    json["errors"] = nlohmann::json::array();
    for (const auto& error : errors)
        json["errors"].push_back(error.toJSON());
    return json;
}

ProjectCompileResult compileProjectInMemory(const std::filesystem::path& projectPath) {
    return compileProjectInMemory(projectPath, {});
}

ProjectCompileResult
compileProjectInMemory(const std::filesystem::path& projectPath,
                       const std::map<std::filesystem::path, std::string>& sourceOverrides) {
    ProjectCompileResult result;

    if (!fs::exists(projectPath) || !fs::is_directory(projectPath)) {
        addError(result.errors, "missing-directory",
                 "project path does not exist or is not a directory", projectPath);
        return result;
    }

    const auto cardsDir = projectPath / "cards";
    std::error_code cardsError;
    const fs::file_status cardsStatus = fs::symlink_status(cardsDir, cardsError);
    if (cardsError || cardsStatus.type() == fs::file_type::not_found ||
        !fs::is_directory(cardsStatus)) {
        addError(result.errors, "missing-directory", "cards/ directory does not exist", cardsDir);
        return result;
    }
    if (fs::is_symlink(cardsStatus)) {
        addError(result.errors, "symlink-not-allowed",
                 "cards/ directory must not be a symlink", cardsDir);
        return result;
    }

    // Only overrides for `.dsl` files directly under cards/ participate; the
    // compiler is the sole authority on what a project source is.
    const fs::path cardsDirKey = normalizePath(cardsDir);
    std::map<fs::path, std::string> overrides;
    for (const auto& [path, source] : sourceOverrides) {
        const fs::path key = normalizePath(path);
        if (key.parent_path() != cardsDirKey || key.extension() != ".dsl") continue;
        overrides.emplace(key, source);
    }

    struct Source {
        fs::path path;
        std::optional<std::string> text;
    };

    // Collect sources in lexicographic order so output is independent of the
    // filesystem's directory iteration order.
    std::vector<Source> sources;
    std::vector<fs::path> seenKeys;
    for (const auto& entry : fs::directory_iterator(cardsDir)) {
        std::error_code entryError;
        const fs::file_status status = fs::symlink_status(entry.path(), entryError);
        if (entryError || !fs::is_regular_file(status)) {
            if (!entryError && fs::is_symlink(status) &&
                entry.path().extension() == ".dsl") {
                addError(result.errors, "symlink-not-allowed",
                         "card sources do not follow symlinks", entry.path());
            }
            continue;
        }
        if (entry.path().extension() != ".dsl") continue;
        const fs::path key = normalizePath(entry.path());
        seenKeys.push_back(key);
        std::optional<std::string> text;
        const auto override = overrides.find(key);
        if (override != overrides.end()) text = override->second;
        sources.push_back(Source{entry.path(), std::move(text)});
    }

    // Unsaved buffers become extra project sources, still in a deterministic
    // filename order.
    for (const auto& [key, source] : overrides) {
        if (std::find(seenKeys.begin(), seenKeys.end(), key) != seenKeys.end()) continue;
        sources.push_back(Source{key, source});
    }

    std::sort(sources.begin(), sources.end(), [](const Source& a, const Source& b) {
        return a.path.filename() < b.path.filename();
    });

    // Parse and validate everything. Nothing is written on error.
    std::vector<core::CardDefinition> parsed;
    std::vector<std::string> seenIds;
    for (const auto& sourceEntry : sources) {
        const fs::path& sourcePath = sourceEntry.path;
        std::string source;
        if (sourceEntry.text.has_value()) {
            source = *sourceEntry.text;
            if (source.size() > kMaxDslSourceBytes) {
                addError(result.errors, "file-too-large",
                         "card source exceeds the maximum size of " +
                             std::to_string(kMaxDslSourceBytes) + " bytes",
                         sourcePath);
                continue;
            }
        } else {
            auto bytes = platform::readFileContained(
                projectPath, fs::path("cards") / sourcePath.filename(), kMaxDslSourceBytes);
            if (!bytes.has_value()) {
                const std::string code =
                    bytes.error().code == "too-large" ? "file-too-large" : "read-error";
                const std::string message =
                    bytes.error().code == "symlink" ? "cannot open card source (symlink)" :
                    bytes.error().code == "path-outside-root"
                        ? "card source escapes the cards directory"
                        : bytes.error().code == "too-large"
                            ? "card source exceeds the maximum size of " +
                                  std::to_string(kMaxDslSourceBytes) + " bytes"
                            : "cannot open card source";
                addError(result.errors, code, message, sourcePath);
                continue;
            }
            source.assign(reinterpret_cast<const char*>(bytes->data()), bytes->size());
        }
        auto compiled = compileCardSource(source, sourcePath);
        for (const auto& error : compiled.errors)
            result.errors.push_back(error);
        if (!compiled.card.has_value()) continue;

        if (std::find(seenIds.begin(), seenIds.end(), compiled.card->id) != seenIds.end()) {
            addError(result.errors, "duplicate-id",
                     "duplicate card id '" + compiled.card->id + "' across card sources",
                     sourcePath);
            continue;
        }
        seenIds.push_back(compiled.card->id);
        parsed.push_back(*compiled.card);
    }

    result.valid = result.errors.empty();
    if (result.valid) result.cards = std::move(parsed);
    return result;
}

ProjectCompileResult compileProject(const std::filesystem::path& projectPath) {
    ProjectCompileResult result = compileProjectInMemory(projectPath);
    if (!result.valid) return result;

    const auto cardsDir = projectPath / "cards";

    struct ExistingCard {
        fs::path file;
        nlohmann::json json;
    };
    std::vector<ExistingCard> existingCards;
    std::set<std::string> unreadableJsonTargets;
    std::set<std::string> symlinkJsonTargets;
    std::error_code scanError;
    for (fs::directory_iterator it(cardsDir, scanError), end; !scanError && it != end;
         it.increment(scanError)) {
        std::error_code entryError;
        const fs::file_status status = fs::symlink_status(it->path(), entryError);
        if (entryError) continue;
        if (fs::is_symlink(status)) {
            if (it->path().extension() == ".json") {
                symlinkJsonTargets.insert(it->path().filename().string());
            }
            continue;
        }
        if (!fs::is_regular_file(status) || it->path().extension() != ".json") continue;
        auto bytes = platform::readFileContained(
            projectPath, fs::path("cards") / it->path().filename(), kMaxCompiledCardBytes);
        if (!bytes.has_value()) {
            unreadableJsonTargets.insert(it->path().filename().string());
            continue;
        }
        try {
            const std::string text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
            ExistingCard existing;
            existing.file = it->path();
            existing.json = nlohmann::json::parse(text);
            existingCards.push_back(std::move(existing));
        } catch (const std::exception&) {
            unreadableJsonTargets.insert(it->path().filename().string());
        }
    }
    if (scanError) {
        addError(result.errors, "read-error", "cannot scan cards directory", cardsDir);
    }

    // Preflight duplicate/overwrite checks against JSON-only cards before
    // touching any output file. Recompiling the exact same canonical card is
    // allowed; overwriting a different JSON card or claiming an existing JSON
    // card id from another file is rejected.
    for (const auto& card : result.cards) {
        const std::string targetName = card.id + ".json";
        const fs::path target = cardsDir / targetName;
        const nlohmann::json expected = card.toJSON();
        if (symlinkJsonTargets.contains(targetName)) {
            addError(result.errors, "symlink-not-allowed",
                     "compiled card target must not be a symlink", target);
            continue;
        }
        if (unreadableJsonTargets.contains(targetName)) {
            addError(result.errors, "duplicate-id",
                     "existing JSON card at the target path cannot be parsed", target);
            continue;
        }
        for (const auto& existing : existingCards) {
            const bool sameFile = existing.file.filename().string() == targetName;
            if (sameFile) {
                if (existing.json != expected) {
                    addError(result.errors, "duplicate-id",
                             "a different JSON card already exists at the target path", target);
                }
                continue;
            }
            const auto idIt = existing.json.find("id");
            if (idIt != existing.json.end() && idIt->is_string() &&
                idIt->get<std::string>() == card.id) {
                addError(result.errors, "duplicate-id",
                         "card id '" + card.id + "' already exists in JSON card " +
                             existing.file.filename().string(),
                         existing.file);
            }
        }
    }
    if (!result.errors.empty()) {
        result.valid = false;
        result.cards.clear();
        return result;
    }

    // Write cards/<id>.json in canonical CardDefinition formatting through the
    // bounded atomic write helper (unique owner-only temp file, fsync, replace).
    for (const auto& card : result.cards) {
        const auto cardFile = cardsDir / (card.id + ".json");
        const std::string text = card.toJSON().dump(2) + "\n";
        const auto bytes = std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
        auto written =
            platform::writeFileAtomicBounded(cardFile, bytes, kMaxCompiledCardBytes, true);
        if (!written.has_value()) {
            const bool tooLarge = written.error().code == "too-large";
            addError(result.errors, tooLarge ? "file-too-large" : "write-error",
                     tooLarge ? "compiled card exceeds the maximum write size"
                              : "cannot write card file: " + written.error().message,
                     cardFile);
            continue;
        }
        result.files.push_back(cardFile);
    }

    result.valid = result.errors.empty();
    return result;
}

}  // namespace voyabon::dsl

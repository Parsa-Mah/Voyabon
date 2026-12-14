// voyabon-dsl - minimal declarative card DSL implementation (M6b).
#include "voyabon/dsl.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <fstream>
#include <limits>
#include <sstream>
#include <system_error>
#include <utility>

namespace voyabon::dsl {

namespace {

namespace fs = std::filesystem;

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
    std::string cardId;
    std::string cardName;
    std::int32_t cost = 0;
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
        } else if (directive == "effect") {
            // Phase 2 effect grammar (EV-40):
            //   effect damage <n> to self|enemy   (required target)
            //   effect heal   <n> to self|enemy   (required target)
            //   effect draw   <n> [to self|enemy] (target defaults to self)
            if (tokens.size() < 3) {
                addError(result.errors, "invalid-syntax",
                         "expected 'effect <type> <amount> [to <self|enemy>]'", sourcePath,
                         lineNumber, "effect");
                continue;
            }
            const std::string& effectType = tokens[1];
            if (effectType != "damage" && effectType != "heal" && effectType != "draw") {
                addError(result.errors, "unsupported-effect",
                         "supported effects are 'damage', 'heal' and 'draw'", sourcePath,
                         lineNumber, "effect");
                continue;
            }

            std::string target;
            if (effectType == "draw") {
                if (tokens.size() == 3) {
                    target = "self";
                } else if (tokens.size() == 5 && tokens[3] == "to") {
                    target = tokens[4];
                } else {
                    addError(result.errors, "invalid-syntax",
                             "expected 'effect draw <amount> [to <self|enemy>]'", sourcePath,
                             lineNumber, "effect");
                    continue;
                }
            } else {
                if (tokens.size() != 5 || tokens[3] != "to") {
                    addError(result.errors, "invalid-syntax",
                             "expected 'effect " + effectType + " <amount> to <self|enemy>'",
                             sourcePath, lineNumber, "effect");
                    continue;
                }
                target = tokens[4];
            }
            if (target != "self" && target != "enemy") {
                addError(result.errors, "invalid-target", "effect target must be 'self' or 'enemy'",
                         sourcePath, lineNumber, "effect");
                continue;
            }

            std::int64_t amount = 0;
            const auto maxAmount =
                static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max());
            if (!parseInteger(tokens[2], amount) || amount < 1 || amount > maxAmount) {
                addError(result.errors, "invalid-argument",
                         effectType + " amount must be an integer in [1, " +
                             std::to_string(maxAmount) + "]",
                         sourcePath, lineNumber, "effect");
                continue;
            }

            // Omit the default target so pre-Phase-2 damage cards keep their
            // canonical bytes ({ "amount": N }) and semantics.
            const std::string defaultTarget = effectType == "damage" ? "enemy" : "self";
            nlohmann::json payload{{"amount", amount}};
            if (target != defaultTarget) payload["target"] = target;
            effects.emplace_back(effectType, std::move(payload));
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

    if (result.errors.empty()) {
        result.card =
            core::CardDefinition(cardId, sawName ? cardName : cardId, cost, std::move(effects));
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
    if (!fs::exists(cardsDir) || !fs::is_directory(cardsDir)) {
        addError(result.errors, "missing-directory", "cards/ directory does not exist", cardsDir);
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
        if (!entry.is_regular_file()) continue;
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
        } else {
            std::ifstream in(sourcePath);
            if (!in.is_open()) {
                addError(result.errors, "read-error", "cannot open card source", sourcePath);
                continue;
            }
            source.assign((std::istreambuf_iterator<char>(in)),
                          std::istreambuf_iterator<char>());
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

    // Write cards/<id>.json in canonical CardDefinition formatting.
    for (const auto& card : result.cards) {
        const auto cardFile = cardsDir / (card.id + ".json");
        std::ofstream out(cardFile, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            addError(result.errors, "write-error", "cannot write card file", cardFile);
            continue;
        }
        out << card.toJSON().dump(2) << '\n';
        if (!out.good()) {
            addError(result.errors, "write-error", "failed while writing card file", cardFile);
            continue;
        }
        result.files.push_back(cardFile);
    }

    result.valid = result.errors.empty();
    return result;
}

}  // namespace voyabon::dsl

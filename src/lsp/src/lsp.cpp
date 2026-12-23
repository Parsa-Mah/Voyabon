// voyabon-lsp - card DSL language server over stdio (P5.4).
#include "voyabon/lsp.hpp"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>

#include "voyabon/dsl.hpp"
#include "voyabon/platform.hpp"

namespace voyabon::lsp {

namespace {

namespace fs = std::filesystem;

std::string trimAscii(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::string lowerAscii(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return text;
}

bool startsWithIgnoreCase(const std::string& text, const std::string& prefix) {
    if (prefix.size() > text.size()) return false;
    for (std::size_t i = 0; i < prefix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(text[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

/// Length of the well-formed UTF-8 sequence at `i`, or 0 when invalid.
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

    if ((continuation == 1 && code < 0x80) || (continuation == 2 && code < 0x800) ||
        (continuation == 3 && code < 0x10000) || code > 0x10FFFF ||
        (code >= 0xD800 && code <= 0xDFFF)) {
        return 0;
    }
    return continuation + 1;
}

/// UTF-16 code-unit length of one UTF-8 line (LSP position units).
std::uint32_t utf16Length(const std::string& text) {
    std::uint32_t units = 0;
    for (std::size_t i = 0; i < text.size();) {
        const auto length = utf8SequenceLength(text, i);
        if (length == 0) {
            ++units;
            ++i;
        } else {
            units += length == 4 ? 2 : 1;
            i += length;
        }
    }
    return units;
}

std::size_t byteOffsetForUtf16(const std::string& text, std::uint32_t character) {
    std::uint32_t units = 0;
    std::size_t i = 0;
    while (i < text.size()) {
        const auto length = utf8SequenceLength(text, i);
        const std::uint32_t width = length == 0 ? 1 : (length == 4 ? 2 : 1);
        if (units + width > character) break;
        units += width;
        i += length == 0 ? 1 : length;
    }
    return i;
}

std::uint32_t utf16OffsetForByte(const std::string& text, std::size_t byte) {
    std::uint32_t units = 0;
    for (std::size_t i = 0; i < text.size() && i < byte;) {
        const auto length = utf8SequenceLength(text, i);
        units += length == 0 ? 1 : (length == 4 ? 2 : 1);
        i += length == 0 ? 1 : length;
    }
    return units;
}

std::vector<std::string> splitLines(const std::string& source) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (true) {
        const auto end = source.find('\n', start);
        if (end == std::string::npos) {
            std::string line = source.substr(start);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            lines.push_back(std::move(line));
            break;
        }
        std::string line = source.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        start = end + 1;
    }
    return lines;
}

std::string lineAt(const std::string& source, std::uint32_t line) {
    const auto lines = splitLines(source);
    if (lines.empty()) return {};
    const auto index = std::min<std::size_t>(line, lines.size() - 1);
    return lines[index];
}

fs::path normalizePath(const fs::path& path) {
    std::error_code error;
    auto canonical = fs::weakly_canonical(path, error);
    if (!error) return canonical;
    auto absolute = fs::absolute(path, error);
    return error ? path.lexically_normal() : absolute.lexically_normal();
}

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return {};
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

Diagnostic makeDiagnostic(const core::ErrorRecord& error, const std::string& source) {
    Diagnostic diagnostic;
    if (error.context.contains("file") && error.context["file"].is_string()) {
        diagnostic.file = error.context["file"].get<std::string>();
    }
    if (error.context.contains("line") && error.context["line"].is_number_unsigned()) {
        const auto line = error.context["line"].get<std::uint64_t>();
        diagnostic.line = static_cast<std::uint32_t>(
            std::min<std::uint64_t>(line, std::numeric_limits<std::uint32_t>::max()));
    }
    diagnostic.code = error.code;
    diagnostic.message = error.message;
    if (diagnostic.line > 0) {
        const auto lines = splitLines(source);
        const auto index = static_cast<std::size_t>(diagnostic.line - 1);
        if (index < lines.size()) diagnostic.endCharacter = utf16Length(lines[index]);
    }
    return diagnostic;
}

bool isWordChar(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-';
}

/// Lenient non-negative integer extraction: malformed client positions become
/// 0 instead of throwing out of the server loop.
std::uint32_t jsonUint(const nlohmann::json& object, const char* key) {
    if (!object.is_object() || !object.contains(key)) return 0;
    const auto& value = object[key];
    if (value.is_number_unsigned()) {
        const auto raw = value.get<std::uint64_t>();
        return static_cast<std::uint32_t>(
            std::min<std::uint64_t>(raw, std::numeric_limits<std::uint32_t>::max()));
    }
    if (value.is_number_integer()) {
        const auto raw = value.get<std::int64_t>();
        if (raw <= 0) return 0;
        return static_cast<std::uint32_t>(
            std::min<std::int64_t>(raw, std::numeric_limits<std::uint32_t>::max()));
    }
    return 0;
}

std::string hoverDocForWord(const std::string& word) {
    if (word == "card") {
        return "`card <id>`\n\nRequired, exactly once. Defines the card id and the output file\n"
               "`cards/<id>.json`. Ids use lowercase letters, digits, `-`, `_`, `.` and are at\n"
               "most 64 characters.";
    }
    if (word == "name") {
        return "`name <display name>`\n\nOptional, exactly once. Defaults to the card id.";
    }
    if (word == "cost") {
        return "`cost <integer>`\n\nRequired, exactly once. Non-negative integer; 0 is valid.";
    }
    if (word == "effect") {
        return "`effect <type> <amount> [to <self|enemy>]`\n\nZero or more immediate effects,\n"
               "resolved in source order. Supported types: `damage`, `heal`, `draw`,\n"
               "`destroy`, `exile`, `discard`. `damage`/`heal` may target `self_entity` or\n"
               "`enemy_entity` (a chosen board entity). See also `trigger`, `continuous`,\n"
               "`condition`, and `keyword`.";
    }
    if (word == "timing") {
        return "`timing sorcery|instant`\n\nOptional, exactly once; defaults to `sorcery`. Instant\n"
               "cards may be played while the stack is non-empty by the player with priority.";
    }
    if (word == "kind") {
        return "`kind spell|entity`\n\nOptional, exactly once; defaults to `spell`. `entity` cards\n"
               "enter their controller's board with `health` after resolving and become board\n"
               "targets for entity-targeting effects.";
    }
    if (word == "health") {
        return "`health <integer>`\n\nRequired for `kind entity` cards; omitted for spells. The\n"
               "entity's starting/current maximum health on the board.";
    }
    if (word == "destroy") {
        return "`effect destroy <self_entity|enemy_entity>`\n\nDestroys a chosen board entity,\n"
               "moving it to its controller's graveyard. Default target: `enemy_entity`.";
    }
    if (word == "exile") {
        return "`effect exile <self_entity|enemy_entity>`\n\nExiles a chosen board entity, moving\n"
               "it to its controller's exile zone. Default target: `enemy_entity`.";
    }
    if (word == "discard") {
        return "`effect discard <amount> [to <self|enemy>]`\n\nDiscards cards from a player's\n"
               "hand (newest first) into their discard zone. Default target: `enemy`.";
    }
    if (word == "trigger") {
        return "`trigger <when> [for <self|enemy|any>] <effect> <amount> [to <self|enemy>]`\n\n"
               "Static triggered ability active while the card is in its controller's played\n"
               "pile or on their board. Events: `card_played`, `turn_start`, `damage_taken`;\n"
               "default subject is `self`. Nested effects are player-targeted immediate\n"
               "`damage`/`heal`/`draw`.";
    }
    if (word == "continuous") {
        return "`continuous <stat> <+/-amount> [to <self|enemy|any>]`\n\nStatic additive modifier\n"
               "active while the card is in its controller's played pile or on their board.\n"
               "`stat` is `damage`, `heal`, or `draw`; the target scope defaults to `any`.";
    }
    if (word == "condition") {
        return "`condition <check> [value] <effect...>`\n\nConditional immediate effect evaluated\n"
               "when it resolves. Checks: `self_hp_at_most`, `enemy_hp_at_most`,\n"
               "`self_controls_entity`, `enemy_controls_entity`, `self_hand_at_least`,\n"
               "`enemy_hand_at_least`. Threshold checks require a non-negative value; board checks\n"
               "take no value. The nested effect uses the same grammar as `effect`.";
    }
    if (word == "keyword") {
        return "`keyword ward <amount> | lifesteal | hexproof`\n\nStatic keyword ability:\n"
               "`ward N` reduces incoming entity damage by N (entity cards only); `hexproof`\n"
               "prevents opponent entity targeting (entity cards only); `lifesteal` heals the\n"
               "controller by player damage actually dealt.";
    }
    if (word == "alt_cost") {
        return "`alt_cost life|discard <amount>`\n\nOptional, at most once. Declares an alternative\n"
               "cost paid instead of mana: `life` spends HP (leaving at least 1), `discard` discards\n"
               "that many other hand cards. Emitted as the card's `alternative_cost` object.";
    }
    if (word == "ward") {
        return "`ward <amount>`\n\nKeyword for entity cards: incoming entity-targeted damage is\n"
               "reduced by the amount (floored at 0).";
    }
    if (word == "lifesteal") {
        return "`lifesteal`\n\nKeyword: damage this card deals to the opponent player heals its\n"
               "controller by the HP actually lost.";
    }
    if (word == "hexproof") {
        return "`hexproof`\n\nKeyword for entity cards: cannot be chosen by an opponent's\n"
               "`enemy_entity` effect.";
    }
    if (word == "self_hp_at_most" || word == "enemy_hp_at_most" ||
        word == "self_hand_at_least" || word == "enemy_hand_at_least" ||
        word == "self_controls_entity" || word == "enemy_controls_entity") {
        return "`" + word + "`\n\nClosed condition check for `condition` records. HP/hand checks\n"
               "take an integer value; `*_controls_entity` checks take no value.";
    }
    if (word == "damage") {
        return "`effect damage <amount> to <self|enemy|self_entity|enemy_entity>`\n\nDamage "
               "floors at 0 HP (entities at 0 health are destroyed into the graveyard). The\n"
               "default target is `enemy`.";
    }
    if (word == "heal") {
        return "`effect heal <amount> to <self|enemy|self_entity|enemy_entity>`\n\nHealing caps\n"
               "at the duel's max HP (entities at their card `health`). The default target is\n"
               "`self`.";
    }
    if (word == "draw") {
        return "`effect draw <amount> [to <self|enemy>]`\n\nDraws from the target's deck. The\n"
               "default target is `self`, so `to` may be omitted.";
    }
    if (word == "to") {
        return "`to <self|enemy|self_entity|enemy_entity>`\n\nSelects the effect target.\n"
               "`damage`/`heal` require it; `draw` defaults to `self`; `destroy`/`exile` use\n"
               "entity scopes only; `discard` defaults to `enemy`.";
    }
    if (word == "self") {
        return "`self`\n\nThe acting player is the effect target.";
    }
    if (word == "enemy") {
        return "`enemy`\n\nThe opposing player is the effect target.";
    }
    if (word == "self_entity") {
        return "`self_entity`\n\nA chosen entity on the controller's own board.";
    }
    if (word == "enemy_entity") {
        return "`enemy_entity`\n\nA chosen entity on the opponent's board.";
    }
    return {};
}

void addCompletion(std::vector<CompletionItem>& items, const std::string& label,
                   const std::string& partial, const std::string& kind, const std::string& detail,
                   const std::string& documentation) {
    if (!startsWithIgnoreCase(label, partial)) return;
    items.push_back(CompletionItem{label, kind, detail, documentation, label});
}

}  // namespace

nlohmann::json Diagnostic::toJSON() const {
    const std::uint32_t zeroBasedLine = line > 0 ? line - 1 : 0;
    nlohmann::json range = {
        {"start", {{"line", zeroBasedLine}, {"character", startCharacter}}},
        {"end", {{"line", zeroBasedLine}, {"character", endCharacter}}}};
    return nlohmann::json{{"range", std::move(range)},
                          {"severity", 1},
                          {"source", "voyabon-dsl"},
                          {"code", code},
                          {"message", message}};
}

std::vector<Diagnostic> diagnoseSource(const std::string& source,
                                       const std::filesystem::path& sourcePath) {
    const auto compiled = dsl::compileCardSource(source, sourcePath);
    std::vector<Diagnostic> diagnostics;
    diagnostics.reserve(compiled.errors.size());
    for (const auto& error : compiled.errors) {
        diagnostics.push_back(makeDiagnostic(error, source));
    }
    return diagnostics;
}

std::vector<Diagnostic> diagnoseProject(const std::filesystem::path& projectPath,
                                        const std::filesystem::path& overridePath,
                                        const std::string& overrideSource) {
    std::map<fs::path, std::string> overrides;
    if (!overridePath.empty()) overrides.emplace(overridePath, overrideSource);

    const auto result = dsl::compileProjectInMemory(projectPath, overrides);
    const fs::path overrideKey = overridePath.empty() ? fs::path{} : normalizePath(overridePath);

    std::map<std::string, std::string> sourceCache;
    std::vector<Diagnostic> diagnostics;
    diagnostics.reserve(result.errors.size());
    for (const auto& error : result.errors) {
        std::string source;
        const std::string file =
            error.context.contains("file") && error.context["file"].is_string()
                ? error.context["file"].get<std::string>()
                : std::string{};
        if (!overridePath.empty() && !file.empty() && normalizePath(file) == overrideKey) {
            source = overrideSource;
        } else if (!file.empty()) {
            const auto cached = sourceCache.find(file);
            if (cached == sourceCache.end()) {
                source = readFile(file);
                sourceCache.emplace(file, source);
            } else {
                source = cached->second;
            }
        }
        diagnostics.push_back(makeDiagnostic(error, source));
    }
    return diagnostics;
}

Hover hoverAt(const std::string& source, std::uint32_t line, std::uint32_t character) {
    const std::string text = lineAt(source, line);
    std::size_t byte = byteOffsetForUtf16(text, character);

    if (byte > 0 && (byte >= text.size() || !isWordChar(text[byte]))) --byte;
    if (byte >= text.size() || !isWordChar(text[byte])) return {};

    std::size_t start = byte;
    while (start > 0 && isWordChar(text[start - 1])) --start;
    std::size_t end = byte;
    while (end < text.size() && isWordChar(text[end])) ++end;

    const std::string word = lowerAscii(text.substr(start, end - start));
    const std::string markdown = hoverDocForWord(word);
    if (markdown.empty()) return {};

    Hover hover;
    hover.found = true;
    hover.markdown = markdown;
    hover.startCharacter = utf16OffsetForByte(text, start);
    hover.endCharacter = utf16OffsetForByte(text, end);
    return hover;
}

std::vector<CompletionItem> completionAt(const std::string& source, std::uint32_t line,
                                         std::uint32_t character) {
    const std::string text = lineAt(source, line);
    const std::size_t byte = byteOffsetForUtf16(text, character);
    const std::string prefix = text.substr(0, byte);

    // Everything after '#' is a comment; keep completions out of it.
    if (prefix.find('#') != std::string::npos) return {};

    std::vector<std::string> tokens;
    {
        std::istringstream stream(prefix);
        std::string token;
        while (stream >> token) tokens.push_back(token);
    }

    const bool atBoundary = prefix.empty() || prefix.back() == ' ' || prefix.back() == '\t';
    const std::size_t index = atBoundary || tokens.empty() ? tokens.size() : tokens.size() - 1;
    const std::string partial = atBoundary || tokens.empty() ? std::string{} : tokens.back();

    std::vector<CompletionItem> items;
    if (index == 0) {
        addCompletion(items, "card", partial, "keyword", "card <id>",
                      "Required card id directive.");
        addCompletion(items, "name", partial, "keyword", "name <display name>",
                      "Optional display name; defaults to the id.");
        addCompletion(items, "cost", partial, "keyword", "cost <integer>",
                      "Required non-negative mana cost.");
        addCompletion(items, "effect", partial, "keyword", "effect <type> <amount> [to <target>]",
                      "Adds one immediate damage, heal, or draw effect.");
        addCompletion(items, "timing", partial, "keyword", "timing sorcery|instant",
                      "Optional card timing; defaults to sorcery.");
        addCompletion(items, "kind", partial, "keyword", "kind spell|entity",
                      "Optional card kind; defaults to spell.");
        addCompletion(items, "health", partial, "keyword", "health <integer>",
                      "Required entity health for entity cards.");
        addCompletion(items, "trigger", partial, "keyword",
                      "trigger <when> [for <subject>] <effect> ...",
                      "Adds one triggered ability (card_played, turn_start, damage_taken).");
        addCompletion(items, "continuous", partial, "keyword",
                      "continuous <stat> <+/-amount> [to <scope>]",
                      "Adds one static continuous modifier.");
        addCompletion(items, "condition", partial, "keyword",
                      "condition <check> [value] <effect...>",
                      "Adds one conditional immediate effect batch.");
        addCompletion(items, "keyword", partial, "keyword", "keyword ward <n>|lifesteal|hexproof",
                      "Adds one static keyword ability.");
        addCompletion(items, "alt_cost", partial, "keyword", "alt_cost life|discard <amount>",
                      "Declares a one-time alternative cost paid instead of mana.");
        return items;
    }

    if (tokens[0] == "alt_cost") {
        if (index == 1) {
            addCompletion(items, "life", partial, "enum", "life", "Pay HP instead of mana.");
            addCompletion(items, "discard", partial, "enum", "discard",
                          "Discard other hand cards instead of mana.");
        }
        return items;
    }

    if (tokens[0] == "keyword") {
        if (index == 1) {
            addCompletion(items, "ward", partial, "keyword", "keyword ward <amount>",
                          "Reduce incoming entity damage (entity cards only).");
            addCompletion(items, "lifesteal", partial, "keyword", "keyword lifesteal",
                          "Player damage heals the controller.");
            addCompletion(items, "hexproof", partial, "keyword", "keyword hexproof",
                          "Opponents cannot target this entity (entity cards only).");
        }
        return items;
    }

    if (tokens[0] == "condition") {
        if (index == 1) {
            addCompletion(items, "self_hp_at_most", partial, "enum", "self_hp_at_most <value>",
                          "True when the controller's HP <= value.");
            addCompletion(items, "enemy_hp_at_most", partial, "enum", "enemy_hp_at_most <value>",
                          "True when the opponent's HP <= value.");
            addCompletion(items, "self_controls_entity", partial, "enum",
                          "self_controls_entity", "True when the controller controls an entity.");
            addCompletion(items, "enemy_controls_entity", partial, "enum",
                          "enemy_controls_entity", "True when the opponent controls an entity.");
            addCompletion(items, "self_hand_at_least", partial, "enum",
                          "self_hand_at_least <value>",
                          "True when the controller's hand size >= value.");
            addCompletion(items, "enemy_hand_at_least", partial, "enum",
                          "enemy_hand_at_least <value>",
                          "True when the opponent's hand size >= value.");
        } else {
            const bool needsValue =
                tokens[1] == "self_hp_at_most" || tokens[1] == "enemy_hp_at_most" ||
                tokens[1] == "self_hand_at_least" || tokens[1] == "enemy_hand_at_least";
            const std::size_t effectIndex = needsValue ? 3 : 2;
            if (index == effectIndex) {
                addCompletion(items, "damage", partial, "keyword", "damage <amount> to <target>",
                              "Conditional damage.");
                addCompletion(items, "heal", partial, "keyword", "heal <amount> to <target>",
                              "Conditional heal.");
                addCompletion(items, "draw", partial, "keyword", "draw <amount> [to <target>]",
                              "Conditional draw.");
                addCompletion(items, "destroy", partial, "keyword",
                              "destroy <self_entity|enemy_entity>", "Conditional destroy.");
                addCompletion(items, "exile", partial, "keyword",
                              "exile <self_entity|enemy_entity>", "Conditional exile.");
                addCompletion(items, "discard", partial, "keyword",
                              "discard <amount> [to <target>]", "Conditional discard.");
            }
        }
        return items;
    }

    if (tokens[0] == "kind") {
        if (index == 1) {
            addCompletion(items, "spell", partial, "enum", "spell", "Default spell card kind.");
            addCompletion(items, "entity", partial, "enum", "entity",
                          "Enters the board with health and can be targeted.");
        }
        return items;
    }

    if (tokens[0] == "timing") {
        if (index == 1) {
            addCompletion(items, "sorcery", partial, "enum", "sorcery", "Default card timing.");
            addCompletion(items, "instant", partial, "enum", "instant",
                          "Playable while the stack is non-empty.");
        }
        return items;
    }

    if (tokens[0] == "continuous") {
        if (index == 1) {
            addCompletion(items, "damage", partial, "keyword", "continuous damage <+/-n>",
                          "Modify damage effects.");
            addCompletion(items, "heal", partial, "keyword", "continuous heal <+/-n>",
                          "Modify heal effects.");
            addCompletion(items, "draw", partial, "keyword", "continuous draw <+/-n>",
                          "Modify draw effects.");
        } else if (index == 3) {
            addCompletion(items, "to", partial, "keyword", "to <self|enemy|any>",
                          "Introduces the modified-effect scope (default any).");
        } else if (index == 4 && tokens.size() >= 4 && tokens[3] == "to") {
            addCompletion(items, "self", partial, "enum", "self", "Effects targeting the controller.");
            addCompletion(items, "enemy", partial, "enum", "enemy", "Effects targeting the opponent.");
            addCompletion(items, "any", partial, "enum", "any", "Effects targeting either player.");
        }
        return items;
    }

    if (tokens[0] == "trigger") {
        if (index == 1) {
            addCompletion(items, "card_played", partial, "enum", "card_played",
                          "Fires when a card is played.");
            addCompletion(items, "turn_start", partial, "enum", "turn_start",
                          "Fires when a turn begins.");
            addCompletion(items, "damage_taken", partial, "enum", "damage_taken",
                          "Fires when a player's HP decreases from damage.");
        } else if (index == 2) {
            addCompletion(items, "for", partial, "keyword", "for <self|enemy|any>",
                          "Optional subject filter (default self).");
            addCompletion(items, "damage", partial, "keyword", "trigger ... damage <n> to <target>",
                          "Triggered damage effect.");
            addCompletion(items, "heal", partial, "keyword", "trigger ... heal <n> to <target>",
                          "Triggered heal effect.");
            addCompletion(items, "draw", partial, "keyword", "trigger ... draw <n> [to <target>]",
                          "Triggered draw effect.");
        } else if (index == 3 && tokens.size() >= 3 && tokens[2] == "for") {
            addCompletion(items, "self", partial, "enum", "self", "Events involving the controller.");
            addCompletion(items, "enemy", partial, "enum", "enemy", "Events involving the opponent.");
            addCompletion(items, "any", partial, "enum", "any", "Any player's event.");
        } else if ((index == 3 && tokens.size() >= 3 && tokens[2] != "for") ||
                   (index == 4 && tokens.size() >= 3 && tokens[2] == "for")) {
            addCompletion(items, "damage", partial, "keyword", "trigger ... damage <n> to <target>",
                          "Triggered damage effect.");
            addCompletion(items, "heal", partial, "keyword", "trigger ... heal <n> to <target>",
                          "Triggered heal effect.");
            addCompletion(items, "draw", partial, "keyword", "trigger ... draw <n> [to <target>]",
                          "Triggered draw effect.");
        }
        return items;
    }

    if (tokens[0] != "effect") return items;

    if (index == 1) {
        addCompletion(items, "damage", partial, "keyword", "effect damage <amount> to <target>",
                      "Deal damage; target required.");
        addCompletion(items, "heal", partial, "keyword", "effect heal <amount> to <target>",
                      "Restore HP; target required.");
        addCompletion(items, "draw", partial, "keyword", "effect draw <amount> [to <target>]",
                      "Draw cards; target defaults to self.");
        addCompletion(items, "destroy", partial, "keyword", "effect destroy <self_entity|enemy_entity>",
                      "Destroy a chosen board entity into its graveyard.");
        addCompletion(items, "exile", partial, "keyword", "effect exile <self_entity|enemy_entity>",
                      "Exile a chosen board entity.");
        addCompletion(items, "discard", partial, "keyword", "effect discard <amount> [to <target>]",
                      "Discard cards from a hand into its discard zone.");
        return items;
    }

    if (index == 2 && tokens.size() >= 2 &&
        (tokens[1] == "destroy" || tokens[1] == "exile")) {
        addCompletion(items, "self_entity", partial, "enum", "self_entity", "An own board entity.");
        addCompletion(items, "enemy_entity", partial, "enum", "enemy_entity",
                      "An opponent board entity.");
        return items;
    }

    if (index == 3) {
        addCompletion(items, "to", partial, "keyword", "to <self|enemy>",
                      "Introduces the effect target.");
        return items;
    }

    if (index == 4 && tokens.size() >= 4 && tokens[3] == "to") {
        const bool entityCapable = tokens.size() >= 2 &&
                                   (tokens[1] == "damage" || tokens[1] == "heal");
        addCompletion(items, "self", partial, "enum", "self", "The acting player.");
        addCompletion(items, "enemy", partial, "enum", "enemy", "The opposing player.");
        if (entityCapable) {
            addCompletion(items, "self_entity", partial, "enum", "self_entity",
                          "A chosen entity on the controller's own board.");
            addCompletion(items, "enemy_entity", partial, "enum", "enemy_entity",
                          "A chosen entity on the opponent's board.");
        }
    }
    return items;
}

std::string pathToUri(const std::filesystem::path& path) {
    std::error_code error;
    auto absolute = fs::absolute(path, error);
    if (error) absolute = path;
    absolute = absolute.lexically_normal();

    std::string generic = voyabon::platform::pathToUtf8(absolute);
    std::replace(generic.begin(), generic.end(), '\\', '/');
    if (generic.empty() || generic.front() != '/') generic.insert(generic.begin(), '/');

    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string uri = "file://";
    for (const unsigned char byte : generic) {
        const bool unreserved = (byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z') ||
                                (byte >= '0' && byte <= '9') || byte == '-' || byte == '.' ||
                                byte == '_' || byte == '~';
        if (unreserved || byte == '/') {
            uri.push_back(static_cast<char>(byte));
        } else {
            uri.push_back('%');
            uri.push_back(kHex[byte >> 4]);
            uri.push_back(kHex[byte & 0x0F]);
        }
    }
    return uri;
}

std::optional<std::filesystem::path> uriToPath(const std::string& uri) {
    static const std::string kScheme = "file://";
    if (uri.size() < kScheme.size() || uri.compare(0, kScheme.size(), kScheme) != 0) {
        return std::nullopt;
    }

    std::string rest = uri.substr(kScheme.size());
    if (rest.empty()) return std::nullopt;
    if (rest.front() != '/') {
        const auto slash = rest.find('/');
        if (slash == std::string::npos) return std::nullopt;
        rest = rest.substr(slash);
    }

    std::string decoded;
    decoded.reserve(rest.size());
    const auto hexValue = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < rest.size(); ++i) {
        if (rest[i] == '%' && i + 2 < rest.size()) {
            const int high = hexValue(rest[i + 1]);
            const int low = hexValue(rest[i + 2]);
            if (high >= 0 && low >= 0) {
                decoded.push_back(static_cast<char>((high << 4) | low));
                i += 2;
                continue;
            }
        }
        decoded.push_back(rest[i]);
    }
    if (decoded.empty() || decoded.find('\0') != std::string::npos) return std::nullopt;
    return voyabon::platform::pathFromGenericUtf8(decoded);
}

std::optional<nlohmann::json> readMessage(std::istream& in) {
    std::size_t contentLength = 0;
    bool sawLength = false;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) break;

        const auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        const std::string name = lowerAscii(trimAscii(line.substr(0, colon)));
        const std::string value = trimAscii(line.substr(colon + 1));
        if (name != "content-length") continue;

        std::uint64_t parsed = 0;
        const char* begin = value.data();
        const char* end = begin + value.size();
        const auto [ptr, error] = std::from_chars(begin, end, parsed);
        if (error != std::errc() || ptr != end || parsed > kMaxMessageBytes) return std::nullopt;
        contentLength = static_cast<std::size_t>(parsed);
        sawLength = true;
    }
    if (!sawLength) return std::nullopt;

    std::string body(contentLength, '\0');
    if (contentLength > 0) {
        in.read(body.data(), static_cast<std::streamsize>(contentLength));
        if (in.gcount() != static_cast<std::streamsize>(contentLength)) return std::nullopt;
    }

    auto parsed = nlohmann::json::parse(body, nullptr, false);
    if (parsed.is_discarded()) return std::nullopt;
    return parsed;
}

void writeMessage(std::ostream& out, const nlohmann::json& message) {
    const std::string body = message.dump();
    out << "Content-Length: " << body.size() << "\r\n\r\n" << body;
    out.flush();
}

Server::Server(std::filesystem::path projectPath) : projectPath_(std::move(projectPath)) {}

void Server::resolveProjectFromInitialize(const nlohmann::json& params) {
    if (!projectPath_.empty()) return;  // explicit --project wins

    const auto assignPath = [this](const std::string& value) {
        if (value.empty()) return false;
        if (value.rfind("file://", 0) == 0) {
            const auto path = uriToPath(value);
            if (!path.has_value()) return false;
            projectPath_ = *path;
            return true;
        }
        projectPath_ = voyabon::platform::pathFromUtf8(value);
        return true;
    };

    if (params.contains("initializationOptions") &&
        params["initializationOptions"].is_object()) {
        const auto& options = params["initializationOptions"];
        for (const char* key : {"projectPath", "project"}) {
            if (options.contains(key) && options[key].is_string() &&
                assignPath(options[key].get<std::string>())) {
                return;
            }
        }
    }
    if (params.contains("rootUri") && params["rootUri"].is_string() &&
        assignPath(params["rootUri"].get<std::string>())) {
        return;
    }
    if (params.contains("rootPath") && params["rootPath"].is_string() &&
        assignPath(params["rootPath"].get<std::string>())) {
        return;
    }
    if (params.contains("workspaceFolders") && params["workspaceFolders"].is_array()) {
        for (const auto& folder : params["workspaceFolders"]) {
            if (folder.is_object() && folder.contains("uri") && folder["uri"].is_string() &&
                assignPath(folder["uri"].get<std::string>())) {
                return;
            }
        }
    }
    if (projectPath_.empty()) projectPath_ = std::filesystem::current_path();
}

std::vector<Diagnostic> Server::documentDiagnostics(const Document& document) const {
    std::error_code error;
    const auto cardsDir = projectPath_ / "cards";
    if (!projectPath_.empty() && std::filesystem::is_directory(cardsDir, error) &&
        normalizePath(document.path).parent_path() == normalizePath(cardsDir)) {
        auto all = diagnoseProject(projectPath_, document.path, document.text);
        std::vector<Diagnostic> filtered;
        for (auto& diagnostic : all) {
            if (normalizePath(diagnostic.file) == normalizePath(document.path)) {
                filtered.push_back(std::move(diagnostic));
            }
        }
        return filtered;
    }
    return diagnoseSource(document.text, document.path);
}

void Server::publishDiagnostics(const Document& document, std::vector<nlohmann::json>& out) {
    nlohmann::json params = {{"uri", document.uri}, {"diagnostics", nlohmann::json::array()}};
    if (document.version >= 0) params["version"] = document.version;
    for (const auto& diagnostic : documentDiagnostics(document)) {
        params["diagnostics"].push_back(diagnostic.toJSON());
    }
    out.push_back(nlohmann::json{{"jsonrpc", "2.0"},
                                 {"method", "textDocument/publishDiagnostics"},
                                 {"params", std::move(params)}});
}

bool Server::handle(const nlohmann::json& message, std::vector<nlohmann::json>& out) {
    const auto response = [](const nlohmann::json& id, nlohmann::json result) {
        return nlohmann::json{
            {"jsonrpc", "2.0"}, {"id", id}, {"result", std::move(result)}};
    };
    const auto errorResponse = [](const nlohmann::json& id, int code,
                                  const std::string& text) {
        return nlohmann::json{{"jsonrpc", "2.0"},
                              {"id", id},
                              {"error", {{"code", code}, {"message", text}}}};
    };

    if (!message.is_object() || !message.contains("method") ||
        !message["method"].is_string()) {
        // Could be a response to a server request; those are not used here.
        if (!message.contains("id")) {
            out.push_back(errorResponse(nullptr, -32600, "invalid request"));
        }
        return true;
    }

    const std::string method = message["method"].get<std::string>();
    const bool hasId = message.contains("id") && !message["id"].is_null();
    const auto params = message.contains("params") && message["params"].is_object()
                            ? message["params"]
                            : nlohmann::json::object();

    if (method == "exit") {
        exitRequested_ = true;
        return false;
    }

    if (method == "initialize") {
        resolveProjectFromInitialize(params);
        initialized_ = true;
        if (hasId) {
            nlohmann::json capabilities = {
                {"textDocumentSync",
                 {{"openClose", true}, {"change", 1}, {"save", {{"includeText", true}}}}},
                {"hoverProvider", true},
                {"completionProvider", {{"resolveProvider", false}}}};
            out.push_back(response(message["id"],
                                   nlohmann::json{{"capabilities", std::move(capabilities)},
                                                  {"serverInfo",
                                                   {{"name", kServerName},
                                                    {"version", kServerVersion}}}}));
        }
        return true;
    }

    if (method == "shutdown") {
        shutdownRequested_ = true;
        if (hasId) out.push_back(response(message["id"], nullptr));
        return true;
    }

    if (!initialized_) {
        if (hasId) out.push_back(errorResponse(message["id"], -32002, "server not initialized"));
        return true;
    }

    if (method == "initialized" || method == "$/cancelRequest" ||
        method == "workspace/didChangeConfiguration" ||
        method == "workspace/didChangeWatchedFiles") {
        return true;
    }

    const auto textDocument = params.contains("textDocument") &&
                                      params["textDocument"].is_object()
                                  ? params["textDocument"]
                                  : nlohmann::json::object();
    const std::string uri =
        textDocument.contains("uri") && textDocument["uri"].is_string()
            ? textDocument["uri"].get<std::string>()
            : std::string{};

    if (method == "textDocument/didOpen") {
        const auto path = uriToPath(uri);
        if (!path.has_value()) return true;
        Document document;
        document.uri = uri;
        document.path = *path;
        if (textDocument.contains("text") && textDocument["text"].is_string()) {
            document.text = textDocument["text"].get<std::string>();
        }
        if (textDocument.contains("version") && textDocument["version"].is_number_integer()) {
            document.version = textDocument["version"].get<std::int64_t>();
        }
        documents_[uri] = document;
        publishDiagnostics(document, out);
        return true;
    }

    if (method == "textDocument/didChange") {
        const auto found = documents_.find(uri);
        if (found == documents_.end()) return true;
        if (textDocument.contains("version") && textDocument["version"].is_number_integer()) {
            found->second.version = textDocument["version"].get<std::int64_t>();
        }
        if (params.contains("contentChanges") && params["contentChanges"].is_array()) {
            for (const auto& change : params["contentChanges"]) {
                if (change.is_object() && change.contains("text") &&
                    change["text"].is_string()) {
                    found->second.text = change["text"].get<std::string>();
                }
            }
        }
        publishDiagnostics(found->second, out);
        return true;
    }

    if (method == "textDocument/didSave") {
        const auto found = documents_.find(uri);
        if (found == documents_.end()) return true;
        if (params.contains("text") && params["text"].is_string()) {
            found->second.text = params["text"].get<std::string>();
        }
        publishDiagnostics(found->second, out);
        return true;
    }

    if (method == "textDocument/didClose") {
        documents_.erase(uri);
        out.push_back(nlohmann::json{
            {"jsonrpc", "2.0"},
            {"method", "textDocument/publishDiagnostics"},
            {"params", {{"uri", uri}, {"diagnostics", nlohmann::json::array()}}}});
        return true;
    }

    if (method == "textDocument/hover") {
        const auto found = documents_.find(uri);
        if (found == documents_.end()) {
            if (hasId) out.push_back(response(message["id"], nullptr));
            return true;
        }
        const auto position = params.contains("position") && params["position"].is_object()
                                  ? params["position"]
                                  : nlohmann::json::object();
        const auto line = jsonUint(position, "line");
        const auto character = jsonUint(position, "character");
        const auto hover = hoverAt(found->second.text, line, character);
        if (hasId) {
            if (!hover.found) {
                out.push_back(response(message["id"], nullptr));
            } else {
                nlohmann::json range = {
                    {"start", {{"line", line}, {"character", hover.startCharacter}}},
                    {"end", {{"line", line}, {"character", hover.endCharacter}}}};
                nlohmann::json contents = {{"kind", "markdown"}, {"value", hover.markdown}};
                out.push_back(response(message["id"],
                                       nlohmann::json{{"contents", std::move(contents)},
                                                      {"range", std::move(range)}}));
            }
        }
        return true;
    }

    if (method == "textDocument/completion") {
        const auto found = documents_.find(uri);
        nlohmann::json items = nlohmann::json::array();
        if (found != documents_.end()) {
            const auto position = params.contains("position") && params["position"].is_object()
                                      ? params["position"]
                                      : nlohmann::json::object();
            const auto line = jsonUint(position, "line");
            const auto character = jsonUint(position, "character");
            for (const auto& item : completionAt(found->second.text, line, character)) {
                nlohmann::json jsonItem = {{"label", item.label},
                                           {"kind", item.kind == "enum" ? 20 : 14},
                                           {"insertText", item.insertText}};
                if (!item.detail.empty()) jsonItem["detail"] = item.detail;
                if (!item.documentation.empty()) {
                    jsonItem["documentation"] = {{"kind", "markdown"},
                                                 {"value", item.documentation}};
                }
                items.push_back(std::move(jsonItem));
            }
        }
        if (hasId) {
            out.push_back(response(message["id"],
                                   nlohmann::json{{"isIncomplete", false},
                                                  {"items", std::move(items)}}));
        }
        return true;
    }

    if (hasId) {
        out.push_back(errorResponse(message["id"], -32601, "method not found: " + method));
    }
    return true;
}

int runStdioServer(const std::filesystem::path& projectPath) {
    std::ios::sync_with_stdio(false);
    Server server(projectPath);
    while (true) {
        auto message = readMessage(std::cin);
        if (!message.has_value()) {
            if (std::cin.eof()) return 0;
            std::cerr << "voyabon lsp: invalid message framing or JSON\n";
            return 1;
        }
        std::vector<nlohmann::json> out;
        const bool keepRunning = server.handle(*message, out);
        for (const auto& response : out) writeMessage(std::cout, response);
        if (!keepRunning) break;
    }
    return server.shutdownRequested() ? 0 : 1;
}

}  // namespace voyabon::lsp

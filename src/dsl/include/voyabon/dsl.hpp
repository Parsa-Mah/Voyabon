// voyabon-dsl - minimal declarative card DSL (M6b).
//
// The DSL is an authoring layer only: JSON stays the canonical project format.
// One `.dsl` source file compiles to one `cards/<id>.json` definition. The
// supported grammar is deliberately small:
//
//   card <id>                         (required, exactly once)
//   name <display name>               (optional, exactly once; defaults to <id>)
//   cost <integer >= 0>               (required, exactly once)
//   timing sorcery|instant            (optional, exactly once; defaults to sorcery,
//                                      omitted from generated JSON when default)
//   kind spell|entity                 (optional, exactly once; defaults to spell,
//                                      omitted from generated JSON when default)
//   health <integer >= 1>             (required for entity cards; omitted from JSON
//                                      for spell cards)
//   effect damage <n> to self|enemy|self_entity|enemy_entity
//   effect heal   <n> to self|enemy|self_entity|enemy_entity
//   effect draw   <n> [to self|enemy] (target defaults to self)
//   effect destroy self_entity|enemy_entity
//   effect exile   self_entity|enemy_entity
//   effect discard <n> [to self|enemy] (target defaults to enemy)
//   trigger <when> [for self|enemy|any] <effect...>
//                                      (zero or more; <when> is card_played,
//                                      turn_start, or damage_taken; nested
//                                      effect is one immediate damage/heal/draw)
//   continuous <stat> <+/-n> [to self|enemy|any]
//                                      (zero or more; <stat> is damage/heal/draw,
//                                      target scope defaults to any)
//   keyword ward <n> | lifesteal | hexproof
//                                      (zero or more; static P12.4 keywords)
//   alt_cost life|discard <integer >= 1>
//                                      (optional, at most once; alternative cost)
//   condition <check> [value] <effect...>
//                                      (zero or more; <check> is self_hp_at_most,
//                                      enemy_hp_at_most, self_controls_entity,
//                                      enemy_controls_entity, self_hand_at_least,
//                                      or enemy_hand_at_least; nested effect uses
//                                      the same immediate grammar as `effect`)
//
// Blank lines and `#` comments are ignored. Every error is a structured
// core::ErrorRecord with file/line context; the compiler never throws across
// the API boundary. Recompiling the same source produces byte-identical JSON.
#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/error_record.hpp"
#include "voyabon/types.hpp"

namespace voyabon::dsl {

/// Result of compiling a single card source.
struct CardCompileResult {
    bool valid = false;
    std::optional<core::CardDefinition> card;  // set only when valid
    std::vector<core::ErrorRecord> errors;

    nlohmann::json toJSON() const;
};

/// Compile one card source string. `sourcePath` is used only for error context
/// (pass the file the source came from, or a synthetic label in tests).
CardCompileResult compileCardSource(const std::string& source,
                                    const std::filesystem::path& sourcePath);

/// Result of compiling every `cards/*.dsl` in a project.
struct ProjectCompileResult {
    bool valid = false;
    std::vector<core::CardDefinition> cards;   // parsed cards (source order)
    std::vector<std::filesystem::path> files;  // written JSON paths (cards order)
    std::vector<core::ErrorRecord> errors;

    nlohmann::json toJSON() const;
};

/// Compile every `cards/*.dsl` under `projectPath`, writing `cards/<id>.json`.
///
/// All sources are parsed and validated before anything is written: if any
/// source has an error, no JSON file is touched. Sources are processed in
/// lexicographic filename order, so output is deterministic.
ProjectCompileResult compileProject(const std::filesystem::path& projectPath);

/// Parse and validate every `cards/*.dsl` without writing anything. This is
/// the read-only half of compileProject(), used by approval previews.
ProjectCompileResult compileProjectInMemory(const std::filesystem::path& projectPath);

/// Read-only project compile with in-memory source overrides. Override keys
/// must resolve under `cards/`; matching on-disk sources use the override text
/// and unsaved sources are included as extra files. Used by the language
/// server so unsaved editor buffers participate in project-wide checks
/// (duplicate ids, cross-file diagnostics).
ProjectCompileResult
compileProjectInMemory(const std::filesystem::path& projectPath,
                       const std::map<std::filesystem::path, std::string>& sourceOverrides);

}  // namespace voyabon::dsl

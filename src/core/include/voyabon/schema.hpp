// voyabon-core - exported JSON Schemas for project files (Phase 3, EV-44).
//
// The hand-rolled loaders remain the source of truth for validation. These
// documents are the machine-readable contract for agents and editors: they
// describe the same required fields and bounds as the loader, expressed as
// JSON Schema 2020-12. Cross-file invariants (deck references, unique card
// ids) are enforced by the loader and are not expressible in a per-file schema.
#pragma once

#include <nlohmann/json.hpp>

namespace voyabon::core::schema {

/// JSON Schema (2020-12) for `project.json`.
nlohmann::json projectFile();

/// JSON Schema (2020-12) for one `cards/*.json` definition.
nlohmann::json cardFile();

/// JSON Schema (2020-12) for `match_config.json`.
nlohmann::json matchConfigFile();

/// JSON Schema (2020-12) for one `decks/*.json` list.
nlohmann::json deckFile();

/// JSON Schema (2020-12) for one game-defined effect record. The core only
/// guarantees a non-empty `type` and an object `payload`; the duel layer
/// further constrains it (see `voyabon::duel::schema::duelEffect`).
nlohmann::json effectRecord();

}  // namespace voyabon::core::schema

// voyabon-duel - exported JSON Schemas for the CardForge game layer (EV-44).
//
// The core schema describes game-agnostic project files. This header adds the
// duel-specific `duel.json` contract and the stricter CardForge effect shape,
// then bundles every project-file schema for `voyabon schema` and the MCP
// `get_project_schema` tool.
#pragma once

#include <nlohmann/json.hpp>

namespace voyabon::duel::schema {

/// JSON Schema (2020-12) for `duel.json`.
nlohmann::json duelFile();

/// JSON Schema (2020-12) for one CardForge effect: immediate damage/heal/draw,
/// triggered effects (`trigger`), or continuous modifiers (`continuous`).
nlohmann::json duelEffect();

/// JSON Schema (2020-12) for the optional `campaign.json` document.
nlohmann::json campaignFile();

/// Bundle of every project-file schema under `$defs`: project, card,
/// match_config, deck, effect, duel, duel_effect, campaign.
nlohmann::json projectBundle();

}  // namespace voyabon::duel::schema

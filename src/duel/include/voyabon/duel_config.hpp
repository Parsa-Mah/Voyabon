// voyabon-duel - CardForge duel configuration (game-specific, not core schema).
// Loaded from duel.json next to match_config.json in the project directory.
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/error_record.hpp"
#include "voyabon/project.hpp"

namespace voyabon::duel {

/// Hardening bounds (D-02/D-03 / EV-36). Every bound keeps the value well
/// inside int32 range and rejects absurd/hostile configs before they can reach
/// arithmetic. They are far above real CardForge values.
inline constexpr std::int64_t kMaxDamage = 1'000'000;  // per effect, and per card (sum)
inline constexpr std::uint32_t kMaxHp = 1'000'000;     // starting HP
inline constexpr std::uint32_t kMaxStartingHand = 1'000'000;
inline constexpr std::uint32_t kMaxDrawPerTurn = 1'000'000;
inline constexpr std::uint32_t kMaxMana = 1'000'000;  // starting mana / ramp / cap
inline constexpr std::int32_t kMaxEntityHealth = 1'000'000;  // entity card health / cap

/// Game-specific duel configuration. The core schema stays game-agnostic
/// (manifest + cards + match config + decks); everything duel-specific lives
/// here, validated by the duel layer (EV-08 / EV-24).
///
/// hp            - starting HP per player (>= 1)
/// startingHand  - cards dealt to each player at match init (>= 0)
/// drawPerTurn   - cards drawn after each turn, for the player who just acted (>= 0)
/// startingMana  - mana available on a player's first turn (>= 0)
/// manaPerTurn   - mana ceiling growth per subsequent turn (>= 0; 0 = flat mana)
/// manaCap       - maximum mana ceiling a player can reach (>= 1)
/// deckIds       - deck id per player; index = player index (size == players)
///
/// Mana model (Phase 2): at the start of a player's turn their ceiling is
/// min(startingMana + (turn-1) * manaPerTurn, manaCap) and their pool refills
/// to that ceiling. Playing a card spends its cost; unaffordable cards are not
/// legal actions. Missing mana fields default to 1 / 1 / 10.
struct DuelConfig {
    std::uint32_t hp = 20;
    std::uint32_t startingHand = 4;
    std::uint32_t drawPerTurn = 1;
    std::uint32_t startingMana = 1;
    std::uint32_t manaPerTurn = 1;
    std::uint32_t manaCap = 10;
    std::vector<std::string> deckIds;

    nlohmann::json toJSON() const;
    static std::expected<DuelConfig, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

struct DuelConfigLoadResult {
    bool valid = false;
    std::optional<DuelConfig> config;
    std::vector<core::ErrorRecord> errors;
};

/// Validate a parsed config against the parsed project: deck assignment
/// against deck files (ids exist, counts match), and every card effect being
/// interpretable by the duel layer (known effect types, valid payloads).
/// Returns all errors found (empty = valid).
std::vector<core::ErrorRecord> validateDuelConfig(const core::Project& project,
                                                  const DuelConfig& config);

/// Whether a single effect record is interpretable by the duel layer:
/// immediate "damage"/"heal"/"draw"/"destroy"/"exile"/"discard" (including
/// board entity targets), "trigger" (card_played/turn_start/damage_taken with
/// nested immediate player effects), "continuous" (stat + signed amount +
/// optional player scope), "condition" (closed state check + nested immediate
/// effects), or "keyword" (ward/lifesteal/hexproof). Used by the MCP tools to
/// reject effects the duel layer could not play. Card timing, kind/health,
/// alternative costs, keyword kind rules, and cumulative per-card bounds are
/// enforced by `parseCardEffects` during project validation.
bool duelLayerAcceptsEffect(const core::EffectRecord& effect);

/// Load and validate duel.json. Checks syntax + field ranges, then validates
/// against the parsed project via validateDuelConfig.
DuelConfigLoadResult loadDuelConfig(const std::filesystem::path& path,
                                    const core::Project& project);

}  // namespace voyabon::duel

// voyabon-duel - deterministic AI opponent policies (Phase 17, G-09).
//
// The legacy `chooseAction(state, project)` stays the default greedy policy.
// `chooseAiAction(state, project, policy)` selects an action for the acting
// player with three closed knobs:
//   - difficulty: easy (myopic, deterministic mistakes), normal (greedy with
//     the configured effect weights), hard (bounded lookahead over candidate
//     plays plus one deterministic opponent reply).
//   - personality: aggressive, balanced, defensive (effect-weight bias).
//   - archetype: aggro, midrange, control (deck-plan effect-weight bias; aggro
//     adds a small low-cost-play bonus).
// `AiPolicy{}` (normal / balanced / midrange) is legacy-equivalent: it picks
// the same action as `chooseAction()` for every state. All scoring is integer
// and deterministic; no floats, clocks, or host randomness are used.
#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "voyabon/error_record.hpp"

namespace voyabon::core {
struct Project;
}

namespace voyabon::duel {

struct DuelAction;
struct DuelState;

/// Shared seat convention for interactive play: player 0 is the human and
/// player 1 is the deterministic AI opponent (Phase 17).
inline constexpr int kHumanSeat = 0;
inline constexpr int kOpponentSeat = 1;

enum class AiDifficulty : std::uint8_t { Easy = 0, Normal = 1, Hard = 2 };
enum class AiPersonality : std::uint8_t { Aggressive = 0, Balanced = 1, Defensive = 2 };
enum class AiArchetype : std::uint8_t { Aggro = 0, Midrange = 1, Control = 2 };

/// Complete deterministic AI policy selection for one seat.
struct AiPolicy {
    AiDifficulty difficulty = AiDifficulty::Normal;
    AiPersonality personality = AiPersonality::Balanced;
    AiArchetype archetype = AiArchetype::Midrange;

    /// True for the default (normal / balanced / midrange) policy, which is
    /// required to match legacy `chooseAction()` byte-for-byte.
    bool isLegacyEquivalent() const {
        return difficulty == AiDifficulty::Normal && personality == AiPersonality::Balanced &&
               archetype == AiArchetype::Midrange;
    }

    nlohmann::json toJSON() const;
    /// Strict parser: requires an object with string `difficulty`,
    /// `personality`, and `archetype` fields from the closed vocabularies.
    static std::expected<AiPolicy, core::ErrorRecord> fromJSON(const nlohmann::json& json);

    bool operator==(const AiPolicy&) const = default;
};

/// Stable lowercase names used in JSON and diagnostics.
const char* aiDifficultyName(AiDifficulty difficulty);
const char* aiPersonalityName(AiPersonality personality);
const char* aiArchetypeName(AiArchetype archetype);
std::optional<AiDifficulty> parseAiDifficultyName(const std::string& name);
std::optional<AiPersonality> parseAiPersonalityName(const std::string& name);
std::optional<AiArchetype> parseAiArchetypeName(const std::string& name);

/// Pick the deterministic AI action for the acting player (the main-phase
/// active player, or the priority holder while the stack is non-empty).
/// Returns a legal action from `getLegalActions()`. `AiPolicy{}` returns the
/// exact same action as `chooseAction(state, project)`.
DuelAction chooseAiAction(const DuelState& state, const core::Project& project,
                          const AiPolicy& policy);

}  // namespace voyabon::duel

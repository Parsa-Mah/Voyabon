// voyabon-duel - optional meta-progression campaign document (Phase 15, G-06).
//
// `campaign.json` is an optional project document (format version 1) that
// describes a deterministic, player-side campaign: ordered stages, the cards
// and decks unlocked at the start, and optional per-stage rewards. It never
// changes the duel rules or match seeds; it only feeds the player's profile
// and unlock state. Like `duel.json` it lives next to `project.json` and is
// loaded/validated by the duel layer's shared project session; references to
// cards/decks are checked against the parsed core project.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/error_record.hpp"
#include "voyabon/project.hpp"

namespace voyabon::duel {

/// Current `campaign.json` format version (Phase 15).
inline constexpr std::uint32_t kCampaignFormatVersion = 1;

/// Hardening bounds for untrusted campaign files.
inline constexpr std::size_t kMaxCampaignStages = 256;
inline constexpr std::size_t kMaxCampaignUnlocks = 4096;
inline constexpr std::size_t kMaxCampaignNameBytes = 128;
inline constexpr std::uint64_t kMaxCampaignFileBytes = 4ull << 20;

/// Card and deck ids unlocked by the campaign start or by a stage reward.
/// Arrays are deduplicated and sorted so canonical output is deterministic.
struct CampaignUnlocks {
    std::vector<std::string> cards;
    std::vector<std::string> decks;

    bool empty() const { return cards.empty() && decks.empty(); }
    nlohmann::json toJSON() const;
};

/// One ordered campaign stage. `playerDeckId` is optional (empty means the
/// player's selected deck is used); `opponentDeckId` is required.
struct CampaignStage {
    std::string id;
    std::string name;
    std::string opponentDeckId;
    std::string playerDeckId;
    CampaignUnlocks rewards;

    nlohmann::json toJSON() const;
};

/// Validated campaign definition.
struct CampaignDefinition {
    std::uint32_t formatVersion = kCampaignFormatVersion;
    CampaignUnlocks startingUnlocks;
    std::vector<CampaignStage> stages;

    nlohmann::json toJSON() const;
};

/// Outcome of loading/validating `campaign.json`. `valid` is true and
/// `campaign` is set only when no errors were found.
struct CampaignLoadResult {
    bool valid = false;
    std::optional<CampaignDefinition> campaign;
    std::vector<core::ErrorRecord> errors;
};

/// Load and validate `<projectRoot>/campaign.json` against the parsed project.
/// Never throws: read, parse, shape, and reference failures are structured
/// error records. Callers that treat the file as optional check for existence
/// first (ProjectSession does).
CampaignLoadResult loadCampaignFile(const std::filesystem::path& projectRoot,
                                    const core::Project& project);

}  // namespace voyabon::duel

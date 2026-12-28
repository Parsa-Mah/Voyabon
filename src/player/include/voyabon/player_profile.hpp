// voyabon-player - player profile, match saves, and meta-progression (Phase 15).
//
// Player-side persistence lives outside the project tree (the project documents
// remain read-only to the player): a versioned per-project profile (settings,
// selected decks, completed campaign stages, match stats), a versioned
// in-progress match save with checksum validation, and the unlock resolver for
// the optional `campaign.json` project document. Writes go through the
// platform atomic-write primitives; game state still changes only through
// duel::createDuel/duel::applyAction.
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/ai.hpp"
#include "voyabon/campaign.hpp"
#include "voyabon/duel_config.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/error_record.hpp"
#include "voyabon/project.hpp"

namespace voyabon::player {

inline constexpr std::uint32_t kPlayerProfileFormatVersion = 1;
inline constexpr std::uint32_t kMatchSaveFormatVersion = 1;
inline constexpr const char* kAutosaveSlot = "autosave";
inline constexpr std::uint64_t kMaxProfileBytes = 1ull << 20;
inline constexpr std::uint64_t kMaxMatchSaveBytes = 16ull << 20;
inline constexpr std::size_t kMaxMatchSaveLogEntries = 100'000;
inline constexpr std::size_t kMaxPlayerNameBytes = 64;

/// Presentation settings persisted in the profile. `qualityTier` matches
/// render2d::QualityTier numerically (0 Low, 1 Medium, 2 High) without making
/// the SDL-free player core depend on render2d.
struct PlayerSettings {
    std::uint8_t qualityTier = 1;
    bool showHudHints = true;
    /// Deterministic opponent AI policy (Phase 17, G-09); defaults to the
    /// legacy-equivalent normal/balanced/midrange policy.
    duel::AiPolicy opponentAi;

    nlohmann::json toJSON() const;
    static std::expected<PlayerSettings, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// One profile per project (keyed by project name under the data root).
/// `completedStages` is kept sorted and unique for canonical bytes. Profiles
/// are structurally validated canonical JSON with no checksum field.
struct PlayerProfile {
    std::uint32_t formatVersion = kPlayerProfileFormatVersion;
    std::string projectName;
    std::string playerName = "Player";
    PlayerSettings settings;
    std::string playerDeckId;
    std::string opponentDeckId;
    std::vector<std::string> completedStages;
    std::uint64_t matchesPlayed = 0;
    std::uint64_t matchesWon = 0;
    /// Onboarding progress (Phase 19, G-16). Optional additive field
    /// `progression.tutorial_completed`, omitted at the default false so
    /// existing profile bytes stay unchanged.
    bool tutorialCompleted = false;

    nlohmann::json toJSON() const;
    static std::expected<PlayerProfile, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// Derived unlock state for one project + optional campaign + profile. When
/// there is no campaign document every project card/deck is unlocked.
struct UnlockState {
    bool hasCampaign = false;
    std::vector<std::string> cards;  // sorted unlocked card ids
    std::vector<std::string> decks;  // sorted unlocked deck ids
    std::vector<std::string> completedStages;

    bool isCardUnlocked(const std::string& cardId) const;
    bool isDeckUnlocked(const std::string& deckId) const;
};

UnlockState resolveUnlocks(const core::Project& project, const duel::CampaignDefinition* campaign,
                           const PlayerProfile& profile);

/// A deck is playable when its id is unlocked and every card it references
/// (main deck and sideboard) is unlocked. Without a campaign every valid deck
/// is playable.
bool isDeckPlayable(const core::Project& project, const duel::CampaignDefinition* campaign,
                    const PlayerProfile& profile, const std::string& deckId);

/// True when `stageIndex` is completed or all previous stages are completed
/// (completed stages remain replayable). Returns false for out-of-range indices.
bool isStageUnlocked(const duel::CampaignDefinition& campaign, const PlayerProfile& profile,
                     std::size_t stageIndex);

/// Result of applying one finished match to a profile. Unlocks list newly
/// granted ids (sorted) so adapters can show a reward notice.
struct ProgressionUpdate {
    bool playerWon = false;
    bool stageCompleted = false;
    std::string completedStageId;
    std::vector<std::string> unlockedCards;
    std::vector<std::string> unlockedDecks;
};

/// Apply one finished match exactly once: increments matches played/won, and
/// when a campaign stage was won for the first time marks it complete and
/// reports newly unlocked cards/decks. Never changes duel/project state.
ProgressionUpdate applyMatchOutcome(PlayerProfile& profile, const core::Project& project,
                                    const duel::CampaignDefinition* campaign,
                                    const std::string& stageId, const duel::DuelState& finalState);

/// Canonical FNV-1a 64 fingerprint of the project game content (name, version,
/// match config, cards, and decks) used to bind a save to a compatible project.
std::string projectFingerprintHex(const core::Project& project);

/// Versioned in-progress match save. `toJSON` is canonical; `fromJSON`
/// validates shape, config/state consistency, the state checksum, and the
/// replay log against the saved tick count.
struct MatchSave {
    std::uint32_t formatVersion = kMatchSaveFormatVersion;
    std::string slot;
    std::string projectName;
    std::string projectVersion;
    std::string projectHash;
    std::string campaignStageId;
    duel::DuelConfig config;
    duel::DuelState duel;
    std::vector<duel::ReplayEntry> log;

    nlohmann::json toJSON() const;
    static std::expected<MatchSave, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// Local file store for one project's profile and match saves. The data root
/// defaults to `defaultPlayerDataRoot()` in the player adapter; tests pass a
/// temporary directory. All reads are bounded and all writes are atomic with
/// owner-only permissions.
class PlayerStore {
public:
    static std::expected<PlayerStore, core::ErrorRecord> open(const std::filesystem::path& dataRoot,
                                                              const std::string& projectName);

    const std::filesystem::path& dataRoot() const { return dataRoot_; }
    const std::string& projectName() const { return projectName_; }
    const std::string& projectKey() const { return projectKey_; }

    std::filesystem::path profilePath() const;
    std::filesystem::path savePath(const std::string& slot) const;

    PlayerProfile defaultProfile() const;

    /// Missing profile -> default profile; malformed/newer/oversized files
    /// return structured errors (callers must not silently overwrite them).
    std::expected<PlayerProfile, core::ErrorRecord> loadProfile() const;
    std::expected<void, core::ErrorRecord> saveProfile(const PlayerProfile& profile) const;

    std::expected<void, core::ErrorRecord> saveMatch(const MatchSave& save) const;
    std::expected<MatchSave, core::ErrorRecord> loadMatch(const std::string& slot) const;
    bool hasMatch(const std::string& slot) const;
    std::expected<void, core::ErrorRecord> deleteMatch(const std::string& slot) const;

private:
    PlayerStore(std::filesystem::path dataRoot, std::string projectName, std::string projectKey);

    std::filesystem::path dataRoot_;
    std::string projectName_;
    std::string projectKey_;
};

/// Default per-user player data root: `<user configuration dir>/voyabon/player`.
std::expected<std::filesystem::path, core::ErrorRecord> defaultPlayerDataRoot();

/// Resolve a candidate player data root to a canonical absolute path and
/// reject roots that equal or are contained in `projectRoot` (profile/save
/// files must never be written into the project/package tree).
std::expected<std::filesystem::path, core::ErrorRecord>
resolvePlayerDataRoot(const std::filesystem::path& projectRoot,
                      const std::filesystem::path& dataRoot);

}  // namespace voyabon::player

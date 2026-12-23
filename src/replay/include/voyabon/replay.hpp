// voyabon-replay - the headless replay & simulation backend.
// Milestone 4 (EV-28). Everything here is deterministic: no wall-clock, no
// timestamps, no random ordering. The archive log is an append-only JSONL
// file of one line per event, written by the archive/simulate paths and read
// back by the seek path.
//
// JSONL event schema (one line per event, "type" discriminates):
//   match_start  - format_version, match_id, match_index, seed_hash,
//                  initial_checksum, initial_state
//   checkpoint   - match_id, tick, state_checksum, state (snapshot every N actions)
//   action       - match_id, tick, player, action ("play"|"end_turn"|"pass"),
//                  card_id, instance_id, damage, heal, draw (effect totals),
//                  state_checksum
//   match_end    - match_id, winner, reason, tick, ok, final_checksum,
//                  error_json (if !ok)
//
// Format versioning (D-05 / EV-36 / EV-38): every match_start carries
// "format_version". Logs written before versioning are treated as version 1;
// a log from a newer version is rejected by seekTo with a structured error.
// Version 2 (Phase 2) adds the mana economy: state snapshots carry mana fields
// and old actions may be unaffordable, so version 1 logs are no longer
// replayable and are rejected with a structured error instead of being
// silently reinterpreted. Version 3 (Q-14) adds per-tick state checksums:
// the initial state, every action's post-state, every checkpoint, and the
// final state. Version 4 (EV-124) serializes 64-bit seed_hash values as hex
// strings. Version 5 (Phase 12 P12.2, EV-144) adds the interaction model:
// explicit "pass" priority actions and stack/priority/passes/turn_pending
// fields on non-empty-stack states. Version 6 (Phase 12 P12.3, EV-145) adds
// board entities, the graveyard/exile/discard/sideboard zones, and explicit
// entity-target ids on play actions/stack items. Version 7 (Phase 12 P12.4,
// EV-146) adds the optional play-action "alternative_cost": true marker for
// cards paid with their alternative cost. Versions 2-6 remain readable
// (legacy action vocabulary and states keep their exact encoding/checksums;
// v7 vocabulary in an older declared format is rejected).
// A future version must ship a migration path or a new reader - never
// silently reinterpret an old log.
#pragma once

#include <cstdint>
#include <expected>
#include <fstream>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/duel_config.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/error_record.hpp"
#include "voyabon/project.hpp"

namespace voyabon::replay {

/// State snapshot cadence (actions between checkpoints). Ratified by the user
/// 2026-12-04 (EV-28): every 8 actions.
inline constexpr std::uint64_t kDefaultCheckpointInterval = 8;

/// Current replay-log format version (D-05). A missing format_version on a
/// match_start event means version 1; newer versions are rejected on read.
/// Version 2 (Phase 2) introduced the mana economy; version 3 (Q-14) adds
/// per-tick state checksums; version 4 serializes 64-bit seed_hash values as
/// hex strings in match_start and state snapshots; version 5 (EV-144) adds
/// "pass" actions and stack/priority fields for the interaction model; version
/// 6 (EV-145) adds board/zone state fields and play-action target_id; version
/// 7 (EV-146) adds the optional alternative_cost play-action marker. Version 1
/// logs are not replayable; versions 2-6 remain readable (legacy fields and
/// checksums are unchanged for older logs).
inline constexpr std::uint64_t kReplayFormatVersion = 7;

/// Oldest replay-log format version this build can interpret. Version 1 state
/// snapshots carry no mana fields and its actions assume cost does not gate
/// playability, so seeking into them would be a silent reinterpretation.
/// Version 2 logs are readable; their checksums are recomputed but not
/// verified because they carry none.
inline constexpr std::uint64_t kMinReplayFormatVersion = 2;

/// Deterministic project seed: FNV-1a 64 of the canonical deck contents. This
/// is the default duel seed before per-match derivation.
std::uint64_t projectSeedHash(const voyabon::core::Project& project);

/// Deterministic per-match seed derivation (mass-simulation): mixes the
/// project seed hash with the match index so each match is independent yet
/// reproducible forever. Same inputs -> same output, regardless of scheduling.
std::uint64_t deriveMatchSeed(std::uint64_t projectSeedHash, std::uint32_t matchIndex);

/// Human-readable, deterministic match id (no timestamps, no randomness).
std::string makeMatchId(const std::string& kind, std::uint64_t seedHash, std::uint32_t matchIndex);

// --- Archive log writer ------------------------------------------------------

/// Streaming append-only JSONL writer. Thread-safe: each append takes the
/// lock for a single line, so concurrent matches append their lines in
/// scheduling order (content identical, order not guaranteed).
class JsonlLogWriter {
public:
    explicit JsonlLogWriter(const std::filesystem::path& path);
    ~JsonlLogWriter();

    JsonlLogWriter(const JsonlLogWriter&) = delete;
    JsonlLogWriter& operator=(const JsonlLogWriter&) = delete;

    void appendMatchStart(const std::string& matchId, std::uint32_t matchIndex,
                          std::uint64_t seedHash, const voyabon::duel::DuelState& initialState);
    void appendCheckpoint(const std::string& matchId, std::uint64_t tick,
                          const voyabon::duel::DuelState& state);
    void appendAction(const std::string& matchId, std::uint64_t tick,
                      const voyabon::duel::DuelAction& action,
                      const voyabon::duel::DuelState& before, const voyabon::duel::DuelState& after,
                      const voyabon::duel::CardEffectSummary& effects);
    // Note: `after` is unused (the tick is carried by the event) but kept for
    // symmetry with runAndLogMatch's hook signature.
    void appendMatchEnd(const std::string& matchId, const voyabon::duel::DuelSummary& summary);

    std::uint64_t linesWritten() const { return linesWritten_; }

private:
    std::filesystem::path path_;
    std::ofstream out_;
    std::mutex mutex_;
    std::uint64_t linesWritten_ = 0;

    void writeLine(const nlohmann::json& event);
};

// --- Single-match archive -----------------------------------------------------

/// Outcome of an archived match: the duel summary plus the match id.
struct ArchiveOutcome {
    voyabon::duel::DuelSummary summary;
    std::string matchId;
};

/// Archive the canonical match (like `voyabon run`): runs one match with the
/// deck-derived seed, or with an explicit seed override, and streams all of
/// its events to the JSONL log. Uses matchId = "archive-<seedHash>-0".
/// Returns the match summary + match id; the full archived events live in the
/// log.
ArchiveOutcome archiveMatch(const voyabon::core::Project& project,
                            const voyabon::duel::DuelConfig& config,
                            const std::filesystem::path& logPath,
                            std::optional<std::uint64_t> seedHashOverride = std::nullopt,
                            std::uint64_t checkpointInterval = kDefaultCheckpointInterval);

// --- Match runner -------------------------------------------------------------

/// Run a single match and stream its events to the log. Returns the summary;
/// the events appended are the initial state, a checkpoint every checkpoint
/// interval actions, one action line per applied action, and the match_end
/// line (written even when the match errors out - the resulting log is then a
/// valid, honest record of a crashed/failed match).
voyabon::duel::DuelSummary
runAndLogMatch(const voyabon::core::Project& project, const voyabon::duel::DuelConfig& config,
               const std::string& matchId, std::uint32_t matchIndex, JsonlLogWriter& writer,
               std::uint64_t seedHash,
               std::uint64_t checkpointInterval = kDefaultCheckpointInterval);

// --- Log reader / seek -------------------------------------------------------

/// One match advertised by a JSONL log. `ended` is false for logs that were
/// archived while the match was still running (match_end not yet written).
struct ReplayMatchInfo {
    std::string matchId;
    std::uint32_t matchIndex = 0;
    std::uint64_t seedHash = 0;
    std::uint64_t endTick = 0;
    std::string winner;
    std::string reason;
    bool ok = true;
    bool ended = false;
    std::uint64_t formatVersion = kReplayFormatVersion;

    nlohmann::json toJSON() const;
};

/// List matches in log order-independent form (sorted by match index, then
/// match id). Rejects unsupported/old format versions instead of silently
/// reinterpreting them, matching seekTo.
std::expected<std::vector<ReplayMatchInfo>, voyabon::core::ErrorRecord>
listMatches(const std::vector<nlohmann::json>& events);

/// Read all events from a JSONL log into a vector of parsed JSON objects.
/// Malformed lines (bad JSON) are reported as an error record, not silently
/// skipped - the log is an archival artifact and must be honest.
std::expected<std::vector<nlohmann::json>, voyabon::core::ErrorRecord>
readLog(const std::filesystem::path& path);

// --- Replay diagnosis (Q-14) --------------------------------------------------

/// Deterministic result of verifying one replay log or comparing two matches.
/// `ok` is true when every checked checksum matched (verify) or both matches
/// were identical through their common length (compare). On a mismatch the
/// report identifies the first divergent tick and carries both states/actions
/// plus a stable reason code. All JSON output is deterministic; no timestamps.
struct ReplayDiagnosis {
    bool ok = true;
    bool checksumVerified = false;  // false for v2 logs (no stored checksums)
    std::string mode;               // "verify" | "compare"
    std::string matchId;
    std::string otherMatchId;
    std::uint64_t formatVersion = kReplayFormatVersion;
    std::uint64_t otherFormatVersion = kReplayFormatVersion;
    std::uint64_t ticksCompared = 0;
    std::uint64_t firstDivergentTick = 0;
    std::string reason;  // "none" | "state" | "action" | "length" | "checksum"

    std::string checksumA;  // hex, e.g. "0x..." (empty when unavailable)
    std::string checksumB;
    nlohmann::json stateA;   // both states at the divergence tick (compare)
    nlohmann::json stateB;
    nlohmann::json actionA;  // the actions that produced the divergence (if any)
    nlohmann::json actionB;

    nlohmann::json toJSON() const;
};

/// Verify the stored per-tick checksums of one match. For version 3 logs every
/// match_start/action/checkpoint/match_end checksum is recomputed and
/// compared; the first mismatch is reported as reason "checksum". Version 2
/// logs have no stored checksums, so this replays them deterministically and
/// reports ok=true with checksumVerified=false.
std::expected<ReplayDiagnosis, voyabon::core::ErrorRecord>
verifyReplayChecksums(const std::vector<nlohmann::json>& events,
                      const voyabon::core::Project& project, const std::string& matchId);

/// Compare two matches tick by tick. Actions are compared first (type, card,
/// instance), then the recomputed state checksums. The report names the first
/// divergent tick and includes both states/actions. Matches of different
/// lengths are compared through their common prefix and then reported as
/// reason "length". Both logs are interpreted against the same project; a
/// different build/rules version shows up as a state divergence at the first
/// tick whose checksum differs.
std::expected<ReplayDiagnosis, voyabon::core::ErrorRecord>
compareReplays(const std::vector<nlohmann::json>& eventsA, const voyabon::core::Project& project,
               const std::string& matchIdA, const std::vector<nlohmann::json>& eventsB,
               const std::string& matchIdB);

/// Seek: reconstruct the duel state at targetTick by loading the nearest
/// checkpoint with tick <= targetTick (or the initial state if none) and
/// replaying only the tail actions. Pure with respect to the log events.
/// expected<DuelState, ErrorRecord>: error if the match is missing, the
/// target is beyond the match end, or a replayed action fails.
std::expected<voyabon::duel::DuelState, voyabon::core::ErrorRecord>
seekTo(const std::vector<nlohmann::json>& events, const voyabon::core::Project& project,
       const std::string& matchId, std::uint64_t targetTick);

// --- Mass simulation ----------------------------------------------------------

/// One simulated match's result (deterministic, scheduling-independent).
struct MatchResult {
    std::uint32_t matchIndex = 0;
    std::string matchId;
    std::uint64_t seedHash = 0;
    voyabon::duel::DuelSummary summary;
    std::uint64_t checksum = 0;  // fnv1a64 of the match's resulting JSON
};

struct SimulationResult {
    std::string projectName;
    std::uint32_t matches = 0;
    std::uint32_t jobs = 0;
    std::vector<MatchResult> results;  // index-ordered (scheduling-independent)
    std::uint64_t totalActions = 0;
    bool allOk = true;

    nlohmann::json toJSON() const;
};

/// Run `matches` headless matches in parallel (std::thread, capped by `jobs`;
/// pass jobs = 0 to use hardware_concurrency, 1 for sequential). Each match
/// gets a deterministically derived seed (unless seedHashOverride is set).
/// Optionally streams every match's events into the JSONL log when logPath
/// is given. Aggregate output is scheduling-independent: results are
/// collected by match index, sorted JSON, stable key order.
SimulationResult runSimulation(const voyabon::core::Project& project,
                               const voyabon::duel::DuelConfig& config, std::uint32_t matches,
                               std::uint32_t jobs,
                               const std::optional<std::filesystem::path>& logPath = std::nullopt,
                               std::optional<std::uint64_t> seedHashOverride = std::nullopt,
                               std::uint64_t checkpointInterval = kDefaultCheckpointInterval);

}  // namespace voyabon::replay

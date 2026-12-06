// voyabon-replay - JSONL archive log writer/reader, seeking, mass simulation.
#include "voyabon/replay.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <thread>

#include "voyabon/hash.hpp"
#include "voyabon/rng.hpp"
#include "voyabon/rules.hpp"

namespace voyabon::replay {

namespace {

std::uint64_t projectSeedHash(const core::Project& project) {
    return core::fnv1a64(core::canonicalDeckString(project));
}

}  // namespace

std::uint64_t deriveMatchSeed(std::uint64_t projectSeed, std::uint32_t matchIndex) {
    // Mix the project seed with the match index: same inputs always produce
    // the same output, independent of how or when the match runs.
    std::string key = "matchseed|" + std::to_string(projectSeed) + "|" + std::to_string(matchIndex);
    return core::SplitMix64(core::fnv1a64(key)).next();
}

std::string makeMatchId(const std::string& kind, std::uint64_t seedHash, std::uint32_t matchIndex) {
    std::ostringstream out;
    out << kind << "-" << std::hex << seedHash << "-" << matchIndex;
    return out.str();
}

// --- Archive log writer ------------------------------------------------------

JsonlLogWriter::JsonlLogWriter(const std::filesystem::path& path) : path_(path) {
    if (path_.has_parent_path() && !path_.parent_path().empty()) {
        std::filesystem::create_directories(path_.parent_path());
    }
    out_.open(path_, std::ios::app);
}

JsonlLogWriter::~JsonlLogWriter() {
    if (out_.is_open()) out_.close();
}

void JsonlLogWriter::writeLine(const nlohmann::json& event) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!out_.is_open()) return;
    out_ << event.dump() << "\n";
    out_.flush();
    ++linesWritten_;
}

void JsonlLogWriter::appendMatchStart(const std::string& matchId, std::uint32_t matchIndex,
                                      std::uint64_t seedHash, const duel::DuelState& initialState) {
    nlohmann::json event = nlohmann::json({});
    event["type"] = "match_start";
    event["format_version"] = kReplayFormatVersion;
    event["match_id"] = matchId;
    event["match_index"] = matchIndex;
    event["seed_hash"] = seedHash;
    event["initial_state"] = initialState.toJSON();
    writeLine(event);
}

void JsonlLogWriter::appendCheckpoint(const std::string& matchId, std::uint64_t tick,
                                      const duel::DuelState& state) {
    nlohmann::json event = nlohmann::json({});
    event["type"] = "checkpoint";
    event["match_id"] = matchId;
    event["tick"] = tick;
    event["state"] = state.toJSON();
    writeLine(event);
}

void JsonlLogWriter::appendAction(const std::string& matchId, std::uint64_t tick,
                                  const duel::DuelAction& action, const duel::DuelState& before,
                                  const duel::DuelState&, const duel::CardEffectSummary& effects) {
    nlohmann::json event = nlohmann::json({});
    event["type"] = "action";
    event["match_id"] = matchId;
    event["tick"] = tick;
    const int actor = before.currentPlayer;
    event["player"] = (actor >= 0 && actor < static_cast<int>(before.players.size()))
                          ? before.players[actor].id
                          : "<unknown>";
    event["action"] = (action.type == duel::DuelActionType::PlayCard) ? "play" : "end_turn";
    if (action.type == duel::DuelActionType::PlayCard) {
        event["card_id"] = action.cardId;
        event["instance_id"] = action.instanceId;
    }
    if (effects.damage > 0) event["damage"] = effects.damage;
    if (effects.heal > 0) event["heal"] = effects.heal;
    if (effects.draw > 0) event["draw"] = effects.draw;
    writeLine(event);
}

void JsonlLogWriter::appendMatchEnd(const std::string& matchId, const duel::DuelSummary& summary) {
    nlohmann::json event = nlohmann::json({});
    event["type"] = "match_end";
    event["match_id"] = matchId;
    event["ok"] = summary.ok;
    event["tick"] = summary.state.tickCount;
    event["winner"] = summary.winner;
    event["reason"] = summary.reason;
    writeLine(event);
}

// --- Single-match archive --------------------------------------------------------

replay::ArchiveOutcome archiveMatch(const voyabon::core::Project& project,
                                    const voyabon::duel::DuelConfig& config,
                                    const std::filesystem::path& logPath,
                                    std::optional<std::uint64_t> seedHashOverride,
                                    std::uint64_t checkpointInterval) {
    const std::uint64_t seed = seedHashOverride ? *seedHashOverride : projectSeedHash(project);
    const std::string matchId = makeMatchId("archive", seed, 0);

    // The log is append-only and the match_id derives from the seed, so a
    // second archive of the same match would duplicate it silently. Refuse
    // loudly instead.
    if (std::filesystem::exists(logPath)) {
        auto existing = readLog(logPath);
        if (existing.has_value()) {
            for (const auto& event : *existing) {
                if (event.value("type", std::string{}) == "match_start" &&
                    event.value("match_id", std::string{}) == matchId) {
                    replay::ArchiveOutcome failed;
                    failed.summary.ok = false;
                    failed.summary.error =
                        voyabon::core::ErrorRecord("duplicate-match",
                                                   "match '" + matchId +
                                                       "' already exists in the archive log - "
                                                       "use a different log path",
                                                   nlohmann::json{{"match_id", matchId}});
                    failed.matchId = matchId;
                    return failed;
                }
            }
        }
    }

    replay::ArchiveOutcome outcome;
    outcome.matchId = matchId;
    JsonlLogWriter writer(logPath);
    outcome.summary = runAndLogMatch(project, config, matchId, 0, writer, seed, checkpointInterval);
    return outcome;
}

// --- Match runner --------------------------------------------------------------

voyabon::duel::DuelSummary runAndLogMatch(const voyabon::core::Project& project,
                                          const voyabon::duel::DuelConfig& config,
                                          const std::string& matchId, std::uint32_t matchIndex,
                                          JsonlLogWriter& writer, std::uint64_t seedHash,
                                          std::uint64_t checkpointInterval) {

    // The checkpoint queue waits for the current tick; each onAction hook
    // writes an action line and, when the tick crosses the interval boundary,
    // a checkpoint line. The match_end line is written by the hook at close.
    auto summary = voyabon::duel::runDuel(
        project, config,
        voyabon::duel::DuelRunHook{
            [&](const voyabon::duel::DuelState& initialState) {
                writer.appendMatchStart(matchId, matchIndex, seedHash, initialState);
            },
            [&](const voyabon::duel::DuelAction& action, const voyabon::duel::DuelState& before,
                const voyabon::duel::DuelState& after) {
                const auto effects = (action.type == voyabon::duel::DuelActionType::PlayCard)
                                         ? voyabon::duel::cardEffectSummary(project, action.cardId)
                                         : voyabon::duel::CardEffectSummary{};
                writer.appendAction(matchId, after.tickCount, action, before, after, effects);
                if (checkpointInterval > 0 && after.tickCount % checkpointInterval == 0) {
                    writer.appendCheckpoint(matchId, after.tickCount, after);
                }
            },
            [&](const voyabon::duel::DuelSummary& s) { writer.appendMatchEnd(matchId, s); },
        },
        seedHash);

    return summary;
}

// --- Log reader / seek ---------------------------------------------------------

std::expected<std::vector<nlohmann::json>, voyabon::core::ErrorRecord>
readLog(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        return std::unexpected(voyabon::core::ErrorRecord("invalid-path",
                                                          "cannot open log file: " + path.string(),
                                                          nlohmann::json{{"path", path.string()}}));
    }

    std::vector<nlohmann::json> events;
    std::string line;
    std::uint64_t lineNumber = 0;
    while (std::getline(in, line)) {
        ++lineNumber;
        if (line.empty()) continue;
        nlohmann::json event;
        try {
            event = nlohmann::json::parse(line);
        } catch (...) {
            return std::unexpected(voyabon::core::ErrorRecord(
                "invalid-json", "malformed JSON on log line " + std::to_string(lineNumber),
                nlohmann::json{{"line", lineNumber}}));
        }
        if (!event.is_object()) {
            return std::unexpected(voyabon::core::ErrorRecord(
                "invalid-type", "log line " + std::to_string(lineNumber) + " is not a JSON object",
                nlohmann::json{{"line", lineNumber}}));
        }
        events.push_back(event);
    }
    return events;
}

nlohmann::json ReplayMatchInfo::toJSON() const {
    return nlohmann::json{{"match_id", matchId},       {"match_index", matchIndex},
                          {"seed_hash", seedHash},     {"end_tick", endTick},
                          {"winner", winner},          {"reason", reason},
                          {"ok", ok},                  {"ended", ended},
                          {"format_version", formatVersion}};
}

std::expected<std::vector<ReplayMatchInfo>, voyabon::core::ErrorRecord>
listMatches(const std::vector<nlohmann::json>& events) {
    std::map<std::string, ReplayMatchInfo> byId;
    for (const auto& event : events) {
        const std::string type = event.value("type", std::string{});
        if (type == "match_start") {
            const std::string matchId = event.value("match_id", std::string{});
            if (matchId.empty()) {
                return std::unexpected(voyabon::core::ErrorRecord(
                    "invalid-type", "match_start event has no match_id"));
            }
            if (byId.find(matchId) != byId.end()) {
                return std::unexpected(voyabon::core::ErrorRecord(
                    "duplicate-match", "match_start appears more than once: " + matchId,
                    nlohmann::json{{"match_id", matchId}}));
            }

            std::uint64_t logVersion = 1;
            auto versionIt = event.find("format_version");
            if (versionIt != event.end()) {
                if (!versionIt->is_number_integer() || versionIt->get<std::int64_t>() < 1) {
                    return std::unexpected(voyabon::core::ErrorRecord(
                        "invalid-type", "match_start format_version must be an integer >= 1",
                        nlohmann::json{{"match_id", matchId}}));
                }
                logVersion = static_cast<std::uint64_t>(versionIt->get<std::int64_t>());
            }
            if (logVersion < kMinReplayFormatVersion || logVersion > kReplayFormatVersion) {
                return std::unexpected(voyabon::core::ErrorRecord(
                    "unsupported-format-version",
                    "match '" + matchId + "' uses replay format_version " +
                        std::to_string(logVersion) + " but this build supports " +
                        std::to_string(kMinReplayFormatVersion) + ".." +
                        std::to_string(kReplayFormatVersion),
                    nlohmann::json{{"match_id", matchId}, {"format_version", logVersion}}));
            }

            ReplayMatchInfo info;
            info.matchId = matchId;
            info.matchIndex = event.value("match_index", 0u);
            info.seedHash = event.value("seed_hash", std::uint64_t{0});
            info.formatVersion = logVersion;
            byId.emplace(matchId, std::move(info));
        } else if (type == "match_end") {
            const std::string matchId = event.value("match_id", std::string{});
            auto found = byId.find(matchId);
            if (found == byId.end()) {
                return std::unexpected(voyabon::core::ErrorRecord(
                    "invalid-log", "match_end without a preceding match_start: " + matchId,
                    nlohmann::json{{"match_id", matchId}}));
            }
            found->second.ended = true;
            found->second.endTick = event.value("tick", std::uint64_t{0});
            found->second.winner = event.value("winner", std::string{});
            found->second.reason = event.value("reason", std::string{});
            found->second.ok = event.value("ok", true);
        }
    }

    std::vector<ReplayMatchInfo> matches;
    matches.reserve(byId.size());
    for (auto& [id, info] : byId) matches.push_back(std::move(info));
    std::sort(matches.begin(), matches.end(),
              [](const ReplayMatchInfo& left, const ReplayMatchInfo& right) {
                  if (left.matchIndex != right.matchIndex) {
                      return left.matchIndex < right.matchIndex;
                  }
                  return left.matchId < right.matchId;
              });
    return matches;
}

namespace {

std::vector<const nlohmann::json*> eventsForMatch(const std::vector<nlohmann::json>& events,
                                                  const std::string& matchId) {
    std::vector<const nlohmann::json*> out;
    for (const auto& event : events) {
        auto matchIt = event.find("match_id");
        if (matchIt == event.end() || !matchIt->is_string()) continue;
        if (matchIt->get<std::string>() == matchId) out.push_back(&event);
    }
    return out;
}

std::uint64_t eventTick(const nlohmann::json& event) {
    auto tickIt = event.find("tick");
    if (tickIt == event.end() || !tickIt->is_number_integer()) return 0;
    return static_cast<std::uint64_t>(tickIt->get<std::int64_t>());
}

}  // namespace

std::expected<voyabon::duel::DuelState, voyabon::core::ErrorRecord>
seekTo(const std::vector<nlohmann::json>& events, const voyabon::core::Project& project,
       const std::string& matchId, std::uint64_t targetTick) {
    auto matchEvents = eventsForMatch(events, matchId);
    if (matchEvents.empty()) {
        return std::unexpected(voyabon::core::ErrorRecord("not-found",
                                                          "match not found in log: " + matchId,
                                                          nlohmann::json{{"match_id", matchId}}));
    }

    // Locate the match_start event.
    const nlohmann::json* matchStart = nullptr;
    // Locate the latest checkpoint with tick <= targetTick.
    const nlohmann::json* checkpoint = nullptr;
    std::vector<const nlohmann::json*> actions;
    const nlohmann::json* matchEnd = nullptr;
    for (const auto* event : matchEvents) {
        auto typeIt = event->find("type");
        if (typeIt == event->end() || !typeIt->is_string()) continue;
        const std::string type = typeIt->get<std::string>();
        if (type == "match_start") {
            matchStart = event;
        } else if (type == "checkpoint") {
            if (eventTick(*event) <= targetTick &&
                (checkpoint == nullptr || eventTick(*event) > eventTick(*checkpoint))) {
                checkpoint = event;
            }
        } else if (type == "action") {
            actions.push_back(event);
        } else if (type == "match_end") {
            matchEnd = event;
        }
    }
    if (matchStart == nullptr) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "invalid-state", "match has no match_start event: " + matchId,
            nlohmann::json{{"match_id", matchId}}));
    }

    // Format version (D-05): missing = 1; a newer log is not interpretable.
    std::uint64_t logVersion = 1;
    auto versionIt = matchStart->find("format_version");
    if (versionIt != matchStart->end()) {
        if (!versionIt->is_number_integer() || versionIt->get<std::int64_t>() < 1) {
            return std::unexpected(voyabon::core::ErrorRecord(
                "invalid-type", "match_start format_version must be an integer >= 1",
                nlohmann::json{{"match_id", matchId}}));
        }
        logVersion = static_cast<std::uint64_t>(versionIt->get<std::int64_t>());
    }
    if (logVersion > kReplayFormatVersion) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "unsupported-format-version",
            "match '" + matchId + "' uses replay format_version " + std::to_string(logVersion) +
                " but this build supports " + std::to_string(kReplayFormatVersion),
            nlohmann::json{{"match_id", matchId},
                           {"format_version", logVersion},
                           {"supported", kReplayFormatVersion}}));
    }
    if (logVersion < kMinReplayFormatVersion) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "unsupported-format-version",
            "match '" + matchId + "' uses replay format_version " + std::to_string(logVersion) +
                " which predates the mana economy; "
                "this build replays version " +
                std::to_string(kMinReplayFormatVersion) + " or newer",
            nlohmann::json{{"match_id", matchId},
                           {"format_version", logVersion},
                           {"minimum", kMinReplayFormatVersion}}));
    }

    if (matchEnd == nullptr) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "invalid-state", "match has no match_end event (incomplete log?): " + matchId,
            nlohmann::json{{"match_id", matchId}}));
    }
    const std::uint64_t endTick = eventTick(*matchEnd);
    if (targetTick > endTick) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "out-of-range",
            "target tick " + std::to_string(targetTick) + " is beyond match end (tick " +
                std::to_string(endTick) + "): " + matchId,
            nlohmann::json{{"target_tick", targetTick}, {"end_tick", endTick}}));
    }

    // Starting state: nearest checkpoint at or below the target, else initial.
    duel::DuelState state;
    std::uint64_t startTick = 0;
    if (checkpoint != nullptr) {
        auto parsed = duel::DuelState::fromJSON((*checkpoint)["state"]);
        if (!parsed.has_value()) return std::unexpected(parsed.error());
        state = *parsed;
        startTick = eventTick(*checkpoint);
    } else {
        auto parsed = duel::DuelState::fromJSON((*matchStart)["initial_state"]);
        if (!parsed.has_value()) return std::unexpected(parsed.error());
        state = *parsed;
        startTick = 0;
    }

    // Replay the tail actions from startTick+1 up to targetTick.
    for (const auto* action : actions) {
        const std::uint64_t tick = eventTick(*action);
        if (tick <= startTick || tick > targetTick) continue;

        auto typeIt = action->find("action");
        auto actionType =
            (typeIt != action->end() && typeIt->is_string() && typeIt->get<std::string>() == "play")
                ? duel::DuelActionType::PlayCard
                : duel::DuelActionType::EndTurn;
        duel::DuelAction duelAction;
        duelAction.type = actionType;
        if (actionType == duel::DuelActionType::PlayCard) {
            auto cardIt = action->find("card_id");
            auto instanceIt = action->find("instance_id");
            if (cardIt == action->end() || !cardIt->is_string() || instanceIt == action->end() ||
                !instanceIt->is_number_integer()) {
                return std::unexpected(voyabon::core::ErrorRecord(
                    "invalid-type", "action event missing card_id/instance_id",
                    nlohmann::json{{"tick", tick}}));
            }
            duelAction.cardId = cardIt->get<std::string>();
            duelAction.instanceId = static_cast<std::uint32_t>(instanceIt->get<std::int64_t>());
        }

        auto next = duel::applyAction(state, duelAction, project);
        if (!next.has_value()) return std::unexpected(next.error());
        state = *next;
    }

    if (state.tickCount != targetTick) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "invalid-state",
            "replayed state tick (" + std::to_string(state.tickCount) + ") != target tick (" +
                std::to_string(targetTick) + ")",
            nlohmann::json{{"target_tick", targetTick}, {"state_tick", state.tickCount}}));
    }

    return state;
}

// --- Mass simulation ----------------------------------------------------------

namespace {

MatchResult runOneMatch(const core::Project& project, const duel::DuelConfig& config,
                        std::uint32_t matchIndex, const std::string& matchId,
                        std::optional<std::uint64_t> seedHashOverride, JsonlLogWriter* writer,
                        std::uint64_t checkpointInterval) {
    const std::uint64_t projectSeed = projectSeedHash(project);
    const std::uint64_t seed =
        seedHashOverride ? *seedHashOverride : deriveMatchSeed(projectSeed, matchIndex);

    auto summary = writer != nullptr ? runAndLogMatch(project, config, matchId, matchIndex, *writer,
                                                      seed, checkpointInterval)
                                     : duel::runDuel(project, config, duel::DuelRunHook{}, seed);

    // Even without a log, the match is deterministic given the seed.
    std::string dump = summary.toJSON().dump();
    MatchResult result;
    result.matchIndex = matchIndex;
    result.matchId = matchId;
    result.seedHash = seed;
    result.summary = summary;
    result.checksum = core::fnv1a64(dump);
    return result;
}

}  // namespace

SimulationResult runSimulation(const core::Project& project, const duel::DuelConfig& config,
                               std::uint32_t matches, std::uint32_t jobs,
                               const std::optional<std::filesystem::path>& logPath,
                               std::optional<std::uint64_t> seedHashOverride,
                               std::uint64_t checkpointInterval) {

    std::uint32_t safeJobs = jobs == 0 ? std::thread::hardware_concurrency() : jobs;
    if (safeJobs == 0) safeJobs = 1;
    const std::uint32_t effectiveJobs = matches == 0 ? 1 : std::min(safeJobs, matches);

    // One writer shared by all workers; every append takes the lock for a
    // single line. Workers run concurrently, so lines from different matches
    // interleave arbitrarily and a single match's lines are NOT contiguous
    // (order is scheduling-dependent by design; content is deterministic, and
    // readers filter by match_id).
    std::optional<JsonlLogWriter> writer;
    if (logPath.has_value()) {
        writer.emplace(*logPath);
    }

    SimulationResult result;
    result.projectName = project.name;
    result.matches = matches;
    result.jobs = effectiveJobs;
    result.results.resize(matches);

    // Per-worker accumulators (D-01): workers must not write shared aggregate
    // counters. `result.results[i]` is safe because each index is owned by
    // exactly one worker. `std::vector<char>` is intentional - std::vector<bool>
    // is bit-packed and not safe for concurrent element writes.
    std::vector<std::uint64_t> localActions(effectiveJobs, 0);
    std::vector<char> localOk(effectiveJobs, 1);

    auto worker = [&](std::uint32_t jobId) {
        for (std::uint32_t i = jobId; i < matches; i += effectiveJobs) {
            const std::uint64_t projectSeed = projectSeedHash(project);
            const std::uint64_t seed =
                seedHashOverride ? *seedHashOverride : deriveMatchSeed(projectSeed, i);
            const std::string matchId = makeMatchId("sim", seed, i);
            result.results[i] =
                runOneMatch(project, config, i, matchId, seedHashOverride,
                            writer.has_value() ? &*writer : nullptr, checkpointInterval);
            if (!result.results[i].summary.ok) localOk[jobId] = 0;
            localActions[jobId] += result.results[i].summary.replay.size();
        }
    };

    std::vector<std::thread> threads;
    for (std::uint32_t jobId = 0; jobId < effectiveJobs; ++jobId) {
        threads.emplace_back(worker, jobId);
    }
    for (auto& t : threads)
        t.join();

    // Reduce after join: integer sum + boolean AND are commutative, so the
    // aggregate is identical regardless of scheduling.
    for (std::uint32_t jobId = 0; jobId < effectiveJobs; ++jobId) {
        result.totalActions += localActions[jobId];
        if (!localOk[jobId]) result.allOk = false;
    }

    return result;
}

// --- SimulationResult serialization ------------------------------------------

nlohmann::json SimulationResult::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["project"] = projectName;
    json["matches"] = matches;
    json["jobs"] = jobs;
    json["ok"] = allOk;
    json["total_actions"] = totalActions;

    std::map<std::string, std::uint32_t> winnerDist;
    std::map<std::string, std::uint32_t> reasonDist;
    for (const auto& r : results) {
        ++winnerDist[r.summary.winner];
        if (!r.summary.reason.empty()) ++reasonDist[r.summary.reason];
    }
    nlohmann::json winners = nlohmann::json({});
    for (auto& [winner, count] : winnerDist)
        winners[winner] = count;
    nlohmann::json reasons = nlohmann::json({});
    for (auto& [reason, count] : reasonDist)
        reasons[reason] = count;
    json["winner_distribution"] = winners;
    json["reason_distribution"] = reasons;

    nlohmann::json checksums = nlohmann::json::array();
    for (const auto& r : results) {
        checksums.push_back(r.checksum);
    }
    json["match_checksums"] = checksums;

    return json;
}

}  // namespace voyabon::replay

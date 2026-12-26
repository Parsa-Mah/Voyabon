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

nlohmann::json fieldContext(nlohmann::json context, const char* field) {
    if (!context.is_object()) context = nlohmann::json::object();
    context["field"] = field;
    return context;
}

std::optional<std::uint64_t> unsignedValue(const nlohmann::json& value) {
    if (value.is_number_unsigned()) return value.get<std::uint64_t>();
    if (value.is_number_integer()) {
        const auto signedValue = value.get<std::int64_t>();
        if (signedValue >= 0) return static_cast<std::uint64_t>(signedValue);
    }
    return std::nullopt;
}

std::expected<std::string, core::ErrorRecord>
optionalStringField(const nlohmann::json& object, const char* field, std::string fallback,
                    nlohmann::json context) {
    auto it = object.find(field);
    if (it == object.end()) return fallback;
    if (!it->is_string()) {
        return std::unexpected(core::ErrorRecord(
            "invalid-type",
            std::string("replay field '") + field + "' must be a string",
            fieldContext(std::move(context), field)));
    }
    return it->get<std::string>();
}

std::expected<std::uint64_t, core::ErrorRecord>
optionalUintField(const nlohmann::json& object, const char* field, std::uint64_t fallback,
                  nlohmann::json context) {
    auto it = object.find(field);
    if (it == object.end()) return fallback;
    const auto parsed = unsignedValue(*it);
    if (!parsed.has_value()) {
        return std::unexpected(core::ErrorRecord(
            "invalid-type",
            std::string("replay field '") + field + "' must be a non-negative integer",
            fieldContext(std::move(context), field)));
    }
    return *parsed;
}

std::expected<std::uint64_t, core::ErrorRecord>
optionalSeedHashField(const nlohmann::json& object, const char* field, std::uint64_t fallback,
                      nlohmann::json context) {
    auto it = object.find(field);
    if (it == object.end()) return fallback;
    if (it->is_string()) {
        const auto parsed = core::hashFromHex(it->get<std::string>());
        if (parsed.has_value()) return *parsed;
        return std::unexpected(core::ErrorRecord(
            "invalid-type",
            std::string("replay field '") + field +
                "' must be a 16-digit hex string or non-negative integer",
            fieldContext(std::move(context), field)));
    }
    const auto parsed = unsignedValue(*it);
    if (!parsed.has_value()) {
        return std::unexpected(core::ErrorRecord(
            "invalid-type",
            std::string("replay field '") + field +
                "' must be a hex string or non-negative integer",
            fieldContext(std::move(context), field)));
    }
    return *parsed;
}

std::expected<bool, core::ErrorRecord> optionalBoolField(const nlohmann::json& object,
                                                         const char* field, bool fallback,
                                                         nlohmann::json context) {
    auto it = object.find(field);
    if (it == object.end()) return fallback;
    if (!it->is_boolean()) {
        return std::unexpected(core::ErrorRecord(
            "invalid-type",
            std::string("replay field '") + field + "' must be a boolean",
            fieldContext(std::move(context), field)));
    }
    return it->get<bool>();
}

/// Preflight an action event against the log's declared format version. This
/// runs for every action (listMatches, seekTo at any tick, verify, compare) so
/// newer vocabulary in an older declared format is rejected even when the
/// action would not be decoded for the requested tick.
std::expected<void, core::ErrorRecord>
validateActionVocabulary(const nlohmann::json& event, std::uint64_t formatVersion) {
    if (!event.is_object()) return {};
    std::uint64_t tick = 0;
    auto tickIt = event.find("tick");
    if (tickIt != event.end()) tick = unsignedValue(*tickIt).value_or(0);
    auto typeIt = event.find("action");
    if (typeIt != event.end() && !typeIt->is_string()) return {};
    const std::string actionName =
        typeIt != event.end() ? typeIt->get<std::string>() : std::string{"end_turn"};
    if (actionName == "pass" && formatVersion < 5) {
        return std::unexpected(core::ErrorRecord(
            "unsupported-format-version",
            "action 'pass' requires replay format_version 5 (log declares " +
                std::to_string(formatVersion) + ")",
            nlohmann::json{{"tick", tick},
                           {"format_version", formatVersion},
                           {"supported", kReplayFormatVersion}}));
    }
    if (const auto targetIt = event.find("target_id"); targetIt != event.end()) {
        if (formatVersion < 6) {
            return std::unexpected(core::ErrorRecord(
                "unsupported-format-version",
                "action 'target_id' requires replay format_version 6 (log declares " +
                    std::to_string(formatVersion) + ")",
                nlohmann::json{{"tick", tick},
                               {"format_version", formatVersion},
                               {"supported", kReplayFormatVersion}}));
        }
        if (actionName != "play") {
            return std::unexpected(core::ErrorRecord(
                "invalid-type", "only play actions may carry 'target_id'",
                fieldContext(nlohmann::json{{"tick", tick}}, "target_id")));
        }
        const auto target = unsignedValue(*targetIt);
        if (!target.has_value() || *target > 0xFFFFFFFFull) {
            return std::unexpected(core::ErrorRecord(
                "invalid-type",
                "action field 'target_id' must be an integer in uint32 range",
                fieldContext(nlohmann::json{{"tick", tick}}, "target_id")));
        }
    }
    if (formatVersion < 6) {
        for (const char* field : {"entity_damage", "entity_heal", "destroy", "exile",
                                  "discard"}) {
            if (!event.contains(field)) continue;
            return std::unexpected(core::ErrorRecord(
                "unsupported-format-version",
                std::string("action '") + field +
                    "' requires replay format_version 6 (log declares " +
                    std::to_string(formatVersion) + ")",
                nlohmann::json{{"tick", tick},
                               {"format_version", formatVersion},
                               {"supported", kReplayFormatVersion}}));
        }
    }
    auto alternativeIt = event.find("alternative_cost");
    if (alternativeIt != event.end()) {
        if (formatVersion < 7) {
            return std::unexpected(core::ErrorRecord(
                "unsupported-format-version",
                "action 'alternative_cost' requires replay format_version 7 (log declares " +
                    std::to_string(formatVersion) + ")",
                nlohmann::json{{"tick", tick},
                               {"format_version", formatVersion},
                               {"supported", kReplayFormatVersion}}));
        }
        if (!alternativeIt->is_boolean()) {
            return std::unexpected(core::ErrorRecord(
                "invalid-type", "action field 'alternative_cost' must be a boolean",
                fieldContext(nlohmann::json{{"tick", tick}}, "alternative_cost")));
        }
        if (actionName != "play") {
            return std::unexpected(core::ErrorRecord(
                "invalid-type", "only play actions may carry 'alternative_cost'",
                fieldContext(nlohmann::json{{"tick", tick}}, "alternative_cost")));
        }
    }
    return {};
}

}  // namespace

std::uint64_t projectSeedHash(const core::Project& project) {
    return core::fnv1a64(core::canonicalDeckString(project));
}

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
    out_.open(path_, std::ios::app | std::ios::binary);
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
    event["seed_hash"] = core::formatHashHex(seedHash);
    event["initial_checksum"] = duel::stateChecksumHex(initialState);
    event["initial_state"] = initialState.toJSON();
    writeLine(event);
}

void JsonlLogWriter::appendCheckpoint(const std::string& matchId, std::uint64_t tick,
                                      const duel::DuelState& state) {
    nlohmann::json event = nlohmann::json({});
    event["type"] = "checkpoint";
    event["match_id"] = matchId;
    event["tick"] = tick;
    event["state_checksum"] = duel::stateChecksumHex(state);
    event["state"] = state.toJSON();
    writeLine(event);
}

void JsonlLogWriter::appendAction(const std::string& matchId, std::uint64_t tick,
                                  const duel::DuelAction& action, const duel::DuelState& before,
                                  const duel::DuelState& after,
                                  const duel::CardEffectSummary& effects) {
    nlohmann::json event = nlohmann::json({});
    event["type"] = "action";
    event["match_id"] = matchId;
    event["tick"] = tick;
    const int actor = duel::actingPlayerIndex(before);
    event["player"] = (actor >= 0 && actor < static_cast<int>(before.players.size()))
                          ? before.players[actor].id
                          : "<unknown>";
    if (action.type == duel::DuelActionType::PlayCard) {
        event["action"] = "play";
    } else if (action.type == duel::DuelActionType::PassPriority) {
        event["action"] = "pass";
    } else {
        event["action"] = "end_turn";
    }
    if (action.type == duel::DuelActionType::PlayCard) {
        event["card_id"] = action.cardId;
        event["instance_id"] = action.instanceId;
        if (action.targetInstanceId != 0) event["target_id"] = action.targetInstanceId;
        if (action.alternativeCost) event["alternative_cost"] = true;
    }
    if (effects.damage > 0) event["damage"] = effects.damage;
    if (effects.heal > 0) event["heal"] = effects.heal;
    if (effects.draw > 0) event["draw"] = effects.draw;
    if (effects.entityDamage > 0) event["entity_damage"] = effects.entityDamage;
    if (effects.entityHeal > 0) event["entity_heal"] = effects.entityHeal;
    if (effects.destroy > 0) event["destroy"] = effects.destroy;
    if (effects.exile > 0) event["exile"] = effects.exile;
    if (effects.discard > 0) event["discard"] = effects.discard;
    event["state_checksum"] = duel::stateChecksumHex(after);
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
    event["final_checksum"] = duel::stateChecksumHex(summary.state);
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
                auto typeIt = event.find("type");
                auto idIt = event.find("match_id");
                if (typeIt != event.end() && typeIt->is_string() &&
                    typeIt->get<std::string>() == "match_start" && idIt != event.end() &&
                    idIt->is_string() && idIt->get<std::string>() == matchId) {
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
    std::ifstream in(path, std::ios::binary);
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
                          {"seed_hash", core::formatHashHex(seedHash)},
                          {"end_tick", endTick},
                          {"winner", winner},          {"reason", reason},
                          {"ok", ok},                  {"ended", ended},
                          {"format_version", formatVersion}};
}

std::expected<std::vector<ReplayMatchInfo>, voyabon::core::ErrorRecord>
listMatches(const std::vector<nlohmann::json>& events) {
    std::map<std::string, ReplayMatchInfo> byId;
    for (const auto& event : events) {
        if (!event.is_object()) {
            return std::unexpected(voyabon::core::ErrorRecord(
                "invalid-type", "replay event must be a JSON object"));
        }
        auto typeIt = event.find("type");
        if (typeIt == event.end()) continue;
        if (!typeIt->is_string()) {
            return std::unexpected(voyabon::core::ErrorRecord(
                "invalid-type", "replay field 'type' must be a string",
                nlohmann::json{{"field", "type"}}));
        }
        const std::string type = typeIt->get<std::string>();
        if (type == "match_start") {
            auto matchIt = event.find("match_id");
            if (matchIt == event.end() || !matchIt->is_string() ||
                matchIt->get<std::string>().empty()) {
                return std::unexpected(voyabon::core::ErrorRecord(
                    "invalid-type", "match_start event has no match_id",
                    nlohmann::json{{"field", "match_id"}}));
            }
            const std::string matchId = matchIt->get<std::string>();
            if (byId.find(matchId) != byId.end()) {
                return std::unexpected(voyabon::core::ErrorRecord(
                    "duplicate-match", "match_start appears more than once: " + matchId,
                    nlohmann::json{{"match_id", matchId}}));
            }

            std::uint64_t logVersion = 1;
            auto versionIt = event.find("format_version");
            if (versionIt != event.end()) {
                const auto parsedVersion = unsignedValue(*versionIt);
                if (!parsedVersion.has_value() || *parsedVersion < 1) {
                    return std::unexpected(voyabon::core::ErrorRecord(
                        "invalid-type", "match_start format_version must be an integer >= 1",
                        fieldContext(nlohmann::json{{"match_id", matchId}}, "format_version")));
                }
                logVersion = *parsedVersion;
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

            const nlohmann::json context{{"match_id", matchId}};
            auto matchIndex = optionalUintField(event, "match_index", 0, context);
            if (!matchIndex.has_value()) return std::unexpected(matchIndex.error());
            if (*matchIndex > 0xFFFFFFFFull) {
                return std::unexpected(voyabon::core::ErrorRecord(
                    "out-of-range", "replay field 'match_index' exceeds uint32 range",
                    fieldContext(context, "match_index")));
            }
            auto seedHash = optionalSeedHashField(event, "seed_hash", 0, context);
            if (!seedHash.has_value()) return std::unexpected(seedHash.error());

            ReplayMatchInfo info;
            info.matchId = matchId;
            info.matchIndex = static_cast<std::uint32_t>(*matchIndex);
            info.seedHash = *seedHash;
            info.formatVersion = logVersion;
            byId.emplace(matchId, std::move(info));
        } else if (type == "match_end") {
            std::string matchId;
            auto matchIt = event.find("match_id");
            if (matchIt != event.end()) {
                if (!matchIt->is_string()) {
                    return std::unexpected(voyabon::core::ErrorRecord(
                        "invalid-type", "match_end field 'match_id' must be a string",
                        nlohmann::json{{"field", "match_id"}}));
                }
                matchId = matchIt->get<std::string>();
            }
            auto found = byId.find(matchId);
            if (found == byId.end()) {
                return std::unexpected(voyabon::core::ErrorRecord(
                    "invalid-log", "match_end without a preceding match_start: " + matchId,
                    nlohmann::json{{"match_id", matchId}}));
            }
            const nlohmann::json context{{"match_id", matchId}};
            auto tick = optionalUintField(event, "tick", 0, context);
            if (!tick.has_value()) return std::unexpected(tick.error());
            auto winner = optionalStringField(event, "winner", "", context);
            if (!winner.has_value()) return std::unexpected(winner.error());
            auto reason = optionalStringField(event, "reason", "", context);
            if (!reason.has_value()) return std::unexpected(reason.error());
            auto ok = optionalBoolField(event, "ok", true, context);
            if (!ok.has_value()) return std::unexpected(ok.error());
            found->second.ended = true;
            found->second.endTick = *tick;
            found->second.winner = *winner;
            found->second.reason = *reason;
            found->second.ok = *ok;
        }
    }

    // Reject version-gated action vocabulary in older declared formats even
    // though listMatches does not otherwise decode action payloads.
    for (const auto& event : events) {
        if (!event.is_object()) continue;
        auto typeIt = event.find("type");
        if (typeIt == event.end() || !typeIt->is_string() ||
            typeIt->get<std::string>() != "action") {
            continue;
        }
        auto matchIt = event.find("match_id");
        if (matchIt == event.end() || !matchIt->is_string()) continue;
        auto found = byId.find(matchIt->get<std::string>());
        if (found == byId.end()) continue;
        auto check = validateActionVocabulary(event, found->second.formatVersion);
        if (!check.has_value()) return std::unexpected(check.error());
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
    if (tickIt == event.end()) return 0;
    return unsignedValue(*tickIt).value_or(0);
}

}  // namespace

namespace {

std::expected<std::uint64_t, voyabon::core::ErrorRecord>
formatVersionOf(const nlohmann::json& matchStart, const std::string& matchId) {
    std::uint64_t logVersion = 1;
    auto versionIt = matchStart.find("format_version");
    if (versionIt != matchStart.end()) {
        const auto parsed = unsignedValue(*versionIt);
        if (!parsed.has_value() || *parsed < 1) {
            return std::unexpected(voyabon::core::ErrorRecord(
                "invalid-type", "match_start format_version must be an integer >= 1",
                fieldContext(nlohmann::json{{"match_id", matchId}}, "format_version")));
        }
        logVersion = *parsed;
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
    return logVersion;
}

bool containsInteractionStateFields(const nlohmann::json& state) {
    if (!state.is_object()) return false;
    return state.contains("stack") || state.contains("priority_player") ||
           state.contains("passes") || state.contains("turn_pending");
}

/// P12.3 (replay v6) state vocabulary: board entities, scoped card zones, and
/// stack item target ids. Older declared formats must reject these instead of
/// silently reinterpreting them.
bool containsZoneStateFields(const nlohmann::json& state) {
    if (!state.is_object()) return false;
    auto playersIt = state.find("players");
    if (playersIt != state.end() && playersIt->is_array()) {
        for (const auto& player : *playersIt) {
            if (!player.is_object()) continue;
            if (player.contains("board") || player.contains("graveyard") ||
                player.contains("exile") || player.contains("discard") ||
                player.contains("sideboard")) {
                return true;
            }
        }
    }
    auto stackIt = state.find("stack");
    if (stackIt != state.end() && stackIt->is_array()) {
        for (const auto& item : *stackIt) {
            if (item.is_object() && item.contains("target_id")) return true;
        }
    }
    return false;
}

std::expected<duel::DuelAction, voyabon::core::ErrorRecord>
decodeActionEvent(const nlohmann::json& event, std::uint64_t formatVersion) {
    if (auto vocabulary = validateActionVocabulary(event, formatVersion);
        !vocabulary.has_value()) {
        return std::unexpected(vocabulary.error());
    }
    auto typeIt = event.find("action");
    const std::uint64_t tick = eventTick(event);
    duel::DuelAction action;
    if (typeIt != event.end() && !typeIt->is_string()) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "invalid-type", "action field 'action' must be a string",
            fieldContext(nlohmann::json{{"tick", tick}}, "action")));
    }
    const std::string actionName =
        typeIt != event.end() ? typeIt->get<std::string>() : std::string{"end_turn"};
    if (actionName == "pass" && formatVersion < 5) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "unsupported-format-version",
            "action 'pass' requires replay format_version 5 (log declares " +
                std::to_string(formatVersion) + ")",
            nlohmann::json{{"tick", tick},
                           {"format_version", formatVersion},
                           {"supported", kReplayFormatVersion}}));
    }
    if (actionName == "play") {
        action.type = duel::DuelActionType::PlayCard;
    } else if (actionName == "pass") {
        action.type = duel::DuelActionType::PassPriority;
    } else {
        action.type = duel::DuelActionType::EndTurn;
    }
    if (action.type == duel::DuelActionType::PlayCard) {
        auto cardIt = event.find("card_id");
        auto instanceIt = event.find("instance_id");
        if (cardIt == event.end() || !cardIt->is_string() || instanceIt == event.end() ||
            !instanceIt->is_number_integer()) {
            return std::unexpected(voyabon::core::ErrorRecord(
                "invalid-type", "action event missing card_id/instance_id",
                nlohmann::json{{"tick", tick}}));
        }
        const auto instance = unsignedValue(*instanceIt);
        if (!instance.has_value() || *instance > 0xFFFFFFFFull) {
            return std::unexpected(voyabon::core::ErrorRecord(
                "invalid-type", "action field 'instance_id' must be an integer in uint32 range",
                fieldContext(nlohmann::json{{"tick", tick}}, "instance_id")));
        }
        action.cardId = cardIt->get<std::string>();
        action.instanceId = static_cast<std::uint32_t>(*instance);
        auto targetIt = event.find("target_id");
        if (targetIt != event.end()) {
            if (formatVersion < 6) {
                return std::unexpected(voyabon::core::ErrorRecord(
                    "unsupported-format-version",
                    "action 'target_id' requires replay format_version 6 (log declares " +
                        std::to_string(formatVersion) + ")",
                    nlohmann::json{{"tick", tick},
                                   {"format_version", formatVersion},
                                   {"supported", kReplayFormatVersion}}));
            }
            const auto target = unsignedValue(*targetIt);
            if (!target.has_value() || *target > 0xFFFFFFFFull) {
                return std::unexpected(voyabon::core::ErrorRecord(
                    "invalid-type",
                    "action field 'target_id' must be an integer in uint32 range",
                    fieldContext(nlohmann::json{{"tick", tick}}, "target_id")));
            }
            action.targetInstanceId = static_cast<std::uint32_t>(*target);
        }
        auto alternativeIt = event.find("alternative_cost");
        if (alternativeIt != event.end()) {
            if (formatVersion < 7) {
                return std::unexpected(voyabon::core::ErrorRecord(
                    "unsupported-format-version",
                    "action 'alternative_cost' requires replay format_version 7 (log declares " +
                        std::to_string(formatVersion) + ")",
                    nlohmann::json{{"tick", tick},
                                   {"format_version", formatVersion},
                                   {"supported", kReplayFormatVersion}}));
            }
            if (!alternativeIt->is_boolean()) {
                return std::unexpected(voyabon::core::ErrorRecord(
                    "invalid-type", "action field 'alternative_cost' must be a boolean",
                    fieldContext(nlohmann::json{{"tick", tick}}, "alternative_cost")));
            }
            action.alternativeCost = alternativeIt->get<bool>();
        }
    } else if (event.contains("target_id")) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "invalid-type", "only play actions may carry 'target_id'",
            fieldContext(nlohmann::json{{"tick", tick}}, "target_id")));
    } else if (event.contains("alternative_cost")) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "invalid-type", "only play actions may carry 'alternative_cost'",
            fieldContext(nlohmann::json{{"tick", tick}}, "alternative_cost")));
    }
    return action;
}

std::expected<std::string, voyabon::core::ErrorRecord>
actionIdentity(const nlohmann::json& event) {
    const nlohmann::json context{{"tick", eventTick(event)}};
    auto actionIt = event.find("action");
    std::string actionKind = "end_turn";
    if (actionIt != event.end()) {
        if (!actionIt->is_string()) {
            return std::unexpected(voyabon::core::ErrorRecord(
                "invalid-type", "action field 'action' must be a string",
                fieldContext(context, "action")));
        }
        actionKind = actionIt->get<std::string>();
    }
    if (actionKind == "pass") return std::string("pass");
    if (actionKind != "play") return std::string("end_turn");

    auto cardIt = event.find("card_id");
    if (cardIt == event.end() || !cardIt->is_string()) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "invalid-type", "action event missing card_id/instance_id",
            fieldContext(context, "card_id")));
    }
    auto instanceIt = event.find("instance_id");
    const auto instance =
        instanceIt == event.end() ? std::nullopt : unsignedValue(*instanceIt);
    if (!instance.has_value() || *instance > 0xFFFFFFFFull) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "invalid-type", "action field 'instance_id' must be an integer in uint32 range",
            fieldContext(context, "instance_id")));
    }
    std::string identity =
        "play|" + cardIt->get<std::string>() + "|" + std::to_string(*instance);
    auto targetIt = event.find("target_id");
    if (targetIt != event.end()) {
        const auto target = unsignedValue(*targetIt);
        if (!target.has_value() || *target > 0xFFFFFFFFull) {
            return std::unexpected(voyabon::core::ErrorRecord(
                "invalid-type", "action field 'target_id' must be an integer in uint32 range",
                fieldContext(context, "target_id")));
        }
        if (*target != 0) identity += "|target|" + std::to_string(*target);
    }
    auto alternativeIt = event.find("alternative_cost");
    if (alternativeIt != event.end()) {
        if (!alternativeIt->is_boolean()) {
            return std::unexpected(voyabon::core::ErrorRecord(
                "invalid-type", "action field 'alternative_cost' must be a boolean",
                fieldContext(context, "alternative_cost")));
        }
        if (alternativeIt->get<bool>()) identity += "|alt";
    }
    return identity;
}

struct MatchView {
    const nlohmann::json* matchStart = nullptr;
    const nlohmann::json* matchEnd = nullptr;
    std::vector<const nlohmann::json*> actions;
    std::vector<const nlohmann::json*> checkpoints;
    std::uint64_t formatVersion = 1;
    std::uint64_t endTick = 0;
    duel::DuelState initialState;
};

std::expected<MatchView, voyabon::core::ErrorRecord>
collectMatch(const std::vector<nlohmann::json>& events, const std::string& matchId,
             bool requireEnd) {
    auto matchEvents = eventsForMatch(events, matchId);
    if (matchEvents.empty()) {
        return std::unexpected(voyabon::core::ErrorRecord("not-found",
                                                          "match not found in log: " + matchId,
                                                          nlohmann::json{{"match_id", matchId}}));
    }

    MatchView view;
    const nlohmann::json context{{"match_id", matchId}};
    for (const auto* event : matchEvents) {
        auto typeIt = event->find("type");
        if (typeIt == event->end()) continue;
        if (!typeIt->is_string()) {
            return std::unexpected(voyabon::core::ErrorRecord(
                "invalid-type", "replay field 'type' must be a string",
                fieldContext(context, "type")));
        }
        const std::string type = typeIt->get<std::string>();
        if (type == "match_start") {
            if (view.matchStart != nullptr) {
                return std::unexpected(voyabon::core::ErrorRecord(
                    "duplicate-match", "match_start appears more than once: " + matchId,
                    nlohmann::json{{"match_id", matchId}}));
            }
            view.matchStart = event;
        } else if (type == "checkpoint") {
            auto tick = optionalUintField(*event, "tick", 0, context);
            if (!tick.has_value()) return std::unexpected(tick.error());
            view.checkpoints.push_back(event);
        } else if (type == "action") {
            auto tick = optionalUintField(*event, "tick", 0, context);
            if (!tick.has_value()) return std::unexpected(tick.error());
            view.actions.push_back(event);
        } else if (type == "match_end") {
            auto tick = optionalUintField(*event, "tick", 0, context);
            if (!tick.has_value()) return std::unexpected(tick.error());
            auto winner = optionalStringField(*event, "winner", "", context);
            if (!winner.has_value()) return std::unexpected(winner.error());
            auto reason = optionalStringField(*event, "reason", "", context);
            if (!reason.has_value()) return std::unexpected(reason.error());
            auto ok = optionalBoolField(*event, "ok", true, context);
            if (!ok.has_value()) return std::unexpected(ok.error());
            view.matchEnd = event;
        }
    }
    if (view.matchStart == nullptr) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "invalid-state", "match has no match_start event: " + matchId,
            nlohmann::json{{"match_id", matchId}}));
    }

    auto logVersion = formatVersionOf(*view.matchStart, matchId);
    if (!logVersion.has_value()) return std::unexpected(logVersion.error());
    view.formatVersion = *logVersion;
    for (const auto* action : view.actions) {
        auto check = validateActionVocabulary(*action, view.formatVersion);
        if (!check.has_value()) return std::unexpected(check.error());
    }

    if (requireEnd && view.matchEnd == nullptr) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "invalid-state", "match has no match_end event (incomplete log?): " + matchId,
            nlohmann::json{{"match_id", matchId}}));
    }
    if (view.matchEnd != nullptr) view.endTick = eventTick(*view.matchEnd);

    auto initialStateIt = view.matchStart->find("initial_state");
    if (initialStateIt == view.matchStart->end() || !initialStateIt->is_object()) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "invalid-state", "match_start has no initial_state object: " + matchId,
            nlohmann::json{{"match_id", matchId}}));
    }
    if (view.formatVersion < 5 && containsInteractionStateFields(*initialStateIt)) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "unsupported-format-version",
            "match '" + matchId +
                "' declares format_version " + std::to_string(view.formatVersion) +
                " but its initial_state uses interaction-model fields (requires 5)",
            nlohmann::json{{"match_id", matchId},
                           {"format_version", view.formatVersion},
                           {"supported", kReplayFormatVersion}}));
    }
    if (view.formatVersion < 6 && containsZoneStateFields(*initialStateIt)) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "unsupported-format-version",
            "match '" + matchId + "' declares format_version " +
                std::to_string(view.formatVersion) +
                " but its initial_state uses board/zone fields (requires 6)",
            nlohmann::json{{"match_id", matchId},
                           {"format_version", view.formatVersion},
                           {"supported", kReplayFormatVersion}}));
    }
    auto parsed = duel::DuelState::fromJSON(*initialStateIt);
    if (!parsed.has_value()) return std::unexpected(parsed.error());
    view.initialState = *parsed;
    return view;
}

std::expected<void, voyabon::core::ErrorRecord>
verifyStoredChecksum(const nlohmann::json& event, const char* field,
                     const duel::DuelState& state, const std::string& matchId,
                     std::uint64_t formatVersion) {
    auto checksumIt = event.find(field);
    if (checksumIt == event.end()) {
        if (formatVersion >= 3) {
            return std::unexpected(voyabon::core::ErrorRecord(
                "invalid-state",
                "replay log declares format_version " + std::to_string(formatVersion) +
                    " but is missing required checksum field '" + field + "' in match '" +
                    matchId + "'",
                nlohmann::json{{"match_id", matchId},
                               {"field", field},
                               {"format_version", formatVersion}}));
        }
        return {};  // version 2 log: nothing to verify
    }
    if (!checksumIt->is_string()) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "invalid-type", std::string("replay field '") + field + "' must be a hex string",
            nlohmann::json{{"match_id", matchId}, {"field", field}}));
    }
    auto stored = core::hashFromHex(checksumIt->get<std::string>());
    if (!stored.has_value()) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "invalid-type", std::string("replay field '") + field + "' is not valid hex",
            nlohmann::json{{"match_id", matchId}, {"field", field}}));
    }
    const auto computed = duel::stateChecksum(state);
    if (*stored != computed) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "checksum-mismatch",
            "state checksum mismatch at tick " + std::to_string(state.tickCount) + " in match '" +
                matchId + "'",
            nlohmann::json{{"match_id", matchId},
                           {"tick", state.tickCount},
                           {"stored", core::formatHashHex(*stored)},
                           {"computed", core::formatHashHex(computed)},
                           {"field", field}}));
    }
    return {};
}

ReplayDiagnosis makeDiagnosis(std::string mode, std::string matchId, std::string otherMatchId) {
    ReplayDiagnosis diagnosis;
    diagnosis.mode = std::move(mode);
    diagnosis.matchId = std::move(matchId);
    diagnosis.otherMatchId = std::move(otherMatchId);
    diagnosis.reason = "none";
    return diagnosis;
}

std::expected<duel::DuelState, voyabon::core::ErrorRecord>
applyActionEvent(const duel::DuelState& state, const nlohmann::json& event,
                 const voyabon::core::Project& project, std::uint64_t formatVersion) {
    auto action = decodeActionEvent(event, formatVersion);
    if (!action.has_value()) return std::unexpected(action.error());
    auto next = duel::applyAction(state, *action, project);
    if (!next.has_value()) return std::unexpected(next.error());
    return *next;
}

const nlohmann::json* checkpointAt(const MatchView& view, std::uint64_t tick) {
    for (const auto* checkpoint : view.checkpoints) {
        if (eventTick(*checkpoint) == tick) return checkpoint;
    }
    return nullptr;
}

std::expected<duel::DuelState, voyabon::core::ErrorRecord>
parseCheckpointState(const nlohmann::json& checkpoint, const std::string& matchId,
                     std::uint64_t formatVersion) {
    auto stateIt = checkpoint.find("state");
    if (stateIt == checkpoint.end() || !stateIt->is_object()) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "invalid-state", "checkpoint has no state object: " + matchId,
            nlohmann::json{{"match_id", matchId}, {"tick", eventTick(checkpoint)}}));
    }
    if (formatVersion < 5 && containsInteractionStateFields(*stateIt)) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "unsupported-format-version",
            "checkpoint in match '" + matchId + "' declares format_version " +
                std::to_string(formatVersion) +
                " but its state uses interaction-model fields (requires 5)",
            nlohmann::json{{"match_id", matchId},
                           {"tick", eventTick(checkpoint)},
                           {"format_version", formatVersion},
                           {"supported", kReplayFormatVersion}}));
    }
    if (formatVersion < 6 && containsZoneStateFields(*stateIt)) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "unsupported-format-version",
            "checkpoint in match '" + matchId + "' declares format_version " +
                std::to_string(formatVersion) +
                " but its state uses board/zone fields (requires 6)",
            nlohmann::json{{"match_id", matchId},
                           {"tick", eventTick(checkpoint)},
                           {"format_version", formatVersion},
                           {"supported", kReplayFormatVersion}}));
    }
    auto parsed = duel::DuelState::fromJSON(*stateIt);
    if (!parsed.has_value()) return std::unexpected(parsed.error());
    return *parsed;
}

}  // namespace

std::expected<voyabon::duel::DuelState, voyabon::core::ErrorRecord>
seekTo(const std::vector<nlohmann::json>& events, const voyabon::core::Project& project,
       const std::string& matchId, std::uint64_t targetTick) {
    auto view = collectMatch(events, matchId, /*requireEnd=*/true);
    if (!view.has_value()) return std::unexpected(view.error());

    if (targetTick > view->endTick) {
        return std::unexpected(voyabon::core::ErrorRecord(
            "out-of-range",
            "target tick " + std::to_string(targetTick) + " is beyond match end (tick " +
                std::to_string(view->endTick) + "): " + matchId,
            nlohmann::json{{"target_tick", targetTick}, {"end_tick", view->endTick}}));
    }

    // V3+ initial-state checksum (v2 logs carry none).
    auto initialCheck = verifyStoredChecksum(*view->matchStart, "initial_checksum",
                                             view->initialState, matchId, view->formatVersion);
    if (!initialCheck.has_value()) return std::unexpected(initialCheck.error());

    // Starting state: nearest checkpoint at or below the target, else initial.
    duel::DuelState state = view->initialState;
    std::uint64_t startTick = 0;
    const nlohmann::json* checkpoint = nullptr;
    for (const auto* candidate : view->checkpoints) {
        const std::uint64_t tick = eventTick(*candidate);
        if (tick <= targetTick && (checkpoint == nullptr || tick > eventTick(*checkpoint))) {
            checkpoint = candidate;
        }
    }
    if (checkpoint != nullptr) {
        auto parsed = parseCheckpointState(*checkpoint, matchId, view->formatVersion);
        if (!parsed.has_value()) return std::unexpected(parsed.error());
        state = *parsed;
        startTick = eventTick(*checkpoint);
        auto checkpointCheck = verifyStoredChecksum(*checkpoint, "state_checksum", state, matchId,
                                                    view->formatVersion);
        if (!checkpointCheck.has_value()) return std::unexpected(checkpointCheck.error());
    }

    // Replay the tail actions from startTick+1 up to targetTick.
    for (const auto* action : view->actions) {
        const std::uint64_t tick = eventTick(*action);
        if (tick <= startTick || tick > targetTick) continue;

        auto next = applyActionEvent(state, *action, project, view->formatVersion);
        if (!next.has_value()) return std::unexpected(next.error());
        state = *next;
        auto actionCheck = verifyStoredChecksum(*action, "state_checksum", state, matchId,
                                                view->formatVersion);
        if (!actionCheck.has_value()) return std::unexpected(actionCheck.error());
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

nlohmann::json ReplayDiagnosis::toJSON() const {
    nlohmann::json json{{"ok", ok},
                        {"checksum_verified", checksumVerified},
                        {"mode", mode},
                        {"match_id", matchId},
                        {"other_match_id", otherMatchId},
                        {"format_version", formatVersion},
                        {"other_format_version", otherFormatVersion},
                        {"ticks_compared", ticksCompared},
                        {"reason", reason}};
    if (!ok) json["first_divergent_tick"] = firstDivergentTick;
    if (!checksumA.empty()) json["checksum_a"] = checksumA;
    if (!checksumB.empty()) json["checksum_b"] = checksumB;
    if (!stateA.is_null()) json["state_a"] = stateA;
    if (!stateB.is_null()) json["state_b"] = stateB;
    if (!actionA.is_null()) json["action_a"] = actionA;
    if (!actionB.is_null()) json["action_b"] = actionB;
    return json;
}

std::expected<ReplayDiagnosis, voyabon::core::ErrorRecord>
verifyReplayChecksums(const std::vector<nlohmann::json>& events,
                      const voyabon::core::Project& project, const std::string& matchId) {
    auto view = collectMatch(events, matchId, /*requireEnd=*/false);
    if (!view.has_value()) return std::unexpected(view.error());

    auto diagnosis = makeDiagnosis("verify", matchId, "");
    diagnosis.formatVersion = view->formatVersion;
    diagnosis.checksumVerified = view->formatVersion >= 3;

    auto initialCheck = verifyStoredChecksum(*view->matchStart, "initial_checksum",
                                             view->initialState, matchId, view->formatVersion);
    if (!initialCheck.has_value()) {
        const auto& error = initialCheck.error();
        diagnosis.ok = false;
        diagnosis.reason = "checksum";
        diagnosis.firstDivergentTick = error.context.value("tick", std::uint64_t{0});
        diagnosis.checksumA = error.context.value("stored", std::string{});
        diagnosis.checksumB = error.context.value("computed", std::string{});
        diagnosis.stateA = view->initialState.toJSON();
        return diagnosis;
    }

    duel::DuelState state = view->initialState;
    if (const auto* tickZero = checkpointAt(*view, 0); tickZero != nullptr) {
        auto checkpointState = parseCheckpointState(*tickZero, matchId, view->formatVersion);
        if (!checkpointState.has_value()) return std::unexpected(checkpointState.error());
        if (duel::stateChecksum(*checkpointState) != duel::stateChecksum(state)) {
            diagnosis.ok = false;
            diagnosis.reason = "state";
            diagnosis.firstDivergentTick = 0;
            diagnosis.checksumA = duel::stateChecksumHex(*checkpointState);
            diagnosis.checksumB = duel::stateChecksumHex(state);
            diagnosis.stateA = checkpointState->toJSON();
            diagnosis.stateB = state.toJSON();
            return diagnosis;
        }
        auto checkpointCheck = verifyStoredChecksum(*tickZero, "state_checksum", *checkpointState,
                                                    matchId, view->formatVersion);
        if (!checkpointCheck.has_value()) return std::unexpected(checkpointCheck.error());
    }

    for (const auto* action : view->actions) {
        const std::uint64_t tick = eventTick(*action);
        auto next = applyActionEvent(state, *action, project, view->formatVersion);
        if (!next.has_value()) return std::unexpected(next.error());
        state = *next;
        ++diagnosis.ticksCompared;

        auto actionCheck =
            verifyStoredChecksum(*action, "state_checksum", state, matchId, view->formatVersion);
        if (!actionCheck.has_value()) {
            const auto& error = actionCheck.error();
            diagnosis.ok = false;
            diagnosis.reason = "checksum";
            diagnosis.firstDivergentTick = tick;
            diagnosis.checksumA = error.context.value("stored", std::string{});
            diagnosis.checksumB = error.context.value("computed", std::string{});
            diagnosis.stateA = state.toJSON();
            return diagnosis;
        }

        if (const auto* checkpoint = checkpointAt(*view, tick); checkpoint != nullptr) {
            auto checkpointState = parseCheckpointState(*checkpoint, matchId, view->formatVersion);
            if (!checkpointState.has_value()) return std::unexpected(checkpointState.error());
            auto checkpointCheck = verifyStoredChecksum(*checkpoint, "state_checksum",
                                                        *checkpointState, matchId,
                                                        view->formatVersion);
            if (!checkpointCheck.has_value()) {
                const auto& error = checkpointCheck.error();
                diagnosis.ok = false;
                diagnosis.reason = "checksum";
                diagnosis.firstDivergentTick = tick;
                diagnosis.checksumA = error.context.value("stored", std::string{});
                diagnosis.checksumB = error.context.value("computed", std::string{});
                diagnosis.stateA = checkpointState->toJSON();
                return diagnosis;
            }
            if (duel::stateChecksum(*checkpointState) != duel::stateChecksum(state)) {
                diagnosis.ok = false;
                diagnosis.reason = "state";
                diagnosis.firstDivergentTick = tick;
                diagnosis.checksumA = duel::stateChecksumHex(*checkpointState);
                diagnosis.checksumB = duel::stateChecksumHex(state);
                diagnosis.stateA = checkpointState->toJSON();
                diagnosis.stateB = state.toJSON();
                return diagnosis;
            }
        }
    }

    if (view->matchEnd != nullptr) {
        auto finalCheck = verifyStoredChecksum(*view->matchEnd, "final_checksum", state, matchId,
                                               view->formatVersion);
        if (!finalCheck.has_value()) {
            const auto& error = finalCheck.error();
            diagnosis.ok = false;
            diagnosis.reason = "checksum";
            diagnosis.firstDivergentTick = state.tickCount;
            diagnosis.checksumA = error.context.value("stored", std::string{});
            diagnosis.checksumB = error.context.value("computed", std::string{});
            diagnosis.stateA = state.toJSON();
            return diagnosis;
        }
        if (view->endTick != state.tickCount) {
            diagnosis.ok = false;
            diagnosis.reason = "length";
            diagnosis.firstDivergentTick = std::min(view->endTick, state.tickCount);
            diagnosis.stateA = state.toJSON();
            return diagnosis;
        }
    }

    diagnosis.checksumA = duel::stateChecksumHex(state);
    return diagnosis;
}

std::expected<ReplayDiagnosis, voyabon::core::ErrorRecord>
compareReplays(const std::vector<nlohmann::json>& eventsA, const voyabon::core::Project& project,
               const std::string& matchIdA, const std::vector<nlohmann::json>& eventsB,
               const std::string& matchIdB) {
    auto viewA = collectMatch(eventsA, matchIdA, /*requireEnd=*/false);
    if (!viewA.has_value()) return std::unexpected(viewA.error());
    auto viewB = collectMatch(eventsB, matchIdB, /*requireEnd=*/false);
    if (!viewB.has_value()) return std::unexpected(viewB.error());

    auto diagnosis = makeDiagnosis("compare", matchIdA, matchIdB);
    diagnosis.formatVersion = viewA->formatVersion;
    diagnosis.otherFormatVersion = viewB->formatVersion;
    diagnosis.checksumVerified = viewA->formatVersion >= 3 && viewB->formatVersion >= 3;

    // Verify each side's initial checksum before comparing content.
    for (const auto* pair : {&*viewA, &*viewB}) {
        const bool first = pair == &*viewA;
        auto check = verifyStoredChecksum(*pair->matchStart, "initial_checksum",
                                          pair->initialState, first ? matchIdA : matchIdB,
                                          pair->formatVersion);
        if (!check.has_value()) {
            const auto& error = check.error();
            diagnosis.ok = false;
            diagnosis.reason = "checksum";
            diagnosis.firstDivergentTick = 0;
            diagnosis.checksumA = first ? error.context.value("stored", std::string{})
                                        : duel::stateChecksumHex(viewA->initialState);
            diagnosis.checksumB = first ? duel::stateChecksumHex(viewB->initialState)
                                        : error.context.value("stored", std::string{});
            diagnosis.stateA = viewA->initialState.toJSON();
            diagnosis.stateB = viewB->initialState.toJSON();
            return diagnosis;
        }
    }

    if (duel::stateChecksum(viewA->initialState) != duel::stateChecksum(viewB->initialState)) {
        diagnosis.ok = false;
        diagnosis.reason = "state";
        diagnosis.firstDivergentTick = 0;
        diagnosis.checksumA = duel::stateChecksumHex(viewA->initialState);
        diagnosis.checksumB = duel::stateChecksumHex(viewB->initialState);
        diagnosis.stateA = viewA->initialState.toJSON();
        diagnosis.stateB = viewB->initialState.toJSON();
        return diagnosis;
    }

    duel::DuelState stateA = viewA->initialState;
    duel::DuelState stateB = viewB->initialState;
    const std::size_t common = std::min(viewA->actions.size(), viewB->actions.size());
    for (std::size_t i = 0; i < common; ++i) {
        const auto& eventA = *viewA->actions[i];
        const auto& eventB = *viewB->actions[i];
        const std::uint64_t tickA = eventTick(eventA);
        const std::uint64_t tickB = eventTick(eventB);
        auto identityA = actionIdentity(eventA);
        if (!identityA.has_value()) return std::unexpected(identityA.error());
        auto identityB = actionIdentity(eventB);
        if (!identityB.has_value()) return std::unexpected(identityB.error());
        const bool sameAction = *identityA == *identityB;

        if (tickA != tickB) {
            diagnosis.ok = false;
            diagnosis.reason = "action";
            diagnosis.firstDivergentTick = std::min(tickA, tickB);
            diagnosis.actionA = eventA;
            diagnosis.actionB = eventB;
            diagnosis.checksumA = duel::stateChecksumHex(stateA);
            diagnosis.checksumB = duel::stateChecksumHex(stateB);
            diagnosis.stateA = stateA.toJSON();
            diagnosis.stateB = stateB.toJSON();
            return diagnosis;
        }

        auto nextA = applyActionEvent(stateA, eventA, project, viewA->formatVersion);
        if (!nextA.has_value()) return std::unexpected(nextA.error());
        stateA = *nextA;
        auto nextB = applyActionEvent(stateB, eventB, project, viewB->formatVersion);
        if (!nextB.has_value()) return std::unexpected(nextB.error());
        stateB = *nextB;
        ++diagnosis.ticksCompared;

        // Each side's own stored checksum must agree with the replay.
        for (const auto& pair :
             {std::pair<const nlohmann::json*, const duel::DuelState*>{&eventA, &stateA},
              std::pair<const nlohmann::json*, const duel::DuelState*>{&eventB, &stateB}}) {
            auto check = verifyStoredChecksum(
                *pair.first, "state_checksum", *pair.second,
                pair.first == &eventA ? matchIdA : matchIdB,
                pair.first == &eventA ? viewA->formatVersion : viewB->formatVersion);
            if (!check.has_value()) {
                const auto& error = check.error();
                diagnosis.ok = false;
                diagnosis.reason = "checksum";
                diagnosis.firstDivergentTick = tickA;
                diagnosis.checksumA = duel::stateChecksumHex(stateA);
                diagnosis.checksumB = duel::stateChecksumHex(stateB);
                diagnosis.stateA = stateA.toJSON();
                diagnosis.stateB = stateB.toJSON();
                if (pair.first == &eventA) {
                    diagnosis.checksumA = error.context.value("stored", std::string{});
                } else {
                    diagnosis.checksumB = error.context.value("stored", std::string{});
                }
                return diagnosis;
            }
        }

        if (!sameAction || duel::stateChecksum(stateA) != duel::stateChecksum(stateB)) {
            diagnosis.ok = false;
            diagnosis.reason = sameAction ? "state" : "action";
            diagnosis.firstDivergentTick = tickA;
            diagnosis.actionA = eventA;
            diagnosis.actionB = eventB;
            diagnosis.checksumA = duel::stateChecksumHex(stateA);
            diagnosis.checksumB = duel::stateChecksumHex(stateB);
            diagnosis.stateA = stateA.toJSON();
            diagnosis.stateB = stateB.toJSON();
            return diagnosis;
        }
    }

    if (viewA->actions.size() != viewB->actions.size()) {
        const std::uint64_t nextTick =
            std::max(stateA.tickCount, stateB.tickCount) + 1;
        diagnosis.ok = false;
        diagnosis.reason = "length";
        diagnosis.firstDivergentTick = nextTick;
        diagnosis.checksumA = duel::stateChecksumHex(stateA);
        diagnosis.checksumB = duel::stateChecksumHex(stateB);
        diagnosis.stateA = stateA.toJSON();
        diagnosis.stateB = stateB.toJSON();
        return diagnosis;
    }

    if ((viewA->matchEnd == nullptr) != (viewB->matchEnd == nullptr)) {
        diagnosis.ok = false;
        diagnosis.reason = "length";
        diagnosis.firstDivergentTick = std::max(stateA.tickCount, stateB.tickCount);
        diagnosis.checksumA = duel::stateChecksumHex(stateA);
        diagnosis.checksumB = duel::stateChecksumHex(stateB);
        diagnosis.stateA = stateA.toJSON();
        diagnosis.stateB = stateB.toJSON();
        return diagnosis;
    }

    // Final state and outcome agreement.
    if (viewA->matchEnd != nullptr && viewB->matchEnd != nullptr) {
        auto winnerA = optionalStringField(*viewA->matchEnd, "winner", "",
                                           nlohmann::json{{"match_id", matchIdA}});
        if (!winnerA.has_value()) return std::unexpected(winnerA.error());
        auto winnerB = optionalStringField(*viewB->matchEnd, "winner", "",
                                           nlohmann::json{{"match_id", matchIdB}});
        if (!winnerB.has_value()) return std::unexpected(winnerB.error());
        auto reasonA = optionalStringField(*viewA->matchEnd, "reason", "",
                                           nlohmann::json{{"match_id", matchIdA}});
        if (!reasonA.has_value()) return std::unexpected(reasonA.error());
        auto reasonB = optionalStringField(*viewB->matchEnd, "reason", "",
                                           nlohmann::json{{"match_id", matchIdB}});
        if (!reasonB.has_value()) return std::unexpected(reasonB.error());
        if (*winnerA != *winnerB || *reasonA != *reasonB) {
            diagnosis.ok = false;
            diagnosis.reason = "state";
            diagnosis.firstDivergentTick = std::max(stateA.tickCount, stateB.tickCount);
            diagnosis.checksumA = duel::stateChecksumHex(stateA);
            diagnosis.checksumB = duel::stateChecksumHex(stateB);
            diagnosis.stateA = stateA.toJSON();
            diagnosis.stateB = stateB.toJSON();
            return diagnosis;
        }
    }

    diagnosis.checksumA = duel::stateChecksumHex(stateA);
    diagnosis.checksumB = duel::stateChecksumHex(stateB);
    return diagnosis;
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
    // `jobs` is host-dependent scheduling metadata and is deliberately kept out
    // of deterministic reports so --jobs does not change serialized output.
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
        // 64-bit checksums are hex strings so JSON clients without 64-bit
        // integers (for example JavaScript) can round-trip them exactly.
        checksums.push_back(core::formatHashHex(r.checksum));
    }
    json["match_checksums"] = checksums;

    return json;
}

}  // namespace voyabon::replay

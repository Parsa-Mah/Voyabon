// voyabon-balance - deterministic balance report implementation.
#include "voyabon/balance.hpp"

#include <cstdint>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>

namespace voyabon::balance {
namespace {

std::string fixedThousandths(std::uint64_t milli) {
    std::ostringstream out;
    out << (milli / 1000) << '.' << std::setw(3) << std::setfill('0') << (milli % 1000);
    return out.str();
}

// Integer square root (floor). Deterministic across compilers/platforms and
// used by the Wilson interval calculation below.
std::uint64_t integerSqrt(std::uint64_t value) {
    std::uint64_t result = 0;
    std::uint64_t bit = std::uint64_t{1} << 62;
    while (bit > value) bit >>= 2;
    while (bit != 0) {
        if (value >= result + bit) {
            value -= result + bit;
            result = (result >> 1) + bit;
        } else {
            result >>= 1;
        }
        bit >>= 2;
    }
    return result;
}

// Portable unsigned 128-bit helpers for the Wilson interval. MSVC has no
// unsigned __int128, so the report uses explicit high/low words. The
// arithmetic is exact and deterministic on every platform.
struct U128 {
    std::uint64_t high = 0;
    std::uint64_t low = 0;
};

int compareU128(U128 a, U128 b) {
    if (a.high != b.high) return a.high < b.high ? -1 : 1;
    if (a.low != b.low) return a.low < b.low ? -1 : 1;
    return 0;
}

U128 addU128(U128 a, U128 b) {
    U128 result;
    result.low = a.low + b.low;
    result.high = a.high + b.high + (result.low < a.low ? 1 : 0);
    return result;
}

U128 subtractU128(U128 a, U128 b) {
    U128 result;
    result.low = a.low - b.low;
    result.high = a.high - b.high - (a.low < b.low ? 1 : 0);
    return result;
}

U128 multiplyU128(U128 a, U128 b) {
    const std::uint64_t a0 = a.low & 0xffffffffULL;
    const std::uint64_t a1 = a.low >> 32;
    const std::uint64_t b0 = b.low & 0xffffffffULL;
    const std::uint64_t b1 = b.low >> 32;
    const std::uint64_t p00 = a0 * b0;
    const std::uint64_t p01 = a0 * b1;
    const std::uint64_t p10 = a1 * b0;
    const std::uint64_t p11 = a1 * b1;
    const std::uint64_t middle = (p00 >> 32) + (p01 & 0xffffffffULL) +
                                 (p10 & 0xffffffffULL);
    U128 result;
    result.low = (p00 & 0xffffffffULL) | (middle << 32);
    result.high = p11 + (p01 >> 32) + (p10 >> 32) + (middle >> 32) +
                  a.high * b.low + a.low * b.high;
    return result;
}

U128 divideU128(U128 numerator, U128 denominator) {
    U128 quotient;
    if (denominator.high == 0 && denominator.low == 0) return quotient;
    U128 remainder;
    for (int bit = 127; bit >= 0; --bit) {
        const bool carry = (remainder.high >> 63) != 0;
        remainder.high = (remainder.high << 1) | (remainder.low >> 63);
        remainder.low <<= 1;
        if (bit >= 64) {
            remainder.low |= (numerator.high >> (bit - 64)) & 1ULL;
        } else {
            remainder.low |= (numerator.low >> bit) & 1ULL;
        }
        if (carry) {
            // Unreachable for the Wilson bounds (denominator < 2^127); saturate
            // rather than wrapping if a caller ever exceeds them.
            remainder = denominator;
        }
        if (compareU128(remainder, denominator) >= 0) {
            remainder = subtractU128(remainder, denominator);
            if (bit >= 64) {
                quotient.high |= std::uint64_t{1} << (bit - 64);
            } else {
                quotient.low |= std::uint64_t{1} << bit;
            }
        }
    }
    return quotient;
}

// z = 1.96 for a 95% interval, scaled by 10,000 to stay integer-only.
inline constexpr std::uint64_t kWilsonZ2Scaled = 38'416;
inline constexpr std::uint64_t kWilsonScale = 10'000;

std::uint32_t permille(std::uint64_t numerator, std::uint64_t denominator) {
    if (denominator == 0) return 0;
    return static_cast<std::uint32_t>((numerator * 1000 + denominator / 2) / denominator);
}

// Wilson score interval for a binomial proportion, computed with integer
// arithmetic (no floating point, so the report stays byte-identical).
void applyWinRateStats(PlayerBalance& stats) {
    stats.lowSample = stats.matches < kMinReliableBalanceMatches;
    stats.winRateMilli = permille(stats.wins, stats.matches);
    stats.winRateLowMilli = 0;
    stats.winRateHighMilli = 0;
    if (stats.matches == 0) return;

    const std::uint64_t n = stats.matches;
    const std::uint64_t wins = stats.wins;

    // center = (2*w + z^2) / (2*(n + z^2)) in permille
    const std::uint64_t centerNumerator = 2 * wins * kWilsonScale + kWilsonZ2Scaled;
    const std::uint64_t centerDenominator = 2 * (n * kWilsonScale + kWilsonZ2Scaled);
    const std::uint32_t center = permille(centerNumerator, centerDenominator);

    // margin^2 (permille^2) =
    //   z^2 * (4*w*(n-w)*S + z^2*n) / (4*n*(n*S + z^2)^2) * 1e6
    const std::uint64_t inside =
        4 * wins * (n - wins) * kWilsonScale + kWilsonZ2Scaled * n;
    U128 numerator = multiplyU128(U128{0, kWilsonZ2Scaled}, U128{0, inside});
    numerator = multiplyU128(numerator, U128{0, 1'000'000});
    const U128 scaled = addU128(multiplyU128(U128{0, n}, U128{0, kWilsonScale}),
                                U128{0, kWilsonZ2Scaled});
    const U128 denominator = multiplyU128(
        multiplyU128(U128{0, 4}, U128{0, n}), multiplyU128(scaled, scaled));
    const U128 quotient = divideU128(numerator, denominator);
    const std::uint64_t marginSquared =
        quotient.high == 0 ? quotient.low : std::numeric_limits<std::uint64_t>::max();
    const std::uint32_t margin = static_cast<std::uint32_t>(integerSqrt(marginSquared));

    stats.winRateLowMilli = center > margin ? center - margin : 0;
    stats.winRateHighMilli = center + margin > 1000 ? 1000 : center + margin;
}

void applyReportStats(BalanceReport& report) {
    for (auto& [id, stats] : report.players) applyWinRateStats(stats);
    report.warnings.clear();
    if (report.matches < kMinReliableBalanceMatches) {
        report.warnings.push_back("low_sample_size");
    }
}

std::string joinWarnings(const std::vector<std::string>& warnings) {
    std::string text;
    for (const auto& warning : warnings) {
        if (!text.empty()) text += ", ";
        text += warning;
    }
    return text;
}

std::string joinCounts(const std::map<std::string, std::uint64_t>& counts) {
    std::string text;
    for (const auto& [key, value] : counts) {
        if (!text.empty()) text += ", ";
        text += key + "=" + std::to_string(value);
    }
    return text.empty() ? std::string("(none)") : text;
}

template <typename Map, typename Extract>
std::map<std::string, std::int64_t> diffValues(const Map& baseline, const Map& current,
                                               Extract extract) {
    std::map<std::string, std::int64_t> result;
    for (const auto& [key, value] : baseline) {
        result[key] -= static_cast<std::int64_t>(extract(value));
    }
    for (const auto& [key, value] : current) {
        result[key] += static_cast<std::int64_t>(extract(value));
    }
    return result;
}

std::expected<BalanceReport, core::ErrorRecord>
invalidReport(const std::string& message, nlohmann::json context = nlohmann::json({})) {
    return std::unexpected(core::ErrorRecord("invalid-report", message, std::move(context)));
}

std::optional<core::ErrorRecord> fieldError(const std::string& field,
                                            const std::string& expected) {
    return core::ErrorRecord("invalid-report",
                             "'" + field + "' must be " + expected,
                             nlohmann::json{{"field", field}});
}

std::optional<core::ErrorRecord> assignString(const nlohmann::json& value, const std::string& field,
                                              std::string& out) {
    if (!value.is_string()) return fieldError(field, "a string");
    out = value.get<std::string>();
    return std::nullopt;
}

std::optional<core::ErrorRecord> assignUnsigned(const nlohmann::json& value,
                                                const std::string& field,
                                                std::uint64_t& out) {
    if (value.is_number_unsigned()) {
        out = value.get<std::uint64_t>();
        return std::nullopt;
    }
    if (value.is_number_integer()) {
        const auto signedValue = value.get<std::int64_t>();
        if (signedValue >= 0) {
            out = static_cast<std::uint64_t>(signedValue);
            return std::nullopt;
        }
    }
    return fieldError(field, "a non-negative integer");
}

std::optional<core::ErrorRecord> assignSigned(const nlohmann::json& value,
                                              const std::string& field, std::int64_t& out) {
    if (value.is_number_unsigned()) {
        const auto unsignedValue = value.get<std::uint64_t>();
        if (unsignedValue > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return fieldError(field, "a signed 64-bit integer");
        }
        out = static_cast<std::int64_t>(unsignedValue);
        return std::nullopt;
    }
    if (value.is_number_integer()) {
        out = value.get<std::int64_t>();
        return std::nullopt;
    }
    return fieldError(field, "an integer");
}

std::optional<core::ErrorRecord> assignBool(const nlohmann::json& value, const std::string& field,
                                            bool& out) {
    if (!value.is_boolean()) return fieldError(field, "a boolean");
    out = value.get<bool>();
    return std::nullopt;
}

std::optional<core::ErrorRecord> readStringField(const nlohmann::json& object,
                                                 const char* field, std::string& out) {
    const auto it = object.find(field);
    if (it == object.end()) return std::nullopt;
    return assignString(*it, field, out);
}

std::optional<core::ErrorRecord> readUnsignedField(const nlohmann::json& object,
                                                   const char* field, std::uint64_t& out) {
    const auto it = object.find(field);
    if (it == object.end()) return std::nullopt;
    return assignUnsigned(*it, field, out);
}

std::optional<core::ErrorRecord> readSignedField(const nlohmann::json& object, const char* field,
                                                 std::int64_t& out) {
    const auto it = object.find(field);
    if (it == object.end()) return std::nullopt;
    return assignSigned(*it, field, out);
}

std::optional<core::ErrorRecord> readBoolField(const nlohmann::json& object, const char* field,
                                               bool& out) {
    const auto it = object.find(field);
    if (it == object.end()) return std::nullopt;
    return assignBool(*it, field, out);
}

}  // namespace

nlohmann::json PlayerBalance::toJSON() const {
    return nlohmann::json{{"player", playerId},
                          {"deck", deckId},
                          {"matches", matches},
                          {"wins", wins},
                          {"win_rate_milli", winRateMilli},
                          {"win_rate_low_milli", winRateLowMilli},
                          {"win_rate_high_milli", winRateHighMilli},
                          {"low_sample", lowSample},
                          {"damage", damage},
                          {"heal", heal},
                          {"draw", draw},
                          {"entity_damage", entityDamage},
                          {"entity_heal", entityHeal},
                          {"destroy", destroy},
                          {"exile", exile},
                          {"discard", discard}};
}

nlohmann::json CardBalance::toJSON() const {
    return nlohmann::json{{"card", cardId},      {"plays", plays},
                          {"damage", damage},    {"heal", heal},
                          {"draw", draw},        {"entity_damage", entityDamage},
                          {"entity_heal", entityHeal}, {"destroy", destroy},
                          {"exile", exile},      {"discard", discard}};
}

nlohmann::json BalanceReport::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["format_version"] = formatVersion;
    json["project"] = project;
    json["version"] = projectVersion;
    json["matches"] = matches;
    // `jobs` is host-dependent scheduling metadata and is deliberately omitted
    // from deterministic reports.
    json["all_ok"] = allOk;
    json["failed_matches"] = failedMatches;
    json["total_actions"] = totalActions;
    json["total_ticks"] = totalTicks;
    json["average_ticks_milli"] = averageTicksMilli;
    json["win_rate_confidence_permille"] = kWinRateConfidencePermille;
    json["winners"] = winners;
    json["reasons"] = reasons;
    json["warnings"] = warnings;

    nlohmann::json playerJson = nlohmann::json::object();
    for (const auto& [id, stats] : players) {
        playerJson[id] = stats.toJSON();
    }
    json["players"] = std::move(playerJson);

    nlohmann::json cardJson = nlohmann::json::object();
    for (const auto& [id, stats] : cards) {
        cardJson[id] = stats.toJSON();
    }
    json["cards"] = std::move(cardJson);
    json["summary"] = summary;
    return json;
}

BalanceReport buildBalanceReport(const core::Project& project, const duel::DuelConfig& config,
                                 const replay::SimulationResult& simulation) {
    BalanceReport report;
    report.project = project.name;
    report.projectVersion = project.version;
    report.matches = simulation.matches;
    report.jobs = simulation.jobs;
    report.allOk = simulation.allOk;
    report.totalActions = simulation.totalActions;

    for (const auto& result : simulation.results) {
        const auto& summary = result.summary;
        report.totalTicks += summary.state.tickCount;
        if (!summary.ok) ++report.failedMatches;

        const std::string winner = summary.winner.empty() ? "unknown" : summary.winner;
        ++report.winners[winner];
        if (!summary.reason.empty()) ++report.reasons[summary.reason];

        for (std::size_t i = 0; i < summary.state.players.size(); ++i) {
            const auto& player = summary.state.players[i];
            auto& stats = report.players[player.id];
            stats.playerId = player.id;
            if (i < config.deckIds.size()) stats.deckId = config.deckIds[i];
            ++stats.matches;
            if (summary.winner == player.id) ++stats.wins;
        }

        for (const auto& entry : summary.replay) {
            if (entry.action != "play") continue;

            auto& card = report.cards[entry.cardId];
            card.cardId = entry.cardId;
            ++card.plays;
            card.damage += entry.damage;
            card.heal += entry.heal;
            card.draw += entry.draw;
            card.entityDamage += entry.entityDamage;
            card.entityHeal += entry.entityHeal;
            card.destroy += entry.destroy;
            card.exile += entry.exile;
            card.discard += entry.discard;

            auto& player = report.players[entry.player];
            player.playerId = entry.player;
            player.damage += entry.damage;
            player.heal += entry.heal;
            player.draw += entry.draw;
            player.entityDamage += entry.entityDamage;
            player.entityHeal += entry.entityHeal;
            player.destroy += entry.destroy;
            player.exile += entry.exile;
            player.discard += entry.discard;
        }
    }

    if (report.matches > 0) {
        report.averageTicksMilli =
            (report.totalTicks * 1000) / static_cast<std::uint64_t>(report.matches);
    }
    applyReportStats(report);

    std::ostringstream summary;
    summary << report.project << ": " << report.matches << " matches";
    if (report.failedMatches > 0) summary << " (" << report.failedMatches << " failed)";
    summary << "; avg " << fixedThousandths(report.averageTicksMilli)
            << " ticks; winners: " << joinCounts(report.winners)
            << "; reasons: " << joinCounts(report.reasons);
    if (!report.warnings.empty()) summary << "; warnings: " << joinWarnings(report.warnings);
    report.summary = summary.str();
    return report;
}

BalanceReport runBalance(const core::Project& project, const duel::DuelConfig& config,
                         std::uint32_t matches, std::uint32_t jobs,
                         std::optional<std::uint64_t> seedHashOverride,
                         std::optional<std::filesystem::path> logPath) {
    const auto simulation =
        replay::runSimulation(project, config, matches, jobs, logPath, seedHashOverride);
    return buildBalanceReport(project, config, simulation);
}

nlohmann::json BalanceDelta::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["project"] = project;
    json["comparable"] = comparable;
    json["baseline_matches"] = baselineMatches;
    json["current_matches"] = currentMatches;
    json["average_ticks_delta_milli"] = averageTicksDeltaMilli;
    json["total_actions_delta"] = totalActionsDelta;
    json["winner_deltas"] = winnerDeltas;
    json["reason_deltas"] = reasonDeltas;
    json["player_win_deltas"] = playerWinDeltas;
    json["player_damage_deltas"] = playerDamageDeltas;
    json["player_entity_damage_deltas"] = playerEntityDamageDeltas;
    json["player_entity_heal_deltas"] = playerEntityHealDeltas;
    json["player_destroy_deltas"] = playerDestroyDeltas;
    json["player_exile_deltas"] = playerExileDeltas;
    json["player_discard_deltas"] = playerDiscardDeltas;
    json["card_play_deltas"] = cardPlayDeltas;
    json["card_damage_deltas"] = cardDamageDeltas;
    json["card_entity_damage_deltas"] = cardEntityDamageDeltas;
    json["card_entity_heal_deltas"] = cardEntityHealDeltas;
    json["card_destroy_deltas"] = cardDestroyDeltas;
    json["card_exile_deltas"] = cardExileDeltas;
    json["card_discard_deltas"] = cardDiscardDeltas;
    return json;
}

BalanceDelta compareBalance(const BalanceReport& baseline, const BalanceReport& current) {
    BalanceDelta delta;
    delta.project = current.project;
    delta.comparable =
        baseline.project == current.project && baseline.projectVersion == current.projectVersion;
    delta.baselineMatches = baseline.matches;
    delta.currentMatches = current.matches;
    delta.averageTicksDeltaMilli = static_cast<std::int64_t>(current.averageTicksMilli) -
                                   static_cast<std::int64_t>(baseline.averageTicksMilli);
    delta.totalActionsDelta = static_cast<std::int64_t>(current.totalActions) -
                              static_cast<std::int64_t>(baseline.totalActions);

    const auto identity = [](std::uint64_t value) { return value; };
    delta.winnerDeltas = diffValues(baseline.winners, current.winners, identity);
    delta.reasonDeltas = diffValues(baseline.reasons, current.reasons, identity);
    delta.playerWinDeltas = diffValues(
        baseline.players, current.players,
        [](const PlayerBalance& stats) { return stats.wins; });
    delta.playerDamageDeltas = diffValues(
        baseline.players, current.players,
        [](const PlayerBalance& stats) { return stats.damage; });
    delta.playerEntityDamageDeltas = diffValues(
        baseline.players, current.players,
        [](const PlayerBalance& stats) { return stats.entityDamage; });
    delta.playerEntityHealDeltas = diffValues(
        baseline.players, current.players,
        [](const PlayerBalance& stats) { return stats.entityHeal; });
    delta.playerDestroyDeltas = diffValues(
        baseline.players, current.players,
        [](const PlayerBalance& stats) { return stats.destroy; });
    delta.playerExileDeltas = diffValues(
        baseline.players, current.players,
        [](const PlayerBalance& stats) { return stats.exile; });
    delta.playerDiscardDeltas = diffValues(
        baseline.players, current.players,
        [](const PlayerBalance& stats) { return stats.discard; });
    delta.cardPlayDeltas = diffValues(
        baseline.cards, current.cards,
        [](const CardBalance& stats) { return stats.plays; });
    delta.cardDamageDeltas = diffValues(
        baseline.cards, current.cards,
        [](const CardBalance& stats) { return stats.damage; });
    delta.cardEntityDamageDeltas = diffValues(
        baseline.cards, current.cards,
        [](const CardBalance& stats) { return stats.entityDamage; });
    delta.cardEntityHealDeltas = diffValues(
        baseline.cards, current.cards,
        [](const CardBalance& stats) { return stats.entityHeal; });
    delta.cardDestroyDeltas = diffValues(
        baseline.cards, current.cards,
        [](const CardBalance& stats) { return stats.destroy; });
    delta.cardExileDeltas = diffValues(
        baseline.cards, current.cards,
        [](const CardBalance& stats) { return stats.exile; });
    delta.cardDiscardDeltas = diffValues(
        baseline.cards, current.cards,
        [](const CardBalance& stats) { return stats.discard; });
    return delta;
}

std::expected<BalanceReport, core::ErrorRecord>
balanceReportFromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return invalidReport("balance report must be a JSON object");
    }

    std::uint64_t version = 1;
    if (auto error = readUnsignedField(json, "format_version", version)) {
        return std::unexpected(*error);
    }
    if (version == 0 || version > kBalanceReportFormatVersion) {
        return std::unexpected(core::ErrorRecord(
            "unsupported-report-version", "balance report format version is not supported",
            nlohmann::json{{"format_version", version},
                           {"supported", kBalanceReportFormatVersion}}));
    }

    BalanceReport report;
    report.formatVersion = kBalanceReportFormatVersion;
    if (auto error = readStringField(json, "project", report.project)) {
        return std::unexpected(*error);
    }
    if (auto error = readStringField(json, "version", report.projectVersion)) {
        return std::unexpected(*error);
    }
    std::uint64_t matchesValue = report.matches;
    if (auto error = readUnsignedField(json, "matches", matchesValue)) {
        return std::unexpected(*error);
    }
    if (matchesValue > kMaxBalanceMatches) {
        return invalidReport("balance report matches exceed the supported cap",
                             nlohmann::json{{"field", "matches"}});
    }
    report.matches = static_cast<std::uint32_t>(matchesValue);
    // Legacy v1/v2 reports stored host-dependent `jobs`; accept and validate
    // it when present, but it is not part of v3 output.
    if (const auto jobsIt = json.find("jobs"); jobsIt != json.end()) {
        std::uint64_t jobsValue = report.jobs;
        if (auto error = readUnsignedField(json, "jobs", jobsValue)) {
            return std::unexpected(*error);
        }
        if (jobsValue > 0xFFFFFFFFull) {
            return invalidReport("'jobs' exceeds the supported range",
                                 nlohmann::json{{"field", "jobs"}});
        }
        report.jobs = static_cast<std::uint32_t>(jobsValue);
    }
    if (auto error = readBoolField(json, "all_ok", report.allOk)) {
        return std::unexpected(*error);
    }
    if (auto error = readUnsignedField(json, "failed_matches", report.failedMatches)) {
        return std::unexpected(*error);
    }
    if (auto error = readUnsignedField(json, "total_actions", report.totalActions)) {
        return std::unexpected(*error);
    }
    if (auto error = readUnsignedField(json, "total_ticks", report.totalTicks)) {
        return std::unexpected(*error);
    }
    if (auto error = readUnsignedField(json, "average_ticks_milli", report.averageTicksMilli)) {
        return std::unexpected(*error);
    }
    if (auto error = readStringField(json, "summary", report.summary)) {
        return std::unexpected(*error);
    }

    if (const auto it = json.find("winners"); it != json.end()) {
        if (!it->is_object()) {
            return invalidReport("'winners' must be an object",
                                 nlohmann::json{{"field", "winners"}});
        }
        for (const auto& [key, value] : it->items()) {
            std::uint64_t count = 0;
            if (auto error = assignUnsigned(value, "winners." + key, count)) {
                return std::unexpected(*error);
            }
            report.winners[key] = count;
        }
    }
    if (const auto it = json.find("reasons"); it != json.end()) {
        if (!it->is_object()) {
            return invalidReport("'reasons' must be an object",
                                 nlohmann::json{{"field", "reasons"}});
        }
        for (const auto& [key, value] : it->items()) {
            std::uint64_t count = 0;
            if (auto error = assignUnsigned(value, "reasons." + key, count)) {
                return std::unexpected(*error);
            }
            report.reasons[key] = count;
        }
    }
    if (const auto it = json.find("players"); it != json.end()) {
        if (!it->is_object()) {
            return invalidReport("'players' must be an object",
                                 nlohmann::json{{"field", "players"}});
        }
        for (const auto& [key, value] : it->items()) {
            if (!value.is_object()) {
                return invalidReport("player entry must be an object",
                                     nlohmann::json{{"field", "players." + key}});
            }
            PlayerBalance stats;
            stats.playerId = key;
            if (auto error = readStringField(value, "deck", stats.deckId)) {
                return std::unexpected(*error);
            }
            if (auto error = readUnsignedField(value, "matches", stats.matches)) {
                return std::unexpected(*error);
            }
            if (auto error = readUnsignedField(value, "wins", stats.wins)) {
                return std::unexpected(*error);
            }
            if (stats.matches > kMaxBalanceMatches || stats.wins > stats.matches) {
                return invalidReport("player '" + key + "' has invalid match/win counts",
                                     nlohmann::json{{"field", "players." + key}});
            }
            if (auto error = readSignedField(value, "damage", stats.damage)) {
                return std::unexpected(*error);
            }
            if (auto error = readSignedField(value, "heal", stats.heal)) {
                return std::unexpected(*error);
            }
            if (auto error = readSignedField(value, "draw", stats.draw)) {
                return std::unexpected(*error);
            }
            if (auto error = readSignedField(value, "entity_damage", stats.entityDamage)) {
                return std::unexpected(*error);
            }
            if (auto error = readSignedField(value, "entity_heal", stats.entityHeal)) {
                return std::unexpected(*error);
            }
            if (auto error = readSignedField(value, "destroy", stats.destroy)) {
                return std::unexpected(*error);
            }
            if (auto error = readSignedField(value, "exile", stats.exile)) {
                return std::unexpected(*error);
            }
            if (auto error = readSignedField(value, "discard", stats.discard)) {
                return std::unexpected(*error);
            }
            report.players[key] = std::move(stats);
        }
    }
    if (const auto it = json.find("cards"); it != json.end()) {
        if (!it->is_object()) {
            return invalidReport("'cards' must be an object",
                                 nlohmann::json{{"field", "cards"}});
        }
        for (const auto& [key, value] : it->items()) {
            if (!value.is_object()) {
                return invalidReport("card entry must be an object",
                                     nlohmann::json{{"field", "cards." + key}});
            }
            CardBalance stats;
            stats.cardId = key;
            if (auto error = readUnsignedField(value, "plays", stats.plays)) {
                return std::unexpected(*error);
            }
            if (auto error = readSignedField(value, "damage", stats.damage)) {
                return std::unexpected(*error);
            }
            if (auto error = readSignedField(value, "heal", stats.heal)) {
                return std::unexpected(*error);
            }
            if (auto error = readSignedField(value, "draw", stats.draw)) {
                return std::unexpected(*error);
            }
            if (auto error = readSignedField(value, "entity_damage", stats.entityDamage)) {
                return std::unexpected(*error);
            }
            if (auto error = readSignedField(value, "entity_heal", stats.entityHeal)) {
                return std::unexpected(*error);
            }
            if (auto error = readSignedField(value, "destroy", stats.destroy)) {
                return std::unexpected(*error);
            }
            if (auto error = readSignedField(value, "exile", stats.exile)) {
                return std::unexpected(*error);
            }
            if (auto error = readSignedField(value, "discard", stats.discard)) {
                return std::unexpected(*error);
            }
            report.cards[key] = std::move(stats);
        }
    }
    // Intervals and warnings are derived from counts so v1 reports upgrade
    // deterministically on read.
    applyReportStats(report);
    return report;
}

std::expected<BalanceReport, core::ErrorRecord>
readBalanceReport(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return std::unexpected(core::ErrorRecord("read-error", "cannot open balance report",
                                                 nlohmann::json{{"file", path.string()}}));
    }

    nlohmann::json json;
    try {
        in >> json;
    } catch (const std::exception& error) {
        return std::unexpected(core::ErrorRecord(
            "invalid-report", std::string("cannot parse balance report JSON: ") + error.what(),
            nlohmann::json{{"file", path.string()}}));
    }
    return balanceReportFromJSON(json);
}

std::expected<void, core::ErrorRecord>
writeBalanceReport(const std::filesystem::path& path, const BalanceReport& report) {
    if (path.empty()) {
        return std::unexpected(
            core::ErrorRecord("write-error", "balance report path must not be empty"));
    }

    std::error_code error;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), error);
        if (error) {
            return std::unexpected(core::ErrorRecord(
                "write-error", "cannot create report directory: " + error.message(),
                nlohmann::json{{"directory", path.parent_path().string()}}));
        }
    }

    const std::filesystem::path temp = path.string() + ".tmp";
    const std::string text = report.toJSON().dump(2) + "\n";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            return std::unexpected(core::ErrorRecord("write-error", "cannot open temp report",
                                                     nlohmann::json{{"file", temp.string()}}));
        }
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out.good()) {
            out.close();
            std::error_code ignored;
            std::filesystem::remove(temp, ignored);
            return std::unexpected(core::ErrorRecord("write-error", "cannot write temp report",
                                                     nlohmann::json{{"file", temp.string()}}));
        }
    }

    std::filesystem::rename(temp, path, error);
    if (error) {
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
        return std::unexpected(core::ErrorRecord(
            "write-error", "cannot replace report: " + error.message(),
            nlohmann::json{{"file", path.string()}}));
    }
    return {};
}

}  // namespace voyabon::balance

// voyabon-gui - headless replay navigation model implementation.
#include "replay_viewer.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "voyabon/util.hpp"

namespace voyabon::gui {
namespace {

const replay::ReplayMatchInfo* findMatch(const std::vector<replay::ReplayMatchInfo>& matches,
                                         const std::string& matchId) {
    for (const auto& match : matches) {
        if (match.matchId == matchId) return &match;
    }
    return nullptr;
}

std::map<std::string, std::vector<ReplayActionInfo>>
parseActions(const std::vector<nlohmann::json>& events) {
    const auto uintField = [](const nlohmann::json& event, const char* field,
                              std::uint64_t fallback) {
        const auto it = event.find(field);
        if (it == event.end()) return fallback;
        if (it->is_number_unsigned()) return it->get<std::uint64_t>();
        if (it->is_number_integer()) {
            const auto value = it->get<std::int64_t>();
            if (value >= 0) return static_cast<std::uint64_t>(value);
        }
        return fallback;
    };
    const auto intField = [](const nlohmann::json& event, const char* field) {
        const auto it = event.find(field);
        if (it == event.end()) return 0;
        if (it->is_number_unsigned()) {
            const auto value = it->get<std::uint64_t>();
            return value <= static_cast<std::uint64_t>(std::numeric_limits<int>::max())
                       ? static_cast<int>(value)
                       : 0;
        }
        if (it->is_number_integer()) return it->get<int>();
        return 0;
    };
    std::map<std::string, std::vector<ReplayActionInfo>> actions;
    for (const auto& event : events) {
        if (!event.is_object()) continue;
        const auto typeIt = event.find("type");
        if (typeIt == event.end() || !typeIt->is_string() ||
            typeIt->get<std::string>() != "action") {
            continue;
        }
        const std::string matchId = core::jsonStringField(event, "match_id");
        if (matchId.empty()) continue;

        ReplayActionInfo action;
        action.tick = uintField(event, "tick", 0);
        action.player = core::jsonStringField(event, "player");
        action.action = core::jsonStringField(event, "action");
        action.cardId = core::jsonStringField(event, "card_id");
        action.damage = intField(event, "damage");
        action.heal = intField(event, "heal");
        action.draw = intField(event, "draw");
        action.entityDamage = intField(event, "entity_damage");
        action.entityHeal = intField(event, "entity_heal");
        action.destroy = intField(event, "destroy");
        action.exile = intField(event, "exile");
        action.discard = intField(event, "discard");
        if (const auto targetIt = event.find("target_id"); targetIt != event.end()) {
            if (action.action != "play") {
                throw std::runtime_error("only play actions may carry 'target_id'");
            }
            std::uint64_t raw = 0;
            if (targetIt->is_number_unsigned()) {
                raw = targetIt->get<std::uint64_t>();
            } else if (targetIt->is_number_integer()) {
                const auto value = targetIt->get<std::int64_t>();
                if (value < 0) {
                    throw std::runtime_error(
                        "action field 'target_id' must be an integer in uint32 range");
                }
                raw = static_cast<std::uint64_t>(value);
            } else {
                throw std::runtime_error("action field 'target_id' must be an integer");
            }
            if (raw > static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max())) {
                throw std::runtime_error(
                    "action field 'target_id' must be an integer in uint32 range");
            }
            action.targetInstanceId = static_cast<std::uint32_t>(raw);
        }
        if (auto altIt = event.find("alternative_cost");
            altIt != event.end() && altIt->is_boolean()) {
            action.alternativeCost = altIt->get<bool>();
        }
        actions[matchId].push_back(std::move(action));
    }
    return actions;
}

std::uint64_t clampedTick(std::uint64_t current, std::int64_t delta, std::uint64_t endTick) {
    if (delta >= 0) {
        const auto increase = static_cast<std::uint64_t>(delta);
        return std::min(endTick, current + increase);
    }
    const auto decrease = static_cast<std::uint64_t>(-(delta + 1)) + 1;
    return decrease >= current ? 0 : current - decrease;
}

}  // namespace

bool ReplayViewer::open(const core::Project& project, const std::filesystem::path& logPath) {
    open_ = false;
    error_.clear();
    logPath_ = logPath;
    project_ = project;
    events_.clear();
    matches_.clear();
    actions_.clear();
    selectedId_.clear();
    comparisonId_.clear();
    state_.reset();
    comparisonState_.reset();
    tick_ = 0;
    comparisonTick_ = 0;

    auto events = replay::readLog(logPath);
    if (!events.has_value()) {
        error_ = events.error().message;
        return false;
    }
    auto matches = replay::listMatches(*events);
    if (!matches.has_value()) {
        error_ = matches.error().message;
        return false;
    }
    if (matches->empty()) {
        error_ = "replay log contains no matches";
        return false;
    }
    events_ = std::move(*events);
    matches_ = std::move(*matches);
    try {
        actions_ = parseActions(events_);
    } catch (const std::exception& error) {
        error_ = std::string("invalid replay action event: ") + error.what();
        return false;
    }
    open_ = true;
    return true;
}

const replay::ReplayMatchInfo* ReplayViewer::selectedMatch() const {
    return findMatch(matches_, selectedId_);
}

const replay::ReplayMatchInfo* ReplayViewer::comparisonMatch() const {
    return findMatch(matches_, comparisonId_);
}

bool ReplayViewer::seekInto(const replay::ReplayMatchInfo& match, std::uint64_t targetTick,
                            std::optional<duel::DuelState>& target,
                            std::uint64_t& currentTick) {
    const std::uint64_t clamped = std::min(targetTick, match.endTick);
    auto state = replay::seekTo(events_, project_, match.matchId, clamped);
    if (!state.has_value()) {
        error_ = state.error().message;
        return false;
    }
    target = std::move(*state);
    currentTick = clamped;
    error_.clear();
    return true;
}

bool ReplayViewer::select(const std::string& matchId) {
    const auto* match = findMatch(matches_, matchId);
    if (match == nullptr) {
        error_ = "match not found: " + matchId;
        return false;
    }
    selectedId_ = matchId;
    return seekInto(*match, 0, state_, tick_);
}

bool ReplayViewer::selectComparison(const std::string& matchId) {
    const auto* match = findMatch(matches_, matchId);
    if (match == nullptr) {
        error_ = "match not found: " + matchId;
        return false;
    }
    comparisonId_ = matchId;
    return seekInto(*match, 0, comparisonState_, comparisonTick_);
}

void ReplayViewer::clearComparison() {
    comparisonId_.clear();
    comparisonState_.reset();
    comparisonTick_ = 0;
}

bool ReplayViewer::seek(std::uint64_t tick) {
    const auto* match = selectedMatch();
    if (match == nullptr) {
        error_ = "no match selected";
        return false;
    }
    return seekInto(*match, tick, state_, tick_);
}

bool ReplayViewer::step(std::int64_t delta) {
    const auto* match = selectedMatch();
    if (match == nullptr) {
        error_ = "no match selected";
        return false;
    }
    return seekInto(*match, clampedTick(tick_, delta, match->endTick), state_, tick_);
}

bool ReplayViewer::seekComparison(std::uint64_t tick) {
    const auto* match = comparisonMatch();
    if (match == nullptr) {
        error_ = "no comparison match selected";
        return false;
    }
    return seekInto(*match, tick, comparisonState_, comparisonTick_);
}

bool ReplayViewer::stepComparison(std::int64_t delta) {
    const auto* match = comparisonMatch();
    if (match == nullptr) {
        error_ = "no comparison match selected";
        return false;
    }
    return seekInto(*match, clampedTick(comparisonTick_, delta, match->endTick),
                    comparisonState_, comparisonTick_);
}

std::vector<ReplayActionInfo> ReplayViewer::actionsUpTo(std::uint64_t tick) const {
    std::vector<ReplayActionInfo> result;
    const auto found = actions_.find(selectedId_);
    if (found == actions_.end()) return result;
    for (const auto& action : found->second) {
        if (action.tick <= tick) result.push_back(action);
        else break;
    }
    return result;
}

}  // namespace voyabon::gui

// voyabon-gui - headless replay navigation model implementation.
#include "replay_viewer.hpp"

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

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
    std::map<std::string, std::vector<ReplayActionInfo>> actions;
    for (const auto& event : events) {
        if (event.value("type", std::string{}) != "action") continue;
        const std::string matchId = event.value("match_id", std::string{});
        if (matchId.empty()) continue;

        ReplayActionInfo action;
        action.tick = event.value("tick", std::uint64_t{0});
        action.player = event.value("player", std::string{});
        action.action = event.value("action", std::string{});
        action.cardId = event.value("card_id", std::string{});
        action.damage = event.value("damage", 0);
        action.heal = event.value("heal", 0);
        action.draw = event.value("draw", 0);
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
    actions_ = parseActions(events_);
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

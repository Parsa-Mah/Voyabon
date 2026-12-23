// voyabon-gui - headless replay navigation model (post-v1.0 Phase 4, P4.4/P4.5).
//
// The viewer caches one JSONL log, lists its matches, and seeks the primary
// and optional comparison match through the replay backend. It is read-only
// and ImGui/SDL-free, so navigation is testable without a display.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/duel_state.hpp"
#include "voyabon/project.hpp"
#include "voyabon/replay.hpp"

namespace voyabon::gui {

/// One action line decoded for the replay action list.
struct ReplayActionInfo {
    std::uint64_t tick = 0;
    std::string player;
    std::string action;
    std::string cardId;
    std::int32_t damage = 0;
    std::int32_t heal = 0;
    std::int32_t draw = 0;
    std::int32_t entityDamage = 0;
    std::int32_t entityHeal = 0;
    std::int32_t destroy = 0;
    std::int32_t exile = 0;
    std::int32_t discard = 0;
    std::uint32_t targetInstanceId = 0;
    bool alternativeCost = false;
};

class ReplayViewer {
public:
    /// Open a JSONL log against a parsed project. Returns false and sets an
    /// error when the log is missing/malformed or no match starts are present.
    bool open(const core::Project& project, const std::filesystem::path& logPath);

    bool isOpen() const { return open_; }
    const std::string& error() const { return error_; }
    const std::filesystem::path& logPath() const { return logPath_; }
    const std::vector<replay::ReplayMatchInfo>& matches() const { return matches_; }

    const replay::ReplayMatchInfo* selectedMatch() const;
    const replay::ReplayMatchInfo* comparisonMatch() const;
    bool select(const std::string& matchId);
    bool selectComparison(const std::string& matchId);
    void clearComparison();

    bool seek(std::uint64_t tick);
    bool step(std::int64_t delta);
    bool seekComparison(std::uint64_t tick);
    bool stepComparison(std::int64_t delta);

    std::uint64_t tick() const { return tick_; }
    std::uint64_t comparisonTick() const { return comparisonTick_; }
    const duel::DuelState* state() const { return state_ ? &*state_ : nullptr; }
    const duel::DuelState* comparisonState() const {
        return comparisonState_ ? &*comparisonState_ : nullptr;
    }

    /// Actions of the selected match at or before `tick`, in log order.
    std::vector<ReplayActionInfo> actionsUpTo(std::uint64_t tick) const;

private:
    bool seekInto(const replay::ReplayMatchInfo& match, std::uint64_t targetTick,
                  std::optional<duel::DuelState>& target, std::uint64_t& currentTick);

    bool open_ = false;
    std::string error_;
    std::filesystem::path logPath_;
    core::Project project_;
    std::vector<nlohmann::json> events_;
    std::vector<replay::ReplayMatchInfo> matches_;
    std::map<std::string, std::vector<ReplayActionInfo>> actions_;

    std::string selectedId_;
    std::string comparisonId_;
    std::optional<duel::DuelState> state_;
    std::optional<duel::DuelState> comparisonState_;
    std::uint64_t tick_ = 0;
    std::uint64_t comparisonTick_ = 0;
};

}  // namespace voyabon::gui

// voyabon-play-scene - headless interactive Play choice model (Phase 13 P13.1).
#include "voyabon/play_interaction.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace voyabon::play {
namespace {

const core::CardDefinition* findCard(const core::Project& project, const std::string& id) {
    for (const auto& card : project.cards) {
        if (card.id == id) {
            return &card;
        }
    }
    return nullptr;
}

std::string cardDisplayName(const core::Project& project, const std::string& cardId) {
    const core::CardDefinition* card = findCard(project, cardId);
    if (card != nullptr && !card->name.empty()) {
        return card->name;
    }
    return cardId;
}

std::string modeLabel(const core::CardDefinition* card, bool alternativeCost) {
    if (!alternativeCost) {
        return "Mana " + std::to_string(card != nullptr ? card->cost : 0);
    }
    if (card != nullptr && card->alternativeCost.is_object()) {
        const auto typeIt = card->alternativeCost.find("type");
        const auto amountIt = card->alternativeCost.find("amount");
        const std::string type = typeIt != card->alternativeCost.end() && typeIt->is_string()
                                     ? typeIt->get<std::string>()
                                     : std::string{};
        const std::int64_t amount =
            amountIt != card->alternativeCost.end() && amountIt->is_number_integer()
                ? amountIt->get<std::int64_t>()
                : 0;
        if (type == "life") {
            return "Pay " + std::to_string(amount) + " life";
        }
        if (type == "discard") {
            return "Discard " + std::to_string(amount);
        }
    }
    return "Alternative cost";
}

std::string targetLabel(const core::Project& project, const duel::DuelState& duel,
                        std::uint32_t targetInstanceId) {
    if (targetInstanceId == 0) {
        return {};
    }
    for (const auto& player : duel.players) {
        for (const auto& entity : player.board) {
            if (entity.instanceId != targetInstanceId) {
                continue;
            }
            const core::CardDefinition* card = findCard(project, entity.cardId);
            const std::int32_t maxHealth =
                card != nullptr && card->health > 0 ? card->health : entity.health;
            return cardDisplayName(project, entity.cardId) + " #" +
                   std::to_string(entity.instanceId) + " (HP " + std::to_string(entity.health) +
                   "/" + std::to_string(maxHealth) + ")";
        }
    }
    return "target #" + std::to_string(targetInstanceId);
}

bool visibleBoardEntityId(const std::vector<std::uint32_t>& visibleEntityIds,
                          std::uint32_t instanceId) {
    return std::find(visibleEntityIds.begin(), visibleEntityIds.end(), instanceId) !=
           visibleEntityIds.end();
}

}  // namespace

std::vector<std::uint32_t> visibleBoardEntityIds(const duel::DuelState& duel) {
    std::vector<std::uint32_t> ids;
    for (const auto& player : duel.players) {
        const std::size_t limit = std::min(player.board.size(), kVisibleBoardCardsPerPlayer);
        for (std::size_t index = 0; index < limit; ++index) {
            ids.push_back(player.board[index].instanceId);
        }
    }
    return ids;
}

std::vector<PlayActionChoice> legalPlayChoices(const core::Project& project,
                                               const duel::DuelState& duel) {
    std::vector<PlayActionChoice> choices;
    for (const duel::DuelAction& action : duel::getLegalActions(duel, project)) {
        if (action.type != duel::DuelActionType::PlayCard) {
            continue;
        }
        const core::CardDefinition* card = findCard(project, action.cardId);
        PlayActionChoice choice;
        choice.action = action;
        choice.modeLabel = modeLabel(card, action.alternativeCost);
        choice.targetLabel = targetLabel(project, duel, action.targetInstanceId);
        choice.label = choice.targetLabel.empty() ? choice.modeLabel
                                                  : choice.modeLabel + " -> " + choice.targetLabel;
        choices.push_back(std::move(choice));
    }
    return choices;
}

std::vector<PlayModeChoice> playModeChoices(const std::vector<PlayActionChoice>& choices,
                                            std::uint32_t cardInstanceId) {
    std::vector<PlayModeChoice> modes;
    for (const auto& choice : choices) {
        if (choice.action.instanceId != cardInstanceId) {
            continue;
        }
        const bool alternative = choice.action.alternativeCost;
        const bool seen =
            std::any_of(modes.begin(), modes.end(), [alternative](const PlayModeChoice& mode) {
                return mode.alternativeCost == alternative;
            });
        if (!seen) {
            modes.push_back(PlayModeChoice{alternative, choice.modeLabel});
        }
    }
    return modes;
}

std::vector<PlayTargetChoice> playTargetChoices(const std::vector<PlayActionChoice>& choices,
                                                std::uint32_t cardInstanceId,
                                                bool alternativeCost) {
    std::vector<PlayTargetChoice> targets;
    for (const auto& choice : choices) {
        if (choice.action.instanceId != cardInstanceId ||
            choice.action.alternativeCost != alternativeCost ||
            choice.action.targetInstanceId == 0) {
            continue;
        }
        const std::uint32_t targetId = choice.action.targetInstanceId;
        const bool seen =
            std::any_of(targets.begin(), targets.end(), [targetId](const PlayTargetChoice& target) {
                return target.instanceId == targetId;
            });
        if (!seen) {
            targets.push_back(PlayTargetChoice{targetId, choice.targetLabel});
        }
    }
    return targets;
}

std::vector<PlayTargetChoice> hiddenPlayTargets(const std::vector<PlayActionChoice>& choices,
                                                const std::vector<std::uint32_t>& visibleEntityIds,
                                                std::uint32_t cardInstanceId,
                                                bool alternativeCost) {
    std::vector<PlayTargetChoice> hidden;
    for (const PlayTargetChoice& target :
         playTargetChoices(choices, cardInstanceId, alternativeCost)) {
        if (!visibleBoardEntityId(visibleEntityIds, target.instanceId)) {
            hidden.push_back(target);
        }
    }
    return hidden;
}

PlayPickerStep clickPlayCard(const core::Project& project, const duel::DuelState& duel,
                             PlayPicker& picker, std::uint32_t cardInstanceId) {
    PlayPickerStep step;
    if (cardInstanceId == 0) {
        picker.cancel();
        return step;
    }
    const std::vector<PlayActionChoice> choices = legalPlayChoices(project, duel);
    std::vector<PlayActionChoice> cardChoices;
    for (const auto& choice : choices) {
        if (choice.action.instanceId == cardInstanceId) {
            cardChoices.push_back(choice);
        }
    }
    if (cardChoices.empty()) {
        picker.cancel();
        return step;
    }
    const std::vector<PlayModeChoice> modes = playModeChoices(choices, cardInstanceId);
    if (modes.size() > 1) {
        picker.stage = PlayPickerStage::ChoosingMode;
        picker.cardInstanceId = cardInstanceId;
        picker.alternativeCost = false;
        picker.page = 0;
        step.handled = true;
        return step;
    }
    const bool alternative = !modes.empty() && modes.front().alternativeCost;
    if (cardChoices.size() == 1) {
        step.action = cardChoices.front().action;
        step.handled = true;
        picker.cancel();
        return step;
    }
    picker.stage = PlayPickerStage::ChoosingTarget;
    picker.cardInstanceId = cardInstanceId;
    picker.alternativeCost = alternative;
    picker.page = 0;
    step.handled = true;
    return step;
}

PlayPickerStep choosePlayMode(const core::Project& project, const duel::DuelState& duel,
                              PlayPicker& picker, bool alternativeCost) {
    PlayPickerStep step;
    if (picker.stage != PlayPickerStage::ChoosingMode) {
        return step;
    }
    const std::vector<PlayActionChoice> choices = legalPlayChoices(project, duel);
    std::vector<PlayActionChoice> matching;
    for (const auto& choice : choices) {
        if (choice.action.instanceId == picker.cardInstanceId &&
            choice.action.alternativeCost == alternativeCost) {
            matching.push_back(choice);
        }
    }
    if (matching.empty()) {
        picker.cancel();
        return step;
    }
    if (matching.size() == 1) {
        step.action = matching.front().action;
        step.handled = true;
        picker.cancel();
        return step;
    }
    picker.stage = PlayPickerStage::ChoosingTarget;
    picker.alternativeCost = alternativeCost;
    picker.page = 0;
    step.handled = true;
    return step;
}

PlayPickerStep choosePlayTarget(const core::Project& project, const duel::DuelState& duel,
                                PlayPicker& picker, std::uint32_t targetInstanceId) {
    PlayPickerStep step;
    if (picker.stage != PlayPickerStage::ChoosingTarget || targetInstanceId == 0) {
        return step;
    }
    const std::vector<PlayActionChoice> choices = legalPlayChoices(project, duel);
    for (const auto& choice : choices) {
        if (choice.action.instanceId == picker.cardInstanceId &&
            choice.action.alternativeCost == picker.alternativeCost &&
            choice.action.targetInstanceId == targetInstanceId) {
            step.action = choice.action;
            step.handled = true;
            picker.cancel();
            return step;
        }
    }
    return step;
}

bool scrollPlayTargets(const core::Project& project, const duel::DuelState& duel,
                       PlayPicker& picker, int delta) {
    if (picker.stage != PlayPickerStage::ChoosingTarget) {
        return false;
    }
    const std::vector<PlayActionChoice> choices = legalPlayChoices(project, duel);
    const std::vector<PlayTargetChoice> hidden = hiddenPlayTargets(
        choices, visibleBoardEntityIds(duel), picker.cardInstanceId, picker.alternativeCost);
    if (hidden.empty()) {
        return false;
    }
    const std::size_t pages = (hidden.size() + kHiddenTargetPageSize - 1) / kHiddenTargetPageSize;
    const std::int64_t next = static_cast<std::int64_t>(picker.page) + delta;
    const std::int64_t clamped =
        std::clamp<std::int64_t>(next, 0, static_cast<std::int64_t>(pages - 1));
    picker.page = static_cast<std::size_t>(clamped);
    return true;
}

}  // namespace voyabon::play

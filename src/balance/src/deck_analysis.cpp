// voyabon-balance - deck analysis implementation.
#include "voyabon/balance.hpp"

#include <algorithm>
#include <cstdint>
#include <set>
#include <string>

#include "voyabon/duel_state.hpp"

namespace voyabon::balance {
namespace {

const core::CardDefinition* findCard(const core::Project& project, const std::string& cardId) {
    for (const auto& card : project.cards) {
        if (card.id == cardId) return &card;
    }
    return nullptr;
}

}  // namespace

DeckAnalysis analyzeDeck(const core::Project& project, const core::Deck& deck) {
    DeckAnalysis analysis;
    analysis.deckId = deck.id;
    analysis.minCost = 0;
    analysis.maxCost = 0;

    std::set<std::string> knownIds;
    std::set<std::string> missingIds;
    std::int64_t weightedCost = 0;

    for (const auto& entry : deck.cards) {
        analysis.totalCards += entry.quantity;

        const core::CardDefinition* card = findCard(project, entry.cardId);
        if (card == nullptr) {
            missingIds.insert(entry.cardId);
            continue;
        }

        knownIds.insert(card->id);
        analysis.resolvedCards += entry.quantity;
        analysis.costHistogram[card->cost] += entry.quantity;
        weightedCost += static_cast<std::int64_t>(card->cost) *
                        static_cast<std::int64_t>(entry.quantity);

        const auto effects = duel::cardEffectSummary(project, card->id);
        const std::int64_t quantity = static_cast<std::int64_t>(entry.quantity);
        analysis.damage += static_cast<std::int64_t>(effects.damage) * quantity;
        analysis.heal += static_cast<std::int64_t>(effects.heal) * quantity;
        analysis.draw += static_cast<std::int64_t>(effects.draw) * quantity;
        analysis.entityDamage += static_cast<std::int64_t>(effects.entityDamage) * quantity;
        analysis.entityHeal += static_cast<std::int64_t>(effects.entityHeal) * quantity;
        analysis.destroy += static_cast<std::int64_t>(effects.destroy) * quantity;
        analysis.exile += static_cast<std::int64_t>(effects.exile) * quantity;
        analysis.discard += static_cast<std::int64_t>(effects.discard) * quantity;
        if (card->kind == "entity") {
            analysis.entityCards += entry.quantity;
            analysis.entityHealth += static_cast<std::int64_t>(card->health) * quantity;
        }
    }

    analysis.uniqueCards = knownIds.size();
    if (analysis.resolvedCards > 0) {
        analysis.averageCostMilli =
            (weightedCost * 1000) / static_cast<std::int64_t>(analysis.resolvedCards);
        analysis.minCost = analysis.costHistogram.begin()->first;
        analysis.maxCost = analysis.costHistogram.rbegin()->first;
    }
    analysis.missingCards.assign(missingIds.begin(), missingIds.end());
    return analysis;
}

nlohmann::json DeckAnalysis::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["format_version"] = kDeckAnalysisFormatVersion;
    json["deck"] = deckId;
    json["total_cards"] = totalCards;
    json["resolved_cards"] = resolvedCards;
    json["unique_cards"] = uniqueCards;
    json["min_cost"] = minCost;
    json["max_cost"] = maxCost;
    json["average_cost_milli"] = averageCostMilli;
    json["damage"] = damage;
    json["heal"] = heal;
    json["draw"] = draw;
    json["entity_cards"] = entityCards;
    json["entity_health"] = entityHealth;
    json["entity_damage"] = entityDamage;
    json["entity_heal"] = entityHeal;
    json["destroy"] = destroy;
    json["exile"] = exile;
    json["discard"] = discard;
    json["missing_cards"] = missingCards;

    nlohmann::json histogram = nlohmann::json::object();
    for (const auto& [cost, quantity] : costHistogram) {
        histogram[std::to_string(cost)] = quantity;
    }
    json["cost_histogram"] = std::move(histogram);
    return json;
}

}  // namespace voyabon::balance

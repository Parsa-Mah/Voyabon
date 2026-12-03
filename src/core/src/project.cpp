// voyabon-core - project definition implementation.
#include "voyabon/project.hpp"

#include <algorithm>

#include "voyabon/rules.hpp"

namespace voyabon::core {

std::string canonicalDeckString(const Project& project) {
    // Deterministic canonical form: decks sorted by id, each deck's entries
    // sorted by cardId. Quantities included. Used as the immutable seed input.
    std::string out = "decks v1\\n";

    auto sortedDecks = project.decks;
    std::sort(sortedDecks.begin(), sortedDecks.end(),
              [](const Deck& a, const Deck& b) { return a.id < b.id; });

    for (const auto& deck : sortedDecks) {
        out += "deck " + deck.id + "\\n";
        auto sortedEntries = deck.cards;
        std::sort(sortedEntries.begin(), sortedEntries.end(),
                  [](const Deck::Entry& a, const Deck::Entry& b) { return a.cardId < b.cardId; });
        for (const auto& entry : sortedEntries) {
            out += "  " + entry.cardId + " x " + std::to_string(entry.quantity) + "\\n";
        }
    }
    return out;
}

}  // namespace voyabon::core

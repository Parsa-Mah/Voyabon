// voyabon-core - project definition implementation.
#include "voyabon/project.hpp"

#include <algorithm>

#include "voyabon/rules.hpp"

namespace voyabon::core {

bool isSafeFileId(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    if (id == "." || id == "..") return false;
    for (const char c : id) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
              c == '.')) {
            return false;
        }
    }
    return true;
}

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
        // Sideboard lines are appended only when a deck declares one, so
        // pre-P12.3 deck seeds stay byte-identical.
        if (!deck.sideboard.empty()) {
            auto sortedSideboard = deck.sideboard;
            std::sort(sortedSideboard.begin(), sortedSideboard.end(),
                      [](const Deck::Entry& a, const Deck::Entry& b) {
                          return a.cardId < b.cardId;
                      });
            out += "  sideboard\\n";
            for (const auto& entry : sortedSideboard) {
                out += "    " + entry.cardId + " x " + std::to_string(entry.quantity) + "\\n";
            }
        }
    }
    return out;
}

}  // namespace voyabon::core

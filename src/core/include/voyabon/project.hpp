// voyabon-core - project definition (parsed, validated) and deck structures.
// Project files are plain-text JSON under projects/<name>/, schema-validated
// by the loader (see loader.hpp). The core never reads files directly.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "voyabon/types.hpp"

namespace voyabon::core {

/// Generic match configuration. HP counts and turn model are game-specific
/// (EV-08) and intentionally NOT part of the core schema.
struct MatchConfig {
    std::uint32_t players;   // number of players (>= 1)
    std::uint64_t maxTicks;  // game-wide tick cap (> 0)
};

/// A deck: an ordered list of card references with quantities.
struct Deck {
    struct Entry {
        std::string cardId;
        std::uint32_t quantity;  // >= 1

        Entry() = default;
        Entry(std::string cardId_in, std::uint32_t quantity_in)
            : cardId(std::move(cardId_in)), quantity(quantity_in) {}
    };

    std::string id;
    std::vector<Entry> cards;

    Deck() = default;
    Deck(std::string id_in, std::vector<Entry> cards_in = {})
        : id(std::move(id_in)), cards(std::move(cards_in)) {}
};

/// A fully validated project.
struct Project {
    std::string name;
    std::string version;
    std::vector<CardDefinition> cards;
    MatchConfig matchConfig;
    std::vector<Deck> decks;
};

}  // namespace voyabon::core

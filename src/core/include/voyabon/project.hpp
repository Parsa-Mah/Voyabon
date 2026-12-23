// voyabon-core - project definition (parsed, validated) and deck structures.
// Project files are plain-text JSON under projects/<name>/, schema-validated
// by the loader (see loader.hpp). The core never reads files directly.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "voyabon/types.hpp"

namespace voyabon::core {

/// Current project.json format version (D-05 / EV-36). A missing field is
/// treated as version 1; versions newer than this are rejected.
inline constexpr std::uint32_t kProjectFormatVersion = 1;

/// Hardening bounds (EV-36): keep every parsed value inside its C++ type and
/// bound the work a malformed project can request. These are deliberately far
/// above any real CardForge deck; they exist to reject hostile/absurd input.
inline constexpr std::uint32_t kMaxPlayers = 1'000'000;
inline constexpr std::uint32_t kMaxDeckQuantity = 100'000;
inline constexpr std::uint64_t kMaxDeckSize = 1'000'000;

/// True when `id` is a safe filename component: 1..64 chars from
/// `[a-z0-9._-]`, and not `.` or `..`. Card ids use this alphabet.
bool isSafeFileId(const std::string& id);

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
    /// Optional sideboard entries (pre-game reserve; validated like cards but
    /// kept in a separate zone and never dealt into the opening hand).
    std::vector<Entry> sideboard;

    Deck() = default;
    Deck(std::string id_in, std::vector<Entry> cards_in = {},
         std::vector<Entry> sideboard_in = {})
        : id(std::move(id_in)), cards(std::move(cards_in)),
          sideboard(std::move(sideboard_in)) {}
};

/// A fully validated project.
struct Project {
    std::string name;
    std::string version;
    std::vector<CardDefinition> cards;
    MatchConfig matchConfig;
    std::vector<Deck> decks;
    std::uint32_t formatVersion = kProjectFormatVersion;  // project.json format (D-05)
    /// Optional persistent project identifier (`proj_...`) from project.json.
    /// Generated once when a vault/project id is first needed so sealed
    /// ciphertext and AAD survive moving or cloning the checkout.
    std::string projectId;
};

}  // namespace voyabon::core

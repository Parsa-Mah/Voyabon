// voyabon-duel - deterministic meta formats (Phase 18, G-08).
#include "voyabon/formats.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <utility>

#include "voyabon/hash.hpp"
#include "voyabon/rng.hpp"
#include "voyabon/rules.hpp"

namespace voyabon::duel {
namespace {

using json = nlohmann::json;

constexpr std::size_t kMaxBannedCards = 4096;
constexpr std::size_t kMaxSideboardPlanSwaps = 4096;
constexpr std::size_t kMaxLimitedSheetCards = 1'000'000;

std::uint64_t projectSeedOf(const core::Project& project) {
    return core::fnv1a64(core::canonicalDeckString(project));
}

std::uint64_t mixSeed(const std::string& key) {
    return core::SplitMix64(core::fnv1a64(key)).next();
}

std::uint64_t seriesGameSeed(std::uint64_t baseSeed, std::uint32_t game) {
    if (game == 0) return baseSeed;
    return mixSeed("series-game|" + std::to_string(baseSeed) + "|" + std::to_string(game));
}

std::optional<std::uint32_t> readUint32(const json& value) {
    if (value.is_number_unsigned()) {
        const auto raw = value.get<std::uint64_t>();
        if (raw <= std::numeric_limits<std::uint32_t>::max()) {
            return static_cast<std::uint32_t>(raw);
        }
        return std::nullopt;
    }
    if (value.is_number_integer()) {
        const auto raw = value.get<std::int64_t>();
        if (raw >= 0 && raw <= std::numeric_limits<std::uint32_t>::max()) {
            return static_cast<std::uint32_t>(raw);
        }
    }
    return std::nullopt;
}

core::ErrorRecord annotate(core::ErrorRecord error, const json& extra) {
    if (!error.context.is_object()) error.context = json::object();
    for (const auto& [key, value] : extra.items()) {
        if (!error.context.contains(key)) error.context[key] = value;
    }
    return error;
}

const core::CardDefinition* findCardDef(const core::Project& project, const std::string& id) {
    for (const auto& card : project.cards) {
        if (card.id == id) return &card;
    }
    return nullptr;
}

const core::Deck* findDeckDef(const core::Project& project, const std::string& id) {
    for (const auto& deck : project.decks) {
        if (deck.id == id) return &deck;
    }
    return nullptr;
}

void appendErrors(json& out, const std::vector<core::ErrorRecord>& errors) {
    out = json::array();
    for (const auto& error : errors)
        out.push_back(error.toJSON());
}

/// Validate one deck against rules. `project` is null only for the
/// post-sideboard check inside applySideboard, where card references are
/// inherited from an already-loaded deck and therefore already known.
FormatValidation validateDeckCore(const core::Project* project, const core::Deck& deck,
                                  const FormatRules& rules) {
    FormatValidation result;

    const auto add = [&](std::string code, std::string message, json context) {
        if (!context.is_object()) context = json::object();
        context["deck"] = deck.id;
        result.errors.emplace_back(std::move(code), std::move(message), std::move(context));
    };

    std::map<std::string, std::uint64_t> copies;
    std::uint64_t mainSize = 0;
    std::uint64_t sideboardSize = 0;

    const auto checkZone = [&](const std::vector<core::Deck::Entry>& entries, const char* zone,
                               std::uint64_t& size) {
        std::set<std::string> seen;
        for (std::size_t index = 0; index < entries.size(); ++index) {
            const auto& entry = entries[index];
            const std::string field = std::string(zone) + "[" + std::to_string(index) + "]";
            if (entry.cardId.empty()) {
                add("invalid-type",
                    std::string("deck '") + zone + "' entry requires a non-empty card id",
                    json{{"field", field}});
                continue;
            }
            if (entry.quantity == 0) {
                add("out-of-range", std::string("deck '") + zone + "' entry quantity must be >= 1",
                    json{{"field", field + ".quantity"}, {"value", 0}});
                continue;
            }
            if (!seen.insert(entry.cardId).second) {
                add("duplicate-id",
                    "duplicate card entry in deck '" + std::string(zone) + "': " + entry.cardId,
                    json{{"field", field + ".card"}, {"card", entry.cardId}});
            }
            if (project != nullptr && findCardDef(*project, entry.cardId) == nullptr) {
                add("unknown-card", "deck references unknown card id: " + entry.cardId,
                    json{{"field", field + ".card"}, {"card", entry.cardId}});
            }
            size += entry.quantity;
            copies[entry.cardId] += entry.quantity;
        }
    };

    checkZone(deck.cards, "cards", mainSize);
    checkZone(deck.sideboard, "sideboard", sideboardSize);

    if (mainSize < rules.minMainDeck) {
        add("deck-too-small",
            "main deck has " + std::to_string(mainSize) + " cards, minimum is " +
                std::to_string(rules.minMainDeck),
            json{{"main_deck", mainSize}, {"minimum", rules.minMainDeck}});
    }
    if (mainSize > rules.maxMainDeck) {
        add("deck-too-large",
            "main deck has " + std::to_string(mainSize) + " cards, maximum is " +
                std::to_string(rules.maxMainDeck),
            json{{"main_deck", mainSize}, {"maximum", rules.maxMainDeck}});
    }
    if (sideboardSize > rules.maxSideboard) {
        add("sideboard-too-large",
            "sideboard has " + std::to_string(sideboardSize) + " cards, maximum is " +
                std::to_string(rules.maxSideboard),
            json{{"sideboard", sideboardSize}, {"maximum", rules.maxSideboard}});
    }

    const std::set<std::string> banned(rules.bannedCards.begin(), rules.bannedCards.end());
    for (const auto& [cardId, count] : copies) {
        if (banned.count(cardId) != 0) {
            add("banned-card", "card '" + cardId + "' is banned by the format",
                json{{"card", cardId}});
        }
        if (count > rules.maxCopiesPerCard) {
            add("too-many-copies",
                "card '" + cardId + "' has " + std::to_string(count) + " copies, maximum is " +
                    std::to_string(rules.maxCopiesPerCard),
                json{{"card", cardId}, {"copies", count}, {"maximum", rules.maxCopiesPerCard}});
        }
    }

    result.valid = result.errors.empty();
    return result;
}

bool takeEntry(std::vector<core::Deck::Entry>& entries, const std::string& cardId,
               std::uint32_t quantity, std::uint32_t& available) {
    for (auto it = entries.begin(); it != entries.end(); ++it) {
        if (it->cardId != cardId) continue;
        available = it->quantity;
        if (it->quantity < quantity) return false;
        it->quantity -= quantity;
        if (it->quantity == 0) entries.erase(it);
        return true;
    }
    available = 0;
    return false;
}

void addEntry(std::vector<core::Deck::Entry>& entries, const std::string& cardId,
              std::uint32_t quantity) {
    for (auto& entry : entries) {
        if (entry.cardId != cardId) continue;
        entry.quantity += quantity;
        return;
    }
    entries.emplace_back(cardId, quantity);
}

std::expected<void, core::ErrorRecord>
validateLimitedCommon(const core::Project& project, std::uint32_t seats, std::uint32_t packsPerSeat,
                      std::uint32_t cardsPerPack, std::uint32_t cardCopiesPerPack) {
    if (project.cards.empty()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "limited formats require at least one card",
                                                 json{{"field", "cards"}}));
    }
    if (seats == 0 || seats > kMaxLimitedSeats) {
        return std::unexpected(core::ErrorRecord(
            "out-of-range", "'seats' must be in [1, " + std::to_string(kMaxLimitedSeats) + "]",
            json{{"field", "seats"}, {"value", seats}}));
    }
    if (packsPerSeat == 0 || packsPerSeat > kMaxLimitedPacksPerSeat) {
        return std::unexpected(core::ErrorRecord(
            "out-of-range",
            "'packs_per_seat' must be in [1, " + std::to_string(kMaxLimitedPacksPerSeat) + "]",
            json{{"field", "packs_per_seat"}, {"value", packsPerSeat}}));
    }
    if (cardsPerPack == 0 || cardsPerPack > kMaxLimitedCardsPerPack) {
        return std::unexpected(core::ErrorRecord(
            "out-of-range",
            "'cards_per_pack' must be in [1, " + std::to_string(kMaxLimitedCardsPerPack) + "]",
            json{{"field", "cards_per_pack"}, {"value", cardsPerPack}}));
    }
    if (cardCopiesPerPack == 0 || cardCopiesPerPack > kMaxLimitedCardCopiesPerPack) {
        return std::unexpected(core::ErrorRecord(
            "out-of-range",
            "'card_copies_per_pack' must be in [1, " +
                std::to_string(kMaxLimitedCardCopiesPerPack) + "]",
            json{{"field", "card_copies_per_pack"}, {"value", cardCopiesPerPack}}));
    }
    if (project.cards.size() > kMaxLimitedSheetCards / cardCopiesPerPack) {
        return std::unexpected(core::ErrorRecord(
            "out-of-range",
            "limited card sheet exceeds the maximum of " + std::to_string(kMaxLimitedSheetCards) +
                " entries",
            json{{"field", "card_copies_per_pack"}, {"value", cardCopiesPerPack}}));
    }
    const std::size_t sheetSize = project.cards.size() * cardCopiesPerPack;
    if (sheetSize < cardsPerPack) {
        return std::unexpected(
            core::ErrorRecord("insufficient-card-pool",
                              "'cards_per_pack' exceeds the deterministic card sheet of " +
                                  std::to_string(sheetSize) + " entries",
                              json{{"required", cardsPerPack}, {"available", sheetSize}}));
    }
    return {};
}

/// One deterministic pack: sorted card ids expanded `cardCopiesPerPack` times
/// and shuffled by SplitMix64 seeded from (effective seed, pack index).
std::vector<std::string> drawLimitedPack(const core::Project& project, std::uint64_t seed,
                                         std::uint32_t packIndex, std::uint32_t cardsPerPack,
                                         std::uint32_t cardCopiesPerPack) {
    std::vector<std::string> cardIds;
    cardIds.reserve(project.cards.size());
    for (const auto& card : project.cards)
        cardIds.push_back(card.id);
    std::sort(cardIds.begin(), cardIds.end());

    std::vector<std::string> sheet;
    sheet.reserve(cardIds.size() * cardCopiesPerPack);
    for (const auto& cardId : cardIds) {
        for (std::uint32_t copy = 0; copy < cardCopiesPerPack; ++copy) {
            sheet.push_back(cardId);
        }
    }
    core::SplitMix64 rng(
        mixSeed("limited-pack|" + std::to_string(seed) + "|" + std::to_string(packIndex)));
    for (std::size_t size = sheet.size(); size > 1; --size) {
        const std::size_t pick = static_cast<std::size_t>(rng.next() % size);
        std::swap(sheet[size - 1], sheet[pick]);
    }
    sheet.resize(cardsPerPack);
    return sheet;
}

/// Documented deterministic limited pick value: cost, declared effect summary,
/// entity health, instant timing, and presence of an alternative cost.
std::int64_t cardPickValue(const core::Project& project, const std::string& cardId) {
    const core::CardDefinition* card = findCardDef(project, cardId);
    if (card == nullptr) return 0;
    const CardEffectSummary summary = cardEffectSummary(project, cardId);
    std::int64_t value = static_cast<std::int64_t>(card->cost) * 4;
    value += static_cast<std::int64_t>(summary.damage) * 3;
    value += static_cast<std::int64_t>(summary.heal) * 2;
    value += static_cast<std::int64_t>(summary.draw) * 3;
    value += static_cast<std::int64_t>(summary.entityDamage) * 3;
    value += static_cast<std::int64_t>(summary.entityHeal) * 2;
    value += static_cast<std::int64_t>(summary.destroy) * 5;
    value += static_cast<std::int64_t>(summary.exile) * 5;
    value += static_cast<std::int64_t>(summary.discard) * 3;
    if (card->kind == "entity") value += static_cast<std::int64_t>(card->health);
    if (card->timing == "instant") value += 1;
    if (!card->alternativeCost.empty()) value += 1;
    return value;
}

std::size_t choosePackPick(const core::Project& project, const std::vector<std::string>& pack) {
    std::size_t best = 0;
    std::int64_t bestValue = cardPickValue(project, pack[0]);
    for (std::size_t index = 1; index < pack.size(); ++index) {
        const std::int64_t value = cardPickValue(project, pack[index]);
        if (value > bestValue || (value == bestValue && pack[index] < pack[best])) {
            best = index;
            bestValue = value;
        }
    }
    return best;
}

std::vector<core::Deck::Entry>
entriesFromCounts(const std::map<std::string, std::uint32_t>& counts) {
    std::vector<core::Deck::Entry> entries;
    entries.reserve(counts.size());
    for (const auto& [cardId, quantity] : counts) {
        if (quantity > 0) entries.emplace_back(cardId, quantity);
    }
    return entries;
}

}  // namespace

// --- Format rules ------------------------------------------------------------

nlohmann::json FormatRules::toJSON() const {
    std::vector<std::string> banned = bannedCards;
    std::sort(banned.begin(), banned.end());
    banned.erase(std::unique(banned.begin(), banned.end()), banned.end());
    return nlohmann::json{{"min_main_deck", minMainDeck},
                          {"max_main_deck", maxMainDeck},
                          {"max_copies_per_card", maxCopiesPerCard},
                          {"max_sideboard", maxSideboard},
                          {"max_sideboard_swaps", maxSideboardSwaps},
                          {"banned_cards", banned}};
}

std::expected<FormatRules, core::ErrorRecord> FormatRules::fromJSON(const nlohmann::json& value) {
    if (!value.is_object()) {
        return std::unexpected(core::ErrorRecord("invalid-type", "format rules must be an object",
                                                 nlohmann::json{{"expected", "object"}}));
    }
    FormatRules rules;
    const auto readField = [&](const char* key, std::uint32_t maximum,
                               std::uint32_t& out) -> std::expected<void, core::ErrorRecord> {
        const auto it = value.find(key);
        if (it == value.end()) return {};
        const auto parsed = readUint32(*it);
        if (!parsed.has_value()) {
            return std::unexpected(core::ErrorRecord("invalid-type",
                                                     std::string("format rules '") + key +
                                                         "' must be a non-negative integer",
                                                     nlohmann::json{{"field", key}}));
        }
        if (*parsed > maximum) {
            return std::unexpected(core::ErrorRecord(
                "out-of-range",
                std::string("format rules '") + key + "' must be <= " + std::to_string(maximum),
                nlohmann::json{{"field", key}, {"value", *parsed}, {"maximum", maximum}}));
        }
        out = *parsed;
        return {};
    };
    const auto maxDeckSize = static_cast<std::uint32_t>(core::kMaxDeckSize);
    for (auto field : {std::pair{"min_main_deck", std::pair{&rules.minMainDeck, maxDeckSize}},
                       std::pair{"max_main_deck", std::pair{&rules.maxMainDeck, maxDeckSize}},
                       std::pair{"max_copies_per_card",
                                 std::pair{&rules.maxCopiesPerCard, kMaxFormatCopiesPerCard}},
                       std::pair{"max_sideboard", std::pair{&rules.maxSideboard, maxDeckSize}},
                       std::pair{"max_sideboard_swaps",
                                 std::pair{&rules.maxSideboardSwaps, kMaxFormatSideboardSwaps}}}) {
        const auto read = readField(field.first, field.second.second, *field.second.first);
        if (!read.has_value()) return std::unexpected(read.error());
    }
    if (rules.minMainDeck > rules.maxMainDeck) {
        return std::unexpected(core::ErrorRecord(
            "invalid-argument", "format rules 'min_main_deck' must be <= 'max_main_deck'",
            nlohmann::json{{"min_main_deck", rules.minMainDeck},
                           {"max_main_deck", rules.maxMainDeck}}));
    }
    const auto bannedIt = value.find("banned_cards");
    if (bannedIt != value.end()) {
        if (!bannedIt->is_array()) {
            return std::unexpected(core::ErrorRecord("invalid-type",
                                                     "format rules 'banned_cards' must be an array",
                                                     nlohmann::json{{"field", "banned_cards"}}));
        }
        if (bannedIt->size() > kMaxBannedCards) {
            return std::unexpected(core::ErrorRecord(
                "out-of-range",
                "format rules 'banned_cards' exceeds " + std::to_string(kMaxBannedCards) +
                    " entries",
                nlohmann::json{{"field", "banned_cards"}, {"maximum", kMaxBannedCards}}));
        }
        std::set<std::string> seen;
        for (std::size_t index = 0; index < bannedIt->size(); ++index) {
            const auto& item = (*bannedIt)[index];
            if (!item.is_string() || item.get<std::string>().empty()) {
                return std::unexpected(core::ErrorRecord(
                    "invalid-type", "format rules 'banned_cards' entries must be non-empty strings",
                    nlohmann::json{{"field", "banned_cards[" + std::to_string(index) + "]"}}));
            }
            const std::string id = item.get<std::string>();
            if (!seen.insert(id).second) {
                return std::unexpected(core::ErrorRecord(
                    "duplicate-id", "duplicate card '" + id + "' in 'banned_cards'",
                    nlohmann::json{{"field", "banned_cards[" + std::to_string(index) + "]"},
                                   {"card", id}}));
            }
            rules.bannedCards.push_back(id);
        }
        std::sort(rules.bannedCards.begin(), rules.bannedCards.end());
    }
    return rules;
}

nlohmann::json FormatValidation::toJSON() const {
    nlohmann::json out = nlohmann::json::object();
    out["valid"] = valid;
    appendErrors(out["errors"], errors);
    return out;
}

FormatValidation validateDeckForFormat(const core::Project& project, const core::Deck& deck,
                                       const FormatRules& rules) {
    return validateDeckCore(&project, deck, rules);
}

// --- Sideboards --------------------------------------------------------------

nlohmann::json SideboardSwap::toJSON() const {
    return nlohmann::json{{"card_out", cardOut}, {"card_in", cardIn}, {"quantity", quantity}};
}

std::expected<SideboardSwap, core::ErrorRecord>
SideboardSwap::fromJSON(const nlohmann::json& value) {
    if (!value.is_object()) {
        return std::unexpected(core::ErrorRecord("invalid-type", "sideboard swap must be an object",
                                                 nlohmann::json{{"expected", "object"}}));
    }
    const auto readCard = [&](const char* key) -> std::expected<std::string, core::ErrorRecord> {
        const auto it = value.find(key);
        if (it == value.end()) {
            return std::unexpected(
                core::ErrorRecord("missing-required-field",
                                  std::string("sideboard swap requires string '") + key + "'",
                                  nlohmann::json{{"field", key}}));
        }
        if (!it->is_string() || it->get<std::string>().empty()) {
            return std::unexpected(core::ErrorRecord("invalid-type",
                                                     std::string("sideboard swap '") + key +
                                                         "' must be a non-empty string",
                                                     nlohmann::json{{"field", key}}));
        }
        return it->get<std::string>();
    };
    SideboardSwap swap;
    const auto outCard = readCard("card_out");
    if (!outCard.has_value()) return std::unexpected(outCard.error());
    swap.cardOut = *outCard;
    const auto inCard = readCard("card_in");
    if (!inCard.has_value()) return std::unexpected(inCard.error());
    swap.cardIn = *inCard;
    if (swap.cardOut == swap.cardIn) {
        return std::unexpected(
            core::ErrorRecord("invalid-swap", "sideboard swap 'card_out' and 'card_in' must differ",
                              nlohmann::json{{"card", swap.cardOut}}));
    }
    const auto quantityIt = value.find("quantity");
    if (quantityIt != value.end()) {
        if (!quantityIt->is_number_integer() && !quantityIt->is_number_unsigned()) {
            return std::unexpected(core::ErrorRecord("invalid-type",
                                                     "sideboard swap 'quantity' must be an integer",
                                                     nlohmann::json{{"field", "quantity"}}));
        }
        const auto quantity = readUint32(*quantityIt);
        if (!quantity.has_value() || *quantity == 0 ||
            *quantity > static_cast<std::uint32_t>(core::kMaxDeckQuantity)) {
            return std::unexpected(core::ErrorRecord("out-of-range",
                                                     "sideboard swap 'quantity' must be in [1, " +
                                                         std::to_string(core::kMaxDeckQuantity) +
                                                         "]",
                                                     nlohmann::json{{"field", "quantity"}}));
        }
        swap.quantity = *quantity;
    }
    return swap;
}

nlohmann::json SideboardPlan::toJSON() const {
    nlohmann::json swapsJson = nlohmann::json::array();
    for (const auto& swap : swaps)
        swapsJson.push_back(swap.toJSON());
    return nlohmann::json{{"swaps", std::move(swapsJson)}};
}

std::expected<SideboardPlan, core::ErrorRecord>
SideboardPlan::fromJSON(const nlohmann::json& value) {
    if (!value.is_object()) {
        return std::unexpected(core::ErrorRecord("invalid-type", "sideboard plan must be an object",
                                                 nlohmann::json{{"expected", "object"}}));
    }
    const auto swapsIt = value.find("swaps");
    if (swapsIt == value.end()) {
        return std::unexpected(core::ErrorRecord("missing-required-field",
                                                 "sideboard plan requires a 'swaps' array",
                                                 nlohmann::json{{"field", "swaps"}}));
    }
    if (!swapsIt->is_array()) {
        return std::unexpected(core::ErrorRecord("invalid-type",
                                                 "sideboard plan 'swaps' must be an array",
                                                 nlohmann::json{{"field", "swaps"}}));
    }
    if (swapsIt->size() > kMaxSideboardPlanSwaps) {
        return std::unexpected(core::ErrorRecord(
            "out-of-range",
            "sideboard plan 'swaps' exceeds " + std::to_string(kMaxSideboardPlanSwaps) + " entries",
            nlohmann::json{{"field", "swaps"}, {"maximum", kMaxSideboardPlanSwaps}}));
    }
    SideboardPlan plan;
    plan.swaps.reserve(swapsIt->size());
    for (std::size_t index = 0; index < swapsIt->size(); ++index) {
        auto swap = SideboardSwap::fromJSON((*swapsIt)[index]);
        if (!swap.has_value()) {
            auto error = swap.error();
            if (!error.context.is_object()) error.context = nlohmann::json::object();
            error.context["swap"] = index;
            error.context["field"] = "swaps[" + std::to_string(index) + "]";
            return std::unexpected(std::move(error));
        }
        plan.swaps.push_back(std::move(*swap));
    }
    return plan;
}

std::expected<core::Deck, core::ErrorRecord>
applySideboard(const core::Deck& deck, const SideboardPlan& plan, const FormatRules* rules) {
    std::uint64_t totalSwaps = 0;
    for (std::size_t index = 0; index < plan.swaps.size(); ++index) {
        const auto& swap = plan.swaps[index];
        if (swap.cardOut.empty() || swap.cardIn.empty() || swap.quantity == 0) {
            return std::unexpected(core::ErrorRecord(
                "invalid-swap", "sideboard swap requires non-empty cards and quantity >= 1",
                nlohmann::json{{"deck", deck.id}, {"swap", index}}));
        }
        if (swap.cardOut == swap.cardIn) {
            return std::unexpected(core::ErrorRecord(
                "invalid-swap", "sideboard swap 'card_out' and 'card_in' must differ",
                nlohmann::json{{"deck", deck.id}, {"swap", index}, {"card", swap.cardOut}}));
        }
        totalSwaps += swap.quantity;
    }
    if (rules != nullptr && totalSwaps > rules->maxSideboardSwaps) {
        return std::unexpected(core::ErrorRecord(
            "too-many-swaps",
            "sideboard plan swaps " + std::to_string(totalSwaps) + " cards, maximum is " +
                std::to_string(rules->maxSideboardSwaps),
            nlohmann::json{
                {"deck", deck.id}, {"swaps", totalSwaps}, {"maximum", rules->maxSideboardSwaps}}));
    }

    core::Deck result = deck;
    for (const auto& swap : plan.swaps) {
        std::uint32_t available = 0;
        if (!takeEntry(result.cards, swap.cardOut, swap.quantity, available)) {
            return std::unexpected(core::ErrorRecord(
                "insufficient-cards",
                "sideboard swap removes " + std::to_string(swap.quantity) + " copies of '" +
                    swap.cardOut + "' from the main deck, only " + std::to_string(available) +
                    " available",
                nlohmann::json{{"deck", deck.id},
                               {"card", swap.cardOut},
                               {"requested", swap.quantity},
                               {"available", available}}));
        }
        addEntry(result.sideboard, swap.cardOut, swap.quantity);
        if (!takeEntry(result.sideboard, swap.cardIn, swap.quantity, available)) {
            return std::unexpected(
                core::ErrorRecord("insufficient-cards",
                                  "sideboard swap takes " + std::to_string(swap.quantity) +
                                      " copies of '" + swap.cardIn + "' from the sideboard, only " +
                                      std::to_string(available) + " available",
                                  nlohmann::json{{"deck", deck.id},
                                                 {"card", swap.cardIn},
                                                 {"requested", swap.quantity},
                                                 {"available", available}}));
        }
        addEntry(result.cards, swap.cardIn, swap.quantity);
    }

    if (rules != nullptr) {
        const FormatValidation validation = validateDeckCore(nullptr, result, *rules);
        if (!validation.valid) return std::unexpected(validation.errors.front());
    }
    return result;
}

// --- Series ------------------------------------------------------------------

nlohmann::json SeriesGameResult::toJSON() const {
    return nlohmann::json{{"game", game},
                          {"winner", winner},
                          {"winner_seat", winnerSeat},
                          {"reason", reason},
                          {"ticks", ticks},
                          {"seed_hash", core::formatHashHex(seedHash)},
                          {"final_checksum", core::formatHashHex(finalChecksum)}};
}

nlohmann::json SeriesResult::toJSON() const {
    nlohmann::json out = nlohmann::json::object();
    out["valid"] = ok;
    if (!ok) {
        out["errors"] = nlohmann::json::array({error.toJSON()});
        return out;
    }
    out["best_of"] = bestOf;
    out["wins"] = nlohmann::json::array({wins[0], wins[1]});
    out["winner_seat"] = winnerSeat;
    out["winner"] = winner;
    out["games_played"] = games.size();
    nlohmann::json gamesJson = nlohmann::json::array();
    for (const auto& game : games)
        gamesJson.push_back(game.toJSON());
    out["games"] = std::move(gamesJson);
    return out;
}

std::expected<SeriesResult, core::ErrorRecord>
runSeries(const core::Project& project, const DuelConfig& config, const SeriesOptions& options) {
    if (options.bestOf == 0 || options.bestOf > kMaxSeriesBestOf || options.bestOf % 2 == 0) {
        return std::unexpected(
            core::ErrorRecord("invalid-argument",
                              "series 'best_of' must be an odd integer in [1, " +
                                  std::to_string(kMaxSeriesBestOf) + "]",
                              nlohmann::json{{"field", "best_of"}, {"value", options.bestOf}}));
    }
    if (project.matchConfig.players != 2 || config.deckIds.size() != 2) {
        return std::unexpected(core::ErrorRecord(
            "invalid-argument", "a series requires a two-player project and exactly two deck ids",
            nlohmann::json{{"players", project.matchConfig.players},
                           {"deck_ids", config.deckIds.size()}}));
    }
    for (std::size_t seat = 0; seat < 2; ++seat) {
        if (options.sideboards[seat].size() > options.bestOf) {
            return std::unexpected(core::ErrorRecord(
                "invalid-argument",
                "sideboard plans for seat " + std::to_string(seat) +
                    " must not exceed best_of entries",
                nlohmann::json{{"field", "sideboards[" + std::to_string(seat) + "]"},
                               {"value", options.sideboards[seat].size()},
                               {"best_of", options.bestOf}}));
        }
    }

    std::array<core::Deck, 2> baseDecks;
    for (std::size_t seat = 0; seat < 2; ++seat) {
        const core::Deck* deck = findDeckDef(project, config.deckIds[seat]);
        if (deck == nullptr) {
            return std::unexpected(
                core::ErrorRecord("unresolvable-reference",
                                  "duel config references unknown deck id: " + config.deckIds[seat],
                                  nlohmann::json{{"deck_id", config.deckIds[seat]}}));
        }
        baseDecks[seat] = *deck;
        if (options.formatRules.has_value()) {
            const FormatValidation validation =
                validateDeckForFormat(project, *deck, *options.formatRules);
            if (!validation.valid) {
                return std::unexpected(
                    annotate(validation.errors.front(), nlohmann::json{{"seat", seat}}));
            }
        }
    }

    std::array<std::vector<core::Deck>, 2> decksByGame;
    for (std::size_t seat = 0; seat < 2; ++seat) {
        decksByGame[seat].reserve(options.bestOf);
        for (std::uint32_t game = 0; game < options.bestOf; ++game) {
            if (game < options.sideboards[seat].size()) {
                auto swapped =
                    applySideboard(baseDecks[seat], options.sideboards[seat][game],
                                   options.formatRules ? &*options.formatRules : nullptr);
                if (!swapped.has_value()) {
                    return std::unexpected(
                        annotate(swapped.error(), nlohmann::json{{"seat", seat}, {"game", game}}));
                }
                decksByGame[seat].push_back(std::move(*swapped));
            } else {
                decksByGame[seat].push_back(baseDecks[seat]);
            }
        }
    }

    SeriesResult result;
    result.bestOf = options.bestOf;
    const std::uint64_t baseSeed = options.seedHashOverride.value_or(projectSeedOf(project));
    const std::uint32_t needed = options.bestOf / 2 + 1;

    for (std::uint32_t game = 0; game < options.bestOf; ++game) {
        const std::uint64_t seed = seriesGameSeed(baseSeed, game);

        core::Project gameProject = project;
        core::Deck seat0 = decksByGame[0][game];
        core::Deck seat1 = decksByGame[1][game];
        seat0.id = "__series-seat-0";
        seat1.id = "__series-seat-1";
        gameProject.decks = {std::move(seat0), std::move(seat1)};
        DuelConfig gameConfig = config;
        gameConfig.deckIds = {"__series-seat-0", "__series-seat-1"};

        const DuelSummary summary =
            runDuel(gameProject, gameConfig, DuelRunHook{}, seed, options.runOptions);
        if (!summary.ok) {
            return std::unexpected(annotate(summary.error, nlohmann::json{{"game", game}}));
        }

        SeriesGameResult gameResult;
        gameResult.game = game;
        gameResult.reason = summary.reason;
        gameResult.ticks = summary.state.tickCount;
        gameResult.seedHash = seed;
        gameResult.finalChecksum = stateChecksum(summary.state);
        if (summary.state.winner >= 0 && summary.state.winner < 2) {
            gameResult.winnerSeat = summary.state.winner;
            gameResult.winner = config.deckIds[static_cast<std::size_t>(summary.state.winner)];
            ++result.wins[static_cast<std::size_t>(summary.state.winner)];
        } else {
            gameResult.winnerSeat = -1;
            gameResult.winner = "draw";
        }
        result.games.push_back(std::move(gameResult));
        if (result.games.back().winnerSeat >= 0 &&
            result.wins[static_cast<std::size_t>(result.games.back().winnerSeat)] >= needed) {
            break;
        }
    }

    if (result.wins[0] >= needed) {
        result.winnerSeat = 0;
    } else if (result.wins[1] >= needed) {
        result.winnerSeat = 1;
    } else {
        result.winnerSeat = -1;
    }
    result.winner = result.winnerSeat >= 0
                        ? config.deckIds[static_cast<std::size_t>(result.winnerSeat)]
                        : "draw";
    result.ok = true;
    return result;
}

// --- Limited formats ---------------------------------------------------------

std::uint64_t LimitedPool::total() const {
    std::uint64_t sum = 0;
    for (const auto& entry : cards)
        sum += entry.quantity;
    return sum;
}

nlohmann::json LimitedPool::toJSON() const {
    nlohmann::json cardsJson = nlohmann::json::array();
    for (const auto& entry : cards) {
        cardsJson.push_back(nlohmann::json{{"card", entry.cardId}, {"quantity", entry.quantity}});
    }
    return nlohmann::json{{"seat", seat}, {"cards", std::move(cardsJson)}};
}

nlohmann::json SealedResult::toJSON() const {
    nlohmann::json poolsJson = nlohmann::json::array();
    for (const auto& pool : pools)
        poolsJson.push_back(pool.toJSON());
    return nlohmann::json{{"seed_hash", core::formatHashHex(seed)},
                          {"seats", seats},
                          {"packs_per_seat", packsPerSeat},
                          {"cards_per_pack", cardsPerPack},
                          {"pools", std::move(poolsJson)}};
}

std::expected<SealedResult, core::ErrorRecord> generateSealedPools(const core::Project& project,
                                                                   const SealedOptions& options) {
    const auto valid = validateLimitedCommon(project, options.seats, options.packsPerSeat,
                                             options.cardsPerPack, options.cardCopiesPerPack);
    if (!valid.has_value()) return std::unexpected(valid.error());

    SealedResult result;
    result.seed = options.seed.value_or(projectSeedOf(project));
    result.seats = options.seats;
    result.packsPerSeat = options.packsPerSeat;
    result.cardsPerPack = options.cardsPerPack;
    std::vector<std::map<std::string, std::uint32_t>> counts(options.seats);
    for (std::uint32_t seat = 0; seat < options.seats; ++seat) {
        for (std::uint32_t pack = 0; pack < options.packsPerSeat; ++pack) {
            const std::uint32_t packIndex = seat * options.packsPerSeat + pack;
            const auto drawn = drawLimitedPack(project, result.seed, packIndex,
                                               options.cardsPerPack, options.cardCopiesPerPack);
            for (const auto& cardId : drawn)
                ++counts[seat][cardId];
        }
        LimitedPool pool;
        pool.seat = seat;
        pool.cards = entriesFromCounts(counts[seat]);
        result.pools.push_back(std::move(pool));
    }
    return result;
}

nlohmann::json DraftResult::toJSON() const {
    nlohmann::json poolsJson = nlohmann::json::array();
    for (const auto& pool : pools)
        poolsJson.push_back(pool.toJSON());
    return nlohmann::json{{"seed_hash", core::formatHashHex(seed)},
                          {"seats", seats},
                          {"packs_per_seat", packsPerSeat},
                          {"cards_per_pack", cardsPerPack},
                          {"pools", std::move(poolsJson)}};
}

std::expected<DraftResult, core::ErrorRecord> runDraft(const core::Project& project,
                                                       const DraftOptions& options) {
    const auto valid = validateLimitedCommon(project, options.seats, options.packsPerSeat,
                                             options.cardsPerPack, options.cardCopiesPerPack);
    if (!valid.has_value()) return std::unexpected(valid.error());

    DraftResult result;
    result.seed = options.seed.value_or(projectSeedOf(project));
    result.seats = options.seats;
    result.packsPerSeat = options.packsPerSeat;
    result.cardsPerPack = options.cardsPerPack;
    std::vector<std::map<std::string, std::uint32_t>> counts(options.seats);

    for (std::uint32_t round = 0; round < options.packsPerSeat; ++round) {
        std::vector<std::vector<std::string>> packs(options.seats);
        for (std::uint32_t seat = 0; seat < options.seats; ++seat) {
            const std::uint32_t packIndex = round * options.seats + seat;
            packs[seat] = drawLimitedPack(project, result.seed, packIndex, options.cardsPerPack,
                                          options.cardCopiesPerPack);
        }
        for (std::uint32_t pick = 0; pick < options.cardsPerPack; ++pick) {
            for (std::uint32_t seat = 0; seat < options.seats; ++seat) {
                auto& pack = packs[seat];
                const std::size_t chosen = choosePackPick(project, pack);
                ++counts[seat][pack[chosen]];
                pack.erase(pack.begin() + static_cast<std::ptrdiff_t>(chosen));
            }
            std::vector<std::vector<std::string>> next(options.seats);
            for (std::uint32_t seat = 0; seat < options.seats; ++seat) {
                next[(seat + 1) % options.seats] = std::move(packs[seat]);
            }
            packs = std::move(next);
        }
    }

    for (std::uint32_t seat = 0; seat < options.seats; ++seat) {
        LimitedPool pool;
        pool.seat = seat;
        pool.cards = entriesFromCounts(counts[seat]);
        result.pools.push_back(std::move(pool));
    }
    return result;
}

std::expected<core::Deck, core::ErrorRecord>
buildLimitedDeck(const core::Project& project, const LimitedPool& pool, const std::string& deckId,
                 std::uint32_t mainDeckSize, const FormatRules* rules) {
    if (!core::isSafeFileId(deckId)) {
        return std::unexpected(core::ErrorRecord(
            "invalid-id",
            "limited deck id must be a safe id (lowercase letters, digits, '-', '_', '.'; max "
            "64 chars)",
            nlohmann::json{{"id", deckId}}));
    }
    std::map<std::string, std::uint32_t> counts;
    std::uint64_t total = 0;
    for (std::size_t index = 0; index < pool.cards.size(); ++index) {
        const auto& entry = pool.cards[index];
        const std::string field = "pool.cards[" + std::to_string(index) + "]";
        if (entry.cardId.empty()) {
            return std::unexpected(core::ErrorRecord(
                "invalid-type", "limited pool entries require a non-empty card id",
                nlohmann::json{{"field", field + ".card"}}));
        }
        if (entry.quantity == 0) {
            return std::unexpected(
                core::ErrorRecord("out-of-range", "limited pool entry quantity must be >= 1",
                                  nlohmann::json{{"field", field + ".quantity"}, {"value", 0}}));
        }
        if (findCardDef(project, entry.cardId) == nullptr) {
            return std::unexpected(core::ErrorRecord(
                "unknown-card", "limited pool references unknown card id: " + entry.cardId,
                nlohmann::json{{"field", field + ".card"}, {"card", entry.cardId}}));
        }
        if (counts.count(entry.cardId) != 0) {
            return std::unexpected(core::ErrorRecord(
                "duplicate-id", "duplicate card entry in limited pool: " + entry.cardId,
                nlohmann::json{{"field", field + ".card"}, {"card", entry.cardId}}));
        }
        counts[entry.cardId] = entry.quantity;
        total += entry.quantity;
    }
    if (total == 0) {
        return std::unexpected(core::ErrorRecord("insufficient-pool",
                                                 "cannot build a deck from an empty limited pool",
                                                 nlohmann::json{{"deck", deckId}}));
    }
    if (total > core::kMaxDeckSize) {
        return std::unexpected(core::ErrorRecord(
            "out-of-range",
            "limited pool exceeds the maximum deck size of " + std::to_string(core::kMaxDeckSize) +
                " cards",
            nlohmann::json{{"available", total}, {"maximum", core::kMaxDeckSize}}));
    }

    std::uint64_t desired = 0;
    if (mainDeckSize == 0) {
        const std::uint64_t cap =
            rules != nullptr ? rules->maxMainDeck : static_cast<std::uint64_t>(core::kMaxDeckSize);
        desired = std::min(total, cap);
        if (desired == 0) {
            return std::unexpected(core::ErrorRecord(
                "insufficient-pool", "no main deck cards can be built from the limited pool",
                nlohmann::json{{"deck", deckId}, {"available", total}}));
        }
    } else {
        desired = mainDeckSize;
        if (desired > core::kMaxDeckSize) {
            return std::unexpected(core::ErrorRecord(
                "out-of-range", "'main_deck_size' must be <= " + std::to_string(core::kMaxDeckSize),
                nlohmann::json{{"field", "main_deck_size"},
                               {"value", mainDeckSize},
                               {"maximum", core::kMaxDeckSize}}));
        }
        if (desired > total) {
            return std::unexpected(core::ErrorRecord(
                "insufficient-pool",
                "limited pool has " + std::to_string(total) + " cards, cannot build " +
                    std::to_string(desired) + " main-deck cards",
                nlohmann::json{{"deck", deckId}, {"available", total}, {"requested", desired}}));
        }
    }

    std::vector<std::pair<std::string, std::int64_t>> candidates;
    candidates.reserve(counts.size());
    for (const auto& [cardId, quantity] : counts) {
        (void)quantity;
        candidates.emplace_back(cardId, cardPickValue(project, cardId));
    }
    std::sort(candidates.begin(), candidates.end(), [](const auto& left, const auto& right) {
        if (left.second != right.second) return left.second > right.second;
        return left.first < right.first;
    });

    core::Deck deck;
    deck.id = deckId;
    std::uint64_t remaining = desired;
    for (const auto& [cardId, value] : candidates) {
        (void)value;
        if (remaining == 0) break;
        const std::uint64_t take = std::min<std::uint64_t>(counts.at(cardId), remaining);
        if (take == 0) continue;
        deck.cards.emplace_back(cardId, static_cast<std::uint32_t>(take));
        remaining -= take;
    }
    if (remaining != 0) {
        return std::unexpected(core::ErrorRecord(
            "insufficient-pool", "limited pool could not fill the requested main deck size",
            nlohmann::json{{"deck", deckId}, {"available", total}, {"remaining", remaining}}));
    }
    std::sort(deck.cards.begin(), deck.cards.end(),
              [](const core::Deck::Entry& left, const core::Deck::Entry& right) {
                  return left.cardId < right.cardId;
              });
    if (rules != nullptr) {
        const FormatValidation validation = validateDeckForFormat(project, deck, *rules);
        if (!validation.valid) return std::unexpected(validation.errors.front());
    }
    return deck;
}

// --- Tournaments -------------------------------------------------------------

nlohmann::json TournamentMatch::toJSON() const {
    return nlohmann::json{
        {"index", index}, {"deck_a", deckA}, {"deck_b", deckB}, {"series", series.toJSON()}};
}

nlohmann::json TournamentStanding::toJSON() const {
    return nlohmann::json{{"deck", deckId},
                          {"match_wins", matchWins},
                          {"match_losses", matchLosses},
                          {"match_draws", matchDraws},
                          {"game_wins", gameWins},
                          {"game_losses", gameLosses},
                          {"game_draws", gameDraws},
                          {"game_differential", static_cast<std::int64_t>(gameWins) -
                                                    static_cast<std::int64_t>(gameLosses)}};
}

nlohmann::json TournamentResult::toJSON() const {
    nlohmann::json out = nlohmann::json::object();
    out["valid"] = ok;
    if (!ok) {
        out["errors"] = nlohmann::json::array({error.toJSON()});
        return out;
    }
    out["best_of"] = bestOf;
    nlohmann::json matchesJson = nlohmann::json::array();
    for (const auto& match : matches)
        matchesJson.push_back(match.toJSON());
    out["matches"] = std::move(matchesJson);
    nlohmann::json standingsJson = nlohmann::json::array();
    for (const auto& standing : standings)
        standingsJson.push_back(standing.toJSON());
    out["standings"] = std::move(standingsJson);
    out["champion"] = champion;
    return out;
}

std::expected<TournamentResult, core::ErrorRecord> runTournament(const core::Project& project,
                                                                 const DuelConfig& config,
                                                                 const TournamentOptions& options) {
    if (options.bestOf == 0 || options.bestOf > kMaxSeriesBestOf || options.bestOf % 2 == 0) {
        return std::unexpected(
            core::ErrorRecord("invalid-argument",
                              "tournament 'best_of' must be an odd integer in [1, " +
                                  std::to_string(kMaxSeriesBestOf) + "]",
                              nlohmann::json{{"field", "best_of"}, {"value", options.bestOf}}));
    }
    if (project.matchConfig.players != 2 || config.deckIds.size() != 2) {
        return std::unexpected(core::ErrorRecord(
            "invalid-argument",
            "a tournament requires a two-player project and a two-player duel config",
            nlohmann::json{{"players", project.matchConfig.players},
                           {"deck_ids", config.deckIds.size()}}));
    }

    std::vector<std::string> deckIds = options.deckIds;
    if (deckIds.empty()) {
        for (const auto& deck : project.decks)
            deckIds.push_back(deck.id);
        std::sort(deckIds.begin(), deckIds.end());
    }
    if (deckIds.size() < 2 || deckIds.size() > kMaxTournamentDecks) {
        return std::unexpected(core::ErrorRecord("invalid-argument",
                                                 "tournament requires between 2 and " +
                                                     std::to_string(kMaxTournamentDecks) +
                                                     " distinct decks",
                                                 nlohmann::json{{"field", "deck_ids"},
                                                                {"value", deckIds.size()},
                                                                {"minimum", 2},
                                                                {"maximum", kMaxTournamentDecks}}));
    }
    std::set<std::string> seen;
    for (const auto& deckId : deckIds) {
        if (!seen.insert(deckId).second) {
            return std::unexpected(
                core::ErrorRecord("duplicate-id", "duplicate deck id in tournament: " + deckId,
                                  nlohmann::json{{"field", "deck_ids"}, {"deck", deckId}}));
        }
        const core::Deck* deck = findDeckDef(project, deckId);
        if (deck == nullptr) {
            return std::unexpected(core::ErrorRecord(
                "unknown-deck", "tournament deck '" + deckId + "' does not exist in the project",
                nlohmann::json{{"deck", deckId}}));
        }
        if (options.formatRules.has_value()) {
            const FormatValidation validation =
                validateDeckForFormat(project, *deck, *options.formatRules);
            if (!validation.valid) return std::unexpected(validation.errors.front());
        }
    }

    TournamentResult result;
    result.bestOf = options.bestOf;
    std::map<std::string, TournamentStanding> standings;
    for (const auto& deckId : deckIds) {
        TournamentStanding standing;
        standing.deckId = deckId;
        standings[deckId] = std::move(standing);
    }

    const std::uint64_t baseSeed = options.seedHashOverride.value_or(projectSeedOf(project));
    std::uint32_t pairIndex = 0;
    for (std::size_t i = 0; i < deckIds.size(); ++i) {
        for (std::size_t j = 0; j < deckIds.size(); ++j) {
            if (i == j) continue;
            const std::string& deckA = deckIds[i];
            const std::string& deckB = deckIds[j];
            DuelConfig pairConfig = config;
            pairConfig.deckIds = {deckA, deckB};
            SeriesOptions seriesOptions;
            seriesOptions.bestOf = options.bestOf;
            seriesOptions.runOptions = options.runOptions;
            seriesOptions.seedHashOverride = mixSeed("tournament-pair|" + std::to_string(baseSeed) +
                                                     "|" + std::to_string(pairIndex));
            auto series = runSeries(project, pairConfig, seriesOptions);
            if (!series.has_value()) {
                return std::unexpected(annotate(
                    series.error(),
                    nlohmann::json{{"pair", pairIndex}, {"deck_a", deckA}, {"deck_b", deckB}}));
            }
            TournamentMatch match;
            match.index = pairIndex;
            match.deckA = deckA;
            match.deckB = deckB;
            match.series = std::move(*series);

            auto& standingA = standings[deckA];
            auto& standingB = standings[deckB];
            if (match.series.winnerSeat == 0) {
                ++standingA.matchWins;
                ++standingB.matchLosses;
            } else if (match.series.winnerSeat == 1) {
                ++standingB.matchWins;
                ++standingA.matchLosses;
            } else {
                ++standingA.matchDraws;
                ++standingB.matchDraws;
            }
            for (const auto& game : match.series.games) {
                if (game.winnerSeat == 0) {
                    ++standingA.gameWins;
                    ++standingB.gameLosses;
                } else if (game.winnerSeat == 1) {
                    ++standingB.gameWins;
                    ++standingA.gameLosses;
                } else {
                    ++standingA.gameDraws;
                    ++standingB.gameDraws;
                }
            }
            result.matches.push_back(std::move(match));
            ++pairIndex;
        }
    }

    result.standings.reserve(standings.size());
    for (auto& [deckId, standing] : standings) {
        (void)deckId;
        result.standings.push_back(standing);
    }
    const auto differential = [](const TournamentStanding& standing) {
        return static_cast<std::int64_t>(standing.gameWins) -
               static_cast<std::int64_t>(standing.gameLosses);
    };
    std::sort(result.standings.begin(), result.standings.end(),
              [&](const TournamentStanding& left, const TournamentStanding& right) {
                  if (left.matchWins != right.matchWins) {
                      return left.matchWins > right.matchWins;
                  }
                  if (differential(left) != differential(right)) {
                      return differential(left) > differential(right);
                  }
                  if (left.gameWins != right.gameWins) return left.gameWins > right.gameWins;
                  return left.deckId < right.deckId;
              });
    result.champion = result.standings.front().deckId;
    result.ok = true;
    return result;
}

}  // namespace voyabon::duel

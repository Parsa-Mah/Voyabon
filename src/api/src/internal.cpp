// voyabon-api - internal helper implementation.
#include "internal.hpp"

#include <algorithm>
#include <fstream>
#include <set>
#include <system_error>

#include "voyabon/effects.hpp"
#include "voyabon/hash.hpp"

namespace voyabon::api::detail {
namespace {

namespace fs = std::filesystem;

bool projectHasCard(const core::Project& project, const std::string& cardId) {
    return findCard(project, cardId) != nullptr;
}

}  // namespace

Result<duel::ProjectSession> requireSession(const fs::path& projectPath) {
    auto session = duel::loadProjectSession(projectPath);
    if (!session.valid) {
        return std::unexpected(ApiError::fromSession(session));
    }
    return session;
}

Result<duel::ProjectSession> requireDuelSession(const fs::path& projectPath,
                                                const std::string& operation) {
    auto loaded = requireSession(projectPath);
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    if (!loaded->config.has_value()) {
        return std::unexpected(
            ApiError::make("missing-duel-config", "project has no duel.json: " + operation +
                                                      " requires a duel-enabled project"));
    }
    return loaded;
}

Result<duel::ProjectSession> requireProjectValid(const fs::path& projectPath,
                                                 const std::string& whatHappened) {
    auto session = duel::loadProjectSession(projectPath);
    if (!session.valid) {
        auto error = ApiError::fromSession(session);
        for (auto& record : error.errors) {
            record.message = whatHappened + ": " + record.message;
        }
        return std::unexpected(std::move(error));
    }
    return session;
}

const core::CardDefinition* findCard(const core::Project& project, const std::string& id) {
    for (const auto& card : project.cards) {
        if (card.id == id) return &card;
    }
    return nullptr;
}

const core::Deck* findDeck(const core::Project& project, const std::string& id) {
    for (const auto& deck : project.decks) {
        if (deck.id == id) return &deck;
    }
    return nullptr;
}

Result<fs::path> findDeckFile(const fs::path& projectPath, const std::string& deckId) {
    const fs::path decksDir = projectPath / "decks";
    std::error_code error;
    if (!fs::is_directory(decksDir, error) || error) {
        return std::unexpected(ApiError::make("missing-directory",
                                              "decks/ directory does not exist",
                                              nlohmann::json{{"file", decksDir.string()}}));
    }

    std::vector<fs::path> matches;
    for (fs::directory_iterator it(decksDir, error), end; !error && it != end;
         it.increment(error)) {
        std::error_code entryError;
        if (!it->is_regular_file(entryError) || entryError) continue;
        if (it->path().extension() != ".json") continue;

        std::ifstream in(it->path(), std::ios::binary);
        if (!in.is_open()) continue;
        nlohmann::json json;
        try {
            in >> json;
        } catch (const std::exception&) {
            continue;  // the loader reports malformed deck files
        }
        const auto idIt = json.find("id");
        if (idIt != json.end() && idIt->is_string() && idIt->get<std::string>() == deckId) {
            matches.push_back(it->path());
        }
    }

    if (matches.empty()) {
        return std::unexpected(
            ApiError::make("deck-file-missing", "no deck file has id: " + deckId,
                           nlohmann::json{{"id", deckId}, {"file", decksDir.string()}}));
    }
    if (matches.size() > 1) {
        return std::unexpected(
            ApiError::make("duplicate-id", "multiple deck files have id: " + deckId,
                           nlohmann::json{{"id", deckId}, {"file", decksDir.string()}}));
    }
    return matches.front();
}

Result<fs::path> findCardFile(const fs::path& projectPath, const std::string& cardId) {
    if (!isSafeFileId(cardId)) return std::unexpected(invalidCardId(cardId));
    const fs::path cardsDir = projectPath / "cards";
    std::error_code error;
    if (!fs::is_directory(cardsDir, error) || error) {
        return std::unexpected(ApiError::make("missing-directory",
                                              "cards/ directory does not exist",
                                              nlohmann::json{{"file", cardsDir.string()}}));
    }

    std::vector<fs::path> matches;
    for (fs::directory_iterator it(cardsDir, error), end; !error && it != end;
         it.increment(error)) {
        std::error_code entryError;
        if (!it->is_regular_file(entryError) || entryError) continue;
        if (it->path().extension() != ".json") continue;

        std::ifstream in(it->path(), std::ios::binary);
        if (!in.is_open()) continue;
        nlohmann::json json;
        try {
            in >> json;
        } catch (const std::exception&) {
            continue;  // the loader reports malformed card files
        }
        const auto idIt = json.find("id");
        if (idIt != json.end() && idIt->is_string() && idIt->get<std::string>() == cardId) {
            matches.push_back(it->path());
        }
    }

    if (matches.empty()) {
        return std::unexpected(
            ApiError::make("card-file-missing", "no card file has id: " + cardId,
                           nlohmann::json{{"id", cardId}, {"file", cardsDir.string()}}));
    }
    if (matches.size() > 1) {
        return std::unexpected(
            ApiError::make("duplicate-id", "multiple card files have id: " + cardId,
                           nlohmann::json{{"id", cardId}, {"file", cardsDir.string()}}));
    }
    return matches.front();
}

Result<void> validateCard(const core::CardDefinition& card, const duel::DuelConfig* config) {
    if (!isSafeFileId(card.id)) return std::unexpected(invalidCardId(card.id));

    auto roundTrip = core::CardDefinition::fromJSON(card.toJSON());
    if (!roundTrip.has_value()) {
        return std::unexpected(ApiError(roundTrip.error()));
    }
    if (card.effects.size() > 64) {
        return std::unexpected(
            ApiError::make("too-many-effects", "a card may have at most 64 effects",
                           nlohmann::json{{"field", "effects"}, {"maximum", 64}}));
    }
    if (config != nullptr) {
        auto effects = duel::parseCardEffects(card);
        if (!effects.has_value()) {
            return std::unexpected(ApiError(effects.error()));
        }
    }
    return {};
}

Result<void> validateDeck(const core::Deck& deck, const core::Project& project) {
    if (deck.id.empty()) {
        return std::unexpected(ApiError::make("missing-required-field", "deck id must not be empty",
                                              nlohmann::json{{"field", "id"}}));
    }
    if (deck.cards.empty()) {
        return std::unexpected(ApiError::make("missing-required-field",
                                              "deck requires at least one card entry",
                                              nlohmann::json{{"field", "cards"}}));
    }

    std::vector<core::ErrorRecord> errors;
    std::set<std::string> seen;
    std::uint64_t totalCards = 0;
    for (const auto& entry : deck.cards) {
        if (!projectHasCard(project, entry.cardId)) {
            errors.emplace_back("unresolvable-reference",
                                "deck references unknown card id: " + entry.cardId,
                                nlohmann::json{{"field", "cards"}, {"card", entry.cardId}});
        }
        if (entry.quantity < 1 || entry.quantity > core::kMaxDeckQuantity) {
            errors.emplace_back("out-of-range",
                                "deck quantity must be in [1, " +
                                    std::to_string(core::kMaxDeckQuantity) + "] for card " +
                                    entry.cardId,
                                nlohmann::json{{"field", "cards"}, {"card", entry.cardId}});
        }
        if (!seen.insert(entry.cardId).second) {
            errors.emplace_back("duplicate-id", "duplicate card entry in deck: " + entry.cardId,
                                nlohmann::json{{"field", "cards"}, {"card", entry.cardId}});
        }
        totalCards += entry.quantity;
        if (totalCards > core::kMaxDeckSize) {
            errors.emplace_back("out-of-range",
                                "deck exceeds the maximum size of " +
                                    std::to_string(core::kMaxDeckSize) + " cards",
                                nlohmann::json{{"field", "cards"}});
            break;
        }
    }

    if (!errors.empty()) return std::unexpected(ApiError(std::move(errors)));
    return {};
}

Result<void> writeFileAtomic(const fs::path& path, const std::string& text) {
    const fs::path temp = path.string() + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            return std::unexpected(ApiError::make("write-error", "cannot open temp file",
                                                  nlohmann::json{{"file", temp.string()}}));
        }
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out.good()) {
            out.close();
            std::error_code ignored;
            fs::remove(temp, ignored);
            return std::unexpected(ApiError::make("write-error", "cannot write temp file",
                                                  nlohmann::json{{"file", temp.string()}}));
        }
    }

    std::error_code error;
    fs::rename(temp, path, error);
    if (error) {
        std::error_code ignored;
        fs::remove(temp, ignored);
        return std::unexpected(ApiError::make("write-error",
                                              "cannot replace file: " + error.message(),
                                              nlohmann::json{{"file", path.string()}}));
    }
    return {};
}

ApiError versionMismatch(const std::string& expected, const std::string& actual) {
    return ApiError::make("version-mismatch",
                          "object changed since it was read (expected etag " + expected +
                              ", actual " + actual + ")",
                          nlohmann::json{{"expected", expected}, {"actual", actual}});
}

bool isSafeFileId(const std::string& id) {
    return core::isSafeFileId(id);
}

ApiError invalidCardId(const std::string& id) {
    return ApiError::make(
        "invalid-card-id",
        "'id' must be a safe filename (lowercase letters, digits, '-', '_', '.'; max 64 "
        "chars): " +
            id,
        nlohmann::json{{"field", "id"}});
}

}  // namespace voyabon::api::detail

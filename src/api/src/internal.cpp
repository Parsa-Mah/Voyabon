// voyabon-api - internal helper implementation.
#include "internal.hpp"

#include <algorithm>
#include <set>
#include <system_error>

#include "voyabon/effects.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/platform.hpp"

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

Result<std::vector<fs::path>> loadProjectJsonById(
    const fs::path& projectPath, const fs::path& directory, const fs::path& relativeDirectory,
    const std::string& field, const std::string& wantedId, const std::string& codePrefix,
    const std::string& missingCode) {
    std::error_code error;
    const fs::file_status directoryStatus = fs::symlink_status(directory, error);
    if (error || directoryStatus.type() == fs::file_type::not_found) {
        return std::unexpected(ApiError::make(
            "missing-directory", relativeDirectory.string() + "/ directory does not exist",
            nlohmann::json{{"file", directory.string()}}));
    }
    if (fs::is_symlink(directoryStatus)) {
        return std::unexpected(ApiError::make(
            "symlink-not-allowed",
            relativeDirectory.string() + "/ directory must not be a symlink",
            nlohmann::json{{"file", directory.string()}}));
    }
    if (!fs::is_directory(directoryStatus)) {
        return std::unexpected(ApiError::make(
            "missing-directory", relativeDirectory.string() + "/ directory does not exist",
            nlohmann::json{{"file", directory.string()}}));
    }

    std::vector<fs::path> matches;
    for (fs::directory_iterator it(directory, error), end; !error && it != end;
         it.increment(error)) {
        std::error_code entryError;
        const fs::file_status entryStatus = fs::symlink_status(it->path(), entryError);
        if (entryError || !fs::is_regular_file(entryStatus)) continue;
        if (it->path().extension() != ".json") continue;

        const fs::path relative = relativeDirectory / it->path().filename();
        auto text = readProjectFileText(projectPath, relative, kMaxProjectTextBytes, codePrefix);
        if (!text.has_value()) continue;  // the loader reports unreadable card/deck files
        nlohmann::json json;
        try {
            json = nlohmann::json::parse(*text);
        } catch (const std::exception&) {
            continue;  // the loader reports malformed card/deck files
        }
        const auto idIt = json.find(field);
        if (idIt != json.end() && idIt->is_string() && idIt->get<std::string>() == wantedId) {
            matches.push_back(it->path());
        }
    }

    if (matches.empty()) {
        return std::unexpected(ApiError::make(
            missingCode, "no " + relativeDirectory.string() + " file has id: " + wantedId,
            nlohmann::json{{"id", wantedId}, {"file", directory.string()}}));
    }
    if (matches.size() > 1) {
        return std::unexpected(ApiError::make(
            "duplicate-id",
            "multiple " + relativeDirectory.string() + " files have id: " + wantedId,
            nlohmann::json{{"id", wantedId}, {"file", directory.string()}}));
    }
    return matches;
}

Result<fs::path> findDeckFile(const fs::path& projectPath, const std::string& deckId) {
    auto matches = loadProjectJsonById(projectPath, projectPath / "decks", "decks", "id", deckId,
                                       "deck", "deck-file-missing");
    if (!matches.has_value()) return std::unexpected(matches.error());
    return matches->front();
}

Result<fs::path> findCardFile(const fs::path& projectPath, const std::string& cardId) {
    if (!isSafeFileId(cardId)) return std::unexpected(invalidCardId(cardId));
    auto matches = loadProjectJsonById(projectPath, projectPath / "cards", "cards", "id", cardId,
                                       "card", "card-file-missing");
    if (!matches.has_value()) return std::unexpected(matches.error());
    return matches->front();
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
    const auto validateEntries = [&](const std::vector<core::Deck::Entry>& entries,
                                     const char* field) {
        std::set<std::string> seen;
        std::uint64_t totalCards = 0;
        for (const auto& entry : entries) {
            if (!projectHasCard(project, entry.cardId)) {
                errors.emplace_back("unresolvable-reference",
                                    "deck references unknown card id: " + entry.cardId,
                                    nlohmann::json{{"field", field}, {"card", entry.cardId}});
            }
            if (entry.quantity < 1 || entry.quantity > core::kMaxDeckQuantity) {
                errors.emplace_back("out-of-range",
                                    "deck quantity must be in [1, " +
                                        std::to_string(core::kMaxDeckQuantity) + "] for card " +
                                        entry.cardId,
                                    nlohmann::json{{"field", field}, {"card", entry.cardId}});
            }
            if (!seen.insert(entry.cardId).second) {
                errors.emplace_back("duplicate-id",
                                    "duplicate card entry in deck: " + entry.cardId,
                                    nlohmann::json{{"field", field}, {"card", entry.cardId}});
            }
            totalCards += entry.quantity;
            if (totalCards > core::kMaxDeckSize) {
                errors.emplace_back("out-of-range",
                                    std::string("deck ") + field +
                                        " exceeds the maximum size of " +
                                        std::to_string(core::kMaxDeckSize) + " cards",
                                    nlohmann::json{{"field", field}});
                break;
            }
        }
    };
    validateEntries(deck.cards, "cards");
    validateEntries(deck.sideboard, "sideboard");

    if (!errors.empty()) return std::unexpected(ApiError(std::move(errors)));
    return {};
}

Result<void> writeFileAtomicBytes(const fs::path& path, std::span<const std::uint8_t> bytes,
                                  std::uint64_t maxBytes) {
    auto written = platform::writeFileAtomicBounded(path, bytes, maxBytes, true);
    if (!written.has_value()) {
        const auto& error = written.error();
        if (error.code == "too-large") {
            return std::unexpected(ApiError::make(
                "file-too-large",
                "content exceeds the maximum write size of " + std::to_string(maxBytes) + " bytes",
                nlohmann::json{{"file", path.string()},
                               {"bytes", error.size},
                               {"maximum", error.limit == 0 ? maxBytes : error.limit}}));
        }
        return std::unexpected(ApiError::make(
            "write-error", "cannot write file: " + error.message,
            nlohmann::json{{"file", path.string()}, {"error", error.message}}));
    }
    return {};
}

Result<void> writeFileAtomic(const fs::path& path, std::string_view text,
                             std::uint64_t maxBytes) {
    const auto bytes = std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
    return writeFileAtomicBytes(path, bytes, maxBytes);
}

Result<std::string> readProjectFileText(const fs::path& projectPath,
                                        const fs::path& relativePath, std::uint64_t maxBytes,
                                        const std::string& codePrefix) {
    auto bytes = platform::readFileContained(projectPath, relativePath, maxBytes);
    const fs::path fullPath = projectPath / relativePath;
    if (!bytes.has_value()) {
        const auto& error = bytes.error();
        if (error.code == "too-large") {
            return std::unexpected(ApiError::make(
                codePrefix + "-too-large",
                "file exceeds the maximum size of " + std::to_string(maxBytes) + " bytes",
                nlohmann::json{{"file", fullPath.string()},
                               {"bytes", error.size},
                               {"maximum", error.limit == 0 ? maxBytes : error.limit}}));
        }
        if (error.code == "symlink" || error.code == "path-outside-root") {
            return std::unexpected(ApiError::make(
                "path-denied",
                "project files must not follow symlinks or escape the project: " +
                    relativePath.generic_string(),
                nlohmann::json{{"file", fullPath.string()}, {"error", error.message}}));
        }
        if (error.code == "not-found") {
            return std::unexpected(ApiError::make(
                codePrefix + "-not-found", "file does not exist: " + fullPath.string(),
                nlohmann::json{{"file", fullPath.string()}}));
        }
        return std::unexpected(ApiError::make(
            codePrefix + "-read-error", "cannot read file: " + fullPath.string(),
            nlohmann::json{{"file", fullPath.string()}, {"error", error.message}}));
    }
    return std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size());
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

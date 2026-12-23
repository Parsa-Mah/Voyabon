// voyabon-core - JSON project loader with schema validation implementation.
#include "voyabon/loader.hpp"

#include <algorithm>
#include <cstdlib>
#include <set>

#include <nlohmann/json.hpp>

#include "voyabon/platform.hpp"

namespace voyabon::core {

namespace {

namespace fs = std::filesystem;

constexpr std::uint64_t kMaxProjectFileBytes = 4ull << 20;

void addError(ProjectLoadResult& result, const std::string& code, const std::string& message,
              const fs::path& file, const std::string& field = "") {
    nlohmann::json context{{"file", file.string()}};
    if (!field.empty()) context["field"] = field;
    result.errors.emplace_back(ErrorRecord(code, message, std::move(context)));
}

bool directoryIsPresent(const fs::path& root, const fs::path& relative, ProjectLoadResult& result) {
    const fs::path directory = root / relative;
    const std::string label = relative.generic_string() + "/ directory does not exist";
    std::error_code error;
    const fs::file_status status = fs::symlink_status(directory, error);
    if (error || status.type() == fs::file_type::not_found) {
        addError(result, "missing-directory", label, directory);
        return false;
    }
    if (fs::is_symlink(status)) {
        addError(result, "symlink-not-allowed",
                 "project directories must not be symlinks: " + relative.generic_string(),
                 directory);
        return false;
    }
    if (!fs::is_directory(status)) {
        addError(result, "missing-directory", label, directory);
        return false;
    }
    return true;
}

std::optional<nlohmann::json> readJsonFile(const fs::path& root, const fs::path& relative,
                                           const fs::path& file, ProjectLoadResult& result) {
    auto bytes = platform::readFileContained(root, relative, kMaxProjectFileBytes);
    if (!bytes.has_value()) {
        const auto& error = bytes.error();
        if (error.code == "too-large") {
            result.errors.emplace_back(ErrorRecord(
                "file-too-large",
                "project file exceeds the maximum size of " +
                    std::to_string(kMaxProjectFileBytes) + " bytes",
                nlohmann::json{{"file", file.string()},
                               {"bytes", error.size},
                               {"maximum", error.limit == 0 ? kMaxProjectFileBytes
                                                             : error.limit}}));
        } else if (error.code == "symlink" || error.code == "path-outside-root") {
            addError(result, "symlink-not-allowed",
                     "project files do not follow symlinks or escape the project", file);
        } else {
            addError(result, "read-error", "cannot open file", file);
        }
        return std::nullopt;
    }
    const std::string content(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    try {
        return nlohmann::json::parse(content);
    } catch (const std::exception& e) {
        addError(result, "invalid-json", std::string("invalid JSON: ") + e.what(), file);
        return std::nullopt;
    }
}

// --- cards/ validator -------------------------------------------------------

std::vector<CardDefinition> validateCards(const std::filesystem::path& root,
                                          ProjectLoadResult& result) {
    std::vector<CardDefinition> cards;
    std::set<std::string> seenIds;
    const fs::path cardsDir = root / "cards";

    if (!directoryIsPresent(root, "cards", result)) return cards;

    for (const auto& entry : std::filesystem::directory_iterator(cardsDir)) {
        std::error_code statusError;
        const fs::file_status status = fs::symlink_status(entry.path(), statusError);
        if (statusError || !fs::is_regular_file(status)) {
            if (!statusError && fs::is_symlink(status) &&
                entry.path().extension() == ".json") {
                addError(result, "symlink-not-allowed",
                         "project files do not follow symlinks", entry.path());
            }
            continue;
        }
        if (entry.path().extension() != ".json") continue;
        auto file = entry.path();
        auto json = readJsonFile(root, fs::path("cards") / file.filename(), file, result);
        if (!json.has_value()) continue;  // file already reported

        auto definition = CardDefinition::fromJSON(*json);
        if (!definition.has_value()) {
            addError(result, definition.error().code, definition.error().message, file,
                     definition.error().context.value("field", std::string()));
            continue;
        }
        if (!isSafeFileId(definition->id)) {
            addError(result, "invalid-card-id",
                     "'id' must be a safe filename (lowercase letters, digits, '-', '_', '.'; "
                     "max 64 chars): " +
                         definition->id,
                     file, "id");
            continue;
        }
        // The filename must be safe, but its stem need not equal the JSON id:
        // renamed files remain valid and the API scans the actual path by id.
        if (!isSafeFileId(file.stem().string())) {
            addError(result, "invalid-card-filename",
                     "card filename must be a safe filename (lowercase letters, digits, '-', "
                     "'_', '.'; max 64 chars): " +
                         file.filename().string(),
                     file);
            continue;
        }
        if (seenIds.count(definition->id) > 0) {
            addError(result, "duplicate-id", "duplicate card id: " + definition->id, file, "id");
            continue;
        }
        seenIds.insert(definition->id);
        cards.push_back(*definition);
    }

    if (cards.empty() && seenIds.empty() && result.errors.empty()) {
        addError(result, "missing-required-field", "no card definitions found in cards/", cardsDir);
    }
    return cards;
}

// --- match_config.json validator ---------------------------------------------

std::optional<MatchConfig> validateMatchConfig(const std::filesystem::path& root,
                                               ProjectLoadResult& result) {
    const fs::path file = root / "match_config.json";
    std::error_code statusError;
    const fs::file_status status = fs::symlink_status(file, statusError);
    if (statusError || status.type() == fs::file_type::not_found) {
        addError(result, "missing-directory", "match_config.json does not exist", file);
        return std::nullopt;
    }
    auto json = readJsonFile(root, "match_config.json", file, result);
    if (!json.has_value()) return std::nullopt;

    if (!json->is_object()) {
        addError(result, "invalid-type", "match_config must be an object", file);
        return std::nullopt;
    }

    auto playersIt = json->find("players");
    if (playersIt == json->end() || !playersIt->is_number_integer() ||
        playersIt->get<std::int64_t>() < 1 ||
        static_cast<std::uint64_t>(playersIt->get<std::int64_t>()) > kMaxPlayers) {
        addError(result, "missing-required-field",
                 "match_config requires integer 'players' in [1, " + std::to_string(kMaxPlayers) +
                     "]",
                 file, "players");
        return std::nullopt;
    }
    auto maxTicksIt = json->find("max_ticks");
    if (maxTicksIt == json->end() || !maxTicksIt->is_number_integer() ||
        maxTicksIt->get<std::int64_t>() < 1) {
        addError(result, "missing-required-field", "match_config requires integer 'max_ticks' >= 1",
                 file, "max_ticks");
        return std::nullopt;
    }

    return MatchConfig{
        static_cast<std::uint32_t>(playersIt->get<std::int64_t>()),
        static_cast<std::uint64_t>(maxTicksIt->get<std::int64_t>()),
    };
}

// --- decks/ validator --------------------------------------------------------

std::optional<Deck> validateDeckFile(const std::filesystem::path& root,
                                     const std::filesystem::path& file,
                                     const std::set<std::string>& knownCardIds,
                                     ProjectLoadResult& result) {
    auto json = readJsonFile(root, fs::path("decks") / file.filename(), file, result);
    if (!json.has_value()) return std::nullopt;

    if (!json->is_object()) {
        addError(result, "invalid-type", "deck must be an object", file);
        return std::nullopt;
    }

    auto idIt = json->find("id");
    if (idIt == json->end() || !idIt->is_string() || idIt->get<std::string>().empty()) {
        addError(result, "missing-required-field", "deck requires a non-empty string 'id'", file,
                 "id");
        return std::nullopt;
    }
    Deck deck;
    deck.id = idIt->get<std::string>();

    auto parseEntries = [&](const nlohmann::json& entriesJson, const char* field,
                            std::vector<Deck::Entry>& out) -> bool {
        if (!entriesJson.is_array()) {
            addError(result, "invalid-type",
                     std::string("deck '") + field + "' must be an array", file, field);
            return false;
        }
        std::set<std::string> seenEntries;
        std::uint64_t entryTotal = 0;
        bool valid = true;
        for (const auto& entryJson : entriesJson) {
            if (!entryJson.is_object()) {
                addError(result, "invalid-type", "deck card entry must be an object", file, field);
                valid = false;
                continue;
            }
            auto cardIt = entryJson.find("card");
            if (cardIt == entryJson.end() || !cardIt->is_string() ||
                cardIt->get<std::string>().empty()) {
                addError(result, "missing-required-field",
                         "deck card entry requires string 'card'", file, field);
                valid = false;
                continue;
            }
            auto qtyIt = entryJson.find("quantity");
            if (qtyIt == entryJson.end() || !qtyIt->is_number_integer() ||
                qtyIt->get<std::int64_t>() < 1 ||
                static_cast<std::uint64_t>(qtyIt->get<std::int64_t>()) > kMaxDeckQuantity) {
                addError(result, "missing-required-field",
                         "deck card entry requires integer 'quantity' in [1, " +
                             std::to_string(kMaxDeckQuantity) + "]",
                         file, field);
                valid = false;
                continue;
            }
            const std::string& cardId = cardIt->get<std::string>();
            if (!knownCardIds.count(cardId)) {
                addError(result, "unresolvable-reference",
                         "deck references unknown card id: " + cardId, file, field);
                valid = false;
                continue;
            }
            if (seenEntries.count(cardId) > 0) {
                addError(result, "duplicate-id", "duplicate card entry in deck: " + cardId, file,
                         field);
                valid = false;
                continue;
            }
            seenEntries.insert(cardId);
            const auto quantity = static_cast<std::uint32_t>(qtyIt->get<std::int64_t>());
            entryTotal += quantity;
            if (entryTotal > kMaxDeckSize) {
                addError(result, "out-of-range",
                         "deck '" + deck.id + "' " + field + " exceeds the maximum size of " +
                             std::to_string(kMaxDeckSize) + " cards",
                         file, field);
                return false;
            }
            out.push_back({cardId, quantity});
        }
        return valid;
    };

    auto cardsIt = json->find("cards");
    if (cardsIt == json->end() || !cardsIt->is_array() || cardsIt->empty()) {
        addError(result, "missing-required-field", "deck requires a non-empty array 'cards'", file,
                 "cards");
        return std::nullopt;
    }
    if (!parseEntries(*cardsIt, "cards", deck.cards)) return std::nullopt;

    auto sideboardIt = json->find("sideboard");
    if (sideboardIt != json->end()) {
        if (!parseEntries(*sideboardIt, "sideboard", deck.sideboard)) return std::nullopt;
    }

    if (deck.cards.empty()) {
        // All entries failed validation; the errors are already recorded.
        return std::nullopt;
    }
    return deck;
}

std::vector<Deck> validateDecks(const std::filesystem::path& root,
                                const std::set<std::string>& knownCardIds,
                                ProjectLoadResult& result) {
    std::vector<Deck> decks;
    std::set<std::string> seenDeckIds;
    const fs::path decksDir = root / "decks";

    if (!directoryIsPresent(root, "decks", result)) return decks;

    for (const auto& entry : std::filesystem::directory_iterator(decksDir)) {
        std::error_code statusError;
        const fs::file_status status = fs::symlink_status(entry.path(), statusError);
        if (statusError || !fs::is_regular_file(status)) {
            if (!statusError && fs::is_symlink(status) &&
                entry.path().extension() == ".json") {
                addError(result, "symlink-not-allowed",
                         "project files do not follow symlinks", entry.path());
            }
            continue;
        }
        if (entry.path().extension() != ".json") continue;
        auto deck = validateDeckFile(root, entry.path(), knownCardIds, result);
        if (deck.has_value()) {
            if (seenDeckIds.count(deck->id) > 0) {
                addError(result, "duplicate-id", "duplicate deck id: " + deck->id, entry.path(),
                         "id");
                continue;
            }
            seenDeckIds.insert(deck->id);
            decks.push_back(*deck);
        }
    }

    if (decks.empty() && result.errors.empty()) {
        addError(result, "missing-required-field", "no deck files found in decks/", decksDir);
    }
    return decks;
}

}  // namespace

ProjectLoadResult loadProject(const std::filesystem::path& path) {
    ProjectLoadResult result;

    auto projectFile = path / "project.json";

    // project.json
    Project project;
    bool projectValid = false;
    std::error_code projectStatusError;
    const fs::file_status projectStatus = fs::symlink_status(projectFile, projectStatusError);
    if (projectStatusError || projectStatus.type() == fs::file_type::not_found) {
        addError(result, "missing-directory", "project.json does not exist", projectFile);
    } else {
        auto json = readJsonFile(path, "project.json", projectFile, result);
        if (json.has_value() && json->is_object()) {
            auto nameIt = json->find("name");
            if (nameIt == json->end() || !nameIt->is_string() ||
                nameIt->get<std::string>().empty()) {
                addError(result, "missing-required-field",
                         "project.json requires a non-empty string 'name'", projectFile, "name");
            } else {
                project.name = nameIt->get<std::string>();
            }
            auto versionIt = json->find("version");
            if (versionIt == json->end() || !versionIt->is_string() ||
                versionIt->get<std::string>().empty()) {
                addError(result, "missing-required-field",
                         "project.json requires a non-empty string 'version'", projectFile,
                         "version");
            } else {
                project.version = versionIt->get<std::string>();
            }
            // Format version (D-05): missing = 1, newer than supported = reject.
            auto formatIt = json->find("format_version");
            if (formatIt != json->end()) {
                if (!formatIt->is_number_integer() || formatIt->get<std::int64_t>() < 1) {
                    addError(result, "invalid-type",
                             "project.json 'format_version' must be an integer >= 1", projectFile,
                             "format_version");
                } else if (static_cast<std::uint64_t>(formatIt->get<std::int64_t>()) >
                           kProjectFormatVersion) {
                    addError(result, "unsupported-format-version",
                             "project.json format_version " +
                                 std::to_string(formatIt->get<std::int64_t>()) +
                                 " is newer than the supported version " +
                                 std::to_string(kProjectFormatVersion),
                             projectFile, "format_version");
                } else {
                    project.formatVersion =
                        static_cast<std::uint32_t>(formatIt->get<std::int64_t>());
                }
            }
            projectValid = true;

            auto projectIdIt = json->find("project_id");
            if (projectIdIt != json->end()) {
                bool valid = projectIdIt->is_string();
                std::string value;
                if (valid) {
                    value = projectIdIt->get<std::string>();
                    valid = value.rfind("proj_", 0) == 0 && value.size() > 5 && value.size() <= 80;
                    for (const char character : value) {
                        const bool safe = (character >= 'a' && character <= 'z') ||
                                          (character >= 'A' && character <= 'Z') ||
                                          (character >= '0' && character <= '9') ||
                                          character == '.' || character == '_' || character == '-';
                        if (!safe) {
                            valid = false;
                            break;
                        }
                    }
                }
                if (!valid) {
                    addError(result, "invalid-value",
                             "project.json 'project_id' must be a bounded proj_ identifier",
                             projectFile, "project_id");
                } else {
                    project.projectId = std::move(value);
                }
            }
        } else if (json.has_value() && !json->is_object()) {
            addError(result, "invalid-type", "project.json must be an object", projectFile);
        } else {
            // readJsonFile recorded the error already
        }
    }

    // cards/
    auto cards = validateCards(path, result);
    std::set<std::string> knownCardIds;
    for (const auto& card : cards) {
        knownCardIds.insert(card.id);
        project.cards.push_back(card);
    }

    // match_config.json
    auto matchConfig = validateMatchConfig(path, result);
    if (matchConfig.has_value()) {
        project.matchConfig = *matchConfig;
    }

    // decks/
    project.decks = validateDecks(path, knownCardIds, result);

    // Assemble the result.
    result.valid = result.errors.empty() && projectValid && matchConfig.has_value();
    if (result.valid) {
        result.project = project;
    }
    return result;
}

}  // namespace voyabon::core

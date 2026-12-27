// voyabon-duel - optional campaign document loader/validator (Phase 15, G-06).
#include "voyabon/campaign.hpp"

#include <algorithm>
#include <limits>
#include <optional>
#include <set>
#include <system_error>
#include <utility>

#include "voyabon/platform.hpp"

namespace voyabon::duel {
namespace {

namespace fs = std::filesystem;

void addError(CampaignLoadResult& result, std::string code, std::string message,
              const fs::path& file, std::string field, nlohmann::json extra = {}) {
    nlohmann::json context = std::move(extra);
    context["file"] = file.string();
    if (!field.empty()) context["field"] = std::move(field);
    result.errors.emplace_back(std::move(code), std::move(message), std::move(context));
}

bool isKnownCard(const core::Project& project, const std::string& id) {
    for (const auto& card : project.cards) {
        if (card.id == id) return true;
    }
    return false;
}

bool isKnownDeck(const core::Project& project, const std::string& id) {
    for (const auto& deck : project.decks) {
        if (!deck.id.empty() && deck.id == id) return true;
    }
    return false;
}

bool validStageName(const std::string& name) {
    if (name.empty() || name.size() > kMaxCampaignNameBytes) return false;
    for (const unsigned char character : name) {
        if (character < 0x20 || character == 0x7f) return false;
    }
    return true;
}

std::string boundedId(const std::string& id) {
    constexpr std::size_t kDisplayLimit = 64;
    if (id.size() <= kDisplayLimit) return id;
    return id.substr(0, kDisplayLimit) + "...";
}

std::optional<std::int64_t> jsonInt64(const nlohmann::json& value) {
    if (value.is_number_unsigned()) {
        const auto raw = value.get<std::uint64_t>();
        if (raw > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return std::nullopt;
        }
        return static_cast<std::int64_t>(raw);
    }
    if (value.is_number_integer()) return value.get<std::int64_t>();
    return std::nullopt;
}

/// Parses an unlock object `{ "cards": [...], "decks": [...] }`; missing
/// arrays are empty. Unknown keys are ignored (forward-compatible) but every
/// id must exist in the project and duplicates are rejected.
bool parseUnlocks(const nlohmann::json& json, const core::Project& project,
                  const std::string& prefix, const fs::path& file, CampaignUnlocks& out,
                  CampaignLoadResult& result) {
    if (!json.is_object()) {
        addError(result, "invalid-type", "'" + prefix + "' must be an object", file, prefix);
        return false;
    }
    bool ok = true;
    const std::size_t before = result.errors.size();
    const auto parseList = [&](const char* key, bool cards) {
        const std::string field = prefix + "." + key;
        auto it = json.find(key);
        if (it == json.end()) return;
        if (!it->is_array()) {
            addError(result, "invalid-type", "'" + field + "' must be an array", file, field);
            ok = false;
            return;
        }
        if (it->size() > kMaxCampaignUnlocks) {
            addError(result, "out-of-range",
                     "'" + field + "' exceeds the maximum of " +
                         std::to_string(kMaxCampaignUnlocks) + " entries",
                     file, field);
            ok = false;
            return;
        }
        std::set<std::string> seen;
        std::size_t index = 0;
        for (const auto& item : *it) {
            const std::string itemField = field + "[" + std::to_string(index++) + "]";
            if (!item.is_string() || item.get<std::string>().empty()) {
                addError(result, "invalid-type", "'" + itemField + "' must be a non-empty string",
                         file, itemField);
                ok = false;
                continue;
            }
            const std::string id = item.get<std::string>();
            if (cards && id.size() > 64) {
                addError(result, "out-of-range",
                         "card id in '" + field + "' exceeds the maximum id length of 64 bytes",
                         file, itemField);
                ok = false;
                continue;
            }
            if (!seen.insert(id).second) {
                addError(result, "duplicate-id",
                         "duplicate id '" + boundedId(id) + "' in '" + field + "'", file, itemField,
                         nlohmann::json{{"id", boundedId(id)}});
                ok = false;
                continue;
            }
            const bool known = cards ? isKnownCard(project, id) : isKnownDeck(project, id);
            if (!known) {
                addError(result, cards ? "unknown-card" : "unknown-deck",
                         std::string(cards ? "card" : "deck") + " '" + boundedId(id) +
                             "' does not exist in the project",
                         file, itemField,
                         cards ? nlohmann::json{{"card", boundedId(id)}}
                               : nlohmann::json{{"deck", boundedId(id)}});
                ok = false;
                continue;
            }
            if (cards) {
                out.cards.push_back(id);
            } else {
                out.decks.push_back(id);
            }
        }
    };
    parseList("cards", true);
    parseList("decks", false);
    std::sort(out.cards.begin(), out.cards.end());
    std::sort(out.decks.begin(), out.decks.end());
    return ok && result.errors.size() == before;
}

}  // namespace

nlohmann::json CampaignUnlocks::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["cards"] = cards;
    json["decks"] = decks;
    return json;
}

nlohmann::json CampaignStage::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["id"] = id;
    json["name"] = name;
    json["opponent_deck"] = opponentDeckId;
    if (!playerDeckId.empty()) json["player_deck"] = playerDeckId;
    json["rewards"] = rewards.toJSON();
    return json;
}

nlohmann::json CampaignDefinition::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["format_version"] = formatVersion;
    json["starting_unlocks"] = startingUnlocks.toJSON();
    nlohmann::json stageArray = nlohmann::json::array();
    for (const auto& stage : stages) {
        stageArray.push_back(stage.toJSON());
    }
    json["stages"] = std::move(stageArray);
    return json;
}

CampaignLoadResult loadCampaignFile(const fs::path& projectRoot, const core::Project& project) {
    CampaignLoadResult result;
    const fs::path relative("campaign.json");
    const fs::path file = projectRoot / relative;
    auto bytes = platform::readFileContained(projectRoot, relative, kMaxCampaignFileBytes);
    if (!bytes.has_value()) {
        const auto& error = bytes.error();
        const bool tooLarge = error.code == "too-large";
        const bool symlink = error.code == "symlink";
        addError(result,
                 tooLarge ? "file-too-large" : (symlink ? "symlink-not-allowed" : "read-error"),
                 tooLarge ? "campaign.json exceeds the maximum size"
                          : (symlink ? "campaign.json must not be a symlink"
                                     : "cannot open campaign.json: " + error.message),
                 file, "");
        return result;
    }
    nlohmann::json json;
    try {
        json = nlohmann::json::parse(
            std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size()));
    } catch (const std::exception&) {
        addError(result, "invalid-json", "campaign.json is not valid JSON", file, "");
        return result;
    }
    if (!json.is_object()) {
        addError(result, "invalid-type", "campaign.json must contain a JSON object", file, "");
        return result;
    }

    const auto versionIt = json.find("format_version");
    if (versionIt == json.end()) {
        addError(result, "missing-required-field", "campaign requires integer 'format_version'",
                 file, "format_version");
        return result;
    }
    const auto version = jsonInt64(*versionIt);
    if (!version.has_value()) {
        addError(result, "invalid-type",
                 "campaign 'format_version' must be an integer in the supported range", file,
                 "format_version");
        return result;
    }
    if (*version != static_cast<std::int64_t>(kCampaignFormatVersion)) {
        addError(result,
                 *version > static_cast<std::int64_t>(kCampaignFormatVersion)
                     ? "unsupported-format-version"
                     : "invalid-type",
                 "campaign format_version must be " + std::to_string(kCampaignFormatVersion) +
                     " (got " + std::to_string(*version) + ")",
                 file, "format_version", nlohmann::json{{"format_version", *version}});
        return result;
    }

    CampaignDefinition campaign;
    campaign.formatVersion = kCampaignFormatVersion;

    const auto startingIt = json.find("starting_unlocks");
    if (startingIt != json.end()) {
        parseUnlocks(*startingIt, project, "starting_unlocks", file, campaign.startingUnlocks,
                     result);
    }

    const auto stagesIt = json.find("stages");
    if (stagesIt == json.end() || !stagesIt->is_array()) {
        addError(result, "missing-required-field", "campaign requires a 'stages' array", file,
                 "stages");
        return result;
    }
    if (stagesIt->empty()) {
        addError(result, "missing-required-field", "campaign 'stages' must not be empty", file,
                 "stages");
        return result;
    }
    if (stagesIt->size() > kMaxCampaignStages) {
        addError(result, "out-of-range",
                 "campaign 'stages' exceeds the maximum of " + std::to_string(kMaxCampaignStages) +
                     " entries",
                 file, "stages");
        return result;
    }

    std::set<std::string> stageIds;
    std::size_t stageIndex = 0;
    for (const auto& stageJson : *stagesIt) {
        const std::string prefix = "stages[" + std::to_string(stageIndex) + "]";
        CampaignStage stage;
        if (!stageJson.is_object()) {
            addError(result, "invalid-type", "'" + prefix + "' must be an object", file, prefix);
            ++stageIndex;
            continue;
        }

        const auto idIt = stageJson.find("id");
        if (idIt == stageJson.end() || !idIt->is_string() ||
            !core::isSafeFileId(idIt->get<std::string>())) {
            addError(result, "invalid-id",
                     "stage requires a safe id (lowercase letters, digits, '-', '_', '.'; max 64 "
                     "chars)",
                     file, prefix + ".id");
        } else {
            stage.id = idIt->get<std::string>();
            if (!stageIds.insert(stage.id).second) {
                addError(result, "duplicate-id", "duplicate stage id '" + stage.id + "'", file,
                         prefix + ".id", nlohmann::json{{"id", stage.id}});
            }
        }

        const auto nameIt = stageJson.find("name");
        if (nameIt == stageJson.end() || !nameIt->is_string() ||
            !validStageName(nameIt->get<std::string>())) {
            addError(result, "invalid-type",
                     "stage requires a non-empty single-line 'name' of at most " +
                         std::to_string(kMaxCampaignNameBytes) + " bytes",
                     file, prefix + ".name");
        } else {
            stage.name = nameIt->get<std::string>();
        }

        const auto opponentIt = stageJson.find("opponent_deck");
        if (opponentIt == stageJson.end() || !opponentIt->is_string() ||
            opponentIt->get<std::string>().empty()) {
            addError(result, "missing-required-field",
                     "stage requires a non-empty string 'opponent_deck'", file,
                     prefix + ".opponent_deck");
        } else {
            stage.opponentDeckId = opponentIt->get<std::string>();
            if (!isKnownDeck(project, stage.opponentDeckId)) {
                addError(result, "unknown-deck",
                         "opponent_deck '" + boundedId(stage.opponentDeckId) +
                             "' does not exist in the project",
                         file, prefix + ".opponent_deck",
                         nlohmann::json{{"deck", boundedId(stage.opponentDeckId)}});
            }
        }

        const auto playerDeckIt = stageJson.find("player_deck");
        if (playerDeckIt != stageJson.end()) {
            if (!playerDeckIt->is_string() || playerDeckIt->get<std::string>().empty()) {
                addError(result, "invalid-type",
                         "'" + prefix + ".player_deck' must be a non-empty string", file,
                         prefix + ".player_deck");
            } else {
                stage.playerDeckId = playerDeckIt->get<std::string>();
                if (!isKnownDeck(project, stage.playerDeckId)) {
                    addError(result, "unknown-deck",
                             "player_deck '" + boundedId(stage.playerDeckId) +
                                 "' does not exist in the project",
                             file, prefix + ".player_deck",
                             nlohmann::json{{"deck", boundedId(stage.playerDeckId)}});
                }
            }
        }

        const auto rewardsIt = stageJson.find("rewards");
        if (rewardsIt != stageJson.end()) {
            parseUnlocks(*rewardsIt, project, prefix + ".rewards", file, stage.rewards, result);
        }

        campaign.stages.push_back(std::move(stage));
        ++stageIndex;
    }

    if (result.errors.empty()) {
        std::set<std::string> unlockedCards;
        std::set<std::string> unlockedDecks;
        for (const auto& card : campaign.startingUnlocks.cards)
            unlockedCards.insert(card);
        for (const auto& deck : campaign.startingUnlocks.decks)
            unlockedDecks.insert(deck);
        const auto deckPlayable = [&](const std::string& deckId) {
            if (unlockedDecks.count(deckId) == 0) return false;
            for (const auto& deck : project.decks) {
                if (deck.id != deckId) continue;
                for (const auto& entry : deck.cards) {
                    if (unlockedCards.count(entry.cardId) == 0) return false;
                }
                for (const auto& entry : deck.sideboard) {
                    if (unlockedCards.count(entry.cardId) == 0) return false;
                }
                return true;
            }
            return false;
        };
        std::size_t checkIndex = 0;
        for (const auto& stage : campaign.stages) {
            const std::string prefix = "stages[" + std::to_string(checkIndex) + "]";
            if (!stage.playerDeckId.empty() && !deckPlayable(stage.playerDeckId)) {
                addError(result, "unplayable-deck",
                         "player_deck '" + boundedId(stage.playerDeckId) +
                             "' is not unlocked and playable from starting_unlocks plus earlier "
                             "stage rewards",
                         file, prefix + ".player_deck",
                         nlohmann::json{{"deck", boundedId(stage.playerDeckId)}});
            } else if (stage.playerDeckId.empty()) {
                bool anyPlayable = false;
                for (const auto& deck : project.decks) {
                    if (!deck.id.empty() && deckPlayable(deck.id)) {
                        anyPlayable = true;
                        break;
                    }
                }
                if (!anyPlayable) {
                    addError(result, "unplayable-deck",
                             "stage has no fixed player_deck and no project deck is unlocked and "
                             "playable from starting_unlocks plus earlier stage rewards",
                             file, prefix + ".player_deck");
                }
            }
            for (const auto& card : stage.rewards.cards)
                unlockedCards.insert(card);
            for (const auto& deck : stage.rewards.decks)
                unlockedDecks.insert(deck);
            ++checkIndex;
        }
    }

    if (!result.errors.empty()) {
        return result;
    }
    result.valid = true;
    result.campaign = std::move(campaign);
    return result;
}

}  // namespace voyabon::duel

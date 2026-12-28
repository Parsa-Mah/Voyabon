// voyabon-player - player profile, match save, and meta-progression implementation (Phase 15).
#include "voyabon/player_profile.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "voyabon/hash.hpp"
#include "voyabon/platform.hpp"

namespace voyabon::player {
namespace {

namespace fs = std::filesystem;

core::ErrorRecord makeError(std::string code, std::string message,
                            nlohmann::json context = nlohmann::json::object()) {
    return core::ErrorRecord(std::move(code), std::move(message), std::move(context));
}

bool isCleanLabel(const std::string& text, std::size_t maxBytes) {
    if (text.empty() || text.size() > maxBytes) return false;
    for (const unsigned char character : text) {
        if (character < 0x20 || character == 0x7f) return false;
    }
    return true;
}

std::optional<std::uint64_t> nonNegativeInteger(const nlohmann::json& json) {
    if (json.is_number_unsigned()) return json.get<std::uint64_t>();
    if (json.is_number_integer()) {
        const auto value = json.get<std::int64_t>();
        if (value >= 0) return static_cast<std::uint64_t>(value);
    }
    return std::nullopt;
}

std::expected<void, core::ErrorRecord> checkVersion(const nlohmann::json& json,
                                                    std::uint32_t current, const char* document) {
    const auto it = json.find("format_version");
    if (it == json.end()) {
        return std::unexpected(makeError("missing-required-field",
                                         std::string(document) + " requires 'format_version'",
                                         nlohmann::json{{"field", "format_version"}}));
    }
    const auto version = nonNegativeInteger(*it);
    if (!version.has_value()) {
        return std::unexpected(makeError(
            "invalid-type", std::string(document) + " 'format_version' must be an integer",
            nlohmann::json{{"field", "format_version"}}));
    }
    if (*version != current) {
        return std::unexpected(
            makeError(*version > current ? "unsupported-format-version" : "invalid-type",
                      std::string(document) + " format_version must be " + std::to_string(current) +
                          " (got " + std::to_string(*version) + ")",
                      nlohmann::json{{"field", "format_version"}, {"format_version", *version}}));
    }
    return {};
}

std::optional<core::ErrorRecord> parseStringField(const nlohmann::json& json, const char* field,
                                                  std::size_t maxBytes, bool allowEmpty,
                                                  std::string& out,
                                                  const std::string& prefix = {}) {
    const std::string path = prefix + field;
    const auto it = json.find(field);
    if (it == json.end()) {
        return makeError("missing-required-field", "missing required string '" + path + "'",
                         nlohmann::json{{"field", path}});
    }
    if (!it->is_string()) {
        return makeError("invalid-type", "'" + path + "' must be a string",
                         nlohmann::json{{"field", path}});
    }
    const std::string value = it->get<std::string>();
    if (value.empty()) {
        if (allowEmpty) {
            out = value;
            return std::nullopt;
        }
        return makeError("invalid-type", "'" + path + "' must not be empty",
                         nlohmann::json{{"field", path}});
    }
    if (!isCleanLabel(value, maxBytes)) {
        return makeError("out-of-range",
                         "'" + path + "' must be a single-line string of at most " +
                             std::to_string(maxBytes) + " bytes",
                         nlohmann::json{{"field", path}});
    }
    out = value;
    return std::nullopt;
}

std::optional<core::ErrorRecord> parseTextStringField(const nlohmann::json& json, const char* field,
                                                      std::size_t maxBytes, bool allowEmpty,
                                                      std::string& out,
                                                      const std::string& prefix = {}) {
    const std::string path = prefix + field;
    const auto it = json.find(field);
    if (it == json.end()) {
        return makeError("missing-required-field", "missing required string '" + path + "'",
                         nlohmann::json{{"field", path}});
    }
    if (!it->is_string()) {
        return makeError("invalid-type", "'" + path + "' must be a string",
                         nlohmann::json{{"field", path}});
    }
    const std::string value = it->get<std::string>();
    if (value.empty()) {
        if (allowEmpty) {
            out = value;
            return std::nullopt;
        }
        return makeError("invalid-type", "'" + path + "' must not be empty",
                         nlohmann::json{{"field", path}});
    }
    if (value.size() > maxBytes) {
        return makeError("out-of-range",
                         "'" + path + "' must be at most " + std::to_string(maxBytes) + " bytes",
                         nlohmann::json{{"field", path}});
    }
    out = value;
    return std::nullopt;
}

bool reservedWindowsDeviceName(const std::string& slot) {
    std::string lower;
    lower.reserve(slot.size());
    for (const char character : slot) {
        lower.push_back(character >= 'A' && character <= 'Z'
                            ? static_cast<char>(character - 'A' + 'a')
                            : character);
    }
    const std::string base = lower.substr(0, lower.find('.'));
    if (base == "con" || base == "prn" || base == "aux" || base == "nul") return true;
    if (base.size() == 4 && (base.rfind("com", 0) == 0 || base.rfind("lpt", 0) == 0) &&
        base[3] >= '1' && base[3] <= '9') {
        return true;
    }
    return false;
}

bool validSlot(const std::string& slot) {
    return core::isSafeFileId(slot) && !reservedWindowsDeviceName(slot);
}

std::expected<nlohmann::json, core::ErrorRecord>
readJsonBounded(const fs::path& file, std::uint64_t maxBytes, const char* prefix) {
    auto bytes = platform::readFileBounded(file, maxBytes);
    if (!bytes.has_value()) {
        const auto& error = bytes.error();
        if (error.code == "not-found") {
            return std::unexpected(makeError("not-found", "file does not exist",
                                             nlohmann::json{{"file", file.string()}}));
        }
        if (error.code == "too-large") {
            return std::unexpected(
                makeError(std::string(prefix) + "-too-large",
                          "file exceeds the maximum size of " + std::to_string(maxBytes) + " bytes",
                          nlohmann::json{{"file", file.string()}}));
        }
        return std::unexpected(makeError(std::string(prefix) + "-read-error",
                                         "cannot read file: " + error.message,
                                         nlohmann::json{{"file", file.string()},
                                                        {"platform_code", error.code},
                                                        {"platform_message", error.message}}));
    }
    try {
        return nlohmann::json::parse(
            std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size()));
    } catch (const std::exception&) {
        return std::unexpected(makeError("invalid-json", "file is not valid JSON",
                                         nlohmann::json{{"file", file.string()}}));
    }
}

std::expected<void, core::ErrorRecord> writeJsonBounded(const fs::path& file,
                                                        const nlohmann::json& json,
                                                        std::uint64_t maxBytes,
                                                        const char* prefix) {
    std::string text;
    try {
        text = json.dump(2);
        text.push_back('\n');
    } catch (const std::exception& error) {
        return std::unexpected(makeError(std::string(prefix) + "-serialize-error",
                                         std::string("cannot serialize JSON: ") + error.what(),
                                         nlohmann::json{{"file", file.string()}}));
    }
    if (text.size() > maxBytes) {
        return std::unexpected(makeError(std::string(prefix) + "-too-large",
                                         "serialized data exceeds the maximum size of " +
                                             std::to_string(maxBytes) + " bytes",
                                         nlohmann::json{{"file", file.string()}}));
    }
    std::vector<std::uint8_t> bytes(text.begin(), text.end());
    auto written = platform::writeFileAtomicBounded(file, std::span<const std::uint8_t>(bytes),
                                                    maxBytes, true);
    if (!written.has_value()) {
        const auto& error = written.error();
        return std::unexpected(makeError(std::string(prefix) + "-write-error",
                                         "cannot write file: " + error.message,
                                         nlohmann::json{{"file", file.string()},
                                                        {"platform_code", error.code},
                                                        {"platform_message", error.message}}));
    }
    return {};
}

std::string slugify(const std::string& text) {
    std::string slug;
    slug.reserve(std::min<std::size_t>(text.size(), 32));
    for (const unsigned char character : text) {
        if (slug.size() >= 32) break;
        if (character >= 'a' && character <= 'z') {
            slug.push_back(static_cast<char>(character));
        } else if (character >= 'A' && character <= 'Z') {
            slug.push_back(static_cast<char>(character - 'A' + 'a'));
        } else if ((character >= '0' && character <= '9') || character == '-' || character == '_' ||
                   character == '.') {
            slug.push_back(static_cast<char>(character));
        } else {
            slug.push_back('-');
        }
    }
    while (!slug.empty() && (slug.back() == '.' || slug.back() == '-'))
        slug.pop_back();
    while (!slug.empty() && (slug.front() == '-' || slug.front() == '.'))
        slug.erase(slug.begin());
    if (slug.empty() || slug == "." || slug == "..") slug = "project";
    return slug;
}

std::string projectKeyFor(const std::string& projectName) {
    const std::string hex = core::formatHashHex(core::fnv1a64(projectName));
    return slugify(projectName) + "-" + hex.substr(hex.size() >= 2 ? 2 : 0);
}

bool sortedContains(const std::vector<std::string>& values, const std::string& needle) {
    return std::binary_search(values.begin(), values.end(), needle);
}

const core::Deck* findDeck(const core::Project& project, const std::string& id) {
    if (id.empty()) return nullptr;
    for (const auto& deck : project.decks) {
        if (deck.id == id) return &deck;
    }
    return nullptr;
}

}  // namespace

// --- settings / profile ----------------------------------------------------

nlohmann::json PlayerSettings::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["quality_tier"] = qualityTier;
    json["show_hud_hints"] = showHudHints;
    // Additive optional field: omit the legacy-equivalent default so existing
    // profile bytes stay unchanged; non-default policies persist canonically.
    if (!opponentAi.isLegacyEquivalent()) {
        json["opponent_ai"] = opponentAi.toJSON();
    }
    return json;
}

std::expected<PlayerSettings, core::ErrorRecord>
PlayerSettings::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(makeError("invalid-type", "profile 'settings' must be an object",
                                         nlohmann::json{{"field", "settings"}}));
    }
    PlayerSettings settings;
    const auto qualityIt = json.find("quality_tier");
    const auto quality = qualityIt == json.end() ? std::nullopt : nonNegativeInteger(*qualityIt);
    if (!quality.has_value() || *quality > 2) {
        return std::unexpected(makeError(
            "invalid-type", "profile 'settings.quality_tier' must be an integer in [0, 2]",
            nlohmann::json{{"field", "settings.quality_tier"}}));
    }
    settings.qualityTier = static_cast<std::uint8_t>(*quality);
    const auto hintsIt = json.find("show_hud_hints");
    if (hintsIt == json.end() || !hintsIt->is_boolean()) {
        return std::unexpected(makeError("invalid-type",
                                         "profile 'settings.show_hud_hints' must be a boolean",
                                         nlohmann::json{{"field", "settings.show_hud_hints"}}));
    }
    settings.showHudHints = hintsIt->get<bool>();
    if (const auto opponentAiIt = json.find("opponent_ai"); opponentAiIt != json.end()) {
        auto parsed = duel::AiPolicy::fromJSON(*opponentAiIt);
        if (!parsed.has_value()) {
            nlohmann::json context = nlohmann::json::object();
            if (parsed.error().context.is_object()) context = parsed.error().context;
            const auto innerField = context.find("field");
            if (innerField != context.end() && innerField->is_string()) {
                context["field"] = "settings.opponent_ai." + innerField->get<std::string>();
            } else {
                context["field"] = "settings.opponent_ai";
            }
            return std::unexpected(makeError(
                parsed.error().code, "profile 'settings.opponent_ai': " + parsed.error().message,
                std::move(context)));
        }
        settings.opponentAi = *parsed;
    }
    return settings;
}

nlohmann::json PlayerProfile::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["format_version"] = formatVersion;
    json["project"] = projectName;
    json["player_name"] = playerName;
    json["settings"] = settings.toJSON();
    json["decks"] = nlohmann::json{{"player", playerDeckId}, {"opponent", opponentDeckId}};
    nlohmann::json progression = nlohmann::json{{"completed_stages", completedStages},
                                                {"matches_played", matchesPlayed},
                                                {"matches_won", matchesWon}};
    // Additive optional field omitted at the default false so existing profile
    // bytes stay unchanged.
    if (tutorialCompleted) {
        progression["tutorial_completed"] = true;
    }
    json["progression"] = std::move(progression);
    return json;
}

std::expected<PlayerProfile, core::ErrorRecord>
PlayerProfile::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(makeError("invalid-type", "player profile must be an object",
                                         nlohmann::json{{"expected", "object"}}));
    }
    if (auto version = checkVersion(json, kPlayerProfileFormatVersion, "player profile");
        !version.has_value()) {
        return std::unexpected(version.error());
    }
    PlayerProfile profile;
    profile.formatVersion = kPlayerProfileFormatVersion;
    if (const auto error =
            parseTextStringField(json, "project", 4096, false, profile.projectName)) {
        return std::unexpected(*error);
    }
    if (const auto error =
            parseStringField(json, "player_name", kMaxPlayerNameBytes, false, profile.playerName)) {
        return std::unexpected(*error);
    }

    const auto settingsIt = json.find("settings");
    if (settingsIt == json.end()) {
        return std::unexpected(makeError("missing-required-field",
                                         "player profile requires 'settings'",
                                         nlohmann::json{{"field", "settings"}}));
    }
    auto settings = PlayerSettings::fromJSON(*settingsIt);
    if (!settings.has_value()) return std::unexpected(settings.error());
    profile.settings = *settings;

    const auto decksIt = json.find("decks");
    if (decksIt == json.end() || !decksIt->is_object()) {
        return std::unexpected(makeError("missing-required-field",
                                         "player profile requires object 'decks'",
                                         nlohmann::json{{"field", "decks"}}));
    }
    if (const auto error =
            parseTextStringField(*decksIt, "player", 4096, true, profile.playerDeckId, "decks.")) {
        return std::unexpected(*error);
    }
    if (const auto error = parseTextStringField(*decksIt, "opponent", 4096, true,
                                                profile.opponentDeckId, "decks.")) {
        return std::unexpected(*error);
    }

    const auto progressionIt = json.find("progression");
    if (progressionIt == json.end() || !progressionIt->is_object()) {
        return std::unexpected(makeError("missing-required-field",
                                         "player profile requires object 'progression'",
                                         nlohmann::json{{"field", "progression"}}));
    }
    const auto stagesIt = progressionIt->find("completed_stages");
    if (stagesIt == progressionIt->end() || !stagesIt->is_array()) {
        return std::unexpected(makeError(
            "missing-required-field", "player profile requires 'progression.completed_stages'",
            nlohmann::json{{"field", "progression.completed_stages"}}));
    }
    if (stagesIt->size() > duel::kMaxCampaignUnlocks) {
        return std::unexpected(
            makeError("out-of-range", "profile 'progression.completed_stages' is too large",
                      nlohmann::json{{"field", "progression.completed_stages"}}));
    }
    std::set<std::string> stages;
    for (const auto& item : *stagesIt) {
        if (!item.is_string() || !isCleanLabel(item.get<std::string>(), 64)) {
            return std::unexpected(makeError(
                "invalid-type",
                "profile 'progression.completed_stages' entries must be single-line strings",
                nlohmann::json{{"field", "progression.completed_stages"}}));
        }
        stages.insert(item.get<std::string>());
    }
    profile.completedStages.assign(stages.begin(), stages.end());

    const auto playedIt = progressionIt->find("matches_played");
    const auto wonIt = progressionIt->find("matches_won");
    if (playedIt == progressionIt->end() || wonIt == progressionIt->end()) {
        return std::unexpected(
            makeError("missing-required-field",
                      "player profile requires 'progression.matches_played' and 'matches_won'",
                      nlohmann::json{{"field", "progression.matches_played"}}));
    }
    const auto played = nonNegativeInteger(*playedIt);
    const auto won = nonNegativeInteger(*wonIt);
    if (!played.has_value() || !won.has_value()) {
        return std::unexpected(makeError("invalid-type",
                                         "profile match counts must be non-negative integers",
                                         nlohmann::json{{"field", "progression.matches_played"}}));
    }
    if (*won > *played) {
        return std::unexpected(makeError(
            "out-of-range", "profile 'progression.matches_won' must not exceed 'matches_played'",
            nlohmann::json{{"field", "progression.matches_won"}}));
    }
    constexpr std::uint64_t kMaxProfileMatchCount = 1'000'000'000;
    if (*played > kMaxProfileMatchCount || *won > kMaxProfileMatchCount) {
        return std::unexpected(makeError("out-of-range",
                                         "profile match counts must not exceed " +
                                             std::to_string(kMaxProfileMatchCount),
                                         nlohmann::json{{"field", "progression.matches_played"}}));
    }
    profile.matchesPlayed = *played;
    profile.matchesWon = *won;
    if (const auto tutorialIt = progressionIt->find("tutorial_completed");
        tutorialIt != progressionIt->end()) {
        if (!tutorialIt->is_boolean()) {
            return std::unexpected(makeError(
                "invalid-type", "profile 'progression.tutorial_completed' must be a boolean",
                nlohmann::json{{"field", "progression.tutorial_completed"}}));
        }
        profile.tutorialCompleted = tutorialIt->get<bool>();
    }
    return profile;
}

// --- progression -----------------------------------------------------------

UnlockState resolveUnlocks(const core::Project& project, const duel::CampaignDefinition* campaign,
                           const PlayerProfile& profile) {
    UnlockState state;
    state.hasCampaign = campaign != nullptr;
    state.completedStages = profile.completedStages;
    std::sort(state.completedStages.begin(), state.completedStages.end());
    state.completedStages.erase(
        std::unique(state.completedStages.begin(), state.completedStages.end()),
        state.completedStages.end());

    std::set<std::string> knownCards;
    for (const auto& card : project.cards)
        knownCards.insert(card.id);
    std::set<std::string> knownDecks;
    for (const auto& deck : project.decks) {
        if (!deck.id.empty()) knownDecks.insert(deck.id);
    }

    if (campaign == nullptr) {
        state.cards.assign(knownCards.begin(), knownCards.end());
        state.decks.assign(knownDecks.begin(), knownDecks.end());
        return state;
    }

    std::set<std::string> unlockedCards;
    std::set<std::string> unlockedDecks;
    const auto addUnlocks = [&](const duel::CampaignUnlocks& unlocks) {
        for (const auto& id : unlocks.cards) {
            if (knownCards.count(id) != 0) unlockedCards.insert(id);
        }
        for (const auto& id : unlocks.decks) {
            if (knownDecks.count(id) != 0) unlockedDecks.insert(id);
        }
    };
    addUnlocks(campaign->startingUnlocks);
    const std::set<std::string> completed(profile.completedStages.begin(),
                                          profile.completedStages.end());
    for (const auto& stage : campaign->stages) {
        if (completed.count(stage.id) != 0) addUnlocks(stage.rewards);
    }
    state.cards.assign(unlockedCards.begin(), unlockedCards.end());
    state.decks.assign(unlockedDecks.begin(), unlockedDecks.end());
    return state;
}

bool UnlockState::isCardUnlocked(const std::string& cardId) const {
    return sortedContains(cards, cardId);
}

bool UnlockState::isDeckUnlocked(const std::string& deckId) const {
    return sortedContains(decks, deckId);
}

bool isDeckPlayable(const core::Project& project, const duel::CampaignDefinition* campaign,
                    const PlayerProfile& profile, const std::string& deckId) {
    const core::Deck* deck = findDeck(project, deckId);
    if (deck == nullptr) return false;
    const UnlockState unlocks = resolveUnlocks(project, campaign, profile);
    if (!unlocks.isDeckUnlocked(deck->id)) return false;
    const auto cardsUnlocked = [&](const std::vector<core::Deck::Entry>& entries) {
        for (const auto& entry : entries) {
            if (!unlocks.isCardUnlocked(entry.cardId)) return false;
        }
        return true;
    };
    return cardsUnlocked(deck->cards) && cardsUnlocked(deck->sideboard);
}

bool isStageUnlocked(const duel::CampaignDefinition& campaign, const PlayerProfile& profile,
                     std::size_t stageIndex) {
    if (stageIndex >= campaign.stages.size()) return false;
    const std::set<std::string> completed(profile.completedStages.begin(),
                                          profile.completedStages.end());
    if (completed.count(campaign.stages[stageIndex].id) != 0) return true;
    for (std::size_t index = 0; index < stageIndex; ++index) {
        if (completed.count(campaign.stages[index].id) == 0) return false;
    }
    return true;
}

ProgressionUpdate applyMatchOutcome(PlayerProfile& profile, const core::Project& project,
                                    const duel::CampaignDefinition* campaign,
                                    const std::string& stageId, const duel::DuelState& finalState) {
    ProgressionUpdate update;
    int playerIndex = 0;
    for (std::size_t index = 0; index < finalState.players.size(); ++index) {
        if (finalState.players[index].id == "player-1") {
            playerIndex = static_cast<int>(index);
            break;
        }
    }
    update.playerWon = finalState.winner == playerIndex;
    if (profile.matchesPlayed < std::numeric_limits<std::uint64_t>::max()) {
        profile.matchesPlayed += 1;
    }
    if (update.playerWon && profile.matchesWon < profile.matchesPlayed) {
        profile.matchesWon += 1;
    }

    if (campaign == nullptr || stageId.empty() || !update.playerWon) return update;
    const auto stageIt =
        std::find_if(campaign->stages.begin(), campaign->stages.end(),
                     [&](const duel::CampaignStage& stage) { return stage.id == stageId; });
    if (stageIt == campaign->stages.end()) return update;
    const std::size_t stageIndex =
        static_cast<std::size_t>(std::distance(campaign->stages.begin(), stageIt));
    if (!isStageUnlocked(*campaign, profile, stageIndex)) return update;
    if (std::find(profile.completedStages.begin(), profile.completedStages.end(), stageId) !=
        profile.completedStages.end()) {
        return update;
    }
    const UnlockState before = resolveUnlocks(project, campaign, profile);
    profile.completedStages.push_back(stageId);
    std::sort(profile.completedStages.begin(), profile.completedStages.end());
    profile.completedStages.erase(
        std::unique(profile.completedStages.begin(), profile.completedStages.end()),
        profile.completedStages.end());
    const UnlockState after = resolveUnlocks(project, campaign, profile);
    std::set_difference(after.cards.begin(), after.cards.end(), before.cards.begin(),
                        before.cards.end(), std::back_inserter(update.unlockedCards));
    std::set_difference(after.decks.begin(), after.decks.end(), before.decks.begin(),
                        before.decks.end(), std::back_inserter(update.unlockedDecks));
    update.stageCompleted = true;
    update.completedStageId = stageId;
    return update;
}

std::string projectFingerprintHex(const core::Project& project) {
    nlohmann::json doc = nlohmann::json::object();
    doc["name"] = project.name;
    doc["version"] = project.version;
    doc["match"] = nlohmann::json{{"players", project.matchConfig.players},
                                  {"max_ticks", project.matchConfig.maxTicks}};
    std::vector<const core::CardDefinition*> cards;
    cards.reserve(project.cards.size());
    for (const auto& card : project.cards)
        cards.push_back(&card);
    std::sort(cards.begin(), cards.end(),
              [](const auto* a, const auto* b) { return a->id < b->id; });
    nlohmann::json cardArray = nlohmann::json::array();
    for (const auto* card : cards)
        cardArray.push_back(card->toJSON());
    doc["cards"] = std::move(cardArray);

    std::vector<const core::Deck*> decks;
    decks.reserve(project.decks.size());
    for (const auto& deck : project.decks)
        decks.push_back(&deck);
    std::sort(decks.begin(), decks.end(),
              [](const auto* a, const auto* b) { return a->id < b->id; });
    const auto entriesJson = [](const std::vector<core::Deck::Entry>& entries) {
        nlohmann::json array = nlohmann::json::array();
        for (const auto& entry : entries) {
            array.push_back(nlohmann::json{{"card", entry.cardId}, {"quantity", entry.quantity}});
        }
        return array;
    };
    nlohmann::json deckArray = nlohmann::json::array();
    for (const auto* deck : decks) {
        deckArray.push_back(nlohmann::json{{"id", deck->id},
                                           {"cards", entriesJson(deck->cards)},
                                           {"sideboard", entriesJson(deck->sideboard)}});
    }
    doc["decks"] = std::move(deckArray);
    return core::formatHashHex(core::fnv1a64(doc.dump()));
}

// --- match save ------------------------------------------------------------

nlohmann::json MatchSave::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["format_version"] = formatVersion;
    json["slot"] = slot;
    json["project"] =
        nlohmann::json{{"name", projectName}, {"version", projectVersion}, {"hash", projectHash}};
    if (!campaignStageId.empty()) json["campaign_stage"] = campaignStageId;
    json["config"] = config.toJSON();
    json["state"] = duel.toJSON();
    json["state_checksum"] = duel::stateChecksumHex(duel);
    nlohmann::json entries = nlohmann::json::array();
    for (const auto& entry : log)
        entries.push_back(entry.toJSON());
    json["log"] = std::move(entries);
    return json;
}

std::expected<MatchSave, core::ErrorRecord> MatchSave::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(makeError("invalid-type", "match save must be an object",
                                         nlohmann::json{{"expected", "object"}}));
    }
    if (auto version = checkVersion(json, kMatchSaveFormatVersion, "match save");
        !version.has_value()) {
        return std::unexpected(version.error());
    }
    MatchSave save;
    save.formatVersion = kMatchSaveFormatVersion;
    if (const auto error = parseStringField(json, "slot", 64, false, save.slot)) {
        return std::unexpected(*error);
    }
    if (!validSlot(save.slot)) {
        return std::unexpected(
            makeError("invalid-slot", "match save 'slot' must be a safe filename id (max 64 chars)",
                      nlohmann::json{{"field", "slot"}}));
    }

    const auto projectIt = json.find("project");
    if (projectIt == json.end() || !projectIt->is_object()) {
        return std::unexpected(makeError("missing-required-field",
                                         "match save requires object 'project'",
                                         nlohmann::json{{"field", "project"}}));
    }
    if (const auto error =
            parseTextStringField(*projectIt, "name", 4096, false, save.projectName, "project.")) {
        return std::unexpected(*error);
    }
    if (const auto error = parseTextStringField(*projectIt, "version", 4096, false,
                                                save.projectVersion, "project.")) {
        return std::unexpected(*error);
    }
    if (const auto error =
            parseStringField(*projectIt, "hash", 64, false, save.projectHash, "project.")) {
        return std::unexpected(*error);
    }
    if (!core::hashFromHex(save.projectHash).has_value()) {
        return std::unexpected(makeError("invalid-type",
                                         "match save 'project.hash' must be a hex hash",
                                         nlohmann::json{{"field", "project.hash"}}));
    }

    const auto stageIt = json.find("campaign_stage");
    if (stageIt != json.end()) {
        if (!stageIt->is_string() || !isCleanLabel(stageIt->get<std::string>(), 64)) {
            return std::unexpected(
                makeError("invalid-type",
                          "match save 'campaign_stage' must be a non-empty single-line string",
                          nlohmann::json{{"field", "campaign_stage"}}));
        }
        save.campaignStageId = stageIt->get<std::string>();
    }

    const auto configIt = json.find("config");
    if (configIt == json.end()) {
        return std::unexpected(makeError("missing-required-field", "match save requires 'config'",
                                         nlohmann::json{{"field", "config"}}));
    }
    std::expected<duel::DuelConfig, core::ErrorRecord> config =
        std::unexpected(makeError("invalid-save", "match save config could not be validated",
                                  nlohmann::json{{"field", "config"}}));
    try {
        config = duel::DuelConfig::fromJSON(*configIt);
    } catch (const std::exception&) {
    }
    if (!config.has_value()) {
        auto error = config.error();
        if (error.code != "invalid-save") error.context["save_field"] = "config";
        return std::unexpected(error);
    }
    save.config = *config;

    const auto stateIt = json.find("state");
    if (stateIt == json.end()) {
        return std::unexpected(makeError("missing-required-field", "match save requires 'state'",
                                         nlohmann::json{{"field", "state"}}));
    }
    std::expected<duel::DuelState, core::ErrorRecord> state =
        std::unexpected(makeError("invalid-save", "match save state could not be validated",
                                  nlohmann::json{{"field", "state"}}));
    try {
        state = duel::DuelState::fromJSON(*stateIt);
    } catch (const std::exception&) {
    }
    if (!state.has_value()) {
        auto error = state.error();
        if (error.code != "invalid-save") error.context["save_field"] = "state";
        return std::unexpected(error);
    }
    save.duel = *state;

    const auto checksumIt = json.find("state_checksum");
    if (checksumIt == json.end() || !checksumIt->is_string()) {
        return std::unexpected(makeError("missing-required-field",
                                         "match save requires string 'state_checksum'",
                                         nlohmann::json{{"field", "state_checksum"}}));
    }
    const std::string storedChecksum = checksumIt->get<std::string>();
    if (storedChecksum.size() > 64 || !core::hashFromHex(storedChecksum).has_value()) {
        return std::unexpected(makeError("invalid-type",
                                         "match save 'state_checksum' must be a bounded hex hash",
                                         nlohmann::json{{"field", "state_checksum"}}));
    }
    const std::string expectedChecksum = duel::stateChecksumHex(save.duel);
    if (storedChecksum != expectedChecksum) {
        return std::unexpected(makeError("checksum-mismatch",
                                         "match save state checksum does not match the saved state",
                                         nlohmann::json{{"field", "state_checksum"},
                                                        {"stored", storedChecksum},
                                                        {"computed", expectedChecksum}}));
    }

    if (save.config.deckIds.size() != save.duel.players.size()) {
        return std::unexpected(
            makeError("invalid-save", "match save config deck count does not match saved players",
                      nlohmann::json{{"deck_ids", save.config.deckIds.size()},
                                     {"players", save.duel.players.size()}}));
    }
    if (save.duel.maxHp != static_cast<std::int32_t>(save.config.hp) ||
        save.duel.drawPerTurn != save.config.drawPerTurn ||
        save.duel.startingMana != save.config.startingMana ||
        save.duel.manaPerTurn != save.config.manaPerTurn ||
        save.duel.manaCap != save.config.manaCap) {
        return std::unexpected(makeError("invalid-save",
                                         "match save config does not match the saved duel state",
                                         nlohmann::json{{"field", "config"}}));
    }

    const auto logIt = json.find("log");
    if (logIt == json.end() || !logIt->is_array()) {
        return std::unexpected(makeError("missing-required-field",
                                         "match save requires array 'log'",
                                         nlohmann::json{{"field", "log"}}));
    }
    if (logIt->size() > kMaxMatchSaveLogEntries) {
        return std::unexpected(
            makeError("out-of-range",
                      "match save log exceeds the maximum of " +
                          std::to_string(kMaxMatchSaveLogEntries) + " entries",
                      nlohmann::json{{"field", "log"}, {"maximum", kMaxMatchSaveLogEntries}}));
    }
    if (save.duel.tickCount > static_cast<std::uint64_t>(logIt->size())) {
        return std::unexpected(
            makeError("invalid-log", "match save log has fewer entries than the saved tick count",
                      nlohmann::json{{"log", logIt->size()}, {"tick_count", save.duel.tickCount}}));
    }
    if (static_cast<std::uint64_t>(logIt->size()) != save.duel.tickCount) {
        return std::unexpected(
            makeError("invalid-log", "match save log entries must match the saved tick count",
                      nlohmann::json{{"log", logIt->size()}, {"tick_count", save.duel.tickCount}}));
    }
    save.log.reserve(std::min<std::size_t>(logIt->size(), 1024));
    std::size_t index = 0;
    for (const auto& item : *logIt) {
        std::expected<duel::ReplayEntry, core::ErrorRecord> entry =
            std::unexpected(makeError("invalid-log", "match save log entry could not be validated",
                                      nlohmann::json{{"log_index", index}}));
        try {
            entry = duel::ReplayEntry::fromJSON(item);
        } catch (const std::exception&) {
        }
        if (!entry.has_value()) {
            auto error = entry.error();
            error.context["log_index"] = index;
            return std::unexpected(error);
        }
        if (entry->tick != index + 1) {
            return std::unexpected(makeError(
                "invalid-log", "match save log entries must be numbered from tick 1 in order",
                nlohmann::json{{"log_index", index}, {"tick", entry->tick}}));
        }
        save.log.push_back(std::move(*entry));
        ++index;
    }
    return save;
}

// --- store -----------------------------------------------------------------

namespace {

std::expected<fs::path, core::ErrorRecord>
resolveStorePath(const fs::path& dataRoot, const fs::path& relative, bool allowMissing) {
    auto resolved = platform::resolveContainedPathNoFollow(dataRoot, relative, allowMissing);
    if (!resolved.has_value()) {
        const auto& error = resolved.error();
        return std::unexpected(
            makeError(error.code == "symlink" ? "symlink-not-allowed" : "path-error",
                      "invalid player data path: " + error.message,
                      nlohmann::json{{"relative", relative.generic_string()},
                                     {"platform_code", error.code},
                                     {"platform_message", error.message}}));
    }
    return *resolved;
}

bool isNotFoundError(const core::ErrorRecord& error) {
    return error.context.is_object() && error.context.value("platform_code", "") == "not-found";
}

}  // namespace

PlayerStore::PlayerStore(fs::path dataRoot, std::string projectName, std::string projectKey)
    : dataRoot_(std::move(dataRoot)), projectName_(std::move(projectName)),
      projectKey_(std::move(projectKey)) {}

std::expected<PlayerStore, core::ErrorRecord> PlayerStore::open(const fs::path& dataRoot,
                                                                const std::string& projectName) {
    if (dataRoot.empty()) {
        return std::unexpected(makeError("invalid-argument", "player data root must not be empty",
                                         nlohmann::json{{"field", "dataRoot"}}));
    }
    if (projectName.empty() || projectName.size() > 4096) {
        return std::unexpected(makeError("invalid-argument",
                                         "project name must be a non-empty string (max 4096 bytes)",
                                         nlohmann::json{{"field", "projectName"}}));
    }
    std::error_code error;
    const fs::path absolute = fs::absolute(dataRoot, error);
    if (error) {
        return std::unexpected(makeError("invalid-argument",
                                         "cannot resolve player data root: " + error.message(),
                                         nlohmann::json{{"path", dataRoot.string()}}));
    }
    const fs::path canonical = fs::weakly_canonical(absolute, error);
    if (error) {
        return std::unexpected(makeError("invalid-argument",
                                         "cannot canonicalize player data root: " + error.message(),
                                         nlohmann::json{{"path", dataRoot.string()}}));
    }
    return PlayerStore(canonical, projectName, projectKeyFor(projectName));
}

fs::path PlayerStore::profilePath() const {
    return dataRoot_ / "profiles" / (projectKey_ + ".json");
}

fs::path PlayerStore::savePath(const std::string& slot) const {
    if (!validSlot(slot)) return {};
    return dataRoot_ / "saves" / projectKey_ / (slot + ".json");
}

PlayerProfile PlayerStore::defaultProfile() const {
    PlayerProfile profile;
    profile.projectName = projectName_;
    return profile;
}

std::expected<PlayerProfile, core::ErrorRecord> PlayerStore::loadProfile() const {
    const fs::path relative = fs::path("profiles") / (projectKey_ + ".json");
    const fs::path file = profilePath();
    auto resolved = resolveStorePath(dataRoot_, relative, false);
    if (!resolved.has_value()) {
        if (isNotFoundError(resolved.error())) return defaultProfile();
        auto error = resolved.error();
        error.context["file"] = file.string();
        return std::unexpected(error);
    }
    auto json = readJsonBounded(*resolved, kMaxProfileBytes, "profile");
    if (!json.has_value()) {
        if (json.error().code == "not-found") return defaultProfile();
        auto error = json.error();
        error.context["file"] = file.string();
        return std::unexpected(error);
    }
    auto profile = PlayerProfile::fromJSON(*json);
    if (!profile.has_value()) {
        auto error = profile.error();
        error.context["file"] = file.string();
        return std::unexpected(error);
    }
    if (profile->projectName != projectName_) {
        return std::unexpected(makeError("project-mismatch",
                                         "player profile belongs to a different project",
                                         nlohmann::json{{"file", file.string()},
                                                        {"expected", projectName_},
                                                        {"actual", profile->projectName}}));
    }
    return profile;
}

std::expected<void, core::ErrorRecord>
PlayerStore::saveProfile(const PlayerProfile& profile) const {
    if (profile.projectName != projectName_) {
        return std::unexpected(
            makeError("project-mismatch", "player profile belongs to a different project",
                      nlohmann::json{{"expected", projectName_}, {"actual", profile.projectName}}));
    }
    auto normalized = PlayerProfile::fromJSON(profile.toJSON());
    if (!normalized.has_value()) return std::unexpected(normalized.error());
    const fs::path relative = fs::path("profiles") / (projectKey_ + ".json");
    auto resolved = resolveStorePath(dataRoot_, relative, true);
    if (!resolved.has_value()) return std::unexpected(resolved.error());
    return writeJsonBounded(*resolved, normalized->toJSON(), kMaxProfileBytes, "profile");
}

std::expected<void, core::ErrorRecord> PlayerStore::saveMatch(const MatchSave& save) const {
    if (!validSlot(save.slot)) {
        return std::unexpected(
            makeError("invalid-slot", "match save slot must be a safe filename id (max 64 chars)",
                      nlohmann::json{{"field", "slot"}}));
    }
    if (save.projectName != projectName_) {
        return std::unexpected(
            makeError("project-mismatch", "match save belongs to a different project",
                      nlohmann::json{{"expected", projectName_}, {"actual", save.projectName}}));
    }
    auto normalized = MatchSave::fromJSON(save.toJSON());
    if (!normalized.has_value()) return std::unexpected(normalized.error());
    const fs::path relative = fs::path("saves") / projectKey_ / (save.slot + ".json");
    auto resolved = resolveStorePath(dataRoot_, relative, true);
    if (!resolved.has_value()) return std::unexpected(resolved.error());
    return writeJsonBounded(*resolved, normalized->toJSON(), kMaxMatchSaveBytes, "save");
}

std::expected<MatchSave, core::ErrorRecord> PlayerStore::loadMatch(const std::string& slot) const {
    if (!validSlot(slot)) {
        return std::unexpected(
            makeError("invalid-slot", "match save slot must be a safe filename id (max 64 chars)",
                      nlohmann::json{{"field", "slot"}}));
    }
    const fs::path file = savePath(slot);
    const fs::path relative = fs::path("saves") / projectKey_ / (slot + ".json");
    auto resolved = resolveStorePath(dataRoot_, relative, false);
    if (!resolved.has_value()) {
        if (isNotFoundError(resolved.error())) {
            return std::unexpected(
                makeError("save-not-found", "match save does not exist",
                          nlohmann::json{{"file", file.string()}, {"slot", slot}}));
        }
        auto error = resolved.error();
        error.context["file"] = file.string();
        return std::unexpected(error);
    }
    auto json = readJsonBounded(*resolved, kMaxMatchSaveBytes, "save");
    if (!json.has_value()) {
        if (json.error().code == "not-found") {
            return std::unexpected(
                makeError("save-not-found", "match save does not exist",
                          nlohmann::json{{"file", file.string()}, {"slot", slot}}));
        }
        auto error = json.error();
        error.context["file"] = file.string();
        return std::unexpected(error);
    }
    auto save = MatchSave::fromJSON(*json);
    if (!save.has_value()) {
        auto error = save.error();
        error.context["file"] = file.string();
        return std::unexpected(error);
    }
    if (save->slot != slot) {
        return std::unexpected(makeError(
            "slot-mismatch", "match save file slot does not match the requested slot",
            nlohmann::json{{"file", file.string()}, {"expected", slot}, {"actual", save->slot}}));
    }
    if (save->projectName != projectName_) {
        return std::unexpected(makeError("project-mismatch",
                                         "match save belongs to a different project",
                                         nlohmann::json{{"file", file.string()},
                                                        {"expected", projectName_},
                                                        {"actual", save->projectName}}));
    }
    return save;
}

bool PlayerStore::hasMatch(const std::string& slot) const {
    if (!validSlot(slot)) return false;
    const fs::path relative = fs::path("saves") / projectKey_ / (slot + ".json");
    auto resolved = resolveStorePath(dataRoot_, relative, false);
    if (!resolved.has_value()) return false;
    std::error_code error;
    const fs::file_status status = fs::symlink_status(*resolved, error);
    return !error && fs::is_regular_file(status);
}

std::expected<void, core::ErrorRecord> PlayerStore::deleteMatch(const std::string& slot) const {
    if (!validSlot(slot)) {
        return std::unexpected(
            makeError("invalid-slot", "match save slot must be a safe filename id (max 64 chars)",
                      nlohmann::json{{"field", "slot"}}));
    }
    const fs::path relative = fs::path("saves") / projectKey_ / (slot + ".json");
    auto resolved = resolveStorePath(dataRoot_, relative, true);
    if (!resolved.has_value()) return std::unexpected(resolved.error());
    std::error_code error;
    fs::remove(*resolved, error);
    if (error) {
        return std::unexpected(makeError("save-write-error",
                                         "cannot delete match save: " + error.message(),
                                         nlohmann::json{{"file", savePath(slot).string()}}));
    }
    return {};
}

std::expected<fs::path, core::ErrorRecord> defaultPlayerDataRoot() {
    auto config = platform::userConfigDirectory("voyabon");
    if (!config.has_value()) {
        return std::unexpected(makeError(
            "directory-unavailable", "cannot resolve the per-user configuration directory",
            nlohmann::json{{"platform_code", config.error().code},
                           {"platform_message", config.error().message}}));
    }
    return *config / "player";
}

std::expected<fs::path, core::ErrorRecord> resolvePlayerDataRoot(const fs::path& projectRoot,
                                                                 const fs::path& dataRoot) {
    if (projectRoot.empty()) {
        return std::unexpected(makeError("invalid-argument", "project root must not be empty",
                                         nlohmann::json{{"field", "projectRoot"}}));
    }
    if (dataRoot.empty()) {
        return std::unexpected(makeError("invalid-argument", "player data root must not be empty",
                                         nlohmann::json{{"field", "dataRoot"}}));
    }
    std::error_code error;
    const fs::path absoluteProject = fs::absolute(projectRoot, error);
    if (error) {
        return std::unexpected(makeError("invalid-path",
                                         "cannot resolve project root: " + error.message(),
                                         nlohmann::json{{"path", projectRoot.string()}}));
    }
    const fs::path canonicalProject = fs::weakly_canonical(absoluteProject, error);
    if (error) {
        return std::unexpected(makeError("invalid-path",
                                         "cannot canonicalize project root: " + error.message(),
                                         nlohmann::json{{"path", projectRoot.string()}}));
    }
    const fs::path absoluteData = fs::absolute(dataRoot, error);
    if (error) {
        return std::unexpected(makeError("invalid-path",
                                         "cannot resolve player data root: " + error.message(),
                                         nlohmann::json{{"path", dataRoot.string()}}));
    }
    const fs::path canonicalData = fs::weakly_canonical(absoluteData, error);
    if (error) {
        return std::unexpected(makeError("invalid-path",
                                         "cannot canonicalize player data root: " + error.message(),
                                         nlohmann::json{{"path", dataRoot.string()}}));
    }
    if (platform::pathIsWithin(canonicalProject, canonicalData)) {
        return std::unexpected(
            makeError("data-root-inside-project",
                      "player data root must not equal or be inside the project/package directory",
                      nlohmann::json{{"project", canonicalProject.string()},
                                     {"data_root", canonicalData.string()}}));
    }
    return canonicalData;
}

}  // namespace voyabon::player

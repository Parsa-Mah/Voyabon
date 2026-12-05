// voyabon-duel - duel configuration loader + validation implementation.
#include "voyabon/duel_config.hpp"

#include <fstream>
#include <set>

#include <nlohmann/json.hpp>

namespace voyabon::duel {

namespace {

void addError(DuelConfigLoadResult& result, const std::string& code,
              const std::string& message, const std::filesystem::path& file,
              const std::string& field = "") {
    nlohmann::json context{{"file", file.string()}};
    if (!field.empty()) context["field"] = field;
    result.errors.emplace_back(core::ErrorRecord(code, message, std::move(context)));
}

std::optional<nlohmann::json> readJsonFile(const std::filesystem::path& file,
                                           DuelConfigLoadResult& result) {
    std::ifstream in(file);
    if (!in.is_open()) {
        addError(result, "read-error", "cannot open file", file);
        return std::nullopt;
    }
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    try {
        return nlohmann::json::parse(content);
    } catch (const std::exception& e) {
        addError(result, "invalid-json", std::string("invalid JSON: ") + e.what(), file);
        return std::nullopt;
    }
}

}  // namespace

nlohmann::json DuelConfig::toJSON() const {
    nlohmann::json json = nlohmann::json({});
    json["hp"] = hp;
    json["starting_hand"] = startingHand;
    json["draw_per_turn"] = drawPerTurn;
    json["starting_mana"] = startingMana;
    json["mana_per_turn"] = manaPerTurn;
    json["mana_cap"] = manaCap;
    json["deck_ids"] = nlohmann::json(deckIds);
    return json;
}

std::expected<DuelConfig, core::ErrorRecord> DuelConfig::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(core::ErrorRecord(
            "invalid-type", "duel config must be an object",
            nlohmann::json{{"expected", "object"}}));
    }

    auto hpIt = json.find("hp");
    if (hpIt == json.end() || !hpIt->is_number_integer() ||
        hpIt->get<std::int64_t>() < 1 ||
        static_cast<std::uint64_t>(hpIt->get<std::int64_t>()) > kMaxHp) {
        return std::unexpected(core::ErrorRecord(
            "missing-required-field",
            "duel config requires integer 'hp' in [1, " + std::to_string(kMaxHp) + "]",
            nlohmann::json{{"field", "hp"}}));
    }
    auto startingIt = json.find("starting_hand");
    if (startingIt == json.end() || !startingIt->is_number_integer() ||
        startingIt->get<std::int64_t>() < 0 ||
        static_cast<std::uint64_t>(startingIt->get<std::int64_t>()) > kMaxStartingHand) {
        return std::unexpected(core::ErrorRecord(
            "missing-required-field",
            "duel config requires integer 'starting_hand' in [0, " +
                std::to_string(kMaxStartingHand) + "]",
            nlohmann::json{{"field", "starting_hand"}}));
    }
    auto drawIt = json.find("draw_per_turn");
    if (drawIt == json.end() || !drawIt->is_number_integer() ||
        drawIt->get<std::int64_t>() < 0 ||
        static_cast<std::uint64_t>(drawIt->get<std::int64_t>()) > kMaxDrawPerTurn) {
        return std::unexpected(core::ErrorRecord(
            "missing-required-field",
            "duel config requires integer 'draw_per_turn' in [0, " +
                std::to_string(kMaxDrawPerTurn) + "]",
            nlohmann::json{{"field", "draw_per_turn"}}));
    }
    auto decksIt = json.find("deck_ids");
    if (decksIt == json.end() || !decksIt->is_array() || decksIt->empty()) {
        return std::unexpected(core::ErrorRecord(
            "missing-required-field", "duel config requires a non-empty array 'deck_ids'",
            nlohmann::json{{"field", "deck_ids"}}));
    }
    std::vector<std::string> deckIds;
    for (const auto& deckId : *decksIt) {
        if (!deckId.is_string() || deckId.get<std::string>().empty()) {
            return std::unexpected(core::ErrorRecord(
                "invalid-type", "deck_ids entries must be non-empty strings",
                nlohmann::json{{"field", "deck_ids"}}));
        }
        deckIds.push_back(deckId.get<std::string>());
    }

    DuelConfig config;
    config.hp = static_cast<std::uint32_t>(hpIt->get<std::int64_t>());
    config.startingHand = static_cast<std::uint32_t>(startingIt->get<std::int64_t>());
    config.drawPerTurn = static_cast<std::uint32_t>(drawIt->get<std::int64_t>());
    config.deckIds = std::move(deckIds);

    // Mana fields are optional (missing = defaults) so pre-Phase-2 duel.json
    // files keep loading, but they are range-checked when present.
    auto parseOptionalMana = [&](const char* field, std::uint32_t minValue,
                                 std::uint32_t& out) -> std::optional<core::ErrorRecord> {
        auto it = json.find(field);
        if (it == json.end()) return std::nullopt;
        if (!it->is_number_integer() || it->get<std::int64_t>() < 0 ||
            it->get<std::int64_t>() < static_cast<std::int64_t>(minValue) ||
            static_cast<std::uint64_t>(it->get<std::int64_t>()) > kMaxMana) {
            return core::ErrorRecord(
                "invalid-type",
                std::string("duel config '") + field + "' must be an integer in [" +
                    std::to_string(minValue) + ", " + std::to_string(kMaxMana) + "]",
                nlohmann::json{{"field", field}});
        }
        out = static_cast<std::uint32_t>(it->get<std::int64_t>());
        return std::nullopt;
    };
    if (auto error = parseOptionalMana("starting_mana", 0, config.startingMana)) {
        return std::unexpected(*error);
    }
    if (auto error = parseOptionalMana("mana_per_turn", 0, config.manaPerTurn)) {
        return std::unexpected(*error);
    }
    if (auto error = parseOptionalMana("mana_cap", 1, config.manaCap)) {
        return std::unexpected(*error);
    }
    return config;
}

bool duelLayerAcceptsEffect(const core::EffectRecord& effect) {
    if (effect.type != "damage") return false;
    auto amountIt = effect.payload.find("amount");
    if (amountIt == effect.payload.end() || !amountIt->is_number_integer() ||
        amountIt->get<std::int64_t>() < 1 || amountIt->get<std::int64_t>() > kMaxDamage) {
        return false;
    }
    return true;
}

std::vector<core::ErrorRecord> validateDuelConfig(const core::Project& project,
                                                const DuelConfig& config) {
    std::vector<core::ErrorRecord> errors;

    // Stat bounds (D-03). fromJSON enforces these for file-loaded configs;
    // this also protects programmatically constructed configs.
    if (config.hp < 1 || config.hp > kMaxHp) {
        errors.emplace_back(core::ErrorRecord(
            "out-of-range",
            "duel config 'hp' must be in [1, " + std::to_string(kMaxHp) + "]",
            nlohmann::json{{"field", "hp"}, {"value", config.hp}}));
    }
    if (config.startingHand > kMaxStartingHand) {
        errors.emplace_back(core::ErrorRecord(
            "out-of-range",
            "duel config 'starting_hand' must be <= " + std::to_string(kMaxStartingHand),
            nlohmann::json{{"field", "starting_hand"}, {"value", config.startingHand}}));
    }
    if (config.drawPerTurn > kMaxDrawPerTurn) {
        errors.emplace_back(core::ErrorRecord(
            "out-of-range",
            "duel config 'draw_per_turn' must be <= " + std::to_string(kMaxDrawPerTurn),
            nlohmann::json{{"field", "draw_per_turn"}, {"value", config.drawPerTurn}}));
    }
    if (config.startingMana > kMaxMana) {
        errors.emplace_back(core::ErrorRecord(
            "out-of-range",
            "duel config 'starting_mana' must be <= " + std::to_string(kMaxMana),
            nlohmann::json{{"field", "starting_mana"}, {"value", config.startingMana}}));
    }
    if (config.manaPerTurn > kMaxMana) {
        errors.emplace_back(core::ErrorRecord(
            "out-of-range",
            "duel config 'mana_per_turn' must be <= " + std::to_string(kMaxMana),
            nlohmann::json{{"field", "mana_per_turn"}, {"value", config.manaPerTurn}}));
    }
    if (config.manaCap < 1 || config.manaCap > kMaxMana) {
        errors.emplace_back(core::ErrorRecord(
            "out-of-range",
            "duel config 'mana_cap' must be in [1, " + std::to_string(kMaxMana) + "]",
            nlohmann::json{{"field", "mana_cap"}, {"value", config.manaCap}}));
    }

    // The duel layer is a 2-player game (EV-24).
    if (project.matchConfig.players != 2) {
        errors.emplace_back(core::ErrorRecord(
            "invalid-type",
            "the duel layer supports exactly 2 players (match_config.players = " +
                std::to_string(project.matchConfig.players) + ")",
            nlohmann::json{{"field", "players"}}));
    }
    if (config.deckIds.size() != static_cast<std::size_t>(project.matchConfig.players)) {
        errors.emplace_back(core::ErrorRecord(
            "invalid-type",
            "deck_ids must list exactly one deck per player (" +
                std::to_string(project.matchConfig.players) + " players)",
            nlohmann::json{{"field", "deck_ids"}}));
    }

    std::set<std::string> knownDeckIds;
    for (const auto& deck : project.decks) knownDeckIds.insert(deck.id);

    for (const auto& deckId : config.deckIds) {
        if (!knownDeckIds.count(deckId)) {
            errors.emplace_back(core::ErrorRecord(
                "unresolvable-reference",
                "duel config references unknown deck id: " + deckId,
                nlohmann::json{{"deck_id", deckId}}));
        }
    }

    // Check every card effect is interpretable by the duel layer, and that the
    // card's total damage cannot overflow int32 (D-02).
    for (const auto& card : project.cards) {
        std::int64_t totalDamage = 0;
        for (const auto& effect : card.effects) {
            if (!duelLayerAcceptsEffect(effect)) {
                if (effect.type != "damage") {
                    errors.emplace_back(core::ErrorRecord(
                        "unknown-effect-type",
                        "card '" + card.id + "' uses unsupported effect type '" +
                            effect.type + "'",
                        nlohmann::json{{"card_id", card.id}, {"effect_type", effect.type}}));
                } else {
                    errors.emplace_back(core::ErrorRecord(
                        "invalid-type",
                        "damage effect of card '" + card.id +
                            "' requires integer 'amount' in [1, " +
                            std::to_string(kMaxDamage) + "]",
                        nlohmann::json{{"card_id", card.id}, {"effect_type", "damage"}}));
                }
                continue;
            }
            totalDamage += effect.payload.at("amount").get<std::int64_t>();
        }
        if (totalDamage > kMaxDamage) {
            errors.emplace_back(core::ErrorRecord(
                "out-of-range",
                "card '" + card.id + "' total damage (" + std::to_string(totalDamage) +
                    ") exceeds the maximum of " + std::to_string(kMaxDamage),
                nlohmann::json{{"card_id", card.id}, {"total_damage", totalDamage},
                               {"max_damage", kMaxDamage}}));
        }
    }

    return errors;
}

DuelConfigLoadResult loadDuelConfig(const std::filesystem::path& path,
                                    const core::Project& project) {
    DuelConfigLoadResult result;

    if (!std::filesystem::exists(path) || !std::filesystem::is_regular_file(path)) {
        addError(result, "missing-duel-config", "duel.json does not exist", path);
        return result;
    }

    auto json = readJsonFile(path, result);
    if (!json.has_value()) return result;

    auto config = DuelConfig::fromJSON(*json);
    if (!config.has_value()) {
        addError(result, config.error().code, config.error().message, path,
                 config.error().context.value("field", std::string()));
        return result;
    }

    // Validate against the parsed project (deck assignment, effect interpretability).
    auto errors = validateDuelConfig(project, *config);
    for (auto& error : errors) {
        nlohmann::json context = error.context;
        context["file"] = path.string();
        result.errors.emplace_back(error.code, error.message, std::move(context));
    }

    if (result.errors.empty()) {
        result.valid = true;
        result.config = *config;
    }
    return result;
}

}  // namespace voyabon::duel

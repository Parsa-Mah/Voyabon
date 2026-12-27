// voyabon-duel - deterministic AI opponent policy parsing/names (Phase 17).
#include "voyabon/ai.hpp"

namespace voyabon::duel {

nlohmann::json AiPolicy::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["difficulty"] = aiDifficultyName(difficulty);
    json["personality"] = aiPersonalityName(personality);
    json["archetype"] = aiArchetypeName(archetype);
    return json;
}

std::expected<AiPolicy, core::ErrorRecord> AiPolicy::fromJSON(const nlohmann::json& json) {
    if (!json.is_object()) {
        return std::unexpected(core::ErrorRecord("invalid-type", "AI policy must be an object",
                                                 nlohmann::json{{"expected", "object"}}));
    }
    const auto readField =
        [&](const char* field,
            const char* allowed) -> std::expected<std::string, core::ErrorRecord> {
        const auto it = json.find(field);
        if (it == json.end()) {
            return std::unexpected(core::ErrorRecord(
                "missing-required-field", std::string("AI policy requires string '") + field + "'",
                nlohmann::json{{"field", field}}));
        }
        if (!it->is_string() || it->get<std::string>().empty()) {
            return std::unexpected(core::ErrorRecord("invalid-type",
                                                     std::string("AI policy '") + field +
                                                         "' must be a non-empty string (" +
                                                         allowed + ")",
                                                     nlohmann::json{{"field", field}}));
        }
        return it->get<std::string>();
    };

    AiPolicy policy;
    const auto difficulty = readField("difficulty", "easy|normal|hard");
    if (!difficulty.has_value()) return std::unexpected(difficulty.error());
    const auto parsedDifficulty = parseAiDifficultyName(*difficulty);
    if (!parsedDifficulty.has_value()) {
        return std::unexpected(core::ErrorRecord(
            "invalid-type", "AI policy 'difficulty' must be one of easy, normal, hard",
            nlohmann::json{{"field", "difficulty"}, {"value", *difficulty}}));
    }
    policy.difficulty = *parsedDifficulty;

    const auto personality = readField("personality", "aggressive|balanced|defensive");
    if (!personality.has_value()) return std::unexpected(personality.error());
    const auto parsedPersonality = parseAiPersonalityName(*personality);
    if (!parsedPersonality.has_value()) {
        return std::unexpected(core::ErrorRecord(
            "invalid-type",
            "AI policy 'personality' must be one of aggressive, balanced, defensive",
            nlohmann::json{{"field", "personality"}, {"value", *personality}}));
    }
    policy.personality = *parsedPersonality;

    const auto archetype = readField("archetype", "aggro|midrange|control");
    if (!archetype.has_value()) return std::unexpected(archetype.error());
    const auto parsedArchetype = parseAiArchetypeName(*archetype);
    if (!parsedArchetype.has_value()) {
        return std::unexpected(core::ErrorRecord(
            "invalid-type", "AI policy 'archetype' must be one of aggro, midrange, control",
            nlohmann::json{{"field", "archetype"}, {"value", *archetype}}));
    }
    policy.archetype = *parsedArchetype;
    return policy;
}

const char* aiDifficultyName(AiDifficulty difficulty) {
    switch (difficulty) {
        case AiDifficulty::Easy:
            return "easy";
        case AiDifficulty::Normal:
            return "normal";
        case AiDifficulty::Hard:
            return "hard";
    }
    return "normal";
}

const char* aiPersonalityName(AiPersonality personality) {
    switch (personality) {
        case AiPersonality::Aggressive:
            return "aggressive";
        case AiPersonality::Balanced:
            return "balanced";
        case AiPersonality::Defensive:
            return "defensive";
    }
    return "balanced";
}

const char* aiArchetypeName(AiArchetype archetype) {
    switch (archetype) {
        case AiArchetype::Aggro:
            return "aggro";
        case AiArchetype::Midrange:
            return "midrange";
        case AiArchetype::Control:
            return "control";
    }
    return "midrange";
}

std::optional<AiDifficulty> parseAiDifficultyName(const std::string& name) {
    if (name == "easy") return AiDifficulty::Easy;
    if (name == "normal") return AiDifficulty::Normal;
    if (name == "hard") return AiDifficulty::Hard;
    return std::nullopt;
}

std::optional<AiPersonality> parseAiPersonalityName(const std::string& name) {
    if (name == "aggressive") return AiPersonality::Aggressive;
    if (name == "balanced") return AiPersonality::Balanced;
    if (name == "defensive") return AiPersonality::Defensive;
    return std::nullopt;
}

std::optional<AiArchetype> parseAiArchetypeName(const std::string& name) {
    if (name == "aggro") return AiArchetype::Aggro;
    if (name == "midrange") return AiArchetype::Midrange;
    if (name == "control") return AiArchetype::Control;
    return std::nullopt;
}

}  // namespace voyabon::duel

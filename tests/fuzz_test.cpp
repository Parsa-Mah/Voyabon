// Deterministic mutation fuzz gate (Phase 3, Q-02 / EV-47).
//
// The gate is intentionally not coverage-guided: clang's libFuzzer is not part
// of the native toolchain, and the project gate must run with the same g++
// toolchain as everything else. Instead, every target gets a fixed seed and a
// fixed mutation budget, so a failing case is reproducible from the seed +
// iteration printed by SCOPED_TRACE. The same harness runs under ASan/UBSan
// and TSan, where memory errors are the main thing a fuzzer must catch.
//
// Targets:
//   - core JSON loaders: CardDefinition, EffectRecord
//   - duel JSON loader: DuelConfig
//   - DSL parser: compileCardSource
//   - MCP framing: McpServer::handleLine
//   - full project loader: core::loadProject over a mutated project tree
//   - vault envelope/recovery/sealed-object parsers
//   - sealed-project manifest parser
//   - code-like object view builder
//   - replay logs, eval suites/transcripts, skills, asset/template JSON,
//     and service response JSON (EV-124)
//
// Optional longer runs (same deterministic sequence):
//   VOYABON_FUZZ_SEED=123 VOYABON_FUZZ_ITERATIONS=5000 ./voyabon-fuzz-tests
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "mcp_http.hpp"
#include "object_view.hpp"
#include "project_seal.hpp"
#include "voyabon/api.hpp"
#include "voyabon/dsl.hpp"
#include "voyabon/duel_config.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/eval.hpp"
#include "voyabon/loader.hpp"
#include "voyabon/mcp.hpp"
#include "voyabon/replay.hpp"
#if defined(VOYABON_FUZZ_PLAYER)
#include "voyabon/player.hpp"
#endif
#include "voyabon/runtime/runtime.hpp"
#include "voyabon/runtime/scene_document.hpp"
#include "voyabon/skills.hpp"
#include "voyabon/types.hpp"
#include "voyabon/vault.hpp"

namespace {

namespace fs = std::filesystem;

constexpr std::uint64_t kDefaultSeed = 0x564f5941424f4eULL;  // "VOYABON"
constexpr int kDefaultIterations = 300;
constexpr std::size_t kMaxTextBytes = 4096;

struct FuzzConfig {
    std::uint64_t seed = kDefaultSeed;
    int iterations = kDefaultIterations;
};

FuzzConfig fuzzConfig() {
    FuzzConfig config;
    if (const char* value = std::getenv("VOYABON_FUZZ_SEED")) {
        char* end = nullptr;
        const auto parsed = std::strtoull(value, &end, 0);
        if (end != value && *end == '\0') config.seed = parsed;
    }
    if (const char* value = std::getenv("VOYABON_FUZZ_ITERATIONS")) {
        char* end = nullptr;
        const auto parsed = std::strtol(value, &end, 10);
        if (end != value && *end == '\0' && parsed > 0 && parsed <= 100'000) {
            config.iterations = static_cast<int>(parsed);
        }
    }
    return config;
}

const std::vector<std::string>& textTokens() {
    static const std::vector<std::string> tokens = {
        "{",
        "}",
        "[",
        "]",
        "\"",
        ":",
        ",",
        "\\",
        "/",
        "\n",
        "\r",
        "\t",
        " ",
        "null",
        "true",
        "false",
        "0",
        "-1",
        "1",
        "1e999",
        "2147483647",
        "9223372036854775807",
        "-9223372036854775808",
        "card",
        "cost",
        "effect",
        "damage",
        "heal",
        "draw",
        "trigger",
        "continuous",
        "condition",
        "keyword",
        "alt_cost",
        "ward",
        "lifesteal",
        "hexproof",
        "alternative_cost",
        "enemy",
        "self",
        "any",
        "payload",
        "amount",
        "target",
        "when",
        "subject",
        "effects",
        "stat",
        "timing",
        "instant",
        "sorcery",
        "card_played",
        "turn_start",
        "damage_taken",
        "pass",
        "stack",
        "priority_player",
        "passes",
        "turn_pending",
        "controller",
        "instance_id",
        "effect_index",
        "kind",
        "project",
        "cards",
        "decks",
        "jsonrpc",
        "2.0",
        "initialize",
        "tools/list",
        "tools/call",
        "id",
        "result",
        "error",
        "service_code",
        "message",
        "data",
        "format_version",
        "player_name",
        "quality_tier",
        "show_hud_hints",
        "opponent_ai",
        "difficulty",
        "personality",
        "archetype",
        "easy",
        "normal",
        "hard",
        "aggressive",
        "balanced",
        "defensive",
        "aggro",
        "midrange",
        "control",
        "completed_stages",
        "matches_played",
        "matches_won",
        "tutorial_completed",
        "progression",
        "decks",
        "state_checksum",
        "campaign_stage",
        "log",
        "tick",
        "card_id",
        "target_id",
        "alternative_cost",
        "18446744073709551615",
        "starting_unlocks",
        "stages",
        "opponent_deck",
        "player_deck",
        "rewards",
        "stage-1",
        "tasks",
        "transcripts",
        "calls",
        "tool",
        "arguments",
        "skill",
        "description",
        "allowed_tools",
        "required_tools",
        "expect_check_pass",
        std::string(1, '\0'),
        std::string("\xc3\x28", 2),  // invalid UTF-8: parsers must reject it
    };
    return tokens;
}

/// Small deterministic mutator. Not meant to be a smart grammar fuzzer; it
/// biases toward JSON/DSL/RPC punctuation and known keywords so mutations still
/// reach the validators instead of only failing at the first parse error.
class Mutator {
public:
    explicit Mutator(std::uint64_t seed) : rng_(seed) {}

    std::size_t index(std::size_t size) {
        return size == 0 ? 0 : static_cast<std::size_t>(rng_() % size);
    }

    bool oneIn(std::size_t n) { return n != 0 && rng_() % n == 0; }

    std::string text(std::string input, std::size_t maxBytes = kMaxTextBytes) {
        if (input.size() > maxBytes) input.resize(maxBytes);
        const int operations = 1 + static_cast<int>(index(12));
        for (int i = 0; i < operations; ++i) {
            switch (index(10)) {
                case 0:
                    if (!input.empty()) input[index(input.size())] = randomChar();
                    break;
                case 1:
                    if (input.size() < maxBytes) {
                        input.insert(index(input.size() + 1), randomToken());
                    }
                    break;
                case 2:
                    if (!input.empty()) {
                        const auto start = index(input.size());
                        const auto length = 1 + index(input.size() - start);
                        input.erase(start, length);
                    }
                    break;
                case 3:
                    if (!input.empty() && input.size() < maxBytes) {
                        const auto start = index(input.size());
                        const auto length = 1 + index(input.size() - start);
                        input.insert(index(input.size() + 1), input.substr(start, length));
                    }
                    break;
                case 4:
                    if (input.size() > 1) {
                        const auto first = index(input.size());
                        const auto second = index(input.size());
                        std::swap(input[first], input[second]);
                    }
                    break;
                case 5:
                    if (!input.empty()) input.resize(index(input.size()));
                    break;
                case 6:
                    if (input.size() < maxBytes) input += randomToken();
                    break;
                case 7:
                    if (!input.empty()) {
                        const auto start = index(input.size());
                        const auto length = 1 + index(input.size() - start);
                        input.replace(start, length, randomToken());
                    }
                    break;
                case 8:
                    if (!input.empty()) {
                        input[index(input.size())] ^= static_cast<char>(1u << index(8));
                    }
                    break;
                default:
                    if (input.size() < maxBytes) {
                        input.insert(index(input.size() + 1), oneIn(2) ? "\n" : "\t");
                    }
                    break;
            }
            if (input.size() > maxBytes) input.resize(maxBytes);
        }
        return input;
    }

    nlohmann::json jsonValue(nlohmann::json input) {
        const int operations = 1 + static_cast<int>(index(5));
        for (int i = 0; i < operations; ++i) {
            std::vector<nlohmann::json*> nodes;
            collect(&input, nodes, 0);
            if (nodes.empty()) break;
            auto* node = nodes[index(nodes.size())];
            switch (index(8)) {
                case 0:
                    *node = nullptr;
                    break;
                case 1:
                    *node = oneIn(2);
                    break;
                case 2:
                    *node = randomNumber();
                    break;
                case 3:
                    *node = randomString();
                    break;
                case 4:
                    if (node->is_object()) {
                        (*node)[randomKey()] = randomValue(0);
                    } else {
                        *node = randomValue(0);
                    }
                    break;
                case 5:
                    if (node->is_array()) {
                        node->push_back(randomValue(0));
                    } else {
                        *node = randomValue(0);
                    }
                    break;
                case 6:
                    if (node->is_object() && !node->empty()) {
                        node->erase(node->begin());
                    } else if (!node->is_null()) {
                        *node = nullptr;
                    }
                    break;
                default:
                    if (node->is_array() && !node->empty()) {
                        node->erase(node->begin() + static_cast<nlohmann::json::difference_type>(
                                                        index(node->size())));
                    } else if (node->is_object()) {
                        (*node)[randomKey()] = randomValue(0);
                    } else {
                        *node = randomString();
                    }
                    break;
            }
        }
        return input;
    }

private:
    void collect(nlohmann::json* node, std::vector<nlohmann::json*>& out, int depth) {
        if (out.size() >= 64 || depth > 6) return;
        out.push_back(node);
        if (node->is_object()) {
            for (auto& [key, value] : node->items()) {
                (void)key;
                collect(&value, out, depth + 1);
            }
        } else if (node->is_array()) {
            for (auto& value : *node)
                collect(&value, out, depth + 1);
        }
    }

    nlohmann::json randomValue(int depth) {
        if (depth >= 3) return randomScalar();
        switch (index(6)) {
            case 0:
                return randomScalar();
            case 1: {
                nlohmann::json array = nlohmann::json::array();
                const auto count = index(4);
                for (std::size_t i = 0; i < count; ++i)
                    array.push_back(randomValue(depth + 1));
                return array;
            }
            case 2: {
                nlohmann::json object = nlohmann::json::object();
                const auto count = index(4);
                for (std::size_t i = 0; i < count; ++i) {
                    object[randomKey()] = randomValue(depth + 1);
                }
                return object;
            }
            default:
                return randomScalar();
        }
    }

    nlohmann::json randomScalar() {
        switch (index(5)) {
            case 0:
                return nullptr;
            case 1:
                return oneIn(2);
            case 2:
                return randomNumber();
            case 3:
                return randomString();
            default:
                return randomString();
        }
    }

    nlohmann::json randomNumber() {
        static const std::vector<nlohmann::json> numbers = {
            0,
            -1,
            1,
            1'000'000,
            1'000'001,
            2'147'483'647,
            2'147'483'648LL,
            9'223'372'036'854'775'807LL,
            -9'223'372'036'854'775'807LL - 1,
            1.5,
            1e308,
        };
        return numbers[index(numbers.size())];
    }

    std::string randomString() {
        switch (index(6)) {
            case 0:
                return "";
            case 1:
                return "x";
            case 2:
                return "damage";
            case 3:
                return std::string(256, 'a');
            case 4:
                return std::string(1, '\x01');
            default:
                return "spark";
        }
    }

    std::string randomKey() {
        static const std::vector<std::string> keys = {
            "id",
            "name",
            "cost",
            "effects",
            "type",
            "payload",
            "amount",
            "target",
            "hp",
            "starting_hand",
            "draw_per_turn",
            "starting_mana",
            "mana_per_turn",
            "mana_cap",
            "deck_ids",
            "players",
            "max_ticks",
            "format_version",
            "opponent_ai",
            "difficulty",
            "personality",
            "archetype",
            "tutorial_completed",
            "__unknown",
        };
        return keys[index(keys.size())];
    }

    const std::string& randomToken() {
        const auto& tokens = textTokens();
        return tokens[index(tokens.size())];
    }

    char randomChar() {
        if (oneIn(3)) return static_cast<char>(rng_() & 0xFF);
        const auto& token = randomToken();
        if (token.empty()) return 'x';
        return token[index(token.size())];
    }

    std::mt19937_64 rng_;
};

nlohmann::json cardSeed() {
    return nlohmann::json{
        {"id", "spark"},
        {"name", "Spark"},
        {"cost", 1},
        {"timing", "instant"},
        {"alternative_cost", {{"type", "life"}, {"amount", 2}}},
        {"effects",
         nlohmann::json::array({
             nlohmann::json{{"type", "damage"}, {"payload", {{"amount", 2}, {"target", "enemy"}}}},
             nlohmann::json{{"type", "draw"}, {"payload", {{"amount", 1}}}},
             nlohmann::json{{"type", "trigger"},
                            {"payload",
                             {{"when", "turn_start"},
                              {"effects", nlohmann::json::array({nlohmann::json{
                                              {"type", "draw"}, {"payload", {{"amount", 1}}}}})}}}},
             nlohmann::json{{"type", "continuous"},
                            {"payload", {{"stat", "damage"}, {"amount", 1}, {"target", "enemy"}}}},
             nlohmann::json{
                 {"type", "condition"},
                 {"payload",
                  {{"check", "enemy_hp_at_most"},
                   {"value", 8},
                   {"effects", nlohmann::json::array({nlohmann::json{
                                   {"type", "damage"}, {"payload", {{"amount", 1}}}}})}}}},
             nlohmann::json{{"type", "keyword"}, {"payload", {{"name", "lifesteal"}}}},
         })},
    };
}

nlohmann::json effectSeed() {
    return nlohmann::json{{"type", "damage"}, {"payload", {{"amount", 2}, {"target", "enemy"}}}};
}

nlohmann::json duelSeed() {
    return nlohmann::json{
        {"hp", 20},
        {"starting_hand", 4},
        {"draw_per_turn", 1},
        {"starting_mana", 1},
        {"mana_per_turn", 1},
        {"mana_cap", 10},
        {"deck_ids", nlohmann::json::array({"aggro", "control"})},
    };
}

const std::vector<std::string>& dslSeeds() {
    static const std::vector<std::string> seeds = {
        "card spark\nname Spark\ncost 1\neffect damage 2 to enemy\n",
        "# comment\r\ncard mend\r\nname Mend\r\ncost 2\r\n"
        "effect heal 3 to self\r\neffect draw 1\r\n",
        "card insight\ncost 1\neffect draw 2 to self\neffect damage 1 to self\n",
        "card expressive\nkind entity\nhealth 4\ncost 3\nalt_cost life 2\n"
        "keyword ward 1\ncondition enemy_hp_at_most 8 damage 2 to enemy\n",
        "card ember_ward\ntiming instant\ncost 2\neffect damage 2 to enemy\n"
        "trigger card_played for enemy heal 1 to self\n"
        "trigger turn_start for any draw 1\n"
        "continuous damage +1 to enemy\n",
        "card\nname\ncost -1\neffect unknown 999999999999999999999 to nobody\n",
    };
    return seeds;
}

const std::vector<std::string>& mcpSeeds() {
    static const std::vector<std::string> seeds = {
        R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})",
        R"({"jsonrpc":"2.0","id":2,"method":"ping"})",
        R"({"jsonrpc":"2.0","id":3,"method":"tools/list"})",
        R"({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"get_project_schema","arguments":{"kind":"all"}}})",
        R"({"jsonrpc":"2.0","method":"notifications/initialized"})",
        R"({"jsonrpc":"2.0","id":5,"method":"tools/call","params":[]})",
        R"([{"jsonrpc":"2.0","id":6,"method":"ping"}])",
        R"({"jsonrpc":"2.0","id":{"nested":[1,2,3]},"method":"ping"})",
        R"({"jsonrpc":"2.0","id":7,"method":"bogus/method"})",
        "not-json",
        "",
    };
    return seeds;
}

const std::string& projectManifestSeed() {
    static const std::string seed = R"({"name":"Fuzz","version":"0.1.0"})";
    return seed;
}

const std::string& matchConfigSeed() {
    static const std::string seed = R"({"players":2,"max_ticks":100})";
    return seed;
}

const std::string& cardFileSeed() {
    static const std::string seed =
        R"({"id":"spark","name":"Spark","cost":1,"effects":[{"type":"damage","payload":{"amount":2,"target":"enemy"}}]})";
    return seed;
}

const std::string& deckFileSeed() {
    static const std::string seed = R"({"id":"aggro","cards":[{"card":"spark","quantity":4}]})";
    return seed;
}

nlohmann::json assetSidecarSeed() {
    return nlohmann::json{
        {"format_version", 1},
        {"id", "tiny"},
        {"kind", "image"},
        {"file", "assets/images/tiny.png"},
        {"content_hash", "0x0000000000000000"},
        {"bytes", 4},
        {"image", nlohmann::json{{"format", "png"}, {"width", 4}, {"height", 2}, {"channels", 4}}},
        {"source", "incoming/tiny.png"},
        {"license", "CC0"},
        {"tags", nlohmann::json::array({"ui"})},
    };
}

nlohmann::json templateSeed() {
    return nlohmann::json{
        {"format_version", 1},
        {"id", "standard"},
        {"name", "Standard"},
        {"canvas", nlohmann::json{{"width", 400}, {"height", 560}}},
        {"layers",
         nlohmann::json::array({nlohmann::json{
             {"id", "title"},
             {"kind", "title"},
             {"rect", nlohmann::json{{"x", 16}, {"y", 16}, {"width", 368}, {"height", 48}}},
             {"color", "#f0f0f0"},
             {"font_size", 28},
             {"align", "center"},
             {"text", "Card"},
         }})},
    };
}

const std::string& evalSuiteSeed() {
    static const std::string seed =
        R"({"format_version":1,"name":"fuzz-suite","version":"1.0","transcripts":"transcripts","tasks":[{"id":"task-1","skill":"card-design","prompt":"Do the task.","allowed_tools":["get_project_schema"],"required_tools":["get_project_schema"],"max_turns":4,"max_tokens":1000,"expect_check_pass":true}]})";
    return seed;
}

const std::string& evalTranscriptSeed() {
    static const std::string seed =
        R"({"format_version":1,"task":"task-1","model":"fuzz","tokens":100,"turns":2,"calls":[{"tool":"get_project_schema","arguments":{"kind":"card"},"result":{"valid":true}}],"check":{"ran":true,"ok":true}})";
    return seed;
}

const std::string& skillSeed() {
    static const std::string seed =
        "---\nname: fuzz-skill\ndescription: Fuzz skill.\nlicense: MIT\n"
        "allowed-tools: check_project\n---\n# Body\nInstructions.\n";
    return seed;
}

voyabon::core::Project replayProject() {
    voyabon::core::EffectRecord condition(
        "condition",
        nlohmann::json{
            {"check", "self_hp_at_most"},
            {"value", 100},
            {"effects", nlohmann::json::array(
                            {voyabon::core::EffectRecord("damage", nlohmann::json{{"amount", 2}})
                                 .toJSON()})}});
    voyabon::core::CardDefinition card(
        "spark", "Spark", 1,
        {condition, voyabon::core::EffectRecord("keyword", nlohmann::json{{"name", "lifesteal"}})});
    card.alternativeCost = nlohmann::json{{"type", "life"}, {"amount", 1}};
    voyabon::core::CardDefinition golem("golem", "Golem", 0, {});
    golem.kind = "entity";
    golem.health = 2;
    voyabon::core::CardDefinition lash(
        "lash", "Lash", 0,
        {voyabon::core::EffectRecord("damage",
                                     nlohmann::json{{"amount", 1}, {"target", "enemy_entity"}})});
    const std::vector<voyabon::core::Deck::Entry> mainCards{
        {"golem", 2}, {"spark", 3}, {"lash", 2}};
    const std::vector<voyabon::core::Deck::Entry> sideboard{{"golem", 1}};
    const voyabon::core::Deck deck1("deck-1", mainCards, sideboard);
    const voyabon::core::Deck deck2("deck-2", mainCards, sideboard);
    return voyabon::core::Project("Fuzz", "0.1.0", {card, golem, lash}, {2, 32}, {deck1, deck2});
}

voyabon::duel::DuelConfig replayConfig() {
    voyabon::duel::DuelConfig config;
    config.hp = 12;
    config.startingHand = 4;
    config.drawPerTurn = 1;
    config.startingMana = 0;
    config.manaPerTurn = 0;
    config.manaCap = 1;
    config.deckIds = {"deck-1", "deck-2"};
    return config;
}

void writeBytes(const fs::path& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

fs::path uniqueRootDir(const std::string& tag) {
    static int counter = 0;
    return fs::temp_directory_path() / ("voyabon-fuzz-" + std::to_string(++counter) + "-" + tag);
}

void writeBaseProject(const fs::path& root) {
    fs::create_directories(root / "cards");
    fs::create_directories(root / "decks");
    writeBytes(root / "project.json", projectManifestSeed());
    writeBytes(root / "match_config.json", matchConfigSeed());
    writeBytes(root / "cards" / "spark.json", cardFileSeed());
    writeBytes(root / "decks" / "aggro.json", deckFileSeed());
}

void expectSerializable(const nlohmann::json& json) {
    EXPECT_NO_THROW({
        const auto reparsed = nlohmann::json::parse(json.dump());
        EXPECT_TRUE(reparsed.is_object());
    });
}

void expectCardInvariants(const voyabon::core::CardDefinition& card) {
    EXPECT_FALSE(card.id.empty());
    EXPECT_FALSE(card.name.empty());
    EXPECT_GE(card.cost, 0);
    for (const auto& effect : card.effects) {
        EXPECT_FALSE(effect.type.empty());
        EXPECT_TRUE(effect.payload.is_object());
    }
    expectSerializable(card.toJSON());
}

void expectEffectInvariants(const voyabon::core::EffectRecord& effect) {
    EXPECT_FALSE(effect.type.empty());
    EXPECT_TRUE(effect.payload.is_object());
    expectSerializable(effect.toJSON());
}

}  // namespace

TEST(Fuzz, CardJsonLoader) {
    const auto config = fuzzConfig();
    Mutator mutator(config.seed);
    const auto seed = cardSeed();
    const auto seedText = seed.dump();

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(::testing::Message() << "seed=" << config.seed << " iteration=" << i);
        auto result = voyabon::core::CardDefinition::fromJSON(mutator.jsonValue(seed));
        if (result.has_value()) expectCardInvariants(*result);

        // Same budget through the text parser, so malformed JSON and duplicate
        // keys are exercised as well as valid-but-hostile values.
        const auto text = mutator.text(seedText);
        nlohmann::json parsed;
        try {
            parsed = nlohmann::json::parse(text);
        } catch (const nlohmann::json::exception&) {
            continue;
        }
        auto textResult = voyabon::core::CardDefinition::fromJSON(parsed);
        if (textResult.has_value()) expectCardInvariants(*textResult);
    }
}

TEST(Fuzz, EffectJsonLoader) {
    const auto config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x454646454354ULL);
    const auto seed = effectSeed();
    const auto seedText = seed.dump();

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(::testing::Message() << "seed=" << config.seed << " iteration=" << i);
        auto result = voyabon::core::EffectRecord::fromJSON(mutator.jsonValue(seed));
        if (result.has_value()) expectEffectInvariants(*result);

        const auto text = mutator.text(seedText);
        nlohmann::json parsed;
        try {
            parsed = nlohmann::json::parse(text);
        } catch (const nlohmann::json::exception&) {
            continue;
        }
        auto textResult = voyabon::core::EffectRecord::fromJSON(parsed);
        if (textResult.has_value()) expectEffectInvariants(*textResult);
    }
}

TEST(Fuzz, DuelConfigJsonLoader) {
    const auto config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x4455454cULL);
    const auto seed = duelSeed();
    const auto seedText = seed.dump();

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(::testing::Message() << "seed=" << config.seed << " iteration=" << i);
        auto result = voyabon::duel::DuelConfig::fromJSON(mutator.jsonValue(seed));
        if (result.has_value()) expectSerializable(result->toJSON());

        const auto text = mutator.text(seedText);
        nlohmann::json parsed;
        try {
            parsed = nlohmann::json::parse(text);
        } catch (const nlohmann::json::exception&) {
            continue;
        }
        auto textResult = voyabon::duel::DuelConfig::fromJSON(parsed);
        if (textResult.has_value()) expectSerializable(textResult->toJSON());
    }
}

TEST(Fuzz, DuelStateJson) {
    const FuzzConfig config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x53544154ULL);

    auto bolt = voyabon::core::CardDefinition(
        "bolt", "Bolt", 0, {voyabon::core::EffectRecord("damage", nlohmann::json{{"amount", 2}})});
    auto aegis = voyabon::core::CardDefinition(
        "aegis", "Aegis", 0, {voyabon::core::EffectRecord("heal", nlohmann::json{{"amount", 4}})});
    aegis.timing = "instant";
    voyabon::core::MatchConfig matchConfig{2, 32};
    voyabon::core::Project project("CardForge", "0.1.0", {bolt, aegis}, matchConfig,
                                   {voyabon::core::Deck("deck-1", {{"bolt", 4}}),
                                    voyabon::core::Deck("deck-2", {{"aegis", 4}})});
    voyabon::duel::DuelConfig duelConfig;
    duelConfig.hp = 10;
    duelConfig.startingHand = 1;
    duelConfig.drawPerTurn = 0;
    duelConfig.startingMana = 0;
    duelConfig.manaPerTurn = 0;
    duelConfig.manaCap = 1;
    duelConfig.deckIds = {"deck-1", "deck-2"};
    auto initial = voyabon::duel::createDuel(project, duelConfig);
    ASSERT_TRUE(initial.has_value());
    voyabon::duel::DuelAction play{voyabon::duel::DuelActionType::PlayCard,
                                   initial->players[0].hand.front().cardId,
                                   initial->players[0].hand.front().instanceId};
    auto stackState = voyabon::duel::applyAction(*initial, play, project);
    ASSERT_TRUE(stackState.has_value());
    // Include the P12.3 board/zone/target vocabulary in the mutation seed so
    // the state loader and checksum path exercise it under fuzzing.
    auto stateSeed = stackState->toJSON();
    stateSeed["players"][0]["board"] =
        nlohmann::json::array({{{"card_id", "bolt"}, {"health", 3}, {"instance_id", 999}}});
    stateSeed["players"][0]["graveyard"] =
        nlohmann::json::array({{{"card_id", "bolt"}, {"instance_id", 998}}});
    stateSeed["players"][0]["exile"] =
        nlohmann::json::array({{{"card_id", "bolt"}, {"instance_id", 997}}});
    stateSeed["players"][0]["discard"] =
        nlohmann::json::array({{{"card_id", "bolt"}, {"instance_id", 996}}});
    stateSeed["players"][0]["sideboard"] =
        nlohmann::json::array({{{"card_id", "bolt"}, {"instance_id", 995}}});
    stateSeed["stack"][0]["target_id"] = 999;
    const std::string seedText = stateSeed.dump();

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(::testing::Message() << "seed=" << config.seed << " iteration=" << i);
        const auto text = mutator.text(seedText);
        nlohmann::json parsed;
        try {
            parsed = nlohmann::json::parse(text);
        } catch (const nlohmann::json::exception&) {
            continue;
        }
        auto state = voyabon::duel::DuelState::fromJSON(parsed);
        if (!state.has_value()) {
            EXPECT_FALSE(state.error().message.empty());
            continue;
        }
        expectSerializable(state->toJSON());
        EXPECT_FALSE(voyabon::duel::stateChecksumHex(*state).empty());
        if (state->winner < 0 && !state->players.empty()) {
            auto action = voyabon::duel::chooseAction(*state, project);
            auto next = voyabon::duel::applyAction(*state, action, project);
            if (next.has_value()) expectSerializable(next->toJSON());
        }
    }
}

TEST(Fuzz, DslParser) {
    const auto config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x44534cULL);

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(::testing::Message() << "seed=" << config.seed << " iteration=" << i);
        const auto& seed = dslSeeds()[mutator.index(dslSeeds().size())];
        const auto source = mutator.text(seed);

        auto result = voyabon::dsl::compileCardSource(source, "fuzz.dsl");
        if (result.valid) {
            ASSERT_TRUE(result.card.has_value());
            expectCardInvariants(*result.card);
        } else {
            EXPECT_TRUE(result.errors.size() > 0);
        }
        expectSerializable(result.toJSON());
    }
}

TEST(Fuzz, McpFraming) {
    const auto config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x4d4350ULL);

    voyabon::mcp::McpConfig mcpConfig;
    mcpConfig.auditLogPath.clear();
    mcpConfig.allowWrite = false;
    mcpConfig.maxMessageBytes = 8192;
    mcpConfig.allowedTools = {"get_project_schema"};
    voyabon::mcp::McpServer server(mcpConfig);
    voyabon::mcp::registerDefaultTools(server);

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(::testing::Message() << "seed=" << config.seed << " iteration=" << i);
        const auto& seed = mcpSeeds()[mutator.index(mcpSeeds().size())];
        const auto line = mutator.text(seed, mcpConfig.maxMessageBytes);
        auto response = server.handleLine(line);
        if (!response.has_value()) continue;

        ASSERT_TRUE(response->is_object());
        EXPECT_EQ((*response)["jsonrpc"].get<std::string>(), "2.0");
        EXPECT_TRUE(response->contains("id"));
        const bool hasResult = response->contains("result");
        const bool hasError = response->contains("error");
        EXPECT_NE(hasResult, hasError);
        EXPECT_NO_THROW(response->dump());
    }

    // Explicit oversized path: the bounded reader marks the line, and the
    // server must answer with a size parse error rather than parsing it.
    auto oversized = server.handleLine(std::string(mcpConfig.maxMessageBytes + 1, 'x'),
                                       /*oversized=*/true);
    ASSERT_TRUE(oversized.has_value());
    EXPECT_EQ((*oversized)["error"]["code"].get<int>(), -32700);
    EXPECT_NE((*oversized)["error"]["message"].get<std::string>().find("exceeds"),
              std::string::npos);
}

TEST(Fuzz, ProjectLoader) {
    const auto config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x50524f4aULL);
    const auto root = uniqueRootDir("project");
    writeBaseProject(root);

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(::testing::Message() << "seed=" << config.seed << " iteration=" << i);
        writeBaseProject(root);

        // Mutate exactly one file per iteration against a valid base tree.
        switch (mutator.index(4)) {
            case 0:
                writeBytes(root / "project.json", mutator.text(projectManifestSeed()));
                break;
            case 1:
                writeBytes(root / "match_config.json", mutator.text(matchConfigSeed()));
                break;
            case 2:
                writeBytes(root / "cards" / "spark.json", mutator.text(cardFileSeed()));
                break;
            default:
                writeBytes(root / "decks" / "aggro.json", mutator.text(deckFileSeed()));
                break;
        }

        auto result = voyabon::core::loadProject(root);
        if (result.valid) {
            ASSERT_TRUE(result.project.has_value());
            EXPECT_TRUE(result.errors.empty());
        } else {
            EXPECT_FALSE(result.project.has_value());
            EXPECT_FALSE(result.errors.empty());
        }
    }

    std::error_code error;
    fs::remove_all(root, error);
}

TEST(Fuzz, HttpRequestParser) {
    const FuzzConfig config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x48545450ULL);
    const std::string seed =
        "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\n"
        "Accept: application/json\r\nContent-Length: 2\r\n\r\n{}";
    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(testing::Message() << "seed=" << config.seed << " iteration=" << i);
        const std::string raw = mutator.text(seed);
        auto parsed = voyabon::service::detail::parseHttpRequest(raw, 1024 * 1024);
        if (!parsed.has_value()) continue;
        EXPECT_FALSE(parsed->method.empty());
        EXPECT_FALSE(parsed->path.empty());
        EXPECT_LE(parsed->body.size(), 1024 * 1024);
    }
}

TEST(Fuzz, VaultKeyEnvelope) {
    const FuzzConfig config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x5641554c54ULL);
    const voyabon::vault::KdfParams params{1, 8ull * 1024 * 1024, 1};
    auto created =
        voyabon::vault::createKeyEnvelopeWithRecovery("project-1", "fuzz passphrase", params);
    ASSERT_TRUE(created.has_value()) << created.error().message;
    const std::string seed = created->envelope.toJSON().dump();

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(testing::Message() << "seed=" << config.seed << " iteration=" << i);
        const std::string text = mutator.text(seed);
        nlohmann::json parsed;
        try {
            parsed = nlohmann::json::parse(text);
        } catch (const nlohmann::json::exception&) {
            continue;
        }
        auto result = voyabon::vault::KeyEnvelope::fromJSON(parsed);
        if (!result.has_value()) continue;
        const auto serialized = result->toJSON();
        EXPECT_NO_THROW((void)serialized.dump());
        auto reparsed = voyabon::vault::KeyEnvelope::fromJSON(serialized);
        EXPECT_TRUE(reparsed.has_value());
    }
}

TEST(Fuzz, VaultSealedObject) {
    const FuzzConfig config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x5345414cULL);
    auto project = voyabon::vault::generateProjectKey();
    ASSERT_TRUE(project.has_value()) << project.error().message;
    const voyabon::vault::ObjectContext context{"project-1", "cards/fuzz.json", "etag-1"};
    const std::vector<std::uint8_t> plaintext{'s', 'e', 'a', 'l', 'e', 'd'};
    auto sealed = voyabon::vault::sealObject(*project, context, plaintext);
    ASSERT_TRUE(sealed.has_value()) << sealed.error().message;
    const std::string seed(reinterpret_cast<const char*>(sealed->data()), sealed->size());

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(testing::Message() << "seed=" << config.seed << " iteration=" << i);
        const std::string text = mutator.text(seed);
        const std::vector<std::uint8_t> bytes(text.begin(), text.end());
        auto opened = voyabon::vault::openObject(*project, context, bytes);
        if (opened.has_value()) {
            EXPECT_EQ(*opened, plaintext);
        }
    }
}

TEST(Fuzz, VaultRecoveryCode) {
    const FuzzConfig config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x5245434fULL);
    const voyabon::vault::KdfParams params{1, 8ull * 1024 * 1024, 1};
    auto created =
        voyabon::vault::createKeyEnvelopeWithRecovery("project-1", "fuzz passphrase", params);
    ASSERT_TRUE(created.has_value()) << created.error().message;
    const std::string seed = created->recoveryCode;

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(testing::Message() << "seed=" << config.seed << " iteration=" << i);
        const std::string text = mutator.text(seed);
        auto decoded = voyabon::vault::decodeRecoveryCode("project-1", text);
        if (!decoded.has_value()) continue;
        auto project = voyabon::vault::unlockProjectKeyWithRecovery(created->envelope, text);
        if (project.has_value()) EXPECT_TRUE(project->valid());
    }
}

TEST(Fuzz, VaultRecoveryShare) {
    const FuzzConfig config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x53484152ULL);
    const voyabon::vault::KdfParams params{1, 8ull * 1024 * 1024, 1};
    auto created =
        voyabon::vault::createKeyEnvelopeWithRecovery("project-1", "fuzz passphrase", params);
    ASSERT_TRUE(created.has_value()) << created.error().message;
    auto project = voyabon::vault::unlockProjectKey(created->envelope, "fuzz passphrase");
    ASSERT_TRUE(project.has_value()) << project.error().message;
    auto material = voyabon::vault::createRecoveryShares("project-1", *project);
    ASSERT_TRUE(material.has_value()) << material.error().message;
    auto envelope = created->envelope;
    envelope.recovery = material->wrap;
    const std::string seed = material->shares.front();

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(testing::Message() << "seed=" << config.seed << " iteration=" << i);
        const std::string text = mutator.text(seed);
        const std::array<std::string, 2> pair{text, material->shares[1]};
        auto unlocked = voyabon::vault::unlockProjectKeyWithRecoveryShares(envelope, pair);
        if (unlocked.has_value()) EXPECT_TRUE(unlocked->valid());
    }
}

TEST(Fuzz, SealedProjectManifest) {
    const FuzzConfig config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x5345414cULL);
    voyabon::service::detail::SealedProjectState state;
    state.sealed = true;
    state.projectId = "proj_fuzz";
    state.totalBytes = 6;
    state.objects.push_back(voyabon::service::detail::SealedProjectEntry{
        "cards/fuzz.json", 6, "0x0123456789abcdef", "0xfedcba9876543210"});
    const std::string seed = state.toJSON().dump();

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(testing::Message() << "seed=" << config.seed << " iteration=" << i);
        const std::string text = mutator.text(seed);
        auto parsed = voyabon::service::detail::parseSealedProjectManifest("proj_fuzz", text);
        if (!parsed.has_value()) continue;
        EXPECT_EQ(parsed->projectId, "proj_fuzz");
        const std::string serialized = parsed->toJSON().dump();
        auto reparsed =
            voyabon::service::detail::parseSealedProjectManifest("proj_fuzz", serialized);
        EXPECT_TRUE(reparsed.has_value());
    }
}

TEST(Fuzz, ObjectView) {
    const FuzzConfig config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x56494557ULL);
    const std::string seed = R"({"id":"fuzz","name":"Fuzz","cost":1,
                                 "effects":[{"type":"damage","payload":{"amount":2}}]})";

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(testing::Message() << "seed=" << config.seed << " iteration=" << i);
        const std::string text = mutator.text(seed);
        std::vector<std::uint8_t> bytes(text.begin(), text.end());
        auto view = voyabon::service::detail::buildObjectView("cards/fuzz.json", "0x0",
                                                              std::span<const std::uint8_t>(bytes));
        ASSERT_TRUE(view.has_value());
        if (view->json) {
            EXPECT_FALSE(view->text.empty());
            EXPECT_FALSE(view->canonical.empty());
        }
    }
}

TEST(Fuzz, ReplayLogs) {
    const FuzzConfig config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x5245504cULL);
    const auto project = replayProject();
    const auto duelConfig = replayConfig();
    const auto root = uniqueRootDir("replay");
    fs::create_directories(root);
    const fs::path seedPath = root / "seed.jsonl";
    const fs::path mutatedPath = root / "mutated.jsonl";
    auto outcome = voyabon::replay::archiveMatch(project, duelConfig, seedPath);
    ASSERT_TRUE(outcome.summary.ok);
    std::ifstream in(seedPath, std::ios::binary);
    const std::string seedText((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
    ASSERT_FALSE(seedText.empty());

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(testing::Message() << "seed=" << config.seed << " iteration=" << i);
        writeBytes(mutatedPath, mutator.text(seedText));
        auto events = voyabon::replay::readLog(mutatedPath);
        if (!events.has_value()) {
            EXPECT_FALSE(events.error().message.empty());
            continue;
        }
        auto matches = voyabon::replay::listMatches(*events);
        if (!matches.has_value()) {
            EXPECT_FALSE(matches.error().message.empty());
            continue;
        }
        if (matches->empty()) continue;
        const auto& first = matches->front();
        const std::uint64_t tick = std::min<std::uint64_t>(first.endTick, 2);
        auto state = voyabon::replay::seekTo(*events, project, first.matchId, tick);
        if (state.has_value()) expectSerializable(state->toJSON());
        auto diagnosis = voyabon::replay::verifyReplayChecksums(*events, project, first.matchId);
        if (diagnosis.has_value() && !diagnosis->ok) {
            EXPECT_FALSE(diagnosis->reason.empty());
        }
    }

    std::error_code error;
    fs::remove_all(root, error);
}

TEST(Fuzz, EvalSuitesAndTranscripts) {
    const FuzzConfig config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x4556414cULL);
    const auto root = uniqueRootDir("eval");
    fs::create_directories(root);
    const fs::path suitePath = root / "suite.json";
    const fs::path transcriptPath = root / "transcript.json";

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(testing::Message() << "seed=" << config.seed << " iteration=" << i);
        writeBytes(suitePath, mutator.text(evalSuiteSeed()));
        auto suite = voyabon::eval::Suite::load(suitePath);
        if (suite.has_value()) {
            EXPECT_FALSE(suite->name.empty());
            EXPECT_FALSE(suite->tasks.empty());
            for (const auto& task : suite->tasks) {
                EXPECT_FALSE(task.id.empty());
                EXPECT_FALSE(task.prompt.empty());
            }
        } else {
            EXPECT_FALSE(suite.error().code.empty());
        }

        writeBytes(transcriptPath, mutator.text(evalTranscriptSeed()));
        auto transcript = voyabon::eval::Transcript::load(transcriptPath);
        if (transcript.has_value()) {
            for (const auto& call : transcript->calls) {
                EXPECT_FALSE(call.tool.empty());
                EXPECT_TRUE(call.arguments.is_object() || call.arguments.is_null());
            }
        } else {
            EXPECT_FALSE(transcript.error().code.empty());
        }
    }

    std::error_code error;
    fs::remove_all(root, error);
}

TEST(Fuzz, SkillsParser) {
    const FuzzConfig config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x534b494cULL);
    const auto root = uniqueRootDir("skills");
    fs::create_directories(root / "fuzz-skill");

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(testing::Message() << "seed=" << config.seed << " iteration=" << i);
        writeBytes(root / "fuzz-skill" / "SKILL.md", mutator.text(skillSeed()));
        auto catalog = voyabon::skills::Catalog::load({voyabon::skills::SkillRoot{root, "fuzz"}});
        if (catalog.has_value()) {
            for (const auto& skill : catalog->skills()) {
                EXPECT_FALSE(skill.name.empty());
                EXPECT_FALSE(skill.description.empty());
                expectSerializable(skill.toJSON(true));
            }
            auto reference = catalog->readReference("fuzz-skill", mutator.text("notes.md", 64));
            if (reference.has_value()) {
                EXPECT_LE(reference->size(), voyabon::skills::kMaxReferenceBytes);
            }
        } else {
            EXPECT_FALSE(catalog.error().code.empty());
        }
    }

    std::error_code error;
    fs::remove_all(root, error);
}

TEST(Fuzz, AssetAndTemplateJson) {
    const FuzzConfig config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x4153534554ULL);
    const auto assetSeed = assetSidecarSeed();
    const auto templateSeedJson = templateSeed();

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(testing::Message() << "seed=" << config.seed << " iteration=" << i);
        auto asset = voyabon::api::Asset::fromJSON(mutator.jsonValue(assetSeed));
        if (asset.has_value()) {
            EXPECT_FALSE(asset->id.empty());
            EXPECT_GT(asset->bytes, 0u);
            expectSerializable(asset->toJSON());
        }
        auto cardTemplate =
            voyabon::api::CardTemplate::fromJSON(mutator.jsonValue(templateSeedJson));
        if (cardTemplate.has_value()) {
            EXPECT_FALSE(cardTemplate->id.empty());
            EXPECT_FALSE(cardTemplate->name.empty());
            EXPECT_LE(cardTemplate->layers.size(), voyabon::api::kMaxTemplateLayers);
            expectSerializable(cardTemplate->toJSON());
        }
    }
}

TEST(Fuzz, ServiceResponseJson) {
    const FuzzConfig config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x5253504fULL);
    const nlohmann::json resultSeed{
        {"jsonrpc", "2.0"}, {"id", 1}, {"result", {{"valid", true}, {"project", "Fuzz"}}}};
    const nlohmann::json errorSeed{{"jsonrpc", "2.0"},
                                   {"id", 1},
                                   {"error",
                                    {{"code", -32600},
                                     {"message", "invalid request"},
                                     {"data", {{"service_code", "invalid-request"}}}}}};

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(testing::Message() << "seed=" << config.seed << " iteration=" << i);
        const auto& seed = mutator.index(2) == 0 ? resultSeed : errorSeed;
        auto parsed = voyabon::service::detail::interpretServiceResponse(mutator.jsonValue(seed),
                                                                         nlohmann::json(1));
        if (parsed.has_value()) {
            EXPECT_NO_THROW({
                const auto reparsed = nlohmann::json::parse(parsed->dump());
                EXPECT_EQ(reparsed, *parsed);
            });
        } else {
            EXPECT_FALSE(parsed.error().serviceCode.empty());
            EXPECT_FALSE(parsed.error().message.empty());
        }
    }
}

TEST(Fuzz, CampaignJsonLoader) {
    const auto config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x43414d50ULL);
    const auto root = uniqueRootDir("campaign");
    writeBaseProject(root);
    const std::string seed =
        R"({"format_version":1,"starting_unlocks":{"cards":["spark"],"decks":["aggro"]},"stages":[{"id":"stage-1","name":"Stage One","opponent_deck":"aggro","rewards":{"cards":["spark"],"decks":["aggro"]}}]})";
    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(::testing::Message() << "seed=" << config.seed << " iteration=" << i);
        writeBytes(root / "campaign.json", mutator.text(seed));
        const auto session = voyabon::duel::loadProjectSession(root);
        ASSERT_TRUE(session.coreValid);
        ASSERT_TRUE(session.hasCampaign);
        if (session.campaignValid) {
            ASSERT_TRUE(session.campaign.has_value());
            EXPECT_TRUE(session.campaignErrors.empty());
            EXPECT_NO_THROW(session.campaign->toJSON().dump());
        } else {
            EXPECT_FALSE(session.campaign.has_value());
            EXPECT_FALSE(session.campaignErrors.empty());
        }
    }
    std::error_code error;
    fs::remove_all(root, error);
}

TEST(Fuzz, RuntimeSceneAndPrefabDocuments) {
    const auto config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x52554e54494d45ULL);
    const std::string sceneSeed =
        R"({"format_version":1,"id":"main","name":"Main","entities":[{"id":"root","components":{"transform":{"position":{"x":"1.0000","y":"2.0000"},"rotation":"0.2500","scale":{"x":"1.0000","y":"1.0000"}},"quad":{"size":{"x":"16.0000","y":"16.0000"},"color":"#ffffff","layer":1}}}],"prefab_instances":[{"id":"c1","prefab":"crate","parent":"root","overrides":[{"entity":"root","path":"/quad/color","value":"#00ff00"}]}]})";
    const std::string prefabSeed =
        R"({"format_version":1,"id":"crate","name":"Crate","entities":[{"id":"root","components":{"quad":{"size":{"x":"8.0000","y":"8.0000"}}}},{"id":"body","parent":"root","components":{"transform":{"position":{"x":"4.0000","y":"0.0000"}}}}]})";
    const auto parseText = [](const std::string& text) -> std::optional<nlohmann::json> {
        try {
            return nlohmann::json::parse(text);
        } catch (const std::exception&) {
            return std::nullopt;
        }
    };
    auto crate = voyabon::runtime::PrefabDocument::fromJSON(nlohmann::json::parse(prefabSeed));
    ASSERT_TRUE(crate.has_value());

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(::testing::Message() << "seed=" << config.seed << " iteration=" << i);
        if (i % 2 == 0) {
            auto jsonValue = parseText(mutator.text(sceneSeed, 8192));
            if (jsonValue.has_value()) {
                auto parsed = voyabon::runtime::SceneDocument::fromJSON(*jsonValue);
                if (parsed.has_value()) {
                    const std::string dumped = parsed->dump();
                    auto reparsed =
                        voyabon::runtime::SceneDocument::fromJSON(nlohmann::json::parse(dumped));
                    ASSERT_TRUE(reparsed.has_value());
                    EXPECT_EQ(reparsed->dump(), dumped);
                    const voyabon::runtime::PrefabLookup lookup =
                        [&crate](const std::string& id) -> const voyabon::runtime::PrefabDocument* {
                        return id == crate->id ? &*crate : nullptr;
                    };
                    auto references = voyabon::runtime::validateSceneReferences(*parsed, lookup);
                    auto expanded = voyabon::runtime::expandScene(*parsed, lookup);
                    ASSERT_EQ(references.has_value(), expanded.has_value());
                    if (expanded.has_value()) {
                        auto runtime =
                            voyabon::runtime::SceneRuntime::fromScene(*parsed, lookup, 7);
                        if (runtime.has_value()) {
                            voyabon::runtime::InputFrame input;
                            ASSERT_TRUE(runtime->step(input).has_value());
                            auto snapshot = runtime->snapshot();
                            EXPECT_TRUE(snapshot.has_value());
                            EXPECT_NE(runtime->stateChecksum(), 0ULL);
                        }
                    }
                } else {
                    EXPECT_FALSE(parsed.error().empty());
                }
            }
        } else {
            auto jsonValue = parseText(mutator.text(prefabSeed, 8192));
            if (jsonValue.has_value()) {
                auto parsed = voyabon::runtime::PrefabDocument::fromJSON(*jsonValue);
                if (parsed.has_value()) {
                    const std::string dumped = parsed->dump();
                    auto reparsed =
                        voyabon::runtime::PrefabDocument::fromJSON(nlohmann::json::parse(dumped));
                    ASSERT_TRUE(reparsed.has_value());
                    EXPECT_EQ(reparsed->dump(), dumped);
                    const nlohmann::json sceneJson = {
                        {"format_version", 1},
                        {"id", "main"},
                        {"name", "Main"},
                        {"entities", nlohmann::json::array()},
                        {"prefab_instances", nlohmann::json::array({nlohmann::json{
                                                 {"id", "inst"}, {"prefab", parsed->id}}})}};
                    auto scene = voyabon::runtime::SceneDocument::fromJSON(sceneJson);
                    ASSERT_TRUE(scene.has_value());
                    const voyabon::runtime::PrefabLookup lookup =
                        [&parsed](
                            const std::string& id) -> const voyabon::runtime::PrefabDocument* {
                        return id == parsed->id ? &*parsed : nullptr;
                    };
                    auto expanded = voyabon::runtime::expandScene(*scene, lookup);
                    if (expanded.has_value()) {
                        auto runtime = voyabon::runtime::SceneRuntime::fromScene(*scene, lookup, 9);
                        if (runtime.has_value()) {
                            voyabon::runtime::InputFrame input;
                            ASSERT_TRUE(runtime->step(input).has_value());
                            EXPECT_TRUE(runtime->snapshot().has_value());
                        }
                    }
                } else {
                    EXPECT_FALSE(parsed.error().empty());
                }
            }
        }
    }
}

TEST(Fuzz, RuntimeM8b1DocumentsSystemsAndAudio) {
    const auto config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x4d38423100000001ULL);
    const std::string spriteSeed =
        R"({"format_version":1,"id":"hero","name":"Hero","image":"art","source":{"x":0,"y":0,"width":16,"height":16},"pivot":{"x":"0.5000","y":"0.5000"},"pixels_per_unit":"8.0000"})";
    const std::string atlasSeed =
        R"({"format_version":1,"id":"world","name":"World","page_size":{"width":64,"height":64},"max_pages":2,"padding":2,"extrusion":1,"sprites":["hero"]})";
    const std::string animationSeed =
        R"({"format_version":1,"id":"walk","name":"Walk","loop":"loop","frames":[{"sprite":"hero","duration_ticks":2,"event":"step"},{"sprite":"hero","duration_ticks":1}]})";
    const std::string sceneSeed =
        R"({"format_version":1,"id":"main","name":"Main","entities":[{"id":"hero","components":{"transform":{"position":{"x":"0.0000","y":"0.0000"}},"collider":{"shape":"box","half_extents":{"x":"1.0000","y":"1.0000"}},"body":{"motion":"dynamic","velocity":{"x":"0.0000","y":"0.5000"}},"sprite":{"sprite":"hero"},"animation":{"animation":"walk"},"audio_source":{"clip":"music","volume":"0.5000"}}},{"id":"map","components":{"tilemap":{"width":1,"height":1,"tile_size":{"x":"1.0000","y":"1.0000"},"tile_sprites":["hero"],"tiles":[1]}}},{"id":"fx","components":{"particles":{"max_particles":4,"burst_count":2,"lifetime_ticks":5,"speed_min":"0.0000","speed_max":"1.0000","size_start":"0.5000","size_end":"1.0000"}}}]})";
    const auto parseText = [](const std::string& text) -> std::optional<nlohmann::json> {
        try {
            return nlohmann::json::parse(text);
        } catch (const std::exception&) {
            return std::nullopt;
        }
    };
    const auto validSprite =
        voyabon::runtime::SpriteDocument::fromJSON(nlohmann::json::parse(spriteSeed));
    ASSERT_TRUE(validSprite.has_value());
    const auto validAnimation =
        voyabon::runtime::AnimationDocument::fromJSON(nlohmann::json::parse(animationSeed));
    ASSERT_TRUE(validAnimation.has_value());

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(::testing::Message() << "seed=" << config.seed << " iteration=" << i);
        if (i % 4 == 0) {
            auto jsonValue = parseText(mutator.text(spriteSeed, 8192));
            if (jsonValue.has_value()) {
                auto parsed = voyabon::runtime::SpriteDocument::fromJSON(*jsonValue);
                if (parsed.has_value()) {
                    const std::string dumped = parsed->dump();
                    auto reparsed =
                        voyabon::runtime::SpriteDocument::fromJSON(nlohmann::json::parse(dumped));
                    ASSERT_TRUE(reparsed.has_value());
                    EXPECT_EQ(reparsed->dump(), dumped);
                    const voyabon::runtime::SpriteLookup lookup =
                        [&parsed](
                            const std::string& id) -> const voyabon::runtime::SpriteDocument* {
                        return id == parsed->id ? &*parsed : nullptr;
                    };
                    auto atlas =
                        voyabon::runtime::AtlasDocument::fromJSON(nlohmann::json::parse(atlasSeed));
                    ASSERT_TRUE(atlas.has_value());
                    auto packed = voyabon::runtime::packAtlas(*atlas, lookup);
                    if (packed.has_value()) {
                        EXPECT_FALSE(voyabon::runtime::atlasCachePath(*atlas, *packed).empty());
                    }
                } else {
                    EXPECT_FALSE(parsed.error().empty());
                }
            }
        } else if (i % 4 == 1) {
            auto jsonValue = parseText(mutator.text(atlasSeed, 8192));
            if (jsonValue.has_value()) {
                auto parsed = voyabon::runtime::AtlasDocument::fromJSON(*jsonValue);
                if (parsed.has_value()) {
                    const std::string dumped = parsed->dump();
                    auto reparsed =
                        voyabon::runtime::AtlasDocument::fromJSON(nlohmann::json::parse(dumped));
                    ASSERT_TRUE(reparsed.has_value());
                    EXPECT_EQ(reparsed->dump(), dumped);
                    const voyabon::runtime::SpriteLookup lookup =
                        [&validSprite](
                            const std::string& id) -> const voyabon::runtime::SpriteDocument* {
                        return id == validSprite->id ? &*validSprite : nullptr;
                    };
                    (void)voyabon::runtime::validateAtlasReferences(*parsed, lookup);
                    (void)voyabon::runtime::packAtlas(*parsed, lookup);
                } else {
                    EXPECT_FALSE(parsed.error().empty());
                }
            }
        } else if (i % 4 == 2) {
            auto jsonValue = parseText(mutator.text(animationSeed, 8192));
            if (jsonValue.has_value()) {
                auto parsed = voyabon::runtime::AnimationDocument::fromJSON(*jsonValue);
                if (parsed.has_value()) {
                    const std::string dumped = parsed->dump();
                    auto reparsed = voyabon::runtime::AnimationDocument::fromJSON(
                        nlohmann::json::parse(dumped));
                    ASSERT_TRUE(reparsed.has_value());
                    EXPECT_EQ(reparsed->dump(), dumped);
                    const voyabon::runtime::SpriteLookup lookup =
                        [&validSprite](
                            const std::string& id) -> const voyabon::runtime::SpriteDocument* {
                        return id == validSprite->id ? &*validSprite : nullptr;
                    };
                    (void)voyabon::runtime::validateAnimationReferences(*parsed, lookup);
                } else {
                    EXPECT_FALSE(parsed.error().empty());
                }
            }
        } else {
            auto jsonValue = parseText(mutator.text(sceneSeed, 16384));
            if (jsonValue.has_value()) {
                auto parsed = voyabon::runtime::SceneDocument::fromJSON(*jsonValue);
                if (parsed.has_value()) {
                    const std::string dumped = parsed->dump();
                    auto reparsed =
                        voyabon::runtime::SceneDocument::fromJSON(nlohmann::json::parse(dumped));
                    ASSERT_TRUE(reparsed.has_value());
                    EXPECT_EQ(reparsed->dump(), dumped);
                    voyabon::runtime::RuntimeAssets assets;
                    assets.sprites.push_back(*validSprite);
                    assets.animations.push_back(*validAnimation);
                    const voyabon::runtime::PrefabLookup noPrefabs =
                        [](const std::string&) -> const voyabon::runtime::PrefabDocument* {
                        return nullptr;
                    };
                    auto runtime =
                        voyabon::runtime::SceneRuntime::fromScene(*parsed, noPrefabs, 3, &assets);
                    if (runtime.has_value()) {
                        voyabon::runtime::InputFrame input;
                        (void)runtime->step(input);
                        auto snapshot = runtime->snapshot();
                        if (snapshot.has_value()) {
                            for (const auto& item : snapshot->items) {
                                (void)item;
                            }
                        }
                        voyabon::runtime::NullAudioBackend backend;
                        for (const auto& command : runtime->takeAudioCommands()) {
                            (void)backend.submit(command);
                        }
                        EXPECT_NE(runtime->stateChecksum(), 0ULL);
                    } else {
                        EXPECT_FALSE(runtime.error().empty());
                    }
                } else {
                    EXPECT_FALSE(parsed.error().empty());
                }
            }
        }
    }
}

#if defined(VOYABON_FUZZ_PLAYER)
TEST(Fuzz, PlayerPersistenceJson) {
    const auto config = fuzzConfig();
    Mutator mutator(config.seed ^ 0x50524f46ULL);
    const voyabon::core::Project project = replayProject();
    const voyabon::duel::DuelConfig duelConfig = replayConfig();
    voyabon::player::PlayerState state;
    ASSERT_TRUE(voyabon::player::beginMatch(state, project, duelConfig, 17));
    auto save = voyabon::player::captureMatchSave(state, "autosave");
    ASSERT_TRUE(save.has_value()) << save.error().toJSON().dump();
    const nlohmann::json saveSeed = save->toJSON();

    voyabon::player::PlayerProfile profile;
    profile.projectName = "Fuzz";
    profile.playerName = "Ada";
    profile.settings.opponentAi = voyabon::duel::AiPolicy{voyabon::duel::AiDifficulty::Easy,
                                                          voyabon::duel::AiPersonality::Aggressive,
                                                          voyabon::duel::AiArchetype::Aggro};
    profile.playerDeckId = "deck-1";
    profile.opponentDeckId = "deck-2";
    profile.completedStages = {"stage-1"};
    profile.matchesPlayed = 2;
    profile.matchesWon = 1;
    profile.tutorialCompleted = true;
    const nlohmann::json profileSeed = profile.toJSON();

    const auto parseText = [](const std::string& text) -> std::optional<nlohmann::json> {
        try {
            return nlohmann::json::parse(text);
        } catch (const std::exception&) {
            return std::nullopt;
        }
    };

    for (int i = 0; i < config.iterations; ++i) {
        SCOPED_TRACE(::testing::Message() << "seed=" << config.seed << " iteration=" << i);
        if (i % 2 == 0) {
            auto profileJson = parseText(mutator.text(profileSeed.dump(), 4096));
            if (profileJson.has_value()) {
                auto parsed = voyabon::player::PlayerProfile::fromJSON(*profileJson);
                if (parsed.has_value()) {
                    EXPECT_LE(parsed->matchesWon, parsed->matchesPlayed);
                    EXPECT_NO_THROW((void)parsed->toJSON().dump());
                }
            }
        } else {
            auto parsed = voyabon::player::PlayerProfile::fromJSON(mutator.jsonValue(profileSeed));
            if (parsed.has_value()) {
                EXPECT_LE(parsed->matchesWon, parsed->matchesPlayed);
                EXPECT_NO_THROW((void)parsed->toJSON().dump());
            }
        }

        if (i % 2 == 1) {
            auto saveJson = parseText(mutator.text(saveSeed.dump(), 16384));
            if (saveJson.has_value()) {
                auto parsedSave = voyabon::player::MatchSave::fromJSON(*saveJson);
                if (parsedSave.has_value()) {
                    EXPECT_NO_THROW((void)parsedSave->toJSON().dump());
                }
            }
        } else {
            auto parsedSave = voyabon::player::MatchSave::fromJSON(mutator.jsonValue(saveSeed));
            if (parsedSave.has_value()) {
                EXPECT_NO_THROW((void)parsedSave->toJSON().dump());
            }
        }
    }
}
#endif

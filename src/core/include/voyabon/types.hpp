// voyabon-core - data-oriented state model (flat, JSON-serializable).
// No ECS framework yet - cards, players, hands and boards are plain structs.
// No floats anywhere in game state; every value is integer-backed.
// Serialization must be byte-identical across runs: no timestamps, no random
// ordering, stable key order (nlohmann::json sorts object keys alphabetically).
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/error_record.hpp"

namespace voyabon::core {

/// Structured effect record - game-defined payload under a "type" key.
/// Core only guarantees: type is a non-empty string; the payload is an object.
/// Game semantics (e.g. "damage") are defined by the game layer, not the core.
struct EffectRecord {
    std::string type;
    nlohmann::json payload;  // arbitrary JSON object (game-defined)

    EffectRecord() : payload(nlohmann::json({})) {}
    EffectRecord(std::string type_in, nlohmann::json payload_in = nlohmann::json({}))
        : type(std::move(type_in)), payload(std::move(payload_in)) {}

    nlohmann::json toJSON() const;
    static std::expected<EffectRecord, ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// Optional visual bindings for a card: a reusable template plus one art asset.
/// Visual data stays separate from gameplay data; assets are referenced by
/// stable id, never by file path. An empty visual object is omitted from JSON.
struct CardVisual {
    std::string templateId;    // visual template document id
    std::string artAssetId;    // imported image asset id
    nlohmann::json overrides;  // template-specific overrides (object)

    CardVisual() : overrides(nlohmann::json::object()) {}

    bool empty() const;
    nlohmann::json toJSON() const;
    static std::expected<CardVisual, ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// Hard cap on a card's top-level effect records (API, MCP, schema, and duel
/// effect validation all enforce the same bound).
inline constexpr std::size_t kMaxCardEffects = 64;

/// Static card definition (a card type, not a playable instance).
struct CardDefinition {
    std::string id;
    std::string name;
    std::int32_t cost;  // whole-number cost (>= 0)
    std::vector<EffectRecord> effects;
    CardVisual visual;
    /// Optional game-defined card timing. The core stores the string
    /// generically; the CardForge duel layer interprets "sorcery" (default,
    /// omitted from canonical JSON) and "instant".
    std::string timing = "sorcery";
    /// Optional game-defined card kind. The core stores the string generically;
    /// the CardForge duel layer interprets "spell" (default, omitted from
    /// canonical JSON) and "entity" (a card that enters the board with health).
    std::string kind = "spell";
    /// Optional game-defined health for entity cards (0 = absent/none).
    std::int32_t health = 0;
    /// Optional game-defined alternative cost object (empty = none). The core
    /// stores the object generically; the CardForge duel layer interprets
    /// {"type":"life"|"discard","amount":N}. Omitted from canonical JSON when
    /// empty so legacy card JSON/ETags stay byte-identical.
    nlohmann::json alternativeCost = nlohmann::json::object();

    CardDefinition() = default;
    CardDefinition(std::string id_in, std::string name_in, std::int32_t cost_in,
                   std::vector<EffectRecord> effects_in = {}, CardVisual visual_in = {},
                   std::string timing_in = "sorcery", std::string kind_in = "spell",
                   std::int32_t health_in = 0,
                   nlohmann::json alternative_cost_in = nlohmann::json::object())
        : id(std::move(id_in)), name(std::move(name_in)), cost(cost_in),
          effects(std::move(effects_in)), visual(std::move(visual_in)),
          timing(std::move(timing_in)), kind(std::move(kind_in)), health(health_in),
          alternativeCost(std::move(alternative_cost_in)) {}

    nlohmann::json toJSON() const;
    static std::expected<CardDefinition, ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// A playable card instance (a card in hand or on the board).
/// instanceId is deterministic (assigned sequentially by the engine).
struct CardInstance {
    std::uint32_t instanceId;
    std::string cardId;

    CardInstance() : instanceId(0) {}
    CardInstance(std::uint32_t instanceId_in, std::string cardId_in)
        : instanceId(instanceId_in), cardId(std::move(cardId_in)) {}

    nlohmann::json toJSON() const;
    static std::expected<CardInstance, ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// A player: identity + hand. Minimal by design - game-specific fields (HP,
/// turn model, ...) are deferred to the game layer (EV-08).
struct Player {
    std::string id;
    std::vector<CardInstance> hand;

    Player() = default;
    explicit Player(std::string id_in) : id(std::move(id_in)) {}

    nlohmann::json toJSON() const;
    static std::expected<Player, ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// The deterministic engine state. Every observable moment corresponds to a
/// tick count (fixed-step loop).
struct EngineState {
    std::uint64_t tickCount;
    std::uint64_t seedHash;  // hash of deck contents (immutable session input)
    std::vector<Player> players;
    std::vector<CardInstance> board;

    EngineState() : tickCount(0), seedHash(0) {}
    EngineState(std::uint64_t tickCount_in, std::uint64_t seedHash_in,
                std::vector<Player> players_in, std::vector<CardInstance> board_in)
        : tickCount(tickCount_in), seedHash(seedHash_in), players(std::move(players_in)),
          board(std::move(board_in)) {}

    nlohmann::json toJSON() const;
    static std::expected<EngineState, ErrorRecord> fromJSON(const nlohmann::json& json);
};

}  // namespace voyabon::core

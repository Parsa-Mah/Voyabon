// voyabon-api - typed service layer for Voyabon clients (post-v1.0 Phase 1).
//
// One mutation and query surface shared by CLI, MCP, and (from Phase 2) the
// editor. The API owns validation and atomic writes; adapters own transport
// framing and tool-specific argument parsing. Every operation returns
// structured errors, never raw exceptions.
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/agent.hpp"
#include "voyabon/dsl.hpp"
#include "voyabon/duel_config.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/error_record.hpp"
#include "voyabon/project.hpp"
#include "voyabon/project_session.hpp"
#include "voyabon/replay.hpp"

namespace voyabon::api {

/// One or more structured errors returned by an API operation.
struct ApiError {
    std::vector<core::ErrorRecord> errors;

    ApiError() = default;
    explicit ApiError(core::ErrorRecord error);
    explicit ApiError(std::vector<core::ErrorRecord> errorList);

    bool empty() const { return errors.empty(); }
    const core::ErrorRecord* first() const;
    std::string firstMessage() const;
    nlohmann::json toJSON() const;

    static ApiError fromSession(const duel::ProjectSession& session);
    static ApiError make(std::string code, std::string message,
                         nlohmann::json context = nlohmann::json::object());
};

template <typename T> using Result = std::expected<T, ApiError>;

/// Compact project description used by clients and schema output.
struct ProjectSummary {
    std::string path;
    std::string name;
    std::string version;
    std::size_t cards = 0;
    std::size_t decks = 0;
    bool hasDuel = false;
    bool valid = false;
    std::vector<core::ErrorRecord> errors;

    nlohmann::json toJSON() const;
};

/// A card plus its identity/version metadata.
struct CardView {
    core::CardDefinition card;
    std::string etag;  // content hash of canonical card JSON
    std::filesystem::path file;

    nlohmann::json toJSON() const;
};

/// A deck plus its identity/version metadata.
struct DeckView {
    core::Deck deck;
    std::string etag;  // content hash of canonical deck JSON
    std::filesystem::path file;

    nlohmann::json toJSON() const;
};

/// Typed client for one project directory. Construction is cheap; each
/// operation loads the current project from disk so external edits are seen.
class Client {
public:
    explicit Client(std::filesystem::path projectPath);

    const std::filesystem::path& projectPath() const { return projectPath_; }

    // --- project ---------------------------------------------------------

    /// Load and validate the project (core, then duel.json when present).
    duel::ProjectSession load() const;

    /// Summary plus validation errors. Never fails because the project is
    /// invalid; callers inspect `valid`/`errors`.
    ProjectSummary inspect() const;

    /// Inspect and fail with the project's structured errors when invalid.
    Result<ProjectSummary> requireValid() const;

    /// Export JSON Schema for a project kind, or the API manifest for "api".
    Result<nlohmann::json> schema(const std::string& kind = "all") const;

    // --- cards -----------------------------------------------------------

    Result<std::vector<CardView>> listCards() const;
    Result<CardView> getCard(const std::string& id) const;
    Result<CardView> createCard(const core::CardDefinition& card);
    Result<CardView> updateCard(const core::CardDefinition& card,
                                const std::optional<std::string>& expectedEtag = std::nullopt);
    Result<CardView> addEffect(const std::string& cardId, const core::EffectRecord& effect);
    Result<void> deleteCard(const std::string& id, bool force = false,
                            const std::optional<std::string>& expectedEtag = std::nullopt);

    // --- decks -----------------------------------------------------------

    Result<std::vector<DeckView>> listDecks() const;
    Result<DeckView> getDeck(const std::string& id) const;
    Result<DeckView> updateDeck(const core::Deck& deck,
                                const std::optional<std::string>& expectedEtag = std::nullopt);

    // --- authoring, checking, simulation --------------------------------

    Result<dsl::ProjectCompileResult> compile() const;
    Result<agent::CheckReport> check(const agent::CheckOptions& options = {}) const;

    Result<duel::DuelSummary> run() const;
    Result<replay::SimulationResult>
    simulate(std::uint32_t matches, std::uint32_t jobs = 0,
             std::optional<std::uint64_t> seedHashOverride = std::nullopt,
             std::optional<std::filesystem::path> logPath = std::nullopt) const;
    Result<replay::ArchiveOutcome>
    archive(const std::filesystem::path& logPath,
            std::optional<std::uint64_t> seedHashOverride = std::nullopt,
            std::uint64_t checkpointInterval = replay::kDefaultCheckpointInterval) const;
    Result<duel::DuelState> replay(const std::filesystem::path& logPath, const std::string& matchId,
                                   std::uint64_t tick) const;

    /// Machine-readable API manifest: method names, permissions, and object
    /// schema references. Consumers generate clients and MCP adapters from it.
    static nlohmann::json describe();

private:
    std::filesystem::path projectPath_;
};

/// Shared safe card-id predicate (also used by MCP/GUI adapters).
bool isValidCardId(const std::string& id);

/// Canonical JSON for a deck file (kept identical to the loader's shape).
nlohmann::json deckToJSON(const core::Deck& deck);

/// Content hash used as an ETag for canonical JSON.
std::string contentEtag(const nlohmann::json& json);

}  // namespace voyabon::api

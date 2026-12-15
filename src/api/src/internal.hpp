// voyabon-api - internal helpers shared by the service implementation files.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/api.hpp"
#include "voyabon/project_session.hpp"

namespace voyabon::api::detail {

/// Load and require a valid project; returns the session or structured errors.
Result<duel::ProjectSession> requireSession(const std::filesystem::path& projectPath);

/// Require a valid project with a duel config (for run/simulate/archive).
Result<duel::ProjectSession> requireDuelSession(const std::filesystem::path& projectPath,
                                                const std::string& operation);

/// Require a project whose core+duel validation passes after a write.
Result<duel::ProjectSession> requireProjectValid(const std::filesystem::path& projectPath,
                                                 const std::string& whatHappened);

/// Find a card by id in a loaded project.
const core::CardDefinition* findCard(const core::Project& project, const std::string& id);

/// Find a deck by id in a loaded project.
const core::Deck* findDeck(const core::Project& project, const std::string& id);

/// Find the deck source file by the JSON `id` (filename is not authoritative).
Result<std::filesystem::path> findDeckFile(const std::filesystem::path& projectPath,
                                           const std::string& deckId);

/// Find the card source file by the JSON `id` (filename is not authoritative).
Result<std::filesystem::path> findCardFile(const std::filesystem::path& projectPath,
                                           const std::string& cardId);

/// Validate a card draft against the core shape and, when a duel config is
/// present, the duel effect parser. Card ids must be filename-safe.
Result<void> validateCard(const core::CardDefinition& card, const duel::DuelConfig* config);

/// Validate a deck draft against the loaded project.
Result<void> validateDeck(const core::Deck& deck, const core::Project& project);

/// Atomic write: temp file in the target directory, flush, rename.
Result<void> writeFileAtomic(const std::filesystem::path& path, const std::string& text);

/// ETag mismatch error.
ApiError versionMismatch(const std::string& expected, const std::string& actual);

/// Path-safety checks for ids that name files.
bool isSafeFileId(const std::string& id);

/// Structured invalid-card-id error shared by card operations.
ApiError invalidCardId(const std::string& id);

/// JSON Schema 2020-12 for an asset metadata sidecar.
nlohmann::json assetFileSchema();

/// JSON Schema 2020-12 for a card visual template.
nlohmann::json templateFileSchema();

}  // namespace voyabon::api::detail

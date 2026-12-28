// voyabon-api - typed service layer for Voyabon clients (post-v1.0 Phase 1).
//
// One mutation and query surface shared by CLI, MCP, and (from Phase 2) the
// editor. The API owns validation and atomic writes; adapters own transport
// framing and tool-specific argument parsing. Every operation returns
// structured errors, never raw exceptions.
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/agent.hpp"
#include "voyabon/balance.hpp"
#include "voyabon/card_template.hpp"
#include "voyabon/dsl.hpp"
#include "voyabon/duel_config.hpp"
#include "voyabon/duel_state.hpp"
#include "voyabon/error_record.hpp"
#include "voyabon/formats.hpp"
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

/// One conflict found by a three-way JSON merge, reported with a JSON Pointer.
struct JsonMergeConflict {
    std::string path;    // JSON Pointer; "" is the document root
    std::string reason;  // both-modified | both-added | delete-modify | type-mismatch |
                         // array-conflict
    nlohmann::json base;
    nlohmann::json local;
    nlohmann::json remote;
    bool basePresent = true;
    bool localPresent = true;
    bool remotePresent = true;

    nlohmann::json toJSON() const;
};

struct JsonMergeOptions {
    std::size_t maxConflicts = 100;
    std::size_t maxDepth = 64;
};

/// Deterministic three-way merge of JSON documents. Objects merge per key;
/// arrays are atomic (one side's array is used when the other side is
/// unchanged). `merged` is best-effort when conflicts exist and prefers the
/// local side, so callers must check `clean` before applying it.
struct JsonMergeResult {
    bool clean = true;
    bool truncated = false;
    nlohmann::json merged;
    std::vector<JsonMergeConflict> conflicts;

    nlohmann::json toJSON() const;
};

Result<JsonMergeResult> mergeJsonDocuments(const nlohmann::json& base,
                                           const nlohmann::json& local,
                                           const nlohmann::json& remote,
                                           const JsonMergeOptions& options = {});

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
    std::string etag;  // non-cryptographic FNV-1a 64 content hash of canonical card JSON
    std::filesystem::path file;

    nlohmann::json toJSON() const;
};

/// A deck plus its identity/version metadata.
struct DeckView {
    core::Deck deck;
    std::string etag;  // non-cryptographic FNV-1a 64 content hash of canonical deck JSON
    std::filesystem::path file;

    nlohmann::json toJSON() const;
};

/// Asset kinds supported by the Phase 3 pipeline. Frames and icons are images;
/// sprites/audio are deferred to the 2D phase.
enum class AssetKind { Image, Font };

const char* assetKindName(AssetKind kind);
std::optional<AssetKind> assetKindFromString(const std::string& text);

/// Decoded image properties recorded at import time.
struct AssetImageInfo {
    std::string format;  // normalized extension: png, jpeg, bmp, gif, tga
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t channels = 0;

    nlohmann::json toJSON() const;
};

/// Read-only inspection of a prospective import source. This is the same
/// validation and probing path used by importAsset(), exposed so approval
/// previews and UIs can describe a write before it happens.
struct AssetSourceInspection {
    std::string id;
    AssetKind kind = AssetKind::Image;
    std::filesystem::path file;  // project-relative target path
    std::string format;          // normalized image format or font extension
    std::string contentHash;
    std::uint64_t bytes = 0;
    std::optional<AssetImageInfo> image;

    nlohmann::json toJSON() const;
};

/// One imported asset. Binary content lives under `assets/<kind>/<id>.<ext>`;
/// the sidecar `<file>.meta.json` is authoritative for identity and metadata.
/// References from cards/templates use `id`, never `file`.
struct Asset {
    std::uint32_t formatVersion = 1;
    std::string id;
    AssetKind kind = AssetKind::Image;
    std::filesystem::path file;  // project-relative, always under assets/
    std::string contentHash;     // non-cryptographic FNV-1a 64 of binary content (0x + 16 hex)
    std::uint64_t bytes = 0;
    std::optional<AssetImageInfo> image;
    std::string source;   // provenance note (original path or URL)
    std::string license;  // SPDX-style license identifier or short text
    std::vector<std::string> tags;

    nlohmann::json toJSON() const;
    static std::expected<Asset, core::ErrorRecord> fromJSON(const nlohmann::json& json);
};

/// An asset plus its sidecar/version metadata.
struct AssetView {
    Asset asset;
    std::string etag;  // non-cryptographic FNV-1a 64 content hash of canonical sidecar JSON
    std::filesystem::path metaFile;
    std::filesystem::path filePath;  // absolute path to the binary

    nlohmann::json toJSON() const;
};

/// Options for a new import. `id` defaults to a slug derived from the source
/// filename; `source` defaults to the source path. Tags are deduplicated and
/// sorted before writing, so sidecars are deterministic.
struct AssetImportOptions {
    std::optional<std::string> id;
    std::vector<std::string> tags;
    std::string license;
    std::string source;
};

/// Editable metadata. Binary identity/content fields are immutable; use
/// reimportAsset() to replace the file.
struct AssetMetadataPatch {
    std::optional<std::vector<std::string>> tags;
    std::optional<std::string> license;
    std::optional<std::string> source;
};

/// One place that references an asset by id.
struct AssetReference {
    std::string kind;  // "card" | "template"
    std::string id;
    std::string field;  // JSON path of the reference

    nlohmann::json toJSON() const;
};

/// A generated thumbnail in the project's derived cache.
struct AssetThumbnail {
    std::string assetId;
    std::filesystem::path file;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::string etag;

    nlohmann::json toJSON() const;
};

// --- Project-wide ID index (Q-19) -------------------------------------------

/// One identified object. `file` is project-relative; for assets it is the
/// binary and `metaFile` is the authoritative sidecar.
struct ProjectIndexEntry {
    std::string id;
    std::filesystem::path file;
    std::filesystem::path metaFile;
    std::string kind;  // "image"/"font" for assets, empty otherwise

    nlohmann::json toJSON() const;
};

/// One id that appears in more than one object of the same kind.
struct ProjectIndexDuplicate {
    std::string kind;  // "card" | "deck" | "asset" | "template"
    std::string id;
    std::vector<std::filesystem::path> files;  // project-relative

    nlohmann::json toJSON() const;
};

/// One cross-object reference. `resolved` is false when `targetId` has no
/// matching object of `targetKind` in the index.
struct ProjectIndexReference {
    std::string kind;       // source kind: "card" | "deck" | "template" | "duel"
    std::string id;         // source id
    std::string field;      // JSON path of the reference
    std::string targetKind; // "card" | "deck" | "asset" | "template"
    std::string targetId;
    bool resolved = false;

    nlohmann::json toJSON() const;
};

/// Tolerant, read-only scan of a project. Unlike list/get, it succeeds on
/// invalid projects so duplicate ids and broken references can be inspected
/// before a repair. Malformed files are reported in `errors`.
struct ProjectIndex {
    std::string project;
    std::string version;
    std::vector<ProjectIndexEntry> cards;
    std::vector<ProjectIndexEntry> decks;
    std::vector<ProjectIndexEntry> assets;
    std::vector<ProjectIndexEntry> templates;
    std::vector<ProjectIndexDuplicate> duplicates;
    std::vector<ProjectIndexReference> references;
    std::vector<core::ErrorRecord> errors;

    bool ok() const;
    nlohmann::json toJSON() const;
};

/// Options for the deterministic player package under build/<project>/.
struct PackageOptions {
    /// Must resolve to a directory named "build"; packaging writes only there.
    std::filesystem::path outputRoot = "build";
    /// Player executable copied to bin/<filename> inside the package.
    std::filesystem::path playerBinary;
};

/// Result of packaging one project for the standalone player.
struct PackageResult {
    std::filesystem::path directory;     // build/<project>/
    std::filesystem::path manifestPath;  // build/<project>/build-manifest.json
    std::filesystem::path playerPath;    // build/<project>/bin/<player>
    std::string projectName;
    std::string engineVersion;
    std::string projectContentHash;  // 0x-prefixed non-cryptographic FNV-1a 64 content hash
    std::string seedHash;            // 0x-prefixed fixed match-0 seed
    std::string platform;
    std::string arch;
    std::size_t files = 0;           // project files copied

    nlohmann::json toJSON() const;
};

/// Result of scaffolding a new project with initProject().
struct InitResult {
    std::filesystem::path directory;
    std::string name;
    std::string version;
    std::vector<std::filesystem::path> files;  // project-relative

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

    /// Scan every card/deck/asset/template id and cross-object reference. The
    /// scan is tolerant: malformed files and duplicate ids are reported as
    /// structured findings instead of failing the whole operation.
    Result<ProjectIndex> projectIndex() const;

    // --- cards -----------------------------------------------------------

    Result<std::vector<CardView>> listCards() const;
    Result<CardView> getCard(const std::string& id) const;
    Result<CardView> createCard(const core::CardDefinition& card);
    Result<CardView> updateCard(const core::CardDefinition& card,
                                const std::optional<std::string>& expectedEtag = std::nullopt);
    Result<CardView> addEffect(const std::string& cardId, const core::EffectRecord& effect,
                               const std::optional<std::string>& expectedEtag = std::nullopt);
    /// Delete a card when no deck references it. `force` is accepted for
    /// compatibility but does not bypass deck references; remove the card from
    /// decks first so the project remains valid.
    Result<void> deleteCard(const std::string& id, bool force = false,
                            const std::optional<std::string>& expectedEtag = std::nullopt);

    // --- decks -----------------------------------------------------------

    Result<std::vector<DeckView>> listDecks() const;
    Result<DeckView> getDeck(const std::string& id) const;
    Result<DeckView> updateDeck(const core::Deck& deck,
                                const std::optional<std::string>& expectedEtag = std::nullopt);

    // --- assets ----------------------------------------------------------

    /// List imported assets (sorted by id). A malformed or missing sidecar is
    /// reported as a structured error rather than silently skipped.
    Result<std::vector<AssetView>> listAssets() const;
    Result<AssetView> getAsset(const std::string& id) const;

    /// Copy a source file into the project, probe it, and write the sidecar.
    /// Re-importing byte-identical content under the same id is idempotent.
    Result<AssetView> importAsset(const std::filesystem::path& sourcePath,
                                  const AssetImportOptions& options = {});

    /// Probe a prospective import without touching the project.
    Result<AssetSourceInspection>
    inspectAssetSource(const std::filesystem::path& sourcePath,
                       const std::optional<std::string>& id = std::nullopt) const;

    /// Update tags/license/source; content fields are immutable.
    Result<AssetView> updateAsset(const std::string& id, const AssetMetadataPatch& patch,
                                  const std::optional<std::string>& expectedEtag = std::nullopt);

    /// Replace an asset's binary from a new source, preserving id and kind.
    Result<AssetView> reimportAsset(const std::string& id, const std::filesystem::path& sourcePath,
                                    const std::optional<std::string>& expectedEtag = std::nullopt);

    /// Delete an asset, refusing while cards/templates reference it unless forced.
    Result<void> deleteAsset(const std::string& id, bool force = false,
                             const std::optional<std::string>& expectedEtag = std::nullopt);

    /// Find card/template documents that reference this asset by id.
    Result<std::vector<AssetReference>> assetReferences(const std::string& id) const;

    /// Generate (or reuse) a PNG thumbnail in assets/.cache/thumbnails/.
    Result<AssetThumbnail> thumbnail(const std::string& id, std::uint32_t maxSize = 128) const;

    // --- card visual templates -------------------------------------------

    Result<std::vector<TemplateView>> listTemplates() const;
    Result<TemplateView> getTemplate(const std::string& id) const;
    Result<TemplateView> createTemplate(const CardTemplate& cardTemplate);
    Result<TemplateView>
    updateTemplate(const CardTemplate& cardTemplate,
                   const std::optional<std::string>& expectedEtag = std::nullopt);
    Result<void> deleteTemplate(const std::string& id, bool force = false,
                                const std::optional<std::string>& expectedEtag = std::nullopt);
    Result<std::vector<AssetReference>> templateReferences(const std::string& id) const;

    // --- authoring, checking, simulation --------------------------------

    Result<dsl::ProjectCompileResult> compile() const;
    Result<agent::CheckReport> check(const agent::CheckOptions& options = {}) const;

    Result<duel::DuelSummary> run() const;
    Result<replay::SimulationResult>
    simulate(std::uint32_t matches, std::uint32_t jobs = 0,
             std::optional<std::uint64_t> seedHashOverride = std::nullopt,
             std::optional<std::filesystem::path> logPath = std::nullopt) const;

    /// Run N deterministic matches and return the aggregated balance report.
    Result<balance::BalanceReport>
    balance(std::uint32_t matches, std::uint32_t jobs = 0,
            std::optional<std::uint64_t> seedHashOverride = std::nullopt,
            std::optional<std::filesystem::path> logPath = std::nullopt) const;

    /// Run every selected deck pairing in both seat orientations.
    Result<balance::MatchupReport> matchup(const balance::MatchupOptions& options) const;

    /// Run one leave-one-card-out variant per (card, deck) pair against the
    /// current project. `cardIds` empty selects every card used by a deck.
    Result<balance::SensitivityReport>
    sensitivity(std::uint32_t matches, std::uint32_t jobs = 0,
                const std::vector<std::string>& cardIds = {}) const;

    // --- meta formats (Phase 18, G-08) -----------------------------------

    /// Validate one project deck against format rules.
    Result<duel::FormatValidation>
    validateDeckFormat(const std::string& deckId,
                       const duel::FormatRules& rules = duel::FormatRules{}) const;

    /// Apply a sideboard plan to a project deck and return the resulting deck
    /// without writing it back to the project.
    Result<core::Deck>
    previewSideboard(const std::string& deckId, const duel::SideboardPlan& plan,
                     const std::optional<duel::FormatRules>& rules = std::nullopt) const;

    /// Run a deterministic best-of-N series with optional per-game sideboards.
    Result<duel::SeriesResult> runSeries(const duel::SeriesOptions& options = {}) const;

    /// Generate deterministic sealed pools from the project card set.
    Result<duel::SealedResult> sealedPools(const duel::SealedOptions& options = {}) const;

    /// Run a deterministic pack-passing draft over the project card set.
    Result<duel::DraftResult> draftPools(const duel::DraftOptions& options = {}) const;

    /// Build a deterministic main deck from a limited pool (no project write).
    Result<core::Deck>
    buildLimitedDeck(const duel::LimitedPool& pool, const std::string& deckId,
                     std::uint32_t mainDeckSize = 0,
                     const std::optional<duel::FormatRules>& rules = std::nullopt) const;

    /// Run a deterministic ordered-pair round-robin tournament.
    Result<duel::TournamentResult>
    runTournament(const duel::TournamentOptions& options = {}) const;

    /// Package the validated project and its assets with the player binary
    /// under `<outputRoot>/<project>/` (outputRoot must be a build directory).
    /// Writes only inside that package directory and never edits project files.
    Result<PackageResult> buildPackage(const PackageOptions& options = {}) const;

    Result<replay::ArchiveOutcome>
    archive(const std::filesystem::path& logPath,
            std::optional<std::uint64_t> seedHashOverride = std::nullopt,
            std::uint64_t checkpointInterval = replay::kDefaultCheckpointInterval) const;
    Result<duel::DuelState> replay(const std::filesystem::path& logPath, const std::string& matchId,
                                   std::uint64_t tick) const;
    Result<std::vector<replay::ReplayMatchInfo>>
    replayMatches(const std::filesystem::path& logPath) const;

    /// Verify one archived match's per-tick checksums, or compare two matches
    /// when `otherLogPath` is given (Q-14). Empty match ids resolve only when
    /// the log contains exactly one match; otherwise a structured
    /// "match-id-required" error lists the candidates. Both logs are read
    /// against the same project so a rules/build change shows up as the first
    /// divergent tick.
    Result<replay::ReplayDiagnosis>
    diagnoseReplay(const std::filesystem::path& logPath, const std::string& matchId = "",
                   const std::optional<std::filesystem::path>& otherLogPath = std::nullopt,
                   const std::string& otherMatchId = "") const;

    /// Machine-readable API manifest: method names, permissions, and object
    /// schema references. Consumers generate clients and MCP adapters from it.
    static nlohmann::json describe();

private:
    std::filesystem::path projectPath_;
};

/// Scaffold a minimal valid, playable project at `directory`: project.json,
/// match_config.json, duel.json, one starter card, and one starter deck.
/// Refuses a non-empty existing directory or a non-directory target. This is
/// the single-project mutation path for `voyabon init`; the new project is
/// validated before returning.
Result<InitResult> initProject(const std::filesystem::path& directory,
                               const std::string& name = {});

/// Shared safe card-id predicate (also used by MCP/GUI adapters).
bool isValidCardId(const std::string& id);

/// Canonical JSON for a deck file (kept identical to the loader's shape).
nlohmann::json deckToJSON(const core::Deck& deck);

/// Content hash used as an ETag for canonical JSON.
std::string contentEtag(const nlohmann::json& json);

}  // namespace voyabon::api

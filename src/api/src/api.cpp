// voyabon-api - project, schema, and simulation services.
#include "voyabon/api.hpp"

#include <utility>

#include "internal.hpp"
#include "voyabon/duel_schema.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/schema.hpp"

namespace voyabon::api {

namespace {

ApiError invalidSchemaKind(const std::string& kind) {
    return ApiError::make("invalid-schema-kind",
                          "'kind' must be one of all, api, project, card, match_config, deck, "
                          "effect, asset, template, duel, duel_effect, campaign",
                          nlohmann::json{{"kind", kind}});
}

nlohmann::json method(std::string name, std::string permission, std::string description,
                      nlohmann::json params = nlohmann::json::array()) {
    return nlohmann::json{{"name", std::move(name)},
                          {"permission", std::move(permission)},
                          {"description", std::move(description)},
                          {"params", std::move(params)}};
}

}  // namespace

ApiError::ApiError(core::ErrorRecord error) {
    errors.push_back(std::move(error));
}

ApiError::ApiError(std::vector<core::ErrorRecord> errorList) : errors(std::move(errorList)) {}

const core::ErrorRecord* ApiError::first() const {
    return errors.empty() ? nullptr : &errors.front();
}

std::string ApiError::firstMessage() const {
    return errors.empty() ? "unknown API error" : errors.front().message;
}

nlohmann::json ApiError::toJSON() const {
    nlohmann::json result = nlohmann::json::object();
    result["errors"] = nlohmann::json::array();
    for (const auto& error : errors)
        result["errors"].push_back(error.toJSON());
    return result;
}

ApiError ApiError::fromSession(const duel::ProjectSession& session) {
    if (!session.errors.empty()) return ApiError(session.errors);
    if (!session.coreValid) {
        return ApiError::make("project-invalid", "project failed core validation");
    }
    if (session.hasDuel && !session.duelValid) {
        return ApiError::make("duel-invalid", "duel.json failed validation");
    }
    return ApiError::make("project-invalid", "project is not valid");
}

ApiError ApiError::make(std::string code, std::string message, nlohmann::json context) {
    return ApiError(core::ErrorRecord(std::move(code), std::move(message), std::move(context)));
}

nlohmann::json ProjectSummary::toJSON() const {
    nlohmann::json json = nlohmann::json::object();
    json["path"] = path;
    json["name"] = name;
    json["version"] = version;
    json["cards"] = cards;
    json["decks"] = decks;
    json["has_duel"] = hasDuel;
    json["valid"] = valid;
    json["errors"] = nlohmann::json::array();
    for (const auto& error : errors)
        json["errors"].push_back(error.toJSON());
    return json;
}

nlohmann::json CardView::toJSON() const {
    return nlohmann::json{{"card", card.toJSON()}, {"etag", etag}, {"file", file.string()}};
}

nlohmann::json DeckView::toJSON() const {
    return nlohmann::json{{"deck", deckToJSON(deck)}, {"etag", etag}, {"file", file.string()}};
}

bool isValidCardId(const std::string& id) {
    return detail::isSafeFileId(id);
}

nlohmann::json deckToJSON(const core::Deck& deck) {
    auto entriesToJSON = [](const std::vector<core::Deck::Entry>& entries) {
        nlohmann::json array = nlohmann::json::array();
        for (const auto& entry : entries) {
            array.push_back(nlohmann::json{{"card", entry.cardId}, {"quantity", entry.quantity}});
        }
        return array;
    };
    nlohmann::json json{{"id", deck.id}, {"cards", entriesToJSON(deck.cards)}};
    if (!deck.sideboard.empty()) json["sideboard"] = entriesToJSON(deck.sideboard);
    return json;
}

std::string contentEtag(const nlohmann::json& json) {
    return core::formatHashHex(core::fnv1a64(json.dump()));
}

Client::Client(std::filesystem::path projectPath) : projectPath_(std::move(projectPath)) {}

duel::ProjectSession Client::load() const {
    return duel::loadProjectSession(projectPath_);
}

ProjectSummary Client::inspect() const {
    auto session = load();
    ProjectSummary summary;
    summary.path = projectPath_.string();
    summary.valid = session.valid;
    summary.errors = session.errors;
    summary.hasDuel = session.hasDuel;
    if (session.project.has_value()) {
        summary.name = session.project->name;
        summary.version = session.project->version;
        summary.cards = session.project->cards.size();
        summary.decks = session.project->decks.size();
    }
    return summary;
}

Result<ProjectSummary> Client::requireValid() const {
    auto session = load();
    if (!session.valid) return std::unexpected(ApiError::fromSession(session));
    ProjectSummary summary;
    summary.path = projectPath_.string();
    summary.valid = true;
    summary.hasDuel = session.hasDuel;
    if (session.project.has_value()) {
        summary.name = session.project->name;
        summary.version = session.project->version;
        summary.cards = session.project->cards.size();
        summary.decks = session.project->decks.size();
    }
    return summary;
}

Result<nlohmann::json> Client::schema(const std::string& kind) const {
    if (kind == "all") {
        auto bundle = duel::schema::projectBundle();
        bundle["$defs"]["asset"] = detail::assetFileSchema();
        bundle["$defs"]["card_template"] = detail::templateFileSchema();
        return bundle;
    }
    if (kind == "api") return describe();
    if (kind == "project") return core::schema::projectFile();
    if (kind == "card") return core::schema::cardFile();
    if (kind == "match_config") return core::schema::matchConfigFile();
    if (kind == "deck") return core::schema::deckFile();
    if (kind == "effect") return core::schema::effectRecord();
    if (kind == "asset") return detail::assetFileSchema();
    if (kind == "template") return detail::templateFileSchema();
    if (kind == "duel") return duel::schema::duelFile();
    if (kind == "duel_effect") return duel::schema::duelEffect();
    if (kind == "campaign") return duel::schema::campaignFile();
    return std::unexpected(invalidSchemaKind(kind));
}

Result<agent::CheckReport> Client::check(const agent::CheckOptions& options) const {
    return agent::checkProject(projectPath_, options);
}

Result<dsl::ProjectCompileResult> Client::compile() const {
    return dsl::compileProject(projectPath_);
}

Result<duel::DuelSummary> Client::run() const {
    auto loaded = detail::requireDuelSession(projectPath_, "run");
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    auto initial = duel::createDuel(*loaded->project, *loaded->config);
    if (!initial.has_value()) return std::unexpected(ApiError(initial.error()));
    return duel::runDuel(*loaded->project, *loaded->config);
}

Result<replay::SimulationResult>
Client::simulate(std::uint32_t matches, std::uint32_t jobs,
                 std::optional<std::uint64_t> seedHashOverride,
                 std::optional<std::filesystem::path> logPath) const {
    if (matches == 0) {
        return std::unexpected(ApiError::make("invalid-argument", "'matches' must be >= 1",
                                              nlohmann::json{{"field", "matches"}}));
    }
    auto loaded = detail::requireDuelSession(projectPath_, "simulate");
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    return replay::runSimulation(*loaded->project, *loaded->config, matches, jobs, logPath,
                                 seedHashOverride);
}

Result<balance::BalanceReport>
Client::balance(std::uint32_t matches, std::uint32_t jobs,
                std::optional<std::uint64_t> seedHashOverride,
                std::optional<std::filesystem::path> logPath) const {
    if (matches == 0 || matches > balance::kMaxBalanceMatches) {
        return std::unexpected(ApiError::make(
            "invalid-argument", "'matches' must be in [1, 1000000]",
            nlohmann::json{{"field", "matches"}, {"value", matches}}));
    }
    auto loaded = detail::requireDuelSession(projectPath_, "balance");
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    return balance::runBalance(*loaded->project, *loaded->config, matches, jobs, seedHashOverride,
                               logPath);
}

Result<balance::MatchupReport> Client::matchup(const balance::MatchupOptions& options) const {
    auto loaded = detail::requireDuelSession(projectPath_, "matchup");
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    auto report = balance::runMatchupMatrix(*loaded->project, *loaded->config, options);
    if (!report.has_value()) return std::unexpected(ApiError(report.error()));
    return *report;
}

Result<balance::SensitivityReport>
Client::sensitivity(std::uint32_t matches, std::uint32_t jobs,
                    const std::vector<std::string>& cardIds) const {
    if (matches == 0 || matches > balance::kMaxBalanceMatches) {
        return std::unexpected(ApiError::make(
            "invalid-argument", "'matches' must be in [1, 1000000]",
            nlohmann::json{{"field", "matches"}, {"value", matches}}));
    }
    auto loaded = detail::requireDuelSession(projectPath_, "sensitivity");
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    auto report =
        balance::runCardSensitivity(*loaded->project, *loaded->config, matches, jobs, cardIds);
    if (!report.has_value()) return std::unexpected(ApiError(report.error()));
    return *report;
}

Result<replay::ArchiveOutcome> Client::archive(const std::filesystem::path& logPath,
                                               std::optional<std::uint64_t> seedHashOverride,
                                               std::uint64_t checkpointInterval) const {
    if (logPath.empty()) {
        return std::unexpected(ApiError::make("invalid-argument", "archive requires a log path",
                                              nlohmann::json{{"field", "logPath"}}));
    }
    auto loaded = detail::requireDuelSession(projectPath_, "archive");
    if (!loaded.has_value()) return std::unexpected(loaded.error());
    return replay::archiveMatch(*loaded->project, *loaded->config, logPath, seedHashOverride,
                                checkpointInterval);
}

Result<duel::DuelState> Client::replay(const std::filesystem::path& logPath,
                                       const std::string& matchId, std::uint64_t tick) const {
    auto loaded = detail::requireSession(projectPath_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());

    auto events = replay::readLog(logPath);
    if (!events.has_value()) return std::unexpected(ApiError(events.error()));

    auto state = replay::seekTo(*events, *loaded->project, matchId, tick);
    if (!state.has_value()) return std::unexpected(ApiError(state.error()));
    return *state;
}

Result<std::vector<replay::ReplayMatchInfo>>
Client::replayMatches(const std::filesystem::path& logPath) const {
    auto events = replay::readLog(logPath);
    if (!events.has_value()) return std::unexpected(ApiError(events.error()));
    auto matches = replay::listMatches(*events);
    if (!matches.has_value()) return std::unexpected(ApiError(matches.error()));
    return std::move(*matches);
}

namespace {

Result<std::string> resolveMatchId(const std::vector<nlohmann::json>& events,
                                   const std::string& requested,
                                   const std::string& logPath) {
    if (!requested.empty()) return requested;
    auto matches = replay::listMatches(events);
    if (!matches.has_value()) return std::unexpected(ApiError(matches.error()));
    if (matches->empty()) {
        return std::unexpected(ApiError::make(
            "not-found", "replay log contains no matches: " + logPath,
            nlohmann::json{{"path", logPath}}));
    }
    if (matches->size() == 1) return matches->front().matchId;
    nlohmann::json candidates = nlohmann::json::array();
    for (const auto& match : *matches) {
        candidates.push_back(nlohmann::json{{"match_id", match.matchId},
                                            {"match_index", match.matchIndex}});
    }
    return std::unexpected(ApiError::make(
        "match-id-required",
        "replay log contains multiple matches; specify matchId explicitly: " + logPath,
        nlohmann::json{{"path", logPath}, {"matches", std::move(candidates)}}));
}

}  // namespace

Result<replay::ReplayDiagnosis>
Client::diagnoseReplay(const std::filesystem::path& logPath, const std::string& matchId,
                       const std::optional<std::filesystem::path>& otherLogPath,
                       const std::string& otherMatchId) const {
    auto loaded = detail::requireSession(projectPath_);
    if (!loaded.has_value()) return std::unexpected(loaded.error());

    auto events = replay::readLog(logPath);
    if (!events.has_value()) return std::unexpected(ApiError(events.error()));
    auto resolvedMatch = resolveMatchId(*events, matchId, logPath.string());
    if (!resolvedMatch.has_value()) return std::unexpected(resolvedMatch.error());

    if (!otherLogPath.has_value() || otherLogPath->empty()) {
        auto diagnosis =
            replay::verifyReplayChecksums(*events, *loaded->project, *resolvedMatch);
        if (!diagnosis.has_value()) return std::unexpected(ApiError(diagnosis.error()));
        return *diagnosis;
    }

    auto otherEvents = replay::readLog(*otherLogPath);
    if (!otherEvents.has_value()) return std::unexpected(ApiError(otherEvents.error()));
    auto resolvedOther =
        resolveMatchId(*otherEvents, otherMatchId, otherLogPath->string());
    if (!resolvedOther.has_value()) return std::unexpected(resolvedOther.error());

    auto diagnosis = replay::compareReplays(*events, *loaded->project, *resolvedMatch,
                                            *otherEvents, *resolvedOther);
    if (!diagnosis.has_value()) return std::unexpected(ApiError(diagnosis.error()));
    return *diagnosis;
}

nlohmann::json Client::describe() {
    nlohmann::json methods = nlohmann::json::array();
    methods.push_back(
        method("project.inspect", "read", "Return project summary and validation state"));
    methods.push_back(
        method("project.validate", "read", "Return structured project validation errors"));
    methods.push_back(method("project.schema", "read",
                             "Export a JSON Schema kind or the API manifest",
                             nlohmann::json::array({{{"name", "kind"}, {"type", "string"}}})));
    methods.push_back(method("project.index", "read",
                             "Scan project ids, duplicate ids, and broken references"));
    methods.push_back(method("card.list", "read", "List card views with etags"));
    methods.push_back(method("card.get", "read", "Get one card view by id",
                             nlohmann::json::array({{{"name", "id"}, {"type", "string"}}})));
    methods.push_back(
        method("card.create", "write", "Create a card and validate the project",
               nlohmann::json::array({{{"name", "card"}, {"type", "CardDefinition"}}})));
    methods.push_back(
        method("card.update", "write", "Update a card with optional etag check",
               nlohmann::json::array({{{"name", "card"}, {"type", "CardDefinition"}},
                                      {{"name", "expectedEtag"}, {"type", "string"}}})));
    methods.push_back(
        method("card.addEffect", "write", "Append one effect to an existing card",
               nlohmann::json::array({{{"name", "cardId"}, {"type", "string"}},
                                      {{"name", "effect"}, {"type", "EffectRecord"}},
                                      {{"name", "expectedEtag"}, {"type", "string"}}})));
    methods.push_back(method("card.delete", "write",
                             "Delete an unreferenced card; deck references block delete",
                             nlohmann::json::array({{{"name", "id"}, {"type", "string"}},
                                                    {{"name", "force"}, {"type", "boolean"}},
                                                    {{"name", "expectedEtag"},
                                                     {"type", "string"}}})));
    methods.push_back(method("deck.list", "read", "List deck views with etags"));
    methods.push_back(method("deck.get", "read", "Get one deck view by id",
                             nlohmann::json::array({{{"name", "id"}, {"type", "string"}}})));
    methods.push_back(
        method("deck.update", "write", "Update a deck with optional etag check",
               nlohmann::json::array({{{"name", "deck"}, {"type", "DeckDefinition"}},
                                      {{"name", "expectedEtag"}, {"type", "string"}}})));
    methods.push_back(method("asset.list", "read", "List imported assets with etags"));
    methods.push_back(method("asset.get", "read", "Get one asset by id",
                             nlohmann::json::array({{{"name", "id"}, {"type", "string"}}})));
    methods.push_back(
        method("asset.import", "write", "Import an image/font and write its metadata sidecar",
               nlohmann::json::array({{{"name", "source"}, {"type", "string"}},
                                      {{"name", "id"}, {"type", "string"}},
                                      {{"name", "tags"}, {"type", "array"}},
                                      {{"name", "license"}, {"type", "string"}},
                                      {{"name", "source_note"}, {"type", "string"}}})));
    methods.push_back(
        method("asset.update", "write", "Update asset tags/license/source with optional etag check",
               nlohmann::json::array({{{"name", "id"}, {"type", "string"}},
                                      {{"name", "patch"}, {"type", "AssetMetadataPatch"}},
                                      {{"name", "expectedEtag"}, {"type", "string"}}})));
    methods.push_back(
        method("asset.reimport", "write", "Replace an asset binary from a new source",
               nlohmann::json::array({{{"name", "id"}, {"type", "string"}},
                                      {{"name", "source"}, {"type", "string"}},
                                      {{"name", "expectedEtag"}, {"type", "string"}}})));
    methods.push_back(method("asset.delete", "write",
                             "Delete an asset, rejecting card/template references unless forced",
                             nlohmann::json::array({{{"name", "id"}, {"type", "string"}},
                                                    {{"name", "force"}, {"type", "boolean"}},
                                                    {{"name", "expectedEtag"},
                                                     {"type", "string"}}})));
    methods.push_back(method("asset.references", "read",
                             "List cards/templates that reference an asset by id",
                             nlohmann::json::array({{{"name", "id"}, {"type", "string"}}})));
    methods.push_back(method("asset.thumbnail", "read",
                             "Generate or reuse a PNG thumbnail in assets/.cache/",
                             nlohmann::json::array({{{"name", "id"}, {"type", "string"}},
                                                    {{"name", "maxSize"}, {"type", "integer"}}})));
    methods.push_back(method("template.list", "read", "List card visual templates with etags"));
    methods.push_back(method("template.get", "read", "Get one card visual template by id",
                             nlohmann::json::array({{{"name", "id"}, {"type", "string"}}})));
    methods.push_back(method(
        "template.create", "write", "Create a card visual template and validate asset references",
        nlohmann::json::array({{{"name", "template"}, {"type", "CardTemplate"}}})));
    methods.push_back(
        method("template.update", "write", "Update a template with optional etag check",
               nlohmann::json::array({{{"name", "template"}, {"type", "CardTemplate"}},
                                      {{"name", "expectedEtag"}, {"type", "string"}}})));
    methods.push_back(method("template.delete", "write",
                             "Delete a template, rejecting card references unless forced",
                             nlohmann::json::array({{{"name", "id"}, {"type", "string"}},
                                                    {{"name", "force"}, {"type", "boolean"}},
                                                    {{"name", "expectedEtag"},
                                                     {"type", "string"}}})));
    methods.push_back(method("template.references", "read",
                             "List cards that reference a template by id",
                             nlohmann::json::array({{{"name", "id"}, {"type", "string"}}})));
    methods.push_back(method("authoring.compile", "write", "Compile cards/*.dsl to cards/*.json"));
    methods.push_back(
        method("check.run", "read", "Run the build-play-read-fix loop",
               nlohmann::json::array({{{"name", "compile"}, {"type", "boolean"}},
                                      {{"name", "simulate"}, {"type", "boolean"}}})));
    methods.push_back(method("simulation.run", "read", "Play one deterministic match"));
    methods.push_back(
        method("simulation.massSimulate", "read", "Run N deterministic matches",
               nlohmann::json::array({{{"name", "matches"}, {"type", "integer"}},
                                      {{"name", "jobs"}, {"type", "integer"}},
                                      {{"name", "seedHash"}, {"type", "SeedHash"}},
                                      {{"name", "logPath"}, {"type", "string"}}})));
    methods.push_back(
        method("simulation.balance", "read", "Run N matches and aggregate a balance report",
               nlohmann::json::array({{{"name", "matches"}, {"type", "integer"}},
                                      {{"name", "jobs"}, {"type", "integer"}},
                                      {{"name", "seedHash"}, {"type", "SeedHash"}},
                                      {{"name", "logPath"}, {"type", "string"}}})));
    methods.push_back(
        method("simulation.sensitivity", "read",
               "Run one leave-one-card-out variant per card/deck pair",
               nlohmann::json::array({{{"name", "matches"}, {"type", "integer"}},
                                      {{"name", "jobs"}, {"type", "integer"}},
                                      {{"name", "cards"}, {"type", "array"}}})));
    methods.push_back(
        method("simulation.matchup", "read",
               "Run seat-balanced matchup pairs and aggregate a matrix",
               nlohmann::json::array(
                   {{{"name", "matchesPerOrientation"}, {"type", "integer"}},
                    {{"name", "jobs"}, {"type", "integer"}},
                    {{"name", "deckIds"}, {"type", "array"}},
                    {{"name", "includeMirrors"}, {"type", "boolean"}},
                    {{"name", "maxMatches"}, {"type", "integer"}}})));
    methods.push_back(
        method("simulation.archive", "write", "Archive one match to a JSONL log",
               nlohmann::json::array({{{"name", "logPath"}, {"type", "string"}},
                                      {{"name", "seedHash"}, {"type", "SeedHash"}},
                                      {{"name", "checkpointInterval"}, {"type", "integer"}}})));
    methods.push_back(
        method("simulation.replay", "read", "Seek a replay log to a tick",
               nlohmann::json::array({{{"name", "logPath"}, {"type", "string"}},
                                      {{"name", "matchId"}, {"type", "string"}},
                                      {{"name", "tick"}, {"type", "integer"}}})));
    methods.push_back(
        method("simulation.replayMatches", "read", "List matches in a replay log",
               nlohmann::json::array({{{"name", "logPath"}, {"type", "string"}}})));
    methods.push_back(
        method("simulation.diagnoseReplay", "read",
               "Verify per-tick checksums or compare two replay matches", nlohmann::json::array(
                   {{{"name", "logPath"}, {"type", "string"}},
                    {{"name", "otherLogPath"}, {"type", "string"}},
                    {{"name", "matchId"}, {"type", "string"}},
                    {{"name", "otherMatchId"}, {"type", "string"}}})));
    methods.push_back(
        method("format.validateDeck", "read", "Validate a deck against meta format rules",
               nlohmann::json::array({{{"name", "deckId"}, {"type", "string"}},
                                      {{"name", "rules"}, {"type", "object"}}})));
    methods.push_back(
        method("format.sideboardPreview", "read",
               "Apply a sideboard plan to a deck and return the resulting deck",
               nlohmann::json::array({{{"name", "deckId"}, {"type", "string"}},
                                      {{"name", "plan"}, {"type", "object"}},
                                      {{"name", "rules"}, {"type", "object"}}})));
    methods.push_back(method(
        "meta.series", "read",
        "Run a deterministic best-of-N series with optional per-game sideboards",
        nlohmann::json::array({{{"name", "bestOf"}, {"type", "integer"}},
                               {{"name", "seedHash"}, {"type", "SeedHash"}},
                               {{"name", "formatRules"}, {"type", "object"}},
                               {{"name", "sideboards"}, {"type", "array"}},
                               {{"name", "aiPolicies"}, {"type", "array"}}})));
    methods.push_back(method(
        "meta.sealed", "read", "Generate deterministic sealed pools",
        nlohmann::json::array({{{"name", "seedHash"}, {"type", "SeedHash"}},
                               {{"name", "seats"}, {"type", "integer"}},
                               {{"name", "packsPerSeat"}, {"type", "integer"}},
                               {{"name", "cardsPerPack"}, {"type", "integer"}},
                               {{"name", "cardCopiesPerPack"}, {"type", "integer"}}})));
    methods.push_back(method(
        "meta.draft", "read", "Run a deterministic pack-passing draft",
        nlohmann::json::array({{{"name", "seedHash"}, {"type", "SeedHash"}},
                               {{"name", "seats"}, {"type", "integer"}},
                               {{"name", "packsPerSeat"}, {"type", "integer"}},
                               {{"name", "cardsPerPack"}, {"type", "integer"}},
                               {{"name", "cardCopiesPerPack"}, {"type", "integer"}}})));
    methods.push_back(
        method("meta.buildLimitedDeck", "read", "Build a deterministic deck from a limited pool",
               nlohmann::json::array({{{"name", "pool"}, {"type", "object"}},
                                      {{"name", "deckId"}, {"type", "string"}},
                                      {{"name", "mainDeckSize"}, {"type", "integer"}},
                                      {{"name", "rules"}, {"type", "object"}}})));
    methods.push_back(method(
        "meta.tournament", "read", "Run a deterministic ordered-pair tournament",
        nlohmann::json::array({{{"name", "bestOf"}, {"type", "integer"}},
                               {{"name", "seedHash"}, {"type", "SeedHash"}},
                               {{"name", "deckIds"}, {"type", "array"}},
                               {{"name", "formatRules"}, {"type", "object"}},
                               {{"name", "aiPolicies"}, {"type", "array"}}})));

    nlohmann::json defs = nlohmann::json::object();
    defs["CardDefinition"] = core::schema::cardFile();
    defs["DeckDefinition"] = core::schema::deckFile();
    defs["EffectRecord"] = core::schema::effectRecord();
    defs["SeedHash"] = nlohmann::json{
        {"description",
         "64-bit seed as a 16-digit hex string (0x...) or a non-negative JSON integer."},
        {"oneOf", nlohmann::json::array({{{"type", "string"},
                                          {"pattern", "^0x[0-9a-fA-F]{16}$"}},
                                         {{"type", "integer"}, {"minimum", 0}}})}};

    // Dynamic write rules mirror serviceManifest(): these methods are readable
    // unless a write-triggering parameter is present.
    for (auto& entry : methods) {
        const std::string methodName = entry.at("name").get<std::string>();
        if (methodName == "check.run") {
            entry["write_when"] = nlohmann::json::array({"compile"});
        } else if (methodName == "simulation.massSimulate" ||
                   methodName == "simulation.balance") {
            entry["write_when"] = nlohmann::json::array({"logPath"});
        }
    }
    defs["ProjectSummary"] =
        nlohmann::json{{"type", "object"},
                       {"properties",
                        {{"path", {{"type", "string"}}},
                         {"name", {{"type", "string"}}},
                         {"version", {{"type", "string"}}},
                         {"cards", {{"type", "integer"}, {"minimum", 0}}},
                         {"decks", {{"type", "integer"}, {"minimum", 0}}},
                         {"has_duel", {{"type", "boolean"}}},
                         {"valid", {{"type", "boolean"}}},
                         {"errors", {{"type", "array"}, {"items", {{"type", "object"}}}}}}},
                       {"required", {"valid", "errors"}}};
    defs["CardView"] = nlohmann::json{{"type", "object"},
                                      {"properties",
                                       {{"card", {{"$ref", "#/$defs/CardDefinition"}}},
                                        {"etag", {{"type", "string"}}},
                                        {"file", {{"type", "string"}}}}},
                                      {"required", {"card", "etag", "file"}}};
    defs["DeckView"] = nlohmann::json{{"type", "object"},
                                      {"properties",
                                       {{"deck", {{"$ref", "#/$defs/DeckDefinition"}}},
                                        {"etag", {{"type", "string"}}},
                                        {"file", {{"type", "string"}}}}},
                                      {"required", {"deck", "etag", "file"}}};
    defs["AssetDefinition"] = detail::assetFileSchema();
    defs["AssetView"] = nlohmann::json{{"type", "object"},
                                       {"properties",
                                        {{"asset", {{"$ref", "#/$defs/AssetDefinition"}}},
                                         {"etag", {{"type", "string"}}},
                                         {"file", {{"type", "string"}}},
                                         {"meta_file", {{"type", "string"}}}}},
                                       {"required", {"asset", "etag", "file", "meta_file"}}};
    defs["AssetMetadataPatch"] =
        nlohmann::json{{"type", "object"},
                       {"properties",
                        {{"tags", {{"type", "array"}, {"items", {{"type", "string"}}}}},
                         {"license", {{"type", "string"}}},
                         {"source", {{"type", "string"}}}}}};
    defs["CardTemplate"] = detail::templateFileSchema();
    defs["TemplateView"] = nlohmann::json{{"type", "object"},
                                          {"properties",
                                           {{"template", {{"$ref", "#/$defs/CardTemplate"}}},
                                            {"etag", {{"type", "string"}}},
                                            {"file", {{"type", "string"}}}}},
                                          {"required", {"template", "etag", "file"}}};

    return nlohmann::json{{"api_version", 1},
                          {"description", "Typed Voyabon card-game API"},
                          {"methods", std::move(methods)},
                          {"$defs", std::move(defs)}};
}

}  // namespace voyabon::api

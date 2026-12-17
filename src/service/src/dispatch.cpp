// voyabon-service - explicit API dispatch table and scoped method manifest.
#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "approval.hpp"
#include "asset_locks.hpp"
#include "document_history.hpp"
#include "handoff.hpp"
#include "internal.hpp"
#include "project_objects.hpp"
#include "project_seal.hpp"
#include "vault_store.hpp"
#include "voyabon/api.hpp"
#include "voyabon/balance.hpp"
#include "voyabon/card_template.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/replay.hpp"

namespace voyabon::service::detail {
namespace {

using Result = std::expected<nlohmann::json, ServiceError>;

template <typename T>
std::expected<T, ServiceError> unwrap(std::expected<T, api::ApiError> result) {
    if (!result.has_value()) return std::unexpected(fromApiError(result.error()));
    return std::move(*result);
}

std::expected<void, ServiceError> unwrapVoid(std::expected<void, api::ApiError> result) {
    if (!result.has_value()) return std::unexpected(fromApiError(result.error()));
    return {};
}

Result statusHandler(api::Client&, const nlohmann::json&, const DispatchContext& context) {
    nlohmann::json result{
        {"active_clients", context.activeClients},
        {"api_version", api::Client::describe().at("api_version")},
        {"approvals_pending", context.pendingApprovals},
        {"audit_seq", context.lastAuditSeq},
        {"core_dumps_disabled", context.coreDumpsDisabled},
        {"dump_policy_best_effort", context.dumpPolicyBestEffort},
        {"endpoint", context.endpoint},
        {"mcp_http_endpoint", context.mcpHttpEndpoint},
        {"process_not_dumpable", context.processNotDumpable},
        {"project", platform::pathToUtf8(context.projectPath)},
        {"protocol_version", kServiceProtocolVersion},
        {"service_version", kServiceVersion},
        {"tokens", context.tokenCount}};
    auto sealed = readSealedProjectState(context.projectPath);
    if (sealed.has_value()) {
        result["project_sealed"] = sealed->sealed;
        if (sealed->sealed) {
            result["sealed_objects"] = sealed->objects.size();
            result["sealed_bytes"] = sealed->totalBytes;
        }
    }
    return result;
}

const std::vector<MethodSpec>& methodTable() {
    static const std::vector<MethodSpec> table = {
        {"project.inspect", {Scope::Read}, "Return project summary and validation state", false,
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) {
             return Result(client.inspect().toJSON());
         }},
        {"project.validate", {Scope::Read}, "Return project summary and validation errors", false,
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) {
             return Result(client.inspect().toJSON());
         }},
        {"project.schema", {Scope::Read}, "Export a JSON Schema kind or the API manifest", false,
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             const std::string kind = optionalString(params, "kind").value_or("all");
             auto schema = unwrap(client.schema(kind));
             if (!schema.has_value()) return std::unexpected(schema.error());
             return *schema;
         }},
        {"project.index", {Scope::Read},
         "Scan project ids, duplicate ids, and broken references", false,
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) -> Result {
             auto index = unwrap(client.projectIndex());
             if (!index.has_value()) return std::unexpected(index.error());
             return index->toJSON();
         }},
        {"project.list", {Scope::Read},
         "List sealable project documents with etags (sealed or plaintext)", false,
         projectList},
        {"project.read", {Scope::Read},
         "Read one project document, decrypting it when the project is sealed", false,
         projectRead},
        {"project.view", {Scope::Read},
         "Return a code-like text/schema view of one project document", false, projectView},
        {"project.diff", {Scope::Read},
         "Diff two project documents through the service", false, projectDiff},
        {"project.history", {Scope::Read},
         "List content-free document change history from the audit log", false,
         projectHistory},
        {"project.mergePreview", {Scope::Read},
         "Preview a deterministic three-way JSON merge with conflict pointers", false,
         projectMergePreview},
        {"project.sealStatus", {Scope::Read},
         "Report sealed-project state and sealed object metadata", false, projectSealStatus},
        {"project.seal", {Scope::Admin},
         "Seal project documents as ciphertext or refresh changed files (admin)", false,
         projectSeal},
        {"project.unseal", {Scope::Admin},
         "Restore plaintext project documents from the sealed store (admin)", false,
         projectUnseal},
        {"card.list", {Scope::Read}, "List card views with etags", false,
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) -> Result {
             auto cards = unwrap(client.listCards());
             if (!cards.has_value()) return std::unexpected(cards.error());
             return toJsonArray(*cards);
         }},
        {"card.get", {Scope::Read}, "Get one card view by id", false,
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             auto card = unwrap(client.getCard(requireString(params, "id")));
             if (!card.has_value()) return std::unexpected(card.error());
             return card->toJSON();
         }},
        {"card.create", {Scope::Write}, "Create a card and validate the project", false,
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             auto card = unwrap(client.createCard(parseCard(params)));
             if (!card.has_value()) return std::unexpected(card.error());
             return card->toJSON();
         }},
        {"card.update", {Scope::Write}, "Update a card with optional etag check", false,
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             auto card = unwrap(
                 client.updateCard(parseCard(params), optionalString(params, "expectedEtag")));
             if (!card.has_value()) return std::unexpected(card.error());
             return card->toJSON();
         }},
        {"card.addEffect", {Scope::Write}, "Append one effect to an existing card", false,
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             auto card = unwrap(client.addEffect(requireString(params, "cardId"),
                                                 parseEffect(params),
                                                 optionalString(params, "expectedEtag")));
             if (!card.has_value()) return std::unexpected(card.error());
             return card->toJSON();
         }},
        {"card.delete", {Scope::Write}, "Delete an unreferenced card; deck references block delete",
         false,
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             const std::string id = requireString(params, "id");
             auto deleted = unwrapVoid(client.deleteCard(id, optionalBool(params, "force", false),
                                                         optionalString(params, "expectedEtag")));
             if (!deleted.has_value()) return std::unexpected(deleted.error());
             return nlohmann::json{{"deleted", id}};
         }},
        {"deck.list", {Scope::Read}, "List deck views with etags", false,
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) -> Result {
             auto decks = unwrap(client.listDecks());
             if (!decks.has_value()) return std::unexpected(decks.error());
             return toJsonArray(*decks);
         }},
        {"deck.get", {Scope::Read}, "Get one deck view by id", false,
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             auto deck = unwrap(client.getDeck(requireString(params, "id")));
             if (!deck.has_value()) return std::unexpected(deck.error());
             return deck->toJSON();
         }},
        {"deck.update", {Scope::Write}, "Update a deck with optional etag check", false,
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             auto deck = unwrap(
                 client.updateDeck(parseDeck(params), optionalString(params, "expectedEtag")));
             if (!deck.has_value()) return std::unexpected(deck.error());
             return deck->toJSON();
         }},
        {"asset.list", {Scope::Read}, "List imported assets with etags", false,
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) -> Result {
             auto assets = unwrap(client.listAssets());
             if (!assets.has_value()) return std::unexpected(assets.error());
             return toJsonArray(*assets);
         }},
        {"asset.get", {Scope::Read}, "Get one asset by id", false,
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             auto asset = unwrap(client.getAsset(requireString(params, "id")));
             if (!asset.has_value()) return std::unexpected(asset.error());
             return asset->toJSON();
         }},
        {"asset.import", {Scope::Write}, "Import an image/font and write its metadata sidecar",
         false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const std::string source = requireString(params, "source");
             auto resolved =
                 resolveImportPath(documentRoot(context), context.importRoots, source);
             if (!resolved.has_value()) throw ParamError{resolved.error()};
             api::AssetImportOptions options;
             options.id = optionalString(params, "id");
             options.tags = optionalStringArray(params, "tags");
             options.license = optionalString(params, "license").value_or("");
             options.source = optionalString(params, "source_note").value_or("");
             auto asset = unwrap(client.importAsset(*resolved, options));
             if (!asset.has_value()) return std::unexpected(asset.error());
             return asset->toJSON();
         }},
        {"asset.update", {Scope::Write}, "Update asset tags/license/source with optional etag",
         false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             auto asset = unwrap(client.updateAsset(requireString(params, "id"),
                                                    parseAssetPatch(params),
                                                    optionalString(params, "expectedEtag")));
             if (!asset.has_value()) return std::unexpected(asset.error());
             return asset->toJSON();
         }},
        {"asset.reimport", {Scope::Write}, "Replace an asset binary from a new source", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const std::string source = requireString(params, "source");
             auto resolved =
                 resolveImportPath(documentRoot(context), context.importRoots, source);
             if (!resolved.has_value()) throw ParamError{resolved.error()};
             auto asset = unwrap(client.reimportAsset(requireString(params, "id"), *resolved,
                                                      optionalString(params, "expectedEtag")));
             if (!asset.has_value()) return std::unexpected(asset.error());
             return asset->toJSON();
         }},
        {"asset.delete", {Scope::Write}, "Delete an asset unless referenced or forced", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             const std::string id = requireString(params, "id");
             auto deleted = unwrapVoid(client.deleteAsset(id, optionalBool(params, "force", false),
                                                          optionalString(params, "expectedEtag")));
             if (!deleted.has_value()) return std::unexpected(deleted.error());
             return nlohmann::json{{"deleted", id}};
         }},
        {"asset.references", {Scope::Read}, "List cards/templates referencing an asset", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             auto references = unwrap(client.assetReferences(requireString(params, "id")));
             if (!references.has_value()) return std::unexpected(references.error());
             return toJsonArray(*references);
         }},
        {"asset.thumbnail", {Scope::Read}, "Generate or reuse a PNG thumbnail", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             const std::uint32_t maxSize =
                 requireUint32(params, "maxSize", 8, 1024, 128);
             auto thumbnail = unwrap(client.thumbnail(requireString(params, "id"), maxSize));
             if (!thumbnail.has_value()) return std::unexpected(thumbnail.error());
             return thumbnail->toJSON();
         }},
        {"asset.lock", {Scope::Write}, "Reserve an asset for the calling token", false,
         assetLock},
        {"asset.unlock", {Scope::Write}, "Release an asset reservation", false, assetUnlock},
        {"asset.lockStatus", {Scope::Read}, "List asset reservations and stale owners", false,
         assetLockStatus},
        {"handoff.create", {Scope::Write},
         "Hand a card/deck/template/asset to a role for the next stage", false,
         handoffCreate},
        {"handoff.list", {Scope::Read}, "List role handoffs with optional filters", false,
         handoffList},
        {"handoff.get", {Scope::Read}, "Get one role handoff", false, handoffGet},
        {"handoff.accept", {Scope::Write}, "Accept a pending role handoff", false,
         handoffAccept},
        {"handoff.decline", {Scope::Write}, "Decline a pending role handoff", false,
         handoffDecline},
        {"handoff.complete", {Scope::Write}, "Complete an accepted role handoff", false,
         handoffComplete},
        {"handoff.cancel", {Scope::Write},
         "Cancel a pending handoff or any open handoff as an admin", false, handoffCancel},
        {"template.list", {Scope::Read}, "List card visual templates with etags", false,
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) -> Result {
             auto templates = unwrap(client.listTemplates());
             if (!templates.has_value()) return std::unexpected(templates.error());
             return toJsonArray(*templates);
         }},
        {"template.get", {Scope::Read}, "Get one card visual template by id", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             auto cardTemplate = unwrap(client.getTemplate(requireString(params, "id")));
             if (!cardTemplate.has_value()) return std::unexpected(cardTemplate.error());
             return cardTemplate->toJSON();
         }},
        {"template.create", {Scope::Write}, "Create a card visual template", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             auto cardTemplate = unwrap(client.createTemplate(parseTemplate(params)));
             if (!cardTemplate.has_value()) return std::unexpected(cardTemplate.error());
             return cardTemplate->toJSON();
         }},
        {"template.update", {Scope::Write}, "Update a template with optional etag", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             auto cardTemplate = unwrap(client.updateTemplate(
                 parseTemplate(params), optionalString(params, "expectedEtag")));
             if (!cardTemplate.has_value()) return std::unexpected(cardTemplate.error());
             return cardTemplate->toJSON();
         }},
        {"template.delete", {Scope::Write}, "Delete a template unless referenced or forced", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             const std::string id = requireString(params, "id");
             auto deleted = unwrapVoid(
                 client.deleteTemplate(id, optionalBool(params, "force", false),
                                       optionalString(params, "expectedEtag")));
             if (!deleted.has_value()) return std::unexpected(deleted.error());
             return nlohmann::json{{"deleted", id}};
         }},
        {"template.references", {Scope::Read}, "List cards referencing a template", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             auto references = unwrap(client.templateReferences(requireString(params, "id")));
             if (!references.has_value()) return std::unexpected(references.error());
             return toJsonArray(*references);
         }},
        {"authoring.compile", {Scope::Write}, "Compile cards/*.dsl to cards/*.json", false,
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) -> Result {
             auto compiled = unwrap(client.compile());
             if (!compiled.has_value()) return std::unexpected(compiled.error());
             return compiled->toJSON();
         }},
        {"check.run", {Scope::Simulate}, "Run the build-play-read-fix loop", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             agent::CheckOptions options;
             options.compile = optionalBool(params, "compile", true);
             options.simulate = optionalBool(params, "simulate", true);
             auto report = unwrap(client.check(options));
             if (!report.has_value()) return std::unexpected(report.error());
             return report->toJSON();
         }},
        {"simulation.run", {Scope::Simulate}, "Play one deterministic match", false,
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) -> Result {
             auto summary = unwrap(client.run());
             if (!summary.has_value()) return std::unexpected(summary.error());
             return summary->toJSON();
         }},
        {"simulation.massSimulate", {Scope::Simulate}, "Run N deterministic matches", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const std::uint32_t matches = cappedMatches(params, context, 1'000'000);
             auto result = unwrap(client.simulate(
                 matches, jobsParam(params), optionalSeedHash(params, "seedHash"),
                 optionalWritePath(params, "logPath", context)));
             if (!result.has_value()) return std::unexpected(result.error());
             return result->toJSON();
         }},
        {"simulation.balance", {Scope::Simulate}, "Run N matches and aggregate balance", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const std::uint32_t matches = cappedMatches(params, context, 1'000'000);
             auto report = unwrap(client.balance(
                 matches, jobsParam(params), optionalSeedHash(params, "seedHash"),
                 optionalWritePath(params, "logPath", context)));
             if (!report.has_value()) return std::unexpected(report.error());
             return report->toJSON();
         }},
        {"simulation.sensitivity", {Scope::Simulate},
         "Run one leave-one-card-out variant per card/deck pair", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const std::uint32_t matches = cappedMatches(params, context, 1'000'000);
             auto report = unwrap(client.sensitivity(matches, jobsParam(params),
                                                     optionalStringArray(params, "cards")));
             if (!report.has_value()) return std::unexpected(report.error());
             return report->toJSON();
         }},
        {"simulation.matchup", {Scope::Simulate},
         "Run seat-balanced matchup pairs and aggregate a matrix", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             balance::MatchupOptions options;
             const std::uint32_t perOrientationCap = std::min(
                 balance::kMaxMatchupMatchesPerOrientation, context.maxSimulationMatches);
             const std::uint32_t defaultPerOrientation = std::min<std::uint32_t>(
                 16, std::max<std::uint32_t>(1, perOrientationCap / 2));
             options.matchesPerOrientation = requireUint32(
                 params, "matchesPerOrientation", 1, perOrientationCap,
                 std::min(defaultPerOrientation, perOrientationCap));
             options.jobs = jobsParam(params);
             options.deckIds = optionalStringArray(params, "deckIds");
             options.includeMirrors = optionalBool(params, "includeMirrors", false);
             const std::uint32_t totalCap = static_cast<std::uint32_t>(
                 std::min<std::uint64_t>(balance::kMaxMatchupTotalMatches,
                                         context.maxSimulationMatches));
             options.maxMatches =
                 requireUint32(params, "maxMatches", 1, totalCap, totalCap);
             auto report = unwrap(client.matchup(options));
             if (!report.has_value()) return std::unexpected(report.error());
             return report->toJSON();
         }},
        {"simulation.archive", {Scope::Simulate, Scope::Write},
         "Archive one match to a JSONL log", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const auto logPath = requiredWritePath(params, "logPath", context);
             const std::uint64_t checkpointInterval =
                 requireUint32(params, "checkpointInterval", 1, 1'000'000,
                               static_cast<std::uint32_t>(replay::kDefaultCheckpointInterval));
             auto outcome = unwrap(client.archive(logPath, optionalSeedHash(params, "seedHash"),
                                                  checkpointInterval));
             if (!outcome.has_value()) return std::unexpected(outcome.error());
             nlohmann::json result = outcome->summary.toJSON();
             result["match_id"] = outcome->matchId;
             return result;
         }},
        {"simulation.replay", {Scope::Read}, "Seek a replay log to a tick", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const auto logPath = requiredReadPath(params, "logPath", context);
             if (!params.contains("tick")) {
                 paramError("missing-field", "missing required field 'tick'",
                            nlohmann::json{{"field", "tick"}});
             }
             const auto tick = optionalUint64(params, "tick").value_or(0);
             auto state = unwrap(client.replay(logPath, requireString(params, "matchId"), tick));
             if (!state.has_value()) return std::unexpected(state.error());
             return state->toJSON();
         }},
        {"simulation.replayMatches", {Scope::Read}, "List matches in a replay log", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const auto logPath = requiredReadPath(params, "logPath", context);
             auto matches = unwrap(client.replayMatches(logPath));
             if (!matches.has_value()) return std::unexpected(matches.error());
             return toJsonArray(*matches);
         }},
        {"simulation.diagnoseReplay", {Scope::Read},
         "Verify per-tick state checksums or compare two replay matches", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const auto logPath = requiredReadPath(params, "logPath", context);
             std::optional<std::filesystem::path> otherLogPath;
             if (params.contains("otherLogPath")) {
                 otherLogPath = requiredReadPath(params, "otherLogPath", context);
             }
             const std::string matchId = optionalString(params, "matchId").value_or("");
             const std::string otherMatchId =
                 optionalString(params, "otherMatchId").value_or("");
             auto diagnosis =
                 unwrap(client.diagnoseReplay(logPath, matchId, otherLogPath, otherMatchId));
             if (!diagnosis.has_value()) return std::unexpected(diagnosis.error());
             return diagnosis->toJSON();
         }},
        {"approval.list", {Scope::Admin},
         "List queued writes and their structured diffs (admin)", false,
         [](api::Client&, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const std::string state = optionalString(params, "state").value_or("all");
             const std::uint32_t limit = requireUint32(params, "limit", 1, 100, 50);
             const std::uint32_t offset =
                 requireUint32(params, "offset", 0, 1'000'000, 0);
             auto approvals = listApprovals(context.projectPath, state, limit, offset);
             if (!approvals.has_value()) return std::unexpected(approvals.error());
             auto pending = countPendingApprovals(context.projectPath);
             if (!pending.has_value()) return std::unexpected(pending.error());
             nlohmann::json array = nlohmann::json::array();
             for (const auto& entry : *approvals) array.push_back(entry.toViewJSON());
             const std::size_t count = array.size();
             return nlohmann::json{{"approvals", std::move(array)},
                                   {"count", count},
                                   {"offset", offset},
                                   {"pending", *pending}};
         }},
        {"approval.get", {}, "Get one approval (admin or the submitting token)", false,
         [](api::Client&, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const std::string id = requireString(params, "id");
             auto approval = getApproval(context.projectPath, id);
             if (!approval.has_value()) return std::unexpected(approval.error());
             const bool admin = hasScope(context.tokenScopes, Scope::Admin);
             if (!admin && approval->tokenId != context.tokenId) {
                 return std::unexpected(makeError(
                     kRpcForbidden, "approval-forbidden",
                     "only an admin token or the submitting token may read this approval",
                     nlohmann::json{{"id", id}}));
             }
             auto view = approval->toViewJSON();
             if (!admin && !hasScope(context.tokenScopes, Scope::Read)) {
                 view["diff"] = nullptr;
                 view["diff_redacted"] = true;
             }
             return nlohmann::json{{"approval", std::move(view)}};
         }},
        {"approval.approve", {Scope::Admin}, "Approve and execute a queued write once", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const std::string id = requireString(params, "id");
             auto approval = approveApproval(client, context, id);
             if (!approval.has_value()) return std::unexpected(approval.error());
             return nlohmann::json{{"approval", approval->toViewJSON()}};
         }},
        {"approval.reject", {Scope::Admin}, "Reject a queued write without executing it", false,
         [](api::Client&, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const std::string id = requireString(params, "id");
             const std::string reason = optionalString(params, "reason").value_or("");
             auto approval = rejectApproval(context, id, reason);
             if (!approval.has_value()) return std::unexpected(approval.error());
             return nlohmann::json{{"approval", approval->toViewJSON()}};
         }},
        {"code.search", {Scope::Read},
         "Search the API manifest, JSON schemas, and Markdown docs", false,
         [](api::Client&, const nlohmann::json& params, const DispatchContext& context) {
             return codeSearch(params, context);
         }},
        {"code.execute", {}, "Execute a capability-bound JavaScript code-mode script", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) { return codeExecute(client, params, context); }},
        {"vault.status", {Scope::Read}, "Report the service-held vault key state", false,
         vaultStatus},
        {"vault.create", {Scope::Admin},
         "Create a key envelope, unlock the project key, and shred any prior objects on force",
         false, vaultCreate},
        {"vault.unlock", {Scope::Admin}, "Unlock the project key from a key envelope", false,
         vaultUnlock},
        {"vault.recover", {Scope::Admin},
         "Unlock with a one-time recovery code or Shamir shares and consume the wrap", false,
         vaultRecover},
        {"vault.recovery", {Scope::Admin},
         "Mint a fresh one-time recovery code for the held key envelope", false, vaultRecovery},
        {"vault.recoveryShamir", {Scope::Admin},
         "Mint a fresh 2-of-3 Shamir recovery share set for the held key envelope", false,
         vaultRecoveryShamir},
        {"vault.rotate", {Scope::Admin},
         "Rewrap the project key under a new passphrase without re-encrypting objects", false,
         vaultRotate},
        {"vault.rotateProject", {Scope::Admin},
         "Generate a new project KEK and rewrap every object header", false,
         vaultRotateProject},
        {"vault.lock", {Scope::Admin}, "Zeroize the service-held project key", false, vaultLock},
        {"object.list", {Scope::Read}, "List sealed virtual objects and their metadata", false,
         objectList},
        {"object.read", {Scope::Read}, "Read and authenticate one sealed object", false,
         objectRead},
        {"object.view", {Scope::Read},
         "Return a code-like text/schema view of one sealed object", false, objectView},
        {"object.write", {Scope::Write}, "Seal and atomically write one virtual object", false,
         objectWrite},
        {"object.delete", {Scope::Write}, "Authenticate then shred one sealed object", false,
         objectDelete},
        {"object.history", {Scope::Read},
         "List sealed object revisions including the current one", false, objectHistory},
        {"object.diff", {Scope::Read},
         "Diff two sealed object revisions as text lines and JSON changes", false, objectDiff},
        {"service.ping", {}, "Liveness check", false,
         [](api::Client&, const nlohmann::json&, const DispatchContext&) -> Result {
             return nlohmann::json{{"pong", true}, {"service_version", kServiceVersion}};
         }},
        {"service.status", {Scope::Read}, "Read service status", false, statusHandler},
        {"service.manifest", {Scope::Read}, "Return the service method manifest", false,
         [](api::Client&, const nlohmann::json&, const DispatchContext&) -> Result {
             return serviceManifest();
         }},
        {"service.shutdown", {Scope::Admin}, "Stop the service after this response", false,
         [](api::Client&, const nlohmann::json&, const DispatchContext&) -> Result {
             return nlohmann::json{{"stopping", true}};
         }},
    };
    return table;
}

}  // namespace

const std::vector<MethodSpec>& methods() { return methodTable(); }

const MethodSpec* findMethod(const std::string& name) {
    for (const auto& method : methodTable()) {
        if (method.name == name) return &method;
    }
    return nullptr;
}

bool requiresScope(const MethodSpec& method, Scope scope) { return hasScope(method.scopes, scope); }

std::expected<nlohmann::json, ServiceError>
dispatch(api::Client& client, const std::string& method, const nlohmann::json& params,
         const DispatchContext& context) {
    const MethodSpec* spec = findMethod(method);
    if (spec == nullptr) {
        return std::unexpected(makeError(kRpcMethodNotFound, "method-not-found",
                                         "unknown method: " + method,
                                         nlohmann::json{{"method", method}}));
    }
    // Project-wide write serialization: concurrent clients writing through
    // this service cannot interleave read-modify-write sequences or temp-file
    // races. Approval execution takes the same recursive lock across its
    // precondition recheck and dispatch.
    std::unique_lock<std::recursive_mutex> mutationGuard;
    if (requiresWriteForParams(*spec, method)) {
        mutationGuard = std::unique_lock<std::recursive_mutex>(projectMutationMutex());
    }
    try {
        auto assetUnlocked = enforceAssetLock(method, params, context);
        if (!assetUnlocked.has_value()) return std::unexpected(assetUnlocked.error());
        auto result = spec->handler(client, params, context);
        // A successful mutation of a sealed project is resealed immediately so
        // the Git-visible ciphertext never lags behind the working tree.
        if (result.has_value() && context.vaultKey != nullptr &&
            requiresWriteForParams(*spec, method) &&
            method.rfind("object.", 0) != 0 && method.rfind("vault.", 0) != 0 &&
            method.rfind("approval.", 0) != 0 && method.rfind("project.", 0) != 0 &&
            method != "asset.lock" && method != "asset.unlock" &&
            method.rfind("handoff.", 0) != 0) {
            auto sealedState = readSealedProjectState(context.projectPath);
            if (!sealedState.has_value()) {
                return std::unexpected(makeError(
                    kRpcApiError, "project-reseal-failed",
                    "the write succeeded but the sealed-project state could not be read: " +
                        sealedState.error().message,
                    nlohmann::json{{"mutation_applied", true}}));
            }
            if (sealedState->sealed) {
                auto resealed = context.vaultKey->withKey(
                    [&](const vault::ProjectKey& key) -> std::expected<void, ServiceError> {
                        return resealSealedProjectChanges(context.projectPath, key);
                    });
                if (!resealed.has_value()) {
                    nlohmann::json data = resealed.error().data;
                    if (!data.is_object()) data = nlohmann::json::object();
                    data["mutation_applied"] = true;
                    return std::unexpected(makeError(
                        kRpcApiError, "project-reseal-failed",
                        "the write succeeded but the sealed project could not be updated: " +
                            resealed.error().message,
                        std::move(data)));
                }
            }
        }
        return result;
    } catch (const ParamError& error) {
        return std::unexpected(error.error);
    } catch (const nlohmann::json::exception&) {
        return std::unexpected(makeError(kRpcInvalidParams, "invalid-params",
                                         "invalid params for method '" + method + "'",
                                         nlohmann::json{{"method", method}}));
    } catch (const std::exception&) {
        return std::unexpected(makeError(kRpcInternalError, "internal-error",
                                         "internal service error",
                                         nlohmann::json{{"method", method}}));
    }
}

}  // namespace voyabon::service::detail

namespace voyabon::service {

nlohmann::json serviceManifest() {
    nlohmann::json serviceMethods = nlohmann::json::array();
    serviceMethods.push_back(nlohmann::json{
        {"name", "service.hello"},
        {"scopes", nlohmann::json::array()},
        {"description", "Authenticate and bind this connection to a token"},
        {"handshake", true}});
    for (const auto& method : detail::methods()) {
        nlohmann::json entry{{"name", method.name},
                             {"scopes", scopeNames(method.scopes)},
                             {"description", method.description},
                             {"handshake", method.handshake}};
        if (method.name == "check.run") {
            entry["write_when"] = nlohmann::json::array({"compile"});
        } else if (method.name == "simulation.massSimulate" ||
                   method.name == "simulation.balance") {
            entry["write_when"] = nlohmann::json::array({"logPath"});
        }
        serviceMethods.push_back(std::move(entry));
    }

    nlohmann::json apiMethods = nlohmann::json::array();
    for (const auto& method : detail::methods()) {
        if (method.name.rfind("service.", 0) == 0) continue;
        if (method.name.rfind("approval.", 0) == 0) continue;
        if (method.name.rfind("code.", 0) == 0) continue;
        if (method.name.rfind("vault.", 0) == 0) continue;
        if (method.name.rfind("object.", 0) == 0) continue;
        if (method.name == "asset.lock" || method.name == "asset.unlock" ||
            method.name == "asset.lockStatus" ||
            method.name.rfind("handoff.", 0) == 0) {
            continue;
        }
        if (method.name == "project.list" || method.name == "project.read" ||
            method.name == "project.view" || method.name == "project.diff" ||
            method.name == "project.history" ||
            method.name == "project.mergePreview" ||
            method.name.rfind("project.seal", 0) == 0 ||
            method.name.rfind("project.unseal", 0) == 0) {
            continue;
        }
        nlohmann::json entry{{"name", method.name},
                             {"scopes", scopeNames(method.scopes)},
                             {"description", method.description}};
        if (method.name == "check.run") {
            entry["write_when"] = nlohmann::json::array({"compile"});
        } else if (method.name == "simulation.massSimulate" ||
                   method.name == "simulation.balance") {
            entry["write_when"] = nlohmann::json::array({"logPath"});
        }
        apiMethods.push_back(std::move(entry));
    }

    nlohmann::json roles = nlohmann::json::array();
    for (const auto& name : RolePreset::names()) {
        const auto role = RolePreset::find(name);
        if (!role.has_value()) continue;
        roles.push_back(nlohmann::json{{"name", role->name},
                                       {"scopes", scopeNames(role->scopes)},
                                       {"approval", approvalName(role->approval)}});
    }

    return nlohmann::json{
        {"api_version", api::Client::describe().at("api_version")},
        {"api_methods", std::move(apiMethods)},
        {"approval_modes", nlohmann::json::array({"auto", "queue"})},
        {"approval_states",
         nlohmann::json::array({"pending", "executing", "approved", "rejected", "failed"})},
        {"handoff_states",
         nlohmann::json::array(
             {"pending", "accepted", "declined", "completed", "cancelled"})},
        {"protocol_version", kServiceProtocolVersion},
        {"roles", std::move(roles)},
        {"scopes", nlohmann::json::array({"read", "write", "simulate", "admin"})},
        {"service_methods", std::move(serviceMethods)},
        {"service_version", kServiceVersion}};
}

}  // namespace voyabon::service

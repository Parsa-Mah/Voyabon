// voyabon-service - explicit API dispatch table and scoped method manifest.
#include <algorithm>
#include <array>
#include <cstdint>
#include <exception>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "approval.hpp"
#include "asset_locks.hpp"
#include "document_history.hpp"
#include "handoff.hpp"
#include "internal.hpp"
#include "manifest.hpp"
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

voyabon::duel::FormatRules parseFormatRulesParam(const nlohmann::json& params,
                                                 const char* field) {
    const auto found = params.find(field);
    if (found == params.end() || found->is_null()) return {};
    auto parsed = voyabon::duel::FormatRules::fromJSON(*found);
    if (!parsed.has_value()) {
        paramError("invalid-value", parsed.error().message, parsed.error().context);
    }
    return *parsed;
}

voyabon::duel::SideboardPlan parseSideboardPlan(const nlohmann::json& value,
                                                const std::string& field) {
    auto parsed = voyabon::duel::SideboardPlan::fromJSON(value);
    if (!parsed.has_value()) {
        paramError("invalid-value", "'" + field + "': " + parsed.error().message,
                   parsed.error().context);
    }
    return *parsed;
}

std::array<std::vector<voyabon::duel::SideboardPlan>, 2>
parseSideboardsParam(const nlohmann::json& params) {
    std::array<std::vector<voyabon::duel::SideboardPlan>, 2> sideboards;
    const auto found = params.find("sideboards");
    if (found == params.end() || found->is_null()) return sideboards;
    if (!found->is_array() || found->size() != 2) {
        paramError("invalid-type", "'sideboards' must be an array of two seat plan arrays",
                   nlohmann::json{{"field", "sideboards"}});
    }
    for (std::size_t seat = 0; seat < 2; ++seat) {
        const auto& plans = (*found)[seat];
        if (!plans.is_array()) {
            paramError("invalid-type",
                       "'sideboards[" + std::to_string(seat) + "]' must be an array",
                       nlohmann::json{{"field", "sideboards"}, {"seat", seat}});
        }
        for (std::size_t index = 0; index < plans.size(); ++index) {
            sideboards[seat].push_back(parseSideboardPlan(
                plans[index],
                "sideboards[" + std::to_string(seat) + "][" + std::to_string(index) + "]"));
        }
    }
    return sideboards;
}

void parseAiPoliciesParam(const nlohmann::json& params,
                          voyabon::duel::DuelRunOptions& options) {
    const auto found = params.find("aiPolicies");
    if (found == params.end() || found->is_null()) return;
    if (!found->is_array() || found->size() != 2) {
        paramError("invalid-type",
                   "'aiPolicies' must be an array of two seat policies (null entries allowed)",
                   nlohmann::json{{"field", "aiPolicies"}});
    }
    for (std::size_t seat = 0; seat < 2; ++seat) {
        const auto& item = (*found)[seat];
        if (item.is_null()) continue;
        auto parsed = voyabon::duel::AiPolicy::fromJSON(item);
        if (!parsed.has_value()) {
            paramError("invalid-value",
                       "'aiPolicies[" + std::to_string(seat) + "]': " + parsed.error().message,
                       parsed.error().context);
        }
        options.aiPolicies[seat] = *parsed;
    }
}

voyabon::duel::LimitedPool parseLimitedPoolParam(const nlohmann::json& params) {
    const auto found = params.find("pool");
    if (found == params.end() || found->is_null()) {
        paramError("missing-field", "missing required field 'pool'",
                   nlohmann::json{{"field", "pool"}});
    }
    if (!found->is_object()) {
        paramError("invalid-type", "'pool' must be an object",
                   nlohmann::json{{"field", "pool"}});
    }
    voyabon::duel::LimitedPool pool;
    pool.seat = requireUint32(*found, "seat", 0, 1'000'000, 0);
    const auto cards = found->find("cards");
    if (cards == found->end() || !cards->is_array()) {
        paramError("missing-field", "'pool.cards' must be an array",
                   nlohmann::json{{"field", "pool.cards"}});
    }
    for (std::size_t index = 0; index < cards->size(); ++index) {
        const auto& item = (*cards)[index];
        const std::string field = "pool.cards[" + std::to_string(index) + "]";
        if (!item.is_object()) {
            paramError("invalid-type", "'" + field + "' must be an object",
                       nlohmann::json{{"field", field}});
        }
        const std::string cardId = requireString(item, "card");
        const std::uint32_t quantity =
            requireUint32(item, "quantity", 1, 100'000, 1);
        pool.cards.emplace_back(cardId, quantity);
    }
    return pool;
}

struct HandlerEntry {
    std::string name;
    Handler handler;
};

const std::vector<HandlerEntry>& handlerTable() {
    static const std::vector<HandlerEntry> table = {
        {"project.inspect",
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) {
             return Result(client.inspect().toJSON());
         }},
        {"project.validate",
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) {
             return Result(client.inspect().toJSON());
         }},
        {"project.schema",
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             const std::string kind = optionalString(params, "kind").value_or("all");
             auto schema = unwrap(client.schema(kind));
             if (!schema.has_value()) return std::unexpected(schema.error());
             return *schema;
         }},
        {"project.index",
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) -> Result {
             auto index = unwrap(client.projectIndex());
             if (!index.has_value()) return std::unexpected(index.error());
             return index->toJSON();
         }},
        {"project.list", projectList},
        {"project.read", projectRead},
        {"project.view", projectView},
        {"project.diff", projectDiff},
        {"project.history", projectHistory},
        {"project.mergePreview", projectMergePreview},
        {"project.sealStatus", projectSealStatus},
        {"project.seal", projectSeal},
        {"project.unseal", projectUnseal},
        {"card.list",
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) -> Result {
             auto cards = unwrap(client.listCards());
             if (!cards.has_value()) return std::unexpected(cards.error());
             return toJsonArray(*cards);
         }},
        {"card.get",
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             auto card = unwrap(client.getCard(requireString(params, "id")));
             if (!card.has_value()) return std::unexpected(card.error());
             return card->toJSON();
         }},
        {"card.create",
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             auto card = unwrap(client.createCard(parseCard(params)));
             if (!card.has_value()) return std::unexpected(card.error());
             return card->toJSON();
         }},
        {"card.update",
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             auto card = unwrap(
                 client.updateCard(parseCard(params), optionalString(params, "expectedEtag")));
             if (!card.has_value()) return std::unexpected(card.error());
             return card->toJSON();
         }},
        {"card.addEffect",
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             auto card = unwrap(client.addEffect(requireString(params, "cardId"),
                                                 parseEffect(params),
                                                 optionalString(params, "expectedEtag")));
             if (!card.has_value()) return std::unexpected(card.error());
             return card->toJSON();
         }},
        {"card.delete",
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             const std::string id = requireString(params, "id");
             auto deleted = unwrapVoid(client.deleteCard(id, optionalBool(params, "force", false),
                                                         optionalString(params, "expectedEtag")));
             if (!deleted.has_value()) return std::unexpected(deleted.error());
             return nlohmann::json{{"deleted", id}};
         }},
        {"deck.list",
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) -> Result {
             auto decks = unwrap(client.listDecks());
             if (!decks.has_value()) return std::unexpected(decks.error());
             return toJsonArray(*decks);
         }},
        {"deck.get",
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             auto deck = unwrap(client.getDeck(requireString(params, "id")));
             if (!deck.has_value()) return std::unexpected(deck.error());
             return deck->toJSON();
         }},
        {"deck.update",
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             auto deck = unwrap(
                 client.updateDeck(parseDeck(params), optionalString(params, "expectedEtag")));
             if (!deck.has_value()) return std::unexpected(deck.error());
             return deck->toJSON();
         }},
        {"asset.list",
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) -> Result {
             auto assets = unwrap(client.listAssets());
             if (!assets.has_value()) return std::unexpected(assets.error());
             return toJsonArray(*assets);
         }},
        {"asset.get",
         [](api::Client& client, const nlohmann::json& params, const DispatchContext&) -> Result {
             auto asset = unwrap(client.getAsset(requireString(params, "id")));
             if (!asset.has_value()) return std::unexpected(asset.error());
             return asset->toJSON();
         }},
        {"asset.import",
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
        {"asset.update",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             auto asset = unwrap(client.updateAsset(requireString(params, "id"),
                                                    parseAssetPatch(params),
                                                    optionalString(params, "expectedEtag")));
             if (!asset.has_value()) return std::unexpected(asset.error());
             return asset->toJSON();
         }},
        {"asset.reimport",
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
        {"asset.delete",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             const std::string id = requireString(params, "id");
             auto deleted = unwrapVoid(client.deleteAsset(id, optionalBool(params, "force", false),
                                                          optionalString(params, "expectedEtag")));
             if (!deleted.has_value()) return std::unexpected(deleted.error());
             return nlohmann::json{{"deleted", id}};
         }},
        {"asset.references",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             auto references = unwrap(client.assetReferences(requireString(params, "id")));
             if (!references.has_value()) return std::unexpected(references.error());
             return toJsonArray(*references);
         }},
        {"asset.thumbnail",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             const std::uint32_t maxSize =
                 requireUint32(params, "maxSize", 8, 1024, 128);
             auto thumbnail = unwrap(client.thumbnail(requireString(params, "id"), maxSize));
             if (!thumbnail.has_value()) return std::unexpected(thumbnail.error());
             return thumbnail->toJSON();
         }},
        {"asset.lock", assetLock},
        {"asset.unlock", assetUnlock},
        {"asset.lockStatus", assetLockStatus},
        {"handoff.create", handoffCreate},
        {"handoff.list", handoffList},
        {"handoff.get", handoffGet},
        {"handoff.accept", handoffAccept},
        {"handoff.decline", handoffDecline},
        {"handoff.complete", handoffComplete},
        {"handoff.cancel", handoffCancel},
        {"template.list",
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) -> Result {
             auto templates = unwrap(client.listTemplates());
             if (!templates.has_value()) return std::unexpected(templates.error());
             return toJsonArray(*templates);
         }},
        {"template.get",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             auto cardTemplate = unwrap(client.getTemplate(requireString(params, "id")));
             if (!cardTemplate.has_value()) return std::unexpected(cardTemplate.error());
             return cardTemplate->toJSON();
         }},
        {"template.create",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             auto cardTemplate = unwrap(client.createTemplate(parseTemplate(params)));
             if (!cardTemplate.has_value()) return std::unexpected(cardTemplate.error());
             return cardTemplate->toJSON();
         }},
        {"template.update",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             auto cardTemplate = unwrap(client.updateTemplate(
                 parseTemplate(params), optionalString(params, "expectedEtag")));
             if (!cardTemplate.has_value()) return std::unexpected(cardTemplate.error());
             return cardTemplate->toJSON();
         }},
        {"template.delete",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             const std::string id = requireString(params, "id");
             auto deleted = unwrapVoid(
                 client.deleteTemplate(id, optionalBool(params, "force", false),
                                       optionalString(params, "expectedEtag")));
             if (!deleted.has_value()) return std::unexpected(deleted.error());
             return nlohmann::json{{"deleted", id}};
         }},
        {"template.references",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             auto references = unwrap(client.templateReferences(requireString(params, "id")));
             if (!references.has_value()) return std::unexpected(references.error());
             return toJsonArray(*references);
         }},
        {"authoring.compile",
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) -> Result {
             auto compiled = unwrap(client.compile());
             if (!compiled.has_value()) return std::unexpected(compiled.error());
             return compiled->toJSON();
         }},
        {"check.run",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             agent::CheckOptions options;
             options.compile = optionalBool(params, "compile", true);
             options.simulate = optionalBool(params, "simulate", true);
             auto report = unwrap(client.check(options));
             if (!report.has_value()) return std::unexpected(report.error());
             return report->toJSON();
         }},
        {"simulation.run",
         [](api::Client& client, const nlohmann::json&, const DispatchContext&) -> Result {
             auto summary = unwrap(client.run());
             if (!summary.has_value()) return std::unexpected(summary.error());
             return summary->toJSON();
         }},
        {"simulation.massSimulate",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const std::uint32_t matches = cappedMatches(params, context, 1'000'000);
             auto result = unwrap(client.simulate(
                 matches, jobsParam(params), optionalSeedHash(params, "seedHash"),
                 optionalWritePath(params, "logPath", context)));
             if (!result.has_value()) return std::unexpected(result.error());
             return result->toJSON();
         }},
        {"simulation.balance",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const std::uint32_t matches = cappedMatches(params, context, 1'000'000);
             auto report = unwrap(client.balance(
                 matches, jobsParam(params), optionalSeedHash(params, "seedHash"),
                 optionalWritePath(params, "logPath", context)));
             if (!report.has_value()) return std::unexpected(report.error());
             return report->toJSON();
         }},
        {"simulation.sensitivity",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const std::uint32_t matches = cappedMatches(params, context, 1'000'000);
             auto report = unwrap(client.sensitivity(matches, jobsParam(params),
                                                     optionalStringArray(params, "cards")));
             if (!report.has_value()) return std::unexpected(report.error());
             return report->toJSON();
         }},
        {"simulation.matchup",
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
        {"format.validateDeck",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             const auto rules = parseFormatRulesParam(params, "rules");
             auto validation = unwrap(
                 client.validateDeckFormat(requireString(params, "deckId"), rules));
             if (!validation.has_value()) return std::unexpected(validation.error());
             return validation->toJSON();
         }},
        {"format.sideboardPreview",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             const std::string deckId = requireString(params, "deckId");
             voyabon::duel::SideboardPlan plan;
             const auto planIt = params.find("plan");
             if (planIt != params.end() && !planIt->is_null()) {
                 plan = parseSideboardPlan(*planIt, "plan");
             }
             std::optional<voyabon::duel::FormatRules> rules;
             const auto rulesIt = params.find("rules");
             if (rulesIt != params.end() && !rulesIt->is_null()) {
                 rules = parseFormatRulesParam(params, "rules");
             }
             auto deck = unwrap(client.previewSideboard(deckId, plan, rules));
             if (!deck.has_value()) return std::unexpected(deck.error());
             return api::deckToJSON(*deck);
         }},
        {"meta.series",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             voyabon::duel::SeriesOptions options;
             options.bestOf = requireUint32(params, "bestOf", 1, voyabon::duel::kMaxSeriesBestOf,
                                            1);
             options.seedHashOverride = optionalSeedHash(params, "seedHash");
             const auto rulesIt = params.find("formatRules");
             if (rulesIt != params.end() && !rulesIt->is_null()) {
                 options.formatRules = parseFormatRulesParam(params, "formatRules");
             }
             options.sideboards = parseSideboardsParam(params);
             parseAiPoliciesParam(params, options.runOptions);
             auto result = unwrap(client.runSeries(options));
             if (!result.has_value()) return std::unexpected(result.error());
             return result->toJSON();
         }},
        {"meta.sealed",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             voyabon::duel::SealedOptions options;
             options.seed = optionalSeedHash(params, "seedHash");
             options.seats = requireUint32(params, "seats", 1,
                                           voyabon::duel::kMaxLimitedSeats, 2);
             options.packsPerSeat =
                 requireUint32(params, "packsPerSeat", 1,
                               voyabon::duel::kMaxLimitedPacksPerSeat, 6);
             options.cardsPerPack =
                 requireUint32(params, "cardsPerPack", 1,
                               voyabon::duel::kMaxLimitedCardsPerPack, 15);
             options.cardCopiesPerPack =
                 requireUint32(params, "cardCopiesPerPack", 1,
                               voyabon::duel::kMaxLimitedCardCopiesPerPack, 4);
             auto result = unwrap(client.sealedPools(options));
             if (!result.has_value()) return std::unexpected(result.error());
             return result->toJSON();
         }},
        {"meta.draft",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             voyabon::duel::DraftOptions options;
             options.seed = optionalSeedHash(params, "seedHash");
             options.seats = requireUint32(params, "seats", 1,
                                           voyabon::duel::kMaxLimitedSeats, 2);
             options.packsPerSeat =
                 requireUint32(params, "packsPerSeat", 1,
                               voyabon::duel::kMaxLimitedPacksPerSeat, 3);
             options.cardsPerPack =
                 requireUint32(params, "cardsPerPack", 1,
                               voyabon::duel::kMaxLimitedCardsPerPack, 15);
             options.cardCopiesPerPack =
                 requireUint32(params, "cardCopiesPerPack", 1,
                               voyabon::duel::kMaxLimitedCardCopiesPerPack, 4);
             auto result = unwrap(client.draftPools(options));
             if (!result.has_value()) return std::unexpected(result.error());
             return result->toJSON();
         }},
        {"meta.buildLimitedDeck",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             const auto pool = parseLimitedPoolParam(params);
             std::optional<voyabon::duel::FormatRules> rules;
             const auto rulesIt = params.find("rules");
             if (rulesIt != params.end() && !rulesIt->is_null()) {
                 rules = parseFormatRulesParam(params, "rules");
             }
             const std::uint32_t mainDeckSize =
                 requireUint32(params, "mainDeckSize", 0,
                               static_cast<std::uint32_t>(
                                   voyabon::core::kMaxDeckSize),
                               0);
             auto deck = unwrap(client.buildLimitedDeck(
                 pool, requireString(params, "deckId"), mainDeckSize, rules));
             if (!deck.has_value()) return std::unexpected(deck.error());
             return api::deckToJSON(*deck);
         }},
        {"meta.tournament",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext&) -> Result {
             voyabon::duel::TournamentOptions options;
             options.bestOf = requireUint32(params, "bestOf", 1,
                                            voyabon::duel::kMaxSeriesBestOf, 1);
             options.seedHashOverride = optionalSeedHash(params, "seedHash");
             options.deckIds = optionalStringArray(params, "deckIds");
             const auto rulesIt = params.find("formatRules");
             if (rulesIt != params.end() && !rulesIt->is_null()) {
                 options.formatRules = parseFormatRulesParam(params, "formatRules");
             }
             parseAiPoliciesParam(params, options.runOptions);
             auto result = unwrap(client.runTournament(options));
             if (!result.has_value()) return std::unexpected(result.error());
             return result->toJSON();
         }},
        {"simulation.archive",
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
        {"simulation.replay",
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
        {"simulation.replayMatches",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const auto logPath = requiredReadPath(params, "logPath", context);
             auto matches = unwrap(client.replayMatches(logPath));
             if (!matches.has_value()) return std::unexpected(matches.error());
             return toJsonArray(*matches);
         }},
        {"simulation.diagnoseReplay",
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
        {"approval.list",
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
        {"approval.get",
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
        {"approval.approve",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const std::string id = requireString(params, "id");
             auto approval = approveApproval(client, context, id);
             if (!approval.has_value()) return std::unexpected(approval.error());
             return nlohmann::json{{"approval", approval->toViewJSON()}};
         }},
        {"approval.reject",
         [](api::Client&, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const std::string id = requireString(params, "id");
             const std::string reason = optionalString(params, "reason").value_or("");
             auto approval = rejectApproval(context, id, reason);
             if (!approval.has_value()) return std::unexpected(approval.error());
             return nlohmann::json{{"approval", approval->toViewJSON()}};
         }},
        {"code.search",
         [](api::Client&, const nlohmann::json& params, const DispatchContext& context) {
             return codeSearch(params, context);
         }},
        {"code.execute",
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) { return codeExecute(client, params, context); }},
        {"vault.status", vaultStatus},
        {"vault.create", vaultCreate},
        {"vault.unlock", vaultUnlock},
        {"vault.recover", vaultRecover},
        {"vault.recovery", vaultRecovery},
        {"vault.recoveryShamir", vaultRecoveryShamir},
        {"vault.rotate", vaultRotate},
        {"vault.rotateProject", vaultRotateProject},
        {"vault.lock", vaultLock},
        {"object.list", objectList},
        {"object.read", objectRead},
        {"object.view", objectView},
        {"object.write", objectWrite},
        {"object.delete", objectDelete},
        {"object.history", objectHistory},
        {"object.diff", objectDiff},
        {"service.ping",
         [](api::Client&, const nlohmann::json&, const DispatchContext&) -> Result {
             return nlohmann::json{{"pong", true}, {"service_version", kServiceVersion}};
         }},
        {"service.status", statusHandler},
        {"service.manifest",
         [](api::Client&, const nlohmann::json&, const DispatchContext&) -> Result {
             return serviceManifest();
         }},
        {"service.shutdown",
         [](api::Client&, const nlohmann::json&, const DispatchContext&) -> Result {
             return nlohmann::json{{"stopping", true}};
         }},
    };
    return table;
}

const std::vector<MethodSpec>& methodTable() {
    static const std::vector<MethodSpec> table = [] {
        std::vector<MethodSpec> specs;
        const auto& handlers = handlerTable();
        const auto& metadata = methodMetadata();
        specs.reserve(metadata.size());
        for (const auto& description : metadata) {
            const auto found = std::find_if(
                handlers.begin(), handlers.end(),
                [&](const HandlerEntry& entry) { return entry.name == description.name; });
            if (found == handlers.end()) {
                throw std::logic_error("service handler missing for method: " +
                                       description.name);
            }
            specs.push_back(MethodSpec{description.name, description.scopes,
                                       description.description, description.handshake,
                                       found->handler});
        }
        if (specs.size() != handlers.size()) {
            throw std::logic_error("service handler table has an unknown or duplicate method");
        }
        return specs;
    }();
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
    const MethodSpec* spec = nullptr;
    try {
        spec = findMethod(method);
    } catch (const std::exception&) {
        return std::unexpected(makeError(kRpcInternalError, "internal-error",
                                         "service method table is invalid",
                                         nlohmann::json{{"method", method}}));
    }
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
    if (requiresWriteForParams(*spec, params)) {
        mutationGuard = std::unique_lock<std::recursive_mutex>(projectMutationMutex());
    }
    try {
        auto assetUnlocked = enforceAssetLock(method, params, context);
        if (!assetUnlocked.has_value()) return std::unexpected(assetUnlocked.error());
        auto result = spec->handler(client, params, context);
        // A successful mutation of a sealed project is resealed immediately so
        // the Git-visible ciphertext never lags behind the working tree.
        if (result.has_value() && context.vaultKey != nullptr &&
            requiresWriteForParams(*spec, params) &&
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

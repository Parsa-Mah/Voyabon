// voyabon-service - explicit API dispatch table and scoped method manifest.
#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "internal.hpp"
#include "voyabon/api.hpp"
#include "voyabon/balance.hpp"
#include "voyabon/card_template.hpp"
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

ServiceError invalidValue(std::string serviceCode, std::string message, nlohmann::json data) {
    return makeError(kRpcInvalidParams, std::move(serviceCode), std::move(message),
                     std::move(data));
}

core::CardDefinition parseCard(const nlohmann::json& params) {
    const nlohmann::json& cardValue = params.at("card");
    requireObject(cardValue, "card");
    auto parsed = core::CardDefinition::fromJSON(cardValue);
    if (!parsed.has_value()) {
        throw ParamError{invalidValue("invalid-card", parsed.error().message,
                                      parsed.error().toJSON())};
    }
    return std::move(*parsed);
}

core::EffectRecord parseEffect(const nlohmann::json& params) {
    const nlohmann::json& effectValue = params.at("effect");
    requireObject(effectValue, "effect");
    auto parsed = core::EffectRecord::fromJSON(effectValue);
    if (!parsed.has_value()) {
        throw ParamError{invalidValue("invalid-effect", parsed.error().message,
                                      parsed.error().toJSON())};
    }
    return std::move(*parsed);
}

core::Deck parseDeck(const nlohmann::json& params) {
    const nlohmann::json& deckValue = params.at("deck");
    requireObject(deckValue, "deck");
    core::Deck deck;
    deck.id = requireString(deckValue, "id");
    const auto cardsIt = deckValue.find("cards");
    if (cardsIt == deckValue.end() || !cardsIt->is_array()) {
        paramError("invalid-deck", "'deck.cards' must be an array",
                   nlohmann::json{{"field", "deck.cards"}});
    }
    for (const auto& entry : *cardsIt) {
        if (!entry.is_object()) {
            paramError("invalid-deck", "every deck entry must be an object",
                       nlohmann::json{{"field", "deck.cards"}});
        }
        const std::string cardId = requireString(entry, "card");
        if (!entry.contains("quantity")) {
            paramError("missing-field", "deck entry is missing 'quantity'",
                       nlohmann::json{{"field", "deck.cards.quantity"}});
        }
        const std::uint32_t quantity =
            requireUint32(entry, "quantity", 1, 100000, 1);
        deck.cards.emplace_back(cardId, quantity);
    }
    return deck;
}

api::AssetMetadataPatch parseAssetPatch(const nlohmann::json& params) {
    api::AssetMetadataPatch patch;
    if (params.contains("tags")) patch.tags = optionalStringArray(params, "tags");
    if (params.contains("license")) patch.license = optionalString(params, "license").value_or("");
    if (params.contains("source")) patch.source = optionalString(params, "source").value_or("");
    if (params.contains("source_note")) {
        patch.source = optionalString(params, "source_note").value_or("");
    }
    return patch;
}

api::CardTemplate parseTemplate(const nlohmann::json& params) {
    const nlohmann::json& templateValue = params.at("template");
    requireObject(templateValue, "template");
    auto parsed = api::CardTemplate::fromJSON(templateValue);
    if (!parsed.has_value()) {
        throw ParamError{invalidValue("invalid-template", parsed.error().message,
                                      parsed.error().toJSON())};
    }
    return std::move(*parsed);
}

std::optional<std::filesystem::path> optionalWritePath(const nlohmann::json& params,
                                                       const std::string& field,
                                                       const DispatchContext& context) {
    const auto value = optionalString(params, field);
    if (!value.has_value() || value->empty()) return std::nullopt;
    auto resolved = resolveWritePath(context.projectPath, *value);
    if (!resolved.has_value()) throw ParamError{resolved.error()};
    return *resolved;
}

std::filesystem::path requiredReadPath(const nlohmann::json& params, const std::string& field,
                                       const DispatchContext& context) {
    const std::string value = requireString(params, field);
    auto resolved = resolveReadPath(context.projectPath, value);
    if (!resolved.has_value()) throw ParamError{resolved.error()};
    return *resolved;
}

std::filesystem::path requiredWritePath(const nlohmann::json& params, const std::string& field,
                                        const DispatchContext& context) {
    const std::string value = requireString(params, field);
    auto resolved = resolveWritePath(context.projectPath, value);
    if (!resolved.has_value()) throw ParamError{resolved.error()};
    return *resolved;
}

std::uint32_t cappedMatches(const nlohmann::json& params, const DispatchContext& context,
                            const std::uint32_t maximum) {
    if (!params.contains("matches")) {
        paramError("missing-field", "missing required field 'matches'",
                   nlohmann::json{{"field", "matches"}});
    }
    const std::uint32_t cap = std::min(maximum, context.maxSimulationMatches);
    return requireUint32(params, "matches", 1, cap, 1);
}

std::uint32_t jobsParam(const nlohmann::json& params) {
    return requireUint32(params, "jobs", 0, kDefaultMaxJobs, 0);
}

Result statusHandler(api::Client&, const nlohmann::json&, const DispatchContext& context) {
    return nlohmann::json{{"active_clients", context.activeClients},
                          {"api_version", api::Client::describe().at("api_version")},
                          {"audit_seq", context.lastAuditSeq},
                          {"endpoint", context.endpoint},
                          {"project", context.projectPath.string()},
                          {"protocol_version", kServiceProtocolVersion},
                          {"service_version", kServiceVersion},
                          {"tokens", context.tokenCount}};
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
                                                 parseEffect(params)));
             if (!card.has_value()) return std::unexpected(card.error());
             return card->toJSON();
         }},
        {"card.delete", {Scope::Write}, "Delete a card unless referenced or forced", false,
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
                 resolveImportPath(context.projectPath, context.importRoots, source);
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
                 resolveImportPath(context.projectPath, context.importRoots, source);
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
                 matches, jobsParam(params), optionalUint64(params, "seedHash"),
                 optionalWritePath(params, "logPath", context)));
             if (!result.has_value()) return std::unexpected(result.error());
             return result->toJSON();
         }},
        {"simulation.balance", {Scope::Simulate}, "Run N matches and aggregate balance", false,
         [](api::Client& client, const nlohmann::json& params,
            const DispatchContext& context) -> Result {
             const std::uint32_t matches = cappedMatches(params, context, 1'000'000);
             auto report = unwrap(client.balance(
                 matches, jobsParam(params), optionalUint64(params, "seedHash"),
                 optionalWritePath(params, "logPath", context)));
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
             auto outcome = unwrap(client.archive(logPath, optionalUint64(params, "seedHash"),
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
    try {
        return spec->handler(client, params, context);
    } catch (const ParamError& error) {
        return std::unexpected(error.error);
    } catch (const nlohmann::json::exception& error) {
        return std::unexpected(makeError(kRpcInvalidParams, "invalid-params",
                                         std::string("invalid params: ") + error.what(),
                                         nlohmann::json{{"method", method}}));
    } catch (const std::exception& error) {
        return std::unexpected(makeError(kRpcInternalError, "internal-error",
                                         std::string("internal error: ") + error.what(),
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
        serviceMethods.push_back(nlohmann::json{{"name", method.name},
                                                {"scopes", scopeNames(method.scopes)},
                                                {"description", method.description},
                                                {"handshake", method.handshake}});
    }

    nlohmann::json apiMethods = nlohmann::json::array();
    for (const auto& method : detail::methods()) {
        if (method.name.rfind("service.", 0) == 0) continue;
        apiMethods.push_back(nlohmann::json{{"name", method.name},
                                            {"scopes", scopeNames(method.scopes)},
                                            {"description", method.description}});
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
        {"protocol_version", kServiceProtocolVersion},
        {"roles", std::move(roles)},
        {"scopes", nlohmann::json::array({"read", "write", "simulate", "admin"})},
        {"service_methods", std::move(serviceMethods)},
        {"service_version", kServiceVersion}};
}

}  // namespace voyabon::service

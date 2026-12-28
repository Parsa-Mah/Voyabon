// voyabon-service-client - deterministic service method metadata and manifest.
//
// Kept separate from dispatch.cpp so `serviceManifest()` (used by the CLI's
// `voyabon service manifest` and code-mode/search) does not pull the server,
// vault, QuickJS, or MCP HTTP dependencies into client binaries (AUD-P2-01).
#include "manifest.hpp"

#include <utility>

#include <nlohmann/json.hpp>

#include "voyabon/api.hpp"

namespace voyabon::service::detail {

const std::vector<MethodMetadata>& methodMetadata() {
    static const std::vector<MethodMetadata> metadata = {
        {"project.inspect", {Scope::Read}, "Return project summary and validation state", false},
        {"project.validate", {Scope::Read}, "Return project summary and validation errors", false},
        {"project.schema", {Scope::Read}, "Export a JSON Schema kind or the API manifest", false},
        {"project.index",
         {Scope::Read},
         "Scan project ids, duplicate ids, and broken references",
         false},
        {"project.list",
         {Scope::Read},
         "List sealable project documents with etags (sealed or plaintext)",
         false},
        {"project.read",
         {Scope::Read},
         "Read one project document, decrypting it when the project is sealed",
         false},
        {"project.view",
         {Scope::Read},
         "Return a code-like text/schema view of one project document",
         false},
        {"project.diff", {Scope::Read}, "Diff two project documents through the service", false},
        {"project.history",
         {Scope::Read},
         "List content-free document change history from the audit log",
         false},
        {"project.mergePreview",
         {Scope::Read},
         "Preview a deterministic three-way JSON merge with conflict pointers",
         false},
        {"project.sealStatus",
         {Scope::Read},
         "Report sealed-project state and sealed object metadata",
         false},
        {"project.seal",
         {Scope::Admin},
         "Seal project documents as ciphertext or refresh changed files (admin)",
         false},
        {"project.unseal",
         {Scope::Admin},
         "Restore plaintext project documents from the sealed store (admin)",
         false},
        {"card.list", {Scope::Read}, "List card views with etags", false},
        {"card.get", {Scope::Read}, "Get one card view by id", false},
        {"card.create", {Scope::Write}, "Create a card and validate the project", false},
        {"card.update", {Scope::Write}, "Update a card with optional etag check", false},
        {"card.addEffect", {Scope::Write}, "Append one effect to an existing card", false},
        {"card.delete",
         {Scope::Write},
         "Delete an unreferenced card; deck references block delete",
         false},
        {"deck.list", {Scope::Read}, "List deck views with etags", false},
        {"deck.get", {Scope::Read}, "Get one deck view by id", false},
        {"deck.update", {Scope::Write}, "Update a deck with optional etag check", false},
        {"asset.list", {Scope::Read}, "List imported assets with etags", false},
        {"asset.get", {Scope::Read}, "Get one asset by id", false},
        {"asset.import",
         {Scope::Write},
         "Import an image/font and write its metadata sidecar",
         false},
        {"asset.update",
         {Scope::Write},
         "Update asset tags/license/source with optional etag",
         false},
        {"asset.reimport", {Scope::Write}, "Replace an asset binary from a new source", false},
        {"asset.delete", {Scope::Write}, "Delete an asset unless referenced or forced", false},
        {"asset.references", {Scope::Read}, "List cards/templates referencing an asset", false},
        {"asset.thumbnail", {Scope::Read}, "Generate or reuse a PNG thumbnail", false},
        {"asset.lock", {Scope::Write}, "Reserve an asset for the calling token", false},
        {"asset.unlock", {Scope::Write}, "Release an asset reservation", false},
        {"asset.lockStatus", {Scope::Read}, "List asset reservations and stale owners", false},
        {"handoff.create",
         {Scope::Write},
         "Hand a card/deck/template/asset to a role for the next stage",
         false},
        {"handoff.list", {Scope::Read}, "List role handoffs with optional filters", false},
        {"handoff.get", {Scope::Read}, "Get one role handoff", false},
        {"handoff.accept", {Scope::Write}, "Accept a pending role handoff", false},
        {"handoff.decline", {Scope::Write}, "Decline a pending role handoff", false},
        {"handoff.complete", {Scope::Write}, "Complete an accepted role handoff", false},
        {"handoff.cancel",
         {Scope::Write},
         "Cancel a pending handoff or any open handoff as an admin",
         false},
        {"template.list", {Scope::Read}, "List card visual templates with etags", false},
        {"template.get", {Scope::Read}, "Get one card visual template by id", false},
        {"template.create", {Scope::Write}, "Create a card visual template", false},
        {"template.update", {Scope::Write}, "Update a template with optional etag", false},
        {"template.delete", {Scope::Write}, "Delete a template unless referenced or forced", false},
        {"template.references", {Scope::Read}, "List cards referencing a template", false},
        {"authoring.compile", {Scope::Write}, "Compile cards/*.dsl to cards/*.json", false},
        {"check.run", {Scope::Simulate}, "Run the build-play-read-fix loop", false},
        {"simulation.run", {Scope::Simulate}, "Play one deterministic match", false},
        {"simulation.massSimulate", {Scope::Simulate}, "Run N deterministic matches", false},
        {"simulation.balance", {Scope::Simulate}, "Run N matches and aggregate balance", false},
        {"simulation.sensitivity",
         {Scope::Simulate},
         "Run one leave-one-card-out variant per card/deck pair",
         false},
        {"simulation.matchup",
         {Scope::Simulate},
         "Run seat-balanced matchup pairs and aggregate a matrix",
         false},
        {"format.validateDeck",
         {Scope::Read},
         "Validate a deck against meta format rules",
         false},
        {"format.sideboardPreview",
         {Scope::Read},
         "Apply a sideboard plan to a deck and return the resulting deck",
         false},
        {"meta.series",
         {Scope::Simulate},
         "Run a deterministic best-of-N series with optional per-game sideboards",
         false},
        {"meta.sealed",
         {Scope::Read},
         "Generate deterministic sealed pools",
         false},
        {"meta.draft",
         {Scope::Read},
         "Run a deterministic pack-passing draft",
         false},
        {"meta.buildLimitedDeck",
         {Scope::Read},
         "Build a deterministic deck from a limited pool",
         false},
        {"meta.tournament",
         {Scope::Simulate},
         "Run a deterministic ordered-pair tournament",
         false},
        {"simulation.archive",
         {Scope::Simulate, Scope::Write},
         "Archive one match to a JSONL log",
         false},
        {"simulation.replay", {Scope::Read}, "Seek a replay log to a tick", false},
        {"simulation.replayMatches", {Scope::Read}, "List matches in a replay log", false},
        {"simulation.diagnoseReplay",
         {Scope::Read},
         "Verify per-tick state checksums or compare two replay matches",
         false},
        {"approval.list",
         {Scope::Admin},
         "List queued writes and their structured diffs (admin)",
         false},
        {"approval.get", {}, "Get one approval (admin or the submitting token)", false},
        {"approval.approve", {Scope::Admin}, "Approve and execute a queued write once", false},
        {"approval.reject", {Scope::Admin}, "Reject a queued write without executing it", false},
        {"code.search",
         {Scope::Read},
         "Search the API manifest, JSON schemas, and Markdown docs",
         false},
        {"code.execute", {}, "Execute a capability-bound JavaScript code-mode script", false},
        {"vault.status", {Scope::Read}, "Report the service-held vault key state", false},
        {"vault.create",
         {Scope::Admin},
         "Create a key envelope, unlock the project key, and shred any prior objects on force",
         false},
        {"vault.unlock", {Scope::Admin}, "Unlock the project key from a key envelope", false},
        {"vault.recover",
         {Scope::Admin},
         "Unlock with a one-time recovery code or Shamir shares and consume the wrap",
         false},
        {"vault.recovery",
         {Scope::Admin},
         "Mint a fresh one-time recovery code for the held key envelope",
         false},
        {"vault.recoveryShamir",
         {Scope::Admin},
         "Mint a fresh 2-of-3 Shamir recovery share set for the held key envelope",
         false},
        {"vault.rotate",
         {Scope::Admin},
         "Rewrap the project key under a new passphrase without re-encrypting objects",
         false},
        {"vault.rotateProject",
         {Scope::Admin},
         "Generate a new project KEK and rewrap every object header",
         false},
        {"vault.lock", {Scope::Admin}, "Zeroize the service-held project key", false},
        {"object.list", {Scope::Read}, "List sealed virtual objects and their metadata", false},
        {"object.read", {Scope::Read}, "Read and authenticate one sealed object", false},
        {"object.view",
         {Scope::Read},
         "Return a code-like text/schema view of one sealed object",
         false},
        {"object.write", {Scope::Write}, "Seal and atomically write one virtual object", false},
        {"object.delete", {Scope::Write}, "Authenticate then shred one sealed object", false},
        {"object.history",
         {Scope::Read},
         "List sealed object revisions including the current one",
         false},
        {"object.diff",
         {Scope::Read},
         "Diff two sealed object revisions as text lines and JSON changes",
         false},
        {"service.ping", {}, "Liveness check", false},
        {"service.status", {Scope::Read}, "Read service status", false},
        {"service.manifest", {Scope::Read}, "Return the service method manifest", false},
        {"service.shutdown", {Scope::Admin}, "Stop the service after this response", false},
    };
    return metadata;
}

}  // namespace voyabon::service::detail

namespace voyabon::service {

nlohmann::json serviceManifest() {
    nlohmann::json serviceMethods = nlohmann::json::array();
    serviceMethods.push_back(
        nlohmann::json{{"name", "service.hello"},
                       {"scopes", nlohmann::json::array()},
                       {"description", "Authenticate and bind this connection to a token"},
                       {"handshake", true}});
    for (const auto& method : detail::methodMetadata()) {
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
    for (const auto& method : detail::methodMetadata()) {
        if (method.name.rfind("service.", 0) == 0) continue;
        if (method.name.rfind("approval.", 0) == 0) continue;
        if (method.name.rfind("code.", 0) == 0) continue;
        if (method.name.rfind("vault.", 0) == 0) continue;
        if (method.name.rfind("object.", 0) == 0) continue;
        if (method.name == "asset.lock" || method.name == "asset.unlock" ||
            method.name == "asset.lockStatus" || method.name.rfind("handoff.", 0) == 0) {
            continue;
        }
        if (method.name == "project.list" || method.name == "project.read" ||
            method.name == "project.view" || method.name == "project.diff" ||
            method.name == "project.history" || method.name == "project.mergePreview" ||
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
         nlohmann::json::array({"pending", "accepted", "declined", "completed", "cancelled"})},
        {"protocol_version", kServiceProtocolVersion},
        {"roles", std::move(roles)},
        {"scopes", nlohmann::json::array({"read", "write", "simulate", "admin"})},
        {"service_methods", std::move(serviceMethods)},
        {"service_version", kServiceVersion}};
}

}  // namespace voyabon::service

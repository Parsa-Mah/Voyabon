// voyabon-service - durable role handoff tests (Phase 7.4).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "service_test_util.hpp"

#if defined(_WIN32)
#include "windows_acl.hpp"
#endif

namespace {

namespace fs = std::filesystem;
using namespace voyabon;
using namespace voyabon::service;
using namespace voyabon::service::test;

std::unique_ptr<Client> connectClient(const TestService& service, const Token& token,
                                      const std::string& name = "handoff-test") {
    auto client = std::make_unique<Client>(service.clientOptions());
    auto connected = client->connect();
    EXPECT_TRUE(connected.has_value()) << connected.error().message;
    if (!connected.has_value()) return nullptr;
    auto hello = client->hello(token.secret, name, "1.0.0");
    EXPECT_TRUE(hello.has_value()) << hello.error().message;
    if (!hello.has_value()) return nullptr;
    return client;
}

nlohmann::json call(Client& client, const std::string& method,
                    nlohmann::json params = nlohmann::json::object()) {
    auto result = client.call(method, std::move(params));
    EXPECT_TRUE(result.has_value()) << result.error().message;
    if (!result.has_value()) return nlohmann::json::object();
    return *result;
}

nlohmann::json handoffCall(Client& client, const std::string& subcommand,
                           nlohmann::json params = nlohmann::json::object()) {
    return call(client, "handoff." + subcommand, std::move(params));
}

std::string handoffId(const nlohmann::json& result) {
    return result.at("handoff").at("id").get<std::string>();
}

nlohmann::json createHandoff(Client& client, const std::string& kind, const std::string& id,
                             const std::string& toRole,
                             nlohmann::json extra = nlohmann::json::object()) {
    extra["kind"] = kind;
    extra["id"] = id;
    extra["to_role"] = toRole;
    return handoffCall(client, "create", std::move(extra));
}

bool hasMethod(const nlohmann::json& methods, const std::string& name) {
    for (const auto& method : methods) {
        if (method.at("name") == name) return true;
    }
    return false;
}

TEST(Handoff, ManifestExposesServiceOnlyMethodsAndStates) {
    const auto manifest = serviceManifest();
    for (const std::string name : {"handoff.create", "handoff.list", "handoff.get",
                                   "handoff.accept", "handoff.decline",
                                   "handoff.complete", "handoff.cancel"}) {
        EXPECT_TRUE(hasMethod(manifest.at("service_methods"), name)) << name;
        EXPECT_FALSE(hasMethod(manifest.at("api_methods"), name)) << name;
    }
    EXPECT_EQ(manifest.at("service_version"), kServiceVersion);
    EXPECT_EQ(manifest.at("handoff_states").size(), 5u);
    EXPECT_EQ(manifest.at("handoff_states").at(0), "pending");
    EXPECT_EQ(manifest.at("handoff_states").at(4), "cancelled");
}

TEST(Handoff, LifecycleLinksAuditHistoryAndIgnoresEtagSnapshots) {
    TestService service("handoff-lifecycle");
    const auto artist =
        service.createToken("artist", service.allScopes(), ApprovalMode::Auto, "artist");
    const auto designer =
        service.createToken("designer", service.allScopes(), ApprovalMode::Auto, "designer");
    const auto coder =
        service.createToken("coder", service.allScopes(), ApprovalMode::Auto, "coder");
    ASSERT_TRUE(service.start().has_value());
    auto artistClient = connectClient(service, artist, "artist-client");
    auto designerClient = connectClient(service, designer, "designer-client");
    auto coderClient = connectClient(service, coder, "coder-client");
    ASSERT_NE(artistClient, nullptr);
    ASSERT_NE(designerClient, nullptr);
    ASSERT_NE(coderClient, nullptr);

    const auto created =
        call(*artistClient, "card.create", {{"card", minimalCard("frost", "Frost")}});
    const std::string createdEtag = created.at("etag").get<std::string>();

    const auto pending = createHandoff(*artistClient, "card", "frost", "designer",
                                       {{"note", "review the art"}, {"etag", createdEtag}});
    ASSERT_TRUE(pending.contains("handoff"));
    const std::string id = handoffId(pending);
    EXPECT_EQ(pending.at("handoff").at("state"), "pending");
    EXPECT_EQ(pending.at("handoff").at("kind"), "card");
    EXPECT_EQ(pending.at("handoff").at("target_id"), "frost");
    EXPECT_EQ(pending.at("handoff").at("document"), "cards/frost.json");
    EXPECT_EQ(pending.at("handoff").at("to_role"), "designer");
    EXPECT_EQ(pending.at("handoff").at("from").at("name"), "artist");
    EXPECT_EQ(pending.at("handoff").at("etag"), createdEtag);
    EXPECT_TRUE(pending.at("handoff").at("open").get<bool>());

    const auto designerMine = handoffCall(*designerClient, "list", {{"mine", true}});
    ASSERT_EQ(designerMine.at("count"), 1u);
    EXPECT_EQ(designerMine.at("handoffs").at(0).at("id"), id);
    const auto coderMine = handoffCall(*coderClient, "list", {{"mine", true}});
    EXPECT_EQ(coderMine.at("count"), 0u);

    const auto accepted = handoffCall(*designerClient, "accept",
                                      {{"id", id}, {"note", "picking this up"}});
    EXPECT_EQ(accepted.at("handoff").at("state"), "accepted");
    EXPECT_EQ(accepted.at("handoff").at("assignee").at("name"), "designer");
    EXPECT_EQ(accepted.at("handoff").at("accept_note"), "picking this up");
    EXPECT_TRUE(accepted.at("handoff").at("open").get<bool>());

    const auto completed = handoffCall(*designerClient, "complete",
                                       {{"id", id}, {"note", "design ready"}});
    EXPECT_EQ(completed.at("handoff").at("state"), "completed");
    EXPECT_EQ(completed.at("handoff").at("closed_by").at("role"), "designer");
    EXPECT_EQ(completed.at("handoff").at("close_note"), "design ready");
    EXPECT_FALSE(completed.at("handoff").at("open").get<bool>());

    const auto fetched = handoffCall(*coderClient, "get", {{"id", id}});
    EXPECT_EQ(fetched.at("handoff").at("state"), "completed");
    const auto byPath = handoffCall(*artistClient, "list", {{"path", "cards/frost.json"}});
    ASSERT_EQ(byPath.at("count"), 1u);
    EXPECT_EQ(byPath.at("handoffs").at(0).at("id"), id);

    const auto timeline = call(*artistClient, "project.history",
                               {{"path", "cards/frost.json"}});
    ASSERT_EQ(timeline.at("count"), 4u);
    for (std::size_t index = 0; index < 3; ++index) {
        const auto& entry = timeline.at("entries").at(index);
        EXPECT_EQ(entry.at("change"), "handoff");
        EXPECT_EQ(entry.at("document"), "cards/frost.json");
        EXPECT_EQ(entry.at("handoff_id"), id);
        EXPECT_FALSE(entry.contains("previous_etag"));
    }
    EXPECT_EQ(timeline.at("entries").at(0).at("method"), "handoff.complete");
    EXPECT_EQ(timeline.at("entries").at(1).at("method"), "handoff.accept");
    EXPECT_EQ(timeline.at("entries").at(2).at("method"), "handoff.create");
    EXPECT_EQ(timeline.at("entries").at(3).at("change"), "create");
    EXPECT_EQ(timeline.at("entries").at(3).at("etag"), createdEtag);

    nlohmann::json updated = minimalCard("frost", "Frostbite");
    const auto changed = call(*artistClient, "card.update",
                              {{"card", updated}, {"expectedEtag", createdEtag}});
    const std::string updatedEtag = changed.at("etag").get<std::string>();
    const auto afterUpdate = call(*artistClient, "project.history",
                                  {{"path", "cards/frost.json"}});
    EXPECT_EQ(afterUpdate.at("entries").at(0).at("change"), "update");
    EXPECT_EQ(afterUpdate.at("entries").at(0).at("previous_etag"), createdEtag);
    EXPECT_EQ(afterUpdate.at("entries").at(0).at("etag"), updatedEtag);
}

TEST(Handoff, PermissionsAndAdminForce) {
    TestService service("handoff-permissions");
    const auto artist = service.createToken(
        "artist", {Scope::Read, Scope::Write}, ApprovalMode::Auto, "artist");
    const auto designer = service.createToken(
        "designer", {Scope::Read, Scope::Write, Scope::Simulate}, ApprovalMode::Auto,
        "designer");
    const auto coder = service.createToken(
        "coder", {Scope::Read, Scope::Write, Scope::Simulate}, ApprovalMode::Auto, "coder");
    const auto admin =
        service.createToken("admin", service.allScopes(), ApprovalMode::Auto, "admin");
    ASSERT_TRUE(service.start().has_value());
    auto artistClient = connectClient(service, artist);
    auto designerClient = connectClient(service, designer);
    auto coderClient = connectClient(service, coder);
    auto adminClient = connectClient(service, admin);
    ASSERT_NE(artistClient, nullptr);
    ASSERT_NE(designerClient, nullptr);
    ASSERT_NE(coderClient, nullptr);
    ASSERT_NE(adminClient, nullptr);

    const std::string id = handoffId(createHandoff(*artistClient, "card", "spark", "designer"));
    auto denied = coderClient->call("handoff.accept", {{"id", id}});
    ASSERT_FALSE(denied.has_value());
    EXPECT_EQ(denied.error().serviceCode, "handoff-forbidden");
    const auto accepted = handoffCall(*designerClient, "accept", {{"id", id}});
    EXPECT_EQ(accepted.at("handoff").at("state"), "accepted");

    denied = coderClient->call("handoff.complete", {{"id", id}});
    ASSERT_FALSE(denied.has_value());
    EXPECT_EQ(denied.error().serviceCode, "handoff-forbidden");
    const auto forced = handoffCall(*adminClient, "complete",
                                    {{"id", id}, {"force", true}, {"note", "admin close"}});
    EXPECT_EQ(forced.at("handoff").at("state"), "completed");
    EXPECT_EQ(forced.at("handoff").at("assignee").at("role"), "designer");
    EXPECT_EQ(forced.at("handoff").at("closed_by").at("role"), "admin");

    const std::string declineId =
        handoffId(createHandoff(*artistClient, "card", "mend", "designer"));
    denied = coderClient->call("handoff.decline", {{"id", declineId}});
    ASSERT_FALSE(denied.has_value());
    EXPECT_EQ(denied.error().serviceCode, "handoff-forbidden");
}

TEST(Handoff, CancelRulesAndTerminalStateConflicts) {
    TestService service("handoff-cancel");
    const auto artist = service.createToken(
        "artist", {Scope::Read, Scope::Write}, ApprovalMode::Auto, "artist");
    const auto designer = service.createToken(
        "designer", {Scope::Read, Scope::Write, Scope::Simulate}, ApprovalMode::Auto,
        "designer");
    const auto admin =
        service.createToken("admin", service.allScopes(), ApprovalMode::Auto, "admin");
    ASSERT_TRUE(service.start().has_value());
    auto artistClient = connectClient(service, artist);
    auto designerClient = connectClient(service, designer);
    auto adminClient = connectClient(service, admin);
    ASSERT_NE(artistClient, nullptr);
    ASSERT_NE(designerClient, nullptr);
    ASSERT_NE(adminClient, nullptr);

    const std::string pendingId =
        handoffId(createHandoff(*artistClient, "card", "spark", "designer"));
    const auto cancelled = handoffCall(*artistClient, "cancel",
                                       {{"id", pendingId}, {"note", "changed plan"}});
    EXPECT_EQ(cancelled.at("handoff").at("state"), "cancelled");
    EXPECT_EQ(cancelled.at("handoff").at("closed_by").at("role"), "artist");

    auto conflict = artistClient->call("handoff.complete", {{"id", pendingId}});
    ASSERT_FALSE(conflict.has_value());
    EXPECT_EQ(conflict.error().serviceCode, "handoff-state");
    const auto reopened = createHandoff(*artistClient, "card", "spark", "coder");
    EXPECT_EQ(reopened.at("handoff").at("state"), "pending");

    const std::string acceptedId =
        handoffId(createHandoff(*artistClient, "card", "mend", "designer"));
    ASSERT_EQ(handoffCall(*designerClient, "accept", {{"id", acceptedId}})
                  .at("handoff").at("state"),
              "accepted");
    auto denied = artistClient->call("handoff.cancel", {{"id", acceptedId}});
    ASSERT_FALSE(denied.has_value());
    EXPECT_EQ(denied.error().serviceCode, "handoff-forbidden");
    const auto adminCancelled =
        handoffCall(*adminClient, "cancel", {{"id", acceptedId}, {"note", "superseded"}});
    EXPECT_EQ(adminCancelled.at("handoff").at("state"), "cancelled");
    EXPECT_EQ(adminCancelled.at("handoff").at("closed_by").at("role"), "admin");

    denied = designerClient->call("handoff.complete", {{"id", acceptedId}});
    ASSERT_FALSE(denied.has_value());
    EXPECT_EQ(denied.error().serviceCode, "handoff-state");
}

TEST(Handoff, OpenConflictAndValidation) {
    TestService service("handoff-validation");
    const auto artist =
        service.createToken("artist", service.allScopes(), ApprovalMode::Auto, "artist");
    const auto designer =
        service.createToken("designer", service.allScopes(), ApprovalMode::Auto, "designer");
    ASSERT_TRUE(service.start().has_value());
    auto artistClient = connectClient(service, artist);
    auto designerClient = connectClient(service, designer);
    ASSERT_NE(artistClient, nullptr);
    ASSERT_NE(designerClient, nullptr);

    const auto first = createHandoff(*artistClient, "card", "spark", "designer");
    const std::string id = handoffId(first);
    auto conflict = artistClient->call(
        "handoff.create", {{"kind", "card"}, {"id", "spark"}, {"to_role", "coder"}});
    ASSERT_FALSE(conflict.has_value());
    EXPECT_EQ(conflict.error().serviceCode, "handoff-conflict");
    EXPECT_EQ(conflict.error().data.at("handoff").at("id"), id);

    auto invalid = artistClient->call(
        "handoff.create", {{"kind", "nope"}, {"id", "spark"}, {"to_role", "designer"}});
    ASSERT_FALSE(invalid.has_value());
    EXPECT_EQ(invalid.error().serviceCode, "invalid-kind");
    invalid = artistClient->call(
        "handoff.create", {{"kind", "card"}, {"id", "Spark"}, {"to_role", "designer"}});
    ASSERT_FALSE(invalid.has_value());
    EXPECT_EQ(invalid.error().serviceCode, "invalid-target-id");
    invalid = artistClient->call(
        "handoff.create", {{"kind", "card"}, {"id", "spark"}, {"to_role", "nobody"}});
    ASSERT_FALSE(invalid.has_value());
    EXPECT_EQ(invalid.error().serviceCode, "invalid-role");
    invalid = artistClient->call(
        "handoff.create", {{"kind", "card"},
                           {"id", "spark"},
                           {"to_role", "designer"},
                           {"note", std::string(300, 'x')}});
    ASSERT_FALSE(invalid.has_value());
    EXPECT_EQ(invalid.error().serviceCode, "invalid-note");
    invalid = artistClient->call(
        "handoff.create", {{"kind", "card"},
                           {"id", "spark"},
                           {"to_role", "designer"},
                           {"etag", "bad etag"}});
    ASSERT_FALSE(invalid.has_value());
    EXPECT_EQ(invalid.error().serviceCode, "invalid-etag");
    invalid = artistClient->call("handoff.list", {{"state", "nope"}});
    ASSERT_FALSE(invalid.has_value());
    EXPECT_EQ(invalid.error().serviceCode, "invalid-state");
    invalid = artistClient->call(
        "handoff.list", {{"path", "cards/spark.json"}, {"asset", "tiny"}});
    ASSERT_FALSE(invalid.has_value());
    EXPECT_EQ(invalid.error().serviceCode, "invalid-target");
    invalid = artistClient->call("handoff.get", {{"id", "hnd_99"}});
    ASSERT_FALSE(invalid.has_value());
    EXPECT_EQ(invalid.error().serviceCode, "handoff-not-found");

    const auto declined = handoffCall(*designerClient, "decline",
                                      {{"id", id}, {"note", "not mine"}});
    EXPECT_EQ(declined.at("handoff").at("state"), "declined");
    const auto second = createHandoff(*artistClient, "card", "spark", "coder");
    EXPECT_EQ(second.at("handoff").at("state"), "pending");
    EXPECT_NE(handoffId(second), id);
}

TEST(Handoff, AssetTargetAndHistoryFiltering) {
    TestService service("handoff-asset");
    const auto artist =
        service.createToken("artist", service.allScopes(), ApprovalMode::Auto, "artist");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, artist);
    ASSERT_NE(client, nullptr);

    writeTinyPng(service.project.root / "tiny.png");
    const auto imported = call(*client, "asset.import",
                               {{"source", (service.project.root / "tiny.png").string()}});
    EXPECT_EQ(imported.at("asset").at("id"), "tiny");

    const auto pending = createHandoff(*client, "asset", "tiny", "designer");
    EXPECT_EQ(pending.at("handoff").at("asset"), "tiny");
    EXPECT_FALSE(pending.at("handoff").contains("document"));
    const std::string id = handoffId(pending);

    const auto byAsset = handoffCall(*client, "list", {{"asset", "tiny"}});
    ASSERT_EQ(byAsset.at("count"), 1u);
    EXPECT_EQ(byAsset.at("handoffs").at(0).at("id"), id);
    const auto byPath = handoffCall(*client, "list", {{"path", "cards/spark.json"}});
    EXPECT_EQ(byPath.at("count"), 0u);

    const auto timeline = call(*client, "project.history", {{"asset", "tiny"}});
    ASSERT_GE(timeline.at("count").get<std::size_t>(), 2u);
    bool sawHandoff = false;
    bool sawImport = false;
    for (const auto& entry : timeline.at("entries")) {
        if (entry.value("change", "") == "handoff" && entry.value("handoff_id", "") == id &&
            entry.value("asset", "") == "tiny") {
            sawHandoff = true;
        }
        if (entry.value("change", "") == "import") sawImport = true;
    }
    EXPECT_TRUE(sawHandoff);
    EXPECT_TRUE(sawImport);
}

TEST(Handoff, QueueModeCoordinationIsNotQueued) {
    TestService service("handoff-queue");
    const auto admin =
        service.createToken("admin", service.allScopes(), ApprovalMode::Auto, "admin");
    const auto agent =
        service.createToken("agent", service.allScopes(), ApprovalMode::Queue, "agent");
    ASSERT_TRUE(service.start().has_value());
    auto adminClient = connectClient(service, admin);
    auto agentClient = connectClient(service, agent);
    ASSERT_NE(adminClient, nullptr);
    ASSERT_NE(agentClient, nullptr);

    const auto pending = createHandoff(*agentClient, "card", "spark", "designer");
    EXPECT_EQ(pending.at("handoff").at("state"), "pending");
    const auto approvals = call(*adminClient, "approval.list", {{"state", "pending"}});
    EXPECT_EQ(approvals.at("count"), 0u);
}

TEST(Handoff, PersistsAcrossServiceRestart) {
    TestService service("handoff-restart");
    const auto artist =
        service.createToken("artist", service.allScopes(), ApprovalMode::Auto, "artist");
    const auto designer =
        service.createToken("designer", service.allScopes(), ApprovalMode::Auto, "designer");
    ASSERT_TRUE(service.start().has_value());
    auto artistClient = connectClient(service, artist);
    ASSERT_NE(artistClient, nullptr);
    const std::string id = handoffId(createHandoff(*artistClient, "card", "spark", "designer"));
    artistClient->close();
    service.server->stop();

    ASSERT_TRUE(service.start().has_value());
    auto designerClient = connectClient(service, designer);
    ASSERT_NE(designerClient, nullptr);
    const auto listed = handoffCall(*designerClient, "list", {{"state", "pending"}});
    ASSERT_EQ(listed.at("count"), 1u);
    EXPECT_EQ(listed.at("handoffs").at(0).at("id"), id);
    const auto accepted = handoffCall(*designerClient, "accept", {{"id", id}});
    EXPECT_EQ(accepted.at("handoff").at("state"), "accepted");

    std::error_code error;
    const fs::path store = service.project.root / ".voyabon" / "handoffs.json";
    ASSERT_TRUE(fs::is_regular_file(store, error));
#if defined(_WIN32)
    std::string reason;
    EXPECT_TRUE(voyabon::test::isOwnerOnlyAcl(store, false, reason)) << reason;
#else
    const auto permissions = fs::status(store, error).permissions();
    EXPECT_EQ(permissions & fs::perms::owner_all,
              fs::perms::owner_read | fs::perms::owner_write);
    EXPECT_EQ(permissions & fs::perms::group_all, fs::perms::none);
    EXPECT_EQ(permissions & fs::perms::others_all, fs::perms::none);
#endif
}

TEST(Handoff, WorksWhileSealedAndVaultLocked) {
    TestService service("handoff-sealed");
    const auto admin =
        service.createToken("admin", service.allScopes(), ApprovalMode::Auto, "admin");
    const auto artist =
        service.createToken("artist", service.allScopes(), ApprovalMode::Auto, "artist");
    ASSERT_TRUE(service.start().has_value());
    auto adminClient = connectClient(service, admin);
    auto artistClient = connectClient(service, artist);
    ASSERT_NE(adminClient, nullptr);
    ASSERT_NE(artistClient, nullptr);

    ASSERT_TRUE(adminClient->call("vault.create",
                                  {{"passphrase", "correct horse battery staple"}})
                    .has_value());
    ASSERT_TRUE(adminClient->call("project.seal").has_value());
    ASSERT_TRUE(adminClient->call("vault.lock").has_value());
    EXPECT_FALSE(fs::exists(service.project.root / ".voyabon" / "worktree"));

    const auto pending = createHandoff(*artistClient, "card", "spark", "designer");
    EXPECT_EQ(pending.at("handoff").at("state"), "pending");
    const std::string id = handoffId(pending);
    const auto listed = handoffCall(*artistClient, "list", {{"state", "pending"}});
    ASSERT_EQ(listed.at("count"), 1u);
    EXPECT_EQ(listed.at("handoffs").at(0).at("id"), id);

    const auto timeline = call(*artistClient, "project.history",
                               {{"path", "cards/spark.json"}});
    bool sawHandoff = false;
    for (const auto& entry : timeline.at("entries")) {
        if (entry.value("handoff_id", "") == id) sawHandoff = true;
    }
    EXPECT_TRUE(sawHandoff);
    EXPECT_FALSE(fs::exists(service.project.root / ".voyabon" / "worktree"));
}

TEST(Handoff, MalformedStoreFailsClosed) {
    TestService service("handoff-malformed");
    const auto admin =
        service.createToken("admin", service.allScopes(), ApprovalMode::Auto, "admin");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, admin);
    ASSERT_NE(client, nullptr);

    const fs::path directory = service.project.root / ".voyabon";
    std::error_code directoryError;
    fs::create_directories(directory, directoryError);
    ASSERT_TRUE(fs::is_directory(directory));
    std::ofstream out(directory / "handoffs.json", std::ios::binary | std::ios::trunc);
    out << R"({"format_version":1,"project":"/different/project","next_sequence":1,"handoffs":[]})";
    out.close();

    auto listed = client->call("handoff.list");
    ASSERT_FALSE(listed.has_value());
    EXPECT_EQ(listed.error().serviceCode, "handoff-store-project-mismatch");
}

}  // namespace

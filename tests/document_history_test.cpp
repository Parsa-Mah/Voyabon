// voyabon-service - audit-backed document history tests (Phase 7.3).
#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "service_test_util.hpp"

namespace {

using namespace voyabon;
using namespace voyabon::service;
using namespace voyabon::service::test;

std::unique_ptr<Client> connectClient(const TestService& service, const Token& token,
                                      const std::string& name = "history-test") {
    auto client = std::make_unique<Client>(service.clientOptions());
    auto connected = client->connect();
    EXPECT_TRUE(connected.has_value()) << connected.error().message;
    if (!connected.has_value()) return nullptr;
    auto hello = client->hello(token.secret, name, "1.0.0");
    EXPECT_TRUE(hello.has_value()) << hello.error().message;
    if (!hello.has_value()) return nullptr;
    return client;
}

nlohmann::json history(Client& client, nlohmann::json params = nlohmann::json::object()) {
    auto result = client.call("project.history", std::move(params));
    EXPECT_TRUE(result.has_value()) << result.error().message;
    if (!result.has_value()) return nlohmann::json::object();
    return *result;
}

nlohmann::json frostCard() {
    return nlohmann::json{{"id", "frost"}, {"name", "Frost"}, {"cost", 1},
                          {"effects", nlohmann::json::array()}};
}

}  // namespace

TEST(DocumentHistory, RecordsCardChangesNewestFirstWithEtagChain) {
    TestService service("history-card");
    const auto token =
        service.createToken("artist", service.allScopes(), ApprovalMode::Auto, "artist");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);

    auto created = client->call("card.create", {{"card", frostCard()}});
    ASSERT_TRUE(created.has_value()) << created.error().message;
    ASSERT_TRUE(created->contains("etag"));
    const std::string createdEtag = created->at("etag").get<std::string>();

    nlohmann::json updatedCard = frostCard();
    updatedCard["name"] = "Frostbite";
    auto updated = client->call(
        "card.update", {{"card", updatedCard}, {"expectedEtag", createdEtag}});
    ASSERT_TRUE(updated.has_value()) << updated.error().message;
    const std::string updatedEtag = updated->at("etag").get<std::string>();
    ASSERT_NE(createdEtag, updatedEtag);

    auto deleted = client->call(
        "card.delete", {{"id", "frost"}, {"expectedEtag", updatedEtag}});
    ASSERT_TRUE(deleted.has_value()) << deleted.error().message;

    const auto result = history(*client, {{"path", "cards/frost.json"}});
    EXPECT_TRUE(result.at("present").get<bool>());
    EXPECT_EQ(result.at("path"), "cards/frost.json");
    ASSERT_EQ(result.at("count"), 3u);
    const auto& entries = result.at("entries");

    EXPECT_EQ(entries.at(0).at("change"), "delete");
    EXPECT_EQ(entries.at(0).at("document"), "cards/frost.json");
    EXPECT_EQ(entries.at(0).at("decision"), "allowed");
    EXPECT_EQ(entries.at(0).at("outcome"), "ok");
    EXPECT_EQ(entries.at(0).at("previous_etag"), updatedEtag);
    EXPECT_EQ(entries.at(0).at("token").at("name"), "artist");
    EXPECT_EQ(entries.at(0).at("token").at("role"), "artist");

    EXPECT_EQ(entries.at(1).at("change"), "update");
    EXPECT_EQ(entries.at(1).at("etag"), updatedEtag);
    EXPECT_EQ(entries.at(1).at("previous_etag"), createdEtag);

    EXPECT_EQ(entries.at(2).at("change"), "create");
    EXPECT_EQ(entries.at(2).at("etag"), createdEtag);

    // A different document has no entries.
    const auto other = history(*client, {{"path", "cards/spark.json"}});
    EXPECT_EQ(other.at("count"), 0u);
}

TEST(DocumentHistory, ProjectTimelineIncludesCompileAndUnfilteredChanges) {
    TestService service("history-project");
    const auto token = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);

    auto compiled = client->call("authoring.compile");
    ASSERT_TRUE(compiled.has_value()) << compiled.error().message;
    auto created = client->call("card.create", {{"card", frostCard()}});
    ASSERT_TRUE(created.has_value()) << created.error().message;

    const auto result = history(*client);
    ASSERT_TRUE(result.at("present").get<bool>());
    EXPECT_GE(result.at("count").get<std::size_t>(), 2u);
    bool sawCompile = false;
    bool sawCreate = false;
    for (const auto& entry : result.at("entries")) {
        if (entry.at("change") == "compile") sawCompile = true;
        if (entry.at("change") == "create" && entry.value("document", "") ==
                                                  "cards/frost.json") {
            sawCreate = true;
        }
    }
    EXPECT_TRUE(sawCompile);
    EXPECT_TRUE(sawCreate);
}

TEST(DocumentHistory, PendingApprovalAndExecutionShareApprovalId) {
    TestService service("history-approval");
    const auto agent = service.createToken("agent", {Scope::Read, Scope::Write},
                                           ApprovalMode::Queue, "agent");
    const auto admin =
        service.createToken("admin", service.allScopes(), ApprovalMode::Auto, "admin");
    ASSERT_TRUE(service.start().has_value());
    auto agentClient = connectClient(service, agent, "agent-client");
    auto adminClient = connectClient(service, admin, "admin-client");
    ASSERT_NE(agentClient, nullptr);
    ASSERT_NE(adminClient, nullptr);

    const auto spark = agentClient->call("card.get", {{"id", "spark"}});
    ASSERT_TRUE(spark.has_value()) << spark.error().message;
    nlohmann::json card = spark->at("card");
    card["name"] = "Queued Spark";
    auto queued = agentClient->call(
        "card.update", {{"card", card}, {"expectedEtag", spark->at("etag")}});
    ASSERT_FALSE(queued.has_value());
    EXPECT_EQ(queued.error().serviceCode, "approval-required");
    const std::string approvalId = queued.error().data.at("approval_id").get<std::string>();

    auto pending = history(*agentClient, {{"path", "cards/spark.json"}});
    ASSERT_EQ(pending.at("count"), 1u);
    EXPECT_EQ(pending.at("entries").at(0).at("change"), "update");
    EXPECT_EQ(pending.at("entries").at(0).at("decision"), "pending");
    EXPECT_EQ(pending.at("entries").at(0).at("outcome"), "pending");
    EXPECT_EQ(pending.at("entries").at(0).at("approval_id"), approvalId);
    EXPECT_EQ(pending.at("entries").at(0).at("token").at("name"), "agent");

    auto approved = adminClient->call("approval.approve", {{"id", approvalId}});
    ASSERT_TRUE(approved.has_value()) << approved.error().message;

    auto decided = history(*adminClient, {{"path", "cards/spark.json"}});
    ASSERT_GE(decided.at("count").get<std::size_t>(), 2u);
    const auto& latest = decided.at("entries").at(0);
    EXPECT_EQ(latest.at("decision"), "allowed");
    EXPECT_EQ(latest.at("outcome"), "ok");
    EXPECT_EQ(latest.at("approval_id"), approvalId);
    EXPECT_EQ(latest.at("token").at("name"), "agent");
    EXPECT_EQ(latest.at("token").at("role"), "agent");
    EXPECT_TRUE(latest.contains("etag"));
    EXPECT_EQ(decided.at("entries").at(1).at("approval_id"), approvalId);
    EXPECT_EQ(decided.at("entries").at(1).at("decision"), "pending");
}

TEST(DocumentHistory, PendingAssetImportUsesPreviewTarget) {
    TestService service("history-asset-pending");
    const auto agent = service.createToken("agent", {Scope::Read, Scope::Write},
                                           ApprovalMode::Queue, "agent");
    const auto admin =
        service.createToken("admin", service.allScopes(), ApprovalMode::Auto, "admin");
    ASSERT_TRUE(service.start().has_value());
    auto agentClient = connectClient(service, agent, "agent-client");
    auto adminClient = connectClient(service, admin, "admin-client");
    ASSERT_NE(agentClient, nullptr);
    ASSERT_NE(adminClient, nullptr);

    writeTinyPng(service.project.root / "pending.png");
    auto queued = agentClient->call(
        "asset.import", {{"source", (service.project.root / "pending.png").string()}});
    ASSERT_FALSE(queued.has_value());
    EXPECT_EQ(queued.error().serviceCode, "approval-required");
    const std::string approvalId = queued.error().data.at("approval_id").get<std::string>();

    const auto pending = history(*agentClient, {{"asset", "pending"}});
    ASSERT_EQ(pending.at("count"), 1u);
    EXPECT_EQ(pending.at("entries").at(0).at("change"), "import");
    EXPECT_EQ(pending.at("entries").at(0).at("asset"), "pending");
    EXPECT_EQ(pending.at("entries").at(0).at("document"), "assets/images/pending.png");
    EXPECT_EQ(pending.at("entries").at(0).at("approval_id"), approvalId);
    EXPECT_FALSE(pending.at("entries").at(0).contains("etag"));

    auto approved = adminClient->call("approval.approve", {{"id", approvalId}});
    ASSERT_TRUE(approved.has_value()) << approved.error().message;

    const auto executed = history(*adminClient, {{"asset", "pending"}});
    ASSERT_EQ(executed.at("count"), 2u);
    EXPECT_EQ(executed.at("entries").at(0).at("outcome"), "ok");
    EXPECT_EQ(executed.at("entries").at(0).at("asset"), "pending");
    EXPECT_TRUE(executed.at("entries").at(0).contains("etag"));
    EXPECT_EQ(executed.at("entries").at(1).at("approval_id"), approvalId);

    // A queued metadata update targets the binary document, not the sidecar.
    auto update = agentClient->call(
        "asset.update", {{"id", "pending"}, {"tags", nlohmann::json::array({"queued"})}});
    ASSERT_FALSE(update.has_value());
    EXPECT_EQ(update.error().serviceCode, "approval-required");
    const auto byPath = history(*agentClient, {{"path", "assets/images/pending.png"}});
    ASSERT_GE(byPath.at("count").get<std::size_t>(), 1u);
    EXPECT_EQ(byPath.at("entries").at(0).at("change"), "update");
    EXPECT_EQ(byPath.at("entries").at(0).at("document"), "assets/images/pending.png");
}

TEST(DocumentHistory, DeniedWritesRecordTargetAndIdentity) {
    TestService service("history-denied");
    const auto reader = service.createToken("reader", {Scope::Read}, ApprovalMode::Auto,
                                            "reader");
    const auto admin =
        service.createToken("admin", service.allScopes(), ApprovalMode::Auto, "admin");
    ASSERT_TRUE(service.start().has_value());
    auto readerClient = connectClient(service, reader, "reader-client");
    auto adminClient = connectClient(service, admin, "admin-client");
    ASSERT_NE(readerClient, nullptr);
    ASSERT_NE(adminClient, nullptr);

    auto denied = readerClient->call(
        "card.update", {{"card", frostCard()}, {"expectedEtag", "0x0"}});
    ASSERT_FALSE(denied.has_value());
    EXPECT_EQ(denied.error().serviceCode, "missing-scope");

    const auto result = history(*adminClient, {{"path", "cards/frost.json"}});
    ASSERT_EQ(result.at("count"), 1u);
    const auto& entry = result.at("entries").at(0);
    EXPECT_EQ(entry.at("change"), "update");
    EXPECT_EQ(entry.at("document"), "cards/frost.json");
    EXPECT_EQ(entry.at("decision"), "denied");
    EXPECT_EQ(entry.at("outcome"), "error");
    EXPECT_EQ(entry.at("error"), "missing-scope");
    EXPECT_EQ(entry.at("token").at("name"), "reader");
    EXPECT_EQ(entry.at("token").at("role"), "reader");
    EXPECT_FALSE(entry.contains("etag"));
}

TEST(DocumentHistory, AssetChangesFilterByAssetAndPageWithBefore) {
    TestService service("history-asset");
    const auto token = service.createToken("artist", service.allScopes(), ApprovalMode::Auto,
                                           "artist");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);

    writeTinyPng(service.project.root / "tiny.png");
    auto imported = client->call(
        "asset.import", {{"source", (service.project.root / "tiny.png").string()}});
    ASSERT_TRUE(imported.has_value()) << imported.error().message;
    const std::string assetId = imported->at("asset").at("id").get<std::string>();
    const std::string importEtag = imported->at("etag").get<std::string>();
    auto updated = client->call(
        "asset.update", {{"id", assetId}, {"tags", nlohmann::json::array({"imported"})}});
    ASSERT_TRUE(updated.has_value()) << updated.error().message;
    const std::string updateEtag = updated->at("etag").get<std::string>();

    const auto result = history(*client, {{"asset", assetId}});
    ASSERT_EQ(result.at("count"), 2u);
    EXPECT_EQ(result.at("entries").at(0).at("change"), "update");
    EXPECT_EQ(result.at("entries").at(0).at("asset"), assetId);
    EXPECT_EQ(result.at("entries").at(0).at("etag"), updateEtag);
    EXPECT_EQ(result.at("entries").at(0).at("previous_etag"), importEtag);
    EXPECT_EQ(result.at("entries").at(1).at("change"), "import");

    // Add a third card write and page backwards with limit/before.
    auto created = client->call("card.create", {{"card", frostCard()}});
    ASSERT_TRUE(created.has_value()) << created.error().message;
    const auto firstPage = history(*client, {{"path", "cards/frost.json"}, {"limit", 1}});
    ASSERT_EQ(firstPage.at("count"), 1u);
    EXPECT_TRUE(firstPage.at("truncated").get<bool>());
    const std::uint64_t before = firstPage.at("entries").at(0).at("seq").get<std::uint64_t>();
    const auto secondPage =
        history(*client, {{"path", "cards/frost.json"}, {"before", before}});
    EXPECT_EQ(secondPage.at("count"), 0u);
    EXPECT_EQ(secondPage.at("before"), before);

    const auto missing = history(*client, {{"path", "cards/missing.json"}});
    EXPECT_EQ(missing.at("count"), 0u);
    EXPECT_TRUE(missing.at("present").get<bool>());
}

TEST(DocumentHistory, CodeModeWritesAppearInHistory) {
    TestService service("history-code");
    const auto token = service.createToken("agent", service.allScopes(), ApprovalMode::Auto,
                                           "agent");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);

    const nlohmann::json script =
        "return voyabon.card.create({\"card\":{\"id\":\"bolt\",\"name\":\"Bolt\","
        "\"cost\":1,\"effects\":[]}});";
    auto executed = client->call("code.execute", {{"script", script}});
    ASSERT_TRUE(executed.has_value()) << executed.error().message;
    ASSERT_TRUE(executed->at("ok").get<bool>()) << executed->dump(2);

    const auto result = history(*client, {{"path", "cards/bolt.json"}});
    ASSERT_EQ(result.at("count"), 1u);
    const auto& entry = result.at("entries").at(0);
    EXPECT_EQ(entry.at("method"), "card.create");
    EXPECT_EQ(entry.at("change"), "create");
    EXPECT_EQ(entry.at("document"), "cards/bolt.json");
    EXPECT_EQ(entry.at("decision"), "allowed");
    EXPECT_EQ(entry.at("outcome"), "ok");
    EXPECT_TRUE(entry.contains("etag"));
    EXPECT_EQ(entry.at("token").at("name"), "agent");
}

TEST(DocumentHistory, RejectsInvalidTargetsAndLimits) {
    TestService service("history-invalid");
    const auto token = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);

    auto both = client->call("project.history",
                             {{"path", "cards/spark.json"}, {"asset", "spark"}});
    ASSERT_FALSE(both.has_value());
    EXPECT_EQ(both.error().serviceCode, "invalid-target");

    auto badPath = client->call("project.history", {{"path", "secrets.txt"}});
    ASSERT_FALSE(badPath.has_value());
    EXPECT_EQ(badPath.error().serviceCode, "project-document-outside-seal-set");

    auto badLimit = client->call("project.history", {{"limit", 0}});
    ASSERT_FALSE(badLimit.has_value());
    EXPECT_EQ(badLimit.error().serviceCode, "out-of-range");

    auto emptyPath = client->call("project.history", {{"path", ""}});
    ASSERT_FALSE(emptyPath.has_value());
    EXPECT_EQ(emptyPath.error().serviceCode, "invalid-type");

    auto mixedTargets = client->call("project.history",
                                     {{"path", ""}, {"asset", "tiny"}});
    ASSERT_FALSE(mixedTargets.has_value());
    EXPECT_EQ(mixedTargets.error().serviceCode, "invalid-target");
}

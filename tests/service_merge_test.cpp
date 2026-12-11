// voyabon-service - project.mergePreview tests (Phase 7.1).
#include <gtest/gtest.h>

#include <memory>
#include <string>

#include "service_test_util.hpp"

namespace {

using namespace voyabon;
using namespace voyabon::service;
using namespace voyabon::service::test;

std::unique_ptr<Client> connectClient(const TestService& service, const Token& token) {
    auto client = std::make_unique<Client>(service.clientOptions());
    auto connected = client->connect();
    EXPECT_TRUE(connected.has_value()) << connected.error().message;
    if (!connected.has_value()) return nullptr;
    auto hello = client->hello(token.secret, "merge-test", "1.0.0");
    EXPECT_TRUE(hello.has_value()) << hello.error().message;
    if (!hello.has_value()) return nullptr;
    return client;
}

nlohmann::json currentCard(Client& client, const std::string& id) {
    auto card = client.call("card.get", {{"id", id}});
    EXPECT_TRUE(card.has_value()) << card.error().message;
    if (!card.has_value()) return nlohmann::json::object();
    return *card;
}

}  // namespace

TEST(ServiceMerge, PreviewMergesNonOverlappingChangesWithoutWriting) {
    TestService service("merge-clean");
    const auto token = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);

    const auto card = currentCard(*client, "spark");
    const nlohmann::json base = card.at("card");
    nlohmann::json local = base;
    local["name"] = "Local Spark";

    auto preview = client->call("project.mergePreview",
                                {{"path", "cards/spark.json"}, {"base", base}, {"local", local}});
    ASSERT_TRUE(preview.has_value()) << preview.error().message;
    EXPECT_TRUE(preview->at("clean").get<bool>()) << preview->dump(2);
    EXPECT_TRUE(preview->at("conflicts").empty());
    EXPECT_EQ(preview->at("merged").at("name"), "Local Spark");
    EXPECT_EQ(preview->at("path"), "cards/spark.json");
    EXPECT_TRUE(preview->at("etag").is_string());

    const auto after = currentCard(*client, "spark");
    EXPECT_EQ(after.at("etag"), card.at("etag"));
    EXPECT_EQ(after.at("card").at("name"), "Spark");
}

TEST(ServiceMerge, PreviewMergesLocalAndRemoteFieldChanges) {
    TestService service("merge-remote");
    const auto token = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);

    const auto card = currentCard(*client, "spark");
    const nlohmann::json base = card.at("card");
    nlohmann::json remoteCard = base;
    remoteCard["name"] = "Remote Spark";
    auto updated = client->call("card.update",
                                {{"card", remoteCard}, {"expectedEtag", card.at("etag")}});
    ASSERT_TRUE(updated.has_value()) << updated.error().message;

    nlohmann::json local = base;
    local["cost"] = 2;
    auto preview = client->call("project.mergePreview",
                                {{"path", "cards/spark.json"}, {"base", base}, {"local", local}});
    ASSERT_TRUE(preview.has_value()) << preview.error().message;
    EXPECT_TRUE(preview->at("clean").get<bool>()) << preview->dump(2);
    EXPECT_EQ(preview->at("merged").at("name"), "Remote Spark");
    EXPECT_EQ(preview->at("merged").at("cost"), 2);
}

TEST(ServiceMerge, PreviewReportsConflictWithPointer) {
    TestService service("merge-conflict");
    const auto token = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);

    const auto card = currentCard(*client, "spark");
    const nlohmann::json base = card.at("card");
    nlohmann::json remoteCard = base;
    remoteCard["name"] = "Remote Spark";
    auto updated = client->call("card.update",
                                {{"card", remoteCard}, {"expectedEtag", card.at("etag")}});
    ASSERT_TRUE(updated.has_value()) << updated.error().message;

    nlohmann::json local = base;
    local["name"] = "Local Spark";
    auto preview = client->call("project.mergePreview",
                                {{"path", "cards/spark.json"}, {"base", base}, {"local", local}});
    ASSERT_TRUE(preview.has_value()) << preview.error().message;
    EXPECT_FALSE(preview->at("clean").get<bool>());
    ASSERT_EQ(preview->at("conflicts").size(), 1u);
    EXPECT_EQ(preview->at("conflicts").at(0).at("path"), "/name");
    EXPECT_EQ(preview->at("conflicts").at(0).at("reason"), "both-modified");
    EXPECT_EQ(preview->at("merged").at("name"), "Local Spark");

    const auto after = currentCard(*client, "spark");
    EXPECT_EQ(after.at("card").at("name"), "Remote Spark");
}

TEST(ServiceMerge, PreviewRequiresBaseAndLocal) {
    TestService service("merge-missing");
    const auto token = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);

    auto missingBase =
        client->call("project.mergePreview",
                     {{"path", "cards/spark.json"}, {"local", nlohmann::json::object()}});
    ASSERT_FALSE(missingBase.has_value());
    EXPECT_EQ(missingBase.error().serviceCode, "missing-field");

    auto missingLocal =
        client->call("project.mergePreview",
                     {{"path", "cards/spark.json"}, {"base", nlohmann::json::object()}});
    ASSERT_FALSE(missingLocal.has_value());
    EXPECT_EQ(missingLocal.error().serviceCode, "missing-field");
}

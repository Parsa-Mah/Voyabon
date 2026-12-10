// voyabon-service - code mode (P5.6): scoped execution, audit, and approvals.
#include <gtest/gtest.h>

#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "service_test_util.hpp"
#include "voyabon/api.hpp"

namespace {

namespace fs = std::filesystem;
using namespace voyabon;
using namespace voyabon::service;
using namespace voyabon::service::test;

std::unique_ptr<Client> connectClient(const TestService& service, const Token& token) {
    auto client = std::make_unique<Client>(service.clientOptions());
    auto connected = client->connect();
    EXPECT_TRUE(connected.has_value()) << connected.error().message;
    if (!connected.has_value()) return nullptr;
    auto hello = client->hello(token.secret, "code-test", "1.0.0");
    EXPECT_TRUE(hello.has_value()) << hello.error().message;
    if (!hello.has_value()) return nullptr;
    return client;
}

std::vector<nlohmann::json> readAuditLines(const fs::path& path) {
    std::vector<nlohmann::json> records;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        records.push_back(nlohmann::json::parse(line));
    }
    return records;
}

nlohmann::json createCardCall(const std::string& id) {
    return nlohmann::json{
        {"card", nlohmann::json{{"id", id}, {"name", id}, {"cost", 1},
                                {"effects", nlohmann::json::array()}}}};
}

}  // namespace

TEST(ServiceCodeMode, SearchReadsManifestAndDocs) {
    TestService service("code-search");
    service.options.mcpDocsRoot = fs::path(VOYABON_SOURCE_DIR) / "documents";
    ASSERT_TRUE(service.start().has_value());
    const auto reader = service.createToken("reader", {Scope::Read});
    auto client = connectClient(service, reader);
    ASSERT_NE(client, nullptr);

    auto methods = client->call("code.search",
                                nlohmann::json{{"query", "approval"}, {"kinds", {"methods"}},
                                               {"limit", 5}});
    ASSERT_TRUE(methods.has_value()) << methods.error().message;
    EXPECT_EQ(methods->at("count"), 4);
    bool sawApproval = false;
    for (const auto& hit : methods->at("results")) {
        if (hit.at("name").get<std::string>().starts_with("approval.")) sawApproval = true;
    }
    EXPECT_TRUE(sawApproval);

    auto codeMethods = client->call("code.search",
                                    nlohmann::json{{"query", "code-"}, {"kinds", {"methods"}}});
    ASSERT_TRUE(codeMethods.has_value()) << codeMethods.error().message;
    bool sawExecute = false;
    for (const auto& hit : codeMethods->at("results")) {
        if (hit.at("name") == "code.execute") sawExecute = true;
    }
    EXPECT_TRUE(sawExecute);

    auto docs = client->call("code.search",
                             nlohmann::json{{"query", "approval queue"},
                                            {"kinds", {"docs"}}, {"limit", 5}});
    ASSERT_TRUE(docs.has_value()) << docs.error().message;
    ASSERT_FALSE(docs->at("results").empty());
    EXPECT_EQ(docs->at("results").front().at("kind"), "docs");
    const std::string docsPath = docs->at("results").front().at("path").get<std::string>();
    EXPECT_FALSE(docsPath.empty());
    EXPECT_TRUE(docsPath.ends_with(".md")) << docsPath;
    EXPECT_NE(docs->at("results").front().at("text").get<std::string>().find("approval"),
              std::string::npos);
}

TEST(ServiceCodeMode, ExecutesReadOnlyScriptThroughScopes) {
    TestService service("code-read");
    ASSERT_TRUE(service.start().has_value());
    const auto reader = service.createToken("reader", {Scope::Read});
    auto client = connectClient(service, reader);
    ASSERT_NE(client, nullptr);

    auto result = client->call(
        "code.execute",
        nlohmann::json{{"script", "return voyabon.card.list().length;"}});
    ASSERT_TRUE(result.has_value()) << result.error().message;
    EXPECT_TRUE(result->at("ok").get<bool>()) << result->dump(2);
    EXPECT_EQ(result->at("value"), 2);
    EXPECT_EQ(result->at("host_calls"), 1);
    EXPECT_EQ(result->at("limits").at("max_calls"), 32);

    const auto audit = readAuditLines(service.options.auditPath);
    bool sawNested = false;
    for (const auto& record : audit) {
        if (record.at("method") == "card.list" && record.at("outcome") == "ok") {
            sawNested = true;
        }
    }
    EXPECT_TRUE(sawNested);
}

TEST(ServiceCodeMode, DeniesUnscopedWriteAndLeavesProjectUnchanged) {
    TestService service("code-denied");
    ASSERT_TRUE(service.start().has_value());
    const auto reader = service.createToken("reader", {Scope::Read});
    auto client = connectClient(service, reader);
    ASSERT_NE(client, nullptr);

    auto result = client->call(
        "code.execute",
        nlohmann::json{{"script", "return voyabon.card.create(" +
                                    createCardCall("bolt").dump() + ");"}});
    ASSERT_TRUE(result.has_value()) << result.error().message;
    EXPECT_FALSE(result->at("ok").get<bool>());
    EXPECT_EQ(result->at("error").at("code"), "missing-scope");
    EXPECT_EQ(result->at("error").at("data").at("missing"), "write");
    EXPECT_EQ(result->at("host_calls"), 1);

    api::Client direct(service.project.root);
    auto cards = direct.listCards();
    ASSERT_TRUE(cards.has_value());
    EXPECT_EQ(cards->size(), 2u);

    const auto audit = readAuditLines(service.options.auditPath);
    bool sawDenied = false;
    for (const auto& record : audit) {
        if (record.at("method") == "card.create" && record.at("decision") == "denied" &&
            record.at("error") == "missing-scope") {
            sawDenied = true;
        }
    }
    EXPECT_TRUE(sawDenied);
}

TEST(ServiceCodeMode, QueuesWritesForApprovalAndAppliesAfterApproval) {
    TestService service("code-queue");
    ASSERT_TRUE(service.start().has_value());
    const auto agent =
        service.createToken("agent", {Scope::Read, Scope::Write}, ApprovalMode::Queue,
                            "agent");
    const auto admin = service.createToken("admin", {Scope::Admin}, ApprovalMode::Auto,
                                           "admin");
    auto agentClient = connectClient(service, agent);
    auto adminClient = connectClient(service, admin);
    ASSERT_NE(agentClient, nullptr);
    ASSERT_NE(adminClient, nullptr);

    auto result = agentClient->call(
        "code.execute",
        nlohmann::json{{"script", "return voyabon.card.create(" +
                                    createCardCall("queued").dump() + ");"}});
    ASSERT_TRUE(result.has_value()) << result.error().message;
    EXPECT_FALSE(result->at("ok").get<bool>());
    EXPECT_EQ(result->at("error").at("code"), "approval-required");
    const std::string approvalId =
        result->at("error").at("data").at("approval_id").get<std::string>();
    ASSERT_FALSE(approvalId.empty());

    api::Client direct(service.project.root);
    EXPECT_EQ(direct.listCards()->size(), 2u);

    auto approvals = adminClient->approvalList();
    ASSERT_TRUE(approvals.has_value()) << approvals.error().message;
    ASSERT_EQ(approvals->at("pending"), 1);
    const auto& pending = approvals->at("approvals").front();
    EXPECT_EQ(pending.at("method"), "card.create");
    EXPECT_TRUE(pending.at("diff").is_object());
    EXPECT_EQ(pending.at("state"), "pending");

    auto approved = adminClient->approvalApprove(approvalId);
    ASSERT_TRUE(approved.has_value()) << approved.error().message;
    EXPECT_EQ(approved->at("approval").at("state"), "approved");

    auto cards = direct.listCards();
    ASSERT_TRUE(cards.has_value());
    EXPECT_EQ(cards->size(), 3u);

    const auto audit = readAuditLines(service.options.auditPath);
    bool sawPending = false;
    for (const auto& record : audit) {
        if (record.at("method") == "card.create" && record.at("decision") == "pending" &&
            record.value("approval_id", "") == approvalId) {
            sawPending = true;
        }
    }
    EXPECT_TRUE(sawPending);
}

TEST(ServiceCodeMode, ExecutesAutoApprovedWrites) {
    TestService service("code-auto");
    ASSERT_TRUE(service.start().has_value());
    const auto writer =
        service.createToken("writer", {Scope::Read, Scope::Write}, ApprovalMode::Auto,
                            "artist");
    auto client = connectClient(service, writer);
    ASSERT_NE(client, nullptr);

    auto result = client->call(
        "code.execute",
        nlohmann::json{{"script", "return voyabon.card.create(" +
                                    createCardCall("direct").dump() + ");"}});
    ASSERT_TRUE(result.has_value()) << result.error().message;
    EXPECT_TRUE(result->at("ok").get<bool>()) << result->dump(2);
    EXPECT_EQ(result->at("value").at("card").at("id"), "direct");

    api::Client direct(service.project.root);
    auto cards = direct.listCards();
    ASSERT_TRUE(cards.has_value());
    EXPECT_EQ(cards->size(), 3u);
}

TEST(ServiceCodeMode, SimulateScopeIsEnforcedPerCall) {
    TestService service("code-simulate");
    ASSERT_TRUE(service.start().has_value());
    const auto simulator = service.createToken("sim", {Scope::Read, Scope::Simulate});
    const auto reader = service.createToken("reader", {Scope::Read});
    auto simClient = connectClient(service, simulator);
    auto readClient = connectClient(service, reader);
    ASSERT_NE(simClient, nullptr);
    ASSERT_NE(readClient, nullptr);

    auto allowed = simClient->call(
        "code.execute",
        nlohmann::json{{"script", "return voyabon.simulation.run();"}});
    ASSERT_TRUE(allowed.has_value()) << allowed.error().message;
    ASSERT_TRUE(allowed->at("ok").get<bool>()) << allowed->dump(2);
    EXPECT_EQ(allowed->at("host_calls"), 1);
    EXPECT_TRUE(allowed->at("value").contains("winner"));

    auto mass = simClient->call(
        "code.execute",
        nlohmann::json{{"script",
                        "return voyabon.simulation.massSimulate({matches: 2, jobs: 1});"}});
    ASSERT_TRUE(mass.has_value()) << mass.error().message;
    ASSERT_TRUE(mass->at("ok").get<bool>()) << mass->dump(2);
    EXPECT_EQ(mass->at("value").at("matches"), 2);

    auto denied = readClient->call(
        "code.execute",
        nlohmann::json{{"script", "return voyabon.simulation.run();"}});
    ASSERT_TRUE(denied.has_value()) << denied.error().message;
    EXPECT_FALSE(denied->at("ok").get<bool>());
    EXPECT_EQ(denied->at("error").at("code"), "missing-scope");
    EXPECT_EQ(denied->at("error").at("data").at("missing"), "simulate");
}

TEST(ServiceCodeMode, CapsNestedCallsAndRejectsServiceMethods) {
    TestService service("code-caps");
    ASSERT_TRUE(service.start().has_value());
    const auto reader = service.createToken("reader", {Scope::Read});
    auto client = connectClient(service, reader);
    ASSERT_NE(client, nullptr);

    auto result = client->call(
        "code.execute",
        nlohmann::json{{"script",
                        "let count = 0; try { for (;;) { voyabon.project.inspect(); "
                        "count += 1; } } catch (error) { return {count: count, "
                        "code: error.code}; }"},
                       {"maxCalls", 2}});
    ASSERT_TRUE(result.has_value()) << result.error().message;
    ASSERT_TRUE(result->at("ok").get<bool>()) << result->dump(2);
    EXPECT_EQ(result->at("value").at("count"), 2);
    EXPECT_EQ(result->at("value").at("code"), "call-limit");
    EXPECT_EQ(result->at("host_calls"), 2);

    auto denied = client->call(
        "code.execute",
        nlohmann::json{{"script",
                        "const raw = __voyabon_host(\"service.shutdown\", \"{}\"); "
                        "return JSON.parse(raw);"}});
    ASSERT_TRUE(denied.has_value()) << denied.error().message;
    ASSERT_TRUE(denied->at("ok").get<bool>()) << denied->dump(2);
    EXPECT_FALSE(denied->at("value").at("ok").get<bool>());
    EXPECT_EQ(denied->at("value").at("error").at("code"), "method-not-allowed");
    EXPECT_TRUE(service.server->running());

    auto sealDenied = client->call(
        "code.execute",
        nlohmann::json{{"script",
                        "const raw = __voyabon_host(\"project.seal\", \"{}\"); "
                        "return JSON.parse(raw);"}});
    ASSERT_TRUE(sealDenied.has_value()) << sealDenied.error().message;
    ASSERT_TRUE(sealDenied->at("ok").get<bool>()) << sealDenied->dump(2);
    EXPECT_FALSE(sealDenied->at("value").at("ok").get<bool>());
    EXPECT_EQ(sealDenied->at("value").at("error").at("code"), "method-not-allowed");
}

TEST(ServiceCodeMode, EnforcesTimeoutAndOutputLimits) {
    TestService service("code-limits");
    ASSERT_TRUE(service.start().has_value());
    const auto reader = service.createToken("reader", {Scope::Read});
    auto client = connectClient(service, reader);
    ASSERT_NE(client, nullptr);

    auto timeout = client->call("code.execute",
                                nlohmann::json{{"script", "while (true) {}"},
                                               {"timeoutMs", 50}});
    ASSERT_TRUE(timeout.has_value()) << timeout.error().message;
    EXPECT_FALSE(timeout->at("ok").get<bool>());
    EXPECT_TRUE(timeout->at("error").at("code") == "timeout" ||
                timeout->at("error").at("code") == "step-limit")
        << timeout->dump(2);

    auto output = client->call(
        "code.execute",
        nlohmann::json{{"script", "return \"x\".repeat(4096);"},
                       {"maxOutputBytes", 1024}});
    ASSERT_TRUE(output.has_value()) << output.error().message;
    EXPECT_FALSE(output->at("ok").get<bool>());
    EXPECT_EQ(output->at("error").at("code"), "output-limit");
}

TEST(ServiceCodeMode, ManifestAdvertisesCodeModeButNotInSdk) {
    const nlohmann::json manifest = serviceManifest();
    bool sawSearch = false;
    bool sawExecute = false;
    for (const auto& method : manifest.at("service_methods")) {
        const std::string name = method.at("name").get<std::string>();
        if (name == "code.search") sawSearch = true;
        if (name == "code.execute") sawExecute = true;
    }
    EXPECT_TRUE(sawSearch);
    EXPECT_TRUE(sawExecute);

    for (const auto& method : manifest.at("api_methods")) {
        EXPECT_NE(method.at("name").get<std::string>().rfind("code.", 0), 0u);
    }

    const nlohmann::json describe = api::Client::describe();
    for (const auto& method : describe.at("methods")) {
        EXPECT_NE(method.at("name").get<std::string>().rfind("code.", 0), 0u);
    }
}

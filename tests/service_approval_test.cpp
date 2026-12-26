// voyabon-service - approval queue, previews, and exactly-once decisions (P5.2).
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "service_test_util.hpp"
#include "diff.hpp"
#include "voyabon/api.hpp"

namespace {

namespace fs = std::filesystem;
using namespace voyabon;
using namespace voyabon::service;
using namespace voyabon::service::test;

std::unique_ptr<Client> connectClient(const TestService& service, const Token& token,
                                      const std::string& name = "test-client") {
    auto client = std::make_unique<Client>(service.clientOptions());
    auto connected = client->connect();
    EXPECT_TRUE(connected.has_value()) << connected.error().message;
    if (!connected.has_value()) return nullptr;
    auto hello = client->hello(token.secret, name, "1.0.0");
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

nlohmann::json queuedError(const std::expected<nlohmann::json, ServiceError>& result) {
    EXPECT_FALSE(result.has_value());
    if (result.has_value()) return nlohmann::json::object();
    EXPECT_EQ(result.error().code, kRpcApprovalRequired);
    EXPECT_EQ(result.error().serviceCode, "approval-required");
    return result.error().data;
}

std::string shellQuote(const std::string& text) {
#ifdef _WIN32
    // _popen runs through cmd.exe, which needs double quotes. Embedded quotes
    // are not expected in test paths/tokens; escape them for completeness.
    std::string quoted = "\"";
    for (const char c : text) {
        if (c == '"') quoted += "\\\"";
        else quoted.push_back(c);
    }
    quoted.push_back('"');
    return quoted;
#else
    std::string quoted = "'";
    for (const char c : text) {
        if (c == '\'') quoted += "'\\''";
        else quoted.push_back(c);
    }
    quoted.push_back('\'');
    return quoted;
#endif
}

std::string runCli(const std::string& command, int& status) {
    std::string output;
#ifdef _WIN32
    // _popen runs through cmd.exe; wrapping the whole line in one extra pair
    // of quotes keeps cmd from mis-parsing a leading quoted executable path.
    const std::string line = "\"" + command + "\"";
    FILE* pipe = ::_popen(line.c_str(), "rb");
#else
    FILE* pipe = ::popen(command.c_str(), "r");
#endif
    if (pipe == nullptr) {
        status = -1;
        return output;
    }
    char buffer[4096];
    while (std::fgets(buffer, sizeof(buffer), pipe) != nullptr) output += buffer;
#ifdef _WIN32
    status = ::_pclose(pipe);
#else
    status = ::pclose(pipe);
#endif
    return output;
}

struct ApprovalFixture {
    TestService service;
    Token agent;
    Token admin;

    explicit ApprovalFixture(const std::string& tag) : service(tag) {
        agent = service.createToken("agent", {Scope::Read, Scope::Write, Scope::Simulate},
                                    ApprovalMode::Queue, "agent");
        admin = service.createToken("admin", service.allScopes(), ApprovalMode::Auto, "admin");
        EXPECT_TRUE(service.start().has_value());
    }
};

TEST(ServiceApproval, DiffIsDeterministicAndStructured) {
    using voyabon::service::detail::diffJson;
    using voyabon::service::detail::JsonDiffOptions;
    const nlohmann::json before = {{"b", 1},
                                   {"a", {{"x", true}, {"y", 2}}},
                                   {"list", nlohmann::json::array({1, 2, 3})}};
    const nlohmann::json after = {{"a", {{"x", false}, {"z", 3}}},
                                  {"list", nlohmann::json::array({1, 4})},
                                  {"new", "value"}};
    const auto diff = diffJson(before, after);
    EXPECT_EQ(diff, diffJson(before, after));
    EXPECT_EQ(diff.at("summary").at("added"), 2);
    EXPECT_EQ(diff.at("summary").at("removed"), 3);
    EXPECT_EQ(diff.at("summary").at("changed"), 2);
    EXPECT_FALSE(diff.at("summary").at("truncated").get<bool>());

    std::vector<std::string> paths;
    for (const auto& action : diff.at("actions")) {
        ASSERT_TRUE(action.contains("path"));
        ASSERT_TRUE(action.contains("op"));
        paths.push_back(action.at("path").get<std::string>());
    }
    EXPECT_TRUE(std::is_sorted(paths.begin(), paths.end()));

    const auto truncated = diffJson(before, after, JsonDiffOptions{2});
    EXPECT_TRUE(truncated.at("summary").at("truncated").get<bool>());
    EXPECT_LE(truncated.at("actions").size(), 2u);
}

TEST(ServiceApproval, QueuePreviewApproveAndExactlyOnce) {
    ApprovalFixture fixture("approve");
    auto agent = connectClient(fixture.service, fixture.agent, "agent-client");
    auto admin = connectClient(fixture.service, fixture.admin, "admin-client");
    ASSERT_NE(agent, nullptr);
    ASSERT_NE(admin, nullptr);

    const auto data = queuedError(agent->call(
        "card.create", {{"card", minimalCard("queued", "Queued")}}));
    const std::string approvalId = data.at("approval_id").get<std::string>();
    EXPECT_EQ(approvalId.rfind("apr_", 0), 0u);
    EXPECT_EQ(data.at("status"), "pending");
    EXPECT_EQ(data.at("method"), "card.create");
    EXPECT_EQ(data.at("approval").at("state"), "pending");
    EXPECT_EQ(data.at("approval").at("diff").at("target"), "cards/queued.json");
    EXPECT_FALSE(fs::exists(fixture.service.project.root / "cards" / "queued.json"));

    auto pending = admin->call("approval.list", {{"state", "pending"}});
    ASSERT_TRUE(pending.has_value()) << pending.error().message;
    EXPECT_EQ(pending->at("pending"), 1);
    EXPECT_EQ(pending->at("count"), 1);
    ASSERT_EQ(pending->at("approvals").size(), 1u);
    EXPECT_EQ(pending->at("approvals").at(0).at("id"), approvalId);
    EXPECT_FALSE(pending->at("approvals").at(0).contains("params"));

    auto own = agent->call("approval.get", {{"id", approvalId}});
    ASSERT_TRUE(own.has_value()) << own.error().message;
    EXPECT_EQ(own->at("approval").at("state"), "pending");

    auto approved = admin->call("approval.approve", {{"id", approvalId}});
    ASSERT_TRUE(approved.has_value()) << approved.error().message;
    EXPECT_EQ(approved->at("approval").at("state"), "approved");
    EXPECT_EQ(approved->at("approval").at("decision").at("outcome"), "approved");
    EXPECT_EQ(approved->at("approval").at("result").at("card").at("id"), "queued");
    EXPECT_TRUE(fs::exists(fixture.service.project.root / "cards" / "queued.json"));

    auto again = admin->call("approval.approve", {{"id", approvalId}});
    ASSERT_FALSE(again.has_value());
    EXPECT_EQ(again.error().code, kRpcApprovalDecided);
    EXPECT_EQ(again.error().serviceCode, "approval-decided");

    auto fetched = agent->call("approval.get", {{"id", approvalId}});
    ASSERT_TRUE(fetched.has_value()) << fetched.error().message;
    EXPECT_EQ(fetched->at("approval").at("state"), "approved");
    EXPECT_EQ(fetched->at("approval").at("result").at("card").at("name"), "Queued");

    auto status = admin->status();
    ASSERT_TRUE(status.has_value());
    EXPECT_EQ(status->at("approvals_pending"), 0);

    const auto audit = readAuditLines(fixture.service.options.auditPath);
    bool sawPending = false;
    bool sawExecution = false;
    bool sawDecision = false;
    for (const auto& line : audit) {
        if (line.value("method", "") == "card.create" &&
            line.value("approval_id", "") == approvalId) {
            if (line.value("decision", "") == "pending" &&
                line.value("outcome", "") == "pending") {
                sawPending = true;
            }
            if (line.value("decision", "") == "allowed" && line.value("outcome", "") == "ok") {
                sawExecution = true;
            }
        }
        if (line.value("method", "") == "approval.approve" &&
            line.value("approval_id", "") == approvalId) {
            sawDecision = true;
        }
    }
    EXPECT_TRUE(sawPending);
    EXPECT_TRUE(sawExecution);
    EXPECT_TRUE(sawDecision);
}

TEST(ServiceApproval, RejectKeepsProjectUnchanged) {
    ApprovalFixture fixture("reject");
    auto agent = connectClient(fixture.service, fixture.agent);
    auto admin = connectClient(fixture.service, fixture.admin);
    ASSERT_NE(agent, nullptr);
    ASSERT_NE(admin, nullptr);

    const auto data = queuedError(
        agent->call("card.create", {{"card", minimalCard("rejected", "Rejected")}}));
    const std::string id = data.at("approval_id").get<std::string>();

    auto rejected = admin->call("approval.reject", {{"id", id}, {"reason", "not now"}});
    ASSERT_TRUE(rejected.has_value()) << rejected.error().message;
    EXPECT_EQ(rejected->at("approval").at("state"), "rejected");
    EXPECT_EQ(rejected->at("approval").at("decision").at("outcome"), "rejected");
    EXPECT_EQ(rejected->at("approval").at("decision").at("reason"), "not now");
    EXPECT_FALSE(fs::exists(fixture.service.project.root / "cards" / "rejected.json"));

    auto again = admin->call("approval.approve", {{"id", id}});
    ASSERT_FALSE(again.has_value());
    EXPECT_EQ(again.error().code, kRpcApprovalDecided);

    const auto audit = readAuditLines(fixture.service.options.auditPath);
    bool sawRejection = false;
    for (const auto& line : audit) {
        if (line.value("method", "") == "card.create" &&
            line.value("approval_id", "") == id &&
            line.value("decision", "") == "denied" &&
            line.value("outcome", "") == "rejected") {
            sawRejection = true;
        }
    }
    EXPECT_TRUE(sawRejection);
}

TEST(ServiceApproval, OwnershipAndAdminVisibility) {
    ApprovalFixture fixture("ownership");
    const auto otherAgent =
        fixture.service.createToken("other", {Scope::Read, Scope::Write}, ApprovalMode::Queue);
    auto agent = connectClient(fixture.service, fixture.agent);
    auto other = connectClient(fixture.service, otherAgent);
    auto admin = connectClient(fixture.service, fixture.admin);
    ASSERT_NE(agent, nullptr);
    ASSERT_NE(other, nullptr);
    ASSERT_NE(admin, nullptr);

    const auto data = queuedError(
        agent->call("card.create", {{"card", minimalCard("private", "Private")}}));
    const std::string id = data.at("approval_id").get<std::string>();

    auto hidden = other->call("approval.get", {{"id", id}});
    ASSERT_FALSE(hidden.has_value());
    EXPECT_EQ(hidden.error().serviceCode, "approval-forbidden");

    auto list = other->call("approval.list");
    ASSERT_FALSE(list.has_value());
    EXPECT_EQ(list.error().serviceCode, "missing-scope");

    auto visible = agent->call("approval.get", {{"id", id}});
    ASSERT_TRUE(visible.has_value()) << visible.error().message;
    EXPECT_EQ(visible->at("approval").at("id"), id);
}

TEST(ServiceApproval, WriteOnlyOwnerDoesNotSeeDiff) {
    ApprovalFixture fixture("redact");
    const auto writer = fixture.service.createToken(
        "writer", {Scope::Write}, ApprovalMode::Queue);
    auto agent = connectClient(fixture.service, writer);
    auto admin = connectClient(fixture.service, fixture.admin);
    ASSERT_NE(agent, nullptr);
    ASSERT_NE(admin, nullptr);

    auto card = admin->call("card.get", {{"id", "spark"}});
    ASSERT_TRUE(card.has_value()) << card.error().message;
    nlohmann::json updated = card->at("card");
    updated["name"] = "Redacted Spark";
    auto queued = agent->call("card.update", {{"card", updated}});
    ASSERT_FALSE(queued.has_value());
    ASSERT_EQ(queued.error().code, kRpcApprovalRequired);
    EXPECT_TRUE(queued.error().data.at("approval").at("diff").is_null());
    EXPECT_TRUE(queued.error().data.at("approval").at("diff_redacted").get<bool>());
    const std::string id = queued.error().data.at("approval_id").get<std::string>();

    auto own = agent->call("approval.get", {{"id", id}});
    ASSERT_TRUE(own.has_value()) << own.error().message;
    EXPECT_TRUE(own->at("approval").at("diff").is_null());
    EXPECT_TRUE(own->at("approval").at("diff_redacted").get<bool>());

    auto adminView = admin->call("approval.get", {{"id", id}});
    ASSERT_TRUE(adminView.has_value()) << adminView.error().message;
    EXPECT_TRUE(adminView->at("approval").at("diff").is_object());
    EXPECT_FALSE(adminView->at("approval").contains("diff_redacted"));
}

TEST(ServiceApproval, StaleApprovalRequiresReReview) {
    ApprovalFixture fixture("stale");
    auto agent = connectClient(fixture.service, fixture.agent);
    auto admin = connectClient(fixture.service, fixture.admin);
    ASSERT_NE(agent, nullptr);
    ASSERT_NE(admin, nullptr);

    auto card = admin->call("card.get", {{"id", "spark"}});
    ASSERT_TRUE(card.has_value()) << card.error().message;
    nlohmann::json queuedCard = card->at("card");
    queuedCard["name"] = "Queued Spark";
    const auto data =
        queuedError(agent->call("card.update", {{"card", queuedCard}}));
    const std::string id = data.at("approval_id").get<std::string>();

    nlohmann::json externalCard = card->at("card");
    externalCard["name"] = "External Spark";
    auto external = admin->call(
        "card.update", {{"card", externalCard}, {"expectedEtag", card->at("etag")}});
    ASSERT_TRUE(external.has_value()) << external.error().message;

    auto stale = admin->call("approval.approve", {{"id", id}});
    ASSERT_FALSE(stale.has_value());
    EXPECT_EQ(stale.error().code, kRpcApprovalStale);
    EXPECT_EQ(stale.error().serviceCode, "approval-stale");
    EXPECT_EQ(stale.error().data.at("approval").at("state"), "pending");
    EXPECT_EQ(stale.error().data.at("approval").at("diff").at("target"),
              "cards/spark.json");

    auto approved = admin->call("approval.approve", {{"id", id}});
    ASSERT_TRUE(approved.has_value()) << approved.error().message;
    EXPECT_EQ(approved->at("approval").at("state"), "approved");

    auto current = admin->call("card.get", {{"id", "spark"}});
    ASSERT_TRUE(current.has_value()) << current.error().message;
    EXPECT_EQ(current->at("card").at("name"), "Queued Spark");
}

TEST(ServiceApproval, ConcurrentApprovalsKeepPreconditionsAtomic) {
    ApprovalFixture fixture("approval-race");
    auto agent = connectClient(fixture.service, fixture.agent);
    auto adminA = connectClient(fixture.service, fixture.admin, "admin-a");
    auto adminB = connectClient(fixture.service, fixture.admin, "admin-b");
    ASSERT_NE(agent, nullptr);
    ASSERT_NE(adminA, nullptr);
    ASSERT_NE(adminB, nullptr);

    auto card = adminA->call("card.get", {{"id", "spark"}});
    ASSERT_TRUE(card.has_value()) << card.error().message;
    nlohmann::json firstCard = card->at("card");
    firstCard["name"] = "Approved A";
    nlohmann::json secondCard = card->at("card");
    secondCard["name"] = "Approved B";

    const auto firstData = queuedError(
        agent->call("card.update", {{"card", firstCard}, {"expectedEtag", card->at("etag")}}));
    const auto secondData = queuedError(
        agent->call("card.update", {{"card", secondCard}, {"expectedEtag", card->at("etag")}}));
    const std::string firstId = firstData.at("approval_id").get<std::string>();
    const std::string secondId = secondData.at("approval_id").get<std::string>();

    std::vector<std::expected<nlohmann::json, ServiceError>> results(2);
    std::thread first([&] { results[0] = adminA->call("approval.approve", {{"id", firstId}}); });
    std::thread second([&] { results[1] = adminB->call("approval.approve", {{"id", secondId}}); });
    first.join();
    second.join();

    const int approved = static_cast<int>(results[0].has_value()) +
                         static_cast<int>(results[1].has_value());
    EXPECT_EQ(approved, 1);
    int stale = 0;
    for (const auto& result : results) {
        if (!result.has_value() && result.error().serviceCode == "approval-stale") ++stale;
    }
    EXPECT_EQ(stale, 1);

    const auto current = adminA->call("card.get", {{"id", "spark"}});
    ASSERT_TRUE(current.has_value()) << current.error().message;
    const std::string finalName = current->at("card").at("name").get<std::string>();
    EXPECT_TRUE(finalName == "Approved A" || finalName == "Approved B");

    const auto pending = adminA->call("approval.list", {{"state", "pending"}});
    ASSERT_TRUE(pending.has_value()) << pending.error().message;
    EXPECT_EQ(pending->at("count").get<std::uint64_t>(), 1u);
}

TEST(ServiceApproval, CompilePreviewRunsOnce) {
    ApprovalFixture fixture("compile");
    auto agent = connectClient(fixture.service, fixture.agent);
    auto admin = connectClient(fixture.service, fixture.admin);
    ASSERT_NE(agent, nullptr);
    ASSERT_NE(admin, nullptr);

    writeFile(fixture.service.project.root / "cards" / "fresh.dsl",
              "card fresh\ncost 2\neffect draw 1\n");

    const auto data = queuedError(agent->call("authoring.compile"));
    const std::string id = data.at("approval_id").get<std::string>();
    EXPECT_EQ(data.at("approval").at("diff").at("operation"), "compile");
    ASSERT_EQ(data.at("approval").at("diff").at("files").size(), 1u);
    EXPECT_EQ(data.at("approval").at("diff").at("files").at(0).at("path"),
              "cards/fresh.json");
    EXPECT_FALSE(fs::exists(fixture.service.project.root / "cards" / "fresh.json"));

    auto approved = admin->call("approval.approve", {{"id", id}});
    ASSERT_TRUE(approved.has_value()) << approved.error().message;
    EXPECT_EQ(approved->at("approval").at("state"), "approved");
    EXPECT_TRUE(approved->at("approval").at("result").at("valid").get<bool>());
    EXPECT_TRUE(fs::exists(fixture.service.project.root / "cards" / "fresh.json"));
}

TEST(ServiceApproval, AssetImportPreviewAndExecute) {
    ApprovalFixture fixture("asset");
    auto agent = connectClient(fixture.service, fixture.agent);
    auto admin = connectClient(fixture.service, fixture.admin);
    ASSERT_NE(agent, nullptr);
    ASSERT_NE(admin, nullptr);

    writeTinyPng(fixture.service.project.root / "incoming" / "tiny.png");
    const auto data = queuedError(agent->call(
        "asset.import", {{"source", "incoming/tiny.png"}, {"id", "tiny"}}));
    const std::string id = data.at("approval_id").get<std::string>();
    EXPECT_EQ(data.at("approval").at("diff").at("target"), "assets/images/tiny.png");
    EXPECT_FALSE(fs::exists(fixture.service.project.root / "assets" / "images" / "tiny.png"));

    auto approved = admin->call("approval.approve", {{"id", id}});
    ASSERT_TRUE(approved.has_value()) << approved.error().message;
    EXPECT_EQ(approved->at("approval").at("state"), "approved");
    EXPECT_EQ(approved->at("approval").at("result").at("asset").at("id"), "tiny");
    EXPECT_TRUE(fs::exists(fixture.service.project.root / "assets" / "images" / "tiny.png"));
}

TEST(ServiceApproval, RevokedOwnerNeverExecutes) {
    ApprovalFixture fixture("revoked-owner");
    auto agent = connectClient(fixture.service, fixture.agent);
    auto admin = connectClient(fixture.service, fixture.admin);
    ASSERT_NE(agent, nullptr);
    ASSERT_NE(admin, nullptr);

    const auto data = queuedError(
        agent->call("card.create", {{"card", minimalCard("orphan", "Orphan")}}));
    const std::string id = data.at("approval_id").get<std::string>();

    auto store = TokenStore::load(fixture.service.project.root,
                                  fixture.service.options.stateDir);
    ASSERT_TRUE(store.has_value());
    ASSERT_TRUE(store->revoke(fixture.agent.id).has_value());

    auto approved = admin->call("approval.approve", {{"id", id}});
    ASSERT_FALSE(approved.has_value());
    EXPECT_EQ(approved.error().serviceCode, "owner-revoked");
    EXPECT_FALSE(fs::exists(fixture.service.project.root / "cards" / "orphan.json"));

    auto fetched = admin->call("approval.get", {{"id", id}});
    ASSERT_TRUE(fetched.has_value()) << fetched.error().message;
    EXPECT_EQ(fetched->at("approval").at("state"), "failed");
    EXPECT_EQ(fetched->at("approval").at("error").at("data").at("service_code"),
              "owner-revoked");
}

TEST(ServiceApproval, QueueCapAndMalformedStore) {
    ApprovalFixture fixture("caps");
    fixture.service.options.maxPendingApprovals = 1;
    fixture.service.options.maxApprovalEntries = 1;
    fixture.service.server->stop();
    fixture.service.server.reset();
    ASSERT_TRUE(fixture.service.start().has_value());

    auto agent = connectClient(fixture.service, fixture.agent);
    auto admin = connectClient(fixture.service, fixture.admin);
    ASSERT_NE(agent, nullptr);
    ASSERT_NE(admin, nullptr);

    auto first = agent->call("card.create", {{"card", minimalCard("one", "One")}});
    ASSERT_FALSE(first.has_value());
    EXPECT_EQ(first.error().serviceCode, "approval-required");
    auto full = agent->call("card.create", {{"card", minimalCard("two", "Two")}});
    ASSERT_FALSE(full.has_value());
    EXPECT_EQ(full.error().code, kRpcCapExceeded);
    EXPECT_EQ(full.error().serviceCode, "approval-queue-full");

    fixture.service.server->stop();
    fixture.service.server.reset();
    writeFile(fixture.service.project.root / ".voyabon" / "approvals.json", "{not json");
    ASSERT_TRUE(fixture.service.start().has_value());
    admin = connectClient(fixture.service, fixture.admin);
    ASSERT_NE(admin, nullptr);
    auto broken = admin->call("approval.list");
    ASSERT_FALSE(broken.has_value());
    EXPECT_EQ(broken.error().serviceCode, "approval-store-invalid");
    EXPECT_TRUE(admin->call("card.list").has_value());
}

TEST(ServiceApproval, PersistsAcrossRestart) {
    ApprovalFixture fixture("persist");
    auto agent = connectClient(fixture.service, fixture.agent);
    ASSERT_NE(agent, nullptr);
    const auto data = queuedError(
        agent->call("card.create", {{"card", minimalCard("durable", "Durable")}}));
    const std::string id = data.at("approval_id").get<std::string>();

    fixture.service.server->stop();
    fixture.service.server.reset();
    ASSERT_TRUE(fixture.service.start().has_value());

    auto admin = connectClient(fixture.service, fixture.admin);
    ASSERT_NE(admin, nullptr);
    auto pending = admin->call("approval.list", {{"state", "pending"}});
    ASSERT_TRUE(pending.has_value()) << pending.error().message;
    ASSERT_EQ(pending->at("approvals").size(), 1u);
    EXPECT_EQ(pending->at("approvals").at(0).at("id"), id);

    auto approved = admin->call("approval.approve", {{"id", id}});
    ASSERT_TRUE(approved.has_value()) << approved.error().message;
    EXPECT_TRUE(fs::exists(fixture.service.project.root / "cards" / "durable.json"));
}

TEST(ServiceApproval, InterruptedExecutionFailsClosed) {
    ApprovalFixture fixture("interrupted");
    auto agent = connectClient(fixture.service, fixture.agent);
    ASSERT_NE(agent, nullptr);
    const auto data = queuedError(
        agent->call("card.create", {{"card", minimalCard("interrupted", "Interrupted")}}));
    const std::string id = data.at("approval_id").get<std::string>();

    fixture.service.server->stop();
    fixture.service.server.reset();

    const fs::path storePath =
        fixture.service.project.root / ".voyabon" / "approvals.json";
    nlohmann::json store;
    {
        std::ifstream in(storePath);
        ASSERT_TRUE(in.is_open());
        in >> store;
    }
    ASSERT_TRUE(store.contains("entries"));
    for (auto& entry : store.at("entries")) {
        if (entry.at("id") == id) entry["state"] = "executing";
    }
    writeFile(storePath, store.dump(2) + "\n");

    ASSERT_TRUE(fixture.service.start().has_value());
    auto admin = connectClient(fixture.service, fixture.admin);
    ASSERT_NE(admin, nullptr);
    auto fetched = admin->call("approval.get", {{"id", id}});
    ASSERT_TRUE(fetched.has_value()) << fetched.error().message;
    EXPECT_EQ(fetched->at("approval").at("state"), "failed");
    EXPECT_EQ(fetched->at("approval").at("error").at("data").at("service_code"),
              "execution-interrupted");
    EXPECT_FALSE(fs::exists(fixture.service.project.root / "cards" / "interrupted.json"));
}

TEST(ServiceApproval, DynamicWritesRequireWriteScope) {
    ApprovalFixture fixture("dynamic");
    const auto simulator = fixture.service.createToken(
        "simulator", {Scope::Read, Scope::Simulate}, ApprovalMode::Auto);
    auto client = connectClient(fixture.service, simulator);
    ASSERT_NE(client, nullptr);

    auto compileCheck = client->call("check.run");
    ASSERT_FALSE(compileCheck.has_value());
    EXPECT_EQ(compileCheck.error().serviceCode, "missing-scope");

    auto readOnlyCheck = client->call("check.run", {{"compile", false}, {"simulate", false}});
    ASSERT_TRUE(readOnlyCheck.has_value()) << readOnlyCheck.error().message;

    auto logSimulation =
        client->call("simulation.massSimulate", {{"matches", 1}, {"logPath", "x.jsonl"}});
    ASSERT_FALSE(logSimulation.has_value());
    EXPECT_EQ(logSimulation.error().serviceCode, "missing-scope");

    auto plainSimulation = client->call("simulation.massSimulate", {{"matches", 1}});
    ASSERT_TRUE(plainSimulation.has_value()) << plainSimulation.error().message;
}

TEST(ServiceApproval, PreviewsCoverEveryWriteMethod) {
    ApprovalFixture fixture("preview-all");
    auto agent = connectClient(fixture.service, fixture.agent);
    auto admin = connectClient(fixture.service, fixture.admin);
    ASSERT_NE(agent, nullptr);
    ASSERT_NE(admin, nullptr);

    writeTinyPng(fixture.service.project.root / "incoming" / "tiny.png");
    writeTinyPng(fixture.service.project.root / "incoming" / "second.png");
    auto imported = admin->call(
        "asset.import", {{"source", "incoming/tiny.png"}, {"id", "tiny"}});
    ASSERT_TRUE(imported.has_value()) << imported.error().message;

    const std::string templateId = "standard";
    auto createdTemplate = admin->call(
        "template.create",
        {{"template",
          {{"id", templateId},
           {"name", "Standard"},
           {"canvas", {{"width", 400}, {"height", 560}}},
           {"layers",
            nlohmann::json::array({{{"id", "title"},
                                    {"kind", "title"},
                                    {"rect", {{"x", 16}, {"y", 16}, {"width", 368},
                                              {"height", 48}}},
                                    {"text", "Card"}}})}}}});
    ASSERT_TRUE(createdTemplate.has_value()) << createdTemplate.error().message;

    auto spark = admin->call("card.get", {{"id", "spark"}});
    ASSERT_TRUE(spark.has_value());
    auto aggro = admin->call("deck.get", {{"id", "aggro"}});
    ASSERT_TRUE(aggro.has_value());
    auto cardTemplate = admin->call("template.get", {{"id", templateId}});
    ASSERT_TRUE(cardTemplate.has_value());

    nlohmann::json changedDeck = aggro->at("deck");
    changedDeck["cards"].at(0)["quantity"] = 3;
    nlohmann::json changedTemplate = cardTemplate->at("template");
    changedTemplate["name"] = "Standard v2";

    const std::vector<std::pair<std::string, nlohmann::json>> writes = {
        {"card.addEffect",
         {{"cardId", "spark"},
          {"effect", {{"type", "damage"}, {"payload", {{"amount", 1}}}}}}},
        {"card.delete", {{"id", "mend"}}},
        {"deck.update", {{"deck", changedDeck}}},
        {"asset.update",
         {{"id", "tiny"},
          {"tags", nlohmann::json::array({"new"})},
          {"license", "CC0"}}},
        {"asset.reimport", {{"id", "tiny"}, {"source", "incoming/tiny.png"}}},
        {"asset.delete", {{"id", "tiny"}}},
        {"asset.import", {{"source", "incoming/second.png"}, {"id", "second"}}},
        {"template.update", {{"template", changedTemplate}}},
        {"template.delete", {{"id", templateId}}},
        {"authoring.compile", nlohmann::json::object()},
        {"check.run", nlohmann::json::object()},
        {"simulation.archive", {{"logPath", "out/archive.jsonl"}}},
        {"simulation.massSimulate", {{"matches", 1}, {"logPath", "out/mass.jsonl"}}},
    };

    std::vector<std::string> ids;
    for (const auto& [method, params] : writes) {
        auto queued = agent->call(method, params);
        ASSERT_FALSE(queued.has_value()) << method;
        EXPECT_EQ(queued.error().code, kRpcApprovalRequired) << method;
        if (!queued.has_value()) {
            ASSERT_TRUE(queued.error().data.contains("approval_id")) << method;
            ids.push_back(queued.error().data.at("approval_id").get<std::string>());
            const auto& diff = queued.error().data.at("approval").at("diff");
            EXPECT_TRUE(diff.is_object()) << method;
        }
    }
    ASSERT_EQ(ids.size(), writes.size());

    auto deleteDiff = admin->call("approval.get", {{"id", ids.at(1)}});
    ASSERT_TRUE(deleteDiff.has_value()) << deleteDiff.error().message;
    EXPECT_EQ(deleteDiff->at("approval").at("diff").at("references").at(0).at("kind"),
              "deck");

    auto list = admin->call("approval.list", {{"state", "pending"}});
    ASSERT_TRUE(list.has_value());
    EXPECT_EQ(list->at("pending"), writes.size());

    for (const auto& id : ids) {
        auto rejected = admin->call("approval.reject", {{"id", id}});
        ASSERT_TRUE(rejected.has_value()) << rejected.error().message;
        EXPECT_EQ(rejected->at("approval").at("state"), "rejected");
    }
    auto after = admin->call("approval.list", {{"state", "pending"}});
    ASSERT_TRUE(after.has_value());
    EXPECT_EQ(after->at("pending"), 0);
    EXPECT_FALSE(fs::exists(fixture.service.project.root / "out" / "archive.jsonl"));
}

TEST(ServiceApproval, CliListApproveAndGet) {
    const char* cli = std::getenv("APPROVAL_CLI_BIN");
    if (cli == nullptr || *cli == '\0') GTEST_SKIP() << "APPROVAL_CLI_BIN is not set";

    ApprovalFixture fixture("cli");
    auto agent = connectClient(fixture.service, fixture.agent);
    ASSERT_NE(agent, nullptr);
    const auto data = queuedError(
        agent->call("card.create", {{"card", minimalCard("cli-card", "CLI Card")}}));
    const std::string id = data.at("approval_id").get<std::string>();

    const std::string base = shellQuote(cli) + " approval ";
    const std::string project = shellQuote(fixture.service.project.root.string());
    const std::string socket = shellQuote(fixture.service.options.socketPath.string());
    const std::string token = shellQuote(fixture.admin.secret);

    int status = 0;
    const std::string listOutput = runCli(
        base + "list " + project + " --state pending --token " + token + " --socket " +
            socket,
        status);
    ASSERT_EQ(status, 0) << listOutput;
    auto list = nlohmann::json::parse(listOutput);
    EXPECT_TRUE(list.at("valid").get<bool>());
    ASSERT_EQ(list.at("approvals").size(), 1u);
    EXPECT_EQ(list.at("approvals").at(0).at("id"), id);

    const std::string approveOutput =
        runCli(base + "approve " + project + " " + id + " --token " + token + " --socket " +
                   socket,
               status);
    ASSERT_EQ(status, 0) << approveOutput;
    auto approved = nlohmann::json::parse(approveOutput);
    EXPECT_TRUE(approved.at("valid").get<bool>());
    EXPECT_EQ(approved.at("approval").at("state"), "approved");
    EXPECT_TRUE(fs::exists(fixture.service.project.root / "cards" / "cli-card.json"));

    const std::string getOutput =
        runCli(base + "get " + project + " " + id + " --token " + token + " --socket " +
                   socket,
               status);
    ASSERT_EQ(status, 0) << getOutput;
    auto fetched = nlohmann::json::parse(getOutput);
    EXPECT_EQ(fetched.at("approval").at("state"), "approved");
}

TEST(ServiceApproval, CliServiceCallPreservesPayloadValid) {
    const char* cli = std::getenv("APPROVAL_CLI_BIN");
    if (cli == nullptr || *cli == '\0') GTEST_SKIP() << "APPROVAL_CLI_BIN is not set";

    TestService service("cli-call");
    writeFile(service.project.root / "decks" / "broken.json",
              R"({ "id": "broken", "cards": [ { "card": "missing", "quantity": 1 } ] })");
    auto admin = service.createToken("admin", service.allScopes(), ApprovalMode::Auto, "admin");
    ASSERT_TRUE(service.start().has_value());

    const std::string command = shellQuote(cli) + " service call " +
                                shellQuote(service.project.root.string()) +
                                " --method project.validate --token " +
                                shellQuote(admin.secret) + " --socket " +
                                shellQuote(service.options.socketPath.string());
    int status = 0;
    const std::string output = runCli(command, status);
    ASSERT_EQ(status, 0) << output;
    auto parsed = nlohmann::json::parse(output);
    EXPECT_TRUE(parsed.at("command_ok").get<bool>());
    EXPECT_EQ(parsed.at("method"), "project.validate");
    ASSERT_TRUE(parsed.contains("valid")) << output;
    EXPECT_FALSE(parsed.at("valid").get<bool>());
    ASSERT_TRUE(parsed.contains("errors")) << output;
    EXPECT_FALSE(parsed.at("errors").empty());
}

TEST(ServiceApproval, QueueRejectsWholeCardDuelValidationErrors) {
    ApprovalFixture fixture("whole-card-validation");
    auto agent = connectClient(fixture.service, fixture.agent, "agent-client");
    auto admin = connectClient(fixture.service, fixture.admin, "admin-client");
    ASSERT_NE(agent, nullptr);
    ASSERT_NE(admin, nullptr);

    // Mixed self_entity/enemy_entity immediate targets fail whole-card duel
    // validation at preview time instead of being queued for approval.
    auto mixedCreate = agent->call(
        "card.create",
        {{"card",
          {{"id", "mixed"}, {"name", "Mixed"}, {"cost", 1},
           {"effects",
            nlohmann::json::array(
                {{{"type", "damage"}, {"payload", {{"amount", 1}, {"target", "enemy_entity"}}}},
                 {{"type", "damage"}, {"payload", {{"amount", 1}, {"target", "self_entity"}}}}})}}}});
    ASSERT_FALSE(mixedCreate.has_value());
    EXPECT_EQ(mixedCreate.error().code, kRpcApiError);
    EXPECT_EQ(mixedCreate.error().serviceCode, "invalid-target");
    auto pending = admin->call("approval.list", {{"state", "pending"}});
    ASSERT_TRUE(pending.has_value()) << pending.error().message;
    EXPECT_EQ(pending->at("pending"), 0);

    // The same whole-card check applies to card.addEffect previews.
    auto lash = admin->call(
        "card.create",
        {{"card",
          {{"id", "lash"}, {"name", "Lash"}, {"cost", 1},
           {"effects", nlohmann::json::array(
                           {{{"type", "damage"},
                             {"payload", {{"amount", 2}, {"target", "enemy_entity"}}}}})}}}});
    ASSERT_TRUE(lash.has_value()) << lash.error().message;
    auto mixedAdd = agent->call(
        "card.addEffect",
        {{"cardId", "lash"},
         {"effect", {{"type", "exile"}, {"payload", {{"target", "self_entity"}}}}}});
    ASSERT_FALSE(mixedAdd.has_value());
    EXPECT_EQ(mixedAdd.error().code, kRpcApiError);
    EXPECT_EQ(mixedAdd.error().serviceCode, "invalid-target");
    auto mixedUpdate = agent->call(
        "card.update",
        {{"card",
          {{"id", "lash"}, {"name", "Lash"}, {"cost", 1},
           {"effects", nlohmann::json::array(
                           {{{"type", "damage"},
                             {"payload", {{"amount", 2}, {"target", "enemy_entity"}}}},
                            {{"type", "damage"},
                             {"payload", {{"amount", 1}, {"target", "self_entity"}}}}})}}}});
    ASSERT_FALSE(mixedUpdate.has_value());
    EXPECT_EQ(mixedUpdate.error().code, kRpcApiError);
    EXPECT_EQ(mixedUpdate.error().serviceCode, "invalid-target");
    auto after = admin->call("approval.list", {{"state", "pending"}});
    ASSERT_TRUE(after.has_value()) << after.error().message;
    EXPECT_EQ(after->at("pending"), 0);
}

}  // namespace

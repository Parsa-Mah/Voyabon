// voyabon-gui - headless AI Ops control-plane tests (P5.5).
#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "ai_ops.hpp"
#include "service_test_util.hpp"
#include "voyabon/api.hpp"

namespace {

namespace fs = std::filesystem;
using namespace voyabon;
using namespace voyabon::service;
using namespace voyabon::service::test;

static int testCounter = 0;

fs::path uniqueRoot(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-ai-ops-" + std::to_string(++testCounter) + "-" + tag);
}

void writeFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << content;
}

std::string transcriptFor(const std::string& task) {
    return "{\"format_version\":1,\"task\":\"" + task +
           "\",\"model\":\"fixture\",\"tokens\":10,\"turns\":1,"
           "\"calls\":[{\"tool\":\"check_project\",\"arguments\":{\"simulate\":false},"
           "\"result\":{\"ok\":true}}],\"check\":{\"ran\":true,\"ok\":true}}";
}

std::unique_ptr<service::Client> connectClient(const TestService& fixture, const Token& token,
                                               const std::string& name) {
    auto client = std::make_unique<service::Client>(fixture.clientOptions());
    auto connected = client->connect();
    EXPECT_TRUE(connected.has_value()) << connected.error().message;
    if (!connected.has_value()) return nullptr;
    auto hello = client->hello(token.secret, name, "1.0.0");
    EXPECT_TRUE(hello.has_value()) << hello.error().message;
    if (!hello.has_value()) return nullptr;
    return client;
}

bool connectConsole(gui::AiOpsConsole& console, const TestService& fixture, const Token& token) {
    console.initialize(fixture.project.root);
    console.socketPath = fixture.options.socketPath.string();
    console.tokenInput = token.secret;
    return console.connect();
}

std::string queueCard(service::Client& agent, const std::string& id, const std::string& name) {
    auto result = agent.call("card.create", {{"card", minimalCard(id, name)}});
    EXPECT_FALSE(result.has_value());
    if (result.has_value()) return {};
    EXPECT_EQ(result.error().serviceCode, "approval-required");
    return result.error().data.value("approval_id", "");
}

TEST(AiOps, ConnectReadsStatusScopesAndClearsToken) {
    TestService fixture("connect");
    const auto admin = fixture.createToken("admin", fixture.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(fixture.start().has_value());

    gui::AiOpsConsole console;
    ASSERT_TRUE(connectConsole(console, fixture, admin));
    EXPECT_TRUE(console.connected());
    EXPECT_TRUE(console.tokenInput.empty());
    EXPECT_EQ(console.session().tokenId, admin.id);
    EXPECT_TRUE(hasScope(console.session().scopes, Scope::Admin));
    EXPECT_EQ(console.status().serviceVersion, kServiceVersion);
    EXPECT_EQ(console.status().tokens, 1u);
    EXPECT_GE(console.status().activeClients, 1u);
    EXPECT_FALSE(console.status().endpoint.empty());
    EXPECT_TRUE(console.error().empty());

    // Reconnecting while already connected must use the newly entered token,
    // not the cleared field from the first handshake.
    console.tokenInput = admin.secret;
    EXPECT_TRUE(console.connect());
    EXPECT_TRUE(console.connected());
    EXPECT_TRUE(console.tokenInput.empty());

    console.disconnect();
    EXPECT_FALSE(console.connected());
    EXPECT_TRUE(console.session().scopes.empty());
}

TEST(AiOps, ApprovalsReviewApproveAndRejectThroughService) {
    TestService fixture("approvals");
    const auto agent = fixture.createToken("agent", {Scope::Read, Scope::Write, Scope::Simulate},
                                           ApprovalMode::Queue, "agent");
    const auto admin = fixture.createToken("admin", fixture.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(fixture.start().has_value());
    auto agentClient = connectClient(fixture, agent, "agent-client");
    ASSERT_NE(agentClient, nullptr);

    const std::string firstId = queueCard(*agentClient, "queued", "Queued");
    ASSERT_FALSE(firstId.empty());

    gui::AiOpsConsole console;
    ASSERT_TRUE(connectConsole(console, fixture, admin));
    console.approvalStateFilter = "pending";
    ASSERT_TRUE(console.refreshApprovals());
    ASSERT_EQ(console.approvals().size(), 1u);
    EXPECT_EQ(console.approvals().front().id, firstId);
    ASSERT_TRUE(console.approvalDetail().has_value());
    EXPECT_EQ(console.approvalDetail()->state, "pending");
    EXPECT_EQ(console.approvalDetail()->method, "card.create");
    EXPECT_EQ(console.approvalDetail()->diff.at("target"), "cards/queued.json");

    EXPECT_TRUE(console.approveSelected());
    ASSERT_TRUE(console.approvalDetail().has_value());
    EXPECT_EQ(console.approvalDetail()->state, "approved");

    api::Client api(fixture.project.root);
    auto created = api.getCard("queued");
    ASSERT_TRUE(created.has_value()) << created.error().firstMessage();
    EXPECT_EQ(created->card.name, "Queued");

    const std::string secondId = queueCard(*agentClient, "rejected", "Rejected");
    ASSERT_FALSE(secondId.empty());
    ASSERT_TRUE(console.refreshApprovals());
    console.selectApproval(secondId);
    ASSERT_TRUE(console.approvalDetail().has_value());
    EXPECT_TRUE(console.rejectSelected("not now"));
    ASSERT_TRUE(console.approvalDetail().has_value());
    EXPECT_EQ(console.approvalDetail()->state, "rejected");
    EXPECT_EQ(console.approvalDetail()->decision.at("reason"), "not now");
    auto missing = api.getCard("rejected");
    EXPECT_FALSE(missing.has_value());
}

TEST(AiOps, StalePreviewIsRefreshedAndRequiresReReview) {
    TestService fixture("stale");
    const auto agent = fixture.createToken("agent", {Scope::Read, Scope::Write, Scope::Simulate},
                                           ApprovalMode::Queue, "agent");
    const auto admin = fixture.createToken("admin", fixture.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(fixture.start().has_value());
    auto agentClient = connectClient(fixture, agent, "agent-client");
    auto adminClient = connectClient(fixture, admin, "admin-client");
    ASSERT_NE(agentClient, nullptr);
    ASSERT_NE(adminClient, nullptr);

    auto card = adminClient->call("card.get", {{"id", "spark"}});
    ASSERT_TRUE(card.has_value()) << card.error().message;
    nlohmann::json queuedCard = card->at("card");
    queuedCard["name"] = "Queued Spark";
    auto queued = agentClient->call("card.update", {{"card", queuedCard}});
    ASSERT_FALSE(queued.has_value());
    const std::string approvalId = queued.error().data.at("approval_id").get<std::string>();

    nlohmann::json externalCard = card->at("card");
    externalCard["name"] = "External Spark";
    auto external = adminClient->call(
        "card.update", {{"card", externalCard}, {"expectedEtag", card->at("etag")}});
    ASSERT_TRUE(external.has_value()) << external.error().message;

    gui::AiOpsConsole console;
    ASSERT_TRUE(connectConsole(console, fixture, admin));
    ASSERT_TRUE(console.refreshApprovals());
    console.selectApproval(approvalId);
    ASSERT_TRUE(console.approvalDetail().has_value());

    EXPECT_FALSE(console.approveSelected());
    EXPECT_TRUE(console.requiresReReview());
    EXPECT_FALSE(console.error().empty());
    ASSERT_TRUE(console.approvalDetail().has_value());
    EXPECT_EQ(console.approvalDetail()->state, "pending");
    EXPECT_EQ(console.approvalDetail()->diff.at("target"), "cards/spark.json");

    EXPECT_TRUE(console.approveSelected());
    EXPECT_FALSE(console.requiresReReview());
    ASSERT_TRUE(console.approvalDetail().has_value());
    EXPECT_EQ(console.approvalDetail()->state, "approved");

    auto current = adminClient->call("card.get", {{"id", "spark"}});
    ASSERT_TRUE(current.has_value()) << current.error().message;
    EXPECT_EQ(current->at("card").at("name"), "Queued Spark");
}

TEST(AiOps, NonAdminTokenSeesApprovalExplanation) {
    TestService fixture("non-admin");
    const auto reader = fixture.createToken("reader", {Scope::Read}, ApprovalMode::Auto, "artist");
    ASSERT_TRUE(fixture.start().has_value());

    gui::AiOpsConsole console;
    ASSERT_TRUE(connectConsole(console, fixture, reader));
    EXPECT_FALSE(console.refreshApprovals());
    EXPECT_TRUE(console.approvals().empty());
    EXPECT_TRUE(console.error().empty());
    EXPECT_NE(console.statusMessage().find("admin token"), std::string::npos);
}

TEST(AiOps, AuditTailIsBoundedAndSkipsMalformedLines) {
    const auto root = uniqueRoot("audit");
    const auto path = root / "audit.jsonl";
    writeFile(path,
              R"({"seq":1,"method":"service.hello","decision":"allowed","outcome":"ok"})"
              "\n"
              R"({"seq":2,"method":"card.list","decision":"allowed","outcome":"ok"})"
              "\n"
              "not-json\n"
              R"({"seq":3,"method":"card.create","decision":"denied","outcome":"error"})"
              "\n"
              R"({"seq":4,"method":"approval.approve","decision":"allowed","outcome":"ok"})"
              "\n");

    std::string error;
    const auto tail = gui::AiOpsConsole::readAudit(path, 2, &error);
    ASSERT_EQ(tail.size(), 2u);
    EXPECT_EQ(tail.front().seq, 3u);
    EXPECT_EQ(tail.back().seq, 4u);
    EXPECT_EQ(tail.back().method, "approval.approve");
    EXPECT_NE(error.find("skipped 1"), std::string::npos);

    const auto missing = gui::AiOpsConsole::readAudit(root / "missing.jsonl", 10, &error);
    EXPECT_TRUE(missing.empty());
    EXPECT_TRUE(error.empty());
    fs::remove_all(root);
}

TEST(AiOps, SkillsAreLoadedAndReferencesAreContained) {
    TempProject project("skills");
    writeFile(project.root / "skills" / "aiops-example" / "SKILL.md",
              "---\n"
              "name: aiops-example\n"
              "description: AI Ops test skill.\n"
              "license: MIT\n"
              "allowed-tools: check_project\n"
              "---\n"
              "# Instructions\n\n"
              "Read the reference.\n");
    writeFile(project.root / "skills" / "aiops-example" / "references" / "checklist.md",
              "# Checklist\n\n- Verify the gate.\n");

    gui::AiOpsConsole console;
    console.initialize(project.root);
    ASSERT_TRUE(console.skillsLoaded());
    const auto found = std::find_if(console.skills().begin(), console.skills().end(),
                                    [](const skills::Skill& skill) {
                                        return skill.name == "aiops-example";
                                    });
    ASSERT_NE(found, console.skills().end());
    console.selectSkill("aiops-example");
    ASSERT_NE(console.selectedSkill(), nullptr);
    EXPECT_EQ(console.selectedSkill()->description, "AI Ops test skill.");

    ASSERT_TRUE(console.loadReference("checklist.md"));
    EXPECT_NE(console.referenceText().find("Verify the gate"), std::string::npos);
    EXPECT_FALSE(console.loadReference("../escape.md"));
    EXPECT_FALSE(console.error().empty());
}

TEST(AiOps, EvalSuiteRunsAndHeldOutFailureFailsTheGate) {
    TempProject project("evals");
    const auto suitePath = project.root / "evals" / "aiops-suite.json";
    writeFile(suitePath,
              R"({
  "format_version": 1,
  "name": "aiops-suite",
  "version": "1",
  "transcripts": "transcripts",
  "tasks": [
    {
      "id": "visible-task",
      "prompt": "Run a check.",
      "allowed_tools": ["check_project"],
      "required_tools": ["check_project"],
      "max_turns": 2,
      "max_tokens": 100,
      "expect_check_pass": true
    },
    {
      "id": "held-out-task",
      "prompt": "Run a check with no simulation.",
      "held_out": true,
      "allowed_tools": ["check_project"],
      "required_tools": ["check_project"],
      "max_turns": 2,
      "max_tokens": 100,
      "expect_check_pass": true
    }
  ]
})");
    writeFile(project.root / "evals" / "transcripts" / "visible-task.json",
              transcriptFor("visible-task"));
    writeFile(project.root / "evals" / "transcripts" / "held-out-task.json",
              transcriptFor("held-out-task"));

    gui::AiOpsConsole console;
    console.initialize(project.root);
    console.refreshEvalSuites();
    const auto found = std::find_if(console.evalSuites().begin(), console.evalSuites().end(),
                                    [&](const gui::AiOpsEvalSuite& suite) {
                                        return suite.path == suitePath;
                                    });
    ASSERT_NE(found, console.evalSuites().end());
    EXPECT_EQ(found->tasks, 2u);
    EXPECT_EQ(found->heldOut, 1u);
    console.selectEvalSuite(suitePath.string());
    ASSERT_TRUE(console.runSelectedEval());
    ASSERT_TRUE(console.evalReport().has_value());
    EXPECT_EQ(console.evalReport()->total, 2u);
    EXPECT_EQ(console.evalReport()->passed, 2u);
    EXPECT_EQ(console.evalReport()->heldOutTotal, 1u);
    EXPECT_EQ(console.evalReport()->heldOutPassed, 1u);
    EXPECT_TRUE(console.evalGatePassed());

    fs::remove(project.root / "evals" / "transcripts" / "held-out-task.json");
    ASSERT_TRUE(console.runSelectedEval());
    ASSERT_TRUE(console.evalReport().has_value());
    EXPECT_EQ(console.evalReport()->heldOutPassed, 0u);
    EXPECT_FALSE(console.evalGatePassed());
}

}  // namespace

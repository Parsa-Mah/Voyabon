// voyabon-mcp - MCP server core tests.
//
// These tests exercise the in-process protocol-agnostic server (voyabon-mcp),
// not the stdio transport. They never touch projects/cardforge/; every test
// builds a self-contained synthetic project under a temp directory and removes
// it at the end of the test.
#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <filesystem>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "voyabon/api.hpp"
#include "voyabon/mcp.hpp"

namespace {

namespace fs = std::filesystem;
namespace mcp = voyabon::mcp;

// --- temp-project helpers ─────────────────────────────────────────────────────

static int testCounter = 0;

fs::path uniqueRootDir(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-mcp-test-" + std::to_string(++testCounter) + "-" + tag);
}

void writeFile(const fs::path& path, const std::string& content) {
    std::ofstream out(path);
    out << content;
}

void writeTinyPng(const fs::path& path) {
    static const unsigned char kPng[] = {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48,
        0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00,
        0x00, 0x1f, 0x15, 0xc4, 0x89, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x44, 0x41, 0x54, 0x78,
        0x9c, 0x63, 0x60, 0x60, 0x60, 0xf8, 0x0f, 0x00, 0x01, 0x04, 0x01, 0x00, 0x5f, 0xe5,
        0xc3, 0x4b, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
    };
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(kPng), sizeof(kPng));
}

// Builds a self-contained synthetic 2-player CardForge-style project.
// Optionally includes a duel.json (run_simulation requires one).
fs::path makeTempProject(bool withDuel, const std::string& tag) {
    auto root = uniqueRootDir(tag);
    fs::remove_all(root);  // a crashed earlier run may have left files behind
    fs::create_directories(root / "cards");
    fs::create_directories(root / "decks");

    writeFile(root / "project.json", R"({ "name": "McpTest", "version": "0.1.0" })");
    writeFile(root / "match_config.json", R"({ "players": 2, "max_ticks": 32 })");
    writeFile(root / "cards" / "fireball.json",
              R"({ "id": "fireball", "name": "Fireball", "cost": 4,
                   "effects": [ { "type": "damage", "payload": { "amount": 6 } } ] })");
    writeFile(root / "decks" / "deck-1.json",
              R"({ "id": "deck-1", "cards": [ { "card": "fireball", "quantity": 8 } ] })");
    writeFile(root / "decks" / "deck-2.json",
              R"({ "id": "deck-2", "cards": [ { "card": "fireball", "quantity": 8 } ] })");
    if (withDuel) {
        writeFile(root / "duel.json",
                  R"({ "hp": 20, "starting_hand": 4, "draw_per_turn": 1,
                       "deck_ids": ["deck-1", "deck-2"] })");
    }
    return root;
}

// --- server / message helpers ────────────────────────────────────────────────

struct TestEnv {
    fs::path root;
    fs::path auditLog;

    // Builds a server on a temp audit log (kept out of the repository).
    std::unique_ptr<mcp::McpServer>
    makeServer(bool allowWrite, const std::vector<std::string>& allowedTools = {},
               std::size_t maxMessageBytes = mcp::kDefaultMaxMessageBytes) const {
        mcp::McpConfig config;
        config.allowWrite = allowWrite;
        config.auditLogPath = auditLog.string();
        config.allowedTools = allowedTools;
        config.maxMessageBytes = maxMessageBytes;
        auto server = std::make_unique<mcp::McpServer>(config);
        mcp::registerDefaultTools(*server);
        return server;
    }

    // Builds a JSON-RPC request envelope. Empty params are dropped (a valid
    // request shape); notifications (no id) never get a response.
    static nlohmann::json request(const std::string& method, const nlohmann::json& params, int id) {
        nlohmann::json msg{
            {"jsonrpc", "2.0"},
            {"id", id},
            {"method", method},
        };
        if (!(params.is_object() && params.empty())) msg["params"] = params;
        return msg;
    }

    static nlohmann::json notification(const std::string& method) {
        return nlohmann::json{{"jsonrpc", "2.0"}, {"method", method}};
    }

    static void initialize(mcp::McpServer& server) {
        nlohmann::json params{{"protocolVersion", "2025-06-18"}};
        auto response = server.handleMessage(request("initialize", params, 1));
        EXPECT_TRUE(response.has_value());
    }

    static nlohmann::json toolsList(mcp::McpServer& server) {
        auto response = server.handleMessage(request("tools/list", nlohmann::json(), 2));
        EXPECT_TRUE(response.has_value());
        return *response;
    }

    static nlohmann::json callTool(mcp::McpServer& server, const std::string& name,
                                   const nlohmann::json& arguments, int id = 3) {
        nlohmann::json params{{"name", name}, {"arguments", arguments}};
        auto response = server.handleMessage(request("tools/call", params, id));
        EXPECT_TRUE(response.has_value());
        return *response;
    }

    // Audit log entries, parsed in seq order.
    std::vector<nlohmann::json> auditEntries() const {
        std::vector<nlohmann::json> entries;
        std::ifstream in(auditLog);
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            entries.push_back(nlohmann::json::parse(line));
        }
        return entries;
    }
};

bool responseIsError(const nlohmann::json& response) {
    return response.contains("error") ||
           (response.contains("result") && response["result"].value("isError", false));
}

std::string toolText(const nlohmann::json& response) {
    auto content = response["result"]["content"];
    return content[0]["text"].get<std::string>();
}

// Builds a modern 2026-07-28 request with the required per-request _meta.
nlohmann::json modernRequest(const std::string& method, nlohmann::json params, int id) {
    params["_meta"] = nlohmann::json{
        {"io.modelcontextprotocol/protocolVersion", "2026-07-28"},
        {"io.modelcontextprotocol/clientCapabilities", nlohmann::json::object()},
        {"io.modelcontextprotocol/clientInfo",
         nlohmann::json{{"name", "mcp-test"}, {"version", "1.0.0"}}},
    };
    return TestEnv::request(method, params, id);
}

// Mirrors tools.cpp kMaxJobs: a fixed cap independent of runner hardware.
std::uint32_t testMaxJobs() { return 64; }

nlohmann::json damageEffect(int amount) {
    return nlohmann::json{{"type", "damage"}, {"payload", {{"amount", amount}}}};
}

// A standard create_card argument bundle; `effects` appended separately.
nlohmann::json makeCreateCardArgs(const fs::path& root, const std::string& id,
                                  const std::string& name, int cost) {
    nlohmann::json arguments{
        {"projectPath", root.string()}, {"id", id}, {"name", name}, {"cost", cost}};
    return arguments;
}

// --- initialize / lifecycle ───────────────────────────────────────────────────

TEST(McpServer, InitializeHandshakeShape) {
    fs::path root = makeTempProject(false, "init");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);

    nlohmann::json params{
        {"protocolVersion", "2025-06-18"},
        {"capabilities", {{"roots", false}}},
        {"clientInfo", {{"name", "test-client"}, {"version", "0.1.0"}}},
    };
    auto response = server->handleMessage(TestEnv::request("initialize", params, 42));
    ASSERT_TRUE(response.has_value());
    EXPECT_EQ(response->at("id").get<int>(), 42);
    EXPECT_EQ(response->at("result").at("protocolVersion").get<std::string>(), "2025-06-18");
    EXPECT_EQ(response->at("result").at("capabilities").at("tools").at("listChanged").get<bool>(),
              false);
    EXPECT_EQ(response->at("result").at("serverInfo").at("name").get<std::string>(), "voyabon-mcp");
    EXPECT_EQ(response->at("result").at("serverInfo").at("version").get<std::string>(), "1.1.0");

    fs::remove_all(root);
}

TEST(McpServer, PingIsAllowedBeforeInitialize) {
    fs::path root = makeTempProject(false, "ping");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(false);

    auto response = server->handleMessage(TestEnv::request("ping", nlohmann::json(), 7));
    ASSERT_TRUE(response.has_value());
    EXPECT_TRUE(response->at("result").is_object());

    fs::remove_all(root);
}

TEST(McpServer, RequestBeforeInitializeIsRejected) {
    fs::path root = makeTempProject(false, "preinit");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(false);

    auto response = server->handleMessage(TestEnv::request("tools/list", nlohmann::json(), 5));
    ASSERT_TRUE(response.has_value());
    ASSERT_TRUE(response->contains("error"));
    EXPECT_EQ(response->at("error").at("code").get<int>(), -32600);

    fs::remove_all(root);
}

TEST(McpServer, UnknownMethodAfterInitializeIsRejected) {
    fs::path root = makeTempProject(false, "unknown-method");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(false);
    TestEnv::initialize(*server);

    auto response = server->handleMessage(TestEnv::request("bogus/method", nlohmann::json(), 9));
    ASSERT_TRUE(response.has_value());
    ASSERT_TRUE(response->contains("error"));
    EXPECT_EQ(response->at("error").at("code").get<int>(), -32601);

    fs::remove_all(root);
}

TEST(McpServer, NotificationsNeverGetResponses) {
    fs::path root = makeTempProject(false, "notifications");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(false);
    TestEnv::initialize(*server);

    auto response = server->handleMessage(TestEnv::notification("notifications/initialized"));
    EXPECT_FALSE(response.has_value());

    auto response2 = server->handleMessage(TestEnv::notification("bogus/not-a-notification"));
    EXPECT_FALSE(response2.has_value());

    fs::remove_all(root);
}

TEST(McpServer, MissingMethodIsRejected) {
    fs::path root = makeTempProject(false, "missing-method");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(false);

    auto response = server->handleMessage(nlohmann::json{{"jsonrpc", "2.0"}, {"id", 1}});
    ASSERT_TRUE(response.has_value());
    ASSERT_TRUE(response->contains("error"));
    EXPECT_EQ(response->at("error").at("code").get<int>(), -32600);

    fs::remove_all(root);
}

TEST(McpServer, InvalidJsonRpcFieldIsRejected) {
    fs::path root = makeTempProject(false, "invalid-jsonrpc");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(false);

    auto missing = server->handleMessage(
        nlohmann::json{{"id", 1}, {"method", "initialize"},
                       {"params", {{"protocolVersion", "2025-06-18"}}}});
    ASSERT_TRUE(missing.has_value());
    ASSERT_TRUE(missing->contains("error"));
    EXPECT_EQ(missing->at("error").at("code").get<int>(), -32600);
    EXPECT_EQ(missing->at("id").get<int>(), 1);
    EXPECT_NE(missing->at("error").at("message").get<std::string>().find("jsonrpc"),
              std::string::npos);

    auto wrong = server->handleMessage(
        nlohmann::json{{"jsonrpc", "1.0"}, {"id", 2}, {"method", "initialize"},
                       {"params", {{"protocolVersion", "2025-06-18"}}}});
    ASSERT_TRUE(wrong.has_value());
    ASSERT_TRUE(wrong->contains("error"));
    EXPECT_EQ(wrong->at("error").at("code").get<int>(), -32600);

    auto wrongType = server->handleMessage(
        nlohmann::json{{"jsonrpc", 2.0}, {"id", 3}, {"method", "initialize"}});
    ASSERT_TRUE(wrongType.has_value());
    EXPECT_EQ(wrongType->at("error").at("code").get<int>(), -32600);

    fs::remove_all(root);
}

// --- transport framing (EV-46) ------------------------------------------------

TEST(McpServer, HandleLineParsesAndDispatches) {
    fs::path root = makeTempProject(false, "handle-line");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);

    auto response =
        server->handleLine(R"({"jsonrpc":"2.0","id":7,"method":"initialize","params":{}})");
    ASSERT_TRUE(response.has_value());
    EXPECT_EQ(response->at("id").get<int>(), 7);
    EXPECT_TRUE(response->contains("result"));

    fs::remove_all(root);
}

TEST(McpServer, HandleLineRejectsMalformedJson) {
    fs::path root = makeTempProject(false, "handle-line-bad-json");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);

    auto response = server->handleLine("not-json");
    ASSERT_TRUE(response.has_value());
    ASSERT_TRUE(response->contains("error"));
    EXPECT_EQ(response->at("error").at("code").get<int>(), -32700);

    fs::remove_all(root);
}

TEST(McpServer, HandleLineRejectsOversizedMessage) {
    fs::path root = makeTempProject(false, "handle-line-oversized");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false, {}, /*maxMessageBytes=*/64);

    std::string oversized(65, 'x');
    auto response = server->handleLine(oversized);
    ASSERT_TRUE(response.has_value());
    ASSERT_TRUE(response->contains("error"));
    EXPECT_EQ(response->at("error").at("code").get<int>(), -32700);
    EXPECT_NE(response->at("error").at("message").get<std::string>().find("exceeds"),
              std::string::npos);

    fs::remove_all(root);
}

TEST(McpServer, HandleLineIgnoresBlankLines) {
    fs::path root = makeTempProject(false, "handle-line-blank");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);

    EXPECT_FALSE(server->handleLine("").has_value());
    EXPECT_FALSE(server->handleLine("  \t\r\n").has_value());

    fs::remove_all(root);
}

TEST(McpServer, HandleLineNotificationGetsNoResponse) {
    fs::path root = makeTempProject(false, "handle-line-notification");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);

    auto response = server->handleLine(R"({"jsonrpc":"2.0","method":"notifications/initialized"})");
    EXPECT_FALSE(response.has_value());

    fs::remove_all(root);
}

// --- tools/list ───────────────────────────────────────────────────────────────

TEST(McpServer, ToolsListHidesWriteToolsByDefault) {
    fs::path root = makeTempProject(false, "list-default");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    auto response = TestEnv::toolsList(*server);
    auto& tools = response["result"]["tools"];
    ASSERT_EQ(tools.size(), 10u);
    EXPECT_EQ(tools[0]["name"].get<std::string>(), "run_simulation");
    EXPECT_EQ(tools[1]["name"].get<std::string>(), "check_project");
    EXPECT_EQ(tools[2]["name"].get<std::string>(), "get_project_schema");
    EXPECT_EQ(tools[3]["name"].get<std::string>(), "list_assets");
    EXPECT_EQ(tools[4]["name"].get<std::string>(), "get_asset");
    EXPECT_EQ(tools[5]["name"].get<std::string>(), "list_templates");
    EXPECT_EQ(tools[6]["name"].get<std::string>(), "get_template");
    EXPECT_EQ(tools[7]["name"].get<std::string>(), "diagnose_replay");
    EXPECT_EQ(tools[8]["name"].get<std::string>(), "list_skills");
    EXPECT_EQ(tools[9]["name"].get<std::string>(), "get_skill");
    EXPECT_EQ(tools[0]["inputSchema"]["type"].get<std::string>(), "object");
    EXPECT_TRUE(tools[0].contains("description"));

    fs::remove_all(root);
}

TEST(McpServer, ToolsListShowsAllToolsWhenWriteAllowed) {
    fs::path root = makeTempProject(false, "list-write");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    auto response = TestEnv::toolsList(*server);
    auto& tools = response["result"]["tools"];
    ASSERT_EQ(tools.size(), 19u);
    EXPECT_EQ(tools[0]["name"].get<std::string>(), "create_card");
    EXPECT_EQ(tools[1]["name"].get<std::string>(), "add_effect");
    EXPECT_EQ(tools[2]["name"].get<std::string>(), "run_simulation");
    EXPECT_EQ(tools[3]["name"].get<std::string>(), "compile_project");
    EXPECT_EQ(tools[4]["name"].get<std::string>(), "check_project");
    EXPECT_EQ(tools[5]["name"].get<std::string>(), "get_project_schema");
    EXPECT_EQ(tools[6]["name"].get<std::string>(), "list_assets");
    EXPECT_EQ(tools[7]["name"].get<std::string>(), "get_asset");
    EXPECT_EQ(tools[8]["name"].get<std::string>(), "import_asset");
    EXPECT_EQ(tools[9]["name"].get<std::string>(), "update_asset");
    EXPECT_EQ(tools[10]["name"].get<std::string>(), "delete_asset");
    EXPECT_EQ(tools[11]["name"].get<std::string>(), "list_templates");
    EXPECT_EQ(tools[12]["name"].get<std::string>(), "get_template");
    EXPECT_EQ(tools[13]["name"].get<std::string>(), "create_template");
    EXPECT_EQ(tools[14]["name"].get<std::string>(), "update_template");
    EXPECT_EQ(tools[15]["name"].get<std::string>(), "delete_template");

    fs::remove_all(root);
}

TEST(McpServer, ToolsListRespectsAllowlist) {
    fs::path root = makeTempProject(false, "list-allowlist");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true, {"run_simulation"});
    TestEnv::initialize(*server);

    auto response = TestEnv::toolsList(*server);
    auto& tools = response["result"]["tools"];
    ASSERT_EQ(tools.size(), 1u);
    EXPECT_EQ(tools[0]["name"].get<std::string>(), "run_simulation");

    fs::remove_all(root);
}

// --- dispatch security harness ───────────────────────────────────────────────

TEST(McpServer, UnknownToolRejectedAndLogged) {
    fs::path root = makeTempProject(false, "unknown-tool");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    auto arguments = nlohmann::json{{"projectPath", root.string()}};
    auto response = TestEnv::callTool(*server, "nonexistent_tool", arguments);
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("unknown tool"), std::string::npos);

    auto entries = env.auditEntries();
    ASSERT_EQ(entries.size(), 1u);
    EXPECT_EQ(entries[0]["tool"].get<std::string>(), "nonexistent_tool");
    EXPECT_EQ(entries[0]["decision"].get<std::string>(), "denied");
    EXPECT_EQ(entries[0]["result_ok"].get<bool>(), false);
    EXPECT_NE(entries[0]["reason"].get<std::string>().find("unknown tool"), std::string::npos);

    fs::remove_all(root);
}

TEST(McpServer, WriteToolWithoutPermissionRejectedAndLogged) {
    fs::path root = makeTempProject(false, "write-no-perm");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    auto arguments = makeCreateCardArgs(root, "test-card", "Test Card", 2);
    auto response = TestEnv::callTool(*server, "create_card", arguments);
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("write permission denied"), std::string::npos);

    auto entries = env.auditEntries();
    ASSERT_EQ(entries.size(), 1u);
    EXPECT_EQ(entries[0]["tool"].get<std::string>(), "create_card");
    EXPECT_EQ(entries[0]["permission"].get<std::string>(), "write");
    EXPECT_EQ(entries[0]["decision"].get<std::string>(), "denied");
    EXPECT_EQ(entries[0]["result_ok"].get<bool>(), false);

    fs::remove_all(root);
}

TEST(McpServer, ToolNotOnAllowlistRejectedAndLogged) {
    fs::path root = makeTempProject(false, "not-on-allowlist");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true, {"run_simulation"});
    TestEnv::initialize(*server);

    auto arguments = makeCreateCardArgs(root, "test-card", "Test Card", 2);
    auto response = TestEnv::callTool(*server, "create_card", arguments);
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("allowlist"), std::string::npos);

    auto entries = env.auditEntries();
    ASSERT_EQ(entries.size(), 1u);
    EXPECT_EQ(entries[0]["decision"].get<std::string>(), "denied");

    fs::remove_all(root);
}

// --- create_card ──────────────────────────────────────────────────────────────

TEST(McpServer, CreateCardHappyPathAndDuplicateRefusal) {
    fs::path root = makeTempProject(true, "create-card");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    auto arguments = makeCreateCardArgs(root, "test-card", "Test Card", 2);
    nlohmann::json effect{{"type", "damage"}, {"payload", {{"amount", 6}}}};
    arguments["effects"] = nlohmann::json::array({effect});
    auto response = TestEnv::callTool(*server, "create_card", arguments);
    EXPECT_FALSE(responseIsError(response));
    auto result = nlohmann::json::parse(toolText(response));
    EXPECT_EQ(result["valid"].get<bool>(), true);
    EXPECT_EQ(result["tool"].get<std::string>(), "create_card");
    EXPECT_EQ(result["card"]["id"].get<std::string>(), "test-card");
    EXPECT_EQ(result["card"]["name"].get<std::string>(), "Test Card");
    EXPECT_EQ(result["card"]["cost"].get<int>(), 2);
    EXPECT_EQ(result["card"]["effects"].size(), 1u);
    EXPECT_EQ(result["cardFile"].get<std::string>(), (root / "cards" / "test-card.json").string());
    EXPECT_TRUE(fs::exists(root / "cards" / "test-card.json"));

    // Duplicate id refused, audit log records the failure.
    auto dup = TestEnv::callTool(*server, "create_card",
                                 makeCreateCardArgs(root, "test-card", "Test Card", 2), 4);
    ASSERT_TRUE(responseIsError(dup));
    EXPECT_NE(toolText(dup).find("already exists"), std::string::npos);

    auto entries = env.auditEntries();
    ASSERT_EQ(entries.size(), 2u);
    EXPECT_EQ(entries[0]["tool"].get<std::string>(), "create_card");
    EXPECT_EQ(entries[0]["result_ok"].get<bool>(), true);
    EXPECT_EQ(entries[1]["tool"].get<std::string>(), "create_card");
    EXPECT_EQ(entries[1]["decision"].get<std::string>(), "allowed");
    EXPECT_EQ(entries[1]["result_ok"].get<bool>(), false);

    fs::remove_all(root);
}

TEST(McpServer, CreateCardRejectsUnsafeId) {
    fs::path root = makeTempProject(false, "unsafe-id");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    auto response = TestEnv::callTool(*server, "create_card",
                                      makeCreateCardArgs(root, "../escape", "Escape Card", 2));
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("safe filename"), std::string::npos);

    fs::remove_all(root);
}

TEST(McpServer, CreateCardRequiresExistingProject) {
    auto auditLog = fs::temp_directory_path() / "voyabon-mcp-test-nonexistent-audit.jsonl";
    TestEnv env{fs::temp_directory_path() / "voyabon-mcp-test-nonexistent-project", auditLog};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    auto arguments = nlohmann::json{{"projectPath", "/nonexistent/path/to/project"},
                                    {"id", "test-card"},
                                    {"name", "Test Card"},
                                    {"cost", 2}};
    auto response = TestEnv::callTool(*server, "create_card", arguments);
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("does not exist"), std::string::npos);

    fs::remove(auditLog);
}

TEST(McpServer, CreateCardSucceedsWithoutDuelConfig) {
    fs::path root = makeTempProject(false, "no-duel");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    auto response = TestEnv::callTool(*server, "create_card",
                                      makeCreateCardArgs(root, "test-card", "Test Card", 2));
    EXPECT_FALSE(responseIsError(response));
    auto result = nlohmann::json::parse(toolText(response));
    EXPECT_EQ(result["valid"].get<bool>(), true);

    fs::remove_all(root);
}

TEST(McpServer, CreateCardAcceptsInstantTimingAndRejectsBadTiming) {
    fs::path root = makeTempProject(true, "create-card-timing");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    auto arguments = makeCreateCardArgs(root, "quick-spark", "Quick Spark", 0);
    arguments["timing"] = "instant";
    arguments["effects"] =
        nlohmann::json::array({nlohmann::json{{"type", "damage"}, {"payload", {{"amount", 1}}}}});
    auto response = TestEnv::callTool(*server, "create_card", arguments);
    EXPECT_FALSE(responseIsError(response)) << toolText(response);
    auto result = nlohmann::json::parse(toolText(response));
    EXPECT_EQ(result["card"]["timing"].get<std::string>(), "instant");

    auto bad = makeCreateCardArgs(root, "slow-spark", "Slow Spark", 0);
    bad["timing"] = "flash";
    auto badResponse = TestEnv::callTool(*server, "create_card", bad);
    ASSERT_TRUE(responseIsError(badResponse));
    EXPECT_NE(toolText(badResponse).find("timing"), std::string::npos);

    auto badType = makeCreateCardArgs(root, "typed-spark", "Typed Spark", 0);
    badType["timing"] = 7;
    auto badTypeResponse = TestEnv::callTool(*server, "create_card", badType);
    ASSERT_TRUE(responseIsError(badTypeResponse));
    EXPECT_NE(toolText(badTypeResponse).find("'timing'"), std::string::npos);

    fs::remove_all(root);
}

TEST(McpServer, CreateCardValidatesTimingWithoutDuelConfig) {
    fs::path root = makeTempProject(false, "create-card-timing-no-duel");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    auto bad = makeCreateCardArgs(root, "flash-card", "Flash Card", 0);
    bad["timing"] = "flash";
    auto response = TestEnv::callTool(*server, "create_card", bad);
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("'timing'"), std::string::npos);
    EXPECT_FALSE(fs::exists(root / "cards" / "flash-card.json"));

    auto badEffect = makeCreateCardArgs(root, "bad-effect", "Bad Effect", 0);
    badEffect["effects"] = nlohmann::json::array(
        {nlohmann::json{{"type", "trigger"},
                        {"payload", {{"when", "bogus"},
                                     {"effects", nlohmann::json::array()}}}}});
    auto effectResponse = TestEnv::callTool(*server, "create_card", badEffect);
    ASSERT_TRUE(responseIsError(effectResponse));
    EXPECT_FALSE(fs::exists(root / "cards" / "bad-effect.json"));

    fs::remove_all(root);
}

TEST(McpServer, AddEffectValidatesShapesWithoutDuelConfig) {
    fs::path root = makeTempProject(false, "add-effect-no-duel");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    nlohmann::json bad{
        {"projectPath", root.string()},
        {"cardId", "spark"},
        {"effect",
         nlohmann::json{{"type", "continuous"}, {"payload", {{"stat", "mana"}, {"amount", 1}}}}}};
    auto response = TestEnv::callTool(*server, "add_effect", bad);
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("continuous"), std::string::npos);

    fs::remove_all(root);
}

// --- add_effect ───────────────────────────────────────────────────────────────

TEST(McpServer, AddEffectHappyPathAndUnknownCardRefusal) {
    fs::path root = makeTempProject(true, "add-effect");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    nlohmann::json effect{{"type", "damage"}, {"payload", {{"amount", 3}}}};
    nlohmann::json arguments{
        {"projectPath", root.string()}, {"cardId", "fireball"}, {"effect", effect}};
    auto response = TestEnv::callTool(*server, "add_effect", arguments);
    EXPECT_FALSE(responseIsError(response));
    auto result = nlohmann::json::parse(toolText(response));
    EXPECT_EQ(result["valid"].get<bool>(), true);
    EXPECT_EQ(result["tool"].get<std::string>(), "add_effect");
    EXPECT_EQ(result["cardId"].get<std::string>(), "fireball");
    // Existing effect kept + new one appended.
    ASSERT_EQ(result["card"]["effects"].size(), 2u);
    EXPECT_EQ(result["card"]["effects"][1]["payload"]["amount"].get<int>(), 3);

    // Card file on disk reflects both effects.
    std::ifstream in(root / "cards" / "fireball.json");
    std::stringstream buffer;
    buffer << in.rdbuf();
    auto fileContent = nlohmann::json::parse(buffer.str());
    ASSERT_EQ(fileContent["effects"].size(), 2u);
    in.close();  // Windows cannot remove the tree while the read handle is open.

    nlohmann::json dupEffect{{"type", "damage"}, {"payload", {{"amount", 3}}}};
    nlohmann::json dupArgs{
        {"projectPath", root.string()}, {"cardId", "ghost-card"}, {"effect", dupEffect}};
    auto dup = TestEnv::callTool(*server, "add_effect", dupArgs, 4);
    ASSERT_TRUE(responseIsError(dup));
    EXPECT_NE(toolText(dup).find("not found"), std::string::npos);

    fs::remove_all(root);
}

TEST(McpServer, AddEffectRejectsUnsupportedEffectType) {
    fs::path root = makeTempProject(true, "add-effect-unsupported");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    nlohmann::json effect{{"type", "teleport"}, {"payload", {{"x", 10}, {"y", 10}}}};
    nlohmann::json arguments{
        {"projectPath", root.string()}, {"cardId", "fireball"}, {"effect", effect}};
    auto response = TestEnv::callTool(*server, "add_effect", arguments);
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("unsupported effect"), std::string::npos);

    fs::remove_all(root);
}

TEST(McpServer, AddEffectAcceptsHealAndDrawEffects) {
    fs::path root = makeTempProject(true, "add-effect-heal");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    nlohmann::json effect{{"type", "heal"}, {"payload", {{"amount", 4}, {"target", "self"}}}};
    nlohmann::json arguments{
        {"projectPath", root.string()}, {"cardId", "fireball"}, {"effect", effect}};
    auto response = TestEnv::callTool(*server, "add_effect", arguments);
    EXPECT_FALSE(responseIsError(response)) << toolText(response);
    auto result = nlohmann::json::parse(toolText(response));
    EXPECT_TRUE(result["valid"].get<bool>());
    ASSERT_EQ(result["card"]["effects"].size(), 2u);
    EXPECT_EQ(result["card"]["effects"][1]["type"].get<std::string>(), "heal");

    fs::remove_all(root);
}

TEST(McpServer, AddEffectAcceptsTriggerAndContinuousEffects) {
    fs::path root = makeTempProject(true, "add-effect-interaction");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    nlohmann::json trigger{
        {"type", "trigger"},
        {"payload",
         {{"when", "turn_start"},
          {"effects",
           nlohmann::json::array(
               {nlohmann::json{{"type", "draw"}, {"payload", {{"amount", 1}}}}})}}}};
    nlohmann::json arguments{
        {"projectPath", root.string()}, {"cardId", "fireball"}, {"effect", trigger}};
    auto response = TestEnv::callTool(*server, "add_effect", arguments);
    EXPECT_FALSE(responseIsError(response)) << toolText(response);
    auto result = nlohmann::json::parse(toolText(response));
    EXPECT_TRUE(result["valid"].get<bool>());
    ASSERT_EQ(result["card"]["effects"].size(), 2u);
    EXPECT_EQ(result["card"]["effects"][1]["type"].get<std::string>(), "trigger");

    nlohmann::json continuous{
        {"type", "continuous"},
        {"payload", {{"stat", "damage"}, {"amount", 1}, {"target", "enemy"}}}};
    arguments["effect"] = continuous;
    auto second = TestEnv::callTool(*server, "add_effect", arguments);
    EXPECT_FALSE(responseIsError(second)) << toolText(second);
    auto secondResult = nlohmann::json::parse(toolText(second));
    ASSERT_EQ(secondResult["card"]["effects"].size(), 3u);
    EXPECT_EQ(secondResult["card"]["effects"][2]["type"].get<std::string>(), "continuous");

    fs::remove_all(root);
}

// --- run_simulation ───────────────────────────────────────────────────────────

TEST(McpServer, RunSimulationHappyPathAndDeterminism) {
    fs::path root = makeTempProject(true, "run-sim");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);  // read-only: no write gate
    TestEnv::initialize(*server);

    nlohmann::json arguments{{"projectPath", root.string()}, {"matches", 4}, {"jobs", 1}};
    auto response = TestEnv::callTool(*server, "run_simulation", arguments);
    EXPECT_FALSE(responseIsError(response));
    auto result = nlohmann::json::parse(toolText(response));
    EXPECT_EQ(result["valid"].get<bool>(), true);
    EXPECT_EQ(result["tool"].get<std::string>(), "run_simulation");
    EXPECT_EQ(result["matches"].get<int>(), 4);

    // Same call again -> byte-identical result text.
    auto response2 = TestEnv::callTool(*server, "run_simulation", arguments, 4);
    EXPECT_EQ(toolText(response), toolText(response2));

    auto entries = env.auditEntries();
    // run_simulation is read-only: two calls, both allowed.
    ASSERT_EQ(entries.size(), 2u);
    EXPECT_EQ(entries[0]["permission"].get<std::string>(), "read");
    EXPECT_EQ(entries[0]["result_ok"].get<bool>(), true);

    fs::remove_all(root);
}

TEST(McpServer, RunSimulationRequiresDuelConfig) {
    fs::path root = makeTempProject(false, "no-duel-sim");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    nlohmann::json arguments{{"projectPath", root.string()}, {"matches", 2}};
    auto response = TestEnv::callTool(*server, "run_simulation", arguments);
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("duel.json"), std::string::npos);

    fs::remove_all(root);
}

TEST(McpServer, RunSimulationValidatesMatches) {
    fs::path root = makeTempProject(true, "matches-validation");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    nlohmann::json arguments{{"projectPath", root.string()}, {"matches", 0}};
    auto response = TestEnv::callTool(*server, "run_simulation", arguments);
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("matches"), std::string::npos);

    fs::remove_all(root);
}

// --- compile_project / check_project / get_project_schema (Phase 3) ----------

TEST(McpServer, CompileProjectWritesDsl) {
    fs::path root = makeTempProject(true, "compile-project");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    writeFile(root / "cards" / "spark.dsl",
              "card spark\nname Spark\ncost 1\neffect damage 2 to enemy\n");

    nlohmann::json arguments{{"projectPath", root.string()}};
    auto response = TestEnv::callTool(*server, "compile_project", arguments);
    EXPECT_FALSE(responseIsError(response)) << toolText(response);
    auto result = nlohmann::json::parse(toolText(response));
    EXPECT_EQ(result["valid"].get<bool>(), true);
    EXPECT_EQ(result["tool"].get<std::string>(), "compile_project");
    ASSERT_EQ(result["files"].size(), 1u);
    EXPECT_TRUE(fs::exists(root / "cards" / "spark.json"));

    fs::remove_all(root);
}

TEST(McpServer, CompileProjectRequiresWritePermission) {
    fs::path root = makeTempProject(true, "compile-no-perm");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    nlohmann::json arguments{{"projectPath", root.string()}};
    auto response = TestEnv::callTool(*server, "compile_project", arguments);
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("write permission denied"), std::string::npos);

    fs::remove_all(root);
}

TEST(McpServer, CheckProjectReadOnlyHappyPath) {
    fs::path root = makeTempProject(true, "check-project");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    nlohmann::json arguments{{"projectPath", root.string()}, {"simulate", true}};
    auto response = TestEnv::callTool(*server, "check_project", arguments);
    EXPECT_FALSE(responseIsError(response)) << toolText(response);
    auto result = nlohmann::json::parse(toolText(response));
    EXPECT_EQ(result["tool"].get<std::string>(), "check_project");
    EXPECT_EQ(result["ok"].get<bool>(), true);
    EXPECT_EQ(result["valid"].get<bool>(), true);
    EXPECT_EQ(result["stages"]["compile"]["detail"]["skipped"].get<bool>(), true);
    EXPECT_EQ(result["stages"]["simulate"]["ok"].get<bool>(), true);

    fs::remove_all(root);
}

TEST(McpServer, CheckProjectCanSkipSimulationWithoutDuelConfig) {
    fs::path root = makeTempProject(false, "check-no-duel");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    nlohmann::json arguments{{"projectPath", root.string()}, {"simulate", false}};
    auto response = TestEnv::callTool(*server, "check_project", arguments);
    EXPECT_FALSE(responseIsError(response)) << toolText(response);
    auto result = nlohmann::json::parse(toolText(response));
    EXPECT_EQ(result["ok"].get<bool>(), true);
    EXPECT_EQ(result["stages"]["simulate"]["detail"]["skipped"].get<bool>(), true);

    fs::remove_all(root);
}

TEST(McpServer, GetProjectSchemaReturnsBundle) {
    fs::path root = makeTempProject(false, "get-schema");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    auto response =
        TestEnv::callTool(*server, "get_project_schema", nlohmann::json{{"kind", "all"}});
    EXPECT_FALSE(responseIsError(response)) << toolText(response);
    auto result = nlohmann::json::parse(toolText(response));
    EXPECT_EQ(result["valid"].get<bool>(), true);
    EXPECT_EQ(result["kind"].get<std::string>(), "all");
    EXPECT_TRUE(result["schema"]["$defs"].contains("project"));
    EXPECT_TRUE(result["schema"]["$defs"].contains("asset"));
    EXPECT_TRUE(result["schema"]["$defs"].contains("card_template"));
    EXPECT_TRUE(result["schema"]["$defs"].contains("duel"));
    EXPECT_TRUE(result["schema"]["$defs"].contains("duel_effect"));
    EXPECT_TRUE(result["schema"]["$defs"].contains("campaign"));

    auto assetResponse =
        TestEnv::callTool(*server, "get_project_schema", nlohmann::json{{"kind", "asset"}});
    EXPECT_FALSE(responseIsError(assetResponse)) << toolText(assetResponse);
    auto assetResult = nlohmann::json::parse(toolText(assetResponse));
    EXPECT_EQ(assetResult["schema"]["$id"].get<std::string>(),
              "https://voyabon.dev/schema/asset-meta.json");

    auto templateResponse =
        TestEnv::callTool(*server, "get_project_schema", nlohmann::json{{"kind", "template"}});
    EXPECT_FALSE(responseIsError(templateResponse)) << toolText(templateResponse);
    auto templateResult = nlohmann::json::parse(toolText(templateResponse));
    EXPECT_EQ(templateResult["schema"]["$id"].get<std::string>(),
              "https://voyabon.dev/schema/card-template.json");

    fs::remove_all(root);
}

TEST(McpServer, GetProjectSchemaSingleKind) {
    fs::path root = makeTempProject(false, "get-schema-duel");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    auto response =
        TestEnv::callTool(*server, "get_project_schema", nlohmann::json{{"kind", "duel"}});
    EXPECT_FALSE(responseIsError(response)) << toolText(response);
    auto result = nlohmann::json::parse(toolText(response));
    EXPECT_EQ(result["schema"]["$id"].get<std::string>(), "https://voyabon.dev/schema/duel.json");

    auto campaignResponse =
        TestEnv::callTool(*server, "get_project_schema", nlohmann::json{{"kind", "campaign"}});
    EXPECT_FALSE(responseIsError(campaignResponse)) << toolText(campaignResponse);
    auto campaignResult = nlohmann::json::parse(toolText(campaignResponse));
    EXPECT_EQ(campaignResult["schema"]["$id"].get<std::string>(),
              "https://voyabon.dev/schema/campaign.json");

    fs::remove_all(root);
}

TEST(McpServer, GetProjectSchemaRejectsUnknownKind) {
    fs::path root = makeTempProject(false, "get-schema-bad");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    auto response =
        TestEnv::callTool(*server, "get_project_schema", nlohmann::json{{"kind", "bogus"}});
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("kind"), std::string::npos);

    fs::remove_all(root);
}

// --- asset and template tools ------------------------------------------------

TEST(McpServer, SkillsToolsListAndGet) {
    fs::path root = makeTempProject(false, "skills-tool");
    const fs::path skillsRoot = uniqueRootDir("skills-tool-root");
    fs::create_directories(skillsRoot / "test-skill" / "references");
    writeFile(skillsRoot / "test-skill" / "SKILL.md",
              "---\n"
              "name: test-skill\n"
              "description: A test skill for the MCP surface.\n"
              "allowed-tools: check_project get_skill\n"
              "---\n"
              "# Test skill\n\nRead the checklist.\n");
    writeFile(skillsRoot / "test-skill" / "references" / "checklist.md",
              "# Checklist\n\n- one\n");

    TestEnv env{root, root / "mcp-audit.jsonl"};
    mcp::McpConfig config;
    config.auditLogPath = env.auditLog.string();
    mcp::McpServer server(config);
    mcp::registerDefaultTools(server, skillsRoot);
    TestEnv::initialize(server);

    const auto tools = TestEnv::toolsList(server);
    std::vector<std::string> names;
    for (const auto& tool : tools["result"]["tools"]) {
        names.push_back(tool["name"].get<std::string>());
    }
    EXPECT_NE(std::find(names.begin(), names.end(), "list_skills"), names.end());
    EXPECT_NE(std::find(names.begin(), names.end(), "get_skill"), names.end());

    auto list = TestEnv::callTool(server, "list_skills",
                                  {{"projectPath", root.string()}});
    EXPECT_FALSE(responseIsError(list));
    auto listResult = nlohmann::json::parse(toolText(list));
    EXPECT_TRUE(listResult["valid"].get<bool>());
    ASSERT_EQ(listResult["total"].get<std::size_t>(), 1u);
    EXPECT_EQ(listResult["skills"][0]["name"].get<std::string>(), "test-skill");
    EXPECT_EQ(listResult["skills"][0]["source"].get<std::string>(), "explicit");
    EXPECT_EQ(listResult["skills"][0]["references"][0]["name"].get<std::string>(),
              "checklist.md");

    auto get = TestEnv::callTool(
        server, "get_skill",
        {{"projectPath", root.string()}, {"name", "test-skill"}});
    EXPECT_FALSE(responseIsError(get));
    auto getResult = nlohmann::json::parse(toolText(get));
    EXPECT_TRUE(getResult["valid"].get<bool>());
    EXPECT_NE(getResult["skill"]["body"].get<std::string>().find("Read the checklist"),
              std::string::npos);

    auto missing = TestEnv::callTool(
        server, "get_skill",
        {{"projectPath", root.string()}, {"name", "missing-skill"}});
    ASSERT_TRUE(responseIsError(missing));
    EXPECT_NE(toolText(missing).find("skill not found"), std::string::npos);

    fs::remove_all(root);
    fs::remove_all(skillsRoot);
}

TEST(McpServer, AssetToolsImportInspectUpdateAndDelete) {
    fs::path root = makeTempProject(true, "asset-tools");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    const fs::path source = root / "incoming" / "card-art.png";
    fs::create_directories(source.parent_path());
    writeTinyPng(source);

    nlohmann::json importArgs{
        {"projectPath", root.string()}, {"sourcePath", source.string()}, {"id", "card-art"},
        {"tags", {"hero", "fire"}},     {"license", "CC0-1.0"},          {"source", "unit-test"},
    };
    auto imported = TestEnv::callTool(*server, "import_asset", importArgs);
    ASSERT_FALSE(responseIsError(imported)) << toolText(imported);
    auto importedJson = nlohmann::json::parse(toolText(imported));
    EXPECT_EQ(importedJson["asset"]["asset"]["id"].get<std::string>(), "card-art");
    EXPECT_EQ(importedJson["asset"]["asset"]["kind"].get<std::string>(), "image");
    EXPECT_EQ(importedJson["asset"]["asset"]["image"]["width"].get<int>(), 1);
    const std::string etag = importedJson["asset"]["etag"].get<std::string>();
    EXPECT_TRUE(fs::exists(root / "assets" / "images" / "card-art.png"));

    auto listed = TestEnv::callTool(
        *server, "list_assets",
        nlohmann::json{{"projectPath", root.string()}, {"kind", "image"}, {"tag", "hero"}});
    ASSERT_FALSE(responseIsError(listed)) << toolText(listed);
    auto listedJson = nlohmann::json::parse(toolText(listed));
    EXPECT_EQ(listedJson["total"].get<int>(), 1);
    ASSERT_EQ(listedJson["assets"].size(), 1u);
    EXPECT_EQ(listedJson["assets"][0]["asset"]["license"].get<std::string>(), "CC0-1.0");

    auto fetched = TestEnv::callTool(
        *server, "get_asset", nlohmann::json{{"projectPath", root.string()}, {"id", "card-art"}});
    ASSERT_FALSE(responseIsError(fetched)) << toolText(fetched);
    auto fetchedJson = nlohmann::json::parse(toolText(fetched));
    EXPECT_TRUE(fetchedJson["references"].empty());

    nlohmann::json updateArgs{
        {"projectPath", root.string()}, {"id", "card-art"}, {"tags", {"hero"}},
        {"license", "CC-BY-4.0"},       {"etag", etag},
    };
    auto updated = TestEnv::callTool(*server, "update_asset", updateArgs);
    ASSERT_FALSE(responseIsError(updated)) << toolText(updated);
    auto updatedJson = nlohmann::json::parse(toolText(updated));
    EXPECT_EQ(updatedJson["asset"]["asset"]["license"].get<std::string>(), "CC-BY-4.0");
    EXPECT_EQ(updatedJson["asset"]["asset"]["tags"].size(), 1u);

    auto stale = TestEnv::callTool(*server, "update_asset", updateArgs);
    ASSERT_TRUE(responseIsError(stale));
    EXPECT_NE(toolText(stale).find("etag"), std::string::npos);

    auto deleted =
        TestEnv::callTool(*server, "delete_asset",
                          nlohmann::json{{"projectPath", root.string()}, {"id", "card-art"}});
    ASSERT_FALSE(responseIsError(deleted)) << toolText(deleted);
    EXPECT_FALSE(fs::exists(root / "assets" / "images" / "card-art.png"));

    fs::remove_all(root);
}

TEST(McpServer, TemplateToolsCreateInspectUpdateAndDelete) {
    fs::path root = makeTempProject(true, "template-tools");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    nlohmann::json cardTemplate{
        {"id", "standard"},
        {"name", "Standard"},
        {"canvas", {{"width", 400}, {"height", 560}}},
        {"background", "#101820"},
        {"layers",
         nlohmann::json::array({{{"id", "title"},
                                 {"kind", "title"},
                                 {"rect", {{"x", 16}, {"y", 24}, {"width", 368}, {"height", 48}}},
                                 {"font_size", 28},
                                 {"color", "#ffffff"}}})},
    };
    auto created = TestEnv::callTool(
        *server, "create_template",
        nlohmann::json{{"projectPath", root.string()}, {"template", cardTemplate}});
    ASSERT_FALSE(responseIsError(created)) << toolText(created);
    auto createdJson = nlohmann::json::parse(toolText(created));
    EXPECT_EQ(createdJson["template"]["template"]["id"].get<std::string>(), "standard");
    const std::string etag = createdJson["template"]["etag"].get<std::string>();

    auto listed = TestEnv::callTool(*server, "list_templates",
                                    nlohmann::json{{"projectPath", root.string()}});
    ASSERT_FALSE(responseIsError(listed)) << toolText(listed);
    auto listedJson = nlohmann::json::parse(toolText(listed));
    EXPECT_EQ(listedJson["total"].get<int>(), 1);

    auto fetched =
        TestEnv::callTool(*server, "get_template",
                          nlohmann::json{{"projectPath", root.string()}, {"id", "standard"}});
    ASSERT_FALSE(responseIsError(fetched)) << toolText(fetched);
    auto fetchedJson = nlohmann::json::parse(toolText(fetched));
    EXPECT_TRUE(fetchedJson["references"].empty());

    cardTemplate["name"] = "Standard Prime";
    nlohmann::json updateArgs{
        {"projectPath", root.string()}, {"template", cardTemplate}, {"etag", etag}};
    auto updated = TestEnv::callTool(*server, "update_template", updateArgs);
    ASSERT_FALSE(responseIsError(updated)) << toolText(updated);
    auto updatedJson = nlohmann::json::parse(toolText(updated));
    EXPECT_EQ(updatedJson["template"]["template"]["name"].get<std::string>(), "Standard Prime");
    EXPECT_NE(updatedJson["template"]["etag"].get<std::string>(), etag);

    auto stale = TestEnv::callTool(*server, "update_template", updateArgs);
    ASSERT_TRUE(responseIsError(stale));
    EXPECT_NE(toolText(stale).find("etag"), std::string::npos);

    auto deleted =
        TestEnv::callTool(*server, "delete_template",
                          nlohmann::json{{"projectPath", root.string()}, {"id", "standard"}});
    ASSERT_FALSE(responseIsError(deleted)) << toolText(deleted);
    EXPECT_FALSE(fs::exists(root / "templates" / "standard.json"));

    fs::remove_all(root);
}

TEST(McpServer, AssetAndTemplateListsRejectInvalidPaging) {
    fs::path root = makeTempProject(false, "asset-paging");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    for (const char* tool : {"list_assets", "list_templates"}) {
        auto response = TestEnv::callTool(
            *server, tool, nlohmann::json{{"projectPath", root.string()}, {"limit", 0}});
        ASSERT_TRUE(responseIsError(response));
        EXPECT_NE(toolText(response).find("limit"), std::string::npos);
    }

    fs::remove_all(root);
}

// --- resource limits (D-04) ---------------------------------------------------

TEST(McpServer, RunSimulationRejectsOverLimitMatches) {
    fs::path root = makeTempProject(true, "matches-limit");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    nlohmann::json arguments{{"projectPath", root.string()}, {"matches", 1'000'001}, {"jobs", 1}};
    auto response = TestEnv::callTool(*server, "run_simulation", arguments);
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("matches"), std::string::npos);

    fs::remove_all(root);
}

TEST(McpServer, RunSimulationRejectsOverLimitJobs) {
    fs::path root = makeTempProject(true, "jobs-limit");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    nlohmann::json arguments{
        {"projectPath", root.string()}, {"matches", 1}, {"jobs", testMaxJobs() + 1}};
    auto response = TestEnv::callTool(*server, "run_simulation", arguments);
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("jobs"), std::string::npos);

    fs::remove_all(root);
}

TEST(McpServer, RunSimulationAcceptsBoundaryJobs) {
    fs::path root = makeTempProject(true, "jobs-boundary");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    nlohmann::json arguments{
        {"projectPath", root.string()}, {"matches", 1}, {"jobs", testMaxJobs()}};
    auto response = TestEnv::callTool(*server, "run_simulation", arguments);
    EXPECT_FALSE(responseIsError(response));
    auto result = nlohmann::json::parse(toolText(response));
    EXPECT_EQ(result["valid"].get<bool>(), true);

    fs::remove_all(root);
}

TEST(McpServer, CreateCardRejectsOverLimitCost) {
    fs::path root = makeTempProject(true, "cost-limit");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    auto response = TestEnv::callTool(
        *server, "create_card", makeCreateCardArgs(root, "costly-card", "Costly Card", 1'000'001));
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("cost"), std::string::npos);

    fs::remove_all(root);
}

TEST(McpServer, CreateCardRejectsTooManyEffects) {
    fs::path root = makeTempProject(true, "effects-limit");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    auto arguments = makeCreateCardArgs(root, "effect-heavy", "Effect Heavy", 1);
    nlohmann::json effects = nlohmann::json::array();
    for (int i = 0; i < 65; ++i)
        effects.push_back(damageEffect(1));
    arguments["effects"] = effects;

    auto response = TestEnv::callTool(*server, "create_card", arguments);
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("at most"), std::string::npos);
    EXPECT_FALSE(fs::exists(root / "cards" / "effect-heavy.json"));

    fs::remove_all(root);
}

TEST(McpServer, CreateCardAcceptsMaxEffects) {
    fs::path root = makeTempProject(true, "effects-boundary");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    auto arguments = makeCreateCardArgs(root, "effect-heavy", "Effect Heavy", 1);
    nlohmann::json effects = nlohmann::json::array();
    for (int i = 0; i < 64; ++i)
        effects.push_back(damageEffect(1));
    arguments["effects"] = effects;

    auto response = TestEnv::callTool(*server, "create_card", arguments);
    EXPECT_FALSE(responseIsError(response));
    auto result = nlohmann::json::parse(toolText(response));
    EXPECT_EQ(result["card"]["effects"].size(), 64u);

    fs::remove_all(root);
}

TEST(McpServer, AddEffectRejectsWhenAtLimit) {
    fs::path root = makeTempProject(true, "add-effect-limit");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    auto createArgs = makeCreateCardArgs(root, "effect-heavy", "Effect Heavy", 1);
    nlohmann::json effects = nlohmann::json::array();
    for (int i = 0; i < 64; ++i)
        effects.push_back(damageEffect(1));
    createArgs["effects"] = effects;
    auto created = TestEnv::callTool(*server, "create_card", createArgs);
    ASSERT_FALSE(responseIsError(created));

    nlohmann::json addArgs{
        {"projectPath", root.string()}, {"cardId", "effect-heavy"}, {"effect", damageEffect(1)}};
    auto response = TestEnv::callTool(*server, "add_effect", addArgs, 4);
    ASSERT_TRUE(responseIsError(response));
    EXPECT_NE(toolText(response).find("maximum"), std::string::npos);

    fs::remove_all(root);
}

TEST(McpServer, DiagnoseReplayVerifiesAndCompares) {
    fs::path root = makeTempProject(true, "diagnose-replay");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    TestEnv::initialize(*server);

    const fs::path logA = root / "a.jsonl";
    const fs::path logB = root / "b.jsonl";
    voyabon::api::Client client(root.string());
    auto archivedA = client.archive(logA);
    ASSERT_TRUE(archivedA.has_value()) << archivedA.error().firstMessage();
    auto archivedB = client.archive(logB);
    ASSERT_TRUE(archivedB.has_value()) << archivedB.error().firstMessage();

    nlohmann::json verifyArgs{{"projectPath", root.string()}, {"logPath", logA.string()}};
    auto verify = TestEnv::callTool(*server, "diagnose_replay", verifyArgs);
    ASSERT_FALSE(responseIsError(verify)) << toolText(verify);
    auto verifyJson = nlohmann::json::parse(toolText(verify));
    EXPECT_TRUE(verifyJson["valid"].get<bool>());
    EXPECT_EQ(verifyJson["mode"].get<std::string>(), "verify");
    EXPECT_TRUE(verifyJson["checksum_verified"].get<bool>());

    nlohmann::json diffArgs{{"projectPath", root.string()},
                            {"logPath", logA.string()},
                            {"otherLogPath", logB.string()}};
    auto diff = TestEnv::callTool(*server, "diagnose_replay", diffArgs, 4);
    ASSERT_FALSE(responseIsError(diff)) << toolText(diff);
    auto diffJson = nlohmann::json::parse(toolText(diff));
    EXPECT_TRUE(diffJson["valid"].get<bool>());
    EXPECT_EQ(diffJson["mode"].get<std::string>(), "compare");
    EXPECT_EQ(diffJson["reason"].get<std::string>(), "none");

    auto entries = env.auditEntries();
    ASSERT_EQ(entries.size(), 2u);
    EXPECT_EQ(entries[0]["tool"].get<std::string>(), "diagnose_replay");
    EXPECT_EQ(entries[0]["permission"].get<std::string>(), "read");
    EXPECT_TRUE(entries[0]["result_ok"].get<bool>());

    fs::remove_all(root);
}

// --- Modern 2026-07-28 core ---------------------------------------------------

TEST(McpModern, DiscoverWorksBeforeInitialize) {
    fs::path root = makeTempProject(false, "modern-discover");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);

    auto response = server->handleMessage(modernRequest("server/discover", {}, 1));
    ASSERT_TRUE(response.has_value());
    ASSERT_FALSE(response->contains("error")) << response->dump();
    const auto& result = response->at("result");
    EXPECT_EQ(result["resultType"].get<std::string>(), "complete");
    EXPECT_EQ(result["supportedVersions"].at(0).get<std::string>(), "2026-07-28");
    EXPECT_TRUE(result["capabilities"].contains("tools"));
    EXPECT_EQ(result["cacheScope"].get<std::string>(), "public");
    EXPECT_TRUE(result.contains("ttlMs"));
    EXPECT_EQ(result["_meta"]["io.modelcontextprotocol/serverInfo"]["name"].get<std::string>(),
              "voyabon-mcp");
    EXPECT_FALSE(server->initialized());

    fs::remove_all(root);
}

TEST(McpModern, RequiresMetaCapabilitiesAndSupportedVersion) {
    fs::path root = makeTempProject(false, "modern-meta");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);

    // No _meta at all.
    auto noMeta = server->handleMessage(TestEnv::request("server/discover", {}, 1));
    ASSERT_TRUE(noMeta.has_value());
    EXPECT_EQ(noMeta->at("error")["code"].get<int>(), -32602);

    // Missing protocol version.
    nlohmann::json meta{};
    meta["_meta"] = nlohmann::json{
        {"io.modelcontextprotocol/clientCapabilities", nlohmann::json::object()}};
    auto missingVersion = server->handleMessage(TestEnv::request("server/discover", meta, 2));
    ASSERT_TRUE(missingVersion.has_value());
    EXPECT_EQ(missingVersion->at("error")["code"].get<int>(), -32602);

    // Missing client capabilities.
    nlohmann::json meta2{};
    meta2["_meta"] = nlohmann::json{
        {"io.modelcontextprotocol/protocolVersion", "2026-07-28"}};
    auto missingCaps = server->handleMessage(TestEnv::request("server/discover", meta2, 3));
    ASSERT_TRUE(missingCaps.has_value());
    EXPECT_EQ(missingCaps->at("error")["code"].get<int>(), -32602);

    // Unsupported version.
    nlohmann::json meta3{};
    meta3["_meta"] = nlohmann::json{
        {"io.modelcontextprotocol/protocolVersion", "1900-01-01"},
        {"io.modelcontextprotocol/clientCapabilities", nlohmann::json::object()}};
    auto unsupported = server->handleMessage(TestEnv::request("server/discover", meta3, 4));
    ASSERT_TRUE(unsupported.has_value());
    EXPECT_EQ(unsupported->at("error")["code"].get<int>(), -32022);
    EXPECT_EQ(unsupported->at("error")["data"]["requested"].get<std::string>(), "1900-01-01");
    EXPECT_EQ(unsupported->at("error")["data"]["supported"].at(0).get<std::string>(),
              "2026-07-28");

    fs::remove_all(root);
}

TEST(McpModern, ToolsListIsDeterministicAndStructured) {
    fs::path root = makeTempProject(false, "modern-tools-list");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);

    auto response = server->handleMessage(modernRequest("tools/list", {}, 1));
    ASSERT_TRUE(response.has_value());
    ASSERT_FALSE(response->contains("error")) << response->dump();
    const auto& result = response->at("result");
    EXPECT_EQ(result["resultType"].get<std::string>(), "complete");
    EXPECT_EQ(result["cacheScope"].get<std::string>(), "private");
    const auto& tools = result["tools"];
    ASSERT_EQ(tools.size(), 10u);
    for (std::size_t i = 1; i < tools.size(); ++i) {
        EXPECT_LT(tools[i - 1]["name"].get<std::string>(),
                  tools[i]["name"].get<std::string>());
    }
    EXPECT_EQ(tools[0]["name"].get<std::string>(), "check_project");
    EXPECT_TRUE(tools[0]["inputSchema"].is_object());

    fs::remove_all(root);
}

TEST(McpModern, ToolsCallReturnsStructuredContentAndUnknownToolIsInvalidParams) {
    fs::path root = makeTempProject(false, "modern-tools-call");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);

    nlohmann::json callParams{{"name", "get_project_schema"},
                              {"arguments", nlohmann::json::object()}};
    auto response = server->handleMessage(modernRequest("tools/call", callParams, 1));
    ASSERT_TRUE(response.has_value());
    ASSERT_FALSE(response->contains("error")) << response->dump();
    const auto& result = response->at("result");
    EXPECT_EQ(result["resultType"].get<std::string>(), "complete");
    EXPECT_FALSE(result["isError"].get<bool>());
    EXPECT_TRUE(result["structuredContent"].is_object());
    EXPECT_TRUE(result["structuredContent"]["schema"].contains("$defs"));
    ASSERT_TRUE(result["content"].is_array());
    EXPECT_EQ(result["content"].at(0)["type"].get<std::string>(), "text");

    nlohmann::json unknownParams{{"name", "no_such_tool"},
                                 {"arguments", nlohmann::json::object()}};
    auto unknown = server->handleMessage(modernRequest("tools/call", unknownParams, 2));
    ASSERT_TRUE(unknown.has_value());
    ASSERT_TRUE(unknown->contains("error"));
    EXPECT_EQ(unknown->at("error")["code"].get<int>(), -32602);

    fs::remove_all(root);
}

TEST(McpModern, ToolFilterHidesAndDeniesByPolicy) {
    fs::path root = makeTempProject(false, "modern-tool-filter");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    mcp::McpConfig config;
    config.auditLogPath = env.auditLog.string();
    config.modernToolFilter = [](const mcp::ToolMetadata& metadata) {
        return metadata.name == "diagnose_replay";
    };
    mcp::McpServer server(config);
    mcp::registerDefaultTools(server);

    auto list = server.handleMessage(modernRequest("tools/list", {}, 1));
    ASSERT_TRUE(list.has_value());
    ASSERT_EQ(list->at("result")["tools"].size(), 1u);
    EXPECT_EQ(list->at("result")["tools"].at(0)["name"].get<std::string>(), "diagnose_replay");

    nlohmann::json callParams{{"name", "get_project_schema"},
                              {"arguments", nlohmann::json::object()}};
    auto denied = server.handleMessage(modernRequest("tools/call", callParams, 2));
    ASSERT_TRUE(denied.has_value());
    ASSERT_TRUE(denied->contains("error"));
    EXPECT_EQ(denied->at("error")["code"].get<int>(), -33002);

    fs::remove_all(root);
}

TEST(McpModern, ResourcesAndPromptsDispatch) {
    fs::path root = makeTempProject(false, "modern-resources");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);

    server->addResource(
        {.uri = "voyabon://test/static",
         .name = "static",
         .title = "Static",
         .description = "A static test resource",
         .mimeType = "text/plain"},
        [](const std::string& uri) {
            return std::vector<mcp::ResourceContent>{{.uri = uri,
                                                      .mimeType = "text/plain",
                                                      .text = "hello"}};
        });
    server->addResourceTemplate(
        {.uriTemplate = "voyabon://test/{id}",
         .name = "test",
         .description = "A parameterized test resource"},
        [](const std::string& uri) {
            return std::vector<mcp::ResourceContent>{
                {.uri = uri, .mimeType = "text/plain", .text = "template:" + uri}};
        });
    server->addPrompt(
        {.name = "test-prompt",
         .title = "Test Prompt",
         .description = "A test prompt",
         .arguments = {{.name = "topic", .description = "Topic", .required = true}}},
        [](const nlohmann::json& arguments) {
            const std::string topic = arguments.value("topic", "");
            return nlohmann::json{
                {"description", "Test prompt"},
                {"messages",
                 nlohmann::json::array(
                     {{{"role", "user"},
                       {"content", {{"type", "text"}, {"text", "Explain " + topic}}}}})}};
        });

    auto list = server->handleMessage(modernRequest("resources/list", {}, 1));
    ASSERT_TRUE(list.has_value());
    ASSERT_FALSE(list->contains("error")) << list->dump();
    ASSERT_EQ(list->at("result")["resources"].size(), 1u);
    EXPECT_EQ(list->at("result")["resources"].at(0)["uri"].get<std::string>(),
              "voyabon://test/static");

    auto templates =
        server->handleMessage(modernRequest("resources/templates/list", {}, 2));
    ASSERT_TRUE(templates.has_value());
    ASSERT_EQ(templates->at("result")["resourceTemplates"].size(), 1u);

    auto readStatic = server->handleMessage(
        modernRequest("resources/read", {{"uri", "voyabon://test/static"}}, 3));
    ASSERT_TRUE(readStatic.has_value());
    ASSERT_FALSE(readStatic->contains("error")) << readStatic->dump();
    EXPECT_EQ(readStatic->at("result")["contents"].at(0)["text"].get<std::string>(),
              "hello");

    auto readTemplate = server->handleMessage(
        modernRequest("resources/read", {{"uri", "voyabon://test/abc"}}, 4));
    ASSERT_TRUE(readTemplate.has_value());
    ASSERT_FALSE(readTemplate->contains("error")) << readTemplate->dump();
    EXPECT_EQ(readTemplate->at("result")["contents"].at(0)["text"].get<std::string>(),
              "template:voyabon://test/abc");

    auto missing = server->handleMessage(
        modernRequest("resources/read", {{"uri", "voyabon://test/missing/nope"}}, 5));
    ASSERT_TRUE(missing.has_value());
    ASSERT_TRUE(missing->contains("error"));
    EXPECT_EQ(missing->at("error")["code"].get<int>(), -32602);

    auto prompts = server->handleMessage(modernRequest("prompts/list", {}, 6));
    ASSERT_TRUE(prompts.has_value());
    ASSERT_EQ(prompts->at("result")["prompts"].size(), 1u);
    EXPECT_EQ(prompts->at("result")["prompts"].at(0)["name"].get<std::string>(),
              "test-prompt");

    auto getPrompt = server->handleMessage(
        modernRequest("prompts/get", {{"name", "test-prompt"}, {"arguments", {{"topic", "MCP"}}}},
                      7));
    ASSERT_TRUE(getPrompt.has_value());
    ASSERT_FALSE(getPrompt->contains("error")) << getPrompt->dump();
    EXPECT_EQ(getPrompt->at("result")["messages"].at(0)["content"]["text"].get<std::string>(),
              "Explain MCP");

    auto missingArg = server->handleMessage(
        modernRequest("prompts/get", {{"name", "test-prompt"}}, 8));
    ASSERT_TRUE(missingArg.has_value());
    ASSERT_TRUE(missingArg->contains("error"));
    EXPECT_EQ(missingArg->at("error")["code"].get<int>(), -32602);

    auto unknownArg = server->handleMessage(
        modernRequest("prompts/get",
                      {{"name", "test-prompt"}, {"arguments", {{"topic", "MCP"}, {"x", "y"}}}},
                      9));
    ASSERT_TRUE(unknownArg.has_value());
    ASSERT_TRUE(unknownArg->contains("error"));
    EXPECT_EQ(unknownArg->at("error")["code"].get<int>(), -32602);

    fs::remove_all(root);
}

TEST(McpModern, ResourcePaginationUsesDeterministicCursor) {
    fs::path root = makeTempProject(false, "modern-resource-pages");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);
    for (int i = 0; i < 101; ++i) {
        const std::string id = "r" + std::to_string(1000 + i);
        server->addResource(
            {.uri = "voyabon://page/" + id, .name = id, .mimeType = "text/plain"},
            [](const std::string& uri) {
                return std::vector<mcp::ResourceContent>{
                    {.uri = uri, .mimeType = "text/plain", .text = uri}};
            });
    }

    auto first = server->handleMessage(modernRequest("resources/list", {}, 1));
    ASSERT_TRUE(first.has_value());
    ASSERT_FALSE(first->contains("error")) << first->dump();
    EXPECT_EQ(first->at("result")["resources"].size(), 100u);
    ASSERT_TRUE(first->at("result").contains("nextCursor"));
    const std::string cursor = first->at("result")["nextCursor"].get<std::string>();

    auto second = server->handleMessage(
        modernRequest("resources/list", {{"cursor", cursor}}, 2));
    ASSERT_TRUE(second.has_value());
    ASSERT_FALSE(second->contains("error")) << second->dump();
    EXPECT_EQ(second->at("result")["resources"].size(), 1u);
    EXPECT_FALSE(second->at("result").contains("nextCursor"));

    auto bad = server->handleMessage(
        modernRequest("resources/list", {{"cursor", "bogus"}}, 3));
    ASSERT_TRUE(bad.has_value());
    ASSERT_TRUE(bad->contains("error"));
    EXPECT_EQ(bad->at("error")["code"].get<int>(), -32602);

    fs::remove_all(root);
}

TEST(McpModern, LegacyInitializeStillAdvertisesOnlyTools) {
    fs::path root = makeTempProject(false, "modern-legacy-compat");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/false);

    nlohmann::json params{{"protocolVersion", "2025-06-18"}};
    auto response = server->handleMessage(TestEnv::request("initialize", params, 1));
    ASSERT_TRUE(response.has_value());
    const auto& capabilities = response->at("result")["capabilities"];
    EXPECT_TRUE(capabilities.contains("tools"));
    EXPECT_FALSE(capabilities.contains("resources"));
    EXPECT_FALSE(capabilities.contains("prompts"));
    EXPECT_FALSE(response->at("result").contains("resultType"));

    fs::remove_all(root);
}

TEST(McpServer, CreateCardKindHealthAndZoneEffects) {
    fs::path root = makeTempProject(true, "create-card-entity");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    auto entity = makeCreateCardArgs(root, "sentinel", "Sentinel", 2);
    entity["kind"] = "entity";
    entity["health"] = 3;
    entity["effects"] = nlohmann::json::array();
    auto response = TestEnv::callTool(*server, "create_card", entity);
    ASSERT_FALSE(responseIsError(response)) << toolText(response);
    const auto result = nlohmann::json::parse(toolText(response));
    EXPECT_EQ(result["card"]["kind"].get<std::string>(), "entity");
    EXPECT_EQ(result["card"]["health"].get<int>(), 3);

    auto missingHealth = makeCreateCardArgs(root, "no-health", "No Health", 1);
    missingHealth["kind"] = "entity";
    missingHealth["effects"] = nlohmann::json::array();
    auto missingResponse = TestEnv::callTool(*server, "create_card", missingHealth);
    ASSERT_TRUE(responseIsError(missingResponse));
    EXPECT_FALSE(fs::exists(root / "cards" / "no-health.json"));

    auto badKind = makeCreateCardArgs(root, "bad-kind", "Bad Kind", 1);
    badKind["kind"] = "dragon";
    auto badKindResponse = TestEnv::callTool(*server, "create_card", badKind);
    ASSERT_TRUE(responseIsError(badKindResponse));
    EXPECT_NE(toolText(badKindResponse).find("kind"), std::string::npos);

    auto targetCard = makeCreateCardArgs(root, "flame-lash", "Flame Lash", 1);
    targetCard["kind"] = "spell";
    targetCard["effects"] = nlohmann::json::array(
        {nlohmann::json{{"type", "damage"},
                        {"payload", {{"amount", 2}, {"target", "enemy_entity"}}}}});
    auto targetResponse = TestEnv::callTool(*server, "create_card", targetCard);
    ASSERT_FALSE(responseIsError(targetResponse)) << toolText(targetResponse);
    const auto targetResult = nlohmann::json::parse(toolText(targetResponse));
    EXPECT_EQ(targetResult["card"]["effects"][0]["payload"]["target"].get<std::string>(),
              "enemy_entity");

    auto addDiscard = nlohmann::json{
        {"projectPath", root.string()},
        {"cardId", "flame-lash"},
        {"effect",
         nlohmann::json{{"type", "discard"},
                        {"payload", {{"amount", 1}, {"target", "enemy"}}}}}};
    auto discardResponse = TestEnv::callTool(*server, "add_effect", addDiscard);
    ASSERT_FALSE(responseIsError(discardResponse)) << toolText(discardResponse);

    auto mixedTargets = nlohmann::json{
        {"projectPath", root.string()},
        {"cardId", "flame-lash"},
        {"effect",
         nlohmann::json{{"type", "exile"},
                        {"payload", {{"target", "self_entity"}}}}}};
    auto mixedResponse = TestEnv::callTool(*server, "add_effect", mixedTargets);
    ASSERT_TRUE(responseIsError(mixedResponse));

    fs::remove_all(root);
}



TEST(McpServer, CreateCardAndAddEffectAcceptExpressivenessFields) {
    fs::path root = makeTempProject(true, "create-card-expressive");
    TestEnv env{root, root / "mcp-audit.jsonl"};
    auto server = env.makeServer(/*allowWrite=*/true);
    TestEnv::initialize(*server);

    auto arguments = makeCreateCardArgs(root, "iron-guard", "Iron Guard", 3);
    arguments["kind"] = "entity";
    arguments["health"] = 4;
    arguments["alternative_cost"] = nlohmann::json{{"type", "life"}, {"amount", 2}};
    arguments["effects"] = nlohmann::json::array(
        {nlohmann::json{{"type", "keyword"},
                        {"payload", {{"name", "ward"}, {"amount", 1}}}},
         nlohmann::json{{"type", "condition"},
                        {"payload", {{"check", "enemy_hp_at_most"},
                                     {"value", 8},
                                     {"effects", nlohmann::json::array(
                                                     {nlohmann::json{{"type", "damage"},
                                                                     {"payload", {{"amount", 2},
                                                                                  {"target", "enemy"}}}}})}}}}});
    auto response = TestEnv::callTool(*server, "create_card", arguments);
    EXPECT_FALSE(responseIsError(response)) << toolText(response);
    auto result = nlohmann::json::parse(toolText(response));
    EXPECT_EQ(result["card"]["alternative_cost"]["type"].get<std::string>(), "life");
    EXPECT_EQ(result["card"]["alternative_cost"]["amount"].get<int>(), 2);
    ASSERT_EQ(result["card"]["effects"].size(), 2u);
    EXPECT_EQ(result["card"]["effects"][0]["type"].get<std::string>(), "keyword");
    EXPECT_EQ(result["card"]["effects"][1]["type"].get<std::string>(), "condition");
    EXPECT_TRUE(fs::exists(root / "cards" / "iron-guard.json"));

    // add_effect accepts condition and keyword records.
    nlohmann::json addKeyword{
        {"projectPath", root.string()},
        {"cardId", "iron-guard"},
        {"effect", nlohmann::json{{"type", "keyword"}, {"payload", {{"name", "hexproof"}}}}}};
    auto keywordResponse = TestEnv::callTool(*server, "add_effect", addKeyword);
    EXPECT_FALSE(responseIsError(keywordResponse)) << toolText(keywordResponse);
    nlohmann::json addCondition{
        {"projectPath", root.string()},
        {"cardId", "fireball"},
        {"effect",
         nlohmann::json{{"type", "condition"},
                        {"payload", {{"check", "self_controls_entity"},
                                     {"effects", nlohmann::json::array(
                                                     {nlohmann::json{{"type", "draw"},
                                                                     {"payload", {{"amount", 1}}}}})}}}}}};
    auto conditionResponse = TestEnv::callTool(*server, "add_effect", addCondition);
    EXPECT_FALSE(responseIsError(conditionResponse)) << toolText(conditionResponse);

    // Invalid alternative cost and kind-mismatched keywords are rejected.
    auto badCost = makeCreateCardArgs(root, "bad-cost", "Bad Cost", 1);
    badCost["alternative_cost"] = nlohmann::json{{"type", "mana"}, {"amount", 1}};
    auto badCostResponse = TestEnv::callTool(*server, "create_card", badCost);
    ASSERT_TRUE(responseIsError(badCostResponse));
    EXPECT_FALSE(fs::exists(root / "cards" / "bad-cost.json"));

    auto badKeyword = makeCreateCardArgs(root, "bad-ward", "Bad Ward", 1);
    badKeyword["effects"] = nlohmann::json::array(
        {nlohmann::json{{"type", "keyword"}, {"payload", {{"name", "ward"}, {"amount", 1}}}}});
    auto badKeywordResponse = TestEnv::callTool(*server, "create_card", badKeyword);
    ASSERT_TRUE(responseIsError(badKeywordResponse));
    EXPECT_FALSE(fs::exists(root / "cards" / "bad-ward.json"));

    auto badAlternativeType = makeCreateCardArgs(root, "bad-alt-type", "Bad Alt Type", 1);
    badAlternativeType["alternative_cost"] = "life";
    auto badAltResponse = TestEnv::callTool(*server, "create_card", badAlternativeType);
    ASSERT_TRUE(responseIsError(badAltResponse));

    fs::remove_all(root);
}

}  // namespace

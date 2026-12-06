// voyabon-mcp - MCP server core tests.
//
// These tests exercise the in-process protocol-agnostic server (voyabon-mcp),
// not the stdio transport. They never touch projects/cardforge/; every test
// builds a self-contained synthetic project under a temp directory and removes
// it at the end of the test.
#include <gtest/gtest.h>

#include <fstream>
#include <filesystem>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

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

// Mirrors tools.cpp maxJobs(): four times the hardware concurrency.
std::uint32_t testMaxJobs() {
    unsigned hardware = std::thread::hardware_concurrency();
    if (hardware == 0) hardware = 1;
    return hardware * 4u;
}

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
    EXPECT_EQ(response->at("result").at("serverInfo").at("version").get<std::string>(), "1.0.0");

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
    ASSERT_EQ(tools.size(), 7u);
    EXPECT_EQ(tools[0]["name"].get<std::string>(), "run_simulation");
    EXPECT_EQ(tools[1]["name"].get<std::string>(), "check_project");
    EXPECT_EQ(tools[2]["name"].get<std::string>(), "get_project_schema");
    EXPECT_EQ(tools[3]["name"].get<std::string>(), "list_assets");
    EXPECT_EQ(tools[4]["name"].get<std::string>(), "get_asset");
    EXPECT_EQ(tools[5]["name"].get<std::string>(), "list_templates");
    EXPECT_EQ(tools[6]["name"].get<std::string>(), "get_template");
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
    ASSERT_EQ(tools.size(), 16u);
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

}  // namespace

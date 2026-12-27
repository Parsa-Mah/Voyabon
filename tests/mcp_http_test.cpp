// voyabon-service - modern MCP 2026-07-28 over loopback Streamable HTTP (P5.3).
//
// These tests speak raw HTTP to the service's opt-in MCP endpoint. They cover
// transport validation, Bearer->scope mapping, service-backed tools, the
// approval queue, resources/prompts, and the audit boundary.
#include <gtest/gtest.h>

#include <array>
#include <charconv>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>

#include "mcp_http.hpp"
#include "service_test_util.hpp"
#include "voyabon/platform.hpp"
#include "voyabon/mcp.hpp"

namespace {

namespace fs = std::filesystem;
namespace service = voyabon::service;
using nlohmann::json;

constexpr const char* kModernVersion = "2026-07-28";

struct HttpResponse {
    int status = 0;
    std::map<std::string, std::string> headers;
    std::string body;
    mutable std::optional<json> parsed;

    const json& jsonBody() const {
        if (!parsed.has_value()) parsed = body.empty() ? json() : json::parse(body);
        return *parsed;
    }
    std::string header(const std::string& name) const {
        const auto it = headers.find(name);
        return it == headers.end() ? std::string{} : it->second;
    }
};

HttpResponse httpRequest(std::uint16_t port, const std::string& method, const std::string& path,
                         const std::map<std::string, std::string>& headers,
                         const std::string& body) {
    HttpResponse response;
    auto socket = voyabon::platform::LocalSocket::connectTcp("127.0.0.1", port, 5000);
    if (!socket.has_value()) return response;

    std::string request = method + " " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\n";
    for (const auto& [name, value] : headers) request += name + ": " + value + "\r\n";
    request += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    request += "Connection: close\r\n\r\n";
    request += body;
    const auto requestBytes = std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(request.data()), request.size());
    if (!socket->sendAll(requestBytes).has_value()) return response;

    std::string raw;
    std::array<std::uint8_t, 4096> chunk{};
    while (true) {
        auto received = socket->receive(chunk);
        if (!received.has_value() || *received == 0) break;
        raw.append(reinterpret_cast<const char*>(chunk.data()), *received);
    }
    socket->close();

    const auto headEnd = raw.find("\r\n\r\n");
    if (headEnd == std::string::npos) return response;
    response.body = raw.substr(headEnd + 4);
    std::string head = raw.substr(0, headEnd);
    std::size_t lineStart = 0;
    bool first = true;
    while (lineStart <= head.size()) {
        const auto lineEnd = head.find("\r\n", lineStart);
        const std::string line =
            head.substr(lineStart, lineEnd == std::string::npos ? std::string::npos
                                                                : lineEnd - lineStart);
        if (first) {
            if (line.rfind("HTTP/1.1 ", 0) == 0) {
                std::from_chars(line.data() + 9, line.data() + line.size(), response.status);
            }
            first = false;
        } else {
            const auto colon = line.find(':');
            if (colon != std::string::npos) {
                std::string name = line.substr(0, colon);
                for (auto& c : name) {
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                }
                std::string value = line.substr(colon + 1);
                const auto firstChar = value.find_first_not_of(" \t");
                response.headers[name] = firstChar == std::string::npos
                                             ? std::string{}
                                             : value.substr(firstChar);
            }
        }
        if (lineEnd == std::string::npos) break;
        lineStart = lineEnd + 2;
    }
    return response;
}

std::string readRawResponse(voyabon::platform::LocalSocket& socket,
                            std::chrono::milliseconds timeout) {
    std::string raw;
    std::array<std::uint8_t, 4096> chunk{};
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        const auto remaining =
            std::chrono::duration_cast<std::chrono::milliseconds>(
                deadline - std::chrono::steady_clock::now())
                .count();
        if (remaining <= 0) break;
        auto ready = socket.waitReadable(static_cast<int>(remaining));
        if (!ready.has_value() || !*ready) break;
        auto received = socket.receive(chunk);
        if (!received.has_value() || *received == 0) break;
        raw.append(reinterpret_cast<const char*>(chunk.data()), *received);
    }
    return raw;
}

json modernMeta() {
    return json{{"io.modelcontextprotocol/protocolVersion", kModernVersion},
                {"io.modelcontextprotocol/clientCapabilities", json::object()},
                {"io.modelcontextprotocol/clientInfo",
                 json{{"name", "http-test"}, {"version", "1.0.0"}}}};
}

json modernBody(const std::string& method, json params, int id = 1) {
    params["_meta"] = modernMeta();
    return json{{"jsonrpc", "2.0"}, {"id", id}, {"method", method}, {"params", std::move(params)}};
}

std::map<std::string, std::string> headersFor(const std::string& method, const std::string& token,
                                              const std::string& name = "",
                                              const std::string& version = kModernVersion) {
    std::map<std::string, std::string> headers{
        {"Content-Type", "application/json"},
        {"Accept", "application/json"},
        {"MCP-Protocol-Version", version},
        {"Mcp-Method", method},
    };
    if (!token.empty()) headers["Authorization"] = "Bearer " + token;
    if (!name.empty()) headers["Mcp-Name"] = name;
    return headers;
}

std::vector<std::string> toolNames(const HttpResponse& response) {
    std::vector<std::string> names;
    for (const auto& tool : response.jsonBody()["result"]["tools"]) {
        names.push_back(tool["name"].get<std::string>());
    }
    return names;
}

std::set<std::string> toolNameSet(const HttpResponse& response) {
    const auto names = toolNames(response);
    return std::set<std::string>(names.begin(), names.end());
}

struct HttpTest : public ::testing::Test {
    service::test::TestService svc{"mcp-http"};
    std::uint16_t port = 0;
    service::Token readToken;
    service::Token writeToken;
    service::Token simulateToken;
    service::Token queueToken;
    service::Token adminToken;

    void SetUp() override {
        svc.options.mcpHttpEnabled = true;
        svc.options.mcpHttpHost = "127.0.0.1";
        svc.options.mcpHttpPort = 0;
        svc.options.mcpDocsRoot = fs::path(VOYABON_SOURCE_DIR);
        svc.options.mcpExamplesRoot = fs::path(VOYABON_SOURCE_DIR) / "projects/cardforge";
        auto started = svc.start();
        ASSERT_TRUE(started.has_value()) << started.error().message;
        port = svc.server->mcpHttpPort();
        ASSERT_NE(port, 0);
        readToken = svc.createToken("read", {service::Scope::Read});
        writeToken = svc.createToken("write", {service::Scope::Write});
        simulateToken = svc.createToken("simulate", {service::Scope::Simulate});
        queueToken = svc.createToken("queue", {service::Scope::Read, service::Scope::Write},
                                         service::ApprovalMode::Queue);
        adminToken = svc.createToken(
            "admin", {service::Scope::Read, service::Scope::Write, service::Scope::Admin});
    }

    HttpResponse post(const std::string& method, const json& body,
                      const std::map<std::string, std::string>& headers,
                      const std::string& path = "/mcp") {
        (void)method;
        return httpRequest(port, "POST", path, headers, body.dump());
    }

    HttpResponse rawPost(const std::string& body,
                         const std::map<std::string, std::string>& headers) {
        return httpRequest(port, "POST", "/mcp", headers, body);
    }

    HttpResponse discover() {
        return post("server/discover", modernBody("server/discover", {}),
                    headersFor("server/discover", ""));
    }

    HttpResponse callTool(const std::string& tool, const json& arguments,
                          const std::string& token, const std::string& name = "", int id = 1) {
        const std::string headerName = name.empty() ? tool : name;
        return post("tools/call", modernBody("tools/call",
                                             {{"name", tool}, {"arguments", arguments}}, id),
                    headersFor("tools/call", token, headerName));
    }
};

TEST_F(HttpTest, DiscoverWithoutAuth) {
    auto response = discover();
    ASSERT_EQ(response.status, 200) << response.body;
    auto body = response.jsonBody();
    const auto& result = body["result"];
    EXPECT_EQ(result["resultType"].get<std::string>(), "complete");
    ASSERT_EQ(result["supportedVersions"].size(), 1u);
    EXPECT_EQ(result["supportedVersions"].at(0).get<std::string>(), kModernVersion);
    EXPECT_TRUE(result["capabilities"].contains("tools"));
    EXPECT_TRUE(result["capabilities"].contains("resources"));
    EXPECT_TRUE(result["capabilities"].contains("prompts"));
    EXPECT_EQ(result["cacheScope"].get<std::string>(), "public");
    EXPECT_EQ(result["_meta"]["io.modelcontextprotocol/serverInfo"]["name"].get<std::string>(),
              "voyabon-mcp");
    EXPECT_EQ(result["_meta"]["io.modelcontextprotocol/serverInfo"]["version"].get<std::string>(),
              "1.2.0");
}

TEST_F(HttpTest, MissingAndInvalidTokensAreRejected) {
    auto missing = post("tools/list", modernBody("tools/list", {}),
                        headersFor("tools/list", ""));
    EXPECT_EQ(missing.status, 401);
    EXPECT_FALSE(missing.header("www-authenticate").empty());
    EXPECT_EQ(missing.jsonBody()["error"]["data"]["service_code"].get<std::string>(),
              "missing-token");

    auto invalid = post("server/discover", modernBody("server/discover", {}),
                        headersFor("server/discover", "vbt_not_a_token"));
    EXPECT_EQ(invalid.status, 401);
    EXPECT_EQ(invalid.jsonBody()["error"]["data"]["service_code"].get<std::string>(),
              "invalid-token");
}

TEST_F(HttpTest, ScopeFilteredToolLists) {
    auto readList = post("tools/list", modernBody("tools/list", {}),
                         headersFor("tools/list", readToken.secret));
    ASSERT_EQ(readList.status, 200) << readList.body;
    const auto readNames = toolNameSet(readList);
    EXPECT_TRUE(readNames.contains("get_project_schema"));
    EXPECT_TRUE(readNames.contains("diagnose_replay"));
    EXPECT_TRUE(readNames.contains("search"));
    EXPECT_TRUE(readNames.contains("execute"));
    EXPECT_FALSE(readNames.contains("create_card"));
    EXPECT_FALSE(readNames.contains("run_simulation"));

    auto writeList = post("tools/list", modernBody("tools/list", {}),
                          headersFor("tools/list", writeToken.secret));
    ASSERT_EQ(writeList.status, 200) << writeList.body;
    const auto writeNames = toolNameSet(writeList);
    EXPECT_TRUE(writeNames.contains("create_card"));
    EXPECT_TRUE(writeNames.contains("update_template"));
    EXPECT_FALSE(writeNames.contains("get_project_schema"));
    EXPECT_FALSE(writeNames.contains("run_simulation"));

    auto simulateList = post("tools/list", modernBody("tools/list", {}),
                             headersFor("tools/list", simulateToken.secret));
    ASSERT_EQ(simulateList.status, 200) << simulateList.body;
    EXPECT_EQ(toolNameSet(simulateList),
              (std::set<std::string>{"check_project", "run_simulation"}));

    // The modern schema omits the redundant projectPath argument.
    const auto& schema = readList.jsonBody()["result"]["tools"].at(0)["inputSchema"];
    EXPECT_FALSE(schema["properties"].contains("projectPath"));
}

TEST_F(HttpTest, ToolCallsReturnStructuredContent) {
    auto schema = callTool("get_project_schema", json::object(), readToken.secret);
    ASSERT_EQ(schema.status, 200) << schema.body;
    const auto& result = schema.jsonBody()["result"];
    EXPECT_FALSE(result["isError"].get<bool>());
    EXPECT_EQ(result["resultType"].get<std::string>(), "complete");
    EXPECT_TRUE(result["structuredContent"]["schema"].contains("$defs"));

    auto create = callTool("create_card",
                           {{"id", "http-card"}, {"name", "HTTP Card"}, {"cost", 1}},
                           writeToken.secret, "create_card", 2);
    ASSERT_EQ(create.status, 200) << create.body;
    const auto& created = create.jsonBody()["result"];
    EXPECT_FALSE(created["isError"].get<bool>()) << create.body;
    EXPECT_TRUE(created["structuredContent"]["valid"].get<bool>());
    EXPECT_TRUE(fs::exists(svc.project.root / "cards" / "http-card.json"));
}

TEST_F(HttpTest, CreateCardForwardsTimingAndRejectsBadTiming) {
    auto create = callTool(
        "create_card",
        {{"id", "http-instant"},
         {"name", "HTTP Instant"},
         {"cost", 0},
         {"timing", "instant"},
         {"effects",
          json::array({json{{"type", "damage"}, {"payload", {{"amount", 1}}}}})}},
        writeToken.secret, "create_card", 3);
    ASSERT_EQ(create.status, 200) << create.body;
    const auto& result = create.jsonBody()["result"];
    EXPECT_FALSE(result["isError"].get<bool>()) << create.body;
    EXPECT_EQ(result["structuredContent"]["card"]["timing"].get<std::string>(), "instant");
    std::ifstream in(svc.project.root / "cards" / "http-instant.json");
    ASSERT_TRUE(in.is_open());
    const std::string text((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    EXPECT_NE(text.find("\"timing\": \"instant\""), std::string::npos);

    auto bad = callTool("create_card",
                        {{"id", "http-bad-timing"}, {"name", "Bad"}, {"cost", 0},
                         {"timing", "flash"}},
                        writeToken.secret, "create_card", 4);
    ASSERT_EQ(bad.status, 200) << bad.body;
    const auto& badResult = bad.jsonBody()["result"];
    EXPECT_TRUE(badResult["isError"].get<bool>());
    EXPECT_FALSE(fs::exists(svc.project.root / "cards" / "http-bad-timing.json"));
}

TEST_F(HttpTest, ApprovalQueuePreservesCreateCardTiming) {
    auto queued = callTool("create_card",
                           {{"id", "queued-instant"},
                            {"name", "Queued Instant"},
                            {"cost", 0},
                            {"timing", "instant"}},
                           queueToken.secret, "create_card");
    ASSERT_EQ(queued.status, 200) << queued.body;
    const auto& result = queued.jsonBody()["result"];
    EXPECT_FALSE(result["isError"].get<bool>()) << queued.body;
    ASSERT_EQ(result["structuredContent"]["status"].get<std::string>(), "approval_required");
    const std::string approvalId =
        result["structuredContent"]["approval_id"].get<std::string>();

    service::ClientOptions options;
    options.socketPath = svc.options.socketPath;
    service::Client client(options);
    ASSERT_TRUE(client.connect().has_value());
    ASSERT_TRUE(client.hello(adminToken.secret, "mcp-http-test").has_value());
    auto approved = client.approvalApprove(approvalId);
    ASSERT_TRUE(approved.has_value()) << approved.error().message;

    std::ifstream in(svc.project.root / "cards" / "queued-instant.json");
    ASSERT_TRUE(in.is_open());
    const std::string text((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    EXPECT_NE(text.find("\"timing\": \"instant\""), std::string::npos);
}

TEST_F(HttpTest, CodeModeToolsAreScopedAndAudited) {
    auto search = callTool("search",
                           {{"query", "card.list"}, {"kinds", {"methods"}}},
                           readToken.secret, "search", 7);
    ASSERT_EQ(search.status, 200) << search.body;
    const auto& searched = search.jsonBody()["result"];
    EXPECT_FALSE(searched["isError"].get<bool>()) << search.body;
    EXPECT_EQ(searched["structuredContent"]["results"].at(0).at("name"), "card.list");

    auto executed = callTool("execute",
                             {{"script", "return voyabon.card.list().length;"}},
                             readToken.secret, "execute", 8);
    ASSERT_EQ(executed.status, 200) << executed.body;
    const auto& result = executed.jsonBody()["result"];
    EXPECT_FALSE(result["isError"].get<bool>()) << executed.body;
    EXPECT_TRUE(result["structuredContent"]["ok"].get<bool>());
    EXPECT_EQ(result["structuredContent"]["value"], 2);

    auto denied = callTool(
        "execute",
        {{"script",
          "return voyabon.card.create({card: {id: \"denied\", name: \"Denied\", cost: 1, "
          "effects: []}});"}},
        readToken.secret, "execute", 9);
    ASSERT_EQ(denied.status, 200) << denied.body;
    const auto& deniedResult = denied.jsonBody()["result"];
    EXPECT_TRUE(deniedResult["isError"].get<bool>());
    EXPECT_NE(deniedResult["content"].at(0).at("text").get<std::string>().find(
                  "missing-scope"),
              std::string::npos);
    EXPECT_FALSE(fs::exists(svc.project.root / "cards" / "denied.json"));

    // code.execute is not callable as a nested host function.
    auto nested = callTool(
        "execute",
        {{"script",
          "const raw = __voyabon_host(\"code.execute\", \"{}\"); return JSON.parse(raw);"}},
        readToken.secret, "execute", 10);
    ASSERT_EQ(nested.status, 200) << nested.body;
    const auto& nestedResult = nested.jsonBody()["result"];
    EXPECT_FALSE(nestedResult["isError"].get<bool>());
    EXPECT_EQ(nestedResult["structuredContent"]["value"]["error"]["code"],
              "method-not-allowed");
}

TEST_F(HttpTest, ApprovalQueueDefersTheWrite) {
    auto queued = callTool("create_card",
                           {{"id", "queued-card"}, {"name", "Queued"}, {"cost", 1}},
                           queueToken.secret, "create_card");
    ASSERT_EQ(queued.status, 200) << queued.body;
    const auto& result = queued.jsonBody()["result"];
    EXPECT_FALSE(result["isError"].get<bool>());
    EXPECT_EQ(result["structuredContent"]["status"].get<std::string>(), "approval_required");
    const std::string approvalId =
        result["structuredContent"]["approval_id"].get<std::string>();
    EXPECT_FALSE(fs::exists(svc.project.root / "cards" / "queued-card.json"));

    service::ClientOptions options;
    options.socketPath = svc.options.socketPath;
    service::Client client(options);
    ASSERT_TRUE(client.connect().has_value());
    ASSERT_TRUE(client.hello(adminToken.secret, "mcp-http-test").has_value());
    auto approved = client.approvalApprove(approvalId);
    ASSERT_TRUE(approved.has_value()) << approved.error().message;
    EXPECT_TRUE(fs::exists(svc.project.root / "cards" / "queued-card.json"));
}

TEST_F(HttpTest, TransportValidationAndStatusCodes) {
    auto mismatch = post("tools/list", modernBody("tools/list", {}),
                         headersFor("tools/call", readToken.secret));
    EXPECT_EQ(mismatch.status, 400);
    EXPECT_EQ(mismatch.jsonBody()["error"]["code"].get<int>(), -32020);

    json noMeta = {{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/list"},
                   {"params", json::object()}};
    auto missingMeta = post("tools/list", noMeta, headersFor("tools/list", readToken.secret));
    EXPECT_EQ(missingMeta.status, 400);
    EXPECT_EQ(missingMeta.jsonBody()["error"]["code"].get<int>(), -32602);

    json oldMeta{
        {"_meta", {{"io.modelcontextprotocol/protocolVersion", "1900-01-01"},
                   {"io.modelcontextprotocol/clientCapabilities", json::object()}}}};
    auto unsupported = post("server/discover",
                            json{{"jsonrpc", "2.0"},
                                 {"id", 2},
                                 {"method", "server/discover"},
                                 {"params", oldMeta}},
                            headersFor("server/discover", "", "", "1900-01-01"));
    EXPECT_EQ(unsupported.status, 400);
    EXPECT_EQ(unsupported.jsonBody()["error"]["code"].get<int>(), -32022);

    auto nameMismatch = post(
        "tools/call",
        modernBody("tools/call",
                   {{"name", "get_project_schema"}, {"arguments", json::object()}}),
        headersFor("tools/call", readToken.secret, "create_card"));
    EXPECT_EQ(nameMismatch.status, 400);
    EXPECT_EQ(nameMismatch.jsonBody()["error"]["code"].get<int>(), -32020);

    auto badOrigin = post("tools/list", modernBody("tools/list", {}),
                          [&] {
                              auto headers = headersFor("tools/list", readToken.secret);
                              headers["Origin"] = "http://evil.example";
                              return headers;
                          }());
    EXPECT_EQ(badOrigin.status, 403);

    auto badHost = post("tools/list", modernBody("tools/list", {}),
                        [&] {
                            auto headers = headersFor("tools/list", readToken.secret);
                            headers["Host"] = "evil.example";
                            return headers;
                        }());
    EXPECT_EQ(badHost.status, 403);

    auto get = httpRequest(port, "GET", "/mcp", {}, "");
    EXPECT_EQ(get.status, 405);

    auto unknownPath = post("tools/list", modernBody("tools/list", {}),
                            headersFor("tools/list", readToken.secret), "/other");
    EXPECT_EQ(unknownPath.status, 404);

    json notification = {{"jsonrpc", "2.0"}, {"method", "notifications/initialized"}};
    auto accepted = rawPost(notification.dump(), headersFor("notifications/initialized", ""));
    EXPECT_EQ(accepted.status, 202);
}

TEST_F(HttpTest, ResourcesAndPrompts) {
    auto list = post("resources/list", modernBody("resources/list", {}),
                     headersFor("resources/list", readToken.secret));
    ASSERT_EQ(list.status, 200) << list.body;
    std::set<std::string> uris;
    for (const auto& resource : list.jsonBody()["result"]["resources"]) {
        uris.insert(resource["uri"].get<std::string>());
    }
    EXPECT_TRUE(uris.contains("voyabon://manifest"));
    EXPECT_TRUE(uris.contains("voyabon://project/summary"));
    EXPECT_TRUE(uris.contains("voyabon://docs/architecture"));
    EXPECT_TRUE(uris.contains("voyabon://schema/all"));

    auto schema = post("resources/read", modernBody("resources/read",
                                                    {{"uri", "voyabon://schema/card"}}),
                       headersFor("resources/read", readToken.secret, "voyabon://schema/card"));
    ASSERT_EQ(schema.status, 200) << schema.body;
    EXPECT_NE(schema.jsonBody()["result"]["contents"].at(0)["text"]
                  .get<std::string>()
                  .find("$id"),
              std::string::npos);

    auto campaignSchema =
        post("resources/read",
             modernBody("resources/read", {{"uri", "voyabon://schema/campaign"}}),
             headersFor("resources/read", readToken.secret, "voyabon://schema/campaign"));
    ASSERT_EQ(campaignSchema.status, 200) << campaignSchema.body;
    EXPECT_NE(campaignSchema.jsonBody()["result"]["contents"].at(0)["text"]
                  .get<std::string>()
                  .find("campaign.json"),
              std::string::npos);

    auto docs = post("resources/read",
                     modernBody("resources/read", {{"uri", "voyabon://docs/architecture"}}),
                     headersFor("resources/read", readToken.secret,
                                "voyabon://docs/architecture"));
    ASSERT_EQ(docs.status, 200) << docs.body;
    EXPECT_FALSE(docs.jsonBody()["result"]["contents"].at(0)["text"].get<std::string>().empty());

    auto missing = post("resources/read",
                        modernBody("resources/read", {{"uri", "voyabon://docs/nope"}}),
                        headersFor("resources/read", readToken.secret, "voyabon://docs/nope"));
    EXPECT_EQ(missing.status, 400);
    EXPECT_EQ(missing.jsonBody()["error"]["code"].get<int>(), -32602);

    auto prompts = post("prompts/list", modernBody("prompts/list", {}),
                        headersFor("prompts/list", readToken.secret));
    ASSERT_EQ(prompts.status, 200) << prompts.body;
    std::set<std::string> promptNames;
    for (const auto& prompt : prompts.jsonBody()["result"]["prompts"]) {
        promptNames.insert(prompt["name"].get<std::string>());
    }
    EXPECT_EQ(promptNames.size(), 6u);
    EXPECT_TRUE(promptNames.contains("author-card"));
    EXPECT_TRUE(promptNames.contains("debug-replay"));

    auto prompt = post("prompts/get",
                       modernBody("prompts/get",
                                  {{"name", "author-card"}, {"arguments", {{"role", "aggro"}}}}),
                       headersFor("prompts/get", readToken.secret, "author-card"));
    ASSERT_EQ(prompt.status, 200) << prompt.body;
    EXPECT_FALSE(prompt.jsonBody()["result"]["messages"].empty());

    auto missingArg = post("prompts/get",
                           modernBody("prompts/get", {{"name", "author-card"}}),
                           headersFor("prompts/get", readToken.secret, "author-card"));
    EXPECT_EQ(missingArg.status, 400);
    EXPECT_EQ(missingArg.jsonBody()["error"]["code"].get<int>(), -32602);
}

TEST_F(HttpTest, SkillsResourcesAndTools) {
    auto list = post("resources/list", modernBody("resources/list", {}),
                     headersFor("resources/list", readToken.secret));
    ASSERT_EQ(list.status, 200) << list.body;
    std::set<std::string> uris;
    for (const auto& resource : list.jsonBody()["result"]["resources"]) {
        uris.insert(resource["uri"].get<std::string>());
    }
    EXPECT_TRUE(uris.contains("voyabon://skills/card-design"));
    EXPECT_TRUE(uris.contains("voyabon://skills/architecture-review"));

    auto skill = post("resources/read",
                      modernBody("resources/read",
                                 {{"uri", "voyabon://skills/card-design"}}),
                      headersFor("resources/read", readToken.secret,
                                 "voyabon://skills/card-design"));
    ASSERT_EQ(skill.status, 200) << skill.body;
    EXPECT_NE(skill.jsonBody()["result"]["contents"].at(0)["text"]
                  .get<std::string>()
                  .find("Card design"),
              std::string::npos);

    auto reference = post(
        "resources/read",
        modernBody("resources/read",
                   {{"uri", "voyabon://skills/card-design/references/cardforge-baseline.md"}}),
        headersFor("resources/read", readToken.secret,
                   "voyabon://skills/card-design/references/cardforge-baseline.md"));
    ASSERT_EQ(reference.status, 200) << reference.body;
    EXPECT_NE(reference.jsonBody()["result"]["contents"].at(0)["text"]
                  .get<std::string>()
                  .find("CardForge showcase baseline"),
              std::string::npos);

    auto tools = callTool("list_skills", json::object(), readToken.secret, "list_skills");
    ASSERT_EQ(tools.status, 200) << tools.body;
    const auto& listed = tools.jsonBody()["result"];
    EXPECT_FALSE(listed["isError"].get<bool>()) << tools.body;
    EXPECT_EQ(listed["structuredContent"]["total"].get<std::size_t>(), 5u);

    auto get = callTool("get_skill", {{"name", "card-design"}}, readToken.secret,
                        "get_skill");
    ASSERT_EQ(get.status, 200) << get.body;
    const auto& fetched = get.jsonBody()["result"];
    EXPECT_FALSE(fetched["isError"].get<bool>()) << get.body;
    EXPECT_NE(fetched["structuredContent"]["skill"]["body"]
                  .get<std::string>()
                  .find("Hard constraints"),
              std::string::npos);

    auto missing = callTool("get_skill", {{"name", "missing-skill"}}, readToken.secret,
                            "get_skill");
    ASSERT_EQ(missing.status, 200) << missing.body;
    EXPECT_TRUE(missing.jsonBody()["result"]["isError"].get<bool>());

    // Locally handled skill tools enforce the read scope like resources do.
    auto deniedList = callTool("list_skills", json::object(), writeToken.secret, "list_skills");
    ASSERT_EQ(deniedList.status, 200) << deniedList.body;
    const auto& deniedListResult = deniedList.jsonBody()["result"];
    EXPECT_TRUE(deniedListResult["isError"].get<bool>());
    EXPECT_EQ(deniedListResult["structuredContent"]["error"]["code"].get<std::string>(),
              "missing-scope");
    auto deniedGet = callTool("get_skill", {{"name", "card-design"}}, writeToken.secret,
                              "get_skill");
    ASSERT_EQ(deniedGet.status, 200) << deniedGet.body;
    EXPECT_TRUE(deniedGet.jsonBody()["result"]["isError"].get<bool>());
}

TEST_F(HttpTest, ReadOnlyTokenCannotWrite) {
    auto create = callTool("create_card",
                           {{"id", "nope"}, {"name", "Nope"}, {"cost", 1}},
                           readToken.secret, "create_card");
    ASSERT_EQ(create.status, 200) << create.body;
    const auto& result = create.jsonBody()["result"];
    EXPECT_TRUE(result["isError"].get<bool>());
    EXPECT_EQ(result["structuredContent"]["error"]["code"].get<std::string>(), "missing-scope");
    EXPECT_FALSE(fs::exists(svc.project.root / "cards" / "nope.json"));
}

TEST_F(HttpTest, Base64EncodedMcpNameIsAccepted) {
    auto response = post("tools/call", modernBody("tools/call",
                                                   {{"name", "get_project_schema"},
                                                    {"arguments", json::object()}}),
                         headersFor("tools/call", readToken.secret,
                                    "=?base64?Z2V0X3Byb2plY3Rfc2NoZW1h?="));
    EXPECT_EQ(response.status, 200) << response.body;
    EXPECT_FALSE(response.jsonBody()["result"]["isError"].get<bool>());
}

TEST_F(HttpTest, ServiceAuditRecordsTheMcpClient) {
    auto create = callTool("create_card",
                           {{"id", "audited"}, {"name", "Audited"}, {"cost", 1}},
                           writeToken.secret, "create_card");
    ASSERT_EQ(create.status, 200) << create.body;
    ASSERT_FALSE(create.jsonBody()["result"]["isError"].get<bool>());

    std::ifstream in(svc.options.auditPath);
    ASSERT_TRUE(in.is_open());
    bool sawCreate = false;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        auto entry = json::parse(line);
        if (entry.value("method", "") == "card.create") {
            sawCreate = true;
            EXPECT_EQ(entry.value("client", ""), "voyabon-mcp-http");
        }
    }
    EXPECT_TRUE(sawCreate);
}

struct HttpLimitsTest : public ::testing::Test {
    service::test::TestService svc{"mcp-http-limits"};
    std::uint16_t port = 0;
    service::Token readToken;

    void SetUp() override {
        svc.options.mcpHttpEnabled = true;
        svc.options.mcpHttpHost = "127.0.0.1";
        svc.options.mcpHttpPort = 0;
        svc.options.mcpHttpRequestTimeoutMs = 1000;
        auto started = svc.start();
        ASSERT_TRUE(started.has_value()) << started.error().message;
        port = svc.server->mcpHttpPort();
        ASSERT_NE(port, 0);
        readToken = svc.createToken("read", {service::Scope::Read});
    }

    HttpResponse discover() {
        return httpRequest(port, "POST", "/mcp", headersFor("server/discover", ""),
                           modernBody("server/discover", {}).dump());
    }
};

TEST_F(HttpLimitsTest, StalledClientTimesOutWithoutBlockingOthers) {
    auto stalled = voyabon::platform::LocalSocket::connectTcp("127.0.0.1", port, 5000);
    ASSERT_TRUE(stalled.has_value()) << stalled.error().message;
    const std::string partial = "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\n";
    const auto bytes = std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(partial.data()), partial.size());
    ASSERT_TRUE(stalled->sendAll(bytes).has_value());

    const auto start = std::chrono::steady_clock::now();
    auto response = discover();
    const auto elapsed = std::chrono::steady_clock::now() - start;
    ASSERT_EQ(response.status, 200) << response.body;
    EXPECT_LT(elapsed, std::chrono::milliseconds(700));

    const std::string raw = readRawResponse(*stalled, std::chrono::milliseconds(3000));
    stalled->close();
    EXPECT_NE(raw.find("HTTP/1.1 408 Request Timeout"), std::string::npos) << raw;
    EXPECT_EQ(discover().status, 200);
}

TEST_F(HttpLimitsTest, UpstreamCallDeadlineReturnsRequestTimeout) {
    const json body = modernBody(
        "tools/call",
        {{"name", "execute"},
         {"arguments", {{"script", "for (;;) {}"}, {"timeoutMs", 1600}}}},
        21);
    const auto start = std::chrono::steady_clock::now();
    auto response = httpRequest(port, "POST", "/mcp",
                                headersFor("tools/call", readToken.secret, "execute"),
                                body.dump());
    const auto elapsed = std::chrono::steady_clock::now() - start;
    EXPECT_EQ(response.status, 408) << response.body;
    EXPECT_EQ(response.jsonBody()["error"]["data"]["service_code"].get<std::string>(),
              "request-timeout");
    EXPECT_GE(elapsed, std::chrono::milliseconds(900));
    EXPECT_LT(elapsed, std::chrono::milliseconds(2500));
    EXPECT_EQ(discover().status, 200);
}

TEST(HttpLimits, LongSimulationHitsRequestTimeout) {
    service::test::TestService simulation{"mcp-http-simulation-timeout"};
    simulation.options.mcpHttpEnabled = true;
    simulation.options.mcpHttpHost = "127.0.0.1";
    simulation.options.mcpHttpPort = 0;
    simulation.options.mcpHttpRequestTimeoutMs = 100;
    simulation.options.maxSimulationMatches = 10000;
    auto started = simulation.start();
    ASSERT_TRUE(started.has_value()) << started.error().message;
    const std::uint16_t simulationPort = simulation.server->mcpHttpPort();
    ASSERT_NE(simulationPort, 0);
    auto token = simulation.createToken("simulate", {service::Scope::Simulate});
    const json body = modernBody(
        "tools/call",
        {{"name", "run_simulation"}, {"arguments", {{"matches", 10000}, {"jobs", 1}}}}, 31);
    auto response = httpRequest(simulationPort, "POST", "/mcp",
                                headersFor("tools/call", token.secret, "run_simulation"),
                                body.dump());
    EXPECT_EQ(response.status, 408) << response.body;
    EXPECT_EQ(response.jsonBody()["error"]["data"]["service_code"].get<std::string>(),
              "request-timeout");
}

TEST(HttpRequestParser, RejectsMalformedAndOversizedRequests) {
    const std::string valid =
        "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 2\r\n\r\n{}";
    auto parsed = service::detail::parseHttpRequest(valid, 1024);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->method, "POST");
    EXPECT_EQ(parsed->path, "/mcp");
    EXPECT_EQ(parsed->body, "{}");

    EXPECT_FALSE(service::detail::parseHttpRequest("POST mcp HTTP/1.1\r\n\r\n", 1024)
                     .has_value());

    const std::string chunked =
        "POST /mcp HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n";
    EXPECT_FALSE(service::detail::parseHttpRequest(chunked, 1024).has_value());

    const std::string duplicate =
        "POST /mcp HTTP/1.1\r\nContent-Length: 2\r\nContent-Length: 2\r\n\r\n{}";
    EXPECT_FALSE(service::detail::parseHttpRequest(duplicate, 1024).has_value());

    const std::string tooLarge =
        "POST /mcp HTTP/1.1\r\nContent-Length: 100\r\n\r\n" + std::string(100, 'x');
    EXPECT_FALSE(service::detail::parseHttpRequest(tooLarge, 10).has_value());

    const std::string shortBody =
        "POST /mcp HTTP/1.1\r\nContent-Length: 5\r\n\r\n{}";
    EXPECT_FALSE(service::detail::parseHttpRequest(shortBody, 1024).has_value());
}

TEST_F(HttpTest, CreateCardForwardsKindHealthAndZoneEffects) {
    auto create = callTool(
        "create_card",
        {{"id", "http-sentinel"},
         {"name", "HTTP Sentinel"},
         {"cost", 2},
         {"kind", "entity"},
         {"health", 3},
         {"effects", json::array()}},
        writeToken.secret, "create_card", 20);
    ASSERT_EQ(create.status, 200) << create.body;
    const auto& result = create.jsonBody()["result"];
    EXPECT_FALSE(result["isError"].get<bool>()) << create.body;
    EXPECT_EQ(result["structuredContent"]["card"]["kind"].get<std::string>(), "entity");
    EXPECT_EQ(result["structuredContent"]["card"]["health"].get<int>(), 3);

    auto missingHealth = callTool(
        "create_card",
        {{"id", "http-no-health"}, {"name", "HTTP No Health"}, {"cost", 1},
         {"kind", "entity"}, {"effects", json::array()}},
        writeToken.secret, "create_card", 21);
    ASSERT_EQ(missingHealth.status, 200) << missingHealth.body;
    const auto& missingResult = missingHealth.jsonBody()["result"];
    EXPECT_TRUE(missingResult["isError"].get<bool>());
    EXPECT_FALSE(fs::exists(svc.project.root / "cards" / "http-no-health.json"));

    auto badKind = callTool("create_card",
                            {{"id", "http-bad-kind"},
                             {"name", "HTTP Bad Kind"},
                             {"cost", 1},
                             {"kind", "dragon"}},
                            writeToken.secret, "create_card", 22);
    ASSERT_EQ(badKind.status, 200) << badKind.body;
    EXPECT_TRUE(badKind.jsonBody()["result"]["isError"].get<bool>());
    EXPECT_FALSE(fs::exists(svc.project.root / "cards" / "http-bad-kind.json"));

    auto target = callTool(
        "create_card",
        {{"id", "http-lash"},
         {"name", "HTTP Lash"},
         {"cost", 1},
         {"effects",
          json::array({json{{"type", "damage"},
                            {"payload", {{"amount", 2}, {"target", "enemy_entity"}}}}})}},
        writeToken.secret, "create_card", 23);
    ASSERT_EQ(target.status, 200) << target.body;
    const auto& targetResult = target.jsonBody()["result"];
    EXPECT_FALSE(targetResult["isError"].get<bool>()) << target.body;
    EXPECT_EQ(targetResult["structuredContent"]["card"]["effects"][0]["payload"]["target"]
                  .get<std::string>(),
              "enemy_entity");
}

TEST_F(HttpTest, ApprovalQueuePreservesCreateCardEntityKindHealth) {
    auto queued = callTool("create_card",
                           {{"id", "queued-sentinel"},
                            {"name", "Queued Sentinel"},
                            {"cost", 2},
                            {"kind", "entity"},
                            {"health", 4},
                            {"effects", json::array()}},
                           queueToken.secret, "create_card");
    ASSERT_EQ(queued.status, 200) << queued.body;
    const auto& result = queued.jsonBody()["result"];
    EXPECT_FALSE(result["isError"].get<bool>()) << queued.body;
    ASSERT_EQ(result["structuredContent"]["status"].get<std::string>(), "approval_required");
    const std::string approvalId =
        result["structuredContent"]["approval_id"].get<std::string>();

    service::ClientOptions options;
    options.socketPath = svc.options.socketPath;
    service::Client client(options);
    ASSERT_TRUE(client.connect().has_value());
    ASSERT_TRUE(client.hello(adminToken.secret, "mcp-http-test").has_value());
    auto approved = client.approvalApprove(approvalId);
    ASSERT_TRUE(approved.has_value()) << approved.error().message;

    std::ifstream in(svc.project.root / "cards" / "queued-sentinel.json");
    ASSERT_TRUE(in.is_open());
    const std::string text((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    EXPECT_NE(text.find("\"kind\": \"entity\""), std::string::npos);
    EXPECT_NE(text.find("\"health\": 4"), std::string::npos);
}



TEST_F(HttpTest, ApprovalQueuePreservesCreateCardExpressiveFields) {
    // HTTP create_card validates the same expressive shape as stdio MCP before
    // queueing an approval, including alternative_cost semantics.
    auto badCost = callTool(
        "create_card",
        {{"id", "http-bad-alt"},
         {"name", "HTTP Bad Alt"},
         {"cost", 1},
         {"alternative_cost", {{"type", "mana"}, {"amount", 1}}},
         {"effects", json::array()}},
        writeToken.secret, "create_card", 24);
    ASSERT_EQ(badCost.status, 200) << badCost.body;
    EXPECT_TRUE(badCost.jsonBody()["result"]["isError"].get<bool>());
    EXPECT_FALSE(fs::exists(svc.project.root / "cards" / "http-bad-alt.json"));

    auto queued = callTool("create_card",
                           {{"id", "queued-guard"},
                            {"name", "Queued Guard"},
                            {"cost", 3},
                            {"kind", "entity"},
                            {"health", 4},
                            {"alternative_cost", {{"type", "life"}, {"amount", 2}}},
                            {"effects",
                             json::array(
                                 {json{{"type", "keyword"},
                                       {"payload", {{"name", "ward"}, {"amount", 1}}}},
                                  json{{"type", "condition"},
                                       {"payload", {{"check", "enemy_hp_at_most"},
                                                    {"value", 8},
                                                    {"effects",
                                                     json::array(
                                                         {json{{"type", "damage"},
                                                               {"payload", {{"amount", 2},
                                                                            {"target", "enemy"}}}}})}}}}})}},
                           queueToken.secret, "create_card");
    ASSERT_EQ(queued.status, 200) << queued.body;
    const auto& result = queued.jsonBody()["result"];
    EXPECT_FALSE(result["isError"].get<bool>()) << queued.body;
    ASSERT_EQ(result["structuredContent"]["status"].get<std::string>(), "approval_required");
    const std::string approvalId =
        result["structuredContent"]["approval_id"].get<std::string>();

    service::ClientOptions options;
    options.socketPath = svc.options.socketPath;
    service::Client client(options);
    ASSERT_TRUE(client.connect().has_value());
    ASSERT_TRUE(client.hello(adminToken.secret, "mcp-http-test").has_value());
    auto approved = client.approvalApprove(approvalId);
    ASSERT_TRUE(approved.has_value()) << approved.error().message;

    std::ifstream in(svc.project.root / "cards" / "queued-guard.json");
    ASSERT_TRUE(in.is_open());
    const std::string text((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    EXPECT_NE(text.find("\"alternative_cost\""), std::string::npos);
    EXPECT_NE(text.find("\"type\": \"life\""), std::string::npos);
    EXPECT_NE(text.find("\"type\": \"keyword\""), std::string::npos);
    EXPECT_NE(text.find("\"name\": \"ward\""), std::string::npos);
    EXPECT_NE(text.find("\"type\": \"condition\""), std::string::npos);
}

TEST_F(HttpTest, ApprovalQueueRejectsMixedEntityTargets) {
    auto created = callTool(
        "create_card",
        {{"id", "http-mix-lash"},
         {"name", "HTTP Mix Lash"},
         {"cost", 1},
         {"effects",
          json::array({json{{"type", "damage"},
                            {"payload", {{"amount", 2}, {"target", "enemy_entity"}}}}})}},
        writeToken.secret, "create_card", 30);
    ASSERT_EQ(created.status, 200) << created.body;
    EXPECT_FALSE(created.jsonBody()["result"]["isError"].get<bool>()) << created.body;

    // queue-mode add_effect must validate the whole candidate card before
    // queueing an approval, matching stdio MCP and the preview boundary.
    auto mixedAdd = callTool(
        "add_effect",
        {{"cardId", "http-mix-lash"},
         {"effect", {{"type", "damage"},
                     {"payload", {{"amount", 1}, {"target", "self_entity"}}}}}},
        queueToken.secret, "add_effect", 31);
    ASSERT_EQ(mixedAdd.status, 200) << mixedAdd.body;
    const auto& mixedAddResult = mixedAdd.jsonBody()["result"];
    EXPECT_TRUE(mixedAddResult["isError"].get<bool>()) << mixedAdd.body;
    EXPECT_EQ(mixedAddResult["structuredContent"]["error"]["code"].get<std::string>(),
              "invalid-target");

    auto mixedCreate = callTool(
        "create_card",
        {{"id", "http-mix-create"},
         {"name", "HTTP Mix Create"},
         {"cost", 1},
         {"effects",
          json::array(
              {json{{"type", "damage"},
                    {"payload", {{"amount", 1}, {"target", "enemy_entity"}}}},
               json{{"type", "exile"}, {"payload", {{"target", "self_entity"}}}}})}},
        queueToken.secret, "create_card", 32);
    ASSERT_EQ(mixedCreate.status, 200) << mixedCreate.body;
    const auto& mixedCreateResult = mixedCreate.jsonBody()["result"];
    EXPECT_TRUE(mixedCreateResult["isError"].get<bool>()) << mixedCreate.body;
    EXPECT_EQ(mixedCreateResult["structuredContent"]["error"]["code"].get<std::string>(),
              "invalid-target");

    service::ClientOptions options;
    options.socketPath = svc.options.socketPath;
    service::Client client(options);
    ASSERT_TRUE(client.connect().has_value());
    ASSERT_TRUE(client.hello(adminToken.secret, "mcp-http-test").has_value());
    auto pending = client.approvalList({{"state", "pending"}});
    ASSERT_TRUE(pending.has_value()) << pending.error().message;
    EXPECT_EQ(pending->at("pending"), 0);
}

TEST_F(HttpTest, WriteOnlyTokensCanCallAddEffect) {
    // Read+write auto token exercises the adapter's card.get pre-validation path.
    auto readWrite = svc.createToken("read-write", {service::Scope::Read, service::Scope::Write});
    auto validated = callTool(
        "add_effect",
        {{"cardId", "spark"},
         {"effect", {{"type", "damage"}, {"payload", {{"amount", 1}}}}}},
        readWrite.secret, "add_effect", 39);
    ASSERT_EQ(validated.status, 200) << validated.body;
    EXPECT_FALSE(validated.jsonBody()["result"]["isError"].get<bool>()) << validated.body;

    auto writeOnly = svc.createToken("write-only", {service::Scope::Write});
    auto added = callTool(
        "add_effect",
        {{"cardId", "spark"},
         {"effect", {{"type", "damage"}, {"payload", {{"amount", 1}}}}}},
        writeOnly.secret, "add_effect", 40);
    ASSERT_EQ(added.status, 200) << added.body;
    EXPECT_FALSE(added.jsonBody()["result"]["isError"].get<bool>()) << added.body;

    auto queueWriteOnly = svc.createToken("queue-write-only", {service::Scope::Write},
                                           service::ApprovalMode::Queue);
    auto queued = callTool(
        "add_effect",
        {{"cardId", "spark"},
         {"effect", {{"type", "damage"}, {"payload", {{"amount", 1}}}}}},
        queueWriteOnly.secret, "add_effect", 41);
    ASSERT_EQ(queued.status, 200) << queued.body;
    const auto& result = queued.jsonBody()["result"];
    EXPECT_FALSE(result["isError"].get<bool>()) << queued.body;
    ASSERT_EQ(result["structuredContent"]["status"].get<std::string>(), "approval_required");
    const std::string approvalId =
        result["structuredContent"]["approval_id"].get<std::string>();

    service::ClientOptions options;
    options.socketPath = svc.options.socketPath;
    service::Client client(options);
    ASSERT_TRUE(client.connect().has_value());
    ASSERT_TRUE(client.hello(adminToken.secret, "mcp-http-test").has_value());
    auto approved = client.approvalApprove(approvalId);
    ASSERT_TRUE(approved.has_value()) << approved.error().message;

    // A write-only queue token still gets the authoritative preview error code
    // for a whole-card invalid candidate.
    auto created = callTool(
        "create_card",
        {{"id", "write-only-mix"},
         {"name", "Write Only Mix"},
         {"cost", 1},
         {"effects",
          json::array({json{{"type", "damage"},
                            {"payload", {{"amount", 2}, {"target", "enemy_entity"}}}}})}},
        readWrite.secret, "create_card", 42);
    ASSERT_EQ(created.status, 200) << created.body;
    EXPECT_FALSE(created.jsonBody()["result"]["isError"].get<bool>()) << created.body;
    auto mixedQueued = callTool(
        "add_effect",
        {{"cardId", "write-only-mix"},
         {"effect", {{"type", "damage"},
                     {"payload", {{"amount", 1}, {"target", "self_entity"}}}}}},
        queueWriteOnly.secret, "add_effect", 43);
    ASSERT_EQ(mixedQueued.status, 200) << mixedQueued.body;
    const auto& mixedQueuedResult = mixedQueued.jsonBody()["result"];
    EXPECT_TRUE(mixedQueuedResult["isError"].get<bool>()) << mixedQueued.body;
    EXPECT_EQ(mixedQueuedResult["structuredContent"]["error"]["code"].get<std::string>(),
              "invalid-target");

    std::ifstream in(svc.project.root / "cards" / "spark.json");
    ASSERT_TRUE(in.is_open());
    const std::string text((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    const auto cardJson = json::parse(text);
    ASSERT_TRUE(cardJson["effects"].is_array()) << text;
    // Original spark effect + 3 auto additions; the last queued addition is
    // still pending approval.
    EXPECT_EQ(cardJson["effects"].size(), 4u) << text;
}

}  // namespace

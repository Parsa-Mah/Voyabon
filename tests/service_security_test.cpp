// voyabon-service - authentication, scope, approval, path, and cap tests.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <system_error>
#include <thread>


#include "service_test_util.hpp"
#include "voyabon/platform.hpp"

#if defined(_WIN32)
#include "windows_acl.hpp"
#endif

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
    auto hello = client->hello(token.secret, "security-test", "1.0.0");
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

std::unique_ptr<voyabon::platform::LocalSocket> connectRawUnix(const fs::path& path) {
    auto socket = voyabon::platform::LocalSocket::connect(path, 1000);
    if (!socket.has_value()) return nullptr;
    return std::make_unique<voyabon::platform::LocalSocket>(std::move(*socket));
}

bool sendRaw(voyabon::platform::LocalSocket& socket, const std::string& text) {
    const auto bytes = std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
    return socket.sendAll(bytes).has_value();
}

std::string readRawLine(voyabon::platform::LocalSocket& socket) {
    std::string buffer;
    std::array<std::uint8_t, 256> chunk{};
    while (buffer.find('\n') == std::string::npos) {
        auto received = socket.receive(chunk);
        if (!received.has_value() || *received == 0) break;
        buffer.append(reinterpret_cast<const char*>(chunk.data()), *received);
    }
    return buffer;
}

TEST(ServiceSecurity, MissingWrongAndRevokedTokensFailClosed) {
    TestService service("auth");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());

    Client missing(service.clientOptions());
    ASSERT_TRUE(missing.connect().has_value());
    auto missingHello = missing.hello("", "test");
    ASSERT_FALSE(missingHello.has_value());
    EXPECT_EQ(missingHello.error().code, kRpcUnauthorized);

    Client wrong(service.clientOptions());
    ASSERT_TRUE(wrong.connect().has_value());
    auto wrongHello = wrong.hello("vbt_" + std::string(64, '0'), "test");
    ASSERT_FALSE(wrongHello.has_value());
    EXPECT_EQ(wrongHello.error().serviceCode, "invalid-token");

    auto store = TokenStore::load(service.project.root, service.options.stateDir);
    ASSERT_TRUE(store.has_value());
    ASSERT_TRUE(store->revoke(token.id).has_value());
    Client revoked(service.clientOptions());
    ASSERT_TRUE(revoked.connect().has_value());
    auto revokedHello = revoked.hello(token.secret, "test");
    ASSERT_FALSE(revokedHello.has_value());
    EXPECT_EQ(revokedHello.error().serviceCode, "invalid-token");
}

TEST(ServiceSecurity, HelloTwiceIsRejected) {
    TestService service("hello-twice");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);

    auto second = client->hello(token.secret, "again");
    ASSERT_FALSE(second.has_value());
    EXPECT_EQ(second.error().serviceCode, "already-authenticated");
}

TEST(ServiceSecurity, ScopeMatrixIsEnforced) {
    TestService service("scopes");
    const auto readToken = service.createToken("reader", {Scope::Read});
    const auto writeToken = service.createToken("writer", {Scope::Read, Scope::Write});
    const auto simulateToken = service.createToken("sim", {Scope::Simulate});
    ASSERT_TRUE(service.start().has_value());

    auto reader = connectClient(service, readToken);
    ASSERT_NE(reader, nullptr);
    EXPECT_TRUE(reader->call("card.list").has_value());
    auto readWrite = reader->call("card.create", {{"card", minimalCard("x", "X")}});
    ASSERT_FALSE(readWrite.has_value());
    EXPECT_EQ(readWrite.error().code, kRpcForbidden);
    EXPECT_EQ(readWrite.error().serviceCode, "missing-scope");
    auto readSim = reader->call("simulation.run");
    ASSERT_FALSE(readSim.has_value());
    EXPECT_EQ(readSim.error().code, kRpcForbidden);

    auto writer = connectClient(service, writeToken);
    ASSERT_NE(writer, nullptr);
    auto created =
        writer->call("card.create", {{"card", minimalCard("insight", "Insight")}});
    ASSERT_TRUE(created.has_value()) << created.error().message;
    auto writeSim = writer->call("simulation.run");
    ASSERT_FALSE(writeSim.has_value());
    EXPECT_EQ(writeSim.error().serviceCode, "missing-scope");
    ASSERT_TRUE(writer->call("card.delete", {{"id", "insight"}}).has_value());

    auto simulator = connectClient(service, simulateToken);
    ASSERT_NE(simulator, nullptr);
    auto run = simulator->call("simulation.run");
    ASSERT_TRUE(run.has_value()) << run.error().message;
    auto simRead = simulator->call("card.list");
    ASSERT_FALSE(simRead.has_value());
    EXPECT_EQ(simRead.error().serviceCode, "missing-scope");
    auto simStatus = simulator->call("service.status");
    ASSERT_FALSE(simStatus.has_value());
    EXPECT_EQ(simStatus.error().serviceCode, "missing-scope");

    auto readerAdmin = reader->call("service.shutdown");
    ASSERT_FALSE(readerAdmin.has_value());
    EXPECT_EQ(readerAdmin.error().serviceCode, "missing-scope");
}

TEST(ServiceSecurity, AgentQueueQueuesWritesForApproval) {
    TestService service("queue");
    const auto agent = service.createToken("agent", {Scope::Read, Scope::Write, Scope::Simulate},
                                           ApprovalMode::Queue);
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, agent);
    ASSERT_NE(client, nullptr);
    EXPECT_TRUE(client->call("card.list").has_value());
    EXPECT_TRUE(client->call("simulation.run").has_value());
    auto write =
        client->call("card.create", {{"card", minimalCard("queued", "Queued")}});
    ASSERT_FALSE(write.has_value());
    EXPECT_EQ(write.error().code, kRpcApprovalRequired);
    EXPECT_EQ(write.error().serviceCode, "approval-required");
    ASSERT_TRUE(write.error().data.contains("approval_id"));
    EXPECT_EQ(write.error().data.at("approval").at("state"), "pending");

    const auto audit = readAuditLines(service.options.auditPath);
    ASSERT_FALSE(audit.empty());
    bool sawPending = false;
    for (const auto& line : audit) {
        if (line.value("method", "") == "card.create") {
            EXPECT_EQ(line.value("decision", ""), "pending");
            EXPECT_EQ(line.value("outcome", ""), "pending");
            EXPECT_EQ(line.value("approval_id", ""),
                      write.error().data.at("approval_id").get<std::string>());
            sawPending = true;
        }
    }
    EXPECT_TRUE(sawPending);
}

TEST(ServiceSecurity, RevocationTakesEffectMidSession) {
    TestService service("revoke-mid");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);
    EXPECT_TRUE(client->status().has_value());

    auto store = TokenStore::load(service.project.root, service.options.stateDir);
    ASSERT_TRUE(store.has_value());
    ASSERT_TRUE(store->revoke(token.id).has_value());

    auto status = client->status();
    ASSERT_FALSE(status.has_value());
    EXPECT_EQ(status.error().serviceCode, "invalid-token");
}

TEST(ServiceSecurity, PathPolicyBlocksEscapesAndOutsideImports) {
    TestService service("paths");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);

    const fs::path outside = fs::temp_directory_path() /
                             ("vbsvc-outside-" + std::to_string(fixtureCounter.fetch_add(1)));
    writeFile(outside, "not an image");
    auto imported = client->call("asset.import", {{"source", outside.string()}});
    ASSERT_FALSE(imported.has_value());
    EXPECT_EQ(imported.error().serviceCode, "import-source-denied");
    fs::remove(outside);

    auto traversal = client->call("simulation.archive", {{"logPath", "../escape.jsonl"}});
    ASSERT_FALSE(traversal.has_value());
    EXPECT_EQ(traversal.error().serviceCode, "path-outside-project");

    auto absolute = client->call(
        "simulation.archive", {{"logPath", (fs::temp_directory_path() / "escape.jsonl").string()}});
    ASSERT_FALSE(absolute.has_value());
    EXPECT_EQ(absolute.error().serviceCode, "path-outside-project");

    const fs::path outsideDirectory =
        fs::temp_directory_path() /
        ("vbsvc-outside-dir-" + std::to_string(fixtureCounter.fetch_add(1)));
    std::error_code directoryError;
    fs::create_directories(outsideDirectory, directoryError);
    ASSERT_FALSE(directoryError) << directoryError.message();
    const fs::path linked = service.project.root / "linked";
    std::error_code linkError;
#if defined(_WIN32)
    const std::string command = "cmd /c mklink /J \"" +
                                voyabon::platform::pathToUtf8(linked) + "\" \"" +
                                voyabon::platform::pathToUtf8(outsideDirectory) + "\" >nul";
    if (std::system(command.c_str()) != 0) {
        linkError = std::make_error_code(std::errc::operation_not_permitted);
    }
#else
    fs::create_directory_symlink(outsideDirectory, linked, linkError);
#endif
    if (!linkError) {
        auto throughLink = client->call("simulation.archive",
                                        {{"logPath", "linked/escape.jsonl"}});
        ASSERT_FALSE(throughLink.has_value());
        EXPECT_EQ(throughLink.error().serviceCode, "path-outside-project");
        std::error_code cleanup;
        fs::remove(linked, cleanup);
    }
    fs::remove_all(outsideDirectory, directoryError);

    auto missing = client->call("simulation.replayMatches", {{"logPath", "missing.jsonl"}});
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().serviceCode, "path-not-found");
    EXPECT_FALSE(fs::exists(service.project.root / ".." / "escape.jsonl"));
}

TEST(ServiceSecurity, CapsApplyToSimulationRequests) {
    TestService service("caps");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);

    auto tooMany = client->call("simulation.balance", {{"matches", 9}});
    ASSERT_FALSE(tooMany.has_value());
    EXPECT_EQ(tooMany.error().code, kRpcInvalidParams);
    EXPECT_EQ(tooMany.error().serviceCode, "out-of-range");

    auto matchup = client->call("simulation.matchup", {{"maxMatches", 9}});
    ASSERT_FALSE(matchup.has_value());
    EXPECT_EQ(matchup.error().serviceCode, "out-of-range");
}

TEST(ServiceSecurity, SocketPermissionsAndOversizedFrames) {
    TestService service("frames");
    service.options.maxMessageBytes = 256;
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());

#if defined(_WIN32)
    {
        std::string reason;
        EXPECT_TRUE(voyabon::test::isOwnerOnlyAcl(service.options.socketPath, false, reason))
            << reason;
    }
#else
    const auto permissions = fs::status(service.options.socketPath).permissions();
    EXPECT_EQ(permissions & fs::perms::group_all, fs::perms::none);
    EXPECT_EQ(permissions & fs::perms::others_all, fs::perms::none);
#endif

    auto fd = connectRawUnix(service.options.socketPath);
    ASSERT_NE(fd, nullptr);
    const std::string huge = std::string(600, 'a') + "\n";
    ASSERT_TRUE(sendRaw(*fd, huge));
    const std::string response = readRawLine(*fd);
    EXPECT_NE(response.find("message-too-large"), std::string::npos);
    fd->close();

    fd = connectRawUnix(service.options.socketPath);
    ASSERT_NE(fd, nullptr);
    const std::string malformed = "{not-json}\n";
    ASSERT_TRUE(sendRaw(*fd, malformed));
    EXPECT_NE(readRawLine(*fd).find("parse-error"), std::string::npos);
    fd->close();

    fd = connectRawUnix(service.options.socketPath);
    ASSERT_NE(fd, nullptr);
    const std::string unauth =
        R"({"jsonrpc":"2.0","id":1,"method":"card.list","params":{}})" "\n";
    ASSERT_TRUE(sendRaw(*fd, unauth));
    EXPECT_NE(readRawLine(*fd).find("handshake-required"), std::string::npos);
    fd->close();
}

TEST(ServiceSecurity, AuditIsAppendOnlyAndNeverContainsSecrets) {
    TestService service("audit-security");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(client->call("card.list").has_value());
    auto denied = client->call("service.shutdown");
    ASSERT_TRUE(denied.has_value());  // admin can shut down; audit then has an allowed record

    const auto lines = readAuditLines(service.options.auditPath);
    ASSERT_GE(lines.size(), 3u);
    std::uint64_t previous = 0;
    for (const auto& line : lines) {
        const auto sequence = line.at("seq").get<std::uint64_t>();
        EXPECT_GT(sequence, previous);
        previous = sequence;
        EXPECT_TRUE(line.contains("client"));
        EXPECT_EQ(line.value("client", ""), "security-test");
        EXPECT_TRUE(line.contains("required_scopes"));
        EXPECT_FALSE(line.dump().find(token.secret) != std::string::npos);
        EXPECT_EQ(line.dump().find("vbt_"), std::string::npos);
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    EXPECT_FALSE(service.server->running());
}

TEST(ServiceSecurity, ReopenedAuditContinuesSequenceAcrossServiceRestart) {
    TestService service("audit-restart");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto firstClient = connectClient(service, token);
    ASSERT_NE(firstClient, nullptr);
    ASSERT_TRUE(firstClient->call("card.list").has_value());
    firstClient->close();
    service.server->stop();

    ASSERT_TRUE(service.start().has_value());
    auto secondClient = connectClient(service, token);
    ASSERT_NE(secondClient, nullptr);
    ASSERT_TRUE(secondClient->call("card.list").has_value());
    secondClient->close();

    const auto lines = readAuditLines(service.options.auditPath);
    ASSERT_GE(lines.size(), 4u);
    std::uint64_t previous = 0;
    for (const auto& line : lines) {
        const auto sequence = line.at("seq").get<std::uint64_t>();
        EXPECT_GT(sequence, previous);
        previous = sequence;
    }
}

TEST(ServiceSecurity, ConcurrentHelloAndRevokePreservesRevocation) {
    TestService service("hello-revoke");
    const auto admin = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());

    for (int iteration = 0; iteration < 8; ++iteration) {
        auto creator = TokenStore::load(service.project.root, service.options.stateDir);
        ASSERT_TRUE(creator.has_value()) << creator.error().message;
        auto token = creator->create("race-" + std::to_string(iteration), {Scope::Read},
                                     ApprovalMode::Auto);
        ASSERT_TRUE(token.has_value()) << token.error().message;

        std::thread hello([&] {
            Client client(service.clientOptions());
            if (!client.connect().has_value()) return;
            (void)client.hello(token->secret, "race");
            client.close();
        });
        auto revoker = TokenStore::load(service.project.root, service.options.stateDir);
        ASSERT_TRUE(revoker.has_value()) << revoker.error().message;
        auto revoked = revoker->revoke(token->id);
        ASSERT_TRUE(revoked.has_value()) << revoked.error().message;
        hello.join();

        auto finalStore = TokenStore::load(service.project.root, service.options.stateDir);
        ASSERT_TRUE(finalStore.has_value()) << finalStore.error().message;
        auto stored = finalStore->find(token->id);
        ASSERT_TRUE(stored.has_value());
        EXPECT_TRUE(stored->revoked) << "iteration " << iteration;
        Client denied(service.clientOptions());
        ASSERT_TRUE(denied.connect().has_value());
        auto afterRevoke = denied.hello(token->secret, "after-revoke");
        EXPECT_FALSE(afterRevoke.has_value());
    }
    (void)admin;
}

TEST(ServiceSecurity, ProjectReadRejectsIntermediateSymlinkEscape) {
    TestService service("project-symlink");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);

    const fs::path outside = fs::temp_directory_path() /
                             ("vbsvc-outside-assets-" +
                              std::to_string(fixtureCounter.fetch_add(1)));
    std::error_code error;
    fs::create_directories(outside, error);
    ASSERT_FALSE(error) << error.message();
    writeFile(outside / "secret.json", "{\"secret\":true}\n");
    const fs::path linked = service.project.root / "assets";
    std::error_code linkError;
#if defined(_WIN32)
    const std::string command = "cmd /c mklink /J \"" +
                                voyabon::platform::pathToUtf8(linked) + "\" \"" +
                                voyabon::platform::pathToUtf8(outside) + "\" >nul";
    if (std::system(command.c_str()) != 0) {
        linkError = std::make_error_code(std::errc::operation_not_permitted);
    }
#else
    fs::create_directory_symlink(outside, linked, linkError);
#endif
    if (!linkError) {
        auto read = client->call("project.read", {{"path", "assets/secret.json"}});
        ASSERT_FALSE(read.has_value());
        EXPECT_EQ(read.error().code, kRpcPathDenied);
        EXPECT_EQ(read.error().serviceCode, "project-document-symlink");
        auto diff =
            client->call("project.diff", {{"left", "assets/secret.json"},
                                          {"right", "cards/spark.json"}});
        ASSERT_FALSE(diff.has_value());
        EXPECT_EQ(diff.error().serviceCode, "project-document-symlink");
        std::error_code cleanup;
        fs::remove(linked, cleanup);
    }
    fs::remove_all(outside, error);
}

TEST(ServiceSecurity, MalformedTokenStoreFailsClosed) {
    TestService service("bad-store");
    const auto storePath = TokenStore::defaultPath(service.project.root, service.options.stateDir);
    fs::create_directories(storePath.parent_path());
    writeFile(storePath, "{ this is not json");
    auto started = service.start();
    ASSERT_FALSE(started.has_value());
    EXPECT_EQ(started.error().serviceCode, "token-store-invalid");
}

TEST(ServiceSecurity, ClientRequestDeadlineReturnsStructuredTimeout) {
    TempProject project("client-timeout");
    const fs::path socketPath = project.root / "stall.sock";
    auto listener = voyabon::platform::LocalSocket::listen(socketPath);
    ASSERT_TRUE(listener.has_value()) << listener.error().message;
    std::thread server([&] {
        auto connection = listener->accept();
        if (!connection.has_value()) return;
        std::array<std::uint8_t, 2048> chunk{};
        (void)connection->receive(chunk);
        std::this_thread::sleep_for(std::chrono::milliseconds(700));
        connection->close();
    });

    ClientOptions options;
    options.socketPath = socketPath;
    options.requestTimeoutMs = 200;
    Client client(options);
    ASSERT_TRUE(client.connect().has_value());
    const auto start = std::chrono::steady_clock::now();
    auto hello = client.hello("vbt_" + std::string(64, '0'), "timeout-test");
    const auto elapsed = std::chrono::steady_clock::now() - start;
    ASSERT_FALSE(hello.has_value());
    EXPECT_EQ(hello.error().serviceCode, "request-timeout");
    EXPECT_LT(elapsed, std::chrono::milliseconds(1500));
    EXPECT_FALSE(client.connected());

    server.join();
    listener->close();
}

TEST(ServiceSecurity, AuthenticatedIdleConnectionsCloseAndFreeSlots) {
    TestService service("idle-timeout");
    service.options.maxConnections = 2;
    service.options.connectionIdleTimeoutMs = 150;
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());

    auto raw = connectRawUnix(service.options.socketPath);
    ASSERT_NE(raw, nullptr);
    const std::string helloLine =
        nlohmann::json{{"jsonrpc", "2.0"},
                       {"id", 1},
                       {"method", "service.hello"},
                       {"params",
                        {{"token", token.secret},
                         {"client", {{"name", "idle-raw"}, {"version", "1.0.0"}}}}}}
            .dump() +
        "\n";
    ASSERT_TRUE(sendRaw(*raw, helloLine));
    const std::string response = readRawLine(*raw);
    ASSERT_FALSE(response.empty());
    auto parsed = nlohmann::json::parse(response);
    EXPECT_TRUE(parsed.contains("result"));

    auto ready = raw->waitReadable(3000);
    ASSERT_TRUE(ready.has_value());
    ASSERT_TRUE(*ready);
    std::array<std::uint8_t, 64> chunk{};
    auto eof = raw->receive(chunk);
    ASSERT_TRUE(eof.has_value());
    EXPECT_EQ(*eof, 0u);
    raw->close();

    // Fill both connection slots with authenticated clients; after the idle
    // timeout a fresh client must be accepted again.
    auto first = connectClient(service, token);
    auto second = connectClient(service, token);
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);

    std::unique_ptr<Client> fresh;
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(4000);
    while (std::chrono::steady_clock::now() < deadline) {
        auto candidate = std::make_unique<Client>(service.clientOptions());
        if (candidate->connect().has_value()) {
            auto hello = candidate->hello(token.secret, "idle-fresh");
            if (hello.has_value()) {
                fresh = std::move(candidate);
                break;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    ASSERT_NE(fresh, nullptr);
    auto status = fresh->status();
    ASSERT_TRUE(status.has_value()) << status.error().message;
}

}  // namespace

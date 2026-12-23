// voyabon-service - service-held key and sealed object API tests (Phase 6).
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include "service_test_util.hpp"
#include "vault_store.hpp"
#include "voyabon/hash.hpp"
#include "voyabon/vault.hpp"

namespace {

namespace fs = std::filesystem;
using namespace voyabon;
using namespace voyabon::service;
using namespace voyabon::service::test;

constexpr const char* kPassphrase = "correct horse battery staple";

std::unique_ptr<Client> connectClient(const TestService& service, const Token& token) {
    auto client = std::make_unique<Client>(service.clientOptions());
    auto connected = client->connect();
    EXPECT_TRUE(connected.has_value()) << connected.error().message;
    if (!connected.has_value()) return nullptr;
    auto hello = client->hello(token.secret, "vault-test", "1.0.0");
    EXPECT_TRUE(hello.has_value()) << hello.error().message;
    if (!hello.has_value()) return nullptr;
    return client;
}

std::vector<nlohmann::json> readAuditLines(const fs::path& path) {
    std::vector<nlohmann::json> records;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty()) records.push_back(nlohmann::json::parse(line));
    }
    return records;
}

bool hasMethod(const nlohmann::json& methods, const std::string& name) {
    return std::any_of(methods.begin(), methods.end(), [&](const nlohmann::json& method) {
        return method.at("name").get<std::string>() == name;
    });
}

TEST(VaultServiceManifest, ExposesVaultAndObjectMethodsWithoutDuplicatingApiMethods) {
    const auto manifest = serviceManifest();
    for (const std::string name : {"vault.status", "vault.create", "vault.unlock",
                                   "vault.recover", "vault.recovery", "vault.recoveryShamir",
                                   "vault.rotate", "vault.rotateProject", "vault.lock",
                                   "object.list", "object.read", "object.view", "object.write",
                                   "object.delete", "object.history", "object.diff",
                                   "project.list", "project.read", "project.view",
                                   "project.diff"}) {
        EXPECT_TRUE(hasMethod(manifest.at("service_methods"), name)) << name;
        EXPECT_FALSE(hasMethod(manifest.at("api_methods"), name)) << name;
    }
}

TEST(VaultServiceObjects, CreateWriteListReadDeleteAndLock) {
    TestService service("objects");
    const auto token = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);

    auto before = client->call("vault.status");
    ASSERT_TRUE(before.has_value());
    EXPECT_TRUE(before->at("locked").get<bool>());

    auto lockedRead = client->call("object.read", nlohmann::json{{"path", "notes/a.txt"}});
    ASSERT_FALSE(lockedRead.has_value());
    EXPECT_EQ(lockedRead.error().serviceCode, "vault-locked");

    auto created = client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(created.has_value()) << created.error().message;
    EXPECT_FALSE(created->at("locked").get<bool>());
    const std::string projectId = created->at("project_id").get<std::string>();
    EXPECT_EQ(projectId.rfind("proj_", 0), 0u);
    EXPECT_TRUE(detail::isValidProjectVaultId(projectId));
    EXPECT_EQ(projectId.size(), 37u);
    {
        std::ifstream projectIn(service.project.root / "project.json");
        const std::string projectText((std::istreambuf_iterator<char>(projectIn)),
                                      std::istreambuf_iterator<char>());
        const auto projectJson = nlohmann::json::parse(projectText);
        EXPECT_EQ(projectJson.at("project_id"), projectId);
    }

    const fs::path envelope = service.project.root / ".voyabon" / "key-envelope.json";
    ASSERT_TRUE(fs::is_regular_file(envelope));

    auto duplicate = client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_FALSE(duplicate.has_value());
    EXPECT_EQ(duplicate.error().serviceCode, "vault-already-initialized");

    auto written = client->call(
        "object.write", nlohmann::json{{"path", "notes/a.txt"}, {"content", "hello vault"}});
    ASSERT_TRUE(written.has_value()) << written.error().message;
    EXPECT_EQ(written->at("bytes"), 11u);
    EXPECT_EQ(written->at("version"), "v1");

    const fs::path sealed = service.project.root / ".voyabon" / "objects" / "notes" /
                            "a.txt.sealed";
    ASSERT_TRUE(fs::is_regular_file(sealed));
    std::ifstream in(sealed, std::ios::binary);
    const std::string ciphertext((std::istreambuf_iterator<char>(in)),
                                 std::istreambuf_iterator<char>());
    in.close();
    EXPECT_EQ(ciphertext.find("hello vault"), std::string::npos);

    auto listed = client->call("object.list");
    ASSERT_TRUE(listed.has_value());
    EXPECT_EQ(listed->at("count"), 1u);
    EXPECT_EQ(listed->at("objects").at(0).at("path"), "notes/a.txt");
    EXPECT_EQ(listed->at("objects").at(0).at("etag"), written->at("etag"));

    auto read = client->call("object.read", nlohmann::json{{"path", "notes/a.txt"}});
    ASSERT_TRUE(read.has_value()) << read.error().message;
    EXPECT_EQ(read->at("content"), "hello vault");
    EXPECT_EQ(read->at("etag"), written->at("etag"));

    auto mismatch = client->call("object.write", nlohmann::json{{"path", "notes/a.txt"},
                                                               {"content", "new"},
                                                               {"expectedEtag", "0xdead"}});
    ASSERT_FALSE(mismatch.has_value());
    EXPECT_EQ(mismatch.error().serviceCode, "version-mismatch");

    auto locked = client->call("vault.lock");
    ASSERT_TRUE(locked.has_value());
    auto blocked = client->call("object.read", nlohmann::json{{"path", "notes/a.txt"}});
    ASSERT_FALSE(blocked.has_value());
    EXPECT_EQ(blocked.error().serviceCode, "vault-locked");

    auto wrong = client->call("vault.unlock", nlohmann::json{{"passphrase", "wrong passphrase"}});
    EXPECT_FALSE(wrong.has_value());

    auto unlocked = client->call("vault.unlock", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(unlocked.has_value()) << unlocked.error().message;
    EXPECT_FALSE(unlocked->at("locked").get<bool>());

    auto deleted = client->call("object.delete", nlohmann::json{{"path", "notes/a.txt"}});
    ASSERT_TRUE(deleted.has_value()) << deleted.error().message;
    EXPECT_FALSE(fs::exists(sealed));
    auto after = client->call("object.list");
    ASSERT_TRUE(after.has_value());
    EXPECT_EQ(after->at("count"), 0u);
}

TEST(VaultServiceObjects, BinaryContentAndPathPolicy) {
    TestService service("binary");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(client
                    ->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());

    auto written = client->call("object.write",
                                nlohmann::json{{"path", "blobs/icon.bin"},
                                               {"contentHex", "0x00ff0a41"}});
    ASSERT_TRUE(written.has_value()) << written.error().message;
    auto read = client->call("object.read", nlohmann::json{{"path", "blobs/icon.bin"}});
    ASSERT_TRUE(read.has_value());
    EXPECT_EQ(read->at("content_hex"), "0x00ff0a41");
    EXPECT_FALSE(read->contains("content"));

    for (const std::string bad : {"../escape", "a/../b", "/absolute", "a//b", "a b"}) {
        auto rejected = client->call("object.read", nlohmann::json{{"path", bad}});
        ASSERT_FALSE(rejected.has_value()) << bad;
        EXPECT_TRUE(rejected.error().serviceCode == "invalid-object-path" ||
                    rejected.error().serviceCode == "path-outside-project") << bad;
    }

    for (const std::string badHex : {"0x0x00", "0x00zz", "0x0"}) {
        auto rejected = client->call("object.write",
                                     nlohmann::json{{"path", "blobs/bad.bin"},
                                                    {"contentHex", badHex}});
        ASSERT_FALSE(rejected.has_value()) << badHex;
        EXPECT_EQ(rejected.error().serviceCode, "invalid-content-hex") << badHex;
    }
    auto doublePrefix = client->call("object.write",
                                     nlohmann::json{{"path", "blobs/bad.bin"},
                                                    {"contentHex", "0x0x00"}});
    ASSERT_FALSE(doublePrefix.has_value());
    EXPECT_EQ(doublePrefix.error().data.value("index", -1), 0);
    auto badPair = client->call("object.write",
                                nlohmann::json{{"path", "blobs/bad.bin"},
                                               {"contentHex", "0x00zz"}});
    ASSERT_FALSE(badPair.has_value());
    EXPECT_EQ(badPair.error().data.value("index", -1), 2);
}

TEST(VaultServiceObjects, ViewProjectsCodeLikeTextSchemaAndDiagnostics) {
    TestService service("view");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(client
                    ->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());

    const nlohmann::json card{{"id", "spark"},
                              {"name", "Spark"},
                              {"cost", 1},
                              {"effects", nlohmann::json::array()}};
    auto written = client->call("object.write",
                                nlohmann::json{{"path", "cards/spark.json"},
                                               {"content", card.dump(2)}});
    ASSERT_TRUE(written.has_value()) << written.error().message;

    auto view = client->call("object.view",
                             nlohmann::json{{"path", "cards/spark.json"}});
    ASSERT_TRUE(view.has_value()) << view.error().message;
    EXPECT_EQ(view->at("schema_kind"), "card");
    EXPECT_TRUE(view->at("json").get<bool>());
    EXPECT_TRUE(view->at("diagnostics").empty());
    EXPECT_NE(view->at("text").get<std::string>().find("\"id\": \"spark\""),
              std::string::npos);
    EXPECT_EQ(nlohmann::json::parse(view->at("canonical").get<std::string>()), card);
    EXPECT_TRUE(view->at("schema").is_object());

    auto invalid = client->call(
        "object.write",
        nlohmann::json{{"path", "cards/bad.json"},
                       {"content", R"({ "id": "bad", "name": "Bad", "cost": "one" })"}});
    ASSERT_TRUE(invalid.has_value()) << invalid.error().message;
    auto badView =
        client->call("object.view", nlohmann::json{{"path", "cards/bad.json"}});
    ASSERT_TRUE(badView.has_value()) << badView.error().message;
    ASSERT_FALSE(badView->at("diagnostics").empty());
    const auto& diagnostic = badView->at("diagnostics").at(0);
    EXPECT_EQ(diagnostic.at("code"), "schema-type");
    EXPECT_EQ(diagnostic.at("path"), "/cost");
    EXPECT_GE(diagnostic.at("line").get<std::size_t>(), 1u);
    EXPECT_GE(diagnostic.at("column").get<std::size_t>(), 1u);

    auto text = client->call("object.write",
                             nlohmann::json{{"path", "notes/readme.txt"},
                                            {"content", "not json\n"}});
    ASSERT_TRUE(text.has_value());
    auto textView =
        client->call("object.view", nlohmann::json{{"path", "notes/readme.txt"}});
    ASSERT_TRUE(textView.has_value());
    EXPECT_TRUE(textView->at("textual").get<bool>());
    EXPECT_FALSE(textView->at("json").get<bool>());
    EXPECT_EQ(textView->at("text"), "not json\n");
    EXPECT_TRUE(textView->at("schema_kind").is_null());

    auto binary = client->call("object.write",
                               nlohmann::json{{"path", "blobs/data.bin"},
                                              {"contentHex", "0x00ff10"}});
    ASSERT_TRUE(binary.has_value());
    auto binaryView =
        client->call("object.view", nlohmann::json{{"path", "blobs/data.bin"}});
    ASSERT_TRUE(binaryView.has_value());
    EXPECT_FALSE(binaryView->at("textual").get<bool>());
    EXPECT_FALSE(binaryView->at("json").get<bool>());
    EXPECT_EQ(binaryView->at("content_hex"), "0x00ff10");
}

TEST(VaultServiceObjects, ScopesAndAuditRedaction) {
    TestService service("scopes");
    const auto admin = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    const auto reader = service.createToken("reader", {Scope::Read});
    ASSERT_TRUE(service.start().has_value());
    auto adminClient = connectClient(service, admin);
    auto readerClient = connectClient(service, reader);
    ASSERT_NE(adminClient, nullptr);
    ASSERT_NE(readerClient, nullptr);

    auto denied = readerClient->call("object.write", nlohmann::json{{"path", "x"},
                                                                    {"content", "y"}});
    ASSERT_FALSE(denied.has_value());
    EXPECT_EQ(denied.error().serviceCode, "missing-scope");
    EXPECT_TRUE(readerClient->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value() == false);

    ASSERT_TRUE(adminClient->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());
    auto readable = readerClient->call("vault.status");
    ASSERT_TRUE(readable.has_value());
    EXPECT_FALSE(readable->at("locked").get<bool>());

    const auto lines = readAuditLines(service.project.root / ".voyabon" / "audit.jsonl");
    const std::string emptyHash =
        core::formatHashHex(core::fnv1a64(nlohmann::json::object().dump()));
    bool foundCreate = false;
    for (const auto& line : lines) {
        if (line.at("method") == "vault.create") {
            foundCreate = true;
            EXPECT_EQ(line.at("params_hash"), emptyHash);
        }
    }
    EXPECT_TRUE(foundCreate);
}

TEST(VaultServiceObjects, QueueModeWriteRequiresApproval) {
    TestService service("approval");
    const auto admin = service.createToken("admin", service.allScopes());
    const auto agent = service.createToken("agent", {Scope::Read, Scope::Write},
                                           ApprovalMode::Queue, "agent");
    ASSERT_TRUE(service.start().has_value());
    auto adminClient = connectClient(service, admin);
    auto agentClient = connectClient(service, agent);
    ASSERT_NE(adminClient, nullptr);
    ASSERT_NE(agentClient, nullptr);
    ASSERT_TRUE(adminClient->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());

    auto queued = agentClient->call("object.write",
                                    nlohmann::json{{"path", "reviewed/a.txt"},
                                                   {"content", "approved content"}});
    ASSERT_FALSE(queued.has_value());
    EXPECT_EQ(queued.error().serviceCode, "approval-required");
    const std::string approvalId = queued.error().data.at("approval_id").get<std::string>();
    EXPECT_FALSE(approvalId.empty());
    EXPECT_EQ(queued.error().data.at("approval").at("diff").at("operation"), "object-write");

    auto before = agentClient->call("object.read", nlohmann::json{{"path", "reviewed/a.txt"}});
    EXPECT_FALSE(before.has_value());

    auto approved = adminClient->approvalApprove(approvalId);
    ASSERT_TRUE(approved.has_value()) << approved.error().message;
    auto after = adminClient->call("object.read", nlohmann::json{{"path", "reviewed/a.txt"}});
    ASSERT_TRUE(after.has_value()) << after.error().message;
    EXPECT_EQ(after->at("content"), "approved content");
}

TEST(VaultServiceObjects, HistoryAndDiffTrackRevisions) {
    TestService service("history");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());

    auto first = client->call("object.write", nlohmann::json{{"path", "notes/history.txt"},
                                                             {"content", "alpha\nbeta\n"}});
    ASSERT_TRUE(first.has_value()) << first.error().message;
    EXPECT_EQ(first->at("revision"), 1u);
    EXPECT_TRUE(first->at("current").get<bool>());

    auto second = client->call("object.write", nlohmann::json{{"path", "notes/history.txt"},
                                                              {"content",
                                                               "alpha\nbeta changed\n"}});
    ASSERT_TRUE(second.has_value()) << second.error().message;
    EXPECT_EQ(second->at("revision"), 2u);

    auto third = client->call("object.write", nlohmann::json{{"path", "notes/history.txt"},
                                                             {"content",
                                                              "alpha\nbeta changed\ngamma\n"}});
    ASSERT_TRUE(third.has_value()) << third.error().message;
    EXPECT_EQ(third->at("revision"), 3u);

    auto history = client->call("object.history", nlohmann::json{{"path", "notes/history.txt"}});
    ASSERT_TRUE(history.has_value()) << history.error().message;
    EXPECT_EQ(history->at("count"), 2u);
    ASSERT_TRUE(history->at("current").is_object());
    EXPECT_EQ(history->at("current").at("revision"), 3u);
    EXPECT_EQ(history->at("current").at("etag"), third->at("etag"));
    EXPECT_EQ(history->at("revisions").at(0).at("revision"), 2u);
    EXPECT_EQ(history->at("revisions").at(1).at("revision"), 1u);
    EXPECT_EQ(history->at("revisions").at(1).at("etag"), first->at("etag"));

    auto old = client->call("object.read", nlohmann::json{{"path", "notes/history.txt"},
                                                          {"etag", first->at("etag")}});
    ASSERT_TRUE(old.has_value()) << old.error().message;
    EXPECT_EQ(old->at("content"), "alpha\nbeta\n");
    EXPECT_EQ(old->at("revision"), 1u);
    EXPECT_FALSE(old->at("current").get<bool>());

    auto diff = client->call("object.diff", nlohmann::json{{"path", "notes/history.txt"}});
    ASSERT_TRUE(diff.has_value()) << diff.error().message;
    EXPECT_TRUE(diff->at("changed").get<bool>());
    EXPECT_TRUE(diff->at("text").get<bool>());
    EXPECT_EQ(diff->at("from").at("revision"), 2u);
    EXPECT_EQ(diff->at("to").at("revision"), 3u);
    bool foundGamma = false;
    for (const auto& line : diff->at("lines")) {
        if (line.at("op") == "add" && line.at("text") == "gamma") foundGamma = true;
    }
    EXPECT_TRUE(foundGamma);

    auto full = client->call("object.diff", nlohmann::json{{"path", "notes/history.txt"},
                                                           {"from", first->at("etag")}});
    ASSERT_TRUE(full.has_value()) << full.error().message;
    bool foundBetaRemove = false;
    bool foundBetaAdd = false;
    for (const auto& line : full->at("lines")) {
        if (line.at("op") == "remove" && line.at("text") == "beta") foundBetaRemove = true;
        if (line.at("op") == "add" && line.at("text") == "beta changed") foundBetaAdd = true;
    }
    EXPECT_TRUE(foundBetaRemove);
    EXPECT_TRUE(foundBetaAdd);

    auto missing = client->call("object.read", nlohmann::json{{"path", "notes/history.txt"},
                                                              {"etag", "0xdead"}});
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().serviceCode, "object-version-not-found");
}

TEST(VaultServiceObjects, HistoryRetentionIsBounded) {
    TestService service("history-cap");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());

    for (int revision = 1; revision <= 22; ++revision) {
        auto written = client->call(
            "object.write", nlohmann::json{{"path", "notes/many.txt"},
                                           {"content", "version " + std::to_string(revision)}});
        ASSERT_TRUE(written.has_value()) << written.error().message;
        EXPECT_EQ(written->at("revision"), static_cast<std::uint64_t>(revision));
    }

    auto history = client->call("object.history", nlohmann::json{{"path", "notes/many.txt"}});
    ASSERT_TRUE(history.has_value()) << history.error().message;
    EXPECT_EQ(history->at("count"), 20u);
    EXPECT_EQ(history->at("current").at("revision"), 22u);
    EXPECT_EQ(history->at("revisions").at(0).at("revision"), 21u);
    EXPECT_EQ(history->at("revisions").at(19).at("revision"), 2u);

    auto limited = client->call("object.history", nlohmann::json{{"path", "notes/many.txt"},
                                                                 {"limit", 3}});
    ASSERT_TRUE(limited.has_value());
    EXPECT_EQ(limited->at("count"), 3u);
    EXPECT_EQ(limited->at("revisions").at(0).at("revision"), 21u);
    EXPECT_EQ(limited->at("revisions").at(2).at("revision"), 19u);
}

TEST(VaultServiceObjects, JsonDiffReportsStructuralChanges) {
    TestService service("json-diff");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());

    ASSERT_TRUE(client
                    ->call("object.write",
                           nlohmann::json{{"path", "cards/spark.json"},
                                          {"content", R"({"id":"spark","cost":1,"tags":["a"]})"}})
                    .has_value());
    ASSERT_TRUE(client
                    ->call("object.write",
                           nlohmann::json{
                               {"path", "cards/spark.json"},
                               {"content",
                                R"({"id":"spark","cost":2,"tags":["a","b"],"name":"Spark"})"}})
                    .has_value());

    auto diff = client->call("object.diff", nlohmann::json{{"path", "cards/spark.json"}});
    ASSERT_TRUE(diff.has_value()) << diff.error().message;
    EXPECT_TRUE(diff->at("json").get<bool>());
    EXPECT_FALSE(diff->at("json_truncated").get<bool>());
    std::map<std::string, std::string> ops;
    for (const auto& change : diff->at("json_changes")) {
        ops[change.at("path").get<std::string>()] = change.at("op").get<std::string>();
    }
    EXPECT_EQ(ops["/cost"], "replace");
    EXPECT_EQ(ops["/tags/1"], "add");
    EXPECT_EQ(ops["/name"], "add");
}

TEST(VaultServiceObjects, BinaryDiffSkipsLineOutput) {
    TestService service("binary-diff");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());

    ASSERT_TRUE(client
                    ->call("object.write", nlohmann::json{{"path", "blobs/icon.bin"},
                                                          {"contentHex", "0x00ff"}})
                    .has_value());
    ASSERT_TRUE(client
                    ->call("object.write", nlohmann::json{{"path", "blobs/icon.bin"},
                                                          {"contentHex", "0x00fe"}})
                    .has_value());

    auto diff = client->call("object.diff", nlohmann::json{{"path", "blobs/icon.bin"}});
    ASSERT_TRUE(diff.has_value()) << diff.error().message;
    EXPECT_TRUE(diff->at("changed").get<bool>());
    EXPECT_FALSE(diff->at("text").get<bool>());
    EXPECT_TRUE(diff->at("binary").get<bool>());
    EXPECT_FALSE(diff->contains("lines"));
}

TEST(VaultServiceObjects, HistoryAndDiffRequireReadAndUnlockedKey) {
    TestService service("history-scope");
    const auto admin = service.createToken("admin", service.allScopes());
    const auto reader = service.createToken("reader", {Scope::Read});
    const auto writer = service.createToken("writer", {Scope::Write});
    ASSERT_TRUE(service.start().has_value());
    auto adminClient = connectClient(service, admin);
    auto readerClient = connectClient(service, reader);
    auto writerClient = connectClient(service, writer);
    ASSERT_NE(adminClient, nullptr);
    ASSERT_NE(readerClient, nullptr);
    ASSERT_NE(writerClient, nullptr);

    ASSERT_TRUE(adminClient->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());
    ASSERT_TRUE(adminClient
                    ->call("object.write", nlohmann::json{{"path", "notes/scope.txt"},
                                                          {"content", "one"}})
                    .has_value());
    auto second = adminClient->call("object.write", nlohmann::json{{"path", "notes/scope.txt"},
                                                                   {"content", "two"}});
    ASSERT_TRUE(second.has_value());
    const nlohmann::json currentEtag = second->at("etag");

    ASSERT_TRUE(adminClient->call("vault.lock").has_value());

    auto historyWhileLocked =
        readerClient->call("object.history", nlohmann::json{{"path", "notes/scope.txt"}});
    ASSERT_TRUE(historyWhileLocked.has_value()) << historyWhileLocked.error().message;
    EXPECT_EQ(historyWhileLocked->at("count"), 1u);

    auto diffWhileLocked =
        readerClient->call("object.diff", nlohmann::json{{"path", "notes/scope.txt"}});
    ASSERT_FALSE(diffWhileLocked.has_value());
    EXPECT_EQ(diffWhileLocked.error().serviceCode, "vault-locked");

    auto readWhileLocked = readerClient->call(
        "object.read", nlohmann::json{{"path", "notes/scope.txt"}, {"etag", currentEtag}});
    ASSERT_FALSE(readWhileLocked.has_value());
    EXPECT_EQ(readWhileLocked.error().serviceCode, "vault-locked");

    auto denied = writerClient->call("object.history", nlohmann::json{{"path", "notes/scope.txt"}});
    ASSERT_FALSE(denied.has_value());
    EXPECT_EQ(denied.error().serviceCode, "missing-scope");
}

TEST(VaultServiceObjects, ForceCreateShredsObjectsAndHistory) {
    TestService service("force-shred");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());
    ASSERT_TRUE(client
                    ->call("object.write", nlohmann::json{{"path", "notes/shred.txt"},
                                                          {"content", "one"}})
                    .has_value());
    ASSERT_TRUE(client
                    ->call("object.write", nlohmann::json{{"path", "notes/shred.txt"},
                                                          {"content", "two"}})
                    .has_value());

    const fs::path objects = service.project.root / ".voyabon" / "objects";
    const fs::path history = service.project.root / ".voyabon" / "history";
    ASSERT_TRUE(fs::exists(objects));
    ASSERT_TRUE(fs::exists(history));

    auto recreated = client->call("vault.create", nlohmann::json{{"passphrase", "new passphrase"},
                                                                 {"force", true}});
    ASSERT_TRUE(recreated.has_value()) << recreated.error().message;
    EXPECT_TRUE(recreated->at("objects_shredded").get<bool>());
    EXPECT_FALSE(fs::exists(objects));
    EXPECT_FALSE(fs::exists(history));

    auto listed = client->call("object.list");
    ASSERT_TRUE(listed.has_value());
    EXPECT_EQ(listed->at("count"), 0u);
}

TEST(VaultServiceObjects, DeletingParentKeepsNestedObjectHistory) {
    TestService service("nested-history");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());

    ASSERT_TRUE(client
                    ->call("object.write", nlohmann::json{{"path", "notes"}, {"content", "one"}})
                    .has_value());
    ASSERT_TRUE(client
                    ->call("object.write", nlohmann::json{{"path", "notes"}, {"content", "two"}})
                    .has_value());
    ASSERT_TRUE(client
                    ->call("object.write",
                           nlohmann::json{{"path", "notes/child"}, {"content", "child one"}})
                    .has_value());
    ASSERT_TRUE(client
                    ->call("object.write",
                           nlohmann::json{{"path", "notes/child"}, {"content", "child two"}})
                    .has_value());

    auto deleted = client->call("object.delete", nlohmann::json{{"path", "notes"}});
    ASSERT_TRUE(deleted.has_value()) << deleted.error().message;
    EXPECT_EQ(deleted->at("revisions_deleted"), 1u);

    auto child = client->call("object.read", nlohmann::json{{"path", "notes/child"}});
    ASSERT_TRUE(child.has_value()) << child.error().message;
    EXPECT_EQ(child->at("content"), "child two");
    auto childHistory =
        client->call("object.history", nlohmann::json{{"path", "notes/child"}});
    ASSERT_TRUE(childHistory.has_value()) << childHistory.error().message;
    EXPECT_EQ(childHistory->at("count"), 1u);
}

TEST(VaultServiceObjects, RotateRewrapsWithoutReencryptingObjects) {
    TestService service("rotate");
    const auto admin = service.createToken("admin", service.allScopes());
    const auto reader = service.createToken("reader", {Scope::Read});
    ASSERT_TRUE(service.start().has_value());
    auto adminClient = connectClient(service, admin);
    auto readerClient = connectClient(service, reader);
    ASSERT_NE(adminClient, nullptr);
    ASSERT_NE(readerClient, nullptr);

    auto created = adminClient->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(created.has_value()) << created.error().message;
    const nlohmann::json keyId = created->at("key_id");

    auto written = adminClient->call("object.write", nlohmann::json{{"path", "notes/rotate.txt"},
                                                                   {"content", "rotate me"}});
    ASSERT_TRUE(written.has_value()) << written.error().message;
    const nlohmann::json etag = written->at("etag");

    auto denied = readerClient->call("vault.rotate",
                                     nlohmann::json{{"passphrase", "new passphrase"}});
    ASSERT_FALSE(denied.has_value());
    EXPECT_EQ(denied.error().serviceCode, "missing-scope");

    auto rotated = adminClient->call("vault.rotate",
                                     nlohmann::json{{"passphrase", "new passphrase"}});
    ASSERT_TRUE(rotated.has_value()) << rotated.error().message;
    EXPECT_TRUE(rotated->at("rotated").get<bool>());
    EXPECT_FALSE(rotated->at("locked").get<bool>());
    EXPECT_EQ(rotated->at("key_id"), keyId);

    auto read = adminClient->call("object.read", nlohmann::json{{"path", "notes/rotate.txt"}});
    ASSERT_TRUE(read.has_value()) << read.error().message;
    EXPECT_EQ(read->at("content"), "rotate me");
    EXPECT_EQ(read->at("etag"), etag);

    ASSERT_TRUE(adminClient->call("vault.lock").has_value());
    auto oldUnlock = adminClient->call("vault.unlock", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_FALSE(oldUnlock.has_value());
    EXPECT_EQ(oldUnlock.error().serviceCode, "authentication-failed");
    auto newUnlock = adminClient->call("vault.unlock",
                                       nlohmann::json{{"passphrase", "new passphrase"}});
    ASSERT_TRUE(newUnlock.has_value()) << newUnlock.error().message;

    auto reread = adminClient->call("object.read", nlohmann::json{{"path", "notes/rotate.txt"}});
    ASSERT_TRUE(reread.has_value()) << reread.error().message;
    EXPECT_EQ(reread->at("content"), "rotate me");

    const auto lines = readAuditLines(service.project.root / ".voyabon" / "audit.jsonl");
    const std::string emptyHash =
        core::formatHashHex(core::fnv1a64(nlohmann::json::object().dump()));
    bool foundRotate = false;
    for (const auto& line : lines) {
        if (line.at("method") == "vault.rotate" && line.at("outcome") == "ok") {
            foundRotate = true;
            EXPECT_EQ(line.at("params_hash"), emptyHash);
        }
    }
    EXPECT_TRUE(foundRotate);
}

TEST(VaultServiceObjects, ProjectKeyRotationJournalRecoveryCompletesAndRollsBack) {
    TestService service("rotation-journal");
    const auto admin = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, admin);
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());
    ASSERT_TRUE(client
                    ->call("object.write", nlohmann::json{{"path", "notes/journal.txt"},
                                                          {"content", "journal payload"}})
                    .has_value());

    const fs::path root = service.project.root;
    const std::string projectId = detail::projectVaultId(root);
    const fs::path envelopePath = root / ".voyabon" / "key-envelope.json";
    const fs::path journalPath = root / ".voyabon" / "project-key-rotation.json";
    const fs::path objectPath = root / ".voyabon" / "objects" / "notes" / "journal.txt.sealed";
    const vault::ObjectContext context{projectId, "notes/journal.txt", "v1"};

    const auto readBytes = [](const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)),
                                         std::istreambuf_iterator<char>());
    };
    const auto writeBytes = [](const fs::path& path, const std::vector<std::uint8_t>& bytes) {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
    };
    const auto hex = [](std::span<const std::uint8_t> bytes) {
        static constexpr char kHex[] = "0123456789abcdef";
        std::string text = "0x";
        for (const std::uint8_t byte : bytes) {
            text.push_back(kHex[byte >> 4]);
            text.push_back(kHex[byte & 0x0f]);
        }
        return text;
    };
    const auto writeJournal = [&](const vault::KeyEnvelope& oldEnvelope,
                                  const std::array<std::uint8_t, vault::kKeyIdBytes>& oldId,
                                  const std::array<std::uint8_t, vault::kKeyIdBytes>& newId,
                                  const std::vector<std::uint8_t>& header) {
        nlohmann::json journal{
            {"files", nlohmann::json::array({nlohmann::json{
                          {"header", hex(header)},
                          {"path", "notes/journal.txt"},
                          {"store", "object"},
                          {"version", "v1"}}})},
            {"format_version", 1},
            {"new_key_id", hex(newId)},
            {"old_envelope", oldEnvelope.toJSON()},
            {"old_key_id", hex(oldId)},
            {"project_id", projectId}};
        const std::string text = journal.dump(2);
        writeBytes(journalPath, std::vector<std::uint8_t>(text.begin(), text.end()));
    };

    auto oldEnvelope = vault::readKeyEnvelopeFile(envelopePath);
    ASSERT_TRUE(oldEnvelope.has_value());
    auto oldKey = vault::unlockProjectKey(*oldEnvelope, kPassphrase);
    ASSERT_TRUE(oldKey.has_value());
    auto newKey = vault::generateProjectKey();
    ASSERT_TRUE(newKey.has_value());
    auto newEnvelope = vault::rewrapKeyEnvelope(projectId, kPassphrase, *newKey);
    ASSERT_TRUE(newEnvelope.has_value());
    auto oldBytes = readBytes(objectPath);
    auto oldHeader = vault::sealedObjectHeader(oldBytes);
    ASSERT_TRUE(oldHeader.has_value());
    auto rewrapped = vault::rewrapObject(*oldKey, *newKey, context, oldBytes);
    ASSERT_TRUE(rewrapped.has_value());
    writeBytes(objectPath, *rewrapped);
    writeJournal(*oldEnvelope, oldKey->id(), newKey->id(), *oldHeader);
    ASSERT_TRUE(vault::writeKeyEnvelopeFile(envelopePath, *newEnvelope).has_value());

    ASSERT_TRUE(client->call("vault.lock").has_value());
    auto completed = client->call("vault.unlock", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(completed.has_value()) << completed.error().message;
    EXPECT_EQ(completed->at("rotation_recovered"), "completed");
    EXPECT_FALSE(fs::exists(journalPath));
    auto afterComplete =
        client->call("object.read", nlohmann::json{{"path", "notes/journal.txt"}});
    ASSERT_TRUE(afterComplete.has_value()) << afterComplete.error().message;
    EXPECT_EQ(afterComplete->at("content"), "journal payload");

    auto currentEnvelope = vault::readKeyEnvelopeFile(envelopePath);
    ASSERT_TRUE(currentEnvelope.has_value());
    auto currentKey = vault::unlockProjectKey(*currentEnvelope, kPassphrase);
    ASSERT_TRUE(currentKey.has_value());
    auto nextKey = vault::generateProjectKey();
    ASSERT_TRUE(nextKey.has_value());
    auto currentBytes = readBytes(objectPath);
    auto currentHeader = vault::sealedObjectHeader(currentBytes);
    ASSERT_TRUE(currentHeader.has_value());
    auto rewrappedAgain = vault::rewrapObject(*currentKey, *nextKey, context, currentBytes);
    ASSERT_TRUE(rewrappedAgain.has_value());
    writeBytes(objectPath, *rewrappedAgain);
    writeJournal(*currentEnvelope, currentKey->id(), nextKey->id(), *currentHeader);

    ASSERT_TRUE(client->call("vault.lock").has_value());
    auto rolledBack = client->call("vault.unlock", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(rolledBack.has_value()) << rolledBack.error().message;
    EXPECT_EQ(rolledBack->at("rotation_recovered"), "rolled-back");
    EXPECT_FALSE(fs::exists(journalPath));
    auto afterRollback =
        client->call("object.read", nlohmann::json{{"path", "notes/journal.txt"}});
    ASSERT_TRUE(afterRollback.has_value()) << afterRollback.error().message;
    EXPECT_EQ(afterRollback->at("content"), "journal payload");
}

TEST(VaultServiceRecovery, CreateRecoverMintAndRotate) {
    TestService service("recovery");
    const auto admin = service.createToken("admin", service.allScopes());
    const auto reader = service.createToken("reader", {Scope::Read});
    ASSERT_TRUE(service.start().has_value());
    auto adminClient = connectClient(service, admin);
    auto readerClient = connectClient(service, reader);
    ASSERT_NE(adminClient, nullptr);
    ASSERT_NE(readerClient, nullptr);

    auto created = adminClient->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(created.has_value()) << created.error().message;
    EXPECT_TRUE(created->at("recovery").get<bool>());
    ASSERT_TRUE(created->contains("recovery_code"));
    const std::string recoveryCode = created->at("recovery_code").get<std::string>();
    EXPECT_EQ(recoveryCode.rfind("VYB1-", 0), 0u);

    // The code itself is never written to disk; only the wrapped key is.
    const fs::path envelope = service.project.root / ".voyabon" / "key-envelope.json";
    ASSERT_TRUE(fs::is_regular_file(envelope));
    std::ifstream in(envelope);
    const std::string envelopeText((std::istreambuf_iterator<char>(in)),
                                   std::istreambuf_iterator<char>());
    in.close();
    EXPECT_EQ(envelopeText.find(recoveryCode.substr(5)), std::string::npos);
    EXPECT_NE(envelopeText.find("\"recovery\""), std::string::npos);

    auto written =
        adminClient->call("object.write", nlohmann::json{{"path", "notes/recovery.txt"},
                                                         {"content", "survives recovery"}});
    ASSERT_TRUE(written.has_value()) << written.error().message;

    auto denied = readerClient->call("vault.recover",
                                     nlohmann::json{{"recoveryCode", recoveryCode}});
    ASSERT_FALSE(denied.has_value());
    EXPECT_EQ(denied.error().serviceCode, "missing-scope");

    ASSERT_TRUE(adminClient->call("vault.lock").has_value());
    std::string tampered = recoveryCode;
    tampered.back() = tampered.back() == 'A' ? 'B' : 'A';
    auto bad = adminClient->call("vault.recover", nlohmann::json{{"recoveryCode", tampered}});
    ASSERT_FALSE(bad.has_value());
    EXPECT_EQ(bad.error().serviceCode, "invalid-recovery-code");
    auto stillLocked = adminClient->call("vault.status");
    ASSERT_TRUE(stillLocked.has_value());
    EXPECT_TRUE(stillLocked->at("locked").get<bool>());
    auto lockedMint = adminClient->call("vault.recovery");
    ASSERT_FALSE(lockedMint.has_value());
    EXPECT_EQ(lockedMint.error().serviceCode, "vault-locked");

    auto recovered =
        adminClient->call("vault.recover", nlohmann::json{{"recoveryCode", recoveryCode}});
    ASSERT_TRUE(recovered.has_value()) << recovered.error().message;
    EXPECT_TRUE(recovered->at("recovered").get<bool>());
    EXPECT_TRUE(recovered->at("recovery_consumed").get<bool>());
    EXPECT_FALSE(recovered->at("locked").get<bool>());

    auto read = adminClient->call("object.read", nlohmann::json{{"path", "notes/recovery.txt"}});
    ASSERT_TRUE(read.has_value()) << read.error().message;
    EXPECT_EQ(read->at("content"), "survives recovery");

    // Recovery is one-time: the code and its wrap are gone after use.
    ASSERT_TRUE(adminClient->call("vault.lock").has_value());
    auto reused = adminClient->call("vault.recover",
                                    nlohmann::json{{"recoveryCode", recoveryCode}});
    ASSERT_FALSE(reused.has_value());
    EXPECT_EQ(reused.error().serviceCode, "recovery-missing");

    auto unlocked = adminClient->call("vault.unlock", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(unlocked.has_value()) << unlocked.error().message;
    auto minted = adminClient->call("vault.recovery");
    ASSERT_TRUE(minted.has_value()) << minted.error().message;
    EXPECT_TRUE(minted->at("recovery_created").get<bool>());
    ASSERT_TRUE(minted->contains("recovery_code"));
    const std::string secondCode = minted->at("recovery_code").get<std::string>();
    EXPECT_NE(secondCode, recoveryCode);

    // A passphrase rotation keeps the existing recovery wrap valid.
    auto rotated = adminClient->call("vault.rotate",
                                     nlohmann::json{{"passphrase", "rotated passphrase"}});
    ASSERT_TRUE(rotated.has_value()) << rotated.error().message;
    ASSERT_TRUE(adminClient->call("vault.lock").has_value());
    auto recoveredAfterRotate =
        adminClient->call("vault.recover", nlohmann::json{{"recoveryCode", secondCode}});
    ASSERT_TRUE(recoveredAfterRotate.has_value()) << recoveredAfterRotate.error().message;
    EXPECT_FALSE(recoveredAfterRotate->at("locked").get<bool>());

    // Minting replaces the previous code; only the newest code unlocks.
    auto reminted = adminClient->call("vault.recovery");
    ASSERT_TRUE(reminted.has_value()) << reminted.error().message;
    const std::string thirdCode = reminted->at("recovery_code").get<std::string>();
    EXPECT_NE(thirdCode, secondCode);
    ASSERT_TRUE(adminClient->call("vault.lock").has_value());
    auto replaced =
        adminClient->call("vault.recover", nlohmann::json{{"recoveryCode", secondCode}});
    ASSERT_FALSE(replaced.has_value());
    EXPECT_EQ(replaced.error().serviceCode, "authentication-failed");
    auto recoveredNewest =
        adminClient->call("vault.recover", nlohmann::json{{"recoveryCode", thirdCode}});
    ASSERT_TRUE(recoveredNewest.has_value()) << recoveredNewest.error().message;
    EXPECT_FALSE(recoveredNewest->at("locked").get<bool>());

    const auto lines = readAuditLines(service.project.root / ".voyabon" / "audit.jsonl");
    const std::string emptyHash =
        core::formatHashHex(core::fnv1a64(nlohmann::json::object().dump()));
    bool foundRecover = false;
    for (const auto& line : lines) {
        if (line.at("method") == "vault.recover" && line.at("outcome") == "ok") {
            foundRecover = true;
            EXPECT_EQ(line.at("params_hash"), emptyHash);
        }
    }
    EXPECT_TRUE(foundRecover);
}

TEST(VaultServiceRecovery, ShamirSharesCreateRecoverMintAndRotate) {
    TestService service("shamir-recovery");
    const auto admin = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, admin);
    ASSERT_NE(client, nullptr);

    auto created = client->call(
        "vault.create",
        nlohmann::json{{"passphrase", kPassphrase}, {"recoveryMode", "shares"}});
    ASSERT_TRUE(created.has_value()) << created.error().message;
    EXPECT_TRUE(created->at("recovery").get<bool>());
    EXPECT_EQ(created->at("recovery_mode"), "shares");
    EXPECT_FALSE(created->contains("recovery_code"));
    ASSERT_TRUE(created->contains("recovery_shares"));
    const auto firstShares = created->at("recovery_shares").get<std::vector<std::string>>();
    ASSERT_EQ(firstShares.size(), 3u);
    for (const auto& share : firstShares) {
        EXPECT_EQ(share.rfind("VYS1-", 0), 0u);
    }

    const fs::path envelope = service.project.root / ".voyabon" / "key-envelope.json";
    ASSERT_TRUE(fs::is_regular_file(envelope));
    std::ifstream in(envelope);
    const std::string envelopeText((std::istreambuf_iterator<char>(in)),
                                   std::istreambuf_iterator<char>());
    in.close();
    EXPECT_NE(envelopeText.find("\"shares\""), std::string::npos);
    EXPECT_NE(envelopeText.find("\"threshold\""), std::string::npos);
    EXPECT_EQ(envelopeText.find("VYS1"), std::string::npos);

    auto written =
        client->call("object.write", nlohmann::json{{"path", "notes/shamir.txt"},
                                                    {"content", "survives share recovery"}});
    ASSERT_TRUE(written.has_value()) << written.error().message;

    ASSERT_TRUE(client->call("vault.lock").has_value());
    auto single = client->call(
        "vault.recover",
        nlohmann::json{{"recoveryShares", nlohmann::json::array({firstShares[0]})}});
    ASSERT_FALSE(single.has_value());
    EXPECT_EQ(single.error().serviceCode, "recovery-shares-insufficient");
    auto duplicate = client->call(
        "vault.recover",
        nlohmann::json{{"recoveryShares",
                        nlohmann::json::array({firstShares[0], firstShares[0]})}});
    ASSERT_FALSE(duplicate.has_value());
    EXPECT_EQ(duplicate.error().serviceCode, "recovery-shares-duplicate");

    auto recovered = client->call(
        "vault.recover",
        nlohmann::json{{"recoveryShares",
                        nlohmann::json::array({firstShares[0], firstShares[2]})}});
    ASSERT_TRUE(recovered.has_value()) << recovered.error().message;
    EXPECT_TRUE(recovered->at("recovered").get<bool>());
    EXPECT_TRUE(recovered->at("recovery_consumed").get<bool>());
    EXPECT_EQ(recovered->at("recovery_mode"), "shares");
    auto read = client->call("object.read", nlohmann::json{{"path", "notes/shamir.txt"}});
    ASSERT_TRUE(read.has_value()) << read.error().message;
    EXPECT_EQ(read->at("content"), "survives share recovery");

    // Recovery is one-time: the wraps and the share set are gone after use.
    ASSERT_TRUE(client->call("vault.lock").has_value());
    auto reused = client->call(
        "vault.recover",
        nlohmann::json{{"recoveryShares",
                        nlohmann::json::array({firstShares[0], firstShares[1]})}});
    ASSERT_FALSE(reused.has_value());
    EXPECT_EQ(reused.error().serviceCode, "recovery-missing");

    auto unlocked = client->call("vault.unlock", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(unlocked.has_value()) << unlocked.error().message;
    auto minted = client->call("vault.recoveryShamir");
    ASSERT_TRUE(minted.has_value()) << minted.error().message;
    EXPECT_TRUE(minted->at("recovery_created").get<bool>());
    EXPECT_EQ(minted->at("recovery_mode"), "shares");
    ASSERT_TRUE(minted->contains("recovery_shares"));
    const auto secondShares = minted->at("recovery_shares").get<std::vector<std::string>>();
    ASSERT_EQ(secondShares.size(), 3u);
    EXPECT_NE(secondShares[0], firstShares[0]);

    // Minting replaces the previous set; the old shares no longer unlock.
    ASSERT_TRUE(client->call("vault.lock").has_value());
    auto oldShares = client->call(
        "vault.recover",
        nlohmann::json{{"recoveryShares",
                        nlohmann::json::array({firstShares[0], firstShares[1]})}});
    ASSERT_FALSE(oldShares.has_value());
    EXPECT_EQ(oldShares.error().serviceCode, "authentication-failed");
    auto recoveredNew = client->call(
        "vault.recover",
        nlohmann::json{{"recoveryShares",
                        nlohmann::json::array({secondShares[1], secondShares[2]})}});
    ASSERT_TRUE(recoveredNew.has_value()) << recoveredNew.error().message;

    // Recovery consumed the wrap; mint again so rotation has a share set to
    // preserve, then verify rotation re-mints shares instead of a code.
    auto mintedForRotation = client->call("vault.recoveryShamir");
    ASSERT_TRUE(mintedForRotation.has_value()) << mintedForRotation.error().message;
    const auto thirdShares =
        mintedForRotation->at("recovery_shares").get<std::vector<std::string>>();
    ASSERT_EQ(thirdShares.size(), 3u);

    // Project-KEK rotation keeps the share mode and mints a fresh set.
    auto rotated = client->call("vault.rotateProject",
                                nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(rotated.has_value()) << rotated.error().message;
    EXPECT_TRUE(rotated->at("project_key_rotated").get<bool>());
    EXPECT_TRUE(rotated->at("recovery_created").get<bool>());
    EXPECT_EQ(rotated->at("recovery_mode"), "shares");
    EXPECT_FALSE(rotated->contains("recovery_code"));
    ASSERT_TRUE(rotated->contains("recovery_shares"));
    const auto rotatedShares = rotated->at("recovery_shares").get<std::vector<std::string>>();
    ASSERT_EQ(rotatedShares.size(), 3u);

    ASSERT_TRUE(client->call("vault.lock").has_value());
    auto retiredShares = client->call(
        "vault.recover",
        nlohmann::json{{"recoveryShares",
                        nlohmann::json::array({thirdShares[0], thirdShares[1]})}});
    ASSERT_FALSE(retiredShares.has_value());
    EXPECT_EQ(retiredShares.error().serviceCode, "authentication-failed");
    auto recoveredRotated = client->call(
        "vault.recover",
        nlohmann::json{{"recoveryShares",
                        nlohmann::json::array({rotatedShares[0], rotatedShares[2]})}});
    ASSERT_TRUE(recoveredRotated.has_value()) << recoveredRotated.error().message;

    // Shares are erased from audit params before hashing.
    const auto lines = readAuditLines(service.project.root / ".voyabon" / "audit.jsonl");
    const std::string emptyHash =
        core::formatHashHex(core::fnv1a64(nlohmann::json::object().dump()));
    bool foundRecover = false;
    for (const auto& line : lines) {
        if (line.at("method") == "vault.recover" && line.at("outcome") == "ok") {
            foundRecover = true;
            EXPECT_EQ(line.at("params_hash"), emptyHash);
        }
    }
    EXPECT_TRUE(foundRecover);
    std::ifstream audit(service.project.root / ".voyabon" / "audit.jsonl");
    const std::string auditText((std::istreambuf_iterator<char>(audit)),
                                std::istreambuf_iterator<char>());
    EXPECT_EQ(auditText.find("VYS1"), std::string::npos);

    auto invalidMode = client->call(
        "vault.create",
        nlohmann::json{{"passphrase", kPassphrase}, {"recoveryMode", "quorum"}});
    ASSERT_FALSE(invalidMode.has_value());
    EXPECT_EQ(invalidMode.error().serviceCode, "invalid-recovery-mode");

    auto sharesWithoutRecovery = client->call(
        "vault.create",
        nlohmann::json{{"passphrase", kPassphrase},
                       {"recovery", false},
                       {"recoveryMode", "shares"}});
    ASSERT_FALSE(sharesWithoutRecovery.has_value());
    EXPECT_EQ(sharesWithoutRecovery.error().serviceCode, "invalid-recovery-mode");

    auto bothForms = client->call(
        "vault.recover",
        nlohmann::json{{"recoveryCode", "VYB1-X"},
                       {"recoveryShares", nlohmann::json::array({firstShares[0]})}});
    ASSERT_FALSE(bothForms.has_value());
    EXPECT_EQ(bothForms.error().serviceCode, "invalid-recovery-params");

    auto notAnArray = client->call(
        "vault.recover", nlohmann::json{{"recoveryShares", firstShares[0]}});
    ASSERT_FALSE(notAnArray.has_value());
    EXPECT_EQ(notAnArray.error().serviceCode, "invalid-recovery-shares");
}

TEST(VaultServiceRecovery, CreateCanOptOutOfRecovery) {
    TestService service("recovery-off");
    const auto admin = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, admin);
    ASSERT_NE(client, nullptr);

    auto created = client->call(
        "vault.create", nlohmann::json{{"passphrase", kPassphrase}, {"recovery", false}});
    ASSERT_TRUE(created.has_value()) << created.error().message;
    EXPECT_FALSE(created->at("recovery").get<bool>());
    EXPECT_FALSE(created->contains("recovery_code"));

    const fs::path envelope = service.project.root / ".voyabon" / "key-envelope.json";
    std::ifstream in(envelope);
    const std::string envelopeText((std::istreambuf_iterator<char>(in)),
                                   std::istreambuf_iterator<char>());
    in.close();
    EXPECT_EQ(envelopeText.find("\"recovery\""), std::string::npos);

    auto minted = client->call("vault.recovery");
    ASSERT_TRUE(minted.has_value()) << minted.error().message;
    EXPECT_TRUE(minted->at("recovery_created").get<bool>());
    ASSERT_TRUE(minted->contains("recovery_code"));
    EXPECT_EQ(minted->at("recovery_code").get<std::string>().rfind("VYB1-", 0), 0u);
}

TEST(VaultServiceLifecycle, IdleTimeoutLocksAndAudits) {
    TestService service("idle-lock");
    service.options.vaultIdleTimeoutMs = 400;
    const auto admin = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, admin);
    ASSERT_NE(client, nullptr);

    auto created = client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(created.has_value()) << created.error().message;
    EXPECT_FALSE(created->at("locked").get<bool>());
    EXPECT_EQ(created->at("idle_timeout_ms").get<std::uint32_t>(), 400u);
    EXPECT_TRUE(created->at("key_mlocked").is_boolean());

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    bool locked = false;
    while (std::chrono::steady_clock::now() < deadline) {
        auto status = client->call("vault.status");
        ASSERT_TRUE(status.has_value()) << status.error().message;
        if (status->at("locked").get<bool>()) {
            locked = true;
            EXPECT_EQ(status->at("last_lock_reason"), "idle");
            EXPECT_TRUE(status->at("idle_remaining_ms").is_null());
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    EXPECT_TRUE(locked);

    auto blocked = client->call("object.read", nlohmann::json{{"path", "notes/idle.txt"}});
    ASSERT_FALSE(blocked.has_value());
    EXPECT_EQ(blocked.error().serviceCode, "vault-locked");

    bool audited = false;
    const auto auditDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < auditDeadline && !audited) {
        for (const auto& line :
             readAuditLines(service.project.root / ".voyabon" / "audit.jsonl")) {
            if (line.at("method") == "vault.lock" && line.at("outcome") == "ok" &&
                line.at("error") == "idle-timeout" && line.at("client") == "service") {
                audited = true;
            }
        }
        if (!audited) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    EXPECT_TRUE(audited);
}

TEST(VaultServiceObjects, LegacyPathDerivedEnvelopeIdMigratesIntoProjectJson) {
    TempProject project("legacy-id");
    const fs::path root = project.root;
    const std::string legacyId =
        "proj_" + core::formatHashHex(core::fnv1a64(root.generic_string()));
    auto envelope = vault::createKeyEnvelope(legacyId, kPassphrase,
                                             vault::KdfParams{1, 8ull * 1024 * 1024, 1});
    ASSERT_TRUE(envelope.has_value()) << envelope.error().message;
    fs::create_directories(root / ".voyabon");
    ASSERT_TRUE(vault::writeKeyEnvelopeFile(root / ".voyabon" / "key-envelope.json", *envelope)
                    .has_value());

    auto migrated = detail::ensureProjectVaultId(root);
    ASSERT_TRUE(migrated.has_value()) << migrated.error().message;
    EXPECT_EQ(*migrated, legacyId);
    std::ifstream projectIn(root / "project.json");
    const std::string projectText((std::istreambuf_iterator<char>(projectIn)),
                                  std::istreambuf_iterator<char>());
    EXPECT_EQ(nlohmann::json::parse(projectText).at("project_id"), legacyId);

    auto second = detail::ensureProjectVaultId(root);
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(*second, legacyId);
    EXPECT_EQ(detail::projectVaultId(root), legacyId);
}

TEST(VaultServiceLifecycle, KeyUseResetsIdleCountdown) {
    TestService service("idle-refresh");
    service.options.vaultIdleTimeoutMs = 10'000;
    const auto admin = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, admin);
    ASSERT_NE(client, nullptr);

    auto created = client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(created.has_value()) << created.error().message;
    const std::int64_t first = created->at("idle_remaining_ms").get<std::int64_t>();
    EXPECT_GT(first, 5'000);

    std::this_thread::sleep_for(std::chrono::milliseconds(1'200));
    auto beforeUse = client->call("vault.status");
    ASSERT_TRUE(beforeUse.has_value()) << beforeUse.error().message;
    ASSERT_FALSE(beforeUse->at("locked").get<bool>());
    const std::int64_t second = beforeUse->at("idle_remaining_ms").get<std::int64_t>();
    EXPECT_LT(second, first - 500);

    auto written =
        client->call("object.write", nlohmann::json{{"path", "notes/activity.txt"},
                                                    {"content", "keeps the vault awake"}});
    ASSERT_TRUE(written.has_value()) << written.error().message;
    auto afterUse = client->call("vault.status");
    ASSERT_TRUE(afterUse.has_value()) << afterUse.error().message;
    const std::int64_t third = afterUse->at("idle_remaining_ms").get<std::int64_t>();
    EXPECT_GT(third, second + 500);
}

}  // namespace

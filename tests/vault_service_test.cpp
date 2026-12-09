// voyabon-service - service-held key and sealed object API tests (Phase 6).
#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "service_test_util.hpp"
#include "voyabon/hash.hpp"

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
    for (const std::string name : {"vault.status", "vault.create", "vault.unlock", "vault.lock",
                                   "object.list", "object.read", "object.write",
                                   "object.delete"}) {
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
    EXPECT_EQ(created->at("project_id").get<std::string>().rfind("proj_", 0), 0u);

    const fs::path envelope = service.project.root / ".voyabon" / "key-envelope.json";
    ASSERT_TRUE(fs::is_regular_file(envelope));

    auto duplicate = client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_FALSE(duplicate.has_value());
    EXPECT_EQ(duplicate.error().serviceCode, "vault-already-initialized");

    auto written = client->call("object.write",
                                nlohmann::json{{"path", "notes/a.txt"}, {"content", "hello vault"}});
    ASSERT_TRUE(written.has_value()) << written.error().message;
    EXPECT_EQ(written->at("bytes"), 11u);
    EXPECT_EQ(written->at("version"), "v1");

    const fs::path sealed = service.project.root / ".voyabon" / "objects" / "notes" /
                            "a.txt.sealed";
    ASSERT_TRUE(fs::is_regular_file(sealed));
    std::ifstream in(sealed, std::ios::binary);
    const std::string ciphertext((std::istreambuf_iterator<char>(in)),
                                 std::istreambuf_iterator<char>());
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
    ASSERT_TRUE(client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}}).has_value());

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

}  // namespace

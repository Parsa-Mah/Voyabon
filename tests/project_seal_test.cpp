// voyabon-service - sealed project opt-in, migration, and storage tests (Phase 6).
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "service_test_util.hpp"
#include "project_seal.hpp"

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
    auto hello = client->hello(token.secret, "seal-test", "1.0.0");
    EXPECT_TRUE(hello.has_value()) << hello.error().message;
    if (!hello.has_value()) return nullptr;
    return client;
}

std::string readFileText(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
}

void writeFileText(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
}

nlohmann::json findObject(const nlohmann::json& state, const std::string& path) {
    for (const auto& entry : state.at("objects")) {
        if (entry.at("path") == path) return entry;
    }
    return nullptr;
}

bool hasMethod(const nlohmann::json& methods, const std::string& name) {
    for (const auto& method : methods) {
        if (method.at("name") == name) return true;
    }
    return false;
}

TEST(SealedProjectManifest, MethodsAreServiceOnlyAndScoped) {
    const auto manifest = serviceManifest();
    for (const std::string name : {"project.sealStatus", "project.seal", "project.unseal"}) {
        EXPECT_TRUE(hasMethod(manifest.at("service_methods"), name)) << name;
        EXPECT_FALSE(hasMethod(manifest.at("api_methods"), name)) << name;
    }

    const auto escaped = voyabon::service::detail::parseSealedProjectManifest(
        "proj_test",
        R"({ "format_version": 1, "sealed": true, "project_id": "proj_test",
             "count": 1, "total_bytes": 1,
             "objects": [ { "path": ".voyabon/audit.jsonl", "bytes": 1,
                            "plaintext_etag": "0x1", "sealed_etag": "0x2" } ] })");
    ASSERT_FALSE(escaped.has_value());
    EXPECT_EQ(escaped.error().serviceCode, "sealed-project-manifest-invalid");
}

TEST(SealedProjectLifecycle, SealEditLockUnlockAndUnseal) {
    TestService service("seal-lifecycle");
    const auto admin = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    const auto reader = service.createToken("reader", {Scope::Read});
    ASSERT_TRUE(service.start().has_value());
    auto adminClient = connectClient(service, admin);
    auto readerClient = connectClient(service, reader);
    ASSERT_NE(adminClient, nullptr);
    ASSERT_NE(readerClient, nullptr);

    auto lockedSeal = adminClient->call("project.seal");
    ASSERT_FALSE(lockedSeal.has_value());
    EXPECT_EQ(lockedSeal.error().serviceCode, "vault-locked");

    auto denied = readerClient->call("project.seal");
    ASSERT_FALSE(denied.has_value());
    EXPECT_EQ(denied.error().serviceCode, "missing-scope");

    auto created = adminClient->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(created.has_value()) << created.error().message;

    auto status = adminClient->call("project.sealStatus");
    ASSERT_TRUE(status.has_value()) << status.error().message;
    EXPECT_FALSE(status->at("sealed").get<bool>());
    auto notSealed = adminClient->call("project.unseal");
    ASSERT_FALSE(notSealed.has_value());
    EXPECT_EQ(notSealed.error().serviceCode, "project-not-sealed");

    auto sealed = adminClient->call("project.seal");
    ASSERT_TRUE(sealed.has_value()) << sealed.error().message;
    EXPECT_TRUE(sealed->at("sealed").get<bool>());
    EXPECT_FALSE(sealed->at("refreshed").get<bool>());
    const std::uint64_t sealedCount = sealed->at("count").get<std::uint64_t>();
    EXPECT_GE(sealedCount, 7u);
    ASSERT_NE(findObject(*sealed, "cards/spark.json"), nullptr);

    const fs::path root = service.project.root;
    const fs::path sealedDirectory = root / "sealed";
    const fs::path manifestPath = sealedDirectory / "manifest.json";
    const fs::path sparkBlob = sealedDirectory / "objects" / "cards" / "spark.json.sealed";
    const fs::path worktree = root / ".voyabon" / "worktree";
    ASSERT_TRUE(fs::is_regular_file(manifestPath));
    ASSERT_TRUE(fs::is_regular_file(sparkBlob));
    EXPECT_FALSE(fs::exists(root / "project.json"));
    EXPECT_FALSE(fs::exists(root / "cards" / "spark.json"));
    EXPECT_FALSE(fs::exists(root / "decks" / "aggro.json"));
    EXPECT_TRUE(fs::is_regular_file(worktree / "project.json"));
    EXPECT_EQ(readFileText(sparkBlob).find("Spark"), std::string::npos);

    // The typed API is served from the working tree while unlocked.
    auto listed = readerClient->call("card.list");
    ASSERT_TRUE(listed.has_value()) << listed.error().message;
    EXPECT_EQ(listed->size(), 2u);
    auto inspected = adminClient->call("project.inspect");
    ASSERT_TRUE(inspected.has_value()) << inspected.error().message;
    EXPECT_TRUE(inspected->at("valid").get<bool>());

    // A write goes to the working tree and is resealed immediately.
    const nlohmann::json frost = minimalCard("frost", "Frost");
    auto createdCard = adminClient->call("card.create", nlohmann::json{{"card", frost}});
    ASSERT_TRUE(createdCard.has_value()) << createdCard.error().message;
    const fs::path frostBlob = sealedDirectory / "objects" / "cards" / "frost.json.sealed";
    ASSERT_TRUE(fs::is_regular_file(frostBlob));
    EXPECT_EQ(readFileText(frostBlob).find("Frost"), std::string::npos);
    auto afterCreate = adminClient->call("project.sealStatus");
    ASSERT_TRUE(afterCreate.has_value());
    EXPECT_EQ(afterCreate->at("count"), sealedCount + 1);
    ASSERT_NE(findObject(*afterCreate, "cards/frost.json"), nullptr);

    auto spark = adminClient->call("card.get", nlohmann::json{{"id", "spark"}});
    ASSERT_TRUE(spark.has_value()) << spark.error().message;
    nlohmann::json sparkCard = spark->at("card");
    sparkCard["name"] = "Spark Reforged";
    auto updated = adminClient->call("card.update", nlohmann::json{
                                                     {"card", sparkCard},
                                                     {"expectedEtag", spark->at("etag")}});
    ASSERT_TRUE(updated.has_value()) << updated.error().message;
    EXPECT_EQ(readFileText(sparkBlob).find("Spark Reforged"), std::string::npos);

    auto refreshed = adminClient->call("project.seal");
    ASSERT_TRUE(refreshed.has_value()) << refreshed.error().message;
    EXPECT_TRUE(refreshed->at("refreshed").get<bool>());
    EXPECT_EQ(refreshed->at("count"), sealedCount + 1);

    auto locked = adminClient->call("vault.lock");
    ASSERT_TRUE(locked.has_value()) << locked.error().message;
    EXPECT_TRUE(locked->at("worktree_removed").get<bool>());
    EXPECT_FALSE(fs::exists(worktree));

    auto lockedList = adminClient->call("card.list");
    ASSERT_FALSE(lockedList.has_value());
    EXPECT_EQ(lockedList.error().serviceCode, "vault-locked");

    auto statusWhileLocked = adminClient->call("project.sealStatus");
    ASSERT_TRUE(statusWhileLocked.has_value()) << statusWhileLocked.error().message;
    EXPECT_TRUE(statusWhileLocked->at("sealed").get<bool>());
    EXPECT_FALSE(statusWhileLocked->at("worktree_present").get<bool>());

    auto unlocked = adminClient->call("vault.unlock", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(unlocked.has_value()) << unlocked.error().message;
    EXPECT_TRUE(unlocked->at("project_sealed").get<bool>());
    EXPECT_TRUE(fs::is_regular_file(worktree / "project.json"));
    auto frostCard = adminClient->call("card.get", nlohmann::json{{"id", "frost"}});
    ASSERT_TRUE(frostCard.has_value()) << frostCard.error().message;
    EXPECT_EQ(frostCard->at("card").at("name"), "Frost");

    auto unsealed = adminClient->call("project.unseal");
    ASSERT_TRUE(unsealed.has_value()) << unsealed.error().message;
    EXPECT_FALSE(unsealed->at("sealed").get<bool>());
    EXPECT_TRUE(unsealed->at("unsealed").get<bool>());
    EXPECT_EQ(unsealed->at("restored_objects"), sealedCount + 1);
    EXPECT_TRUE(fs::is_regular_file(root / "project.json"));
    EXPECT_TRUE(fs::is_regular_file(root / "cards" / "frost.json"));
    EXPECT_TRUE(fs::is_regular_file(root / "decks" / "aggro.json"));
    EXPECT_TRUE(fs::is_regular_file(root / "cards" / "spark.json"));
    EXPECT_FALSE(fs::exists(sealedDirectory));
    EXPECT_FALSE(fs::exists(worktree));
    EXPECT_NE(readFileText(root / "cards" / "spark.json").find("Spark Reforged"),
              std::string::npos);

    auto listedAgain = adminClient->call("card.list");
    ASSERT_TRUE(listedAgain.has_value()) << listedAgain.error().message;
    EXPECT_EQ(listedAgain->size(), 3u);
}

TEST(SealedProjectLifecycle, QueueModeWriteIsPreviewedAndResealedAfterApproval) {
    TestService service("seal-approval");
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
    ASSERT_TRUE(adminClient->call("project.seal").has_value());

    const nlohmann::json queuedCard = minimalCard("queued", "Queued");
    auto queued = agentClient->call("card.create", nlohmann::json{{"card", queuedCard}});
    ASSERT_FALSE(queued.has_value());
    EXPECT_EQ(queued.error().serviceCode, "approval-required");
    const std::string approvalId = queued.error().data.at("approval_id").get<std::string>();
    ASSERT_FALSE(approvalId.empty());
    EXPECT_EQ(queued.error().data.at("approval").at("diff").at("target").get<std::string>(),
              "cards/queued.json");

    auto approved = adminClient->call("approval.approve", nlohmann::json{{"id", approvalId}});
    ASSERT_TRUE(approved.has_value()) << approved.error().message;
    EXPECT_TRUE(approved->at("approval").at("error").is_null());

    const fs::path blob = service.project.root / "sealed" / "objects" / "cards" /
                          "queued.json.sealed";
    ASSERT_TRUE(fs::is_regular_file(blob));
    EXPECT_EQ(readFileText(blob).find("Queued"), std::string::npos);
    auto listed = agentClient->call("card.list");
    ASSERT_TRUE(listed.has_value()) << listed.error().message;
    bool found = false;
    for (const auto& entry : *listed) {
        if (entry.at("card").at("id") == "queued") found = true;
    }
    EXPECT_TRUE(found);
}

TEST(SealedProjectLifecycle, TamperedCiphertextBlocksUnlockAndUnseal) {
    TestService service("seal-tamper");
    const auto admin = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, admin);
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());
    ASSERT_TRUE(client->call("project.seal").has_value());

    const fs::path blob = service.project.root / "sealed" / "objects" / "cards" /
                          "spark.json.sealed";
    ASSERT_TRUE(fs::is_regular_file(blob));
    const std::string original = readFileText(blob);
    ASSERT_GT(original.size(), 64u);

    ASSERT_TRUE(client->call("vault.lock").has_value());
    std::string tampered = original;
    tampered[tampered.size() / 2] = static_cast<char>(tampered[tampered.size() / 2] ^ 0x01);
    writeFileText(blob, tampered);

    auto failedUnlock = client->call("vault.unlock", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_FALSE(failedUnlock.has_value());
    EXPECT_EQ(failedUnlock.error().serviceCode, "sealed-project-hash-mismatch");
    auto status = client->call("vault.status");
    ASSERT_TRUE(status.has_value());
    EXPECT_TRUE(status->at("locked").get<bool>());

    writeFileText(blob, original);
    auto unlocked = client->call("vault.unlock", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(unlocked.has_value()) << unlocked.error().message;
    ASSERT_TRUE(fs::is_regular_file(service.project.root / ".voyabon" / "worktree" /
                                    "project.json"));

    // Tampering with the live store is detected before any plaintext is restored.
    tampered = original;
    tampered[tampered.size() / 2] = static_cast<char>(tampered[tampered.size() / 2] ^ 0x01);
    writeFileText(blob, tampered);
    auto failedUnseal = client->call("project.unseal");
    ASSERT_FALSE(failedUnseal.has_value());
    EXPECT_EQ(failedUnseal.error().serviceCode, "sealed-project-hash-mismatch");
    EXPECT_FALSE(fs::exists(service.project.root / "project.json"));
    EXPECT_TRUE(fs::is_regular_file(service.project.root / "sealed" / "manifest.json"));

    writeFileText(blob, original);
    auto unsealed = client->call("project.unseal");
    ASSERT_TRUE(unsealed.has_value()) << unsealed.error().message;
    EXPECT_TRUE(fs::is_regular_file(service.project.root / "cards" / "spark.json"));
}

TEST(SealedProjectLifecycle, VaultCreateIsRefusedWhileSealed) {
    TestService service("seal-rekey");
    const auto admin = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, admin);
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());
    ASSERT_TRUE(client->call("project.seal").has_value());

    auto refused = client->call("vault.create", nlohmann::json{{"passphrase", "another"},
                                                              {"force", true}});
    ASSERT_FALSE(refused.has_value());
    EXPECT_EQ(refused.error().serviceCode, "project-sealed");
    EXPECT_EQ(refused.error().data.at("hint"), "project.unseal");
}

TEST(SealedProjectLifecycle, IdleLockRemovesWorktree) {
    TestService service("seal-idle");
    service.options.vaultIdleTimeoutMs = 400;
    const auto admin = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, admin);
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());
    ASSERT_TRUE(client->call("project.seal").has_value());
    const fs::path worktree = service.project.root / ".voyabon" / "worktree";
    ASSERT_TRUE(fs::is_directory(worktree));

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    bool locked = false;
    while (std::chrono::steady_clock::now() < deadline) {
        auto status = client->call("vault.status");
        ASSERT_TRUE(status.has_value()) << status.error().message;
        if (status->at("locked").get<bool>()) {
            locked = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    ASSERT_TRUE(locked);
    EXPECT_FALSE(fs::exists(worktree));

    auto blocked = client->call("card.list");
    ASSERT_FALSE(blocked.has_value());
    EXPECT_EQ(blocked.error().serviceCode, "vault-locked");

    auto unlocked = client->call("vault.unlock", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(unlocked.has_value()) << unlocked.error().message;
    EXPECT_TRUE(fs::is_directory(worktree));
}

TEST(SealedProjectLifecycle, StartupRemovesStaleWorktree) {
    TestService service("seal-startup");
    const fs::path worktree = service.project.root / ".voyabon" / "worktree";
    fs::create_directories(worktree);
    writeFileText(worktree / "project.json", R"({ "name": "stale", "version": "0.1.0" })");
    ASSERT_TRUE(service.start().has_value());
    EXPECT_FALSE(fs::exists(worktree));
}

}  // namespace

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
#include "vault_store.hpp"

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

struct RunningService {
    std::unique_ptr<Server> server;
    std::unique_ptr<Client> client;
};

RunningService startRunningService(const fs::path& projectRoot, const fs::path& stateDir,
                                   const fs::path& socketPath) {
    ServiceOptions options;
    options.projectPath = projectRoot;
    options.socketPath = socketPath;
    options.stateDir = stateDir;
    options.auditPath = projectRoot / ".voyabon" / "audit.jsonl";
    options.maxSimulationMatches = 8;
    auto store = TokenStore::load(projectRoot, stateDir);
    EXPECT_TRUE(store.has_value()) << (store.has_value() ? "" : store.error().message);
    Token token;
    if (store.has_value()) {
        auto created = store->create(
            "admin", {Scope::Read, Scope::Write, Scope::Simulate, Scope::Admin},
            ApprovalMode::Auto, "admin");
        EXPECT_TRUE(created.has_value()) << (created.has_value() ? "" : created.error().message);
        if (created.has_value()) token = *created;
    }
    RunningService running;
    running.server = std::make_unique<Server>(options);
    auto started = running.server->start();
    EXPECT_TRUE(started.has_value()) << (started.has_value() ? "" : started.error().message);
    ClientOptions clientOptions;
    clientOptions.socketPath = socketPath;
    running.client = std::make_unique<Client>(clientOptions);
    auto connected = running.client->connect();
    EXPECT_TRUE(connected.has_value()) << (connected.has_value() ? "" : connected.error().message);
    if (connected.has_value() && !token.secret.empty()) {
        auto hello = running.client->hello(token.secret, "seal-test", "1.0.0");
        EXPECT_TRUE(hello.has_value()) << (hello.has_value() ? "" : hello.error().message);
    }
    return running;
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

    // History is content-free audit metadata and stays available while the
    // vault is locked (it does not require the sealed worktree).
    auto lockedHistory =
        adminClient->call("project.history", nlohmann::json{{"path", "cards/spark.json"}});
    ASSERT_TRUE(lockedHistory.has_value()) << lockedHistory.error().message;
    EXPECT_TRUE(lockedHistory->at("present").get<bool>());
    EXPECT_GE(lockedHistory->at("count").get<std::size_t>(), 1u);
    EXPECT_FALSE(fs::exists(worktree));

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

TEST(SealedProjectLifecycle, ListReadViewAndDiffProjectDocuments) {
    TestService service("project-documents");
    const auto admin = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, admin);
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(client
                    ->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}})
                    .has_value());

    auto beforeSeal = client->call("project.list");
    ASSERT_TRUE(beforeSeal.has_value()) << beforeSeal.error().message;
    EXPECT_FALSE(beforeSeal->at("sealed").get<bool>());
    EXPECT_GE(beforeSeal->at("count").get<std::uint64_t>(), 7u);

    auto sealed = client->call("project.seal");
    ASSERT_TRUE(sealed.has_value()) << sealed.error().message;

    auto listed = client->call("project.list");
    ASSERT_TRUE(listed.has_value()) << listed.error().message;
    EXPECT_TRUE(listed->at("sealed").get<bool>());
    const auto spark = findObject(*listed, "cards/spark.json");
    ASSERT_FALSE(spark.is_null());
    EXPECT_GT(spark.at("bytes").get<std::uint64_t>(), 0u);

    auto read = client->call("project.read",
                             nlohmann::json{{"path", "cards/spark.json"}});
    ASSERT_TRUE(read.has_value()) << read.error().message;
    EXPECT_TRUE(read->at("sealed").get<bool>());
    EXPECT_NE(read->at("content").get<std::string>().find("\"spark\""),
              std::string::npos);

    auto firstChunk = client->call("project.read",
                                   nlohmann::json{{"path", "cards/spark.json"},
                                                  {"offset", 0},
                                                  {"length", 16}});
    ASSERT_TRUE(firstChunk.has_value()) << firstChunk.error().message;
    EXPECT_EQ(firstChunk->at("length"), 16u);
    EXPECT_FALSE(firstChunk->at("eof").get<bool>());
    EXPECT_TRUE(firstChunk->at("content_hex").get<std::string>().starts_with("0x"));
    auto lastChunk = client->call("project.read",
                                  nlohmann::json{{"path", "cards/spark.json"},
                                                 {"offset", 16},
                                                 {"length", 1u << 20}});
    ASSERT_TRUE(lastChunk.has_value()) << lastChunk.error().message;
    EXPECT_TRUE(lastChunk->at("eof").get<bool>());
    EXPECT_EQ(lastChunk->at("offset"), 16u);

    auto view = client->call("project.view",
                             nlohmann::json{{"path", "cards/spark.json"}});
    ASSERT_TRUE(view.has_value()) << view.error().message;
    EXPECT_TRUE(view->at("sealed").get<bool>());
    EXPECT_EQ(view->at("schema_kind"), "card");
    EXPECT_TRUE(view->at("diagnostics").empty());

    auto diff = client->call("project.diff", nlohmann::json{{"left", "cards/spark.json"},
                                                            {"right", "cards/mend.json"}});
    ASSERT_TRUE(diff.has_value()) << diff.error().message;
    EXPECT_TRUE(diff->at("changed").get<bool>());
    EXPECT_TRUE(diff->at("text").get<bool>());
    EXPECT_FALSE(diff->at("lines").empty());

    auto missing = client->call("project.read",
                                nlohmann::json{{"path", "notes/not-sealed.txt"}});
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().serviceCode, "project-document-not-found");
}

TEST(SealedProjectLifecycle, ProjectKeyRotationRewrapsObjectsAndManifest) {
    TestService service("project-rotation");
    const auto admin = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, admin);
    ASSERT_NE(client, nullptr);

    auto created = client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(created.has_value()) << created.error().message;
    ASSERT_TRUE(created->contains("recovery_code"));
    const std::string oldRecovery = created->at("recovery_code").get<std::string>();

    auto written = client->call(
        "object.write", nlohmann::json{{"path", "notes/rotation.txt"},
                                       {"content", "rotate me"}});
    ASSERT_TRUE(written.has_value()) << written.error().message;

    auto sealed = client->call("project.seal");
    ASSERT_TRUE(sealed.has_value()) << sealed.error().message;
    const auto beforeSpark = findObject(*sealed, "cards/spark.json");
    ASSERT_FALSE(beforeSpark.is_null());
    const std::string beforeSealedEtag = beforeSpark.at("sealed_etag").get<std::string>();

    auto wrong = client->call("vault.rotateProject",
                              nlohmann::json{{"passphrase", "wrong passphrase"}});
    ASSERT_FALSE(wrong.has_value());
    EXPECT_EQ(wrong.error().serviceCode, "authentication-failed");

    auto rotated = client->call("vault.rotateProject",
                                nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(rotated.has_value()) << rotated.error().message;
    EXPECT_TRUE(rotated->at("project_key_rotated").get<bool>());
    EXPECT_TRUE(rotated->at("recovery_created").get<bool>());
    EXPECT_GE(rotated->at("objects_rotated").get<std::uint64_t>(), 1u);
    EXPECT_GE(rotated->at("sealed_objects_rotated").get<std::uint64_t>(), 7u);
    ASSERT_TRUE(rotated->contains("recovery_code"));
    const std::string newRecovery = rotated->at("recovery_code").get<std::string>();

    auto objectRead = client->call("object.read",
                                   nlohmann::json{{"path", "notes/rotation.txt"}});
    ASSERT_TRUE(objectRead.has_value()) << objectRead.error().message;
    EXPECT_EQ(objectRead->at("content"), "rotate me");

    auto projectRead =
        client->call("project.read", nlohmann::json{{"path", "cards/spark.json"}});
    ASSERT_TRUE(projectRead.has_value()) << projectRead.error().message;
    EXPECT_NE(projectRead->at("content").get<std::string>().find("\"spark\""),
              std::string::npos);

    auto status = client->call("project.sealStatus");
    ASSERT_TRUE(status.has_value()) << status.error().message;
    const auto afterSpark = findObject(*status, "cards/spark.json");
    ASSERT_FALSE(afterSpark.is_null());
    EXPECT_NE(afterSpark.at("sealed_etag").get<std::string>(), beforeSealedEtag);
    EXPECT_EQ(afterSpark.at("plaintext_etag"), beforeSpark.at("plaintext_etag"));

    auto locked = client->call("vault.lock");
    ASSERT_TRUE(locked.has_value());
    auto oldUnlock =
        client->call("vault.unlock", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(oldUnlock.has_value()) << oldUnlock.error().message;

    // The old recovery code belonged to the retired project KEK.
    auto lockedAgain = client->call("vault.lock");
    ASSERT_TRUE(lockedAgain.has_value());
    auto oldCode = client->call("vault.recover",
                                nlohmann::json{{"recoveryCode", oldRecovery}});
    ASSERT_FALSE(oldCode.has_value());
    auto newCode = client->call("vault.recover",
                                nlohmann::json{{"recoveryCode", newRecovery}});
    ASSERT_TRUE(newCode.has_value()) << newCode.error().message;
    EXPECT_TRUE(newCode->at("recovered").get<bool>());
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

TEST(SealedProjectLifecycle, PersistentProjectIdSurvivesMoveCloneAndV1Manifest) {
    static int portableCounter = 0;
    const fs::path base = fs::temp_directory_path() /
                          ("voyabon-seal-portable-" + std::to_string(++portableCounter));
    std::error_code cleanupError;
    fs::remove_all(base, cleanupError);
    fs::create_directories(base);

    TempProject project("seal-portable");
    const fs::path originalRoot = project.root;
    auto initial =
        startRunningService(originalRoot, base / "state-original", base / "svc-original.sock");
    ASSERT_NE(initial.client, nullptr);

    auto created = initial.client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(created.has_value()) << created.error().message;
    const std::string projectId = created->at("project_id").get<std::string>();
    EXPECT_TRUE(detail::isValidProjectVaultId(projectId));
    EXPECT_EQ(projectId.size(), 37u);
    EXPECT_NE(readFileText(originalRoot / "project.json")
                  .find("\"project_id\": \"" + projectId + "\""),
              std::string::npos);

    auto sealed = initial.client->call("project.seal");
    ASSERT_TRUE(sealed.has_value()) << sealed.error().message;
    EXPECT_EQ(sealed->at("project_id"), projectId);
    const std::string manifestText =
        readFileText(originalRoot / "sealed" / "manifest.json");
    EXPECT_NE(manifestText.find("\"format_version\": 2"), std::string::npos);
    EXPECT_NE(manifestText.find(projectId), std::string::npos);
    EXPECT_NE(readFileText(originalRoot / ".voyabon" / "worktree" / "project.json")
                  .find(projectId),
              std::string::npos);

    // Version 1 manifests remain readable and are upgraded on refresh.
    nlohmann::json oldManifest = nlohmann::json::parse(manifestText);
    oldManifest["format_version"] = 1;
    writeFileText(originalRoot / "sealed" / "manifest.json", oldManifest.dump(2) + "\n");
    ASSERT_TRUE(initial.client->call("vault.lock").has_value());
    auto v1Unlock = initial.client->call("vault.unlock", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(v1Unlock.has_value()) << v1Unlock.error().message;
    EXPECT_EQ(v1Unlock->at("project_id"), projectId);
    auto refreshed = initial.client->call("project.seal");
    ASSERT_TRUE(refreshed.has_value()) << refreshed.error().message;
    EXPECT_EQ(refreshed->at("format_version").get<std::uint32_t>(), 2u);
    ASSERT_TRUE(initial.client->call("vault.lock").has_value());
    initial.client.reset();
    initial.server.reset();

    // Move the sealed checkout to a different path.
    const fs::path moved = base / "moved";
    fs::rename(originalRoot, moved);
    auto movedService = startRunningService(moved, base / "state-moved", base / "svc-moved.sock");
    ASSERT_NE(movedService.client, nullptr);
    auto unlockedMoved =
        movedService.client->call("vault.unlock", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(unlockedMoved.has_value()) << unlockedMoved.error().message;
    EXPECT_EQ(unlockedMoved->at("project_id"), projectId);
    auto movedCards = movedService.client->call("card.list");
    ASSERT_TRUE(movedCards.has_value()) << movedCards.error().message;
    EXPECT_EQ(movedCards->size(), 2u);
    ASSERT_TRUE(movedService.client->call("vault.lock").has_value());
    movedService.client.reset();
    movedService.server.reset();

    // Clone/checkout at yet another path shares the same ciphertext and id.
    const fs::path clone = base / "clone";
    fs::copy(moved, clone, fs::copy_options::recursive);
    auto cloneService = startRunningService(clone, base / "state-clone", base / "svc-clone.sock");
    ASSERT_NE(cloneService.client, nullptr);
    auto unlockedClone =
        cloneService.client->call("vault.unlock", nlohmann::json{{"passphrase", kPassphrase}});
    ASSERT_TRUE(unlockedClone.has_value()) << unlockedClone.error().message;
    EXPECT_EQ(unlockedClone->at("project_id"), projectId);
    auto cloneCards = cloneService.client->call("card.list");
    ASSERT_TRUE(cloneCards.has_value()) << cloneCards.error().message;
    EXPECT_EQ(cloneCards->size(), 2u);
    auto unsealed = cloneService.client->call("project.unseal");
    ASSERT_TRUE(unsealed.has_value()) << unsealed.error().message;
    EXPECT_NE(readFileText(clone / "project.json")
                  .find("\"project_id\": \"" + projectId + "\""),
              std::string::npos);
    cloneService.client.reset();
    cloneService.server.reset();

    fs::remove_all(base, cleanupError);
}

}  // namespace

TEST(SealedProjectLifecycle, CampaignDocumentIsSealedListedReadAndViewed) {
    TestService service("project-campaign");
    writeFileText(service.project.root / "campaign.json",
                  R"({ "format_version": 1,
                       "starting_unlocks": { "cards": ["spark"], "decks": ["aggro"] },
                       "stages": [ { "id": "stage-1", "name": "Opening",
                                     "opponent_deck": "aggro" } ] })");
    const auto admin =
        service.createToken("admin", service.allScopes(), ApprovalMode::Auto, "admin");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, admin);
    ASSERT_NE(client, nullptr);
    ASSERT_TRUE(
        client->call("vault.create", nlohmann::json{{"passphrase", kPassphrase}}).has_value());

    auto beforeSeal = client->call("project.list");
    ASSERT_TRUE(beforeSeal.has_value()) << beforeSeal.error().message;
    EXPECT_FALSE(findObject(*beforeSeal, "campaign.json").is_null());

    auto readable = client->call("project.read", nlohmann::json{{"path", "campaign.json"}});
    ASSERT_TRUE(readable.has_value()) << readable.error().message;
    EXPECT_NE(readable->at("content").get<std::string>().find("stage-1"), std::string::npos);

    auto sealed = client->call("project.seal");
    ASSERT_TRUE(sealed.has_value()) << sealed.error().message;
    EXPECT_FALSE(findObject(*sealed, "campaign.json").is_null());
    EXPECT_FALSE(fs::exists(service.project.root / "campaign.json"));

    auto sealedRead = client->call("project.read", nlohmann::json{{"path", "campaign.json"}});
    ASSERT_TRUE(sealedRead.has_value()) << sealedRead.error().message;
    EXPECT_TRUE(sealedRead->at("sealed").get<bool>());
    EXPECT_NE(sealedRead->at("content").get<std::string>().find("stage-1"), std::string::npos);

    auto view = client->call("project.view", nlohmann::json{{"path", "campaign.json"}});
    ASSERT_TRUE(view.has_value()) << view.error().message;
    EXPECT_EQ(view->at("schema_kind"), "campaign");

    auto unsealed = client->call("project.unseal");
    ASSERT_TRUE(unsealed.has_value()) << unsealed.error().message;
    EXPECT_TRUE(fs::exists(service.project.root / "campaign.json"));
}

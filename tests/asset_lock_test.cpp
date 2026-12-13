// voyabon-service - binary-asset reservation tests (Phase 7.2).
#include <gtest/gtest.h>

#include <fstream>
#include <memory>
#include <string>

#include "service_test_util.hpp"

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
    auto hello = client->hello(token.secret, "lock-test", "1.0.0");
    EXPECT_TRUE(hello.has_value()) << hello.error().message;
    if (!hello.has_value()) return nullptr;
    return client;
}

std::string importAsset(Client& client, const TestService& service) {
    writeTinyPng(service.project.root / "incoming" / "tiny.png");
    auto imported = client.call("asset.import",
                                {{"source", "incoming/tiny.png"}, {"id", "tiny"}});
    EXPECT_TRUE(imported.has_value()) << imported.error().message;
    return "tiny";
}

}  // namespace

TEST(AssetLocks, AcquireStatusEnforceRelease) {
    TestService service("locks-basic");
    const auto artist = service.createToken("artist", {Scope::Read, Scope::Write},
                                            ApprovalMode::Auto, "artist");
    const auto other = service.createToken("other", {Scope::Read, Scope::Write},
                                           ApprovalMode::Auto, "designer");
    const auto admin = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(service.start().has_value());
    auto artistClient = connectClient(service, artist);
    auto otherClient = connectClient(service, other);
    auto adminClient = connectClient(service, admin);
    ASSERT_NE(artistClient, nullptr);
    ASSERT_NE(otherClient, nullptr);
    ASSERT_NE(adminClient, nullptr);

    const std::string id = importAsset(*artistClient, service);
    auto locked = artistClient->call("asset.lock", {{"id", id}, {"note", "art pass"}});
    ASSERT_TRUE(locked.has_value()) << locked.error().message;
    EXPECT_TRUE(locked->at("locked").get<bool>());
    EXPECT_EQ(locked->at("lock").at("token_id"), artist.id);
    EXPECT_EQ(locked->at("lock").at("note"), "art pass");

    auto status = otherClient->call("asset.lockStatus", {{"id", id}});
    ASSERT_TRUE(status.has_value()) << status.error().message;
    EXPECT_TRUE(status->at("locked").get<bool>());
    EXPECT_EQ(status->at("lock").at("token_id"), artist.id);
    EXPECT_FALSE(status->at("lock").at("stale").get<bool>());

    auto denied = otherClient->call("asset.update", {{"id", id}, {"license", "CC0"}});
    ASSERT_FALSE(denied.has_value());
    EXPECT_EQ(denied.error().serviceCode, "asset-locked");

    auto ownerUpdate = artistClient->call("asset.update", {{"id", id}, {"license", "CC0"}});
    ASSERT_TRUE(ownerUpdate.has_value()) << ownerUpdate.error().message;

    auto lockDenied = otherClient->call("asset.lock", {{"id", id}});
    ASSERT_FALSE(lockDenied.has_value());
    EXPECT_EQ(lockDenied.error().serviceCode, "asset-locked");

    auto unlockDenied = otherClient->call("asset.unlock", {{"id", id}});
    ASSERT_FALSE(unlockDenied.has_value());
    EXPECT_EQ(unlockDenied.error().serviceCode, "asset-lock-forbidden");

    auto broken = adminClient->call("asset.unlock", {{"id", id}, {"force", true}});
    ASSERT_TRUE(broken.has_value()) << broken.error().message;
    EXPECT_TRUE(broken->at("released").get<bool>());
    EXPECT_TRUE(broken->at("broken").get<bool>());

    auto otherUpdate = otherClient->call("asset.update", {{"id", id}, {"license", "CC-BY"}});
    ASSERT_TRUE(otherUpdate.has_value()) << otherUpdate.error().message;

    const fs::path store = service.project.root / ".voyabon" / "asset-locks.json";
    ASSERT_TRUE(fs::is_regular_file(store));
#ifndef _WIN32
    const auto permissions = fs::status(store).permissions();
    EXPECT_EQ(permissions & fs::perms::group_all, fs::perms::none);
    EXPECT_EQ(permissions & fs::perms::others_all, fs::perms::none);
#endif
    std::ifstream in(store);
    nlohmann::json persisted;
    in >> persisted;
    EXPECT_EQ(persisted.at("format_version"), 1);
    EXPECT_TRUE(persisted.at("locks").empty());
}

TEST(AssetLocks, RevokedOwnerLockIsStaleAndCanBeReplaced) {
    TestService service("locks-stale");
    const auto artist = service.createToken("artist", {Scope::Read, Scope::Write},
                                            ApprovalMode::Auto, "artist");
    const auto other = service.createToken("other", {Scope::Read, Scope::Write},
                                           ApprovalMode::Auto, "designer");
    ASSERT_TRUE(service.start().has_value());
    auto artistClient = connectClient(service, artist);
    auto otherClient = connectClient(service, other);
    ASSERT_NE(artistClient, nullptr);
    ASSERT_NE(otherClient, nullptr);

    const std::string id = importAsset(*artistClient, service);
    auto locked = artistClient->call("asset.lock", {{"id", id}});
    ASSERT_TRUE(locked.has_value()) << locked.error().message;

    auto store = TokenStore::load(service.project.root, service.options.stateDir);
    ASSERT_TRUE(store.has_value());
    ASSERT_TRUE(store->revoke(artist.id).has_value());
    ASSERT_TRUE(store->save().has_value());

    auto stale = otherClient->call("asset.lockStatus", {{"id", id}});
    ASSERT_TRUE(stale.has_value()) << stale.error().message;
    EXPECT_TRUE(stale->at("lock").at("stale").get<bool>());

    auto takeover = otherClient->call("asset.lock", {{"id", id}, {"note", "took over"}});
    ASSERT_TRUE(takeover.has_value()) << takeover.error().message;
    EXPECT_TRUE(takeover->at("stale_replaced").get<bool>());
    EXPECT_EQ(takeover->at("lock").at("token_id"), other.id);

    auto update = otherClient->call("asset.update", {{"id", id}, {"license", "CC0"}});
    ASSERT_TRUE(update.has_value()) << update.error().message;
}

TEST(AssetLocks, ApprovalExecutionUsesSubmittingTokenForLocks) {
    TestService service("locks-approval");
    const auto queued = service.createToken("agent", {Scope::Read, Scope::Write},
                                            ApprovalMode::Queue, "agent");
    const auto admin = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(service.start().has_value());
    auto queuedClient = connectClient(service, queued);
    auto adminClient = connectClient(service, admin);
    ASSERT_NE(queuedClient, nullptr);
    ASSERT_NE(adminClient, nullptr);

    const std::string id = importAsset(*adminClient, service);
    auto queuedWrite = queuedClient->call("asset.update", {{"id", id}, {"license", "CC0"}});
    ASSERT_FALSE(queuedWrite.has_value());
    ASSERT_EQ(queuedWrite.error().serviceCode, "approval-required");
    const std::string approvalId =
        queuedWrite.error().data.at("approval_id").get<std::string>();

    auto locked = queuedClient->call("asset.lock", {{"id", id}});
    ASSERT_TRUE(locked.has_value()) << locked.error().message;

    auto approved = adminClient->call("approval.approve", {{"id", approvalId}});
    ASSERT_TRUE(approved.has_value()) << approved.error().message;
    EXPECT_EQ(approved->at("approval").at("state"), "approved");

    auto asset = adminClient->call("asset.get", {{"id", id}});
    ASSERT_TRUE(asset.has_value()) << asset.error().message;
    EXPECT_EQ(asset->at("asset").at("license"), "CC0");
}

TEST(AssetLocks, QueueModeLockIsImmediateAndPreviewRejectsLockedWrites) {
    TestService service("locks-queue");
    const auto queued = service.createToken("agent", {Scope::Read, Scope::Write},
                                            ApprovalMode::Queue, "agent");
    const auto artist = service.createToken("artist", {Scope::Read, Scope::Write},
                                            ApprovalMode::Auto, "artist");
    const auto admin = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(service.start().has_value());
    auto queuedClient = connectClient(service, queued);
    auto artistClient = connectClient(service, artist);
    auto adminClient = connectClient(service, admin);
    ASSERT_NE(queuedClient, nullptr);
    ASSERT_NE(artistClient, nullptr);
    ASSERT_NE(adminClient, nullptr);

    const std::string id = importAsset(*adminClient, service);
    auto locked = queuedClient->call("asset.lock", {{"id", id}, {"note", "agent edit"}});
    ASSERT_TRUE(locked.has_value()) << locked.error().message;
    EXPECT_TRUE(locked->at("locked").get<bool>());

    auto queuedWrite = queuedClient->call("asset.update", {{"id", id}, {"license", "CC0"}});
    ASSERT_FALSE(queuedWrite.has_value());
    EXPECT_EQ(queuedWrite.error().serviceCode, "approval-required");
    const std::string approvalId =
        queuedWrite.error().data.at("approval_id").get<std::string>();
    auto rejected =
        adminClient->call("approval.reject", {{"id", approvalId}, {"reason", "test"}});
    ASSERT_TRUE(rejected.has_value()) << rejected.error().message;

    auto released = queuedClient->call("asset.unlock", {{"id", id}});
    ASSERT_TRUE(released.has_value()) << released.error().message;
    EXPECT_TRUE(released->at("released").get<bool>());

    (void)artistClient->call("asset.lock", {{"id", id}});
    auto blocked = queuedClient->call("asset.update", {{"id", id}, {"license", "CC-BY"}});
    ASSERT_FALSE(blocked.has_value());
    EXPECT_EQ(blocked.error().serviceCode, "asset-locked");

    auto approvals = adminClient->call("approval.list", {{"state", "pending"}});
    ASSERT_TRUE(approvals.has_value()) << approvals.error().message;
    EXPECT_EQ(approvals->at("pending"), 0);
}

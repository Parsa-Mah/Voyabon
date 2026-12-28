// voyabon-service - tokens, audit, manifest, dispatch, and client tests.
#include <gtest/gtest.h>

#include <algorithm>
#include <expected>
#include <fstream>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "internal.hpp"
#include "service_test_util.hpp"
#include "voyabon/api.hpp"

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
    auto hello = client->hello(token.secret, "test-client", "1.0.0");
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

}  // namespace

TEST(ServiceTokenStore, CreateListRedactRevokeAndPersist) {
    TempProject project("tokens");
    const auto stateDir = project.root / "state";
    auto store = TokenStore::load(project.root, stateDir);
    ASSERT_TRUE(store.has_value()) << store.error().message;

    auto token = store->create("reader", {Scope::Read}, ApprovalMode::Auto, "artist");
    ASSERT_TRUE(token.has_value()) << token.error().message;
    EXPECT_EQ(token->id.rfind("tok_", 0), 0u);
    EXPECT_EQ(token->secret.rfind("vbt_", 0), 0u);
    EXPECT_EQ(token->scopes.size(), 1u);
    EXPECT_TRUE(hasScope(token->scopes, Scope::Read));
    EXPECT_FALSE(hasScope(token->scopes, Scope::Write));

    const nlohmann::json publicJson = token->toJSON(false);
    EXPECT_FALSE(publicJson.contains("secret"));
    EXPECT_TRUE(token->toJSON(true).contains("secret"));

    auto reloaded = TokenStore::load(project.root, stateDir);
    ASSERT_TRUE(reloaded.has_value()) << reloaded.error().message;
    ASSERT_TRUE(reloaded->authenticate(token->secret).has_value());
    EXPECT_EQ(reloaded->tokens().size(), 1u);

    auto revoked = reloaded->revoke(token->id);
    ASSERT_TRUE(revoked.has_value()) << revoked.error().message;
    EXPECT_FALSE(reloaded->authenticate(token->secret).has_value());

    auto afterRevoke = TokenStore::load(project.root, stateDir);
    ASSERT_TRUE(afterRevoke.has_value());
    EXPECT_TRUE(afterRevoke->tokens().front().revoked);

#if defined(_WIN32)
    std::string reason;
    EXPECT_TRUE(voyabon::test::isOwnerOnlyAcl(store->path(), false, reason)) << reason;
#else
    const auto permissions = fs::status(store->path()).permissions();
    EXPECT_EQ(permissions & fs::perms::group_all, fs::perms::none);
    EXPECT_EQ(permissions & fs::perms::others_all, fs::perms::none);
#endif
}

TEST(ServiceTokenStore, StaleMarkUsedDoesNotResurrectRevokedToken) {
    TempProject project("token-race");
    const auto stateDir = project.root / "state";
    auto store = TokenStore::load(project.root, stateDir);
    ASSERT_TRUE(store.has_value()) << store.error().message;
    auto token = store->create("reader", {Scope::Read}, ApprovalMode::Auto);
    ASSERT_TRUE(token.has_value()) << token.error().message;

    auto stale = TokenStore::load(project.root, stateDir);
    ASSERT_TRUE(stale.has_value());
    auto revoker = TokenStore::load(project.root, stateDir);
    ASSERT_TRUE(revoker.has_value());
    ASSERT_TRUE(revoker->revoke(token->id).has_value());
    EXPECT_FALSE(revoker->authenticate(token->secret).has_value());

    // The stale snapshot loaded before the revoke must not save a copy with
    // revoked=false when it records lastUsedSeq.
    auto marked = stale->markUsed(token->id, 7);
    ASSERT_TRUE(marked.has_value()) << marked.error().message;

    auto finalStore = TokenStore::load(project.root, stateDir);
    ASSERT_TRUE(finalStore.has_value()) << finalStore.error().message;
    auto stored = finalStore->find(token->id);
    ASSERT_TRUE(stored.has_value());
    EXPECT_TRUE(stored->revoked);
    EXPECT_FALSE(finalStore->authenticate(token->secret).has_value());
    EXPECT_TRUE(fs::exists(store->path().string() + ".lock"));
#if !defined(_WIN32)
    const auto lockPermissions = fs::status(store->path().string() + ".lock").permissions();
    EXPECT_EQ(lockPermissions & fs::perms::group_all, fs::perms::none);
    EXPECT_EQ(lockPermissions & fs::perms::others_all, fs::perms::none);
#endif
}

TEST(ServiceTokenStore, ConcurrentMarkUsedAndRevokePreserveRevocation) {
    TempProject project("token-concurrent");
    const auto stateDir = project.root / "state";
    for (int iteration = 0; iteration < 8; ++iteration) {
        auto creator = TokenStore::load(project.root, stateDir);
        ASSERT_TRUE(creator.has_value()) << creator.error().message;
        auto token = creator->create("reader-" + std::to_string(iteration), {Scope::Read},
                                     ApprovalMode::Auto);
        ASSERT_TRUE(token.has_value()) << token.error().message;

        auto stale = TokenStore::load(project.root, stateDir);
        ASSERT_TRUE(stale.has_value());
        auto revoker = TokenStore::load(project.root, stateDir);
        ASSERT_TRUE(revoker.has_value());
        std::thread marker(
            [&] { (void)stale->markUsed(token->id, static_cast<std::uint64_t>(iteration + 1)); });
        std::thread revocation([&] { (void)revoker->revoke(token->id); });
        marker.join();
        revocation.join();

        auto finalStore = TokenStore::load(project.root, stateDir);
        ASSERT_TRUE(finalStore.has_value()) << finalStore.error().message;
        auto stored = finalStore->find(token->id);
        ASSERT_TRUE(stored.has_value());
        EXPECT_TRUE(stored->revoked) << "iteration " << iteration;
        EXPECT_FALSE(finalStore->authenticate(token->secret).has_value());
    }
}

TEST(ServiceTokenStore, RolePresetsAndScopeParsing) {
    const auto agent = RolePreset::find("agent");
    ASSERT_TRUE(agent.has_value());
    EXPECT_EQ(agent->approval, ApprovalMode::Queue);
    EXPECT_TRUE(hasScope(agent->scopes, Scope::Write));

    const auto admin = RolePreset::find("admin");
    ASSERT_TRUE(admin.has_value());
    EXPECT_TRUE(hasScope(admin->scopes, Scope::Admin));

    EXPECT_FALSE(RolePreset::find("nope").has_value());
    EXPECT_EQ(scopeNames({Scope::Admin, Scope::Read, Scope::Write}),
              (std::vector<std::string>{"read", "write", "admin"}));
    EXPECT_TRUE(scopeFromString("simulate").has_value());
    EXPECT_FALSE(scopeFromString("root").has_value());
}

TEST(ServiceAuditLog, AppendsCanonicalLinesAndContinuesSequence) {
    TempProject project("audit");
    const auto path = project.root / ".voyabon" / "audit.jsonl";

    {
        auto log = AuditLog::open(path);
        ASSERT_TRUE(log.has_value()) << log.error().message;
        AuditRecord first;
        first.client = "test";
        first.tokenId = "tok_a";
        first.tokenName = "a";
        first.method = "card.list";
        first.requiredScopes = {Scope::Read};
        first.decision = "allowed";
        first.outcome = "ok";
        first.paramsHash = "0x1";
        auto sequence = (*log)->append(first);
        ASSERT_TRUE(sequence.has_value());
        EXPECT_EQ(*sequence, 1u);
        first.method = "card.create";
        first.decision = "denied";
        first.outcome = "error";
        first.errorCode = "missing-scope";
        sequence = (*log)->append(first);
        ASSERT_TRUE(sequence.has_value());
        EXPECT_EQ(*sequence, 2u);
    }

    auto reopened = AuditLog::open(path);
    ASSERT_TRUE(reopened.has_value());
#if defined(_WIN32)
    {
        std::string reason;
        EXPECT_TRUE(voyabon::test::isOwnerOnlyAcl(path, false, reason)) << reason;
    }
#endif
    AuditRecord third;
    third.method = "service.ping";
    third.decision = "allowed";
    third.outcome = "ok";
    auto sequence = (*reopened)->append(third);
    ASSERT_TRUE(sequence.has_value());
    EXPECT_EQ(*sequence, 3u);

    const auto lines = readAuditLines(path);
    ASSERT_EQ(lines.size(), 3u);
    EXPECT_EQ(lines[0].at("seq"), 1);
    EXPECT_EQ(lines[1].at("decision"), "denied");
    EXPECT_EQ(lines[2].at("method"), "service.ping");
    for (const auto& line : lines) {
        EXPECT_FALSE(line.contains("secret"));
        EXPECT_EQ(line.at("required_scopes").is_array(), true);
    }

    const auto noNewline = project.root / ".voyabon" / "no-newline.jsonl";
    writeFile(noNewline, R"({"seq":5})");
    auto continued = AuditLog::open(noNewline);
    ASSERT_TRUE(continued.has_value()) << continued.error().message;
    AuditRecord after = third;
    after.method = "service.status";
    auto next = (*continued)->append(after);
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(*next, 6u);
    const auto continuedLines = readAuditLines(noNewline);
    ASSERT_EQ(continuedLines.size(), 2u);
    EXPECT_EQ(continuedLines[1].at("seq"), 6);
}

TEST(ServiceManifest, CoversEveryApiMethodExactlyOnce) {
    const auto manifest = serviceManifest();
    std::set<std::string> serviceNames;
    for (const auto& method : manifest.at("api_methods")) {
        const std::string name = method.at("name").get<std::string>();
        EXPECT_TRUE(serviceNames.insert(name).second) << "duplicate: " << name;
        EXPECT_TRUE(method.at("scopes").is_array());
        EXPECT_FALSE(method.at("scopes").empty());
    }

    std::set<std::string> apiNames;
    const auto api = voyabon::api::Client::describe();
    for (const auto& method : api.at("methods")) {
        apiNames.insert(method.at("name").get<std::string>());
    }
    EXPECT_EQ(serviceNames, apiNames);

    bool hasHello = false;
    for (const auto& method : manifest.at("service_methods")) {
        if (method.at("name") == "service.hello") {
            hasHello = true;
            EXPECT_TRUE(method.at("handshake").get<bool>());
        }
    }
    EXPECT_TRUE(hasHello);
    EXPECT_EQ(manifest.at("protocol_version"), kServiceProtocolVersion);
    EXPECT_EQ(manifest.at("service_version"), kServiceVersion);

    auto scopesFor = [&](const std::string& name) {
        for (const auto& method : manifest.at("api_methods")) {
            if (method.at("name") == name) {
                return method.at("scopes").get<std::vector<std::string>>();
            }
        }
        return std::vector<std::string>{};
    };
    EXPECT_EQ(scopesFor("card.create"), (std::vector<std::string>{"write"}));
    EXPECT_EQ(scopesFor("simulation.run"), (std::vector<std::string>{"simulate"}));
    EXPECT_EQ(scopesFor("simulation.archive"),
              (std::vector<std::string>{"write", "simulate"}));
    bool shutdownAdmin = false;
    for (const auto& method : manifest.at("service_methods")) {
        if (method.at("name") == "service.shutdown") {
            shutdownAdmin = method.at("scopes") == nlohmann::json::array({"admin"});
        }
    }
    EXPECT_TRUE(shutdownAdmin);
}

TEST(ServiceManifest, MetadataMatchesDispatchHandlers) {
    const auto manifest = serviceManifest();
    const auto& serviceMethods = manifest.at("service_methods");
    const auto& methods = detail::methods();
    ASSERT_EQ(serviceMethods.size(), methods.size() + 1);
    EXPECT_EQ(serviceMethods.at(0).at("name"), "service.hello");
    EXPECT_TRUE(serviceMethods.at(0).at("handshake").get<bool>());
    for (std::size_t index = 0; index < methods.size(); ++index) {
        const auto& entry = serviceMethods.at(index + 1);
        const auto& method = methods[index];
        EXPECT_EQ(entry.at("name").get<std::string>(), method.name);
        EXPECT_EQ(entry.at("scopes"), nlohmann::json(scopeNames(method.scopes))) << method.name;
        EXPECT_EQ(entry.at("description").get<std::string>(), method.description) << method.name;
        EXPECT_EQ(entry.at("handshake").get<bool>(), method.handshake) << method.name;
        EXPECT_NE(detail::findMethod(method.name), nullptr) << method.name;
    }
}

TEST(ServiceDispatch, HelloStatusCrudAndSimulation) {
    TestService service("dispatch");
    const auto token = service.createToken("admin", service.allScopes(), ApprovalMode::Auto,
                                           "admin");
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);
    EXPECT_EQ(client->tokenId(), token.id);
    EXPECT_EQ(client->project(), service.project.root.string());

    auto status = client->status();
    ASSERT_TRUE(status.has_value()) << status.error().message;
    EXPECT_EQ(status->at("tokens"), 1);
    EXPECT_EQ(status->at("protocol_version"), kServiceProtocolVersion);

    auto manifest = client->call("service.manifest");
    ASSERT_TRUE(manifest.has_value());
    EXPECT_TRUE(manifest->contains("api_methods"));

    auto ping = client->call("service.ping");
    ASSERT_TRUE(ping.has_value());
    EXPECT_TRUE(ping->at("pong").get<bool>());

    auto schema = client->call("project.schema", {{"kind", "api"}});
    ASSERT_TRUE(schema.has_value()) << schema.error().message;
    EXPECT_EQ(schema->at("api_version"), 1);

    auto inspect = client->call("project.inspect");
    ASSERT_TRUE(inspect.has_value()) << inspect.error().message;
    EXPECT_TRUE(inspect->at("valid").get<bool>());
    EXPECT_EQ(inspect->at("cards"), 2);

    auto index = client->call("project.index");
    ASSERT_TRUE(index.has_value()) << index.error().message;
    EXPECT_TRUE(index->at("ok").get<bool>()) << index->dump(2);
    EXPECT_EQ(index->at("cards").size(), 2u);
    EXPECT_EQ(index->at("decks").size(), 2u);

    auto cards = client->call("card.list");
    ASSERT_TRUE(cards.has_value());
    ASSERT_EQ(cards->size(), 2u);

    auto decks = client->call("deck.list");
    ASSERT_TRUE(decks.has_value()) << decks.error().message;
    ASSERT_EQ(decks->size(), 2u);
    auto deck = client->call("deck.get", {{"id", "aggro"}});
    ASSERT_TRUE(deck.has_value()) << deck.error().message;
    auto updatedDeck = client->call(
        "deck.update", {{"deck", deck->at("deck")}, {"expectedEtag", deck->at("etag")}});
    ASSERT_TRUE(updatedDeck.has_value()) << updatedDeck.error().message;

    auto assets = client->call("asset.list");
    ASSERT_TRUE(assets.has_value());
    EXPECT_TRUE(assets->empty());
    writeTinyPng(service.project.root / "incoming" / "tiny.png");
    auto imported =
        client->call("asset.import", {{"source", "incoming/tiny.png"}, {"id", "tiny"}});
    ASSERT_TRUE(imported.has_value()) << imported.error().message;
    EXPECT_EQ(imported->at("asset").at("id"), "tiny");
    auto asset = client->call("asset.get", {{"id", "tiny"}});
    ASSERT_TRUE(asset.has_value()) << asset.error().message;
    auto updatedAsset =
        client->call("asset.update", {{"id", "tiny"}, {"license", "CC0"}});
    ASSERT_TRUE(updatedAsset.has_value()) << updatedAsset.error().message;
    auto references = client->call("asset.references", {{"id", "tiny"}});
    ASSERT_TRUE(references.has_value());
    EXPECT_TRUE(references->empty());
    auto thumbnail = client->call("asset.thumbnail", {{"id", "tiny"}, {"maxSize", 32}});
    ASSERT_TRUE(thumbnail.has_value()) << thumbnail.error().message;
    auto reimported = client->call(
        "asset.reimport", {{"id", "tiny"}, {"source", "incoming/tiny.png"}});
    ASSERT_TRUE(reimported.has_value()) << reimported.error().message;
    ASSERT_TRUE(client->call("asset.delete", {{"id", "tiny"}}).has_value());

    auto templates = client->call("template.list");
    ASSERT_TRUE(templates.has_value());
    EXPECT_TRUE(templates->empty());
    auto createdTemplate = client->call(
        "template.create",
        {{"template",
          {{"id", "standard"},
           {"name", "Standard"},
           {"canvas", {{"width", 400}, {"height", 560}}},
           {"layers",
            nlohmann::json::array({{{"id", "title"},
                                    {"kind", "title"},
                                    {"rect", {{"x", 16}, {"y", 16}, {"width", 368},
                                              {"height", 48}}},
                                    {"text", "Card"}}})}}}});
    ASSERT_TRUE(createdTemplate.has_value()) << createdTemplate.error().message;
    auto templateList = client->call("template.list");
    ASSERT_TRUE(templateList.has_value());
    ASSERT_EQ(templateList->size(), 1u);
    auto templateGet = client->call("template.get", {{"id", "standard"}});
    ASSERT_TRUE(templateGet.has_value()) << templateGet.error().message;
    auto templateUpdate = client->call(
        "template.update", {{"template", templateGet->at("template")}});
    ASSERT_TRUE(templateUpdate.has_value()) << templateUpdate.error().message;
    ASSERT_TRUE(client->call("template.delete", {{"id", "standard"}}).has_value());

    auto checked = client->call("check.run", {{"simulate", false}});
    ASSERT_TRUE(checked.has_value()) << checked.error().message;
    EXPECT_TRUE(checked->at("ok").get<bool>());

    nlohmann::json effect{{"type", "draw"}, {"payload", {{"amount", 2}}}};
    nlohmann::json card = minimalCard("insight", "Insight");
    card["effects"] = nlohmann::json::array({effect});
    auto created = client->call("card.create", {{"card", card}});
    ASSERT_TRUE(created.has_value()) << created.error().message;
    EXPECT_EQ(created->at("card").at("id"), "insight");
    const std::string etag = created->at("etag").get<std::string>();

    auto duplicate = client->call("card.create", {{"card", card}});
    ASSERT_FALSE(duplicate.has_value());
    EXPECT_EQ(duplicate.error().code, kRpcApiError);
    EXPECT_EQ(duplicate.error().serviceCode, "duplicate-id");
    ASSERT_TRUE(duplicate.error().data.contains("errors"));
    EXPECT_EQ(duplicate.error().data.at("errors").at(0).at("code"), "duplicate-id");

    nlohmann::json changed = created->at("card");
    changed["name"] = "Insight Prime";
    auto updated = client->call("card.update", {{"card", changed}, {"expectedEtag", etag}});
    ASSERT_TRUE(updated.has_value()) << updated.error().message;
    EXPECT_EQ(updated->at("card").at("name"), "Insight Prime");

    auto added = client->call("card.addEffect",
                              {{"cardId", "insight"},
                               {"effect", {{"type", "heal"}, {"payload", {{"amount", 1}}}}}});
    ASSERT_TRUE(added.has_value()) << added.error().message;
    EXPECT_EQ(added->at("card").at("effects").size(), 2u);

    auto run = client->call("simulation.run");
    ASSERT_TRUE(run.has_value()) << run.error().message;
    EXPECT_TRUE(run->at("valid").get<bool>());

    auto balance = client->call("simulation.balance", {{"matches", 2}, {"jobs", 1}});
    ASSERT_TRUE(balance.has_value()) << balance.error().message;
    EXPECT_EQ(balance->at("matches"), 2);

    auto sensitivity = client->call("simulation.sensitivity", {{"matches", 2}, {"jobs", 1}});
    ASSERT_TRUE(sensitivity.has_value()) << sensitivity.error().message;
    EXPECT_EQ(sensitivity->at("matches_per_variant"), 2);
    EXPECT_GE(sensitivity->at("variants").get<std::uint64_t>(), 1u);

    auto matchup = client->call("simulation.matchup",
                                {{"matchesPerOrientation", 1}, {"maxMatches", 4}, {"jobs", 1}});
    ASSERT_TRUE(matchup.has_value()) << matchup.error().message;
    EXPECT_EQ(matchup->at("total_matches"), 2);

    auto archived = client->call("simulation.archive", {{"logPath", "replays/service.jsonl"}});
    ASSERT_TRUE(archived.has_value()) << archived.error().message;
    EXPECT_TRUE(archived->contains("match_id"));

    auto matches = client->call("simulation.replayMatches",
                                {{"logPath", "replays/service.jsonl"}});
    ASSERT_TRUE(matches.has_value()) << matches.error().message;
    ASSERT_EQ(matches->size(), 1u);

    auto replay = client->call("simulation.replay",
                               {{"logPath", "replays/service.jsonl"},
                                {"matchId", archived->at("match_id")},
                                {"tick", 0}});
    ASSERT_TRUE(replay.has_value()) << replay.error().message;
    EXPECT_TRUE(replay->contains("tick_count"));

    auto formatValidation = client->call("format.validateDeck", {{"deckId", "aggro"}});
    ASSERT_TRUE(formatValidation.has_value()) << formatValidation.error().message;
    EXPECT_TRUE(formatValidation->at("valid").get<bool>());
    auto preview = client->call("format.sideboardPreview", {{"deckId", "aggro"}});
    ASSERT_TRUE(preview.has_value()) << preview.error().message;
    EXPECT_EQ(preview->at("id"), "aggro");
    auto series = client->call("meta.series", {{"bestOf", 1}});
    ASSERT_TRUE(series.has_value()) << series.error().message;
    EXPECT_TRUE(series->at("valid").get<bool>());
    auto sealed = client->call("meta.sealed",
                               {{"seats", 1}, {"packsPerSeat", 1}, {"cardsPerPack", 2},
                                {"cardCopiesPerPack", 2}});
    ASSERT_TRUE(sealed.has_value()) << sealed.error().message;
    EXPECT_EQ(sealed->at("pools").size(), 1u);
    auto draft = client->call("meta.draft",
                              {{"seats", 1}, {"packsPerSeat", 1}, {"cardsPerPack", 2},
                               {"cardCopiesPerPack", 2}});
    ASSERT_TRUE(draft.has_value()) << draft.error().message;
    EXPECT_EQ(draft->at("pools").size(), 1u);
    auto limitedDeck = client->call(
        "meta.buildLimitedDeck",
        {{"pool", sealed->at("pools").at(0)}, {"deckId", "limited-service"}, {"mainDeckSize", 2}});
    ASSERT_TRUE(limitedDeck.has_value()) << limitedDeck.error().message;
    EXPECT_EQ(limitedDeck->at("cards").size(), 2u);
    auto tournament = client->call(
        "meta.tournament", {{"bestOf", 1}, {"deckIds", {"aggro", "control"}}});
    ASSERT_TRUE(tournament.has_value()) << tournament.error().message;
    EXPECT_EQ(tournament->at("matches").size(), 2u);

    auto deleted = client->call("card.delete", {{"id", "insight"}});
    ASSERT_TRUE(deleted.has_value()) << deleted.error().message;
}

TEST(ServiceDispatch, ConcurrentWritersSerializeAndRejectStaleEtag) {
    TestService service("write-race");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto setup = connectClient(service, token);
    ASSERT_NE(setup, nullptr);
    auto fetched = setup->call("card.get", {{"id", "spark"}});
    ASSERT_TRUE(fetched.has_value()) << fetched.error().message;
    const std::string baseEtag = fetched->at("etag").get<std::string>();

    auto writerA = connectClient(service, token);
    auto writerB = connectClient(service, token);
    ASSERT_NE(writerA, nullptr);
    ASSERT_NE(writerB, nullptr);
    nlohmann::json cardA = fetched->at("card");
    cardA["name"] = "Winner A";
    nlohmann::json cardB = fetched->at("card");
    cardB["name"] = "Winner B";

    std::vector<std::expected<nlohmann::json, ServiceError>> results(2);
    std::thread first([&] {
        results[0] = writerA->call("card.update", {{"card", cardA}, {"expectedEtag", baseEtag}});
    });
    std::thread second([&] {
        results[1] = writerB->call("card.update", {{"card", cardB}, {"expectedEtag", baseEtag}});
    });
    first.join();
    second.join();

    const int okCount = static_cast<int>(results[0].has_value()) +
                        static_cast<int>(results[1].has_value());
    EXPECT_EQ(okCount, 1);
    int staleCount = 0;
    for (const auto& result : results) {
        if (!result.has_value() && result.error().serviceCode == "version-mismatch") {
            ++staleCount;
        }
    }
    EXPECT_EQ(staleCount, 1);
    const auto current = setup->call("card.get", {{"id", "spark"}});
    ASSERT_TRUE(current.has_value()) << current.error().message;
    const std::string finalName = current->at("card").at("name").get<std::string>();
    EXPECT_TRUE(finalName == "Winner A" || finalName == "Winner B");
}

TEST(ServiceDispatch, TcpLoopbackWorksAndNonLoopbackIsRejected) {
    TestService service("tcp");
    const auto token = service.createToken("admin", service.allScopes());
    service.options.socketPath.clear();
    service.options.listenHost = "127.0.0.1";
    service.options.listenPort = 0;
    ASSERT_TRUE(service.start().has_value());

    ClientOptions options;
    options.host = "127.0.0.1";
    options.port = service.server->port();
    Client client(options);
    ASSERT_TRUE(client.connect().has_value());
    auto hello = client.hello(token.secret, "tcp-test");
    ASSERT_TRUE(hello.has_value()) << hello.error().message;
    auto status = client.status();
    ASSERT_TRUE(status.has_value());
    EXPECT_EQ(status->at("endpoint"), "127.0.0.1:" + std::to_string(options.port));

    TestService rejected("nonloopback");
    rejected.options.socketPath.clear();
    rejected.options.listenHost = "0.0.0.0";
    rejected.options.listenPort = 0;
    auto started = rejected.start();
    ASSERT_FALSE(started.has_value());
    EXPECT_EQ(started.error().serviceCode, "non-loopback-bind");
}

TEST(ServiceDispatch, DisablesCoreDumpsAndReportsHardening) {
    TestService service("hardening");
    const auto token = service.createToken("admin", service.allScopes());
    ASSERT_TRUE(service.start().has_value());
    auto client = connectClient(service, token);
    ASSERT_NE(client, nullptr);

    auto status = client->status();
    ASSERT_TRUE(status.has_value()) << status.error().message;
#if defined(_WIN32)
    EXPECT_TRUE(status->at("dump_policy_best_effort").get<bool>());
#else
    EXPECT_TRUE(status->at("core_dumps_disabled").get<bool>());
#endif
#if defined(__linux__)
    EXPECT_TRUE(status->at("process_not_dumpable").get<bool>());
#endif
}

TEST(ServiceReplay, DiagnoseReplayVerifiesAndCompares) {
    TestService fixture("replay-diagnose");
    ASSERT_TRUE(fixture.start().has_value());
    auto token = fixture.createToken("replay", fixture.allScopes());
    auto client = connectClient(fixture, token);
    ASSERT_NE(client, nullptr);

    auto archived = client->call("simulation.archive", {{"logPath", "replay-a.jsonl"}});
    ASSERT_TRUE(archived.has_value()) << archived.error().message;
    EXPECT_TRUE(archived->contains("match_id"));

    auto verified = client->call("simulation.diagnoseReplay", {{"logPath", "replay-a.jsonl"}});
    ASSERT_TRUE(verified.has_value()) << verified.error().message;
    EXPECT_EQ(verified->at("ok").get<bool>(), true);
    EXPECT_EQ(verified->at("mode").get<std::string>(), "verify");
    EXPECT_EQ(verified->at("checksum_verified").get<bool>(), true);

    auto compared = client->call(
        "simulation.diagnoseReplay",
        {{"logPath", "replay-a.jsonl"}, {"otherLogPath", "replay-a.jsonl"}});
    ASSERT_TRUE(compared.has_value()) << compared.error().message;
    EXPECT_EQ(compared->at("ok").get<bool>(), true);
    EXPECT_EQ(compared->at("mode").get<std::string>(), "compare");
    EXPECT_EQ(compared->at("reason").get<std::string>(), "none");
}

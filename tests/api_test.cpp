// voyabon-api - typed service layer tests.
#include <gtest/gtest.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <system_error>
#include <thread>

#include "voyabon/api.hpp"

namespace {

namespace fs = std::filesystem;

static int testCounter = 0;

fs::path uniqueRootDir(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-api-test-" + std::to_string(++testCounter) + "-" + tag);
}

void writeFile(const fs::path& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << content;
}

fs::path makeProject(const std::string& tag, bool withDuel = false) {
    const auto root = uniqueRootDir(tag);
    // A crashed earlier run may have left the counter-named directory behind;
    // start clean so copy/rename fixtures are repeatable on every platform.
    fs::remove_all(root);
    fs::create_directories(root / "cards");
    fs::create_directories(root / "decks");
    writeFile(root / "project.json", R"({ "name": "ApiTest", "version": "0.1.0" })");
    writeFile(root / "match_config.json", R"({ "players": 2, "max_ticks": 64 })");
    writeFile(root / "cards" / "spark.json",
              R"({ "id": "spark", "name": "Spark", "cost": 1,
                   "effects": [ { "type": "damage", "payload": { "amount": 2 } } ] })");
    writeFile(root / "cards" / "mend.json",
              R"({ "id": "mend", "name": "Mend", "cost": 2,
                   "effects": [ { "type": "heal", "payload": { "amount": 3 } } ] })");
    writeFile(root / "decks" / "aggro.json",
              R"({ "id": "aggro", "cards": [ { "card": "spark", "quantity": 4 } ] })");
    if (withDuel) {
        writeFile(root / "duel.json",
                  R"({ "hp": 20, "starting_hand": 4, "draw_per_turn": 1,
                       "deck_ids": ["aggro", "control"] })");
        writeFile(root / "decks" / "control.json",
                  R"({ "id": "control", "cards": [ { "card": "mend", "quantity": 4 },
                                                   { "card": "spark", "quantity": 4 } ] })");
    }
    return root;
}

}  // namespace

TEST(ApiClient, InspectAndListCardsAreDeterministic) {
    const auto root = makeProject("inspect");
    voyabon::api::Client client(root);

    const auto summary = client.inspect();
    EXPECT_TRUE(summary.valid);
    EXPECT_EQ(summary.name, "ApiTest");
    EXPECT_EQ(summary.cards, 2u);
    EXPECT_EQ(summary.decks, 1u);

    auto cards = client.listCards();
    ASSERT_TRUE(cards.has_value());
    ASSERT_EQ(cards->size(), 2u);
    EXPECT_EQ((*cards)[0].card.id, "mend");  // sorted by id
    EXPECT_EQ((*cards)[1].card.id, "spark");
    EXPECT_FALSE((*cards)[0].etag.empty());

    auto again = client.listCards();
    ASSERT_TRUE(again.has_value());
    EXPECT_EQ((*cards)[0].etag, (*again)[0].etag);
    EXPECT_EQ((*cards)[1].etag, (*again)[1].etag);

    fs::remove_all(root);
}

TEST(ApiClient, CreateUpdateAddEffectAndDeleteCard) {
    const auto root = makeProject("card-crud");
    voyabon::api::Client client(root);

    voyabon::core::CardDefinition card(
        "insight", "Insight", 1,
        {voyabon::core::EffectRecord("draw", nlohmann::json{{"amount", 2}})});
    auto created = client.createCard(card);
    ASSERT_TRUE(created.has_value()) << created.error().firstMessage();
    EXPECT_TRUE(fs::exists(root / "cards" / "insight.json"));
    EXPECT_EQ(created->card.name, "Insight");

    auto duplicate = client.createCard(card);
    EXPECT_FALSE(duplicate.has_value());
    EXPECT_EQ(duplicate.error().first()->code, "duplicate-id");

    auto fetched = client.getCard("insight");
    ASSERT_TRUE(fetched.has_value());
    voyabon::core::CardDefinition changed = fetched->card;
    changed.name = "Insight Prime";
    changed.cost = 2;
    auto updated = client.updateCard(changed, fetched->etag);
    ASSERT_TRUE(updated.has_value()) << updated.error().firstMessage();
    EXPECT_EQ(updated->card.name, "Insight Prime");
    EXPECT_NE(updated->etag, fetched->etag);

    auto stale = client.updateCard(changed, fetched->etag);
    EXPECT_FALSE(stale.has_value());
    EXPECT_EQ(stale.error().first()->code, "version-mismatch");

    auto added = client.addEffect(
        "insight", voyabon::core::EffectRecord("heal", nlohmann::json{{"amount", 1}}));
    ASSERT_TRUE(added.has_value()) << added.error().firstMessage();
    EXPECT_EQ(added->card.effects.size(), 2u);

    auto deleted = client.deleteCard("insight", false, added->etag);
    EXPECT_TRUE(deleted.has_value());
    EXPECT_FALSE(fs::exists(root / "cards" / "insight.json"));

    fs::remove_all(root);
}

TEST(ApiClient, InvalidCardAndEffectAreRejectedWithStructuredErrors) {
    const auto root = makeProject("invalid-card", true);
    voyabon::api::Client client(root);

    voyabon::core::CardDefinition bad("spark", "", 1, {});
    auto result = client.createCard(bad);
    ASSERT_FALSE(result.has_value()) << result.error().toJSON().dump();
    EXPECT_EQ(result.error().first()->code, "missing-required-field")
        << result.error().toJSON().dump();

    voyabon::core::CardDefinition badEffect(
        "bad-effect", "Bad Effect", 1,
        {voyabon::core::EffectRecord("damage", nlohmann::json{{"amount", 0}})});
    auto effectResult = client.createCard(badEffect);
    ASSERT_FALSE(effectResult.has_value()) << effectResult.error().toJSON().dump();
    EXPECT_EQ(effectResult.error().first()->code, "invalid-type")
        << effectResult.error().toJSON().dump();

    fs::remove_all(root);
}

TEST(ApiClient, DeleteRefusesDeckReferencesEvenWhenForced) {
    const auto root = makeProject("delete-card");
    voyabon::api::Client client(root);

    auto refused = client.deleteCard("spark");
    EXPECT_FALSE(refused.has_value());
    EXPECT_EQ(refused.error().first()->code, "card-in-use");
    EXPECT_TRUE(fs::exists(root / "cards" / "spark.json"));

    auto forced = client.deleteCard("spark", true);
    EXPECT_FALSE(forced.has_value());
    EXPECT_EQ(forced.error().first()->code, "card-in-use");
    EXPECT_TRUE(fs::exists(root / "cards" / "spark.json"));
    EXPECT_TRUE(client.inspect().valid);

    fs::remove_all(root);
}

TEST(ApiClient, CardOperationsRejectUnsafeIds) {
    const auto root = makeProject("card-traversal");
    voyabon::api::Client client(root);
    const fs::path sentinel = root.parent_path() / (root.filename().string() + "-pwn.json");
    writeFile(sentinel, "keep");

    const std::string outsideId = "../" + sentinel.stem().string();
    auto refused = client.deleteCard(outsideId);
    EXPECT_FALSE(refused.has_value());
    EXPECT_EQ(refused.error().first()->code, "invalid-card-id");
    EXPECT_TRUE(fs::exists(sentinel));

    auto created = client.createCard(
        voyabon::core::CardDefinition(outsideId, "Bad", 1, {}));
    EXPECT_FALSE(created.has_value());
    EXPECT_EQ(created.error().first()->code, "invalid-card-id");
    EXPECT_TRUE(fs::exists(sentinel));

    auto fetched = client.getCard(outsideId);
    EXPECT_FALSE(fetched.has_value());
    EXPECT_EQ(fetched.error().first()->code, "invalid-card-id");

    fs::remove(sentinel);
    fs::remove_all(root);
}

TEST(ApiClient, CardOperationsUseScannedFilePathForMismatchedNames) {
    const auto root = makeProject("card-mismatch");
    writeFile(root / "cards" / "insight.json",
              R"({ "id": "decoy", "name": "Decoy", "cost": 1, "effects": [] })");
    writeFile(root / "cards" / "renamed.json",
              R"({ "id": "insight", "name": "Insight", "cost": 1, "effects": [] })");
    voyabon::api::Client client(root);

    auto fetched = client.getCard("insight");
    ASSERT_TRUE(fetched.has_value()) << fetched.error().firstMessage();
    EXPECT_EQ(fetched->file.filename().string(), "renamed.json");

    voyabon::core::CardDefinition changed = fetched->card;
    changed.name = "Insight Prime";
    auto updated = client.updateCard(changed, fetched->etag);
    ASSERT_TRUE(updated.has_value()) << updated.error().firstMessage();
    EXPECT_EQ(updated->file.filename().string(), "renamed.json");
    EXPECT_TRUE(fs::exists(root / "cards" / "renamed.json"));
    EXPECT_TRUE(fs::exists(root / "cards" / "insight.json"));

    auto deleted = client.deleteCard("insight", false, updated->etag);
    ASSERT_TRUE(deleted.has_value());
    EXPECT_FALSE(fs::exists(root / "cards" / "renamed.json"));
    EXPECT_TRUE(fs::exists(root / "cards" / "insight.json"));
    EXPECT_TRUE(client.inspect().valid);

    fs::remove_all(root);
}

TEST(ApiClient, DuplicateCardIdsInvalidateProjectAndBlockDelete) {
    const auto root = makeProject("duplicate-cards");
    fs::copy_file(root / "cards" / "mend.json", root / "cards" / "mend-copy.json");
    voyabon::api::Client client(root);

    auto summary = client.inspect();
    EXPECT_FALSE(summary.valid);
    bool sawDuplicate = false;
    for (const auto& error : summary.errors) {
        if (error.code == "duplicate-id") sawDuplicate = true;
    }
    EXPECT_TRUE(sawDuplicate);

    auto deleted = client.deleteCard("mend");
    EXPECT_FALSE(deleted.has_value());
    EXPECT_TRUE(fs::exists(root / "cards" / "mend.json"));
    EXPECT_TRUE(fs::exists(root / "cards" / "mend-copy.json"));

    fs::remove_all(root);
}

TEST(ApiClient, DeckUpdateUsesEtagAndSourceId) {
    const auto root = makeProject("deck-update");
    fs::rename(root / "decks" / "aggro.json", root / "decks" / "custom-name.json");
    voyabon::api::Client client(root);

    auto deck = client.getDeck("aggro");
    ASSERT_TRUE(deck.has_value()) << deck.error().firstMessage();
    EXPECT_EQ(deck->file.filename().string(), "custom-name.json");

    voyabon::core::Deck changed = deck->deck;
    changed.cards[0].quantity = 6;
    auto updated = client.updateDeck(changed, deck->etag);
    ASSERT_TRUE(updated.has_value()) << updated.error().firstMessage();
    EXPECT_EQ(updated->deck.cards[0].quantity, 6u);

    auto stale = client.updateDeck(changed, deck->etag);
    EXPECT_FALSE(stale.has_value());
    EXPECT_EQ(stale.error().first()->code, "version-mismatch");

    const auto reloaded = client.inspect();
    EXPECT_TRUE(reloaded.valid);

    fs::remove_all(root);
}

TEST(ApiClient, ProjectCheckRunSimulateAndSchema) {
    const auto root = makeProject("simulation", true);
    voyabon::api::Client client(root);

    voyabon::agent::CheckOptions options;
    options.compile = false;
    options.simulate = false;
    auto report = client.check(options);
    ASSERT_TRUE(report.has_value());
    EXPECT_TRUE(report->ok);

    auto run = client.run();
    ASSERT_TRUE(run.has_value()) << run.error().firstMessage();
    EXPECT_TRUE(run->ok);

    auto sim = client.simulate(4, 1);
    ASSERT_TRUE(sim.has_value()) << sim.error().firstMessage();
    EXPECT_TRUE(sim->allOk);
    EXPECT_EQ(sim->matches, 4u);

    auto balanceReport = client.balance(4, 1);
    ASSERT_TRUE(balanceReport.has_value()) << balanceReport.error().firstMessage();
    EXPECT_EQ(balanceReport->matches, 4u);
    EXPECT_EQ(balanceReport->project, "ApiTest");
    EXPECT_FALSE(balanceReport->summary.empty());
    EXPECT_FALSE(balanceReport->winners.empty());

    voyabon::balance::MatchupOptions matchupOptions;
    matchupOptions.matchesPerOrientation = 1;
    auto matchup = client.matchup(matchupOptions);
    ASSERT_TRUE(matchup.has_value()) << matchup.error().firstMessage();
    EXPECT_EQ(matchup->decks.size(), 2u);
    EXPECT_EQ(matchup->cells.size(), 2u);
    EXPECT_EQ(matchup->totalMatches, 2u);

    auto sensitivity = client.sensitivity(2, 1);
    ASSERT_TRUE(sensitivity.has_value()) << sensitivity.error().firstMessage();
    EXPECT_EQ(sensitivity->matchesPerVariant, 2u);
    EXPECT_EQ(sensitivity->variants, 3u);  // spark/aggro, spark/control, mend/control
    EXPECT_EQ(sensitivity->cards.size(), 3u);

    const fs::path replayLog = root / "api-replay.jsonl";
    auto archived = client.archive(replayLog);
    ASSERT_TRUE(archived.has_value()) << archived.error().firstMessage();
    auto replayMatches = client.replayMatches(replayLog);
    ASSERT_TRUE(replayMatches.has_value()) << replayMatches.error().firstMessage();
    ASSERT_EQ(replayMatches->size(), 1u);
    EXPECT_EQ(replayMatches->front().matchId, archived->matchId);

    auto verification = client.diagnoseReplay(replayLog);
    ASSERT_TRUE(verification.has_value()) << verification.error().firstMessage();
    EXPECT_TRUE(verification->ok);
    EXPECT_TRUE(verification->checksumVerified);
    EXPECT_EQ(verification->mode, "verify");
    EXPECT_GT(verification->ticksCompared, 0u);

    auto comparison = client.diagnoseReplay(replayLog, "", replayLog);
    ASSERT_TRUE(comparison.has_value()) << comparison.error().firstMessage();
    EXPECT_TRUE(comparison->ok);
    EXPECT_EQ(comparison->mode, "compare");
    EXPECT_EQ(comparison->checksumA, comparison->checksumB);

    auto bundle = client.schema("all");
    ASSERT_TRUE(bundle.has_value());
    EXPECT_TRUE(bundle->contains("$defs"));
    EXPECT_TRUE((*bundle)["$defs"].contains("campaign"));
    auto campaignSchema = client.schema("campaign");
    ASSERT_TRUE(campaignSchema.has_value());
    EXPECT_TRUE((*campaignSchema)["properties"].contains("starting_unlocks"));
    EXPECT_TRUE((*campaignSchema)["properties"].contains("stages"));

    auto apiSchema = client.schema("api");
    ASSERT_TRUE(apiSchema.has_value());
    EXPECT_EQ((*apiSchema)["api_version"].get<int>(), 1);
    EXPECT_TRUE((*apiSchema)["$defs"].contains("CardDefinition"));

    auto badKind = client.schema("bogus");
    EXPECT_FALSE(badKind.has_value());
    EXPECT_EQ(badKind.error().first()->code, "invalid-schema-kind");

    fs::remove_all(root);
}

TEST(ApiSchema, DescribeHasCuratedMethods) {
    const auto manifest = voyabon::api::Client::describe();
    ASSERT_TRUE(manifest.contains("methods"));
    ASSERT_TRUE(manifest["methods"].is_array());

    bool hasCreate = false;
    bool hasSimulate = false;
    bool hasBalance = false;
    bool hasMatchup = false;
    bool hasReplayMatches = false;
    bool hasDiagnoseReplay = false;
    bool hasIndex = false;
    bool hasSensitivity = false;
    for (const auto& method : manifest["methods"]) {
        if (method["name"] == "card.create") hasCreate = true;
        if (method["name"] == "simulation.massSimulate") hasSimulate = true;
        if (method["name"] == "simulation.balance") hasBalance = true;
        if (method["name"] == "simulation.matchup") hasMatchup = true;
        if (method["name"] == "simulation.replayMatches") hasReplayMatches = true;
        if (method["name"] == "simulation.diagnoseReplay") hasDiagnoseReplay = true;
        if (method["name"] == "project.index") hasIndex = true;
        if (method["name"] == "simulation.sensitivity") hasSensitivity = true;
    }
    EXPECT_TRUE(hasCreate);
    EXPECT_TRUE(hasSimulate);
    EXPECT_TRUE(hasBalance);
    EXPECT_TRUE(hasMatchup);
    EXPECT_TRUE(hasReplayMatches);
    EXPECT_TRUE(hasDiagnoseReplay);
    EXPECT_TRUE(hasIndex);
    EXPECT_TRUE(hasSensitivity);
}

TEST(ApiClient, MissingProjectPathReturnsStructuredError) {
    voyabon::api::Client client("/tmp/voyabon-api-does-not-exist");
    auto result = client.listCards();
    EXPECT_FALSE(result.has_value());
    EXPECT_FALSE(result.error().empty());
}

namespace {

void writeIndexFixture(const fs::path& root) {
    fs::create_directories(root / "assets" / "images");
    fs::create_directories(root / "templates");
    writeFile(root / "assets" / "images" / "hero.meta.json", R"({
        "format_version": 1,
        "id": "hero",
        "kind": "image",
        "file": "assets/images/hero.png",
        "content_hash": "0x0000000000000000",
        "bytes": 4
    })");
    writeFile(root / "templates" / "base.json", R"({
        "id": "base",
        "canvas": { "width": 100, "height": 140 },
        "layers": [
            { "id": "art", "kind": "art", "rect": { "x": 0, "y": 0, "width": 100, "height": 100 },
              "asset": "hero" }
        ]
    })");
    writeFile(root / "cards" / "spark.json", R"({
        "id": "spark", "name": "Spark", "cost": 1,
        "visual": { "art": "hero", "template": "base" },
        "effects": [ { "type": "damage", "payload": { "amount": 2 } } ]
    })");
}

const voyabon::api::ProjectIndexReference* findReference(
    const voyabon::api::ProjectIndex& index, const std::string& targetId) {
    for (const auto& reference : index.references) {
        if (reference.targetId == targetId) return &reference;
    }
    return nullptr;
}

}  // namespace

TEST(ApiClient, ProjectIndexIndexesIdsAndSurvivesFileRenames) {
    const auto root = makeProject("index-renames", true);
    writeIndexFixture(root);
    voyabon::api::Client client(root);

    auto index = client.projectIndex();
    ASSERT_TRUE(index.has_value()) << index.error().firstMessage();
    EXPECT_TRUE(index->ok()) << index->toJSON().dump(2);
    EXPECT_EQ(index->cards.size(), 2u);
    EXPECT_EQ(index->decks.size(), 2u);
    EXPECT_EQ(index->assets.size(), 1u);
    EXPECT_EQ(index->templates.size(), 1u);
    ASSERT_NE(findReference(*index, "hero"), nullptr);
    EXPECT_TRUE(findReference(*index, "hero")->resolved);
    ASSERT_NE(findReference(*index, "base"), nullptr);
    EXPECT_TRUE(findReference(*index, "base")->resolved);

    // Rename every referenced file without changing its JSON id. References
    // are by id, so the project must remain fully indexed and resolvable.
    fs::rename(root / "cards" / "spark.json", root / "cards" / "spark-renamed.json");
    fs::rename(root / "decks" / "aggro.json", root / "decks" / "aggro-moved.json");
    fs::rename(root / "templates" / "base.json", root / "templates" / "base-moved.json");
    fs::rename(root / "assets" / "images" / "hero.meta.json",
               root / "assets" / "images" / "hero-moved.meta.json");

    auto renamed = client.projectIndex();
    ASSERT_TRUE(renamed.has_value()) << renamed.error().firstMessage();
    EXPECT_TRUE(renamed->ok()) << renamed->toJSON().dump(2);
    ASSERT_EQ(renamed->cards.size(), 2u);
    for (const auto& card : renamed->cards) {
        if (card.id == "spark") {
            EXPECT_EQ(card.file.filename().string(), "spark-renamed.json");
        }
    }
    for (const auto& deck : renamed->decks) {
        if (deck.id == "aggro") {
            EXPECT_EQ(deck.file.filename().string(), "aggro-moved.json");
        }
    }
    for (const auto& cardTemplate : renamed->templates) {
        EXPECT_EQ(cardTemplate.file.filename().string(), "base-moved.json");
    }
    for (const auto& asset : renamed->assets) {
        EXPECT_EQ(asset.metaFile.filename().string(), "hero-moved.meta.json");
    }
    EXPECT_TRUE(findReference(*renamed, "hero")->resolved);
    EXPECT_TRUE(findReference(*renamed, "base")->resolved);

    fs::remove_all(root);
}

TEST(ApiClient, ProjectIndexReportsDuplicateIdsAndMissingReferences) {
    const auto root = makeProject("index-broken", true);
    writeIndexFixture(root);

    fs::copy_file(root / "cards" / "spark.json", root / "cards" / "spark-copy.json");
    fs::copy_file(root / "templates" / "base.json", root / "templates" / "base-copy.json");
    fs::copy_file(root / "assets" / "images" / "hero.meta.json",
                  root / "assets" / "images" / "hero-copy.meta.json");
    writeFile(root / "cards" / "spark.json", R"({
        "id": "spark", "name": "Spark", "cost": 1,
        "visual": { "art": "missing-art", "template": "base" },
        "effects": [ { "type": "damage", "payload": { "amount": 2 } } ]
    })");

    voyabon::api::Client client(root);
    auto index = client.projectIndex();
    ASSERT_TRUE(index.has_value()) << index.error().firstMessage();
    EXPECT_FALSE(index->ok());
    EXPECT_TRUE(index->errors.empty());

    ASSERT_EQ(index->duplicates.size(), 3u);
    bool sawCard = false;
    bool sawTemplate = false;
    bool sawAsset = false;
    for (const auto& duplicate : index->duplicates) {
        if (duplicate.kind == "card" && duplicate.id == "spark") sawCard = true;
        if (duplicate.kind == "template" && duplicate.id == "base") sawTemplate = true;
        if (duplicate.kind == "asset" && duplicate.id == "hero") sawAsset = true;
    }
    EXPECT_TRUE(sawCard);
    EXPECT_TRUE(sawTemplate);
    EXPECT_TRUE(sawAsset);

    ASSERT_NE(findReference(*index, "missing-art"), nullptr);
    EXPECT_FALSE(findReference(*index, "missing-art")->resolved);
    EXPECT_FALSE(index->toJSON().at("valid").get<bool>());

    // Malformed files are reported as findings without aborting the scan.
    writeFile(root / "cards" / "broken.json", "not json");
    auto withErrors = client.projectIndex();
    ASSERT_TRUE(withErrors.has_value()) << withErrors.error().firstMessage();
    EXPECT_FALSE(withErrors->errors.empty());
    EXPECT_FALSE(withErrors->ok());

    fs::remove_all(root);
}

TEST(ApiClient, WritesAreOwnerOnlyAndLeaveNoTemporaryFiles) {
    const auto root = makeProject("write-permissions");
    voyabon::api::Client client(root);

    voyabon::core::CardDefinition card("insight", "Insight", 1, {});
    auto created = client.createCard(card);
    ASSERT_TRUE(created.has_value()) << created.error().firstMessage();
    const fs::path cardFile = root / "cards" / "insight.json";
    ASSERT_TRUE(fs::exists(cardFile));

#if !defined(_WIN32)
    std::error_code error;
    const fs::perms permissions = fs::status(cardFile, error).permissions();
    ASSERT_FALSE(error) << error.message();
    EXPECT_EQ(permissions & fs::perms::all, fs::perms::owner_read | fs::perms::owner_write);
#endif

    for (const auto& entry : fs::directory_iterator(root / "cards")) {
        const std::string name = entry.path().filename().string();
        EXPECT_EQ(name.find(".tmp"), std::string::npos) << name;
    }

    fs::remove_all(root);
}

TEST(ApiClient, ConcurrentCardUpdatesLeaveCompleteJson) {
    const auto root = makeProject("concurrent-card");
    voyabon::api::Client setup(root);
    ASSERT_TRUE(setup.createCard(voyabon::core::CardDefinition("insight", "Insight", 1, {}))
                    .has_value());

    std::atomic<bool> failed{false};
    auto writer = [&](const std::string& prefix) {
        voyabon::api::Client client(root);
        for (int iteration = 0; iteration < 15; ++iteration) {
            voyabon::core::CardDefinition card("insight",
                                               prefix + std::to_string(iteration), 1, {});
            auto updated = client.updateCard(card);
            if (!updated.has_value()) {
                failed.store(true);
                return;
            }
        }
    };
    std::thread first(writer, "A");
    std::thread second(writer, "B");
    first.join();
    second.join();
    EXPECT_FALSE(failed.load());

    voyabon::api::Client reader(root);
    auto fetched = reader.getCard("insight");
    ASSERT_TRUE(fetched.has_value()) << fetched.error().firstMessage();
    EXPECT_TRUE(reader.inspect().valid);
    for (const auto& entry : fs::directory_iterator(root / "cards")) {
        EXPECT_EQ(entry.path().filename().string().find(".tmp"), std::string::npos);
    }
    fs::remove_all(root);
}

TEST(ApiClient, InitProjectScaffoldsPlayableProject) {
    const fs::path target = uniqueRootDir("init");
    fs::remove_all(target);

    auto created = voyabon::api::initProject(target, "InitTest");
    ASSERT_TRUE(created.has_value()) << created.error().firstMessage();
    EXPECT_EQ(created->name, "InitTest");
    EXPECT_EQ(created->version, "0.1.0");
    ASSERT_EQ(created->files.size(), 5u);
    EXPECT_TRUE(fs::exists(target / "project.json"));
    EXPECT_TRUE(fs::exists(target / "match_config.json"));
    EXPECT_TRUE(fs::exists(target / "duel.json"));
    EXPECT_TRUE(fs::exists(target / "cards" / "strike.json"));
    EXPECT_TRUE(fs::exists(target / "decks" / "starter.json"));

    voyabon::api::Client client(target);
    const auto summary = client.inspect();
    EXPECT_TRUE(summary.valid);
    EXPECT_EQ(summary.name, "InitTest");
    EXPECT_EQ(summary.cards, 1u);
    EXPECT_EQ(summary.decks, 1u);
    EXPECT_TRUE(summary.hasDuel);

    voyabon::agent::CheckOptions checkOptions;
    auto check = client.check(checkOptions);
    ASSERT_TRUE(check.has_value()) << check.error().firstMessage();
    EXPECT_TRUE(check->ok);

    auto simulation = client.simulate(2, 1);
    ASSERT_TRUE(simulation.has_value()) << simulation.error().firstMessage();
    EXPECT_EQ(simulation->matches, 2u);
    EXPECT_TRUE(simulation->allOk);
    EXPECT_EQ(simulation->results.size(), 2u);

    auto again = voyabon::api::initProject(target);
    EXPECT_FALSE(again.has_value());
    ASSERT_NE(again.error().first(), nullptr);
    EXPECT_EQ(again.error().first()->code, "already-exists");
    fs::remove_all(target);
}

TEST(ApiClient, InitProjectRejectsNonEmptyAndNonDirectoryTargets) {
    const fs::path root = uniqueRootDir("init-reject");
    fs::remove_all(root);
    const fs::path occupied = root / "occupied";
    fs::create_directories(occupied);
    writeFile(occupied / "keep.txt", "keep");
    auto rejected = voyabon::api::initProject(occupied);
    EXPECT_FALSE(rejected.has_value());
    ASSERT_NE(rejected.error().first(), nullptr);
    EXPECT_EQ(rejected.error().first()->code, "already-exists");
    EXPECT_TRUE(fs::exists(occupied / "keep.txt"));

    const fs::path fileTarget = root / "target-file";
    writeFile(fileTarget, "not a directory");
    auto rejectedFile = voyabon::api::initProject(fileTarget);
    EXPECT_FALSE(rejectedFile.has_value());
    ASSERT_NE(rejectedFile.error().first(), nullptr);
    EXPECT_EQ(rejectedFile.error().first()->code, "invalid-path");
    fs::remove_all(root);
}

#if !defined(_WIN32)
TEST(ApiClient, SymlinkedCardAndTemplateFilesAreRejected) {
    const auto root = makeProject("symlink-escape");
    const fs::path outside = root.parent_path() / (root.filename().string() + "-outside");
    std::error_code error;
    fs::create_directories(outside, error);
    ASSERT_FALSE(error) << error.message();
    const fs::path outsideCard = outside / "evil.json";
    writeFile(outsideCard, R"({ "id": "evil", "name": "Evil", "cost": 1, "effects": [] })");
    fs::create_symlink(outsideCard, root / "cards" / "evil.json", error);
    ASSERT_FALSE(error) << error.message();

    voyabon::api::Client client(root);
    const auto summary = client.inspect();
    EXPECT_FALSE(summary.valid);
    bool sawSymlink = false;
    for (const auto& record : summary.errors) {
        if (record.code == "symlink-not-allowed") sawSymlink = true;
    }
    EXPECT_TRUE(sawSymlink);
    auto fetched = client.getCard("evil");
    EXPECT_FALSE(fetched.has_value());

    fs::remove(root / "cards" / "evil.json");
    fs::create_directories(root / "templates");
    const fs::path outsideTemplate = outside / "base.json";
    writeFile(outsideTemplate,
              R"({ "format_version": 1, "id": "base", "name": "Base",
                   "canvas": { "width": 100, "height": 140 }, "layers": [] })");
    fs::create_symlink(outsideTemplate, root / "templates" / "base.json", error);
    ASSERT_FALSE(error) << error.message();
    auto templates = client.listTemplates();
    EXPECT_FALSE(templates.has_value());
    fs::remove_all(outside, error);
    fs::remove_all(root);
}
#endif

TEST(ApiClient, DeckSideboardRoundTripsAndValidatesReferences) {
    const auto root = makeProject("sideboard", true);
    voyabon::api::Client client(root);
    auto deck = client.getDeck("aggro");
    ASSERT_TRUE(deck.has_value()) << deck.error().firstMessage();
    const std::string originalEtag = deck->etag;
    voyabon::core::Deck changed = deck->deck;
    changed.sideboard = {{"spark", 2}};
    auto updated = client.updateDeck(changed, deck->etag);
    ASSERT_TRUE(updated.has_value()) << updated.error().firstMessage();
    EXPECT_NE(updated->etag, originalEtag);
    ASSERT_EQ(updated->deck.sideboard.size(), 1u);
    EXPECT_EQ(updated->deck.sideboard[0].cardId, "spark");
    EXPECT_EQ(updated->deck.sideboard[0].quantity, 2u);
    const auto json = updated->toJSON();
    ASSERT_TRUE(json.contains("deck"));
    ASSERT_TRUE(json.at("deck").contains("sideboard"));
    EXPECT_EQ(json.at("deck").at("sideboard").at(0).at("card").get<std::string>(), "spark");

    changed.sideboard = {{"ghost", 1}};
    auto invalid = client.updateDeck(changed, updated->etag);
    ASSERT_FALSE(invalid.has_value());
    bool sawReference = false;
    for (const auto& error : invalid.error().errors) {
        if (error.code == "unresolvable-reference" &&
            error.context.value("field", std::string()) == "sideboard") {
            sawReference = true;
        }
    }
    EXPECT_TRUE(sawReference);

    fs::remove_all(root);
}

TEST(ApiClient, CreateCardValidatesEntityKindAndHealth) {
    const auto root = makeProject("entity-card", true);
    voyabon::api::Client client(root);

    voyabon::core::CardDefinition entity("sentinel", "Sentinel", 2);
    entity.kind = "entity";
    entity.health = 3;
    auto created = client.createCard(entity);
    ASSERT_TRUE(created.has_value()) << created.error().firstMessage();
    EXPECT_EQ(created->card.kind, "entity");
    EXPECT_EQ(created->card.health, 3);
    auto get = client.getCard("sentinel");
    ASSERT_TRUE(get.has_value());
    ASSERT_TRUE(get->toJSON().at("card").contains("kind"));
    EXPECT_EQ(get->toJSON().at("card").at("health").get<int>(), 3);

    voyabon::core::CardDefinition missingHealth("ghost", "Ghost", 1);
    missingHealth.kind = "entity";
    auto badEntity = client.createCard(missingHealth);
    ASSERT_FALSE(badEntity.has_value());
    EXPECT_EQ(badEntity.error().first()->code, "invalid-health");

    voyabon::core::CardDefinition spellWithHealth("odd", "Odd", 1);
    spellWithHealth.health = 2;
    auto badSpell = client.createCard(spellWithHealth);
    ASSERT_FALSE(badSpell.has_value());
    EXPECT_EQ(badSpell.error().first()->code, "invalid-health");

    fs::remove_all(root);
}

TEST(ApiClient, SideboardReferencesBlockDeleteAndAppearInIndex) {
    const auto root = makeProject("sideboard-ref");
    writeFile(root / "decks" / "aggro.json",
              R"({ "id": "aggro", "cards": [ { "card": "spark", "quantity": 4 } ],
                   "sideboard": [ { "card": "mend", "quantity": 1 } ] })");
    voyabon::api::Client client(root);
    EXPECT_TRUE(client.inspect().valid);

    auto deleted = client.deleteCard("mend");
    ASSERT_FALSE(deleted.has_value());
    EXPECT_EQ(deleted.error().first()->code, "card-in-use");
    auto forced = client.deleteCard("mend", /*force=*/true);
    ASSERT_FALSE(forced.has_value());
    EXPECT_EQ(forced.error().first()->code, "card-in-use");
    EXPECT_TRUE(fs::exists(root / "cards" / "mend.json"));

    auto index = client.projectIndex();
    ASSERT_TRUE(index.has_value()) << index.error().firstMessage();
    const auto* reference = findReference(*index, "mend");
    ASSERT_NE(reference, nullptr);
    EXPECT_TRUE(reference->resolved);
    EXPECT_EQ(reference->kind, "deck");
    EXPECT_EQ(reference->field, "sideboard[0].card");

    fs::remove_all(root);
}


TEST(ApiClient, CreateCardValidatesExpressivenessFields) {
    const auto root = makeProject("expressive-card", true);
    voyabon::api::Client client(root);

    voyabon::core::CardDefinition guard("iron-guard", "Iron Guard", 3);
    guard.kind = "entity";
    guard.health = 4;
    guard.alternativeCost = nlohmann::json{{"type", "life"}, {"amount", 2}};
    guard.effects.push_back(voyabon::core::EffectRecord(
        "keyword", nlohmann::json{{"name", "ward"}, {"amount", 1}}));
    guard.effects.push_back(voyabon::core::EffectRecord(
        "condition", nlohmann::json{
                         {"check", "enemy_hp_at_most"},
                         {"value", 8},
                         {"effects",
                          nlohmann::json::array(
                              {voyabon::core::EffectRecord(
                                   "damage",
                                   nlohmann::json{{"amount", 2}, {"target", "enemy"}})
                                   .toJSON()})}}));
    auto created = client.createCard(guard);
    ASSERT_TRUE(created.has_value()) << created.error().firstMessage();
    EXPECT_EQ(created->card.alternativeCost.at("type").get<std::string>(), "life");
    auto get = client.getCard("iron-guard");
    ASSERT_TRUE(get.has_value());
    ASSERT_TRUE(get->toJSON().at("card").contains("alternative_cost"));
    EXPECT_EQ(get->card.effects.size(), 2u);

    voyabon::core::CardDefinition badCost("bad-cost", "Bad Cost", 1);
    badCost.alternativeCost = nlohmann::json{{"type", "mana"}, {"amount", 1}};
    auto bad = client.createCard(badCost);
    ASSERT_FALSE(bad.has_value());
    EXPECT_EQ(bad.error().first()->code, "invalid-alternative-cost");

    voyabon::core::CardDefinition badKeyword("bad-ward", "Bad Ward", 1);
    badKeyword.effects.push_back(voyabon::core::EffectRecord(
        "keyword", nlohmann::json{{"name", "ward"}, {"amount", 1}}));
    auto badKeywordResult = client.createCard(badKeyword);
    ASSERT_FALSE(badKeywordResult.has_value());
    EXPECT_EQ(badKeywordResult.error().first()->code, "invalid-keyword");

    // Without a duel config, core validation still rejects a malformed
    // alternative_cost shape and a non-object value is not silently dropped.
    const auto plainRoot = makeProject("expressive-no-duel", false);
    voyabon::api::Client plainClient(plainRoot);
    voyabon::core::CardDefinition badAmount("bad-amount", "Bad Amount", 1);
    badAmount.alternativeCost = nlohmann::json{{"type", "life"}, {"amount", 0}};
    auto badAmountResult = plainClient.createCard(badAmount);
    ASSERT_FALSE(badAmountResult.has_value());
    EXPECT_EQ(badAmountResult.error().first()->code, "invalid-type");

    voyabon::core::CardDefinition nonObject("non-object", "Non Object", 1);
    nonObject.alternativeCost = nlohmann::json("life");
    auto nonObjectResult = plainClient.createCard(nonObject);
    ASSERT_FALSE(nonObjectResult.has_value());
    EXPECT_EQ(nonObjectResult.error().first()->code, "invalid-type");
    EXPECT_FALSE(fs::exists(plainRoot / "cards" / "non-object.json"));

    fs::remove_all(root);
    fs::remove_all(plainRoot);
}

TEST(ApiClient, MetaFormatsAPI) {
    const auto root = makeProject("meta-formats", true);
    voyabon::api::Client client(root);

    voyabon::duel::FormatRules rules;
    rules.minMainDeck = 4;
    rules.maxMainDeck = 4;
    rules.maxCopiesPerCard = 4;
    auto validation = client.validateDeckFormat("aggro", rules);
    ASSERT_TRUE(validation.has_value()) << validation.error().firstMessage();
    EXPECT_TRUE(validation->valid);
    rules.bannedCards = {"spark"};
    validation = client.validateDeckFormat("aggro", rules);
    ASSERT_TRUE(validation.has_value());
    EXPECT_FALSE(validation->valid);
    auto missingDeck = client.validateDeckFormat("ghost");
    EXPECT_FALSE(missingDeck.has_value());
    EXPECT_EQ(missingDeck.error().first()->code, "unknown-deck");

    voyabon::duel::SideboardPlan emptyPlan;
    auto preview = client.previewSideboard("aggro", emptyPlan);
    ASSERT_TRUE(preview.has_value()) << preview.error().firstMessage();
    EXPECT_EQ(preview->id, "aggro");
    voyabon::duel::SideboardPlan badPlan;
    badPlan.swaps.push_back({"spark", "mend", 1});
    auto badPreview = client.previewSideboard("aggro", badPlan);
    EXPECT_FALSE(badPreview.has_value());
    EXPECT_EQ(badPreview.error().first()->code, "insufficient-cards");

    voyabon::duel::SeriesOptions series;
    series.bestOf = 3;
    auto seriesResult = client.runSeries(series);
    ASSERT_TRUE(seriesResult.has_value()) << seriesResult.error().firstMessage();
    EXPECT_TRUE(seriesResult->ok);
    EXPECT_GE(seriesResult->games.size(), 1u);

    voyabon::duel::SealedOptions sealed;
    sealed.seed = 11;
    sealed.seats = 1;
    sealed.packsPerSeat = 1;
    sealed.cardsPerPack = 2;
    sealed.cardCopiesPerPack = 2;
    auto sealedResult = client.sealedPools(sealed);
    ASSERT_TRUE(sealedResult.has_value()) << sealedResult.error().firstMessage();
    ASSERT_EQ(sealedResult->pools.size(), 1u);
    EXPECT_EQ(sealedResult->pools[0].total(), 2u);

    voyabon::duel::DraftOptions draft;
    draft.seed = 12;
    draft.seats = 1;
    draft.packsPerSeat = 1;
    draft.cardsPerPack = 2;
    draft.cardCopiesPerPack = 2;
    auto draftResult = client.draftPools(draft);
    ASSERT_TRUE(draftResult.has_value()) << draftResult.error().firstMessage();
    ASSERT_EQ(draftResult->pools.size(), 1u);
    EXPECT_EQ(draftResult->pools[0].total(), 2u);

    auto limitedDeck = client.buildLimitedDeck(sealedResult->pools[0], "sealed-deck", 2);
    ASSERT_TRUE(limitedDeck.has_value()) << limitedDeck.error().firstMessage();
    EXPECT_EQ(limitedDeck->id, "sealed-deck");
    EXPECT_EQ(limitedDeck->cards.size(), 2u);

    voyabon::duel::TournamentOptions tournament;
    tournament.bestOf = 1;
    tournament.deckIds = {"aggro", "control"};
    auto tournamentResult = client.runTournament(tournament);
    ASSERT_TRUE(tournamentResult.has_value()) << tournamentResult.error().firstMessage();
    EXPECT_TRUE(tournamentResult->ok);
    EXPECT_EQ(tournamentResult->matches.size(), 2u);
    EXPECT_EQ(tournamentResult->standings.size(), 2u);
    EXPECT_FALSE(tournamentResult->champion.empty());

    const auto manifest = voyabon::api::Client::describe();
    bool hasSeries = false;
    bool hasTournament = false;
    bool hasValidateDeck = false;
    const auto paramNames = [&](const std::string& name) {
        std::set<std::string> names;
        for (const auto& method : manifest["methods"]) {
            if (method["name"] != name) continue;
            for (const auto& param : method["params"]) names.insert(param["name"].get<std::string>());
        }
        return names;
    };
    for (const auto& method : manifest["methods"]) {
        if (method["name"] == "meta.series") hasSeries = true;
        if (method["name"] == "meta.tournament") hasTournament = true;
        if (method["name"] == "format.validateDeck") hasValidateDeck = true;
    }
    EXPECT_TRUE(hasSeries);
    EXPECT_TRUE(hasTournament);
    EXPECT_TRUE(hasValidateDeck);
    EXPECT_EQ(paramNames("meta.series"),
              (std::set<std::string>{"bestOf", "seedHash", "formatRules", "sideboards",
                                     "aiPolicies"}));
    EXPECT_EQ(paramNames("meta.sealed"),
              (std::set<std::string>{"seedHash", "seats", "packsPerSeat", "cardsPerPack",
                                     "cardCopiesPerPack"}));
    EXPECT_EQ(paramNames("meta.draft"),
              (std::set<std::string>{"seedHash", "seats", "packsPerSeat", "cardsPerPack",
                                     "cardCopiesPerPack"}));
    EXPECT_EQ(paramNames("meta.tournament"),
              (std::set<std::string>{"bestOf", "seedHash", "deckIds", "formatRules",
                                     "aiPolicies"}));

    fs::remove_all(root);
}

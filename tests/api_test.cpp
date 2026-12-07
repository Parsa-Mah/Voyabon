// voyabon-api - typed service layer tests.
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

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

TEST(ApiClient, DeleteRefusesDeckReferencesUnlessForced) {
    const auto root = makeProject("delete-card");
    voyabon::api::Client client(root);

    auto refused = client.deleteCard("spark");
    EXPECT_FALSE(refused.has_value());
    EXPECT_EQ(refused.error().first()->code, "card-in-use");
    EXPECT_TRUE(fs::exists(root / "cards" / "spark.json"));

    auto forced = client.deleteCard("spark", true);
    EXPECT_TRUE(forced.has_value());
    EXPECT_FALSE(fs::exists(root / "cards" / "spark.json"));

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
    for (const auto& method : manifest["methods"]) {
        if (method["name"] == "card.create") hasCreate = true;
        if (method["name"] == "simulation.massSimulate") hasSimulate = true;
        if (method["name"] == "simulation.balance") hasBalance = true;
        if (method["name"] == "simulation.matchup") hasMatchup = true;
        if (method["name"] == "simulation.replayMatches") hasReplayMatches = true;
        if (method["name"] == "simulation.diagnoseReplay") hasDiagnoseReplay = true;
    }
    EXPECT_TRUE(hasCreate);
    EXPECT_TRUE(hasSimulate);
    EXPECT_TRUE(hasBalance);
    EXPECT_TRUE(hasMatchup);
    EXPECT_TRUE(hasReplayMatches);
    EXPECT_TRUE(hasDiagnoseReplay);
}

TEST(ApiClient, MissingProjectPathReturnsStructuredError) {
    voyabon::api::Client client("/tmp/voyabon-api-does-not-exist");
    auto result = client.listCards();
    EXPECT_FALSE(result.has_value());
    EXPECT_FALSE(result.error().empty());
}

// voyabon-dsl - minimal card DSL compiler tests (M6b).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "voyabon/dsl.hpp"
#include "voyabon/loader.hpp"

namespace {

namespace fs = std::filesystem;

static int testCounter = 0;

fs::path uniqueRootDir(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-dsl-test-" + std::to_string(++testCounter) + "-" + tag);
}

void writeFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << content;
}

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

/// A complete, loadable project tree with one cards/ directory (empty by
/// default). Callers add cards/*.dsl sources before compiling.
fs::path makeProjectTree(const std::string& tag) {
    auto root = uniqueRootDir(tag);
    fs::create_directories(root / "cards");
    writeFile(root / "project.json", R"({ "name": "TestGame", "version": "0.1.0" })");
    writeFile(root / "match_config.json", R"({ "players": 2, "max_ticks": 32 })");
    writeFile(root / "decks" / "deck-1.json",
              R"({ "id": "deck-1", "cards": [ { "card": "fireball", "quantity": 4 } ] })");
    return root;
}

bool hasError(const voyabon::dsl::CardCompileResult& result, const std::string& code) {
    for (const auto& error : result.errors) {
        if (error.code == code) return true;
    }
    return false;
}

bool hasError(const voyabon::dsl::ProjectCompileResult& result, const std::string& code) {
    for (const auto& error : result.errors) {
        if (error.code == code) return true;
    }
    return false;
}

voyabon::dsl::CardCompileResult compileString(const std::string& source) {
    return voyabon::dsl::compileCardSource(source, "test.dsl");
}

}  // namespace

TEST(CardDsl, CompilesMinimalCard) {
    auto result = compileString("card fireball\ncost 4\neffect damage 6 to enemy\n");

    ASSERT_TRUE(result.valid);
    ASSERT_TRUE(result.card.has_value());
    EXPECT_EQ(result.card->id, "fireball");
    EXPECT_EQ(result.card->name, "fireball");  // defaults to id
    EXPECT_EQ(result.card->cost, 4);
    ASSERT_EQ(result.card->effects.size(), 1u);
    EXPECT_EQ(result.card->effects[0].type, "damage");
    EXPECT_EQ(result.card->effects[0].payload.at("amount").get<std::int64_t>(), 6);
}

TEST(CardDsl, OptionalNameAndCommentsAndCrlf) {
    auto result = compileString("# leading comment\r\n"
                                "\r\n"
                                "card fireball\r\n"
                                "name Fireball # inline comment\r\n"
                                "cost 4\r\n"
                                "effect damage 6 to enemy\r\n");

    ASSERT_TRUE(result.valid);
    ASSERT_TRUE(result.card.has_value());
    EXPECT_EQ(result.card->name, "Fireball");
}

TEST(CardDsl, MultibyteUtf8NameAccepted) {
    auto result = compileString("card spark\nname \xc3\x89tincelle\ncost 1\n");

    ASSERT_TRUE(result.valid);
    ASSERT_TRUE(result.card.has_value());
    EXPECT_EQ(result.card->name, "\xc3\x89tincelle");
    EXPECT_NO_THROW({
        const auto json = nlohmann::json::parse(result.toJSON().dump());
        EXPECT_TRUE(json.is_object());
    });
}

TEST(CardDsl, InvalidUtf8NameRejected) {
    std::string source = "card spark\nname ";
    source.push_back(static_cast<char>(0xC3));
    source.push_back(static_cast<char>(0x28));  // invalid continuation byte
    source += "\ncost 1\n";

    auto result = compileString(source);
    EXPECT_FALSE(result.valid);
    EXPECT_FALSE(result.card.has_value());
    EXPECT_TRUE(hasError(result, "invalid-utf8"));
    EXPECT_NO_THROW((void)result.toJSON().dump());
}

TEST(CardDsl, MultipleEffectsPreserveSourceOrder) {
    auto result = compileString(
        "card fireball\ncost 4\neffect damage 6 to enemy\neffect damage 2 to enemy\n");

    ASSERT_TRUE(result.valid);
    ASSERT_TRUE(result.card.has_value());
    ASSERT_EQ(result.card->effects.size(), 2u);
    EXPECT_EQ(result.card->effects[0].payload.at("amount").get<std::int64_t>(), 6);
    EXPECT_EQ(result.card->effects[1].payload.at("amount").get<std::int64_t>(), 2);
}

TEST(CardDsl, MissingCardDirectiveRejected) {
    auto result = compileString("cost 4\neffect damage 6 to enemy\n");

    EXPECT_FALSE(result.valid);
    EXPECT_FALSE(result.card.has_value());
    EXPECT_TRUE(hasError(result, "missing-required-directive"));
}

TEST(CardDsl, MissingCostDirectiveRejected) {
    auto result = compileString("card fireball\neffect damage 6 to enemy\n");

    EXPECT_FALSE(result.valid);
    EXPECT_FALSE(result.card.has_value());
    EXPECT_TRUE(hasError(result, "missing-required-directive"));
}

TEST(CardDsl, InvalidCostRejected) {
    for (const std::string cost : {"-1", "4.5", "abc", "", "2147483648"}) {
        auto result = compileString("card fireball\ncost " + cost + "\n");
        EXPECT_FALSE(result.valid) << "cost token: '" << cost << "'";
        EXPECT_TRUE(hasError(result, "invalid-argument") || hasError(result, "invalid-syntax"))
            << "cost token: '" << cost << "'";
    }
}

TEST(CardDsl, InvalidDamageRejected) {
    for (const std::string amount : {"0", "-2", "1.5", "abc", "2147483648"}) {
        auto result =
            compileString("card fireball\ncost 4\neffect damage " + amount + " to enemy\n");
        EXPECT_FALSE(result.valid) << "damage token: '" << amount << "'";
        EXPECT_TRUE(hasError(result, "invalid-argument")) << "damage token: '" << amount << "'";
    }
}

TEST(CardDsl, UnsupportedEffectRejected) {
    for (const std::string effect : {"effect freeze 2 to enemy", "effect burn 6"}) {
        auto result = compileString("card fireball\ncost 4\n" + effect + "\n");
        EXPECT_FALSE(result.valid) << "effect line: '" << effect << "'";
        EXPECT_TRUE(hasError(result, "unsupported-effect")) << "effect line: '" << effect << "'";
    }
}

TEST(CardDsl, CompilesHealAndDrawEffects) {
    auto result = compileString("card support\ncost 2\n"
                                "effect heal 5 to self\n"
                                "effect draw 2\n");

    ASSERT_TRUE(result.valid);
    ASSERT_TRUE(result.card.has_value());
    ASSERT_EQ(result.card->effects.size(), 2u);

    EXPECT_EQ(result.card->effects[0].type, "heal");
    EXPECT_EQ(result.card->effects[0].payload.at("amount").get<std::int64_t>(), 5);
    // Default target is omitted from the canonical payload.
    EXPECT_FALSE(result.card->effects[0].payload.contains("target"));

    EXPECT_EQ(result.card->effects[1].type, "draw");
    EXPECT_EQ(result.card->effects[1].payload.at("amount").get<std::int64_t>(), 2);
    EXPECT_FALSE(result.card->effects[1].payload.contains("target"));
}

TEST(CardDsl, NonDefaultTargetsAreWrittenExplicitly) {
    auto result = compileString("card odd\ncost 1\n"
                                "effect damage 3 to self\n"
                                "effect heal 2 to enemy\n"
                                "effect draw 1 to enemy\n");

    ASSERT_TRUE(result.valid);
    ASSERT_TRUE(result.card.has_value());
    ASSERT_EQ(result.card->effects.size(), 3u);
    EXPECT_EQ(result.card->effects[0].payload.at("target").get<std::string>(), "self");
    EXPECT_EQ(result.card->effects[1].payload.at("target").get<std::string>(), "enemy");
    EXPECT_EQ(result.card->effects[2].payload.at("target").get<std::string>(), "enemy");
}

TEST(CardDsl, InvalidEffectTargetsRejected) {
    for (const std::string effect :
         {"effect damage 3 to ally", "effect heal 2 to board", "effect draw 1 to ally"}) {
        auto result = compileString("card odd\ncost 1\n" + effect + "\n");
        EXPECT_FALSE(result.valid) << "effect line: '" << effect << "'";
        EXPECT_TRUE(hasError(result, "invalid-target")) << "effect line: '" << effect << "'";
    }
}

TEST(CardDsl, RequiredTargetsAndAmountsRejected) {
    for (const std::string effect : {"effect damage 6", "effect heal 4", "effect draw",
                                     "effect damage 0 to enemy", "effect draw -1"}) {
        auto result = compileString("card odd\ncost 1\n" + effect + "\n");
        EXPECT_FALSE(result.valid) << "effect line: '" << effect << "'";
        EXPECT_TRUE(hasError(result, "invalid-syntax") || hasError(result, "invalid-argument"))
            << "effect line: '" << effect << "'";
    }
}

TEST(CardDsl, UnknownDirectiveRejected) {
    auto result = compileString("card fireball\ncost 4\nspeed 3\n");

    EXPECT_FALSE(result.valid);
    EXPECT_TRUE(hasError(result, "unknown-directive"));
}

TEST(CardDsl, DuplicateDirectivesRejected) {
    auto duplicateCard = compileString("card fireball\ncard fireball\ncost 4\n");
    EXPECT_FALSE(duplicateCard.valid);
    EXPECT_TRUE(hasError(duplicateCard, "duplicate-directive"));

    auto duplicateCost = compileString("card fireball\ncost 4\ncost 5\n");
    EXPECT_FALSE(duplicateCost.valid);
    EXPECT_TRUE(hasError(duplicateCost, "duplicate-directive"));

    auto duplicateName = compileString("card fireball\nname A\nname B\ncost 4\n");
    EXPECT_FALSE(duplicateName.valid);
    EXPECT_TRUE(hasError(duplicateName, "duplicate-directive"));
}

TEST(CardDsl, UnsafeCardIdsRejected) {
    for (const std::string id : {"../evil", "Fireball", "a/b", ".."}) {
        auto result = compileString("card " + id + "\ncost 4\n");
        EXPECT_FALSE(result.valid) << "id token: '" << id << "'";
        EXPECT_TRUE(hasError(result, "invalid-card-id")) << "id token: '" << id << "'";
    }
}

TEST(CardDsl, ErrorContextCarriesFileAndLine) {
    auto result = compileString("card fireball\ncost nope\neffect damage 6 to enemy\n");

    ASSERT_FALSE(result.valid);
    ASSERT_FALSE(result.errors.empty());
    const auto& error = result.errors.front();
    EXPECT_EQ(error.context.at("file").get<std::string>(), "test.dsl");
    EXPECT_EQ(error.context.at("line").get<std::int64_t>(), 2);
}

TEST(CardDsl, CompileProjectWritesCanonicalJsonDeterministically) {
    auto root = makeProjectTree("compile");
    writeFile(root / "cards" / "fireball.dsl",
              "card fireball\nname Fireball\ncost 4\neffect damage 6 to enemy\n");

    auto first = voyabon::dsl::compileProject(root);
    ASSERT_TRUE(first.valid) << (first.errors.empty() ? "" : first.errors.front().message);
    ASSERT_EQ(first.cards.size(), 1u);
    ASSERT_EQ(first.files.size(), 1u);

    const auto cardFile = root / "cards" / "fireball.json";
    EXPECT_EQ(first.files[0], cardFile);

    // JSON output uses generic `/` separators on every OS so compile reports
    // stay byte-identical across Windows and POSIX checkouts.
    const auto report = first.toJSON();
    ASSERT_EQ(report.at("files").size(), 1u);
    const auto reportedFile = report.at("files").at(0).get<std::string>();
    EXPECT_EQ(reportedFile, cardFile.generic_string());
    EXPECT_EQ(reportedFile.find('\\'), std::string::npos);
    const std::string expected = "{\n"
                                 "  \"cost\": 4,\n"
                                 "  \"effects\": [\n"
                                 "    {\n"
                                 "      \"payload\": {\n"
                                 "        \"amount\": 6\n"
                                 "      },\n"
                                 "      \"type\": \"damage\"\n"
                                 "    }\n"
                                 "  ],\n"
                                 "  \"id\": \"fireball\",\n"
                                 "  \"name\": \"Fireball\"\n"
                                 "}\n";
    EXPECT_EQ(readFile(cardFile), expected);

    // Recompile must be byte-identical.
    auto second = voyabon::dsl::compileProject(root);
    ASSERT_TRUE(second.valid);
    EXPECT_EQ(readFile(cardFile), expected);
    EXPECT_EQ(second.toJSON().dump(), first.toJSON().dump());

    fs::remove_all(root);
}

TEST(CardDsl, CompiledOutputLoadsThroughCore) {
    auto root = makeProjectTree("loadable");
    writeFile(root / "cards" / "fireball.dsl",
              "card fireball\nname Fireball\ncost 4\neffect damage 6 to enemy\n");

    auto compiled = voyabon::dsl::compileProject(root);
    ASSERT_TRUE(compiled.valid);

    auto loaded = voyabon::core::loadProject(root);
    ASSERT_TRUE(loaded.valid) << (loaded.errors.empty() ? "" : loaded.errors.front().message);
    ASSERT_TRUE(loaded.project.has_value());
    ASSERT_EQ(loaded.project->cards.size(), 1u);
    EXPECT_EQ(loaded.project->cards[0].id, "fireball");
    EXPECT_EQ(loaded.project->cards[0].name, "Fireball");
    EXPECT_EQ(loaded.project->cards[0].cost, 4);
    ASSERT_EQ(loaded.project->cards[0].effects.size(), 1u);
    EXPECT_EQ(loaded.project->cards[0].effects[0].payload.at("amount").get<std::int64_t>(), 6);

    fs::remove_all(root);
}

TEST(CardDsl, CompileProjectIsAllOrNothing) {
    auto root = makeProjectTree("all-or-nothing");
    writeFile(root / "cards" / "good.dsl", "card good\ncost 1\neffect damage 1 to enemy\n");
    writeFile(root / "cards" / "bad.dsl", "card bad\ncost nope\n");

    auto result = voyabon::dsl::compileProject(root);

    EXPECT_FALSE(result.valid);
    EXPECT_TRUE(hasError(result, "invalid-argument"));
    EXPECT_TRUE(result.files.empty());
    EXPECT_FALSE(fs::exists(root / "cards" / "good.json"));
    EXPECT_FALSE(fs::exists(root / "cards" / "bad.json"));

    fs::remove_all(root);
}

TEST(CardDsl, DuplicateIdsAcrossSourcesRejected) {
    auto root = makeProjectTree("duplicate-id");
    writeFile(root / "cards" / "a.dsl", "card fireball\ncost 1\n");
    writeFile(root / "cards" / "b.dsl", "card fireball\ncost 2\n");

    auto result = voyabon::dsl::compileProject(root);

    EXPECT_FALSE(result.valid);
    EXPECT_TRUE(hasError(result, "duplicate-id"));
    EXPECT_TRUE(result.files.empty());
    EXPECT_FALSE(fs::exists(root / "cards" / "fireball.json"));

    fs::remove_all(root);
}

TEST(CardDsl, NoDslSourcesIsAValidNoOp) {
    auto root = makeProjectTree("no-sources");

    auto result = voyabon::dsl::compileProject(root);

    EXPECT_TRUE(result.valid);
    EXPECT_TRUE(result.cards.empty());
    EXPECT_TRUE(result.files.empty());
    EXPECT_TRUE(result.errors.empty());

    fs::remove_all(root);
}

TEST(CardDsl, MissingCardsDirectoryRejected) {
    auto root = uniqueRootDir("missing-cards");
    fs::create_directories(root);

    auto result = voyabon::dsl::compileProject(root);

    EXPECT_FALSE(result.valid);
    EXPECT_TRUE(hasError(result, "missing-directory"));

    fs::remove_all(root);
}

TEST(CardDsl, MissingProjectPathRejected) {
    auto root = uniqueRootDir("missing-project");

    auto result = voyabon::dsl::compileProject(root);

    EXPECT_FALSE(result.valid);
    EXPECT_TRUE(hasError(result, "missing-directory"));
}

TEST(CardDsl, InMemoryOverridesReplaceDiskSources) {
    auto root = makeProjectTree("override-source");
    const auto source = root / "cards" / "fireball.dsl";
    writeFile(source, "card fireball\ncost nope\n");

    auto result = voyabon::dsl::compileProjectInMemory(
        root, {{source, "card fireball\ncost 4\neffect damage 6 to enemy\n"}});

    ASSERT_TRUE(result.valid);
    ASSERT_EQ(result.cards.size(), 1u);
    EXPECT_EQ(result.cards[0].id, "fireball");
    EXPECT_EQ(result.cards[0].cost, 4);

    fs::remove_all(root);
}

TEST(CardDsl, InMemoryOverridesIncludeUnsavedSources) {
    auto root = makeProjectTree("override-unsaved");
    writeFile(root / "cards" / "spark.dsl", "card spark\ncost 1\n");
    const auto unsaved = root / "cards" / "mend.dsl";

    auto result =
        voyabon::dsl::compileProjectInMemory(root, {{unsaved, "card mend\ncost 2\n"}});

    ASSERT_TRUE(result.valid);
    ASSERT_EQ(result.cards.size(), 2u);
    EXPECT_EQ(result.cards[0].id, "mend");
    EXPECT_EQ(result.cards[1].id, "spark");

    fs::remove_all(root);
}

TEST(CardDsl, InMemoryOverridesParticipateInDuplicateIdChecks) {
    auto root = makeProjectTree("override-duplicate");
    writeFile(root / "cards" / "a.dsl", "card fireball\ncost 1\n");
    writeFile(root / "cards" / "b.dsl", "card spark\ncost 2\n");

    auto result = voyabon::dsl::compileProjectInMemory(
        root, {{root / "cards" / "b.dsl", "card fireball\ncost 2\n"}});

    EXPECT_FALSE(result.valid);
    EXPECT_TRUE(hasError(result, "duplicate-id"));

    fs::remove_all(root);
}

TEST(CardDsl, InMemoryOverridesOutsideCardsAreIgnored) {
    auto root = makeProjectTree("override-outside");
    writeFile(root / "cards" / "spark.dsl", "card spark\ncost 1\n");

    auto result = voyabon::dsl::compileProjectInMemory(
        root, {{root / "other.dsl", "card other\ncost 1\n"}});

    ASSERT_TRUE(result.valid);
    ASSERT_EQ(result.cards.size(), 1u);
    EXPECT_EQ(result.cards[0].id, "spark");

    fs::remove_all(root);
}

TEST(CardDsl, CompileProjectRejectsDuplicateJsonCardBeforeWriting) {
    auto root = makeProjectTree("json-duplicate");
    const std::string jsonOnly =
        R"({ "id": "fireball", "name": "JSON only", "cost": 3, "effects": [] })";
    writeFile(root / "cards" / "json-only.json", jsonOnly);
    writeFile(root / "cards" / "fireball.dsl",
              "card fireball\nname DSL Fireball\ncost 4\n");

    auto result = voyabon::dsl::compileProject(root);
    EXPECT_FALSE(result.valid);
    EXPECT_TRUE(hasError(result, "duplicate-id"));
    EXPECT_TRUE(result.files.empty());
    EXPECT_FALSE(fs::exists(root / "cards" / "fireball.json"));
    EXPECT_EQ(readFile(root / "cards" / "json-only.json"), jsonOnly);
    fs::remove_all(root);

    // A different JSON card already at the target path is not overwritten.
    auto targetRoot = makeProjectTree("json-target");
    const std::string existingTarget =
        R"({ "id": "fireball", "name": "Existing target", "cost": 9, "effects": [] })";
    writeFile(targetRoot / "cards" / "fireball.json", existingTarget);
    writeFile(targetRoot / "cards" / "fireball.dsl",
              "card fireball\nname DSL Fireball\ncost 4\n");
    auto targetResult = voyabon::dsl::compileProject(targetRoot);
    EXPECT_FALSE(targetResult.valid);
    EXPECT_TRUE(hasError(targetResult, "duplicate-id"));
    EXPECT_TRUE(targetResult.files.empty());
    EXPECT_EQ(readFile(targetRoot / "cards" / "fireball.json"), existingTarget);
    fs::remove_all(targetRoot);

    // A JSON card with another id at the target path is also preserved.
    auto otherRoot = makeProjectTree("json-other-id");
    const std::string otherCard =
        R"({ "id": "other", "name": "Other", "cost": 1, "effects": [] })";
    writeFile(otherRoot / "cards" / "fireball.json", otherCard);
    writeFile(otherRoot / "cards" / "fireball.dsl",
              "card fireball\nname DSL Fireball\ncost 4\n");
    auto otherResult = voyabon::dsl::compileProject(otherRoot);
    EXPECT_FALSE(otherResult.valid);
    EXPECT_TRUE(hasError(otherResult, "duplicate-id"));
    EXPECT_EQ(readFile(otherRoot / "cards" / "fireball.json"), otherCard);
    fs::remove_all(otherRoot);
}

TEST(CardDsl, CompileProjectWritesOwnerOnlyAndRejectsSymlinkedSources) {
    auto root = makeProjectTree("compile-permissions");
    writeFile(root / "cards" / "spark.dsl", "card spark\ncost 1\n");
    auto result = voyabon::dsl::compileProject(root);
    ASSERT_TRUE(result.valid);
    const fs::path output = root / "cards" / "spark.json";
    ASSERT_TRUE(fs::exists(output));
#if !defined(_WIN32)
    std::error_code permissionError;
    const fs::perms permissions = fs::status(output, permissionError).permissions();
    ASSERT_FALSE(permissionError) << permissionError.message();
    EXPECT_EQ(permissions & fs::perms::all, fs::perms::owner_read | fs::perms::owner_write);
#endif
    for (const auto& entry : fs::directory_iterator(root / "cards")) {
        EXPECT_EQ(entry.path().filename().string().find(".tmp"), std::string::npos);
    }
    fs::remove_all(root);

#if !defined(_WIN32)
    auto symlinkRoot = makeProjectTree("symlink-source");
    const fs::path outside =
        symlinkRoot.parent_path() / (symlinkRoot.filename().string() + "-outside.dsl");
    writeFile(outside, "card evil\ncost 1\n");
    std::error_code linkError;
    fs::create_symlink(outside, symlinkRoot / "cards" / "evil.dsl", linkError);
    ASSERT_FALSE(linkError) << linkError.message();
    auto symlinkResult = voyabon::dsl::compileProject(symlinkRoot);
    EXPECT_FALSE(symlinkResult.valid);
    EXPECT_TRUE(hasError(symlinkResult, "symlink-not-allowed"));
    EXPECT_FALSE(fs::exists(symlinkRoot / "cards" / "evil.json"));
    fs::remove(outside);
    fs::remove_all(symlinkRoot);
#endif
}

TEST(CardDsl, CompilesTimingTriggerAndContinuousDirectives) {
    const std::string source =
        "card ember_ward\n"
        "name Ember Ward\n"
        "timing instant\n"
        "cost 2\n"
        "effect damage 2 to enemy\n"
        "trigger card_played for enemy heal 1 to self\n"
        "trigger turn_start for any draw 1\n"
        "continuous damage +1 to enemy\n";
    auto result = compileString(source);
    ASSERT_TRUE(result.valid) << result.toJSON().dump(2);
    ASSERT_TRUE(result.card.has_value());
    EXPECT_EQ(result.card->timing, "instant");
    ASSERT_EQ(result.card->effects.size(), 4u);

    EXPECT_EQ(result.card->effects[0].type, "damage");
    EXPECT_EQ(result.card->effects[0].payload.at("amount").get<std::int64_t>(), 2);
    EXPECT_FALSE(result.card->effects[0].payload.contains("target"));

    EXPECT_EQ(result.card->effects[1].type, "trigger");
    EXPECT_EQ(result.card->effects[1].payload.at("when").get<std::string>(), "card_played");
    EXPECT_EQ(result.card->effects[1].payload.at("subject").get<std::string>(), "enemy");
    const auto& nestedHeal = result.card->effects[1].payload.at("effects").at(0);
    EXPECT_EQ(nestedHeal.at("type").get<std::string>(), "heal");
    EXPECT_EQ(nestedHeal.at("payload").at("amount").get<std::int64_t>(), 1);
    EXPECT_FALSE(nestedHeal.at("payload").contains("target"));

    EXPECT_EQ(result.card->effects[2].type, "trigger");
    EXPECT_EQ(result.card->effects[2].payload.at("when").get<std::string>(), "turn_start");
    EXPECT_EQ(result.card->effects[2].payload.at("subject").get<std::string>(), "any");
    const auto& nestedDraw = result.card->effects[2].payload.at("effects").at(0);
    EXPECT_EQ(nestedDraw.at("type").get<std::string>(), "draw");

    EXPECT_EQ(result.card->effects[3].type, "continuous");
    EXPECT_EQ(result.card->effects[3].payload.at("stat").get<std::string>(), "damage");
    EXPECT_EQ(result.card->effects[3].payload.at("amount").get<std::int64_t>(), 1);
    EXPECT_EQ(result.card->effects[3].payload.at("target").get<std::string>(), "enemy");

    const auto json = result.card->toJSON();
    EXPECT_EQ(json.at("timing").get<std::string>(), "instant");
    auto roundTrip = voyabon::core::CardDefinition::fromJSON(json);
    ASSERT_TRUE(roundTrip.has_value());
    EXPECT_EQ(roundTrip->timing, "instant");
}

TEST(CardDsl, TriggerAndContinuousDefaultsAreCanonical) {
    auto plain = compileString("card plain\ncost 1\n");
    ASSERT_TRUE(plain.valid);
    ASSERT_TRUE(plain.card.has_value());
    EXPECT_EQ(plain.card->timing, "sorcery");
    EXPECT_FALSE(plain.card->toJSON().contains("timing"));

    auto watcher = compileString(
        "card watcher\n"
        "cost 1\n"
        "trigger damage_taken damage 1 to enemy\n"
        "trigger card_played draw 1\n");
    ASSERT_TRUE(watcher.valid) << watcher.toJSON().dump(2);
    ASSERT_TRUE(watcher.card.has_value());
    ASSERT_EQ(watcher.card->effects.size(), 2u);
    EXPECT_FALSE(watcher.card->effects[0].payload.contains("subject"));
    const auto& nestedDamage = watcher.card->effects[0].payload.at("effects").at(0);
    EXPECT_EQ(nestedDamage.at("type").get<std::string>(), "damage");
    EXPECT_EQ(nestedDamage.at("payload").at("amount").get<std::int64_t>(), 1);
    EXPECT_FALSE(nestedDamage.at("payload").contains("target"));
    const auto& nestedDraw = watcher.card->effects[1].payload.at("effects").at(0);
    EXPECT_EQ(nestedDraw.at("type").get<std::string>(), "draw");
    EXPECT_FALSE(nestedDraw.at("payload").contains("target"));

    auto continuous = compileString(
        "card curses\n"
        "cost 0\n"
        "continuous heal -2\n"
        "continuous damage +3 to self\n");
    ASSERT_TRUE(continuous.valid) << continuous.toJSON().dump(2);
    ASSERT_TRUE(continuous.card.has_value());
    ASSERT_EQ(continuous.card->effects.size(), 2u);
    EXPECT_EQ(continuous.card->effects[0].payload.at("stat").get<std::string>(), "heal");
    EXPECT_EQ(continuous.card->effects[0].payload.at("amount").get<std::int64_t>(), -2);
    EXPECT_FALSE(continuous.card->effects[0].payload.contains("target"));
    EXPECT_EQ(continuous.card->effects[1].payload.at("amount").get<std::int64_t>(), 3);
    EXPECT_EQ(continuous.card->effects[1].payload.at("target").get<std::string>(), "self");
}

TEST(CardDsl, RejectsMalformedInteractionDirectives) {
    auto badTiming = compileString("card odd\ncost 1\ntiming fast\n");
    EXPECT_FALSE(badTiming.valid);
    EXPECT_TRUE(hasError(badTiming, "invalid-argument"));

    auto duplicateTiming = compileString("card odd\ncost 1\ntiming instant\ntiming sorcery\n");
    EXPECT_FALSE(duplicateTiming.valid);
    EXPECT_TRUE(hasError(duplicateTiming, "duplicate-directive"));

    auto badEvent = compileString("card odd\ncost 1\ntrigger on_play damage 1 to enemy\n");
    EXPECT_FALSE(badEvent.valid);
    EXPECT_TRUE(hasError(badEvent, "invalid-argument"));

    auto badSubject =
        compileString("card odd\ncost 1\ntrigger turn_start for ally draw 1\n");
    EXPECT_FALSE(badSubject.valid);
    EXPECT_TRUE(hasError(badSubject, "invalid-target"));

    auto badNested =
        compileString("card odd\ncost 1\ntrigger turn_start for self continuous 1 to enemy\n");
    EXPECT_FALSE(badNested.valid);
    EXPECT_TRUE(hasError(badNested, "unsupported-effect"));

    auto badNestedTarget =
        compileString("card odd\ncost 1\ntrigger turn_start for self damage 1 to ally\n");
    EXPECT_FALSE(badNestedTarget.valid);
    EXPECT_TRUE(hasError(badNestedTarget, "invalid-target"));

    auto badNestedAmount =
        compileString("card odd\ncost 1\ntrigger turn_start for self damage 0 to enemy\n");
    EXPECT_FALSE(badNestedAmount.valid);
    EXPECT_TRUE(hasError(badNestedAmount, "invalid-argument"));

    auto badContinuousStat = compileString("card odd\ncost 1\ncontinuous mana 1\n");
    EXPECT_FALSE(badContinuousStat.valid);
    EXPECT_TRUE(hasError(badContinuousStat, "unsupported-effect"));

    auto zeroContinuous = compileString("card odd\ncost 1\ncontinuous damage 0 to enemy\n");
    EXPECT_FALSE(zeroContinuous.valid);
    EXPECT_TRUE(hasError(zeroContinuous, "invalid-argument"));

    auto badContinuousTarget = compileString("card odd\ncost 1\ncontinuous damage 1 to ally\n");
    EXPECT_FALSE(badContinuousTarget.valid);
    EXPECT_TRUE(hasError(badContinuousTarget, "invalid-target"));

    auto malformedTrigger = compileString("card odd\ncost 1\ntrigger turn_start\n");
    EXPECT_FALSE(malformedTrigger.valid);
    EXPECT_TRUE(hasError(malformedTrigger, "invalid-syntax"));

    auto malformedContinuous = compileString("card odd\ncost 1\ncontinuous damage\n");
    EXPECT_FALSE(malformedContinuous.valid);
    EXPECT_TRUE(hasError(malformedContinuous, "invalid-syntax"));
}

TEST(CardDsl, CompilesEntityKindHealthAndZoneEffects) {
    auto entity = compileString(
        "card sentinel\n"
        "name Sentinel\n"
        "kind entity\n"
        "health 3\n"
        "cost 2\n"
        "trigger turn_start for self damage 1 to enemy\n");
    ASSERT_TRUE(entity.valid) << entity.toJSON().dump(2);
    ASSERT_TRUE(entity.card.has_value());
    EXPECT_EQ(entity.card->kind, "entity");
    EXPECT_EQ(entity.card->health, 3);
    const auto entityJson = entity.card->toJSON();
    EXPECT_EQ(entityJson.at("kind").get<std::string>(), "entity");
    EXPECT_EQ(entityJson.at("health").get<int>(), 3);
    auto entityRoundTrip = voyabon::core::CardDefinition::fromJSON(entityJson);
    ASSERT_TRUE(entityRoundTrip.has_value());
    EXPECT_EQ(entityRoundTrip->kind, "entity");
    EXPECT_EQ(entityRoundTrip->health, 3);

    auto plain = compileString("card plain\ncost 0\n");
    ASSERT_TRUE(plain.valid);
    ASSERT_TRUE(plain.card.has_value());
    EXPECT_EQ(plain.card->kind, "spell");
    EXPECT_EQ(plain.card->health, 0);
    EXPECT_FALSE(plain.card->toJSON().contains("kind"));
    EXPECT_FALSE(plain.card->toJSON().contains("health"));

    auto effects = compileString(
        "card zones\n"
        "kind spell\n"
        "cost 1\n"
        "effect damage 2 to enemy_entity\n"
        "effect heal 2 to self_entity\n"
        "effect destroy enemy_entity\n"
        "effect exile self_entity\n"
        "effect discard 2\n"
        "effect discard 1 to self\n");
    ASSERT_TRUE(effects.valid) << effects.toJSON().dump(2);
    ASSERT_TRUE(effects.card.has_value());
    ASSERT_EQ(effects.card->effects.size(), 6u);
    EXPECT_EQ(effects.card->effects[0].type, "damage");
    EXPECT_EQ(effects.card->effects[0].payload.at("target").get<std::string>(), "enemy_entity");
    EXPECT_EQ(effects.card->effects[1].type, "heal");
    EXPECT_EQ(effects.card->effects[1].payload.at("target").get<std::string>(), "self_entity");
    EXPECT_EQ(effects.card->effects[2].type, "destroy");
    EXPECT_TRUE(effects.card->effects[2].payload.empty());
    EXPECT_EQ(effects.card->effects[3].type, "exile");
    EXPECT_EQ(effects.card->effects[3].payload.at("target").get<std::string>(), "self_entity");
    EXPECT_EQ(effects.card->effects[4].type, "discard");
    EXPECT_EQ(effects.card->effects[4].payload.at("amount").get<int>(), 2);
    EXPECT_FALSE(effects.card->effects[4].payload.contains("target"));
    EXPECT_EQ(effects.card->effects[5].payload.at("target").get<std::string>(), "self");
}

TEST(CardDsl, RejectsMalformedEntityAndZoneDirectives) {
    auto badKind = compileString("card odd\nkind creature\ncost 1\n");
    EXPECT_FALSE(badKind.valid);
    EXPECT_TRUE(hasError(badKind, "invalid-argument"));

    auto duplicateKind = compileString("card odd\nkind entity\nkind spell\nhealth 1\ncost 1\n");
    EXPECT_FALSE(duplicateKind.valid);
    EXPECT_TRUE(hasError(duplicateKind, "duplicate-directive"));

    auto missingHealth = compileString("card odd\nkind entity\ncost 1\n");
    EXPECT_FALSE(missingHealth.valid);
    EXPECT_TRUE(hasError(missingHealth, "missing-required-directive"));

    auto spellHealth = compileString("card odd\nkind spell\nhealth 2\ncost 1\n");
    EXPECT_FALSE(spellHealth.valid);
    EXPECT_TRUE(hasError(spellHealth, "invalid-argument"));

    auto badHealth = compileString("card odd\nkind entity\nhealth 0\ncost 1\n");
    EXPECT_FALSE(badHealth.valid);
    EXPECT_TRUE(hasError(badHealth, "invalid-argument"));

    auto duplicateHealth = compileString("card odd\nkind entity\nhealth 1\nhealth 2\ncost 1\n");
    EXPECT_FALSE(duplicateHealth.valid);
    EXPECT_TRUE(hasError(duplicateHealth, "duplicate-directive"));

    auto badDamageTarget = compileString("card odd\ncost 1\neffect damage 2 to ally\n");
    EXPECT_FALSE(badDamageTarget.valid);
    EXPECT_TRUE(hasError(badDamageTarget, "invalid-target"));

    auto badDrawTarget = compileString("card odd\ncost 1\neffect draw 1 to enemy_entity\n");
    EXPECT_FALSE(badDrawTarget.valid);
    EXPECT_TRUE(hasError(badDrawTarget, "invalid-target"));

    auto badDestroyTarget = compileString("card odd\ncost 1\neffect destroy enemy\n");
    EXPECT_FALSE(badDestroyTarget.valid);
    EXPECT_TRUE(hasError(badDestroyTarget, "invalid-target"));

    auto malformedDestroy = compileString("card odd\ncost 1\neffect destroy\n");
    EXPECT_FALSE(malformedDestroy.valid);
    EXPECT_TRUE(hasError(malformedDestroy, "invalid-syntax"));

    auto badDiscard = compileString("card odd\ncost 1\neffect discard 1 to any\n");
    EXPECT_FALSE(badDiscard.valid);
    EXPECT_TRUE(hasError(badDiscard, "invalid-target"));

    auto malformedDiscard = compileString("card odd\ncost 1\neffect discard\n");
    EXPECT_FALSE(malformedDiscard.valid);
    EXPECT_TRUE(hasError(malformedDiscard, "invalid-syntax"));
}

TEST(CardDsl, CompilesConditionsAlternativeCostsAndKeywords) {
    auto expressive = compileString(
        "card expressive\n"
        "name Expressive\n"
        "kind entity\n"
        "health 4\n"
        "cost 3\n"
        "alt_cost life 2\n"
        "keyword ward 1\n"
        "condition self_hp_at_most 10 damage 2 to enemy\n"
        "condition enemy_controls_entity destroy enemy_entity\n");
    ASSERT_TRUE(expressive.valid) << expressive.toJSON().dump(2);
    ASSERT_TRUE(expressive.card.has_value());
    EXPECT_EQ(expressive.card->alternativeCost,
              nlohmann::json({{"type", "life"}, {"amount", 2}}));
    EXPECT_EQ(expressive.card->effects.size(), 3u);

    const auto& ward = expressive.card->effects[0];
    EXPECT_EQ(ward.type, "keyword");
    EXPECT_EQ(ward.payload.at("name").get<std::string>(), "ward");
    EXPECT_EQ(ward.payload.at("amount").get<int>(), 1);

    const auto& condition = expressive.card->effects[1];
    EXPECT_EQ(condition.type, "condition");
    EXPECT_EQ(condition.payload.at("check").get<std::string>(), "self_hp_at_most");
    EXPECT_EQ(condition.payload.at("value").get<int>(), 10);
    const auto& nested = condition.payload.at("effects").at(0);
    EXPECT_EQ(nested.at("type").get<std::string>(), "damage");
    EXPECT_EQ(nested.at("payload").at("amount").get<int>(), 2);
    EXPECT_FALSE(nested.at("payload").contains("target"));

    const auto& boardCondition = expressive.card->effects[2];
    EXPECT_EQ(boardCondition.payload.at("check").get<std::string>(), "enemy_controls_entity");
    EXPECT_FALSE(boardCondition.payload.contains("value"));
    const auto& nestedDestroy = boardCondition.payload.at("effects").at(0);
    EXPECT_EQ(nestedDestroy.at("type").get<std::string>(), "destroy");
    EXPECT_TRUE(nestedDestroy.at("payload").empty());

    const auto json = expressive.card->toJSON();
    EXPECT_EQ(json.at("alternative_cost").at("type").get<std::string>(), "life");
    auto roundTrip = voyabon::core::CardDefinition::fromJSON(json);
    ASSERT_TRUE(roundTrip.has_value());
    EXPECT_EQ(roundTrip->alternativeCost, expressive.card->alternativeCost);
    EXPECT_EQ(roundTrip->toJSON().dump(), json.dump());

    auto plain = compileString("card plain\ncost 1\n");
    ASSERT_TRUE(plain.valid);
    ASSERT_TRUE(plain.card.has_value());
    EXPECT_FALSE(plain.card->toJSON().contains("alternative_cost"));
    EXPECT_TRUE(plain.card->alternativeCost.empty());

    auto keywords = compileString(
        "card shade\n"
        "kind entity\n"
        "health 2\n"
        "cost 2\n"
        "keyword lifesteal\n"
        "keyword hexproof\n"
        "alt_cost discard 1\n");
    ASSERT_TRUE(keywords.valid) << keywords.toJSON().dump(2);
    ASSERT_TRUE(keywords.card.has_value());
    ASSERT_EQ(keywords.card->effects.size(), 2u);
    EXPECT_EQ(keywords.card->effects[0].payload.at("name").get<std::string>(), "lifesteal");
    EXPECT_FALSE(keywords.card->effects[0].payload.contains("amount"));
    EXPECT_EQ(keywords.card->effects[1].payload.at("name").get<std::string>(), "hexproof");
    EXPECT_EQ(keywords.card->alternativeCost.at("type").get<std::string>(), "discard");
}

TEST(CardDsl, RejectsMalformedExpressivenessDirectives) {
    auto badCheck = compileString("card odd\ncost 1\ncondition always damage 1 to enemy\n");
    EXPECT_FALSE(badCheck.valid);
    EXPECT_TRUE(hasError(badCheck, "invalid-argument"));

    auto badConditionValue = compileString(
        "card odd\ncost 1\ncondition self_hp_at_most -1 damage 1 to enemy\n");
    EXPECT_FALSE(badConditionValue.valid);
    EXPECT_TRUE(hasError(badConditionValue, "invalid-argument"));

    auto missingConditionEffect = compileString("card odd\ncost 1\ncondition self_controls_entity\n");
    EXPECT_FALSE(missingConditionEffect.valid);
    EXPECT_TRUE(hasError(missingConditionEffect, "invalid-syntax"));

    auto badConditionNested = compileString(
        "card odd\ncost 1\ncondition self_controls_entity trigger turn_start\n");
    EXPECT_FALSE(badConditionNested.valid);
    EXPECT_FALSE(badConditionNested.valid);

    auto badConditionTarget = compileString(
        "card odd\ncost 1\ncondition self_controls_entity damage 1 to ally\n");
    EXPECT_FALSE(badConditionTarget.valid);
    EXPECT_TRUE(hasError(badConditionTarget, "invalid-target"));

    auto badAltType = compileString("card odd\ncost 1\nalt_cost mana 2\n");
    EXPECT_FALSE(badAltType.valid);
    EXPECT_TRUE(hasError(badAltType, "invalid-argument"));

    auto badAltAmount = compileString("card odd\ncost 1\nalt_cost life 0\n");
    EXPECT_FALSE(badAltAmount.valid);
    EXPECT_TRUE(hasError(badAltAmount, "invalid-argument"));

    auto malformedAlt = compileString("card odd\ncost 1\nalt_cost life\n");
    EXPECT_FALSE(malformedAlt.valid);
    EXPECT_TRUE(hasError(malformedAlt, "invalid-syntax"));

    auto duplicateAlt = compileString("card odd\ncost 1\nalt_cost life 1\nalt_cost discard 1\n");
    EXPECT_FALSE(duplicateAlt.valid);
    EXPECT_TRUE(hasError(duplicateAlt, "duplicate-directive"));

    auto badKeyword = compileString(
        "card odd\nkind entity\nhealth 1\ncost 1\nkeyword flying\n");
    EXPECT_FALSE(badKeyword.valid);
    EXPECT_TRUE(hasError(badKeyword, "invalid-argument"));

    auto wardMissingAmount = compileString(
        "card odd\nkind entity\nhealth 1\ncost 1\nkeyword ward\n");
    EXPECT_FALSE(wardMissingAmount.valid);
    EXPECT_TRUE(hasError(wardMissingAmount, "invalid-argument"));

    auto wardZero = compileString(
        "card odd\nkind entity\nhealth 1\ncost 1\nkeyword ward 0\n");
    EXPECT_FALSE(wardZero.valid);
    EXPECT_TRUE(hasError(wardZero, "invalid-argument"));

    auto lifestealWithAmount = compileString(
        "card odd\ncost 1\nkeyword lifesteal 2\n");
    EXPECT_FALSE(lifestealWithAmount.valid);
    EXPECT_TRUE(hasError(lifestealWithAmount, "invalid-syntax"));

    auto malformedKeyword = compileString("card odd\ncost 1\nkeyword\n");
    EXPECT_FALSE(malformedKeyword.valid);
    EXPECT_TRUE(hasError(malformedKeyword, "invalid-syntax"));
}

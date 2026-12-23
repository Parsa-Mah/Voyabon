// voyabon-lsp - card DSL language server tests (P5.4).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "voyabon/lsp.hpp"

namespace {

namespace fs = std::filesystem;

static int testCounter = 0;

fs::path uniqueRootDir(const std::string& tag) {
    return fs::temp_directory_path() /
           ("voyabon-lsp-test-" + std::to_string(++testCounter) + "-" + tag);
}

void writeFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << content;
}

fs::path makeProject(const std::string& tag) {
    auto root = uniqueRootDir(tag);
    fs::remove_all(root);  // a crashed earlier run may have left files behind
    fs::create_directories(root / "cards");
    writeFile(root / "project.json", R"({ "name": "LspTest", "version": "0.1.0" })");
    writeFile(root / "cards" / "spark.dsl", "card spark\ncost 1\neffect damage 2 to enemy\n");
    return root;
}

std::vector<nlohmann::json> send(voyabon::lsp::Server& server, const nlohmann::json& message) {
    std::vector<nlohmann::json> out;
    EXPECT_TRUE(server.handle(message, out));
    return out;
}

nlohmann::json initializeMessage(const std::string& rootUri) {
    return nlohmann::json{
        {"jsonrpc", "2.0"},
        {"id", 1},
        {"method", "initialize"},
        {"params", {{"rootUri", rootUri}, {"capabilities", nlohmann::json::object()}}}};
}

nlohmann::json openMessage(const std::string& uri, const std::string& text) {
    return nlohmann::json{
        {"jsonrpc", "2.0"},
        {"method", "textDocument/didOpen"},
        {"params",
         {{"textDocument",
           {{"uri", uri}, {"languageId", "voyabon-dsl"}, {"version", 1}, {"text", text}}}}}};
}

bool hasCompletion(const std::vector<voyabon::lsp::CompletionItem>& items,
                   const std::string& label) {
    for (const auto& item : items) {
        if (item.label == label) return true;
    }
    return false;
}

}  // namespace

TEST(Lsp, DiagnoseSourceMapsCompilerLineAndRange) {
    const auto diagnostics = voyabon::lsp::diagnoseSource("card spark\ncost nope\n", "spark.dsl");

    ASSERT_EQ(diagnostics.size(), 1u);
    EXPECT_EQ(diagnostics[0].code, "invalid-argument");
    EXPECT_EQ(diagnostics[0].line, 2u);
    EXPECT_EQ(diagnostics[0].startCharacter, 0u);
    EXPECT_EQ(diagnostics[0].endCharacter, 9u);
}

TEST(Lsp, DiagnoseProjectIncludesUnsavedOverride) {
    const auto root = makeProject("override");
    const auto source = root / "cards" / "spark.dsl";

    const auto diagnostics = voyabon::lsp::diagnoseProject(
        root, source, "card spark\ncost -1\n");

    ASSERT_EQ(diagnostics.size(), 1u);
    EXPECT_EQ(diagnostics[0].code, "invalid-argument");
    EXPECT_EQ(diagnostics[0].line, 2u);

    fs::remove_all(root);
}

TEST(Lsp, DiagnoseProjectFindsDuplicateIdsAcrossBuffers) {
    const auto root = makeProject("duplicate");
    const auto second = root / "cards" / "mend.dsl";
    writeFile(second, "card mend\ncost 2\n");

    const auto diagnostics =
        voyabon::lsp::diagnoseProject(root, second, "card spark\ncost 2\n");

    ASSERT_EQ(diagnostics.size(), 1u);
    EXPECT_EQ(diagnostics[0].code, "duplicate-id");
    // Sources are compiled in filename order: mend.dsl (the override) first,
    // so the duplicate is attributed to spark.dsl, the later source.
    EXPECT_EQ(fs::path(diagnostics[0].file).filename(), "spark.dsl");

    fs::remove_all(root);
}

TEST(Lsp, HoverDocumentsDirectivesEffectsAndTargets) {
    const std::string source = "card spark\ncost 1\neffect damage 2 to enemy\n";

    const auto card = voyabon::lsp::hoverAt(source, 0, 1);
    ASSERT_TRUE(card.found);
    EXPECT_NE(card.markdown.find("card <id>"), std::string::npos);
    EXPECT_EQ(card.startCharacter, 0u);
    EXPECT_EQ(card.endCharacter, 4u);

    const auto effect = voyabon::lsp::hoverAt(source, 2, 8);
    ASSERT_TRUE(effect.found);
    EXPECT_NE(effect.markdown.find("Damage floors at 0"), std::string::npos);

    const auto target = voyabon::lsp::hoverAt(source, 2, 20);
    ASSERT_TRUE(target.found);
    EXPECT_NE(target.markdown.find("opposing player"), std::string::npos);

    EXPECT_FALSE(voyabon::lsp::hoverAt(source, 1, 6).found);
}

TEST(Lsp, CompletionOffersDirectivesEffectsAndTargets) {
    auto items = voyabon::lsp::completionAt("eff", 0, 3);
    ASSERT_EQ(items.size(), 1u);
    EXPECT_EQ(items[0].label, "effect");

    items = voyabon::lsp::completionAt("effect ", 0, 7);
    EXPECT_TRUE(hasCompletion(items, "damage"));
    EXPECT_TRUE(hasCompletion(items, "heal"));
    EXPECT_TRUE(hasCompletion(items, "draw"));

    items = voyabon::lsp::completionAt("effect damage 2 ", 0, 16);
    ASSERT_EQ(items.size(), 1u);
    EXPECT_EQ(items[0].label, "to");

    items = voyabon::lsp::completionAt("effect damage 2 to ", 0, 19);
    EXPECT_TRUE(hasCompletion(items, "self"));
    EXPECT_TRUE(hasCompletion(items, "enemy"));

    items = voyabon::lsp::completionAt("effect draw 2 ", 0, 14);
    ASSERT_EQ(items.size(), 1u);
    EXPECT_EQ(items[0].label, "to");

    EXPECT_TRUE(voyabon::lsp::completionAt("# eff", 0, 5).empty());
}

TEST(Lsp, HoverAndCompletionCoverInteractionDirectives) {
    const std::string source =
        "card spark\n"
        "cost 1\n"
        "timing instant\n"
        "trigger turn_start for self draw 1\n"
        "continuous damage 1 to enemy\n";

    const auto timing = voyabon::lsp::hoverAt(source, 2, 2);
    ASSERT_TRUE(timing.found);
    EXPECT_NE(timing.markdown.find("timing sorcery|instant"), std::string::npos);

    const auto trigger = voyabon::lsp::hoverAt(source, 3, 2);
    ASSERT_TRUE(trigger.found);
    EXPECT_NE(trigger.markdown.find("card_played"), std::string::npos);

    const auto continuous = voyabon::lsp::hoverAt(source, 4, 2);
    ASSERT_TRUE(continuous.found);
    EXPECT_NE(continuous.markdown.find("continuous <stat>"), std::string::npos);

    auto items = voyabon::lsp::completionAt("", 0, 0);
    EXPECT_TRUE(hasCompletion(items, "timing"));
    EXPECT_TRUE(hasCompletion(items, "trigger"));
    EXPECT_TRUE(hasCompletion(items, "continuous"));

    items = voyabon::lsp::completionAt("timing ", 0, 7);
    EXPECT_TRUE(hasCompletion(items, "sorcery"));
    EXPECT_TRUE(hasCompletion(items, "instant"));

    items = voyabon::lsp::completionAt("trigger ", 0, 8);
    EXPECT_TRUE(hasCompletion(items, "card_played"));
    EXPECT_TRUE(hasCompletion(items, "turn_start"));
    EXPECT_TRUE(hasCompletion(items, "damage_taken"));

    const std::string triggerSubjectPrefix = "trigger turn_start for ";
    items = voyabon::lsp::completionAt(triggerSubjectPrefix, 0,
                                       static_cast<std::uint32_t>(triggerSubjectPrefix.size()));
    EXPECT_TRUE(hasCompletion(items, "self"));
    EXPECT_TRUE(hasCompletion(items, "enemy"));
    EXPECT_TRUE(hasCompletion(items, "any"));

    items = voyabon::lsp::completionAt("continuous ", 0, 11);
    EXPECT_TRUE(hasCompletion(items, "damage"));
    EXPECT_TRUE(hasCompletion(items, "heal"));
    EXPECT_TRUE(hasCompletion(items, "draw"));

    const std::string continuousScopePrefix = "continuous damage 1 to ";
    items = voyabon::lsp::completionAt(continuousScopePrefix, 0,
                                       static_cast<std::uint32_t>(continuousScopePrefix.size()));
    EXPECT_TRUE(hasCompletion(items, "self"));
    EXPECT_TRUE(hasCompletion(items, "enemy"));
    EXPECT_TRUE(hasCompletion(items, "any"));
}

TEST(Lsp, FileUrisRoundTripAndRejectOtherSchemes) {
    const auto path = fs::temp_directory_path() / "voyabon lsp" / "caf\u00e9.dsl";
    const std::string uri = voyabon::lsp::pathToUri(path);
    EXPECT_EQ(uri.rfind("file:///", 0), 0);

    const auto parsed = voyabon::lsp::uriToPath(uri);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->lexically_normal(), fs::absolute(path).lexically_normal());

    EXPECT_FALSE(voyabon::lsp::uriToPath("https://example.com/card.dsl").has_value());
    const auto decoded = voyabon::lsp::uriToPath("file:///tmp/a%20b.dsl");
    ASSERT_TRUE(decoded.has_value());
    EXPECT_EQ(decoded->generic_string(), "/tmp/a b.dsl");
}

TEST(Lsp, FramingRoundTripsContentLengthMessages) {
    std::stringstream stream;
    const nlohmann::json message = {
        {"jsonrpc", "2.0"}, {"id", 7}, {"method", "shutdown"}};
    voyabon::lsp::writeMessage(stream, message);

    const std::string framed = stream.str();
    EXPECT_EQ(framed.rfind("Content-Length: ", 0), 0);
    EXPECT_NE(framed.find("\r\n\r\n"), std::string::npos);

    const auto decoded = voyabon::lsp::readMessage(stream);
    ASSERT_TRUE(decoded.has_value());
    EXPECT_EQ(*decoded, message);
    EXPECT_FALSE(voyabon::lsp::readMessage(stream).has_value());
}

TEST(Lsp, FramingRejectsMalformedAndOversizedMessages) {
    std::stringstream missingLength("Content-Type: application/json\r\n\r\n{}");
    EXPECT_FALSE(voyabon::lsp::readMessage(missingLength).has_value());

    std::stringstream invalidJson("Content-Length: 3\r\n\r\nnot-json");
    EXPECT_FALSE(voyabon::lsp::readMessage(invalidJson).has_value());

    std::stringstream oversized("Content-Length: 999999999999\r\n\r\n");
    EXPECT_FALSE(voyabon::lsp::readMessage(oversized).has_value());
}

TEST(Lsp, ServerInitializesAndPublishesDiagnostics) {
    const auto root = makeProject("server");
    const std::string uri = voyabon::lsp::pathToUri(root / "cards" / "spark.dsl");

    voyabon::lsp::Server server;
    auto out = send(server, initializeMessage(voyabon::lsp::pathToUri(root)));

    ASSERT_EQ(out.size(), 1u);
    EXPECT_TRUE(out[0]["result"]["capabilities"]["hoverProvider"].get<bool>());
    EXPECT_EQ(server.projectPath().lexically_normal(), fs::absolute(root).lexically_normal());

    out = send(server, openMessage(uri, "card spark\ncost nope\n"));
    ASSERT_EQ(out.size(), 1u);
    ASSERT_EQ(out[0]["method"], "textDocument/publishDiagnostics");
    ASSERT_EQ(out[0]["params"]["diagnostics"].size(), 1u);
    EXPECT_EQ(out[0]["params"]["diagnostics"][0]["code"], "invalid-argument");
    EXPECT_EQ(out[0]["params"]["diagnostics"][0]["range"]["start"]["line"], 1);

    const nlohmann::json change = {
        {"jsonrpc", "2.0"},
        {"method", "textDocument/didChange"},
        {"params",
         {{"textDocument", {{"uri", uri}, {"version", 2}}},
          {"contentChanges", nlohmann::json::array({{{"text", "card spark\ncost 1\n"}}})}}}};
    out = send(server, change);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_TRUE(out[0]["params"]["diagnostics"].empty());

    const nlohmann::json close = {
        {"jsonrpc", "2.0"},
        {"method", "textDocument/didClose"},
        {"params", {{"textDocument", {{"uri", uri}}}}}};
    out = send(server, close);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_TRUE(out[0]["params"]["diagnostics"].empty());

    fs::remove_all(root);
}

TEST(Lsp, ServerAnswersHoverAndCompletion) {
    const auto root = makeProject("features");
    const std::string uri = voyabon::lsp::pathToUri(root / "cards" / "spark.dsl");

    voyabon::lsp::Server server(root);
    send(server, initializeMessage(voyabon::lsp::pathToUri(root)));
    send(server, openMessage(uri, "card spark\ncost 1\neffect damage 2 to enemy\n"));

    const nlohmann::json hover = {
        {"jsonrpc", "2.0"},
        {"id", 2},
        {"method", "textDocument/hover"},
        {"params",
         {{"textDocument", {{"uri", uri}}}, {"position", {{"line", 2}, {"character", 8}}}}}};
    auto out = send(server, hover);
    ASSERT_EQ(out.size(), 1u);
    ASSERT_TRUE(out[0].contains("result"));
    EXPECT_EQ(out[0]["result"]["contents"]["kind"], "markdown");
    EXPECT_NE(out[0]["result"]["contents"]["value"].get<std::string>().find("damage"),
              std::string::npos);

    const nlohmann::json completion = {
        {"jsonrpc", "2.0"},
        {"id", 3},
        {"method", "textDocument/completion"},
        {"params",
         {{"textDocument", {{"uri", uri}}}, {"position", {{"line", 2}, {"character", 7}}}}}};
    out = send(server, completion);
    ASSERT_EQ(out.size(), 1u);
    const auto& items = out[0]["result"]["items"];
    ASSERT_GE(items.size(), 3u);
    EXPECT_EQ(out[0]["result"]["isIncomplete"], false);

    fs::remove_all(root);
}

TEST(Lsp, ServerRejectsUnknownRequestAndRequiresInitialize) {
    voyabon::lsp::Server server;

    const nlohmann::json hoverBefore = {
        {"jsonrpc", "2.0"},
        {"id", 1},
        {"method", "textDocument/hover"},
        {"params",
         {{"textDocument", {{"uri", "file:///tmp/a.dsl"}}},
          {"position", {{"line", 0}, {"character", 0}}}}}};
    auto out = send(server, hoverBefore);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0]["error"]["code"], -32002);

    send(server, initializeMessage("file:///tmp"));

    const nlohmann::json unknown = {
        {"jsonrpc", "2.0"}, {"id", 2}, {"method", "textDocument/bogus"}};
    out = send(server, unknown);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0]["error"]["code"], -32601);
}

TEST(Lsp, MalformedPositionsAreTreatedAsZero) {
    voyabon::lsp::Server server("/tmp");
    send(server, initializeMessage("file:///tmp"));
    const std::string uri = "file:///tmp/voyabon-lsp-malformed.dsl";
    send(server, openMessage(uri, "card spark\ncost 1\n"));

    const nlohmann::json hover = {
        {"jsonrpc", "2.0"},
        {"id", 5},
        {"method", "textDocument/hover"},
        {"params",
         {{"textDocument", {{"uri", uri}}},
          {"position", {{"line", "zero"}, {"character", true}}}}}};
    const auto out = send(server, hover);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_TRUE(out[0].contains("result"));
}

TEST(Lsp, ServerShutdownAndExitControlTheLoop) {
    voyabon::lsp::Server server("/tmp");
    send(server, initializeMessage("file:///tmp"));

    const nlohmann::json shutdown = {
        {"jsonrpc", "2.0"}, {"id", 9}, {"method", "shutdown"}};
    std::vector<nlohmann::json> out;
    ASSERT_TRUE(server.handle(shutdown, out));
    ASSERT_EQ(out.size(), 1u);
    EXPECT_TRUE(out[0]["result"].is_null());
    EXPECT_TRUE(server.shutdownRequested());

    const nlohmann::json exit = {{"jsonrpc", "2.0"}, {"method", "exit"}};
    out.clear();
    EXPECT_FALSE(server.handle(exit, out));
    EXPECT_TRUE(server.exitRequested());
    EXPECT_TRUE(out.empty());
}

TEST(Lsp, HoverAndCompletionCoverEntityAndZoneDirectives) {
    const std::string source =
        "card sentinel\n"
        "kind entity\n"
        "health 3\n"
        "cost 2\n"
        "effect destroy enemy_entity\n"
        "effect discard 1 to enemy\n";

    const auto kind = voyabon::lsp::hoverAt(source, 1, 2);
    ASSERT_TRUE(kind.found);
    EXPECT_NE(kind.markdown.find("kind spell|entity"), std::string::npos);

    const auto health = voyabon::lsp::hoverAt(source, 2, 2);
    ASSERT_TRUE(health.found);
    EXPECT_NE(health.markdown.find("health <integer>"), std::string::npos);

    const auto destroy = voyabon::lsp::hoverAt(source, 4, 10);
    ASSERT_TRUE(destroy.found);
    EXPECT_NE(destroy.markdown.find("destroy <self_entity|enemy_entity>"), std::string::npos);

    const auto discard = voyabon::lsp::hoverAt(source, 5, 10);
    ASSERT_TRUE(discard.found);
    EXPECT_NE(discard.markdown.find("discard <amount>"), std::string::npos);

    const auto entityTarget = voyabon::lsp::hoverAt(source, 4, 20);
    ASSERT_TRUE(entityTarget.found);
    EXPECT_NE(entityTarget.markdown.find("opponent's board"), std::string::npos);

    auto items = voyabon::lsp::completionAt("", 0, 0);
    EXPECT_TRUE(hasCompletion(items, "kind"));
    EXPECT_TRUE(hasCompletion(items, "health"));

    items = voyabon::lsp::completionAt("kind ", 0, 5);
    EXPECT_TRUE(hasCompletion(items, "spell"));
    EXPECT_TRUE(hasCompletion(items, "entity"));

    items = voyabon::lsp::completionAt("effect ", 0, 7);
    EXPECT_TRUE(hasCompletion(items, "destroy"));
    EXPECT_TRUE(hasCompletion(items, "exile"));
    EXPECT_TRUE(hasCompletion(items, "discard"));

    items = voyabon::lsp::completionAt("effect destroy ", 0, 15);
    EXPECT_TRUE(hasCompletion(items, "self_entity"));
    EXPECT_TRUE(hasCompletion(items, "enemy_entity"));
    EXPECT_FALSE(hasCompletion(items, "self"));

    items = voyabon::lsp::completionAt("effect damage 2 to ", 0, 19);
    EXPECT_TRUE(hasCompletion(items, "self"));
    EXPECT_TRUE(hasCompletion(items, "enemy"));
    EXPECT_TRUE(hasCompletion(items, "self_entity"));
    EXPECT_TRUE(hasCompletion(items, "enemy_entity"));

    items = voyabon::lsp::completionAt("effect draw 1 to ", 0, 17);
    EXPECT_TRUE(hasCompletion(items, "self"));
    EXPECT_TRUE(hasCompletion(items, "enemy"));
    EXPECT_FALSE(hasCompletion(items, "self_entity"));
}


TEST(Lsp, HoverAndCompletionCoverExpressivenessDirectives) {
    const std::string source =
        "card ironclad\n"
        "kind entity\n"
        "health 4\n"
        "cost 3\n"
        "alt_cost life 2\n"
        "keyword ward 1\n"
        "condition enemy_hp_at_most 8 damage 2 to enemy\n";

    const auto altCost = voyabon::lsp::hoverAt(source, 4, 2);
    ASSERT_TRUE(altCost.found);
    EXPECT_NE(altCost.markdown.find("alt_cost life|discard"), std::string::npos);

    const auto keyword = voyabon::lsp::hoverAt(source, 5, 2);
    ASSERT_TRUE(keyword.found);
    EXPECT_NE(keyword.markdown.find("keyword ward"), std::string::npos);

    const auto condition = voyabon::lsp::hoverAt(source, 6, 2);
    ASSERT_TRUE(condition.found);
    EXPECT_NE(condition.markdown.find("condition <check>"), std::string::npos);

    const auto check = voyabon::lsp::hoverAt(source, 6, 12);
    ASSERT_TRUE(check.found);
    EXPECT_NE(check.markdown.find("enemy_hp_at_most"), std::string::npos);

    auto items = voyabon::lsp::completionAt("", 0, 0);
    EXPECT_TRUE(hasCompletion(items, "condition"));
    EXPECT_TRUE(hasCompletion(items, "keyword"));
    EXPECT_TRUE(hasCompletion(items, "alt_cost"));

    items = voyabon::lsp::completionAt("alt_cost ", 0, 9);
    EXPECT_TRUE(hasCompletion(items, "life"));
    EXPECT_TRUE(hasCompletion(items, "discard"));

    items = voyabon::lsp::completionAt("keyword ", 0, 8);
    EXPECT_TRUE(hasCompletion(items, "ward"));
    EXPECT_TRUE(hasCompletion(items, "lifesteal"));
    EXPECT_TRUE(hasCompletion(items, "hexproof"));

    items = voyabon::lsp::completionAt("condition ", 0, 10);
    EXPECT_TRUE(hasCompletion(items, "self_hp_at_most"));
    EXPECT_TRUE(hasCompletion(items, "enemy_hp_at_most"));
    EXPECT_TRUE(hasCompletion(items, "self_controls_entity"));
    EXPECT_TRUE(hasCompletion(items, "enemy_controls_entity"));
    EXPECT_TRUE(hasCompletion(items, "self_hand_at_least"));
    EXPECT_TRUE(hasCompletion(items, "enemy_hand_at_least"));

    items = voyabon::lsp::completionAt("condition self_controls_entity ", 0, 31);
    EXPECT_TRUE(hasCompletion(items, "damage"));
    EXPECT_TRUE(hasCompletion(items, "destroy"));

    // The new source compiles with no diagnostics.
    EXPECT_TRUE(voyabon::lsp::diagnoseSource(source, "ironclad.dsl").empty());
}

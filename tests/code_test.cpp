// voyabon-code - generated SDK catalog, search, and QuickJS runtime tests (P5.6).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "voyabon/api.hpp"
#include "voyabon/code.hpp"

namespace {

namespace fs = std::filesystem;
using namespace voyabon;
using namespace voyabon::code;

const char* kScript = R"(
const cards = voyabon.card.list();
return cards.length + ":" + cards[0].card.id;
)";

HostHandler cardsHost() {
    return [](const HostCall& call) {
        if (call.method == "card.list") {
            return HostResult::success(nlohmann::json::array(
                {nlohmann::json{{"card", {{"id", "spark"}}}, {"etag", "0x1"}}}));
        }
        return HostResult::failure("missing-scope", "token lacks the required scope",
                                   nlohmann::json{{"missing", "read"}});
    };
}

ExecutionResult run(const std::string& script, HostHandler host) {
    auto runtime = makeQuickJsRuntime();
    EXPECT_NE(runtime, nullptr);
    static const Catalog catalog = Catalog::fromDescribe(api::Client::describe());
    RuntimeLimits limits;
    return runtime->run(catalog.sdkSource(), script, std::move(host), limits);
}

struct TempDocs {
    fs::path root;

    TempDocs() {
        root = fs::temp_directory_path() /
               ("vbcodedocs-" + std::to_string(::testing::UnitTest::GetInstance()
                                                   ->current_test_info()
                                                   ->line()));
        fs::remove_all(root);
        fs::create_directories(root);
    }
    ~TempDocs() {
        std::error_code error;
        fs::remove_all(root, error);
    }

    void write(const std::string& name, const std::string& text) {
        fs::create_directories((root / name).parent_path());
        std::ofstream out(root / name, std::ios::binary | std::ios::trunc);
        out << text;
    }
};

}  // namespace

TEST(CodeCatalog, GeneratedSdkAndTypesComeFromDescribe) {
    const auto describe = api::Client::describe();
    const Catalog catalog = Catalog::fromDescribe(describe);
    ASSERT_FALSE(catalog.methods().empty());
    EXPECT_EQ(catalog.methods().size(), describe.at("methods").size());

    const std::string& sdk = catalog.sdkSource();
    EXPECT_NE(sdk.find("global.voyabon = Object.freeze(voyabon)"), std::string::npos);
    EXPECT_NE(sdk.find("voyabon.card.list = function"), std::string::npos);
    EXPECT_NE(sdk.find("voyabon.simulation.diagnoseReplay = function"), std::string::npos);
    EXPECT_NE(sdk.find("\"card.get\":{\"id\":\"string\"}"), std::string::npos);
    EXPECT_NE(sdk.find("\"simulation.massSimulate\":{\"jobs\":\"integer\""),
              std::string::npos);
    EXPECT_NE(sdk.find("\"check.run\":{\"compile\":\"boolean\""), std::string::npos);

    // Dynamic write metadata is part of describe() and the generated SDK view.
    bool sawCheckWriteWhen = false;
    bool sawSimulationWriteWhen = false;
    for (const auto& method : describe.at("methods")) {
        const std::string name = method.at("name").get<std::string>();
        if (name == "check.run" && method.value("write_when", nlohmann::json::array()) ==
                                       nlohmann::json::array({"compile"})) {
            sawCheckWriteWhen = true;
        }
        if (name == "simulation.massSimulate" &&
            method.value("write_when", nlohmann::json::array()) ==
                nlohmann::json::array({"logPath"})) {
            sawSimulationWriteWhen = true;
        }
    }
    EXPECT_TRUE(sawCheckWriteWhen);
    EXPECT_TRUE(sawSimulationWriteWhen);

    const std::string& types = catalog.typescriptDefinitions();
    EXPECT_NE(types.find("export interface VoyabonSdk"), std::string::npos);
    EXPECT_NE(types.find("card: {"), std::string::npos);
    EXPECT_NE(types.find("get(params?: {id?: string}): unknown;"), std::string::npos);
    EXPECT_NE(types.find("create(params?: {card?: Record<string, unknown>}): unknown;"),
              std::string::npos);
    EXPECT_NE(types.find("writes when: compile"), std::string::npos);
    EXPECT_NE(types.find("writes when: logPath"), std::string::npos);

    // Deterministic generation.
    const Catalog again = Catalog::fromDescribe(describe);
    EXPECT_EQ(again.sdkSource(), sdk);
    EXPECT_EQ(again.typescriptDefinitions(), types);
}

TEST(CodeCatalog, SearchMethodsSchemasAndDocs) {
    const Catalog catalog = Catalog::fromDescribe(api::Client::describe());
    SearchOptions options;
    options.query = "card";
    options.kinds = {kFacetMethods};
    options.limit = 20;
    nlohmann::json results = catalog.search(options);
    ASSERT_TRUE(results.contains("results"));
    ASSERT_FALSE(results.at("results").empty());
    EXPECT_EQ(results.at("results").front().at("kind"), "method");
    bool sawCardList = false;
    bool sawCardCreate = false;
    for (const auto& hit : results.at("results")) {
        const std::string name = hit.at("name").get<std::string>();
        if (name == "card.list") sawCardList = true;
        if (name == "card.create") sawCardCreate = true;
        EXPECT_EQ(hit.at("kind"), "method");
    }
    EXPECT_TRUE(sawCardList);
    EXPECT_TRUE(sawCardCreate);

    options.kinds = {kFacetSchemas};
    options.query = "CardView";
    results = catalog.search(options);
    ASSERT_FALSE(results.at("results").empty());
    EXPECT_EQ(results.at("results").front().at("kind"), "schema");
    EXPECT_EQ(results.at("results").front().at("name"), "CardView");

    TempDocs docs;
    docs.write("guide.md",
               "# Guide\nUse the card manifest to find ids.\nThe spark card is fast.\n");
    docs.write("nested/notes.md", "Unrelated words.\nSpark synergy notes.\n");
    options.kinds = {kFacetDocs};
    options.query = "spark";
    options.docsRoot = docs.root;
    results = catalog.search(options);
    ASSERT_FALSE(results.at("results").empty());
    EXPECT_EQ(results.at("results").front().at("kind"), "docs");
    bool sawGuide = false;
    bool sawNested = false;
    for (const auto& hit : results.at("results")) {
        const std::string path = hit.at("path").get<std::string>();
        if (path == "guide.md") sawGuide = true;
        if (path == "nested/notes.md") sawNested = true;
        EXPECT_GT(hit.at("line").get<std::size_t>(), 0u);
        EXPECT_LE(hit.at("text").get<std::string>().size(), kMaxSnippetBytes + 3);
    }
    EXPECT_TRUE(sawGuide);
    EXPECT_TRUE(sawNested);

    options.kinds = {"bogus"};
    const nlohmann::json invalid = catalog.search(options);
    EXPECT_TRUE(invalid.contains("error"));
}

TEST(CodeCatalog, SearchLimitAndEmptyQuery) {
    const Catalog catalog = Catalog::fromDescribe(api::Client::describe());
    SearchOptions options;
    options.limit = 2;
    options.kinds = {kFacetMethods, kFacetSchemas};
    const nlohmann::json results = catalog.search(options);
    EXPECT_EQ(results.at("results").size(), 2u);
    EXPECT_EQ(results.at("count"), 2u);
}

TEST(CodeRuntime, EvaluatesAndReturnsJson) {
    ExecutionResult result = run("return {answer: 6 * 7, nested: {ok: true}};", cardsHost());
    ASSERT_TRUE(result.ok) << result.message;
    EXPECT_EQ(result.value.at("answer"), 42);
    EXPECT_TRUE(result.value.at("nested").at("ok").get<bool>());
    EXPECT_EQ(result.hostCalls, 0u);
}

TEST(CodeRuntime, CallsGeneratedSdkHostFunctions) {
    ExecutionResult result = run(kScript, cardsHost());
    ASSERT_TRUE(result.ok) << result.message;
    EXPECT_EQ(result.value, "1:spark");
    EXPECT_EQ(result.hostCalls, 1u);

    const nlohmann::json json = result.toJSON();
    EXPECT_TRUE(json.at("ok").get<bool>());
    EXPECT_EQ(json.at("host_calls"), 1);
}

TEST(CodeRuntime, LocalArgumentValidation) {
    ExecutionResult result = run("return voyabon.card.get({id: 7});", cardsHost());
    EXPECT_FALSE(result.ok);
    EXPECT_EQ(result.code, "invalid-param");
    EXPECT_EQ(result.hostCalls, 0u);

    result = run("return voyabon.card.list({unexpected: true});", cardsHost());
    EXPECT_FALSE(result.ok);
    EXPECT_EQ(result.code, "unknown-param");
    EXPECT_EQ(result.hostCalls, 0u);
}

TEST(CodeRuntime, PropagatesHostScopeErrors) {
    const std::string script = R"(
return voyabon.card.create({card: {id: "x", name: "X", cost: 1, effects: []}});
)";
    ExecutionResult result = run(script, cardsHost());
    EXPECT_FALSE(result.ok);
    EXPECT_EQ(result.code, "missing-scope");
    EXPECT_EQ(result.data.at("missing"), "read");
    EXPECT_EQ(result.hostCalls, 1u);
}

TEST(CodeRuntime, ScriptsCanCatchHostErrors) {
    const std::string script = R"(
try {
  voyabon.card.create({card: {id: "x", name: "X", cost: 1, effects: []}});
} catch (error) {
  return {code: error.service_code, data: error.data};
}
)";
    ExecutionResult result = run(script, cardsHost());
    ASSERT_TRUE(result.ok) << result.message;
    EXPECT_EQ(result.value.at("code"), "missing-scope");
    EXPECT_EQ(result.value.at("data").at("missing"), "read");
}

TEST(CodeRuntime, NoAmbientCapabilities) {
    const std::string script = R"(
return {
  std: typeof std,
  os: typeof os,
  require: typeof require,
  process: typeof process,
  fetch: typeof fetch,
  module: typeof module,
  console: typeof console
};
)";
    ExecutionResult result = run(script, cardsHost());
    ASSERT_TRUE(result.ok) << result.message;
    for (const auto& [key, value] : result.value.items()) {
        EXPECT_EQ(value, "undefined") << key;
    }
}

TEST(CodeRuntime, CapsNestedCalls) {
    auto runtime = makeQuickJsRuntime();
    static const Catalog catalog = Catalog::fromDescribe(api::Client::describe());
    RuntimeLimits limits;
    limits.maxCalls = 3;
    std::size_t hostCalls = 0;
    const std::string script = R"(
let count = 0;
try {
  for (;;) { voyabon.project.inspect(); count += 1; }
} catch (error) {
  return {count: count, code: error.code};
}
)";
    auto host = [&hostCalls](const HostCall&) {
        ++hostCalls;
        return HostResult::success(nlohmann::json{{"valid", true}});
    };
    ExecutionResult result = runtime->run(catalog.sdkSource(), script, host, limits);
    ASSERT_TRUE(result.ok) << result.message;
    EXPECT_EQ(result.value.at("count"), 3);
    EXPECT_EQ(result.value.at("code"), "call-limit");
    EXPECT_EQ(result.hostCalls, 3u);
    EXPECT_EQ(hostCalls, 3u);
}

TEST(CodeRuntime, StopsInfiniteLoops) {
    auto runtime = makeQuickJsRuntime();
    static const Catalog catalog = Catalog::fromDescribe(api::Client::describe());
    RuntimeLimits limits;
    limits.timeoutMs = kMinTimeoutMs;
    ExecutionResult result =
        runtime->run(catalog.sdkSource(), "while (true) {}\nreturn 1;", cardsHost(), limits);
    EXPECT_FALSE(result.ok);
    EXPECT_TRUE(result.code == "timeout" || result.code == "step-limit")
        << result.code << ": " << result.message;
}

TEST(CodeRuntime, EnforcesMemoryLimit) {
    auto runtime = makeQuickJsRuntime();
    static const Catalog catalog = Catalog::fromDescribe(api::Client::describe());
    RuntimeLimits limits;
    limits.maxMemoryBytes = 4 * 1024 * 1024;
    const std::string script = R"(
const values = [];
for (;;) values.push("x".repeat(4096));
return values.length;
)";
    ExecutionResult result =
        runtime->run(catalog.sdkSource(), script, cardsHost(), limits);
    EXPECT_FALSE(result.ok);
    EXPECT_TRUE(result.code == "memory" || result.code == "script-error")
        << result.code << ": " << result.message;
}

TEST(CodeRuntime, StopsDeepRecursion) {
    ExecutionResult result =
        run("function recurse() { return recurse(); } return recurse();", cardsHost());
    EXPECT_FALSE(result.ok);
    EXPECT_FALSE(result.code.empty());
}

TEST(CodeRuntime, EnforcesOutputLimit) {
    auto runtime = makeQuickJsRuntime();
    static const Catalog catalog = Catalog::fromDescribe(api::Client::describe());
    RuntimeLimits limits;
    limits.maxOutputBytes = 1024;
    ExecutionResult result =
        runtime->run(catalog.sdkSource(), "return \"x\".repeat(4096);", cardsHost(), limits);
    EXPECT_FALSE(result.ok);
    EXPECT_EQ(result.code, "output-limit");
    EXPECT_GT(result.outputBytes, limits.maxOutputBytes);
}

TEST(CodeRuntime, RejectsOversizedScripts) {
    auto runtime = makeQuickJsRuntime();
    static const Catalog catalog = Catalog::fromDescribe(api::Client::describe());
    RuntimeLimits limits;
    const std::string script(kMaxScriptBytes + 1, ' ');
    ExecutionResult result =
        runtime->run(catalog.sdkSource(), script, cardsHost(), limits);
    EXPECT_FALSE(result.ok);
    EXPECT_EQ(result.code, "script-too-large");
}

TEST(CodeRuntime, ReportsScriptErrors) {
    ExecutionResult result = run("throw new Error(\"boom\");", cardsHost());
    EXPECT_FALSE(result.ok);
    EXPECT_EQ(result.code, "script-error");
    EXPECT_NE(result.message.find("boom"), std::string::npos);
}

TEST(CodeRuntime, DetectsNonJsonResults) {
    ExecutionResult result = run("return function () {};", cardsHost());
    // A function stringifies to undefined; the runtime reports a null value.
    ASSERT_TRUE(result.ok) << result.message;
    EXPECT_TRUE(result.value.is_null());
}

TEST(CodeRuntime, IsDeterministicForIdenticalInputs) {
    const ExecutionResult first = run(kScript, cardsHost());
    const ExecutionResult second = run(kScript, cardsHost());
    ASSERT_TRUE(first.ok);
    ASSERT_TRUE(second.ok);
    EXPECT_EQ(first.toJSON().dump(), second.toJSON().dump());
}

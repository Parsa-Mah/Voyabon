// voyabon-api - deterministic three-way JSON merge tests (Phase 7.1).
#include <gtest/gtest.h>

#include <string>

#include "voyabon/api.hpp"

namespace {

using nlohmann::json;
using voyabon::api::JsonMergeOptions;
using voyabon::api::JsonMergeResult;
using voyabon::api::mergeJsonDocuments;

JsonMergeResult mergeOrFail(const json& base, const json& local, const json& remote,
                            const JsonMergeOptions& options = {}) {
    auto result = mergeJsonDocuments(base, local, remote, options);
    EXPECT_TRUE(result.has_value());
    if (!result.has_value()) return {};
    return *result;
}

}  // namespace

TEST(JsonMerge, NonOverlappingObjectChangesMergeCleanly) {
    const json base = {{"name", "Spark"}, {"cost", 1}, {"effects", json::array()}};
    json local = base;
    local["name"] = "Sparkle";
    json remote = base;
    remote["cost"] = 2;

    const auto result = mergeOrFail(base, local, remote);
    EXPECT_TRUE(result.clean) << result.toJSON().dump(2);
    EXPECT_TRUE(result.conflicts.empty());
    EXPECT_EQ(result.merged["name"], "Sparkle");
    EXPECT_EQ(result.merged["cost"], 2);
}

TEST(JsonMerge, IdenticalChangesCoalesce) {
    const json base = {{"name", "Spark"}};
    const json local = {{"name", "Sparkle"}};
    const json remote = {{"name", "Sparkle"}};

    const auto result = mergeOrFail(base, local, remote);
    EXPECT_TRUE(result.clean);
    EXPECT_EQ(result.merged["name"], "Sparkle");
}

TEST(JsonMerge, ScalarConflictReportsPointerAndValues) {
    const json base = {{"name", "Spark"}};
    const json local = {{"name", "Local"}};
    const json remote = {{"name", "Remote"}};

    const auto result = mergeOrFail(base, local, remote);
    EXPECT_FALSE(result.clean);
    ASSERT_EQ(result.conflicts.size(), 1u);
    const auto& conflict = result.conflicts.front();
    EXPECT_EQ(conflict.path, "/name");
    EXPECT_EQ(conflict.reason, "both-modified");
    EXPECT_EQ(conflict.base, "Spark");
    EXPECT_EQ(conflict.local, "Local");
    EXPECT_EQ(conflict.remote, "Remote");
    EXPECT_EQ(result.merged["name"], "Local");
}

TEST(JsonMerge, BothAddedDifferentValuesConflict) {
    const json base = json::object();
    const json local = {{"tags", json::array({"a"})}};
    const json remote = {{"tags", json::array({"b"})}};

    const auto result = mergeOrFail(base, local, remote);
    EXPECT_FALSE(result.clean);
    ASSERT_EQ(result.conflicts.size(), 1u);
    EXPECT_EQ(result.conflicts.front().path, "/tags");
    EXPECT_EQ(result.conflicts.front().reason, "both-added");
    EXPECT_FALSE(result.conflicts.front().basePresent);
    EXPECT_EQ(result.merged["tags"], json::array({"a"}));
}

TEST(JsonMerge, DeleteVersusUnchangedDeletes) {
    const json base = {{"a", 1}, {"b", 2}};
    const json local = {{"b", 2}};
    const json remote = base;

    const auto result = mergeOrFail(base, local, remote);
    EXPECT_TRUE(result.clean);
    EXPECT_FALSE(result.merged.contains("a"));
    EXPECT_EQ(result.merged["b"], 2);
}

TEST(JsonMerge, DeleteVersusModifyConflicts) {
    const json base = {{"a", 1}, {"b", 2}};
    const json local = {{"b", 2}};
    const json remote = {{"a", 3}, {"b", 2}};

    const auto result = mergeOrFail(base, local, remote);
    EXPECT_FALSE(result.clean);
    ASSERT_EQ(result.conflicts.size(), 1u);
    EXPECT_EQ(result.conflicts.front().path, "/a");
    EXPECT_EQ(result.conflicts.front().reason, "delete-modify");
    EXPECT_TRUE(result.conflicts.front().basePresent);
    EXPECT_FALSE(result.conflicts.front().localPresent);
    EXPECT_TRUE(result.conflicts.front().remotePresent);
    EXPECT_FALSE(result.merged.contains("a"));
}

TEST(JsonMerge, ArraysAreAtomic) {
    const json base = {{"x", json::array({1, 2})}};
    json local = base;
    local["x"] = json::array({1, 2, 3});
    const json remote = base;

    auto result = mergeOrFail(base, local, remote);
    EXPECT_TRUE(result.clean);
    EXPECT_EQ(result.merged["x"], json::array({1, 2, 3}));

    json remoteChanged = base;
    remoteChanged["x"] = json::array({1});
    result = mergeOrFail(base, local, remoteChanged);
    EXPECT_FALSE(result.clean);
    ASSERT_EQ(result.conflicts.size(), 1u);
    EXPECT_EQ(result.conflicts.front().reason, "array-conflict");
    EXPECT_EQ(result.merged["x"], json::array({1, 2, 3}));
}

TEST(JsonMerge, NestedPathsEscapeJsonPointerTokens) {
    const json base = {{"a/b~c", 1}};
    json local = base;
    local["a/b~c"] = 2;
    json remote = base;
    remote["a/b~c"] = 3;

    const auto result = mergeOrFail(base, local, remote);
    EXPECT_FALSE(result.clean);
    ASSERT_EQ(result.conflicts.size(), 1u);
    EXPECT_EQ(result.conflicts.front().path, "/a~1b~0c");
}

TEST(JsonMerge, TypeMismatchIsReported) {
    const json base = {{"x", 1}};
    const json local = {{"x", "one"}};
    const json remote = {{"x", 2}};

    const auto result = mergeOrFail(base, local, remote);
    EXPECT_FALSE(result.clean);
    ASSERT_EQ(result.conflicts.size(), 1u);
    EXPECT_EQ(result.conflicts.front().reason, "type-mismatch");
}

TEST(JsonMerge, SameSideChangesBothSidesAreClean) {
    const json base = {{"a", 1}};
    const json local = {{"a", 2}};
    const json remote = {{"a", 2}};

    const auto result = mergeOrFail(base, local, remote);
    EXPECT_TRUE(result.clean);
    EXPECT_EQ(result.merged["a"], 2);
}

TEST(JsonMerge, DepthLimitFailsClosed) {
    const json base = {{"a", {{"b", 1}}}};
    const json local = {{"a", {{"b", 2}}}};
    const json remote = {{"a", {{"b", 3}}}};

    JsonMergeOptions options;
    options.maxDepth = 0;
    auto result = mergeJsonDocuments(base, local, remote, options);
    ASSERT_FALSE(result.has_value());
    ASSERT_FALSE(result.error().empty());
    EXPECT_EQ(result.error().first()->code, "merge-too-deep");
}

TEST(JsonMerge, ConflictCapMarksResultTruncated) {
    const json base = {{"a", 1}, {"b", 2}, {"c", 3}};
    const json local = {{"a", 10}, {"b", 20}, {"c", 30}};
    const json remote = {{"a", 11}, {"b", 21}, {"c", 31}};

    JsonMergeOptions options;
    options.maxConflicts = 2;
    const auto result = mergeOrFail(base, local, remote, options);
    EXPECT_FALSE(result.clean);
    EXPECT_TRUE(result.truncated);
    EXPECT_EQ(result.conflicts.size(), 2u);
}

TEST(JsonMerge, RootScalarConflictUsesRootPointer) {
    const auto result = mergeOrFail(json(1), json(2), json(3));
    EXPECT_FALSE(result.clean);
    ASSERT_EQ(result.conflicts.size(), 1u);
    EXPECT_EQ(result.conflicts.front().path, "");
    EXPECT_EQ(result.conflicts.front().reason, "both-modified");
    EXPECT_EQ(result.merged, 2);
}

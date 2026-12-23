// voyabon-core - hash + PRNG determinism tests.
// Known-answer vectors produced independently (see PR fixture) - verified
// against a reference implementation, not the C++ code itself.
#include <gtest/gtest.h>

#include "voyabon/hash.hpp"
#include "voyabon/rng.hpp"
#include "voyabon/util.hpp"

namespace {

TEST(FNV1AHash, KnownVectors) {
    using voyabon::core::fnv1a64;
    EXPECT_EQ(fnv1a64(""), 0xcbf29ce484222325ULL);
    EXPECT_EQ(fnv1a64("a"), 0xaf63dc4c8601ec8cULL);
    EXPECT_EQ(fnv1a64("deck"), 0xa5b51767424f5c08ULL);
}

TEST(FNV1AHash, NeverStdHash) {
    // FNV-1a depends only on the bytes - no process/time/random state.
    // Same input always yields the same output.
    EXPECT_EQ(voyabon::core::fnv1a64("same input"), voyabon::core::fnv1a64("same input"));
}

TEST(HashHex, RoundTrip) {
    auto hash = voyabon::core::fnv1a64("deck contents");
    auto hex = voyabon::core::formatHashHex(hash);
    auto parsed = voyabon::core::hashFromHex(hex);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(*parsed, hash);

    EXPECT_FALSE(voyabon::core::hashFromHex("not hex").has_value());
}

TEST(SplitMix64, KnownVectors) {
    using voyabon::core::SplitMix64;

    SplitMix64 rng0(0);
    EXPECT_EQ(rng0.next(), 0xe220a8397b1dcdafULL);
    EXPECT_EQ(rng0.next(), 0x6e789e6aa1b965f4ULL);

    SplitMix64 rng42(42);
    EXPECT_EQ(rng42.next(), 0xbdd732262feb6e95ULL);
    EXPECT_EQ(rng42.next(), 0x28efe333b266f103ULL);
}

TEST(SplitMix64, DeterministicAcrossInstances) {
    using voyabon::core::SplitMix64;
    SplitMix64 a(12345);
    SplitMix64 b(12345);
    for (int i = 0; i < 10; ++i) {
        EXPECT_EQ(a.next(), b.next());
    }
}

}  // namespace

TEST(SharedUtil, TextHexJsonAndTrim) {
    using namespace voyabon::core;
    EXPECT_TRUE(isValidUtf8("ok\xC3\xA9"));
    EXPECT_FALSE(isValidUtf8("\xC0\xAF"));
    EXPECT_EQ(sanitizeUtf8("a\xFFz"), "a\xEF\xBF\xBDz");
    EXPECT_EQ(trimAscii("\t x \r\n"), "x");
    EXPECT_EQ(trimAscii("\vx\f"), "\vx\f");
    EXPECT_EQ(trimWhitespace("\v\f x \t\r\n"), "x");

    const auto decoded = hexDecode("0x00ff");
    ASSERT_TRUE(decoded.has_value());
    EXPECT_EQ(*decoded, (std::vector<std::uint8_t>{0x00, 0xFF}));
    EXPECT_FALSE(hexDecode("0x0x00").has_value());
    EXPECT_FALSE(hexDecode("0x0").has_value());
    EXPECT_EQ(hexInvalidOffset("00zz").value_or(99), 2u);

    const nlohmann::json sample = {
        {"s", "v"}, {"n", 3}, {"a", nlohmann::json::array({"x", "y"})}};
    EXPECT_EQ(jsonStringField(sample, "s"), "v");
    EXPECT_FALSE(jsonOptionalStringField(sample, "missing").has_value());
    EXPECT_EQ(jsonIntegerField(sample, "n", 0), 3);
    EXPECT_EQ(jsonStringArrayField(sample, "a"), (std::vector<std::string>{"x", "y"}));
}

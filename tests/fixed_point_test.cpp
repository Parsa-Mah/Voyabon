// voyabon-core - fixed-point Q16.16 tests.
#include <gtest/gtest.h>

#include "voyabon/fixed_point.hpp"

namespace {

TEST(FixedPoint, FromIntWholeValue) {
    auto one = voyabon::core::Fixed::fromInt(1);
    ASSERT_TRUE(one.has_value());
    EXPECT_EQ(one->backing(), 1 << 16);
    EXPECT_EQ(one->whole(), 1);
}

TEST(FixedPoint, FromDecimalValue) {
    auto half = voyabon::core::Fixed::fromDecimal("0.5");
    ASSERT_TRUE(half.has_value());
    EXPECT_EQ(half->backing(), 1 << 15);

    auto threeQuarters = voyabon::core::Fixed::fromDecimal("0.75");
    ASSERT_TRUE(threeQuarters.has_value());
    EXPECT_EQ(threeQuarters->backing(), 49152);  // 0.75 * 65536
}

TEST(FixedPoint, NegativeValues) {
    auto negativeHalf = voyabon::core::Fixed::fromDecimal("-0.5");
    ASSERT_TRUE(negativeHalf.has_value());
    EXPECT_EQ(negativeHalf->whole(), 0);  // truncates toward zero
    EXPECT_EQ(negativeHalf->backing(), -(1 << 15));

    auto wholeNegative = voyabon::core::Fixed::fromDecimal("-1.5");
    ASSERT_TRUE(wholeNegative.has_value());
    EXPECT_EQ(wholeNegative->whole(), -1);
}

TEST(FixedPoint, ArithmeticChecked) {
    auto one = voyabon::core::Fixed::fromInt(1).value();
    auto two = voyabon::core::Fixed::fromInt(2).value();

    auto sum = voyabon::core::Fixed::add(one, two);
    ASSERT_TRUE(sum.has_value());
    EXPECT_EQ(sum->backing(), 3 << 16);

    auto product = voyabon::core::Fixed::mul(two, two);
    ASSERT_TRUE(product.has_value());
    EXPECT_EQ(product->backing(), 4 << 16);

    auto quotient = voyabon::core::Fixed::div(product.value(), two);
    ASSERT_TRUE(quotient.has_value());
    EXPECT_EQ(quotient->backing(), 2 << 16);

    // Division by zero is rejected, never wraps.
    auto zero = voyabon::core::Fixed();
    EXPECT_FALSE(voyabon::core::Fixed::div(one, zero).has_value());

    // Overflow: 32767 + 32767 overflows int64 intermediate? No - it is in range.
    // Overflow test: add the max backing value to itself.
    auto maxVal = voyabon::core::Fixed::fromBacking(voyabon::core::Fixed::kMaxBacking).value();
    EXPECT_FALSE(voyabon::core::Fixed::add(maxVal, maxVal).has_value());
}

TEST(FixedPoint, RangeRejected) {
    // fromInt above the whole range
    EXPECT_FALSE(voyabon::core::Fixed::fromInt(40000).has_value());
    EXPECT_FALSE(voyabon::core::Fixed::fromInt(-33000).has_value());
}

TEST(FixedPoint, Comparison) {
    auto a = voyabon::core::Fixed::fromDecimal("1.5").value();
    auto b = voyabon::core::Fixed::fromDecimal("1.25").value();
    EXPECT_TRUE(a > b);
    EXPECT_TRUE(a >= b);
    EXPECT_FALSE(a < b);
}

TEST(FixedPoint, DeterministicString) {
    auto value = voyabon::core::Fixed::fromDecimal("1.5").value();
    auto text = value.toString();
    EXPECT_EQ(text, "1.5000");
}

TEST(FixedPoint, ToStringRoundsAndRoundTripsFourDecimalInputs) {
    for (const char* text : {"0.2", "0.2556", "0.0056", "-0.2556", "-0.2", "1.2344", "1024"}) {
        auto parsed = voyabon::core::Fixed::fromDecimal(text);
        ASSERT_TRUE(parsed.has_value()) << text;
        const std::string canonical = parsed->toString();
        auto reparsed = voyabon::core::Fixed::fromDecimal(canonical);
        ASSERT_TRUE(reparsed.has_value()) << canonical;
        EXPECT_EQ(reparsed->backing(), parsed->backing()) << text << " -> " << canonical;
        EXPECT_EQ(reparsed->toString(), canonical) << text;
    }
    EXPECT_EQ(voyabon::core::Fixed::fromDecimal("0.2").value().toString(), "0.2000");
    EXPECT_EQ(voyabon::core::Fixed::fromDecimal("0.2556").value().toString(), "0.2556");
    // The unique maximum backing value remains parseable.
    const auto maximum =
        voyabon::core::Fixed::fromBacking(voyabon::core::Fixed::kMaxBacking).value();
    EXPECT_EQ(maximum.toString(), "32767.9999");
    EXPECT_TRUE(voyabon::core::Fixed::fromDecimal(maximum.toString()).has_value());
}

TEST(FixedPoint, FromDecimalRoundsNearestAndTruncatesExtraDigits) {
    // 0.0001 * 65536 = 6.5536 -> rounds to 7; sign applies after magnitude rounding.
    EXPECT_EQ(voyabon::core::Fixed::fromDecimal("0.0001").value().backing(), 7);
    EXPECT_EQ(voyabon::core::Fixed::fromDecimal("-0.0001").value().backing(), -7);
    // Digits beyond 4 fractional digits are truncated before rounding.
    EXPECT_EQ(voyabon::core::Fixed::fromDecimal("0.00005").value().backing(),
              voyabon::core::Fixed::fromDecimal("0.0000").value().backing());
    EXPECT_EQ(voyabon::core::Fixed::fromDecimal("0.12345").value().backing(),
              voyabon::core::Fixed::fromDecimal("0.1234").value().backing());
}

TEST(FixedPoint, MulDivTruncateTowardZero) {
    // -0.5 * 0.3 backs to -9830.5... -> truncates toward zero, not floor.
    auto negativeHalf = voyabon::core::Fixed::fromDecimal("-0.5").value();
    auto pointThree = voyabon::core::Fixed::fromDecimal("0.3").value();
    auto product = voyabon::core::Fixed::mul(negativeHalf, pointThree);
    ASSERT_TRUE(product.has_value());
    EXPECT_EQ(product->backing(), -9830);

    // 3/65536 divided by 2 = 1.5 backing units -> truncates toward zero.
    auto threeUnits = voyabon::core::Fixed::fromBacking(3).value();
    auto two = voyabon::core::Fixed::fromInt(2).value();
    auto positiveQuotient = voyabon::core::Fixed::div(threeUnits, two);
    ASSERT_TRUE(positiveQuotient.has_value());
    EXPECT_EQ(positiveQuotient->backing(), 1);
    auto negativeThreeUnits = voyabon::core::Fixed::fromBacking(-3).value();
    auto negativeQuotient = voyabon::core::Fixed::div(negativeThreeUnits, two);
    ASSERT_TRUE(negativeQuotient.has_value());
    EXPECT_EQ(negativeQuotient->backing(), -1);
}

}  // namespace

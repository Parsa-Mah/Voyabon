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

}  // namespace

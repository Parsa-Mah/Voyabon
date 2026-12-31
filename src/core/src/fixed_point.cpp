// voyabon-core - Q16.16 fixed-point arithmetic implementation.
#include "voyabon/fixed_point.hpp"

#include <cmath>
#include <cstdlib>

namespace voyabon::core {

std::expected<Fixed, std::string> Fixed::fromInt(std::int64_t whole) {
    // Whole-number range that fits in signed 32-bit Q16.16 without needing
    // fractional bits: [-32768, 32767]. Reject anything outside (checked).
    if (whole < -32768 || whole > 32767) {
        return std::unexpected("fixed: integer out of range [-32768, 32767]");
    }
    return Fixed(static_cast<std::int32_t>(whole * kOne));
}

std::expected<Fixed, std::string> Fixed::fromDecimal(const std::string& text) {
    // Grammar: [-]digits[.digits] - at most 4 fractional digits (we round to
    // Q16.16 with round-half-away-from-zero). This is plain decimal parsing,
    // not floating-point parsing.
    if (text.empty()) {
        return std::unexpected("fixed: empty decimal string");
    }

    std::size_t pos = 0;
    bool negative = false;
    if (text[pos] == '-') {
        negative = true;
        pos = 1;
    } else if (text[pos] == '+') {
        pos = 1;
    }

    auto digits = [&]() -> std::expected<std::string, std::string> {
        std::size_t start = pos;
        while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9')
            ++pos;
        if (start == pos) {
            return std::unexpected("fixed: expected digits in decimal string");
        }
        return text.substr(start, pos - start);
    };

    auto wholeStr = digits();
    if (!wholeStr.has_value()) return std::unexpected(wholeStr.error());

    std::int64_t whole = 0;
    for (char c : wholeStr.value()) {
        whole = whole * 10 + (c - '0');
        if (whole > 32768) {
            return std::unexpected("fixed: integer part out of range");
        }
    }

    std::int64_t fracBacking = 0;  // fractional part in backing units
    if (pos < text.size() && text[pos] == '.') {
        ++pos;
        std::size_t start = pos;
        while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9')
            ++pos;
        if (start == pos) {
            return std::unexpected("fixed: expected fractional digits after '.'");
        }
        auto fracStr = text.substr(start, pos - start);
        if (fracStr.size() > 4) {
            fracStr = fracStr.substr(0, 4);  // extra digits truncated (keeps range sane)
        }
        // Scale the decimal fraction into Q16.16 backing units with rounding.
        std::int64_t fracValue = 0;
        for (char c : fracStr)
            fracValue = fracValue * 10 + (c - '0');
        std::int64_t scale = 1;
        for (std::size_t i = 0; i < fracStr.size(); ++i)
            scale *= 10;
        // backing = round(fracValue / scale * 65536)
        fracBacking = (fracValue * 65536 + scale / 2) / scale;
        if (fracBacking >= kOne) fracBacking = kOne - 1;  // 0.9999 -> 1.0 edge guard
    }
    if (pos != text.size()) {
        return std::unexpected("fixed: unexpected trailing characters in decimal string");
    }

    std::int64_t backing = whole * static_cast<std::int64_t>(kOne) + fracBacking;
    if (negative) backing = -backing;
    if (backing < kMinBacking || backing > kMaxBacking) {
        return std::unexpected("fixed: decimal out of range [-32768, 32767.9999]");
    }
    return Fixed(static_cast<std::int32_t>(backing));
}

std::expected<Fixed, std::string> Fixed::fromBacking(std::int32_t backing) {
    // Any int32 value is a valid backing (signed 32-bit).
    return Fixed(backing);
}

std::int32_t Fixed::whole() const {
    // Truncate toward zero (deterministic). Use int64 to avoid INT32_MIN negation.
    std::int64_t v = static_cast<std::int64_t>(value_);
    return static_cast<std::int32_t>(v >= 0 ? v / kOne : -((-v) / kOne));
}

std::expected<Fixed, std::string> Fixed::add(Fixed a, Fixed b) {
    auto sum = static_cast<std::int64_t>(a.value_) + static_cast<std::int64_t>(b.value_);
    if (sum < kMinBacking || sum > kMaxBacking) {
        return std::unexpected("fixed: addition overflow");
    }
    return Fixed(static_cast<std::int32_t>(sum));
}

std::expected<Fixed, std::string> Fixed::sub(Fixed a, Fixed b) {
    auto diff = static_cast<std::int64_t>(a.value_) - static_cast<std::int64_t>(b.value_);
    if (diff < kMinBacking || diff > kMaxBacking) {
        return std::unexpected("fixed: subtraction overflow");
    }
    return Fixed(static_cast<std::int32_t>(diff));
}

std::expected<Fixed, std::string> Fixed::mul(Fixed a, Fixed b) {
    auto product = (static_cast<std::int64_t>(a.value_) * static_cast<std::int64_t>(b.value_));
    // Round toward zero via shift (product can be negative; use division).
    auto result = product / kOne;
    if (result < kMinBacking || result > kMaxBacking) {
        return std::unexpected("fixed: multiplication overflow");
    }
    return Fixed(static_cast<std::int32_t>(result));
}

std::expected<Fixed, std::string> Fixed::div(Fixed a, Fixed b) {
    if (b.value_ == 0) {
        return std::unexpected("fixed: division by zero");
    }
    auto numerator = static_cast<std::int64_t>(a.value_) * kOne;
    auto result = numerator / b.value_;
    if (result < kMinBacking || result > kMaxBacking) {
        return std::unexpected("fixed: division overflow");
    }
    return Fixed(static_cast<std::int32_t>(result));
}

std::string Fixed::toString() const {
    bool negative = value_ < 0;
    std::int64_t magnitude =
        negative ? -static_cast<std::int64_t>(value_) : static_cast<std::int64_t>(value_);
    std::int64_t wholeMag = magnitude / kOne;
    std::int64_t fracMag = magnitude - wholeMag * kOne;  // [0, kOne)
    // Round fractional digits to nearest (half away from zero) so canonical
    // 4-decimal strings round-trip through fromDecimal without drift.
    std::int64_t fracDigits = (fracMag * 10000 + kOne / 2) / kOne;
    if (fracDigits >= 10000) {
        fracDigits = 0;
        ++wholeMag;
        if (!negative && wholeMag > 32767) {
            // Unique maximum backing value: keep the output parseable.
            wholeMag = 32767;
            fracDigits = 9999;
        }
    }

    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s%lld.%04lld", negative ? "-" : "", (long long)wholeMag,
                  (long long)fracDigits);
    return std::string(buf);
}

}  // namespace voyabon::core

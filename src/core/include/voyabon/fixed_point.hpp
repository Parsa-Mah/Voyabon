// voyabon-core - Q16.16 fixed-point arithmetic (deterministic, integer-backed).
// No floating-point values anywhere in game state: every value is stored as a
// signed 32-bit integer (16 integer bits + 16 fractional bits). All runtime
// overflow is reported as an error - arithmetic NEVER silently wraps.
//
// Status (AUD-P2-05): `Fixed` is a reserved deterministic utility. No current
// production game-state code uses it; the CardForge duel state is plain
// integers. It is kept tested for future fractional state.
#pragma once

#include <cstdint>
#include <expected>
#include <string>

namespace voyabon::core {

/// Q16.16 fixed-point value (reserved utility; see file comment).
///
/// Range: -32768.0 to 32767.9999847412109375 (int32-backed).
class Fixed {
public:
    static constexpr int kFractionalBits = 16;
    static constexpr std::int32_t kOne = 1 << kFractionalBits;  // 1.0

    /// Range bounds in backing units (inclusive).
    static constexpr std::int32_t kMinBacking = -2147483647 - 1;  // -32768.0
    static constexpr std::int32_t kMaxBacking = 2147483647;       // 32767.99998...

    Fixed() : value_(0) {}

    /// Construct from a whole integer. Fails if the result would not fit.
    static std::expected<Fixed, std::string> fromInt(std::int64_t whole);

    /// Construct from a decimal string, e.g. "1", "1.5", "-2.25".
    /// Fails on malformed input or range overflow. Rounds the fractional part
    /// to the nearest Q16.16 unit (half away from zero); digits beyond 4
    /// fractional digits are truncated before rounding.
    static std::expected<Fixed, std::string> fromDecimal(const std::string& text);

    /// Construct from an already-scaled backing value (e.g. for JSON IO).
    static std::expected<Fixed, std::string> fromBacking(std::int32_t backing);

    std::int32_t backing() const { return value_; }

    /// Whole-number part, truncated toward zero.
    std::int32_t whole() const;

    // Checked arithmetic - all return an error string on overflow/zero-divisor.
    // mul/div truncate toward zero (no rounding).
    static std::expected<Fixed, std::string> add(Fixed a, Fixed b);
    static std::expected<Fixed, std::string> sub(Fixed a, Fixed b);
    static std::expected<Fixed, std::string> mul(Fixed a, Fixed b);
    static std::expected<Fixed, std::string> div(Fixed a, Fixed b);

    bool operator<(Fixed other) const { return value_ < other.value_; }
    bool operator<=(Fixed other) const { return value_ <= other.value_; }
    bool operator>(Fixed other) const { return value_ > other.value_; }
    bool operator>=(Fixed other) const { return value_ >= other.value_; }
    bool operator==(Fixed other) const { return value_ == other.value_; }
    bool operator!=(Fixed other) const { return value_ != other.value_; }

    /// Deterministic decimal rendering, whole part + 4 fractional digits
    /// (e.g. "1.2344"), truncated toward zero in the fractional part.
    std::string toString() const;

private:
    explicit Fixed(std::int32_t backing) : value_(backing) {}

    std::int32_t value_;
};

}  // namespace voyabon::core

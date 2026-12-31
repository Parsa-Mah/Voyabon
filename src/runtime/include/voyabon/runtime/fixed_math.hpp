// voyabon-runtime - integer/fixed-point math helpers for deterministic 2D state.
//
// All gameplay state uses core::Fixed (Q16.16). Angles are Q16.16 turns
// (1.0 = full turn), normalized to [0, 1). Sine/cosine use a committed
// quarter-wave table with integer interpolation, so results are identical on
// every compiler/architecture that runs the same integer code. No floating
// point is used in runtime state or checksums.
#pragma once

#include <cstdint>
#include <expected>

#include "voyabon/error_record.hpp"
#include "voyabon/fixed_point.hpp"

namespace voyabon::runtime {

/// Fixed-point one (1.0) in Q16.16 backing units.
inline constexpr std::int32_t kFixedOne = voyabon::core::Fixed::kOne;

/// Documented safe range for authored/runtime positions, scales, and sizes
/// (whole units): [-1024, 1024] for signed values, (0, 1024] for sizes.
inline constexpr std::int32_t kMaxCoordinateUnits = 1024;
inline constexpr std::int32_t kMaxCoordinateBacking = kMaxCoordinateUnits * kFixedOne;

/// Wrap a turn angle into [0, 1) (Q16.16 backing modulo one).
core::Fixed normalizeTurns(core::Fixed turns);

/// Deterministic fixed-point sine/cosine of an angle in turns.
core::Fixed sinTurns(core::Fixed turns);
core::Fixed cosTurns(core::Fixed turns);

struct Vec2Fixed {
    core::Fixed x;
    core::Fixed y;

    bool operator==(const Vec2Fixed&) const = default;
};

/// Fixed-point 2x3 affine matrix (no shear): translation + linear part.
/// Applied as x' = a*x + b*y + tx, y' = c*x + d*y + ty.
struct Mat2x3Fixed {
    core::Fixed a;
    core::Fixed b;
    core::Fixed tx;
    core::Fixed c;
    core::Fixed d;
    core::Fixed ty;

    static Mat2x3Fixed identity();
    bool operator==(const Mat2x3Fixed&) const = default;
};

/// Checked arithmetic wrappers returning structured runtime-overflow errors.
std::expected<core::Fixed, core::ErrorRecord> fixedAdd(core::Fixed a, core::Fixed b,
                                                       const char* operation = "add");
std::expected<core::Fixed, core::ErrorRecord> fixedSub(core::Fixed a, core::Fixed b,
                                                       const char* operation = "sub");
std::expected<core::Fixed, core::ErrorRecord> fixedMul(core::Fixed a, core::Fixed b,
                                                       const char* operation = "mul");
std::expected<core::Fixed, core::ErrorRecord> fixedDiv(core::Fixed a, core::Fixed b,
                                                       const char* operation = "div");

/// Deterministic fixed-point vector length (integer square root of the
/// Q16.16 backing sum of squares) and normalization. Both return structured
/// errors on overflow or a zero vector.
std::expected<core::Fixed, core::ErrorRecord> fixedLength(Vec2Fixed value);
std::expected<Vec2Fixed, core::ErrorRecord> fixedNormalize(Vec2Fixed value);

/// Translation-only affine matrix.
Mat2x3Fixed translationMatrix(Vec2Fixed position);

/// Compose parent * local affine transforms with checked Fixed arithmetic.
std::expected<Mat2x3Fixed, core::ErrorRecord> composeMat2x3(const Mat2x3Fixed& parent,
                                                            const Mat2x3Fixed& local);

}  // namespace voyabon::runtime

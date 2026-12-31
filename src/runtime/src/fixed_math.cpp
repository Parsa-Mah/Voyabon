// voyabon-runtime - fixed-point angle/table trig and matrix helpers.
#include "voyabon/runtime/fixed_math.hpp"

#include "internal.hpp"

namespace voyabon::runtime {

namespace {

// Quarter-wave sine table in Q16.16 backing units: table[i] = round(sin(i/256 * pi/2) *
// 65536), i = 0..256. Committed integer constants keep trig identical across
// compilers/architectures (no floating point or libm in runtime state).
constexpr std::int32_t kSinQuarterTable[257] = {
    0,     402,   804,   1206,  1608,  2010,  2412,  2814,  3216,  3617,  4019,  4420,  4821,
    5222,  5623,  6023,  6424,  6824,  7224,  7623,  8022,  8421,  8820,  9218,  9616,  10014,
    10411, 10808, 11204, 11600, 11996, 12391, 12785, 13180, 13573, 13966, 14359, 14751, 15143,
    15534, 15924, 16314, 16703, 17091, 17479, 17867, 18253, 18639, 19024, 19409, 19792, 20175,
    20557, 20939, 21320, 21699, 22078, 22457, 22834, 23210, 23586, 23961, 24335, 24708, 25080,
    25451, 25821, 26190, 26558, 26925, 27291, 27656, 28020, 28383, 28745, 29106, 29466, 29824,
    30182, 30538, 30893, 31248, 31600, 31952, 32303, 32652, 33000, 33347, 33692, 34037, 34380,
    34721, 35062, 35401, 35738, 36075, 36410, 36744, 37076, 37407, 37736, 38064, 38391, 38716,
    39040, 39362, 39683, 40002, 40320, 40636, 40951, 41264, 41576, 41886, 42194, 42501, 42806,
    43110, 43412, 43713, 44011, 44308, 44604, 44898, 45190, 45480, 45769, 46056, 46341, 46624,
    46906, 47186, 47464, 47741, 48015, 48288, 48559, 48828, 49095, 49361, 49624, 49886, 50146,
    50404, 50660, 50914, 51166, 51417, 51665, 51911, 52156, 52398, 52639, 52878, 53114, 53349,
    53581, 53812, 54040, 54267, 54491, 54714, 54934, 55152, 55368, 55582, 55794, 56004, 56212,
    56418, 56621, 56823, 57022, 57219, 57414, 57607, 57798, 57986, 58172, 58356, 58538, 58718,
    58896, 59071, 59244, 59415, 59583, 59750, 59914, 60075, 60235, 60392, 60547, 60700, 60851,
    60999, 61145, 61288, 61429, 61568, 61705, 61839, 61971, 62101, 62228, 62353, 62476, 62596,
    62714, 62830, 62943, 63054, 63162, 63268, 63372, 63473, 63572, 63668, 63763, 63854, 63944,
    64031, 64115, 64197, 64277, 64354, 64429, 64501, 64571, 64639, 64704, 64766, 64827, 64884,
    64940, 64993, 65043, 65091, 65137, 65180, 65220, 65259, 65294, 65328, 65358, 65387, 65413,
    65436, 65457, 65476, 65492, 65505, 65516, 65525, 65531, 65535, 65536};

constexpr std::int32_t kQuarterTurns = kFixedOne / 4;  // 16384

// tableAt(pos) for pos in [0, 16384] (quarter turn), linear integer interpolation.
std::int32_t quarterSin(std::int32_t pos) {
    if (pos <= 0) return 0;
    if (pos >= kQuarterTurns) return kSinQuarterTable[256];
    const std::int32_t index = pos / (kQuarterTurns / 256);  // 0..255
    const std::int32_t remainder = pos % (kQuarterTurns / 256);
    const std::int64_t lower = kSinQuarterTable[index];
    const std::int64_t upper = kSinQuarterTable[index + 1];
    const std::int64_t delta = (upper - lower) * remainder;
    // Both endpoints are non-negative and monotonic, so truncation is exact floor.
    return static_cast<std::int32_t>(lower + delta / (kQuarterTurns / 256));
}

}  // namespace

core::Fixed normalizeTurns(core::Fixed turns) {
    std::int32_t backing = turns.backing() % kFixedOne;
    if (backing < 0) backing += kFixedOne;
    return core::Fixed::fromBacking(backing).value();
}

core::Fixed sinTurns(core::Fixed turns) {
    const std::int32_t angle = normalizeTurns(turns).backing();  // [0, 65535]
    const std::int32_t quadrant = angle / kQuarterTurns;         // 0..3
    const std::int32_t position = angle % kQuarterTurns;         // 0..16383
    std::int32_t value = 0;
    switch (quadrant) {
        case 0:
            value = quarterSin(position);
            break;
        case 1:
            value = quarterSin(kQuarterTurns - position);
            break;
        case 2:
            value = -quarterSin(position);
            break;
        default:
            value = -quarterSin(kQuarterTurns - position);
            break;
    }
    return core::Fixed::fromBacking(value).value();
}

core::Fixed cosTurns(core::Fixed turns) {
    const std::int32_t angle = normalizeTurns(turns).backing();
    const std::int32_t shifted = (angle + kQuarterTurns) % kFixedOne;
    return sinTurns(core::Fixed::fromBacking(shifted).value());
}

Mat2x3Fixed Mat2x3Fixed::identity() {
    const auto one = core::Fixed::fromBacking(kFixedOne).value();
    const core::Fixed zero;
    return Mat2x3Fixed{one, zero, zero, zero, one, zero};
}

std::expected<core::Fixed, core::ErrorRecord> fixedAdd(core::Fixed a, core::Fixed b,
                                                       const char* operation) {
    return detail::checkedFixed(core::Fixed::add(a, b), operation);
}

std::expected<core::Fixed, core::ErrorRecord> fixedSub(core::Fixed a, core::Fixed b,
                                                       const char* operation) {
    return detail::checkedFixed(core::Fixed::sub(a, b), operation);
}

std::expected<core::Fixed, core::ErrorRecord> fixedMul(core::Fixed a, core::Fixed b,
                                                       const char* operation) {
    return detail::checkedFixed(core::Fixed::mul(a, b), operation);
}

std::expected<core::Fixed, core::ErrorRecord> fixedDiv(core::Fixed a, core::Fixed b,
                                                       const char* operation) {
    return detail::checkedFixed(core::Fixed::div(a, b), operation);
}

namespace {

// Floor integer square root of a 64-bit unsigned value (exact, deterministic).
std::uint64_t integerSqrt(std::uint64_t value) {
    std::uint64_t result = 0;
    std::uint64_t bit = std::uint64_t{1} << 62;
    while (bit > value)
        bit >>= 2;
    std::uint64_t remainder = value;
    while (bit != 0) {
        if (remainder >= result + bit) {
            remainder -= result + bit;
            result = (result >> 1) + bit;
        } else {
            result >>= 1;
        }
        bit >>= 2;
    }
    return result;
}

}  // namespace

std::expected<core::Fixed, core::ErrorRecord> fixedLength(Vec2Fixed value) {
    const std::int64_t x = value.x.backing();
    const std::int64_t y = value.y.backing();
    // x/y are int32 backing values, so their squares fit int64. Use unsigned
    // accumulation to avoid signed overflow in the sum.
    const std::uint64_t sum = static_cast<std::uint64_t>(x * x) + static_cast<std::uint64_t>(y * y);
    const std::uint64_t length = integerSqrt(sum);
    if (length > static_cast<std::uint64_t>(core::Fixed::kMaxBacking)) {
        return std::unexpected(detail::overflowError("length", "vector length out of range"));
    }
    return core::Fixed::fromBacking(static_cast<std::int32_t>(length)).value();
}

std::expected<Vec2Fixed, core::ErrorRecord> fixedNormalize(Vec2Fixed value) {
    auto length = fixedLength(value);
    if (!length) return std::unexpected(length.error());
    if (length->backing() == 0) {
        return std::unexpected(detail::makeError("invalid-value", "cannot normalize a zero vector",
                                                 nlohmann::json::object()));
    }
    auto x = fixedDiv(value.x, *length, "normalize.x");
    if (!x) return std::unexpected(x.error());
    auto y = fixedDiv(value.y, *length, "normalize.y");
    if (!y) return std::unexpected(y.error());
    return Vec2Fixed{*x, *y};
}

Mat2x3Fixed translationMatrix(Vec2Fixed position) {
    Mat2x3Fixed matrix = Mat2x3Fixed::identity();
    matrix.tx = position.x;
    matrix.ty = position.y;
    return matrix;
}

std::expected<Mat2x3Fixed, core::ErrorRecord> composeMat2x3(const Mat2x3Fixed& parent,
                                                            const Mat2x3Fixed& local) {
    // Linear part = parent.linear * local.linear; translation = parent.linear *
    // local.translation + parent.translation. Every product/sum is checked.
    auto pa_la = fixedMul(parent.a, local.a, "compose.a");
    if (!pa_la) return std::unexpected(pa_la.error());
    auto pb_lc = fixedMul(parent.b, local.c, "compose.a");
    if (!pb_lc) return std::unexpected(pb_lc.error());
    auto a = fixedAdd(*pa_la, *pb_lc, "compose.a");
    if (!a) return std::unexpected(a.error());

    auto pa_lb = fixedMul(parent.a, local.b, "compose.b");
    if (!pa_lb) return std::unexpected(pa_lb.error());
    auto pb_ld = fixedMul(parent.b, local.d, "compose.b");
    if (!pb_ld) return std::unexpected(pb_ld.error());
    auto b = fixedAdd(*pa_lb, *pb_ld, "compose.b");
    if (!b) return std::unexpected(b.error());

    auto pc_la = fixedMul(parent.c, local.a, "compose.c");
    if (!pc_la) return std::unexpected(pc_la.error());
    auto pd_lc = fixedMul(parent.d, local.c, "compose.c");
    if (!pd_lc) return std::unexpected(pd_lc.error());
    auto c = fixedAdd(*pc_la, *pd_lc, "compose.c");
    if (!c) return std::unexpected(c.error());

    auto pc_lb = fixedMul(parent.c, local.b, "compose.d");
    if (!pc_lb) return std::unexpected(pc_lb.error());
    auto pd_ld = fixedMul(parent.d, local.d, "compose.d");
    if (!pd_ld) return std::unexpected(pd_ld.error());
    auto d = fixedAdd(*pc_lb, *pd_ld, "compose.d");
    if (!d) return std::unexpected(d.error());

    auto pa_tx = fixedMul(parent.a, local.tx, "compose.tx");
    if (!pa_tx) return std::unexpected(pa_tx.error());
    auto pb_ty = fixedMul(parent.b, local.ty, "compose.tx");
    if (!pb_ty) return std::unexpected(pb_ty.error());
    auto tx_sum = fixedAdd(*pa_tx, *pb_ty, "compose.tx");
    if (!tx_sum) return std::unexpected(tx_sum.error());
    auto tx = fixedAdd(*tx_sum, parent.tx, "compose.tx");
    if (!tx) return std::unexpected(tx.error());

    auto pc_tx = fixedMul(parent.c, local.tx, "compose.ty");
    if (!pc_tx) return std::unexpected(pc_tx.error());
    auto pd_ty = fixedMul(parent.d, local.ty, "compose.ty");
    if (!pd_ty) return std::unexpected(pd_ty.error());
    auto ty_sum = fixedAdd(*pc_tx, *pd_ty, "compose.ty");
    if (!ty_sum) return std::unexpected(ty_sum.error());
    auto ty = fixedAdd(*ty_sum, parent.ty, "compose.ty");
    if (!ty) return std::unexpected(ty.error());

    return Mat2x3Fixed{*a, *b, *tx, *c, *d, *ty};
}

}  // namespace voyabon::runtime

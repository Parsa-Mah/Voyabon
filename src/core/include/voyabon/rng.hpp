// voyabon-core - deterministic PRNG (SplitMix64, seeded from immutable inputs).
// Never use std::random_device or time-based seeds: all randomness flows from
// the hash of immutable session inputs (deck contents).
#pragma once

#include <cstdint>

namespace voyabon::core {

/// SplitMix64 PRNG. Deterministic across platforms: pure integer 64-bit math.
/// Seed with the hash of deck contents (immutable session input).
class SplitMix64 {
public:
    explicit SplitMix64(std::uint64_t seed) : state_(seed) {}

    std::uint64_t next();

    /// 32-bit draw (top 32 bits of the next 64-bit value).
    std::uint32_t nextU32();

    /// Current generator state (for deterministic state checksums/restore).
    std::uint64_t state() const { return state_; }

private:
    std::uint64_t state_;
};

}  // namespace voyabon::core

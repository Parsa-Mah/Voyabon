// voyabon-core - SplitMix64 PRNG implementation.
#include "voyabon/rng.hpp"

namespace voyabon::core {

std::uint64_t SplitMix64::next() {
    state_ += 0x9E3779B97F4A7C15ULL;  // golden ratio increment
    std::uint64_t z = state_;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    z = z ^ (z >> 31);
    return z;
}

std::uint32_t SplitMix64::nextU32() {
    return static_cast<std::uint32_t>(next() >> 32);
}

}  // namespace voyabon::core

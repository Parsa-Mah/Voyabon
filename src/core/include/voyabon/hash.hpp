// voyabon-core - FNV-1a 64-bit hash (hand-rolled, deterministic across platforms).
// Never use std::hash: it is not guaranteed stable across compilers/platforms.
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace voyabon::core {

/// FNV-1a 64-bit hash of a byte string.
/// Offset basis: 14695981039279248451 (0xcbf29ce484222325)
/// Prime:        1099511628211 (0x100000001b3)
std::uint64_t fnv1a64(const std::string& data);

/// Format a 64-bit hash as a 16-char lowercase hex string (stable, machine-readable).
std::string formatHashHex(std::uint64_t hash);

/// Parse a hex hash produced by formatHashHex (accepts optional "0x" prefix).
/// Returns std::nullopt on malformed input.
std::optional<std::uint64_t> hashFromHex(const std::string& text);

}  // namespace voyabon::core

// voyabon-core - FNV-1a 64-bit hash implementation.
#include "voyabon/hash.hpp"

#include <iomanip>
#include <sstream>

namespace voyabon::core {

std::uint64_t fnv1a64(const std::string& data) {
    std::uint64_t hash = 0xcbf29ce484222325ULL;    // FNV-1a 64-bit offset basis
    const std::uint64_t prime = 0x100000001b3ULL;  // FNV-1a 64-bit prime
    for (unsigned char byte : data) {
        hash ^= byte;
        hash *= prime;
    }
    return hash;
}

std::string formatHashHex(std::uint64_t hash) {
    std::ostringstream out;
    out << "0x" << std::hex << std::setfill('0') << std::setw(16) << hash;
    return out.str();
}

std::optional<std::uint64_t> hashFromHex(const std::string& text) {
    std::string hex = text;
    if (hex.size() >= 2 && (hex.substr(0, 2) == "0x" || hex.substr(0, 2) == "0X")) {
        hex = hex.substr(2);
    }
    if (hex.empty() || hex.size() > 16) {
        return std::nullopt;
    }
    std::uint64_t value = 0;
    for (char c : hex) {
        int digit;
        if (c >= '0' && c <= '9')
            digit = c - '0';
        else if (c >= 'a' && c <= 'f')
            digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            digit = c - 'A' + 10;
        else
            return std::nullopt;
        value = value * 16 + static_cast<std::uint64_t>(digit);
    }
    return value;
}

}  // namespace voyabon::core

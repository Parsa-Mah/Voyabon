// voyabon-vault - internal helpers shared by the vault implementation files.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>
#include <sodium.h>

#include "voyabon/error_record.hpp"
#include "voyabon/vault.hpp"

namespace voyabon::vault::detail {

inline constexpr std::size_t kStreamHeaderBytes = crypto_secretstream_xchacha20poly1305_HEADERBYTES;
inline constexpr std::size_t kStreamTagBytes = crypto_secretstream_xchacha20poly1305_ABYTES;
inline constexpr std::size_t kWrappedKeyBytes = kKeyBytes + kAeadTagBytes;
inline constexpr std::size_t kFixedHeaderBytes = 4 + 1 + 1 + 2 + kKeyIdBytes + 4 + 8;

static_assert(kStreamHeaderBytes == 24, "unexpected secretstream header size");
static_assert(kStreamTagBytes == 17, "unexpected secretstream tag size");
static_assert(kWrappedKeyBytes == 48, "unexpected wrapped key size");

std::expected<void, core::ErrorRecord> ensureSodium();

template <typename T>
std::expected<T, core::ErrorRecord> vaultError(const std::string& code, const std::string& message,
                                               nlohmann::json context = nlohmann::json::object()) {
    return std::unexpected(core::ErrorRecord(code, message, std::move(context)));
}

struct ZeroizingKey {
    std::array<std::uint8_t, kKeyBytes> bytes{};
    ~ZeroizingKey() { sodium_memzero(bytes.data(), bytes.size()); }
};

}  // namespace voyabon::vault::detail

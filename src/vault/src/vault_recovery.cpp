// voyabon-vault - recovery codes and Shamir recovery shares implementation.
#include "vault_internal.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <sodium.h>

namespace voyabon::vault {
using namespace detail;
using core::ErrorRecord;

namespace {

// --- Recovery codes --------------------------------------------------------

constexpr std::string_view kRecoveryCodeLabel = "voyabon/recovery-code/v1";
constexpr std::string_view kRecoveryCodePrefix = "VYB1";
constexpr std::size_t kRecoveryChecksumBytes = 4;
constexpr std::size_t kRecoveryPayloadBytes = kKeyBytes + kRecoveryChecksumBytes;
constexpr std::size_t kRecoveryCodeCharacters = (kRecoveryPayloadBytes * 8 + 4) / 5;
constexpr std::size_t kMaxRecoveryCodeChars = 1024;
constexpr std::string_view kBase32Alphabet = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

std::array<std::uint8_t, kRecoveryChecksumBytes>
recoveryChecksum(std::string_view projectId, std::span<const std::uint8_t, kKeyBytes> key) {
    std::vector<std::uint8_t> material;
    material.reserve(kRecoveryCodeLabel.size() + projectId.size() + key.size() + 2);
    material.insert(material.end(), kRecoveryCodeLabel.begin(), kRecoveryCodeLabel.end());
    material.push_back(0);
    material.insert(material.end(), projectId.begin(), projectId.end());
    material.push_back(0);
    material.insert(material.end(), key.begin(), key.end());
    std::array<std::uint8_t, kRecoveryChecksumBytes> checksum{};
    crypto_generichash(checksum.data(), checksum.size(), material.data(), material.size(), nullptr,
                       0);
    sodium_memzero(material.data(), material.size());
    return checksum;
}

std::string base32Encode(std::span<const std::uint8_t> bytes) {
    std::string text;
    text.reserve((bytes.size() * 8 + 4) / 5);
    std::uint32_t buffer = 0;
    int bits = 0;
    for (const std::uint8_t byte : bytes) {
        buffer = (buffer << 8) | byte;
        bits += 8;
        while (bits >= 5) {
            bits -= 5;
            text.push_back(kBase32Alphabet[(buffer >> bits) & 0x1F]);
        }
    }
    if (bits > 0) text.push_back(kBase32Alphabet[(buffer << (5 - bits)) & 0x1F]);
    return text;
}

int base32Value(char character) {
    if (character >= 'a' && character <= 'z') character = static_cast<char>(character - 'a' + 'A');
    // Crockford decoding aliases.
    if (character == 'O') return 0;
    if (character == 'I' || character == 'L') return 1;
    for (std::size_t index = 0; index < kBase32Alphabet.size(); ++index) {
        if (kBase32Alphabet[index] == character) return static_cast<int>(index);
    }
    return -1;
}

std::expected<std::vector<std::uint8_t>, ErrorRecord> base32Decode(std::string_view text) {
    std::vector<std::uint8_t> bytes;
    bytes.reserve(text.size() * 5 / 8 + 1);
    std::uint32_t buffer = 0;
    int bits = 0;
    std::size_t index = 0;
    for (const char character : text) {
        const int value = base32Value(character);
        if (value < 0) {
            return vaultError<std::vector<std::uint8_t>>(
                "invalid-recovery-code", "recovery code contains an invalid character",
                nlohmann::json{{"index", index}});
        }
        buffer = (buffer << 5) | static_cast<std::uint32_t>(value);
        bits += 5;
        while (bits >= 8) {
            bits -= 8;
            bytes.push_back(static_cast<std::uint8_t>((buffer >> bits) & 0xFF));
        }
        ++index;
    }
    if (bits > 0 && ((buffer << (8 - bits)) & 0xFF) != 0) {
        return vaultError<std::vector<std::uint8_t>>("invalid-recovery-code",
                                                     "recovery code has non-zero trailing bits");
    }
    return bytes;
}

// --- Shamir recovery shares ------------------------------------------------

constexpr std::string_view kRecoveryShareLabel = "voyabon/recovery-share/v1";
constexpr std::string_view kRecoverySharePrefix = "VYS1";
constexpr std::uint8_t kRecoveryShareVersion = 1;
constexpr std::size_t kRecoveryShareHeaderBytes = 4;
constexpr std::size_t kRecoverySharePayloadBytes =
    kRecoveryShareHeaderBytes + kKeyBytes + kRecoveryChecksumBytes;
constexpr std::size_t kRecoveryShareCharacters = (kRecoverySharePayloadBytes * 8 + 4) / 5;
constexpr std::size_t kMaxRecoveryShareChars = 1024;

// Arithmetic in GF(2^8) with the AES reduction polynomial x^8+x^4+x^3+x+1.
std::uint8_t gfMultiply(std::uint8_t left, std::uint8_t right) {
    std::uint8_t product = 0;
    for (int bit = 0; bit < 8; ++bit) {
        if ((right & 1) != 0) product ^= left;
        const bool overflow = (left & 0x80) != 0;
        left = static_cast<std::uint8_t>(left << 1);
        if (overflow) left ^= 0x1B;
        right = static_cast<std::uint8_t>(right >> 1);
    }
    return product;
}

std::uint8_t gfPower(std::uint8_t base, unsigned exponent) {
    std::uint8_t result = 1;
    while (exponent > 0) {
        if ((exponent & 1) != 0) result = gfMultiply(result, base);
        base = gfMultiply(base, base);
        exponent >>= 1;
    }
    return result;
}

std::uint8_t gfInverse(std::uint8_t value) {
    // Only called with distinct non-zero share indexes; 0 has no inverse.
    return gfPower(value, 254);
}

std::array<std::uint8_t, kRecoveryChecksumBytes>
recoveryShareChecksum(std::string_view projectId, std::span<const std::uint8_t> payload) {
    std::vector<std::uint8_t> material;
    material.reserve(kRecoveryShareLabel.size() + projectId.size() + payload.size() + 2);
    material.insert(material.end(), kRecoveryShareLabel.begin(), kRecoveryShareLabel.end());
    material.push_back(0);
    material.insert(material.end(), projectId.begin(), projectId.end());
    material.push_back(0);
    material.insert(material.end(), payload.begin(), payload.end());
    std::array<std::uint8_t, kRecoveryChecksumBytes> checksum{};
    crypto_generichash(checksum.data(), checksum.size(), material.data(), material.size(), nullptr,
                       0);
    sodium_memzero(material.data(), material.size());
    return checksum;
}

std::string encodeRecoveryShare(std::string_view projectId, std::uint32_t threshold,
                                std::uint32_t total, std::uint32_t index,
                                std::span<const std::uint8_t, kKeyBytes> key) {
    (void)ensureSodium();
    std::vector<std::uint8_t> payload;
    payload.reserve(kRecoverySharePayloadBytes);
    payload.push_back(kRecoveryShareVersion);
    payload.push_back(static_cast<std::uint8_t>(threshold));
    payload.push_back(static_cast<std::uint8_t>(total));
    payload.push_back(static_cast<std::uint8_t>(index));
    payload.insert(payload.end(), key.begin(), key.end());
    const auto checksum = recoveryShareChecksum(projectId, payload);
    payload.insert(payload.end(), checksum.begin(), checksum.end());
    const std::string encoded = base32Encode(payload);
    sodium_memzero(payload.data(), payload.size());

    std::string share(kRecoverySharePrefix);
    share.push_back('-');
    for (std::size_t position = 0; position < encoded.size(); ++position) {
        if (position != 0 && position % 4 == 0) share.push_back('-');
        share.push_back(encoded[position]);
    }
    return share;
}

struct DecodedRecoveryShare {
    std::uint32_t threshold = 0;
    std::uint32_t total = 0;
    std::uint32_t index = 0;
    std::array<std::uint8_t, kKeyBytes> key{};
};

struct DecodedShareList {
    std::vector<DecodedRecoveryShare> shares;
    ~DecodedShareList() {
        for (auto& share : shares)
            sodium_memzero(share.key.data(), share.key.size());
    }
};

std::expected<DecodedRecoveryShare, ErrorRecord> decodeRecoveryShare(std::string_view projectId,
                                                                     std::string_view share) {
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());
    if (share.size() > kMaxRecoveryShareChars) {
        return vaultError<DecodedRecoveryShare>(
            "invalid-recovery-share", "recovery share exceeds the length cap",
            nlohmann::json{{"maximum", kMaxRecoveryShareChars}});
    }
    std::string normalized;
    normalized.reserve(share.size());
    for (const char character : share) {
        if (character == ' ' || character == '\t' || character == '\r' || character == '\n') {
            continue;
        }
        const char upper = (character >= 'a' && character <= 'z')
                               ? static_cast<char>(character - 'a' + 'A')
                               : character;
        if (upper == '-') continue;
        normalized.push_back(upper);
    }
    if (normalized.size() <= kRecoverySharePrefix.size() ||
        normalized.compare(0, kRecoverySharePrefix.size(), kRecoverySharePrefix) != 0) {
        return vaultError<DecodedRecoveryShare>("invalid-recovery-share",
                                                "recovery share does not start with VYS1");
    }
    normalized.erase(0, kRecoverySharePrefix.size());
    if (normalized.size() != kRecoveryShareCharacters) {
        return vaultError<DecodedRecoveryShare>(
            "invalid-recovery-share", "recovery share has the wrong length",
            nlohmann::json{{"characters", normalized.size() + kRecoverySharePrefix.size()}});
    }
    auto decoded = base32Decode(normalized);
    if (!decoded.has_value()) {
        // Reuse the stable invalid-share code; base32Decode reports the
        // recovery-code variant of the same encoding error.
        return vaultError<DecodedRecoveryShare>("invalid-recovery-share", decoded.error().message,
                                                decoded.error().context);
    }
    if (decoded->size() != kRecoverySharePayloadBytes) {
        return vaultError<DecodedRecoveryShare>("invalid-recovery-share",
                                                "recovery share payload has the wrong size");
    }
    const std::span<const std::uint8_t> payload(decoded->data(), kRecoverySharePayloadBytes);
    const std::uint8_t version = payload[0];
    const std::uint32_t threshold = payload[1];
    const std::uint32_t total = payload[2];
    const std::uint32_t index = payload[3];
    if (version != kRecoveryShareVersion) {
        sodium_memzero(decoded->data(), decoded->size());
        return vaultError<DecodedRecoveryShare>(
            "invalid-recovery-share", "recovery share version is not supported",
            nlohmann::json{{"version", version}, {"supported", kRecoveryShareVersion}});
    }
    if (total < 2 || total > kMaxRecoveryShares || threshold < 2 || threshold > total ||
        index < 1 || index > total) {
        sodium_memzero(decoded->data(), decoded->size());
        return vaultError<DecodedRecoveryShare>(
            "invalid-recovery-share", "recovery share parameters are out of range",
            nlohmann::json{{"threshold", threshold}, {"total", total}, {"index", index}});
    }
    const auto checksum = recoveryShareChecksum(
        projectId, payload.subspan(0, kRecoverySharePayloadBytes - kRecoveryChecksumBytes));
    const bool matches =
        sodium_memcmp(checksum.data(),
                      payload.data() + kRecoverySharePayloadBytes - kRecoveryChecksumBytes,
                      kRecoveryChecksumBytes) == 0;
    DecodedRecoveryShare result;
    result.threshold = threshold;
    result.total = total;
    result.index = index;
    std::copy_n(payload.begin() + static_cast<std::ptrdiff_t>(kRecoveryShareHeaderBytes), kKeyBytes,
                result.key.begin());
    sodium_memzero(decoded->data(), decoded->size());
    if (!matches) {
        sodium_memzero(result.key.data(), result.key.size());
        return vaultError<DecodedRecoveryShare>(
            "invalid-recovery-share",
            "recovery share checksum does not match (wrong project, mistyped, or tampered share)");
    }
    return result;
}

std::vector<std::array<std::uint8_t, kKeyBytes>>
splitRecoveryKey(std::span<const std::uint8_t, kKeyBytes> secret, std::uint32_t shareCount,
                 std::uint32_t threshold) {
    std::vector<std::array<std::uint8_t, kKeyBytes>> coefficients(threshold);
    std::copy(secret.begin(), secret.end(), coefficients[0].begin());
    for (std::uint32_t degree = 1; degree < threshold; ++degree) {
        randombytes_buf(coefficients[degree].data(), kKeyBytes);
    }

    std::vector<std::array<std::uint8_t, kKeyBytes>> shares(shareCount);
    for (std::uint32_t index = 0; index < shareCount; ++index) {
        const std::uint8_t x = static_cast<std::uint8_t>(index + 1);
        for (std::size_t byte = 0; byte < kKeyBytes; ++byte) {
            std::uint8_t value = coefficients[threshold - 1][byte];
            for (int degree = static_cast<int>(threshold) - 2; degree >= 0; --degree) {
                value = static_cast<std::uint8_t>(
                    gfMultiply(value, x) ^ coefficients[static_cast<std::size_t>(degree)][byte]);
            }
            shares[index][byte] = value;
        }
    }
    for (auto& coefficient : coefficients) {
        sodium_memzero(coefficient.data(), coefficient.size());
    }
    return shares;
}

std::array<std::uint8_t, kKeyBytes>
combineRecoveryShares(std::span<const DecodedRecoveryShare> shares) {
    std::array<std::uint8_t, kKeyBytes> secret{};
    for (std::size_t index = 0; index < shares.size(); ++index) {
        std::uint8_t numerator = 1;
        std::uint8_t denominator = 1;
        for (std::size_t other = 0; other < shares.size(); ++other) {
            if (other == index) continue;
            numerator = gfMultiply(numerator, static_cast<std::uint8_t>(shares[other].index));
            denominator = gfMultiply(
                denominator, static_cast<std::uint8_t>(shares[index].index ^ shares[other].index));
        }
        const std::uint8_t coefficient = gfMultiply(numerator, gfInverse(denominator));
        for (std::size_t byte = 0; byte < kKeyBytes; ++byte) {
            secret[byte] ^= gfMultiply(shares[index].key[byte], coefficient);
        }
    }
    return secret;
}

}  // namespace

std::string encodeRecoveryCode(std::string_view projectId,
                               std::span<const std::uint8_t, kKeyBytes> key) {
    (void)ensureSodium();
    std::vector<std::uint8_t> payload(key.begin(), key.end());
    const auto checksum = recoveryChecksum(projectId, key);
    payload.insert(payload.end(), checksum.begin(), checksum.end());
    const std::string encoded = base32Encode(payload);
    sodium_memzero(payload.data(), payload.size());

    std::string code(kRecoveryCodePrefix);
    code.push_back('-');
    for (std::size_t index = 0; index < encoded.size(); ++index) {
        if (index != 0 && index % 4 == 0) code.push_back('-');
        code.push_back(encoded[index]);
    }
    return code;
}

std::expected<std::array<std::uint8_t, kKeyBytes>, core::ErrorRecord>
decodeRecoveryCode(std::string_view projectId, std::string_view code) {
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());
    if (code.size() > kMaxRecoveryCodeChars) {
        return vaultError<std::array<std::uint8_t, kKeyBytes>>(
            "invalid-recovery-code", "recovery code exceeds the length cap",
            nlohmann::json{{"maximum", kMaxRecoveryCodeChars}});
    }
    std::string normalized;
    normalized.reserve(code.size());
    for (const char character : code) {
        if (character == ' ' || character == '\t' || character == '\r' || character == '\n') {
            continue;
        }
        const char upper = (character >= 'a' && character <= 'z')
                               ? static_cast<char>(character - 'a' + 'A')
                               : character;
        if (upper == '-') continue;
        normalized.push_back(upper);
    }
    if (normalized.size() <= kRecoveryCodePrefix.size() ||
        normalized.compare(0, kRecoveryCodePrefix.size(), kRecoveryCodePrefix) != 0) {
        return vaultError<std::array<std::uint8_t, kKeyBytes>>(
            "invalid-recovery-code", "recovery code does not start with VYB1");
    }
    normalized.erase(0, kRecoveryCodePrefix.size());
    if (normalized.size() != kRecoveryCodeCharacters) {
        return vaultError<std::array<std::uint8_t, kKeyBytes>>(
            "invalid-recovery-code", "recovery code has the wrong length",
            nlohmann::json{{"characters", normalized.size() + kRecoveryCodePrefix.size()}});
    }
    auto decoded = base32Decode(normalized);
    if (!decoded.has_value()) return std::unexpected(decoded.error());
    if (decoded->size() != kRecoveryPayloadBytes) {
        return vaultError<std::array<std::uint8_t, kKeyBytes>>(
            "invalid-recovery-code", "recovery code payload has the wrong size");
    }

    std::array<std::uint8_t, kKeyBytes> key{};
    std::copy_n(decoded->begin(), kKeyBytes, key.begin());
    const auto checksum = recoveryChecksum(projectId, key);
    const bool matches =
        sodium_memcmp(checksum.data(), decoded->data() + kKeyBytes, kRecoveryChecksumBytes) == 0;
    sodium_memzero(decoded->data(), decoded->size());
    if (!matches) {
        sodium_memzero(key.data(), key.size());
        return vaultError<std::array<std::uint8_t, kKeyBytes>>(
            "invalid-recovery-code",
            "recovery code checksum does not match (wrong project, mistyped, or tampered code)");
    }
    return key;
}

std::expected<RecoveryMaterial, core::ErrorRecord> createRecovery(std::string_view projectId,
                                                                  const ProjectKey& project) {
    if (projectId.empty() || projectId.size() > kMaxContextBytes) {
        return vaultError<RecoveryMaterial>("invalid-argument",
                                            "project id must be non-empty and bounded",
                                            nlohmann::json{{"field", "projectId"}});
    }
    if (!project.valid()) {
        return vaultError<RecoveryMaterial>("invalid-key",
                                            "project key is not valid (shredded or empty)");
    }
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());

    ZeroizingKey recoveryKey;
    randombytes_buf(recoveryKey.bytes.data(), recoveryKey.bytes.size());
    auto master = masterKeyFromBytes(recoveryKey.bytes);
    if (!master.has_value()) return std::unexpected(master.error());
    auto wrapped = wrapProjectKey(*master, project, ProjectContext{std::string(projectId)});
    if (!wrapped.has_value()) return std::unexpected(wrapped.error());

    RecoveryMaterial material;
    material.wrap.masterKeyId = master->id();
    material.wrap.wrappedProjectKey = *wrapped;
    material.code = encodeRecoveryCode(projectId, recoveryKey.bytes);
    return material;
}

std::expected<RecoverySharesMaterial, core::ErrorRecord>
createRecoveryShares(std::string_view projectId, const ProjectKey& project,
                     std::uint32_t shareCount, std::uint32_t threshold) {
    if (projectId.empty() || projectId.size() > kMaxContextBytes) {
        return vaultError<RecoverySharesMaterial>("invalid-argument",
                                                  "project id must be non-empty and bounded",
                                                  nlohmann::json{{"field", "projectId"}});
    }
    if (!project.valid()) {
        return vaultError<RecoverySharesMaterial>("invalid-key",
                                                  "project key is not valid (shredded or empty)");
    }
    if (shareCount < 2 || shareCount > kMaxRecoveryShares) {
        return vaultError<RecoverySharesMaterial>(
            "invalid-argument", "recovery share count is out of range",
            nlohmann::json{
                {"field", "shareCount"}, {"minimum", 2}, {"maximum", kMaxRecoveryShares}});
    }
    if (threshold < 2 || threshold > shareCount) {
        return vaultError<RecoverySharesMaterial>(
            "invalid-argument", "recovery threshold is out of range",
            nlohmann::json{{"field", "threshold"}, {"minimum", 2}, {"maximum", shareCount}});
    }
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());

    ZeroizingKey recoveryKey;
    randombytes_buf(recoveryKey.bytes.data(), recoveryKey.bytes.size());
    auto master = masterKeyFromBytes(recoveryKey.bytes);
    if (!master.has_value()) return std::unexpected(master.error());
    auto wrapped = wrapProjectKey(*master, project, ProjectContext{std::string(projectId)});
    if (!wrapped.has_value()) return std::unexpected(wrapped.error());

    auto split = splitRecoveryKey(recoveryKey.bytes, shareCount, threshold);
    RecoverySharesMaterial material;
    material.wrap.masterKeyId = master->id();
    material.wrap.wrappedProjectKey = *wrapped;
    material.wrap.shares = shareCount;
    material.wrap.threshold = threshold;
    material.shares.reserve(shareCount);
    for (std::uint32_t index = 1; index <= shareCount; ++index) {
        material.shares.push_back(encodeRecoveryShare(projectId, threshold, shareCount, index,
                                                      split[static_cast<std::size_t>(index - 1)]));
    }
    for (auto& share : split)
        sodium_memzero(share.data(), share.size());
    return material;
}

std::expected<ProjectKey, core::ErrorRecord>
unlockProjectKeyWithRecovery(const KeyEnvelope& envelope, std::string_view recoveryCode) {
    if (!envelope.recovery.has_value()) {
        return vaultError<ProjectKey>("recovery-missing", "the key envelope has no recovery wrap");
    }
    if (envelope.recovery->shares != 0) {
        return vaultError<ProjectKey>(
            "recovery-shares-required",
            "the key envelope recovery is Shamir-encoded; provide recovery shares");
    }
    if (envelope.projectId.empty() || envelope.projectId.size() > kMaxContextBytes) {
        return vaultError<ProjectKey>("invalid-envelope",
                                      "key envelope project id is empty or too long",
                                      nlohmann::json{{"field", "projectId"}});
    }
    auto decoded = decodeRecoveryCode(envelope.projectId, recoveryCode);
    if (!decoded.has_value()) return std::unexpected(decoded.error());

    ZeroizingKey recoveryKey;
    std::copy(decoded->begin(), decoded->end(), recoveryKey.bytes.begin());
    sodium_memzero(decoded->data(), decoded->size());
    auto master = masterKeyFromBytes(recoveryKey.bytes);
    if (!master.has_value()) return std::unexpected(master.error());
    if (master->id() != envelope.recovery->masterKeyId) {
        return vaultError<ProjectKey>("authentication-failed",
                                      "recovery code does not match the envelope recovery wrap");
    }
    return unwrapProjectKey(*master, envelope.recovery->wrappedProjectKey,
                            ProjectContext{envelope.projectId});
}

std::expected<ProjectKey, core::ErrorRecord>
unlockProjectKeyWithRecoveryShares(const KeyEnvelope& envelope,
                                   std::span<const std::string> shares) {
    if (!envelope.recovery.has_value()) {
        return vaultError<ProjectKey>("recovery-missing", "the key envelope has no recovery wrap");
    }
    const RecoveryWrap& wrap = *envelope.recovery;
    if (wrap.shares == 0) {
        return vaultError<ProjectKey>(
            "recovery-code-required",
            "the key envelope recovery is a single code; provide recoveryCode");
    }
    if (wrap.threshold < 2 || wrap.shares < wrap.threshold || wrap.shares > kMaxRecoveryShares) {
        return vaultError<ProjectKey>(
            "invalid-envelope", "key envelope recovery share parameters are invalid",
            nlohmann::json{{"shares", wrap.shares}, {"threshold", wrap.threshold}});
    }
    if (envelope.projectId.empty() || envelope.projectId.size() > kMaxContextBytes) {
        return vaultError<ProjectKey>("invalid-envelope",
                                      "key envelope project id is empty or too long",
                                      nlohmann::json{{"field", "projectId"}});
    }
    if (shares.size() < wrap.threshold) {
        return vaultError<ProjectKey>(
            "recovery-shares-insufficient", "not enough recovery shares to unlock",
            nlohmann::json{{"provided", shares.size()}, {"threshold", wrap.threshold}});
    }
    if (shares.size() > wrap.shares) {
        return vaultError<ProjectKey>(
            "recovery-shares-excess", "more recovery shares than the envelope defines",
            nlohmann::json{{"provided", shares.size()}, {"shares", wrap.shares}});
    }

    DecodedShareList decoded;
    std::vector<bool> seen(static_cast<std::size_t>(wrap.shares) + 1, false);
    decoded.shares.reserve(shares.size());
    for (const std::string& share : shares) {
        auto parsed = decodeRecoveryShare(envelope.projectId, share);
        if (!parsed.has_value()) return std::unexpected(parsed.error());
        if (parsed->total != wrap.shares || parsed->threshold != wrap.threshold) {
            sodium_memzero(parsed->key.data(), parsed->key.size());
            return vaultError<ProjectKey>(
                "invalid-recovery-share",
                "recovery share does not belong to this envelope share set",
                nlohmann::json{{"shares", parsed->total},
                               {"threshold", parsed->threshold},
                               {"expected_shares", wrap.shares},
                               {"expected_threshold", wrap.threshold}});
        }
        if (seen[parsed->index]) {
            sodium_memzero(parsed->key.data(), parsed->key.size());
            return vaultError<ProjectKey>("recovery-shares-duplicate",
                                          "the same recovery share was provided more than once",
                                          nlohmann::json{{"index", parsed->index}});
        }
        seen[parsed->index] = true;
        decoded.shares.push_back(*parsed);
        sodium_memzero(parsed->key.data(), parsed->key.size());
    }

    std::array<std::uint8_t, kKeyBytes> recoveryKey = combineRecoveryShares(decoded.shares);
    ZeroizingKey zeroize;
    std::copy(recoveryKey.begin(), recoveryKey.end(), zeroize.bytes.begin());
    sodium_memzero(recoveryKey.data(), recoveryKey.size());
    auto master = masterKeyFromBytes(zeroize.bytes);
    if (!master.has_value()) return std::unexpected(master.error());
    if (master->id() != wrap.masterKeyId) {
        return vaultError<ProjectKey>("authentication-failed",
                                      "recovery shares do not match the envelope recovery wrap");
    }
    return unwrapProjectKey(*master, wrap.wrappedProjectKey, ProjectContext{envelope.projectId});
}

}  // namespace voyabon::vault

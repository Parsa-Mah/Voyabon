// voyabon-vault - envelope encryption and object secretstream implementation.
#include "voyabon/vault.hpp"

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
namespace {

using core::ErrorRecord;

constexpr std::size_t kStreamHeaderBytes = crypto_secretstream_xchacha20poly1305_HEADERBYTES;
constexpr std::size_t kStreamTagBytes = crypto_secretstream_xchacha20poly1305_ABYTES;
constexpr std::size_t kWrappedKeyBytes = kKeyBytes + kAeadTagBytes;
constexpr std::size_t kFixedHeaderBytes = 4 + 1 + 1 + 2 + kKeyIdBytes + 4 + 8;
// KDF bounds live in vault.hpp; see kMinKdfOps/kMaxKdfOps/kMinKdfMemoryBytes/
// kMaxKdfMemoryBytes.

static_assert(kStreamHeaderBytes == 24, "unexpected secretstream header size");
static_assert(kStreamTagBytes == 17, "unexpected secretstream tag size");
static_assert(kWrappedKeyBytes == 48, "unexpected wrapped key size");

std::expected<void, ErrorRecord> ensureSodium() {
    static const int initialized = sodium_init();
    if (initialized < 0) {
        return std::unexpected(ErrorRecord("crypto-init-failed",
                                           "libsodium initialization failed", nlohmann::json{}));
    }
    return {};
}

template <typename T>
std::expected<T, ErrorRecord> vaultError(const std::string& code, const std::string& message,
                                         nlohmann::json context = nlohmann::json::object()) {
    return std::unexpected(ErrorRecord(code, message, std::move(context)));
}

bool validContext(const ProjectContext& context) {
    return !context.projectId.empty() && context.projectId.size() <= kMaxContextBytes;
}

bool validContext(const ObjectContext& context) {
    return !context.projectId.empty() && context.projectId.size() <= kMaxContextBytes &&
           !context.objectPath.empty() && context.objectPath.size() <= kMaxContextBytes &&
           context.objectVersion.size() <= kMaxContextBytes;
}

void appendU16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
}

void appendU32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFF));
    }
}

void appendU64(std::vector<std::uint8_t>& out, std::uint64_t value) {
    for (int shift = 56; shift >= 0; shift -= 8) {
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFF));
    }
}

void appendBytes(std::vector<std::uint8_t>& out, std::span<const std::uint8_t> bytes) {
    out.insert(out.end(), bytes.begin(), bytes.end());
}

void appendString(std::vector<std::uint8_t>& out, const std::string& text) {
    appendU32(out, static_cast<std::uint32_t>(text.size()));
    out.insert(out.end(), text.begin(), text.end());
}

std::array<std::uint8_t, kKeyIdBytes> keyIdFor(
    const std::array<std::uint8_t, kKeyBytes>& key) {
    std::array<std::uint8_t, kKeyIdBytes> id{};
    crypto_generichash(id.data(), id.size(), key.data(), key.size(), nullptr, 0);
    return id;
}

// --- Recovery codes --------------------------------------------------------

constexpr std::string_view kRecoveryCodeLabel = "voyabon/recovery-code/v1";
constexpr std::string_view kRecoveryCodePrefix = "VYB1";
constexpr std::size_t kRecoveryChecksumBytes = 4;
constexpr std::size_t kRecoveryPayloadBytes = kKeyBytes + kRecoveryChecksumBytes;
constexpr std::size_t kRecoveryCodeCharacters = (kRecoveryPayloadBytes * 8 + 4) / 5;
constexpr std::size_t kMaxRecoveryCodeChars = 1024;
constexpr std::string_view kBase32Alphabet = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

std::array<std::uint8_t, kRecoveryChecksumBytes> recoveryChecksum(
    std::string_view projectId, std::span<const std::uint8_t, kKeyBytes> key) {
    std::vector<std::uint8_t> material;
    material.reserve(kRecoveryCodeLabel.size() + projectId.size() + key.size() + 2);
    material.insert(material.end(), kRecoveryCodeLabel.begin(), kRecoveryCodeLabel.end());
    material.push_back(0);
    material.insert(material.end(), projectId.begin(), projectId.end());
    material.push_back(0);
    material.insert(material.end(), key.begin(), key.end());
    std::array<std::uint8_t, kRecoveryChecksumBytes> checksum{};
    crypto_generichash(checksum.data(), checksum.size(), material.data(), material.size(),
                       nullptr, 0);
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
        return vaultError<std::vector<std::uint8_t>>(
            "invalid-recovery-code", "recovery code has non-zero trailing bits");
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

std::array<std::uint8_t, kRecoveryChecksumBytes> recoveryShareChecksum(
    std::string_view projectId, std::span<const std::uint8_t> payload) {
    std::vector<std::uint8_t> material;
    material.reserve(kRecoveryShareLabel.size() + projectId.size() + payload.size() + 2);
    material.insert(material.end(), kRecoveryShareLabel.begin(), kRecoveryShareLabel.end());
    material.push_back(0);
    material.insert(material.end(), projectId.begin(), projectId.end());
    material.push_back(0);
    material.insert(material.end(), payload.begin(), payload.end());
    std::array<std::uint8_t, kRecoveryChecksumBytes> checksum{};
    crypto_generichash(checksum.data(), checksum.size(), material.data(), material.size(),
                       nullptr, 0);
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
        for (auto& share : shares) sodium_memzero(share.key.data(), share.key.size());
    }
};

std::expected<DecodedRecoveryShare, ErrorRecord> decodeRecoveryShare(
    std::string_view projectId, std::string_view share) {
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());
    if (share.size() > kMaxRecoveryShareChars) {
        return vaultError<DecodedRecoveryShare>(
            "invalid-recovery-share", "recovery share exceeds the length cap",
            nlohmann::json{{"maximum", kMaxRecoveryShareChars}});
    }
    std::string normalized;
    normalized.reserve(share.size());
    for (const char character : share) {
        if (character == ' ' || character == '\t' || character == '\r' ||
            character == '\n') {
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
        return vaultError<DecodedRecoveryShare>(
            "invalid-recovery-share", "recovery share does not start with VYS1");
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
        return vaultError<DecodedRecoveryShare>(
            "invalid-recovery-share", decoded.error().message, decoded.error().context);
    }
    if (decoded->size() != kRecoverySharePayloadBytes) {
        return vaultError<DecodedRecoveryShare>(
            "invalid-recovery-share", "recovery share payload has the wrong size");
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
    std::copy_n(payload.begin() + static_cast<std::ptrdiff_t>(kRecoveryShareHeaderBytes),
                kKeyBytes, result.key.begin());
    sodium_memzero(decoded->data(), decoded->size());
    if (!matches) {
        sodium_memzero(result.key.data(), result.key.size());
        return vaultError<DecodedRecoveryShare>(
            "invalid-recovery-share",
            "recovery share checksum does not match (wrong project, mistyped, or tampered share)");
    }
    return result;
}

bool readU16(std::span<const std::uint8_t> data, std::size_t& offset, std::uint16_t& value) {
    if (offset + 2 > data.size()) return false;
    value = static_cast<std::uint16_t>((static_cast<std::uint16_t>(data[offset]) << 8) |
                                       data[offset + 1]);
    offset += 2;
    return true;
}

bool readU32(std::span<const std::uint8_t> data, std::size_t& offset, std::uint32_t& value) {
    if (offset + 4 > data.size()) return false;
    value = (static_cast<std::uint32_t>(data[offset]) << 24) |
            (static_cast<std::uint32_t>(data[offset + 1]) << 16) |
            (static_cast<std::uint32_t>(data[offset + 2]) << 8) |
            static_cast<std::uint32_t>(data[offset + 3]);
    offset += 4;
    return true;
}

bool readU64(std::span<const std::uint8_t> data, std::size_t& offset, std::uint64_t& value) {
    if (offset + 8 > data.size()) return false;
    value = 0;
    for (int index = 0; index < 8; ++index) {
        value = (value << 8) | data[offset + static_cast<std::size_t>(index)];
    }
    offset += 8;
    return true;
}

bool readString(std::span<const std::uint8_t> data, std::size_t& offset, std::string& value) {
    std::uint32_t length = 0;
    if (!readU32(data, offset, length)) return false;
    if (length > kMaxContextBytes || offset + length > data.size()) return false;
    value.assign(reinterpret_cast<const char*>(data.data() + offset), length);
    offset += length;
    return true;
}

constexpr std::array<std::uint8_t, 4> kMagic = {'V', 'Y', 'B', 'V'};
constexpr std::string_view kProjectKeyLabel = "voyabon/project-key/v1";
constexpr std::string_view kObjectLabel = "voyabon/object/v1";

std::vector<std::uint8_t> projectKeyAad(
    std::span<const std::uint8_t, kKeyIdBytes> masterId,
    std::span<const std::uint8_t, kKeyIdBytes> keyId, const std::string& projectId) {
    std::vector<std::uint8_t> aad;
    aad.reserve(kProjectKeyLabel.size() + masterId.size() + keyId.size() + projectId.size() + 8);
    aad.insert(aad.end(), kProjectKeyLabel.begin(), kProjectKeyLabel.end());
    appendBytes(aad, masterId);
    appendBytes(aad, keyId);
    appendString(aad, projectId);
    return aad;
}

struct ObjectHeader {
    std::array<std::uint8_t, kKeyIdBytes> keyId{};
    std::uint32_t chunkBytes = kChunkBytes;
    std::uint64_t plaintextBytes = 0;
    std::string projectId;
    std::string objectPath;
    std::string objectVersion;
    std::array<std::uint8_t, kNonceBytes> dekNonce{};
    std::array<std::uint8_t, kWrappedKeyBytes> wrappedDek{};
    std::array<std::uint8_t, kStreamHeaderBytes> streamHeader{};
};

std::vector<std::uint8_t> objectAad(const ObjectHeader& header) {
    std::vector<std::uint8_t> aad;
    aad.insert(aad.end(), kObjectLabel.begin(), kObjectLabel.end());
    aad.insert(aad.end(), kMagic.begin(), kMagic.end());
    aad.push_back(static_cast<std::uint8_t>(kObjectFormatVersion));
    aad.push_back(static_cast<std::uint8_t>(kAlgorithmXChaCha20Poly1305SecretStream));
    appendBytes(aad, header.keyId);
    appendU32(aad, header.chunkBytes);
    appendU64(aad, header.plaintextBytes);
    appendString(aad, header.projectId);
    appendString(aad, header.objectPath);
    appendString(aad, header.objectVersion);
    appendBytes(aad, header.streamHeader);
    return aad;
}

std::vector<std::uint8_t> encodeHeader(const ObjectHeader& header) {
    std::vector<std::uint8_t> out;
    out.reserve(kFixedHeaderBytes + header.projectId.size() + header.objectPath.size() +
                header.objectVersion.size() + kNonceBytes + kWrappedKeyBytes +
                kStreamHeaderBytes);
    appendBytes(out, kMagic);
    out.push_back(static_cast<std::uint8_t>(kObjectFormatVersion));
    out.push_back(static_cast<std::uint8_t>(kAlgorithmXChaCha20Poly1305SecretStream));
    appendU16(out, 0);
    appendBytes(out, header.keyId);
    appendU32(out, header.chunkBytes);
    appendU64(out, header.plaintextBytes);
    appendString(out, header.projectId);
    appendString(out, header.objectPath);
    appendString(out, header.objectVersion);
    appendBytes(out, header.dekNonce);
    appendBytes(out, header.wrappedDek);
    appendBytes(out, header.streamHeader);
    return out;
}

std::expected<std::pair<ObjectHeader, std::size_t>, ErrorRecord>
decodeHeader(std::span<const std::uint8_t> data) {
    if (data.size() < kFixedHeaderBytes) {
        return vaultError<std::pair<ObjectHeader, std::size_t>>(
            "truncated", "encrypted object is shorter than its fixed header");
    }
    std::size_t offset = 0;
    if (!std::equal(kMagic.begin(), kMagic.end(), data.begin())) {
        return vaultError<std::pair<ObjectHeader, std::size_t>>(
            "invalid-header", "encrypted object magic does not match");
    }
    offset += kMagic.size();
    const std::uint8_t version = data[offset++];
    if (version != kObjectFormatVersion) {
        return vaultError<std::pair<ObjectHeader, std::size_t>>(
            "unsupported-version", "encrypted object version is not supported",
            nlohmann::json{{"format_version", version},
                           {"supported", kObjectFormatVersion}});
    }
    const std::uint8_t algorithm = data[offset++];
    if (algorithm != kAlgorithmXChaCha20Poly1305SecretStream) {
        return vaultError<std::pair<ObjectHeader, std::size_t>>(
            "unsupported-algorithm", "encrypted object algorithm is not supported",
            nlohmann::json{{"algorithm", algorithm}});
    }
    std::uint16_t reserved = 0;
    if (!readU16(data, offset, reserved)) {
        return vaultError<std::pair<ObjectHeader, std::size_t>>("truncated",
                                                                "encrypted object header is cut");
    }
    if (reserved != 0) {
        return vaultError<std::pair<ObjectHeader, std::size_t>>(
            "invalid-header", "encrypted object reserved header bits are not zero");
    }
    ObjectHeader header;
    if (offset + header.keyId.size() > data.size()) {
        return vaultError<std::pair<ObjectHeader, std::size_t>>("truncated",
                                                                "encrypted object key id is cut");
    }
    std::copy_n(data.begin() + static_cast<std::ptrdiff_t>(offset), header.keyId.size(),
                header.keyId.begin());
    offset += header.keyId.size();
    if (!readU32(data, offset, header.chunkBytes) ||
        !readU64(data, offset, header.plaintextBytes)) {
        return vaultError<std::pair<ObjectHeader, std::size_t>>(
            "truncated", "encrypted object size fields are cut");
    }
    if (header.chunkBytes != kChunkBytes) {
        return vaultError<std::pair<ObjectHeader, std::size_t>>(
            "invalid-header", "encrypted object chunk size is not supported",
            nlohmann::json{{"chunk_bytes", header.chunkBytes},
                           {"supported", kChunkBytes}});
    }
    if (header.plaintextBytes > kMaxPlaintextBytes) {
        return vaultError<std::pair<ObjectHeader, std::size_t>>(
            "invalid-header", "encrypted object plaintext size exceeds the cap",
            nlohmann::json{{"plaintext_bytes", header.plaintextBytes},
                           {"maximum", kMaxPlaintextBytes}});
    }
    if (!readString(data, offset, header.projectId) ||
        !readString(data, offset, header.objectPath) ||
        !readString(data, offset, header.objectVersion)) {
        return vaultError<std::pair<ObjectHeader, std::size_t>>(
            "invalid-header", "encrypted object context is malformed");
    }
    if (header.projectId.empty() || header.objectPath.empty()) {
        return vaultError<std::pair<ObjectHeader, std::size_t>>(
            "invalid-header", "encrypted object context is empty");
    }
    if (offset + kNonceBytes + kWrappedKeyBytes + kStreamHeaderBytes > data.size()) {
        return vaultError<std::pair<ObjectHeader, std::size_t>>(
            "truncated", "encrypted object key envelope is cut");
    }
    std::copy_n(data.begin() + static_cast<std::ptrdiff_t>(offset), kNonceBytes,
                header.dekNonce.begin());
    offset += kNonceBytes;
    std::copy_n(data.begin() + static_cast<std::ptrdiff_t>(offset), kWrappedKeyBytes,
                header.wrappedDek.begin());
    offset += kWrappedKeyBytes;
    std::copy_n(data.begin() + static_cast<std::ptrdiff_t>(offset), kStreamHeaderBytes,
                header.streamHeader.begin());
    offset += kStreamHeaderBytes;
    return std::make_pair(std::move(header), offset);
}

struct ZeroizingKey {
    std::array<std::uint8_t, kKeyBytes> bytes{};
    ~ZeroizingKey() { sodium_memzero(bytes.data(), bytes.size()); }
};

std::vector<std::array<std::uint8_t, kKeyBytes>> splitRecoveryKey(
    std::span<const std::uint8_t, kKeyBytes> secret, std::uint32_t shareCount,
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

std::array<std::uint8_t, kKeyBytes> combineRecoveryShares(
    std::span<const DecodedRecoveryShare> shares) {
    std::array<std::uint8_t, kKeyBytes> secret{};
    for (std::size_t index = 0; index < shares.size(); ++index) {
        std::uint8_t numerator = 1;
        std::uint8_t denominator = 1;
        for (std::size_t other = 0; other < shares.size(); ++other) {
            if (other == index) continue;
            numerator = gfMultiply(numerator,
                                  static_cast<std::uint8_t>(shares[other].index));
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

class KeyAccess {
public:
    static MasterKey makeMaster(const std::array<std::uint8_t, kKeyBytes>& key,
                                const std::array<std::uint8_t, kKeyIdBytes>& id) {
        MasterKey result;
        result.key_ = key;
        result.id_ = id;
        result.valid_ = true;
        result.memoryLocked_ = mlock(result.key_);
        return result;
    }

    static ProjectKey makeProject(const std::array<std::uint8_t, kKeyBytes>& key,
                                  const std::array<std::uint8_t, kKeyIdBytes>& id) {
        ProjectKey result;
        result.key_ = key;
        result.id_ = id;
        result.valid_ = true;
        result.memoryLocked_ = mlock(result.key_);
        return result;
    }

    static const std::array<std::uint8_t, kKeyBytes>& bytes(const MasterKey& key) {
        return key.key_;
    }

    static const std::array<std::uint8_t, kKeyBytes>& bytes(const ProjectKey& key) {
        return key.key_;
    }

    template <std::size_t N>
    static bool mlock(std::array<std::uint8_t, N>& key) {
        return sodium_mlock(key.data(), key.size()) == 0;
    }

    template <std::size_t N>
    static void unlockAndZeroize(std::array<std::uint8_t, N>& key) {
        sodium_munlock(key.data(), key.size());
        sodium_memzero(key.data(), key.size());
    }
};

MasterKey::~MasterKey() { reset(); }

MasterKey::MasterKey(MasterKey&& other) noexcept
    : key_(other.key_), id_(other.id_), valid_(other.valid_) {
    other.reset();
    memoryLocked_ = valid_ && KeyAccess::mlock(key_);
}

MasterKey& MasterKey::operator=(MasterKey&& other) noexcept {
    if (this != &other) {
        reset();
        key_ = other.key_;
        id_ = other.id_;
        valid_ = other.valid_;
        other.reset();
        memoryLocked_ = valid_ && KeyAccess::mlock(key_);
    }
    return *this;
}

void MasterKey::reset() {
    if (memoryLocked_) {
        KeyAccess::unlockAndZeroize(key_);
        memoryLocked_ = false;
    } else {
        sodium_memzero(key_.data(), key_.size());
    }
    sodium_memzero(id_.data(), id_.size());
    valid_ = false;
}

ProjectKey::~ProjectKey() { reset(); }

ProjectKey::ProjectKey(ProjectKey&& other) noexcept
    : key_(other.key_), id_(other.id_), valid_(other.valid_) {
    other.reset();
    memoryLocked_ = valid_ && KeyAccess::mlock(key_);
}

ProjectKey& ProjectKey::operator=(ProjectKey&& other) noexcept {
    if (this != &other) {
        reset();
        key_ = other.key_;
        id_ = other.id_;
        valid_ = other.valid_;
        other.reset();
        memoryLocked_ = valid_ && KeyAccess::mlock(key_);
    }
    return *this;
}

void ProjectKey::reset() {
    if (memoryLocked_) {
        KeyAccess::unlockAndZeroize(key_);
        memoryLocked_ = false;
    } else {
        sodium_memzero(key_.data(), key_.size());
    }
    sodium_memzero(id_.data(), id_.size());
    valid_ = false;
}

std::expected<MasterKey, core::ErrorRecord> generateMasterKey() {
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());
    std::array<std::uint8_t, kKeyBytes> key{};
    randombytes_buf(key.data(), key.size());
    const auto id = keyIdFor(key);
    MasterKey result = KeyAccess::makeMaster(key, id);
    sodium_memzero(key.data(), key.size());
    return result;
}

std::expected<ProjectKey, core::ErrorRecord> generateProjectKey() {
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());
    std::array<std::uint8_t, kKeyBytes> key{};
    randombytes_buf(key.data(), key.size());
    const auto id = keyIdFor(key);
    ProjectKey result = KeyAccess::makeProject(key, id);
    sodium_memzero(key.data(), key.size());
    return result;
}

std::expected<MasterKey, core::ErrorRecord>
deriveMasterKeyWithSalt(std::string_view passphrase,
                        std::span<const std::uint8_t, kSaltBytes> salt,
                        const KdfParams& params) {
    if (passphrase.empty()) {
        return vaultError<MasterKey>("invalid-argument", "passphrase must not be empty",
                                     nlohmann::json{{"field", "passphrase"}});
    }
    if (params.opsLimit < kMinKdfOps || params.opsLimit > kMaxKdfOps) {
        return vaultError<MasterKey>("invalid-argument", "KDF ops limit is out of range",
                                     nlohmann::json{{"field", "opsLimit"},
                                                    {"minimum", kMinKdfOps},
                                                    {"maximum", kMaxKdfOps}});
    }
    if (params.memLimitBytes < kMinKdfMemoryBytes ||
        params.memLimitBytes > kMaxKdfMemoryBytes) {
        return vaultError<MasterKey>("invalid-argument", "KDF memory limit is out of range",
                                     nlohmann::json{{"field", "memLimitBytes"},
                                                    {"minimum", kMinKdfMemoryBytes},
                                                    {"maximum", kMaxKdfMemoryBytes}});
    }
    if (params.parallelism != 1) {
        return vaultError<MasterKey>("invalid-argument",
                                     "libsodium Argon2id uses parallelism 1",
                                     nlohmann::json{{"field", "parallelism"}});
    }
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());

    std::array<std::uint8_t, kKeyBytes> key{};
    if (crypto_pwhash(key.data(), key.size(), passphrase.data(), passphrase.size(), salt.data(),
                      params.opsLimit, static_cast<std::size_t>(params.memLimitBytes),
                      crypto_pwhash_ALG_ARGON2ID13) != 0) {
        sodium_memzero(key.data(), key.size());
        return vaultError<MasterKey>("crypto-failure", "Argon2id key derivation failed");
    }
    const auto id = keyIdFor(key);
    MasterKey result = KeyAccess::makeMaster(key, id);
    sodium_memzero(key.data(), key.size());
    return result;
}

std::expected<DerivedMasterKey, core::ErrorRecord>
deriveMasterKey(std::string_view passphrase, const KdfParams& params) {
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());
    DerivedMasterKey result;
    result.params = params;
    randombytes_buf(result.salt.data(), result.salt.size());
    auto key = deriveMasterKeyWithSalt(passphrase, result.salt, params);
    if (!key.has_value()) return std::unexpected(key.error());
    result.key = std::move(*key);
    return result;
}

std::expected<MasterKey, core::ErrorRecord>
masterKeyFromBytes(std::span<const std::uint8_t, kKeyBytes> bytes) {
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());
    ZeroizingKey key;
    std::copy(bytes.begin(), bytes.end(), key.bytes.begin());
    return KeyAccess::makeMaster(key.bytes, keyIdFor(key.bytes));
}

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
        if (character == ' ' || character == '\t' || character == '\r' ||
            character == '\n') {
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

std::expected<RecoveryMaterial, core::ErrorRecord>
createRecovery(std::string_view projectId, const ProjectKey& project) {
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
    auto wrapped =
        wrapProjectKey(*master, project, ProjectContext{std::string(projectId)});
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
        return vaultError<RecoverySharesMaterial>(
            "invalid-argument", "project id must be non-empty and bounded",
            nlohmann::json{{"field", "projectId"}});
    }
    if (!project.valid()) {
        return vaultError<RecoverySharesMaterial>(
            "invalid-key", "project key is not valid (shredded or empty)");
    }
    if (shareCount < 2 || shareCount > kMaxRecoveryShares) {
        return vaultError<RecoverySharesMaterial>(
            "invalid-argument", "recovery share count is out of range",
            nlohmann::json{{"field", "shareCount"},
                           {"minimum", 2},
                           {"maximum", kMaxRecoveryShares}});
    }
    if (threshold < 2 || threshold > shareCount) {
        return vaultError<RecoverySharesMaterial>(
            "invalid-argument", "recovery threshold is out of range",
            nlohmann::json{{"field", "threshold"},
                           {"minimum", 2},
                           {"maximum", shareCount}});
    }
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());

    ZeroizingKey recoveryKey;
    randombytes_buf(recoveryKey.bytes.data(), recoveryKey.bytes.size());
    auto master = masterKeyFromBytes(recoveryKey.bytes);
    if (!master.has_value()) return std::unexpected(master.error());
    auto wrapped =
        wrapProjectKey(*master, project, ProjectContext{std::string(projectId)});
    if (!wrapped.has_value()) return std::unexpected(wrapped.error());

    auto split = splitRecoveryKey(recoveryKey.bytes, shareCount, threshold);
    RecoverySharesMaterial material;
    material.wrap.masterKeyId = master->id();
    material.wrap.wrappedProjectKey = *wrapped;
    material.wrap.shares = shareCount;
    material.wrap.threshold = threshold;
    material.shares.reserve(shareCount);
    for (std::uint32_t index = 1; index <= shareCount; ++index) {
        material.shares.push_back(encodeRecoveryShare(
            projectId, threshold, shareCount, index,
            split[static_cast<std::size_t>(index - 1)]));
    }
    for (auto& share : split) sodium_memzero(share.data(), share.size());
    return material;
}

std::expected<ProjectKey, core::ErrorRecord>
unlockProjectKeyWithRecovery(const KeyEnvelope& envelope, std::string_view recoveryCode) {
    if (!envelope.recovery.has_value()) {
        return vaultError<ProjectKey>("recovery-missing",
                                      "the key envelope has no recovery wrap");
    }
    if (envelope.recovery->shares != 0) {
        return vaultError<ProjectKey>(
            "recovery-shares-required",
            "the key envelope recovery is Shamir-encoded; provide recovery shares");
    }
    if (envelope.projectId.empty() || envelope.projectId.size() > kMaxContextBytes) {
        return vaultError<ProjectKey>(
            "invalid-envelope", "key envelope project id is empty or too long",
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
        return vaultError<ProjectKey>(
            "authentication-failed",
            "recovery code does not match the envelope recovery wrap");
    }
    return unwrapProjectKey(*master, envelope.recovery->wrappedProjectKey,
                            ProjectContext{envelope.projectId});
}

std::expected<ProjectKey, core::ErrorRecord>
unlockProjectKeyWithRecoveryShares(const KeyEnvelope& envelope,
                                   std::span<const std::string> shares) {
    if (!envelope.recovery.has_value()) {
        return vaultError<ProjectKey>("recovery-missing",
                                      "the key envelope has no recovery wrap");
    }
    const RecoveryWrap& wrap = *envelope.recovery;
    if (wrap.shares == 0) {
        return vaultError<ProjectKey>(
            "recovery-code-required",
            "the key envelope recovery is a single code; provide recoveryCode");
    }
    if (wrap.threshold < 2 || wrap.shares < wrap.threshold ||
        wrap.shares > kMaxRecoveryShares) {
        return vaultError<ProjectKey>(
            "invalid-envelope", "key envelope recovery share parameters are invalid",
            nlohmann::json{{"shares", wrap.shares}, {"threshold", wrap.threshold}});
    }
    if (envelope.projectId.empty() || envelope.projectId.size() > kMaxContextBytes) {
        return vaultError<ProjectKey>(
            "invalid-envelope", "key envelope project id is empty or too long",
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
            return vaultError<ProjectKey>(
                "recovery-shares-duplicate",
                "the same recovery share was provided more than once",
                nlohmann::json{{"index", parsed->index}});
        }
        seen[parsed->index] = true;
        decoded.shares.push_back(*parsed);
        sodium_memzero(parsed->key.data(), parsed->key.size());
    }

    std::array<std::uint8_t, kKeyBytes> recoveryKey =
        combineRecoveryShares(decoded.shares);
    ZeroizingKey zeroize;
    std::copy(recoveryKey.begin(), recoveryKey.end(), zeroize.bytes.begin());
    sodium_memzero(recoveryKey.data(), recoveryKey.size());
    auto master = masterKeyFromBytes(zeroize.bytes);
    if (!master.has_value()) return std::unexpected(master.error());
    if (master->id() != wrap.masterKeyId) {
        return vaultError<ProjectKey>(
            "authentication-failed",
            "recovery shares do not match the envelope recovery wrap");
    }
    return unwrapProjectKey(*master, wrap.wrappedProjectKey,
                            ProjectContext{envelope.projectId});
}

std::expected<WrappedKey, core::ErrorRecord>
wrapProjectKey(const MasterKey& master, const ProjectKey& project,
               const ProjectContext& context) {
    if (!master.valid() || !project.valid()) {
        return vaultError<WrappedKey>("invalid-key", "master and project keys must be valid");
    }
    if (!validContext(context)) {
        return vaultError<WrappedKey>("invalid-argument",
                                      "project context must be non-empty and bounded",
                                      nlohmann::json{{"field", "projectId"}});
    }
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());

    const auto aad = projectKeyAad(master.id(), project.id(), context.projectId);
    WrappedKey wrapped;
    wrapped.keyId = project.id();
    randombytes_buf(wrapped.nonce.data(), wrapped.nonce.size());
    unsigned long long ciphertextLength = 0;
    if (crypto_aead_xchacha20poly1305_ietf_encrypt(
            wrapped.ciphertext.data(), &ciphertextLength, KeyAccess::bytes(project).data(),
            KeyAccess::bytes(project).size(), aad.data(), aad.size(), nullptr,
            wrapped.nonce.data(), KeyAccess::bytes(master).data()) != 0 ||
        ciphertextLength != wrapped.ciphertext.size()) {
        return vaultError<WrappedKey>("crypto-failure", "project key wrapping failed");
    }
    return wrapped;
}

std::expected<ProjectKey, core::ErrorRecord>
unwrapProjectKey(const MasterKey& master, const WrappedKey& wrapped,
                 const ProjectContext& context) {
    if (!master.valid()) {
        return vaultError<ProjectKey>("invalid-key", "master key must be valid");
    }
    if (!validContext(context)) {
        return vaultError<ProjectKey>("invalid-argument",
                                      "project context must be non-empty and bounded",
                                      nlohmann::json{{"field", "projectId"}});
    }
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());

    const auto aad = projectKeyAad(master.id(), wrapped.keyId, context.projectId);
    std::array<std::uint8_t, kKeyBytes> key{};
    unsigned long long plaintextLength = 0;
    if (crypto_aead_xchacha20poly1305_ietf_decrypt(
            key.data(), &plaintextLength, nullptr, wrapped.ciphertext.data(),
            wrapped.ciphertext.size(), aad.data(), aad.size(), wrapped.nonce.data(),
            KeyAccess::bytes(master).data()) != 0 ||
        plaintextLength != key.size()) {
        sodium_memzero(key.data(), key.size());
        return vaultError<ProjectKey>(
            "authentication-failed",
            "project key unwrap failed (wrong master key, project, or tampered envelope)");
    }
    const auto derivedId = keyIdFor(key);
    if (derivedId != wrapped.keyId) {
        sodium_memzero(key.data(), key.size());
        return vaultError<ProjectKey>("key-mismatch",
                                      "unwrapped project key id does not match its envelope");
    }
    ProjectKey result = KeyAccess::makeProject(key, derivedId);
    sodium_memzero(key.data(), key.size());
    return result;
}

std::expected<std::vector<std::uint8_t>, core::ErrorRecord>
sealObject(const ProjectKey& project, const ObjectContext& context,
           std::span<const std::uint8_t> plaintext) {
    if (!project.valid()) {
        return vaultError<std::vector<std::uint8_t>>("invalid-key", "project key must be valid");
    }
    if (!validContext(context)) {
        return vaultError<std::vector<std::uint8_t>>(
            "invalid-argument", "object context must be non-empty and bounded",
            nlohmann::json{{"field", "context"}});
    }
    if (plaintext.size() > kMaxPlaintextBytes) {
        return vaultError<std::vector<std::uint8_t>>(
            "invalid-argument", "plaintext exceeds the vault size cap",
            nlohmann::json{{"bytes", plaintext.size()}, {"maximum", kMaxPlaintextBytes}});
    }
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());

    ZeroizingKey dek;
    randombytes_buf(dek.bytes.data(), dek.bytes.size());

    ObjectHeader header;
    header.keyId = project.id();
    header.chunkBytes = kChunkBytes;
    header.plaintextBytes = plaintext.size();
    header.projectId = context.projectId;
    header.objectPath = context.objectPath;
    header.objectVersion = context.objectVersion;
    randombytes_buf(header.dekNonce.data(), header.dekNonce.size());

    crypto_secretstream_xchacha20poly1305_state stream;
    if (crypto_secretstream_xchacha20poly1305_init_push(&stream, header.streamHeader.data(),
                                                        dek.bytes.data()) != 0) {
        return vaultError<std::vector<std::uint8_t>>("crypto-failure",
                                                     "secretstream initialization failed");
    }

    const auto aad = objectAad(header);
    unsigned long long wrappedLength = 0;
    if (crypto_aead_xchacha20poly1305_ietf_encrypt(
            header.wrappedDek.data(), &wrappedLength, dek.bytes.data(), dek.bytes.size(),
            aad.data(), aad.size(), nullptr, header.dekNonce.data(),
            KeyAccess::bytes(project).data()) != 0 ||
        wrappedLength != header.wrappedDek.size()) {
        return vaultError<std::vector<std::uint8_t>>("crypto-failure",
                                                     "object key wrapping failed");
    }

    std::vector<std::uint8_t> sealed = encodeHeader(header);
    const std::size_t chunks =
        plaintext.empty() ? 1 : (plaintext.size() + kChunkBytes - 1) / kChunkBytes;
    sealed.reserve(sealed.size() + plaintext.size() +
                   chunks * crypto_secretstream_xchacha20poly1305_ABYTES);
    std::vector<std::uint8_t> chunk(kChunkBytes + crypto_secretstream_xchacha20poly1305_ABYTES);

    std::size_t offset = 0;
    do {
        const std::size_t length = std::min<std::size_t>(kChunkBytes, plaintext.size() - offset);
        const unsigned char tag =
            offset + length == plaintext.size()
                ? static_cast<unsigned char>(crypto_secretstream_xchacha20poly1305_TAG_FINAL)
                : 0;
        unsigned long long ciphertextLength = 0;
        const std::uint8_t* input = length == 0 ? nullptr : plaintext.data() + offset;
        if (crypto_secretstream_xchacha20poly1305_push(
                &stream, chunk.data(), &ciphertextLength, input, length, nullptr, 0, tag) != 0) {
            return vaultError<std::vector<std::uint8_t>>("crypto-failure",
                                                         "secretstream encryption failed");
        }
        sealed.insert(sealed.end(), chunk.begin(),
                      chunk.begin() + static_cast<std::ptrdiff_t>(ciphertextLength));
        offset += length;
    } while (offset < plaintext.size());

    return sealed;
}

std::expected<std::vector<std::uint8_t>, core::ErrorRecord>
openObject(const ProjectKey& project, const ObjectContext& context,
           std::span<const std::uint8_t> sealed) {
    if (!project.valid()) {
        return vaultError<std::vector<std::uint8_t>>("invalid-key", "project key must be valid");
    }
    if (!validContext(context)) {
        return vaultError<std::vector<std::uint8_t>>(
            "invalid-argument", "object context must be non-empty and bounded",
            nlohmann::json{{"field", "context"}});
    }
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());

    auto decoded = decodeHeader(sealed);
    if (!decoded.has_value()) return std::unexpected(decoded.error());
    const auto& header = decoded->first;
    const std::size_t payloadOffset = decoded->second;

    if (header.keyId != project.id()) {
        return vaultError<std::vector<std::uint8_t>>(
            "key-mismatch", "encrypted object was sealed with a different project key");
    }
    if (header.projectId != context.projectId || header.objectPath != context.objectPath ||
        header.objectVersion != context.objectVersion) {
        return vaultError<std::vector<std::uint8_t>>(
            "authentication-failed", "object context does not match the encrypted header");
    }
    if (sealed.size() - payloadOffset < kStreamTagBytes) {
        return vaultError<std::vector<std::uint8_t>>("truncated",
                                                     "encrypted object has no stream data");
    }

    const auto aad = objectAad(header);
    ZeroizingKey dek;
    unsigned long long dekLength = 0;
    if (crypto_aead_xchacha20poly1305_ietf_decrypt(
            dek.bytes.data(), &dekLength, nullptr, header.wrappedDek.data(),
            header.wrappedDek.size(), aad.data(), aad.size(), header.dekNonce.data(),
            KeyAccess::bytes(project).data()) != 0 ||
        dekLength != dek.bytes.size()) {
        return vaultError<std::vector<std::uint8_t>>(
            "authentication-failed", "object key envelope failed authentication");
    }

    crypto_secretstream_xchacha20poly1305_state stream;
    if (crypto_secretstream_xchacha20poly1305_init_pull(&stream, header.streamHeader.data(),
                                                        dek.bytes.data()) != 0) {
        return vaultError<std::vector<std::uint8_t>>("authentication-failed",
                                                     "secretstream header is invalid");
    }

    std::vector<std::uint8_t> plaintext;
    plaintext.reserve(static_cast<std::size_t>(
        std::min<std::uint64_t>(header.plaintextBytes, sealed.size())));
    std::vector<std::uint8_t> chunk(kChunkBytes + kStreamTagBytes);
    std::size_t offset = payloadOffset;
    bool sawFinal = false;
    while (offset < sealed.size()) {
        const std::size_t length =
            std::min<std::size_t>(kChunkBytes + kStreamTagBytes, sealed.size() - offset);
        unsigned long long plaintextLength = 0;
        unsigned char tag = 0;
        if (crypto_secretstream_xchacha20poly1305_pull(
                &stream, chunk.data(), &plaintextLength, &tag, sealed.data() + offset, length,
                nullptr, 0) != 0) {
            return vaultError<std::vector<std::uint8_t>>(
                "authentication-failed",
                "object stream failed authentication (tampered, truncated, or reordered)");
        }
        plaintext.insert(plaintext.end(), chunk.begin(),
                         chunk.begin() + static_cast<std::ptrdiff_t>(plaintextLength));
        offset += length;
        if (tag == crypto_secretstream_xchacha20poly1305_TAG_FINAL) {
            sawFinal = true;
            if (offset != sealed.size()) {
                return vaultError<std::vector<std::uint8_t>>(
                    "trailing-data", "encrypted object has data after the final chunk");
            }
            break;
        }
    }
    if (!sawFinal) {
        return vaultError<std::vector<std::uint8_t>>(
            "truncated", "encrypted object is missing its final stream tag");
    }
    if (plaintext.size() != header.plaintextBytes) {
        return vaultError<std::vector<std::uint8_t>>(
            "authentication-failed", "encrypted object plaintext size does not match its header",
            nlohmann::json{{"expected", header.plaintextBytes},
                           {"actual", plaintext.size()}});
    }
    return plaintext;
}

std::expected<std::vector<std::uint8_t>, core::ErrorRecord>
sealedObjectHeader(std::span<const std::uint8_t> sealed) {
    auto decoded = decodeHeader(sealed);
    if (!decoded.has_value()) return std::unexpected(decoded.error());
    const std::size_t headerBytes = decoded->second;
    return std::vector<std::uint8_t>(sealed.begin(),
                                     sealed.begin() +
                                         static_cast<std::ptrdiff_t>(headerBytes));
}

std::expected<std::array<std::uint8_t, kKeyIdBytes>, core::ErrorRecord>
sealedObjectKeyId(std::span<const std::uint8_t> sealed) {
    auto decoded = decodeHeader(sealed);
    if (!decoded.has_value()) return std::unexpected(decoded.error());
    return decoded->first.keyId;
}

std::expected<std::vector<std::uint8_t>, core::ErrorRecord>
rewrapObject(const ProjectKey& oldProject, const ProjectKey& newProject,
             const ObjectContext& context, std::span<const std::uint8_t> sealed) {
    if (!oldProject.valid() || !newProject.valid()) {
        return vaultError<std::vector<std::uint8_t>>(
            "invalid-key", "old and new project keys must be valid");
    }
    if (oldProject.id() == newProject.id()) {
        return vaultError<std::vector<std::uint8_t>>(
            "same-key", "object is already wrapped under the requested project key");
    }
    if (!validContext(context)) {
        return vaultError<std::vector<std::uint8_t>>(
            "invalid-argument", "object context must be non-empty and bounded",
            nlohmann::json{{"field", "context"}});
    }
    if (auto ready = ensureSodium(); !ready.has_value()) return std::unexpected(ready.error());

    auto decoded = decodeHeader(sealed);
    if (!decoded.has_value()) return std::unexpected(decoded.error());
    ObjectHeader header = std::move(decoded->first);
    const std::size_t payloadOffset = decoded->second;

    if (header.keyId != oldProject.id()) {
        return vaultError<std::vector<std::uint8_t>>(
            "key-mismatch", "encrypted object is not wrapped under the old project key");
    }
    if (header.projectId != context.projectId || header.objectPath != context.objectPath ||
        header.objectVersion != context.objectVersion) {
        return vaultError<std::vector<std::uint8_t>>(
            "authentication-failed", "object context does not match the encrypted header");
    }

    const auto oldAad = objectAad(header);
    ZeroizingKey dek;
    unsigned long long dekLength = 0;
    if (crypto_aead_xchacha20poly1305_ietf_decrypt(
            dek.bytes.data(), &dekLength, nullptr, header.wrappedDek.data(),
            header.wrappedDek.size(), oldAad.data(), oldAad.size(), header.dekNonce.data(),
            KeyAccess::bytes(oldProject).data()) != 0 ||
        dekLength != dek.bytes.size()) {
        return vaultError<std::vector<std::uint8_t>>(
            "authentication-failed", "object key envelope failed authentication");
    }

    header.keyId = newProject.id();
    randombytes_buf(header.dekNonce.data(), header.dekNonce.size());
    const auto newAad = objectAad(header);
    unsigned long long wrappedLength = 0;
    if (crypto_aead_xchacha20poly1305_ietf_encrypt(
            header.wrappedDek.data(), &wrappedLength, dek.bytes.data(), dek.bytes.size(),
            newAad.data(), newAad.size(), nullptr, header.dekNonce.data(),
            KeyAccess::bytes(newProject).data()) != 0 ||
        wrappedLength != header.wrappedDek.size()) {
        return vaultError<std::vector<std::uint8_t>>("crypto-failure",
                                                     "object key re-wrapping failed");
    }

    std::vector<std::uint8_t> rewrapped = encodeHeader(header);
    rewrapped.insert(rewrapped.end(),
                     sealed.begin() + static_cast<std::ptrdiff_t>(payloadOffset), sealed.end());
    return rewrapped;
}

}  // namespace voyabon::vault

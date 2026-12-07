// voyabon-vault - encrypted object-store primitives (post-v1.0 Phase 6).
//
// Envelope encryption: a passphrase-derived master key wraps a project KEK,
// which wraps a per-object DEK. Objects are encrypted with
// XChaCha20-Poly1305 secretstream in 64 KiB chunks. The header binds the
// project id, canonical object path, object version, key ids, stream header,
// plaintext size, and chunk size through the DEK-wrapping AAD, so tampering
// with any of them fails authentication.
//
// This library is the crypto boundary only: it does not read or write project
// files, and it does not implement the isolated service. Keys are move-only,
// zeroized on destruction/reset, and never serialized in plaintext.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "voyabon/error_record.hpp"

namespace voyabon::vault {

inline constexpr std::uint32_t kObjectFormatVersion = 1;
inline constexpr std::uint32_t kAlgorithmXChaCha20Poly1305SecretStream = 1;
inline constexpr std::uint32_t kChunkBytes = 64 * 1024;
inline constexpr std::size_t kKeyBytes = 32;
inline constexpr std::size_t kKeyIdBytes = 16;
inline constexpr std::size_t kNonceBytes = 24;
inline constexpr std::size_t kAeadTagBytes = 16;
inline constexpr std::size_t kSaltBytes = 16;
inline constexpr std::uint64_t kMaxPlaintextBytes = 1ull << 32;  // 4 GiB
inline constexpr std::size_t kMaxContextBytes = 4096;

/// Argon2id parameters. libsodium's crypto_pwhash uses parallelism 1; the
/// field is recorded so the header/KDF profile is explicit.
struct KdfParams {
    std::uint32_t opsLimit = 2;
    std::uint64_t memLimitBytes = 64 * 1024 * 1024;
    std::uint32_t parallelism = 1;
};

struct ProjectContext {
    std::string projectId;
};

struct ObjectContext {
    std::string projectId;
    std::string objectPath;
    std::string objectVersion;
};

class KeyAccess;

/// Passphrase-derived master key. Wraps project KEKs.
class MasterKey {
public:
    MasterKey() = default;
    ~MasterKey();
    MasterKey(const MasterKey&) = delete;
    MasterKey& operator=(const MasterKey&) = delete;
    MasterKey(MasterKey&& other) noexcept;
    MasterKey& operator=(MasterKey&& other) noexcept;

    bool valid() const { return valid_; }
    const std::array<std::uint8_t, kKeyIdBytes>& id() const { return id_; }

    /// Crypto-shredding primitive: zeroize and invalidate.
    void reset();

private:
    std::array<std::uint8_t, kKeyBytes> key_{};
    std::array<std::uint8_t, kKeyIdBytes> id_{};
    bool valid_ = false;

    friend class KeyAccess;
};

/// Per-project key-encryption key (KEK). Wraps object DEKs.
class ProjectKey {
public:
    ProjectKey() = default;
    ~ProjectKey();
    ProjectKey(const ProjectKey&) = delete;
    ProjectKey& operator=(const ProjectKey&) = delete;
    ProjectKey(ProjectKey&& other) noexcept;
    ProjectKey& operator=(ProjectKey&& other) noexcept;

    bool valid() const { return valid_; }
    const std::array<std::uint8_t, kKeyIdBytes>& id() const { return id_; }

    /// Crypto-shredding primitive: zeroize and invalidate.
    void reset();

private:
    std::array<std::uint8_t, kKeyBytes> key_{};
    std::array<std::uint8_t, kKeyIdBytes> id_{};
    bool valid_ = false;

    friend class KeyAccess;
};

/// A wrapped key envelope. The ciphertext is safe to store; the key id names
/// the wrapped key (project KEK for project envelopes, DEK for object headers).
struct WrappedKey {
    std::array<std::uint8_t, kKeyIdBytes> keyId{};
    std::array<std::uint8_t, kNonceBytes> nonce{};
    std::array<std::uint8_t, kKeyBytes + kAeadTagBytes> ciphertext{};
};

struct DerivedMasterKey {
    MasterKey key;
    std::array<std::uint8_t, kSaltBytes> salt{};
    KdfParams params;
};

/// Generate a random master key or project KEK (32 random bytes + 16-byte id).
std::expected<MasterKey, core::ErrorRecord> generateMasterKey();
std::expected<ProjectKey, core::ErrorRecord> generateProjectKey();

/// Derive a master key with a fresh random salt (returned for storage) or an
/// explicit salt. Empty passphrases and out-of-range KDF parameters are
/// rejected. The same passphrase+salt+params produce the same key.
std::expected<DerivedMasterKey, core::ErrorRecord>
deriveMasterKey(std::string_view passphrase, const KdfParams& params = {});
std::expected<MasterKey, core::ErrorRecord>
deriveMasterKeyWithSalt(std::string_view passphrase,
                        std::span<const std::uint8_t, kSaltBytes> salt,
                        const KdfParams& params = {});

/// Wrap/unwrap a project KEK with a master key. The project context is bound
/// into the AAD, so unwrapping under a different project id fails.
std::expected<WrappedKey, core::ErrorRecord>
wrapProjectKey(const MasterKey& master, const ProjectKey& project,
               const ProjectContext& context);
std::expected<ProjectKey, core::ErrorRecord>
unwrapProjectKey(const MasterKey& master, const WrappedKey& wrapped,
                 const ProjectContext& context);

/// Seal/open one object. The sealed bytes are `header || secretstream chunks`
/// and are self-contained apart from the project KEK. Opening verifies the
/// header AAD, stream tags, chunk order, final tag, and plaintext size.
std::expected<std::vector<std::uint8_t>, core::ErrorRecord>
sealObject(const ProjectKey& project, const ObjectContext& context,
           std::span<const std::uint8_t> plaintext);
std::expected<std::vector<std::uint8_t>, core::ErrorRecord>
openObject(const ProjectKey& project, const ObjectContext& context,
           std::span<const std::uint8_t> sealed);

}  // namespace voyabon::vault

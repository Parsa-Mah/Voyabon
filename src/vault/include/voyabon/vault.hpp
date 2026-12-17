// voyabon-vault - encrypted object-store primitives (post-v1.0 Phase 6).
//
// Envelope encryption: a passphrase-derived master key wraps a project KEK,
// which wraps a per-object DEK. Objects are encrypted with
// XChaCha20-Poly1305 secretstream in 64 KiB chunks. The header binds the
// project id, canonical object path, object version, key ids, stream header,
// plaintext size, and chunk size through the DEK-wrapping AAD, so tampering
// with any of them fails authentication.
//
// The library also provides the persistence layer: canonical key-envelope JSON,
// private atomic file writes (0600 files; newly created directories 0700),
// sealed object files, and optional one-time recovery wraps. It does not
// implement the isolated service or sealed-project opt-in.
// Keys are move-only, zeroized on destruction/reset, page-locked on a
// best-effort basis, and never serialized in plaintext.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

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
inline constexpr std::uint32_t kKeyEnvelopeFormatVersion = 1;
inline constexpr std::uint64_t kMaxKeyEnvelopeBytes = 64ull * 1024ull;
inline constexpr std::uint64_t kMaxObjectHeaderBytes = 16ull * 1024ull;

/// Upper bound on a sealed object file: the plaintext cap plus per-chunk
/// secretstream tags and the maximum header. Crypto stays at 4 GiB; callers
/// that read untrusted files should pass a smaller maxSealedBytes policy cap.
inline constexpr std::uint64_t kMaxSealedObjectBytes =
    kMaxPlaintextBytes +
    ((kMaxPlaintextBytes + kChunkBytes - 1) / kChunkBytes) * (kAeadTagBytes + 1) +
    kMaxObjectHeaderBytes;

/// Argon2id parameter bounds enforced for untrusted key envelopes and direct
/// callers. The defaults (2 ops, 64 MiB) are the interactive baseline; the
/// caps keep a tampered envelope from turning unlock into a long stall or OOM.
inline constexpr std::uint32_t kMinKdfOps = 1;
inline constexpr std::uint32_t kMaxKdfOps = 16;
inline constexpr std::uint64_t kMinKdfMemoryBytes = 8ull * 1024 * 1024;
inline constexpr std::uint64_t kMaxKdfMemoryBytes = 1ull * 1024 * 1024 * 1024;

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

    /// Best-effort page-level mlock of the key bytes; false when the platform
    /// or memlock limit rejected the lock. Keys remain zeroized either way.
    bool memoryLocked() const { return memoryLocked_; }

    /// Crypto-shredding primitive: zeroize, unlock, and invalidate.
    void reset();

private:
    std::array<std::uint8_t, kKeyBytes> key_{};
    std::array<std::uint8_t, kKeyIdBytes> id_{};
    bool valid_ = false;
    bool memoryLocked_ = false;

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

    /// Best-effort page-level mlock of the key bytes; false when the platform
    /// or memlock limit rejected the lock. Keys remain zeroized either way.
    bool memoryLocked() const { return memoryLocked_; }

    /// Crypto-shredding primitive: zeroize, unlock, and invalidate.
    void reset();

private:
    std::array<std::uint8_t, kKeyBytes> key_{};
    std::array<std::uint8_t, kKeyIdBytes> id_{};
    bool valid_ = false;
    bool memoryLocked_ = false;

    friend class KeyAccess;
};

/// A wrapped key envelope. The ciphertext is safe to store; the key id names
/// the wrapped key (project KEK for project envelopes, DEK for object headers).
struct WrappedKey {
    std::array<std::uint8_t, kKeyIdBytes> keyId{};
    std::array<std::uint8_t, kNonceBytes> nonce{};
    std::array<std::uint8_t, kKeyBytes + kAeadTagBytes> ciphertext{};
};

/// A recovery wrap keeps a second copy of the project KEK under a random
/// high-entropy key. The key is shown once as a recovery code or split into
/// Shamir shares; it is never stored in the envelope in plaintext. A zero
/// share count means the recovery key is presented as a single code.
struct RecoveryWrap {
    std::array<std::uint8_t, kKeyIdBytes> masterKeyId{};
    WrappedKey wrappedProjectKey;
    std::uint32_t shares = 0;
    std::uint32_t threshold = 0;
};

/// Shamir recovery shares: a 2-of-3 split by default any two shares
/// reconstruct the one-time recovery key. Shares are project-bound and carry
/// their own checksum.
inline constexpr std::uint32_t kRecoveryShareCount = 3;
inline constexpr std::uint32_t kRecoveryShareThreshold = 2;
inline constexpr std::uint32_t kMaxRecoveryShares = 16;

/// How the master key is obtained. The first format supports passphrase
/// derivation only; a service-held source can be added in a new format version.
enum class KeyEnvelopeSource : std::uint8_t {
    Passphrase = 1,
};

/// Persistent project key envelope: the KDF inputs, the master key id, and the
/// wrapped project KEK. Binary fields serialize as 0x-prefixed lowercase hex.
/// An optional recovery wrap is stored alongside the passphrase wrap.
struct KeyEnvelope {
    std::string projectId;
    KeyEnvelopeSource source = KeyEnvelopeSource::Passphrase;
    KdfParams kdf;
    std::array<std::uint8_t, kSaltBytes> salt{};
    std::array<std::uint8_t, kKeyIdBytes> masterKeyId{};
    WrappedKey wrappedProjectKey;
    std::optional<RecoveryWrap> recovery;

    nlohmann::json toJSON() const;
    static std::expected<KeyEnvelope, core::ErrorRecord> fromJSON(const nlohmann::json& json);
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

/// Build a master key from 32 raw random bytes. Recovery codes are raw keys,
/// not passphrases, so they bypass Argon2id.
std::expected<MasterKey, core::ErrorRecord>
masterKeyFromBytes(std::span<const std::uint8_t, kKeyBytes> bytes);

/// Encode a recovery code bound to a project id (Crockford base32 with a
/// checksum) or decode and verify one. The code carries the 32-byte key plus a
/// project-bound checksum; it is never persisted in the envelope.
std::string encodeRecoveryCode(std::string_view projectId,
                               std::span<const std::uint8_t, kKeyBytes> key);
std::expected<std::array<std::uint8_t, kKeyBytes>, core::ErrorRecord>
decodeRecoveryCode(std::string_view projectId, std::string_view code);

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

/// Return the encoded header of a sealed object. The header is the portion
/// before the secretstream payload and is the only part a KEK rotation changes.
std::expected<std::vector<std::uint8_t>, core::ErrorRecord>
sealedObjectHeader(std::span<const std::uint8_t> sealed);

/// Return the project-key id recorded in a sealed object header. Parsing does
/// not authenticate the object; callers must still open it with the key.
std::expected<std::array<std::uint8_t, kKeyIdBytes>, core::ErrorRecord>
sealedObjectKeyId(std::span<const std::uint8_t> sealed);

/// Rewrap one object's DEK from `oldProject` to `newProject` without
/// re-encrypting the payload. The object context and old key id must match the
/// header, and the returned bytes open with `newProject` at the same context.
std::expected<std::vector<std::uint8_t>, core::ErrorRecord>
rewrapObject(const ProjectKey& oldProject, const ProjectKey& newProject,
             const ObjectContext& context, std::span<const std::uint8_t> sealed);

/// Create a fresh project key and wrap it under a passphrase-derived master key.
std::expected<KeyEnvelope, core::ErrorRecord>
createKeyEnvelope(std::string_view projectId, std::string_view passphrase,
                  const KdfParams& params = {});

/// Create a fresh project key, wrap it under a passphrase-derived master key,
/// and add a recovery wrap. The returned code is the only copy of the recovery
/// secret; it is shown once and never stored in the envelope.
struct KeyEnvelopeWithRecovery {
    KeyEnvelope envelope;
    std::string recoveryCode;
};

std::expected<KeyEnvelopeWithRecovery, core::ErrorRecord>
createKeyEnvelopeWithRecovery(std::string_view projectId, std::string_view passphrase,
                              const KdfParams& params = {});

/// Wrap `project` under a fresh random recovery key and return the wrap plus
/// the one-time recovery code. Used at creation and when minting a replacement.
struct RecoveryMaterial {
    RecoveryWrap wrap;
    std::string code;
};

std::expected<RecoveryMaterial, core::ErrorRecord>
createRecovery(std::string_view projectId, const ProjectKey& project);

/// Split a fresh recovery key into Shamir shares (default 2-of-3) and wrap the
/// project KEK under it. The returned shares are the only copies of the
/// recovery secret; any `threshold` distinct shares reconstruct the key, while
/// a single share reveals nothing about it.
struct RecoverySharesMaterial {
    RecoveryWrap wrap;
    std::vector<std::string> shares;
};

std::expected<RecoverySharesMaterial, core::ErrorRecord>
createRecoveryShares(std::string_view projectId, const ProjectKey& project,
                     std::uint32_t shareCount = kRecoveryShareCount,
                     std::uint32_t threshold = kRecoveryShareThreshold);

/// Create a new envelope that wraps an existing project key under a fresh
/// passphrase-derived master key. This is the passphrase-rotation primitive:
/// sealed objects remain readable because the project KEK is unchanged.
std::expected<KeyEnvelope, core::ErrorRecord>
rewrapKeyEnvelope(std::string_view projectId, std::string_view passphrase,
                  const ProjectKey& project, const KdfParams& params = {});

/// Derive the master key from the envelope's salt/params and unwrap the project
/// key. A wrong passphrase or a modified envelope fails authentication.
std::expected<ProjectKey, core::ErrorRecord>
unlockProjectKey(const KeyEnvelope& envelope, std::string_view passphrase);

/// Unlock the project key with a recovery code from the envelope's recovery
/// wrap. A wrong, malformed, truncated, or wrong-project code fails before any
/// key material is returned. Callers should remove the wrap after a successful
/// unlock to make the code one-time.
std::expected<ProjectKey, core::ErrorRecord>
unlockProjectKeyWithRecovery(const KeyEnvelope& envelope, std::string_view recoveryCode);

/// Unlock the project key with Shamir recovery shares. At least the envelope's
/// threshold of distinct shares is required; duplicate indexes, mixed share
/// sets, wrong-project shares, and tampered checksums fail before any key
/// material is returned. Callers should remove the wrap after a successful
/// unlock to make the share set one-time.
std::expected<ProjectKey, core::ErrorRecord>
unlockProjectKeyWithRecoveryShares(const KeyEnvelope& envelope,
                                   std::span<const std::string> shares);

/// Create missing path components as owner-only directories (0700 on POSIX,
/// a protected current-user DACL on Windows). An existing directory is
/// validated but deliberately left untouched.
std::expected<void, core::ErrorRecord>
ensurePrivateDirectory(const std::filesystem::path& directory);

/// Serialize a key envelope as canonical JSON and atomically replace an
/// owner-only file (0600 / protected DACL). Missing parent directories are
/// created owner-only.
std::expected<void, core::ErrorRecord>
writeKeyEnvelopeFile(const std::filesystem::path& path, const KeyEnvelope& envelope);
std::expected<KeyEnvelope, core::ErrorRecord>
readKeyEnvelopeFile(const std::filesystem::path& path);

/// Seal plaintext and atomically replace an owner-only object file, or read
/// and open one. No plaintext is written to disk; missing parent directories
/// are owner-only.
std::expected<void, core::ErrorRecord>
writeSealedObject(const std::filesystem::path& path, const ProjectKey& project,
                  const ObjectContext& context,
                  std::span<const std::uint8_t> plaintext);
std::expected<std::vector<std::uint8_t>, core::ErrorRecord>
readSealedObject(const std::filesystem::path& path, const ProjectKey& project,
                 const ObjectContext& context,
                 std::uint64_t maxSealedBytes = kMaxSealedObjectBytes);

}  // namespace voyabon::vault

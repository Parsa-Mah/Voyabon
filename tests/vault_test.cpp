// voyabon-vault - envelope encryption and object-stream tests (Phase 6).
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "voyabon/platform.hpp"
#include "voyabon/vault.hpp"

#if defined(_WIN32)
#include "windows_acl.hpp"
#endif

namespace {

namespace vault = voyabon::vault;
namespace fs = std::filesystem;

vault::KdfParams testParams() {
    return vault::KdfParams{1, 8ull * 1024 * 1024, 1};
}

class TempDir {
public:
    explicit TempDir(const std::string& tag) {
        static std::atomic<int> counter{0};
        const int index = counter.fetch_add(1);
        path_ = fs::temp_directory_path() / ("voyabon-vault-" +
                                             std::to_string(voyabon::platform::processId()) +
                                             "-" + std::to_string(index) + "-" + tag);
        std::error_code error;
        fs::remove_all(path_, error);
        fs::create_directories(path_, error);
        EXPECT_FALSE(error) << error.message();
    }

    ~TempDir() {
        std::error_code error;
        fs::remove_all(path_, error);
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

#if !defined(_WIN32)
fs::perms permissionBits(const fs::path& path) {
    std::error_code error;
    return fs::status(path, error).permissions();
}

constexpr fs::perms kPermissionMask =
    fs::perms::owner_all | fs::perms::group_all | fs::perms::others_all;
#endif

void expectOwnerOnlyFile(const fs::path& path) {
#if defined(_WIN32)
    std::string reason;
    EXPECT_TRUE(voyabon::test::isOwnerOnlyAcl(path, false, reason)) << path << ": " << reason;
#else
    EXPECT_EQ(permissionBits(path) & kPermissionMask,
              fs::perms::owner_read | fs::perms::owner_write)
        << path;
#endif
}

void expectOwnerOnlyDirectory(const fs::path& path) {
#if defined(_WIN32)
    std::string reason;
    EXPECT_TRUE(voyabon::test::isOwnerOnlyAcl(path, true, reason)) << path << ": " << reason;
#else
    EXPECT_EQ(permissionBits(path) & kPermissionMask, fs::perms::owner_all) << path;
#endif
}

std::vector<std::string> directoryEntries(const fs::path& directory) {
    std::vector<std::string> names;
    for (const auto& entry : fs::directory_iterator(directory)) {
        names.push_back(entry.path().filename().string());
    }
    std::sort(names.begin(), names.end());
    return names;
}

std::string readTextFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
}

vault::ProjectContext projectContext() { return vault::ProjectContext{"project-1"}; }

vault::ObjectContext objectContext() {
    return vault::ObjectContext{"project-1", "cards/fireball.json", "etag-1"};
}

std::vector<std::uint8_t> bytesOf(const std::string& text) {
    return std::vector<std::uint8_t>(text.begin(), text.end());
}

std::array<std::uint8_t, vault::kSaltBytes> saltWith(std::uint8_t seed) {
    std::array<std::uint8_t, vault::kSaltBytes> salt{};
    for (std::size_t index = 0; index < salt.size(); ++index) {
        salt[index] = static_cast<std::uint8_t>(seed + index);
    }
    return salt;
}

}  // namespace

TEST(Vault, Argon2idDerivationIsStableAndSaltBound) {
    const auto salt = saltWith(0x20);
    auto first = vault::deriveMasterKeyWithSalt("correct horse battery staple", salt, testParams());
    ASSERT_TRUE(first.has_value()) << first.error().message;
    auto second =
        vault::deriveMasterKeyWithSalt("correct horse battery staple", salt, testParams());
    ASSERT_TRUE(second.has_value()) << second.error().message;

    auto project = vault::generateProjectKey();
    ASSERT_TRUE(project.has_value()) << project.error().message;
    auto wrapped = vault::wrapProjectKey(*first, *project, projectContext());
    ASSERT_TRUE(wrapped.has_value()) << wrapped.error().message;

    auto unwrapped = vault::unwrapProjectKey(*second, *wrapped, projectContext());
    EXPECT_TRUE(unwrapped.has_value()) << unwrapped.error().message;

    const auto otherSalt = saltWith(0x80);
    auto other = vault::deriveMasterKeyWithSalt("correct horse battery staple", otherSalt,
                                                testParams());
    ASSERT_TRUE(other.has_value()) << other.error().message;
    auto wrongSalt = vault::unwrapProjectKey(*other, *wrapped, projectContext());
    EXPECT_FALSE(wrongSalt.has_value());
    EXPECT_EQ(wrongSalt.error().code, "authentication-failed");

    auto wrongPassphrase =
        vault::deriveMasterKeyWithSalt("wrong passphrase", salt, testParams());
    ASSERT_TRUE(wrongPassphrase.has_value()) << wrongPassphrase.error().message;
    auto wrong = vault::unwrapProjectKey(*wrongPassphrase, *wrapped, projectContext());
    EXPECT_FALSE(wrong.has_value());
}

TEST(Vault, ProjectKeyWrapBindsMasterAndProject) {
    auto master = vault::generateMasterKey();
    auto otherMaster = vault::generateMasterKey();
    auto project = vault::generateProjectKey();
    ASSERT_TRUE(master.has_value());
    ASSERT_TRUE(otherMaster.has_value());
    ASSERT_TRUE(project.has_value());

    auto wrapped = vault::wrapProjectKey(*master, *project, projectContext());
    ASSERT_TRUE(wrapped.has_value()) << wrapped.error().message;
    auto unwrapped = vault::unwrapProjectKey(*master, *wrapped, projectContext());
    ASSERT_TRUE(unwrapped.has_value()) << unwrapped.error().message;
    EXPECT_EQ(unwrapped->id(), project->id());

    auto wrongProject = vault::unwrapProjectKey(*master, *wrapped, {"project-2"});
    EXPECT_FALSE(wrongProject.has_value());

    auto wrongMaster = vault::unwrapProjectKey(*otherMaster, *wrapped, projectContext());
    EXPECT_FALSE(wrongMaster.has_value());
    EXPECT_EQ(wrongMaster.error().code, "authentication-failed");

    auto tampered = *wrapped;
    tampered.ciphertext[0] ^= 0x01;
    auto tamperedResult = vault::unwrapProjectKey(*master, tampered, projectContext());
    EXPECT_FALSE(tamperedResult.has_value());
}

TEST(Vault, EmptyObjectRoundTrips) {
    auto project = vault::generateProjectKey();
    ASSERT_TRUE(project.has_value());

    auto sealed = vault::sealObject(*project, objectContext(), {});
    ASSERT_TRUE(sealed.has_value()) << sealed.error().message;
    auto opened = vault::openObject(*project, objectContext(), *sealed);
    ASSERT_TRUE(opened.has_value()) << opened.error().message;
    EXPECT_TRUE(opened->empty());
}

TEST(Vault, ObjectRoundTripsAcrossChunksAndPreservesBytes) {
    auto project = vault::generateProjectKey();
    ASSERT_TRUE(project.has_value());

    std::vector<std::uint8_t> plaintext(200'000);
    for (std::size_t index = 0; index < plaintext.size(); ++index) {
        plaintext[index] = static_cast<std::uint8_t>(index % 251);
    }

    auto sealed = vault::sealObject(*project, objectContext(), plaintext);
    ASSERT_TRUE(sealed.has_value()) << sealed.error().message;
    EXPECT_GT(sealed->size(), plaintext.size());
    EXPECT_EQ(std::search(sealed->begin(), sealed->end(), plaintext.begin(), plaintext.end()),
              sealed->end());

    auto opened = vault::openObject(*project, objectContext(), *sealed);
    ASSERT_TRUE(opened.has_value()) << opened.error().message;
    EXPECT_EQ(*opened, plaintext);
}

TEST(Vault, ContextAndKeyMismatchAreRejected) {
    auto project = vault::generateProjectKey();
    auto other = vault::generateProjectKey();
    ASSERT_TRUE(project.has_value());
    ASSERT_TRUE(other.has_value());

    auto sealed = vault::sealObject(*project, objectContext(), bytesOf("hello vault"));
    ASSERT_TRUE(sealed.has_value()) << sealed.error().message;

    auto wrongPath = vault::openObject(
        *project, vault::ObjectContext{"project-1", "cards/other.json", "etag-1"}, *sealed);
    EXPECT_FALSE(wrongPath.has_value());
    EXPECT_EQ(wrongPath.error().code, "authentication-failed");

    auto wrongVersion = vault::openObject(
        *project, vault::ObjectContext{"project-1", "cards/fireball.json", "etag-2"}, *sealed);
    EXPECT_FALSE(wrongVersion.has_value());

    auto wrongKey = vault::openObject(*other, objectContext(), *sealed);
    EXPECT_FALSE(wrongKey.has_value());
    EXPECT_EQ(wrongKey.error().code, "key-mismatch");
}

TEST(Vault, HeaderAndStreamTamperingAreRejected) {
    auto project = vault::generateProjectKey();
    ASSERT_TRUE(project.has_value());
    auto sealedValue = vault::sealObject(*project, objectContext(), bytesOf("tamper me"));
    ASSERT_TRUE(sealedValue.has_value()) << sealedValue.error().message;
    const auto& sealed = *sealedValue;

    auto tamperedKeyId = sealed;
    tamperedKeyId[8] ^= 0x01;
    EXPECT_FALSE(vault::openObject(*project, objectContext(), tamperedKeyId).has_value());

    auto tamperedStream = sealed;
    tamperedStream.back() ^= 0x01;
    EXPECT_FALSE(vault::openObject(*project, objectContext(), tamperedStream).has_value());

    auto truncated = sealed;
    truncated.resize(truncated.size() - 1);
    EXPECT_FALSE(vault::openObject(*project, objectContext(), truncated).has_value());

    auto extended = sealed;
    extended.push_back(0);
    EXPECT_FALSE(vault::openObject(*project, objectContext(), extended).has_value());
}

TEST(Vault, ReorderedChunksAreRejected) {
    auto project = vault::generateProjectKey();
    ASSERT_TRUE(project.has_value());

    std::vector<std::uint8_t> plaintext(260'000, 0x5A);
    auto sealedValue = vault::sealObject(*project, objectContext(), plaintext);
    ASSERT_TRUE(sealedValue.has_value()) << sealedValue.error().message;
    auto sealed = *sealedValue;

    const auto context = objectContext();
    const std::size_t headerSize = 36 + 4 + context.projectId.size() + 4 +
                                   context.objectPath.size() + 4 + context.objectVersion.size() +
                                   vault::kNonceBytes + vault::kKeyBytes + vault::kAeadTagBytes +
                                   24;
    const std::size_t chunkSize = vault::kChunkBytes + 17;
    ASSERT_LT(headerSize + 2 * chunkSize, sealed.size());
    std::vector<std::uint8_t> reordered;
    reordered.reserve(sealed.size());
    reordered.insert(reordered.end(), sealed.begin(),
                     sealed.begin() + static_cast<std::ptrdiff_t>(headerSize));
    reordered.insert(
        reordered.end(),
        sealed.begin() + static_cast<std::ptrdiff_t>(headerSize + chunkSize),
        sealed.begin() + static_cast<std::ptrdiff_t>(headerSize + 2 * chunkSize));
    reordered.insert(reordered.end(),
                     sealed.begin() + static_cast<std::ptrdiff_t>(headerSize),
                     sealed.begin() + static_cast<std::ptrdiff_t>(headerSize + chunkSize));
    reordered.insert(
        reordered.end(),
        sealed.begin() + static_cast<std::ptrdiff_t>(headerSize + 2 * chunkSize),
        sealed.end());

    auto opened = vault::openObject(*project, context, reordered);
    EXPECT_FALSE(opened.has_value());
}

TEST(Vault, CryptoShreddingInvalidatesKeys) {
    auto project = vault::generateProjectKey();
    ASSERT_TRUE(project.has_value());
    auto sealed = vault::sealObject(*project, objectContext(), bytesOf("shred me"));
    ASSERT_TRUE(sealed.has_value()) << sealed.error().message;

    project->reset();
    EXPECT_FALSE(project->valid());
    auto opened = vault::openObject(*project, objectContext(), *sealed);
    EXPECT_FALSE(opened.has_value());
    EXPECT_EQ(opened.error().code, "invalid-key");
}

TEST(Vault, KeyMemoryLockingIsBestEffortAndMovePreservesKey) {
    auto project = vault::generateProjectKey();
    ASSERT_TRUE(project.has_value());
    if (!project->memoryLocked()) GTEST_SKIP() << "mlock unavailable in this environment";
    EXPECT_TRUE(project->valid());

    vault::ProjectKey moved = std::move(*project);
    EXPECT_TRUE(moved.valid());
    EXPECT_FALSE(project->valid());
    EXPECT_TRUE(moved.memoryLocked());

    moved.reset();
    EXPECT_FALSE(moved.valid());
    EXPECT_FALSE(moved.memoryLocked());
}

TEST(Vault, RejectsUnsupportedHeadersAndInvalidArguments) {
    auto project = vault::generateProjectKey();
    ASSERT_TRUE(project.has_value());
    auto sealedValue = vault::sealObject(*project, objectContext(), bytesOf("headers"));
    ASSERT_TRUE(sealedValue.has_value()) << sealedValue.error().message;

    auto futureVersion = *sealedValue;
    futureVersion[4] = 99;
    auto versionResult = vault::openObject(*project, objectContext(), futureVersion);
    ASSERT_FALSE(versionResult.has_value());
    EXPECT_EQ(versionResult.error().code, "unsupported-version");

    auto futureAlgorithm = *sealedValue;
    futureAlgorithm[5] = 99;
    auto algorithmResult = vault::openObject(*project, objectContext(), futureAlgorithm);
    ASSERT_FALSE(algorithmResult.has_value());
    EXPECT_EQ(algorithmResult.error().code, "unsupported-algorithm");

    auto empty = vault::openObject(*project, objectContext(), {});
    ASSERT_FALSE(empty.has_value());
    EXPECT_EQ(empty.error().code, "truncated");

    const auto salt = saltWith(0x10);
    auto emptyPassphrase = vault::deriveMasterKeyWithSalt("", salt, testParams());
    EXPECT_FALSE(emptyPassphrase.has_value());
    EXPECT_EQ(emptyPassphrase.error().code, "invalid-argument");

    vault::KdfParams weak = testParams();
    weak.memLimitBytes = 1024;
    auto weakMemory = vault::deriveMasterKeyWithSalt("passphrase", salt, weak);
    EXPECT_FALSE(weakMemory.has_value());

    vault::KdfParams parallel = testParams();
    parallel.parallelism = 2;
    auto parallelResult = vault::deriveMasterKeyWithSalt("passphrase", salt, parallel);
    EXPECT_FALSE(parallelResult.has_value());

    vault::KdfParams excessiveOps = testParams();
    excessiveOps.opsLimit = vault::kMaxKdfOps + 1;
    auto opsResult = vault::deriveMasterKeyWithSalt("passphrase", salt, excessiveOps);
    ASSERT_FALSE(opsResult.has_value());
    EXPECT_EQ(opsResult.error().code, "invalid-argument");
    EXPECT_EQ(opsResult.error().context.value("maximum", 0u), vault::kMaxKdfOps);

    vault::KdfParams excessiveMemory = testParams();
    excessiveMemory.memLimitBytes = vault::kMaxKdfMemoryBytes + 1;
    auto memoryResult = vault::deriveMasterKeyWithSalt("passphrase", salt, excessiveMemory);
    ASSERT_FALSE(memoryResult.has_value());
    EXPECT_EQ(memoryResult.error().code, "invalid-argument");
    EXPECT_EQ(memoryResult.error().context.value("maximum", 0ull),
              vault::kMaxKdfMemoryBytes);
}

TEST(Vault, ProjectKeyRewrapKeepsPayloadAndChangesKeyId) {
    auto oldKey = vault::generateProjectKey();
    auto newKey = vault::generateProjectKey();
    ASSERT_TRUE(oldKey.has_value());
    ASSERT_TRUE(newKey.has_value());
    ASSERT_NE(oldKey->id(), newKey->id());

    const std::string payload = "rewrap keeps this payload byte-identical";
    auto sealedValue = vault::sealObject(*oldKey, objectContext(), bytesOf(payload));
    ASSERT_TRUE(sealedValue.has_value()) << sealedValue.error().message;

    auto header = vault::sealedObjectHeader(*sealedValue);
    ASSERT_TRUE(header.has_value()) << header.error().message;
    EXPECT_LT(header->size(), sealedValue->size());
    auto oldId = vault::sealedObjectKeyId(*sealedValue);
    ASSERT_TRUE(oldId.has_value());
    EXPECT_EQ(*oldId, oldKey->id());

    auto wrongContext = vault::rewrapObject(
        *oldKey, *newKey, vault::ObjectContext{"project-1", "cards/other.json", "etag-1"},
        *sealedValue);
    EXPECT_FALSE(wrongContext.has_value());

    auto rewrapped = vault::rewrapObject(*oldKey, *newKey, objectContext(), *sealedValue);
    ASSERT_TRUE(rewrapped.has_value()) << rewrapped.error().message;
    ASSERT_EQ(rewrapped->size(), sealedValue->size());
    EXPECT_NE(std::vector<std::uint8_t>(rewrapped->begin(),
                                        rewrapped->begin() +
                                            static_cast<std::ptrdiff_t>(header->size())),
              *header);
    EXPECT_EQ(std::vector<std::uint8_t>(rewrapped->begin() +
                                            static_cast<std::ptrdiff_t>(header->size()),
                                        rewrapped->end()),
              std::vector<std::uint8_t>(sealedValue->begin() +
                                            static_cast<std::ptrdiff_t>(header->size()),
                                        sealedValue->end()));

    auto newId = vault::sealedObjectKeyId(*rewrapped);
    ASSERT_TRUE(newId.has_value());
    EXPECT_EQ(*newId, newKey->id());

    auto oldOpen = vault::openObject(*oldKey, objectContext(), *rewrapped);
    EXPECT_FALSE(oldOpen.has_value());
    auto newOpen = vault::openObject(*newKey, objectContext(), *rewrapped);
    ASSERT_TRUE(newOpen.has_value()) << newOpen.error().message;
    EXPECT_EQ(std::string(newOpen->begin(), newOpen->end()), payload);

    auto sameKey = vault::rewrapObject(*newKey, *newKey, objectContext(), *rewrapped);
    EXPECT_FALSE(sameKey.has_value());
    EXPECT_EQ(sameKey.error().code, "same-key");
}

TEST(VaultStorage, KeyEnvelopeRoundTripsAndUnlocks) {
    auto envelope =
        vault::createKeyEnvelope("project-1", "correct horse battery staple", testParams());
    ASSERT_TRUE(envelope.has_value()) << envelope.error().message;
    EXPECT_EQ(envelope->projectId, "project-1");
    EXPECT_EQ(envelope->source, vault::KeyEnvelopeSource::Passphrase);
    EXPECT_EQ(envelope->kdf.opsLimit, testParams().opsLimit);

    const auto json = envelope->toJSON();
    EXPECT_EQ(json["format_version"].get<std::uint32_t>(), vault::kKeyEnvelopeFormatVersion);
    EXPECT_EQ(json["project_id"].get<std::string>(), "project-1");
    EXPECT_EQ(json["source"].get<std::string>(), "passphrase");
    EXPECT_EQ(json["salt"].get<std::string>().size(), 2 + vault::kSaltBytes * 2);

    auto parsed = vault::KeyEnvelope::fromJSON(json);
    ASSERT_TRUE(parsed.has_value()) << parsed.error().message;
    EXPECT_EQ(parsed->toJSON().dump(), json.dump());

    auto project = vault::unlockProjectKey(*parsed, "correct horse battery staple");
    ASSERT_TRUE(project.has_value()) << project.error().message;
    auto sealed = vault::sealObject(*project, objectContext(), bytesOf("envelope payload"));
    ASSERT_TRUE(sealed.has_value()) << sealed.error().message;
    auto opened = vault::openObject(*project, objectContext(), *sealed);
    ASSERT_TRUE(opened.has_value()) << opened.error().message;
    EXPECT_EQ(*opened, bytesOf("envelope payload"));

    auto wrongPassphrase = vault::unlockProjectKey(*parsed, "wrong passphrase");
    EXPECT_FALSE(wrongPassphrase.has_value());
    EXPECT_EQ(wrongPassphrase.error().code, "authentication-failed");

    auto wrongProject = *parsed;
    wrongProject.projectId = "project-2";
    auto wrongProjectKey =
        vault::unlockProjectKey(wrongProject, "correct horse battery staple");
    EXPECT_FALSE(wrongProjectKey.has_value());
    EXPECT_EQ(wrongProjectKey.error().code, "authentication-failed");

    auto tampered = *parsed;
    tampered.wrappedProjectKey.ciphertext[3] ^= 0x01;
    auto tamperedKey = vault::unlockProjectKey(tampered, "correct horse battery staple");
    EXPECT_FALSE(tamperedKey.has_value());
}

TEST(VaultStorage, KeyEnvelopeRotationKeepsObjectsReadable) {
    auto envelope = vault::createKeyEnvelope("project-1", "old passphrase", testParams());
    ASSERT_TRUE(envelope.has_value()) << envelope.error().message;
    auto project = vault::unlockProjectKey(*envelope, "old passphrase");
    ASSERT_TRUE(project.has_value()) << project.error().message;
    auto sealed = vault::sealObject(*project, objectContext(), bytesOf("sealed payload"));
    ASSERT_TRUE(sealed.has_value()) << sealed.error().message;

    auto rotated =
        vault::rewrapKeyEnvelope("project-1", "new passphrase", *project, testParams());
    ASSERT_TRUE(rotated.has_value()) << rotated.error().message;
    EXPECT_NE(rotated->masterKeyId, envelope->masterKeyId);
    EXPECT_TRUE(rotated->wrappedProjectKey.keyId == envelope->wrappedProjectKey.keyId);

    auto oldUnlock = vault::unlockProjectKey(*rotated, "old passphrase");
    EXPECT_FALSE(oldUnlock.has_value());
    EXPECT_EQ(oldUnlock.error().code, "authentication-failed");

    auto newProject = vault::unlockProjectKey(*rotated, "new passphrase");
    ASSERT_TRUE(newProject.has_value()) << newProject.error().message;
    auto opened = vault::openObject(*newProject, objectContext(), *sealed);
    ASSERT_TRUE(opened.has_value()) << opened.error().message;
    EXPECT_EQ(*opened, bytesOf("sealed payload"));
}

TEST(VaultRecovery, EnvelopeRecoveryUnlocksAndRejectsBadCodes) {
    auto created = vault::createKeyEnvelopeWithRecovery(
        "project-1", "correct horse battery staple", testParams());
    ASSERT_TRUE(created.has_value()) << created.error().message;
    EXPECT_TRUE(created->envelope.recovery.has_value());
    ASSERT_FALSE(created->recoveryCode.empty());
    EXPECT_EQ(created->recoveryCode.rfind("VYB1-", 0), 0u);

    const auto json = created->envelope.toJSON();
    ASSERT_TRUE(json.contains("recovery"));
    EXPECT_EQ(json.dump().find(created->recoveryCode.substr(5)), std::string::npos);
    auto parsed = vault::KeyEnvelope::fromJSON(json);
    ASSERT_TRUE(parsed.has_value()) << parsed.error().message;
    EXPECT_TRUE(parsed->recovery.has_value());

    auto recovered = vault::unlockProjectKeyWithRecovery(*parsed, created->recoveryCode);
    ASSERT_TRUE(recovered.has_value()) << recovered.error().message;
    auto passphraseProject = vault::unlockProjectKey(*parsed, "correct horse battery staple");
    ASSERT_TRUE(passphraseProject.has_value()) << passphraseProject.error().message;
    EXPECT_TRUE(recovered->id() == passphraseProject->id());

    auto sealed = vault::sealObject(*recovered, objectContext(), bytesOf("recovery payload"));
    ASSERT_TRUE(sealed.has_value()) << sealed.error().message;
    auto opened = vault::openObject(*passphraseProject, objectContext(), *sealed);
    ASSERT_TRUE(opened.has_value()) << opened.error().message;
    EXPECT_EQ(*opened, bytesOf("recovery payload"));

    auto tampered = created->recoveryCode;
    tampered.back() = tampered.back() == 'A' ? 'B' : 'A';
    auto badChecksum = vault::unlockProjectKeyWithRecovery(*parsed, tampered);
    EXPECT_FALSE(badChecksum.has_value());
    EXPECT_EQ(badChecksum.error().code, "invalid-recovery-code");

    auto shortCode = vault::unlockProjectKeyWithRecovery(*parsed, "VYB1-ABCD");
    EXPECT_FALSE(shortCode.has_value());
    EXPECT_EQ(shortCode.error().code, "invalid-recovery-code");

    auto invalidCharacter =
        vault::unlockProjectKeyWithRecovery(*parsed, "VYB1-" + std::string(58, 'U'));
    EXPECT_FALSE(invalidCharacter.has_value());
    EXPECT_EQ(invalidCharacter.error().code, "invalid-recovery-code");

    auto wrongProject = *parsed;
    wrongProject.projectId = "project-2";
    auto wrongProjectKey =
        vault::unlockProjectKeyWithRecovery(wrongProject, created->recoveryCode);
    EXPECT_FALSE(wrongProjectKey.has_value());
    EXPECT_EQ(wrongProjectKey.error().code, "invalid-recovery-code");

    auto withoutRecovery = *parsed;
    withoutRecovery.recovery.reset();
    auto missing = vault::unlockProjectKeyWithRecovery(withoutRecovery, created->recoveryCode);
    EXPECT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, "recovery-missing");
}

TEST(VaultRecovery, RecoveryCodesAreProjectBoundAndRegenerable) {
    auto created = vault::createKeyEnvelopeWithRecovery(
        "project-1", "correct horse battery staple", testParams());
    ASSERT_TRUE(created.has_value()) << created.error().message;
    auto project = vault::unlockProjectKey(created->envelope, "correct horse battery staple");
    ASSERT_TRUE(project.has_value()) << project.error().message;

    auto first = vault::decodeRecoveryCode("project-1", created->recoveryCode);
    ASSERT_TRUE(first.has_value()) << first.error().message;
    auto second = vault::decodeRecoveryCode("project-1", created->recoveryCode);
    ASSERT_TRUE(second.has_value()) << second.error().message;
    EXPECT_TRUE(*first == *second);

    // Lowercase and grouping are accepted; the checksum still binds the
    // project.
    std::string lowercase = created->recoveryCode;
    std::transform(lowercase.begin(), lowercase.end(), lowercase.begin(),
                   [](unsigned char character) {
                       return static_cast<char>(std::tolower(character));
                   });
    auto decodedLower = vault::decodeRecoveryCode("project-1", lowercase);
    EXPECT_TRUE(decodedLower.has_value()) << decodedLower.error().message;

    auto material = vault::createRecovery("project-1", *project);
    ASSERT_TRUE(material.has_value()) << material.error().message;
    EXPECT_NE(material->code, created->recoveryCode);
    EXPECT_TRUE(material->wrap.masterKeyId != created->envelope.recovery->masterKeyId);

    auto replacement = created->envelope;
    replacement.recovery = material->wrap;
    auto recovered = vault::unlockProjectKeyWithRecovery(replacement, material->code);
    ASSERT_TRUE(recovered.has_value()) << recovered.error().message;
    EXPECT_TRUE(recovered->id() == project->id());
    auto oldCode = vault::unlockProjectKeyWithRecovery(replacement, created->recoveryCode);
    EXPECT_FALSE(oldCode.has_value());
    EXPECT_EQ(oldCode.error().code, "authentication-failed");

    auto emptyProject = vault::createRecovery("", *project);
    EXPECT_FALSE(emptyProject.has_value());
    EXPECT_EQ(emptyProject.error().code, "invalid-argument");
}

TEST(VaultRecovery, ShamirSharesReconstructFromAnyTwo) {
    auto created = vault::createKeyEnvelopeWithRecovery(
        "project-1", "correct horse battery staple", testParams());
    ASSERT_TRUE(created.has_value()) << created.error().message;
    auto project = vault::unlockProjectKey(created->envelope, "correct horse battery staple");
    ASSERT_TRUE(project.has_value()) << project.error().message;

    auto material = vault::createRecoveryShares("project-1", *project);
    ASSERT_TRUE(material.has_value()) << material.error().message;
    ASSERT_EQ(material->shares.size(), 3u);
    EXPECT_FALSE(material->wrap.wrappedProjectKey.ciphertext.empty());
    EXPECT_EQ(material->wrap.shares, 3u);
    EXPECT_EQ(material->wrap.threshold, 2u);
    for (const auto& share : material->shares) {
        EXPECT_EQ(share.rfind("VYS1-", 0), 0u);
    }

    auto envelope = created->envelope;
    envelope.recovery = material->wrap;
    const auto json = envelope.toJSON();
    ASSERT_TRUE(json.contains("recovery"));
    EXPECT_EQ(json.at("recovery").at("shares"), 3);
    EXPECT_EQ(json.at("recovery").at("threshold"), 2);
    EXPECT_EQ(json.dump().find("VYS1"), std::string::npos);
    auto parsed = vault::KeyEnvelope::fromJSON(json);
    ASSERT_TRUE(parsed.has_value()) << parsed.error().message;
    ASSERT_TRUE(parsed->recovery.has_value());
    EXPECT_EQ(parsed->recovery->shares, 3u);
    EXPECT_EQ(parsed->recovery->threshold, 2u);

    const std::array<std::pair<std::size_t, std::size_t>, 3> pairs{
        std::pair<std::size_t, std::size_t>{0, 1},
        std::pair<std::size_t, std::size_t>{0, 2},
        std::pair<std::size_t, std::size_t>{1, 2}};
    for (const auto& [first, second] : pairs) {
        const std::array<std::string, 2> pair{material->shares[first],
                                              material->shares[second]};
        auto recovered = vault::unlockProjectKeyWithRecoveryShares(*parsed, pair);
        ASSERT_TRUE(recovered.has_value()) << recovered.error().message;
        EXPECT_TRUE(recovered->id() == project->id());
    }

    const std::array<std::string, 1> single{material->shares[0]};
    auto insufficient = vault::unlockProjectKeyWithRecoveryShares(*parsed, single);
    EXPECT_FALSE(insufficient.has_value());
    EXPECT_EQ(insufficient.error().code, "recovery-shares-insufficient");

    const std::array<std::string, 2> duplicate{material->shares[0], material->shares[0]};
    auto repeated = vault::unlockProjectKeyWithRecoveryShares(*parsed, duplicate);
    EXPECT_FALSE(repeated.has_value());
    EXPECT_EQ(repeated.error().code, "recovery-shares-duplicate");

    std::string tampered = material->shares[0];
    tampered.back() = tampered.back() == 'A' ? 'B' : 'A';
    const std::array<std::string, 2> tamperedPair{tampered, material->shares[2]};
    auto badShare = vault::unlockProjectKeyWithRecoveryShares(*parsed, tamperedPair);
    EXPECT_FALSE(badShare.has_value());
    EXPECT_EQ(badShare.error().code, "invalid-recovery-share");

    auto wrongProject = *parsed;
    wrongProject.projectId = "project-2";
    const std::array<std::string, 2> firstPair{material->shares[0], material->shares[1]};
    auto bound = vault::unlockProjectKeyWithRecoveryShares(wrongProject, firstPair);
    EXPECT_FALSE(bound.has_value());
    EXPECT_EQ(bound.error().code, "invalid-recovery-share");

    // Code and share modes are mutually exclusive and say which one to use.
    auto codePath = vault::unlockProjectKeyWithRecovery(*parsed, created->recoveryCode);
    EXPECT_FALSE(codePath.has_value());
    EXPECT_EQ(codePath.error().code, "recovery-shares-required");
    auto sharePath =
        vault::unlockProjectKeyWithRecoveryShares(created->envelope, firstPair);
    EXPECT_FALSE(sharePath.has_value());
    EXPECT_EQ(sharePath.error().code, "recovery-code-required");

    // Minting a new share set replaces the old one; only the newest set works.
    auto replacement = vault::createRecoveryShares("project-1", *project);
    ASSERT_TRUE(replacement.has_value()) << replacement.error().message;
    auto rotatedEnvelope = created->envelope;
    rotatedEnvelope.recovery = replacement->wrap;
    const std::array<std::string, 2> replacementPair{replacement->shares[0],
                                                     replacement->shares[1]};
    auto newest = vault::unlockProjectKeyWithRecoveryShares(rotatedEnvelope, replacementPair);
    ASSERT_TRUE(newest.has_value()) << newest.error().message;
    EXPECT_TRUE(newest->id() == project->id());
    auto old = vault::unlockProjectKeyWithRecoveryShares(rotatedEnvelope, firstPair);
    EXPECT_FALSE(old.has_value());
    EXPECT_EQ(old.error().code, "authentication-failed");

    auto tooFewShares = vault::createRecoveryShares("project-1", *project, 1, 1);
    EXPECT_FALSE(tooFewShares.has_value());
    EXPECT_EQ(tooFewShares.error().code, "invalid-argument");
    auto badThreshold = vault::createRecoveryShares("project-1", *project, 3, 4);
    EXPECT_FALSE(badThreshold.has_value());
    EXPECT_EQ(badThreshold.error().code, "invalid-argument");

    auto missingThreshold = json;
    missingThreshold["recovery"].erase("threshold");
    auto malformed = vault::KeyEnvelope::fromJSON(missingThreshold);
    EXPECT_FALSE(malformed.has_value());
    EXPECT_EQ(malformed.error().code, "invalid-envelope");
}

TEST(VaultStorage, KeyEnvelopeWithoutRecoveryStaysReadable) {
    auto envelope =
        vault::createKeyEnvelope("project-1", "correct horse battery staple", testParams());
    ASSERT_TRUE(envelope.has_value()) << envelope.error().message;
    const auto json = envelope->toJSON();
    EXPECT_FALSE(json.contains("recovery"));

    auto parsed = vault::KeyEnvelope::fromJSON(json);
    ASSERT_TRUE(parsed.has_value()) << parsed.error().message;
    EXPECT_FALSE(parsed->recovery.has_value());
    EXPECT_TRUE(vault::unlockProjectKey(*parsed, "correct horse battery staple").has_value());
}

TEST(VaultStorage, KeyEnvelopeRejectsMalformedDocuments) {
    auto envelope =
        vault::createKeyEnvelope("project-1", "correct horse battery staple", testParams());
    ASSERT_TRUE(envelope.has_value()) << envelope.error().message;
    const auto base = envelope->toJSON();

    auto futureVersion = base;
    futureVersion["format_version"] = 2;
    auto futureResult = vault::KeyEnvelope::fromJSON(futureVersion);
    ASSERT_FALSE(futureResult.has_value());
    EXPECT_EQ(futureResult.error().code, "unsupported-version");

    auto unknownSource = base;
    unknownSource["source"] = "tpm";
    auto sourceResult = vault::KeyEnvelope::fromJSON(unknownSource);
    ASSERT_FALSE(sourceResult.has_value());
    EXPECT_EQ(sourceResult.error().code, "unsupported-source");

    auto missingSalt = base;
    missingSalt.erase("salt");
    auto missingSaltResult = vault::KeyEnvelope::fromJSON(missingSalt);
    ASSERT_FALSE(missingSaltResult.has_value());
    EXPECT_EQ(missingSaltResult.error().code, "invalid-envelope");

    auto shortSalt = base;
    shortSalt["salt"] = "0x00112233";
    auto shortSaltResult = vault::KeyEnvelope::fromJSON(shortSalt);
    ASSERT_FALSE(shortSaltResult.has_value());
    EXPECT_EQ(shortSaltResult.error().code, "invalid-envelope");

    auto badHex = base;
    badHex["master_key_id"] =
        std::string("0x") + std::string(vault::kKeyIdBytes * 2, 'z');
    auto badHexResult = vault::KeyEnvelope::fromJSON(badHex);
    ASSERT_FALSE(badHexResult.has_value());
    EXPECT_EQ(badHexResult.error().code, "invalid-envelope");
    EXPECT_EQ(badHexResult.error().context.value("index", -1), 0);

    auto weakKdf = base;
    weakKdf["kdf"]["mem_limit_bytes"] = 1024;
    auto weakKdfResult = vault::KeyEnvelope::fromJSON(weakKdf);
    ASSERT_FALSE(weakKdfResult.has_value());
    EXPECT_EQ(weakKdfResult.error().code, "invalid-envelope");

    auto excessiveOps = base;
    excessiveOps["kdf"]["ops_limit"] = 1000;
    auto excessiveOpsResult = vault::KeyEnvelope::fromJSON(excessiveOps);
    ASSERT_FALSE(excessiveOpsResult.has_value());
    EXPECT_EQ(excessiveOpsResult.error().code, "invalid-envelope");
    EXPECT_EQ(excessiveOpsResult.error().context.value("maximum", 0u), vault::kMaxKdfOps);

    auto excessiveMemory = base;
    excessiveMemory["kdf"]["mem_limit_bytes"] = 4ull * 1024 * 1024 * 1024;
    auto excessiveMemoryResult = vault::KeyEnvelope::fromJSON(excessiveMemory);
    ASSERT_FALSE(excessiveMemoryResult.has_value());
    EXPECT_EQ(excessiveMemoryResult.error().code, "invalid-envelope");
    EXPECT_EQ(excessiveMemoryResult.error().context.value("maximum", 0ull),
              vault::kMaxKdfMemoryBytes);

    auto zeroOps = base;
    zeroOps["kdf"]["ops_limit"] = 0;
    EXPECT_FALSE(vault::KeyEnvelope::fromJSON(zeroOps).has_value());

    auto badParallelism = base;
    badParallelism["kdf"]["parallelism"] = 2;
    auto badParallelismResult = vault::KeyEnvelope::fromJSON(badParallelism);
    ASSERT_FALSE(badParallelismResult.has_value());
    EXPECT_EQ(badParallelismResult.error().code, "invalid-envelope");

    auto emptyProject = base;
    emptyProject["project_id"] = "";
    auto emptyProjectResult = vault::KeyEnvelope::fromJSON(emptyProject);
    ASSERT_FALSE(emptyProjectResult.has_value());
    EXPECT_EQ(emptyProjectResult.error().code, "invalid-envelope");

    auto missingWrapped = base;
    missingWrapped.erase("wrapped_project_key");
    auto missingWrappedResult = vault::KeyEnvelope::fromJSON(missingWrapped);
    ASSERT_FALSE(missingWrappedResult.has_value());
    EXPECT_EQ(missingWrappedResult.error().code, "invalid-envelope");

    auto missingNonce = base;
    missingNonce["wrapped_project_key"].erase("nonce");
    auto missingNonceResult = vault::KeyEnvelope::fromJSON(missingNonce);
    ASSERT_FALSE(missingNonceResult.has_value());
    EXPECT_EQ(missingNonceResult.error().code, "invalid-envelope");

    auto notObject = vault::KeyEnvelope::fromJSON(nlohmann::json::array());
    ASSERT_FALSE(notObject.has_value());
    EXPECT_EQ(notObject.error().code, "invalid-envelope");
}

TEST(VaultStorage, PrivateDirectoriesAreCreatedOwnerOnly) {
    TempDir temp("directories");
    const auto nested = temp.path() / "a" / "b" / "c";
    auto created = vault::ensurePrivateDirectory(nested);
    ASSERT_TRUE(created.has_value()) << created.error().message;
    expectOwnerOnlyDirectory(nested);
    expectOwnerOnlyDirectory(nested.parent_path());
    expectOwnerOnlyDirectory(nested.parent_path().parent_path());

    const auto file = temp.path() / "plain-file";
    {
        std::ofstream out(file);
        out << "x";
    }
    auto notDirectory = vault::ensurePrivateDirectory(file);
    EXPECT_FALSE(notDirectory.has_value());
    EXPECT_EQ(notDirectory.error().code, "invalid-argument");

    auto empty = vault::ensurePrivateDirectory({});
    EXPECT_FALSE(empty.has_value());
    EXPECT_EQ(empty.error().code, "invalid-argument");
}

TEST(VaultStorage, KeyEnvelopeFilesArePrivateAndAtomic) {
    TempDir temp("envelopes");
    const auto path = temp.path() / "keys" / "project.key.json";
    auto envelope = vault::createKeyEnvelope("project-1", "file passphrase", testParams());
    ASSERT_TRUE(envelope.has_value()) << envelope.error().message;

    auto written = vault::writeKeyEnvelopeFile(path, *envelope);
    ASSERT_TRUE(written.has_value()) << written.error().message;
    expectOwnerOnlyDirectory(path.parent_path());
    expectOwnerOnlyFile(path);

    auto read = vault::readKeyEnvelopeFile(path);
    ASSERT_TRUE(read.has_value()) << read.error().message;
    EXPECT_EQ(read->toJSON().dump(), envelope->toJSON().dump());

    expectOwnerOnlyDirectory(path.parent_path());
    const std::string content = readTextFile(path);
    EXPECT_EQ(content.find("file passphrase"), std::string::npos);

    auto replacement =
        vault::createKeyEnvelope("project-2", "second passphrase", testParams());
    ASSERT_TRUE(replacement.has_value()) << replacement.error().message;
    auto replaced = vault::writeKeyEnvelopeFile(path, *replacement);
    ASSERT_TRUE(replaced.has_value()) << replaced.error().message;
    auto reread = vault::readKeyEnvelopeFile(path);
    ASSERT_TRUE(reread.has_value()) << reread.error().message;
    EXPECT_EQ(reread->projectId, "project-2");

    auto missing = vault::readKeyEnvelopeFile(temp.path() / "missing.json");
    EXPECT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, "not-found");

    const auto invalidJsonPath = temp.path() / "invalid.json";
    {
        std::ofstream out(invalidJsonPath);
        out << "{not json";
    }
    auto invalidJson = vault::readKeyEnvelopeFile(invalidJsonPath);
    EXPECT_FALSE(invalidJson.has_value());
    EXPECT_EQ(invalidJson.error().code, "invalid-json");

    const auto invalidEnvelopePath = temp.path() / "invalid-envelope.json";
    {
        std::ofstream out(invalidEnvelopePath);
        out << R"({"format_version":1})";
    }
    auto invalidEnvelope = vault::readKeyEnvelopeFile(invalidEnvelopePath);
    EXPECT_FALSE(invalidEnvelope.has_value());
    EXPECT_EQ(invalidEnvelope.error().code, "invalid-envelope");
    ASSERT_TRUE(invalidEnvelope.error().context.contains("file"));

    const auto entries = directoryEntries(path.parent_path());
    EXPECT_EQ(entries, (std::vector<std::string>{"project.key.json"}));
}

TEST(VaultStorage, SealedObjectFilesArePrivateAndAtomic) {
    TempDir temp("objects");
    const auto path = temp.path() / "objects" / "cards" / "fireball.sealed";
    auto project = vault::generateProjectKey();
    ASSERT_TRUE(project.has_value()) << project.error().message;
    const auto context = objectContext();
    const auto plaintext = bytesOf("visible plaintext marker");

    auto written = vault::writeSealedObject(path, *project, context, plaintext);
    ASSERT_TRUE(written.has_value()) << written.error().message;
    expectOwnerOnlyDirectory(path.parent_path());
    expectOwnerOnlyDirectory(path.parent_path().parent_path());
    expectOwnerOnlyFile(path);

    auto opened = vault::readSealedObject(path, *project, context);
    ASSERT_TRUE(opened.has_value()) << opened.error().message;
    EXPECT_EQ(*opened, plaintext);

    const std::string content = readTextFile(path);
    EXPECT_EQ(content.find("visible plaintext marker"), std::string::npos);

    const auto replacement = bytesOf("replacement payload");
    auto replaced = vault::writeSealedObject(path, *project, context, replacement);
    ASSERT_TRUE(replaced.has_value()) << replaced.error().message;
    auto reopened = vault::readSealedObject(path, *project, context);
    ASSERT_TRUE(reopened.has_value()) << reopened.error().message;
    EXPECT_EQ(*reopened, replacement);

    auto tooLarge = vault::readSealedObject(path, *project, context, 8);
    ASSERT_FALSE(tooLarge.has_value());
    EXPECT_EQ(tooLarge.error().code, "too-large");

    auto wrongContext = vault::readSealedObject(
        path, *project, vault::ObjectContext{"project-1", "cards/other.json", "etag-1"});
    EXPECT_FALSE(wrongContext.has_value());
    EXPECT_EQ(wrongContext.error().code, "authentication-failed");

    auto missing = vault::readSealedObject(temp.path() / "missing.sealed", *project, context);
    EXPECT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, "not-found");

    std::string truncated = readTextFile(path);
    ASSERT_FALSE(truncated.empty());
    truncated.resize(truncated.size() - 1);
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(truncated.data(), static_cast<std::streamsize>(truncated.size()));
    }
    auto truncatedResult = vault::readSealedObject(path, *project, context);
    EXPECT_FALSE(truncatedResult.has_value());

    const auto entries = directoryEntries(path.parent_path());
    EXPECT_EQ(entries, (std::vector<std::string>{"fireball.sealed"}));
}

TEST(VaultStorage, WritesRejectInvalidTargets) {
    TempDir temp("invalid-targets");
    auto project = vault::generateProjectKey();
    ASSERT_TRUE(project.has_value()) << project.error().message;
    const auto context = objectContext();

    const auto parentFile = temp.path() / "not-a-directory";
    {
        std::ofstream out(parentFile);
        out << "x";
    }
    auto invalidParent =
        vault::writeSealedObject(parentFile / "object.sealed", *project, context,
                                 bytesOf("payload"));
    EXPECT_FALSE(invalidParent.has_value());
    EXPECT_EQ(invalidParent.error().code, "invalid-argument");

    auto emptyPath = vault::writeSealedObject({}, *project, context, bytesOf("payload"));
    EXPECT_FALSE(emptyPath.has_value());
    EXPECT_EQ(emptyPath.error().code, "invalid-argument");

    // Invalid UTF-8 in a project id must return a structured error, not throw
    // from JSON serialization.
    const std::string invalidId = std::string("project-") + std::string("\xC3\x28", 2);
    auto invalidEnvelope = vault::createKeyEnvelope(invalidId, "passphrase", testParams());
    ASSERT_TRUE(invalidEnvelope.has_value()) << invalidEnvelope.error().message;
    auto invalidWrite =
        vault::writeKeyEnvelopeFile(temp.path() / "invalid-utf8.json", *invalidEnvelope);
    EXPECT_FALSE(invalidWrite.has_value());
    EXPECT_EQ(invalidWrite.error().code, "invalid-envelope");
}

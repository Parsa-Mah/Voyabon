// voyabon-vault - envelope encryption and object-stream tests (Phase 6).
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "voyabon/vault.hpp"

namespace {

namespace vault = voyabon::vault;

vault::KdfParams testParams() {
    return vault::KdfParams{1, 8ull * 1024 * 1024, 1};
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
}

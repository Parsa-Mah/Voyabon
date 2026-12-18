// voyabon-platform tests (Phase 9, P9.0): file I/O, private directories,
// advisory locks, randomness, path conversion, and process helpers. The suite is
// headless and runs on the current Linux gate; platform-specific assertions are
// guarded so the same file can build on Windows as the port lands.
#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <cwctype>
#endif
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include "voyabon/platform.hpp"

#if defined(_WIN32)
#include "windows_acl.hpp"
#endif

namespace {

namespace fs = std::filesystem;
using voyabon::platform::LockMode;
using voyabon::platform::PlatformError;

std::atomic<std::uint64_t> counter{0};

class TempDirectory {
public:
    TempDirectory() {
        path_ = fs::temp_directory_path() /
                ("voyabon-platform-test-" +
                 std::to_string(voyabon::platform::processId()) + "-" +
                 std::to_string(counter.fetch_add(1, std::memory_order_relaxed)));
        std::error_code error;
        fs::remove_all(path_, error);
        fs::create_directories(path_, error);
        EXPECT_FALSE(error) << error.message();
    }

    ~TempDirectory() {
        std::error_code error;
        fs::remove_all(path_, error);
    }

    TempDirectory(const TempDirectory&) = delete;
    TempDirectory& operator=(const TempDirectory&) = delete;

    const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

std::vector<std::uint8_t> bytesOf(std::string_view text) {
    return std::vector<std::uint8_t>(text.begin(), text.end());
}

std::string textOf(const std::vector<std::uint8_t>& bytes) {
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

}  // namespace

TEST(Platform, AtomicWriteReadRoundTripAndReplace) {
    TempDirectory temp;
    const fs::path target = temp.path() / "nested" / "deeper" / "document.json";

    const auto first = bytesOf("{\"version\":1}\n");
    ASSERT_TRUE(voyabon::platform::writeFileAtomic(target, first).has_value());
    auto read = voyabon::platform::readFileBounded(target, 1024);
    ASSERT_TRUE(read.has_value());
    EXPECT_EQ(textOf(*read), "{\"version\":1}\n");

    const auto second = bytesOf("{\"version\":2}\n");
    ASSERT_TRUE(voyabon::platform::writeFileAtomic(target, second).has_value());
    read = voyabon::platform::readFileBounded(target, 1024);
    ASSERT_TRUE(read.has_value());
    EXPECT_EQ(textOf(*read), "{\"version\":2}\n");

#if !defined(_WIN32)
    std::error_code error;
    const fs::perms filePermissions = fs::status(target, error).permissions();
    ASSERT_FALSE(error) << error.message();
    EXPECT_EQ(filePermissions & fs::perms::all, fs::perms::owner_read | fs::perms::owner_write);
    const fs::perms directoryPermissions =
        fs::status(target.parent_path(), error).permissions();
    ASSERT_FALSE(error) << error.message();
    EXPECT_EQ(directoryPermissions & fs::perms::all, fs::perms::owner_all);
#else
    std::string reason;
    EXPECT_TRUE(voyabon::test::isOwnerOnlyAcl(target, false, reason)) << reason;
    EXPECT_TRUE(voyabon::test::isOwnerOnlyAcl(target.parent_path(), true, reason)) << reason;
#endif
}

TEST(Platform, ReadRejectsOversizedFileAndKeepsItIntact) {
    TempDirectory temp;
    const fs::path target = temp.path() / "large.bin";
    const auto bytes = bytesOf("0123456789");
    ASSERT_TRUE(voyabon::platform::writeFileAtomic(target, bytes).has_value());

    const auto read = voyabon::platform::readFileBounded(target, 4);
    ASSERT_FALSE(read.has_value());
    EXPECT_EQ(read.error().code, "too-large");
    EXPECT_EQ(read.error().size, 10u);
    EXPECT_EQ(read.error().limit, 4u);
    EXPECT_TRUE(fs::exists(target));
}

TEST(Platform, ReadRejectsMissingAndDirectoryPaths) {
    TempDirectory temp;

    const auto missing = voyabon::platform::readFileBounded(temp.path() / "absent", 16);
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, "not-found");

    const auto directory = voyabon::platform::readFileBounded(temp.path(), 16);
    ASSERT_FALSE(directory.has_value());
    EXPECT_EQ(directory.error().code, "read-error");
}

#if !defined(_WIN32)
TEST(Platform, ReadRejectsSymlinks) {
    TempDirectory temp;
    const fs::path target = temp.path() / "real.txt";
    const fs::path link = temp.path() / "link.txt";
    ASSERT_TRUE(voyabon::platform::writeFileAtomic(target, bytesOf("secret")).has_value());
    std::error_code error;
    fs::create_symlink(target, link, error);
    ASSERT_FALSE(error) << error.message();

    const auto read = voyabon::platform::readFileBounded(link, 1024);
    ASSERT_FALSE(read.has_value());
    EXPECT_EQ(read.error().code, "read-error");
}
#endif

TEST(Platform, BoundedWriteRejectsOversizedContentAndKeepsTarget) {
    TempDirectory temp;
    const fs::path target = temp.path() / "document.json";
    ASSERT_TRUE(voyabon::platform::writeFileAtomic(target, bytesOf("keep")).has_value());

    const auto rejected =
        voyabon::platform::writeFileAtomicBounded(target, bytesOf("0123456789"), 4);
    ASSERT_FALSE(rejected.has_value());
    EXPECT_EQ(rejected.error().code, "too-large");
    EXPECT_EQ(rejected.error().size, 10u);
    EXPECT_EQ(rejected.error().limit, 4u);

    const auto read = voyabon::platform::readFileBounded(target, 64);
    ASSERT_TRUE(read.has_value());
    EXPECT_EQ(textOf(*read), "keep");
    std::size_t entries = 0;
    for (const auto& unused : fs::directory_iterator(temp.path())) {
        (void)unused;
        ++entries;
    }
    EXPECT_EQ(entries, 1u);  // no temporary file left behind
}

TEST(Platform, ContainedReadRejectsEscapesAndMissingComponents) {
    TempDirectory temp;
    const fs::path nested = temp.path() / "cards" / "spark.json";
    ASSERT_TRUE(voyabon::platform::writeFileAtomic(nested, bytesOf("{\"id\":\"spark\"}\n"))
                    .has_value());

    auto bytes = voyabon::platform::readFileContained(temp.path(), "cards/spark.json", 1024);
    ASSERT_TRUE(bytes.has_value());
    EXPECT_EQ(textOf(*bytes), "{\"id\":\"spark\"}\n");

    auto size = voyabon::platform::fileSizeContained(temp.path(), "cards/spark.json");
    ASSERT_TRUE(size.has_value());
    EXPECT_EQ(*size, std::string("{\"id\":\"spark\"}\n").size());

    const auto parentEscape =
        voyabon::platform::readFileContained(temp.path(), "../outside.json", 1024);
    ASSERT_FALSE(parentEscape.has_value());
    EXPECT_EQ(parentEscape.error().code, "path-outside-root");

    const auto absolute =
        voyabon::platform::readFileContained(temp.path(), nested, 1024);
    ASSERT_FALSE(absolute.has_value());
    EXPECT_EQ(absolute.error().code, "path-outside-root");

    const auto missing =
        voyabon::platform::readFileContained(temp.path(), "cards/missing.json", 1024);
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, "not-found");

    auto created = voyabon::platform::resolveContainedPathNoFollow(
        temp.path(), "templates/new.json", true);
    ASSERT_TRUE(created.has_value());
    EXPECT_FALSE(fs::exists(*created));
}

#if !defined(_WIN32)
TEST(Platform, ContainedReadRejectsIntermediateSymlinks) {
    TempDirectory temp;
    const fs::path outside = temp.path().parent_path() /
                             (temp.path().filename().string() + "-outside");
    std::error_code error;
    fs::create_directories(outside, error);
    ASSERT_FALSE(error) << error.message();
    ASSERT_TRUE(
        voyabon::platform::writeFileAtomic(outside / "escaped.json", bytesOf("secret"))
            .has_value());
    fs::create_directory_symlink(outside, temp.path() / "cards", error);
    ASSERT_FALSE(error) << error.message();

    const auto escaped =
        voyabon::platform::readFileContained(temp.path(), "cards/escaped.json", 1024);
    ASSERT_FALSE(escaped.has_value());
    EXPECT_EQ(escaped.error().code, "symlink");

    auto escapedResolved = voyabon::platform::resolveContainedPathNoFollow(
        temp.path(), "cards/escaped.json", false);
    ASSERT_FALSE(escapedResolved.has_value());
    EXPECT_EQ(escapedResolved.error().code, "symlink");

    const auto fileTarget = temp.path() / "target.json";
    ASSERT_TRUE(voyabon::platform::writeFileAtomic(fileTarget, bytesOf("inside")).has_value());
    fs::create_symlink(fileTarget, temp.path() / "linked.json", error);
    ASSERT_FALSE(error) << error.message();
    const auto linked =
        voyabon::platform::readFileContained(temp.path(), "linked.json", 1024);
    ASSERT_FALSE(linked.has_value());
    EXPECT_EQ(linked.error().code, "symlink");
    fs::remove_all(outside, error);
}
#endif

TEST(Platform, ConcurrentAtomicWritersNeverExposePartialContent) {
    TempDirectory temp;
    const fs::path target = temp.path() / "concurrent.json";
    const std::string first(4096, 'A');
    const std::string second(4096, 'B');
    ASSERT_TRUE(voyabon::platform::writeFileAtomic(target, bytesOf(first)).has_value());

    std::atomic<bool> done{false};
    std::atomic<bool> failed{false};
    std::mutex failureMutex;
    std::string failureDetail;
    auto recordFailure = [&](std::string detail) {
        std::lock_guard<std::mutex> lock(failureMutex);
        if (failureDetail.empty()) failureDetail = std::move(detail);
        failed.store(true);
    };
    auto writer = [&](const std::string& payload) {
        for (int iteration = 0; iteration < 80; ++iteration) {
            auto written = voyabon::platform::writeFileAtomic(target, bytesOf(payload));
            if (!written.has_value()) {
                recordFailure("write failed: " + written.error().code + ": " +
                              written.error().message);
                return;
            }
        }
    };
    std::thread firstWriter(writer, first);
    std::thread secondWriter(writer, second);
    std::thread reader([&] {
        while (!done.load()) {
            auto bytes = voyabon::platform::readFileBounded(target, 8192);
            if (!bytes.has_value()) {
                recordFailure("read failed: " + bytes.error().code + ": " +
                              bytes.error().message);
                return;
            }
            if (bytes->size() != first.size() && bytes->size() != second.size()) {
                recordFailure("read returned unexpected size " + std::to_string(bytes->size()));
                return;
            }
            const std::string text = textOf(*bytes);
            if (text != first && text != second) {
                recordFailure("read returned partial or mixed content");
                return;
            }
            std::this_thread::yield();
        }
    });
    firstWriter.join();
    secondWriter.join();
    done.store(true);
    reader.join();
    EXPECT_FALSE(failed.load()) << failureDetail;

    auto finalBytes = voyabon::platform::readFileBounded(target, 8192);
    ASSERT_TRUE(finalBytes.has_value());
    EXPECT_TRUE(textOf(*finalBytes) == first || textOf(*finalBytes) == second);
    std::size_t entries = 0;
    for (const auto& unused : fs::directory_iterator(temp.path())) {
        (void)unused;
        ++entries;
    }
    EXPECT_EQ(entries, 1u);
}

TEST(Platform, FileAppenderAppendsAcrossReopen) {
    TempDirectory temp;
    const fs::path log = temp.path() / "logs" / "audit.jsonl";

    {
        auto appender = voyabon::platform::FileAppender::open(log);
        ASSERT_TRUE(appender.has_value()) << appender.error().message;
        EXPECT_EQ(appender->size(), 0u);
        auto last = appender->lastByte();
        ASSERT_TRUE(last.has_value()) << last.error().message;
        EXPECT_FALSE(last->has_value());
        const auto first = bytesOf("first\n");
        ASSERT_TRUE(appender->append(first).has_value());
        ASSERT_TRUE(appender->flush().has_value());
    }

    {
        auto appender = voyabon::platform::FileAppender::open(log, false);
        ASSERT_TRUE(appender.has_value()) << appender.error().message;
        EXPECT_EQ(appender->size(), 6u);
        auto last = appender->lastByte();
        ASSERT_TRUE(last.has_value()) << last.error().message;
        ASSERT_TRUE(last->has_value());
        EXPECT_EQ(**last, '\n');
        const auto second = bytesOf("second\n");
        ASSERT_TRUE(appender->append(second).has_value());
        ASSERT_TRUE(appender->flush().has_value());
    }

    auto read = voyabon::platform::readFileBounded(log, 1024);
    ASSERT_TRUE(read.has_value()) << read.error().message;
    EXPECT_EQ(textOf(*read), "first\nsecond\n");

#if defined(_WIN32)
    std::string reason;
    EXPECT_TRUE(voyabon::test::isOwnerOnlyAcl(log, false, reason)) << reason;
#else
    std::error_code error;
    const fs::perms permissions = fs::status(log, error).permissions();
    ASSERT_FALSE(error) << error.message();
    EXPECT_EQ(permissions & fs::perms::all, fs::perms::owner_read | fs::perms::owner_write);
#endif
}

TEST(Platform, PathIsWithinComparesComponents) {
    TempDirectory temp;
    EXPECT_TRUE(voyabon::platform::pathIsWithin(temp.path(), temp.path()));
    EXPECT_TRUE(voyabon::platform::pathIsWithin(temp.path(), temp.path() / "a" / "b"));
    EXPECT_FALSE(
        voyabon::platform::pathIsWithin(temp.path(), temp.path().parent_path() / "other"));

#if defined(_WIN32)
    std::wstring upper = temp.path().native();
    for (wchar_t& character : upper) {
        character = static_cast<wchar_t>(std::towupper(character));
    }
    EXPECT_TRUE(
        voyabon::platform::pathIsWithin(temp.path(), fs::path(upper) / L"case-child"));
#endif
}

TEST(Platform, EnsurePrivateDirectoryValidatesExistingPaths) {
    TempDirectory temp;
    const fs::path nested = temp.path() / "a" / "b" / "c";
    ASSERT_TRUE(voyabon::platform::ensurePrivateDirectory(nested).has_value());
    EXPECT_TRUE(fs::is_directory(nested));

#if defined(_WIN32)
    std::string reason;
    EXPECT_TRUE(voyabon::test::isOwnerOnlyAcl(nested, true, reason)) << reason;
    EXPECT_TRUE(voyabon::test::isOwnerOnlyAcl(nested.parent_path(), true, reason)) << reason;
    EXPECT_TRUE(voyabon::test::isOwnerOnlyAcl(nested.parent_path().parent_path(), true, reason))
        << reason;
#endif

    const fs::path file = temp.path() / "file";
    ASSERT_TRUE(voyabon::platform::writeFileAtomic(file, bytesOf("x")).has_value());
    const auto invalid = voyabon::platform::ensurePrivateDirectory(file);
    ASSERT_FALSE(invalid.has_value());
    EXPECT_EQ(invalid.error().code, "invalid-argument");
}

TEST(Platform, ExclusiveLockRejectsNonBlockingContender) {
    TempDirectory temp;
    const fs::path lockPath = temp.path() / "store.lock";

    {
        auto held = voyabon::platform::acquireFileLock(lockPath, LockMode::Exclusive);
        ASSERT_TRUE(held.has_value());
        EXPECT_TRUE(held->valid());

#if defined(_WIN32)
        std::string reason;
        EXPECT_TRUE(voyabon::test::isOwnerOnlyAcl(lockPath, false, reason)) << reason;
#endif

        auto contender = voyabon::platform::acquireFileLock(lockPath, LockMode::Shared, false);
        ASSERT_FALSE(contender.has_value());
        EXPECT_EQ(contender.error().code, "lock-busy");
    }

    auto reacquired = voyabon::platform::acquireFileLock(lockPath, LockMode::Shared, false);
    ASSERT_TRUE(reacquired.has_value());
}

TEST(Platform, RandomBytesAreFilledAndDistinct) {
    const auto first = voyabon::platform::randomBytes(32);
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->size(), 32u);
    EXPECT_NE(std::vector<std::uint8_t>(32, 0), *first);

    const auto second = voyabon::platform::randomBytes(32);
    ASSERT_TRUE(second.has_value());
    EXPECT_NE(*first, *second);

    const auto empty = voyabon::platform::randomBytes(0);
    ASSERT_TRUE(empty.has_value());
    EXPECT_TRUE(empty->empty());
}

TEST(Platform, ProcessHelpersAndUtf8Paths) {
    EXPECT_GT(voyabon::platform::processId(), 0u);

    const std::string utf8 = "caf\xc3\xa9-\xce\xbb.txt";
    const fs::path path = voyabon::platform::pathFromUtf8(utf8);
    // Always compare through the platform conversion: path::string() uses the
    // ANSI code page on Windows and throws for characters it cannot represent.
    EXPECT_EQ(voyabon::platform::pathToUtf8(path.filename()), utf8);
    EXPECT_EQ(voyabon::platform::pathToUtf8(path), utf8);

    const auto hardening = voyabon::platform::hardenProcess();
    (void)hardening;

    std::uint8_t page[64] = {};
    (void)voyabon::platform::lockMemory(page, sizeof(page));
    voyabon::platform::unlockMemory(page, sizeof(page));
}

TEST(Platform, GenericUtf8PathDropsUriDrivePrefixOnWindows) {
    const std::string generic = "/C:/voyabon/caf\xc3\xa9.dsl";
    const fs::path path = voyabon::platform::pathFromGenericUtf8(generic);
#if defined(_WIN32)
    EXPECT_EQ(voyabon::platform::pathToUtf8(path), generic.substr(1));
#else
    EXPECT_EQ(voyabon::platform::pathToUtf8(path), generic);
#endif

    EXPECT_EQ(voyabon::platform::pathToUtf8(
                  voyabon::platform::pathFromGenericUtf8("cards/spark.dsl")),
              "cards/spark.dsl");
}

#if !defined(_WIN32)
TEST(Platform, CommandLineArgumentsCopyUtf8Argv) {
    char program[] = "voyabon";
    char utf8[] = "caf\xc3\xa9";
    char* argv[] = {program, utf8, nullptr};

    const auto arguments = voyabon::platform::commandLineArguments(2, argv);
    ASSERT_EQ(arguments.size(), 2u);
    EXPECT_EQ(arguments[0], "voyabon");
    EXPECT_EQ(arguments[1], "caf\xc3\xa9");

    EXPECT_TRUE(voyabon::platform::commandLineArguments(0, nullptr).empty());
}
#endif

TEST(Platform, SpawnDetachedStartsAChild) {
#if defined(_WIN32)
    const char* command = "cmd /c exit 0";
#else
    const char* command = "exit 0";
#endif
    const auto spawned = voyabon::platform::spawnDetached(command);
    ASSERT_TRUE(spawned.has_value()) << spawned.error().message;

    const auto empty = voyabon::platform::spawnDetached("");
    EXPECT_FALSE(empty.has_value());
    EXPECT_EQ(empty.error().code, "invalid-argument");
}

TEST(Platform, UserDirectoriesResolveUnderTheEnvironment) {
    const auto config = voyabon::platform::userConfigDirectory("voyabon-test");
    ASSERT_TRUE(config.has_value()) << config.error().message;
    EXPECT_TRUE(config->is_absolute());
    EXPECT_EQ(config->filename().string(), "voyabon-test");

    const auto runtime = voyabon::platform::userRuntimeDirectory("voyabon-test");
    ASSERT_TRUE(runtime.has_value()) << runtime.error().message;
    EXPECT_TRUE(runtime->is_absolute());
    // POSIX uses $XDG_RUNTIME_DIR/<app> when available and otherwise a
    // per-user temp directory named <app>-<uid>; Windows uses LOCALAPPDATA.
    const std::string runtimeName = runtime->filename().string();
    EXPECT_TRUE(runtimeName == "voyabon-test" ||
                runtimeName.rfind("voyabon-test-", 0) == 0);

    EXPECT_FALSE(voyabon::platform::userConfigDirectory("").has_value());
    EXPECT_FALSE(voyabon::platform::userRuntimeDirectory("bad/name").has_value());
}

TEST(Platform, LocalSocketListenConnectAcceptAndExchange) {
    TempDirectory temp;
    const fs::path socketPath = temp.path() / "svc.sock";

    auto listener = voyabon::platform::LocalSocket::listen(socketPath);
    if (!listener.has_value()) {
        if (listener.error().code == "path-too-long") {
            GTEST_SKIP() << listener.error().message;
        }
        if (listener.error().code == "socket-error") {
            GTEST_SKIP() << "local sockets unavailable: " << listener.error().message;
        }
        FAIL() << listener.error().message;
    }
    ASSERT_TRUE(listener->valid());

    auto client = voyabon::platform::LocalSocket::connect(socketPath);
    ASSERT_TRUE(client.has_value()) << client.error().message;
    auto server = listener->accept();
    ASSERT_TRUE(server.has_value()) << server.error().message;

    const auto payload = bytesOf("hello-socket");
    ASSERT_TRUE(client->sendAll(payload).has_value());

    std::array<std::uint8_t, 32> buffer{};
    const auto received = server->receive(buffer);
    ASSERT_TRUE(received.has_value()) << received.error().message;
    ASSERT_EQ(*received, payload.size());
    EXPECT_EQ(textOf(std::vector<std::uint8_t>(buffer.begin(), buffer.begin() + *received)),
              "hello-socket");

    server->close();
    EXPECT_FALSE(server->valid());
    EXPECT_FALSE(server->receive(buffer).has_value());

    client->close();
    listener->close();
    std::error_code error;
    fs::remove(socketPath, error);
}

TEST(Platform, LocalSocketPathInspectionAndRemoval) {
    TempDirectory temp;
    const fs::path socketPath = temp.path() / "stale.sock";

    auto missing = voyabon::platform::inspectLocalSocketPath(socketPath);
    ASSERT_TRUE(missing.has_value()) << missing.error().message;
    EXPECT_EQ(*missing, voyabon::platform::LocalSocketPathState::Missing);

    auto listener = voyabon::platform::LocalSocket::listen(socketPath);
    if (!listener.has_value()) {
        GTEST_SKIP() << listener.error().message;
    }
    auto endpoint = voyabon::platform::inspectLocalSocketPath(socketPath);
    ASSERT_TRUE(endpoint.has_value()) << endpoint.error().message;
    EXPECT_EQ(*endpoint, voyabon::platform::LocalSocketPathState::Endpoint);

    listener->close();
    auto removed = voyabon::platform::removeLocalSocketFile(socketPath);
    ASSERT_TRUE(removed.has_value()) << removed.error().message;
    missing = voyabon::platform::inspectLocalSocketPath(socketPath);
    ASSERT_TRUE(missing.has_value());
    EXPECT_EQ(*missing, voyabon::platform::LocalSocketPathState::Missing);

    const fs::path regular = temp.path() / "regular.txt";
    ASSERT_TRUE(voyabon::platform::writeFileAtomic(regular, bytesOf("x")).has_value());
    auto other = voyabon::platform::inspectLocalSocketPath(regular);
    ASSERT_TRUE(other.has_value()) << other.error().message;
    EXPECT_EQ(*other, voyabon::platform::LocalSocketPathState::Other);
}

TEST(Platform, LocalSocketSupportsNonAsciiPaths) {
    TempDirectory temp;
    const fs::path socketPath =
        temp.path() / voyabon::platform::pathFromUtf8("caf\xc3\xa9.sock");

    auto listener = voyabon::platform::LocalSocket::listen(socketPath);
    if (!listener.has_value()) {
        GTEST_SKIP() << listener.error().message;
    }
    auto client = voyabon::platform::LocalSocket::connect(socketPath, 2000);
    ASSERT_TRUE(client.has_value()) << client.error().message;
    auto server = listener->accept();
    ASSERT_TRUE(server.has_value()) << server.error().message;

    const auto payload = bytesOf("non-ascii");
    ASSERT_TRUE(client->sendAll(payload).has_value());
    auto ready = server->waitReadable(2000);
    ASSERT_TRUE(ready.has_value()) << ready.error().message;
    EXPECT_TRUE(*ready);
    std::array<std::uint8_t, 32> buffer{};
    auto received = server->receive(buffer);
    ASSERT_TRUE(received.has_value()) << received.error().message;
    EXPECT_EQ(*received, payload.size());

    server->close();
    client->close();
    listener->close();
    std::error_code error;
    fs::remove(socketPath, error);
}

TEST(Platform, TcpLoopbackListenerRoundTrip) {
    auto listener = voyabon::platform::TcpListener::listen("127.0.0.1", 0);
    ASSERT_TRUE(listener.has_value()) << listener.error().message;
    EXPECT_GT(listener->port(), 0);

    auto client = voyabon::platform::LocalSocket::connectTcp("127.0.0.1", listener->port(), 2000);
    ASSERT_TRUE(client.has_value()) << client.error().message;
    auto server = listener->accept();
    ASSERT_TRUE(server.has_value()) << server.error().message;

    ASSERT_TRUE(server->setSendTimeout(1000).has_value());
    auto notReady = server->waitReadable(5);
    ASSERT_TRUE(notReady.has_value()) << notReady.error().message;
    EXPECT_FALSE(*notReady);

    const auto payload = bytesOf("tcp-loopback");
    ASSERT_TRUE(client->sendAll(payload).has_value());
    auto ready = server->waitReadable(2000);
    ASSERT_TRUE(ready.has_value()) << ready.error().message;
    ASSERT_TRUE(*ready);

    std::array<std::uint8_t, 32> buffer{};
    auto received = server->receive(buffer);
    ASSERT_TRUE(received.has_value()) << received.error().message;
    EXPECT_EQ(*received, payload.size());
    EXPECT_EQ(textOf(std::vector<std::uint8_t>(buffer.begin(), buffer.begin() + *received)),
              "tcp-loopback");

    server->shutdown();
    server->close();
    client->close();
    listener->close();

    auto rejected = voyabon::platform::TcpListener::listen("0.0.0.0", 0);
    EXPECT_FALSE(rejected.has_value());
    EXPECT_EQ(rejected.error().code, "invalid-argument");
}

TEST(Platform, TargetPlatformIdentityMatchesBuild) {
#if defined(__ANDROID__)
    EXPECT_EQ(voyabon::platform::targetPlatform(), "android");
    EXPECT_TRUE(voyabon::platform::isMobilePlatform());
#elif defined(_WIN32)
    EXPECT_EQ(voyabon::platform::targetPlatform(), "windows");
    EXPECT_FALSE(voyabon::platform::isMobilePlatform());
#elif defined(__APPLE__)
#if defined(TARGET_OS_IOS) && TARGET_OS_IOS
    EXPECT_EQ(voyabon::platform::targetPlatform(), "ios");
    EXPECT_TRUE(voyabon::platform::isMobilePlatform());
#else
    EXPECT_EQ(voyabon::platform::targetPlatform(), "macos");
    EXPECT_FALSE(voyabon::platform::isMobilePlatform());
#endif
#else
    EXPECT_EQ(voyabon::platform::targetPlatform(), "linux");
    EXPECT_FALSE(voyabon::platform::isMobilePlatform());
#endif
}

// voyabon-platform - POSIX implementation (Phase 9, P9.0).
#include "voyabon/platform.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <limits>
#include <system_error>
#include <utility>

#include <fcntl.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#if defined(__linux__)
#include <sys/prctl.h>
#include <sys/random.h>
#endif

namespace voyabon::platform {
namespace {

constexpr std::size_t kMaxIoChunk = 1u << 30;

PlatformError makeError(std::string code, std::string message, int nativeError = 0) {
    return PlatformError{std::move(code), std::move(message), nativeError, 0, 0};
}

PlatformError errnoError(std::string code, std::string message, int error) {
    return makeError(
        std::move(code),
        std::move(message) + ": " +
            std::error_code(error, std::generic_category()).message(),
        error);
}

}  // namespace

FileLock::~FileLock() {
    if (native_ >= 0) {
        (void)::close(static_cast<int>(native_));
        native_ = -1;
    }
}

FileLock::FileLock(FileLock&& other) noexcept : native_(other.native_) { other.native_ = -1; }

FileLock& FileLock::operator=(FileLock&& other) noexcept {
    if (this != &other) {
        if (native_ >= 0) (void)::close(static_cast<int>(native_));
        native_ = other.native_;
        other.native_ = -1;
    }
    return *this;
}

std::expected<FileLock, PlatformError> acquireFileLock(const std::filesystem::path& path,
                                                       LockMode mode, bool blocking) {
    if (path.empty()) return std::unexpected(makeError("invalid-argument", "lock path is empty"));
    int flags = O_RDWR | O_CREAT;
#ifdef O_CLOEXEC
    flags |= O_CLOEXEC;
#endif
    const int fd = ::open(path.c_str(), flags, S_IRUSR | S_IWUSR);
    if (fd < 0) {
        const int error = errno;
        return std::unexpected(errnoError(error == ENOENT ? "not-found" : "lock-error",
                                          "cannot open lock file " + path.string(), error));
    }
    (void)::fchmod(fd, S_IRUSR | S_IWUSR);
    int operation = mode == LockMode::Exclusive ? LOCK_EX : LOCK_SH;
    if (!blocking) operation |= LOCK_NB;
    while (::flock(fd, operation) != 0) {
        if (errno == EINTR) continue;
        const int error = errno;
        (void)::close(fd);
        const bool busy = error == EWOULDBLOCK || error == EAGAIN;
        return std::unexpected(
            errnoError(busy ? "lock-busy" : "lock-error", "cannot lock " + path.string(), error));
    }
    return FileLock(static_cast<std::intptr_t>(fd));
}

std::expected<std::vector<std::uint8_t>, PlatformError> readFileBounded(
    const std::filesystem::path& path, std::uint64_t maxBytes) {
    if (path.empty()) {
        return std::unexpected(makeError("invalid-argument", "file path must not be empty"));
    }
    int flags = O_RDONLY;
#ifdef O_CLOEXEC
    flags |= O_CLOEXEC;
#endif
#ifdef O_NOFOLLOW
    flags |= O_NOFOLLOW;
#endif
    const int fd = ::open(path.c_str(), flags);
    if (fd < 0) {
        const int error = errno;
        return std::unexpected(errnoError(error == ENOENT ? "not-found" : "read-error",
                                          "cannot open file", error));
    }

    struct stat info {};
    if (::fstat(fd, &info) != 0) {
        const int error = errno;
        (void)::close(fd);
        return std::unexpected(errnoError("read-error", "cannot inspect file", error));
    }
    if (!S_ISREG(info.st_mode)) {
        (void)::close(fd);
        return std::unexpected(makeError("read-error", "path is not a regular file"));
    }
    if (info.st_size < 0) {
        (void)::close(fd);
        return std::unexpected(makeError("read-error", "file size is invalid"));
    }
    const auto size = static_cast<std::uint64_t>(info.st_size);
    if (size > maxBytes) {
        (void)::close(fd);
        PlatformError error = makeError("too-large", "file exceeds the maximum size");
        error.size = size;
        error.limit = maxBytes;
        return std::unexpected(std::move(error));
    }
    if (size > std::numeric_limits<std::size_t>::max()) {
        (void)::close(fd);
        return std::unexpected(makeError("too-large", "file does not fit in memory"));
    }

    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size), 0);
    std::size_t offset = 0;
    int readError = 0;
    while (offset < bytes.size()) {
        const std::size_t remaining = bytes.size() - offset;
        const std::size_t chunk = std::min<std::size_t>(remaining, kMaxIoChunk);
        const ssize_t received = ::read(fd, bytes.data() + offset, chunk);
        if (received < 0) {
            if (errno == EINTR) continue;
            readError = errno;
            break;
        }
        if (received == 0) break;
        offset += static_cast<std::size_t>(received);
    }
    (void)::close(fd);
    if (readError != 0) {
        return std::unexpected(errnoError("read-error", "cannot read file", readError));
    }
    if (offset != bytes.size()) {
        return std::unexpected(makeError("read-error", "file changed while it was being read"));
    }
    return bytes;
}

std::expected<void, PlatformError> writeFileAtomic(const std::filesystem::path& path,
                                                   std::span<const std::uint8_t> bytes,
                                                   bool createParents) {
    if (path.empty()) {
        return std::unexpected(makeError("invalid-argument", "file path must not be empty"));
    }
    std::filesystem::path parent = path.parent_path();
    if (parent.empty()) {
        parent = ".";
    } else if (createParents) {
        auto ensured = ensurePrivateDirectory(parent);
        if (!ensured.has_value()) return ensured;
    }
    std::error_code directoryError;
    if (!std::filesystem::is_directory(parent, directoryError) || directoryError) {
        return std::unexpected(makeError("directory-missing", "parent path is not a directory"));
    }

    const std::string filename = path.filename().string();
    if (filename.empty() || filename == "." || filename == "..") {
        return std::unexpected(makeError("invalid-argument", "file path has no usable filename"));
    }
    std::string pattern = (parent / ("." + filename + ".tmp.XXXXXX")).string();
    std::vector<char> patternBuffer(pattern.begin(), pattern.end());
    patternBuffer.push_back('\0');
    const int handle = ::mkstemp(patternBuffer.data());
    if (handle < 0) {
        const int error = errno;
        return std::unexpected(errnoError("write-error", "cannot create temporary file", error));
    }
    const std::filesystem::path temporary(patternBuffer.data());

    int savedError = 0;
    bool ok = ::fchmod(handle, S_IRUSR | S_IWUSR) == 0;
    if (!ok) savedError = errno;
    std::size_t offset = 0;
    while (ok && offset < bytes.size()) {
        const std::size_t remaining = bytes.size() - offset;
        const std::size_t chunk = std::min<std::size_t>(remaining, kMaxIoChunk);
        const ssize_t written = ::write(handle, bytes.data() + offset, chunk);
        if (written < 0) {
            if (errno == EINTR) continue;
            savedError = errno;
            ok = false;
            break;
        }
        if (written == 0) {
            savedError = EIO;
            ok = false;
            break;
        }
        offset += static_cast<std::size_t>(written);
    }
    if (ok && ::fsync(handle) != 0) {
        savedError = errno;
        ok = false;
    }
    if (::close(handle) != 0 && ok) {
        savedError = errno;
        ok = false;
    }
    if (!ok) {
        (void)::unlink(temporary.c_str());
        return std::unexpected(errnoError("write-error", "cannot write file", savedError));
    }
    if (::rename(temporary.c_str(), path.c_str()) != 0) {
        const int error = errno;
        (void)::unlink(temporary.c_str());
        return std::unexpected(errnoError("write-error", "cannot replace file", error));
    }

    // Directory fsync is best-effort: some WSL/9p and network filesystems reject it
    // even when the rename itself is durable enough for local use.
#ifdef O_DIRECTORY
    const int directoryFd = ::open(parent.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directoryFd >= 0) {
        (void)::fsync(directoryFd);
        (void)::close(directoryFd);
    }
#endif
    return {};
}

std::expected<void, PlatformError> ensurePrivateDirectory(
    const std::filesystem::path& directory) {
    if (directory.empty()) {
        return std::unexpected(makeError("invalid-argument", "directory path must not be empty"));
    }
    std::error_code error;
    if (std::filesystem::exists(directory, error)) {
        if (error) {
            return std::unexpected(makeError("write-error", "cannot inspect directory"));
        }
        if (!std::filesystem::is_directory(directory, error) || error) {
            return std::unexpected(
                makeError("invalid-argument", "path exists but is not a directory"));
        }
        // Existing directories are deliberately left untouched: chmod-ing an
        // arbitrary caller-supplied parent (for example /tmp) would be unsafe.
        return {};
    }
    if (error) {
        return std::unexpected(makeError("write-error", "cannot inspect directory"));
    }

    std::vector<std::filesystem::path> missing;
    std::filesystem::path current = directory;
    while (!current.empty() && !std::filesystem::exists(current, error)) {
        if (error) {
            return std::unexpected(makeError("write-error", "cannot inspect directory"));
        }
        missing.push_back(current);
        const std::filesystem::path parent = current.parent_path();
        if (parent == current) break;
        current = parent;
    }
    for (auto it = missing.rbegin(); it != missing.rend(); ++it) {
        if (::mkdir(it->c_str(), S_IRWXU) != 0) {
            const int nativeError = errno;
            if (nativeError == EEXIST) continue;
            return std::unexpected(
                errnoError("write-error", "cannot create directory", nativeError));
        }
        if (::chmod(it->c_str(), S_IRWXU) != 0) {
            const int nativeError = errno;
            return std::unexpected(
                errnoError("write-error", "cannot restrict directory permissions", nativeError));
        }
    }
    return {};
}

std::expected<std::vector<std::uint8_t>, PlatformError> randomBytes(std::size_t bytes) {
    std::vector<std::uint8_t> buffer(bytes, 0);
    std::size_t filled = 0;
#if defined(__linux__)
    while (filled < bytes) {
        const ssize_t received =
            ::getrandom(buffer.data() + filled, bytes - filled, 0);
        if (received < 0) {
            if (errno == EINTR) continue;
            break;
        }
        filled += static_cast<std::size_t>(received);
    }
#endif
    if (filled < bytes) {
        int flags = O_RDONLY;
#ifdef O_CLOEXEC
        flags |= O_CLOEXEC;
#endif
        const int fd = ::open("/dev/urandom", flags);
        if (fd >= 0) {
            while (filled < bytes) {
                const std::size_t remaining = bytes - filled;
                const std::size_t chunk = std::min<std::size_t>(remaining, kMaxIoChunk);
                const ssize_t received = ::read(fd, buffer.data() + filled, chunk);
                if (received < 0) {
                    if (errno == EINTR) continue;
                    break;
                }
                if (received == 0) break;
                filled += static_cast<std::size_t>(received);
            }
            (void)::close(fd);
        }
    }
    if (filled < bytes) {
        return std::unexpected(
            makeError("random-error", "cannot obtain operating-system randomness"));
    }
    return buffer;
}

std::uint64_t processId() { return static_cast<std::uint64_t>(::getpid()); }

ProcessHardening hardenProcess() {
    ProcessHardening result;
    rlimit limit{};
    if (::getrlimit(RLIMIT_CORE, &limit) == 0) {
        limit.rlim_cur = 0;
        limit.rlim_max = 0;
        result.coreDumpsDisabled = ::setrlimit(RLIMIT_CORE, &limit) == 0;
    }
#if defined(__linux__)
    result.notDumpable = ::prctl(PR_SET_DUMPABLE, 0, 0, 0, 0) == 0;
#endif
    return result;
}

bool lockMemory(void* address, std::size_t bytes) noexcept {
    if (address == nullptr || bytes == 0) return false;
    return ::mlock(address, bytes) == 0;
}

void unlockMemory(void* address, std::size_t bytes) noexcept {
    if (address == nullptr || bytes == 0) return;
    (void)::munlock(address, bytes);
}

void configureStandardStreams() {
    // POSIX standard streams are byte-oriented already.
}

std::filesystem::path pathFromUtf8(std::string_view text) {
    return std::filesystem::path(std::string(text));
}

std::string pathToUtf8(const std::filesystem::path& path) { return path.string(); }

}  // namespace voyabon::platform

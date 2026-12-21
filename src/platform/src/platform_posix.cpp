// voyabon-platform - POSIX implementation (Phase 9, P9.0).
#include "voyabon/platform.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <system_error>
#include <utility>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#if defined(__linux__)
#include <sys/prctl.h>
#endif
#if defined(__linux__) && !defined(__ANDROID__)
#include <sys/random.h>
#endif
#if defined(__APPLE__)
#include <TargetConditionals.h>
#include <mach-o/dyld.h>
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

bool splitContainedRelative(const std::filesystem::path& relative,
                            std::vector<std::filesystem::path>& parts) {
    if (relative.empty() || relative.is_absolute() || relative.has_root_name() ||
        relative.has_root_directory()) {
        return false;
    }
    for (const auto& component : relative) {
        const std::string text = component.string();
        if (text.empty() || text == "." || text == "..") return false;
        parts.push_back(component);
    }
    return !parts.empty();
}

std::expected<std::filesystem::path, PlatformError>
canonicalRoot(const std::filesystem::path& root) {
    if (root.empty()) {
        return std::unexpected(makeError("invalid-argument", "root path must not be empty"));
    }
    std::error_code error;
    const std::filesystem::path absolute = std::filesystem::absolute(root, error);
    if (error) {
        return std::unexpected(makeError("read-error", "cannot resolve root path"));
    }
    const std::filesystem::path resolved = std::filesystem::weakly_canonical(absolute, error);
    if (error) {
        return std::unexpected(makeError("read-error", "cannot resolve root path"));
    }
    return resolved;
}

void setCloseOnExec(int handle) {
#ifdef FD_CLOEXEC
    const int flags = ::fcntl(handle, F_GETFD);
    if (flags >= 0) (void)::fcntl(handle, F_SETFD, flags | FD_CLOEXEC);
#else
    (void)handle;
#endif
}

void setNoSigPipe(int handle) {
#ifdef SO_NOSIGPIPE
    const int enabled = 1;
    (void)::setsockopt(handle, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled));
#else
    (void)handle;
#endif
}

void setUnixAddressLength(sockaddr_un& address) {
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__NetBSD__) || \
    defined(__OpenBSD__) || defined(__DragonFly__)
    // BSD/macOS sockets carry the address length in `sun_len`; Linux has no
    // such field. Passing sizeof(sockaddr_un) to bind()/connect() is not
    // enough on Darwin, which validates the embedded length.
    address.sun_len = static_cast<unsigned char>(sizeof(address));
#else
    (void)address;
#endif
}

std::expected<void, PlatformError> connectWithTimeout(int handle, const sockaddr* address,
                                                      socklen_t length, int timeoutMs,
                                                      std::string description) {
    if (timeoutMs < 0) {
        return std::unexpected(makeError("invalid-argument", "timeout must not be negative"));
    }
    const int originalFlags = ::fcntl(handle, F_GETFL, 0);
    const bool timed = timeoutMs > 0 && originalFlags >= 0;
    if (timed) (void)::fcntl(handle, F_SETFL, originalFlags | O_NONBLOCK);

    int result = ::connect(handle, address, length);
    if (result != 0 && errno == EINPROGRESS && timed) {
        pollfd descriptor{handle, POLLOUT, 0};
        int ready = 0;
        do {
            ready = ::poll(&descriptor, 1, timeoutMs);
        } while (ready < 0 && errno == EINTR);
        if (ready == 0) {
            (void)::fcntl(handle, F_SETFL, originalFlags);
            return std::unexpected(
                makeError("connect-timeout", std::move(description) + " timed out"));
        }
        if (ready < 0) {
            const int error = errno;
            (void)::fcntl(handle, F_SETFL, originalFlags);
            return std::unexpected(
                errnoError("connect-error", std::move(description), error));
        }
        int socketError = 0;
        socklen_t errorLength = sizeof(socketError);
        if (::getsockopt(handle, SOL_SOCKET, SO_ERROR, &socketError, &errorLength) != 0) {
            socketError = errno;
        }
        if (socketError != 0) {
            (void)::fcntl(handle, F_SETFL, originalFlags);
            return std::unexpected(
                errnoError("connect-error", std::move(description), socketError));
        }
        result = 0;
    }
    const int connectError = result == 0 ? 0 : errno;
    if (timed) (void)::fcntl(handle, F_SETFL, originalFlags);
    if (connectError != 0) {
        return std::unexpected(
            errnoError("connect-error", std::move(description), connectError));
    }
    return {};
}

bool validApplicationName(std::string_view application) {
    return !application.empty() && application.find('/') == std::string_view::npos &&
           application.find('\\') == std::string_view::npos;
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

std::expected<std::filesystem::path, PlatformError> resolveContainedPathNoFollow(
    const std::filesystem::path& root, const std::filesystem::path& relative,
    bool allowMissing) {
    std::vector<std::filesystem::path> parts;
    if (!splitContainedRelative(relative, parts)) {
        return std::unexpected(
            makeError("path-outside-root", "path must be relative with no '.' or '..' components"));
    }
    auto resolvedRoot = canonicalRoot(root);
    if (!resolvedRoot.has_value()) return std::unexpected(resolvedRoot.error());

    std::filesystem::path current = *resolvedRoot;
    for (std::size_t index = 0; index < parts.size(); ++index) {
        current /= parts[index];
        const bool last = index + 1 == parts.size();
        std::error_code error;
        const std::filesystem::file_status status = std::filesystem::symlink_status(current, error);
        if (error || status.type() == std::filesystem::file_type::not_found) {
            if (!error || error == std::errc::no_such_file_or_directory ||
                error == std::errc::not_a_directory) {
                if (allowMissing) return *resolvedRoot / relative;
                return std::unexpected(makeError(
                    "not-found", "file does not exist: " + current.string()));
            }
            return std::unexpected(
                makeError("read-error", "cannot inspect path: " + current.string()));
        }
        if (std::filesystem::is_symlink(status)) {
            return std::unexpected(
                makeError("symlink", "path contains a symlink: " + current.string()));
        }
        if (!last && !std::filesystem::is_directory(status)) {
            return std::unexpected(makeError(
                "read-error", "path component is not a directory: " + current.string()));
        }
    }
    return *resolvedRoot / relative;
}

std::expected<std::vector<std::uint8_t>, PlatformError> readFileContained(
    const std::filesystem::path& root, const std::filesystem::path& relative,
    std::uint64_t maxBytes) {
    auto resolved = resolveContainedPathNoFollow(root, relative, false);
    if (!resolved.has_value()) return std::unexpected(resolved.error());
    return readFileBounded(*resolved, maxBytes);
}

std::expected<std::uint64_t, PlatformError> fileSizeContained(
    const std::filesystem::path& root, const std::filesystem::path& relative) {
    auto resolved = resolveContainedPathNoFollow(root, relative, false);
    if (!resolved.has_value()) return std::unexpected(resolved.error());
    std::error_code error;
    const std::filesystem::file_status status = std::filesystem::symlink_status(*resolved, error);
    if (error || !std::filesystem::is_regular_file(status)) {
        return std::unexpected(makeError(
            "read-error", "path is not a regular file: " + resolved->string()));
    }
    const std::uintmax_t size = std::filesystem::file_size(*resolved, error);
    if (error) {
        return std::unexpected(
            makeError("read-error", "cannot inspect file size: " + resolved->string()));
    }
    return static_cast<std::uint64_t>(size);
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

std::expected<void, PlatformError> writeFileAtomicBounded(
    const std::filesystem::path& path, std::span<const std::uint8_t> bytes,
    std::uint64_t maxBytes, bool createParents) {
    if (bytes.size() > maxBytes) {
        PlatformError error = makeError("too-large", "content exceeds the maximum write size");
        error.size = bytes.size();
        error.limit = maxBytes;
        return std::unexpected(std::move(error));
    }
    return writeFileAtomic(path, bytes, createParents);
}

FileAppender::~FileAppender() { close(); }

FileAppender::FileAppender(FileAppender&& other) noexcept
    : native_(other.native_), size_(other.size_) {
    other.native_ = -1;
    other.size_ = 0;
}

FileAppender& FileAppender::operator=(FileAppender&& other) noexcept {
    if (this != &other) {
        close();
        native_ = other.native_;
        size_ = other.size_;
        other.native_ = -1;
        other.size_ = 0;
    }
    return *this;
}

std::expected<FileAppender, PlatformError> FileAppender::open(const std::filesystem::path& path,
                                                              bool createParents) {
    if (path.empty()) {
        return std::unexpected(makeError("invalid-argument", "file path must not be empty"));
    }
    if (createParents) {
        const std::filesystem::path parent = path.parent_path();
        if (!parent.empty()) {
            auto ensured = ensurePrivateDirectory(parent);
            if (!ensured.has_value()) return std::unexpected(ensured.error());
        }
    }
    const int handle =
        ::open(path.c_str(), O_RDWR | O_CREAT | O_APPEND | O_CLOEXEC, S_IRUSR | S_IWUSR);
    if (handle < 0) {
        return std::unexpected(errnoError("open-error", "cannot open file", errno));
    }
    if (::fchmod(handle, S_IRUSR | S_IWUSR) != 0) {
        const int error = errno;
        (void)::close(handle);
        return std::unexpected(errnoError("open-error", "cannot restrict file permissions", error));
    }
    struct stat info {};
    if (::fstat(handle, &info) != 0) {
        const int error = errno;
        (void)::close(handle);
        return std::unexpected(errnoError("open-error", "cannot inspect file size", error));
    }
    if (info.st_size < 0) {
        (void)::close(handle);
        return std::unexpected(makeError("open-error", "file size is invalid"));
    }
    return FileAppender(static_cast<std::intptr_t>(handle),
                        static_cast<std::uint64_t>(info.st_size));
}

std::expected<void, PlatformError> FileAppender::append(std::span<const std::uint8_t> bytes) {
    if (!valid()) return std::unexpected(makeError("invalid-argument", "file is not open"));
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const std::size_t remaining = bytes.size() - offset;
        const std::size_t chunk = std::min<std::size_t>(remaining, kMaxIoChunk);
        const ssize_t written = ::write(static_cast<int>(native_), bytes.data() + offset, chunk);
        if (written < 0) {
            if (errno == EINTR) continue;
            return std::unexpected(errnoError("write-error", "cannot append to file", errno));
        }
        if (written == 0) return std::unexpected(makeError("write-error", "short append"));
        offset += static_cast<std::size_t>(written);
        size_ += static_cast<std::uint64_t>(written);
    }
    return {};
}

std::expected<void, PlatformError> FileAppender::flush() {
    if (!valid()) return std::unexpected(makeError("invalid-argument", "file is not open"));
    if (::fsync(static_cast<int>(native_)) != 0) {
        return std::unexpected(errnoError("flush-error", "cannot flush file", errno));
    }
    return {};
}

std::expected<std::optional<std::uint8_t>, PlatformError> FileAppender::lastByte() const {
    if (!valid()) return std::unexpected(makeError("invalid-argument", "file is not open"));
    if (size_ == 0) return std::optional<std::uint8_t>{};
    std::uint8_t byte = 0;
    const ssize_t received = ::pread(static_cast<int>(native_), &byte, 1,
                                     static_cast<off_t>(size_ - 1));
    if (received != 1) {
        return std::unexpected(errnoError("read-error", "cannot read the final byte", errno));
    }
    return std::optional<std::uint8_t>{byte};
}

void FileAppender::close() noexcept {
    if (native_ != -1) {
        (void)::close(static_cast<int>(native_));
        native_ = -1;
        size_ = 0;
    }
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
#if defined(__linux__) && !defined(__ANDROID__)
    // Android API 26 bionic does not expose getrandom(); fall back to /dev/urandom below.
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

std::expected<void, PlatformError>
copyFileAtomic(const std::filesystem::path& source, const std::filesystem::path& destination,
               std::uint64_t maxBytes, bool executable) {
    auto bytes = readFileBounded(source, maxBytes);
    if (!bytes.has_value()) return std::unexpected(bytes.error());
    auto wrote = writeFileAtomicBounded(destination, *bytes, maxBytes, true);
    if (!wrote.has_value()) return wrote;
    if (executable && ::chmod(destination.c_str(), S_IRUSR | S_IWUSR | S_IXUSR) != 0) {
        return std::unexpected(
            errnoError("write-error", "cannot mark file executable", errno));
    }
    return {};
}

std::string_view targetPlatform() {
#if defined(__ANDROID__)
    return "android";
#elif defined(__APPLE__)
#if defined(TARGET_OS_IOS) && TARGET_OS_IOS
    return "ios";
#else
    return "macos";
#endif
#elif defined(__linux__)
    return "linux";
#else
    return "unknown";
#endif
}

bool isMobilePlatform() {
    const std::string_view platform = targetPlatform();
    return platform == "android" || platform == "ios";
}

std::string_view targetArchitecture() {
#if defined(__aarch64__) || defined(__arm64__)
    return "arm64";
#elif defined(__x86_64__) || defined(__amd64__)
    return "x86_64";
#else
    return "unknown";
#endif
}

std::expected<std::filesystem::path, PlatformError> currentExecutablePath() {
    std::error_code error;
#if defined(__linux__)
    const std::filesystem::path path = std::filesystem::read_symlink("/proc/self/exe", error);
    if (error || path.empty()) {
        return std::unexpected(
            makeError("path-error", "cannot determine the running executable path"));
    }
    return path;
#elif defined(__APPLE__)
    std::uint32_t size = 1024;
    std::string buffer;
    while (true) {
        buffer.assign(size, '\0');
        if (::_NSGetExecutablePath(buffer.data(), &size) == 0) break;
        if (size == 0) {
            return std::unexpected(
                makeError("path-error", "cannot determine the running executable path"));
        }
    }
    buffer.resize(std::strlen(buffer.c_str()));
    const std::filesystem::path resolved =
        std::filesystem::weakly_canonical(std::filesystem::path(buffer), error);
    if (error) return std::filesystem::path(buffer);
    return resolved;
#else
    return std::unexpected(
        makeError("path-error", "cannot determine the running executable path"));
#endif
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

std::vector<std::string> commandLineArguments(int argc, char** argv) {
    std::vector<std::string> arguments;
    if (argc <= 0 || argv == nullptr) return arguments;
    arguments.reserve(static_cast<std::size_t>(argc));
    for (int i = 0; i < argc; ++i) {
        arguments.emplace_back(argv[i] != nullptr ? argv[i] : "");
    }
    return arguments;
}

std::expected<void, PlatformError> spawnDetached(const std::string& command) {
    if (command.empty()) {
        return std::unexpected(makeError("invalid-argument", "command must not be empty"));
    }
    const pid_t pid = ::fork();
    if (pid < 0) return std::unexpected(errnoError("spawn-error", "cannot fork", errno));
    if (pid == 0) {
        // Double-fork so a terminal editor does not hold the GUI process. The
        // parent only observes the short-lived intermediate child, not the
        // final editor process.
        const pid_t grandchild = ::fork();
        if (grandchild < 0) ::_exit(127);
        if (grandchild > 0) ::_exit(0);
        (void)::setsid();
        ::execl("/bin/sh", "sh", "-c", command.c_str(), static_cast<char*>(nullptr));
        ::_exit(127);
    }
    int status = 0;
    while (::waitpid(pid, &status, 0) < 0) {
        if (errno == EINTR) continue;
        return std::unexpected(errnoError("spawn-error", "cannot wait for spawn helper", errno));
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        return std::unexpected(makeError("spawn-error", "spawn helper failed"));
    }
    return {};
}

std::optional<std::string> environmentVariable(std::string_view name) {
    if (name.empty()) return std::nullopt;
    const std::string key(name);
    const char* value = std::getenv(key.c_str());
    if (value == nullptr) return std::nullopt;
    return std::string(value);
}

std::expected<std::filesystem::path, PlatformError> userConfigDirectory(
    std::string_view application) {
    if (!validApplicationName(application)) {
        return std::unexpected(makeError("invalid-argument", "application name is invalid"));
    }
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg != nullptr && *xdg != '\0') {
        return std::filesystem::path(xdg) / std::string(application);
    }
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return std::filesystem::path(home) / ".config" / std::string(application);
    }
    return std::unexpected(makeError("directory-unavailable",
                                     "cannot resolve the user configuration directory"));
}

std::expected<std::filesystem::path, PlatformError> userRuntimeDirectory(
    std::string_view application) {
    if (!validApplicationName(application)) {
        return std::unexpected(makeError("invalid-argument", "application name is invalid"));
    }
    if (const char* xdg = std::getenv("XDG_RUNTIME_DIR"); xdg != nullptr && *xdg != '\0') {
        return std::filesystem::path(xdg) / std::string(application);
    }
    std::error_code error;
    const std::filesystem::path temp = std::filesystem::temp_directory_path(error);
    if (error) {
        return std::unexpected(makeError("directory-unavailable",
                                         "cannot resolve the system temp directory",
                                         error.value()));
    }
    return temp / (std::string(application) + "-" + std::to_string(::getuid()));
}

LocalSocket::~LocalSocket() { close(); }

LocalSocket::LocalSocket(LocalSocket&& other) noexcept : native_(other.native_) {
    other.native_ = -1;
}

LocalSocket& LocalSocket::operator=(LocalSocket&& other) noexcept {
    if (this != &other) {
        close();
        native_ = other.native_;
        other.native_ = -1;
    }
    return *this;
}

std::expected<LocalSocket, PlatformError> LocalSocket::listen(const std::filesystem::path& path,
                                                              int backlog) {
    if (path.empty()) {
        return std::unexpected(makeError("invalid-argument", "socket path must not be empty"));
    }
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const std::string text = path.string();
    if (text.size() + 1 > sizeof(address.sun_path)) {
        return std::unexpected(makeError("path-too-long", "socket path is too long"));
    }
    std::memcpy(address.sun_path, text.c_str(), text.size() + 1);
    setUnixAddressLength(address);

    const int handle = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (handle < 0) {
        return std::unexpected(errnoError("socket-error", "cannot create socket", errno));
    }
    setCloseOnExec(handle);
    setNoSigPipe(handle);
    if (::bind(handle, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        const int error = errno;
        (void)::close(handle);
        return std::unexpected(
            errnoError("bind-error", "cannot bind socket " + path.string(), error));
    }
    if (::chmod(path.c_str(), S_IRUSR | S_IWUSR) != 0) {
        const int error = errno;
        (void)::close(handle);
        (void)::unlink(path.c_str());
        return std::unexpected(
            errnoError("permissions-error", "cannot restrict socket permissions", error));
    }
    if (::listen(handle, backlog) != 0) {
        const int error = errno;
        (void)::close(handle);
        (void)::unlink(path.c_str());
        return std::unexpected(
            errnoError("listen-error", "cannot listen on socket " + path.string(), error));
    }
    return LocalSocket(static_cast<std::intptr_t>(handle));
}

std::expected<LocalSocket, PlatformError> LocalSocket::connect(const std::filesystem::path& path,
                                                               int timeoutMs) {
    if (path.empty()) {
        return std::unexpected(makeError("invalid-argument", "socket path must not be empty"));
    }
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const std::string text = path.string();
    if (text.size() + 1 > sizeof(address.sun_path)) {
        return std::unexpected(makeError("path-too-long", "socket path is too long"));
    }
    std::memcpy(address.sun_path, text.c_str(), text.size() + 1);
    setUnixAddressLength(address);

    const int handle = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (handle < 0) {
        return std::unexpected(errnoError("socket-error", "cannot create socket", errno));
    }
    setCloseOnExec(handle);
    setNoSigPipe(handle);
    auto connected = connectWithTimeout(handle, reinterpret_cast<const sockaddr*>(&address),
                                        sizeof(address), timeoutMs,
                                        "cannot connect to socket " + path.string());
    if (!connected.has_value()) {
        (void)::close(handle);
        return std::unexpected(connected.error());
    }
    return LocalSocket(static_cast<std::intptr_t>(handle));
}

std::expected<LocalSocket, PlatformError> LocalSocket::connectTcp(std::string_view host,
                                                                  std::uint16_t port,
                                                                  int timeoutMs) {
    const std::string normalized =
        host == "localhost" ? std::string("127.0.0.1") : std::string(host);
    if (normalized.empty() || port == 0) {
        return std::unexpected(
            makeError("invalid-argument", "TCP host and port are required"));
    }
    sockaddr_storage storage{};
    socklen_t length = 0;
    if (normalized == "127.0.0.1") {
        auto& address = reinterpret_cast<sockaddr_in&>(storage);
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        if (::inet_pton(AF_INET, "127.0.0.1", &address.sin_addr) != 1) {
            return std::unexpected(makeError("invalid-argument", "invalid loopback address"));
        }
        length = sizeof(sockaddr_in);
    } else if (normalized == "::1") {
        auto& address = reinterpret_cast<sockaddr_in6&>(storage);
        address.sin6_family = AF_INET6;
        address.sin6_port = htons(port);
        if (::inet_pton(AF_INET6, "::1", &address.sin6_addr) != 1) {
            return std::unexpected(makeError("invalid-argument", "invalid loopback address"));
        }
        length = sizeof(sockaddr_in6);
    } else {
        return std::unexpected(makeError("invalid-argument", "TCP host must be loopback"));
    }

    const int handle = ::socket(storage.ss_family, SOCK_STREAM, 0);
    if (handle < 0) {
        return std::unexpected(errnoError("socket-error", "cannot create TCP socket", errno));
    }
    setCloseOnExec(handle);
    setNoSigPipe(handle);
    auto connected = connectWithTimeout(
        handle, reinterpret_cast<const sockaddr*>(&storage), length, timeoutMs,
        "cannot connect to " + normalized + ":" + std::to_string(port));
    if (!connected.has_value()) {
        (void)::close(handle);
        return std::unexpected(connected.error());
    }
    return LocalSocket(static_cast<std::intptr_t>(handle));
}

std::expected<LocalSocket, PlatformError> LocalSocket::accept() {
    if (!valid()) {
        return std::unexpected(makeError("invalid-argument", "socket is not open"));
    }
    while (true) {
        const int accepted = ::accept(static_cast<int>(native_), nullptr, nullptr);
        if (accepted >= 0) {
            setCloseOnExec(accepted);
            setNoSigPipe(accepted);
            return LocalSocket(static_cast<std::intptr_t>(accepted));
        }
        if (errno == EINTR) continue;
        return std::unexpected(errnoError("accept-error", "cannot accept connection", errno));
    }
}

std::expected<bool, PlatformError> LocalSocket::waitReadable(int timeoutMs) {
    if (!valid()) {
        return std::unexpected(makeError("invalid-argument", "socket is not open"));
    }
    pollfd descriptor{static_cast<int>(native_), POLLIN, 0};
    int ready = 0;
    do {
        ready = ::poll(&descriptor, 1, timeoutMs);
    } while (ready < 0 && errno == EINTR);
    if (ready < 0) {
        return std::unexpected(errnoError("poll-error", "cannot poll socket", errno));
    }
    if (ready == 0) return false;
    if ((descriptor.revents & POLLNVAL) != 0) {
        return std::unexpected(makeError("poll-error", "socket handle is invalid"));
    }
    return true;
}

std::expected<void, PlatformError> LocalSocket::setSendTimeout(int milliseconds) {
    if (!valid()) {
        return std::unexpected(makeError("invalid-argument", "socket is not open"));
    }
    if (milliseconds < 0) {
        return std::unexpected(makeError("invalid-argument", "timeout must not be negative"));
    }
    timeval timeout{milliseconds / 1000, (milliseconds % 1000) * 1000};
    if (::setsockopt(static_cast<int>(native_), SOL_SOCKET, SO_SNDTIMEO, &timeout,
                     sizeof(timeout)) != 0) {
        return std::unexpected(errnoError("socket-error", "cannot set the send timeout", errno));
    }
    return {};
}

std::expected<void, PlatformError> LocalSocket::sendAll(std::span<const std::uint8_t> bytes) {
    if (!valid()) {
        return std::unexpected(makeError("invalid-argument", "socket is not open"));
    }
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const std::size_t chunk = std::min<std::size_t>(bytes.size() - offset, kMaxIoChunk);
#ifdef MSG_NOSIGNAL
        constexpr int kFlags = MSG_NOSIGNAL;
#else
        constexpr int kFlags = 0;
#endif
        const ssize_t sent =
            ::send(static_cast<int>(native_), bytes.data() + offset, chunk, kFlags);
        if (sent < 0) {
            if (errno == EINTR) continue;
            return std::unexpected(errnoError("send-error", "cannot send on socket", errno));
        }
        if (sent == 0) {
            return std::unexpected(makeError("send-error", "socket closed while sending"));
        }
        offset += static_cast<std::size_t>(sent);
    }
    return {};
}

std::expected<std::size_t, PlatformError> LocalSocket::receive(std::span<std::uint8_t> bytes) {
    if (!valid()) {
        return std::unexpected(makeError("invalid-argument", "socket is not open"));
    }
    if (bytes.empty()) return 0;
    while (true) {
        const std::size_t chunk = std::min<std::size_t>(bytes.size(), kMaxIoChunk);
        const ssize_t received = ::recv(static_cast<int>(native_), bytes.data(), chunk, 0);
        if (received >= 0) return static_cast<std::size_t>(received);
        if (errno == EINTR) continue;
        return std::unexpected(errnoError("receive-error", "cannot receive from socket", errno));
    }
}

void LocalSocket::shutdown() noexcept {
    if (native_ >= 0) (void)::shutdown(static_cast<int>(native_), SHUT_RDWR);
}

void LocalSocket::close() noexcept {
    if (native_ >= 0) {
        (void)::close(static_cast<int>(native_));
        native_ = -1;
    }
}

TcpListener::~TcpListener() { close(); }

TcpListener::TcpListener(TcpListener&& other) noexcept
    : native_(other.native_), port_(other.port_) {
    other.native_ = -1;
    other.port_ = 0;
}

TcpListener& TcpListener::operator=(TcpListener&& other) noexcept {
    if (this != &other) {
        close();
        native_ = other.native_;
        port_ = other.port_;
        other.native_ = -1;
        other.port_ = 0;
    }
    return *this;
}

std::expected<TcpListener, PlatformError> TcpListener::listen(std::string_view host,
                                                              std::uint16_t port, int backlog) {
    const std::string normalized =
        host == "localhost" ? std::string("127.0.0.1") : std::string(host);
    const bool ipv6 = normalized == "::1";
    if (!ipv6 && normalized != "127.0.0.1") {
        return std::unexpected(makeError("invalid-argument", "TCP host must be loopback"));
    }
    const int handle = ::socket(ipv6 ? AF_INET6 : AF_INET, SOCK_STREAM, 0);
    if (handle < 0) {
        return std::unexpected(errnoError("socket-error", "cannot create TCP socket", errno));
    }
    setCloseOnExec(handle);
    setNoSigPipe(handle);
    int reuse = 1;
    (void)::setsockopt(handle, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    if (ipv6) {
        int only = 1;
        (void)::setsockopt(handle, IPPROTO_IPV6, IPV6_V6ONLY, &only, sizeof(only));
    }

    sockaddr_storage storage{};
    socklen_t length = 0;
    if (ipv6) {
        auto& address = reinterpret_cast<sockaddr_in6&>(storage);
        address.sin6_family = AF_INET6;
        address.sin6_port = htons(port);
        if (::inet_pton(AF_INET6, "::1", &address.sin6_addr) != 1) {
            (void)::close(handle);
            return std::unexpected(makeError("invalid-argument", "invalid loopback address"));
        }
        length = sizeof(sockaddr_in6);
    } else {
        auto& address = reinterpret_cast<sockaddr_in&>(storage);
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        if (::inet_pton(AF_INET, "127.0.0.1", &address.sin_addr) != 1) {
            (void)::close(handle);
            return std::unexpected(makeError("invalid-argument", "invalid loopback address"));
        }
        length = sizeof(sockaddr_in);
    }
    if (::bind(handle, reinterpret_cast<const sockaddr*>(&storage), length) != 0) {
        const int error = errno;
        (void)::close(handle);
        return std::unexpected(errnoError("bind-error", "cannot bind TCP socket", error));
    }
    if (::listen(handle, backlog) != 0) {
        const int error = errno;
        (void)::close(handle);
        return std::unexpected(errnoError("listen-error", "cannot listen on TCP socket", error));
    }
    sockaddr_storage bound{};
    socklen_t boundLength = sizeof(bound);
    std::uint16_t boundPort = port;
    if (::getsockname(handle, reinterpret_cast<sockaddr*>(&bound), &boundLength) == 0) {
        if (bound.ss_family == AF_INET6) {
            boundPort = ntohs(reinterpret_cast<sockaddr_in6&>(bound).sin6_port);
        } else if (bound.ss_family == AF_INET) {
            boundPort = ntohs(reinterpret_cast<sockaddr_in&>(bound).sin_port);
        }
    }
    return TcpListener(static_cast<std::intptr_t>(handle), boundPort);
}

std::expected<LocalSocket, PlatformError> TcpListener::accept() {
    if (!valid()) {
        return std::unexpected(makeError("invalid-argument", "listener is not open"));
    }
    while (true) {
        const int accepted = ::accept(static_cast<int>(native_), nullptr, nullptr);
        if (accepted >= 0) {
            setCloseOnExec(accepted);
            setNoSigPipe(accepted);
            return LocalSocket(static_cast<std::intptr_t>(accepted));
        }
        if (errno == EINTR) continue;
        return std::unexpected(errnoError("accept-error", "cannot accept connection", errno));
    }
}

std::expected<bool, PlatformError> TcpListener::waitReadable(int timeoutMs) {
    if (!valid()) {
        return std::unexpected(makeError("invalid-argument", "listener is not open"));
    }
    pollfd descriptor{static_cast<int>(native_), POLLIN, 0};
    int ready = 0;
    do {
        ready = ::poll(&descriptor, 1, timeoutMs);
    } while (ready < 0 && errno == EINTR);
    if (ready < 0) {
        return std::unexpected(errnoError("poll-error", "cannot poll listener", errno));
    }
    if (ready == 0) return false;
    if ((descriptor.revents & POLLNVAL) != 0) {
        return std::unexpected(makeError("poll-error", "listener handle is invalid"));
    }
    return true;
}

void TcpListener::close() noexcept {
    if (native_ >= 0) {
        (void)::close(static_cast<int>(native_));
        native_ = -1;
        port_ = 0;
    }
}

std::expected<LocalSocketPathState, PlatformError> inspectLocalSocketPath(
    const std::filesystem::path& path) {
    if (path.empty()) {
        return std::unexpected(makeError("invalid-argument", "socket path must not be empty"));
    }
    struct stat info {};
    if (::lstat(path.c_str(), &info) != 0) {
        if (errno == ENOENT || errno == ENOTDIR) return LocalSocketPathState::Missing;
        return std::unexpected(
            errnoError("stat-error", "cannot inspect socket path " + path.string(), errno));
    }
    if (S_ISSOCK(info.st_mode)) return LocalSocketPathState::Endpoint;
    return LocalSocketPathState::Other;
}

std::expected<void, PlatformError> removeLocalSocketFile(const std::filesystem::path& path) {
    if (::unlink(path.c_str()) != 0) {
        return std::unexpected(
            errnoError("remove-error", "cannot remove socket path " + path.string(), errno));
    }
    return {};
}

bool pathIsWithin(const std::filesystem::path& root, const std::filesystem::path& candidate) {
    auto rootIt = root.begin();
    auto candidateIt = candidate.begin();
    for (; rootIt != root.end(); ++rootIt, ++candidateIt) {
        if (candidateIt == candidate.end() || *rootIt != *candidateIt) return false;
    }
    return true;
}

std::filesystem::path pathFromUtf8(std::string_view text) {
    return std::filesystem::path(std::string(text));
}

std::string pathToUtf8(const std::filesystem::path& path) { return path.string(); }

std::filesystem::path pathFromGenericUtf8(std::string_view text) { return pathFromUtf8(text); }

}  // namespace voyabon::platform

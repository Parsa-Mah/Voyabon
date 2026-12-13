// voyabon-platform - POSIX implementation (Phase 9, P9.0).
#include "voyabon/platform.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <system_error>
#include <utility>

#include <fcntl.h>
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
    if (::listen(handle, backlog) != 0) {
        const int error = errno;
        (void)::close(handle);
        return std::unexpected(
            errnoError("listen-error", "cannot listen on socket " + path.string(), error));
    }
    return LocalSocket(static_cast<std::intptr_t>(handle));
}

std::expected<LocalSocket, PlatformError> LocalSocket::connect(const std::filesystem::path& path) {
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

    const int handle = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (handle < 0) {
        return std::unexpected(errnoError("socket-error", "cannot create socket", errno));
    }
    setCloseOnExec(handle);
    setNoSigPipe(handle);
    if (::connect(handle, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        const int error = errno;
        (void)::close(handle);
        return std::unexpected(
            errnoError("connect-error", "cannot connect to socket " + path.string(), error));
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

void LocalSocket::close() noexcept {
    if (native_ >= 0) {
        (void)::close(static_cast<int>(native_));
        native_ = -1;
    }
}

std::filesystem::path pathFromUtf8(std::string_view text) {
    return std::filesystem::path(std::string(text));
}

std::string pathToUtf8(const std::filesystem::path& path) { return path.string(); }

std::filesystem::path pathFromGenericUtf8(std::string_view text) { return pathFromUtf8(text); }

}  // namespace voyabon::platform

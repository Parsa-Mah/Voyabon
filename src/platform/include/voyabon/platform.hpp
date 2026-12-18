// voyabon-platform - internal portability layer (Phase 9, P9.0).
//
// This library is intentionally low-level and dependency-free: it wraps the
// operating-system calls that the vault, service, CLI, GUI, and MCP server need
// so platform-specific code does not spread through the mutation paths. It is
// not a mutation path, capability grant, or second API.
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace voyabon::platform {

/// Stable platform error. `code` is a fixed machine-readable value (for
/// example "not-found", "too-large", "write-error"); `nativeError` carries the
/// OS error (errno or GetLastError) when one exists.
struct PlatformError {
    std::string code;
    std::string message;
    int nativeError = 0;
    std::uint64_t size = 0;
    std::uint64_t limit = 0;
};

/// Shared or exclusive advisory lock held on a lock file. Moving transfers
/// ownership; destruction releases the lock and closes the handle.
enum class LockMode { Shared, Exclusive };

class FileLock {
public:
    FileLock() noexcept = default;
    ~FileLock();

    FileLock(FileLock&& other) noexcept;
    FileLock& operator=(FileLock&& other) noexcept;
    FileLock(const FileLock&) = delete;
    FileLock& operator=(const FileLock&) = delete;

    [[nodiscard]] bool valid() const noexcept { return native_ != -1; }

private:
    friend std::expected<FileLock, PlatformError>
    acquireFileLock(const std::filesystem::path& path, LockMode mode, bool blocking);
    explicit FileLock(std::intptr_t native) noexcept : native_(native) {}

    // POSIX file descriptor or Windows HANDLE cast to intptr_t; -1 means empty.
    std::intptr_t native_ = -1;
};

/// Open (creating if needed) and lock `path`. When `blocking` is false a held
/// lock returns a "lock-busy" error instead of waiting.
std::expected<FileLock, PlatformError>
acquireFileLock(const std::filesystem::path& path, LockMode mode, bool blocking = true);

/// Read a regular file, rejecting symlinks/reparse points and refusing files
/// larger than `maxBytes` before allocating. The file size is checked again
/// while reading so truncation/growth is reported as an error.
std::expected<std::vector<std::uint8_t>, PlatformError>
readFileBounded(const std::filesystem::path& path, std::uint64_t maxBytes);

/// Validate `relative` below `root` and return the canonical root joined with
/// it. Rejects absolute paths, empty/'.'/'..' components, and symlink/reparse
/// components below root. Missing components are allowed only when
/// `allowMissing` is true.
std::expected<std::filesystem::path, PlatformError>
resolveContainedPathNoFollow(const std::filesystem::path& root,
                             const std::filesystem::path& relative,
                             bool allowMissing = false);

/// Read a regular file identified by a safe root-relative path without
/// following symlinks/reparse points in any component below `root`; refuses
/// files larger than `maxBytes`. `root` itself is canonicalized first.
std::expected<std::vector<std::uint8_t>, PlatformError>
readFileContained(const std::filesystem::path& root, const std::filesystem::path& relative,
                  std::uint64_t maxBytes);

/// Size of a regular file identified by a safe root-relative path, applying
/// the same containment and no-follow checks as readFileContained.
std::expected<std::uint64_t, PlatformError>
fileSizeContained(const std::filesystem::path& root, const std::filesystem::path& relative);

/// Atomically replace `path` with `bytes` using a same-directory temporary file
/// (owner-only: POSIX mode bits or a protected current-user DACL on Windows),
/// flush, and rename. When `createParents` is true, missing parent directories
/// are created owner-only.
std::expected<void, PlatformError>
writeFileAtomic(const std::filesystem::path& path, std::span<const std::uint8_t> bytes,
                bool createParents = true);

/// Size-bounded variant of writeFileAtomic: rejects payloads larger than
/// `maxBytes` with code "too-large" before touching the filesystem.
std::expected<void, PlatformError>
writeFileAtomicBounded(const std::filesystem::path& path,
                       std::span<const std::uint8_t> bytes, std::uint64_t maxBytes,
                       bool createParents = true);

/// Create missing path components as owner-only directories (POSIX mode bits or
/// a protected current-user DACL on Windows). Existing directories are validated
/// but deliberately not modified.
std::expected<void, PlatformError> ensurePrivateDirectory(const std::filesystem::path& directory);

/// Append-only file handle for audit logs and other line stores. Opening
/// creates the file owner-only (POSIX mode bits or a protected current-user
/// DACL) and never truncates it; append() writes at the current end.
class FileAppender {
public:
    FileAppender() noexcept = default;
    ~FileAppender();

    FileAppender(FileAppender&& other) noexcept;
    FileAppender& operator=(FileAppender&& other) noexcept;
    FileAppender(const FileAppender&) = delete;
    FileAppender& operator=(const FileAppender&) = delete;

    [[nodiscard]] bool valid() const noexcept { return native_ != -1; }

    /// Open (creating if needed) with owner-only permissions. Missing parent
    /// directories are created owner-only when `createParents` is true.
    static std::expected<FileAppender, PlatformError>
    open(const std::filesystem::path& path, bool createParents = true);

    /// Append bytes and update the tracked size. The file offset is always the
    /// end of the file, so sequential appenders do not overwrite data.
    std::expected<void, PlatformError> append(std::span<const std::uint8_t> bytes);

    /// Make previously appended bytes durable (fsync/FlushFileBuffers).
    std::expected<void, PlatformError> flush();

    /// Read the final byte, or nullopt for an empty file.
    std::expected<std::optional<std::uint8_t>, PlatformError> lastByte() const;

    [[nodiscard]] std::uint64_t size() const noexcept { return size_; }

    void close() noexcept;

private:
    FileAppender(std::intptr_t native, std::uint64_t size) noexcept
        : native_(native), size_(size) {}

    std::intptr_t native_ = -1;
    std::uint64_t size_ = 0;
};

/// Fill `bytes` with operating-system randomness.
std::expected<std::vector<std::uint8_t>, PlatformError> randomBytes(std::size_t bytes);

/// Copy a regular file atomically to `destination`, rejecting payloads larger
/// than `maxBytes`. `executable` requests owner-execute permission on POSIX
/// (ignored on Windows where the extension determines executability).
std::expected<void, PlatformError>
copyFileAtomic(const std::filesystem::path& source, const std::filesystem::path& destination,
               std::uint64_t maxBytes, bool executable = false);

/// Stable target platform identifier: "linux", "macos", "windows", "android",
/// or "ios".
std::string_view targetPlatform();

/// True when compiled for a mobile target platform (Android or iOS).
bool isMobilePlatform();

/// Stable target architecture identifier: "x86_64", "arm64", or a fallback.
std::string_view targetArchitecture();

/// Absolute path of the running executable, when it can be determined.
std::expected<std::filesystem::path, PlatformError> currentExecutablePath();

/// Current process id.
std::uint64_t processId();

/// Best-effort hardening for a key-holding process. `bestEffort` is set when
/// the platform cannot fully disable crash dumps but a documented mitigation
/// (for example Windows Error Reporting no-UI flags) was applied.
struct ProcessHardening {
    bool coreDumpsDisabled = false;
    bool notDumpable = false;
    bool bestEffort = false;
};
ProcessHardening hardenProcess();

/// Best-effort page locking for key material.
bool lockMemory(void* address, std::size_t bytes) noexcept;
void unlockMemory(void* address, std::size_t bytes) noexcept;

/// Put stdin/stdout/stderr into binary mode and, on Windows, select UTF-8
/// console code pages. No-op on POSIX. Call once at process start before any
/// protocol or JSONL bytes are read or written.
void configureStandardStreams();

/// UTF-8 arguments reconstructed from the operating-system command line.
/// POSIX copies `argv`; Windows reads the wide command line so non-ASCII
/// arguments survive the ANSI CRT boundary.
std::vector<std::string> commandLineArguments(int argc, char** argv);

/// Launch a detached child process. `command` is a shell-style command line:
/// POSIX runs `/bin/sh -c command`; Windows runs `cmd.exe /c` in a hidden,
/// detached process. Returns once the process has been started; its exit
/// status is not observed.
std::expected<void, PlatformError> spawnDetached(const std::string& command);

/// Read an environment variable as UTF-8. Returns nullopt when it is unset.
std::optional<std::string> environmentVariable(std::string_view name);

/// Per-user configuration directory for `application`; not created. POSIX uses
/// $XDG_CONFIG_HOME or $HOME/.config; Windows uses %LOCALAPPDATA%.
std::expected<std::filesystem::path, PlatformError>
userConfigDirectory(std::string_view application);

/// Per-user runtime directory for `application`; not created. POSIX uses
/// $XDG_RUNTIME_DIR or the system temp directory with the user id; Windows uses
/// %LOCALAPPDATA%.
std::expected<std::filesystem::path, PlatformError>
userRuntimeDirectory(std::string_view application);

/// UTF-8 path conversions. Windows converts through UTF-16; POSIX treats paths
/// as opaque bytes, so the conversion is an identity.
std::filesystem::path pathFromUtf8(std::string_view text);
std::string pathToUtf8(const std::filesystem::path& path);

/// Convert a percent-decoded UTF-8 generic path (forward separators, as used in
/// `file://` URIs) to a native path. Windows drops the URI-style leading slash
/// before a drive letter (`/C:/x` -> `C:/x`); POSIX keeps the path unchanged.
std::filesystem::path pathFromGenericUtf8(std::string_view text);

/// True when `candidate` is `root` or a descendant of it. Both paths should be
/// absolute and normalized by the caller. Windows compares case-insensitively;
/// POSIX compares byte components. This is a lexical check, not a symlink
/// resolution guarantee.
bool pathIsWithin(const std::filesystem::path& root, const std::filesystem::path& candidate);

/// Classification of a filesystem path used for a local (AF_UNIX) socket.
enum class LocalSocketPathState { Missing, Endpoint, Other };

/// Inspect `path` without following a final symlink/reparse point. "Endpoint"
/// means a Unix socket (POSIX) or an AF_UNIX reparse point (Windows).
std::expected<LocalSocketPathState, PlatformError>
inspectLocalSocketPath(const std::filesystem::path& path);

/// Remove a stale socket endpoint. Only call after inspectLocalSocketPath
/// returned Endpoint; regular files and directories are never removed.
std::expected<void, PlatformError> removeLocalSocketFile(const std::filesystem::path& path);

/// Connected byte-stream socket. Local sockets use AF_UNIX; TCP sockets are
/// loopback-only. Moving transfers ownership; destruction closes the socket.
class LocalSocket {
public:
    LocalSocket() noexcept = default;
    ~LocalSocket();

    LocalSocket(LocalSocket&& other) noexcept;
    LocalSocket& operator=(LocalSocket&& other) noexcept;
    LocalSocket(const LocalSocket&) = delete;
    LocalSocket& operator=(const LocalSocket&) = delete;

    [[nodiscard]] bool valid() const noexcept { return native_ != -1; }

    /// Bind and listen on an AF_UNIX `path` (owner-only endpoint). Existing
    /// socket files are not removed; callers own stale-path cleanup.
    static std::expected<LocalSocket, PlatformError>
    listen(const std::filesystem::path& path, int backlog = 64);

    /// Connect to a listening AF_UNIX socket. A non-zero `timeoutMs` bounds the
    /// connect attempt; 0 blocks.
    static std::expected<LocalSocket, PlatformError>
    connect(const std::filesystem::path& path, int timeoutMs = 0);

    /// Connect to a loopback TCP endpoint. `host` must be 127.0.0.1, localhost,
    /// or ::1. A non-zero `timeoutMs` bounds the connect attempt; 0 blocks.
    static std::expected<LocalSocket, PlatformError>
    connectTcp(std::string_view host, std::uint16_t port, int timeoutMs = 0);

    /// Accept one pending connection (blocking).
    std::expected<LocalSocket, PlatformError> accept();

    /// Wait until the socket is readable or `timeoutMs` elapses. Returns true
    /// when readable, false on timeout.
    std::expected<bool, PlatformError> waitReadable(int timeoutMs);

    /// Bound the time a blocking send may wait (0 restores the system default).
    std::expected<void, PlatformError> setSendTimeout(int milliseconds);

    /// Send all bytes or fail.
    std::expected<void, PlatformError> sendAll(std::span<const std::uint8_t> bytes);

    /// Receive up to `bytes.size()` bytes; 0 means orderly shutdown.
    std::expected<std::size_t, PlatformError> receive(std::span<std::uint8_t> bytes);

    /// Shut down both directions; does not close the handle.
    void shutdown() noexcept;

    void close() noexcept;

private:
    friend class TcpListener;
    explicit LocalSocket(std::intptr_t native) noexcept : native_(native) {}

    // POSIX file descriptor or Windows SOCKET cast to intptr_t; -1 means empty.
    std::intptr_t native_ = -1;
};

/// Loopback TCP listener. Moving transfers ownership; destruction closes it.
class TcpListener {
public:
    TcpListener() noexcept = default;
    ~TcpListener();

    TcpListener(TcpListener&& other) noexcept;
    TcpListener& operator=(TcpListener&& other) noexcept;
    TcpListener(const TcpListener&) = delete;
    TcpListener& operator=(const TcpListener&) = delete;

    [[nodiscard]] bool valid() const noexcept { return native_ != -1; }

    /// Bind and listen on a loopback host (127.0.0.1, localhost, or ::1).
    /// Port 0 binds an ephemeral port; use port() to read the actual value.
    static std::expected<TcpListener, PlatformError>
    listen(std::string_view host, std::uint16_t port, int backlog = 64);

    /// Accept one pending connection (blocking).
    std::expected<LocalSocket, PlatformError> accept();

    /// Wait until the listener is readable or `timeoutMs` elapses.
    std::expected<bool, PlatformError> waitReadable(int timeoutMs);

    /// Actual bound port, or 0 when unavailable.
    [[nodiscard]] std::uint16_t port() const noexcept { return port_; }

    void close() noexcept;

private:
    explicit TcpListener(std::intptr_t native, std::uint16_t port) noexcept
        : native_(native), port_(port) {}

    std::intptr_t native_ = -1;
    std::uint16_t port_ = 0;
};

}  // namespace voyabon::platform

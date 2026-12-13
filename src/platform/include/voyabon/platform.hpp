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

/// Atomically replace `path` with `bytes` using a same-directory temporary file
/// (owner-only: POSIX mode bits or a protected current-user DACL on Windows),
/// flush, and rename. When `createParents` is true, missing parent directories
/// are created owner-only.
std::expected<void, PlatformError>
writeFileAtomic(const std::filesystem::path& path, std::span<const std::uint8_t> bytes,
                bool createParents = true);

/// Create missing path components as owner-only directories (POSIX mode bits or
/// a protected current-user DACL on Windows). Existing directories are validated
/// but deliberately not modified.
std::expected<void, PlatformError> ensurePrivateDirectory(const std::filesystem::path& directory);

/// Fill `bytes` with operating-system randomness.
std::expected<std::vector<std::uint8_t>, PlatformError> randomBytes(std::size_t bytes);

/// Current process id.
std::uint64_t processId();

/// Best-effort hardening for a key-holding process.
struct ProcessHardening {
    bool coreDumpsDisabled = false;
    bool notDumpable = false;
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
/// POSIX runs `/bin/sh -c command`; Windows passes the line to CreateProcessW
/// in a new console (shell syntax is not interpreted). Returns once the process
/// has been started; its exit status is not observed.
std::expected<void, PlatformError> spawnDetached(const std::string& command);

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

/// Connected local byte-stream socket (AF_UNIX). Moving transfers ownership;
/// destruction closes the socket.
class LocalSocket {
public:
    LocalSocket() noexcept = default;
    ~LocalSocket();

    LocalSocket(LocalSocket&& other) noexcept;
    LocalSocket& operator=(LocalSocket&& other) noexcept;
    LocalSocket(const LocalSocket&) = delete;
    LocalSocket& operator=(const LocalSocket&) = delete;

    [[nodiscard]] bool valid() const noexcept { return native_ != -1; }

    /// Bind and listen on `path`. Existing socket files are not removed;
    /// callers own stale-path cleanup.
    static std::expected<LocalSocket, PlatformError>
    listen(const std::filesystem::path& path, int backlog = 64);

    /// Connect to a listening local socket.
    static std::expected<LocalSocket, PlatformError>
    connect(const std::filesystem::path& path);

    /// Accept one pending connection (blocking).
    std::expected<LocalSocket, PlatformError> accept();

    /// Send all bytes or fail.
    std::expected<void, PlatformError> sendAll(std::span<const std::uint8_t> bytes);

    /// Receive up to `bytes.size()` bytes; 0 means orderly shutdown.
    std::expected<std::size_t, PlatformError> receive(std::span<std::uint8_t> bytes);

    void close() noexcept;

private:
    explicit LocalSocket(std::intptr_t native) noexcept : native_(native) {}

    // POSIX file descriptor or Windows SOCKET cast to intptr_t; -1 means empty.
    std::intptr_t native_ = -1;
};

}  // namespace voyabon::platform

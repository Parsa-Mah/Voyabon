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
/// (owner-only where the platform supports it), fsync/flush, and rename. When
/// `createParents` is true, missing parent directories are created owner-only.
std::expected<void, PlatformError>
writeFileAtomic(const std::filesystem::path& path, std::span<const std::uint8_t> bytes,
                bool createParents = true);

/// Create missing path components as owner-only directories. Existing
/// directories are validated but deliberately not chmod-ed.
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

/// UTF-8 path conversions. Windows converts through UTF-16; POSIX treats paths
/// as opaque bytes, so the conversion is an identity.
std::filesystem::path pathFromUtf8(std::string_view text);
std::string pathToUtf8(const std::filesystem::path& path);

}  // namespace voyabon::platform

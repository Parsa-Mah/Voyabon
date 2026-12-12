// voyabon-platform - Windows implementation (Phase 9, P9.0).
#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <bcrypt.h>
#include <fcntl.h>
#include <io.h>

#include <algorithm>
#include <atomic>
#include <limits>
#include <process.h>
#include <system_error>
#include <utility>

#include "voyabon/platform.hpp"

namespace voyabon::platform {
namespace {

constexpr std::size_t kMaxIoChunk = 1u << 30;

PlatformError makeError(std::string code, std::string message, int nativeError = 0) {
    return PlatformError{std::move(code), std::move(message), nativeError, 0, 0};
}

PlatformError win32Error(std::string code, std::string message, DWORD error) {
    return makeError(std::move(code),
                     std::move(message) + ": " +
                         std::error_code(static_cast<int>(error), std::system_category()).message(),
                     static_cast<int>(error));
}

std::wstring widen(std::string_view text) {
    if (text.empty()) return {};
    const int size = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                           static_cast<int>(text.size()), nullptr, 0);
    if (size <= 0) return {};
    std::wstring result(static_cast<std::size_t>(size), L'\0');
    ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                          static_cast<int>(text.size()), result.data(), size);
    return result;
}

std::string narrow(std::wstring_view text) {
    if (text.empty()) return {};
    const int size = ::WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                           nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string result(static_cast<std::size_t>(size), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(),
                          size, nullptr, nullptr);
    return result;
}

std::atomic<std::uint64_t> tempCounter{0};

}  // namespace

FileLock::~FileLock() {
    if (native_ != -1) {
        HANDLE handle = reinterpret_cast<HANDLE>(native_);
        OVERLAPPED overlapped{};
        (void)::UnlockFileEx(handle, 0, MAXDWORD, MAXDWORD, &overlapped);
        (void)::CloseHandle(handle);
        native_ = -1;
    }
}

FileLock::FileLock(FileLock&& other) noexcept : native_(other.native_) { other.native_ = -1; }

FileLock& FileLock::operator=(FileLock&& other) noexcept {
    if (this != &other) {
        if (native_ != -1) {
            HANDLE handle = reinterpret_cast<HANDLE>(native_);
            OVERLAPPED overlapped{};
            (void)::UnlockFileEx(handle, 0, MAXDWORD, MAXDWORD, &overlapped);
            (void)::CloseHandle(handle);
        }
        native_ = other.native_;
        other.native_ = -1;
    }
    return *this;
}

std::expected<FileLock, PlatformError> acquireFileLock(const std::filesystem::path& path,
                                                       LockMode mode, bool blocking) {
    if (path.empty()) return std::unexpected(makeError("invalid-argument", "lock path is empty"));
    HANDLE handle = ::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        const DWORD error = ::GetLastError();
        return std::unexpected(win32Error(
            error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? "not-found"
                                                                           : "lock-error",
            "cannot open lock file " + pathToUtf8(path), error));
    }
    DWORD flags = mode == LockMode::Exclusive ? LOCKFILE_EXCLUSIVE_LOCK : 0;
    if (!blocking) flags |= LOCKFILE_FAIL_IMMEDIATELY;
    OVERLAPPED overlapped{};
    if (::LockFileEx(handle, flags, 0, MAXDWORD, MAXDWORD, &overlapped) == 0) {
        const DWORD error = ::GetLastError();
        (void)::CloseHandle(handle);
        return std::unexpected(
            win32Error(error == ERROR_LOCK_VIOLATION ? "lock-busy" : "lock-error",
                       "cannot lock " + pathToUtf8(path), error));
    }
    return FileLock(reinterpret_cast<std::intptr_t>(handle));
}

std::expected<std::vector<std::uint8_t>, PlatformError> readFileBounded(
    const std::filesystem::path& path, std::uint64_t maxBytes) {
    if (path.empty()) {
        return std::unexpected(makeError("invalid-argument", "file path must not be empty"));
    }
    HANDLE handle = ::CreateFileW(
        path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        const DWORD error = ::GetLastError();
        return std::unexpected(win32Error(
            error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? "not-found"
                                                                           : "read-error",
            "cannot open file " + pathToUtf8(path), error));
    }

    BY_HANDLE_FILE_INFORMATION info{};
    if (::GetFileInformationByHandle(handle, &info) == 0) {
        const DWORD error = ::GetLastError();
        (void)::CloseHandle(handle);
        return std::unexpected(win32Error("read-error", "cannot inspect file", error));
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        (void)::CloseHandle(handle);
        return std::unexpected(makeError("read-error", "path is not a regular file"));
    }

    FILE_STANDARD_INFO standard{};
    if (::GetFileInformationByHandleEx(handle, FileStandardInfo, &standard,
                                       sizeof(standard)) == 0) {
        const DWORD error = ::GetLastError();
        (void)::CloseHandle(handle);
        return std::unexpected(win32Error("read-error", "cannot inspect file size", error));
    }
    if (standard.EndOfFile.QuadPart < 0) {
        (void)::CloseHandle(handle);
        return std::unexpected(makeError("read-error", "file size is invalid"));
    }
    const auto size = static_cast<std::uint64_t>(standard.EndOfFile.QuadPart);
    if (size > maxBytes) {
        (void)::CloseHandle(handle);
        PlatformError error = makeError("too-large", "file exceeds the maximum size");
        error.size = size;
        error.limit = maxBytes;
        return std::unexpected(std::move(error));
    }
    if (size > std::numeric_limits<std::size_t>::max()) {
        (void)::CloseHandle(handle);
        return std::unexpected(makeError("too-large", "file does not fit in memory"));
    }

    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size), 0);
    std::size_t offset = 0;
    DWORD readError = 0;
    while (offset < bytes.size()) {
        const std::size_t remaining = bytes.size() - offset;
        const DWORD chunk = static_cast<DWORD>(
            std::min<std::size_t>(remaining, static_cast<std::size_t>(MAXDWORD)));
        DWORD received = 0;
        if (::ReadFile(handle, bytes.data() + offset, chunk, &received, nullptr) == 0) {
            readError = ::GetLastError();
            break;
        }
        if (received == 0) break;
        offset += received;
    }
    (void)::CloseHandle(handle);
    if (readError != 0) {
        return std::unexpected(win32Error("read-error", "cannot read file", readError));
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
    const DWORD attributes = ::GetFileAttributesW(parent.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        return std::unexpected(makeError("directory-missing", "parent path is not a directory"));
    }

    const std::string filename = pathToUtf8(path.filename());
    if (filename.empty() || filename == "." || filename == "..") {
        return std::unexpected(makeError("invalid-argument", "file path has no usable filename"));
    }
    const std::filesystem::path temporary =
        parent / (L"." + path.filename().wstring() + L".tmp." + std::to_wstring(processId()) +
                  L"." + std::to_wstring(tempCounter.fetch_add(1, std::memory_order_relaxed)));

    HANDLE handle = ::CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        const DWORD error = ::GetLastError();
        return std::unexpected(win32Error("write-error", "cannot create temporary file", error));
    }

    DWORD savedError = 0;
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const std::size_t remaining = bytes.size() - offset;
        const DWORD chunk = static_cast<DWORD>(
            std::min<std::size_t>(remaining, static_cast<std::size_t>(MAXDWORD)));
        DWORD written = 0;
        if (::WriteFile(handle, bytes.data() + offset, chunk, &written, nullptr) == 0) {
            savedError = ::GetLastError();
            break;
        }
        if (written == 0) {
            savedError = ERROR_WRITE_FAULT;
            break;
        }
        offset += written;
    }
    if (savedError == 0 && ::FlushFileBuffers(handle) == 0) {
        savedError = ::GetLastError();
    }
    (void)::CloseHandle(handle);
    if (savedError != 0) {
        (void)::DeleteFileW(temporary.c_str());
        return std::unexpected(win32Error("write-error", "cannot write file", savedError));
    }
    if (::MoveFileExW(temporary.c_str(), path.c_str(),
                      MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0) {
        const DWORD error = ::GetLastError();
        (void)::DeleteFileW(temporary.c_str());
        return std::unexpected(win32Error("write-error", "cannot replace file", error));
    }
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
        // P9.2 adds owner-only ACL validation; existing directories are not
        // modified here for the same reason as the POSIX implementation.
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
        if (::CreateDirectoryW(it->c_str(), nullptr) == 0) {
            const DWORD nativeError = ::GetLastError();
            if (nativeError == ERROR_ALREADY_EXISTS) continue;
            return std::unexpected(
                win32Error("write-error", "cannot create directory", nativeError));
        }
    }
    return {};
}

std::expected<std::vector<std::uint8_t>, PlatformError> randomBytes(std::size_t bytes) {
    std::vector<std::uint8_t> buffer(bytes, 0);
    std::size_t filled = 0;
    while (filled < bytes) {
        const ULONG chunk = static_cast<ULONG>(
            std::min<std::size_t>(bytes - filled, static_cast<std::size_t>(MAXDWORD)));
        const NTSTATUS status =
            ::BCryptGenRandom(nullptr, buffer.data() + filled, chunk,
                              BCRYPT_USE_SYSTEM_PREFERRED_RNG);
        if (status < 0) {
            return std::unexpected(
                makeError("random-error", "cannot obtain operating-system randomness",
                          static_cast<int>(status)));
        }
        filled += chunk;
    }
    return buffer;
}

std::uint64_t processId() { return static_cast<std::uint64_t>(::_getpid()); }

ProcessHardening hardenProcess() {
    // Windows cannot disable core dumps like RLIMIT_CORE; crash-dump policy is
    // controlled by Windows Error Reporting. Keep the no-crash-dialog flags and
    // report both controls as unavailable (P9.2 documents the limit).
    (void)::SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    return {};
}

bool lockMemory(void* address, std::size_t bytes) noexcept {
    if (address == nullptr || bytes == 0) return false;
    return ::VirtualLock(address, bytes) != 0;
}

void unlockMemory(void* address, std::size_t bytes) noexcept {
    if (address == nullptr || bytes == 0) return;
    (void)::VirtualUnlock(address, bytes);
}

void configureStandardStreams() {
    (void)::_setmode(::_fileno(stdin), _O_BINARY);
    (void)::_setmode(::_fileno(stdout), _O_BINARY);
    (void)::_setmode(::_fileno(stderr), _O_BINARY);
    (void)::SetConsoleCP(CP_UTF8);
    (void)::SetConsoleOutputCP(CP_UTF8);
}

std::filesystem::path pathFromUtf8(std::string_view text) {
    return std::filesystem::path(widen(text));
}

std::string pathToUtf8(const std::filesystem::path& path) { return narrow(path.native()); }

}  // namespace voyabon::platform

#endif  // defined(_WIN32)

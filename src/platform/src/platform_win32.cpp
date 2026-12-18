// voyabon-platform - Windows implementation (Phase 9, P9.0).
#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <afunix.h>
#include <windows.h>

#include <bcrypt.h>
#include <aclapi.h>
#include <fcntl.h>
#include <io.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <mutex>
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

bool isTransientSharingError(DWORD error) {
    return error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION ||
           error == ERROR_LOCK_VIOLATION;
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

std::once_flag winsockOnce;
int winsockStatus = 0;

int ensureWinsock() {
    std::call_once(winsockOnce, [] {
        WSADATA data{};
        winsockStatus = ::WSAStartup(MAKEWORD(2, 2), &data);
    });
    return winsockStatus;
}

PlatformError wsaError(std::string code, std::string message, int error) {
    return win32Error(std::move(code), std::move(message), static_cast<DWORD>(error));
}

bool splitContainedRelative(const std::filesystem::path& relative,
                            std::vector<std::filesystem::path>& parts) {
    if (relative.empty() || relative.is_absolute() || relative.has_root_name() ||
        relative.has_root_directory()) {
        return false;
    }
    for (const auto& component : relative) {
        const std::string text = pathToUtf8(component);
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

bool isReparseOrSymlink(const std::filesystem::path& path,
                        const std::filesystem::file_status& status) {
    if (std::filesystem::is_symlink(status)) return true;
    const DWORD attributes = ::GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

bool validApplicationName(std::string_view application) {
    return !application.empty() && application.find('/') == std::string_view::npos &&
           application.find('\\') == std::string_view::npos;
}

std::wstring environmentValue(const wchar_t* name) {
    const DWORD size = ::GetEnvironmentVariableW(name, nullptr, 0);
    if (size == 0) return {};
    std::wstring value(size, L'\0');
    const DWORD written = ::GetEnvironmentVariableW(name, value.data(), size);
    if (written == 0 || written >= size) return {};
    value.resize(written);
    return value;
}

std::expected<std::filesystem::path, PlatformError> userDirectory(
    const wchar_t* variable, std::string_view application, const wchar_t* fallbackRelative) {
    if (!validApplicationName(application)) {
        return std::unexpected(makeError("invalid-argument", "application name is invalid"));
    }
    std::wstring base = environmentValue(variable);
    if (base.empty() && fallbackRelative != nullptr) {
        const std::wstring profile = environmentValue(L"USERPROFILE");
        if (!profile.empty()) base = profile + L"\\" + fallbackRelative;
    }
    if (base.empty()) {
        return std::unexpected(makeError("directory-unavailable",
                                         "cannot resolve the user directory"));
    }
    return std::filesystem::path(base) / widen(application);
}

// Owner-only DACL used when creating private files and directories. The
// descriptor and ACL live in one allocation so the pointers stay valid when
// the value is moved (std::vector moves preserve the heap buffer).
struct PrivateDescriptor {
    PrivateDescriptor() = default;
    PrivateDescriptor(const PrivateDescriptor&) = delete;
    PrivateDescriptor& operator=(const PrivateDescriptor&) = delete;
    PrivateDescriptor(PrivateDescriptor&& other) noexcept
        : storage(std::move(other.storage)),
          attributes(other.attributes),
          acl(other.acl) {}
    PrivateDescriptor& operator=(PrivateDescriptor&& other) noexcept {
        if (this != &other) {
            storage = std::move(other.storage);
            attributes = other.attributes;
            acl = other.acl;
        }
        return *this;
    }

    std::vector<std::uint8_t> storage;
    SECURITY_ATTRIBUTES attributes{};
    PACL acl = nullptr;
};

std::expected<PrivateDescriptor, PlatformError> makePrivateDescriptor(bool directory) {
    HANDLE token = nullptr;
    if (::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token) == 0) {
        return std::unexpected(
            win32Error("acl-error", "cannot open the process token", ::GetLastError()));
    }

    DWORD tokenBytes = 0;
    (void)::GetTokenInformation(token, TokenUser, nullptr, 0, &tokenBytes);
    DWORD error = ::GetLastError();
    if (error != ERROR_INSUFFICIENT_BUFFER || tokenBytes == 0) {
        (void)::CloseHandle(token);
        return std::unexpected(
            win32Error("acl-error", "cannot size the process token", error));
    }
    std::vector<std::uint8_t> tokenInfo(tokenBytes, 0);
    if (::GetTokenInformation(token, TokenUser, tokenInfo.data(), tokenBytes, &tokenBytes) == 0) {
        error = ::GetLastError();
        (void)::CloseHandle(token);
        return std::unexpected(
            win32Error("acl-error", "cannot read the process token", error));
    }
    (void)::CloseHandle(token);

    PSID user = reinterpret_cast<TOKEN_USER*>(tokenInfo.data())->User.Sid;
    const DWORD sidBytes = ::GetLengthSid(user);
    if (sidBytes == 0) {
        return std::unexpected(makeError("acl-error", "the current user SID is invalid"));
    }
    const DWORD aclBytes =
        static_cast<DWORD>(sizeof(ACL) + sizeof(ACCESS_ALLOWED_ACE) + sidBytes - sizeof(DWORD));

    PrivateDescriptor result;
    result.storage.resize(sizeof(SECURITY_DESCRIPTOR) + aclBytes, 0);
    auto* descriptor = reinterpret_cast<PSECURITY_DESCRIPTOR>(result.storage.data());
    result.acl =
        reinterpret_cast<PACL>(result.storage.data() + sizeof(SECURITY_DESCRIPTOR));

    if (::InitializeSecurityDescriptor(descriptor, SECURITY_DESCRIPTOR_REVISION) == 0 ||
        ::InitializeAcl(result.acl, aclBytes, ACL_REVISION) == 0) {
        return std::unexpected(
            win32Error("acl-error", "cannot initialize the private security descriptor",
                       ::GetLastError()));
    }
    const DWORD inheritance = directory ? (OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE) : 0;
    if (::AddAccessAllowedAceEx(result.acl, ACL_REVISION, inheritance, FILE_ALL_ACCESS, user) ==
        0) {
        return std::unexpected(
            win32Error("acl-error", "cannot add the owner ACE", ::GetLastError()));
    }
    if (::SetSecurityDescriptorDacl(descriptor, TRUE, result.acl, FALSE) == 0) {
        return std::unexpected(
            win32Error("acl-error", "cannot attach the private DACL", ::GetLastError()));
    }
    if (::SetSecurityDescriptorControl(descriptor, SE_DACL_PROTECTED, SE_DACL_PROTECTED) == 0) {
        return std::unexpected(
            win32Error("acl-error", "cannot protect the private DACL", ::GetLastError()));
    }
    result.attributes.nLength = sizeof(SECURITY_ATTRIBUTES);
    result.attributes.lpSecurityDescriptor = descriptor;
    result.attributes.bInheritHandle = FALSE;
    return result;
}

std::expected<void, PlatformError> applyPrivateAcl(const std::filesystem::path& path,
                                                   bool directory) {
    auto descriptor = makePrivateDescriptor(directory);
    if (!descriptor.has_value()) return std::unexpected(descriptor.error());
    const DWORD result = ::SetNamedSecurityInfoW(
        const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr, nullptr,
        descriptor->acl, nullptr);
    if (result != ERROR_SUCCESS) {
        return std::unexpected(win32Error(
            "acl-error", "cannot apply the private ACL to " + pathToUtf8(path), result));
    }
    return {};
}

// Windows AF_UNIX interprets sun_path as UTF-8, matching the rest of the
// portability layer; keep the conversion explicit so it cannot drift.
std::expected<std::string, PlatformError> socketPathBytes(
    const std::filesystem::path& path) {
    const std::string text = pathToUtf8(path);
    if (text.empty()) {
        return std::unexpected(makeError("invalid-argument", "socket path must not be empty"));
    }
    return text;
}

std::expected<void, PlatformError> connectWithTimeout(
    SOCKET handle, const sockaddr* address, int length, int timeoutMs, std::string description) {
    if (timeoutMs < 0) {
        return std::unexpected(makeError("invalid-argument", "timeout must not be negative"));
    }
    u_long nonBlocking = timeoutMs > 0 ? 1 : 0;
    if (timeoutMs > 0 && ::ioctlsocket(handle, FIONBIO, &nonBlocking) != 0) {
        return std::unexpected(
            wsaError("socket-error", "cannot set non-blocking mode", ::WSAGetLastError()));
    }
    int result = ::connect(handle, address, length);
    if (result == SOCKET_ERROR && ::WSAGetLastError() == WSAEWOULDBLOCK && timeoutMs > 0) {
        fd_set writable;
        FD_ZERO(&writable);
        FD_SET(handle, &writable);
        timeval timeout{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
        const int ready = ::select(0, nullptr, &writable, nullptr, &timeout);
        if (ready == 0) {
            nonBlocking = 0;
            (void)::ioctlsocket(handle, FIONBIO, &nonBlocking);
            return std::unexpected(
                makeError("connect-timeout", std::move(description) + " timed out"));
        }
        if (ready == SOCKET_ERROR) {
            const int error = ::WSAGetLastError();
            nonBlocking = 0;
            (void)::ioctlsocket(handle, FIONBIO, &nonBlocking);
            return std::unexpected(
                wsaError("connect-error", std::move(description), error));
        }
        int socketError = 0;
        int errorLength = sizeof(socketError);
        if (::getsockopt(handle, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&socketError),
                         &errorLength) == SOCKET_ERROR) {
            socketError = ::WSAGetLastError();
        }
        if (socketError != 0) {
            nonBlocking = 0;
            (void)::ioctlsocket(handle, FIONBIO, &nonBlocking);
            return std::unexpected(
                wsaError("connect-error", std::move(description), socketError));
        }
        result = 0;
    }
    const int error = result == 0 ? 0 : ::WSAGetLastError();
    if (timeoutMs > 0) {
        nonBlocking = 0;
        (void)::ioctlsocket(handle, FIONBIO, &nonBlocking);
    }
    if (error != 0) {
        return std::unexpected(wsaError("connect-error", std::move(description), error));
    }
    return {};
}

std::expected<bool, PlatformError> waitHandleReadable(SOCKET handle, int timeoutMs) {
    if (timeoutMs < 0) {
        return std::unexpected(makeError("invalid-argument", "timeout must not be negative"));
    }
    fd_set readable;
    FD_ZERO(&readable);
    FD_SET(handle, &readable);
    timeval timeout{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
    const int ready = ::select(0, &readable, nullptr, nullptr, &timeout);
    if (ready == SOCKET_ERROR) {
        return std::unexpected(
            wsaError("poll-error", "cannot poll socket", ::WSAGetLastError()));
    }
    return ready > 0;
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
    auto descriptor = makePrivateDescriptor(false);
    if (!descriptor.has_value()) return std::unexpected(descriptor.error());
    HANDLE handle = ::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE, &descriptor->attributes,
                                  OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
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
    // A concurrent MoveFileEx replace can transiently deny opens on Windows;
    // retry those sharing errors briefly so readers see one complete version.
    HANDLE handle = INVALID_HANDLE_VALUE;
    DWORD openError = 0;
    for (int attempt = 0; attempt < 100; ++attempt) {
        handle = ::CreateFileW(
            path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (handle != INVALID_HANDLE_VALUE) break;
        openError = ::GetLastError();
        if (!isTransientSharingError(openError)) break;
        ::Sleep(1);
    }
    if (handle == INVALID_HANDLE_VALUE) {
        return std::unexpected(win32Error(
            openError == ERROR_FILE_NOT_FOUND || openError == ERROR_PATH_NOT_FOUND ? "not-found"
                                                                                   : "read-error",
            "cannot open file " + pathToUtf8(path), openError));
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
                    "not-found", "file does not exist: " + pathToUtf8(current)));
            }
            return std::unexpected(
                makeError("read-error", "cannot inspect path: " + pathToUtf8(current)));
        }
        if (isReparseOrSymlink(current, status)) {
            return std::unexpected(
                makeError("symlink", "path contains a symlink or reparse point: " +
                                         pathToUtf8(current)));
        }
        if (!last && !std::filesystem::is_directory(status)) {
            return std::unexpected(makeError(
                "read-error", "path component is not a directory: " + pathToUtf8(current)));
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
            "read-error", "path is not a regular file: " + pathToUtf8(*resolved)));
    }
    const std::uintmax_t size = std::filesystem::file_size(*resolved, error);
    if (error) {
        return std::unexpected(
            makeError("read-error", "cannot inspect file size: " + pathToUtf8(*resolved)));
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

    auto descriptor = makePrivateDescriptor(false);
    if (!descriptor.has_value()) return std::unexpected(descriptor.error());
    HANDLE handle = ::CreateFileW(temporary.c_str(), GENERIC_WRITE, 0,
                                  &descriptor->attributes, CREATE_NEW, FILE_ATTRIBUTE_NORMAL,
                                  nullptr);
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
    // Concurrent writers replacing the same destination can transiently collide
    // while the other writer's rename is completing; retry those sharing errors
    // briefly instead of failing the write.
    DWORD replaceError = 0;
    bool replaced = false;
    for (int attempt = 0; attempt < 100; ++attempt) {
        if (::MoveFileExW(temporary.c_str(), path.c_str(),
                          MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) {
            replaced = true;
            break;
        }
        replaceError = ::GetLastError();
        if (!isTransientSharingError(replaceError)) {
            break;
        }
        ::Sleep(1);
    }
    if (!replaced) {
        (void)::DeleteFileW(temporary.c_str());
        return std::unexpected(win32Error("write-error", "cannot replace file", replaceError));
    }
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
    auto descriptor = makePrivateDescriptor(false);
    if (!descriptor.has_value()) return std::unexpected(descriptor.error());
    HANDLE handle = ::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                  &descriptor->attributes, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                                  nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        const DWORD error = ::GetLastError();
        return std::unexpected(win32Error(
            error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? "not-found"
                                                                           : "open-error",
            "cannot open file " + pathToUtf8(path), error));
    }
    LARGE_INTEGER size{};
    if (::GetFileSizeEx(handle, &size) == 0) {
        const DWORD error = ::GetLastError();
        (void)::CloseHandle(handle);
        return std::unexpected(win32Error("open-error", "cannot inspect file size", error));
    }
    if (size.QuadPart < 0) {
        (void)::CloseHandle(handle);
        return std::unexpected(makeError("open-error", "file size is invalid"));
    }
    return FileAppender(reinterpret_cast<std::intptr_t>(handle),
                        static_cast<std::uint64_t>(size.QuadPart));
}

std::expected<void, PlatformError> FileAppender::append(std::span<const std::uint8_t> bytes) {
    if (!valid()) return std::unexpected(makeError("invalid-argument", "file is not open"));
    HANDLE handle = reinterpret_cast<HANDLE>(native_);
    LARGE_INTEGER zero{};
    if (::SetFilePointerEx(handle, zero, nullptr, FILE_END) == 0) {
        return std::unexpected(
            win32Error("write-error", "cannot seek to the end of the file", ::GetLastError()));
    }
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const std::size_t remaining = bytes.size() - offset;
        const DWORD chunk = static_cast<DWORD>(
            std::min<std::size_t>(remaining, static_cast<std::size_t>(MAXDWORD)));
        DWORD written = 0;
        if (::WriteFile(handle, bytes.data() + offset, chunk, &written, nullptr) == 0) {
            return std::unexpected(
                win32Error("write-error", "cannot append to file", ::GetLastError()));
        }
        if (written == 0) {
            return std::unexpected(makeError("write-error", "short append"));
        }
        offset += written;
        size_ += written;
    }
    return {};
}

std::expected<void, PlatformError> FileAppender::flush() {
    if (!valid()) return std::unexpected(makeError("invalid-argument", "file is not open"));
    if (::FlushFileBuffers(reinterpret_cast<HANDLE>(native_)) == 0) {
        return std::unexpected(
            win32Error("flush-error", "cannot flush file", ::GetLastError()));
    }
    return {};
}

std::expected<std::optional<std::uint8_t>, PlatformError> FileAppender::lastByte() const {
    if (!valid()) return std::unexpected(makeError("invalid-argument", "file is not open"));
    if (size_ == 0) return std::optional<std::uint8_t>{};
    HANDLE handle = reinterpret_cast<HANDLE>(native_);
    LARGE_INTEGER position{};
    position.QuadPart = static_cast<LONGLONG>(size_ - 1);
    if (::SetFilePointerEx(handle, position, nullptr, FILE_BEGIN) == 0) {
        return std::unexpected(
            win32Error("read-error", "cannot seek to the final byte", ::GetLastError()));
    }
    std::uint8_t byte = 0;
    DWORD received = 0;
    if (::ReadFile(handle, &byte, 1, &received, nullptr) == 0 || received != 1) {
        return std::unexpected(
            win32Error("read-error", "cannot read the final byte", ::GetLastError()));
    }
    return std::optional<std::uint8_t>{byte};
}

void FileAppender::close() noexcept {
    if (native_ != -1) {
        (void)::CloseHandle(reinterpret_cast<HANDLE>(native_));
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
        // Owner-only DACLs are applied to components created below; existing
        // directories are deliberately left untouched, matching POSIX.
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
    if (missing.empty()) return {};
    auto descriptor = makePrivateDescriptor(true);
    if (!descriptor.has_value()) return std::unexpected(descriptor.error());
    for (auto it = missing.rbegin(); it != missing.rend(); ++it) {
        if (::CreateDirectoryW(it->c_str(), &descriptor->attributes) == 0) {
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

std::expected<void, PlatformError>
copyFileAtomic(const std::filesystem::path& source, const std::filesystem::path& destination,
               std::uint64_t maxBytes, bool executable) {
    (void)executable;
    auto bytes = readFileBounded(source, maxBytes);
    if (!bytes.has_value()) return std::unexpected(bytes.error());
    return writeFileAtomicBounded(destination, *bytes, maxBytes, true);
}

std::string_view targetPlatform() { return "windows"; }

bool isMobilePlatform() { return false; }

std::string_view targetArchitecture() {
#if defined(_M_ARM64) || defined(__aarch64__)
    return "arm64";
#elif defined(_M_X64) || defined(__x86_64__)
    return "x86_64";
#else
    return "unknown";
#endif
}

std::expected<std::filesystem::path, PlatformError> currentExecutablePath() {
    std::vector<wchar_t> buffer(260, L'\0');
    while (true) {
        const DWORD length =
            ::GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) {
            const DWORD error = ::GetLastError();
            return std::unexpected(
                win32Error("path-error", "cannot determine the running executable path", error));
        }
        if (length < buffer.size()) {
            buffer.resize(length);
            return std::filesystem::path(std::wstring(buffer.begin(), buffer.end()));
        }
        buffer.resize(buffer.size() * 2);
    }
}

std::uint64_t processId() { return static_cast<std::uint64_t>(::_getpid()); }

ProcessHardening hardenProcess() {
    // Windows has no per-process RLIMIT_CORE equivalent. Suppress crash dialogs
    // and ask WER not to show UI; actual dump collection remains system policy,
    // so report best-effort rather than claiming dumps are disabled.
    (void)::SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    using WerSetFlagsFn = HRESULT(WINAPI*)(DWORD);
    if (HMODULE wer = ::LoadLibraryW(L"wer.dll"); wer != nullptr) {
        const FARPROC proc = ::GetProcAddress(wer, "WerSetFlags");
        const auto setFlags = reinterpret_cast<WerSetFlagsFn>(proc);
        if (setFlags != nullptr) {
#ifndef WER_FAULT_REPORTING_NO_UI
            constexpr DWORD kNoUi = 0x00000002;
#else
            constexpr DWORD kNoUi = WER_FAULT_REPORTING_NO_UI;
#endif
            (void)setFlags(kNoUi);
        }
        (void)::FreeLibrary(wer);
    }
    ProcessHardening result;
    result.bestEffort = true;
    return result;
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

std::vector<std::string> commandLineArguments(int argc, char** argv) {
    int wideCount = 0;
    LPWSTR* wide = ::CommandLineToArgvW(::GetCommandLineW(), &wideCount);
    if (wide == nullptr || wideCount <= 0) {
        std::vector<std::string> fallback;
        if (argc <= 0 || argv == nullptr) return fallback;
        fallback.reserve(static_cast<std::size_t>(argc));
        for (int i = 0; i < argc; ++i) {
            fallback.emplace_back(argv[i] != nullptr ? argv[i] : "");
        }
        return fallback;
    }
    std::vector<std::string> arguments;
    arguments.reserve(static_cast<std::size_t>(wideCount));
    for (int i = 0; i < wideCount; ++i) arguments.push_back(narrow(wide[i]));
    (void)::LocalFree(wide);
    return arguments;
}

std::expected<void, PlatformError> spawnDetached(const std::string& command) {
    if (command.empty()) {
        return std::unexpected(makeError("invalid-argument", "command must not be empty"));
    }
    const std::wstring wide = widen(command);
    if (wide.empty()) {
        return std::unexpected(makeError("invalid-argument", "command is not valid UTF-8"));
    }
    // Match the POSIX `/bin/sh -c` contract: run through cmd.exe so PATH
    // lookups, `.cmd` shims, and shell quoting behave as callers expect. The
    // extra outer quotes keep cmd from mis-parsing a leading quoted path.
    std::wstring lineText = L"cmd.exe /c \"" + wide + L"\"";
    std::vector<wchar_t> line(lineText.begin(), lineText.end());
    line.push_back(L'\0');

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    const DWORD flags = CREATE_NEW_PROCESS_GROUP | CREATE_NO_WINDOW;
    if (::CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, flags, nullptr, nullptr,
                         &startup, &process) == 0) {
        return std::unexpected(
            win32Error("spawn-error", "cannot launch process", ::GetLastError()));
    }
    (void)::CloseHandle(process.hThread);
    (void)::CloseHandle(process.hProcess);
    return {};
}

std::optional<std::string> environmentVariable(std::string_view name) {
    if (name.empty()) return std::nullopt;
    const std::wstring wideName = widen(name);
    if (wideName.empty()) return std::nullopt;
    const std::wstring value = environmentValue(wideName.c_str());
    if (value.empty()) return std::nullopt;
    return narrow(value);
}

std::expected<std::filesystem::path, PlatformError> userConfigDirectory(
    std::string_view application) {
    return userDirectory(L"LOCALAPPDATA", application, L"AppData\\Local");
}

std::expected<std::filesystem::path, PlatformError> userRuntimeDirectory(
    std::string_view application) {
    return userDirectory(L"LOCALAPPDATA", application, L"AppData\\Local");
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
    auto text = socketPathBytes(path);
    if (!text.has_value()) return std::unexpected(text.error());
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (text->size() + 1 > sizeof(address.sun_path)) {
        return std::unexpected(makeError("path-too-long", "socket path is too long"));
    }
    std::memcpy(address.sun_path, text->c_str(), text->size() + 1);

    const int startup = ensureWinsock();
    if (startup != 0) {
        return std::unexpected(wsaError("socket-error", "cannot initialize Winsock", startup));
    }
    const SOCKET handle = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (handle == INVALID_SOCKET) {
        return std::unexpected(
            wsaError("socket-error", "cannot create socket", ::WSAGetLastError()));
    }
    if (::bind(handle, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) ==
        SOCKET_ERROR) {
        const int error = ::WSAGetLastError();
        (void)::closesocket(handle);
        return std::unexpected(
            wsaError("bind-error", "cannot bind socket " + pathToUtf8(path), error));
    }
    auto acl = applyPrivateAcl(path, false);
    if (!acl.has_value()) {
        (void)::closesocket(handle);
        (void)::DeleteFileW(path.c_str());
        return std::unexpected(acl.error());
    }
    if (::listen(handle, backlog) == SOCKET_ERROR) {
        const int error = ::WSAGetLastError();
        (void)::closesocket(handle);
        (void)::DeleteFileW(path.c_str());
        return std::unexpected(
            wsaError("listen-error", "cannot listen on socket " + pathToUtf8(path), error));
    }
    return LocalSocket(static_cast<std::intptr_t>(handle));
}

std::expected<LocalSocket, PlatformError> LocalSocket::connect(const std::filesystem::path& path,
                                                               int timeoutMs) {
    if (path.empty()) {
        return std::unexpected(makeError("invalid-argument", "socket path must not be empty"));
    }
    auto text = socketPathBytes(path);
    if (!text.has_value()) return std::unexpected(text.error());
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (text->size() + 1 > sizeof(address.sun_path)) {
        return std::unexpected(makeError("path-too-long", "socket path is too long"));
    }
    std::memcpy(address.sun_path, text->c_str(), text->size() + 1);

    const int startup = ensureWinsock();
    if (startup != 0) {
        return std::unexpected(wsaError("socket-error", "cannot initialize Winsock", startup));
    }
    const SOCKET handle = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (handle == INVALID_SOCKET) {
        return std::unexpected(
            wsaError("socket-error", "cannot create socket", ::WSAGetLastError()));
    }
    auto connected = connectWithTimeout(handle, reinterpret_cast<const sockaddr*>(&address),
                                        sizeof(address), timeoutMs,
                                        "cannot connect to socket " + pathToUtf8(path));
    if (!connected.has_value()) {
        (void)::closesocket(handle);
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
    int length = 0;
    if (normalized == "127.0.0.1") {
        auto& address = reinterpret_cast<sockaddr_in&>(storage);
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        if (::InetPtonA(AF_INET, "127.0.0.1", &address.sin_addr) != 1) {
            return std::unexpected(makeError("invalid-argument", "invalid loopback address"));
        }
        length = sizeof(sockaddr_in);
    } else if (normalized == "::1") {
        auto& address = reinterpret_cast<sockaddr_in6&>(storage);
        address.sin6_family = AF_INET6;
        address.sin6_port = htons(port);
        if (::InetPtonA(AF_INET6, "::1", &address.sin6_addr) != 1) {
            return std::unexpected(makeError("invalid-argument", "invalid loopback address"));
        }
        length = sizeof(sockaddr_in6);
    } else {
        return std::unexpected(makeError("invalid-argument", "TCP host must be loopback"));
    }

    const int startup = ensureWinsock();
    if (startup != 0) {
        return std::unexpected(wsaError("socket-error", "cannot initialize Winsock", startup));
    }
    const SOCKET handle = ::socket(static_cast<int>(storage.ss_family), SOCK_STREAM, 0);
    if (handle == INVALID_SOCKET) {
        return std::unexpected(
            wsaError("socket-error", "cannot create TCP socket", ::WSAGetLastError()));
    }
    auto connected = connectWithTimeout(
        handle, reinterpret_cast<const sockaddr*>(&storage), length, timeoutMs,
        "cannot connect to " + normalized + ":" + std::to_string(port));
    if (!connected.has_value()) {
        (void)::closesocket(handle);
        return std::unexpected(connected.error());
    }
    return LocalSocket(static_cast<std::intptr_t>(handle));
}

std::expected<LocalSocket, PlatformError> LocalSocket::accept() {
    if (!valid()) {
        return std::unexpected(makeError("invalid-argument", "socket is not open"));
    }
    const SOCKET accepted = ::accept(static_cast<SOCKET>(native_), nullptr, nullptr);
    if (accepted == INVALID_SOCKET) {
        return std::unexpected(
            wsaError("accept-error", "cannot accept connection", ::WSAGetLastError()));
    }
    return LocalSocket(static_cast<std::intptr_t>(accepted));
}

std::expected<bool, PlatformError> LocalSocket::waitReadable(int timeoutMs) {
    if (!valid()) {
        return std::unexpected(makeError("invalid-argument", "socket is not open"));
    }
    return waitHandleReadable(static_cast<SOCKET>(native_), timeoutMs);
}

std::expected<void, PlatformError> LocalSocket::setSendTimeout(int milliseconds) {
    if (!valid()) {
        return std::unexpected(makeError("invalid-argument", "socket is not open"));
    }
    if (milliseconds < 0) {
        return std::unexpected(makeError("invalid-argument", "timeout must not be negative"));
    }
    const DWORD timeout = static_cast<DWORD>(milliseconds);
    if (::setsockopt(static_cast<SOCKET>(native_), SOL_SOCKET, SO_SNDTIMEO,
                     reinterpret_cast<const char*>(&timeout), sizeof(timeout)) == SOCKET_ERROR) {
        return std::unexpected(
            wsaError("socket-error", "cannot set the send timeout", ::WSAGetLastError()));
    }
    return {};
}

std::expected<void, PlatformError> LocalSocket::sendAll(std::span<const std::uint8_t> bytes) {
    if (!valid()) {
        return std::unexpected(makeError("invalid-argument", "socket is not open"));
    }
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const std::size_t remaining = bytes.size() - offset;
        const int chunk = static_cast<int>(
            std::min<std::size_t>(remaining, static_cast<std::size_t>(INT_MAX)));
        const int sent = ::send(static_cast<SOCKET>(native_),
                                reinterpret_cast<const char*>(bytes.data() + offset), chunk, 0);
        if (sent == SOCKET_ERROR) {
            return std::unexpected(
                wsaError("send-error", "cannot send on socket", ::WSAGetLastError()));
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
    const std::size_t chunk = std::min<std::size_t>(bytes.size(), kMaxIoChunk);
    const int received = ::recv(static_cast<SOCKET>(native_),
                                reinterpret_cast<char*>(bytes.data()),
                                static_cast<int>(chunk), 0);
    if (received == SOCKET_ERROR) {
        return std::unexpected(
            wsaError("receive-error", "cannot receive from socket", ::WSAGetLastError()));
    }
    return static_cast<std::size_t>(received);
}

void LocalSocket::shutdown() noexcept {
    if (native_ != -1) (void)::shutdown(static_cast<SOCKET>(native_), SD_BOTH);
}

void LocalSocket::close() noexcept {
    if (native_ != -1) {
        (void)::closesocket(static_cast<SOCKET>(native_));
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
    const int startup = ensureWinsock();
    if (startup != 0) {
        return std::unexpected(wsaError("socket-error", "cannot initialize Winsock", startup));
    }
    const SOCKET handle = ::socket(ipv6 ? AF_INET6 : AF_INET, SOCK_STREAM, 0);
    if (handle == INVALID_SOCKET) {
        return std::unexpected(
            wsaError("socket-error", "cannot create TCP socket", ::WSAGetLastError()));
    }
    int reuse = 1;
    (void)::setsockopt(handle, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse),
                       sizeof(reuse));
    if (ipv6) {
        int only = 1;
        (void)::setsockopt(handle, IPPROTO_IPV6, IPV6_V6ONLY,
                           reinterpret_cast<const char*>(&only), sizeof(only));
    }

    sockaddr_storage storage{};
    int length = 0;
    if (ipv6) {
        auto& address = reinterpret_cast<sockaddr_in6&>(storage);
        address.sin6_family = AF_INET6;
        address.sin6_port = htons(port);
        if (::InetPtonA(AF_INET6, "::1", &address.sin6_addr) != 1) {
            (void)::closesocket(handle);
            return std::unexpected(makeError("invalid-argument", "invalid loopback address"));
        }
        length = sizeof(sockaddr_in6);
    } else {
        auto& address = reinterpret_cast<sockaddr_in&>(storage);
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        if (::InetPtonA(AF_INET, "127.0.0.1", &address.sin_addr) != 1) {
            (void)::closesocket(handle);
            return std::unexpected(makeError("invalid-argument", "invalid loopback address"));
        }
        length = sizeof(sockaddr_in);
    }
    if (::bind(handle, reinterpret_cast<const sockaddr*>(&storage), length) == SOCKET_ERROR) {
        const int error = ::WSAGetLastError();
        (void)::closesocket(handle);
        return std::unexpected(wsaError("bind-error", "cannot bind TCP socket", error));
    }
    if (::listen(handle, backlog) == SOCKET_ERROR) {
        const int error = ::WSAGetLastError();
        (void)::closesocket(handle);
        return std::unexpected(wsaError("listen-error", "cannot listen on TCP socket", error));
    }
    sockaddr_storage bound{};
    int boundLength = sizeof(bound);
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
    const SOCKET accepted = ::accept(static_cast<SOCKET>(native_), nullptr, nullptr);
    if (accepted == INVALID_SOCKET) {
        return std::unexpected(
            wsaError("accept-error", "cannot accept connection", ::WSAGetLastError()));
    }
    return LocalSocket(static_cast<std::intptr_t>(accepted));
}

std::expected<bool, PlatformError> TcpListener::waitReadable(int timeoutMs) {
    if (!valid()) {
        return std::unexpected(makeError("invalid-argument", "listener is not open"));
    }
    return waitHandleReadable(static_cast<SOCKET>(native_), timeoutMs);
}

void TcpListener::close() noexcept {
    if (native_ != -1) {
        (void)::closesocket(static_cast<SOCKET>(native_));
        native_ = -1;
        port_ = 0;
    }
}

#ifndef IO_REPARSE_TAG_AF_UNIX
constexpr DWORD kAfUnixReparseTag = 0x80000027;
#else
constexpr DWORD kAfUnixReparseTag = IO_REPARSE_TAG_AF_UNIX;
#endif

std::expected<LocalSocketPathState, PlatformError> inspectLocalSocketPath(
    const std::filesystem::path& path) {
    if (path.empty()) {
        return std::unexpected(makeError("invalid-argument", "socket path must not be empty"));
    }
    const DWORD attributes = ::GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD error = ::GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) {
            return LocalSocketPathState::Missing;
        }
        return std::unexpected(win32Error(
            "stat-error", "cannot inspect socket path " + pathToUtf8(path), error));
    }
    if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0) {
        return LocalSocketPathState::Other;
    }
    WIN32_FIND_DATAW data{};
    HANDLE find = ::FindFirstFileW(path.c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) {
        return std::unexpected(win32Error(
            "stat-error", "cannot inspect the socket reparse point", ::GetLastError()));
    }
    (void)::FindClose(find);
    return data.dwReserved0 == kAfUnixReparseTag ? LocalSocketPathState::Endpoint
                                                 : LocalSocketPathState::Other;
}

std::expected<void, PlatformError> removeLocalSocketFile(const std::filesystem::path& path) {
    if (::DeleteFileW(path.c_str()) == 0) {
        return std::unexpected(win32Error(
            "remove-error", "cannot remove socket path " + pathToUtf8(path), ::GetLastError()));
    }
    return {};
}

bool pathIsWithin(const std::filesystem::path& root, const std::filesystem::path& candidate) {
    const auto equal = [](const std::filesystem::path& left,
                          const std::filesystem::path& right) {
        const std::wstring& a = left.native();
        const std::wstring& b = right.native();
        return ::CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(),
                                      static_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
    };
    auto rootIt = root.begin();
    auto candidateIt = candidate.begin();
    for (; rootIt != root.end(); ++rootIt, ++candidateIt) {
        if (candidateIt == candidate.end() || !equal(*rootIt, *candidateIt)) return false;
    }
    return true;
}

std::filesystem::path pathFromUtf8(std::string_view text) {
    return std::filesystem::path(widen(text));
}

std::string pathToUtf8(const std::filesystem::path& path) { return narrow(path.native()); }

std::filesystem::path pathFromGenericUtf8(std::string_view text) {
    const auto isAsciiLetter = [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
    };
    if (text.size() >= 3 && text.front() == '/' && isAsciiLetter(text[1]) && text[2] == ':') {
        text.remove_prefix(1);
    }
    return pathFromUtf8(text);
}

}  // namespace voyabon::platform

#endif  // defined(_WIN32)

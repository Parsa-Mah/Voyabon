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
    std::vector<wchar_t> line(wide.begin(), wide.end());
    line.push_back(L'\0');

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    const DWORD flags = CREATE_NEW_PROCESS_GROUP | CREATE_NEW_CONSOLE;
    if (::CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, flags, nullptr, nullptr,
                         &startup, &process) == 0) {
        return std::unexpected(
            win32Error("spawn-error", "cannot launch process", ::GetLastError()));
    }
    (void)::CloseHandle(process.hThread);
    (void)::CloseHandle(process.hProcess);
    return {};
}

std::expected<std::filesystem::path, PlatformError> userConfigDirectory(
    std::string_view application) {
    return userDirectory(L"LOCALAPPDATA", application, L"AppData\\Local");
}

std::expected<std::filesystem::path, PlatformError> userRuntimeDirectory(
    std::string_view application) {
    return userDirectory(L"TEMP", application, L"AppData\\Local\\Temp");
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
    const int startup = ensureWinsock();
    if (startup != 0) {
        return std::unexpected(wsaError("socket-error", "cannot initialize Winsock", startup));
    }
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const std::string text = pathToUtf8(path);
    if (text.size() + 1 > sizeof(address.sun_path)) {
        return std::unexpected(makeError("path-too-long", "socket path is too long"));
    }
    std::memcpy(address.sun_path, text.c_str(), text.size() + 1);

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
    if (::listen(handle, backlog) == SOCKET_ERROR) {
        const int error = ::WSAGetLastError();
        (void)::closesocket(handle);
        return std::unexpected(
            wsaError("listen-error", "cannot listen on socket " + pathToUtf8(path), error));
    }
    return LocalSocket(static_cast<std::intptr_t>(handle));
}

std::expected<LocalSocket, PlatformError> LocalSocket::connect(const std::filesystem::path& path) {
    if (path.empty()) {
        return std::unexpected(makeError("invalid-argument", "socket path must not be empty"));
    }
    const int startup = ensureWinsock();
    if (startup != 0) {
        return std::unexpected(wsaError("socket-error", "cannot initialize Winsock", startup));
    }
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const std::string text = pathToUtf8(path);
    if (text.size() + 1 > sizeof(address.sun_path)) {
        return std::unexpected(makeError("path-too-long", "socket path is too long"));
    }
    std::memcpy(address.sun_path, text.c_str(), text.size() + 1);

    const SOCKET handle = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (handle == INVALID_SOCKET) {
        return std::unexpected(
            wsaError("socket-error", "cannot create socket", ::WSAGetLastError()));
    }
    if (::connect(handle, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) ==
        SOCKET_ERROR) {
        const int error = ::WSAGetLastError();
        (void)::closesocket(handle);
        return std::unexpected(
            wsaError("connect-error", "cannot connect to socket " + pathToUtf8(path), error));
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

void LocalSocket::close() noexcept {
    if (native_ != -1) {
        (void)::closesocket(static_cast<SOCKET>(native_));
        native_ = -1;
    }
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

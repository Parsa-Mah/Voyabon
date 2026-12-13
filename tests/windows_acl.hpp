// Test-only Windows ACL inspection for the private-path assertions.
#pragma once

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <aclapi.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace voyabon::test {

inline bool currentUserSid(std::vector<std::uint8_t>& sid, std::string& reason) {
    HANDLE token = nullptr;
    if (::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token) == 0) {
        reason = "cannot open the process token";
        return false;
    }
    DWORD bytes = 0;
    (void)::GetTokenInformation(token, TokenUser, nullptr, 0, &bytes);
    if (bytes == 0) {
        (void)::CloseHandle(token);
        reason = "cannot size the process token";
        return false;
    }
    std::vector<std::uint8_t> info(bytes, 0);
    if (::GetTokenInformation(token, TokenUser, info.data(), bytes, &bytes) == 0) {
        (void)::CloseHandle(token);
        reason = "cannot read the process token";
        return false;
    }
    (void)::CloseHandle(token);
    PSID user = reinterpret_cast<TOKEN_USER*>(info.data())->User.Sid;
    const DWORD length = ::GetLengthSid(user);
    if (length == 0) {
        reason = "the current user SID is invalid";
        return false;
    }
    sid.resize(length, 0);
    if (::CopySid(length, sid.data(), user) == 0) {
        reason = "cannot copy the current user SID";
        return false;
    }
    return true;
}

/// True when `path` has a protected DACL with exactly one allow ACE for the
/// current user and full control. Directories must also propagate that ACE.
inline bool isOwnerOnlyAcl(const std::filesystem::path& path, bool directory,
                           std::string& reason) {
    std::vector<std::uint8_t> user;
    if (!currentUserSid(user, reason)) return false;

    PSECURITY_DESCRIPTOR descriptor = nullptr;
    PACL dacl = nullptr;
    const DWORD status = ::GetNamedSecurityInfoW(
        const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr,
        nullptr, &dacl, nullptr, &descriptor);
    if (status != ERROR_SUCCESS) {
        reason = "cannot read the security descriptor (error " + std::to_string(status) + ")";
        return false;
    }
    bool ok = false;
    do {
        if (dacl == nullptr) {
            reason = "DACL is absent (unrestricted)";
            break;
        }
        SECURITY_DESCRIPTOR_CONTROL control = 0;
        DWORD revision = 0;
        if (::GetSecurityDescriptorControl(descriptor, &control, &revision) == 0) {
            reason = "cannot read the security descriptor control";
            break;
        }
        if ((control & SE_DACL_PROTECTED) == 0) {
            reason = "DACL is not protected from inheritance";
            break;
        }
        ACL_SIZE_INFORMATION info{};
        if (::GetAclInformation(dacl, &info, sizeof(info), AclSizeInformation) == 0) {
            reason = "cannot inspect the DACL";
            break;
        }
        if (info.AceCount != 1) {
            reason = "DACL has " + std::to_string(info.AceCount) + " ACEs instead of one";
            break;
        }
        LPVOID entry = nullptr;
        if (::GetAce(dacl, 0, &entry) == 0) {
            reason = "cannot read the first ACE";
            break;
        }
        auto* allowed = static_cast<ACCESS_ALLOWED_ACE*>(entry);
        if (allowed->Header.AceType != ACCESS_ALLOWED_ACE_TYPE) {
            reason = "the first ACE is not an allow ACE";
            break;
        }
        if ((allowed->Header.AceFlags & INHERITED_ACE) != 0) {
            reason = "the allow ACE is inherited";
            break;
        }
        const DWORD inherit = OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE;
        if (directory) {
            if ((allowed->Header.AceFlags & inherit) != inherit) {
                reason = "the directory ACE does not propagate to children";
                break;
            }
        } else if ((allowed->Header.AceFlags & inherit) != 0) {
            reason = "the file ACE unexpectedly propagates";
            break;
        }
        PSID sid = reinterpret_cast<PSID>(&allowed->SidStart);
        if (::EqualSid(sid, user.data()) == 0) {
            reason = "the allow ACE is not for the current user";
            break;
        }
        if ((allowed->Mask & FILE_ALL_ACCESS) != FILE_ALL_ACCESS) {
            reason = "the allow ACE does not grant full control";
            break;
        }
        ok = true;
    } while (false);

    ::LocalFree(descriptor);
    return ok;
}

}  // namespace voyabon::test

#endif  // defined(_WIN32)

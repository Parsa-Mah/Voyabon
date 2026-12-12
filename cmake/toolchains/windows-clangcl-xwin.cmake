# Windows x64 cross-build toolchain using clang-cl + xwin (Phase 9).
#
# This is a developer convenience path, not the release gate. The authoritative
# Windows build uses MSVC (windows-msvc-release).
#
# Prerequisites:
#   xwin --accept-license splat --output ~/.xwin
#   Clang 21 / LLD / llvm-lib / llvm-rc on PATH
#
# Override the SDK location with -DXWIN_ROOT=... or the XWIN_ROOT env var.

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)
set(CMAKE_SYSTEM_VERSION 10.0.26100)

set(CMAKE_C_COMPILER_TARGET x86_64-pc-windows-msvc)
set(CMAKE_CXX_COMPILER_TARGET x86_64-pc-windows-msvc)

if(NOT DEFINED XWIN_ROOT)
    if(DEFINED ENV{XWIN_ROOT})
        set(XWIN_ROOT "$ENV{XWIN_ROOT}")
    elseif(DEFINED ENV{HOME})
        set(XWIN_ROOT "$ENV{HOME}/.xwin")
    else()
        set(XWIN_ROOT "$ENV{USERPROFILE}/.xwin")
    endif()
endif()

if(NOT EXISTS "${XWIN_ROOT}/crt/include" OR NOT EXISTS "${XWIN_ROOT}/sdk/include/ucrt")
    message(FATAL_ERROR
        "xwin SDK not found under '${XWIN_ROOT}'. Run: "
        "xwin --accept-license splat --output ~/.xwin")
endif()

set(CMAKE_C_COMPILER clang-cl)
set(CMAKE_CXX_COMPILER clang-cl)
set(CMAKE_LINKER lld-link)
set(CMAKE_AR llvm-lib)
set(CMAKE_RC_COMPILER llvm-rc)
set(CMAKE_MT llvm-mt)

set(CMAKE_C_FLAGS_INIT
    "-D_WIN32_WINNT=0x0A00 -DWIN32_LEAN_AND_MEAN -DNOMINMAX")
set(CMAKE_CXX_FLAGS_INIT
    "-D_WIN32_WINNT=0x0A00 -DWIN32_LEAN_AND_MEAN -DNOMINMAX -D_CRT_SECURE_NO_WARNINGS")

include_directories(SYSTEM
    "${XWIN_ROOT}/crt/include"
    "${XWIN_ROOT}/sdk/include/ucrt"
    "${XWIN_ROOT}/sdk/include/um"
    "${XWIN_ROOT}/sdk/include/shared"
    "${XWIN_ROOT}/sdk/include/winrt")

link_directories(
    "${XWIN_ROOT}/crt/lib/x86_64"
    "${XWIN_ROOT}/sdk/lib/ucrt/x86_64"
    "${XWIN_ROOT}/sdk/lib/um/x86_64"
    "${XWIN_ROOT}/sdk/lib/shared/x86_64")

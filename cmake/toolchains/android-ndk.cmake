# Android NDK toolchain wrapper (M8.5 mobile build path).
#
# Prerequisites:
#   Android NDK r27+ (SDL3 3.4.22 requires API 21+; the preset targets API 26)
#   Export ANDROID_NDK_HOME (or ANDROID_NDK_ROOT) to the NDK directory.
#
# The preset sets ANDROID_ABI=arm64-v8a and ANDROID_PLATFORM=android-26 before
# this file includes the NDK's own toolchain file. The Gradle/SDLActivity
# wrapper and APK staging live in packaging/android/build-apk.sh (EV-136);
# the real Android arm64 native build was verified locally in EV-138, while
# on-device validation remains a deferred external check (see
# documents/mobile.md). This wrapper configures the native player/renderer
# libraries with the NDK.

set(VOYABON_ANDROID_NDK_HOME "${ANDROID_NDK_HOME}")
if(VOYABON_ANDROID_NDK_HOME STREQUAL "")
    if(DEFINED ENV{ANDROID_NDK_HOME} AND NOT "$ENV{ANDROID_NDK_HOME}" STREQUAL "")
        set(VOYABON_ANDROID_NDK_HOME "$ENV{ANDROID_NDK_HOME}")
    elseif(DEFINED ENV{ANDROID_NDK_ROOT} AND NOT "$ENV{ANDROID_NDK_ROOT}" STREQUAL "")
        set(VOYABON_ANDROID_NDK_HOME "$ENV{ANDROID_NDK_ROOT}")
    endif()
endif()

if(VOYABON_ANDROID_NDK_HOME STREQUAL "" OR
   NOT EXISTS "${VOYABON_ANDROID_NDK_HOME}/build/cmake/android.toolchain.cmake")
    message(FATAL_ERROR
        "Android NDK not found. Set ANDROID_NDK_HOME to an NDK r27+ install "
        "containing build/cmake/android.toolchain.cmake (see documents/mobile.md).")
endif()

include("${VOYABON_ANDROID_NDK_HOME}/build/cmake/android.toolchain.cmake")

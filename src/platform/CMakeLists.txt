# voyabon-platform - internal portability layer (Phase 9, P9.0).
# Not a mutation path and not a public API; linked by the vault, service, CLI,
# GUI, and MCP server as the Windows/macOS ports land.
if(WIN32)
    set(VOYABON_PLATFORM_SOURCES src/platform_win32.cpp)
else()
    set(VOYABON_PLATFORM_SOURCES src/platform_posix.cpp)
endif()

add_library(voyabon-platform STATIC ${VOYABON_PLATFORM_SOURCES})

target_include_directories(voyabon-platform PUBLIC include)

if(WIN32)
    target_compile_definitions(voyabon-platform PRIVATE _WIN32_WINNT=0x0A00)
    target_link_libraries(voyabon-platform PRIVATE bcrypt shell32 advapi32 ws2_32)
endif()

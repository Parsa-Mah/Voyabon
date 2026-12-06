// voyabon-api - single translation unit for the stb implementations.
//
// stb is header-only and has no CMakeLists.txt; exactly one translation unit
// in the program defines the implementation macros. The headers are pinned by
// commit + SHA256 in the root CMakeLists.txt and documented in
// THIRD_PARTY_NOTICES.md (public domain / MIT).
//
// Warnings from third-party headers are confined to this file so the rest of
// the project keeps the strict first-party warning set.
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wcast-qual"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

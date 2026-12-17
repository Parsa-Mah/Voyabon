// voyabon-core - engine version reported by packages and the player.
#pragma once

#ifndef VOYABON_ENGINE_VERSION
#define VOYABON_ENGINE_VERSION "0.0.0"
#endif

namespace voyabon::core {

/// Product/engine version baked in from the CMake project version.
inline constexpr const char* kEngineVersion = VOYABON_ENGINE_VERSION;

}  // namespace voyabon::core

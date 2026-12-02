// voyabon-core - Voyabon Game Engine core.
// No rendering, no I/O beyond JSON (added at Milestone 1).
// Determinism contract: no floats in game state, seeded RNG only, tick-aligned states.
#pragma once

namespace voyabon::core {

/// Placeholder for the deterministic state type (Milestone 1).
struct EngineState {
    /// Placeholder constructor (Milestone 1).
    EngineState() = default;
};

} // namespace voyabon::core

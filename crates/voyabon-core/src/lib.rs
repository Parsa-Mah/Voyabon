//! voyabon-core - Voyabon Game Engine core.
//!
//! No rendering, no I/O beyond JSON (added at Milestone 1).
//! Determinism contract: no floats in game state, seeded RNG only, tick-aligned states.

/// Placeholder for the deterministic state type (Milestone 1).
pub struct EngineState;

impl EngineState {
    /// Placeholder constructor (Milestone 1).
    pub fn new() -> Self {
        EngineState
    }
}

impl Default for EngineState {
    fn default() -> Self {
        Self::new()
    }
}

// voyabon-core smoke test (Milestone 0).
// Real determinism/validation tests land at Milestones 1 and 3 - see roadmap.md.
#include <gtest/gtest.h>

#include "voyabon/engine_state.hpp"

TEST(EngineStateTest, DefaultConstructs) {
    voyabon::core::EngineState state{};
    // Placeholder smoke test: the core library links and EngineState is usable.
    EXPECT_TRUE(true) << "smoke test placeholder";
}

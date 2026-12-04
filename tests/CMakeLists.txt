# voyabon-core tests (Milestone 1)
add_executable(voyabon-core-tests
    fixed_point_test.cpp
    hash_rng_test.cpp
    state_test.cpp
    loader_test.cpp
)

target_link_libraries(voyabon-core-tests PRIVATE voyabon-core GTest::gtest_main)

enable_testing()
add_test(NAME voyabon-core COMMAND voyabon-core-tests)

# voyabon-duel tests (Milestone 2)
add_executable(voyabon-duel-tests
    duel_test.cpp
)

target_link_libraries(voyabon-duel-tests PRIVATE voyabon-duel GTest::gtest_main)

add_test(NAME voyabon-duel COMMAND voyabon-duel-tests)

# voyabon-replay tests (Milestone 4)
add_executable(voyabon-replay-tests
    replay_test.cpp
)

target_link_libraries(voyabon-replay-tests PRIVATE voyabon-replay GTest::gtest_main)

add_test(NAME voyabon-replay COMMAND voyabon-replay-tests)

# CLI determinism gate (Milestone 3) - runs the built binary twice per
# subcommand and asserts byte-identical output and exit code 0.
# This is the single gate before any feature work: ctest must be green.
add_test(NAME voyabon-cli-determinism
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/cli_determinism.cmake")
set_tests_properties(voyabon-cli-determinism PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "CLI_BIN=$<TARGET_FILE:voyabon-cli>;CLI_PROJECT=${CMAKE_SOURCE_DIR}/projects/cardforge")

# voyabon-mcp tests (Milestone 5)
add_executable(voyabon-mcp-tests
    mcp_test.cpp
)

target_link_libraries(voyabon-mcp-tests PRIVATE voyabon-mcp GTest::gtest_main)

add_test(NAME voyabon-mcp COMMAND voyabon-mcp-tests)

# MCP determinism gate (Milestone 5) - runs the built voyabon-mcp twice over a
# fixed stdin script and asserts byte-identical stdout and audit log.
add_test(NAME voyabon-mcp-determinism
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/mcp_determinism.cmake")
set_tests_properties(voyabon-mcp-determinism PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "MCP_BIN=$<TARGET_FILE:voyabon-mcp-server>;MCP_PROJECT=${CMAKE_SOURCE_DIR}/projects/cardforge")

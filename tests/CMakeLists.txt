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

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

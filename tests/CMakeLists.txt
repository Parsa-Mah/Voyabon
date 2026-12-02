# voyabon-core smoke tests (Milestone 0)
add_executable(voyabon-core-tests engine_state_test.cpp)

target_link_libraries(voyabon-core-tests PRIVATE voyabon-core GTest::gtest_main)

add_test(NAME voyabon-core-smoke COMMAND voyabon-core-tests)

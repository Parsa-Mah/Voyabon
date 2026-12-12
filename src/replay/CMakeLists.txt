# voyabon-replay - headless replay & simulation backend (M4)
add_library(voyabon-replay STATIC
    src/replay.cpp
)

target_include_directories(voyabon-replay PUBLIC include)

target_link_libraries(voyabon-replay PUBLIC voyabon-duel Threads::Threads)

# voyabon-balance - headless deck and balance analysis (post-v1.0 Phase 4).
add_library(voyabon-balance STATIC
    src/deck_analysis.cpp
    src/matchups.cpp
    src/report.cpp
    src/sensitivity.cpp
)

target_include_directories(voyabon-balance PUBLIC include)

target_link_libraries(voyabon-balance PUBLIC
    voyabon-core
    voyabon-duel
    voyabon-replay
)

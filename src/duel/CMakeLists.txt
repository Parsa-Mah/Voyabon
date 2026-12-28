# voyabon-duel - CardForge duel game layer (built on voyabon-core)
add_library(voyabon-duel STATIC
    src/ai.cpp
    src/campaign.cpp
    src/duel_config.cpp
    src/duel_schema.cpp
    src/duel_state.cpp
    src/effects.cpp
    src/formats.cpp
    src/project_session.cpp
)

target_include_directories(voyabon-duel PUBLIC include)

target_link_libraries(voyabon-duel PUBLIC voyabon-core PRIVATE voyabon-platform)

# voyabon-api - typed service layer shared by CLI, MCP, and the editor.
add_library(voyabon-api STATIC
    src/api.cpp
    src/assets.cpp
    src/card_template.cpp
    src/cards.cpp
    src/decks.cpp
    src/formats.cpp
    src/index.cpp
    src/init.cpp
    src/internal.cpp
    src/json_merge.cpp
    src/package.cpp
    src/stb_impl.cpp
    src/templates.cpp
)

target_include_directories(voyabon-api PUBLIC include)

target_link_libraries(voyabon-api PUBLIC
    voyabon-core
    voyabon-duel
    voyabon-replay
    voyabon-balance
    voyabon-dsl
    voyabon-agent
)

target_link_libraries(voyabon-api PRIVATE voyabon-stb voyabon-platform)

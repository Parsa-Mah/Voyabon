# voyabon-vault - encrypted object-store primitives (post-v1.0 Phase 6).
add_library(voyabon-vault STATIC
    src/vault.cpp
    src/storage.cpp
)

target_include_directories(voyabon-vault PUBLIC include)
target_link_libraries(voyabon-vault PUBLIC voyabon-core)
target_link_libraries(voyabon-vault PRIVATE "${VOYABON_SODIUM_PREFIX}/lib/libsodium.a")
target_include_directories(voyabon-vault PRIVATE "${VOYABON_SODIUM_PREFIX}/include")
add_dependencies(voyabon-vault voyabon-libsodium-external)

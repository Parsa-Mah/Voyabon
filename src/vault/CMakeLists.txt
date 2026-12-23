# voyabon-vault - encrypted object-store primitives (post-v1.0 Phase 6).
add_library(voyabon-vault STATIC
    src/vault.cpp
    src/vault_recovery.cpp
    src/storage.cpp
)

target_include_directories(voyabon-vault PUBLIC include)
target_link_libraries(voyabon-vault PUBLIC voyabon-core PRIVATE voyabon-platform voyabon-sodium)
if(TARGET voyabon-libsodium-external)
    add_dependencies(voyabon-vault voyabon-libsodium-external)
endif()

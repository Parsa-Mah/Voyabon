# voyabon-lsp - Language Server Protocol support for cards/*.dsl (P5.4).
# A headless library reused by `voyabon lsp` and the GUI Code workspace.
add_library(voyabon-lsp STATIC
    src/lsp.cpp
)

target_include_directories(voyabon-lsp PUBLIC include)

target_link_libraries(voyabon-lsp PUBLIC voyabon-dsl PRIVATE voyabon-platform)

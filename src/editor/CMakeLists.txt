# voyabon-editor - headless document/command models for the editor shell.
add_library(voyabon-editor STATIC
    src/editor.cpp
)

target_include_directories(voyabon-editor PUBLIC include)

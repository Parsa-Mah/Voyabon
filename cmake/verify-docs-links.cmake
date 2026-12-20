# verify-docs-links.cmake - portable documentation and CI link check (P9.8).
#
# Verifies that relative Markdown links in the repository docs resolve to
# existing files/directories and that every referenced .github/workflows/*.yml
# file exists. External URLs and same-document anchors are ignored.
#
# Usage:
#   cmake -P cmake/verify-docs-links.cmake
cmake_minimum_required(VERSION 3.24)

get_filename_component(VOYABON_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

set(docs "")
file(GLOB root_docs "${VOYABON_SOURCE_DIR}/*.md")
file(GLOB document_docs "${VOYABON_SOURCE_DIR}/documents/*.md")
file(GLOB_RECURSE skill_docs "${VOYABON_SOURCE_DIR}/skills/*.md")
file(GLOB_RECURSE eval_docs "${VOYABON_SOURCE_DIR}/evals/*.md")
file(GLOB_RECURSE agent_docs "${VOYABON_SOURCE_DIR}/.opencode/agents/*.md")
file(GLOB_RECURSE local_skill_docs "${VOYABON_SOURCE_DIR}/.opencode/skills/*.md")
list(APPEND docs ${root_docs} ${document_docs} ${skill_docs} ${eval_docs} ${agent_docs}
     ${local_skill_docs} "${VOYABON_SOURCE_DIR}/llms.txt")
list(REMOVE_DUPLICATES docs)
list(SORT docs)

if(docs STREQUAL "")
    message(FATAL_ERROR "no documentation files found under ${VOYABON_SOURCE_DIR}")
endif()

set(errors "")
set(link_count 0)
set(workflow_count 0)

foreach(doc IN LISTS docs)
    file(READ "${doc}" content)
    file(RELATIVE_PATH doc_rel "${VOYABON_SOURCE_DIR}" "${doc}")
    get_filename_component(doc_dir "${doc}" DIRECTORY)

    string(REGEX MATCHALL "\\[[^]]*\\]\\(([^)]+)\\)" markdown_links "${content}")
    foreach(link IN LISTS markdown_links)
        string(REGEX REPLACE "^.*\\]\\(([^)]+)\\)$" "\\1" target "${link}")
        string(STRIP "${target}" target)
        if(target MATCHES "^<(.+)>$")
            set(target "${CMAKE_MATCH_1}")
        endif()
        # Drop an optional Markdown link title ("path" "title").
        string(REGEX REPLACE "[ \t]+\".*\"$" "" target "${target}")
        if(target STREQUAL "" OR target MATCHES "^(https?|mailto|data):" OR
           target MATCHES "^#")
            continue()
        endif()
        string(REGEX REPLACE "#.*$" "" target "${target}")
        string(REGEX REPLACE "\\?.*$" "" target "${target}")
        if(target STREQUAL "")
            continue()
        endif()
        if(IS_ABSOLUTE "${target}")
            set(resolved "${target}")
        else()
            get_filename_component(resolved "${doc_dir}/${target}" ABSOLUTE)
        endif()
        math(EXPR link_count "${link_count} + 1")
        if(NOT EXISTS "${resolved}")
            string(APPEND errors
                "  ${doc_rel}: broken link '${target}' (resolved: ${resolved})\n")
        endif()
    endforeach()

    string(REGEX MATCHALL "\\.github/workflows/[A-Za-z0-9_.-]+\\.ya?ml" workflows
        "${content}")
    foreach(workflow IN LISTS workflows)
        math(EXPR workflow_count "${workflow_count} + 1")
        if(NOT EXISTS "${VOYABON_SOURCE_DIR}/${workflow}")
            string(APPEND errors
                "  ${doc_rel}: missing workflow '${workflow}'\n")
        endif()
    endforeach()
endforeach()

if(NOT errors STREQUAL "")
    message(FATAL_ERROR "docs/CI link check failed:\n${errors}")
endif()

list(LENGTH docs doc_total)
message(STATUS
    "DOCS/CI LINK CHECK PASS: ${doc_total} files, ${link_count} relative links, "
    "${workflow_count} workflow references")

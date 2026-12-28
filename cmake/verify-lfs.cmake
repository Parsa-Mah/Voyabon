# verify-lfs.cmake - portable Git LFS asset-tracking check (G-24, EV-168/EV-169).
#
# Verifies the repository's .gitattributes Git LFS policy and that tracked
# source media assets are real files rather than unresolved LFS pointer files.
# Works without git or git-lfs installed (e.g., container builds from a fetched
# checkout); source archives/zip downloads containing LFS pointer files fail
# the pointer check by design. Runs in the default ctest gate.
#
# Usage:
#   cmake -P cmake/verify-lfs.cmake
cmake_minimum_required(VERSION 3.24)

if(NOT DEFINED VOYABON_SOURCE_DIR)
    get_filename_component(VOYABON_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
endif()
set(attributes_path "${VOYABON_SOURCE_DIR}/.gitattributes")
if(NOT EXISTS "${attributes_path}")
    message(FATAL_ERROR "Git LFS check failed: missing .gitattributes")
endif()
file(STRINGS "${attributes_path}" attribute_lines)

set(lfs_extensions
    png jpg jpeg gif webp bmp tga psd
    wav ogg mp3 flac
    ttf otf woff woff2)
set(required_lfs_attributes filter=lfs diff=lfs merge=lfs -text)
set(pointers "")
set(errors "")
set(approved_lfs_patterns "")
set(saw_compiled_rule FALSE)

# Parse root .gitattributes: only the approved media patterns may touch the
# filter attribute, and every approved media pattern must keep the full LFS
# rule. Comments are ignored; attribute order/whitespace is normalized.
foreach(line IN LISTS attribute_lines)
    string(STRIP "${line}" line)
    if(line STREQUAL "" OR line MATCHES "^#")
        continue()
    endif()
    string(REGEX MATCHALL "[^ \t]+" tokens "${line}")
    list(LENGTH tokens token_count)
    if(token_count EQUAL 0)
        continue()
    endif()
    list(GET tokens 0 pattern)
    if(pattern STREQUAL "")
        continue()
    endif()
    set(touches_filter FALSE)
    set(has_all_lfs_attributes TRUE)
    set(attr_tokens "")
    math(EXPR attr_last "${token_count} - 1")
    if(attr_last GREATER 0)
        foreach(index RANGE 1 ${attr_last})
            list(GET tokens ${index} token)
            list(APPEND attr_tokens "${token}")
            if(token MATCHES "^(filter(=.*)?|-filter|!filter)$")
                set(touches_filter TRUE)
            endif()
        endforeach()
    endif()
    foreach(required IN LISTS required_lfs_attributes)
        list(FIND attr_tokens "${required}" required_index)
        if(required_index EQUAL -1)
            set(has_all_lfs_attributes FALSE)
        endif()
    endforeach()

    set(is_media_pattern FALSE)
    foreach(extension IN LISTS lfs_extensions)
        if(pattern STREQUAL "*.${extension}")
            set(is_media_pattern TRUE)
            break()
        endif()
    endforeach()

    if(touches_filter AND NOT is_media_pattern)
        string(APPEND errors
            "  .gitattributes has a filter/lfs rule outside the approved media patterns: ${line}\n")
    elseif(touches_filter AND NOT has_all_lfs_attributes)
        string(APPEND errors
            "  .gitattributes media rule must keep filter=lfs diff=lfs merge=lfs -text: ${line}\n")
    elseif(is_media_pattern AND NOT has_all_lfs_attributes)
        string(APPEND errors
            "  .gitattributes media rule overrides/omits required LFS attributes: ${line}\n")
    endif()
    if(touches_filter AND is_media_pattern AND has_all_lfs_attributes)
        list(APPEND approved_lfs_patterns "${pattern}")
    endif()

    # Compiled render2d shader artifacts are intentionally plain Git (EV-169).
    if(pattern STREQUAL "src/render2d/shaders/compiled/**")
        set(saw_compiled_rule TRUE)
        list(FIND attr_tokens "-text" text_unset_index)
        if(text_unset_index EQUAL -1)
            string(APPEND errors
                "  .gitattributes must keep the compiled shader plain-Git rule: src/render2d/shaders/compiled/** -text\n")
        endif()
    endif()
endforeach()

if(NOT saw_compiled_rule)
    string(APPEND errors
        "  .gitattributes is missing the compiled shader plain-Git rule: src/render2d/shaders/compiled/** -text\n")
endif()

foreach(extension IN LISTS lfs_extensions)
    set(pattern "*.${extension}")
    list(FIND approved_lfs_patterns "${pattern}" pattern_index)
    if(pattern_index EQUAL -1)
        string(APPEND errors
            "  .gitattributes is missing the Git LFS rule for ${pattern}\n")
    endif()
endforeach()

# Collect source-tree files to scan, excluding build/VCS output directories.
# Root-level files plus all non-build top-level directories (including hidden
# .github/.opencode) are checked so root/cmake/future-location media cannot
# hide unresolved pointers.
set(candidate_files "")
file(GLOB root_entries "${VOYABON_SOURCE_DIR}/*")
file(GLOB root_dot_entries "${VOYABON_SOURCE_DIR}/.*")
foreach(dot_entry IN LISTS root_dot_entries)
    get_filename_component(dot_name "${dot_entry}" NAME)
    if(dot_name STREQUAL "." OR dot_name STREQUAL "..")
        continue()
    endif()
    list(APPEND root_entries "${dot_entry}")
endforeach()
foreach(entry IN LISTS root_entries)
    if(NOT EXISTS "${entry}")
        continue()
    endif()
    if(IS_DIRECTORY "${entry}")
        get_filename_component(entry_name "${entry}" NAME)
        if(entry_name STREQUAL ".git" OR entry_name MATCHES "^build" OR
           entry_name STREQUAL "dist" OR entry_name STREQUAL "cross-build-gate" OR
           entry_name STREQUAL "presets-build")
            continue()
        endif()
        file(GLOB_RECURSE nested_files "${entry}/*")
        file(GLOB_RECURSE nested_dot_files "${entry}/.*")
        list(APPEND candidate_files ${nested_files} ${nested_dot_files})
    else()
        list(APPEND candidate_files "${entry}")
    endif()
endforeach()
list(REMOVE_DUPLICATES candidate_files)

set(lfs_file_patterns "")
foreach(extension IN LISTS lfs_extensions)
    list(APPEND lfs_file_patterns "\\.${extension}$")
endforeach()

set(pointer_prefix "version https://git-lfs.github.com/spec/v1")
set(checked 0)
set(pointer_files "")

foreach(candidate IN LISTS candidate_files)
    if(NOT EXISTS "${candidate}" OR IS_DIRECTORY "${candidate}")
        continue()
    endif()
    file(RELATIVE_PATH relative "${VOYABON_SOURCE_DIR}" "${candidate}")
    get_filename_component(candidate_name "${candidate}" NAME)

    # Reject nested .gitattributes files that override filter/LFS/media rules.
    if(candidate_name STREQUAL ".gitattributes" AND NOT relative STREQUAL ".gitattributes")
        file(STRINGS "${candidate}" nested_lines)
        foreach(nested_line IN LISTS nested_lines)
            string(STRIP "${nested_line}" nested_line)
            if(nested_line STREQUAL "" OR nested_line MATCHES "^#")
                continue()
            endif()
            string(REGEX MATCHALL "[^ \t]+" nested_tokens "${nested_line}")
            list(GET nested_tokens 0 nested_pattern)
            set(nested_bad FALSE)
            if(nested_line MATCHES "(^|[ \t])(filter(=.*)?|-filter|!filter|lfs)([ \t]|$)")
                set(nested_bad TRUE)
            endif()
            if(nested_pattern STREQUAL "*" OR nested_pattern STREQUAL "**" OR
               nested_pattern STREQUAL "*.*")
                set(nested_bad TRUE)
            endif()
            foreach(extension IN LISTS lfs_extensions)
                if(nested_pattern STREQUAL "*.${extension}")
                    set(nested_bad TRUE)
                endif()
            endforeach()
            if(nested_bad)
                string(APPEND errors
                    "  nested .gitattributes may not override media/filter attributes: ${relative}\n")
                break()
            endif()
        endforeach()
        continue()
    endif()

    get_filename_component(candidate_ext "${candidate}" EXT)
    string(TOLOWER "${candidate_ext}" candidate_ext)
    set(is_compiled_shader FALSE)
    if(relative MATCHES "^src/render2d/shaders/compiled/")
        set(is_compiled_shader TRUE)
    endif()
    set(matches_lfs_extension FALSE)
    foreach(pattern IN LISTS lfs_file_patterns)
        if(candidate_ext MATCHES "${pattern}")
            set(matches_lfs_extension TRUE)
            break()
        endif()
    endforeach()
    if(NOT matches_lfs_extension AND NOT is_compiled_shader)
        continue()
    endif()

    file(READ "${candidate}" head LIMIT 43)
    string(SUBSTRING "${head}" 0 42 head_prefix)
    if(head_prefix STREQUAL "${pointer_prefix}")
        if(is_compiled_shader)
            string(APPEND errors
                "  compiled render2d shader artifact is an unresolved LFS pointer: ${relative} (must stay in plain Git)\n")
        else()
            list(APPEND pointer_files "${relative}")
        endif()
    elseif(matches_lfs_extension)
        math(EXPR checked "${checked} + 1")
    endif()
endforeach()

foreach(pointer_file IN LISTS pointer_files)
    string(APPEND errors
        "  unresolved Git LFS pointer in working tree: ${pointer_file} (run `git lfs install` and `git lfs pull`)\n")
endforeach()

# When a Git worktree is present, also catch tracked media assets stored as
# plain blobs in the index (e.g., added without Git LFS filter configured).
# Skipped for .git-less source copies/container builds and when git is absent.
if(EXISTS "${VOYABON_SOURCE_DIR}/.git")
    find_program(VOYABON_GIT_EXECUTABLE git)
    if(VOYABON_GIT_EXECUTABLE)
        execute_process(
            COMMAND "${VOYABON_GIT_EXECUTABLE}" -C "${VOYABON_SOURCE_DIR}"
                    ls-files --cached
            RESULT_VARIABLE git_ls_result
            OUTPUT_VARIABLE tracked_output
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET)
        if(git_ls_result EQUAL 0 AND NOT tracked_output STREQUAL "")
            string(REPLACE "\n" ";" tracked_files "${tracked_output}")
            foreach(tracked_file IN LISTS tracked_files)
                get_filename_component(tracked_ext "${tracked_file}" EXT)
                string(TOLOWER "${tracked_ext}" tracked_ext)
                set(tracked_is_media FALSE)
                foreach(pattern IN LISTS lfs_file_patterns)
                    if(tracked_ext MATCHES "${pattern}")
                        set(tracked_is_media TRUE)
                        break()
                    endif()
                endforeach()
                if(NOT tracked_is_media)
                    continue()
                endif()
                execute_process(
                    COMMAND "${VOYABON_GIT_EXECUTABLE}" -C "${VOYABON_SOURCE_DIR}"
                            cat-file -s ":${tracked_file}"
                    RESULT_VARIABLE git_size_result
                    OUTPUT_VARIABLE tracked_size
                    OUTPUT_STRIP_TRAILING_WHITESPACE
                    ERROR_QUIET)
                if(git_size_result EQUAL 0 AND tracked_size MATCHES "^[0-9]+$" AND
                   tracked_size GREATER 512)
                    string(APPEND errors
                        "  tracked media asset is stored in plain Git instead of LFS: ${tracked_file} (${tracked_size} bytes; enable Git LFS before adding)\n")
                endif()
            endforeach()
        endif()
    endif()
endif()

set(required_assets
    documents/images/phase11-ai-ops.png
    documents/images/phase11-art.png
    documents/images/phase11-code.png
    documents/images/phase11-design.png
    documents/images/phase11-home.png
    documents/images/phase11-paper2d.png
    documents/images/phase11-play.png
    documents/images/v1.0.0-play.png
    packaging/linux/org.voyabon.Voyabon.png)
foreach(required_asset IN LISTS required_assets)
    set(asset_path "${VOYABON_SOURCE_DIR}/${required_asset}")
    if(NOT EXISTS "${asset_path}")
        string(APPEND errors "  required LFS asset is missing: ${required_asset}\n")
    endif()
endforeach()

list(LENGTH lfs_extensions lfs_extension_count)
list(LENGTH pointer_files pointer_file_count)
if(NOT errors STREQUAL "")
    message(FATAL_ERROR "Git LFS asset check failed:\n${errors}")
endif()

message(STATUS
    "Git LFS asset check passed (${checked} media assets are real files, "
    "${pointer_file_count} pointer files, ${lfs_extension_count} extension rules and plain-Git compiled shaders verified)")

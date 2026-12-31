# Internal portability layer (Phase 9, P9.0): atomic file I/O, private
# directories, advisory locks, randomness, path conversion, process helpers.
add_executable(voyabon-platform-tests
    platform_test.cpp
)

target_link_libraries(voyabon-platform-tests PRIVATE voyabon-platform Threads::Threads
    GTest::gtest_main)
if(WIN32)
    target_link_libraries(voyabon-platform-tests PRIVATE advapi32)
endif()

add_test(NAME voyabon-platform COMMAND voyabon-platform-tests)

# voyabon-core tests (Milestone 1)
add_executable(voyabon-core-tests
    fixed_point_test.cpp
    hash_rng_test.cpp
    state_test.cpp
    loader_test.cpp
)

target_link_libraries(voyabon-core-tests PRIVATE voyabon-core GTest::gtest_main)

enable_testing()
add_test(NAME voyabon-core COMMAND voyabon-core-tests)

# Exported JSON Schema tests (Phase 3, EV-44)
add_executable(voyabon-schema-tests
    schema_test.cpp
)

target_link_libraries(voyabon-schema-tests PRIVATE voyabon-core voyabon-duel GTest::gtest_main)

add_test(NAME voyabon-schema COMMAND voyabon-schema-tests)

# Headless card editor model/persistence tests (Phase 4, EV-49)
add_executable(voyabon-editor-tests
    editor_test.cpp
    "${CMAKE_SOURCE_DIR}/src/gui/src/editor_model.cpp"
)

target_include_directories(voyabon-editor-tests PRIVATE "${CMAKE_SOURCE_DIR}/src/gui/src")
target_link_libraries(voyabon-editor-tests PRIVATE voyabon-core voyabon-duel voyabon-api
    GTest::gtest_main)

add_test(NAME voyabon-editor COMMAND voyabon-editor-tests)

# Typed API service tests (post-v1.0 Phase 1)
add_executable(voyabon-api-tests
    api_test.cpp
)

target_link_libraries(voyabon-api-tests PRIVATE voyabon-api GTest::gtest_main)

add_test(NAME voyabon-api COMMAND voyabon-api-tests)

# Deterministic three-way JSON merge (Phase 7.1).
add_executable(voyabon-json-merge-tests
    json_merge_test.cpp
)

target_link_libraries(voyabon-json-merge-tests PRIVATE voyabon-api GTest::gtest_main)

add_test(NAME voyabon-json-merge COMMAND voyabon-json-merge-tests)

# Asset pipeline tests (post-v1.0 Phase 3 foundation)
add_executable(voyabon-asset-tests
    asset_test.cpp
)

target_link_libraries(voyabon-asset-tests PRIVATE voyabon-api voyabon-stb GTest::gtest_main)

add_test(NAME voyabon-assets COMMAND voyabon-asset-tests)

# Card visual template model/API tests (post-v1.0 Phase 3).
add_executable(voyabon-template-tests
    template_test.cpp
)

target_link_libraries(voyabon-template-tests PRIVATE voyabon-api voyabon-stb GTest::gtest_main)

add_test(NAME voyabon-templates COMMAND voyabon-template-tests)

# Headless template editor + card composer tests.
add_executable(voyabon-template-editor-tests
    template_editor_test.cpp
    "${CMAKE_SOURCE_DIR}/src/gui/src/template_editor.cpp"
)

target_include_directories(voyabon-template-editor-tests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/gui/src")
target_link_libraries(voyabon-template-editor-tests PRIVATE
    voyabon-api voyabon-gui-visuals GTest::gtest_main)

add_test(NAME voyabon-template-editor COMMAND voyabon-template-editor-tests)

# Headless document/command foundation tests (post-v1.0 Phase 1)
add_executable(voyabon-editor-core-tests
    editor_core_test.cpp
)

target_link_libraries(voyabon-editor-core-tests PRIVATE voyabon-editor GTest::gtest_main)

add_test(NAME voyabon-editor-core COMMAND voyabon-editor-core-tests)

# Headless workspace preset tests (Phase 2 editor shell foundation)
if(VOYABON_BUILD_SERVICE)
add_executable(voyabon-gui-shell-tests
    gui_shell_test.cpp
    "${CMAKE_SOURCE_DIR}/src/gui/src/viewport.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/ai_ops.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/editor_model.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/asset_browser.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/code_workspace.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/project_io.cpp"
)

target_include_directories(voyabon-gui-shell-tests PRIVATE "${CMAKE_SOURCE_DIR}/src/gui/src")
target_link_libraries(voyabon-gui-shell-tests PRIVATE
    voyabon-core voyabon-duel voyabon-agent voyabon-api voyabon-editor voyabon-lsp
    voyabon-eval voyabon-service voyabon-skills voyabon-platform voyabon-play-scene
    GTest::gtest_main)

add_test(NAME voyabon-gui-shell COMMAND voyabon-gui-shell-tests)
endif()

# Headless ImGui interaction tests (Phase 3 completion) - draw the real panels
# with no backend and drive pointer events against instrumented widgets. Needs
# ImGui, so it is registered only when the GUI is built (AUD-P2-02).
if(VOYABON_BUILD_GUI)
add_executable(voyabon-gui-interaction-tests
    gui_interaction_test.cpp
    "${CMAKE_SOURCE_DIR}/src/gui/src/project_io.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/viewport.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/render.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/render_ai_ops.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/render_assets.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/render_code.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/render_console_balance.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/render_panels.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/render_project.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/render_templates.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/card_view.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/editor_model.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/ai_ops.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/asset_browser.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/asset_fonts.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/asset_textures.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/balance_dashboard.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/code_workspace.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/replay_viewer.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/template_editor.cpp"
    "${CMAKE_SOURCE_DIR}/src/gui/src/play_view.cpp"
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp"
)

target_include_directories(voyabon-gui-interaction-tests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/gui/src"
    "${imgui_SOURCE_DIR}"
    "${imgui_SOURCE_DIR}/misc/cpp")
target_link_libraries(voyabon-gui-interaction-tests PRIVATE
    voyabon-core voyabon-duel voyabon-agent voyabon-balance voyabon-api voyabon-editor
    voyabon-gui-visuals voyabon-lsp voyabon-eval voyabon-play-scene voyabon-render2d
    voyabon-service voyabon-skills voyabon-stb voyabon-platform SDL3::SDL3
    GTest::gtest_main)

add_test(NAME voyabon-gui-interaction COMMAND voyabon-gui-interaction-tests)
endif()

# Headless asset browser model tests (Phase 3 Art workspace).
add_executable(voyabon-asset-browser-tests
    asset_browser_test.cpp
    "${CMAKE_SOURCE_DIR}/src/gui/src/asset_browser.cpp"
)

target_include_directories(voyabon-asset-browser-tests PRIVATE "${CMAKE_SOURCE_DIR}/src/gui/src")
target_link_libraries(voyabon-asset-browser-tests PRIVATE
    voyabon-api voyabon-stb GTest::gtest_main)

add_test(NAME voyabon-asset-browser COMMAND voyabon-asset-browser-tests)

# GPU texture cache tests (Phase 3 Art workspace previews; M8.3).
add_executable(voyabon-asset-texture-tests
    asset_texture_test.cpp
    "${CMAKE_SOURCE_DIR}/src/gui/src/asset_textures.cpp"
)

target_include_directories(voyabon-asset-texture-tests PRIVATE "${CMAKE_SOURCE_DIR}/src/gui/src")
target_link_libraries(voyabon-asset-texture-tests PRIVATE
    voyabon-api voyabon-render2d voyabon-stb GTest::gtest_main)

add_test(NAME voyabon-asset-textures COMMAND voyabon-asset-texture-tests)

# render2d Play viewport for the GUI Play workspace (M8.3).
add_executable(voyabon-gui-play-view-tests
    play_view_test.cpp
    "${CMAKE_SOURCE_DIR}/src/gui/src/play_view.cpp"
)

target_include_directories(voyabon-gui-play-view-tests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/gui/src")
target_link_libraries(voyabon-gui-play-view-tests PRIVATE
    voyabon-play-scene voyabon-render2d GTest::gtest_main)

add_test(NAME voyabon-gui-play-view COMMAND voyabon-gui-play-view-tests)

# Headless balance dashboard model (post-v1.0 Phase 4, P4.3).
add_executable(voyabon-balance-dashboard-tests
    balance_dashboard_test.cpp
    "${CMAKE_SOURCE_DIR}/src/gui/src/balance_dashboard.cpp"
)

target_include_directories(voyabon-balance-dashboard-tests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/gui/src")
target_link_libraries(voyabon-balance-dashboard-tests PRIVATE
    voyabon-api voyabon-balance GTest::gtest_main)

add_test(NAME voyabon-balance-dashboard COMMAND voyabon-balance-dashboard-tests)

# Headless replay navigation (post-v1.0 Phase 4, P4.4).
add_executable(voyabon-replay-viewer-tests
    replay_viewer_test.cpp
    "${CMAKE_SOURCE_DIR}/src/gui/src/replay_viewer.cpp"
)

target_include_directories(voyabon-replay-viewer-tests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/gui/src")
target_link_libraries(voyabon-replay-viewer-tests PRIVATE
    voyabon-replay GTest::gtest_main)

add_test(NAME voyabon-replay-viewer COMMAND voyabon-replay-viewer-tests)

# Deterministic mutation fuzz gate (Phase 3, Q-02 / EV-47). Fixed seed and
# budget, so failures reproduce from the trace; runs under the sanitizer builds
# too. Optional longer runs: VOYABON_FUZZ_SEED / VOYABON_FUZZ_ITERATIONS.
if(VOYABON_BUILD_SERVICE)
add_executable(voyabon-fuzz-tests
    fuzz_test.cpp
)

target_include_directories(voyabon-fuzz-tests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/service/src")
target_link_libraries(voyabon-fuzz-tests PRIVATE
    voyabon-mcp voyabon-service voyabon-vault voyabon-api voyabon-eval voyabon-skills
    voyabon-replay voyabon-runtime GTest::gtest_main)
if(TARGET voyabon-player-core)
    target_compile_definitions(voyabon-fuzz-tests PRIVATE VOYABON_FUZZ_PLAYER=1)
    target_link_libraries(voyabon-fuzz-tests PRIVATE voyabon-player-core)
endif()

add_test(NAME voyabon-fuzz COMMAND voyabon-fuzz-tests)
set_tests_properties(voyabon-fuzz PROPERTIES TIMEOUT 120)
endif()

# voyabon-duel tests (Milestone 2)
add_executable(voyabon-duel-tests
    duel_test.cpp
)

target_link_libraries(voyabon-duel-tests PRIVATE voyabon-duel GTest::gtest_main)

add_test(NAME voyabon-duel COMMAND voyabon-duel-tests)

# voyabon-replay tests (Milestone 4)
add_executable(voyabon-replay-tests
    replay_test.cpp
)

target_link_libraries(voyabon-replay-tests PRIVATE voyabon-replay GTest::gtest_main)

add_test(NAME voyabon-replay COMMAND voyabon-replay-tests)

# Headless deck analysis and balance reports (post-v1.0 Phase 4, P4.1/P4.2).
add_executable(voyabon-balance-tests
    balance_deck_test.cpp
    balance_report_test.cpp
    balance_matchup_test.cpp
)

target_link_libraries(voyabon-balance-tests PRIVATE voyabon-balance GTest::gtest_main)

add_test(NAME voyabon-balance COMMAND voyabon-balance-tests)

# Encrypted object-store primitives (post-v1.0 Phase 6 foundation).
if(VOYABON_BUILD_VAULT)
add_executable(voyabon-vault-tests
    vault_test.cpp
)

target_link_libraries(voyabon-vault-tests PRIVATE voyabon-vault voyabon-platform GTest::gtest_main)
if(WIN32)
    target_link_libraries(voyabon-vault-tests PRIVATE advapi32)
endif()

add_test(NAME voyabon-vault COMMAND voyabon-vault-tests)
endif()

# voyabon-dsl tests (Milestone 6b)
add_executable(voyabon-dsl-tests
    dsl_test.cpp
)

target_link_libraries(voyabon-dsl-tests PRIVATE voyabon-dsl GTest::gtest_main)

add_test(NAME voyabon-dsl COMMAND voyabon-dsl-tests)

# Card DSL language server tests (P5.4).
add_executable(voyabon-lsp-tests
    lsp_test.cpp
)

target_link_libraries(voyabon-lsp-tests PRIVATE voyabon-lsp GTest::gtest_main)

add_test(NAME voyabon-lsp COMMAND voyabon-lsp-tests)

# End-to-end stdio gate for `voyabon lsp`: framing, initialize, didOpen,
# hover, shutdown/exit through the real CLI adapter.
if(VOYABON_BUILD_CLI)
add_test(NAME voyabon-lsp-stdio
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/lsp_stdio.cmake")
set_tests_properties(voyabon-lsp-stdio PROPERTIES
    TIMEOUT 60
    ENVIRONMENT "LSP_BIN=$<TARGET_FILE:voyabon-cli>;LSP_PROJECT=${CMAKE_SOURCE_DIR}/projects/cardforge")
endif()

# Agent Skills discovery/parsing/validation (P5.5).
add_executable(voyabon-skills-tests
    skills_test.cpp
)

target_compile_definitions(voyabon-skills-tests PRIVATE
    VOYABON_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(voyabon-skills-tests PRIVATE voyabon-skills GTest::gtest_main)

add_test(NAME voyabon-skills COMMAND voyabon-skills-tests)

# Transcript-based agent evals (P5.5): schema validity, tool selection,
# required tools, check pass, budgets, skill presence, and held-out gate.
add_executable(voyabon-eval-tests
    eval_test.cpp
)

target_compile_definitions(voyabon-eval-tests PRIVATE
    VOYABON_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(voyabon-eval-tests PRIVATE voyabon-eval GTest::gtest_main)

add_test(NAME voyabon-eval COMMAND voyabon-eval-tests)

# End-to-end gate for the real CLI skills/eval adapters and shipped content.
if(VOYABON_BUILD_CLI)
add_test(NAME voyabon-skills-eval
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/skills_eval.cmake")
set(skills_eval_environment
    "SKILLS_EVAL_BIN=$<TARGET_FILE:voyabon-cli>"
    "SKILLS_EVAL_SUITE=${CMAKE_SOURCE_DIR}/evals/cardforge-baseline.json"
    "SKILLS_EVAL_PROJECT=${CMAKE_SOURCE_DIR}/projects/cardforge"
    "SKILLS_EVAL_SKILLS=${CMAKE_SOURCE_DIR}/skills")
set_tests_properties(voyabon-skills-eval PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "${skills_eval_environment}")

# Phase 10 P10.3 real-agent design -> build -> deploy acceptance transcript.
add_test(NAME voyabon-acceptance-eval
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/acceptance_eval.cmake")
set_tests_properties(voyabon-acceptance-eval PROPERTIES
    TIMEOUT 120
    ENVIRONMENT
        "ACCEPTANCE_EVAL_BIN=$<TARGET_FILE:voyabon-cli>;ACCEPTANCE_EVAL_SUITE=${CMAKE_SOURCE_DIR}/evals/design-to-deploy.json;ACCEPTANCE_EVAL_PROJECT=${CMAKE_SOURCE_DIR}/projects/cardforge;ACCEPTANCE_EVAL_SKILLS=${CMAKE_SOURCE_DIR}/skills")
endif()

# Headless Code workspace model (P5.4): project tree, DSL diagnostics, API
# explorer, simulation controls, external-editor helpers, gates, and logs.
add_executable(voyabon-code-workspace-tests
    code_workspace_test.cpp
    "${CMAKE_SOURCE_DIR}/src/gui/src/code_workspace.cpp"
)

target_include_directories(voyabon-code-workspace-tests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/gui/src")
target_link_libraries(voyabon-code-workspace-tests PRIVATE
    voyabon-api voyabon-lsp voyabon-platform GTest::gtest_main)

add_test(NAME voyabon-code-workspace COMMAND voyabon-code-workspace-tests)

# Headless AI Ops control plane (P5.5): service client status, approvals and
# structured diffs, audit tail, Agent Skills, and transcript evals.
if(VOYABON_BUILD_SERVICE)
add_executable(voyabon-ai-ops-tests
    ai_ops_test.cpp
    "${CMAKE_SOURCE_DIR}/src/gui/src/ai_ops.cpp"
)

target_include_directories(voyabon-ai-ops-tests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/gui/src")
target_link_libraries(voyabon-ai-ops-tests PRIVATE
    voyabon-service voyabon-skills voyabon-eval GTest::gtest_main)

add_test(NAME voyabon-ai-ops COMMAND voyabon-ai-ops-tests)
set_tests_properties(voyabon-ai-ops PROPERTIES TIMEOUT 120)
endif()

# DSL determinism gate (Milestone 6b) - compiles a copied CardForge project
# twice and asserts byte-identical stdout + generated cards/*.json.
if(VOYABON_BUILD_CLI)
add_test(NAME voyabon-dsl-determinism
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/dsl_determinism.cmake")
set_tests_properties(voyabon-dsl-determinism PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "DSL_BIN=$<TARGET_FILE:voyabon-cli>;DSL_PROJECT=${CMAKE_SOURCE_DIR}/projects/cardforge")
endif()

# voyabon-agent tests (Milestone 6c)
add_executable(voyabon-agent-tests
    agent_test.cpp
)

target_link_libraries(voyabon-agent-tests PRIVATE voyabon-agent GTest::gtest_main)

add_test(NAME voyabon-agent COMMAND voyabon-agent-tests)

# Check determinism gate (Milestone 6c) - copies CardForge, removes the
# generated card JSON, and runs the full build-play-read-fix loop twice:
# compile DSL -> validate -> run headless match -> structured diagnostics.
if(VOYABON_BUILD_CLI)
add_test(NAME voyabon-check-determinism
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/check_determinism.cmake")
set_tests_properties(voyabon-check-determinism PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "CHECK_BIN=$<TARGET_FILE:voyabon-cli>;CHECK_PROJECT=${CMAKE_SOURCE_DIR}/projects/cardforge")
endif()

# CLI determinism gate (Milestone 3) - runs the built binary twice per
# subcommand and asserts byte-identical output and exit code 0.
# This is the single gate before any feature work: ctest must be green.
if(VOYABON_BUILD_CLI)
add_test(NAME voyabon-cli-determinism
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/cli_determinism.cmake")
set_tests_properties(voyabon-cli-determinism PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "CLI_BIN=$<TARGET_FILE:voyabon-cli>;CLI_PROJECT=${CMAKE_SOURCE_DIR}/projects/cardforge")
endif()

# voyabon-mcp tests (Milestone 5)
add_executable(voyabon-mcp-tests
    mcp_test.cpp
)

target_link_libraries(voyabon-mcp-tests PRIVATE voyabon-mcp GTest::gtest_main)

add_test(NAME voyabon-mcp COMMAND voyabon-mcp-tests)

# CLI template adapter gate (Phase 3 completion) - create/list/get/references/
# update/delete through the machine-readable template commands.
if(VOYABON_BUILD_CLI)
add_test(NAME voyabon-cli-template
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/cli_template.cmake")
set_tests_properties(voyabon-cli-template PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "TEMPLATE_BIN=$<TARGET_FILE:voyabon-cli>")
endif()

# MCP determinism gate (Milestone 5) - runs the built voyabon-mcp twice over a
# fixed stdin script and asserts byte-identical stdout and audit log.
add_test(NAME voyabon-mcp-determinism
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/mcp_determinism.cmake")
set_tests_properties(voyabon-mcp-determinism PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "MCP_BIN=$<TARGET_FILE:voyabon-mcp-server>;MCP_PROJECT=${CMAKE_SOURCE_DIR}/projects/cardforge")

# Cross-OS determinism manifest (Phase 9 P9.8) - hashes the fixed-seed CLI,
# service manifest, MCP, and (when built) GUI smoke outputs in a per-OS
# manifest. The hosted jobs compare Linux x86_64 vs Windows x64 (cross-OS) and
# Linux x86_64 vs macOS arm64 (cross-architecture, EV-159); this ctest entry
# keeps the generator working on every platform.
if(VOYABON_BUILD_CLI)
set(_cross_os_manifest_args
    "-DCROSS_OS_CLI_BIN=$<TARGET_FILE:voyabon-cli>"
    "-DCROSS_OS_MCP_BIN=$<TARGET_FILE:voyabon-mcp-server>"
    "-DCROSS_OS_MANIFEST=${CMAKE_BINARY_DIR}/cross-os-manifest.txt"
    "-DCROSS_OS_OUTPUT_DIR=${CMAKE_BINARY_DIR}/cross-os-output")
if(VOYABON_BUILD_GUI)
    list(APPEND _cross_os_manifest_args
        "-DCROSS_OS_GUI_BIN=$<TARGET_FILE:voyabon-gui>")
endif()
add_test(NAME voyabon-cross-os-manifest
    COMMAND ${CMAKE_COMMAND} ${_cross_os_manifest_args}
        -P "${CMAKE_SOURCE_DIR}/tests/cross_os_determinism.cmake")
set_tests_properties(voyabon-cross-os-manifest PROPERTIES
    TIMEOUT 240)
endif()

# MCP transport hardening (Phase 3, EV-46) - oversized/malformed lines are
# rejected with parse errors and the server keeps serving valid messages.
add_test(NAME voyabon-mcp-transport
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/mcp_transport.cmake")
set_tests_properties(voyabon-mcp-transport PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "MCP_BIN=$<TARGET_FILE:voyabon-mcp-server>;MCP_PROJECT=${CMAKE_SOURCE_DIR}/projects/cardforge")

# Server-side code mode (P5.6): generated SDK from describe(), manifest/docs
# search, capability-bound QuickJS execution, and limits.
add_executable(voyabon-code-tests
    code_test.cpp
)

target_link_libraries(voyabon-code-tests PRIVATE
    voyabon-code voyabon-api GTest::gtest_main)

add_test(NAME voyabon-code COMMAND voyabon-code-tests)
set_tests_properties(voyabon-code PROPERTIES TIMEOUT 120)

# CLI adapter gate for code mode: deterministic SDK generation and search.
if(VOYABON_BUILD_CLI)
add_test(NAME voyabon-code-cli
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/code_cli.cmake")
set_tests_properties(voyabon-code-cli PROPERTIES
    TIMEOUT 120
    ENVIRONMENT
        "CODE_CLI_BIN=$<TARGET_FILE:voyabon-cli>;CODE_CLI_PROJECT=${CMAKE_SOURCE_DIR}/projects/cardforge")
endif()

# Authenticated local service (post-v1.0 Phase 5, P5.1/P5.2).
if(VOYABON_BUILD_SERVICE)
add_executable(voyabon-service-tests
    service_test.cpp
)

target_link_libraries(voyabon-service-tests PRIVATE voyabon-service GTest::gtest_main)
target_include_directories(voyabon-service-tests PRIVATE "${CMAKE_SOURCE_DIR}/src/service/src")

add_test(NAME voyabon-service COMMAND voyabon-service-tests)

# Service-backed JSON merge preview (Phase 7.1).
add_executable(voyabon-service-merge-tests
    service_merge_test.cpp
)

target_link_libraries(voyabon-service-merge-tests PRIVATE voyabon-service GTest::gtest_main)

add_test(NAME voyabon-service-merge COMMAND voyabon-service-merge-tests)
set_tests_properties(voyabon-service-merge PROPERTIES TIMEOUT 120)

# Binary-asset reservations (Phase 7.2).
add_executable(voyabon-asset-lock-tests
    asset_lock_test.cpp
)

target_link_libraries(voyabon-asset-lock-tests PRIVATE voyabon-service GTest::gtest_main)

add_test(NAME voyabon-asset-locks COMMAND voyabon-asset-lock-tests)
set_tests_properties(voyabon-asset-locks PROPERTIES TIMEOUT 120)

# Audit-backed document history view (Phase 7.3).
add_executable(voyabon-document-history-tests
    document_history_test.cpp
)

target_link_libraries(voyabon-document-history-tests PRIVATE voyabon-service GTest::gtest_main)

add_test(NAME voyabon-document-history COMMAND voyabon-document-history-tests)
set_tests_properties(voyabon-document-history PROPERTIES TIMEOUT 120)

# Durable asynchronous role handoffs (Phase 7.4).
add_executable(voyabon-handoff-tests
    handoff_test.cpp
)

target_link_libraries(voyabon-handoff-tests PRIVATE voyabon-service GTest::gtest_main)

add_test(NAME voyabon-handoff COMMAND voyabon-handoff-tests)
set_tests_properties(voyabon-handoff PROPERTIES TIMEOUT 120)

# CLI adapter gate for role handoffs (Phase 7.4). POSIX bash gate until the
# portable adapter harness lands with the Windows service/GUI ports.
if(UNIX AND VOYABON_BUILD_CLI)
    add_test(NAME voyabon-handoff-cli
        COMMAND bash "${CMAKE_SOURCE_DIR}/tests/handoff_cli.sh"
                "$<TARGET_FILE:voyabon-cli>"
                "$<TARGET_FILE:voyabon-service-server>"
                "${CMAKE_SOURCE_DIR}/projects/cardforge")
    set_tests_properties(voyabon-handoff-cli PROPERTIES TIMEOUT 120)
endif()

# Service-held vault key and sealed object APIs (Phase 6).
add_executable(voyabon-vault-service-tests
    vault_service_test.cpp
)

target_link_libraries(voyabon-vault-service-tests PRIVATE voyabon-service GTest::gtest_main)
target_include_directories(voyabon-vault-service-tests
    PRIVATE "${CMAKE_SOURCE_DIR}/src/service/src" "${CMAKE_SOURCE_DIR}/src/vault/include")

add_test(NAME voyabon-vault-service COMMAND voyabon-vault-service-tests)
set_tests_properties(voyabon-vault-service PROPERTIES TIMEOUT 120)

# Sealed project opt-in/migration and service working-tree behavior (Phase 6).
add_executable(voyabon-project-seal-tests
    project_seal_test.cpp
)

target_link_libraries(voyabon-project-seal-tests PRIVATE voyabon-service GTest::gtest_main)
target_include_directories(voyabon-project-seal-tests
    PRIVATE "${CMAKE_SOURCE_DIR}/src/service/src" "${CMAKE_SOURCE_DIR}/src/vault/include")

add_test(NAME voyabon-project-seal COMMAND voyabon-project-seal-tests)
set_tests_properties(voyabon-project-seal PROPERTIES TIMEOUT 180)

# Code mode over the authenticated service (P5.6): scoped host calls, audit,
# approvals for queued writes, call/time/output caps, and service-method denial.
add_executable(voyabon-service-code-tests
    service_code_test.cpp
)

target_compile_definitions(voyabon-service-code-tests PRIVATE
    VOYABON_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(voyabon-service-code-tests PRIVATE
    voyabon-service GTest::gtest_main)

add_test(NAME voyabon-service-code COMMAND voyabon-service-code-tests)
set_tests_properties(voyabon-service-code PROPERTIES TIMEOUT 120)

add_executable(voyabon-service-security-tests
    service_security_test.cpp
)

target_link_libraries(voyabon-service-security-tests PRIVATE
    voyabon-service voyabon-platform GTest::gtest_main)

add_test(NAME voyabon-service-security COMMAND voyabon-service-security-tests)

if(VOYABON_BUILD_CLI)
add_executable(voyabon-service-approval-tests
    service_approval_test.cpp
)

target_link_libraries(voyabon-service-approval-tests PRIVATE voyabon-service GTest::gtest_main)
target_include_directories(voyabon-service-approval-tests
    PRIVATE "${CMAKE_SOURCE_DIR}/src/service/src")

add_test(NAME voyabon-service-approval COMMAND voyabon-service-approval-tests)
set_tests_properties(voyabon-service-approval PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "APPROVAL_CLI_BIN=$<TARGET_FILE:voyabon-cli>")

add_test(NAME voyabon-service-cli
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/service_cli.cmake")
set_tests_properties(voyabon-service-cli PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "SERVICE_CLI_BIN=$<TARGET_FILE:voyabon-cli>")
endif()

# CLI malformed-input gate: structured JSON errors instead of uncaught aborts.
if(UNIX AND VOYABON_BUILD_CLI)
    add_test(NAME voyabon-cli-errors
        COMMAND bash "${CMAKE_SOURCE_DIR}/tests/cli_errors.sh"
                "$<TARGET_FILE:voyabon-cli>"
                "${CMAKE_SOURCE_DIR}/projects/cardforge")
    set_tests_properties(voyabon-cli-errors PROPERTIES TIMEOUT 120)
endif()

# CLI project scaffolding gate (Phase 10 P10.2): init -> validate -> check -> simulate.
if(VOYABON_BUILD_CLI)
    add_test(NAME voyabon-init-cli
        COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/init_cli.cmake")
    set_tests_properties(voyabon-init-cli PROPERTIES
        TIMEOUT 120
        ENVIRONMENT
            "INIT_CLI=$<TARGET_FILE:voyabon-cli>;INIT_WORK=${CMAKE_CURRENT_BINARY_DIR}/init-gate")
endif()

# CLI adapters for local and service-backed three-way merge previews (Phase 7.1).
if(UNIX AND VOYABON_BUILD_CLI)
    add_test(NAME voyabon-merge-cli
        COMMAND bash "${CMAKE_SOURCE_DIR}/tests/merge_cli.sh"
                "$<TARGET_FILE:voyabon-cli>"
                "$<TARGET_FILE:voyabon-service-server>"
                "${CMAKE_SOURCE_DIR}/projects/cardforge")
    set_tests_properties(voyabon-merge-cli PROPERTIES TIMEOUT 120)
endif()

# Audit-backed document history CLI adapter (Phase 7.3).
if(UNIX AND VOYABON_BUILD_CLI)
    add_test(NAME voyabon-history-cli
        COMMAND bash "${CMAKE_SOURCE_DIR}/tests/history_cli.sh"
                "$<TARGET_FILE:voyabon-cli>"
                "${CMAKE_SOURCE_DIR}/projects/cardforge")
    set_tests_properties(voyabon-history-cli PROPERTIES TIMEOUT 120)
endif()

# CLI adapters for sealed-project diff/export and project-KEK rotation.
if(UNIX AND VOYABON_BUILD_CLI)
    add_test(NAME voyabon-sealed-cli
        COMMAND bash "${CMAKE_SOURCE_DIR}/tests/sealed_cli.sh"
                "$<TARGET_FILE:voyabon-cli>"
                "$<TARGET_FILE:voyabon-service-server>"
                "${CMAKE_SOURCE_DIR}/projects/cardforge")
    set_tests_properties(voyabon-sealed-cli PROPERTIES TIMEOUT 120)
endif()

# Modern MCP 2026-07-28 over loopback Streamable HTTP (P5.3).
add_executable(voyabon-mcp-http-tests
    mcp_http_test.cpp
)

target_include_directories(voyabon-mcp-http-tests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/service/src")
target_compile_definitions(voyabon-mcp-http-tests PRIVATE
    VOYABON_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(voyabon-mcp-http-tests PRIVATE
    voyabon-service voyabon-platform voyabon-mcp GTest::gtest_main)

add_test(NAME voyabon-mcp-http COMMAND voyabon-mcp-http-tests)
set_tests_properties(voyabon-mcp-http PROPERTIES TIMEOUT 180)
endif()  # VOYABON_BUILD_SERVICE

# Performance budgets (Phase 5, EV-54) - deterministic showcase workloads with
# generous wall-clock ceilings: repeated project loads and a 64-match mass
# simulation. Runs in the normal and sanitizer gates.
add_executable(voyabon-performance-tests
    performance_test.cpp
)

target_link_libraries(voyabon-performance-tests PRIVATE voyabon-replay GTest::gtest_main)

add_test(NAME voyabon-performance COMMAND voyabon-performance-tests)
set_tests_properties(voyabon-performance PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "PERF_PROJECT=${CMAKE_SOURCE_DIR}/projects/cardforge")

# Headless 2D renderer core (Phase 8a M8.1, EV-96): draw list, camera, atlas
# metadata, sorting/culling, CPU quad batching, and NullDevice. No display or
# GPU is required, so this stays in the default headless gate.
add_executable(voyabon-render2d-tests
    render2d_test.cpp
)

target_link_libraries(voyabon-render2d-tests PRIVATE voyabon-render2d GTest::gtest_main)

add_test(NAME voyabon-render2d COMMAND voyabon-render2d-tests)

# Headless deterministic 2D runtime + snapshot/render2d bridge (Phase 8b M8b.0,
# EV-172): fixed-point trig, entity/component world, transform hierarchy,
# scene/prefab format 1 load/save/validation/expansion, input actions,
# fixed-step loop/checksum/accumulator, snapshot immutability, and DrawList
# null-device hashes. No display or GPU is required.
add_executable(voyabon-runtime-tests
    runtime_test.cpp
)

target_link_libraries(voyabon-runtime-tests PRIVATE
    voyabon-runtime-render2d voyabon-runtime voyabon-render2d GTest::gtest_main)

add_test(NAME voyabon-runtime COMMAND voyabon-runtime-tests)

# M8.5 mobile presentation core: profiles, safe-area layout, touch mapping,
# ASTC/RGBA8 policy, lifecycle state machine, and safe-area render flow.
add_executable(voyabon-mobile-tests
    mobile_test.cpp
)

target_link_libraries(voyabon-mobile-tests PRIVATE
    voyabon-platform voyabon-render2d GTest::gtest_main)

add_test(NAME voyabon-mobile COMMAND voyabon-mobile-tests)

# M8.5 Android Gradle/SDLActivity wrapper + APK packaging staging gate
# (EV-136). POSIX bash; --stage-only does not need an NDK, SDK, Java, or APK.
# Requires the SDL3 source tree, which is only fetched for SDL consumers
# (AUD-P2-02).
if(UNIX AND TARGET SDL3::SDL3)
add_test(NAME voyabon-android-packaging
    COMMAND bash "${CMAKE_SOURCE_DIR}/tests/android_packaging.sh"
            "${CMAKE_SOURCE_DIR}"
            "${sdl3_SOURCE_DIR}/android-project"
            "${CMAKE_CURRENT_BINARY_DIR}/android-packaging-gate")
set_tests_properties(voyabon-android-packaging PROPERTIES TIMEOUT 120)
endif()

# M8.2 Section E: headless Play scene producer, card plan -> DrawList adapter,
# project image asset texture cache, and read-only duel snapshot tests.
add_executable(voyabon-play-scene-tests
    play_scene_test.cpp
)

target_link_libraries(voyabon-play-scene-tests PRIVATE
    voyabon-play-scene voyabon-stb GTest::gtest_main)

add_test(NAME voyabon-play-scene COMMAND voyabon-play-scene-tests)

# M8.2 Section C: committed shader sources/artifacts must match their SHA256
# manifest (no GPU required).
add_test(NAME voyabon-render2d-shaders
    COMMAND "${CMAKE_COMMAND}"
            "-DVOYABON_SHADER_DIR=${CMAKE_SOURCE_DIR}/src/render2d/shaders"
            -P "${CMAKE_SOURCE_DIR}/cmake/verify-render2d-shaders.cmake")

# G-24 (EV-168/EV-169): binary media assets are tracked in Git LFS; verify the
# .gitattributes rules and that working-tree assets are not pointer files.
add_test(NAME voyabon-lfs-assets
    COMMAND "${CMAKE_COMMAND}"
            "-DVOYABON_SOURCE_DIR=${CMAKE_SOURCE_DIR}"
            -P "${CMAKE_SOURCE_DIR}/cmake/verify-lfs.cmake")

# M8.2 Section D: opt-in SDL_GPU scene smoke. Off by default so the headless
# ctest gate never requires Vulkan/D3D12/Metal; configure with
# -DVOYABON_RENDER2D_GPU_TESTS=ON to run it as the labeled `gpu` test.
if(VOYABON_BUILD_RENDER2D_SDLGPU AND VOYABON_RENDER2D_GPU_TESTS)
    add_test(NAME voyabon-render2d-gpu-smoke COMMAND voyabon-render2d-gpu-smoke)
    set_tests_properties(voyabon-render2d-gpu-smoke PROPERTIES LABELS gpu)
endif()

# Viewport smoke gate (M6a) - exercises the GUI binary headlessly: project load
# + validation -> duel create -> one rules-API action, no display needed.
if(VOYABON_BUILD_GUI)
add_test(NAME voyabon-gui-smoke
    COMMAND $<TARGET_FILE:voyabon-gui> ${CMAKE_SOURCE_DIR}/projects/cardforge --smoke)
endif()

# Standalone player and deterministic build/deploy packaging (Phase 10 P10.1).
if(VOYABON_BUILD_PLAYER)
add_executable(voyabon-player-tests
    player_test.cpp
)
target_compile_definitions(voyabon-player-tests PRIVATE
    VOYABON_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(voyabon-player-tests PRIVATE voyabon-player-core GTest::gtest_main)
add_test(NAME voyabon-player COMMAND voyabon-player-tests)

add_executable(voyabon-package-tests
    package_test.cpp
)
target_link_libraries(voyabon-package-tests PRIVATE
    voyabon-api voyabon-player-core voyabon-stb GTest::gtest_main)
add_test(NAME voyabon-package COMMAND voyabon-package-tests)

if(VOYABON_BUILD_CLI)
add_test(NAME voyabon-player-package
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/tests/player_package.cmake")
set_tests_properties(voyabon-player-package PROPERTIES
    TIMEOUT 120
    ENVIRONMENT
        "PLAYER_PACKAGE_CLI=$<TARGET_FILE:voyabon-cli>;PLAYER_PACKAGE_PLAYER=$<TARGET_FILE:voyabon-player>;PLAYER_PACKAGE_PROJECT=${CMAKE_SOURCE_DIR}/projects/cardforge;PLAYER_PACKAGE_WORK=${CMAKE_CURRENT_BINARY_DIR}/player-package-gate")
endif()
endif()

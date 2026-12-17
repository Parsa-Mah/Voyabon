# End-to-end player package gate (Phase 10 P10.1).
#
# Copies the showcase project into an isolated work directory, runs
# `voyabon build`, checks the deterministic manifest, runs the packaged player
# in fixed-seed smoke mode, compares its checksum with `voyabon simulate`,
# checks project documents are untouched, and exercises missing-duel and
# missing-asset structured errors.
#
# Required environment variables:
#   PLAYER_PACKAGE_CLI      absolute path to the built voyabon CLI
#   PLAYER_PACKAGE_PLAYER   absolute path to the built voyabon-player binary
#   PLAYER_PACKAGE_PROJECT  absolute path to the CardForge project
#   PLAYER_PACKAGE_WORK     writable scratch directory

set(cli "$ENV{PLAYER_PACKAGE_CLI}")
set(player "$ENV{PLAYER_PACKAGE_PLAYER}")
set(sourceProject "$ENV{PLAYER_PACKAGE_PROJECT}")
set(work "$ENV{PLAYER_PACKAGE_WORK}")

if(cli STREQUAL "" OR player STREQUAL "" OR sourceProject STREQUAL "" OR work STREQUAL "")
    message(FATAL_ERROR "PLAYER_PACKAGE_CLI/PLAYER_PACKAGE_PLAYER/PLAYER_PACKAGE_PROJECT/PLAYER_PACKAGE_WORK are required")
endif()
foreach(path IN ITEMS "${cli}" "${player}")
    if(NOT EXISTS "${path}")
        message(FATAL_ERROR "required binary not found: ${path}")
    endif()
endforeach()
if(NOT EXISTS "${sourceProject}")
    message(FATAL_ERROR "source project not found: ${sourceProject}")
endif()

file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")

function(hash_tree root outVar)
    file(GLOB_RECURSE files RELATIVE "${root}" "${root}/*")
    list(SORT files)
    set(manifest "")
    foreach(relative IN LISTS files)
        if(IS_DIRECTORY "${root}/${relative}")
            continue()
        endif()
        file(SHA256 "${root}/${relative}" digest)
        string(APPEND manifest "${relative} ${digest}\n")
    endforeach()
    set(${outVar} "${manifest}" PARENT_SCOPE)
endfunction()

set(projectDir "${work}/cardforge")
file(COPY "${sourceProject}/" DESTINATION "${projectDir}")
hash_tree("${projectDir}" beforeTree)

# Build the package with the CLI default output root (cwd/build/<project>/).
execute_process(
    COMMAND "${cli}" build "${projectDir}" --player "${player}"
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE buildResult
    OUTPUT_VARIABLE buildOutput
    ERROR_VARIABLE buildError)
if(NOT buildResult EQUAL 0)
    message(FATAL_ERROR "voyabon build failed (${buildResult}):\n${buildError}\n${buildOutput}")
endif()
string(JSON buildValid GET "${buildOutput}" valid)
if(NOT buildValid)
    message(FATAL_ERROR "voyabon build did not report valid: ${buildOutput}")
endif()

get_filename_component(playerName "${player}" NAME)
set(packageDir "${work}/build/cardforge")
set(manifestFile "${packageDir}/build-manifest.json")
if(NOT EXISTS "${manifestFile}")
    message(FATAL_ERROR "missing package manifest: ${manifestFile}")
endif()
if(NOT EXISTS "${packageDir}/project/project.json")
    message(FATAL_ERROR "package is missing project documents")
endif()
if(NOT EXISTS "${packageDir}/project/duel.json")
    message(FATAL_ERROR "package is missing duel.json")
endif()
if(NOT EXISTS "${packageDir}/bin/${playerName}")
    message(FATAL_ERROR "package is missing bin/${playerName}")
endif()
if(EXISTS "${packageDir}/project/.voyabon")
    message(FATAL_ERROR "package must not include .voyabon service state")
endif()

file(READ "${manifestFile}" manifestText)
set(manifestJson "${manifestText}")
string(TOLOWER "${manifestText}" manifestLower)
foreach(forbidden timestamp created_at generated_at)
    string(FIND "${manifestLower}" "${forbidden}" forbiddenPos)
    if(NOT forbiddenPos EQUAL -1)
        message(FATAL_ERROR "manifest contains forbidden wall-clock field '${forbidden}':\n${manifestText}")
    endif()
endforeach()
string(JSON manifestVersion GET "${manifestJson}" format_version)
if(NOT manifestVersion EQUAL 1)
    message(FATAL_ERROR "unexpected manifest format_version: ${manifestVersion}")
endif()
string(JSON engineVersion GET "${manifestJson}" engine_version)
if(engineVersion STREQUAL "")
    message(FATAL_ERROR "manifest has no engine_version")
endif()
string(JSON projectName GET "${manifestJson}" project name)
if(NOT projectName STREQUAL "CardForge")
    message(FATAL_ERROR "unexpected manifest project name: ${projectName}")
endif()
string(JSON contentHash GET "${manifestJson}" project content_hash)
string(LENGTH "${contentHash}" contentHashLength)
if(NOT contentHash MATCHES "^0x[0-9a-f]+$" OR NOT contentHashLength EQUAL 18)
    message(FATAL_ERROR "unexpected project content hash: ${contentHash}")
endif()
string(JSON targetPlatform GET "${manifestJson}" target platform)
string(JSON targetArch GET "${manifestJson}" target arch)
if(targetPlatform STREQUAL "" OR targetArch STREQUAL "")
    message(FATAL_ERROR "manifest has no target platform/arch")
endif()
string(JSON manifestSeed GET "${manifestJson}" duel seed_hash)
string(JSON manifestHp GET "${manifestJson}" duel config hp)
if(NOT manifestHp EQUAL 20)
    message(FATAL_ERROR "manifest config hp mismatch: ${manifestHp}")
endif()
string(JSON layoutPlayer GET "${manifestJson}" layout player)
if(NOT layoutPlayer STREQUAL "bin/${playerName}")
    message(FATAL_ERROR "unexpected manifest layout.player: ${layoutPlayer}")
endif()
string(JSON layoutProject GET "${manifestJson}" layout project)
if(NOT layoutProject STREQUAL "project")
    message(FATAL_ERROR "unexpected manifest layout.project: ${layoutProject}")
endif()

# Fixed-seed CLI simulation checksum vs the packaged player smoke checksum.
execute_process(
    COMMAND "${cli}" simulate "${projectDir}" --matches 1 --jobs 1
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE simResult
    OUTPUT_VARIABLE simOutput
    ERROR_VARIABLE simError)
if(NOT simResult EQUAL 0)
    message(FATAL_ERROR "voyabon simulate failed (${simResult}):\n${simError}\n${simOutput}")
endif()
string(JSON expectedChecksum GET "${simOutput}" match_checksums 0)
string(JSON expectedActions GET "${simOutput}" total_actions)

execute_process(
    COMMAND "${packageDir}/bin/${playerName}" "${packageDir}" --smoke
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE playerResult
    OUTPUT_VARIABLE playerOutput
    ERROR_VARIABLE playerError)
if(NOT playerResult EQUAL 0)
    message(FATAL_ERROR "packaged player --smoke failed (${playerResult}):\n${playerError}\n${playerOutput}")
endif()
string(JSON playerOk GET "${playerOutput}" ok)
string(JSON playerValid GET "${playerOutput}" valid)
string(JSON playerChecksum GET "${playerOutput}" match_checksum_decimal)
string(JSON playerSeed GET "${playerOutput}" seed_hash)
string(JSON playerActions GET "${playerOutput}" total_actions)
if(NOT playerOk OR NOT playerValid)
    message(FATAL_ERROR "packaged player smoke failed: ${playerOutput}")
endif()
if(NOT playerChecksum STREQUAL expectedChecksum)
    message(FATAL_ERROR
        "player checksum ${playerChecksum} != CLI simulation checksum ${expectedChecksum}\n${playerOutput}")
endif()
if(NOT playerSeed STREQUAL manifestSeed)
    message(FATAL_ERROR "player seed ${playerSeed} != manifest seed ${manifestSeed}")
endif()
if(NOT playerActions STREQUAL expectedActions)
    message(FATAL_ERROR "player total_actions ${playerActions} != CLI simulation ${expectedActions}")
endif()

# Packaging must not edit project documents or leave output outside build/.
hash_tree("${projectDir}" afterTree)
if(NOT beforeTree STREQUAL afterTree)
    message(FATAL_ERROR "packaging modified project documents")
endif()
foreach(entry IN ITEMS cardforge build)
    if(NOT EXISTS "${work}/${entry}")
        message(FATAL_ERROR "unexpected missing work entry: ${entry}")
    endif()
endforeach()

# Missing duel => structured missing-duel-config from both player and build.
set(noDuel "${work}/no-duel")
file(COPY "${sourceProject}/" DESTINATION "${noDuel}")
file(REMOVE "${noDuel}/duel.json")
execute_process(
    COMMAND "${player}" "${noDuel}" --smoke
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE noDuelResult
    OUTPUT_VARIABLE noDuelOutput
    ERROR_VARIABLE noDuelError)
if(noDuelResult EQUAL 0)
    message(FATAL_ERROR "player accepted a project without duel.json:\n${noDuelOutput}")
endif()
string(FIND "${noDuelOutput}" "\"code\": \"missing-duel-config\"" noDuelPos)
if(noDuelPos EQUAL -1)
    message(FATAL_ERROR "player missing-duel error is not structured:\n${noDuelOutput}")
endif()
execute_process(
    COMMAND "${cli}" build "${noDuel}" --player "${player}"
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE noDuelBuildResult
    OUTPUT_VARIABLE noDuelBuildOutput
    ERROR_VARIABLE noDuelBuildError)
if(noDuelBuildResult EQUAL 0)
    message(FATAL_ERROR "voyabon build accepted a project without duel.json:\n${noDuelBuildOutput}")
endif()
string(FIND "${noDuelBuildOutput}" "\"code\": \"missing-duel-config\"" noDuelBuildPos)
if(noDuelBuildPos EQUAL -1)
    message(FATAL_ERROR "build missing-duel error is not structured:\n${noDuelBuildOutput}")
endif()

# Missing referenced asset => structured missing-asset error.
set(noAsset "${work}/no-asset")
file(COPY "${sourceProject}/" DESTINATION "${noAsset}")
file(WRITE "${noAsset}/cards/spark.json"
    "{\"id\":\"spark\",\"name\":\"Spark\",\"cost\":1,\"effects\":[{\"type\":\"damage\",\"payload\":{\"amount\":2}}],\"visual\":{\"art\":\"ghost\"}}\n")
execute_process(
    COMMAND "${player}" "${noAsset}" --smoke
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE noAssetResult
    OUTPUT_VARIABLE noAssetOutput
    ERROR_VARIABLE noAssetError)
if(noAssetResult EQUAL 0)
    message(FATAL_ERROR "player accepted a project with a missing asset:\n${noAssetOutput}")
endif()
string(FIND "${noAssetOutput}" "\"code\": \"missing-asset\"" noAssetPos)
if(noAssetPos EQUAL -1)
    message(FATAL_ERROR "player missing-asset error is not structured:\n${noAssetOutput}")
endif()
execute_process(
    COMMAND "${cli}" build "${noAsset}" --player "${player}"
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE noAssetBuildResult
    OUTPUT_VARIABLE noAssetBuildOutput
    ERROR_VARIABLE noAssetBuildError)
if(noAssetBuildResult EQUAL 0)
    message(FATAL_ERROR "voyabon build accepted a project with a missing asset:\n${noAssetBuildOutput}")
endif()
string(FIND "${noAssetBuildOutput}" "\"code\": \"missing-asset\"" noAssetBuildPos)
if(noAssetBuildPos EQUAL -1)
    message(FATAL_ERROR "build missing-asset error is not structured:\n${noAssetBuildOutput}")
endif()

message(STATUS "PLAYER PACKAGE GATE PASS: ${packageDir} (checksum ${playerChecksum})")

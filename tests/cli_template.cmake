# CLI card-template coverage (Phase 3 completion).
#
# Exercises the template adapter end-to-end against an isolated synthetic
# project: create from a file, list, get, references, update, and delete.
# The command output must remain machine-readable JSON with "valid": true.

set(binary "$ENV{TEMPLATE_BIN}")
if(NOT binary OR NOT EXISTS "${binary}")
    message(FATAL_ERROR "TEMPLATE_BIN is not set or does not exist: ${binary}")
endif()

set(work "${CMAKE_CURRENT_BINARY_DIR}/template-cli-gate")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}/cards" "${work}/decks")

file(WRITE "${work}/project.json" "{\"name\":\"TemplateCli\",\"version\":\"0.1.0\"}\n")
file(WRITE "${work}/match_config.json" "{\"players\":2,\"max_ticks\":32}\n")
file(WRITE "${work}/cards/spark.json"
    "{\"id\":\"spark\",\"name\":\"Spark\",\"cost\":1,\"effects\":[]}\n")
file(WRITE "${work}/decks/aggro.json"
    "{\"id\":\"aggro\",\"cards\":[{\"card\":\"spark\",\"quantity\":4}]}\n")

set(templateFile "${work}/incoming-template.json")
file(WRITE "${templateFile}" [=[
{
  "id": "standard",
  "name": "Standard",
  "canvas": { "width": 400, "height": 560 },
  "background": "#101820",
  "layers": [
    {
      "id": "title",
      "kind": "title",
      "rect": { "x": 16, "y": 24, "width": 368, "height": 48 },
      "font_size": 28,
      "color": "#ffffff"
    }
  ]
}
]=])

function(run_cli)
    execute_process(
        COMMAND "${binary}" ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "voyabon ${ARGN} exited ${result}: ${error}\n${output}")
    endif()
    if(NOT output MATCHES "\"valid\": true")
        message(FATAL_ERROR "voyabon ${ARGN} did not report valid: true:\n${output}")
    endif()
    set(LAST_OUTPUT "${output}" PARENT_SCOPE)
endfunction()

run_cli(template create "${work}" --file "${templateFile}")
if(NOT LAST_OUTPUT MATCHES "\"id\": \"standard\"")
    message(FATAL_ERROR "created template id missing:\n${LAST_OUTPUT}")
endif()

run_cli(template list "${work}")
if(NOT LAST_OUTPUT MATCHES "standard")
    message(FATAL_ERROR "template list is missing standard:\n${LAST_OUTPUT}")
endif()

run_cli(template get "${work}" --id standard)
if(NOT LAST_OUTPUT MATCHES "0x[0-9a-f]+")
    message(FATAL_ERROR "template get is missing an etag:\n${LAST_OUTPUT}")
endif()

run_cli(template references "${work}" --id standard)
if(NOT LAST_OUTPUT MATCHES "\"references\": \\[\\]")
    message(FATAL_ERROR "unexpected references:\n${LAST_OUTPUT}")
endif()

file(READ "${templateFile}" templateText)
string(REPLACE "\"name\": \"Standard\"" "\"name\": \"Standard Prime\"" templateText "${templateText}")
file(WRITE "${templateFile}" "${templateText}")
run_cli(template update "${work}" --file "${templateFile}")
if(NOT LAST_OUTPUT MATCHES "Standard Prime")
    message(FATAL_ERROR "template update did not persist the name:\n${LAST_OUTPUT}")
endif()

run_cli(template delete "${work}" --id standard)
if(EXISTS "${work}/templates/standard.json")
    message(FATAL_ERROR "template delete left templates/standard.json behind")
endif()

run_cli(template list "${work}")
if(NOT LAST_OUTPUT MATCHES "\"templates\": \\[\\]")
    message(FATAL_ERROR "template list is not empty after delete:\n${LAST_OUTPUT}")
endif()

message(STATUS "CLI template gate PASS: create/list/get/references/update/delete")

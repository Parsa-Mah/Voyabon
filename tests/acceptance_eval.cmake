# Real-agent design -> build -> deploy acceptance transcript gate (Phase 10 P10.3).
#
# Validates the recorded real-model transcript in evals/ against the MCP tool
# schemas and required-tool/check/budget gates, then checks the recorded
# deploy evidence: no direct project-file edits and a successful packaged
# player --smoke run. The actual build/player smoke is exercised by the
# player/package gates; this gate binds the recorded acceptance run to it.
set(ACCEPTANCE_EVAL_BIN "$ENV{ACCEPTANCE_EVAL_BIN}")
set(ACCEPTANCE_EVAL_SUITE "$ENV{ACCEPTANCE_EVAL_SUITE}")
set(ACCEPTANCE_EVAL_PROJECT "$ENV{ACCEPTANCE_EVAL_PROJECT}")
set(ACCEPTANCE_EVAL_SKILLS "$ENV{ACCEPTANCE_EVAL_SKILLS}")

if(NOT ACCEPTANCE_EVAL_BIN OR NOT ACCEPTANCE_EVAL_SUITE OR
   NOT ACCEPTANCE_EVAL_PROJECT OR NOT ACCEPTANCE_EVAL_SKILLS)
    message(FATAL_ERROR "acceptance eval gate is missing required environment variables")
endif()
if(NOT EXISTS "${ACCEPTANCE_EVAL_SUITE}")
    message(FATAL_ERROR "acceptance eval suite not found: ${ACCEPTANCE_EVAL_SUITE}")
endif()

get_filename_component(suite_directory "${ACCEPTANCE_EVAL_SUITE}" DIRECTORY)
file(READ "${ACCEPTANCE_EVAL_SUITE}" suite_json)
string(JSON transcript_directory GET "${suite_json}" transcripts)
string(JSON task_id GET "${suite_json}" tasks 0 id)
set(transcript_path "${suite_directory}/${transcript_directory}/${task_id}.json")
if(NOT EXISTS "${transcript_path}")
    message(FATAL_ERROR "acceptance transcript not found: ${transcript_path}")
endif()

execute_process(
    COMMAND "${ACCEPTANCE_EVAL_BIN}" eval run "${ACCEPTANCE_EVAL_SUITE}"
            --transcripts "${suite_directory}/${transcript_directory}"
            --project "${ACCEPTANCE_EVAL_PROJECT}"
            --skills-root "${ACCEPTANCE_EVAL_SKILLS}"
    RESULT_VARIABLE eval_result
    OUTPUT_VARIABLE eval_output
    ERROR_VARIABLE eval_error)
if(NOT eval_result EQUAL 0)
    message(FATAL_ERROR "acceptance eval run failed (${eval_result}):\n${eval_error}\n${eval_output}")
endif()
string(JSON eval_ok GET "${eval_output}" ok)
string(JSON eval_passed GET "${eval_output}" passed)
if(NOT eval_ok OR NOT eval_passed EQUAL 1)
    message(FATAL_ERROR "acceptance eval did not pass the ${task_id} task:\n${eval_output}")
endif()

file(READ "${transcript_path}" transcript_json)
string(JSON recorded_model GET "${transcript_json}" model)
string(JSON player_smoke_ok GET "${transcript_json}" run player_smoke ok)
string(JSON player_smoke_valid GET "${transcript_json}" run player_smoke valid)
string(JSON direct_project_file_edits GET "${transcript_json}" run direct_project_file_edits)
string(JSON run_failure_count LENGTH "${transcript_json}" run failures)
if(recorded_model STREQUAL "")
    message(FATAL_ERROR "acceptance transcript does not record the model")
endif()
if(NOT player_smoke_ok OR NOT player_smoke_valid)
    message(FATAL_ERROR "acceptance transcript does not record a successful player --smoke run")
endif()
if(direct_project_file_edits)
    message(FATAL_ERROR "acceptance transcript records direct project-file edits outside the API")
endif()

message(STATUS "design-to-deploy acceptance transcript verified (${recorded_model}, ${run_failure_count} recorded non-fatal failures)")

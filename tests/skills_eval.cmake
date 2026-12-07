# End-to-end skills/eval gate (P5.5). Runs the real CLI adapter against the
# shipped skills and transcript suite.
set(SKILLS_EVAL_BIN "$ENV{SKILLS_EVAL_BIN}")
set(SKILLS_EVAL_SUITE "$ENV{SKILLS_EVAL_SUITE}")
set(SKILLS_EVAL_PROJECT "$ENV{SKILLS_EVAL_PROJECT}")
set(SKILLS_EVAL_SKILLS "$ENV{SKILLS_EVAL_SKILLS}")

if(NOT SKILLS_EVAL_BIN OR NOT SKILLS_EVAL_SUITE OR
   NOT SKILLS_EVAL_PROJECT OR NOT SKILLS_EVAL_SKILLS)
    message(FATAL_ERROR "skills/eval gate is missing required environment variables")
endif()

execute_process(
    COMMAND "${SKILLS_EVAL_BIN}" skills validate --root "${SKILLS_EVAL_SKILLS}"
    RESULT_VARIABLE validate_result
    OUTPUT_VARIABLE validate_output
    ERROR_VARIABLE validate_error)
if(NOT validate_result EQUAL 0)
    message(FATAL_ERROR "skills validate failed (${validate_result}):\n${validate_error}\n"
            "${validate_output}")
endif()
string(FIND "${validate_output}" "\"valid\": true" valid_position)
if(valid_position EQUAL -1)
    message(FATAL_ERROR "skills validate did not report valid=true:\n${validate_output}")
endif()
string(FIND "${validate_output}" "\"total\": 5" total_position)
if(total_position EQUAL -1)
    message(FATAL_ERROR "expected five shipped skills:\n${validate_output}")
endif()

execute_process(
    COMMAND "${SKILLS_EVAL_BIN}" skills get card-design --root "${SKILLS_EVAL_SKILLS}"
    RESULT_VARIABLE get_result
    OUTPUT_VARIABLE get_output
    ERROR_VARIABLE get_error)
if(NOT get_result EQUAL 0)
    message(FATAL_ERROR "skills get failed (${get_result}):\n${get_error}\n${get_output}")
endif()
string(FIND "${get_output}" "Hard constraints" body_position)
if(body_position EQUAL -1)
    message(FATAL_ERROR "skills get did not return the card-design body:\n${get_output}")
endif()

get_filename_component(suite_directory "${SKILLS_EVAL_SUITE}" DIRECTORY)
execute_process(
    COMMAND "${SKILLS_EVAL_BIN}" eval run "${SKILLS_EVAL_SUITE}"
            --transcripts "${suite_directory}/transcripts"
            --project "${SKILLS_EVAL_PROJECT}"
            --skills-root "${SKILLS_EVAL_SKILLS}"
    RESULT_VARIABLE eval_result
    OUTPUT_VARIABLE eval_output
    ERROR_VARIABLE eval_error)
if(NOT eval_result EQUAL 0)
    message(FATAL_ERROR "eval run failed (${eval_result}):\n${eval_error}\n${eval_output}")
endif()
string(FIND "${eval_output}" "\"ok\": true" ok_position)
if(ok_position EQUAL -1)
    message(FATAL_ERROR "eval did not report ok=true:\n${eval_output}")
endif()
string(FIND "${eval_output}" "\"held_out_ok\": true" held_out_position)
if(held_out_position EQUAL -1)
    message(FATAL_ERROR "eval did not report held_out_ok=true:\n${eval_output}")
endif()

message(STATUS "skills and evals verified")

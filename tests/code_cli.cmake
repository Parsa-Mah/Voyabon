# CLI adapter gate for code mode (P5.6): the generated SDK and manifest/docs
# search are deterministic and machine-readable. Execution itself is gated by
# the service tests (scope, approval, timeout, and call caps).
set(binary "$ENV{CODE_CLI_BIN}")
if(NOT binary OR NOT EXISTS "${binary}")
    message(FATAL_ERROR "CODE_CLI_BIN is not set or does not exist: ${binary}")
endif()
set(project "$ENV{CODE_CLI_PROJECT}")
if(NOT project OR NOT IS_DIRECTORY "${project}")
    message(FATAL_ERROR "CODE_CLI_PROJECT is not set or is not a directory: ${project}")
endif()

execute_process(
    COMMAND "${binary}" code sdk --format js
    RESULT_VARIABLE sdkResult1
    OUTPUT_VARIABLE sdkOutput1
    ERROR_VARIABLE sdkError1)
execute_process(
    COMMAND "${binary}" code sdk --format js
    RESULT_VARIABLE sdkResult2
    OUTPUT_VARIABLE sdkOutput2
    ERROR_VARIABLE sdkError2)
if(NOT sdkResult1 EQUAL 0 OR NOT sdkResult2 EQUAL 0)
    message(FATAL_ERROR "code sdk failed: ${sdkError1}${sdkError2}")
endif()
if(NOT sdkOutput1 STREQUAL sdkOutput2)
    message(FATAL_ERROR "code sdk output is not deterministic")
endif()
string(FIND "${sdkOutput1}" "voyabon.card.list = function" listPosition)
string(FIND "${sdkOutput1}" "__voyabon_host" hostPosition)
if(listPosition EQUAL -1 OR hostPosition EQUAL -1)
    message(FATAL_ERROR "generated SDK is missing expected bindings")
endif()

execute_process(
    COMMAND "${binary}" code sdk --format ts
    RESULT_VARIABLE tsResult
    OUTPUT_VARIABLE tsOutput
    ERROR_VARIABLE tsError)
if(NOT tsResult EQUAL 0)
    message(FATAL_ERROR "code sdk --format ts failed: ${tsError}")
endif()
string(FIND "${tsOutput}" "export interface VoyabonSdk" interfacePosition)
if(interfacePosition EQUAL -1)
    message(FATAL_ERROR "generated TypeScript declarations are missing the SDK interface")
endif()

execute_process(
    COMMAND "${binary}" code search "${project}" --query "card.list" --kinds methods
            --limit 3
    RESULT_VARIABLE searchResult1
    OUTPUT_VARIABLE searchOutput1
    ERROR_VARIABLE searchError1)
execute_process(
    COMMAND "${binary}" code search "${project}" --query "card.list" --kinds methods
            --limit 3
    RESULT_VARIABLE searchResult2
    OUTPUT_VARIABLE searchOutput2
    ERROR_VARIABLE searchError2)
if(NOT searchResult1 EQUAL 0 OR NOT searchResult2 EQUAL 0)
    message(FATAL_ERROR "code search failed: ${searchError1}${searchError2}")
endif()
if(NOT searchOutput1 STREQUAL searchOutput2)
    message(FATAL_ERROR "code search output is not deterministic")
endif()
string(FIND "${searchOutput1}" "\"name\": \"card.list\"" namePosition)
string(FIND "${searchOutput1}" "\"valid\": true" validPosition)
if(namePosition EQUAL -1 OR validPosition EQUAL -1)
    message(FATAL_ERROR "code search did not return the expected method")
endif()

execute_process(
    COMMAND "${binary}" code search "${project}" --query "card" --kinds docs --limit 3
    RESULT_VARIABLE docsResult
    OUTPUT_VARIABLE docsOutput
    ERROR_VARIABLE docsError)
if(NOT docsResult EQUAL 0)
    message(FATAL_ERROR "code search docs failed: ${docsError}")
endif()
string(FIND "${docsOutput}" "\"kind\": \"docs\"" docsPosition)
if(docsPosition EQUAL -1)
    message(FATAL_ERROR "code search did not search the repository docs: ${docsOutput}")
endif()

message(STATUS "code CLI gate PASS: sdk/search deterministic, docs discoverable")

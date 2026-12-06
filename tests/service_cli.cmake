# CLI adapter gate for the P5.1 token and service commands.
# Creates an artist token, checks list redaction and determinism, revokes it,
# and verifies the local socket/manifest commands are byte-stable.

set(binary "$ENV{SERVICE_CLI_BIN}")
if(NOT binary OR NOT EXISTS "${binary}")
    message(FATAL_ERROR "SERVICE_CLI_BIN is not set or does not exist: ${binary}")
endif()

set(root "${CMAKE_CURRENT_BINARY_DIR}/service-cli")
file(REMOVE_RECURSE "${root}")
file(MAKE_DIRECTORY "${root}/project")
set(project "${root}/project")
set(state "${root}/state")

execute_process(
    COMMAND "${binary}" token create "${project}" --name reader --role artist --state-dir "${state}"
    RESULT_VARIABLE createResult
    OUTPUT_VARIABLE createOutput
    ERROR_VARIABLE createError)
if(NOT createResult EQUAL 0)
    message(FATAL_ERROR "token create failed (${createResult}): ${createError}\n${createOutput}")
endif()
string(JSON secret GET "${createOutput}" token secret)
string(JSON tokenId GET "${createOutput}" token id)
string(JSON scopes GET "${createOutput}" token scopes)
if(NOT secret MATCHES "^vbt_[0-9a-f]+$")
    message(FATAL_ERROR "token secret has an unexpected shape: ${secret}")
endif()
if(NOT tokenId MATCHES "^tok_[0-9a-f]+$")
    message(FATAL_ERROR "token id has an unexpected shape: ${tokenId}")
endif()
string(FIND "${scopes}" "\"read\"" readScopePosition)
string(FIND "${scopes}" "\"write\"" writeScopePosition)
if(readScopePosition EQUAL -1 OR writeScopePosition EQUAL -1)
    message(FATAL_ERROR "artist scopes are unexpected: ${scopes}")
endif()

execute_process(
    COMMAND "${binary}" token list "${project}" --state-dir "${state}"
    RESULT_VARIABLE listResult1
    OUTPUT_VARIABLE listOutput1
    ERROR_VARIABLE listError1)
execute_process(
    COMMAND "${binary}" token list "${project}" --state-dir "${state}"
    RESULT_VARIABLE listResult2
    OUTPUT_VARIABLE listOutput2
    ERROR_VARIABLE listError2)
if(NOT listResult1 EQUAL 0 OR NOT listResult2 EQUAL 0)
    message(FATAL_ERROR "token list failed: ${listError1}${listError2}")
endif()
if(NOT listOutput1 STREQUAL listOutput2)
    message(FATAL_ERROR "token list output is not deterministic")
endif()
string(FIND "${listOutput1}" "${secret}" secretPosition)
if(NOT secretPosition EQUAL -1)
    message(FATAL_ERROR "token list leaked the secret")
endif()
string(FIND "${listOutput1}" "\"id\": \"${tokenId}\"" idPosition)
if(idPosition EQUAL -1)
    message(FATAL_ERROR "token list is missing the created token id")
endif()

execute_process(
    COMMAND "${binary}" token revoke "${project}" --id "${tokenId}" --state-dir "${state}"
    RESULT_VARIABLE revokeResult
    OUTPUT_VARIABLE revokeOutput
    ERROR_VARIABLE revokeError)
if(NOT revokeResult EQUAL 0)
    message(FATAL_ERROR "token revoke failed: ${revokeError}\n${revokeOutput}")
endif()
execute_process(
    COMMAND "${binary}" token list "${project}" --state-dir "${state}"
    RESULT_VARIABLE afterRevokeResult
    OUTPUT_VARIABLE afterRevokeOutput
    ERROR_VARIABLE afterRevokeError)
if(NOT afterRevokeResult EQUAL 0)
    message(FATAL_ERROR "token list after revoke failed: ${afterRevokeError}")
endif()
string(FIND "${afterRevokeOutput}" "\"revoked\": true" revokedPosition)
if(revokedPosition EQUAL -1)
    message(FATAL_ERROR "token list did not report the revoked token")
endif()

execute_process(
    COMMAND "${binary}" service socket "${project}"
    RESULT_VARIABLE socketResult1
    OUTPUT_VARIABLE socketOutput1
    ERROR_VARIABLE socketError1)
execute_process(
    COMMAND "${binary}" service socket "${project}"
    RESULT_VARIABLE socketResult2
    OUTPUT_VARIABLE socketOutput2
    ERROR_VARIABLE socketError2)
if(NOT socketResult1 EQUAL 0 OR NOT socketResult2 EQUAL 0)
    message(FATAL_ERROR "service socket failed: ${socketError1}${socketError2}")
endif()
if(NOT socketOutput1 STREQUAL socketOutput2)
    message(FATAL_ERROR "service socket output is not deterministic")
endif()

execute_process(
    COMMAND "${binary}" service manifest
    RESULT_VARIABLE manifestResult1
    OUTPUT_VARIABLE manifestOutput1
    ERROR_VARIABLE manifestError1)
execute_process(
    COMMAND "${binary}" service manifest
    RESULT_VARIABLE manifestResult2
    OUTPUT_VARIABLE manifestOutput2
    ERROR_VARIABLE manifestError2)
if(NOT manifestResult1 EQUAL 0 OR NOT manifestResult2 EQUAL 0)
    message(FATAL_ERROR "service manifest failed: ${manifestError1}${manifestError2}")
endif()
if(NOT manifestOutput1 STREQUAL manifestOutput2)
    message(FATAL_ERROR "service manifest output is not deterministic")
endif()
string(FIND "${manifestOutput1}" "\"card.list\"" cardListPosition)
string(FIND "${manifestOutput1}" "\"service.hello\"" helloPosition)
if(cardListPosition EQUAL -1 OR helloPosition EQUAL -1)
    message(FATAL_ERROR "service manifest is missing expected methods")
endif()

file(REMOVE_RECURSE "${root}")
message(STATUS "service CLI gate PASS: create/list/redact/revoke/socket/manifest deterministic")

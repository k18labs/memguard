execute_process(
    COMMAND "${MEMGUARD_FIXTURE}" --expect-access-fault
    TIMEOUT 10
    RESULT_VARIABLE direct_status
    ERROR_VARIABLE direct_error
)
if(direct_status STREQUAL "0" OR direct_status MATCHES "timeout|timed out")
    message(FATAL_ERROR "direct access fault did not terminate: status=${direct_status} stderr=${direct_error}")
endif()
string(FIND "${direct_error}" "MEMGUARD_FAULT: MEMORY_FAULT suspected" direct_diagnostic)
if(direct_diagnostic EQUAL -1)
    message(FATAL_ERROR "direct access fault omitted its notification: ${direct_error}")
endif()

execute_process(
    COMMAND "${MEMGUARD_CLI}" run --profile balanced --
        "${MEMGUARD_FIXTURE}" --expect-access-fault
    TIMEOUT 10
    RESULT_VARIABLE child_status
    ERROR_VARIABLE child_error
)
if(child_status STREQUAL "0" OR child_status MATCHES "timeout|timed out")
    message(FATAL_ERROR "launched access fault did not terminate: status=${child_status} stderr=${child_error}")
endif()
string(FIND "${child_error}" "MEMGUARD_FAULT: MEMORY_FAULT suspected" child_diagnostic)
if(child_diagnostic EQUAL -1)
    message(FATAL_ERROR "launched access fault omitted its notification: ${child_error}")
endif()

execute_process(
    COMMAND "${MEMGUARD_FIXTURE}" --expect-access-fault-after-shutdown
    TIMEOUT 10
    RESULT_VARIABLE shutdown_status
    ERROR_VARIABLE shutdown_error
)
if(shutdown_status STREQUAL "0" OR shutdown_status MATCHES "timeout|timed out")
    message(FATAL_ERROR "post-shutdown access fault did not terminate: status=${shutdown_status}")
endif()
string(FIND "${shutdown_error}" "MEMGUARD_FAULT:" shutdown_diagnostic)
if(NOT shutdown_diagnostic EQUAL -1)
    message(FATAL_ERROR "memguard handler remained active after shutdown: ${shutdown_error}")
endif()

execute_process(
    COMMAND "${MEMGUARD_FIXTURE}" --expect-host-access-handler
    TIMEOUT 10
    RESULT_VARIABLE host_status
    ERROR_VARIABLE host_error
)
if(NOT host_status STREQUAL "42")
    message(FATAL_ERROR "preinstalled host handler was not preserved: status=${host_status} stderr=${host_error}")
endif()
string(FIND "${host_error}" "MEMGUARD_FAULT: MEMORY_FAULT suspected" host_diagnostic)
if(host_diagnostic EQUAL -1)
    message(FATAL_ERROR "memguard omitted its notification before chaining to the host handler: ${host_error}")
endif()

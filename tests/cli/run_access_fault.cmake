function(expect_fault expected_marker description)
    execute_process(
        COMMAND ${ARGN}
        TIMEOUT 10
        RESULT_VARIABLE status
        ERROR_VARIABLE error
    )
    if(status STREQUAL "0" OR status MATCHES "timeout|timed out")
        message(FATAL_ERROR "${description} did not terminate: status=${status} stderr=${error}")
    endif()
    string(FIND "${error}" "${expected_marker}" diagnostic)
    if(diagnostic EQUAL -1)
        message(FATAL_ERROR "${description} omitted expected notification '${expected_marker}': ${error}")
    endif()
endfunction()

expect_fault("MEMGUARD_FAULT: MEMORY_FAULT suspected (access violation)"
    "direct unrelated access fault" "${MEMGUARD_FIXTURE}" --expect-access-fault)
expect_fault("MEMGUARD_FAULT: MEMORY_FAULT confirmed (guard page access)"
    "direct guard-page access fault" "${MEMGUARD_FIXTURE}" --expect-guard-page-fault)
expect_fault("MEMGUARD_FAULT: MEMORY_FAULT confirmed (quarantined mapping access)"
    "direct quarantine access fault" "${MEMGUARD_FIXTURE}" --expect-quarantine-fault)

expect_fault("MEMGUARD_FAULT: MEMORY_FAULT suspected (access violation)"
    "launched unrelated access fault" "${MEMGUARD_CLI}" run --profile balanced --
    "${MEMGUARD_FIXTURE}" --expect-access-fault)
expect_fault("MEMGUARD_FAULT: MEMORY_FAULT confirmed (guard page access)"
    "launched guard-page access fault" "${MEMGUARD_CLI}" run --profile balanced --
    "${MEMGUARD_FIXTURE}" --expect-guard-page-fault)
expect_fault("MEMGUARD_FAULT: MEMORY_FAULT confirmed (quarantined mapping access)"
    "launched quarantine access fault" "${MEMGUARD_CLI}" run --profile balanced --
    "${MEMGUARD_FIXTURE}" --expect-quarantine-fault)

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
string(FIND "${host_error}" "MEMGUARD_FAULT: MEMORY_FAULT suspected (access violation)" host_diagnostic)
if(host_diagnostic EQUAL -1)
    message(FATAL_ERROR "memguard omitted its notification before chaining to the host handler: ${host_error}")
endif()

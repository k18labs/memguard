foreach(operation IN ITEMS
        --expect-fatal-invalid-free
        --expect-fatal-double-free
        --expect-fatal-double-free-realloc
        --expect-fatal-redzone
        --expect-fatal-realloc)
    if(operation STREQUAL "--expect-fatal-invalid-free")
        set(expected_marker "MEMGUARD_FATAL: INVALID_FREE")
    elseif(operation STREQUAL "--expect-fatal-double-free" OR
           operation STREQUAL "--expect-fatal-double-free-realloc")
        set(expected_marker "MEMGUARD_FATAL: DOUBLE_FREE")
    else()
        set(expected_marker "MEMGUARD_FATAL: MEMORY_FAULT")
    endif()

    execute_process(
        COMMAND "${MEMGUARD_FIXTURE}" "${operation}"
        TIMEOUT 10
        RESULT_VARIABLE direct_status
        ERROR_VARIABLE direct_error
    )
    if(direct_status STREQUAL "0" OR direct_status MATCHES "timeout|timed out")
        message(FATAL_ERROR "direct ${operation} termination failed: status=${direct_status} stderr=${direct_error}")
    endif()
    string(FIND "${direct_error}" "${expected_marker}" diagnostic_offset)
    if(diagnostic_offset EQUAL -1)
        message(FATAL_ERROR "direct ${operation} omitted its emergency diagnostic: ${direct_error}")
    endif()

    execute_process(
        COMMAND "${MEMGUARD_CLI}" run --profile balanced -- "${MEMGUARD_FIXTURE}"
                "${operation}"
        TIMEOUT 10
        RESULT_VARIABLE child_status
        OUTPUT_VARIABLE child_output
        ERROR_VARIABLE child_error
    )
    if(child_status STREQUAL "0")
        message(FATAL_ERROR "${operation} returned normally. stdout=${child_output} stderr=${child_error}")
    endif()
    if(child_status MATCHES "timeout|timed out")
        message(FATAL_ERROR "${operation} did not terminate within 10 seconds. stdout=${child_output} stderr=${child_error}")
    endif()
    string(FIND "${child_error}" "${expected_marker}" child_diagnostic_offset)
    if(child_diagnostic_offset EQUAL -1)
        message(FATAL_ERROR "launcher child ${operation} omitted its emergency diagnostic: ${child_error}")
    endif()
endforeach()

execute_process(
    COMMAND "${MEMGUARD_ALLOCATOR_TEST}" --expect-fatal-metadata
    TIMEOUT 10
    RESULT_VARIABLE metadata_status
    ERROR_VARIABLE metadata_error
)
if(metadata_status STREQUAL "0" OR metadata_status MATCHES "timeout|timed out")
    message(FATAL_ERROR "metadata corruption did not terminate: status=${metadata_status} stderr=${metadata_error}")
endif()
string(FIND "${metadata_error}" "MEMGUARD_FATAL: METADATA_CORRUPTION" metadata_marker_offset)
if(metadata_marker_offset EQUAL -1)
    message(FATAL_ERROR "metadata corruption omitted its emergency diagnostic: ${metadata_error}")
endif()

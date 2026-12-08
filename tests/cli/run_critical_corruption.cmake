foreach(operation IN ITEMS --expect-fatal-redzone --expect-fatal-realloc)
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
endforeach()

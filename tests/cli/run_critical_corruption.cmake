execute_process(
    COMMAND "${MEMGUARD_CLI}" run --profile balanced -- "${MEMGUARD_FIXTURE}"
            --expect-fatal-redzone
    RESULT_VARIABLE child_status
    OUTPUT_VARIABLE child_output
    ERROR_VARIABLE child_error
)
if(child_status STREQUAL "0")
    message(FATAL_ERROR "critical redzone corruption returned normally. stdout=${child_output} stderr=${child_error}")
endif()

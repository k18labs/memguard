execute_process(
    COMMAND "${MEMGUARD_CLI}" run --profile performance -- "${MEMGUARD_FIXTURE}"
            --expect-value "argument with spaces" --exit 23
    RESULT_VARIABLE child_status
    OUTPUT_VARIABLE child_output
    ERROR_VARIABLE child_error
)
if(NOT child_status STREQUAL "23")
    message(FATAL_ERROR "run returned '${child_status}', expected child status 23. stdout=${child_output} stderr=${child_error}")
endif()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --iterations 128 --repeats 3
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "benchmark failed (${result}): ${error}")
endif()
foreach(expected IN ITEMS
        "\"repeats\":3"
        "\"sample_count\":384"
        "\"p50_ns\":"
        "\"p95_ns\":"
        "\"p99_ns\":"
        "\"runs\":[")
    string(FIND "${output}" "${expected}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "benchmark JSON is missing ${expected}: ${output}")
    endif()
endforeach()

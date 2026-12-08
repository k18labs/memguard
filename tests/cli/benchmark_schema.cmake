execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --iterations 128 --repeats 3 --threads 2 --workload pair
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "benchmark failed (${result}): ${error}")
endif()
foreach(expected IN ITEMS
        "\"repeats\":3"
        "\"threads\":2"
        "\"sample_count\":768"
        "\"iterations\":128"
        "\"total_operations_per_run\":256"
        "\"p50_ns\":"
        "\"p95_ns\":"
        "\"p99_ns\":"
        "\"sizes_bytes\":[16,32,48,64,80,96,112,128,256,512,1024,2048,4096,8192,16384,65536]"
        "\"hardware\":{\"logical_processors\":"
        "\"runs\":[")
    string(FIND "${output}" "${expected}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "benchmark JSON is missing ${expected}: ${output}")
    endif()
endforeach()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --iterations 4 --repeats 1 --threads 1 --workload churn
    RESULT_VARIABLE short_churn_result
    OUTPUT_VARIABLE short_churn_output
    ERROR_VARIABLE short_churn_error
)
if(NOT short_churn_result EQUAL 0)
    message(FATAL_ERROR "short live-set churn benchmark failed (${short_churn_result}): ${short_churn_error}")
endif()
foreach(expected IN ITEMS
        "\"live_set_allocations_per_thread\":4"
        "\"sample_count\":4")
    string(FIND "${short_churn_output}" "${expected}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "short live-set churn JSON is missing ${expected}: ${short_churn_output}")
    endif()
endforeach()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --iterations 32 --repeats 1 --threads 2 --workload churn
    RESULT_VARIABLE churn_result
    OUTPUT_VARIABLE churn_output
    ERROR_VARIABLE churn_error
)
if(NOT churn_result EQUAL 0)
    message(FATAL_ERROR "live-set churn benchmark failed (${churn_result}): ${churn_error}")
endif()
foreach(expected IN ITEMS
        "\"operation\":\"live-set-churn\""
        "\"live_set_allocations_per_thread\":16"
        "\"threads\":2"
        "\"sample_count\":64"
        "\"allocation_free_pairs_per_second\":")
    string(FIND "${churn_output}" "${expected}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "live-set churn JSON is missing ${expected}: ${churn_output}")
    endif()
endforeach()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --iterations 16 --repeats 1
    RESULT_VARIABLE default_result
    OUTPUT_VARIABLE default_output
    ERROR_VARIABLE default_error
)
if(NOT default_result EQUAL 0)
    message(FATAL_ERROR "default-thread benchmark failed (${default_result}): ${default_error}")
endif()
string(FIND "${default_output}" "\"threads\":1" default_threads_position)
if(default_threads_position EQUAL -1)
    message(FATAL_ERROR "benchmark must default to one worker thread: ${default_output}")
endif()

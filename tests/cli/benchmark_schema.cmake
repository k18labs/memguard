execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --iterations 128 --repeats 4 --threads 2 --workload pair
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "benchmark failed (${result}): ${error}")
endif()
foreach(expected IN ITEMS
        "\"repeats\":4"
        "\"threads\":2"
        "\"sample_count\":1024"
        "\"iterations\":128"
        "\"total_operations_per_run\":256"
        "\"p50_ns\":"
        "\"p95_ns\":"
        "\"p99_ns\":"
        "\"sizes_bytes\":[16,32,48,64,80,96,112,128,256,512,1024,2048,4096,8192,16384,65536]"
        "\"host\":{\"os_version\":"
        "\"hardware\":{\"logical_processors\":"
        "\"process_memory\":{\"rss_before_bytes\":"
        "\"rss_after_bytes\":"
        "\"peak_rss_bytes\":"
        "\"allocator_memory\":"
        "\"peak_live_requested_bytes\":"
        "\"span_fragmented_free_bytes_after_run\":"
        "\"runs\":[")
    string(FIND "${output}" "${expected}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "benchmark JSON is missing ${expected}: ${output}")
    endif()
endforeach()
string(JSON system_memory_type TYPE "${output}" results 0 allocator_memory)
string(JSON memguard_memory_type TYPE "${output}" results 1 allocator_memory)
if(NOT system_memory_type STREQUAL "NULL" OR NOT memguard_memory_type STREQUAL "OBJECT")
    message(FATAL_ERROR "allocator-specific memory fields must distinguish system RSS from memguard statistics: ${output}")
endif()
string(JSON memguard_peak_live_bytes GET "${output}" results 1 allocator_memory peak_live_requested_bytes)
string(JSON memguard_live_allocations_after_run GET "${output}" results 1 allocator_memory live_allocations_after_run)
string(JSON memguard_live_bytes_after_run GET "${output}" results 1 allocator_memory live_bytes_after_run)
string(JSON memguard_reserved_virtual GET "${output}" results 1 allocator_memory reserved_virtual_bytes_after_run)
string(JSON memguard_reserved_estimate GET "${output}" results 1 allocator_memory reserved_overhead_and_free_estimate_bytes_after_run)
if(memguard_reserved_virtual LESS 1)
    message(FATAL_ERROR "memguard benchmark did not report reserved virtual memory")
endif()
if(memguard_reserved_estimate LESS 1 OR memguard_reserved_estimate GREATER memguard_reserved_virtual)
    message(FATAL_ERROR "memguard benchmark reserved overhead estimate is inconsistent")
endif()
if(memguard_peak_live_bytes LESS 1 OR NOT memguard_live_allocations_after_run EQUAL 0 OR
   NOT memguard_live_bytes_after_run EQUAL 0)
    message(FATAL_ERROR "memguard benchmark statistics must show measured peak use and clean teardown: ${output}")
endif()
string(JSON os_version GET "${output}" host os_version)
string(JSON cpu_model GET "${output}" host cpu_model)
if(os_version STREQUAL "" OR cpu_model STREQUAL "")
    message(FATAL_ERROR "benchmark host metadata must include OS version and CPU model: ${output}")
endif()
string(JSON iterations GET "${output}" workload iterations)
string(JSON threads GET "${output}" workload threads)
math(EXPR operations_per_run "${iterations} * ${threads}")
math(EXPR scaled_numerator "${operations_per_run} * 100000000000")
foreach(allocator_index RANGE 0 1)
    string(JSON run_count LENGTH "${output}" results ${allocator_index} runs)
    string(JSON median_elapsed GET "${output}" results ${allocator_index} elapsed_ns)
    string(JSON median_rate GET "${output}" results ${allocator_index} allocation_free_pairs_per_second)
    string(REGEX MATCH "^([0-9]+)(\\.([0-9]+))?" _ "${median_rate}")
    if(NOT CMAKE_MATCH_1)
        message(FATAL_ERROR "benchmark median rate is not numeric: ${median_rate}")
    endif()
    set(median_rate_whole "${CMAKE_MATCH_1}")
    set(median_rate_fraction "${CMAKE_MATCH_3}")
    string(LENGTH "${median_rate_fraction}" median_fraction_length)
    if(median_fraction_length EQUAL 0)
        set(median_rate_fraction "00")
    elseif(median_fraction_length EQUAL 1)
        string(APPEND median_rate_fraction "0")
    else()
        string(SUBSTRING "${median_rate_fraction}" 0 2 median_rate_fraction)
    endif()
    math(EXPR reported_median_cents "${median_rate_whole} * 100 + ${median_rate_fraction}")
    math(EXPR expected_median_cents "(${scaled_numerator} + ${median_elapsed} / 2) / ${median_elapsed}")
    math(EXPR median_rate_difference "${reported_median_cents} - ${expected_median_cents}")
    if(median_rate_difference GREATER 1 OR median_rate_difference LESS -1)
        message(FATAL_ERROR "benchmark median rate does not match its median elapsed time (${median_rate}, ${median_elapsed} ns)")
    endif()
    math(EXPR last_run "${run_count} - 1")
    foreach(run_index RANGE 0 ${last_run})
        string(JSON elapsed_ns GET "${output}" results ${allocator_index} runs ${run_index} elapsed_ns)
        string(JSON reported_rate GET "${output}" results ${allocator_index} runs ${run_index} allocation_free_pairs_per_second)
        string(REGEX MATCH "^([0-9]+)(\\.([0-9]+))?" _ "${reported_rate}")
        if(NOT CMAKE_MATCH_1)
            message(FATAL_ERROR "benchmark run rate is not numeric: ${reported_rate}")
        endif()
        set(rate_whole "${CMAKE_MATCH_1}")
        set(rate_fraction "${CMAKE_MATCH_3}")
        string(LENGTH "${rate_fraction}" fraction_length)
        if(fraction_length EQUAL 0)
            set(rate_fraction "00")
        elseif(fraction_length EQUAL 1)
            string(APPEND rate_fraction "0")
        else()
            string(SUBSTRING "${rate_fraction}" 0 2 rate_fraction)
        endif()
        math(EXPR reported_rate_cents "${rate_whole} * 100 + ${rate_fraction}")
        math(EXPR expected_rate_cents "(${scaled_numerator} + ${elapsed_ns} / 2) / ${elapsed_ns}")
        math(EXPR rate_difference "${reported_rate_cents} - ${expected_rate_cents}")
        if(rate_difference GREATER 1 OR rate_difference LESS -1)
            message(FATAL_ERROR "run rate does not match its elapsed time (${reported_rate}, ${elapsed_ns} ns)")
        endif()
    endforeach()
endforeach()
string(FIND "${output}" "\"process_memory\":{\"rss_before_bytes\":null" unavailable_rss_position)
if(NOT unavailable_rss_position EQUAL -1)
    message(FATAL_ERROR "benchmark RSS measurements must be available on supported Windows/Linux runners: ${output}")
endif()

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
        "\"live_set_rotations_per_second\":")
    string(FIND "${churn_output}" "${expected}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "live-set churn JSON is missing ${expected}: ${churn_output}")
    endif()
endforeach()
string(JSON churn_memguard_memory_type TYPE "${churn_output}" results 1 allocator_memory)
string(JSON churn_memguard_peak_live_bytes GET "${churn_output}" results 1 allocator_memory peak_live_requested_bytes)
if(NOT churn_memguard_memory_type STREQUAL "OBJECT" OR churn_memguard_peak_live_bytes LESS 1)
    message(FATAL_ERROR "churn benchmark must include memguard's allocator-specific peak statistics: ${churn_output}")
endif()
string(FIND "${churn_output}" "\"allocation_free_pairs_per_second\"" mislabeled_pair_rate_position)
if(NOT mislabeled_pair_rate_position EQUAL -1)
    message(FATAL_ERROR "live-set churn must not label rotation rates as allocation/free pairs")
endif()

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

foreach(benchmark_output IN ITEMS "${default_output}" "${output}" "${churn_output}")
    string(LENGTH "${benchmark_output}" json_size)
    string(JSON schema_version GET "${benchmark_output}" schema_version)
    string(JSON result_count LENGTH "${benchmark_output}" results)
    string(JSON system_allocator GET "${benchmark_output}" results 0 allocator)
    string(JSON memguard_allocator GET "${benchmark_output}" results 1 allocator)
    if(json_size GREATER 1048576 OR NOT schema_version EQUAL 1 OR NOT result_count EQUAL 2 OR
       NOT system_allocator STREQUAL "system_malloc" OR NOT memguard_allocator STREQUAL "memguard")
        message(FATAL_ERROR "benchmark schema v1 must retain the bounded default comparison")
    endif()
    foreach(allocator_index RANGE 0 1)
        string(JSON run_count LENGTH "${benchmark_output}" results ${allocator_index} runs)
        math(EXPR last_run "${run_count} - 1")
        foreach(run_index RANGE 0 ${last_run})
            foreach(metric IN ITEMS rss_before_bytes rss_after_bytes peak_rss_bytes)
                string(JSON metric_type TYPE "${benchmark_output}"
                    results ${allocator_index} runs ${run_index} process_memory ${metric})
                if(NOT metric_type STREQUAL "NUMBER")
                    message(FATAL_ERROR "expected numeric child process RSS at ${metric}")
                endif()
            endforeach()
        endforeach()
    endforeach()
endforeach()

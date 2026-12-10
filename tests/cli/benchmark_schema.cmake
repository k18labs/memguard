cmake_policy(SET CMP0054 NEW)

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

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --iterations 128 --repeats 2 --threads 2 --workload route-index
    RESULT_VARIABLE route_index_result
    OUTPUT_VARIABLE route_index_output
    ERROR_VARIABLE route_index_error
)
if(NOT route_index_result EQUAL 0)
    message(FATAL_ERROR "route-index benchmark failed: ${route_index_error}")
endif()
string(JSON route_index_operation GET "${route_index_output}" workload operation)
string(JSON route_index_entries GET "${route_index_output}" workload index_entries)
string(JSON route_index_measurement GET "${route_index_output}" measurement)
if(NOT route_index_operation STREQUAL "route-config-index-build-lookup-update" OR
   NOT route_index_entries EQUAL 512 OR NOT route_index_measurement STREQUAL "application-workload")
    message(FATAL_ERROR "route-index workload metadata is invalid: ${route_index_output}")
endif()
foreach(allocator_index RANGE 0 1)
    foreach(run_index RANGE 0 1)
        foreach(metric IN ITEMS request_count allocation_count update_count checksum)
            string(JSON route_${metric}_${allocator_index}_${run_index} GET "${route_index_output}"
                results ${allocator_index} runs ${run_index} ${metric})
        endforeach()
        string(JSON route_requests GET "${route_index_output}" results ${allocator_index} runs ${run_index} request_count)
        string(JSON route_updates GET "${route_index_output}" results ${allocator_index} runs ${run_index} update_count)
        if(NOT route_requests EQUAL 256 OR NOT route_updates EQUAL 52)
            message(FATAL_ERROR "route-index request/update totals are invalid: ${route_index_output}")
        endif()
    endforeach()
endforeach()
foreach(metric IN ITEMS request_count allocation_count update_count checksum)
    foreach(run_index RANGE 0 1)
        if(NOT route_${metric}_0_${run_index} STREQUAL route_${metric}_1_${run_index})
            message(FATAL_ERROR "route-index ${metric} differs across allocators: ${route_index_output}")
        endif()
    endforeach()
    if(NOT route_${metric}_0_0 STREQUAL route_${metric}_0_1 OR
       NOT route_${metric}_1_0 STREQUAL route_${metric}_1_1)
        message(FATAL_ERROR "route-index ${metric} varies across repeats: ${route_index_output}")
    endif()
endforeach()
string(JSON route_index_live GET "${route_index_output}" results 1 allocator_memory live_allocations_after_run)
if(NOT route_index_live EQUAL 0)
    message(FATAL_ERROR "route-index leaked memguard allocations: ${route_index_output}")
endif()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --iterations 128 --repeats 2 --threads 1 --workload fragmentation
    RESULT_VARIABLE fragmentation_result
    OUTPUT_VARIABLE fragmentation_output
    ERROR_VARIABLE fragmentation_error
)
if(NOT fragmentation_result EQUAL 0)
    message(FATAL_ERROR "fragmentation benchmark failed: ${fragmentation_error}")
endif()
string(JSON fragmentation_operation GET "${fragmentation_output}" workload operation)
string(JSON fragmentation_measurement GET "${fragmentation_output}" measurement)
string(JSON fragmentation_population GET "${fragmentation_output}" workload population)
if(NOT fragmentation_operation STREQUAL "alternating-medium-span-holes" OR
   NOT fragmentation_measurement STREQUAL "fragmentation-study" OR NOT fragmentation_population EQUAL 512)
    message(FATAL_ERROR "fragmentation workload metadata is invalid: ${fragmentation_output}")
endif()
string(JSON system_native_stats_type TYPE "${fragmentation_output}" results 0 allocator_native_stats_at_staged_holes)
string(JSON memguard_native_stats_type TYPE "${fragmentation_output}" results 1 allocator_native_stats_at_staged_holes)
if(NOT system_native_stats_type STREQUAL "NULL" OR NOT memguard_native_stats_type STREQUAL "NULL")
    message(FATAL_ERROR "non-native-stat backends must serialize unavailable native metrics as null: ${fragmentation_output}")
endif()
string(JSON system_fragmentation_type TYPE "${fragmentation_output}" results 0 allocator_fragmentation_at_staged_holes)
string(JSON memguard_fragmentation_type TYPE "${fragmentation_output}" results 1 allocator_fragmentation_at_staged_holes)
if(NOT system_fragmentation_type STREQUAL "NULL" OR NOT memguard_fragmentation_type STREQUAL "OBJECT")
    message(FATAL_ERROR "only memguard internal fragmentation counters should be reported: ${fragmentation_output}")
endif()
string(JSON staged_allocations GET "${fragmentation_output}" results 1 allocator_fragmentation_at_staged_holes live_allocations)
string(JSON staged_live_bytes GET "${fragmentation_output}" results 1 allocator_fragmentation_at_staged_holes live_bytes)
string(JSON staged_fragmented_bytes GET "${fragmentation_output}" results 1 allocator_fragmentation_at_staged_holes span_fragmented_free_bytes)
string(JSON cleaned_allocations GET "${fragmentation_output}" results 1 allocator_memory live_allocations_after_run)
if(NOT staged_allocations EQUAL 256 OR staged_live_bytes LESS 1 OR staged_fragmented_bytes LESS 1 OR
   NOT cleaned_allocations EQUAL 0)
    message(FATAL_ERROR "fragmentation snapshot/cleanup counters are invalid: ${fragmentation_output}")
endif()
foreach(allocator_index RANGE 0 1)
    foreach(run_index RANGE 0 1)
        string(JSON fragmentation_requests GET "${fragmentation_output}" results ${allocator_index} runs ${run_index} request_count)
        string(JSON fragmentation_allocations GET "${fragmentation_output}" results ${allocator_index} runs ${run_index} allocation_count)
        string(JSON fragmentation_checksum GET "${fragmentation_output}" results ${allocator_index} runs ${run_index} checksum)
        string(JSON staged_residency_type TYPE "${fragmentation_output}" results ${allocator_index} runs ${run_index} staged_process_residency)
        string(JSON staged_before_type TYPE "${fragmentation_output}" results ${allocator_index} runs ${run_index} staged_process_residency resident_before_staging_bytes)
        string(JSON staged_holes_type TYPE "${fragmentation_output}" results ${allocator_index} runs ${run_index} staged_process_residency resident_at_staged_holes_bytes)
        string(JSON staged_delta_type TYPE "${fragmentation_output}" results ${allocator_index} runs ${run_index} staged_process_residency resident_delta_bytes)
        if(NOT fragmentation_requests EQUAL 128 OR NOT fragmentation_allocations EQUAL 640)
            message(FATAL_ERROR "fragmentation logical counts are invalid: ${fragmentation_output}")
        endif()
        if(NOT staged_residency_type STREQUAL "OBJECT" OR
           NOT staged_before_type STREQUAL "NUMBER" OR NOT staged_holes_type STREQUAL "NUMBER" OR
           NOT staged_delta_type STREQUAL "NUMBER")
            message(FATAL_ERROR "staged process residency is unavailable or malformed: ${fragmentation_output}")
        endif()
        if(allocator_index EQUAL 0)
            set(fragmentation_checksum_${run_index} ${fragmentation_checksum})
        elseif(NOT fragmentation_checksum STREQUAL fragmentation_checksum_${run_index})
            message(FATAL_ERROR "fragmentation checksum differs across allocators: ${fragmentation_output}")
        endif()
    endforeach()
endforeach()
if(NOT fragmentation_checksum_0 STREQUAL fragmentation_checksum_1)
    message(FATAL_ERROR "fragmentation checksum varies across repeats: ${fragmentation_output}")
endif()
execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --iterations 128 --repeats 1 --threads 2 --workload fragmentation
    RESULT_VARIABLE fragmentation_threads_result
    OUTPUT_QUIET
    ERROR_QUIET
)
if(fragmentation_threads_result EQUAL 0)
    message(FATAL_ERROR "fragmentation workload accepted more than one worker")
endif()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --iterations 64 --repeats 25 --threads 1 --workload request-cache
    RESULT_VARIABLE maximum_runs_result
    OUTPUT_VARIABLE maximum_runs_output
    ERROR_VARIABLE maximum_runs_error
)
if(NOT maximum_runs_result EQUAL 0)
    message(FATAL_ERROR "maximum-repeat benchmark failed: ${maximum_runs_error}")
endif()
string(LENGTH "${maximum_runs_output}" maximum_runs_size)
if(maximum_runs_size GREATER 1048576)
    message(FATAL_ERROR "maximum-repeat benchmark exceeded the 1 MiB JSON limit (${maximum_runs_size} bytes)")
endif()
string(JSON maximum_runs_schema GET "${maximum_runs_output}" schema_version)
if(NOT maximum_runs_schema EQUAL 1)
    message(FATAL_ERROR "maximum-repeat benchmark changed schema version: ${maximum_runs_output}")
endif()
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
string(JSON cpu_model_type TYPE "${output}" host cpu_model)
if(os_version STREQUAL "")
    message(FATAL_ERROR "benchmark host metadata must include OS version: ${output}")
endif()
if(NOT cpu_model_type STREQUAL "STRING")
    message(FATAL_ERROR "benchmark host metadata must include a string CPU model field: ${output}")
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
    COMMAND "${MEMGUARD_CLI}" benchmark --iterations 128 --repeats 1 --threads 1 --workload request-cache
    RESULT_VARIABLE request_cache_result
    OUTPUT_VARIABLE request_cache_output
    ERROR_VARIABLE request_cache_error
)
if(NOT request_cache_result EQUAL 0)
    message(FATAL_ERROR "request-cache benchmark failed (${request_cache_result}): ${request_cache_error}")
endif()
string(JSON request_cache_operation GET "${request_cache_output}" workload operation)
string(JSON request_cache_capacity GET "${request_cache_output}" workload cache_capacity)
string(JSON request_cache_result_count LENGTH "${request_cache_output}" results)
if(NOT request_cache_operation STREQUAL "request-cache-insert-lookup-update-evict" OR
   NOT request_cache_capacity EQUAL 32 OR NOT request_cache_result_count EQUAL 2)
    message(FATAL_ERROR "request-cache workload identity or result count is invalid: ${request_cache_output}")
endif()
foreach(allocator_index RANGE 0 1)
    foreach(metric IN ITEMS request_count allocation_count eviction_count checksum)
        string(JSON metric_type TYPE "${request_cache_output}" results ${allocator_index} ${metric})
        if(NOT metric_type STREQUAL "NUMBER")
            message(FATAL_ERROR "request-cache result is missing numeric ${metric}: ${request_cache_output}")
        endif()
        string(JSON run_metric_type TYPE "${request_cache_output}" results ${allocator_index} runs 0 ${metric})
        if(NOT run_metric_type STREQUAL "NUMBER")
            message(FATAL_ERROR "request-cache run is missing numeric ${metric}: ${request_cache_output}")
        endif()
    endforeach()
    string(JSON request_count GET "${request_cache_output}" results ${allocator_index} request_count)
    string(JSON evictions GET "${request_cache_output}" results ${allocator_index} eviction_count)
    string(JSON sample_count GET "${request_cache_output}" results ${allocator_index} sample_count)
    if(NOT request_count EQUAL 128 OR NOT evictions EQUAL 12 OR NOT sample_count EQUAL 128)
        message(FATAL_ERROR "request-cache counters or sampled latency count are invalid: ${request_cache_output}")
    endif()
endforeach()
string(JSON system_cache_checksum GET "${request_cache_output}" results 0 checksum)
string(JSON memguard_cache_checksum GET "${request_cache_output}" results 1 checksum)
string(JSON memguard_cache_allocations GET "${request_cache_output}" results 1 allocator_memory live_allocations_after_run)
string(JSON memguard_cache_bytes GET "${request_cache_output}" results 1 allocator_memory live_bytes_after_run)
if(NOT system_cache_checksum STREQUAL memguard_cache_checksum OR
   NOT memguard_cache_allocations EQUAL 0 OR NOT memguard_cache_bytes EQUAL 0)
    message(FATAL_ERROR "system and memguard request-cache results differ or leaked allocations: ${request_cache_output}")
endif()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --iterations 128 --repeats 2 --threads 4 --workload request-cache
    RESULT_VARIABLE parallel_cache_result
    OUTPUT_VARIABLE parallel_cache_output
    ERROR_VARIABLE parallel_cache_error
)
if(NOT parallel_cache_result EQUAL 0)
    message(FATAL_ERROR "parallel request-cache benchmark failed: ${parallel_cache_error}")
endif()
string(JSON parallel_cache_samples GET "${parallel_cache_output}" results 0 sample_count)
if(NOT parallel_cache_samples EQUAL 1024)
    message(FATAL_ERROR "parallel request-cache latency samples exceeded or missed the per-run cap: ${parallel_cache_output}")
endif()
foreach(allocator_index RANGE 0 1)
    foreach(run_index RANGE 0 1)
        foreach(metric IN ITEMS request_count allocation_count eviction_count checksum)
            string(JSON parallel_${metric}_${allocator_index}_${run_index} GET "${parallel_cache_output}"
                results ${allocator_index} runs ${run_index} ${metric})
        endforeach()
        string(JSON parallel_requests GET "${parallel_cache_output}" results ${allocator_index} runs ${run_index} request_count)
        string(JSON parallel_evictions GET "${parallel_cache_output}" results ${allocator_index} runs ${run_index} eviction_count)
        if(NOT parallel_requests EQUAL 512 OR NOT parallel_evictions EQUAL 48)
            message(FATAL_ERROR "parallel request-cache logical counts are invalid: ${parallel_cache_output}")
        endif()
    endforeach()
endforeach()
foreach(run_index RANGE 0 1)
    foreach(metric IN ITEMS request_count allocation_count eviction_count checksum)
        if(NOT parallel_${metric}_0_${run_index} STREQUAL parallel_${metric}_1_${run_index})
            message(FATAL_ERROR "parallel request-cache ${metric} differs by allocator: ${parallel_cache_output}")
        endif()
    endforeach()
endforeach()
foreach(metric IN ITEMS request_count allocation_count eviction_count checksum)
    if(NOT parallel_${metric}_0_0 STREQUAL parallel_${metric}_0_1 OR
       NOT parallel_${metric}_1_0 STREQUAL parallel_${metric}_1_1)
        message(FATAL_ERROR "request-cache ${metric} depends on worker scheduling or repeat: ${parallel_cache_output}")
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

foreach(benchmark_output IN ITEMS "${default_output}" "${output}" "${churn_output}" "${request_cache_output}" "${parallel_cache_output}")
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

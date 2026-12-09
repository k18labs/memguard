if(NOT DEFINED MEMGUARD_NM OR NOT EXISTS "${MEMGUARD_SHARED_LIBRARY}")
    message(FATAL_ERROR "symbol inspection tool or shared library is unavailable")
endif()

execute_process(
    COMMAND "${MEMGUARD_NM}" --dynamic --defined-only --format=posix "${MEMGUARD_SHARED_LIBRARY}"
    RESULT_VARIABLE nm_result
    OUTPUT_VARIABLE nm_output
    ERROR_VARIABLE nm_error
)
if(NOT nm_result EQUAL 0)
    message(FATAL_ERROR "nm failed: ${nm_error}")
endif()

set(expected_exports
    mg_aligned_alloc mg_calloc mg_config_create mg_config_destroy mg_config_load_toml
    mg_config_set_profile mg_flush_reports mg_free mg_get_stats mg_initialize mg_last_error
    mg_malloc mg_realloc mg_shutdown mg_stats_create mg_stats_destroy mg_stats_dropped_events
    mg_stats_failed_allocations mg_stats_guarded_allocations mg_stats_live_allocations
    mg_stats_live_bytes mg_stats_medium_span_leases mg_stats_peak_live_bytes
    mg_stats_quarantined_bytes mg_stats_small_slab_count mg_stats_span_free_bytes
    mg_stats_span_fragmented_free_bytes mg_stats_span_largest_free_range_bytes
    mg_stats_reserved_virtual_bytes mg_stats_reserved_overhead_and_free_estimate_bytes
    mg_validate_heap
)
set(actual_exports)
string(REPLACE "\n" ";" nm_lines "${nm_output}")
foreach(line IN LISTS nm_lines)
    if(line MATCHES "^([^ \t]+)[ \t]+[A-Za-z][ \t]+")
        set(symbol "${CMAKE_MATCH_1}")
        if(symbol MATCHES "^_Z")
            message(FATAL_ERROR "C++ implementation symbol leaked from shared library: ${symbol}")
        endif()
        if(symbol MATCHES "^mg_")
            list(APPEND actual_exports "${symbol}")
        endif()
    endif()
endforeach()

list(SORT actual_exports)
list(SORT expected_exports)
if(NOT actual_exports STREQUAL expected_exports)
    message(FATAL_ERROR "C API exports differ. Expected: ${expected_exports}; actual: ${actual_exports}")
endif()

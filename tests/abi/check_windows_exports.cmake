if(NOT DEFINED MEMGUARD_DUMPBIN OR NOT EXISTS "${MEMGUARD_SHARED_LIBRARY}")
    message(FATAL_ERROR "dumpbin or shared library is unavailable")
endif()

execute_process(
    COMMAND "${MEMGUARD_DUMPBIN}" /nologo /exports "${MEMGUARD_SHARED_LIBRARY}"
    RESULT_VARIABLE dumpbin_result
    OUTPUT_VARIABLE dumpbin_output
    ERROR_VARIABLE dumpbin_error
)
if(NOT dumpbin_result EQUAL 0)
    message(FATAL_ERROR "dumpbin '${MEMGUARD_DUMPBIN}' failed with exit code '${dumpbin_result}': ${dumpbin_error}")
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
string(REPLACE "\n" ";" dumpbin_lines "${dumpbin_output}")
foreach(line IN LISTS dumpbin_lines)
    string(STRIP "${line}" line)
    # dumpbin columns contain ordinal, hint, RVA and the undecorated export name.
    if(line MATCHES "^[0-9]+[ \t]+[0-9A-Fa-f]+[ \t]+[0-9A-Fa-f]+[ \t]+([^ \t=]+)")
        set(symbol "${CMAKE_MATCH_1}")
        if(symbol MATCHES "^mg_")
            if(NOT symbol MATCHES "^mg_[A-Za-z0-9_]+$")
                message(FATAL_ERROR "unexpected decorated C API export: ${symbol}")
            endif()
            list(APPEND actual_exports "${symbol}")
        else()
            message(FATAL_ERROR "unexpected non-C export from shared library: ${symbol}")
        endif()
    endif()
endforeach()

list(SORT actual_exports)
list(SORT expected_exports)
if(NOT actual_exports STREQUAL expected_exports)
    message(FATAL_ERROR "C API exports differ. Expected: ${expected_exports}; actual: ${actual_exports}; dumpbin output:\n${dumpbin_output}")
endif()

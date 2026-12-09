execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --list-allocators
    RESULT_VARIABLE list_result
    OUTPUT_VARIABLE list_output
    ERROR_VARIABLE list_error
)
if(NOT list_result EQUAL 0)
    message(FATAL_ERROR "allocator listing failed (${list_result}): ${list_error}")
endif()
foreach(required IN ITEMS system_malloc memguard memguard_thread_cache memguard_balanced)
    if(NOT list_output MATCHES "${required}")
        message(FATAL_ERROR "allocator listing omitted ${required}: ${list_output}")
    endif()
endforeach()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --allocator memguard_balanced --iterations 4 --repeats 1
    RESULT_VARIABLE balanced_result
    OUTPUT_VARIABLE balanced_output
    ERROR_VARIABLE balanced_error
)
if(NOT balanced_result EQUAL 0)
    message(FATAL_ERROR "balanced profile benchmark failed: ${balanced_error}")
endif()
string(JSON balanced_allocator GET "${balanced_output}" results 0 allocator)
string(JSON balanced_profile GET "${balanced_output}" results 0 protection_profile)
if(NOT balanced_allocator STREQUAL "memguard_balanced" OR NOT balanced_profile STREQUAL "balanced")
    message(FATAL_ERROR "balanced profile was not recorded in benchmark output: ${balanced_output}")
endif()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --allocator memguard --allocator system_malloc --iterations 4 --repeats 1
    RESULT_VARIABLE repeated_result
    OUTPUT_VARIABLE repeated_output
    ERROR_VARIABLE repeated_error
)
if(NOT repeated_result EQUAL 0)
    message(FATAL_ERROR "repeated allocator selection failed (${repeated_result}): ${repeated_error}")
endif()
string(JSON result_count LENGTH "${repeated_output}" results)
if(NOT result_count EQUAL 2)
    message(FATAL_ERROR "repeated allocator selection returned ${result_count} result(s): ${repeated_output}")
endif()
string(JSON first_allocator GET "${repeated_output}" results 0 allocator)
string(JSON second_allocator GET "${repeated_output}" results 1 allocator)
string(JSON first_version_type TYPE "${repeated_output}" results 0 allocator_version)
string(JSON second_version_type TYPE "${repeated_output}" results 1 allocator_version)
if(NOT first_allocator STREQUAL "memguard" OR NOT second_allocator STREQUAL "system_malloc")
    message(FATAL_ERROR "allocator selection order was not retained: ${repeated_output}")
endif()
if(NOT first_version_type STREQUAL "STRING" OR NOT second_version_type STREQUAL "NULL")
    message(FATAL_ERROR "allocator version metadata is missing or inconsistent: ${repeated_output}")
endif()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --allocator unknown_allocator --iterations 1 --repeats 1
    RESULT_VARIABLE unknown_result
    OUTPUT_VARIABLE unknown_output
    ERROR_VARIABLE unknown_error
)
if(unknown_result EQUAL 0 OR NOT unknown_error MATCHES "unknown allocator")
    message(FATAL_ERROR "unknown allocator was not rejected clearly: ${unknown_output}${unknown_error}")
endif()

foreach(optional IN ITEMS mimalloc jemalloc)
    if(list_output MATCHES "${optional}[\t ]+available")
        execute_process(
            COMMAND "${MEMGUARD_CLI}" benchmark --allocator "${optional}" --iterations 1 --repeats 1
            RESULT_VARIABLE optional_result
            OUTPUT_VARIABLE optional_output
            ERROR_VARIABLE optional_error
        )
        if(NOT optional_result EQUAL 0)
            message(FATAL_ERROR "${optional} benchmark failed (${optional_result}): ${optional_error}")
        endif()
        string(JSON optional_allocator GET "${optional_output}" results 0 allocator)
        string(JSON optional_version_type TYPE "${optional_output}" results 0 allocator_version)
        if(NOT optional_allocator STREQUAL optional OR NOT optional_version_type STREQUAL "STRING" OR
           optional_output MATCHES "(/home/|[A-Za-z]:[/\\\\])")
            message(FATAL_ERROR "${optional} result has invalid identity, version, or leaked a package path: ${optional_output}")
        endif()
    else()
        execute_process(
            COMMAND "${MEMGUARD_CLI}" benchmark --allocator "${optional}" --iterations 1 --repeats 1
            RESULT_VARIABLE unavailable_result
            OUTPUT_VARIABLE unavailable_output
            ERROR_VARIABLE unavailable_error
        )
        if(unavailable_result EQUAL 0 OR NOT unavailable_error MATCHES "unavailable")
            message(FATAL_ERROR "unavailable ${optional} allocator was not rejected clearly: ${unavailable_output}${unavailable_error}")
        endif()
    endif()
endforeach()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --allocator system_malloc --workload request-cache
        --iterations 128 --repeats 1 --threads 1
    RESULT_VARIABLE request_cache_baseline_result
    OUTPUT_VARIABLE request_cache_baseline_output
    ERROR_VARIABLE request_cache_baseline_error
)
if(NOT request_cache_baseline_result EQUAL 0)
    message(FATAL_ERROR "system request-cache benchmark failed: ${request_cache_baseline_error}")
endif()
foreach(metric IN ITEMS request_count allocation_count eviction_count checksum)
    string(JSON baseline_${metric} GET "${request_cache_baseline_output}" results 0 ${metric})
endforeach()
foreach(allocator IN ITEMS memguard memguard_thread_cache mimalloc jemalloc)
    if(list_output MATCHES "${allocator}[	 ]+available")
        execute_process(
            COMMAND "${MEMGUARD_CLI}" benchmark --allocator "${allocator}" --workload request-cache
                --iterations 128 --repeats 1 --threads 1
            RESULT_VARIABLE request_cache_allocator_result
            OUTPUT_VARIABLE request_cache_allocator_output
            ERROR_VARIABLE request_cache_allocator_error
        )
        if(NOT request_cache_allocator_result EQUAL 0)
            message(FATAL_ERROR "${allocator} request-cache benchmark failed: ${request_cache_allocator_error}")
        endif()
        foreach(metric IN ITEMS request_count allocation_count eviction_count checksum)
            string(JSON actual_${metric} GET "${request_cache_allocator_output}" results 0 ${metric})
            if(NOT actual_${metric} STREQUAL baseline_${metric})
                message(FATAL_ERROR "${allocator} request-cache ${metric} differs from system: ${request_cache_allocator_output}")
            endif()
        endforeach()
    endif()
endforeach()

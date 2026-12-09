if(WIN32)
    execute_process(
        COMMAND "${MEMGUARD_CLI}" benchmark --allocator scudo --allocator-library "scudo=${FIXTURE}"
            --iterations 1 --repeats 1
        RESULT_VARIABLE unsupported_result
        OUTPUT_VARIABLE unsupported_output
        ERROR_VARIABLE unsupported_error
    )
    if(unsupported_result EQUAL 0 OR NOT unsupported_error MATCHES "Linux-only")
        message(FATAL_ERROR "replacement allocator must be rejected on Windows: ${unsupported_output}${unsupported_error}")
    endif()
    return()
endif()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --allocator scudo --iterations 1 --repeats 1
    RESULT_VARIABLE missing_result
    OUTPUT_VARIABLE missing_output
    ERROR_VARIABLE missing_error
)
if(missing_result EQUAL 0 OR NOT missing_error MATCHES "requires.*--allocator-library")
    message(FATAL_ERROR "missing replacement library mapping was not rejected: ${missing_output}${missing_error}")
endif()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --allocator scudo --allocator-library "hardened_malloc=${FIXTURE}"
        --iterations 1 --repeats 1
    RESULT_VARIABLE unmatched_result
    OUTPUT_VARIABLE unmatched_output
    ERROR_VARIABLE unmatched_error
)
if(unmatched_result EQUAL 0 OR NOT unmatched_error MATCHES "no matching.*allocator")
    message(FATAL_ERROR "unmatched replacement library mapping was not rejected: ${unmatched_output}${unmatched_error}")
endif()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --allocator scudo --allocator-library "scudo=${FIXTURE}.missing"
        --iterations 1 --repeats 1
    RESULT_VARIABLE missing_file_result
    OUTPUT_VARIABLE missing_file_output
    ERROR_VARIABLE missing_file_error
)
if(missing_file_result EQUAL 0 OR NOT missing_file_error MATCHES "regular file")
    message(FATAL_ERROR "missing replacement library file was not rejected: ${missing_file_output}${missing_file_error}")
endif()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --allocator scudo --allocator-library "scudo=${CMAKE_CURRENT_SOURCE_DIR}"
        --iterations 1 --repeats 1
    RESULT_VARIABLE directory_result
    OUTPUT_VARIABLE directory_output
    ERROR_VARIABLE directory_error
)
if(directory_result EQUAL 0 OR NOT directory_error MATCHES "regular file")
    message(FATAL_ERROR "directory replacement path was not rejected: ${directory_output}${directory_error}")
endif()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --allocator scudo --allocator-library "scudo=${CMAKE_CURRENT_LIST_FILE}"
        --iterations 1 --repeats 1
    RESULT_VARIABLE loader_result
    OUTPUT_VARIABLE loader_output
    ERROR_VARIABLE loader_error
)
if(loader_result EQUAL 0 OR NOT loader_output STREQUAL "")
    message(FATAL_ERROR "loader failure must return an error and no benchmark JSON: ${loader_output}${loader_error}")
endif()

execute_process(
    COMMAND "${MEMGUARD_CLI}" benchmark --allocator scudo --allocator-library "scudo=${FIXTURE}"
        --iterations 1 --repeats 1
    RESULT_VARIABLE fixture_result
    OUTPUT_VARIABLE fixture_output
    ERROR_VARIABLE fixture_error
)
if(NOT fixture_result EQUAL 0)
    message(FATAL_ERROR "replacement preload fixture must load in the selected worker: ${fixture_output}${fixture_error}")
endif()
string(FIND "${fixture_output}" "${FIXTURE}" fixture_path_position)
if(NOT fixture_path_position EQUAL -1)
    message(FATAL_ERROR "absolute replacement library path leaked into benchmark JSON: ${fixture_output}")
endif()
string(JSON fixture_schema GET "${fixture_output}" schema_version)
string(JSON fixture_allocator GET "${fixture_output}" results 0 allocator)
string(JSON fixture_version_type TYPE "${fixture_output}" results 0 allocator_version)
string(JSON fixture_rss_type TYPE "${fixture_output}" results 0 runs 0 process_memory rss_before_bytes)
string(LENGTH "${fixture_output}" fixture_json_size)
if(NOT fixture_schema EQUAL 1 OR NOT fixture_allocator STREQUAL "scudo" OR
   NOT fixture_version_type STREQUAL "NULL" OR NOT fixture_rss_type STREQUAL "NUMBER" OR
   fixture_json_size GREATER 1048576)
    message(FATAL_ERROR "replacement result changed schema v1 or exceeded the output cap: ${fixture_output}")
endif()

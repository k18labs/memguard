file(MAKE_DIRECTORY "${TEST_DIRECTORY}")
foreach(format IN ITEMS json sarif)
    execute_process(COMMAND "${FIXTURE}" "${format}" WORKING_DIRECTORY "${TEST_DIRECTORY}"
        RESULT_VARIABLE fixture_status OUTPUT_VARIABLE base ERROR_VARIABLE error)
    if(NOT fixture_status STREQUAL "0" OR NOT base MATCHES "^0x[1-9a-f][0-9a-f]*$")
        message(FATAL_ERROR "Capture fixture failed: ${fixture_status} ${base} ${error}")
    endif()
    execute_process(
        COMMAND "${MEMGUARD_CLI}" symbolize "${TEST_DIRECTORY}/memguard-report.${format}"
            --module-base "${base}=${IMAGE}"
        RESULT_VARIABLE status OUTPUT_VARIABLE result ERROR_VARIABLE error)
    if(NOT status STREQUAL "0")
        message(FATAL_ERROR "Could not symbolize captured ${format} frames: ${status} ${error}")
    endif()
    string(JSON input_format GET "${result}" source_format)
    string(JSON frame_count LENGTH "${result}" frames)
    if(NOT input_format STREQUAL format OR frame_count EQUAL 0)
        message(FATAL_ERROR "Unexpected source format or empty frame list: ${result}")
    endif()
    math(EXPR last_frame "${frame_count} - 1")
    set(found FALSE)
    foreach(index RANGE "${last_frame}")
        string(JSON name ERROR_VARIABLE missing_name GET "${result}" frames "${index}" function)
        if(NOT name STREQUAL "memguard_capture_fixture_frame")
            continue()
        endif()
        string(JSON status GET "${result}" frames "${index}" status)
        string(JSON file GET "${result}" frames "${index}" file)
        string(JSON line GET "${result}" frames "${index}" line)
        string(JSON reported_base GET "${result}" frames "${index}" module_base)
        if(status STREQUAL "resolved" AND file STREQUAL "capture_symbolization_fixture.cpp"
           AND line GREATER 0 AND reported_base STREQUAL base)
            set(found TRUE)
        endif()
    endforeach()
    if(NOT found)
        message(FATAL_ERROR "Captured ${format} frames did not resolve to the expected function/source: ${result}")
    endif()
endforeach()
# A mapped address beyond the native image's address range is a report error.
set(outside_image "${TEST_DIRECTORY}/outside-image.json")
file(WRITE "${outside_image}"
    "{\"schema_version\":1,\"events\":[{\"stack_trace\":[\"0xffffffffffffffff\"],\"stack_module_bases\":[\"${base}\"]}]}")
execute_process(
    COMMAND "${MEMGUARD_CLI}" symbolize "${outside_image}" --module-base "${base}=${IMAGE}"
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT status STREQUAL "1" OR NOT error MATCHES "frame offset" OR NOT output STREQUAL "")
    message(FATAL_ERROR "An out-of-range address did not fail as expected: ${status} ${output} ${error}")
endif()

if(NOT DEFINED MEMGUARD_CLI)
    message(FATAL_ERROR "MEMGUARD_CLI is required")
endif()

set(fixture_dir "${CMAKE_CURRENT_LIST_DIR}/../fixtures/reports")
set(work "${CMAKE_CURRENT_BINARY_DIR}/inspect-module-bases")
file(MAKE_DIRECTORY "${work}")

foreach(fixture sample sample_with_stack sample_with_module_bases)
    execute_process(
        COMMAND "${MEMGUARD_CLI}" inspect "${fixture_dir}/${fixture}.json"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT result STREQUAL "0" OR NOT output MATCHES "memguard report \\(schema 1\\)")
        message(SEND_ERROR "Inspect rejected ${fixture} (${result}): ${error}")
    endif()
endforeach()

file(READ "${fixture_dir}/sample_with_stack.json" legacy_report)
function(check_stack_fields case_name fields expected_status)
    string(REPLACE [=["stack_trace":["0x1234","0xabcdef"]]=] "${fields}" report "${legacy_report}")
    set(path "${work}/${case_name}.json")
    file(WRITE "${path}" "${report}")
    execute_process(
        COMMAND "${MEMGUARD_CLI}" inspect "${path}"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT result STREQUAL "${expected_status}")
        message(SEND_ERROR "Inspect returned ${result} for ${case_name}, expected ${expected_status}")
    elseif(expected_status STREQUAL "1" AND NOT error MATCHES "invalid schema-v1 JSON report")
        message(SEND_ERROR "Inspect did not report invalid schema for ${case_name}: ${error}")
    endif()
endfunction()

check_stack_fields(non_array_bases [=["stack_trace":["0x1"],"stack_module_bases":"0x0"]=] 1)
check_stack_fields(numeric_base [=["stack_trace":["0x1"],"stack_module_bases":[0]]=] 1)
check_stack_fields(invalid_hex_base [=["stack_trace":["0x1"],"stack_module_bases":["0xg"]]=] 1)
check_stack_fields(overflow_base [=["stack_trace":["0x1"],"stack_module_bases":["0x10000000000000000"]]=] 1)
check_stack_fields(unequal_lengths [=["stack_trace":["0x1","0x2"],"stack_module_bases":["0x0"]]=] 1)
check_stack_fields(missing_trace [=["stack_module_bases":[]]=] 1)
check_stack_fields(non_array_trace [=["stack_trace":"0x1","stack_module_bases":["0x0"]]=] 1)
check_stack_fields(invalid_hex_frame [=["stack_trace":["0x"],"stack_module_bases":["0x0"]]=] 1)
check_stack_fields(zero_frame [=["stack_trace":["0x0"],"stack_module_bases":["0x0"]]=] 1)

set(eight_frames [=["0x1","0x2","0x3","0x4","0x5","0x6","0x7","0x8"]=])
set(eight_bases [=["0x0","0x0","0x0","0x0","0x0","0x0","0x0","0x0"]=])
check_stack_fields(eight_frames "\"stack_trace\":[${eight_frames}],\"stack_module_bases\":[${eight_bases}]" 0)
check_stack_fields(nine_frames "\"stack_trace\":[${eight_frames},\"0x9\"],\"stack_module_bases\":[${eight_bases},\"0x0\"]" 1)

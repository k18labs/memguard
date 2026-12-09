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
check_stack_fields(base_above_address [=["stack_trace":["0x1"],"stack_module_bases":["0x2"]]=] 1)
check_stack_fields(zero_frame [=["stack_trace":["0x0"],"stack_module_bases":["0x0"]]=] 1)

set(eight_frames [=["0x1","0x2","0x3","0x4","0x5","0x6","0x7","0x8"]=])
set(eight_bases [=["0x0","0x0","0x0","0x0","0x0","0x0","0x0","0x0"]=])
check_stack_fields(eight_frames "\"stack_trace\":[${eight_frames}],\"stack_module_bases\":[${eight_bases}]" 0)
check_stack_fields(nine_frames "\"stack_trace\":[${eight_frames},\"0x9\"],\"stack_module_bases\":[${eight_bases},\"0x0\"]" 1)

set(sarif_fixture "${fixture_dir}/sample_legacy_with_stack_sarif.fixture")
execute_process(
    COMMAND "${MEMGUARD_CLI}" inspect "${sarif_fixture}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result STREQUAL "0" OR NOT output MATCHES "profile: balanced" OR
   NOT output MATCHES "events: 1" OR NOT output MATCHES "dropped events: 2" OR
   NOT output MATCHES "omitted events: 1")
    message(SEND_ERROR "Inspect did not summarize legacy SARIF (${result}): ${output}${error}")
endif()

file(READ "${sarif_fixture}" legacy_sarif)
set(with_bases [=["stack_trace":["0x1234","0xabcdef"],"stack_module_bases":["0x4321","0x0"]]=])
string(REPLACE [=["stack_trace":["0x1234","0xabcdef"]]=] "${with_bases}" invalid_sarif "${legacy_sarif}")
file(WRITE "${work}/invalid.sarif" "${invalid_sarif}")
execute_process(
    COMMAND "${MEMGUARD_CLI}" inspect "${work}/invalid.sarif"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result STREQUAL "1" OR NOT error MATCHES "invalid.*report")
    message(SEND_ERROR "Inspect accepted a SARIF module base above its frame: ${output}${error}")
endif()

execute_process(
    COMMAND "${MEMGUARD_CLI}" symbolize "${sarif_fixture}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result STREQUAL "0")
    message(SEND_ERROR "Symbolize rejected legacy SARIF: ${error}")
else()
    string(JSON status GET "${output}" frames 0 status)
    if(NOT status STREQUAL "unresolved")
        message(SEND_ERROR "Expected a legacy SARIF frame to remain unresolved: ${output}")
    endif()
endif()

function(check_sarif_summary filename content expected)
    set(path "${work}/${filename}.sarif")
    file(WRITE "${path}" "${content}")
    execute_process(COMMAND "${MEMGUARD_CLI}" inspect "${path}"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT result STREQUAL "${expected}")
        message(SEND_ERROR "Unexpected inspect result for ${filename} (${result}): ${output}${error}")
    endif()
    set(summary "${output}" PARENT_SCOPE)
    set(summary_error "${error}" PARENT_SCOPE)
endfunction()

string(JSON run GET "${legacy_sarif}" runs 0)
string(JSON run2 SET "${run}" properties profile [=["hardened"]=])
check_sarif_summary(multi_run "{\"version\":\"2.1.0\",\"runs\":[${run},${run2}]}" 0)
if(NOT summary MATCHES "profile: custom" OR NOT summary MATCHES "events: 2" OR
   NOT summary MATCHES "dropped events: 4" OR NOT summary MATCHES "omitted events: 2")
    message(SEND_ERROR "Inspect did not aggregate both SARIF runs: ${summary}")
endif()

string(JSON run_max SET "${run}" properties dropped_events 18446744073709551615)
check_sarif_summary(counter_overflow "{\"version\":\"2.1.0\",\"runs\":[${run},${run_max}]}" 1)
string(REPEAT " " 1048576 padding)
check_sarif_summary(oversized "${legacy_sarif}${padding}" 1)
if(NOT summary_error MATCHES "report exceeds 1 MiB")
    message(SEND_ERROR "Inspect did not report the oversized SARIF input: ${summary_error}")
endif()

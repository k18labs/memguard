if(NOT DEFINED MEMGUARD_CLI OR NOT DEFINED MEMGUARD_SOURCE_DIR OR NOT DEFINED MEMGUARD_TEST_DIR)
    message(FATAL_ERROR "MEMGUARD_CLI, MEMGUARD_SOURCE_DIR, and MEMGUARD_TEST_DIR are required")
endif()

set(work "${MEMGUARD_TEST_DIR}/persisted-report")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}/reports")
configure_file("${MEMGUARD_SOURCE_DIR}/tests/fixtures/reports/sample.json"
               "${work}/reports/memguard-report.json" COPYONLY)
configure_file("${MEMGUARD_SOURCE_DIR}/tests/fixtures/reports/sample_sarif.fixture"
               "${work}/reports/memguard-report.sarif" COPYONLY)
file(WRITE "${work}/config.toml"
     "schema_version = 1\n[runtime]\nprofile = \"balanced\"\n[diagnostics]\noutput = \"reports\"\nmax_report_bytes = 1048576\n")

execute_process(
    COMMAND "${MEMGUARD_CLI}" report --format json --config config.toml
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE json_result OUTPUT_VARIABLE json_output ERROR_VARIABLE json_error)
if(NOT json_result EQUAL 0 OR NOT json_output MATCHES "\"timestamp_ns\":123")
    message(FATAL_ERROR "persisted JSON artifact was not printed (${json_result}): ${json_error}")
endif()

execute_process(
    COMMAND "${MEMGUARD_CLI}" report --format sarif --config config.toml
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE sarif_result OUTPUT_VARIABLE sarif_output ERROR_VARIABLE sarif_error)
if(NOT sarif_result EQUAL 0 OR NOT sarif_output MATCHES "\"version\":\"2.1.0\"" OR
   NOT sarif_output MATCHES "MG004")
    message(FATAL_ERROR "persisted SARIF artifact was not printed (${sarif_result}): ${sarif_error}")
endif()

file(WRITE "${work}/missing.toml"
     "schema_version = 1\n[diagnostics]\noutput = \"does-not-exist\"\n")
execute_process(
    COMMAND "${MEMGUARD_CLI}" report --format json --config missing.toml
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE missing_result OUTPUT_VARIABLE missing_output ERROR_VARIABLE missing_error)
if(missing_result EQUAL 0 OR NOT missing_error MATCHES "cannot open persisted report")
    message(FATAL_ERROR "missing report should have a clear error: ${missing_error}")
endif()

file(REMOVE "${work}/reports/memguard-report.sarif")
execute_process(
    COMMAND "${MEMGUARD_CLI}" report --format sarif --config config.toml
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE mismatch_result OUTPUT_VARIABLE mismatch_output ERROR_VARIABLE mismatch_error)
if(mismatch_result EQUAL 0 OR NOT mismatch_error MATCHES "cannot open persisted report")
    message(FATAL_ERROR "missing format-matched SARIF artifact should fail clearly: ${mismatch_error}")
endif()

file(WRITE "${work}/small-limit.toml"
     "schema_version = 1\n[diagnostics]\noutput = \"reports\"\nmax_report_bytes = 64\n")
execute_process(
    COMMAND "${MEMGUARD_CLI}" report --format json --config small-limit.toml
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE limited_result OUTPUT_VARIABLE limited_output ERROR_VARIABLE limited_error)
if(limited_result EQUAL 0 OR NOT limited_error MATCHES "exceeds configured byte limit")
    message(FATAL_ERROR "configured report limit should be enforced: ${limited_error}")
endif()

string(REPEAT "x" 1048577 oversized)
file(WRITE "${work}/reports/memguard-report.json" "${oversized}")
execute_process(
    COMMAND "${MEMGUARD_CLI}" report --format json --config config.toml
    WORKING_DIRECTORY "${work}"
    RESULT_VARIABLE oversized_result OUTPUT_VARIABLE oversized_output ERROR_VARIABLE oversized_error)
if(oversized_result EQUAL 0 OR NOT oversized_error MATCHES "exceeds the 1 MiB read limit")
    message(FATAL_ERROR "oversized report should be rejected: ${oversized_error}")
endif()

file(REMOVE_RECURSE "${work}")

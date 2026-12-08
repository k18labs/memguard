execute_process(
    COMMAND "${CMAKE_COMMAND}" --install "${MEMGUARD_BUILD_DIR}"
        --prefix "${MEMGUARD_INSTALL_DIR}" --config "${MEMGUARD_BUILD_CONFIG}"
    RESULT_VARIABLE install_result
)
if(NOT install_result EQUAL 0)
    message(FATAL_ERROR "memguard install failed with exit code ${install_result}")
endif()
if(NOT EXISTS "${MEMGUARD_INSTALL_DIR}/share/licenses/memguard/LICENSE")
    message(FATAL_ERROR "Apache-2.0 license was not installed with memguard")
endif()

set(configure_command
    "${CMAKE_COMMAND}"
    -S "${MEMGUARD_CONSUMER_SOURCE}"
    -B "${MEMGUARD_CONSUMER_BUILD}"
    "-DCMAKE_PREFIX_PATH=${MEMGUARD_INSTALL_DIR}"
    "-DCMAKE_C_COMPILER=${MEMGUARD_C_COMPILER}"
    "-DCMAKE_CXX_COMPILER=${MEMGUARD_CXX_COMPILER}"
    "-DCMAKE_CXX_FLAGS=${MEMGUARD_CXX_FLAGS}"
    "-DCMAKE_EXE_LINKER_FLAGS=${MEMGUARD_EXE_LINKER_FLAGS}"
)
if(NOT MEMGUARD_MULTI_CONFIG)
    list(APPEND configure_command "-DCMAKE_BUILD_TYPE=${MEMGUARD_BUILD_CONFIG}")
endif()
if(NOT MEMGUARD_GENERATOR STREQUAL "")
    list(APPEND configure_command -G "${MEMGUARD_GENERATOR}")
endif()
if(NOT MEMGUARD_PLATFORM STREQUAL "")
    list(APPEND configure_command -A "${MEMGUARD_PLATFORM}")
endif()
if(NOT MEMGUARD_TOOLSET STREQUAL "")
    list(APPEND configure_command -T "${MEMGUARD_TOOLSET}")
endif()

execute_process(COMMAND ${configure_command} RESULT_VARIABLE configure_result)
if(NOT configure_result EQUAL 0)
    message(FATAL_ERROR "package consumer configure failed with exit code ${configure_result}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${MEMGUARD_CONSUMER_BUILD}"
        --config "${MEMGUARD_BUILD_CONFIG}" --parallel
    RESULT_VARIABLE build_result
)
if(NOT build_result EQUAL 0)
    message(FATAL_ERROR "package consumer build failed with exit code ${build_result}")
endif()

set(consumer_executable_dir "${MEMGUARD_CONSUMER_BUILD}")
if(MEMGUARD_MULTI_CONFIG)
    set(consumer_executable_dir "${MEMGUARD_CONSUMER_BUILD}/${MEMGUARD_BUILD_CONFIG}")
endif()

execute_process(
    COMMAND "${consumer_executable_dir}/memguard_package_consumer${EXECUTABLE_SUFFIX}"
    RESULT_VARIABLE run_result
)
if(NOT run_result EQUAL 0)
    message(FATAL_ERROR "package consumer run failed with exit code ${run_result}")
endif()

execute_process(
    COMMAND "${consumer_executable_dir}/memguard_shared_package_consumer${EXECUTABLE_SUFFIX}"
    WORKING_DIRECTORY "${MEMGUARD_INSTALL_DIR}/bin"
    RESULT_VARIABLE run_result
)
if(NOT run_result EQUAL 0)
    message(FATAL_ERROR "package consumer run failed with exit code ${run_result}")
endif()

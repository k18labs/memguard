cmake_minimum_required(VERSION 3.25)

project(memguard VERSION 0.1.0 LANGUAGES C CXX)

include(CTest)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
find_package(Threads REQUIRED)

option(MEMGUARD_BUILD_TESTS "Build memguard's test suite" ${BUILD_TESTING})
option(MEMGUARD_BUILD_SHARED "Build a shared memguard core library" ON)
option(MEMGUARD_BUILD_EXAMPLES "Build the C and C++ integration examples" ON)
option(MEMGUARD_ENABLE_FAULT_NOTIFICATIONS "Install process-wide OS access-fault notifications" ON)
option(MEMGUARD_BENCH_ENABLE_OPTIONAL_ALLOCATORS
    "Enable local mimalloc and jemalloc adapters in the benchmark CLI" OFF)
option(MEMGUARD_BENCH_ENABLE_SQLITE "Enable the optional SQLite database workload in the benchmark CLI" OFF)
option(MEMGUARD_BUILD_FUZZERS "Build Clang libFuzzer targets for parser and allocation inputs" OFF)

if(MEMGUARD_BENCH_ENABLE_SQLITE)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        message(FATAL_ERROR "MEMGUARD_BENCH_ENABLE_SQLITE is currently supported on Linux only")
    endif()
    find_package(SQLite3 REQUIRED)
endif()

if(MEMGUARD_BUILD_FUZZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "MEMGUARD_BUILD_FUZZERS requires Clang with libFuzzer support")
    endif()
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        message(FATAL_ERROR "MEMGUARD_BUILD_FUZZERS is currently supported on Linux only")
    endif()
    if(NOT MEMGUARD_BUILD_TESTS)
        message(FATAL_ERROR "MEMGUARD_BUILD_FUZZERS requires MEMGUARD_BUILD_TESTS=ON")
    endif()
endif()

add_library(memguard_core STATIC
    src/core/checked_math.cpp
    src/alloc/allocator.cpp
    src/alloc/slab_pool.cpp
    src/alloc/span_pool.cpp
    src/abi/c_api.cpp
    src/meta/metadata_store.cpp
    src/policy/config.cpp
    src/platform/virtual_memory.cpp
    src/platform/fault_region_registry.cpp
    src/platform/stack_trace.cpp
    src/platform/emergency_report.cpp
    src/report/atomic_report.cpp
    src/report/json_report.cpp
)
add_library(memguard::core ALIAS memguard_core)
if(MEMGUARD_BUILD_FUZZERS)
    target_compile_options(memguard_core PRIVATE -fsanitize=fuzzer-no-link,address,undefined -fno-omit-frame-pointer)
    target_link_options(memguard_core INTERFACE -fsanitize=address,undefined)
endif()
target_compile_features(memguard_core PUBLIC cxx_std_20)
target_link_libraries(memguard_core PUBLIC Threads::Threads)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(memguard_core PRIVATE ${CMAKE_DL_LIBS})
endif()
target_include_directories(memguard_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
set_target_properties(memguard_core PROPERTIES
    EXPORT_NAME core
    CXX_EXTENSIONS OFF
    POSITION_INDEPENDENT_CODE ON
)

if(MEMGUARD_BUILD_SHARED)
    add_library(memguard_shared SHARED
        src/core/checked_math.cpp
        src/alloc/allocator.cpp
        src/alloc/slab_pool.cpp
        src/alloc/span_pool.cpp
        src/abi/c_api.cpp
        src/meta/metadata_store.cpp
        src/policy/config.cpp
        src/platform/virtual_memory.cpp
        src/platform/fault_region_registry.cpp
        src/platform/stack_trace.cpp
        src/platform/emergency_report.cpp
        src/report/atomic_report.cpp
        src/report/json_report.cpp
    )
    add_library(memguard::shared ALIAS memguard_shared)
    target_compile_features(memguard_shared PUBLIC cxx_std_20)
    target_link_libraries(memguard_shared PUBLIC Threads::Threads)
    target_include_directories(memguard_shared
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )
    set_target_properties(memguard_shared PROPERTIES
        EXPORT_NAME shared
        OUTPUT_NAME memguard
        CXX_EXTENSIONS OFF
        VERSION ${PROJECT_VERSION}
        SOVERSION 0
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN YES
    )
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_link_libraries(memguard_shared PRIVATE ${CMAKE_DL_LIBS})
        target_link_options(memguard_shared PRIVATE
            "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/src/abi/memguard.map")
    endif()
    target_compile_definitions(memguard_shared
        PRIVATE MEMGUARD_USE_SHARED MEMGUARD_BUILDING_SHARED
        INTERFACE MEMGUARD_USE_SHARED
    )
    if(WIN32)
        set_target_properties(memguard_shared PROPERTIES PREFIX "")
    endif()
endif()

if(MEMGUARD_BUILD_TESTS)
    target_compile_definitions(memguard_core PRIVATE MEMGUARD_ENABLE_TEST_HOOKS)
endif()
if(MEMGUARD_ENABLE_FAULT_NOTIFICATIONS)
    target_compile_definitions(memguard_core PRIVATE MEMGUARD_ENABLE_FAULT_NOTIFICATIONS)
    if(MEMGUARD_BUILD_SHARED)
        target_compile_definitions(memguard_shared PRIVATE MEMGUARD_ENABLE_FAULT_NOTIFICATIONS)
    endif()
endif()

if(WIN32)
    set(MEMGUARD_BENCH_PROCESS_RUNNER src/benchmark/process_runner_windows.cpp)
else()
    set(MEMGUARD_BENCH_PROCESS_RUNNER src/benchmark/process_runner_linux.cpp)
endif()
add_library(memguard_benchmark OBJECT src/benchmark/allocator_backend.cpp src/benchmark/optional_backends.cpp
    src/benchmark/request_cache.cpp src/benchmark/route_index.cpp src/benchmark/worker.cpp
    src/cli/process_memory.cpp ${MEMGUARD_BENCH_PROCESS_RUNNER})
if(MEMGUARD_BENCH_ENABLE_SQLITE)
    target_sources(memguard_benchmark PRIVATE src/benchmark/sqlite_workload.cpp)
    target_compile_definitions(memguard_benchmark PUBLIC MEMGUARD_BENCH_HAS_SQLITE=1)
    target_link_libraries(memguard_benchmark PUBLIC SQLite::SQLite3)
endif()
target_compile_features(memguard_benchmark PUBLIC cxx_std_20)
target_include_directories(memguard_benchmark PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/benchmark)
target_compile_definitions(memguard_benchmark PRIVATE MEMGUARD_VERSION="${PROJECT_VERSION}")
target_link_libraries(memguard_benchmark PUBLIC memguard::core)
if(WIN32)
    target_link_libraries(memguard_benchmark PUBLIC Psapi)
endif()

set(MEMGUARD_BENCH_OPTIONAL_RUNTIME_LIBRARIES ${CMAKE_DL_LIBS})
if(MEMGUARD_BENCH_ENABLE_OPTIONAL_ALLOCATORS)
    find_package(mimalloc CONFIG QUIET)
    if(TARGET mimalloc)
        get_target_property(MEMGUARD_BENCH_MIMALLOC_INCLUDE_DIR mimalloc INTERFACE_INCLUDE_DIRECTORIES)
        get_target_property(MEMGUARD_BENCH_MIMALLOC_LIBRARY mimalloc IMPORTED_LOCATION)
        if(NOT MEMGUARD_BENCH_MIMALLOC_LIBRARY)
            get_target_property(mimalloc_configs mimalloc IMPORTED_CONFIGURATIONS)
            foreach(config IN LISTS mimalloc_configs)
                get_target_property(MEMGUARD_BENCH_MIMALLOC_LIBRARY mimalloc "IMPORTED_LOCATION_${config}")
                if(MEMGUARD_BENCH_MIMALLOC_LIBRARY)
                    break()
                endif()
            endforeach()
        endif()
    endif()
    if(MEMGUARD_BENCH_MIMALLOC_LIBRARY AND EXISTS "${MEMGUARD_BENCH_MIMALLOC_LIBRARY}")
        if((WIN32 AND NOT MEMGUARD_BENCH_MIMALLOC_LIBRARY MATCHES "\\.dll$") OR
           (NOT WIN32 AND NOT MEMGUARD_BENCH_MIMALLOC_LIBRARY MATCHES "\\.so(\\.[0-9]+)*$"))
            set(MEMGUARD_BENCH_MIMALLOC_LIBRARY "")
        endif()
    else()
        set(MEMGUARD_BENCH_MIMALLOC_LIBRARY "")
    endif()
    if(NOT MEMGUARD_BENCH_MIMALLOC_INCLUDE_DIR OR NOT MEMGUARD_BENCH_MIMALLOC_LIBRARY)
        find_path(MEMGUARD_BENCH_MIMALLOC_INCLUDE_DIR mimalloc.h)
        if(WIN32)
            find_file(MEMGUARD_BENCH_MIMALLOC_LIBRARY NAMES mimalloc.dll libmimalloc.dll
                HINTS ${CMAKE_PREFIX_PATH} PATH_SUFFIXES bin lib)
        else()
            find_library(MEMGUARD_BENCH_MIMALLOC_LIBRARY NAMES mimalloc)
        endif()
    endif()
    if(MEMGUARD_BENCH_MIMALLOC_LIBRARY AND EXISTS "${MEMGUARD_BENCH_MIMALLOC_LIBRARY}")
        if((WIN32 AND NOT MEMGUARD_BENCH_MIMALLOC_LIBRARY MATCHES "\\.dll$") OR
           (NOT WIN32 AND NOT MEMGUARD_BENCH_MIMALLOC_LIBRARY MATCHES "\\.so(\\.[0-9]+)*$"))
            set(MEMGUARD_BENCH_MIMALLOC_LIBRARY "")
        endif()
    else()
        set(MEMGUARD_BENCH_MIMALLOC_LIBRARY "")
    endif()
    if(MEMGUARD_BENCH_MIMALLOC_INCLUDE_DIR AND MEMGUARD_BENCH_MIMALLOC_LIBRARY)
        file(TO_CMAKE_PATH "${MEMGUARD_BENCH_MIMALLOC_LIBRARY}" mimalloc_library_path)
        target_include_directories(memguard_benchmark PRIVATE ${MEMGUARD_BENCH_MIMALLOC_INCLUDE_DIR})
        target_compile_definitions(memguard_benchmark PRIVATE MEMGUARD_BENCH_HAS_MIMALLOC
            "MEMGUARD_BENCH_MIMALLOC_LIBRARY_PATH=\"${mimalloc_library_path}\"")
        list(APPEND MEMGUARD_BENCH_OPTIONAL_RUNTIME_LIBRARIES ${CMAKE_DL_LIBS})
        message(STATUS "Benchmark allocator mimalloc: available")
    else()
        message(STATUS "Benchmark allocator mimalloc: unavailable (install a local development package)")
    endif()

    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(MEMGUARD_BENCH_JEMALLOC QUIET IMPORTED_TARGET jemalloc)
    endif()
    if(TARGET PkgConfig::MEMGUARD_BENCH_JEMALLOC)
        set(MEMGUARD_BENCH_JEMALLOC_INCLUDE_DIR ${MEMGUARD_BENCH_JEMALLOC_INCLUDE_DIRS})
        if(WIN32)
            find_file(MEMGUARD_BENCH_JEMALLOC_LIBRARY NAMES jemalloc.dll libjemalloc.dll
                HINTS ${MEMGUARD_BENCH_JEMALLOC_LIBRARY_DIRS} ${CMAKE_PREFIX_PATH}
                PATH_SUFFIXES bin lib)
        else()
            find_library(MEMGUARD_BENCH_JEMALLOC_LIBRARY NAMES jemalloc
                HINTS ${MEMGUARD_BENCH_JEMALLOC_LIBRARY_DIRS})
        endif()
    endif()
    if(NOT MEMGUARD_BENCH_JEMALLOC_INCLUDE_DIR OR NOT MEMGUARD_BENCH_JEMALLOC_LIBRARY)
        find_path(MEMGUARD_BENCH_JEMALLOC_INCLUDE_DIR jemalloc/jemalloc.h)
        if(WIN32)
            find_file(MEMGUARD_BENCH_JEMALLOC_LIBRARY NAMES jemalloc.dll libjemalloc.dll
                HINTS ${CMAKE_PREFIX_PATH} PATH_SUFFIXES bin lib)
        else()
            find_library(MEMGUARD_BENCH_JEMALLOC_LIBRARY NAMES jemalloc)
        endif()
    endif()
    if(MEMGUARD_BENCH_JEMALLOC_LIBRARY AND EXISTS "${MEMGUARD_BENCH_JEMALLOC_LIBRARY}")
        if((WIN32 AND NOT MEMGUARD_BENCH_JEMALLOC_LIBRARY MATCHES "\\.dll$") OR
           (NOT WIN32 AND NOT MEMGUARD_BENCH_JEMALLOC_LIBRARY MATCHES "\\.so(\\.[0-9]+)*$"))
            set(MEMGUARD_BENCH_JEMALLOC_LIBRARY "")
        endif()
    else()
        set(MEMGUARD_BENCH_JEMALLOC_LIBRARY "")
    endif()
    if(MEMGUARD_BENCH_JEMALLOC_INCLUDE_DIR AND MEMGUARD_BENCH_JEMALLOC_LIBRARY)
        file(TO_CMAKE_PATH "${MEMGUARD_BENCH_JEMALLOC_LIBRARY}" jemalloc_library_path)
        target_include_directories(memguard_benchmark PRIVATE ${MEMGUARD_BENCH_JEMALLOC_INCLUDE_DIR})
        target_compile_definitions(memguard_benchmark PRIVATE MEMGUARD_BENCH_HAS_JEMALLOC
            "MEMGUARD_BENCH_JEMALLOC_LIBRARY_PATH=\"${jemalloc_library_path}\"")
        list(APPEND MEMGUARD_BENCH_OPTIONAL_RUNTIME_LIBRARIES ${CMAKE_DL_LIBS})
        message(STATUS "Benchmark allocator jemalloc: available")
    else()
        message(STATUS "Benchmark allocator jemalloc: unavailable (install a local development package)")
    endif()
endif()
list(REMOVE_DUPLICATES MEMGUARD_BENCH_OPTIONAL_RUNTIME_LIBRARIES)

add_executable(memguard_cli src/cli/main.cpp src/cli/launcher.cpp src/cli/symbolization_report.cpp)
set_target_properties(memguard_cli PROPERTIES OUTPUT_NAME memguard)
target_compile_features(memguard_cli PRIVATE cxx_std_20)
target_link_libraries(memguard_cli PRIVATE memguard_benchmark ${MEMGUARD_BENCH_OPTIONAL_RUNTIME_LIBRARIES})
if(WIN32)
    include(CheckCXXSourceCompiles)
    check_cxx_source_compiles("
        #if defined(_M_ARM64EC) || (!defined(_M_X64) && !defined(__x86_64__) && \
                                     !defined(_M_ARM64) && !defined(__aarch64__))
        #error The Windows symbolizer requires x86-64 or ARM64.
        #endif
        int main() { return 0; }
    " MEMGUARD_WINDOWS_SUPPORTED_64BIT)
    if(MEMGUARD_WINDOWS_SUPPORTED_64BIT)
        add_library(memguard_windows_symbolizer OBJECT src/symbol/windows_symbolizer.cpp)
        target_compile_features(memguard_windows_symbolizer PUBLIC cxx_std_20)
        target_include_directories(memguard_windows_symbolizer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/symbol)
        target_link_libraries(memguard_windows_symbolizer PUBLIC dbghelp)
        target_link_libraries(memguard_cli PRIVATE memguard_windows_symbolizer)
        target_compile_definitions(memguard_cli PRIVATE MEMGUARD_HAS_WINDOWS_SYMBOLIZATION)
    endif()
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include(CheckCXXSourceCompiles)
    check_cxx_source_compiles("
        #if !defined(__x86_64__) && !defined(__aarch64__)
        #error The Linux symbolizer requires x86-64 or ARM64.
        #endif
        static_assert(sizeof(void*) == 8, \"The Linux symbolizer requires 64-bit addresses.\");
        int main() { return 0; }
    " MEMGUARD_LINUX_SUPPORTED_64BIT)
    if(MEMGUARD_LINUX_SUPPORTED_64BIT)
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(MEMGUARD_LIBDW QUIET IMPORTED_TARGET libdw>=0.171 libelf)
        endif()
        if(TARGET PkgConfig::MEMGUARD_LIBDW)
            add_library(memguard_linux_symbolizer OBJECT src/symbol/linux_symbolizer.cpp)
            target_compile_features(memguard_linux_symbolizer PUBLIC cxx_std_20)
            target_include_directories(memguard_linux_symbolizer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/symbol)
            target_link_libraries(memguard_linux_symbolizer PUBLIC PkgConfig::MEMGUARD_LIBDW)
            target_link_libraries(memguard_cli PRIVATE memguard_linux_symbolizer)
            target_compile_definitions(memguard_cli PRIVATE MEMGUARD_HAS_LINUX_SYMBOLIZATION)
            message(STATUS "Linux offline symbolization: available (libdwfl)")
        else()
            message(STATUS "Linux offline symbolization: unavailable (libdwfl not found)")
        endif()
    else()
        message(STATUS "Linux offline symbolization: unavailable (requires x86-64 or ARM64)")
    endif()
endif()
target_compile_definitions(memguard_cli PRIVATE MEMGUARD_VERSION="${PROJECT_VERSION}")
install(TARGETS memguard_cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(MEMGUARD_BUILD_EXAMPLES)
    add_executable(memguard_c_example examples/c_api.c)
    target_link_libraries(memguard_c_example PRIVATE memguard::core)

    add_executable(memguard_cpp_example examples/cpp_raii.cpp)
    target_compile_features(memguard_cpp_example PRIVATE cxx_std_20)
    target_link_libraries(memguard_cpp_example PRIVATE memguard::core)

    if(MEMGUARD_BUILD_SHARED)
        add_executable(memguard_run_fixture examples/run_fixture.c)
        # The C fixture may link an instrumented C++ shared library. Use the
        # C++ driver at link time so Clang includes the C++ UBSan runtime.
        set_property(TARGET memguard_run_fixture PROPERTY LINKER_LANGUAGE CXX)
        target_link_libraries(memguard_run_fixture PRIVATE memguard::shared)
    endif()
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(memguard_core PRIVATE -Wall -Wextra -Wpedantic)
    if(MEMGUARD_BUILD_SHARED)
        target_compile_options(memguard_shared PRIVATE -Wall -Wextra -Wpedantic)
    endif()
elseif(MSVC)
    target_compile_options(memguard_core PRIVATE /W4 /permissive-)
    if(MEMGUARD_BUILD_SHARED)
        target_compile_options(memguard_shared PRIVATE /W4 /permissive-)
    endif()
endif()

if(MEMGUARD_BUILD_TESTS AND BUILD_TESTING)
    add_test(NAME memguard.c_api_snapshot
        COMMAND ${CMAKE_COMMAND}
            "-DMEMGUARD_PUBLIC_HEADER=${CMAKE_CURRENT_SOURCE_DIR}/include/memguard/memguard.h"
            "-DMEMGUARD_API_SNAPSHOT=${CMAKE_CURRENT_SOURCE_DIR}/tests/abi/c_api_v0.1.snapshot"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/abi/check_c_api_snapshot.cmake)

    add_test(NAME memguard.v1_abi_candidate
        COMMAND ${CMAKE_COMMAND}
            "-DMEMGUARD_API_SNAPSHOT=${CMAKE_CURRENT_SOURCE_DIR}/tests/abi/c_api_v0.1.snapshot"
            "-DMEMGUARD_ABI_CANDIDATE=${CMAKE_CURRENT_SOURCE_DIR}/docs/api/v1-abi-candidate.md"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/abi/check_v1_abi_candidate.cmake)

    if(MEMGUARD_BUILD_SHARED AND UNIX AND NOT APPLE)
        add_test(NAME memguard.shared_exports
            COMMAND ${CMAKE_COMMAND}
                "-DMEMGUARD_NM=${CMAKE_NM}"
                "-DMEMGUARD_SHARED_LIBRARY=$<TARGET_FILE:memguard_shared>"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/abi/check_elf_exports.cmake)
    endif()
    if(MEMGUARD_BUILD_SHARED AND WIN32 AND MSVC)
        get_filename_component(MEMGUARD_COMPILER_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
        find_program(MEMGUARD_DUMPBIN_EXECUTABLE NAMES dumpbin.exe dumpbin
            HINTS "${MEMGUARD_COMPILER_BIN_DIR}" REQUIRED)
        add_test(NAME memguard.shared_exports
            COMMAND ${CMAKE_COMMAND}
                "-DMEMGUARD_DUMPBIN=${MEMGUARD_DUMPBIN_EXECUTABLE}"
                "-DMEMGUARD_SHARED_LIBRARY=$<TARGET_FILE:memguard_shared>"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/abi/check_windows_exports.cmake)
    endif()

    add_executable(memguard_checked_math_test tests/unit/core/checked_math_test.cpp)
    target_link_libraries(memguard_checked_math_test PRIVATE memguard::core)
    add_test(NAME memguard.checked_math COMMAND memguard_checked_math_test)

    add_executable(memguard_virtual_memory_test tests/unit/platform/virtual_memory_test.cpp)
    target_link_libraries(memguard_virtual_memory_test PRIVATE memguard::core)
    add_test(NAME memguard.virtual_memory COMMAND memguard_virtual_memory_test)

    add_executable(memguard_stack_trace_test tests/unit/platform/stack_trace_test.cpp)
    target_link_libraries(memguard_stack_trace_test PRIVATE memguard::core)
    add_test(NAME memguard.stack_trace COMMAND memguard_stack_trace_test)

    add_executable(memguard_stack_trace_event_test tests/diagnostics/stack_trace_event_test.cpp)
    target_link_libraries(memguard_stack_trace_event_test PRIVATE memguard::core)
    target_include_directories(memguard_stack_trace_event_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/platform)
    add_test(NAME memguard.stack_trace_events COMMAND memguard_stack_trace_event_test)
    set_tests_properties(memguard.stack_trace_events PROPERTIES TIMEOUT 10)

    add_executable(memguard_metadata_test tests/unit/meta/metadata_store_test.cpp)
    target_link_libraries(memguard_metadata_test PRIVATE memguard::core)
    add_test(NAME memguard.metadata_store COMMAND memguard_metadata_test)

    add_executable(memguard_event_buffer_test tests/unit/trace/event_buffer_test.cpp)
    target_link_libraries(memguard_event_buffer_test PRIVATE memguard::core)
    add_test(NAME memguard.event_buffer COMMAND memguard_event_buffer_test)

    add_executable(memguard_fault_region_registry_test
        tests/unit/platform/fault_region_registry_test.cpp)
    target_include_directories(memguard_fault_region_registry_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/platform)
    target_link_libraries(memguard_fault_region_registry_test PRIVATE memguard::core)
    add_test(NAME memguard.fault_region_registry COMMAND memguard_fault_region_registry_test)

    add_executable(memguard_config_test tests/unit/config/config_test.cpp)
    target_link_libraries(memguard_config_test PRIVATE memguard::core)
    add_test(NAME memguard.config COMMAND memguard_config_test)

    add_executable(memguard_config_fuzz_smoke_test tests/fuzz/config_parser_smoke_test.cpp)
    target_link_libraries(memguard_config_fuzz_smoke_test PRIVATE memguard::core)
    add_test(NAME memguard.config_fuzz_smoke COMMAND memguard_config_fuzz_smoke_test)

    add_executable(memguard_allocation_request_smoke_test tests/fuzz/allocation_request_smoke_test.cpp)
    target_link_libraries(memguard_allocation_request_smoke_test PRIVATE memguard::core)
    add_test(NAME memguard.allocation_request_fuzz_smoke COMMAND memguard_allocation_request_smoke_test)

    if(MEMGUARD_BUILD_FUZZERS)
        foreach(fuzz_target IN ITEMS config_parser allocation_request report_reader)
            if(fuzz_target STREQUAL "report_reader")
                add_executable(memguard_${fuzz_target}_fuzzer
                    tests/fuzz/${fuzz_target}_fuzzer.cpp
                    src/cli/symbolization_report.cpp)
                target_link_libraries(memguard_${fuzz_target}_fuzzer PRIVATE memguard::core)
            else()
                add_executable(memguard_${fuzz_target}_fuzzer tests/fuzz/${fuzz_target}_fuzzer.cpp)
                target_link_libraries(memguard_${fuzz_target}_fuzzer PRIVATE memguard::core)
            endif()
            target_compile_options(memguard_${fuzz_target}_fuzzer PRIVATE
                -fsanitize=fuzzer-no-link,address,undefined -fno-omit-frame-pointer)
            target_link_options(memguard_${fuzz_target}_fuzzer PRIVATE -fsanitize=fuzzer,address,undefined)
        endforeach()
    endif()

    add_executable(memguard_allocator_test tests/correctness/allocator_test.cpp)
    target_include_directories(memguard_allocator_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/alloc
        ${CMAKE_CURRENT_SOURCE_DIR}/src/platform)
    target_link_libraries(memguard_allocator_test PRIVATE memguard::core)
    if(MEMGUARD_ENABLE_FAULT_NOTIFICATIONS)
        target_compile_definitions(memguard_allocator_test PRIVATE MEMGUARD_TEST_FAULT_NOTIFICATIONS)
    endif()
    add_test(NAME memguard.allocator COMMAND memguard_allocator_test)

    add_executable(memguard_slab_pool_test tests/unit/alloc/slab_pool_test.cpp)
    target_include_directories(memguard_slab_pool_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/alloc)
    target_link_libraries(memguard_slab_pool_test PRIVATE memguard::core)
    add_test(NAME memguard.slab_pool COMMAND memguard_slab_pool_test)

    add_executable(memguard_span_pool_test tests/unit/alloc/span_pool_test.cpp)
    target_include_directories(memguard_span_pool_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/alloc)
    target_link_libraries(memguard_span_pool_test PRIVATE memguard::core)
    add_test(NAME memguard.span_pool COMMAND memguard_span_pool_test)

    add_executable(memguard_json_report_test tests/diagnostics/json_report_test.cpp)
    target_link_libraries(memguard_json_report_test PRIVATE memguard::core)
    add_test(NAME memguard.json_report COMMAND memguard_json_report_test)

    add_executable(memguard_sarif_report_test tests/diagnostics/sarif_report_test.cpp)
    target_link_libraries(memguard_sarif_report_test PRIVATE memguard::core)
    add_test(NAME memguard.sarif_report COMMAND memguard_sarif_report_test)

    add_executable(memguard_c_abi_test tests/abi/c_api_test.c)
    target_link_libraries(memguard_c_abi_test PRIVATE memguard::core)
    add_test(NAME memguard.c_abi COMMAND memguard_c_abi_test)
    if(MSVC)
        add_executable(memguard_c_abi_callconv_test tests/abi/callconv_test.c)
        target_compile_options(memguard_c_abi_callconv_test PRIVATE /Gz /Zc:enumTypes)
        target_link_libraries(memguard_c_abi_callconv_test PRIVATE memguard::core)
        add_test(NAME memguard.c_abi_calling_convention COMMAND memguard_c_abi_callconv_test)
    endif()

    add_executable(memguard_cpp_wrapper_test tests/compatibility/cpp_wrapper_test.cpp)
    target_link_libraries(memguard_cpp_wrapper_test PRIVATE memguard::core)
    add_test(NAME memguard.cpp_wrapper COMMAND memguard_cpp_wrapper_test)

    if(MEMGUARD_BUILD_EXAMPLES)
        add_test(NAME memguard.example.c COMMAND memguard_c_example)
        add_test(NAME memguard.example.cpp COMMAND memguard_cpp_example)
        if(MEMGUARD_BUILD_SHARED)
            add_test(NAME memguard.cli.run_profile
                COMMAND memguard_cli run --profile performance --
                    $<TARGET_FILE:memguard_run_fixture> --expect-pooled)
            add_test(NAME memguard.cli.run_config
                COMMAND memguard_cli run --config ${CMAKE_CURRENT_SOURCE_DIR}/configs/default.toml --
                    $<TARGET_FILE:memguard_run_fixture> --expect-guarded)
            add_test(NAME memguard.cli.run_unlinked
                COMMAND memguard_cli run -- $<TARGET_FILE:memguard_cli> version)
            set_tests_properties(memguard.cli.run_unlinked PROPERTIES WILL_FAIL TRUE)
            add_test(NAME memguard.cli.run_critical_corruption
                COMMAND ${CMAKE_COMMAND}
                    "-DMEMGUARD_CLI=$<TARGET_FILE:memguard_cli>"
                    "-DMEMGUARD_FIXTURE=$<TARGET_FILE:memguard_run_fixture>"
                    "-DMEMGUARD_ALLOCATOR_TEST=$<TARGET_FILE:memguard_allocator_test>"
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_critical_corruption.cmake)
            set_tests_properties(memguard.cli.run_critical_corruption PROPERTIES TIMEOUT 15)
            if(MEMGUARD_ENABLE_FAULT_NOTIFICATIONS)
                add_test(NAME memguard.cli.run_access_fault
                    COMMAND ${CMAKE_COMMAND}
                        "-DMEMGUARD_CLI=$<TARGET_FILE:memguard_cli>"
                        "-DMEMGUARD_FIXTURE=$<TARGET_FILE:memguard_run_fixture>"
                        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_access_fault.cmake)
                set_tests_properties(memguard.cli.run_access_fault PROPERTIES TIMEOUT 15)
            endif()
            add_test(NAME memguard.cli.run_exit_status
                COMMAND ${CMAKE_COMMAND}
                    "-DMEMGUARD_CLI=$<TARGET_FILE:memguard_cli>"
                    "-DMEMGUARD_FIXTURE=$<TARGET_FILE:memguard_run_fixture>"
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_exit_status.cmake)
        endif()
    endif()

    add_test(NAME memguard.cli.version COMMAND memguard_cli version)
    add_test(NAME memguard.cli.help COMMAND memguard_cli help)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_executable(memguard_launcher_elf_machine_test tests/cli/launcher_elf_machine_test.cpp)
        target_include_directories(memguard_launcher_elf_machine_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/cli)
        add_test(NAME memguard.cli.launcher_elf_machine COMMAND memguard_launcher_elf_machine_test)
        add_executable(memguard_launcher_elf_resource_test tests/cli/launcher_elf_resource_test.cpp)
        add_test(NAME memguard.cli.launcher_elf_resource
            COMMAND memguard_launcher_elf_resource_test $<TARGET_FILE:memguard_cli>)
        add_dependencies(memguard_launcher_elf_resource_test memguard_cli)
        set_tests_properties(memguard.cli.launcher_elf_resource PROPERTIES TIMEOUT 30)
    endif()
    if(WIN32)
        add_executable(memguard_launcher_pe_machine_test tests/cli/launcher_pe_machine_test.cpp)
        target_compile_features(memguard_launcher_pe_machine_test PRIVATE cxx_std_20)
        target_include_directories(memguard_launcher_pe_machine_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/cli)
        add_test(NAME memguard.cli.launcher_pe_machine COMMAND memguard_launcher_pe_machine_test)
    endif()
    add_test(NAME memguard.cli.capabilities COMMAND memguard_cli capabilities)
    add_test(NAME memguard.cli.doctor COMMAND memguard_cli doctor)
    add_test(NAME memguard.cli.config_valid
        COMMAND memguard_cli config validate ${CMAKE_CURRENT_SOURCE_DIR}/configs/default.toml)
    add_test(NAME memguard.cli.config_invalid
        COMMAND memguard_cli config validate ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/config/invalid-schema.toml)
    set_tests_properties(memguard.cli.config_invalid PROPERTIES WILL_FAIL TRUE)
    add_test(NAME memguard.cli.benchmark COMMAND memguard_cli benchmark --iterations 128)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_library(memguard_benchmark_preload_fixture SHARED tests/benchmark/preload_fixture.c)
        set_target_properties(memguard_benchmark_preload_fixture PROPERTIES PREFIX "")
        set(MEMGUARD_BENCH_PRELOAD_FIXTURE $<TARGET_FILE:memguard_benchmark_preload_fixture>)
    else()
        set(MEMGUARD_BENCH_PRELOAD_FIXTURE $<TARGET_FILE:memguard_cli>)
    endif()
    add_executable(memguard_benchmark_worker_test tests/benchmark/worker_protocol_test.cpp)
    set_target_properties(memguard_benchmark_worker_test PROPERTIES OUTPUT_NAME "benchmark worker test")
    target_link_libraries(memguard_benchmark_worker_test PRIVATE memguard_benchmark
        ${MEMGUARD_BENCH_OPTIONAL_RUNTIME_LIBRARIES})
    add_dependencies(memguard_benchmark_worker_test memguard_cli)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_test(NAME memguard.benchmark.worker_protocol
            COMMAND memguard_benchmark_worker_test $<TARGET_FILE:memguard_cli>
                $<TARGET_FILE:memguard_benchmark_preload_fixture>)
        add_dependencies(memguard_benchmark_worker_test memguard_benchmark_preload_fixture)
    else()
        add_test(NAME memguard.benchmark.worker_protocol
            COMMAND memguard_benchmark_worker_test $<TARGET_FILE:memguard_cli>)
    endif()
    set_tests_properties(memguard.benchmark.worker_protocol PROPERTIES TIMEOUT 45)
    add_executable(memguard_benchmark_optional_test tests/benchmark/optional_backend_test.cpp)
    target_link_libraries(memguard_benchmark_optional_test PRIVATE memguard_benchmark
        ${MEMGUARD_BENCH_OPTIONAL_RUNTIME_LIBRARIES})
    add_test(NAME memguard.benchmark.optional_backends COMMAND memguard_benchmark_optional_test)
    add_executable(memguard_benchmark_request_cache_test tests/benchmark/request_cache_test.cpp)
    target_link_libraries(memguard_benchmark_request_cache_test PRIVATE memguard_benchmark
        ${MEMGUARD_BENCH_OPTIONAL_RUNTIME_LIBRARIES})
    add_test(NAME memguard.benchmark.request_cache COMMAND memguard_benchmark_request_cache_test)
    if(MEMGUARD_BENCH_ENABLE_SQLITE)
        add_executable(memguard_benchmark_sqlite_test tests/benchmark/sqlite_workload_test.cpp)
        target_link_libraries(memguard_benchmark_sqlite_test PRIVATE memguard_benchmark)
        add_test(NAME memguard.benchmark.sqlite COMMAND memguard_benchmark_sqlite_test)
        set_tests_properties(memguard.benchmark.sqlite PROPERTIES TIMEOUT 30)
    endif()
    add_test(NAME memguard.cli.benchmark_schema
        COMMAND ${CMAKE_COMMAND} -DMEMGUARD_CLI=$<TARGET_FILE:memguard_cli>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/benchmark_schema.cmake)
    add_test(NAME memguard.cli.benchmark_allocators
        COMMAND ${CMAKE_COMMAND} -DMEMGUARD_CLI=$<TARGET_FILE:memguard_cli>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/benchmark_allocators.cmake)
    add_test(NAME memguard.cli.benchmark_replacements
        COMMAND ${CMAKE_COMMAND} -DMEMGUARD_CLI=$<TARGET_FILE:memguard_cli>
            -DFIXTURE=${MEMGUARD_BENCH_PRELOAD_FIXTURE}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/benchmark_replacements.cmake)
    if(CMAKE_CXX_FLAGS MATCHES "sanitize")
        # The test preload fixture is loaded before the ASan runtime; relax its link-order check only for these tests.
        set_tests_properties(memguard.benchmark.worker_protocol memguard.cli.benchmark_replacements
            PROPERTIES ENVIRONMENT "ASAN_OPTIONS=verify_asan_link_order=0")
    endif()
    add_test(NAME memguard.cli.benchmark_invalid
        COMMAND memguard_cli benchmark --iterations 0)
    set_tests_properties(memguard.cli.benchmark_invalid PROPERTIES WILL_FAIL TRUE)
    add_test(NAME memguard.cli.benchmark_invalid_repeats
        COMMAND memguard_cli benchmark --repeats 0)
    set_tests_properties(memguard.cli.benchmark_invalid_repeats PROPERTIES WILL_FAIL TRUE)
    add_test(NAME memguard.cli.benchmark_invalid_threads
        COMMAND memguard_cli benchmark --threads 65)
    set_tests_properties(memguard.cli.benchmark_invalid_threads PROPERTIES WILL_FAIL TRUE)
    add_test(NAME memguard.cli.benchmark_invalid_workload
        COMMAND memguard_cli benchmark --workload unsupported)
    set_tests_properties(memguard.cli.benchmark_invalid_workload PROPERTIES WILL_FAIL TRUE)
    if(TARGET memguard_linux_symbolizer)
        foreach(image_kind pie exec)
            set(fixture memguard_linux_symbolizer_${image_kind}_test)
            add_executable(${fixture} tests/symbol/linux_symbolizer_test.cpp)
            target_link_libraries(${fixture} PRIVATE memguard_linux_symbolizer ${CMAKE_DL_LIBS})
            target_compile_options(${fixture} PRIVATE -g -O0)
            if(image_kind STREQUAL "pie")
                target_compile_options(${fixture} PRIVATE -fPIE)
                target_link_options(${fixture} PRIVATE -pie)
            else()
                target_compile_options(${fixture} PRIVATE -fno-pie)
                target_link_options(${fixture} PRIVATE -no-pie)
            endif()
            add_custom_command(TARGET ${fixture} POST_BUILD
                COMMAND ${CMAKE_OBJCOPY} --only-keep-debug
                    "$<TARGET_FILE:${fixture}>" "$<TARGET_FILE:${fixture}>.debug"
                COMMAND ${CMAKE_OBJCOPY} --strip-all
                    "--add-gnu-debuglink=$<TARGET_FILE:${fixture}>.debug"
                    "$<TARGET_FILE:${fixture}>" "$<TARGET_FILE:${fixture}>.stripped"
                COMMAND ${CMAKE_OBJCOPY} --strip-symbol=memguard_symbol_fixture
                    "$<TARGET_FILE:${fixture}>.debug" "$<TARGET_FILE:${fixture}>.dwarf-only"
                VERBATIM)
            add_test(NAME memguard.symbol.linux_${image_kind}
                COMMAND ${fixture} "$<TARGET_FILE:${fixture}>.stripped"
                    "$<TARGET_FILE:${fixture}>.debug" "$<TARGET_FILE:${fixture}>.dwarf-only")
        endforeach()
    endif()
    if(TARGET memguard_windows_symbolizer AND (MSVC OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang"))
        foreach(fixture memguard_windows_symbolizer_test memguard_windows_mismatched_pdb)
            add_executable(${fixture} tests/symbol/windows_symbolizer_test.cpp)
            if(MSVC)
                set_target_properties(${fixture} PROPERTIES MSVC_DEBUG_INFORMATION_FORMAT Embedded)
                target_compile_options(${fixture} PRIVATE /Od)
                target_link_options(${fixture} PRIVATE /DEBUG:FULL /INCREMENTAL:NO)
                set(${fixture}_pdb "$<TARGET_PDB_FILE:${fixture}>")
            else()
                set(${fixture}_pdb "${CMAKE_CURRENT_BINARY_DIR}/${fixture}-$<CONFIG>.pdb")
                target_compile_options(${fixture} PRIVATE -O0 -g -gcodeview)
                target_link_options(${fixture} PRIVATE "LINKER:--pdb=${${fixture}_pdb}")
            endif()
            target_link_libraries(${fixture} PRIVATE memguard_windows_symbolizer)
        endforeach()
        target_compile_definitions(memguard_windows_mismatched_pdb PRIVATE MEMGUARD_MISMATCHED_PDB_FIXTURE)
        add_dependencies(memguard_windows_symbolizer_test memguard_windows_mismatched_pdb)
        add_test(NAME memguard.symbol.windows
            COMMAND memguard_windows_symbolizer_test "$<TARGET_FILE:memguard_windows_symbolizer_test>"
                "${memguard_windows_symbolizer_test_pdb}" "${memguard_windows_mismatched_pdb_pdb}")
        set_tests_properties(memguard.symbol.windows PROPERTIES
            ENVIRONMENT "_NT_SYMBOL_PATH=$<TARGET_FILE_DIR:memguard_windows_symbolizer_test>")
    endif()

    set(symbolization_capability "unavailable")
    if(TARGET memguard_linux_symbolizer)
        set(symbolization_capability "available [(]ELF/DWARF via libdwfl[)]")
    elseif(TARGET memguard_windows_symbolizer)
        set(symbolization_capability "available [(]PE/PDB via DbgHelp[)]")
    endif()
    add_test(NAME memguard.cli.symbolize
        COMMAND ${CMAKE_COMMAND}
            "-DMEMGUARD_CLI=$<TARGET_FILE:memguard_cli>"
            "-DTEST_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/symbolize-cli-$<CONFIG>"
            "-DCAPABILITY=${symbolization_capability}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/symbolize.cmake)

    if(TARGET memguard_linux_symbolizer OR TARGET memguard_windows_symbolizer_test)
        add_executable(memguard_capture_symbolization_fixture tests/cli/capture_symbolization_fixture.cpp)
        target_link_libraries(memguard_capture_symbolization_fixture PRIVATE memguard::core)
        set(symbolization_image "$<TARGET_FILE:memguard_capture_symbolization_fixture>")
        if(MSVC)
            set_target_properties(memguard_capture_symbolization_fixture
                PROPERTIES MSVC_DEBUG_INFORMATION_FORMAT Embedded)
            target_compile_options(memguard_capture_symbolization_fixture PRIVATE /Od)
            target_link_options(memguard_capture_symbolization_fixture PRIVATE /DEBUG:FULL /INCREMENTAL:NO)
        elseif(WIN32)
            set(symbolization_image "${CMAKE_CURRENT_BINARY_DIR}/memguard_capture_symbolization_fixture-$<CONFIG>.pdb")
            target_compile_options(memguard_capture_symbolization_fixture PRIVATE -O0 -g -gcodeview)
            target_link_options(memguard_capture_symbolization_fixture PRIVATE "LINKER:--pdb=${symbolization_image}")
        else()
            target_compile_options(memguard_capture_symbolization_fixture PRIVATE -O0 -g)
        endif()
        add_test(NAME memguard.cli.symbolize_native
            COMMAND ${CMAKE_COMMAND}
                "-DMEMGUARD_CLI=$<TARGET_FILE:memguard_cli>"
                "-DFIXTURE=$<TARGET_FILE:memguard_capture_symbolization_fixture>"
                "-DIMAGE=${symbolization_image}"
                "-DTEST_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/symbolize-native-$<CONFIG>"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/symbolize_native.cmake)
    endif()

    if(CMAKE_CXX_FLAGS MATCHES "-fsanitize")
        # Sanitizer-instrumented code changes instruction-to-line mappings in
        # fixture prologues. The same DWARF integration assertions run in the
        # regular Linux test job, where exact source locations are meaningful.
        set_tests_properties(memguard.symbol.linux_pie memguard.symbol.linux_exec
            memguard.cli.symbolize_native PROPERTIES DISABLED TRUE)
    endif()

    add_executable(memguard_symbolization_report_test tests/cli/symbolization_report_test.cpp
        src/cli/symbolization_report.cpp)
    target_link_libraries(memguard_symbolization_report_test PRIVATE memguard::core)
    add_test(NAME memguard.cli.symbolization_report COMMAND memguard_symbolization_report_test)

    add_test(NAME memguard.cli.inspect_report
        COMMAND memguard_cli inspect ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/reports/sample.json)
    add_test(NAME memguard.cli.inspect_report_with_stack
        COMMAND memguard_cli inspect ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/reports/sample_with_stack.json)
    add_test(NAME memguard.cli.inspect_report_module_bases
        COMMAND ${CMAKE_COMMAND}
            -DMEMGUARD_CLI=$<TARGET_FILE:memguard_cli>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/inspect_report.cmake)
    add_test(NAME memguard.cli.inspect_invalid
        COMMAND memguard_cli inspect ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/reports/invalid.json)
    set_tests_properties(memguard.cli.inspect_invalid PROPERTIES WILL_FAIL TRUE)
    foreach(report_case malformed nested_fields duplicate_keys invalid_diagnostics invalid_event invalid_event_schema incomplete_loss missing_diagnostics deep_nesting)
        add_test(NAME memguard.cli.inspect_${report_case}
            COMMAND memguard_cli inspect
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/reports/${report_case}.json)
        set_tests_properties(memguard.cli.inspect_${report_case} PROPERTIES WILL_FAIL TRUE)
    endforeach()
    add_test(NAME memguard.cli.report_invalid COMMAND memguard_cli report --format xml)
    set_tests_properties(memguard.cli.report_invalid PROPERTIES WILL_FAIL TRUE)
    add_test(NAME memguard.cli.persisted_report
        COMMAND ${CMAKE_COMMAND}
            -DMEMGUARD_CLI=$<TARGET_FILE:memguard_cli>
            "-DMEMGUARD_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
            "-DMEMGUARD_TEST_DIR=${PROJECT_BINARY_DIR}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/persisted_report.cmake)

    add_test(NAME memguard.package_consumer
        COMMAND ${CMAKE_COMMAND}
            "-DMEMGUARD_BUILD_DIR=${PROJECT_BINARY_DIR}"
            "-DMEMGUARD_INSTALL_DIR=${PROJECT_BINARY_DIR}/package-install"
            "-DMEMGUARD_CONSUMER_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/package_consumer"
            "-DMEMGUARD_CONSUMER_BUILD=${PROJECT_BINARY_DIR}/package-consumer-${CMAKE_GENERATOR}"
            "-DMEMGUARD_GENERATOR=${CMAKE_GENERATOR}"
            "-DMEMGUARD_PLATFORM=${CMAKE_GENERATOR_PLATFORM}"
            "-DMEMGUARD_TOOLSET=${CMAKE_GENERATOR_TOOLSET}"
            "-DMEMGUARD_C_COMPILER=${CMAKE_C_COMPILER}"
            "-DMEMGUARD_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
            "-DMEMGUARD_CXX_FLAGS=${CMAKE_CXX_FLAGS}"
            "-DMEMGUARD_EXE_LINKER_FLAGS=${CMAKE_EXE_LINKER_FLAGS}"
            "-DMEMGUARD_MULTI_CONFIG=$<BOOL:${CMAKE_CONFIGURATION_TYPES}>"
            "-DMEMGUARD_BUILD_CONFIG=$<CONFIG>"
            "-DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/package_consumer/run.cmake)
endif()

install(TARGETS memguard_core
    EXPORT memguardTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
if(MEMGUARD_BUILD_SHARED)
    install(TARGETS memguard_shared
        EXPORT memguardTargets
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    )
endif()
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/memguard)
install(EXPORT memguardTargets
    NAMESPACE memguard::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/memguard
)

configure_package_config_file(
    cmake/memguardConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/memguardConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/memguard
)
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/memguardConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/memguardConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/memguardConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/memguard
)

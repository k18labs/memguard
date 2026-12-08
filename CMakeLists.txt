cmake_minimum_required(VERSION 3.25)

project(memguard VERSION 0.1.0 LANGUAGES C CXX)

include(CTest)
include(GNUInstallDirs)
find_package(Threads REQUIRED)

option(MEMGUARD_BUILD_TESTS "Build memguard's test suite" ${BUILD_TESTING})
option(MEMGUARD_BUILD_SHARED "Build a shared memguard core library" ON)

add_library(memguard_core STATIC
    src/core/checked_math.cpp
    src/meta/metadata_store.cpp
    src/platform/virtual_memory.cpp
)
add_library(memguard::core ALIAS memguard_core)
target_compile_features(memguard_core PUBLIC cxx_std_20)
target_link_libraries(memguard_core PUBLIC Threads::Threads)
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
        src/meta/metadata_store.cpp
        src/platform/virtual_memory.cpp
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
    )
    if(WIN32)
        set_target_properties(memguard_shared PROPERTIES PREFIX "")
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
    add_executable(memguard_checked_math_test tests/unit/core/checked_math_test.cpp)
    target_link_libraries(memguard_checked_math_test PRIVATE memguard::core)
    add_test(NAME memguard.checked_math COMMAND memguard_checked_math_test)

    add_executable(memguard_virtual_memory_test tests/unit/platform/virtual_memory_test.cpp)
    target_link_libraries(memguard_virtual_memory_test PRIVATE memguard::core)
    add_test(NAME memguard.virtual_memory COMMAND memguard_virtual_memory_test)

    add_executable(memguard_metadata_test tests/unit/meta/metadata_store_test.cpp)
    target_link_libraries(memguard_metadata_test PRIVATE memguard::core)
    add_test(NAME memguard.metadata_store COMMAND memguard_metadata_test)

    add_executable(memguard_event_buffer_test tests/unit/trace/event_buffer_test.cpp)
    target_link_libraries(memguard_event_buffer_test PRIVATE memguard::core)
    add_test(NAME memguard.event_buffer COMMAND memguard_event_buffer_test)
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
install(EXPORT memguardTargets
    NAMESPACE memguard::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/memguard
)

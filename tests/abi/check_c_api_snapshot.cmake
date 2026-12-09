if(NOT DEFINED MEMGUARD_PUBLIC_HEADER OR NOT EXISTS "${MEMGUARD_PUBLIC_HEADER}" OR
   NOT DEFINED MEMGUARD_API_SNAPSHOT OR NOT EXISTS "${MEMGUARD_API_SNAPSHOT}")
    message(FATAL_ERROR "public header or C API snapshot is unavailable")
endif()

file(STRINGS "${MEMGUARD_PUBLIC_HEADER}" current_declarations REGEX "^MG_API[ \t]+")
file(STRINGS "${MEMGUARD_API_SNAPSHOT}" snapshot_declarations REGEX "^MG_API[ \t]+")

set(normalized_current)
foreach(declaration IN LISTS current_declarations)
    string(REGEX REPLACE "[ \t]+" " " declaration "${declaration}")
    string(STRIP "${declaration}" declaration)
    list(APPEND normalized_current "${declaration}")
endforeach()

set(normalized_snapshot)
foreach(declaration IN LISTS snapshot_declarations)
    string(REGEX REPLACE "[ \t]+" " " declaration "${declaration}")
    string(STRIP "${declaration}" declaration)
    list(APPEND normalized_snapshot "${declaration}")
endforeach()

if(NOT normalized_current STREQUAL normalized_snapshot)
    message(FATAL_ERROR
        "The pre-stable C API declaration snapshot differs from the public header. "
        "Review the API change and update tests/abi/c_api_v0.1.snapshot intentionally.\n"
        "Snapshot: ${normalized_snapshot}\nCurrent: ${normalized_current}")
endif()

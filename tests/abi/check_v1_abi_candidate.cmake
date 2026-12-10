if(NOT DEFINED MEMGUARD_API_SNAPSHOT OR NOT EXISTS "${MEMGUARD_API_SNAPSHOT}" OR
   NOT DEFINED MEMGUARD_ABI_CANDIDATE OR NOT EXISTS "${MEMGUARD_ABI_CANDIDATE}")
    message(FATAL_ERROR "pre-stable declaration snapshot or v1 ABI candidate is unavailable")
endif()

file(STRINGS "${MEMGUARD_API_SNAPSHOT}" declarations REGEX "^MG_API[ \t]+")
file(READ "${MEMGUARD_ABI_CANDIDATE}" candidate)
set(normalized_candidate)
foreach(declaration IN LISTS declarations)
    string(REGEX REPLACE "^MG_API[ \t]+" "" declaration "${declaration}")
    string(REGEX REPLACE "[ \t]+" " " declaration "${declaration}")
    string(STRIP "${declaration}" declaration)
    string(FIND "${candidate}" "${declaration}" declaration_position)
    if(declaration_position EQUAL -1)
        message(FATAL_ERROR
            "The proposed v1 ABI inventory is missing declaration: ${declaration}\n"
            "Update docs/api/v1-abi-candidate.md intentionally with the public API change.")
    endif()
    list(APPEND normalized_candidate "${declaration}")
endforeach()

if(NOT candidate MATCHES "MG_STATUS_PARSE_ERROR.*13" OR
   NOT candidate MATCHES "MG_PROFILE_DIAGNOSTIC.*3")
    message(FATAL_ERROR
        "The v1 ABI candidate must record current status/profile values and be updated deliberately.")
endif()

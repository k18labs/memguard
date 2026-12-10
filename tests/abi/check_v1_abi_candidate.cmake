if(NOT DEFINED MEMGUARD_API_SNAPSHOT OR NOT EXISTS "${MEMGUARD_API_SNAPSHOT}" OR
   NOT DEFINED MEMGUARD_ABI_CANDIDATE OR NOT EXISTS "${MEMGUARD_ABI_CANDIDATE}")
    message(FATAL_ERROR "pre-stable declaration snapshot or v1 ABI candidate is unavailable")
endif()

file(STRINGS "${MEMGUARD_API_SNAPSHOT}" declarations REGEX "^MG_API[ \t]+")
file(READ "${MEMGUARD_ABI_CANDIDATE}" candidate)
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
endforeach()

file(STRINGS "${MEMGUARD_API_SNAPSHOT}" enum_values
    REGEX "^[ \t]*(MG_STATUS_[A-Z0-9_]+|MG_PROFILE_[A-Z0-9_]+)[ \t]*=[ \t]*[0-9]+")
foreach(enum_value IN LISTS enum_values)
    string(STRIP "${enum_value}" enum_value)
    string(REGEX REPLACE "[ \t]+" " " enum_value "${enum_value}")
    string(FIND "${candidate}" "${enum_value}" enum_position)
    if(enum_position EQUAL -1)
        message(FATAL_ERROR
            "The v1 ABI candidate is missing current numeric value: ${enum_value}\n"
            "Update docs/api/v1-abi-candidate.md intentionally with the public API change.")
    endif()
endforeach()

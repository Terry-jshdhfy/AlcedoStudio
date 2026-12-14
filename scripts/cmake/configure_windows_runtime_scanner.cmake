# Use an explicitly selected PE scanner for the Windows CI packaging path.
# CMake's objdump backend reads the import table; dependency validation remains
# mandatory. Normal upstream builds retain their default scanner.
if(DEFINED ENV{ALCEDO_PE_OBJDUMP} AND NOT "$ENV{ALCEDO_PE_OBJDUMP}" STREQUAL "")
    if(NOT EXISTS "$ENV{ALCEDO_PE_OBJDUMP}")
        message(FATAL_ERROR "Configured PE scanner not found: $ENV{ALCEDO_PE_OBJDUMP}")
    endif()
    file(TO_CMAKE_PATH "$ENV{ALCEDO_PE_OBJDUMP}" _alcedo_pe_scanner)
    set(CMAKE_GET_RUNTIME_DEPENDENCIES_PLATFORM "windows+pe")
    set(CMAKE_GET_RUNTIME_DEPENDENCIES_TOOL "objdump")
    set(CMAKE_GET_RUNTIME_DEPENDENCIES_COMMAND "${_alcedo_pe_scanner}")
endif()

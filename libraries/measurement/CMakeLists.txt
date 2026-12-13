qcodex_unpack_dependency(tracy_root
    ARCHIVE "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/tracy-0.14.1.tar.gz"
    SHA256 bf4af567e9c7524d07f3caa745fad02fb33bd5694f11910750382d1efbb251c1
    DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/thirdparty" PREFIX tracy-0.14.1
    REQUIRED_FILES public/TracyClient.cpp public/tracy/Tracy.hpp LICENSE)
set(TRACY_ENABLE ON CACHE BOOL "" FORCE)
set(TRACY_STATIC ON CACHE BOOL "" FORCE)
set(TRACY_DELAYED_INIT ON CACHE BOOL "" FORCE)
set(TRACY_MANUAL_LIFETIME ON CACHE BOOL "" FORCE)
set(TRACY_ON_DEMAND ON CACHE BOOL "" FORCE)
set(TRACY_ONLY_LOCALHOST ON CACHE BOOL "" FORCE)
set(TRACY_NO_BROADCAST ON CACHE BOOL "" FORCE)
set(TRACY_NO_CALLSTACK ON CACHE BOOL "" FORCE)
set(TRACY_NO_SYSTEM_TRACING ON CACHE BOOL "" FORCE)
set(TRACY_NO_SAMPLING ON CACHE BOOL "" FORCE)
set(TRACY_NO_CRASH_HANDLER ON CACHE BOOL "" FORCE)
set(TRACY_NO_VSYNC_CAPTURE ON CACHE BOOL "" FORCE)
set(TRACY_NO_CODE_TRANSFER ON CACHE BOOL "" FORCE)
add_subdirectory("${tracy_root}" "${CMAKE_CURRENT_BINARY_DIR}/tracy" EXCLUDE_FROM_ALL)
add_library(qcodex_measurement STATIC src/measurement.cpp)
add_library(QCoDex::Measurement ALIAS qcodex_measurement)
target_include_directories(qcodex_measurement PUBLIC include)
target_link_libraries(qcodex_measurement PUBLIC QCoDex::ProjectOptions Tracy::TracyClient)

# Centralized controls own report serialization; public contracts remain ordinary C++ values.
add_library(qcodex_measurement_session STATIC src/report_file.cpp)
add_library(QCoDex::MeasurementSession ALIAS qcodex_measurement_session)
target_link_libraries(qcodex_measurement_session PUBLIC QCoDex::Measurement QCoDex::DiagnosticContracts PRIVATE QCoDex::Io QCoDex::Serialization)

execute_process(COMMAND git rev-parse --short=12 HEAD WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    OUTPUT_VARIABLE measurement_revision OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
execute_process(COMMAND git diff --quiet WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    RESULT_VARIABLE measurement_dirty OUTPUT_QUIET ERROR_QUIET)
if(measurement_dirty EQUAL 1)
    string(APPEND measurement_revision "-dirty")
endif()
target_compile_definitions(qcodex_measurement_session PRIVATE QCODEX_VERSION="${PROJECT_VERSION}"
    QCODEX_REVISION="${measurement_revision}" QCODEX_BUILD_CONFIGURATION="$<CONFIG>")

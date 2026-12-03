add_library(qcodex_diagnostic_contracts INTERFACE)
add_library(QCoDex::DiagnosticContracts ALIAS qcodex_diagnostic_contracts)
target_include_directories(qcodex_diagnostic_contracts INTERFACE include)
target_link_libraries(qcodex_diagnostic_contracts INTERFACE QCoDex::ProjectOptions QCoDex::LocalizationContracts)

add_library(qcodex_diagnostics STATIC src/log.cpp src/crash.cpp)
add_library(QCoDex::Diagnostics ALIAS qcodex_diagnostics)
target_include_directories(qcodex_diagnostics PUBLIC include)
execute_process(COMMAND git rev-parse HEAD WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    OUTPUT_VARIABLE diagnostic_revision OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
execute_process(COMMAND git diff-index --quiet HEAD -- WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    RESULT_VARIABLE diagnostic_dirty ERROR_QUIET)
if(NOT diagnostic_revision)
    set(diagnostic_revision "source-archive")
elseif(diagnostic_dirty)
    string(APPEND diagnostic_revision "-dirty")
endif()
string(TIMESTAMP diagnostic_build_time "%Y%m%dT%H%M%SZ" UTC)
target_compile_definitions(qcodex_diagnostics PRIVATE QCODEX_VERSION="${PROJECT_VERSION}"
    QCODEX_BUILD_ID="${diagnostic_revision}/${diagnostic_build_time}"
    QCODEX_BUILD_CONFIGURATION="$<CONFIG>")
target_link_libraries(qcodex_diagnostics PUBLIC QCoDex::DiagnosticContracts PRIVATE dbghelp)

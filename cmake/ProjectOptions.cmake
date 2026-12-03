# CMake's AUTO decoding can recode localized MSVC output when no console is attached.
# Ninja compares /showIncludes prefixes as bytes, so probe the actual stream without recoding.
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
    set(include_probe "${CMAKE_BINARY_DIR}/CMakeFiles/qcodex_include_probe")
    file(MAKE_DIRECTORY "${include_probe}")
    file(WRITE "${include_probe}/header.hpp" "#pragma once\n")
    file(WRITE "${include_probe}/source.cpp" "#include \"header.hpp\"\n")
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" /nologo /showIncludes /Zs "${include_probe}/source.cpp"
        RESULT_VARIABLE include_probe_status OUTPUT_VARIABLE include_probe_output ERROR_VARIABLE include_probe_error
        ENCODING NONE)
    if(NOT include_probe_status EQUAL 0 OR
        NOT include_probe_output MATCHES "(^|\n)([^:\r\n]+:[^:\r\n]+:[ \t]+)[A-Za-z]:[/\\]")
        message(FATAL_ERROR "Cannot determine the native MSVC include dependency prefix: ${include_probe_error}")
    endif()
    set(CMAKE_CL_SHOWINCLUDES_PREFIX "${CMAKE_MATCH_2}")
    set(CMAKE_C_CL_SHOWINCLUDES_PREFIX "${CMAKE_CL_SHOWINCLUDES_PREFIX}")
    set(CMAKE_CXX_CL_SHOWINCLUDES_PREFIX "${CMAKE_CL_SHOWINCLUDES_PREFIX}")
endif()

# CMake 4.3 maps MSVC cxx_std_23 to c++latest. Pin the actual C++23 mode instead.
if(MSVC)
    include(CheckCXXCompilerFlag)
    check_cxx_compiler_flag("/std:c++23preview" QCODEX_HAS_CXX23_PREVIEW)
    if(NOT QCODEX_HAS_CXX23_PREVIEW)
        message(FATAL_ERROR "QCoDex requires MSVC with /std:c++23preview support (VS 2022 17.13 or newer).")
    endif()
    set(CMAKE_CXX23_STANDARD_COMPILE_OPTION "/std:c++23preview")
    set(CMAKE_CXX23_EXTENSION_COMPILE_OPTION "/std:c++23preview")
endif()

add_library(qcodex_project_options INTERFACE)
add_library(QCoDex::ProjectOptions ALIAS qcodex_project_options)

target_compile_features(qcodex_project_options INTERFACE cxx_std_23)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

if(MSVC)
    target_compile_options(qcodex_project_options INTERFACE
        /W4 /permissive- /utf-8 /Zc:__cplusplus /Zc:preprocessor)
    target_compile_definitions(qcodex_project_options INTERFACE
        NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(qcodex_project_options INTERFACE
        -Wall -Wextra -Wpedantic)
endif()

add_library(qcodex_audio_contracts INTERFACE)
add_library(QCoDex::AudioContracts ALIAS qcodex_audio_contracts)
target_include_directories(qcodex_audio_contracts INTERFACE include)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/dependencies.json" qcodex_audio_manifest)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/dependencies.json")
foreach(index RANGE 0 0)
    string(JSON name GET "${qcodex_audio_manifest}" dependencies ${index} name)
    string(JSON directory GET "${qcodex_audio_manifest}" dependencies ${index} directory)
    string(JSON archive GET "${qcodex_audio_manifest}" dependencies ${index} archive)
    string(JSON expected GET "${qcodex_audio_manifest}" dependencies ${index} archive_sha256)
    string(JSON license GET "${qcodex_audio_manifest}" dependencies ${index} license)
    qcodex_unpack_dependency(${name}_source
        ARCHIVE "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/${archive}"
        SHA256 "${expected}"
        DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/source"
        PREFIX "${directory}"
        REQUIRED_FILES CMakeLists.txt "${license}")
endforeach()
function(qcodex_add_audio_dependencies)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF CACHE BOOL "Dependency tests disabled by project policy" FORCE)
    set(OPUS_BUILD_TESTING OFF CACHE BOOL "Opus tests disabled" FORCE)
    set(OPUS_BUILD_PROGRAMS OFF)
    set(OPUS_BUILD_SHARED_LIBRARY OFF)
    set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF)
    set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF)
    add_subdirectory("${opus_source}" "${CMAKE_CURRENT_BINARY_DIR}/opus" EXCLUDE_FROM_ALL)

endfunction()
qcodex_add_audio_dependencies()
set(qcodex_minimp3 "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/minimp3")
file(READ "${qcodex_minimp3}/source.json" qcodex_minimp3_manifest)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${qcodex_minimp3}/source.json" "${qcodex_minimp3}/minimp3.h" "${qcodex_minimp3}/LICENSE.minimp3.txt")
foreach(kind IN ITEMS header license)
    string(JSON qcodex_minimp3_expected GET "${qcodex_minimp3_manifest}" "${kind}_sha256")
    if(kind STREQUAL "header")
        set(qcodex_minimp3_file "${qcodex_minimp3}/minimp3.h")
    else()
        set(qcodex_minimp3_file "${qcodex_minimp3}/LICENSE.minimp3.txt")
    endif()
    file(SHA256 "${qcodex_minimp3_file}" qcodex_minimp3_actual)
    if(NOT qcodex_minimp3_actual STREQUAL qcodex_minimp3_expected)
        message(FATAL_ERROR "minimp3 ${kind} SHA256 differs from source.json")
    endif()
endforeach()
add_library(qcodex_audio STATIC src/opus_decoder.cpp src/mpeg_layer3.cpp src/waveform.cpp src/output.cpp)
add_library(QCoDex::Audio ALIAS qcodex_audio)
set_property(TARGET qcodex_audio PROPERTY QCODEX_NOTICE_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/dependencies.json"
    "${opus_source}/COPYING"
    "${qcodex_minimp3}/LICENSE.minimp3.txt"
    "${qcodex_minimp3}/source.json")
target_include_directories(qcodex_audio PUBLIC include PRIVATE "${qcodex_minimp3}")
target_link_libraries(qcodex_audio PUBLIC QCoDex::AudioContracts QCoDex::DiagnosticContracts PRIVATE opus ole32)

target_link_libraries(qcodex_audio PRIVATE QCoDex::LocalizationContracts)

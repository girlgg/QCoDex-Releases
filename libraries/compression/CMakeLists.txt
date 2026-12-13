file(READ "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/lz4/source.json" qcodex_lz4_manifest)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/lz4/source.json")
foreach(name lz4.c lz4.h LICENSE)
    string(JSON expected GET "${qcodex_lz4_manifest}" sha256 "${name}")
    file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/lz4/${name}" actual)
    if(NOT actual STREQUAL expected)
        message(FATAL_ERROR "Bundled LZ4 checksum mismatch: ${name}")
    endif()
endforeach()
add_library(qcodex_lz4 STATIC thirdparty/lz4/lz4.c)
target_include_directories(qcodex_lz4 PUBLIC thirdparty/lz4)
add_library(qcodex_compression STATIC src/oodle.cpp src/lz4.cpp src/zlib.cpp src/zip.cpp)
add_library(QCoDex::Compression ALIAS qcodex_compression)
target_include_directories(qcodex_compression PUBLIC include)
target_link_libraries(qcodex_compression PUBLIC QCoDex::DiagnosticContracts
    PRIVATE QCoDex::Io QCoDex::LocalizationContracts qcodex_lz4)

# Use the fixed zlib implementation already built for PNG by the OpenCV input.
# This links the third-party codec directly without an Image or Qt runtime dependency.
target_include_directories(qcodex_compression SYSTEM PRIVATE
    "$<TARGET_PROPERTY:zlib,BINARY_DIR>" "$<TARGET_PROPERTY:zlib,SOURCE_DIR>")
target_link_libraries(qcodex_compression PRIVATE zlib)

set(qcodex_oodle_runtime "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/oodle/oo2core_8_win64.dll")
if(NOT EXISTS "${qcodex_oodle_runtime}")
    message(FATAL_ERROR "Missing bundled Oodle runtime: ${qcodex_oodle_runtime}")
endif()
set_property(TARGET qcodex_compression PROPERTY QCODEX_OODLE_RUNTIME "${qcodex_oodle_runtime}")

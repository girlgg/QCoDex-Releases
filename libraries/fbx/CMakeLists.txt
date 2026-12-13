if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The fixed FBX SDK requires Windows x64 MSVC.")
endif()

set(qcodex_fbx_manifest_path "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/manifest.json")
file(READ "${qcodex_fbx_manifest_path}" qcodex_fbx_manifest)
string(JSON qcodex_fbx_version GET "${qcodex_fbx_manifest}" version)
string(JSON qcodex_fbx_archive_name GET "${qcodex_fbx_manifest}" vendored_archive file)
string(JSON qcodex_fbx_archive_sha GET "${qcodex_fbx_manifest}" vendored_archive sha256)
set(qcodex_fbx_archive "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/${qcodex_fbx_archive_name}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${qcodex_fbx_manifest_path}" "${qcodex_fbx_archive}")
if(NOT EXISTS "${qcodex_fbx_archive}")
    message(FATAL_ERROR "Missing vendored FBX SDK archive. Restore ${qcodex_fbx_archive_name} from Git.")
endif()
file(SHA256 "${qcodex_fbx_archive}" qcodex_fbx_actual_sha)
if(NOT qcodex_fbx_actual_sha STREQUAL qcodex_fbx_archive_sha)
    message(FATAL_ERROR "Vendored FBX SDK archive differs from the fixed manifest. Restore it from Git.")
endif()

# Only the unpacked copy is generated. Every input needed to recreate it is in Git.
set(qcodex_fbx_sdk_root "${CMAKE_CURRENT_BINARY_DIR}/sdk-${qcodex_fbx_version}")
set(qcodex_fbx_stamp "${qcodex_fbx_sdk_root}/.qcodex-archive-sha256")
set(qcodex_fbx_unpack TRUE)
if(EXISTS "${qcodex_fbx_stamp}")
    file(READ "${qcodex_fbx_stamp}" qcodex_fbx_unpacked_sha)
    if(qcodex_fbx_unpacked_sha STREQUAL qcodex_fbx_archive_sha)
        set(qcodex_fbx_unpack FALSE)
    endif()
endif()
string(JSON qcodex_fbx_file_count LENGTH "${qcodex_fbx_manifest}" files)
math(EXPR qcodex_fbx_last_file "${qcodex_fbx_file_count} - 1")
foreach(index RANGE 0 ${qcodex_fbx_last_file})
    string(JSON path GET "${qcodex_fbx_manifest}" files ${index} path)
    if(NOT EXISTS "${qcodex_fbx_sdk_root}/${path}")
        set(qcodex_fbx_unpack TRUE)
    endif()
endforeach()
if(qcodex_fbx_unpack)
    message(STATUS "Unpacking vendored FBX SDK ${qcodex_fbx_version}")
    file(ARCHIVE_EXTRACT INPUT "${qcodex_fbx_archive}" DESTINATION "${qcodex_fbx_sdk_root}")
    foreach(index RANGE 0 ${qcodex_fbx_last_file})
        string(JSON path GET "${qcodex_fbx_manifest}" files ${index} path)
        string(JSON expected GET "${qcodex_fbx_manifest}" files ${index} sha256)
        file(SHA256 "${qcodex_fbx_sdk_root}/${path}" actual)
        if(NOT actual STREQUAL expected)
            message(FATAL_ERROR "Unpacked FBX SDK file differs from the fixed manifest: ${path}")
        endif()
    endforeach()
    file(WRITE "${qcodex_fbx_stamp}" "${qcodex_fbx_archive_sha}")
endif()

add_library(qcodex_fbx_sdk STATIC IMPORTED)
set_target_properties(qcodex_fbx_sdk PROPERTIES
    IMPORTED_LOCATION "${qcodex_fbx_sdk_root}/lib/x64/release/libfbxsdk-md.lib"
    INTERFACE_INCLUDE_DIRECTORIES "${qcodex_fbx_sdk_root}/include")
set_property(TARGET qcodex_fbx_sdk PROPERTY INTERFACE_LINK_LIBRARIES
    "${qcodex_fbx_sdk_root}/lib/x64/release/libxml2-md.lib"
    "${qcodex_fbx_sdk_root}/lib/x64/release/zlib-md.lib"
    wininet advapi32 ws2_32)

add_library(qcodex_fbx SHARED src/sdk.cpp)
add_library(QCoDex::Fbx ALIAS qcodex_fbx)
set_target_properties(qcodex_fbx PROPERTIES OUTPUT_NAME qcodex-fbx
    MSVC_RUNTIME_LIBRARY MultiThreadedDLL AUTOMOC OFF AUTOUIC OFF
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
target_include_directories(qcodex_fbx PUBLIC include)
target_compile_features(qcodex_fbx PRIVATE cxx_std_23)
target_compile_definitions(qcodex_fbx PRIVATE QCODEX_FBX_BUILD FBXSDK_NEW_API _ITERATOR_DEBUG_LEVEL=0)
target_link_libraries(qcodex_fbx PRIVATE qcodex_fbx_sdk)
add_custom_command(TARGET qcodex_fbx POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:qcodex_fbx>/licenses/fbxsdk"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${qcodex_fbx_sdk_root}/License.rtf"
        "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/NOTICE.txt"
        "${qcodex_fbx_manifest_path}"
        "$<TARGET_FILE_DIR:qcodex_fbx>/licenses/fbxsdk"
    VERBATIM)

target_compile_options(qcodex_fbx PRIVATE /utf-8)

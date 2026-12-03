if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The fixed FBX SDK requires Windows x64 MSVC.")
endif()

set(qcodex_fbx_manifest_path "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/manifest.json")
file(READ "${qcodex_fbx_manifest_path}" qcodex_fbx_manifest)
string(JSON qcodex_fbx_version GET "${qcodex_fbx_manifest}" version)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${qcodex_fbx_manifest_path}")
set(QCODEX_FBX_SDK_ROOT "$ENV{QCODEX_FBX_SDK_ROOT}" CACHE PATH "Installed Autodesk FBX SDK ${qcodex_fbx_version} for VS 2022")
if(NOT IS_DIRECTORY "${QCODEX_FBX_SDK_ROOT}")
    message(FATAL_ERROR "Set QCODEX_FBX_SDK_ROOT to the installed Autodesk FBX SDK ${qcodex_fbx_version} for VS 2022.")
endif()
set(qcodex_fbx_release_lib "lib/x64/release")
if(IS_DIRECTORY "${QCODEX_FBX_SDK_ROOT}/lib/vs2022/x64/release")
    set(qcodex_fbx_release_lib "lib/vs2022/x64/release")
endif()
string(JSON qcodex_fbx_file_count LENGTH "${qcodex_fbx_manifest}" files)
math(EXPR qcodex_fbx_last_file "${qcodex_fbx_file_count} - 1")
foreach(index RANGE 0 ${qcodex_fbx_last_file})
    string(JSON path GET "${qcodex_fbx_manifest}" files ${index} path)
    string(REGEX REPLACE "^lib/x64/release/" "${qcodex_fbx_release_lib}/" path "${path}")
    set(sdk_file "${QCODEX_FBX_SDK_ROOT}/${path}")
    if(NOT EXISTS "${sdk_file}")
        message(FATAL_ERROR "Autodesk FBX SDK input is missing: ${sdk_file}")
    endif()
    string(JSON expected GET "${qcodex_fbx_manifest}" files ${index} sha256)
    file(SHA256 "${sdk_file}" actual)
    if(NOT actual STREQUAL expected)
        message(FATAL_ERROR "Autodesk FBX SDK input differs from the fixed manifest: ${sdk_file}")
    endif()
endforeach()

add_library(qcodex_fbx_sdk STATIC IMPORTED)
set_target_properties(qcodex_fbx_sdk PROPERTIES
    IMPORTED_LOCATION "${QCODEX_FBX_SDK_ROOT}/${qcodex_fbx_release_lib}/libfbxsdk-md.lib"
    INTERFACE_INCLUDE_DIRECTORIES "${QCODEX_FBX_SDK_ROOT}/include")
set_property(TARGET qcodex_fbx_sdk PROPERTY INTERFACE_LINK_LIBRARIES
    "${QCODEX_FBX_SDK_ROOT}/${qcodex_fbx_release_lib}/libxml2-md.lib"
    "${QCODEX_FBX_SDK_ROOT}/${qcodex_fbx_release_lib}/zlib-md.lib"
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
        "${QCODEX_FBX_SDK_ROOT}/License.rtf"
        "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/NOTICE.txt"
        "${qcodex_fbx_manifest_path}"
        "$<TARGET_FILE_DIR:qcodex_fbx>/licenses/fbxsdk"
    VERBATIM)

target_compile_options(qcodex_fbx PRIVATE /utf-8)

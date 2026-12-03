cmake_minimum_required(VERSION 3.28)
include("${CMAKE_CURRENT_LIST_DIR}/UnpackDependency.cmake")
get_filename_component(project_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
file(READ "${CMAKE_CURRENT_LIST_DIR}/dependencies.json" manifest)
string(JSON count LENGTH "${manifest}" qt source_archives)
math(EXPR last "${count} - 1")
foreach(index RANGE 0 ${last})
    string(JSON name GET "${manifest}" qt source_archives ${index} component)
    string(JSON version GET "${manifest}" qt source_archives ${index} version)
    string(JSON archive GET "${manifest}" qt source_archives ${index} archive)
    string(JSON expected GET "${manifest}" qt source_archives ${index} sha256)
    if(NOT EXISTS "${QCODEX_QT_ARCHIVE_ROOT}/${archive}")
        message(FATAL_ERROR "Missing fixed Qt source archive: ${QCODEX_QT_ARCHIVE_ROOT}/${archive}")
    endif()
    qcodex_unpack_dependency(source
        ARCHIVE "${QCODEX_QT_ARCHIVE_ROOT}/${archive}" SHA256 "${expected}"
        DESTINATION "${QCODEX_DEPENDENCY_ROOT}/qt-sources"
        PREFIX "${name}-everywhere-src-${version}"
        REQUIRED_FILES CMakeLists.txt LICENSES)
endforeach()
string(JSON commit GET "${manifest}" vulkan_headers commit)
string(JSON expected GET "${manifest}" vulkan_headers archive_sha256)
qcodex_unpack_dependency(headers
    ARCHIVE "${project_root}/libraries/vulkan/thirdparty/Vulkan-Headers-${commit}.tar.gz"
    SHA256 "${expected}" DESTINATION "${QCODEX_DEPENDENCY_ROOT}/qt-inputs"
    PREFIX "Vulkan-Headers-${commit}"
    REQUIRED_FILES include/vulkan/vulkan.h)

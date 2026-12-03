file(READ "${PROJECT_SOURCE_DIR}/cmake/dependencies.json" manifest)
string(JSON commit GET "${manifest}" vulkan_headers commit)
string(JSON expected GET "${manifest}" vulkan_headers archive_sha256)
qcodex_unpack_dependency(headers
    ARCHIVE "${CMAKE_CURRENT_SOURCE_DIR}/../thirdparty/Vulkan-Headers-${commit}.tar.gz"
    SHA256 "${expected}"
    DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/source"
    PREFIX "Vulkan-Headers-${commit}"
    REQUIRED_FILES include/vulkan/vulkan.h include/vulkan/vulkan_core.h include/vk_video LICENSE.md)
add_library(qcodex_vulkan_headers INTERFACE)
add_library(QCoDex::VulkanHeaders ALIAS qcodex_vulkan_headers)
target_include_directories(qcodex_vulkan_headers SYSTEM INTERFACE "${headers}/include")
set_target_properties(qcodex_vulkan_headers PROPERTIES
    QCODEX_INCLUDE_DIRECTORY "${headers}/include"
    QCODEX_NOTICE_DIRECTORY "${headers}/LICENSES"
    QCODEX_LICENSE_FILE "${headers}/LICENSE.md")

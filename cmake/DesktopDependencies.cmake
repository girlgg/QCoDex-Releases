# Qt and the native renderer must see the same fixed project headers.
get_target_property(qcodex_vulkan_include QCoDex::VulkanHeaders QCODEX_INCLUDE_DIRECTORY)
set(Vulkan_INCLUDE_DIR "${qcodex_vulkan_include}" CACHE PATH "Project Vulkan headers" FORCE)

# Qt is an installed toolchain. Prefer the project-built kit; standard CMake
# package hints and an explicitly selected kit remain available to developers.
set(QCODEX_QT_ROOT "$ENV{QCODEX_QT_ROOT}" CACHE PATH "Vulkan-enabled Qt 6.12.0 toolchain")
if(QCODEX_QT_ROOT)
    list(PREPEND CMAKE_PREFIX_PATH "${QCODEX_QT_ROOT}")
elseif(NOT CMAKE_PREFIX_PATH AND NOT Qt6_DIR)
    string(TOLOWER "${CMAKE_BUILD_TYPE}" configuration)
    set(kit "${PROJECT_SOURCE_DIR}/out/dependencies/qt-vulkan/${configuration}")
    if(NOT EXISTS "${kit}/lib/cmake/Qt6/Qt6Config.cmake")
        message(FATAL_ERROR "The project Qt ${CMAKE_BUILD_TYPE} toolchain is missing. Run pwsh -File scripts/prepare-qt.ps1 -ArchiveRoot <fixed-Qt-archives> -Configuration ${CMAKE_BUILD_TYPE}. An existing Vulkan-enabled Qt 6.12.0 kit can be selected with QCODEX_QT_ROOT or CMAKE_PREFIX_PATH.")
    endif()
    list(PREPEND CMAKE_PREFIX_PATH "${kit}")
endif()

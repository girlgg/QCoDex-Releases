# Qt 6.12.0 qquickgraphicsconfiguration.cpp uses QRhiVulkanInitParams without
# including its declaration. Apply the include to that compilation unit only;
# keep the installed Qt and the user's Qt source tree untouched.
function(qcodex_qt_vulkan_declaration)
    set_property(SOURCE "${CMAKE_SOURCE_DIR}/src/quick/items/qquickgraphicsconfiguration.cpp"
        DIRECTORY "${CMAKE_SOURCE_DIR}/src/quick" APPEND PROPERTY COMPILE_OPTIONS
        /FIrhi/qrhi_platform.h)
    # Keep this generated moc include below the Windows compiler's path limit.
    if(TARGET qtquickcontrols2fluentwinui3styleimplplugin)
        set_target_properties(qtquickcontrols2fluentwinui3styleimplplugin PROPERTIES
            AUTOGEN_BUILD_DIR "${CMAKE_BINARY_DIR}/.a/fluentimpl"
            UNITY_BUILD ON)
        set_source_files_properties(
            "${CMAKE_BINARY_DIR}/src/quickcontrols/fluentwinui3/impl/qtquickcontrols2fluentwinui3styleimplplugin_QtQuickControls2FluentWinUI3StyleImplPlugin.cpp"
            TARGET_DIRECTORY qtquickcontrols2fluentwinui3styleimplplugin
            PROPERTIES SKIP_UNITY_BUILD_INCLUSION OFF)
    endif()
endfunction()
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    cmake_language(DEFER CALL qcodex_qt_vulkan_declaration)
endif()

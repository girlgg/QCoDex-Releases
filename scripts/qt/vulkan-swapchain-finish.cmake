# Qt 6.12.0 QRhiVulkan::finish() flushes an active swapchain frame without its
# image-acquisition semaphore. QQuickWindow::grabWindow() exercises this path.
# Generate one modified compilation unit in our build tree; never edit Qt's
# supplied source or the user's installed kit. Qt's source license is preserved.
function(qcodex_qt_swapchain_finish)
    if(NOT TARGET Gui)
        message(FATAL_ERROR "Qt Gui target is required for the swapchain finish fix")
    endif()
    set(original "${CMAKE_SOURCE_DIR}/src/gui/rhi/qrhivulkan.cpp")
    file(READ "${original}" source)
    set(before "QRhi::FrameOpResult submitres = endAndSubmitPrimaryCommandBuffer(cb, VK_NULL_HANDLE, nullptr, nullptr);")
    set(after [=[VkSemaphore *acquireWait = nullptr;
        QVkSwapChain::FrameResources *swapchainFrame = nullptr;
        if (swapChainD) {
            const int index = swapChainD->bufferCount > 1 ? currentFrameSlot : 0;
            swapchainFrame = &swapChainD->frameRes[index];
            if (swapchainFrame->imageSemWaitable)
                acquireWait = &swapchainFrame->imageSem;
        }
        QRhi::FrameOpResult submitres = endAndSubmitPrimaryCommandBuffer(cb, VK_NULL_HANDLE, acquireWait, nullptr);
        if (submitres == QRhi::FrameOpSuccess && swapchainFrame)
            swapchainFrame->imageSemWaitable = false;]=])
    string(FIND "${source}" "${before}" location)
    if(location EQUAL -1)
        message(FATAL_ERROR "Expected Qt 6.12.0 finish() acquisition-wait site was not found")
    endif()
    string(REPLACE "${before}" "${after}" source "${source}")
    set(patched "${CMAKE_BINARY_DIR}/.qcodex/qrhivulkan.cpp")
    file(CONFIGURE OUTPUT "${patched}" CONTENT "${source}" @ONLY)
    get_target_property(sources Gui SOURCES)
    set(replaced 0)
    set(updated)
    foreach(path IN LISTS sources)
        if(path MATCHES "(^|[/\\])qrhivulkan\\.cpp$")
            list(APPEND updated "${patched}")
            math(EXPR replaced "${replaced}+1")
        else()
            list(APPEND updated "${path}")
        endif()
    endforeach()
    if(NOT replaced EQUAL 1)
        message(FATAL_ERROR "Expected exactly one Qt Gui Vulkan compilation unit, found ${replaced}")
    endif()
    set_property(TARGET Gui PROPERTY SOURCES "${updated}")
    set_source_files_properties("${patched}" TARGET_DIRECTORY Gui
        PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/src/gui/rhi")
endfunction()
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    cmake_language(DEFER CALL qcodex_qt_swapchain_finish)
endif()

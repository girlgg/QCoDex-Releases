#include <backends/imgui_impl_vulkan.cpp>

#include "imgui_vulkan.hpp"
#include <string_view>

namespace qcodex::desktop {
    bool load_imgui_vulkan(VkInstance instance, PFN_vkGetInstanceProcAddr loader, bool presentation) {
        struct Loader {
            VkInstance instance;
            PFN_vkGetInstanceProcAddr function;
        } state{instance, loader};
        const auto resolve = [](const char *name, void *context) {
            const auto &state = *static_cast<const Loader *>(context);
            if (const auto procedure = state.function(state.instance, name)) {
                return procedure;
            }
            return state.function(VK_NULL_HANDLE, name);
        };
        if (presentation) {
            return ImGui_ImplVulkan_LoadFunctions(VK_API_VERSION_1_3, resolve, &state);
        }

        // 该版本的通用 loader 也要求窗口专用的 KHR 程序。离屏不启用 surface，
        // 在同一后端编译单元使用原始函数表，允许没有已知的 WSI 程序。
        const auto is_wsi = [](std::string_view name) {
            return name == "vkAcquireNextImageKHR" || name == "vkCreateSwapchainKHR" || name == "vkDestroySurfaceKHR" ||
                name == "vkDestroySwapchainKHR" || name.starts_with("vkGetPhysicalDeviceSurface") ||
                name == "vkGetSwapchainImagesKHR" || name == "vkQueuePresentKHR";
        };
#define QCODEX_LOAD_IMGUI_VULKAN(name) \
    ImGuiImplVulkanFuncs.pfn_##name = reinterpret_cast<PFN_##name>(resolve(#name, &state)); \
    if (!ImGuiImplVulkanFuncs.pfn_##name && !is_wsi(#name)) { \
        return false; \
    }
        IMGUI_VULKAN_FUNC_MAP(QCODEX_LOAD_IMGUI_VULKAN)
#undef QCODEX_LOAD_IMGUI_VULKAN
        ImGui_ImplVulkan_LoadDynamicRenderingFunctions(VK_API_VERSION_1_3, resolve, &state);
        g_FunctionsLoaded = ImGuiImplVulkanFuncs_vkCmdBeginRenderingKHR && ImGuiImplVulkanFuncs_vkCmdEndRenderingKHR;
        return g_FunctionsLoaded;
    }

    void attach_imgui_viewport(ImGuiViewport &viewport) {
        viewport.RendererUserData = IM_NEW(ImGui_ImplVulkan_ViewportData)();
    }

    void detach_imgui_viewport(ImGuiViewport &viewport) {
        ImGui_ImplVulkan_DestroyWindow(&viewport);
    }

    VkPipeline create_imgui_pipeline(VkFormat format) {
        const auto &init = ImGui_ImplVulkan_GetBackendData()->VulkanInitInfo;
        ImGui_ImplVulkan_PipelineInfo info{};
        info.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
        info.PipelineRenderingCreateInfo = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        info.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
        info.PipelineRenderingCreateInfo.pColorAttachmentFormats = &format;
        return ImGui_ImplVulkan_CreatePipeline(init.Device, init.Allocator, init.PipelineCache, &info);
    }
}

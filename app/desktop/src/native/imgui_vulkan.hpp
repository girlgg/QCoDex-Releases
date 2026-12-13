#pragma once
#include <vulkan/vulkan.h>

struct ImGuiViewport;

namespace qcodex::desktop {
    /** @brief 固定后端在离屏模式仅加载需要的录制过程；不要求 WSI 扩展。 */
    bool load_imgui_vulkan(VkInstance, PFN_vkGetInstanceProcAddr, bool presentation);
    /** @brief 使用应用交换链时创建 ImGui 自己的当帧顶点与索引缓冲状态。 */
    void attach_imgui_viewport(ImGuiViewport &);
    /** @brief 窗口提交退休后释放 ImGui 持有的绘制资源。 */
    void detach_imgui_viewport(ImGuiViewport &);
    /** @brief 为窗口颜色格式创建组合管线；调用方持有并在提交退休后销毁。 */
    VkPipeline create_imgui_pipeline(VkFormat);
}

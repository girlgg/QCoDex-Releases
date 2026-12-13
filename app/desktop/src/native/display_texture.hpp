#pragma once
#include "native_desktop.hpp"
#include <imgui.h>
#include <span>

namespace qcodex::desktop {
    /** @brief ImGui 使用的 RGBA8 图像；上传和窗口合成分别保留资源至对应 fence。 */
    class DisplayTexture final {
    public:
        DisplayTexture(std::shared_ptr<vulkan::Context>, VkExtent2D, std::span<const std::uint8_t> rgba);
        ~DisplayTexture();
        VkExtent2D size() const;
        /// @brief 非阻塞检查上传完成，完成后释放 staging。
        bool ready();
        /// @brief 仅当上传完成时返回可用于当前 ImGui 窗口的描述符。
        static ImTextureID sample(NativeDesktop &, const std::shared_ptr<DisplayTexture> &);

    private:
        struct State;
        std::unique_ptr<State> state;
    };
}

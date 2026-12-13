#pragma once
#include <qcodex/render/rendered_frame.hpp>
#include <qcodex/vulkan/resources.hpp>

namespace qcodex::desktop {
    /**
     * @brief 工作台显式捕获的 Vulkan staging。调用方在图像转为 TRANSFER_SRC 后录制，
     * 并在该次提交的 fence 退休后取回显示像素。
     */
    class ImageCapture final {
    public:
        bool prepare(std::shared_ptr<vulkan::Context>, VkExtent2D, VkFormat, diagnostics::Failure &);
        void record(VkCommandBuffer, VkImage) const;
        bool read(render::RenderedFrame &, diagnostics::Failure &);

    private:
        std::shared_ptr<vulkan::Context> context;
        std::unique_ptr<vulkan::Buffer> staging;
        VkExtent2D extent{};
        bool bgra = false;
    };
}

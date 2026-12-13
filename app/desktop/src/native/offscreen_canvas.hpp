#pragma once
#include "window_presentation.hpp"
#include <qcodex/vulkan/command_batch.hpp>

namespace qcodex::desktop {
    /** @brief 与可见工作台复用绘制命令的离屏 Vulkan 画布，无窗口系统依赖。 */
    class OffscreenCanvas final {
    public:
        OffscreenCanvas(std::shared_ptr<vulkan::Context>, VkExtent2D);
        ~OffscreenCanvas();
        void collect();
        std::uint64_t completed_frames() const {
            return frames;
        }
        void draw(const WindowPresentation::Draw &);
        VkFormat format() const {
            return target.format();
        }

    private:
        std::shared_ptr<vulkan::Context> context;
        vulkan::Image target;
        vulkan::CommandBatch batch;
        WindowPresentation::Prepare retained;
        std::shared_ptr<WindowPresentation::FrameCompletion> completion;
        std::shared_ptr<WindowPresentation::Capture> capture;
        std::uint64_t frames = 0;
    };
}

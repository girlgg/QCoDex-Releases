#include "offscreen_canvas.hpp"

namespace qcodex::desktop {
    OffscreenCanvas::OffscreenCanvas(std::shared_ptr<vulkan::Context> context, VkExtent2D extent)
        : context(std::move(context)), target(this->context,
                                           extent,
                                           VK_FORMAT_R8G8B8A8_UNORM,
                                           VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT),
          batch(this->context) {}

    OffscreenCanvas::~OffscreenCanvas() {
        if (!batch.recording()) {
            try {
                batch.wait();
            } catch (const vulkan::Error &) {
                // 设备已在失败路径停止使用；退出不抛出第二个错误。
            }
        }
    }

    void OffscreenCanvas::collect() {
        if (!batch.recording() && batch.wait_for(0)) {
            ++frames;
            if (completion) {
                completion->finished = true;
                completion.reset();
            }
            retained = {};
            capture.reset();
            batch.restart();
        }
    }

    void OffscreenCanvas::draw(const WindowPresentation::Draw &draw) {
        if (!batch.recording()) {
            return;
        }
        const auto commands = batch.commands();
        const auto &api = context->api();
        if (draw.gpu_capture) {
            draw.gpu_capture->begin(context->instance(), nullptr);
        }
        if (draw.prepare || draw.capture) {
            completion = std::make_shared<WindowPresentation::FrameCompletion>();
        }
        if (draw.prepare) {
            retained = draw.prepare;
            retained(commands, 0, completion);
        }
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = target.handle();
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        api.vkCmdPipelineBarrier(commands,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
            0,
            0,
            nullptr,
            0,
            nullptr,
            1,
            &barrier);
        VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        color.imageView = target.view();
        color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.clearValue.color = {{0.035F, 0.039F, 0.047F, 1.0F}};
        VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
        rendering.renderArea.extent = target.size();
        rendering.layerCount = 1;
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments = &color;
        api.vkCmdBeginRendering(commands, &rendering);
        draw.composite(commands);
        api.vkCmdEndRendering(commands);
        if (draw.capture &&
            draw.capture->image.prepare(context, target.size(), target.format(), draw.capture->failure)) {
            barrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            api.vkCmdPipelineBarrier(commands,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                0,
                0,
                nullptr,
                0,
                nullptr,
                1,
                &barrier);
            draw.capture->image.record(commands, target.handle());
            capture = draw.capture;
            capture->completion = completion;
        }
        batch.submit();
        if (completion) {
            completion->submitted();
        }
        if (draw.gpu_capture && draw.gpu_capture->active()) {
            batch.wait();
            draw.gpu_capture->finish(true, {});
        }
    }
}

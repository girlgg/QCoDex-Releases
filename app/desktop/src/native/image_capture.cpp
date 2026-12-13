#include "image_capture.hpp"
#include <utility>

namespace qcodex::desktop {
    bool ImageCapture::prepare(
        std::shared_ptr<vulkan::Context> context, VkExtent2D extent, VkFormat format, diagnostics::Failure &failure) {
        if (extent.width == 0 || extent.height == 0 ||
            static_cast<std::uint64_t>(extent.width) * extent.height > (64ull << 20)) {
            failure = {"readback_size", "The window image exceeds the desktop capture pixel limit."};
            return false;
        }
        const bool bgra = format == VK_FORMAT_B8G8R8A8_UNORM || format == VK_FORMAT_B8G8R8A8_SRGB;
        if (!bgra && format != VK_FORMAT_R8G8B8A8_UNORM && format != VK_FORMAT_R8G8B8A8_SRGB) {
            failure = {"readback_format", "Desktop capture requires an 8-bit RGBA or BGRA image."};
            return false;
        }
        try {
            auto buffer = std::make_unique<vulkan::Buffer>(context,
                static_cast<VkDeviceSize>(extent.width) * extent.height * 4,
                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
            this->context = std::move(context);
            this->extent = extent;
            this->bgra = bgra;
            staging = std::move(buffer);
            return true;
        } catch (const vulkan::Error &error) {
            failure = vulkan::failure(error);
            return false;
        }
    }

    void ImageCapture::record(VkCommandBuffer commands, VkImage image) const {
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {extent.width, extent.height, 1};
        context->api().vkCmdCopyImageToBuffer(
            commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, staging->handle(), 1, &region);
    }

    bool ImageCapture::read(render::RenderedFrame &output, diagnostics::Failure &failure) {
        try {
            render::RenderedFrame frame;
            frame.width = extent.width;
            frame.height = extent.height;
            frame.row_bytes = 4ull * extent.width;
            frame.pixels = staging->read();
            if (bgra) {
                for (std::size_t index = 0; index < frame.pixels.size(); index += 4) {
                    std::swap(frame.pixels[index], frame.pixels[index + 2]);
                }
            }
            output = std::move(frame);
            staging.reset();
            return true;
        } catch (const vulkan::Error &error) {
            failure = vulkan::failure(error);
            return false;
        }
    }
}

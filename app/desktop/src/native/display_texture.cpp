#include "display_texture.hpp"
#include <qcodex/vulkan/command_batch.hpp>
#include <qcodex/vulkan/resources.hpp>
#include <backends/imgui_impl_vulkan.h>

namespace qcodex::desktop {
    struct DisplayTexture::State {
        State(std::shared_ptr<vulkan::Context> context, VkExtent2D size, std::span<const std::uint8_t> rgba)
            : image(context,
                  size,
                  VK_FORMAT_R8G8B8A8_UNORM,
                  VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT),
              staging(std::make_unique<vulkan::Buffer>(
                  context, rgba.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)),
              upload(context) {
            staging->write(std::as_bytes(rgba));
            const auto &api = context->api();
            VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = image.handle();
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            const auto commands = upload.commands();
            api.vkCmdPipelineBarrier(commands,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                0,
                0,
                nullptr,
                0,
                nullptr,
                1,
                &barrier);
            const VkExtent3D extent{size.width, size.height, 1};
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = extent;
            api.vkCmdCopyBufferToImage(
                commands, staging->handle(), image.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
            barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            api.vkCmdPipelineBarrier(commands,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                0,
                0,
                nullptr,
                0,
                nullptr,
                1,
                &barrier);
            upload.submit();
        }

        ~State() {
            if (descriptor) {
                ImGui_ImplVulkan_RemoveTexture(descriptor);
            }
        }

        vulkan::Image image;
        std::unique_ptr<vulkan::Buffer> staging;
        vulkan::CommandBatch upload;
        VkDescriptorSet descriptor = VK_NULL_HANDLE;
    };

    DisplayTexture::DisplayTexture(
        std::shared_ptr<vulkan::Context> context, VkExtent2D size, std::span<const std::uint8_t> rgba)
        : state(std::make_unique<State>(std::move(context), size, rgba)) {}

    DisplayTexture::~DisplayTexture() = default;

    VkExtent2D DisplayTexture::size() const {
        return state->image.size();
    }

    bool DisplayTexture::ready() {
        if (state->staging && state->upload.wait_for(0)) {
            state->staging.reset();
        }
        return !state->staging;
    }

    ImTextureID DisplayTexture::sample(NativeDesktop &desktop, const std::shared_ptr<DisplayTexture> &texture) {
        auto &state = *texture->state;
        if (!state.descriptor) {
            if (!texture->ready()) {
                return ImTextureID_Invalid;
            }
            state.descriptor =
                ImGui_ImplVulkan_AddTexture(state.image.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        desktop.record_before_ui(ImGui::GetWindowViewport()->ID,
            [texture](
                VkCommandBuffer, std::uint32_t, const std::shared_ptr<const WindowPresentation::FrameCompletion> &) {
            static_cast<void>(texture);
        });
        return static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(state.descriptor));
    }
}

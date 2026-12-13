#include "window_presentation.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include <array>
#include <limits>

namespace qcodex::desktop {
    namespace {
        constexpr std::uint32_t frames_in_flight = 2;

        struct BackBuffer {
            VkImage image = VK_NULL_HANDLE;
            VkImageView view = VK_NULL_HANDLE;
            VkSemaphore ready_to_present = VK_NULL_HANDLE;
        };

        struct Frame {
            VkCommandPool pool = VK_NULL_HANDLE;
            VkCommandBuffer commands = VK_NULL_HANDLE;
            VkSemaphore acquired = VK_NULL_HANDLE;
            VkFence submitted = VK_NULL_HANDLE;
            std::shared_ptr<WindowPresentation::FrameCompletion> completion;
            WindowPresentation::Prepare retained;
            std::shared_ptr<WindowPresentation::Capture> capture;
        };

        VkSurfaceFormatKHR choose_format(const std::vector<VkSurfaceFormatKHR> &formats) {
            constexpr std::array preferred{
                VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R8G8B8A8_SRGB};
            for (const auto format : preferred) {
                const auto found = std::ranges::find_if(formats, [format](const auto &candidate) {
                    return candidate.format == format && candidate.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
                });
                if (found != formats.end()) {
                    return *found;
                }
            }
            return formats.front();
        }

        void transition(const vulkan::DeviceApi &api,
            VkCommandBuffer commands,
            VkImage image,
            VkImageLayout old_layout,
            VkImageLayout new_layout,
            VkPipelineStageFlags source_stage,
            VkPipelineStageFlags target_stage,
            VkAccessFlags source_access,
            VkAccessFlags target_access) {
            VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            barrier.srcAccessMask = source_access;
            barrier.dstAccessMask = target_access;
            barrier.oldLayout = old_layout;
            barrier.newLayout = new_layout;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = image;
            barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            api.vkCmdPipelineBarrier(commands, source_stage, target_stage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
        }
    }

    struct WindowPresentation::State {
        explicit State(std::shared_ptr<vulkan::Context> context, SDL_Window &window)
            : context(std::move(context)), window(window) {}
        ~State() {
            if (swapchain) {
                std::lock_guard lock(context->submission_mutex());
                context->api().vkQueueWaitIdle(context->queue());
                destroy_back_buffers();
            }
            const auto device = context->device();
            const auto &api = context->api();
            for (auto &frame : frames) {
                retire(frame);
                if (frame.submitted) {
                    api.vkDestroyFence(device, frame.submitted, nullptr);
                }
                if (frame.acquired) {
                    api.vkDestroySemaphore(device, frame.acquired, nullptr);
                }
                if (frame.pool) {
                    api.vkDestroyCommandPool(device, frame.pool, nullptr);
                }
            }
            if (surface) {
                SDL_Vulkan_DestroySurface(context->instance(), surface, nullptr);
            }
        }

        bool pixels(VkExtent2D &size, diagnostics::Failure &failure) const;
        bool initialize(diagnostics::Failure &);
        bool rebuild(VkExtent2D size, diagnostics::Failure &);
        void destroy_back_buffers();
        void collect_frames();
        void retire(Frame &);
        bool draw(const WindowPresentation::Draw &, bool &presented, diagnostics::Failure &);

        std::shared_ptr<vulkan::Context> context;
        SDL_Window &window;
        VkSurfaceKHR surface = VK_NULL_HANDLE;
        VkSwapchainKHR swapchain = VK_NULL_HANDLE;
        VkSurfaceFormatKHR format{};
        VkExtent2D window_pixels{}, extent{};
        std::array<Frame, frames_in_flight> frames;
        std::vector<BackBuffer> back_buffers;
        std::uint32_t frame_index = 0;
        bool rebuild_pending = false;
        bool capture_available = false;
        PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR capabilities = nullptr;
        PFN_vkCreateSwapchainKHR create_swapchain = nullptr;
        PFN_vkDestroySwapchainKHR destroy_swapchain = nullptr;
        PFN_vkGetSwapchainImagesKHR get_images = nullptr;
        PFN_vkAcquireNextImageKHR acquire = nullptr;
        PFN_vkQueuePresentKHR queue_present = nullptr;
    };

    bool WindowPresentation::State::pixels(VkExtent2D &size, diagnostics::Failure &failure) const {
        int width = 0;
        int height = 0;
        if (!SDL_GetWindowSizeInPixels(&window, &width, &height)) {
            failure = {"window_size", SDL_GetError()};
            return false;
        }
        size = {static_cast<std::uint32_t>(std::max(0, width)), static_cast<std::uint32_t>(std::max(0, height))};
        return true;
    }

    bool WindowPresentation::State::initialize(diagnostics::Failure &failure) {
        const auto instance = context->instance();
        if (!SDL_Vulkan_CreateSurface(&window, instance, nullptr, &surface)) {
            failure = {"vulkan_surface", SDL_GetError()};
            return false;
        }
        const auto load = context->instance_loader();
        const auto support = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceSupportKHR>(
            load(instance, "vkGetPhysicalDeviceSurfaceSupportKHR"));
        const auto formats = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceFormatsKHR>(
            load(instance, "vkGetPhysicalDeviceSurfaceFormatsKHR"));
        const auto load_device = reinterpret_cast<PFN_vkGetDeviceProcAddr>(load(instance, "vkGetDeviceProcAddr"));
        capabilities = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR>(
            load(instance, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR"));
        if (!support || !formats || !capabilities || !load_device) {
            failure = {"vulkan_surface", "The Vulkan context is missing Windows surface procedures."};
            return false;
        }
        const auto device = context->device();
        create_swapchain = reinterpret_cast<PFN_vkCreateSwapchainKHR>(load_device(device, "vkCreateSwapchainKHR"));
        destroy_swapchain = reinterpret_cast<PFN_vkDestroySwapchainKHR>(load_device(device, "vkDestroySwapchainKHR"));
        get_images = reinterpret_cast<PFN_vkGetSwapchainImagesKHR>(load_device(device, "vkGetSwapchainImagesKHR"));
        acquire = reinterpret_cast<PFN_vkAcquireNextImageKHR>(load_device(device, "vkAcquireNextImageKHR"));
        queue_present = reinterpret_cast<PFN_vkQueuePresentKHR>(load_device(device, "vkQueuePresentKHR"));
        if (!create_swapchain || !destroy_swapchain || !get_images || !acquire || !queue_present) {
            failure = {"vulkan_surface", "The Vulkan context is missing swapchain procedures."};
            return false;
        }
        const auto physical = context->physical_device();
        VkBool32 presentable = VK_FALSE;
        if (!vulkan::status(support(physical, context->queue_family(), surface, &presentable),
                "Query window presentation support",
                failure)) {
            return false;
        }
        if (!presentable) {
            failure = {"vulkan_surface", "The selected Vulkan queue cannot present to this window."};
            return false;
        }

        std::uint32_t count = 0;
        if (!vulkan::status(formats(physical, surface, &count, nullptr), "Count window formats", failure)) {
            return false;
        }
        if (!count) {
            failure = {"vulkan_surface", "The window has no Vulkan color formats."};
            return false;
        }
        std::vector<VkSurfaceFormatKHR> candidates(count);
        if (!vulkan::status(formats(physical, surface, &count, candidates.data()), "Read window formats", failure)) {
            return false;
        }
        candidates.resize(count);
        if (candidates.empty()) {
            failure = {"vulkan_surface", "The window has no Vulkan color formats."};
            return false;
        }
        format = choose_format(candidates);

        const auto &api = context->api();
        VkCommandPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        pool_info.queueFamilyIndex = context->queue_family();
        const VkSemaphoreCreateInfo semaphore_info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkFenceCreateInfo fence_info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        for (auto &frame : frames) {
            if (!vulkan::status(api.vkCreateCommandPool(device, &pool_info, nullptr, &frame.pool),
                    "Create window command pool",
                    failure)) {
                return false;
            }
            VkCommandBufferAllocateInfo allocate_info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            allocate_info.commandPool = frame.pool;
            allocate_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            allocate_info.commandBufferCount = 1;
            if (!vulkan::status(api.vkAllocateCommandBuffers(device, &allocate_info, &frame.commands),
                    "Allocate window commands",
                    failure) ||
                !vulkan::status(api.vkCreateSemaphore(device, &semaphore_info, nullptr, &frame.acquired),
                    "Create window acquire semaphore",
                    failure) ||
                !vulkan::status(api.vkCreateFence(device, &fence_info, nullptr, &frame.submitted),
                    "Create window frame fence",
                    failure)) {
                return false;
            }
        }
        VkExtent2D size;
        return pixels(size, failure) && rebuild(size, failure);
    }

    void WindowPresentation::State::destroy_back_buffers() {
        const auto device = context->device();
        const auto &api = context->api();
        for (const auto &buffer : back_buffers) {
            if (buffer.ready_to_present) {
                api.vkDestroySemaphore(device, buffer.ready_to_present, nullptr);
            }
            if (buffer.view) {
                api.vkDestroyImageView(device, buffer.view, nullptr);
            }
        }
        back_buffers.clear();
        destroy_swapchain(device, swapchain, nullptr);
        swapchain = VK_NULL_HANDLE;
    }

    bool WindowPresentation::State::rebuild(VkExtent2D size, diagnostics::Failure &failure) {
        VkSurfaceCapabilitiesKHR caps{};
        if (!vulkan::status(capabilities(context->physical_device(), surface, &caps),
                "Query Vulkan window capabilities",
                failure)) {
            return false;
        }
        const VkExtent2D next_extent = caps.currentExtent.width != std::numeric_limits<std::uint32_t>::max()
            ? caps.currentExtent
            : VkExtent2D{std::clamp(size.width, caps.minImageExtent.width, caps.maxImageExtent.width),
                  std::clamp(size.height, caps.minImageExtent.height, caps.maxImageExtent.height)};
        if (next_extent.width == 0 || next_extent.height == 0 || size.width == 0 || size.height == 0) {
            rebuild_pending = true;
            return true;
        }
        auto count = std::max(caps.minImageCount, frames_in_flight) + 1;
        if (caps.maxImageCount) {
            count = std::min(count, caps.maxImageCount);
        }
        if (count < frames_in_flight) {
            failure = {"vulkan_surface", "The Vulkan window cannot support two swapchain images."};
            return false;
        }
        VkSwapchainCreateInfoKHR swapchain_info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        swapchain_info.surface = surface;
        swapchain_info.minImageCount = count;
        swapchain_info.imageFormat = format.format;
        swapchain_info.imageColorSpace = format.colorSpace;
        swapchain_info.imageExtent = next_extent;
        swapchain_info.imageArrayLayers = 1;
        capture_available = (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
        swapchain_info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        if (capture_available) {
            swapchain_info.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        }
        swapchain_info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        swapchain_info.preTransform = caps.currentTransform;
        const auto alpha = caps.supportedCompositeAlpha;
        swapchain_info.compositeAlpha = static_cast<VkCompositeAlphaFlagBitsKHR>(alpha & (~alpha + 1));
        swapchain_info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        swapchain_info.clipped = VK_TRUE;
        if (swapchain) {
            // 提交 fence 只证明绘制结束。回收旧图像的呈现 semaphore 前须等待 WSI 使用完毕。
            std::lock_guard lock(context->submission_mutex());
            if (!vulkan::status(
                    context->api().vkQueueWaitIdle(context->queue()), "Retire old window swapchain", failure)) {
                return false;
            }
            destroy_back_buffers();
        }
        const auto device = context->device();
        const auto &api = context->api();
        if (!vulkan::status(
                create_swapchain(device, &swapchain_info, nullptr, &swapchain), "Create window swapchain", failure) ||
            !vulkan::status(get_images(device, swapchain, &count, nullptr), "Count window images", failure)) {
            return false;
        }
        std::vector<VkImage> images(count);
        if (!vulkan::status(get_images(device, swapchain, &count, images.data()), "Read window images", failure)) {
            return false;
        }
        back_buffers.resize(count);
        const VkSemaphoreCreateInfo semaphore_info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for (std::size_t index = 0; index < count; ++index) {
            auto &buffer = back_buffers[index];
            buffer.image = images[index];
            VkImageViewCreateInfo view_info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            view_info.image = buffer.image;
            view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
            view_info.format = format.format;
            view_info.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            if (!vulkan::status(api.vkCreateImageView(device, &view_info, nullptr, &buffer.view),
                    "Create window image view",
                    failure) ||
                !vulkan::status(api.vkCreateSemaphore(device, &semaphore_info, nullptr, &buffer.ready_to_present),
                    "Create window present semaphore",
                    failure)) {
                return false;
            }
        }
        extent = next_extent;
        window_pixels = size;
        rebuild_pending = false;
        return true;
    }

    void WindowPresentation::State::retire(Frame &frame) {
        if (frame.completion) {
            frame.completion->finished = true;
            frame.completion.reset();
            frame.retained = {};
            frame.capture.reset();
        }
    }

    void WindowPresentation::State::collect_frames() {
        const auto &api = context->api();
        for (auto &frame : frames) {
            if (frame.completion &&
                api.vkWaitForFences(context->device(), 1, &frame.submitted, VK_TRUE, 0) == VK_SUCCESS) {
                retire(frame);
            }
        }
    }

    bool WindowPresentation::State::draw(
        const WindowPresentation::Draw &draw, bool &presented, diagnostics::Failure &failure) {
        presented = false;
        if ((SDL_GetWindowFlags(&window) & SDL_WINDOW_MINIMIZED) != 0) {
            return true;
        }
        VkExtent2D size;
        if (!pixels(size, failure)) {
            return false;
        }
        if (size.width == 0 || size.height == 0) {
            return true;
        }
        if (!swapchain || rebuild_pending || size.width != window_pixels.width || size.height != window_pixels.height) {
            if (!rebuild(size, failure)) {
                return false;
            }
            if (!swapchain || rebuild_pending) {
                return true;
            }
        }
        const auto device = context->device();
        const auto &api = context->api();
        auto &frame = frames[frame_index];
        const auto ready = api.vkWaitForFences(device, 1, &frame.submitted, VK_TRUE, 0);
        if (ready == VK_TIMEOUT) {
            return true;
        }
        if (!vulkan::status(ready, "Wait for window frame", failure)) {
            return false;
        }
        retire(frame);
        std::uint32_t index = 0;
        const auto acquired = acquire(device, swapchain, 0, frame.acquired, VK_NULL_HANDLE, &index);
        if (acquired == VK_NOT_READY || acquired == VK_TIMEOUT) {
            return true;
        }
        if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
            rebuild_pending = true;
            return true;
        }
        if (acquired == VK_SUBOPTIMAL_KHR) {
            rebuild_pending = true;
        } else if (!vulkan::status(acquired, "Acquire window image", failure)) {
            return false;
        }
        const auto &buffer = back_buffers[index];
        if (draw.gpu_capture) {
            const auto handle =
                SDL_GetPointerProperty(SDL_GetWindowProperties(&window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
            draw.gpu_capture->begin(context->instance(), handle);
        }
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        if (!vulkan::status(api.vkResetCommandPool(device, frame.pool, 0), "Reset window commands", failure) ||
            !vulkan::status(api.vkBeginCommandBuffer(frame.commands, &begin), "Begin window commands", failure)) {
            return false;
        }
        if (draw.prepare) {
            frame.completion = std::make_shared<FrameCompletion>();
            frame.retained = draw.prepare;
            frame.retained(frame.commands, frame_index, frame.completion);
        }
        transition(api,
            frame.commands,
            buffer.image,
            VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
            0,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
        VkRenderingAttachmentInfo target{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        target.imageView = buffer.view;
        target.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        target.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        target.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        target.clearValue.color = {{0.035F, 0.039F, 0.047F, 1.0F}};
        VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
        rendering.renderArea.extent = extent;
        rendering.layerCount = 1;
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments = &target;
        api.vkCmdBeginRendering(frame.commands, &rendering);
        draw.composite(frame.commands);
        api.vkCmdEndRendering(frame.commands);
        bool capture = false;
        if (draw.capture) {
            if (capture_available) {
                capture = draw.capture->image.prepare(context, extent, format.format, draw.capture->failure);
            } else {
                draw.capture->failure = {"readback_unavailable", "The window swapchain cannot be captured."};
            }
        }
        if (capture) {
            transition(api,
                frame.commands,
                buffer.image,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                VK_ACCESS_TRANSFER_READ_BIT);
            draw.capture->image.record(frame.commands, buffer.image);
            transition(api,
                frame.commands,
                buffer.image,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                VK_ACCESS_TRANSFER_READ_BIT,
                0);
            if (!frame.completion) {
                frame.completion = std::make_shared<FrameCompletion>();
            }
            frame.capture = draw.capture;
            draw.capture->completion = frame.completion;
        } else {
            transition(api,
                frame.commands,
                buffer.image,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                0);
        }
        if (!vulkan::status(api.vkEndCommandBuffer(frame.commands), "End window commands", failure) ||
            !vulkan::status(api.vkResetFences(device, 1, &frame.submitted), "Reset window frame fence", failure)) {
            return false;
        }
        const VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.waitSemaphoreCount = 1;
        submit.pWaitSemaphores = &frame.acquired;
        submit.pWaitDstStageMask = &wait_stage;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &frame.commands;
        submit.signalSemaphoreCount = 1;
        // 按取得的 swapchain 图像索引复用，确保上一轮 present 已消耗此 semaphore。
        submit.pSignalSemaphores = &buffer.ready_to_present;
        VkPresentInfoKHR present_info{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        present_info.waitSemaphoreCount = 1;
        present_info.pWaitSemaphores = &buffer.ready_to_present;
        present_info.swapchainCount = 1;
        present_info.pSwapchains = &swapchain;
        present_info.pImageIndices = &index;
        VkResult result;
        {
            const std::lock_guard lock(context->submission_mutex());
            if (!vulkan::status(
                    api.vkQueueSubmit(context->queue(), 1, &submit, frame.submitted), "Submit window frame", failure)) {
                return false;
            }
            result = queue_present(context->queue(), &present_info);
        }
        const bool accepted = result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR;
        if (draw.gpu_capture && draw.gpu_capture->active()) {
            diagnostics::Failure completion_failure;
            const bool completed = vulkan::status(api.vkWaitForFences(device, 1, &frame.submitted, VK_TRUE, UINT64_MAX),
                "Wait for captured window commands",
                completion_failure);
            draw.gpu_capture->finish(completed, std::move(completion_failure));
        }
        if (frame.completion) {
            frame.completion->accepted = accepted;
        }
        if (capture) {
            draw.capture->presented = accepted;
        }
        frame_index = (frame_index + 1) % frames_in_flight;
        if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
            rebuild_pending = true;
            presented = accepted;
            return true;
        }
        presented = vulkan::status(result, "Present window image", failure);
        return presented;
    }

    std::unique_ptr<WindowPresentation> WindowPresentation::open(
        std::shared_ptr<vulkan::Context> context, SDL_Window &window, diagnostics::Failure &failure) {
        auto state = std::make_unique<State>(std::move(context), window);
        if (!state->initialize(failure)) {
            return {};
        }
        return std::unique_ptr<WindowPresentation>(new WindowPresentation(std::move(state)));
    }

    WindowPresentation::WindowPresentation(std::unique_ptr<State> state) : state(std::move(state)) {}

    WindowPresentation::~WindowPresentation() = default;

    VkSurfaceFormatKHR WindowPresentation::surface_format() const {
        return state->format;
    }

    std::uint32_t WindowPresentation::image_count() const {
        return static_cast<std::uint32_t>(state->back_buffers.size());
    }

    std::uint32_t WindowPresentation::next_frame_slot() const {
        return state->frame_index;
    }

    void WindowPresentation::collect_frames() {
        state->collect_frames();
    }

    bool WindowPresentation::present(const Draw &draw, bool &presented, diagnostics::Failure &failure) {
        return state->draw(draw, presented, failure);
    }
}

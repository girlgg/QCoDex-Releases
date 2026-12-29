#include <qcodex/localization/message.hpp>
// Capture explicitly copies existing render outputs.
#include <qcodex/render/output_capture.hpp>
#include <qcodex/render/renderer.hpp>
#include <cmath>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <chrono>
#include <limits>
namespace qcodex::render {
    namespace {
        diagnostics::Failure invalid(localization::Text message) {
            return {"invalid_raw_output", std::move(message)};
        }
        struct Layout {
            std::uint64_t padded = 0, tight = 0, row = 0, pitch = 0;
            std::uint32_t texel = 0, height = 1, layers = 1;
        };
        bool layout(const OutputResource &source, Layout &operation_output, diagnostics::Failure &operation_failure) {
            Layout out;
            if (const auto *bytes = std::get_if<VkDeviceSize>(&source.description)) {
                if (!*bytes || *bytes % 4) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.output-capture.raw_buffer_requires_nonzero_four_byte_aligned_storage"));
                    return false;
                }
                out.padded = out.tight = *bytes;
                operation_output = std::move(out);
                return true;
            }
            const auto &d = std::get<vulkan::ImageDescription>(source.description);
            if (d.type != VK_IMAGE_TYPE_2D || d.depth != 1 || d.samples != VK_SAMPLE_COUNT_1_BIT || d.mip_levels != 1 ||
                !d.size.width || !d.size.height || !d.array_layers || d.aspect != VK_IMAGE_ASPECT_COLOR_BIT) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.output-capture.raw_texture_requires_a_single_sample_single_mip_colour_d2_array_image"));
                return false;
            }
            switch (d.format) {
            case VK_FORMAT_R8_UNORM:
            case VK_FORMAT_R8_UINT: {
                out.texel = 1;
                break;
            }
            case VK_FORMAT_R16_SFLOAT:
            case VK_FORMAT_R8G8_UNORM: {
                out.texel = 2;
                break;
            }
            case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
            case VK_FORMAT_R8G8B8A8_UNORM:
            case VK_FORMAT_A2B10G10R10_UNORM_PACK32:
            case VK_FORMAT_R8G8B8A8_SRGB:
            case VK_FORMAT_R16G16_SFLOAT:
            case VK_FORMAT_R32_UINT:
            case VK_FORMAT_R32_SFLOAT: {
                out.texel = 4;
                break;
            }
            case VK_FORMAT_R16G16B16A16_SFLOAT:
            case VK_FORMAT_R16G16B16A16_UINT:
            case VK_FORMAT_R16G16B16A16_UNORM:
            case VK_FORMAT_R32G32_UINT:
            case VK_FORMAT_R32G32_SFLOAT: {
                out.texel = 8;
                break;
            }
            case VK_FORMAT_R32G32B32A32_SFLOAT: {
                out.texel = 16;
                break;
            }
            default: {
                operation_failure =
                    invalid(qcodex::localization::message("message.output-capture.unsupported_raw_output_format"));
                return false;
            }
            }
            out.row = std::uint64_t(d.size.width) * out.texel;
            out.pitch = (out.row + 255) / 256 * 256;
            out.height = d.size.height;
            out.layers = d.array_layers;
            if (out.pitch > UINT32_MAX || out.pitch > UINT64_MAX / out.height / out.layers) {
                operation_failure = invalid(
                    qcodex::localization::message("message.output-capture.raw_texture_row_layer_size_overflows"));
                return false;
            }
            out.padded = out.pitch * out.height * out.layers;
            out.tight = out.row * out.height * out.layers;
            operation_output = std::move(out);
            return true;
        }
    } // namespace
    bool output_capture_peak(std::span<const OutputResource> sources,
        std::uint64_t maximum,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure) {
        if (sources.empty() || sources.size() > 16 || !maximum || maximum > 512ull * 1024 * 1024) {
            operation_failure = invalid(qcodex::localization::message(
                "message.output-capture.raw_outputs_require_1_16_items_and_a_budget_in_1_512_mib"));
            return false;
        }
        std::uint64_t padded = 0;
        for (const auto &source : sources) {
            Layout read_1;
            if (!layout(source, read_1, operation_failure)) {
                return false;
            }
            const auto size = std::move(read_1).padded;
            if (size > maximum / 3 || padded > maximum / 3 - size) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.output-capture.three_times_padded_raw_output_peak_exceeds_the_request_budget"));
                return false;
            }
            padded += size;
        }
        operation_output = padded * 3;
        return true;
    }
    struct OutputReadback::Impl {
        struct Item {
            OutputBytes output;
            Layout layout;
            std::unique_ptr<vulkan::Buffer> staging;
        };
        std::shared_ptr<vulkan::Context> context;
        PassRenderer *renderer = nullptr;
        std::vector<Item> items;
        bool recorded = false, read = false;
    };
    OutputReadback::OutputReadback() : impl(std::make_unique<Impl>()) {}
    bool OutputReadback::open(std::shared_ptr<vulkan::Context> context,
        PassRenderer &renderer,
        std::vector<OutputResource> sources,
        std::uint64_t maximum,
        std::unique_ptr<OutputReadback> &operation_output,
        diagnostics::Failure &operation_failure) {
        auto value = std::unique_ptr<OutputReadback>(new OutputReadback());
        if (!value->initialize(
                std::move(context), renderer, std::move(sources), std::move(maximum), operation_failure)) {
            return false;
        }

        operation_output = std::move(value);
        return true;
    }
    bool OutputReadback::initialize(std::shared_ptr<vulkan::Context> context,
        PassRenderer &renderer,
        std::vector<OutputResource> sources,
        std::uint64_t maximum,
        diagnostics::Failure &operation_failure) try {
        std::uint64_t operation_checked;
        if (!output_capture_peak(sources, maximum, operation_checked, operation_failure)) {
            return false;
        }

        auto &self = *impl;
        self.context = std::move(context);
        self.renderer = &renderer;
        std::vector<std::string> watched;
        // Verify every actual descriptor and usage before allocating any staging.
        for (auto &source : sources) {
            Layout shape;
            if (!layout(source, shape, operation_failure)) {
                return false;
            }
            std::uint64_t usage = 0;
            if (const auto *expected_buffer = std::get_if<VkDeviceSize>(&source.description)) {
                const vulkan::Buffer *read_1;
                if (!renderer.buffer(source.resource, read_1, operation_failure)) {
                    return false;
                }
                const auto &actual = (*read_1);
                usage = actual.usage();
                if (actual.size() != *expected_buffer ||
                    (usage & (VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT)) !=
                        (VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT)) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.output-capture.actual_raw_buffer_differs_from_declared_storage_copy_source"));
                    return false;
                }
            } else {
                const auto &expected = std::get<vulkan::ImageDescription>(source.description);
                const vulkan::Image *read_2;
                if (!renderer.image(source.resource, read_2, operation_failure)) {
                    return false;
                }
                const auto &actual = (*read_2).description();
                usage = actual.usage;
                // 计算、颜色附件及同帧图像复制均可产生输出。录制时另查本帧是否实际写入。
                const auto producer = expected.usage &
                    (VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                        VK_IMAGE_USAGE_TRANSFER_DST_BIT);
                if (actual.type != expected.type || actual.size.width != expected.size.width ||
                    actual.size.height != expected.size.height || actual.format != expected.format ||
                    actual.depth != expected.depth || actual.array_layers != expected.array_layers ||
                    actual.array_view != expected.array_view || actual.mip_levels != 1 ||
                    actual.samples != VK_SAMPLE_COUNT_1_BIT || !(actual.usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) ||
                    (!source.scene_sample_depth && (producer == 0 || (actual.usage & producer) != producer))) {
                    operation_failure = invalid(
                        qcodex::localization::message(
                            "message.output-capture.actual_raw_image_differs_from_its_declared_full_copy") +
                        localization::Text(" [resource=" + source.resource + ", declared_usage=" +
                            std::to_string(expected.usage) + ", actual_usage=" + std::to_string(actual.usage) + "]"));
                    return false;
                }
                if (actual.size.width > self.context->info().limits.maxImageDimension2D ||
                    actual.size.height > self.context->info().limits.maxImageDimension2D ||
                    actual.array_layers > self.context->info().limits.maxImageArrayLayers) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.output-capture.raw_image_exceeds_device_dimensions"));
                    return false;
                }
            }
            watched.push_back(source.resource);
            OutputBytes output;
            output.source = std::move(source);
            output.staging_bytes = shape.padded;
            output.row_bytes = shape.row;
            output.row_pitch = shape.pitch;
            output.bytes_per_texel = shape.texel;
            output.usage = usage;
            self.items.push_back({std::move(output), shape, {}});
        }
        for (auto &item : self.items) {
            item.staging = std::make_unique<vulkan::Buffer>(self.context,
                item.layout.padded,
                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        }
        renderer.watch_outputs(watched);
        return true;
    } catch (const vulkan::Error &error) {
        operation_failure = vulkan::failure(error);
        return false;
    }
    OutputReadback::~OutputReadback() = default;
    bool OutputReadback::record(VkCommandBuffer commands, diagnostics::Failure &operation_failure) {
        auto &self = *impl;
        if (self.recorded) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.output-capture.raw_outputs_are_copied_once_per_capture_frame")};
            return false;
        }
        for (const auto &item : self.items) {
            if (!self.renderer->output_written(item.output.source.resource)) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.output-capture.selected_raw_resource_was_not_produced_by_this_frame_s_existing_passes"));
                return false;
            }
        }
        for (auto &item : self.items) {
            const auto &source = item.output.source;
            if (std::holds_alternative<VkDeviceSize>(source.description)) {
                if (!self.renderer->buffer_access(commands,
                        source.resource,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_ACCESS_TRANSFER_READ_BIT,
                        operation_failure)) {
                    return false;
                }

                const VkBufferCopy copy{0, 0, item.layout.padded};
                const vulkan::Buffer *read_1;
                if (!self.renderer->buffer(source.resource, read_1, operation_failure)) {
                    return false;
                }
                self.context->api().vkCmdCopyBuffer(commands, (*read_1).handle(), item.staging->handle(), 1, &copy);
            } else {
                const auto &d = std::get<vulkan::ImageDescription>(source.description);
                if (!self.renderer->image_access(commands,
                        source.resource,
                        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_ACCESS_TRANSFER_READ_BIT,
                        operation_failure)) {
                    return false;
                }

                VkBufferImageCopy copy{};
                copy.bufferRowLength = std::uint32_t(item.layout.pitch / item.layout.texel);
                copy.bufferImageHeight = d.size.height;
                copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, d.array_layers};
                copy.imageExtent = {d.size.width, d.size.height, 1};
                const vulkan::Image *read_2;
                if (!self.renderer->image(source.resource, read_2, operation_failure)) {
                    return false;
                }
                self.context->api().vkCmdCopyImageToBuffer(commands,
                    (*read_2).handle(),
                    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    item.staging->handle(),
                    1,
                    &copy);
            }
            VkBufferMemoryBarrier host{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
            host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            host.srcQueueFamilyIndex = host.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            host.buffer = item.staging->handle();
            host.size = VK_WHOLE_SIZE;
            self.context->api().vkCmdPipelineBarrier(commands,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_HOST_BIT,
                0,
                0,
                nullptr,
                1,
                &host,
                0,
                nullptr);
        }
        self.recorded = true;

        return true;
    }
    bool OutputReadback::read(
        std::vector<OutputBytes> &operation_output, diagnostics::Failure &operation_failure, std::stop_token stop) {
        auto &self = *impl;
        if (!self.recorded || self.read) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message(
                    "message.output-capture.raw_readback_requires_one_completed_capture_frame")};
            return false;
        }
        self.read = true;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        std::vector<OutputBytes> out;
        for (auto &item : self.items) {
            if (diagnostics::Failure read_item_failure; ![&]() {
                if ((stop).stop_requested()) {
                    read_item_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (std::chrono::steady_clock::now() > deadline) {
                    read_item_failure = diagnostics::Failure{"raw_output_timeout",
                        qcodex::localization::message(
                            "message.output-capture.total30_second_raw_output_read_deadline_expired")};
                    return false;
                }
                const auto padded = item.staging->read();
                if (padded.size() != item.layout.padded) {
                    read_item_failure = invalid(qcodex::localization::message(
                        "message.output-capture.raw_mapped_size_differs_from_its_copy_plan"));
                    return false;
                }
                if (item.layout.texel) {
                    item.output.bytes.reserve(std::size_t(item.layout.tight));
                    for (std::uint64_t row = 0; row < std::uint64_t(item.layout.height) * item.layout.layers; ++row) {
                        if ((stop).stop_requested()) {
                            read_item_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        if (std::chrono::steady_clock::now() > deadline) {
                            read_item_failure = diagnostics::Failure{"raw_output_timeout",
                                qcodex::localization::message(
                                    "message.output-capture.total30_second_raw_output_read_deadline_expired")};
                            return false;
                        }
                        const auto begin = padded.begin() + std::size_t(row * item.layout.pitch);
                        item.output.bytes.insert(item.output.bytes.end(), begin, begin + std::size_t(item.layout.row));
                    }
                } else {
                    item.output.bytes = padded;
                }
                if (item.output.bytes.size() != item.layout.tight) {
                    read_item_failure = invalid(qcodex::localization::message(
                        "message.output-capture.tight_raw_output_size_differs_from_its_copy_plan"));
                    return false;
                }

                return true;
            }()) {
                if (read_item_failure.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = read_item_failure;
                    return false;
                }
                item.output.bytes.clear();
                item.output.error = read_item_failure.message;
            }
            out.push_back(std::move(item.output));
        }
        operation_output = std::move(out);
        return true;
    }
    struct FrameReadback::Impl {
        std::shared_ptr<Renderer> owner;
        std::unique_ptr<vulkan::Buffer> staging;
        std::uint32_t slot = 0;
        RenderedFrame frame;
        const vulkan::CommandBatch *recorded = nullptr;
        std::uint64_t revision = 0, previous_frame = 0;
        bool read = false;
    };
    FrameReadback::FrameReadback() : impl(std::make_unique<Impl>()) {}
    FrameReadback::~FrameReadback() = default;
    bool FrameReadback::open(std::shared_ptr<Renderer> owner,
        std::uint32_t slot,
        std::int64_t frame_number,
        double time_seconds,
        std::uint64_t maximum_bytes,
        std::unique_ptr<FrameReadback> &operation_output,
        diagnostics::Failure &operation_failure) try {
        if (!owner || slot >= owner->frame_slots() || !std::isfinite(time_seconds)) {
            operation_failure = diagnostics::Failure{
                "invalid_render_input", "Frame readback requires a valid render slot and finite time"};
            return false;
        }
        const vulkan::Image *image;
        if (!owner->output(slot, image, operation_failure)) {
            return false;
        }
        const auto &description = image->description();
        if (description.format != VK_FORMAT_R8G8B8A8_UNORM || description.samples != VK_SAMPLE_COUNT_1_BIT ||
            !(description.usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT)) {
            operation_failure = diagnostics::Failure{
                "invalid_render_input", "Rendered frame requires a single-sample RGBA8 transfer source"};
            return false;
        }
        const auto bytes = std::uint64_t(description.size.width) * description.size.height * 4;
        if (!bytes || bytes > maximum_bytes / 2 || bytes > SIZE_MAX) {
            operation_failure =
                diagnostics::Failure{"resource_limit", "Frame staging and CPU pixels exceed the readback byte budget"};
            return false;
        }
        auto result = std::unique_ptr<FrameReadback>(new FrameReadback());
        auto &self = *result->impl;
        self.owner = std::move(owner);
        self.slot = slot;
        self.previous_frame = self.owner->view.recorded_frames[slot];
        self.frame.width = description.size.width;
        self.frame.height = description.size.height;
        self.frame.row_bytes = std::uint64_t(self.frame.width) * 4;
        self.frame.frame_number = frame_number;
        self.frame.time_seconds = time_seconds;
        self.staging = std::make_unique<vulkan::Buffer>(self.owner->context,
            bytes,
            VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        operation_output = std::move(result);
        return true;

    } catch (const vulkan::Error &error) {
        operation_failure = vulkan::failure(error);
        return false;
    }
    bool FrameReadback::record(vulkan::CommandBatch &batch, diagnostics::Failure &operation_failure) {
        auto &self = *impl;
        if (self.recorded || !self.owner->ready() || !batch.recording() ||
            self.owner->view.recorded_frames[self.slot] <= self.previous_frame ||
            self.owner->view.recorded_commands[self.slot] != batch.commands()) {
            operation_failure = diagnostics::Failure{
                "invalid_render_input", "Frame readback requires one recording batch and a ready output"};
            return false;
        }
        auto &execution = *self.owner->view.frame_executions[self.slot];
        const auto &output = self.owner->view.output;
        const auto commands = batch.commands();
        if (!execution.image_access(commands,
                output,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_ACCESS_TRANSFER_READ_BIT,
                operation_failure)) {
            return false;
        }

        const vulkan::Image *image;
        if (!execution.image(output, image, operation_failure)) {
            return false;
        }
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {self.frame.width, self.frame.height, 1};
        const auto &context = *self.owner->context;
        context.api().vkCmdCopyImageToBuffer(
            commands, image->handle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, self.staging->handle(), 1, &copy);
        VkBufferMemoryBarrier host{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        host.srcQueueFamilyIndex = host.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        host.buffer = self.staging->handle();
        host.size = VK_WHOLE_SIZE;
        context.api().vkCmdPipelineBarrier(
            commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &host, 0, nullptr);
        if (!execution.image_access(commands,
                output,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                VK_ACCESS_SHADER_READ_BIT,
                operation_failure)) {
            return false;
        }

        self.recorded = &batch;
        self.revision = batch.revision();
        return true;
    }
    bool FrameReadback::read(const vulkan::CommandBatch &batch,
        RenderedFrame &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        auto &self = *impl;
        if (self.read || self.recorded != &batch || self.revision != batch.revision() || !batch.completed()) {
            operation_failure = diagnostics::Failure{
                "gpu_frame_incomplete", "Rendered pixels require the exact completed GPU submission"};
            return false;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        DenoiseReport denoise;
        if (!self.owner->finish_denoising(self.slot, denoise, operation_failure)) {
            return false;
        }
        self.frame.denoising = std::move(denoise);
        self.read = true;
        self.frame.pixels = self.staging->read();
        operation_output = std::move(self.frame);
        return true;
    }

} // namespace qcodex::render

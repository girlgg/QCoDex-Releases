#include <stdexcept>
#include <qcodex/localization/message.hpp>
#include <qcodex/vulkan/resources.hpp>
#include <cstring>
#include <format>
#include <limits>
#include <algorithm>
#include <bit>
#include "memory_allocator.hpp"

namespace qcodex::vulkan {
    TimestampIntervals::TimestampIntervals(std::shared_ptr<Context> context, std::uint32_t intervals)
        : context(std::move(context)), intervals(intervals) {
        if (!this->context || !intervals || intervals > UINT32_MAX / 2 || !this->context->info().timestamp_valid_bits) {
            throw std::invalid_argument("Timestamp intervals require a supported queue and valid count");
        }
        VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        info.queryType = VK_QUERY_TYPE_TIMESTAMP;
        info.queryCount = 2 * intervals;
        check(this->context->api().vkCreateQueryPool(this->context->device(), &info, nullptr, &this->pool),
            "vkCreateQueryPool");
    }
    TimestampIntervals::~TimestampIntervals() {
        if (this->pool) {
            this->context->api().vkDestroyQueryPool(this->context->device(), this->pool, nullptr);
        }
    }
    void TimestampIntervals::reset(VkCommandBuffer commands) const {
        this->context->api().vkCmdResetQueryPool(commands, this->pool, 0, 2 * this->intervals);
    }
    void TimestampIntervals::begin(VkCommandBuffer commands, std::uint32_t interval) const {
        this->context->api().vkCmdWriteTimestamp(
            commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, this->pool, 2 * interval);
    }
    void TimestampIntervals::end(VkCommandBuffer commands, std::uint32_t interval) const {
        this->context->api().vkCmdWriteTimestamp(
            commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, this->pool, 2 * interval + 1);
    }
    std::vector<std::uint64_t> TimestampIntervals::nanoseconds(std::uint32_t first, std::uint32_t count) const {
        if (!count || first >= this->intervals || count > this->intervals - first) {
            throw std::invalid_argument("Timestamp interval range exceeds its query pool");
        }
        std::vector<std::uint64_t> values(std::size_t(count) * 2);
        // https://docs.vulkan.org/refpages/latest/refpages/source/vkGetQueryPoolResults.html
        const auto status = this->context->api().vkGetQueryPoolResults(this->context->device(),
            this->pool,
            2 * first,
            2 * count,
            values.size() * sizeof(std::uint64_t),
            values.data(),
            sizeof(std::uint64_t),
            VK_QUERY_RESULT_64_BIT);
        if (status == VK_NOT_READY) {
            return {};
        }
        check(status, "vkGetQueryPoolResults");
        this->context->collect_measurement();
        const auto bits = this->context->info().timestamp_valid_bits;
        const auto mask = bits == 64 ? UINT64_MAX : (std::uint64_t{1} << bits) - 1;
        std::vector<std::uint64_t> times;
        times.reserve(count);
        for (std::size_t i = 0; i < values.size(); i += 2) {
            times.push_back(static_cast<std::uint64_t>(
                double((values[i + 1] - values[i]) & mask) * this->context->info().limits.timestampPeriod));
        }
        return times;
    }
    struct Buffer::Impl {
        std::shared_ptr<Context> context;
        VmaAllocator allocator = nullptr;
        VmaAllocation allocation = nullptr;
        VmaPool external_pool = nullptr;
        VkExportMemoryAllocateInfo external_allocation{VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO};
        VkDeviceMemory external_memory = VK_NULL_HANDLE;
        VkDeviceSize allocation_bytes = 0;
        std::shared_ptr<const void> host_reservation;
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceSize size = 0;
        VkBufferUsageFlags usage = 0;
        VkMemoryPropertyFlags flags = 0;
        void *mapped = nullptr;
        ~Impl() {
            if (buffer) {
                vmaDestroyBuffer(allocator, buffer, allocation);
            }
            if (external_pool) {
                vmaDestroyPool(allocator, external_pool);
            }
        }
    };
    Buffer::Buffer(std::shared_ptr<Context> context,
        VkDeviceSize size,
        VkBufferUsageFlags usage,
        VkMemoryPropertyFlags memory,
        std::shared_ptr<const void> host_reservation,
        bool external_shared)
        : impl(std::make_unique<Impl>()) {
        if (!context || !size) {
            throw std::invalid_argument("A buffer needs a device and nonzero size");
        }
        auto &self = *impl;
        self.context = std::move(context);
        self.allocator = self.context->memory_allocator().handle;
        self.size = size;
        self.usage = usage;
        if ((usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) && !self.context->info().rays.acceleration_structure) {
            throw std::invalid_argument("Buffer device address is unavailable on this context");
        }
        VkBufferCreateInfo create{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        create.size = size;
        create.usage = usage;
        VmaAllocationCreateInfo allocate{};
        allocate.flags = VMA_ALLOCATION_CREATE_WITHIN_BUDGET_BIT;
        allocate.usage = VMA_MEMORY_USAGE_AUTO;
        allocate.requiredFlags = memory & ~VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        allocate.preferredFlags = memory;
        if (memory & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
            if (!host_reservation) {
                auto lease = std::make_shared<memory::Lease>();
                diagnostics::Failure failure;
                const auto budget = self.context->cpu_memory();
                if (!budget || !budget->reserve(size, *lease, failure)) {
                    throw Error("Native host buffer cost recording failed", VK_ERROR_OUT_OF_HOST_MEMORY);
                }
                lease->observe(size);
                host_reservation = std::move(lease);
            }
            self.host_reservation = std::move(host_reservation);
            allocate.flags |= VMA_ALLOCATION_CREATE_MAPPED_BIT |
                ((usage & VK_BUFFER_USAGE_TRANSFER_DST_BIT) ? VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT
                                                            : VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT);
        }
        VkExternalMemoryBufferCreateInfo external{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO};
        if (external_shared) {
            if (!self.context->info().external_interop || (memory & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
                throw std::invalid_argument("External buffers require enabled device-local Win32 interoperability");
            }
            external.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
            create.pNext = &external;
            std::uint32_t memory_type = 0;
            check(vmaFindMemoryTypeIndexForBufferInfo(self.allocator, &create, &allocate, &memory_type),
                "Find exportable buffer memory type");
            self.external_allocation.handleTypes = external.handleTypes;
            VmaPoolCreateInfo pool{};
            pool.memoryTypeIndex = memory_type;
            pool.pMemoryAllocateNext = &self.external_allocation;
            check(vmaCreatePool(self.allocator, &pool, &self.external_pool), "Create dedicated external buffer pool");
            allocate.pool = self.external_pool;
            allocate.flags |= VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
        }
        VmaAllocationInfo allocation{};
        const auto allocated =
            vmaCreateBuffer(self.allocator, &create, &allocate, &self.buffer, &self.allocation, &allocation);
        if (allocated != VK_SUCCESS) {
            const auto usage_bytes = self.context->memory_usage();
            throw Error(std::format("Allocate {} bytes with VMA (usage {} memory {} device {}/{} host {}/{})",
                            size,
                            usage,
                            memory,
                            usage_bytes.device,
                            usage_bytes.maximum_device,
                            usage_bytes.host,
                            usage_bytes.maximum_host),
                allocated);
        }
        if (external_shared) {
            if (allocation.offset != 0) {
                throw std::logic_error("External buffer is not dedicated at offset zero");
            }
            VmaAllocationInfo2 dedicated{};
            vmaGetAllocationInfo2(self.allocator, self.allocation, &dedicated);
            if (!dedicated.dedicatedMemory || dedicated.allocationInfo.offset != 0) {
                throw std::logic_error("External buffer allocation must include Vulkan dedicated allocation metadata");
            }
            self.external_memory = allocation.deviceMemory;
            self.allocation_bytes = dedicated.blockSize;
        }
        self.mapped = allocation.pMappedData;
        vmaGetAllocationMemoryProperties(self.allocator, self.allocation, &self.flags);
    }
    Buffer::~Buffer() = default;
    VkBuffer Buffer::handle() const {
        return impl->buffer;
    }
    VkDeviceSize Buffer::size() const {
        return impl->size;
    }
    VkBufferUsageFlags Buffer::usage() const {
        return impl->usage;
    }
    VkDeviceAddress Buffer::device_address() const {
        if (!(impl->usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT)) {
            throw std::logic_error("Buffer was not allocated for device addressing");
        }
        VkBufferDeviceAddressInfo info{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
        info.buffer = impl->buffer;
        return impl->context->api().vkGetBufferDeviceAddress(impl->context->device(), &info);
    }
    VkDeviceSize Buffer::allocation_size() const {
        return impl->allocation_bytes;
    }
    void *Buffer::export_memory_handle() const {
        if (!impl->external_memory) {
            throw std::logic_error("Buffer has no dedicated external memory");
        }
        VkMemoryGetWin32HandleInfoKHR info{VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR};
        info.memory = impl->external_memory;
        info.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
        HANDLE result = nullptr;
        check(impl->context->api().vkGetMemoryWin32HandleKHR(impl->context->device(), &info, &result),
            "Export buffer memory");
        return result;
    }
    ExternalSemaphore::ExternalSemaphore(std::shared_ptr<Context> owner) : context(std::move(owner)) {
        if (!context || !context->info().external_interop) {
            throw std::invalid_argument("External semaphore export is unavailable");
        }
        VkExportSemaphoreCreateInfo external{VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO};
        external.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
        VkSemaphoreCreateInfo create{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        create.pNext = &external;
        check(context->api().vkCreateSemaphore(context->device(), &create, nullptr, &semaphore),
            "Create external semaphore");
    }
    ExternalSemaphore::~ExternalSemaphore() {
        if (semaphore) {
            context->api().vkDestroySemaphore(context->device(), semaphore, nullptr);
        }
    }
    void *ExternalSemaphore::export_handle() const {
        VkSemaphoreGetWin32HandleInfoKHR info{VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR};
        info.semaphore = semaphore;
        info.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
        HANDLE result = nullptr;
        check(context->api().vkGetSemaphoreWin32HandleKHR(context->device(), &info, &result), "Export semaphore");
        return result;
    }
    void Buffer::write(std::span<const std::byte> bytes, VkDeviceSize offset) {
        if (!(impl->flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
            throw std::logic_error("Buffer is not host visible");
        }
        if (offset > impl->size || bytes.size() > impl->size - offset) {
            throw std::out_of_range("Buffer upload exceeds its allocation");
        }
        if (bytes.empty()) {
            return;
        }
        std::memcpy(static_cast<std::byte *>(impl->mapped) + offset, bytes.data(), bytes.size());
        check(vmaFlushAllocation(impl->allocator, impl->allocation, offset, bytes.size()), "Flush buffer writes");
    }
    std::vector<std::byte> Buffer::read() const {
        if (!(impl->flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
            throw std::logic_error("Buffer is not host visible");
        }
        if (impl->size > (std::numeric_limits<std::size_t>::max)()) {
            throw std::length_error("Buffer exceeds addressable host memory");
        }
        std::vector<std::byte> output(static_cast<std::size_t>(impl->size));
        check(vmaInvalidateAllocation(impl->allocator, impl->allocation, 0, impl->size), "Invalidate buffer readback");
        std::memcpy(output.data(), impl->mapped, output.size());
        return output;
    }
    struct Image::Impl {
        std::shared_ptr<Context> context;
        VkImage image = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VmaAllocator allocator = nullptr;
        VmaAllocation allocation = nullptr;
        std::shared_ptr<const void> host_reservation;
        ImageDescription description;
        ~Impl() {
            if (view) {
                context->api().vkDestroyImageView(context->device(), view, nullptr);
            }
            if (image) {
                vmaDestroyImage(allocator, image, allocation);
            }
        }
    };
    Image::Image(std::shared_ptr<Context> context,
        VkExtent2D size,
        VkFormat format,
        VkImageUsageFlags usage,
        VkImageAspectFlags aspect,
        VkSampleCountFlagBits samples)
        : Image(std::move(context), ImageDescription{size, format, usage, aspect, samples}) {}
    Image::Image(std::shared_ptr<Context> context, ImageDescription description) : impl(std::make_unique<Impl>()) {
        if (!context || !description.size.width || !description.size.height || !description.mip_levels ||
            !description.array_layers) {
            throw std::invalid_argument("An image needs a device, nonempty extent and positive subresource counts");
        }
        auto &self = *impl;
        self.context = std::move(context);
        self.description = description;
        const auto &[size, format, usage, aspect, samples, mips, layers, cube, type, depth, array_view] = description;
        if (!depth || (type != VK_IMAGE_TYPE_2D && type != VK_IMAGE_TYPE_3D) ||
            (type == VK_IMAGE_TYPE_2D && depth != 1) ||
            (type == VK_IMAGE_TYPE_3D && (layers != 1 || cube || array_view || samples != VK_SAMPLE_COUNT_1_BIT))) {
            throw std::invalid_argument("Invalid native image topology");
        }
        if (!std::has_single_bit(static_cast<std::uint32_t>(samples)) ||
            mips > std::bit_width((std::max)({size.width, size.height, depth})) ||
            (samples != VK_SAMPLE_COUNT_1_BIT && mips != 1) || (cube && (size.width != size.height || layers % 6))) {
            throw std::invalid_argument("Invalid native image mip/sample/cube dimensions");
        }
        const VkImageCreateFlags flags = cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
        const auto limits = self.context->image_properties(format, usage, flags, type);
        if (size.width > limits.maxExtent.width || size.height > limits.maxExtent.height ||
            depth > limits.maxExtent.depth || mips > limits.maxMipLevels || layers > limits.maxArrayLayers ||
            !(limits.sampleCounts & samples)) {
            throw Error("Image exceeds native format/device limits", VK_ERROR_FORMAT_NOT_SUPPORTED);
        }
        const auto &vk = self.context->api();
        const auto device = self.context->device();
        VkImageCreateInfo create{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        create.imageType = type;
        create.format = format;
        create.extent = {size.width, size.height, depth};
        create.mipLevels = mips;
        create.arrayLayers = layers;
        create.flags = flags;
        create.samples = samples;
        create.tiling = VK_IMAGE_TILING_OPTIMAL;
        create.usage = usage;
        self.allocator = self.context->memory_allocator().handle;
        VmaAllocationCreateInfo allocate{};
        allocate.flags = VMA_ALLOCATION_CREATE_WITHIN_BUDGET_BIT;
        allocate.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        check(vmaCreateImage(self.allocator, &create, &allocate, &self.image, &self.allocation, nullptr),
            "Allocate native image with VMA");
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = self.image;
        view.viewType = type == VK_IMAGE_TYPE_3D ? VK_IMAGE_VIEW_TYPE_3D
            : cube ? (layers == 6 ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_CUBE_ARRAY)
                   : (layers == 1 && !array_view ? VK_IMAGE_VIEW_TYPE_2D : VK_IMAGE_VIEW_TYPE_2D_ARRAY);
        view.format = format;
        view.subresourceRange = {aspect, 0, mips, 0, layers};
        check(vk.vkCreateImageView(device, &view, nullptr, &self.view), "Create native image view");
    }
    Image::~Image() = default;
    VkImage Image::handle() const {
        return impl->image;
    }
    VkImageView Image::view() const {
        return impl->view;
    }
    VkExtent2D Image::size() const {
        return impl->description.size;
    }
    VkFormat Image::format() const {
        return impl->description.format;
    }
    const ImageDescription &Image::description() const {
        return impl->description;
    }
    std::shared_ptr<Context> Image::context() const {
        return impl->context;
    }
    ImageView::ImageView(std::shared_ptr<const Image> image, VkImageViewType type, VkImageSubresourceRange range)
        : image(std::move(image)) {
        if (!this->image) {
            throw std::invalid_argument("An image view requires an image");
        }
        const auto &description = this->image->description();
        if (!range.levelCount || !range.layerCount || range.baseMipLevel >= description.mip_levels ||
            range.levelCount > description.mip_levels - range.baseMipLevel ||
            range.baseArrayLayer >= description.array_layers ||
            range.layerCount > description.array_layers - range.baseArrayLayer ||
            (range.aspectMask & description.aspect) != range.aspectMask) {
            throw std::out_of_range("Image view exceeds its subresources");
        }
        VkImageViewCreateInfo create{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        create.image = this->image->handle();
        create.format = description.format;
        create.viewType = type;
        create.subresourceRange = range;
        check(this->image->context()->api().vkCreateImageView(
                  this->image->context()->device(), &create, nullptr, &this->view),
            "Create native subresource view");
    }
    ImageView::~ImageView() {
        if (this->view) {
            this->image->context()->api().vkDestroyImageView(this->image->context()->device(), this->view, nullptr);
        }
    }
    Sampler::Sampler(std::shared_ptr<Context> context, const VkSamplerCreateInfo &description)
        : context(std::move(context)) {
        if (!this->context) {
            throw std::invalid_argument("A sampler requires a device");
        }
        check(this->context->api().vkCreateSampler(this->context->device(), &description, nullptr, &sampler),
            "Create native sampler");
    }
    Sampler::~Sampler() {
        if (sampler) {
            this->context->api().vkDestroySampler(this->context->device(), sampler, nullptr);
        }
    }
    void image_barrier(const Context &context,
        VkCommandBuffer commands,
        VkImage image,
        VkImageLayout before,
        VkImageLayout after,
        VkPipelineStageFlags source_stage,
        VkAccessFlags source_access,
        VkPipelineStageFlags destination_stage,
        VkAccessFlags destination_access,
        VkImageAspectFlags aspect) {
        image_barrier(context,
            commands,
            image,
            before,
            after,
            source_stage,
            source_access,
            destination_stage,
            destination_access,
            VkImageSubresourceRange{aspect, 0, 1, 0, 1});
    }
    void image_barrier(const Context &context,
        VkCommandBuffer commands,
        VkImage image,
        VkImageLayout before,
        VkImageLayout after,
        VkPipelineStageFlags source_stage,
        VkAccessFlags source_access,
        VkPipelineStageFlags destination_stage,
        VkAccessFlags destination_access,
        VkImageSubresourceRange range) {
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.srcAccessMask = source_access;
        barrier.dstAccessMask = destination_access;
        barrier.oldLayout = before;
        barrier.newLayout = after;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange = range;
        context.api().vkCmdPipelineBarrier(
            commands, source_stage, destination_stage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    }
}

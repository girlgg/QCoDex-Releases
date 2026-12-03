#include <qcodex/vulkan/resources.hpp>
#include <algorithm>

namespace qcodex::vulkan {
    struct AccelerationStructure::Impl {
        std::shared_ptr<Context> context;
        std::unique_ptr<Buffer> storage, scratch;
        VkAccelerationStructureKHR structure = VK_NULL_HANDLE;
        VkAccelerationStructureTypeKHR type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        VkBuildAccelerationStructureFlagsKHR flags = 0;
        std::vector<std::uint32_t> maximum_primitives;
        std::vector<VkAccelerationStructureGeometryKHR> geometry;
        VkDeviceAddress scratch_address = 0;
        VkDeviceSize scratch_bytes = 0;
        std::vector<VkAccelerationStructureGeometryKHR> built_geometry, pending_geometry;
        std::vector<std::uint32_t> built_counts, pending_counts;
        std::vector<VkAccelerationStructureBuildRangeInfoKHR> built_ranges, pending_ranges;
        VkCommandBuffer pending_commands = VK_NULL_HANDLE;
        ~Impl() {
            if (structure) {
                context->api().vkDestroyAccelerationStructureKHR(context->device(), structure, nullptr);
            }
        }
    };
    AccelerationStructure::AccelerationStructure() : impl(std::make_unique<Impl>()) {}
    AccelerationStructure::~AccelerationStructure() = default;
    bool AccelerationStructure::open(std::shared_ptr<Context> context,
        VkAccelerationStructureTypeKHR type,
        std::span<const VkAccelerationStructureGeometryKHR> geometry,
        std::span<const std::uint32_t> maximum_primitives,
        bool updateable,
        std::unique_ptr<AccelerationStructure> &operation_output,
        diagnostics::Failure &operation_failure) try {
        if (!context || !context->info().rays.acceleration_structure) {
            operation_failure = diagnostics::Failure{
                "ray_tracing_unavailable", "The Vulkan device has no enabled acceleration structure capability"};
            return false;
        }
        const auto &limits = context->info().rays.limits;
        if (geometry.empty() || geometry.size() != maximum_primitives.size() ||
            geometry.size() > limits.maxGeometryCount ||
            (type != VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR &&
                type != VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR) ||
            (type == VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR &&
                (geometry.size() != 1 || geometry.front().geometryType != VK_GEOMETRY_TYPE_INSTANCES_KHR))) {
            operation_failure = diagnostics::Failure{
                "invalid_render_input", "Invalid acceleration structure geometry or device geometry limit exceeded"};
            return false;
        }
        std::uint64_t total = 0;
        for (auto count : maximum_primitives) {
            total += count;
        }
        if (total > (type == VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR ? limits.maxInstanceCount
                                                                          : limits.maxPrimitiveCount)) {
            operation_failure = diagnostics::Failure{
                "invalid_render_input", "Acceleration structure primitive count exceeds the device limit"};
            return false;
        }
        auto result = std::unique_ptr<AccelerationStructure>(new AccelerationStructure());
        auto &self = *result->impl;
        self.context = std::move(context);
        self.type = type;
        self.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        if (updateable) {
            self.flags |= VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR;
        }
        self.maximum_primitives.assign(maximum_primitives.begin(), maximum_primitives.end());
        self.geometry.assign(geometry.begin(), geometry.end());
        VkAccelerationStructureBuildGeometryInfoKHR build{
            VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
        build.type = type;
        build.flags = self.flags;
        build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        build.geometryCount = static_cast<std::uint32_t>(geometry.size());
        build.pGeometries = geometry.data();
        VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        const auto &api = self.context->api();
        const auto device = self.context->device();
        api.vkGetAccelerationStructureBuildSizesKHR(
            device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &build, maximum_primitives.data(), &sizes);
        self.storage = std::make_unique<Buffer>(self.context,
            sizes.accelerationStructureSize,
            VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        const auto alignment = limits.minAccelerationStructureScratchOffsetAlignment;
        self.scratch_bytes = std::max(sizes.buildScratchSize, sizes.updateScratchSize) + alignment;
        VkAccelerationStructureCreateInfoKHR create{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
        create.type = type;
        create.buffer = self.storage->handle();
        create.size = sizes.accelerationStructureSize;
        if (!status(api.vkCreateAccelerationStructureKHR(device, &create, nullptr, &self.structure),
                "Create acceleration structure",
                operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;

    } catch (const Error &error) {
        operation_failure = vulkan::failure(error);
        return false;
    }
    VkAccelerationStructureKHR AccelerationStructure::handle() const {
        return impl->structure;
    }
    VkDeviceAddress AccelerationStructure::device_address() const {
        VkAccelerationStructureDeviceAddressInfoKHR info{
            VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR};
        info.accelerationStructure = impl->structure;
        return impl->context->api().vkGetAccelerationStructureDeviceAddressKHR(impl->context->device(), &info);
    }
    bool AccelerationStructure::record_build(VkCommandBuffer commands,
        std::span<const VkAccelerationStructureGeometryKHR> geometry,
        std::span<const VkAccelerationStructureBuildRangeInfoKHR> ranges,
        diagnostics::Failure &operation_failure,
        bool update) try {
        auto &self = *impl;
        if (!commands || geometry.size() != self.geometry.size() || ranges.size() != geometry.size() ||
            (self.pending_commands && self.pending_commands != commands) ||
            (update &&
                ((self.built_counts.empty() && self.pending_counts.empty()) ||
                    !(self.flags & VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR)))) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "Invalid acceleration structure build or update request"};
            return false;
        }
        const auto &prior_geometry = self.pending_commands == commands ? self.pending_geometry : self.built_geometry;
        const auto &prior_ranges = self.pending_commands == commands ? self.pending_ranges : self.built_ranges;
        const auto &prior_counts = self.pending_commands == commands ? self.pending_counts : self.built_counts;
        const auto compatible = [](const VkAccelerationStructureGeometryKHR &before,
                                    const VkAccelerationStructureGeometryKHR &after) {
            if (before.geometryType != after.geometryType || before.flags != after.flags || after.pNext) {
                return false;
            }
            switch (after.geometryType) {
            case VK_GEOMETRY_TYPE_TRIANGLES_KHR: {
                const auto &a = before.geometry.triangles;
                const auto &b = after.geometry.triangles;
                return !b.pNext && a.vertexFormat == b.vertexFormat && a.maxVertex == b.maxVertex &&
                    a.indexType == b.indexType && a.vertexStride == b.vertexStride &&
                    bool(a.transformData.deviceAddress) == bool(b.transformData.deviceAddress);
            }
            case VK_GEOMETRY_TYPE_AABBS_KHR: {
                return !after.geometry.aabbs.pNext && before.geometry.aabbs.stride == after.geometry.aabbs.stride;
            }
            case VK_GEOMETRY_TYPE_INSTANCES_KHR: {
                return !after.geometry.instances.pNext &&
                    before.geometry.instances.arrayOfPointers == after.geometry.instances.arrayOfPointers;
            }
            default: {
                return false;
            }
            }
        };
        for (std::size_t n = 0; n < geometry.size(); ++n) {
            if (ranges[n].primitiveCount > self.maximum_primitives[n] || !compatible(self.geometry[n], geometry[n])) {
                operation_failure = diagnostics::Failure{
                    "invalid_render_input", "Acceleration structure build differs from its allocation"};
                return false;
            }
            if (update &&
                (ranges[n].primitiveCount != prior_counts[n] ||
                    ranges[n].primitiveOffset != prior_ranges[n].primitiveOffset ||
                    ranges[n].firstVertex != prior_ranges[n].firstVertex ||
                    !compatible(prior_geometry[n], geometry[n]))) {
                operation_failure = diagnostics::Failure{
                    "invalid_render_input", "Acceleration structure update requires unchanged primitive counts"};
                return false;
            }
        }
        if (!self.scratch) {
            self.scratch = std::make_unique<Buffer>(self.context,
                self.scratch_bytes,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            const auto address = self.scratch->device_address();
            const auto alignment = self.context->info().rays.limits.minAccelerationStructureScratchOffsetAlignment;
            self.scratch_address = address + (alignment - address % alignment) % alignment;
        }
        // Previous build writes, host deformation/instance writes and transfer uploads
        // become visible to this build. Query consumers use the following barrier.
        VkMemoryBarrier before{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        before.srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        before.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR |
            VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR | VK_ACCESS_SHADER_READ_BIT;
        self.context->api().vkCmdPipelineBarrier(commands,
            VK_PIPELINE_STAGE_ALL_COMMANDS_BIT | VK_PIPELINE_STAGE_HOST_BIT,
            VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
            0,
            1,
            &before,
            0,
            nullptr,
            0,
            nullptr);
        VkAccelerationStructureBuildGeometryInfoKHR build{
            VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
        build.type = self.type;
        build.flags = self.flags;
        build.mode =
            update ? VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR : VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        build.srcAccelerationStructure = update ? self.structure : VK_NULL_HANDLE;
        build.dstAccelerationStructure = self.structure;
        build.geometryCount = static_cast<std::uint32_t>(geometry.size());
        build.pGeometries = geometry.data();
        build.scratchData.deviceAddress = self.scratch_address;
        const auto *range = ranges.data();
        self.context->api().vkCmdBuildAccelerationStructuresKHR(commands, 1, &build, &range);
        self.pending_commands = commands;
        self.pending_geometry.assign(geometry.begin(), geometry.end());
        self.pending_ranges.assign(ranges.begin(), ranges.end());
        self.pending_counts.clear();
        for (const auto &range_info : ranges) {
            self.pending_counts.push_back(range_info.primitiveCount);
        }
        VkMemoryBarrier after{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        after.srcAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
        after.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
        self.context->api().vkCmdPipelineBarrier(commands,
            VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
            VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
            0,
            1,
            &after,
            0,
            nullptr,
            0,
            nullptr);
        return true;
    } catch (const Error &error) {
        operation_failure = vulkan::failure(error);
        return false;
    }
    void AccelerationStructure::retire_build() {
        if (!impl->pending_commands) {
            return;
        }
        impl->built_geometry = std::move(impl->pending_geometry);
        impl->built_counts = std::move(impl->pending_counts);
        impl->built_ranges = std::move(impl->pending_ranges);
        impl->pending_commands = VK_NULL_HANDLE;
        if (!(impl->flags & VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR)) {
            impl->scratch.reset();
            impl->scratch_address = 0;
        }
    }
    void AccelerationStructure::abandon_build() {
        impl->pending_commands = VK_NULL_HANDLE;
        impl->pending_geometry.clear();
        impl->pending_ranges.clear();
        impl->pending_counts.clear();
    }
} // namespace qcodex::vulkan

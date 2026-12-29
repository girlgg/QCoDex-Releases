#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include "driver_cache.hpp"
#include <qcodex/io/file.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <cstring>
namespace qcodex::vulkan {
    namespace {
        /// @brief 读写使用相同的快照窗口，给当前系统保留大部分可用提交量和物理内存。
        std::uint64_t snapshot_limit() {
            memory::SystemHeadroom available;
            if (!memory::system_headroom(available)) {
                return 64ull << 20;
            }
            return (std::min)({std::uint64_t{512} << 20, available.commit / 8, available.physical / 8});
        }
    }
    DriverCache::DriverCache(VkDevice device,
        const DeviceApi &api,
        const DeviceInfo &info,
        std::uint32_t driver,
        const std::array<std::uint8_t, VK_UUID_SIZE> &uuid,
        std::filesystem::path file,
        std::shared_ptr<memory::Budget> cpu)
        : cpu(std::move(cpu)), device(device), api(api), driver_version(driver) {
        path = std::move(file);
        memory::Lease scratch;
        std::vector<std::byte> saved;
        diagnostics::Failure ignored;
        std::error_code error;
        const auto bytes = path.empty() ? 0 : std::filesystem::file_size(path, error);
        const auto maximum = snapshot_limit() + sizeof(driver_version);
        const bool admitted = !error && bytes <= maximum && this->cpu->reserve(bytes, scratch, ignored);
        if (admitted) {
            scratch.observe(bytes);
        }
        VkPipelineCacheCreateInfo cache{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        if (!path.empty() && admitted && io::load_file(path, saved, ignored, maximum) &&
            saved.size() >= sizeof(std::uint32_t) + sizeof(VkPipelineCacheHeaderVersionOne)) {
            std::uint32_t saved_driver;
            VkPipelineCacheHeaderVersionOne header;
            std::memcpy(&saved_driver, saved.data(), sizeof(saved_driver));
            std::memcpy(&header, saved.data() + sizeof(saved_driver), sizeof(header));
            if (saved_driver == driver_version && header.headerSize >= sizeof(header) &&
                header.headerSize <= saved.size() - sizeof(saved_driver) &&
                header.headerVersion == VK_PIPELINE_CACHE_HEADER_VERSION_ONE && header.vendorID == info.vendor &&
                header.deviceID == info.device && !std::memcmp(header.pipelineCacheUUID, uuid.data(), VK_UUID_SIZE)) {
                cache.initialDataSize = saved.size() - sizeof(saved_driver);
                cache.pInitialData = saved.data() + sizeof(saved_driver);
            }
        }
        auto created = api.vkCreatePipelineCache(device, &cache, nullptr, &cache_handle);
        if (created != VK_SUCCESS && cache.initialDataSize) {
            cache.initialDataSize = 0;
            cache.pInitialData = nullptr;
            created = api.vkCreatePipelineCache(device, &cache, nullptr, &cache_handle);
        }
        check(created, "Create native driver pipeline cache");
    }
    DriverCache::~DriverCache() {
        if (cache_handle) {
            api.vkDestroyPipelineCache(device, cache_handle, nullptr);
        }
    }
    bool DriverCache::save_pipeline_cache(diagnostics::Failure &failure) const try {
        if (path.empty()) {
            return true;
        }
        memory::Lease scratch;
        std::size_t size = 0;
        {
            const std::lock_guard lock(mutex);
            if (!status(api.vkGetPipelineCacheData(device, cache_handle, &size, nullptr),
                    "Read driver pipeline cache size",
                    failure)) {
                return false;
            }
        }
        if (size > snapshot_limit()) {
            failure = {"pipeline_cache_size", "Driver cache snapshot exceeds its persistence window"};
            return false;
        }
        if (!cpu->reserve(size + sizeof(driver_version), scratch, failure)) {
            return false;
        }
        scratch.observe(size + sizeof(driver_version));
        std::vector<std::byte> bytes(size + sizeof(driver_version));
        {
            const std::lock_guard lock(mutex);
            std::memcpy(bytes.data(), &driver_version, sizeof(driver_version));
            if (!status(api.vkGetPipelineCacheData(device, cache_handle, &size, bytes.data() + sizeof(driver_version)),
                    "Read driver pipeline cache",
                    failure)) {
                return false;
            }
            bytes.resize(size + sizeof(driver_version));
        }
        std::error_code directory_error;
        if (!path.parent_path().empty()) {
            std::filesystem::create_directories(path.parent_path(), directory_error);
        }
        if (directory_error) {
            failure = {"pipeline_cache_io",
                io::error_message(directory_error),
                diagnostics::FailureKind::error,
                directory_error};
            return false;
        }
        return io::publish_atomically(path, bytes, failure);
    } catch (const std::bad_alloc &) {
        failure = {"pipeline_cache_memory", "Insufficient host memory for the driver pipeline cache snapshot"};
        return false;
    }
    VkResult DriverCache::create_graphics_pipeline(
        const VkGraphicsPipelineCreateInfo &create, VkPipeline &output) const {
        QCODEX_MEASURE_SCOPE(Vulkan::CreateGraphicsPipeline);
        const std::lock_guard lock(mutex);
        return api.vkCreateGraphicsPipelines(device, cache_handle, 1, &create, nullptr, &output);
    }
    VkResult DriverCache::create_compute_pipeline(const VkComputePipelineCreateInfo &create, VkPipeline &output) const {
        const std::lock_guard lock(mutex);
        return api.vkCreateComputePipelines(device, cache_handle, 1, &create, nullptr, &output);
    }
}

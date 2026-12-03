#pragma once
#include <qcodex/vulkan/context.hpp>
namespace qcodex::vulkan {
    /** @brief 同一实际设备的驱动缓存与创建锁；借用 Context 分派，析构仅释放原生句柄。 */
    class DriverCache final {
    public:
        DriverCache(VkDevice,
            const DeviceApi &,
            const DeviceInfo &,
            std::uint32_t driver,
            const std::array<std::uint8_t, VK_UUID_SIZE> &,
            std::filesystem::path,
            std::shared_ptr<memory::Budget>);
        ~DriverCache();
        DriverCache(const DriverCache &) = delete;
        DriverCache &operator=(const DriverCache &) = delete;
        bool save_pipeline_cache(diagnostics::Failure &) const;
        VkResult create_graphics_pipeline(const VkGraphicsPipelineCreateInfo &, VkPipeline &) const;
        VkResult create_compute_pipeline(const VkComputePipelineCreateInfo &, VkPipeline &) const;

    private:
        std::shared_ptr<memory::Budget> cpu;
        VkDevice device;
        const DeviceApi &api;
        VkPipelineCache cache_handle = VK_NULL_HANDLE;
        std::filesystem::path path;
        std::uint32_t driver_version;
        mutable std::mutex mutex;
    };
}

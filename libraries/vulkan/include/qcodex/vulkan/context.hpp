#pragma once
#include <qcodex/localization/message.hpp>
#include <vulkan/vulkan.h>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/memory/budget.hpp>
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace qcodex::vulkan {
    struct GpuMeasurement;
    class MemoryAllocator;
    class Buffer;
    class Image;
    class GpuScope;
    /**
     * @brief 原生 Vulkan 错误的异常边界值，保留 VkResult。
     */
    class Error final : public std::runtime_error {
    public:
        Error(std::string operation, VkResult result);
        VkResult result() const {
            return result_code;
        }

    private:
        VkResult result_code;
    };
    /// @brief 将预期的原生错误转为 Failure；system_error 保留 Vulkan category 和 VkResult。
    diagnostics::Failure failure(const Error &);
    void check(VkResult result, std::string operation);
    bool status(VkResult result, localization::Text operation, diagnostics::Failure &operation_failure);
    /**
     * @brief 一条 Vulkan validation 消息的严重性、ID 与内容。
     */
    struct ValidationMessage {
        bool error = false;
        std::string id;
        std::string message;
    };
    /**
     * @brief 受锁保护的 validation 消息收集器，查询返回复制快照。
     */
    class ValidationLog final {
    public:
        void append(ValidationMessage message);
        std::vector<ValidationMessage> messages() const;

    private:
        mutable std::mutex mutex;
        std::vector<ValidationMessage> validation_messages;
    };
    /**
     * @brief Context 创建设置，包含 validation、选定设备 UUID 和日志接收者。
     */
    struct Options {
        /// @note 明确请求 validation 时必须提供该 layer，不能静默关闭后继续。
        bool validation = false;
        /// @brief 桌面需要 Win32 present / swapchain；离线 Context 不要求 WSI。
        bool presentation = false;
        std::optional<std::array<std::uint8_t, VK_UUID_SIZE>> device_uuid;
        std::shared_ptr<ValidationLog> validation_log;
        bool debug_annotations = false;
        /// @brief 可重建驱动 pipeline 缓存文件；空路径仅复用本 Context 内的驱动缓存。
        std::filesystem::path pipeline_cache;
        /// @brief 本 Context 的设备本地块目标；零使用统一 GPU 覆盖或实际 heap 预算的 3/4，按同类 heap 分摊；不含 Qt 和驱动内部对象。
        std::uint64_t device_memory_bytes = 0;
        std::shared_ptr<memory::Budget> cpu_memory;
    };
    /**
     * @brief 实际设备的加速结构 / Ray Query 能力与原生限制。
     */
    struct RayCapabilities {
        bool acceleration_structure = false, ray_query = false;
        VkPhysicalDeviceAccelerationStructurePropertiesKHR limits{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR};
    };
    /**
     * @brief 物理设备名称、UUID、API 版本及 vendor/device 标识。
     */
    struct DeviceInfo {
        std::string name;
        std::array<std::uint8_t, VK_UUID_SIZE> uuid{};
        std::uint32_t api_version = 0;
        std::uint32_t vendor = 0;
        std::uint32_t device = 0;
        VkPhysicalDeviceLimits limits{};
        VkPhysicalDeviceFeatures features{};
        std::uint32_t timestamp_valid_bits = 0;
        RayCapabilities rays;
        /// @brief 已核验并启用 Win32 外部缓冲与二进制 semaphore 导出能力。
        bool external_interop = false;
        /// @brief 已启用 KHR 或 EXT swapchain maintenance1，可为每次呈现指定回收 fence。
        bool present_fences = false;
    };
    /**
     * @brief 当前设备实际加载的扩展函数表。
     */
    struct DeviceApi {
        PFN_vkCreateAccelerationStructureKHR vkCreateAccelerationStructureKHR = nullptr;
        PFN_vkDestroyAccelerationStructureKHR vkDestroyAccelerationStructureKHR = nullptr;
        PFN_vkGetAccelerationStructureBuildSizesKHR vkGetAccelerationStructureBuildSizesKHR = nullptr;
        PFN_vkCmdBuildAccelerationStructuresKHR vkCmdBuildAccelerationStructuresKHR = nullptr;
        PFN_vkGetAccelerationStructureDeviceAddressKHR vkGetAccelerationStructureDeviceAddressKHR = nullptr;
#define QCODEX_VK_DEVICE(name) PFN_##name name = nullptr;
#include "functions.inc"
#undef QCODEX_VK_DEVICE
        PFN_vkGetMemoryWin32HandleKHR vkGetMemoryWin32HandleKHR = nullptr;
        PFN_vkGetSemaphoreWin32HandleKHR vkGetSemaphoreWin32HandleKHR = nullptr;
        PFN_vkSetDebugUtilsObjectNameEXT vkSetDebugUtilsObjectNameEXT = nullptr;
        PFN_vkCmdBeginDebugUtilsLabelEXT vkCmdBeginDebugUtilsLabelEXT = nullptr;
        PFN_vkCmdEndDebugUtilsLabelEXT vkCmdEndDebugUtilsLabelEXT = nullptr;
    };
    /** @brief VMA 原生内存块的当前、峰值和上限字节，包含空闲子分配与在途资源；按 heap 分类而非 HOST_VISIBLE。 */
    struct MemoryUsage {
        std::uint64_t device = 0, host = 0, peak_device = 0, peak_host = 0;
        std::uint64_t maximum_device = 0, maximum_host = 0;
        /// @brief VMA 子分配请求量及驱动报告的 heap 使用/预算；均为独立观察，不重复计入 CPU 租约。
        std::uint64_t requested_device = 0, requested_host = 0, driver_device = 0, driver_host = 0;
        std::uint64_t heap_budget_device = 0, heap_budget_host = 0;
        /// @brief 为 false 时 driver_* / heap_budget_* 来自 VMA 自有块估计，不能解释为驱动全 heap 的实测。
        bool driver_budget_available = false;
    };
    /**
     * @brief 原生 Vulkan 实例、设备及队列的共享寿命所有者。
     */
    class Context final {
    public:
        explicit Context(Options options = {});
        ~Context();
        Context(const Context &) = delete;
        Context &operator=(const Context &) = delete;
        VkInstance instance() const;
        /** @brief 借用本 Context 的实例加载器；函数地址在 Context 存活期间有效。 */
        PFN_vkGetInstanceProcAddr instance_loader() const;
        VkPhysicalDevice physical_device() const;
        VkDevice device() const;
        VkQueue queue() const;
        /** @brief 宿主队列操作的共享外部同步锁；桌面用它串行化提交与呈现。 */
        std::recursive_mutex &submission_mutex() const;
        MemoryUsage memory_usage() const;
        std::shared_ptr<memory::Budget> cpu_memory() const;
        std::uint32_t queue_family() const;
        const DeviceInfo &info() const;
        const DeviceApi &api() const;
        VkFormatProperties format_properties(VkFormat format) const;
        /// @brief Vulkan 1.3 最优平铺的完整特性位，含深度比较采样。
        VkFormatFeatureFlags2 optimal_format_features(VkFormat format) const;
        VkImageFormatProperties image_properties(VkFormat format,
            VkImageUsageFlags usage,
            VkImageCreateFlags flags = 0,
            VkImageType type = VK_IMAGE_TYPE_2D) const;
        std::shared_ptr<ValidationLog> validation_log() const;
        /// @note 提交所有者须排除全部并发宿主队列操作；正常桌面录制归对应窗口的 Qt 渲染线程，不能从任意 worker 调用。
        void wait_idle() const;
        void name_object(VkObjectType, std::uint64_t handle, const char *name) const;
        void begin_label(VkCommandBuffer, const char *name) const;
        void end_label(VkCommandBuffer) const;
        /** @brief 原生执行线程在正常 fence 退休后收取可用 Tracy 查询；不等待 GPU。 */
        void collect_measurement() const;
        /** @brief 在 Context 内串行访问驱动 pipeline cache；不持有锁调用其他业务或 Qt。 */
        /** @brief 显式保存兼容驱动缓存；失败只影响可重建缓存，调用者独立报告，不改写渲染结果。
         * @note 与 pipeline 创建串行取快照，锁外写文件；析构不持久化。
         */
        bool save_pipeline_cache(diagnostics::Failure &) const;
        VkResult create_graphics_pipeline(const VkGraphicsPipelineCreateInfo &, VkPipeline &) const;
        VkResult create_compute_pipeline(const VkComputePipelineCreateInfo &, VkPipeline &) const;

    private:
        friend class GpuScope;
        friend class Buffer;
        friend class Image;
        MemoryAllocator &memory_allocator() const;
        GpuMeasurement *measurement_gpu() const;
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
    /**
     * @brief 在指定命令缓冲区中开启并按 RAII 寿命结束的调试标注区间。
     */
    class DebugRegion final {
    public:
        DebugRegion(const Context &context, VkCommandBuffer commands, const char *name)
            : context(context), commands(commands) {
            this->context.begin_label(this->commands, name);
        }
        DebugRegion(const DebugRegion &) = delete;
        DebugRegion &operator=(const DebugRegion &) = delete;
        DebugRegion(DebugRegion &&) = delete;
        DebugRegion &operator=(DebugRegion &&) = delete;
        ~DebugRegion() {
            this->context.end_label(this->commands);
        }

    private:
        const Context &context;
        VkCommandBuffer commands;
    };
} // namespace qcodex::vulkan

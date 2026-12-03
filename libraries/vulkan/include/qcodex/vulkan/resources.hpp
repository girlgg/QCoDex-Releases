#pragma once
#include <qcodex/vulkan/context.hpp>
#include <span>

namespace qcodex::vulkan {
    /**
     * @brief 拥有 GPU timestamp query 区间；查询结果以实际 GPU 完成时序为准。
     * @note 成对 timestamp 保留至提交 fence 完成；调用方在录制区间前重置一次，只读取已退休范围。
     */
    class TimestampIntervals final {
    public:
        TimestampIntervals(std::shared_ptr<Context>, std::uint32_t intervals);
        ~TimestampIntervals();
        TimestampIntervals(const TimestampIntervals &) = delete;
        TimestampIntervals &operator=(const TimestampIntervals &) = delete;
        void reset(VkCommandBuffer) const;
        void begin(VkCommandBuffer, std::uint32_t interval) const;
        void end(VkCommandBuffer, std::uint32_t interval) const;
        /// @note 非阻塞查询，范围尚不可用时不返回计时值。
        std::vector<std::uint64_t> nanoseconds(std::uint32_t first, std::uint32_t count) const;

    private:
        std::shared_ptr<Context> context;
        VkQueryPool pool = VK_NULL_HANDLE;
        std::uint32_t intervals = 0;
    };
    /**
     * @brief 拥有原生缓冲区及内存分配，调用方在 GPU 使用结束后退休所有权。
     */
    class Buffer final {
    public:
        Buffer(std::shared_ptr<Context> context,
            VkDeviceSize size,
            VkBufferUsageFlags usage,
            VkMemoryPropertyFlags memory,
            std::shared_ptr<const void> host_reservation = {},
            bool external_shared = false);
        ~Buffer();
        Buffer(const Buffer &) = delete;
        Buffer &operator=(const Buffer &) = delete;
        VkBuffer handle() const;
        VkDeviceSize size() const;
        VkBufferUsageFlags usage() const;
        VkDeviceAddress device_address() const;
        /** @brief 导出专用外部内存的 NT handle；调用者导入后负责 CloseHandle，不转移 Buffer 寿命。 */
        void *export_memory_handle() const;
        /// @brief 外部导入的完整专用分配字节数，Buffer 数据从偏移 0 开始。
        VkDeviceSize allocation_size() const;
        /// @brief 写入持久映射并 flush；offset 相对 buffer，VMA 处理 allocation 偏移和原子对齐。
        /// @note 调用者先退休冲突 GPU 使用；HOST_COHERENT 仅为偏好，不要求硬件提供。
        void write(std::span<const std::byte> bytes, VkDeviceSize offset = 0);
        /// @brief 在调用者确认复制 fence 完成后 invalidate 并复制完整缓冲区；不隐式等待 GPU。
        std::vector<std::byte> read() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
    /** @brief 可导出到同一物理设备的二进制 semaphore；所有者在实际外部和 Vulkan 消费结束后销毁。 */
    class ExternalSemaphore final {
    public:
        explicit ExternalSemaphore(std::shared_ptr<Context>);
        ~ExternalSemaphore();
        ExternalSemaphore(const ExternalSemaphore &) = delete;
        ExternalSemaphore &operator=(const ExternalSemaphore &) = delete;
        VkSemaphore handle() const {
            return semaphore;
        }
        /// @brief 返回调用者拥有的 NT handle，导入不转移本对象寿命。
        void *export_handle() const;

    private:
        std::shared_ptr<Context> context;
        VkSemaphore semaphore = VK_NULL_HANDLE;
    };
    /**
     * @brief 原生加速结构及其存储 / Context 的所有者。
     * @note 构建输入与本对象均须存活至提交 fence；slot 所有者在 record_build()（含原位 refit）前先退休旧使用者。
     */
    class AccelerationStructure final {
    public:
        static bool open(std::shared_ptr<Context>,
            VkAccelerationStructureTypeKHR,
            std::span<const VkAccelerationStructureGeometryKHR>,
            std::span<const std::uint32_t> maximum_primitives,
            bool updateable,
            std::unique_ptr<AccelerationStructure> &operation_output,
            diagnostics::Failure &operation_failure);
        ~AccelerationStructure();
        AccelerationStructure(const AccelerationStructure &) = delete;
        AccelerationStructure &operator=(const AccelerationStructure &) = delete;
        VkAccelerationStructureKHR handle() const;
        VkDeviceAddress device_address() const;
        /** @brief 录制 build / update；同一命令内可依赖前序 build，跨命令须先报告真实退休。
         * @note 调用者保持输入、索引内容和活跃 primitive 合同；录制不表示已提交或完成。
         */
        bool record_build(VkCommandBuffer,
            std::span<const VkAccelerationStructureGeometryKHR>,
            std::span<const VkAccelerationStructureBuildRangeInfoKHR>,
            diagnostics::Failure &operation_failure,
            bool update = false);
        /// @brief 所有者仅在含本次 build 的真实 fence 完成后调用；静态结构此时释放 scratch。
        void retire_build();
        /// @brief 仅在命令未提交且被放弃时调用，撤销录制事实，不改变前次有效 build。
        void abandon_build();

    private:
        AccelerationStructure();
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
    /**
     * @brief 原生图像尺寸、格式、用途、层 / mip 及采样描述。
     */
    struct ImageDescription {
        VkExtent2D size{};
        VkFormat format = VK_FORMAT_UNDEFINED;
        VkImageUsageFlags usage = 0;
        VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
        std::uint32_t mip_levels = 1, array_layers = 1;
        bool cube = false;
        VkImageType type = VK_IMAGE_TYPE_2D;
        std::uint32_t depth = 1;
        bool array_view = false;
    };
    /**
     * @brief 持有 VMA 图像、内存及默认 view；不接管 Qt 外部图像。
     */
    class Image final {
    public:
        Image(std::shared_ptr<Context> context, ImageDescription description);
        Image(std::shared_ptr<Context> context,
            VkExtent2D size,
            VkFormat format,
            VkImageUsageFlags usage,
            VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT,
            VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT);
        ~Image();
        Image(const Image &) = delete;
        Image &operator=(const Image &) = delete;
        VkImage handle() const;
        VkImageView view() const;
        VkExtent2D size() const;
        VkFormat format() const;
        const ImageDescription &description() const;
        std::shared_ptr<Context> context() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
    /**
     * @brief 持有源 Image 共享所有权的原生子资源视图。
     * @note view 保留源图像，descriptor / 提交所有者须继续保留这些 view。
     */
    class ImageView final {
    public:
        ImageView(std::shared_ptr<const Image> image, VkImageViewType type, VkImageSubresourceRange range);
        ~ImageView();
        ImageView(const ImageView &) = delete;
        ImageView &operator=(const ImageView &) = delete;
        VkImageView handle() const {
            return this->view;
        }

    private:
        std::shared_ptr<const Image> image;
        VkImageView view = VK_NULL_HANDLE;
    };
    /**
     * @brief 持有实际 Context 的原生 sampler 所有者。
     */
    class Sampler final {
    public:
        Sampler(std::shared_ptr<Context> context, const VkSamplerCreateInfo &description);
        ~Sampler();
        Sampler(const Sampler &) = delete;
        Sampler &operator=(const Sampler &) = delete;
        VkSampler handle() const {
            return sampler;
        }

    private:
        std::shared_ptr<Context> context;
        VkSampler sampler = VK_NULL_HANDLE;
    };
    /// @note 命令缓冲区引用的全部资源须存活至所属提交 fence 完成；这些对象不插入隐式 device wait。
    void image_barrier(const Context &context,
        VkCommandBuffer commands,
        VkImage image,
        VkImageLayout before,
        VkImageLayout after,
        VkPipelineStageFlags source_stage,
        VkAccessFlags source_access,
        VkPipelineStageFlags destination_stage,
        VkAccessFlags destination_access,
        VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT);
    void image_barrier(const Context &context,
        VkCommandBuffer commands,
        VkImage image,
        VkImageLayout before,
        VkImageLayout after,
        VkPipelineStageFlags source_stage,
        VkAccessFlags source_access,
        VkPipelineStageFlags destination_stage,
        VkAccessFlags destination_access,
        VkImageSubresourceRange range);
} // namespace qcodex::vulkan

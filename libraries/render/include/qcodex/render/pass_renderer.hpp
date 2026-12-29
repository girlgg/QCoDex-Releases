#pragma once
#include <atomic>
#include <qcodex/shader/cache.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/render/graphics_pipeline.hpp>
#include <qcodex/render/spatial.hpp>
#include <qcodex/render/denoise.hpp>
#include <qcodex/render/staging_budget.hpp>
#include <qcodex/jobs/executor.hpp>
#include <variant>
#include <chrono>

namespace qcodex::render {
    class DeviceCache;
    /**
     * @brief 共享不可变缓冲区源的有界字节读取合同，offset 与输出长度均以字节计。
     * @note 不可变宿主输入；实现保留 read() 所需全部所有者，范围可并发请求且不依赖当前视图。
     */
    class BufferSource {
    public:
        virtual ~BufferSource() = default;
        /// @brief 可直接借用的完整不可变字节，有效期同来源。空视图表示按区间生成。
        virtual std::span<const std::byte> contiguous() const {
            return {};
        }
        virtual std::size_t size() const = 0;
        virtual bool read(std::size_t offset,
            std::span<std::byte>,
            diagnostics::Failure &operation_failure,
            std::stop_token) const = 0;
    };
    /**
     * @brief pass 缓冲区描述，可自有初始字节或保留按需读取来源。
     */
    struct PassBuffer {
        VkDeviceSize size = 0;
        VkBufferUsageFlags usage = 0;
        std::vector<std::byte> initial;
        /// @note 可变 CPU 输入保持宿主可写，GPU scratch 资源须明确关闭宿主写入。
        bool host_visible = true;
        std::shared_ptr<const BufferSource> source;
        /// @brief 为同 GPU 降噪互操作建立专用可导出的设备内存，不能共享普通暂存分配。
        bool external_shared = false;

        bool initial_size(std::size_t &operation_output, diagnostics::Failure &operation_failure) const;
        bool read_initial(std::size_t offset,
            std::span<std::byte>,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool initial_sha256(
            std::string &operation_output, diagnostics::Failure &operation_failure, std::stop_token = {}) const;
    };
    /**
     * @brief 一个图像 mip / 层范围的上传字节。
     */
    struct PassImageUpload {
        std::uint32_t mip = 0, first_layer = 0, layer_count = 1;
        std::vector<std::byte> data;
        /// @brief 格式、行距和切片布局均匹配的原生输入，别名指针保活所属像素块。
        std::shared_ptr<const std::byte> native;
        std::size_t native_size = 0;
        std::span<const std::byte> bytes() const {
            if (native) {
                return {native.get(), native_size};
            }
            return data;
        }
    };
    /**
     * @brief pass 图像原生描述与分层上传数据。
     */
    struct PassImage {
        vulkan::ImageDescription description;
        std::vector<PassImageUpload> uploads;
        /// @brief 由实际采样与附件用途要求的最优平铺格式能力。
        VkFormatFeatureFlags2 required_features = 0;
    };
    /**
     * @brief BLAS 三角形输入的缓冲区键、字节跨度和元素数量。
     */
    struct PassRayTriangles {
        std::string vertices, indices;
        VkDeviceSize vertex_stride = 0;
        std::uint32_t vertex_count = 0, triangle_count = 0;
        bool opaque = true;
    };
    /**
     * @brief TLAS 实例的底层结构、放置矩阵与可见性键。
     */
    struct PassRayInstance {
        std::string bottom_level;
        Matrix transform = identity_matrix;
        std::uint32_t material = 0;
        std::uint8_t mask = 255;
        std::optional<std::uint32_t> visibility_key, placement_index;
        VkGeometryInstanceFlagsKHR flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
    };
    /**
     * @brief 底层三角形或顶层实例的加速结构描述。
     */
    struct PassAccelerationStructure {
        std::variant<std::vector<PassRayTriangles>, std::vector<PassRayInstance>> geometry;
        bool updateable = false;
    };
    /**
     * @brief 资源内容的跨帧约定；瞬态内容每帧由图生产，外部输出延长到实际消费者退休。
     */
    enum class ResourceLifetime {
        frame,
        transient,
        history,
        /// @brief 同一视图的录制按同一图形队列顺序提交时，供各 slot 共享连续历史。
        view_history,
        external_output
    };
    /** @brief 带稳定身份的共享资源声明；immutable 单独表示分配及输入内容的不可变性。 */
    class PassResource {
    public:
        using Value = std::variant<PassBuffer, PassImage, VkSamplerCreateInfo, PassAccelerationStructure>;
        PassResource(std::string identity,
            Value value,
            bool read_only = false,
            ResourceLifetime lifetime = ResourceLifetime::frame)
            : id(std::move(identity)), immutable(read_only), lifetime(lifetime),
              resource_value(std::make_shared<const Value>(std::move(value))) {}
        const Value &value() const {
            return *resource_value;
        }
        const std::shared_ptr<const Value> &shared_value() const {
            return resource_value;
        }
        /** @brief 计算实际不可变图像描述与全部初始上传内容的稳定键，不使用资源名或来源声明摘要。
         * @param[out] operation_output 成功时替换；非不可变图像或无实际上传数据时为空。
         * @note 与 Render 的既有不可变资源内容键一致；不表示 GPU 创建或上传已经完成。
         */
        bool immutable_image_upload_key(
            std::string &operation_output, diagnostics::Failure &operation_failure, std::stop_token cancel = {}) const;
        std::string id;
        bool immutable = false;
        ResourceLifetime lifetime = ResourceLifetime::frame;

    private:
        std::shared_ptr<const Value> resource_value;
    };
    /**
     * @brief shader 源码名及共享不可变文本所有权。
     */
    struct PassSource {
        std::string name;
        std::shared_ptr<const std::string> text;
    };
    /**
     * @brief descriptor group/binding 到资源键的明确映射。
     */
    struct PassBinding {
        std::uint32_t group = 0, binding = 0;
        std::string resource;
        /// @brief 此入口在有效范围内先写后用，不依赖上一份内容。仅对可写存储绑定有效。
        bool initializes = false;
        /// @brief 仅在采样深度模板附件时选择无符号模板分量，默认采样深度。
        bool sample_stencil = false;
    };
    /**
     * @brief 颜色附件及 resolve、load/store 与清除值。
     */
    struct PassColor {
        std::string image;
        std::string resolve_image;
        VkAttachmentLoadOp load = VK_ATTACHMENT_LOAD_OP_CLEAR;
        VkClearColorValue clear{};
        VkAttachmentStoreOp store = VK_ATTACHMENT_STORE_OP_STORE;
    };
    /**
     * @brief 深度附件及加载和清除行为。
     */
    struct PassDepth {
        std::string image;
        VkAttachmentLoadOp load = VK_ATTACHMENT_LOAD_OP_LOAD;
        /// @brief 主观察 D32 Reversed-Z 的空深度；独立相机显式指定自己的清除值。
        float clear = 0;
    };
    /**
     * @brief 顶点 / 索引绑定、实例范围与绘制状态。
     */
    struct PassDraw {
        std::vector<std::pair<std::uint32_t, std::string>> vertex_buffers;
        std::string index_buffer;
        std::uint32_t count = 3, instances = 1;
        std::uint32_t stencil_reference = 0;
        std::uint32_t first_instance = 0;
        std::optional<std::uint32_t> visibility_key, activity_key;
        /// @brief 来源已冻结的顶点或索引起点；索引绘制另保留原始有符号 BaseVertex。
        std::uint32_t first_vertex = 0, first_index = 0;
        std::int32_t vertex_offset = 0;
        /// @brief 使用 activity_key 对应的手选或首个可用级，独立于相机实例可见范围。
        std::optional<std::uint32_t> projection_index;
        /// @brief 从当前槽的紧密实例上传长度计算数量。分别指定缓冲名和记录字节数，instances 为上限。
        std::optional<std::pair<std::string, std::uint32_t>> uploaded_instances;
        /// @brief 显式捕获分配的视图内绘制编号。零表示无需逐项统计。
        std::uint64_t observation_id = 0;
    };
    /**
     * @brief graphics pass 的入口、pipeline 状态、附件与绘制列表。
     */
    struct PassGraphics {
        PassSource source;
        std::string vertex;
        /// @brief 仅写深度且没有颜色附件的 pass 可省略片元入口。
        std::string fragment;
        GraphicsState state;
        VkExtent2D extent{};
        std::vector<PassColor> colors;
        std::optional<PassDepth> depth;
        std::vector<PassBinding> bindings;
        std::vector<PassDraw> draws;
    };
    /**
     * @brief compute pass 的入口、工作组数量及资源绑定。
     */
    struct PassCompute {
        PassSource source;
        std::string entry;
        std::array<std::uint32_t, 3> groups{1, 1, 1};
        std::vector<PassBinding> bindings;
        /** @brief GPU 生成的 VkDispatchIndirectCommand 缓冲区及字节偏移；空值使用固定 groups。 */
        std::optional<std::pair<std::string, VkDeviceSize>> indirect;
    };
    /**
     * @brief 图像复制的来源与目标资源键。
     * @note 将单级颜色图的全部数组层复制到目标指定级。目标其余级的内容保持不变。
     */
    struct PassImageCopy {
        std::string source, destination;
        /// @brief 目标 mip 序号，源尺寸必须等于该级的完整尺寸。
        std::uint32_t destination_mip = 0;
    };
    /**
     * @brief 缓冲区填充的目标与 32 位模式值。
     */
    struct PassBufferFill {
        std::string destination;
        std::uint32_t value = 0;
    };
    /**
     * @brief 在依赖访问之前清除单采样颜色、深度或深度模板图像。
     * @note 颜色按浮点或归一化值清除。深度只读取 value[0]，范围为 [0, 1]。深度模板图像同时清零模板。
     */
    struct PassImageClear {
        std::string destination;
        std::array<float, 4> value{};
    };
    /**
     * @brief 加速结构建立或更新的目标及执行策略。
     */
    struct PassAccelerationBuild {
        std::string destination;
        bool update = false, once = false;
    };
    /** @brief 帧内重建和最终合成的语义用途，独立于诊断名称。 */
    enum class PassPurpose {
        denoise_pack,
        denoise_unpack,
        general,
        opaque_depth,
        opaque_samples,
        opaque_visibility,
        view_clear,
        /// @brief 无条件初始化槽内持久图像，首次提交后复用同一分配。
        slot_setup,
        display_composite
    };
    /** @brief 一种明确原生操作及其活动键和显示条件，不建立动态业务任务协议。 */
    struct RenderPass {
        std::string name;
        std::variant<PassGraphics, PassCompute, PassImageCopy, PassBufferFill, PassImageClear, PassAccelerationBuild>
            value;
        std::vector<std::uint32_t> activity_keys;
        std::uint32_t surface_modes = 7;
        std::uint32_t display_mask = 0;
        bool hide_when_facing = false;
        /// @brief 路径批次内的采样偏移；全局 / 材质普通 pass 不设置。
        std::optional<std::uint32_t> path_sample;
        /// @brief 帧依赖用途；name 仅用于诊断，不参与执行判定。
        PassPurpose purpose = PassPurpose::general;
        /// @brief 可排序绘制在本次计划中的稳定序号，供组装结束后定位。
        std::optional<std::size_t> sort_key;
        /// @brief 非零时，仅允许本组连续绘制互换位置。
        std::uint32_t sort_group = 0;
    };
    /// @brief 使用已核验的实例范围判断当前 pass 是否有必要执行，保留无可见绘制时的附件清除。
    bool pass_has_visible_work(const RenderPass &, const DrawVisibility &);
    /**
     * @brief 实际上传字节、分块和阶段计数；*_ns 为纳秒。
     */
    struct UploadStatistics {
        std::uint64_t bytes = 0, chunks = 0, preparation_batches = 0, preparation_queue_ns = 0, preparation_ns = 0;
        std::uint64_t record_calls = 0, record_ns = 0, gpu_ns = 0, gpu_chunks = 0;
        /// @brief 后台实际创建的 staging 缓冲区数；同一缓冲区可承载多个复制块。
        std::uint64_t staging_buffers = 0;
        /// @brief 本执行器实际计划复制的字节，排除已复用资源和 staging 对齐填充。
        std::uint64_t planned_bytes = 0;
        /// @brief 本执行器按内容从设备复用的已发布资源数，不含计划内部去重。
        std::uint64_t device_reuses = 0;
    };
    /**
     * @brief 资源与 pass 准备耗时，单位纳秒。
     */
    struct PassPreparationStatistics {
        std::uint64_t resources_ns = 0, passes_ns = 0;
    };
    /**
     * @brief 实际录制的绘制、三角形、compute dispatch 和采样数量。
     */
    struct PassStatistics {
        /// @brief 仅含实际录制过命令的绘制项，分段可见区间分别计入调用次数。
        struct RecordedDraw {
            std::uint64_t observation_id = 0, draw_calls = 0, instances = 0;
        };
        std::vector<RecordedDraw> source_draws;
        /// @brief 本次实际录入命令缓冲区的最后一个显示绘制，空表示未录制。
        std::string recorded_display;
        /// @brief 主视图按 LOD 统计的可见网格实例数，同一实例的不同网格分别计数。
        std::vector<std::uint64_t> visible_by_lod;
        std::uint64_t draw_calls = 0, triangles = 0, compute_dispatches = 0, recorded_samples = 0;
        DenoiseReport denoise;
        /// @brief 视图在当前相机位置还需录制的水面矩纹理更新次数，空值表示本帧没有该路径。
        std::optional<std::uint32_t> water_sun_history_updates_remaining;
    };
    /**
     * @brief 已完成编译产物与可选原始 shader 文本的共享所有权。
     */
    struct PassShader {
        shader::SharedArtifact artifact;
        std::shared_ptr<const std::string> source;
    };
    /**
     * @brief 完整资源 / pass 计划，显式共享 CPU 编译缓存与同 Context 的 DeviceCache。
     */
    struct PassPlan {
        /** @brief 单次视图创建的后台进度。计数包含各帧槽，合计值为零时仍在规划。 */
        struct Progress {
            std::atomic<std::uint64_t> completed{0}, total{0};
        };
        std::vector<PassResource> resources;
        std::vector<RenderPass> passes;
        /// @note 场景依赖规划使用的入口反射继续用于 GPU 创建；匹配包含源码字节、dialect、阶段和入口。
        std::vector<PassShader> shaders;
        std::shared_ptr<shader::CompilerCache> compilation;
        std::shared_ptr<DeviceCache> device_programs;
        std::shared_ptr<Progress> progress;
    };
    /** @brief 完成反射和资源寻址的只读视图计划，供同一视图的帧槽共同持有。 */
    struct PreparedPassPlan;
    /** @brief 消费已裁剪的计划，校验实际绑定并冻结不可变资源内容键。identity_ns 仅在成功时返回本批资源标识墙钟纳秒。 */
    bool prepare_pass_plan(PassPlan plan,
        std::shared_ptr<const PreparedPassPlan> &output,
        std::uint64_t &identity_ns,
        diagnostics::Failure &failure,
        std::stop_token cancel);
    /// @note 帧依赖规划和原生执行共用 CPU 入口编译 / 反射；共享不可变结果保留其缓存条目。
    bool prepare_pass_shader(PassPlan &,
        const PassSource &,
        const std::string &entry,
        shader::Stage,
        shader::SharedArtifact &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
    /** @brief 跨 API 降噪在真实 GPU 提交边界分开原始采样与显示合成，普通渲染使用 all。 */
    enum class PassRecordPart {
        all,
        sampling,
        display
    };
    /**
     * @brief 一个执行实例的可变资源、descriptor 与上传所有者，按真实提交 fence 退休。
     * @note 一个准备完成的原生执行拥有全部资源、绑定和 pipeline，每个 frame slot 独占一个实例；录制、提交及复用遵守所有者的真实 fence。准备在 backend 通道构造，不提交队列；record() 不编译 shader 或创建 pipeline / descriptor。
     */
    class PassRenderer final {
    public:
        /**
         * @brief 准备单个 frame slot 的 pass 执行实例。
         * @param[in] same_view 同一视图已准备的第一个 slot，供后续 slot 复用 view_history。
         */
        static bool open(std::shared_ptr<vulkan::Context> context,
            std::shared_ptr<const PreparedPassPlan> plan,
            jobs::Executor &,
            std::shared_ptr<StagingBudget>,
            std::unique_ptr<PassRenderer> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const PassRenderer *previous = nullptr,
            const PassRenderer *programs = nullptr,
            const PassRenderer *same_view = nullptr);
        ~PassRenderer();
        PassRenderer(const PassRenderer &) = delete;
        PassRenderer &operator=(const PassRenderer &) = delete;
        /**
         * @brief 在已退休 slot 的提交线程录制异步准备完成的上传块。
         * @param[in] recording_budget 本次录制的 CPU 时间预算；至少推进一个块，后台准备与 GPU 等待不计入预算。
         * @note 调用前须退休此 slot 的真实 fence；尚未就绪时保留先前输出并请求后续帧。
         */
        bool record_uploads(VkCommandBuffer commands,
            std::uint32_t frame_slot,
            bool &operation_output,
            diagnostics::Failure &operation_failure,
            std::chrono::nanoseconds recording_budget = std::chrono::milliseconds(1));
        /// @note 仅供显式离屏所有者等待；桌面帧继续轮询就绪状态。
        bool wait_upload_preparation(diagnostics::Failure &operation_failure);
        void cancel_upload_preparation();
        UploadStatistics upload_statistics() const;
        /** @brief 最后上传批次中将不可变输入转换到共享读取状态；调用者仍须等待该批次真实完成。 */
        bool finish_immutable_uploads(VkCommandBuffer, diagnostics::Failure &);
        /** @brief 仅在本执行器上传 / 使用的真实 fence 完成后发布不可变分配；不共享可变状态。 */
        void publish_shared_resources();
        PassPreparationStatistics preparation_statistics() const;
        /// @brief 帧命令实际提交后标记本槽的初始化绘制已生效。
        void submitted();
        /// @note 场景所有者可提供排序；仅独立 surface 范围可重排，资源 / 准备依赖保持原序。
        bool record(VkCommandBuffer commands,
            PassStatistics &operation_output,
            diagnostics::Failure &operation_failure,
            std::span<const std::uint32_t> order = {},
            const DrawVisibility *visibility = nullptr,
            SurfaceMode mode = SurfaceMode::lit,
            std::uint32_t display_flags = 0,
            std::uint32_t path_samples = UINT32_MAX,
            PassRecordPart part = PassRecordPart::all,
            bool denoised = false);
        /// @note 输出消费者声明实际用途，使后续录制正确转换同一分配的图像状态；显示输出保持原生，不读回 CPU。
        bool image(const std::string &id,
            const vulkan::Image *&operation_output,
            diagnostics::Failure &operation_failure) const;
        bool buffer(const std::string &id,
            const vulkan::Buffer *&operation_output,
            diagnostics::Failure &operation_failure) const;
        /// @note 宿主写入前，所有者须先退休该 frame slot 的实际 fence。
        bool ray_visibility(const DrawVisibility &, diagnostics::Failure &operation_failure);
        bool write_buffer(
            const std::string &id, std::span<const std::byte> bytes, diagnostics::Failure &operation_failure);
        bool image_access(VkCommandBuffer commands,
            const std::string &id,
            VkImageLayout layout,
            VkPipelineStageFlags stages,
            VkAccessFlags access,
            diagnostics::Failure &operation_failure);
        bool buffer_access(VkCommandBuffer commands,
            const std::string &id,
            VkPipelineStageFlags stages,
            VkAccessFlags access,
            diagnostics::Failure &operation_failure);
        /** @brief 录制外部设备内存所有权交接；acquire 调用之前须以 semaphore 等待外部处理结束。 */
        bool external_buffer_access(VkCommandBuffer, const std::string &, bool release, diagnostics::Failure &);
        std::vector<std::string> pass_names() const;
        void watch_outputs(std::span<const std::string>);
        bool output_written(const std::string &) const;

    private:
        PassRenderer();
        bool initialize(std::shared_ptr<vulkan::Context> context,
            std::shared_ptr<const PreparedPassPlan> plan,
            jobs::Executor &jobs,
            std::shared_ptr<StagingBudget> staging,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel,
            const PassRenderer *previous,
            const PassRenderer *programs,
            const PassRenderer *same_view);
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
} // namespace qcodex::render

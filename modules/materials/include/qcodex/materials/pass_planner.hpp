#pragma once
#include <qcodex/render/scene_techniques.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/materials/instance.hpp>
#include <qcodex/render/pass_renderer.hpp>
#include <unordered_map>

namespace qcodex::materials {
    /**
     * @brief 实际可绑定的纹理资源、逻辑尺寸及原始 mip 覆盖。
     * @note resident 所有者选择实际完整视图及色彩格式；逻辑尺寸和原生 mip 对应关系描述该次上传。
     */
    struct ResidentTexture {
        std::string resource;
        material::TextureDimension dimension = material::TextureDimension::d2;
        VkExtent2D logical_extent{};
        std::optional<std::uint32_t> source_mip;
        std::uint32_t source_mip_count = 0;
        /// @brief 实际不可变 PassResource 图像及全部上传内容的键；为空时只按物理资源匹配。
        std::string immutable_upload_key;
    };
    using ResidentResolver = std::function<std::optional<ResidentTexture>(const TextureInput &)>;
    /**
     * @brief 当前纹理完整视图、可用性及逻辑尺寸比例，不替代来源核验。
     */
    struct TextureObservation {
        std::string resource;
        material::TextureDimension dimension;
        std::array<std::uint32_t, 4> full_view{}, availability{};
        std::array<float, 2> logical_ratio{1, 1};
        bool resident = false;
        /// @brief 仅从实际不可变上传传递的内容键，不替代来源引用、lease 或视图核验。
        std::string immutable_upload_key;
        bool operator==(const TextureObservation &) const = default;
    };
    /**
     * @brief 实例实际 descriptor 绑定与纹理观察信息。
     */
    struct BoundMaterial {
        std::vector<render::PassBinding> bindings;
        std::map<std::uint32_t, TextureObservation> textures;
    };
    /**
     * @brief 在现有渲染计划中解析 resident 图像，并按资源身份追加材质及其绘制绑定。
     * @note 借用计划。绑定期间的资源追加均经本对象，保留资源顺序和重复身份检查。
     */
    class MaterialPassBindings final {
    public:
        explicit MaterialPassBindings(render::PassPlan &);
        bool append(render::PassResource, diagnostics::Failure &operation_failure);
        /// @brief 准备实例的 uniform、sampler、fallback 和 resident 图像观察数据。
        bool bind(const Instance &,
            std::string prefix,
            const ResidentResolver &,
            BoundMaterial &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {});

    private:
        bool image_resource(const std::string &id,
            const render::PassResource *&operation_output,
            diagnostics::Failure &operation_failure) const;

        render::PassPlan &plan;
        std::unordered_map<std::string, std::size_t> resource_index;
    };
    /**
     * @brief 一个几何绘制的顶点布局、状态键及常规 / 准备绘制列表。
     */
    struct SceneDraw {
        render::GraphicsState vertex_layout;
        /// @note 共享场景 ABI 预留 group 2 / binding 0 为 draw uniform，网格不能替换材质或准备输入。
        std::optional<std::string> draw_uniform, preparation_draw_uniform;
        /// @brief 本 mesh 已上传的实际只读源 buffer；固定 set2/binding2，不替换材质或准备资源。
        std::optional<std::string> source_buffer;
        /// @brief 供场景读取的独立顶点光照图坐标，使用 set2/binding3。
        std::optional<std::string> lightmap_coordinates;
        std::optional<std::uint32_t> activity_key;
        std::vector<render::PassDraw> draws;
        /// @note 准备阶段光栅化完整网格放置，独立于后续可见 / LOD 绘制范围，两者均由可见性所有者提供。
        std::vector<render::PassDraw> preparation_draws;
        bool visible = true;
    };
    /**
     * @brief 场景材质 ID、共享实例及其绑定和几何绘制。
     */
    struct SceneMaterial {
        std::uint64_t id = 0;
        std::shared_ptr<const Instance> instance;
        BoundMaterial bound;
        std::vector<SceneDraw> meshes;
    };
    /** @brief 来源已解释的累积附件及首写初始化；保留内容须由同一帧图或历史资源提供。 */
    struct AccumulationAttachment {
        std::string image;
        bool clear = false;
        std::array<float, 4> clear_value{};
    };
    /** @brief 来源累积与 resolve 的深度 / 模板动作及共享附件，动态参考值缺失时不能以零代替。 */
    struct AccumulationFrameState {
        std::string depth_stencil_image;
        material::DepthStencilState producer, resolve;
        std::optional<std::uint32_t> producer_stencil_reference, resolve_stencil_reference;
        /// @brief 原生位置链的实际正面约定；不能沿用未参与原生变换的预览放置镜像结果。
        std::optional<VkFrontFace> producer_front, resolve_front;
        /// @brief 已核验并冻结的原 resolve 几何、布局及命令参数；不生成替代全屏三角。
        render::GraphicsState resolve_vertex_layout;
        std::vector<render::PassDraw> resolve_draws;
    };
    /**
     * @brief 材质处理使用的视口、采样、深度和帧资源合同。
     */
    struct ProcessingContext {
        std::string prefix;
        VkExtent2D viewport{};
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_4_BIT;
        std::string opaque_depth, hdr_samples, hdr_resolve;
        std::vector<render::PassBinding> frame_bindings;
        bool wire = false;
        /// @brief 本视图使用路径积分；声明了 path_screen 的组仅生成整屏样本完成计划，不执行光栅照明写入。
        bool path_tracing = false;
        /// @brief 按累积组提供完整来源附件；私有原生标志由提供方解释，不能在此猜测。
        std::map<std::string, std::vector<AccumulationAttachment>> accumulation_attachments;
        /// @brief 来源初始化组必需的原生深度 / 模板输入；不使用预览不透明深度冒充。
        std::map<std::string, AccumulationFrameState> accumulation_states;
    };
    /**
     * @brief 一个已声明处理组的模式、资源键及可见所有者状态。
     */
    struct ProcessingGroup {
        std::string group;
        AccumulationMode mode = AccumulationMode::additive;
        std::map<std::string, std::string> resources;
        bool visible_owner = false;
    };
    /**
     * @brief 按共享 MaterialProgram 规划输入准备、不透明和累积 / resolve pass。
     * @note 拥有独立 CPU 计划，不提交队列或创建 GPU 对象；帧所有者在阶段之间追加普通场景工作。
     */
    class MaterialPassPlanner final {
    public:
        static bool open(render::PassPlan,
            ProcessingContext,
            std::vector<SceneMaterial>,
            std::unique_ptr<MaterialPassPlanner> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {});
        ~MaterialPassPlanner();
        MaterialPassPlanner(const MaterialPassPlanner &) = delete;
        bool append_inputs(diagnostics::Failure &operation_failure);
        bool append_opaque_groups(diagnostics::Failure &operation_failure);
        bool append_additive_groups(diagnostics::Failure &operation_failure);
        bool append_scene_pass(render::RenderPass, diagnostics::Failure &operation_failure);
        bool surface_bindings(std::uint64_t material,
            std::vector<render::PassBinding> &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool groups(
            const std::vector<ProcessingGroup> *&operation_output, diagnostics::Failure &operation_failure) const;
        /** @brief 准备实际相机首命中屏幕组；无启用组返回空值，未闭合合同返回失败。 */
        bool path_sample_processing(
            std::optional<render::RaySampleProcessing> &operation_output, diagnostics::Failure &operation_failure);
        bool take_plan(render::PassPlan &operation_output, diagnostics::Failure &operation_failure);

    private:
        MaterialPassPlanner();
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
} // namespace qcodex::materials

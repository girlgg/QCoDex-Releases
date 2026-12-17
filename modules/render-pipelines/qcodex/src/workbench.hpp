#pragma once
#include <qcodex/pipeline/workbench.hpp>
#include <qcodex/forward/model.hpp>
namespace qcodex::pipeline {
    /// @brief 建立独立视图历史，并登记逐帧写入、固定视锥裁剪必须保留的资源。
    std::unique_ptr<PreparedView> prepare_workbench_view(std::shared_ptr<const SceneGeometry>,
        const render::ViewConfiguration &,
        const std::string &,
        std::vector<std::string> &);
    /// @brief 工作台的材质准备、几何投影和视图规划。
    class Workbench final : public Pipeline {
    public:
        bool accepts_geometry(const asset::SourceReceipt &) const override {
            return true;
        }
        Kind kind() const override {
            return Kind::qcodex;
        }
        explicit Workbench(std::shared_ptr<const materials::Compiler> compiler) : Pipeline(std::move(compiler)) {}
        /// @brief 从原始来源准备所选用途的材质，保留原生槽与实例关系。
        bool prepare_materials(
            const SceneInput &, materials::PreparedMaterials &, diagnostics::Failure &, std::stop_token) const override;
        /// @brief 首次准备和编辑共用一次投影，输出持有延迟上传所需的来源。
        bool project(const asset::GeometryPreviewSource &,
            const materials::PreparedMaterials &,
            const render::Matrix &,
            SceneGeometry &,
            diagnostics::Failure &,
            std::stop_token) const override;
        /// @brief 核验当前实现能否在基本体上提供全部输入。
        bool supports_primitive(const materials::MaterialProgram &, diagnostics::Failure &) const override;
        /// @brief 用当前管线的基本体布局生成绘制。
        bool primitive(std::shared_ptr<const materials::Instance>,
            int,
            SceneGeometry &,
            diagnostics::Failure &,
            std::stop_token) const override;
        /// @note 共享 Model / World 的 Lit、Unlit 和 wire 配方；几何保留来源坐标与准备的显示变换。可选不可变环境输入提供 HDR 图像和 SH，缺省仍使用原有黑色 fallback。
        bool plan_scene(std::shared_ptr<const SceneGeometry>,
            const materials::PreparedImageUploads &,
            SceneView,
            std::string prefix,
            ScenePlan &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel,
            std::shared_ptr<const SceneGeometryRecipe> geometry) const override;
        /** @brief 后台场景准备；缺失入口并行编译，依赖未完成时释放当前 worker，完成后核验材质反射。 */
        jobs::Work<ScenePlan> prepare_scene_async(std::shared_ptr<const SceneGeometry>,
            std::shared_ptr<const materials::PreparedImageUploads>,
            SceneView,
            std::string prefix,
            std::stop_token cancel,
            std::shared_ptr<const SceneGeometryRecipe> geometry) const override;
    };
    /// @brief 核对程序输入是否能由内置基本体生成；缺少原生通道时返回具体原因。
    bool material_primitive_compatible(const materials::MaterialProgram &, diagnostics::Failure &);
    /** @brief 准备原有单位球 / 平面；shape 为 1 / 2，不伪造原生来源或材质附加通道。 */
    bool prepare_material_primitive(std::shared_ptr<const materials::Instance>,
        int shape,
        SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
}

namespace qcodex::render {
    /**
     * @brief 光追场景网格输入及 hit shader、绑定和实例所有权。
     * @note 材质适配只提供完整 compute 入口和实际资源；几何、加速结构寿命、采样历史及全局输出属于 Render。
     */
    struct RaySceneMesh {
        std::string id, vertices, indices, placements;
        std::uint32_t visibility_key = 0, vertex_count = 0, triangle_count = 0;
        std::shared_ptr<const InstanceSet> instances;
        PassSource hit_source;
        std::vector<PassBinding> hit_bindings;
        bool two_sided = false;
        /// @brief 顶点入口使用 Render 标准骨骼蒙皮；原生静态自有入口不受场景其他网格的姿态影响。
        bool skeletal_skinning = true;
        /// @brief 非不透明几何须通过真实材质命中覆盖求值后提交候选。
        bool cutout = false;
        /// @brief 命中仍保留表面；阴影候选使用程序提供的 RGB 透过率。
        bool transmission = false;
        VkFrontFace front = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    };
    /** @brief 路径追踪技术的资源、尺寸和场景输入计划。 */
    struct RayScenePlan {
        Technique technique = Technique::path_tracing;
        std::string prefix, frame_uniform, joints_buffer, hdr;
        VkExtent2D extent{};
        std::vector<PassBinding> frame_bindings;
        std::vector<RaySceneMesh> meshes;
        bool deform = false;
        std::uint32_t batch_samples = 4, max_depth = 8;
        std::optional<RaySampleProcessing> sample_processing;
    };
    bool append_ray_technique(PassPlan &, const RayScenePlan &, diagnostics::Failure &operation_failure);
    inline constexpr std::array<VkFormat, 5> deferred_formats{VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_FORMAT_R32G32_SFLOAT};
    std::array<std::string, 5> deferred_targets(PassPlan &, std::string_view prefix, VkExtent2D);
    /** @brief 独立累积的接收面覆盖和源底色／金属度附件。 */
    struct DeferredReceiverTargets {
        std::string normal, smoothness, base_color, metalness, source_material;
    };
    /** @brief 创建源底色和金属度附件，可供单独捕获或颜色覆层使用。 */
    std::string deferred_receiver_source(PassPlan &, std::string_view prefix, VkExtent2D);
    /** @brief 为当前实际使用的光照前覆盖分配附件。法线独立执行时将光滑度写入同一附件。 */
    DeferredReceiverTargets deferred_receiver_targets(PassPlan &, std::string_view prefix, VkExtent2D, bool has_color);
    RenderPass deferred_lighting_pass(std::string prefix,
        VkExtent2D,
        std::string hdr,
        std::vector<PassBinding> frame_bindings,
        const std::array<std::string, 5> &,
        const DeferredReceiverTargets &receiver);
    /** @brief 单视图的帧请求，绑定资源由装配者提供，返回序列不持有回调或执行器。 */
    struct ViewPassRequest {
        ViewConfiguration frame;
        std::string prefix;
        std::array<std::uint32_t, 2> sample_grid;
        bool stencil = false, opaque_snapshot = false;
        std::vector<PassBinding> frame_bindings;
        /// @brief 非空时在光照前累积本帧实际选择的接收覆层。
        DeferredReceiverTargets receiver;
    };
    /// @brief 工作台各技术的材质绘制位置。
    enum class ViewContribution {
        inputs,
        gbuffer,
        receiver_overlay,
        residual,
        opaque,
        opaque_groups,
        additive_groups,
        composite,
        transparent,
        wire
    };
    using ViewPassStep = std::variant<RenderPass, ViewContribution>;
    std::vector<ViewPassStep> view_pass_sequence(const ViewPassRequest &, const std::array<std::string, 5> &gbuffers);
}

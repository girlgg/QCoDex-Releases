#pragma once
#include <qcodex/forward/model.hpp>
#include <qcodex/forward/display_geometry.hpp>
#include <qcodex/pipeline/scene_plan.hpp>
#include <set>
namespace qcodex::pipeline {
    /// @brief 同一来源可重用的不可变绘制和实例输入。
    struct SceneGeometryRecipe {
        std::shared_ptr<const render::RenderScene> render_scene;
        std::shared_ptr<const SceneGeometry> source;
        std::string prefix;
        bool ray_geometry = false;
        bool share_static_attributes = false;
        render::PassPlan inputs;
        std::vector<materials::SceneMaterial> materials;
        std::map<const materials::Instance *, std::size_t> material_ids;
        std::map<const render::InstanceSet *, std::string> instance_buffers;
        struct Draw {
            std::size_t mesh, material, draw;
            std::optional<std::uint32_t> instance;
            std::uint32_t baked_volume;
            int phase;
            asset::Vec3 center;
            double distance;
            std::string name;
            std::size_t ordinal = 0;
        };
        std::vector<Draw> draws;
        std::vector<render::SceneDrawBinding> draw_uniforms;
        DisplayGeometry display;
    };
    /** @brief CPU 规划到编译完成边界保留的自有场景数据，不包含设备可变状态。 */
    struct SceneDraft {
        ScenePlan result;
        std::shared_ptr<const SceneGeometry> source;
        render::ViewConfiguration frame;
        /// @brief 管线确认静态顶点仅按光栅属性访问，允许合并逐位相同的输入。
        bool share_static_attributes = false;
        std::string prefix, camera_composition_prefix;
        std::shared_ptr<const SceneGeometryRecipe> recipe;
        std::vector<materials::SceneMaterial> materials;
        std::vector<SceneGeometryRecipe::Draw> draws;
        std::vector<materials::ProcessingGroup> captured_groups;
        /// @brief 按实例输入通道数区分同一程序的顶点接口。
        using SurfaceVariants = std::map<std::uint32_t, std::shared_ptr<const std::string>>;
        /// @brief 管线扩展的表面入口按原程序核验反射。键借用本草稿 materials 中的不可变程序。
        std::map<const materials::MaterialProgram *, SurfaceVariants> surface_sources;
        std::array<std::uint32_t, 2> grid{};
        bool stencil = false;
        VkFormat depth_format = VK_FORMAT_UNDEFINED;
    };
    inline constexpr int receiver_overlay_phase = 4, depth_only_phase = 5;

    void bind_lightmap_coordinates(std::vector<render::PassBinding> &, const std::string &);
    render::PassSource source(const materials::Instance &);
    int phase(const materials::Instance &);
    bool preserve_order(const materials::Instance &);
    bool camera_composition(const materials::Instance &);
    /// @brief 借用草稿，在本次编排期间向一个计划追加所选表面。规划器先于计划释放。
    struct ModelDraws {
        SceneDraft &draft;
        std::stop_token cancel;
        render::PassPlan plan;
        materials::ProcessingContext context;
        std::set<std::uint64_t> camera_materials;
        std::unique_ptr<materials::MaterialPassPlanner> planner;
        ModelDraws(SceneDraft &draft, std::stop_token cancel) : draft(draft), cancel(cancel) {}
        bool begin(const materials::PreparedImageUploads &, diagnostics::Failure &);
        using Draw = SceneGeometryRecipe::Draw;
        /// @brief 按阶段和相机距离分段排序，保留模板及特殊深度比较顺序。
        std::vector<Draw> ordered(int selected) const;
        /// @brief 生成基础 HDR 和可见性绘制，允许调用方在追加前设置专属目标。
        bool graphics(const Draw &, render::PassGraphics &, diagnostics::Failure &);
        /// @brief 在最终目标上执行深度掩码，登记排序位置，写入唯一计划。
        bool publish(int selected, const Draw &, render::PassGraphics, std::string name, diagnostics::Failure &);
        /// @brief 追加普通前向模型表面。
        bool append(int selected, diagnostics::Failure &);
        bool complete(diagnostics::Failure &);
    };
    /// @brief 管线只决定本帧的绘制与输出，编译和反射检查走相同路径。
    using BuildDraft = bool (*)(std::shared_ptr<const SceneGeometry> source_geometry,
        const materials::PreparedImageUploads &uploads,
        SceneView request,
        std::string prefix,
        SceneDraft &draft,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::shared_ptr<const SceneGeometryRecipe> recipe);
    bool plan_model(BuildDraft build_scene_draft,
        std::shared_ptr<const SceneGeometry> geometry,
        const materials::PreparedImageUploads &uploads,
        SceneView frame,
        std::string prefix,
        ScenePlan &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::shared_ptr<const SceneGeometryRecipe> recipe);
    jobs::Work<ScenePlan> prepare_model_async(BuildDraft build_scene_draft,
        std::shared_ptr<const SceneGeometry> geometry,
        std::shared_ptr<const materials::PreparedImageUploads> uploads,
        SceneView frame,
        std::string prefix,
        std::stop_token cancel,
        std::shared_ptr<const SceneGeometryRecipe> recipe);
}

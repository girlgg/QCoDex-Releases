#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/preview/scene_geometry.hpp>
#include <qcodex/materials/image_uploads.hpp>
#include <qcodex/render/environment.hpp>
#include <qcodex/render/output_capture.hpp>
#include <qcodex/render/scene_techniques.hpp>

namespace qcodex::preview {
    /**
     * @brief 核验可追踪几何及诊断材质合同，原生材质缺项留给逐槽执行选择。
     * @param[out] failure 仅返回 false 时有效；不读取纹理、编译 shader 或访问 GPU。
     * @return 是否可准备射线计划；不表示 shader 编译、上传或 GPU 执行已成功。
     */
    bool ray_technique_supported(const SceneGeometry &, render::Technique, diagnostics::Failure &);
    /**
     * @brief 显式输出捕获选择，保留实例所有权，max_bytes 为字节预算。
     */
    struct SceneOutputSelection {
        std::vector<std::shared_ptr<const materials::Instance>> owners;
        std::vector<std::string> resources;
        bool scene_sample_depth = false;
        std::uint64_t max_bytes = 0;
    };
    /**
     * @brief 捕获输出资源与其材质 / 网格位置映射。
     */
    struct SceneOutputPlan {
        struct Material {
            std::uint64_t id = 0;
            std::shared_ptr<const materials::Instance> instance;
            materials::BoundMaterial bound;
        };
        struct Mesh {
            std::uint32_t geometry_index = 0, mesh = 0;
            std::uint64_t material = 0, vertices = 0, indices = 0;
            std::vector<render::InstanceRange> instances;
        };
        std::vector<render::OutputResource> resources;
        std::vector<std::uint32_t> owner_meshes;
        std::vector<std::uint64_t> owner_materials;
        std::vector<std::shared_ptr<const materials::Instance>> owners;
        std::vector<Material> scene_materials;
        std::map<std::pair<std::uint32_t, material::TextureView>, materials::ImageUploadSource> image_sources;
        std::vector<render::PassResource> input_resources;
        std::vector<std::optional<std::uint64_t>> mesh_materials;
        /// @note 只在实际帧录制成功后填写；仅有资源计划不证明可见性或本帧原始输出发布输入。
        std::vector<Mesh> visible_meshes;
        std::optional<std::uint32_t> recorded_slot;
        std::optional<render::SceneFrame> recorded_frame;
        /// @brief 独立相机合成 UBO 的最近实际主机写入及资源键，与原单采样路径帧分别记录。
        std::optional<render::SceneFrame> recorded_camera_composition_frame;
        std::string camera_composition_frame_resource;
        std::array<render::SceneLight, render::max_scene_lights> recorded_lights{};
        std::string group;
        std::uint64_t max_bytes = 0, peak_bytes = 0;
    };
    /**
     * @brief 本次独立视图的技术、帧参数及实际缓存依赖。
     */
    struct SceneView : render::ViewConfiguration {
        /// @brief 显式选择几何检查材质，独立于前向、延迟或路径追踪技术。
        MaterialDisplay material_display = MaterialDisplay::native;
        /// @brief 合成当前地图准备好的原始天空背景。
        bool map_sky = true;
        /// @brief 当前显式重放的原环境状态及其天空。
        std::optional<SceneEnvironmentReplay> map_environment_replay;
        /// @brief 本视图重放已核验的 World 高处球谐插值时，带有插值系数的 A 状态资源。
        std::shared_ptr<const render::MapSkyIrradiance> map_sky_irradiance_fallback_override;
        /// @brief 选择真实地图调色输入供本次前向合成使用。
        bool map_color_grade = true;
        /// @brief 应用已准备的地图原 Veil 权重。
        bool map_veil = true;
        /// @brief 在前向原生 Lit 显示中使用已准备的地图局部曝光参数。
        bool map_local_exposure = true;
        bool map_atmospheric_fog = true;
        /// @brief 当前显式原静态雾状态，0 使用地图默认设置。
        std::uint32_t map_atmospheric_fog_state = 0;
        bool map_water_coverage = true;
        bool map_cloud_shape = true;
        bool map_static_decals = true;
        bool map_surface_weather = true;
        /// @brief 在原表面天气开启时应用已准备的区域积水。
        bool map_surface_puddles = true;
        /// @brief 启用原表面天气时，是否将分类表面层绑定到前向材质。
        bool apply_map_classified_weather = true;
        /// @brief 对已准备的原风输入启用风页及材质风纹。
        bool map_global_wind = true;
        /// @brief 可显式选用的原始 World 天气行。缺省时只使用各行共同的静态基底。
        std::optional<std::uint32_t> map_weather_row;
        /// @brief 选中天气行的原降雨曲线相位。
        float map_weather_phase = 0.f;
        bool ray_capable = false, share_scene_resources_only = false;
        /// @brief 缺失 shader 的 CPU 排队优先级，不用于抢占已提交 GPU 工作。
        jobs::Priority preparation_priority = jobs::Priority::foreground;
        std::optional<SceneOutputSelection> raw_outputs;
        /// @brief 单帧普通地图捕获在建立 GPU 资源前提供的冻结视锥。
        std::optional<render::VisibilityView> fixed_visibility;
    };
    struct SceneGeometryRecipe;
    /** @brief 本视图需要诊断材质的槽；原生准备与支持状态仍由来源报告拥有。 */
    struct MaterialExecutionIssue {
        std::uint32_t mesh = 0, slot = 0;
        std::optional<asset::AssetRef> source;
        std::string material_key, algorithm, program, variant;
        std::string execution_algorithm, code, message;
        std::string native_support;
        /// @brief 原生混合技术只读深度，本次前向地图帧省略该槽的诊断绘制。
        bool diagnostic_draw_omitted = false;
    };
    /** @brief 准备图中本 mesh 源 buffer 的实际初始字节和 descriptor 边；执行与可见性另行报告。 */
    struct MeshSourceBufferObservation {
        struct Binding {
            std::string pass;
            std::uint32_t group = 0, binding = 0;
        };
        std::uint32_t mesh = 0;
        std::string resource, initial_sha256, initial_hex;
        /// @brief 实际顶点上传缓冲中的 position-f32x3 摘要，供同一 source buffer / BLAS 位置核验。
        std::string vertex_resource, positions_sha256;
        struct Draw {
            std::string pass;
            std::uint32_t first_vertex = 0, first_index = 0, count = 0;
            std::int32_t vertex_offset = 0;
        };
        std::vector<Draw> draws;
        std::uint64_t bytes = 0;
        std::uint32_t usage = 0;
        bool immutable = false, host_visible = false;
        std::vector<Binding> bindings;
        std::string scope =
            "actual immutable host upload bytes and prepared descriptor graph edges; GPU completion and visible execution are reported separately";
    };
    /** @brief 共享几何与独立视图 pass 计划的准备结果。 */
    struct ScenePlan : render::RenderViewPlan {
        /// @brief 记录诊断占位的执行状态，含因原生深度合同省略的绘制。
        std::vector<MaterialExecutionIssue> material_issues;
        std::shared_ptr<const SceneGeometryRecipe> geometry;
        using SortEntry = render::ViewSortEntry;
        std::shared_ptr<const render::RenderScene> render_scene;
        /// @brief 两段 CPU 规划墙钟之和，不含共享编译等待；不是并发 CPU 累计时间。
        double cpu_plan_ms = 0;
        /// @brief 共享编译依赖结清的墙钟，含缓存查询、调度和执行等待，不冒充编译器 CPU 时间。
        double shader_wait_ms = 0;
        std::optional<SceneOutputPlan> raw_outputs;
        /// @brief 本帧实际生成的地图天气深度图像数组，空键表示该视图没有此输入。
        std::string map_weather_depth_resource;
        /// @brief 已生成的原水面矩纹理资源键，供场景 raw output 读取。
        std::string map_water_sun_moments_resource;
        std::vector<MeshSourceBufferObservation> source_buffers;
    };
    /// @note 共享 Model / World 的 Lit、Unlit 和 wire 配方；几何保留来源坐标与准备的显示变换。可选不可变环境输入提供 HDR 图像和 SH，缺省仍使用原有黑色 fallback。
    bool plan_scene(std::shared_ptr<const SceneGeometry>,
        const materials::PreparedImageUploads &,
        SceneView,
        std::string prefix,
        ScenePlan &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {},
        std::shared_ptr<const SceneGeometryRecipe> geometry = {});
    /** @brief 后台场景准备；缺失入口并行编译，依赖未完成时释放当前 worker，完成后核验材质反射。 */
    jobs::Work<ScenePlan> prepare_scene_async(std::shared_ptr<const SceneGeometry>,
        std::shared_ptr<const materials::PreparedImageUploads>,
        SceneView,
        std::string prefix,
        std::stop_token cancel,
        std::shared_ptr<const SceneGeometryRecipe> geometry = {});
} // namespace qcodex::preview

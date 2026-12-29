#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/pipeline/scene_geometry.hpp>
#include <qcodex/materials/image_uploads.hpp>
#include <qcodex/render/environment.hpp>
#include <qcodex/render/output_capture.hpp>
#include <qcodex/pipeline/scene_resources.hpp>

namespace qcodex::pipeline {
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
    struct ViewRequest {
        std::uint32_t path_batch_samples = 1, path_max_depth = 8;
        render::Technique technique = render::Technique::forward;
        render::DenoiseOptions denoise;
        render::SceneFrame values;
        std::shared_ptr<shader::CompilerCache> compilation;
        std::shared_ptr<render::DeviceCache> device_programs;
        std::shared_ptr<const render::Environment> environment;
        std::vector<render::SceneLight> lights;
        VkExtent2D extent{};
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_4_BIT;
        bool capture_output = false;
    };
    /// @brief 文档的检查与地图显示选项，不含工作台选择后的设备资源。
    struct SceneView : ViewRequest {
        /// @brief 由管线按来源解析的渲染器标识，不用于解释原始数据。
        std::string renderer;
        /// @brief 在同一视图按顺序提交多帧。单帧捕获不分配时域资源。
        bool continuous_frames = false;
        /// @brief 显式 BF 时域运动除数，零关闭。正值来自视图参数，不能由帧号推断。
        float bf_temporal_motion_divisor = 0;
        /// @brief BF 运动模糊快门倍率，零关闭。
        float bf_motion_shutter = 0;
        /// @brief BF 原生空间近景起止、远景起止距离和全分辨率弥散圈尺度（像素）。
        std::optional<std::array<float, 5>> bf_circular_dof;
        bool map_water_transmission = false;
        bool map_water_reflection = true;
        /// @brief 允许粒子先累加屏幕偏移。关闭时由各批直接取样冻结的场景颜色。
        bool effect_distortion_vectors = true;
        /// @brief 有原表时使用原方向光相函数，供固定环境的离屏对照停用。
        bool map_water_hg_phase = true;
        bool map_water_waves = true;
        bool map_water_height_normals = true;
        bool map_water_moving_normals = true;
        /// @brief 单独核验近网格顶点泡沫对反射的影响，完整原片段泡沫路径接入前默认关闭。
        bool map_water_vertex_foam = false;
        /// @brief 已准备的局部动画泡沫片段支路，可独立于波峰参考进行前向对照。
        bool map_water_local_foam = true;
        /// @brief 只停用已核验的 FF25 细节图响应，保留主泡沫遮罩。
        bool map_water_local_foam_detail = true;
        /// @brief 独立控制已绑定的原薄膜视角响应，正常视口使用原场景配置。
        bool map_water_thin_film = true;
        /// @brief 独立控制原水面的太阳直射，保留其他地图灯光。
        bool map_water_direct_lighting = true;
        bool map_water_static_sun_shadow = true;
        /// @brief FF25 投影遮罩两轴各两位的采样位置，5 表示零偏移。
        std::uint32_t shadow_sample_phase = 5;
        /// @brief 对支持解析噪声的投影遮罩按灯空间位置抖动阈值。
        bool shadow_dither = false;
        /// @brief FF 视图内主动请求投影的原生锥灯序号，从零开始。
        std::vector<std::uint32_t> spot_shadow_lights;
        /// @brief FF 相机预通道的屏幕空间间接光遮蔽。
        bool screen_occlusion = false;
        /// @brief 太阳投影级数，1 至 3 级。
        std::uint32_t sun_cascades = 1;
        /// @brief 在支持的管线中从相机深度补充太阳接触阴影。
        bool sun_contact_shadows = false;
        /// @brief 对具备原压缩树的水面重放稳定矩阴影，缺省继续使用已验收的点深度路径。
        bool map_water_moment_sun_shadow = false;
        /// @brief 四层矩阴影的原生边长档位，以纹素表示。
        std::uint32_t map_water_moment_sun_edge = 512;
        /// @brief 在原过渡区间内插值两层编码矩。
        bool map_water_moment_sun_blend = true;
        /// @brief 源压缩瓦片近边界使用原抖动位置、最近矩读取和对应深度区间。
        bool map_water_moment_sun_tile_filter = true;
        /// @brief 启用该视图的原矩纹理时域累积和按组保留。
        bool map_water_moment_sun_history = false;
        /// @brief 原水波相位所用的时间，以秒表示。
        float map_water_wave_time = 0;
        /// @brief 使用二维积水页的原首组投影扣减。
        bool map_nearest_puddle_projection = true;
        bool map_nearest_wetness_projection = true;
        bool map_nearest_rain_projection = true;
        /// @brief 使用第二组投影对槽 25 的贡献，区域覆盖和深度继续按原区域体计算。
        bool map_classified_weather_secondary_projection = true;
        /// @brief 允许本帧对原分类层应用三维瓦片查表。
        bool map_classified_weather_sparse = true;
        /// @brief 使用槽 25 的逐像素遮挡滤波，区域格顶遮挡独立计算。
        bool map_classified_weather_pixel_occlusion = true;
        /// @brief 已选择前向云密度分支，且 cloud_shape 具有完整光学输入。
        bool map_cloud_density = false;
        /// @brief 启用云内方向散射。场景表面光照继续使用当前灯组。
        bool map_cloud_directional_scattering = true;
        std::optional<float> map_sky_sample;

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
        /// @brief FF 普通受光视图按线性场景亮度测光，曝光值用作 EV 补偿。
        bool auto_exposure = true;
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
        /// @brief 单帧冻结灯表已确认没有太阳。可变视口必须保留屏外投影体。
        bool fixed_without_sun = false;
    };
    struct SceneGeometryRecipe;
    /** @brief 本视图需要诊断材质的槽；原生准备与支持状态仍由来源报告拥有。 */
    struct MaterialExecutionIssue {
        std::uint32_t mesh = 0, slot = 0;
        std::optional<asset::AssetRef> source;
        std::string material_key, algorithm, program, variant;
        std::string execution_algorithm, code, message;
        std::string native_support;
        /// @brief 本次计划未绘制该槽的诊断替代物。可见性受限的原生缺项仍可阻止帧发布。
        bool diagnostic_draw_omitted = false;
    };
    /** @brief 准备图中本 mesh 源 buffer 的实际初始字节和 descriptor 边；执行与可见性另行报告。 */
    struct MeshSourceBufferObservation {
        struct Binding {
            std::string pass;
            std::uint32_t group = 0, binding = 0;
        };
        std::uint32_t mesh = 0;
        /// @brief 来源几何的局部表面序号，多个模型合入同一视图时可重复。
        std::uint32_t surface_index = 0;
        std::string resource, initial_sha256, initial_hex;
        /// @brief 视图来源资产、准备后的材质键与算法，独立于各通道实际的着色入口。
        std::string source_asset, material_key, native_algorithm;
        std::uint32_t material_slot = 0;
        /// @brief 实际顶点上传缓冲中的 position-f32x3 摘要，供同一 source buffer / BLAS 位置核验。
        std::string vertex_resource, positions_sha256;
        struct Draw {
            std::string pass;
            std::uint32_t first_vertex = 0, first_index = 0, count = 0;
            std::int32_t vertex_offset = 0;
            /// @brief 对应录制统计中的编号，同一次绘制引用多个源缓冲时共用编号。
            std::uint64_t observation_id = 0;
            std::string vertex_entry, fragment_entry;
        };
        std::vector<Draw> draws;
        std::uint64_t bytes = 0;
        std::uint32_t usage = 0;
        bool immutable = false, host_visible = false;
        std::vector<Binding> bindings;
        std::string scope =
            "actual immutable host upload bytes and prepared descriptor graph edges; GPU completion and visible execution are reported separately";
    };
    /// @brief 实际打包的一个粒子的来源空间包围球，供独立视口冻结并定位。
    struct ParticleFocus {
        render::Point3 center{};
        float radius = 0;
    };
    /** @brief 与当前录制匹配的视图诊断，仅供显式捕获读取。 */
    struct ViewObservations {
        /// @brief 已分配视图主深度附件的采样数，未建立光栅附件时缺省。
        std::optional<std::uint32_t> raster_samples;
        /// @brief 当前帧计划是否绑定地图天空资源，区域选择仍由视图决定。
        bool map_sky_bound = false;
        /// @brief 当前视图的粒子准入、模拟与提交计数。
        std::map<std::string, std::uint32_t> particles;
        std::optional<ParticleFocus> particle_focus;
        /// @brief 连续提交中变换或姿态是否变化。没有有效的上一帧时缺省。
        std::optional<bool> transforms_changed;
        /// @brief 本视图已规划的相机深度绘制数及分量合成状态。未使用独立表面计划时缺省。
        std::optional<std::uint32_t> camera_prepass_draws;
        /// @brief 当前帧所有灯空间投影实际录入的透射绘制数。
        std::optional<std::uint32_t> transmission_draws;
        std::optional<bool> surface_components;
        /// @brief 当前相机及各投影提交的地形块数。没有地形来源时缺省。
        std::optional<std::uint32_t> terrain_patches;
        std::vector<std::uint32_t> terrain_shadow_patches;
        /// @brief 有效高度页表单边格数和去重后的物理层数。
        std::optional<std::uint32_t> terrain_page_side, terrain_page_layers;
        /// @brief 实际为放置对象编排的照明区域、采样点及两种接口的绘制数。
        /// @brief 视图影响盒通过数及按距离紧凑排列的来源局部号，和投影资源编号分离。
        std::uint32_t local_light_boxes = 0;
        std::vector<std::uint32_t> local_light_ids;
        /// @brief 本帧分配的局部投影按物理页记录来源号。零表示空页。
        std::vector<std::uint32_t> local_shadow_ids;
        std::uint32_t local_shadow_instances = 0;
        std::uint32_t probe_regions = 0, probe_queries = 0, probe_irradiance_draws = 0, probe_sh_draws = 0;
        /// @brief 分块光照实际接入的密集探针和网格切片，活动序号从零起，空值表示未选用网格。
        bool dense_volume = false;
        std::uint32_t grid_slices = 0;
        std::optional<std::uint32_t> active_grid_slice;
        /// @brief 当前帧参与选槽的反射盒数量、驻留槽数和本帧新填入的场景盒编号（从一起）。
        std::uint32_t reflection_candidates = 0, resident_reflections = 0;
        std::optional<std::uint32_t> updated_reflection;
        std::uint32_t map_reflection_selected = 0, map_reflection_irradiance_limited_selected = 0;
        std::optional<std::uint32_t> map_sky_fallback_region;
        std::optional<std::array<std::array<float, 4>, 2>> map_sky_projected_boundary;
    };

    /** @brief 每次视图准备独占的算法状态，不与场景资源一起复用。 */
    class PreparedView : public render::FrameUpdate {
    public:
        /// @brief 将交互或捕获请求转换为本管线的显示选择。
        virtual render::FrameSnapshot select(const render::FrameSnapshot &) = 0;
        /// @brief 仅在队列提交成功后推进历史。
        virtual void submitted() = 0;
        /// @brief 离线序列开始新帧，使用该帧的采样种子。
        virtual void reset_history(std::uint32_t seed) = 0;
        /// @brief 最近一次录制的诊断及预计还需要刷新的次数。
        ViewObservations observations;
        std::uint32_t water_updates_remaining = 0;
    };
    /** @brief 共享几何与独立视图 pass 计划的准备结果。 */
    struct ScenePlan {
        render::RenderViewPlan execution;
        std::unique_ptr<PreparedView> updates;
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
} // namespace qcodex::pipeline

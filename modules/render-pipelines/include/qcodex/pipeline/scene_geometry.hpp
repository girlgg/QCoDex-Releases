#pragma once
#include <qcodex/asset/physics.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/materials/source_materials.hpp>
#include <qcodex/render/spatial.hpp>
#include <qcodex/render/renderer.hpp>
#include <qcodex/render/geometry.hpp>
#include <qcodex/pipeline/scene_resources.hpp>
#include <string_view>

namespace qcodex::asset {
    struct SceneTerrainTextureBindings;
    struct SceneVirtualTextureSource;
}
namespace qcodex::render {
    struct AtmosphericFog;
    struct CloudShape;
    struct GlobalWindResources;
    struct ProjectedWeather;
    struct MapClassifiedWeather;
    struct MapClassifiedWeatherRegions;
    struct BakedVolumeLighting;
    struct StaticDecalInputs;
    struct SkyAtlas;
    struct WaterCoverage;
}
namespace qcodex::pipeline {
    /** @brief 本次视图的原生材质或明确检查方式，与渲染技术独立。 */
    enum class MaterialDisplay {
        native,
        geometry,
        wire,
        face_orientation
    };
    /** @brief 显示方式的稳定报告标识，不表示原生支持程度。 */
    constexpr std::string_view material_display_name(MaterialDisplay display) {
        switch (display) {
        case MaterialDisplay::native:
            return "native";
        case MaterialDisplay::geometry:
            return "geometry";
        case MaterialDisplay::wire:
            return "wire";
        case MaterialDisplay::face_orientation:
            return "face_orientation";
        }
        return "native";
    }
    using SkeletonDisplay = render::SkeletonDisplay;
    using GeometryPose = render::ScenePose;

    /** @brief 同一选择项的连续叠加顶点。前段为三角形，后段为线段。 */
    struct CollisionDraw {
        std::uint32_t first = 0, triangles = 0, lines = 0;
    };
    /** @brief 只读碰撞图层，顶点已置于现有视口显示矩阵的输入坐标。 */
    struct CollisionDisplay {
        std::shared_ptr<const asset::ModelPhysics> source;
        std::vector<asset::Vec3> vertices;
        std::vector<CollisionDraw> draws;
    };
    /** @brief 以来源模型空间冻结的骨组输入；绘制时用当前关节调色板求两种原点。 */
    struct PreparedDismemberment {
        struct Point {
            std::uint32_t compensation_bone, point_bone;
            asset::Vec3 bind_position;
        };
        bool detached = false;
        bool weight_blend = true;
        /// @brief 按原骨骼索引保存组号；255 表示未分组。
        std::vector<std::uint32_t> bone_groups;
        std::vector<Point> points;
    };

    /** @brief 将已核验骨架世界姿态转换为辅助显示；调用期间借用输入，成功后输出独立有效。 */
    bool prepare_pose_skeleton(const asset::SkeletonData &,
        std::span<const asset::BoneTransform>,
        SkeletonDisplay &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
    /**
     * @brief 已准备网格及其共享不可变材质实例。
     */
    struct PreparedMeshGeometry : render::MeshGeometry {
        /// @brief 请求内稳定的场景实例身份，0 表示未显式装配。
        std::uint64_t object_id = 0;
        bool object_highlighted = false;
        /// @brief 由放置对象指定的主视图前景身份，不能根据材质或与相机的距离推断。
        bool object_foreground = false;
        /// @brief 本次放置的时域分类，不能随共享材质在实例之间复用。
        std::uint32_t object_temporal_class = 0;
        bool placed_model = false;
        /// @brief 非零时复用模型顶点和子面材质，由管线写入本帧有效实例前缀。
        std::uint32_t dynamic_capacity = 0;
        std::shared_ptr<const materials::Instance> material;
        /// @brief 借用已验证的曲面帧输入及其来源所有者，空值沿用逐顶点蒙皮。
        std::shared_ptr<const asset::SkinWeights> frame_deformation;
        /// @brief 使用作者子级索引绘制，位置和帧取自本视图的蒙皮后细分。
        std::shared_ptr<const asset::SurfaceSubdivision> subdivision;
        /// @brief 此绘制分区内所有三角形共同归属的可切换骨骼。
        std::optional<std::uint32_t> visibility_bone;
        /// @brief 真实来源与原始材质槽，仅用于定位；组装重编号保留该来源。
        std::optional<asset::AssetRef> source;
        /// @brief 来自 MeshData 的来源表面序号，保留场景合并前的局部编号。
        std::uint32_t surface_index = 0;
        std::uint32_t material_slot = 0;
        std::string material_key;
        /// @brief 保留原生准备诊断及算法支持；执行占位不得提升这些结论。
        std::optional<asset::DataDiagnostic> material_diagnostic;
        material::SupportAssessment material_support;
        /// @brief 提供方原始选定程序身份；即使实例准备失败也保留已知字段。
        materials::ProgramKey native_program;
        /// @brief 原生几何 / 实例输入已闭合；不由执行占位成功反推。
        bool material_inputs_prepared = false;
        /// @brief 同一上传网格的原生相机深度预绘制。
        std::optional<asset::CameraDepthPrepass> camera_depth_prepass;
        /// @brief 方向光深度的已核验输入。空值表示不参与该投影。
        std::optional<asset::SunDepth> sun_depth;
        /// @brief 原材质技术均混合颜色且只读深度，用于阻止诊断面写入地图深度。
        bool native_read_only_blend = false;
        /// @brief 原始材质声明并消费该地图的投影天气路径。
        bool projected_weather_receiver = false;
        /// @brief 受体使用的已准备分区图集，缺省表示没有表面光照图输入。
        std::optional<std::uint32_t> surface_lightmap;
        /// @brief 单独保存原始光照图 UV；材质自己的 UV 通道保持原值。
        std::vector<asset::Vec2> lightmap_coordinates;
        /// @brief 已准备的本 mesh 不可变原始 shader 源字节；实际 pass 单独绑定，不跨文档共享可变状态。
        std::vector<std::uint8_t> source_buffer;
        /// @brief 原始软件顶点流到组合参考空间的变换。通用顶点已在组合时应用，独立读取原始流的管线在放置前应用。
        render::Matrix source_to_reference = render::identity_matrix;
        /// @brief 刚性组件的控制根，索引当前帧关节矩阵。没有根时仅应用参考变换。
        std::optional<std::uint32_t> source_control_root;
    };
    /** @brief 当前活动天气行的区域原始帧输入，尚未乘表面的空间权重。 */
    struct SceneRegionalRainSample {
        std::uint16_t volume, cache_index, accumulation_index;
        float rain_strength, accumulation;
    };
    /** @brief 指定地图天气行在预览中可用的表面参数。 */
    struct SceneSurfaceWeather {
        float base_wetness = 0;
        std::optional<float> rain_strength;
        /// @brief 当前已核验的基底积水，缺席时没有可发布的全局值。
        std::optional<float> base_puddles;
    };
    /** @brief 单个原相机区及其可供前向帧绑定的冻结投影。 */
    struct PreparedProjectedWeatherRegion {
        std::uint32_t source_row = 0;
        std::optional<asset::SceneEnvironmentCellBounds> bounds;
        bool has_geometry = false;
        std::shared_ptr<const render::ProjectedWeather> projection;
    };
    /** @brief 保留普通环境行的原选择器与已冻结光源。 */
    struct PreparedDirectionalLightSelection {
        std::uint16_t selector = 0;
        std::optional<render::SceneLight> light;
        std::optional<render::WaterSunlight> water_sunlight;
    };
    /** @brief 原天空间接光的显式 B 状态编号及权重，状态 0 为原默认状态。 */
    struct SkyIrradianceFallbackTransition {
        std::uint32_t state = 0;
        float weight = 0;
    };
    /** @brief 按原状态过渡准备的帧资源及实际插值路径。 */
    struct SkyIrradianceTransitionReplay {
        std::shared_ptr<const render::MapSkyIrradiance> resources;
        bool svd_constants_blended = false;
        bool fallback_blended = false;
    };
    /** @brief 一次显式原环境状态重放的行和天空输入。 */
    struct SceneEnvironmentReplay {
        std::uint32_t row = 0;
        std::optional<std::uint32_t> sky_atlas;
        std::uint32_t light_state = 0;
        /// @brief 提供前向天空资源选择，包括已选状态无可用图集的值。
        [[nodiscard]] std::uint32_t shader_atlas() const {
            return sky_atlas.value_or(UINT32_MAX);
        }
    };
    /** @brief 一个原光照掩码及按原行准备的不可变天空间接光资源。 */
    struct PreparedMapSkyIrradiance {
        std::uint64_t mask;
        std::shared_ptr<const render::MapSkyIrradiance> resources;
    };
    /// @brief 管线私有的场景播放数据。仅在同一来源换档、发布新场景前接续时间线。
    struct SceneEffects {
        /// @brief 独立特效在来源空间的固定估算取景范围。地图放置不覆盖场景取景。
        std::optional<std::array<render::Point3, 2>> preview_bounds;
        /// @brief 根组件的原始序号，供视图隔离显示。
        std::vector<std::uint32_t> preview_components;
        virtual ~SceneEffects() = default;
        virtual void inherit_playback(const SceneEffects &previous) = 0;
    };

    /**
     * @brief 场景几何、骨架显示与参考关节的共享准备结果。
     */
    struct SceneGeometry {
        /// @brief 初次准备前选定，编辑和视图重建沿用同一实现。
        std::shared_ptr<const class Pipeline> pipeline;
        /// @brief 由材质预览构造的基本体，没有资产网格的独立区段。
        bool material_primitive = false;
        /// @brief 仅保留所选材质的绘制时，排除独立场景效果对最终视图的写入。
        bool material_isolated = false;
        /// @brief 场景级着色输入，与原始外观共享所有权。组合视图使用主场景的环境。
        std::shared_ptr<const asset::ProviderPayload> shading_environment;
        /// @brief 独立模型绑定的效果参数，按来源借用，时钟和粒子状态由所属管线的视图维护。
        std::shared_ptr<const asset::ProviderPayload> model_effect;
        /// @brief 地图默认启动的效果实例，由所属管线解释各自的变换、参数和时钟。
        std::shared_ptr<const asset::ProviderPayload> world_effect;
        /// @brief 地图效果引用的体积贴花几何、材质和时钟关联，布局由提供方解释。
        std::shared_ptr<const asset::ProviderPayload> world_volumes;
        /// @brief 提供方计算的来源空间初始效果范围，用于默认取景与阴影视图，不改变网格或导出。
        std::optional<render::SpatialBounds> effect_bounds;
        /// @brief 主场景冻结的调色数据，由所属管线核对格式并生成显示查找表。
        std::shared_ptr<const asset::ProviderPayload> color_correction;
        /// @brief 主场景冻结的辉光参数，具体采样曲线由所属管线解释。
        std::shared_ptr<const asset::ProviderPayload> bloom;
        /// @brief 水面共用的静态顶点与拼接索引，借用原场景文档。
        std::shared_ptr<const asset::ProviderPayload> ocean_patch;
        /// @brief 各水体的分块参数与初始谱，槽位与频域布局由提供方解析。
        std::vector<std::shared_ptr<const asset::ProviderPayload>> ocean_sources;
        /// @brief 只在视图计划中选择的内置材质，不替换 meshes 的原生准备。
        std::shared_ptr<const materials::Instance> diagnostic_material, inspection_material;
        std::shared_ptr<const materials::Instance> wire_material, facing_material;
        std::vector<PreparedMeshGeometry> meshes;
        std::optional<PreparedDismemberment> dismemberment;
        std::shared_ptr<const render::SkyAtlas> sky_atlas;
        std::vector<std::shared_ptr<const render::SkyAtlas>> sky_alternatives;
        std::vector<render::SkyRegion> sky_regions;
        std::optional<asset::SceneEnvironmentOverrides> environment_overrides;
        /// @brief 按原正编号选择状态；编号当前地图不可用时返回空。
        [[nodiscard]] std::optional<SceneEnvironmentReplay> environment_replay(std::uint32_t state) const;
        /// @brief 按实际图集索引借用天空资源。
        [[nodiscard]] const render::SkyAtlas *sky_for_atlas(std::optional<std::uint32_t> atlas) const;
        /** @brief 借用原天空区的图集。空区使用默认图集，区内未绑定时返回空。 */
        [[nodiscard]] const render::SkyAtlas *sky_for_region(const render::SkyRegion *region) const;
        std::shared_ptr<const render::WaterCoverage> water_coverage;
        /// @brief 已准备的地图静态主光，只有确认来源时才存在。
        std::optional<render::SceneLight> map_directional_light;
        std::vector<PreparedDirectionalLightSelection> map_directional_light_rows;
        /// @brief 选择相机所在的普通环境行，0 为默认行。
        [[nodiscard]] std::uint32_t map_environment_row(const std::array<float, 3> &display_eye) const;
        /// @brief 按场景所有权选择照明。EV 补偿独立于预览灯组，空区域表示关闭地图方向光。
        [[nodiscard]] render::SceneLighting view_lighting(
            std::optional<std::uint32_t> row, const render::SceneLighting &preview, float compensation) const;
        /// @brief 使用当前区域的原方向光及水面太阳参数，无绑定时返回 false。
        bool apply_map_directional_light(std::uint32_t row, render::SceneLighting &) const;
        std::vector<render::MapSpotLight> map_spot_lights;
        /** @brief 与地图灯一一对应的显示空间影响盒。未提供影响盒的来源保留空表。 */
        struct LightRegion {
            std::array<float, 3> center{}, half_extent{};
            std::uint32_t record_id = 0;
            bool enabled = false;
            /// @brief 显示空间局部投影轴与近距，零近距不请求投影。
            std::array<float, 3> shadow_up{};
            float shadow_near = 0, shadow_filter = 0, shadow_bias = 0;
            bool wide_filter = false;
            /// @brief 来源允许此灯向参与介质注入散射，独立于表面受光和投影请求。
            bool volume_scattering = false;
        };
        std::vector<LightRegion> light_regions;
        std::shared_ptr<const render::PassResource> map_light_profiles;
        std::shared_ptr<const render::MapAreaLighting> map_area_lighting;
        std::shared_ptr<const render::MapReflectionLighting> map_reflection_lighting;
        std::shared_ptr<const render::MapSkyIrradiance> map_sky_irradiance;
        std::vector<PreparedMapSkyIrradiance> map_sky_irradiance_variants;
        /// @brief 普通视图选用状态 0，显式重放按原顺序匹配掩码。
        [[nodiscard]] std::shared_ptr<const render::MapSkyIrradiance> sky_irradiance_for_state(
            std::uint32_t state) const;
        /**
         * @brief 为前向视图准备原 A/B 基底偏置、直接边界系数及高处球谐常量，纹理继续沿用 A。
         * @param[out] output 成功时返回本次视图绑定，零权重或无原行变化时无需覆盖。
         * @param[out] failure 仅返回 false 时有效。
         */
        bool replay_sky_irradiance_transition(std::uint32_t state_a,
            const SkyIrradianceFallbackTransition &transition,
            SkyIrradianceTransitionReplay &output,
            diagnostics::Failure &failure) const;
        std::shared_ptr<const render::PassResource> color_grade;
        std::optional<render::VeilConfiguration> veil;
        std::optional<render::LocalExposureConfiguration> local_exposure;
        std::shared_ptr<const render::AtmosphericFog> atmospheric_fog;
        /// @brief 已准备的原 Vision 雾状态，编号从 1 开始。
        std::vector<std::shared_ptr<const render::AtmosphericFog>> atmospheric_fog_states;
        /** @brief 取得指定原雾状态，编号为 0 时返回默认雾的资源。 */
        std::shared_ptr<const render::AtmosphericFog> fog_for_state(std::uint32_t index) const;
        std::shared_ptr<const render::CloudShape> cloud_shape;
        /// @brief 在同一场景各视图之间保留的普通云散射空间参数。
        std::optional<asset::SceneCloudGainField> cloud_gain_field;
        /** @brief 以当前显示相机计算来源空间的云直射倍率。空值沿用固定来源参数。 */
        [[nodiscard]] std::optional<float> cloud_directional_gain(
            const asset::Vec3 &display_eye, const render::Matrix &inverse_view_projection) const;
        /// @brief 原始天气行的静态云体。多个行可以共用同一份上传输入。
        std::vector<std::shared_ptr<const render::CloudShape>> weather_cloud_shapes;
        /// @brief 选用指定原行或各行共有的云体，或返回独立静态来源。
        [[nodiscard]] std::shared_ptr<const render::CloudShape> cloud_shape_for_weather(
            std::optional<std::uint32_t> row) const;
        std::shared_ptr<const render::GlobalWindResources> global_wind;
        std::vector<PreparedProjectedWeatherRegion> projected_weather_regions;
        std::optional<SceneSurfaceWeather> projected_surface_weather;
        /** @brief 根据当前显示相机选择原投影行；行存在时深度资源仍可缺席。 */
        [[nodiscard]] const PreparedProjectedWeatherRegion *projected_weather_for_eye(const asset::Vec3 &) const;
        /// @brief 保留已校验的原始天气行和来源，视图选择在成帧时生效。
        std::optional<asset::SceneWeather> map_weather;
        /// @brief 各视图共享的原遮挡树上传内容。单帧深度阵列由渲染器独立生成。
        std::shared_ptr<const render::MapWeatherDepth> map_weather_depth;
        /// @brief 冻结的 Source40 数组，供区域雨滴与分类天气共享。
        std::optional<render::PassResource> map_weather_noise;
        /// @brief 当前相机的俯视天气深度投影。数值保留原始来源坐标和单位。
        struct WeatherDepthView {
            /// @brief 由粗到细排列，half_extent 为正方形投影视区的半边长。
            struct Cascade {
                asset::Vec2 center;
                float half_extent;
                std::uint32_t texel_step;
                /// @brief 与此级联视区相交的已准备瓦片数。旧归档没有瓦片网格时为空。
                std::optional<std::size_t> prepared_tiles;
            };
            asset::Vec2 height_range;
            std::uint32_t edge_texels;
            std::vector<Cascade> cascades;
        };
        /// @brief 在来源 XY 格点对齐当前显示相机，并按 World 的 Z 包络计算深度区间。
        [[nodiscard]] std::optional<WeatherDepthView> weather_depth_for_eye(const asset::Vec3 &display_eye) const;
        /// @brief 已准备的静态分类天气帧，保留每个原天气行的对应位置。
        std::vector<std::shared_ptr<const render::MapClassifiedWeather>> classified_weather_rows;
        /// @brief 每个原天气行供分类层和积水页共享的只读区域资源。
        std::vector<std::shared_ptr<const render::MapClassifiedWeatherRegions>> weather_region_rows;
        /// @brief 选定原天气行的三维区域。未选择且只有一行时使用该行。
        [[nodiscard]] std::shared_ptr<const render::MapClassifiedWeatherRegions> weather_regions_for_row(
            std::optional<std::uint32_t> row) const;
        /// @brief 查找显式天气行或唯一原行的已准备静态层。歧义或未准备时返回空。
        [[nodiscard]] std::shared_ptr<const render::MapClassifiedWeather> classified_weather_for_row(
            std::optional<std::uint32_t> row) const;
        /// @brief 按选中行的原时长和结束策略，把流逝秒数转换为曲线相位。
        [[nodiscard]] std::optional<float> weather_phase_for_time(
            std::optional<std::uint32_t> row, double elapsed_seconds) const;
        /// @brief 按活动原行及相位准备每个经过核验的区域降雨输入。
        std::vector<SceneRegionalRainSample> regional_rain_for_row(std::optional<std::uint32_t> row, float phase) const;
        /// @brief 准备与查询天气行时共用同一降雨投影条件。
        [[nodiscard]] static bool uses_regional_rain_projection(const asset::SceneWeatherRow &row);
        /// @brief 已准备天气行中单帧需要的最大区域数，用于分配可重用的视图缓冲。
        [[nodiscard]] std::size_t regional_rain_capacity() const;
        /// @brief 在原相位评估已核验的整行天气区域，返回按原顺序排列的来源空间输入。
        [[nodiscard]] std::vector<render::MapRegionalRainVolume> regional_rain_volumes(
            std::optional<std::uint32_t> row, float phase, bool include_puddles = true) const;
        /// @brief 返回选中行在原始曲线相位的参数；未选择的多行地图只返回已证的共同基底。
        [[nodiscard]] std::optional<SceneSurfaceWeather> surface_weather(
            std::optional<std::uint32_t> row, float phase = 0.f) const;
        /// @brief 各实际模型放置所需的区内采样输入，按绘制选择对应的分区体。
        std::vector<std::shared_ptr<const render::BakedVolumeLighting>> baked_volumes;
        /// @brief 别名持有原始场景的空间光照来源，组合场景不重复复制分区数据。
        std::shared_ptr<const std::vector<asset::ProviderPayload>> illumination_fields;
        /// @brief 场景共享播放时间线，帧槽独立持有上传数据。
        std::shared_ptr<SceneEffects> effects;
        /// @brief 别名持有地图的只读地形输入，随原场景释放。
        std::shared_ptr<const asset::SceneTerrainTextureBindings> terrain;
        /// @brief 地图的虚拟纹理四叉树，借用同一冻结来源。
        std::shared_ptr<const asset::SceneVirtualTextureSource> terrain_pages;
        std::vector<render::SurfaceLightmap> surface_lightmaps;
        /// @brief 未按光照状态分别编码时的场景烘焙照度倍率。
        std::optional<float> baked_light_scale;
        std::vector<asset::SceneMediumBox> medium_boxes;
        std::optional<asset::SceneExposureCurve> exposure_curve;
        /// @brief 原状态的二进制照度指数，供图集照度及天空间接光状态换算共用。
        std::array<std::optional<std::int32_t>, 4> light_state_exponents{};
        /// @brief 按当前原 World 光照状态返回图集入射光的线性倍率。
        [[nodiscard]] std::optional<float> surface_lightmap_scale(std::uint32_t state) const;
        std::shared_ptr<const render::StaticDecalInputs> decals;
        /// @brief 已把表面 UV 交给明确声明光照图合同的材质网格数。
        std::uint32_t surface_lightmap_receivers = 0;
        /// @brief 在前向原生材质中具备明确光照图消费合同的受体数。
        std::uint32_t native_surface_lightmap_receivers = 0;
        /// @brief 由场景文档准备的地图使用原始场景光照作为默认值。
        bool map_scene = false;
        bool model_slots = false;
        /// @brief 地图或已有原生光照资源的场景独占照明，不随可见灯数变化。
        [[nodiscard]] bool owns_lighting() const {
            return map_scene || map_directional_light || !map_directional_light_rows.empty() ||
                !map_spot_lights.empty() || map_area_lighting || map_reflection_lighting || map_sky_irradiance ||
                !map_sky_irradiance_variants.empty() || !baked_volumes.empty() || !surface_lightmaps.empty();
        }
        /// @brief 几何根来源线索，缺失时由报告标为未知。
        std::string model_format, installation_candidate;
        std::optional<std::uint32_t> effective_changelist;
        /// @brief 已核验来源尺度；0 表示未知，显示矩阵不修改原始资产单位。
        float source_units_per_meter = 0;
        /// @brief 原生几何的竖直方向，显示矩阵仍只归一化尺度和位置。
        asset::SourceUpAxis source_up_axis = asset::SourceUpAxis::unspecified;
        /// @brief 每米对应的显示距离；仅适用于准备链产生的均匀显示变换。
        float display_units_per_meter() const {
            return source_units_per_meter * std::hypot(display_model[0], display_model[1], display_model[2]);
        }
        /// @note Render 刚体调色板：顶部三行为 current-world × inverse-reference，末行为原符号 xyzw 旋转。
        std::vector<render::Matrix> reference_joints;
        /// @brief 独立线性蒙皮模型中每个关节影响的参考空间范围。未使用的关节不参与取景。
        std::vector<std::optional<render::SpatialBounds>> joint_bounds;

        /** @brief 正权重和为一时，变换后各关节包围盒的并集外框覆盖线性混合结果。 */
        std::optional<render::DisplayNormalization> pose_fit(std::span<const render::Matrix> joints) const {
            if (joint_bounds.empty() || joint_bounds.size() != joints.size()) {
                return {};
            }
            std::optional<render::SpatialBounds> bounds;
            for (size_t n = 0; n < joints.size(); ++n) {
                if (!joint_bounds[n]) {
                    continue;
                }
                auto transform = joints[n];
                transform[3] = transform[7] = transform[11] = 0;
                transform[15] = 1;
                const auto box = render::placement_bounds(*joint_bounds[n], transform);
                if (!bounds) {
                    bounds = box;
                    continue;
                }
                for (size_t axis = 0; axis < 3; ++axis) {
                    bounds->min[axis] = (std::min)(bounds->min[axis], box.min[axis]);
                    bounds->max[axis] = (std::max)(bounds->max[axis], box.max[axis]);
                }
            }
            return bounds ? render::display_normalization(*bounds) : std::nullopt;
        }
        SkeletonDisplay skeleton;
        std::shared_ptr<const CollisionDisplay> collision;
        /// @note 仅作显示归一化，每个顶点保留来源坐标。
        render::Matrix display_model = render::identity_matrix;
    };
} // namespace qcodex::pipeline

#pragma once
#include <qcodex/render/pass_renderer.hpp>
#include <qcodex/render/environment.hpp>
#include <span>
namespace qcodex::render {
    /** @brief 球面天空所用的渐变、混合遮罩和角度查找纹理。 */
    struct SkyPanoramaProjection {
        PassResource gradient, mask, angle_lookup;
        std::array<std::array<float, 4>, 2> mapping;
    };
    /** @brief 原天空第二张色图、绿色通道遮罩与静态混合值。 */
    struct SkyMaskBlend {
        PassResource color, mask;
        std::array<float, 4> sampling;
    };
    /** @brief 原普通天空主层的方向位移与混合采样资源。 */
    struct SkyDistortion {
        PassResource vectors, blend;
        std::array<float, 4> sampling;
    };
    /** @brief 线性 HDR 天空图集及其逻辑尺寸和来源辐亮度倍率，随几何准备共享。 */
    struct SkyAtlas {
        PassResource texture;
        std::array<float, 4> sampling;
        /// @brief 序列有效时颜色和运动均为二维图像数组，按源区间排列。
        std::optional<PassResource> motion;
        std::vector<std::array<float, 4>> motion_coefficients;
        /// @brief 双半球图集用各自的方向坐标，并保留原生纹素边界。
        bool packed_hemispheres = false;
        std::optional<SkyMaskBlend> mask_blend;
        std::optional<SkyDistortion> distortion;
        /// @brief 有值时颜色图使用球面投影，渐变与遮罩使用各自的同源 UV。
        std::optional<SkyPanoramaProjection> panorama;
    };
    /** @brief 取得默认及区域天空在同一视图中的稳定独立资源前缀。 */
    std::string sky_atlas_prefix(const std::string &view_prefix, std::uint32_t atlas);
    /** @brief 一条绑定到原始纹理图层的静态水面实例，供 common_scene.hlsl 读取。 */
    struct WaterCoverageTile {
        std::array<float, 4> origin_size;
        std::uint32_t mask_layer, height_layer;
        float height_scale, padding;
        std::array<float, 2> height_uv, wave_fade_distance;
        std::array<float, 2> optical_uv{};
        std::uint32_t optical_first = 0, optical_count = 0;
    };
    static_assert(sizeof(WaterCoverageTile) == 64);
    /** @brief 水体动态层的原始光学系数与 BC4 遮罩索引。 */
    struct WaterOpticalLayer {
        std::array<float, 3> extinction;
        std::uint32_t mask_layer;
        std::array<float, 3> scattering;
        float phase;
        /// @brief 原基态表面色及反射系数。负 alpha 表示原反射系数未绑定。
        std::array<float, 4> surface_response{0, 0, 0, -1};
        std::uint32_t wave_first = 0, wave_count = 0;
        /// @brief 负值表示没有可执行的原平滑度输入。
        float smoothness = -1;
        /// @brief 该光学层使用的移动法线参数组。最大值表示未绑定。
        std::uint32_t moving_normal = UINT32_MAX;
        std::array<float, 4> smoothness_distance_curve{};
    };
    static_assert(sizeof(WaterOpticalLayer) == 80);
    /** @brief 供原生水面顶点预览使用的作者波分量。 */
    struct WaterWave {
        std::array<float, 4> number_amplitude_speed_strength;
        std::array<float, 4> direction_phase;
    };
    static_assert(sizeof(WaterWave) == 32);
    /** @brief 按水块实例索引的原流向输入。类型 1 为数组图层，2 为原常量 RG。 */
    struct WaterFlowTile {
        std::array<float, 2> constant_rg{};
        std::uint32_t layer = 0, kind = 0;
    };
    static_assert(sizeof(WaterFlowTile) == 16);
    /** @brief 原水剖面的流向采样和 G/A 法线系数，布局与前向片段着色一致。 */
    struct WaterMovingNormalLayer {
        std::array<float, 4> uv_velocity, frequency_speed;
        float flow_mip_floor, slope_scale;
        std::uint32_t normal_layer, padding = 0;
    };
    static_assert(sizeof(WaterMovingNormalLayer) == 48);
    /** @brief 普通视图原水面法线需要的两个原图集和每块、每剖面参数。 */
    struct WaterMovingNormals {
        PassResource flow, normal;
        std::vector<WaterFlowTile> tiles;
        std::vector<WaterMovingNormalLayer> layers;
        /// @brief 流速倍率、原淡出起点、终点与流向 mip 基准尺寸。
        std::array<float, 4> frame;
    };
    struct WaterTransmission {
        PassResource masks;
        std::vector<WaterOpticalLayer> layers;
        std::vector<WaterWave> waves;
        /// @brief 当前瓦片选择中有可用于静态水面参考的原始响应。
        bool constant_surface_response = false;
        /// @brief 原角度查表保持实际线性图像和原 mip0。
        std::optional<PassResource> environment_brdf;
        /// @brief 由原 BC4 切片解码的线性 R8 体，用于水的方向光散射。
        std::optional<PassResource> hg_phase;
        std::optional<WaterMovingNormals> moving_normals;
    };
    /** @brief 地图空间上的原始水面覆盖和高度参考，资源随不可变几何准备共享。 */
    struct WaterCoverage {
        PassResource masks;
        std::optional<PassResource> heights;
        std::vector<WaterCoverageTile> tiles;
        std::optional<WaterTransmission> transmission;
        /// @brief 覆盖、高度、光学图。各行保留原层尺寸与每页横纵图层数。
        std::array<std::array<std::uint32_t, 4>, 3> layer_pages{};
    };
    /** @brief 水前实际线性深度的逐级 min/max 采样范围及存储偏移。 */
    struct WaterReflectionDepth {
        struct Level {
            std::uint32_t width, height, offset, padding;
        };
        std::array<Level, 16> levels{};
        std::uint32_t count = 0, size = 0;
    };
    /** @brief 布置水面反射追踪所用的压紧视深缓冲区。超出着色器索引范围时返回空。 */
    WaterReflectionDepth water_reflection_depth_layout(VkExtent2D extent);
    /** @brief 静态大气雾计算参数及已准备的 R16F 曲线。距离和高度使用原始地图单位。 */
    struct AtmosphericFog {
        PassResource curve;
        std::array<float, 4> direction_start, extinction_inverse_range, rayleigh_phase, mie_anisotropy, height;
    };
    /** @brief 前向原生材质可采样的静态降雨深度与可选法线。 */
    struct ProjectedWeather {
        PassResource depth;
        std::optional<PassResource> rain;
        std::array<std::array<float, 4>, 3> projection{};
        std::array<float, 4> sampling{};
        float wetness = 0, rain_strength = 0;
    };
    /** @brief 云类型图和垂直剖面的 GPU 资源。 */
    struct CloudProfile {
        PassResource type_map, profiles;
    };
    /** @brief 前向云入射光使用的原 RGB 球谐半精度字及作者光学系数。 */
    struct CloudWorldProbe {
        std::array<std::uint32_t, 16> packed{};
        /// @brief RGB 散射颜色和有符号相函数参数。
        std::array<float, 4> color_phase{};
        /// @brief 合并原探针曝光指数和 Vision 增益；预览曝光统一在 HDR 合成之后执行。
        float gain = 0;
    };
    /** @brief 稳定空间变换下的云探针自遮挡输入。 */
    struct CloudAmbientOcclusion {
        PassResource jitter;
        float density_scale = 0;
    };
    /** @brief 原云短射线和方向散射使用的不可变参数。方向与辐亮度由每帧的地图灯更新。 */
    struct CloudDirectionalScattering {
        PassResource phase_table;
        /// @brief 原增益、相函数系数、遮挡密度倍率、地图单位下的探测距离。
        std::array<float, 4> parameters;
        std::array<float, 3> color;
        std::optional<std::array<float, 4>> phase_coefficients;
        bool jittered_shadow = false;
    };
    /** @brief 前向云局部光学积分使用的噪声体、频率和线性参数。 */
    struct CloudOptics {
        PassResource noise;
        std::array<float, 4> density, noise_frequencies_amount;
        /// @brief 大于零时取 RGB 三频密度，数值为原图像 mip 分辨率倍率。
        float rgb_noise_lod_scale = 0;
        /// @brief 原双频线性模式的固定噪声偏移 xyz 和中心值 w。
        std::optional<std::array<float, 4>> linear_noise;
        std::optional<CloudWorldProbe> world_probe;
        std::optional<CloudAmbientOcclusion> ambient_occlusion;
        std::optional<CloudDirectionalScattering> directional_scattering;
    };
    /** @brief 原始 R8 距离场及地图单位下的采样范围。 */
    struct CloudShape {
        PassResource distance_field;
        std::array<float, 4> minimum_distance_scale, extent_step;
        std::optional<CloudProfile> profile;
        std::optional<CloudOptics> optics;
    };
    /** @brief 将原始地图空间位置映射到两张区内烘焙纹理的紧密采样行。 */
    struct BakedVolumeSample {
        std::array<std::array<float, 4>, 3> rows{};
        std::array<float, 4> origin{};
        /// @brief xyz 是纹素跨度，w 为真时解码显式二阶系数。
        std::array<float, 4> span{};
    };
    static_assert(sizeof(BakedVolumeSample) == 80);
    /** @brief 只读区内烘焙光照纹理及其索引表，表首项保留给缺失放置。 */
    struct BakedVolumeLighting {
        PassResource lighting, high_bands;
        std::vector<BakedVolumeSample> samples;
    };
    /** @brief 一组线性权重、辐亮度与方向图；由材质的光照图消费分支读取。 */
    struct SurfaceLightmap {
        PassResource weight, lighting, direction;
    };
    /// @brief 用于保留原始压缩字节和色彩空间的贴花图像数组类别。顺序与 scene_decals.hlsl 一致。
    enum class DecalAtlasFormat : std::uint32_t {
        bc4,
        bc1_srgb,
        bc7_srgb,
        rgba8_srgb,
        bc3_srgb,
        r8,
        bc7_linear,
        rgba8_linear,
        count
    };
    /// @brief 贴花网格、实例缓冲与图像数组的视图相对资源键。
    inline constexpr std::array<std::string_view, 12> map_decal_resource_keys{"map-decal-grid",
        "map-decal-cells",
        "map-decal-indices",
        "map-decal-volumes",
        "map-decal-bc4",
        "map-decal-bc1-srgb",
        "map-decal-bc7-srgb",
        "map-decal-rgba8-srgb",
        "map-decal-bc3-srgb",
        "map-decal-r8",
        "map-decal-bc7-linear",
        "map-decal-rgba8-linear"};
    /** @brief 静态贴花的源位置网格和所需的原始图像数组，随场景输入共享。
     * @note resources 使用 map_decal_resource_keys。未用的图像类别由视图计划绑定空图层。
     */
    struct StaticDecalInputs {
        std::vector<PassResource> resources;
        std::uint32_t volume_count = 0;
        std::uint32_t projected_normal_count = 0;
    };
    /** @brief 绑定当前视图的静态投影贴花输入。 */
    void bind_map_decals(std::vector<PassBinding> &, const std::string &frame_prefix);
    /** @brief 复制已准备的贴花资源引用，或为无贴花的视图绑定空表。 */
    void append_map_decal_resources(PassPlan &, const StaticDecalInputs *, const std::string &frame_prefix);
    /// @brief 绑定本视图的烘焙照明；frame_prefix 指向创建纹理与记录的计划作用域。
    void bind_map_baked_lighting(std::vector<PassBinding> &, const std::string &frame_prefix);
    /// @brief 将一次模型绘制的分区烘焙体绑定到本视图，volume 为已准备索引加一。
    void bind_map_baked_volume(std::vector<PassBinding> &, const std::string &frame_prefix, std::uint32_t volume);
    /// @brief 将本次表面绘制的三个已准备图像绑定到已有光照图槽。
    void bind_map_surface_lightmap(std::vector<PassBinding> &, const std::string &frame_prefix, std::uint32_t atlas);
    /** @brief 用于生成静态全局风页的两张原图与有限来源参数。 */
    struct GlobalWindResources {
        PassResource flow, ripple;
        /// @brief 第一行为 XY 方向、原速度和格大小，第二行为噪声系数。
        std::array<std::array<float, 4>, 2> settings{};
    };
    /** @brief 绑定当前风页及风纹，缺省复用视图现有空图与采样器。 */
    void bind_map_wind(std::vector<PassBinding> &, const GlobalWindResources *, const std::string &prefix);
    /** @brief 已准备的俯视天气深度源。网格位置表的值为相应瓦片树的根索引，空位置为 UINT32_MAX。 */
    struct MapWeatherDepth {
        PassResource tiles, nodes;
        /// @brief 网格最小 XY、瓦片边长及来源 Z 下限。
        std::array<float, 4> domain;
        /// @brief 瓦片网格宽高、深度层分辨率及有效层数。
        std::array<std::uint32_t, 4> shape;
        /// @brief 来源 Z 区间倒数。
        float inverse_height_span = 0;
        /// @brief 由粗到细排列，每值为单个深度纹素的来源单位步长。
        std::array<float, 4> steps{};
    };
    /** @brief 活动天气行的原分类区域及其首组投影遮罩，跨视图共享只读数据。 */
    struct MapClassifiedWeatherRegions {
        PassResource volumes, masks;
        std::uint32_t count = 0;
        /// @brief 第二组投影的 R 通道参与该分类层的区域体数。
        std::uint32_t secondary_count = 0;
    };
    /** @brief 当前变体的稀疏三维索引与查表载荷，跨视图共享不可变字节。 */
    struct MapClassifiedWeatherSparse {
        PassResource tiles;
        std::uint32_t count = 0;
    };
    /** @brief 单一分类天气层的原表面图、投影噪声及当前环境权重来源。 */
    struct MapClassifiedWeather {
        /// @brief 颜色、法线表面、覆盖及可选发光图，均借用其不可变上传资源。
        std::array<std::optional<PassResource>, 4> images;
        PassResource projection_noise;
        /// @brief 行 0–3 为层权重、通道解码及贴图状态，行 4–23 为 10 个分类的坡度与遮罩参数。
        std::array<std::array<float, 4>, 24> parameters{};
        std::optional<MapClassifiedWeatherRegions> regions;
        std::optional<MapClassifiedWeatherSparse> sparse;
    };
    /// @brief 将当前分类层及可用的视图天气深度绑定到前向材质的帧资源槽。
    void bind_map_classified_weather(std::vector<PassBinding> &,
        const MapClassifiedWeather *, bool has_weather_depth, const std::string &prefix);
    /** @brief 地图原 Veil 的 HDR 合成权重和首层采样限制。 */
    struct VeilConfiguration {
        float weight = 0;
        bool clamp_hdr_input = false;
    };
    /** @brief 普通前向视图的 Legacy 局部曝光参数。 */
    struct LocalExposureConfiguration {
        float weight = 0;
        float log_luminance_deadzone = 4;
        /// @brief 权重是否直接作用于对数增益。
        bool weight_in_log_space = false;
        /// @brief 是否按已核验的三层原导引链处理对数亮度图。
        bool pyramid_guide = false;
    };
    /** @brief 视图的普通配置和不可变程序 / 环境依赖；不包含文档来源或 Qt 对象。 */
    /** @brief 随场景共享的原八面体 BC6H 页、GGX 表及候选。 */
    struct MapReflectionLighting {
        std::vector<MapReflectionProbe> probes;
        PassResource octahedra, ggx;
    };

    /** @brief 原天空间接光的静态前向纹理与常量，坐标和距离使用来源单位。 */
    struct MapSkyIrradiance {
        using FallbackCoefficients = std::array<std::array<std::uint32_t, 4>, 3>;
        using BoundaryCoefficients = std::array<std::array<float, 4>, 2>;

        /// @brief 按原 World 的半字展开规则读取球谐系数。
        [[nodiscard]] static float decode_probe_half(std::uint32_t packed);

        /** @brief 根视区的严格包含范围，使用来源空间。 */
        struct ViewRegion {
            Point3 center, half_extent;
        };
        /** @brief 多个光照状态共用的原视区和对应的回退系数。 */
        struct ViewFallback {
            std::vector<std::optional<ViewRegion>> regions;
            bool first_on_miss;
            FallbackCoefficients inline_probe;
            std::vector<FallbackCoefficients> variants;
        };
        std::shared_ptr<const PassImage> detail_mask, height, indirection, blocks;
        std::shared_ptr<const PassImage> coefficients, basis, fallback_dc, fallback_bands;
        std::optional<std::uint32_t> source_row;
        std::optional<std::uint32_t> fallback_source_row;
        std::shared_ptr<const ViewFallback> view_fallback;
        /// @brief 作者开启重投影时，按当前视区的回退球谐生成边界系数。
        std::optional<std::array<Point3, 3>> boundary_projection;
        /** @brief 原 World 状态行的高处球谐系数及编码尺度。 */
        struct StateFallback {
            std::uint32_t row;
            std::optional<std::int32_t> exponent;
            FallbackCoefficients coefficients;
        };
        std::optional<StateFallback> state_fallback;
        /// @brief 只有位于原视区变体表内时，当前 World 状态行才能覆盖该视区的球谐常量。
        [[nodiscard]] bool uses_state_fallback(std::uint32_t region) const {
            return view_fallback && state_fallback && region < view_fallback->variants.size();
        }
        /// @brief 边界重投影和球谐高处回退均可使用实际帧选中的视区。
        [[nodiscard]] bool needs_view_fallback() const {
            return view_fallback && (boundary_projection || !fallback_dc);
        }
        /// @brief 重投影或选择视区需要按帧更新接光缓冲区。
        [[nodiscard]] bool updates_parameters() const {
            return boundary_projection || needs_view_fallback();
        }
        struct Parameters {
            /// @brief depth_and_normal.w 依次表示缺少回退、原球谐常量、原状态纹理。
            std::array<float, 4> bounds{}, height_ranges{}, height_uv{}, basis_uv{}, depth_and_normal{};
            std::array<float, 3> coefficient_bias{};
            /// @brief 静态模型烘焙体的原距离半径，单位同来源坐标。0 表示未绑定距离约束。
            std::uint32_t baked_volume_blend_radius = 0;
            std::array<float, 4> coefficient_scale{};
            BoundaryCoefficients basis_bias{}, boundary{};
            std::array<std::array<float, 4>, 3> color{};
            std::array<float, 4> block_scale{}, block_extent_distance{};
            FallbackCoefficients fallback{};
        } parameters;
    };
    static_assert(sizeof(MapSkyIrradiance::Parameters) == 19 * 16);

    struct ViewConfiguration {
        std::uint32_t path_batch_samples = 1, path_max_depth = 8;
        Technique technique = Technique::forward;
        DenoiseOptions denoise;
        SceneFrame values;
        std::shared_ptr<shader::CompilerCache> compilation;
        std::shared_ptr<DeviceCache> device_programs;
        std::shared_ptr<const Environment> environment;
        std::shared_ptr<const SkyAtlas> sky_atlas;
        std::vector<std::shared_ptr<const SkyAtlas>> sky_alternatives;
        std::shared_ptr<const WaterCoverage> water_coverage;
        bool map_water_transmission = false;
        bool map_water_reflection = true;
        /// @brief 有原表时使用原方向光相函数，供固定环境的离屏对照停用。
        bool map_water_hg_phase = true;
        bool map_water_waves = true;
        bool map_water_moving_normals = true;
        /// @brief 原水波相位所用的时间，以秒表示。
        float map_water_wave_time = 0;
        /** @brief 当前水透射和散射 pass 是否绑定已准备的原方向光相函数。 */
        bool water_hg_phase_reference() const {
            return map_water_hg_phase && map_water_transmission && water_coverage && water_coverage->transmission &&
                water_coverage->transmission->hg_phase.has_value();
        }
        /** @brief 当前水面反射参考是否具备并采样原线性 GGX 查表。 */
        bool water_reflection_brdf_reference() const {
            return water_reflection_reference() && water_coverage->transmission->environment_brdf.has_value();
        }
        /** @brief 是否具备前向水面几何所需的原波数据。 */
        bool water_wave_reference() const {
            return map_water_waves && map_water_transmission && water_coverage && water_coverage->transmission &&
                !water_coverage->transmission->waves.empty();
        }
        /// @brief 正常前向绘制按具备常量原始响应的水面使用屏幕反射参考。
        bool water_reflection_reference() const {
            return map_water_reflection && map_water_transmission && water_coverage && water_coverage->transmission &&
                water_coverage->transmission->constant_surface_response;
        }
        /** @brief 水面反射已具备并启用普通视图原流向法线输入。 */
        bool water_moving_normal_reference() const {
            return map_water_moving_normals && water_reflection_reference() &&
                water_coverage->transmission->moving_normals.has_value();
        }
        /// @brief 以 Rec.2020 PQ 作为输入及输出的地图调色体纹理。
        std::shared_ptr<const PassResource> color_grade;
        /// @brief 只在原生前向显示启用的地图 Veil。
        std::optional<VeilConfiguration> veil;
        std::optional<LocalExposureConfiguration> local_exposure;
        std::shared_ptr<const AtmosphericFog> atmospheric_fog;
        std::shared_ptr<const CloudShape> cloud_shape;
        std::shared_ptr<const GlobalWindResources> global_wind;
        std::shared_ptr<const MapWeatherDepth> map_weather_depth;
        std::shared_ptr<const ProjectedWeather> projected_weather;
        /// @brief 选定天气行的分类层，缺席时材质禁用此项。
        std::shared_ptr<const MapClassifiedWeather> map_classified_weather;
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
        /// @brief 在视图规划期间借用已经选择的分区烘焙体。
        std::span<const std::shared_ptr<const BakedVolumeLighting>> baked_volumes;
        /// @brief 在视图规划期间借用的分区图集，资源图保留单独的只读上传。
        std::span<const SurfaceLightmap> surface_lightmaps;
        std::shared_ptr<const StaticDecalInputs> decals;
        std::optional<float> map_sky_sample;
        std::vector<SceneLight> lights;
        /// @brief 在视图规划期间借用几何文档拥有的静态灯光记录。
        std::span<const MapSpotLight> map_spot_lights;
        std::shared_ptr<const PassResource> map_light_profiles;
        std::shared_ptr<const MapAreaLighting> map_area_lighting;
        std::shared_ptr<const MapReflectionLighting> map_reflection_lighting;
        std::shared_ptr<const MapSkyIrradiance> map_sky_irradiance;
        VkExtent2D extent{};
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_4_BIT;
        bool capture_output = false;
    };
    /** @brief 绑定前向地图投影；未启用时绑定已初始化的黑图、sampler 和零投影。 */
    void bind_projected_weather(std::vector<PassBinding> &, const ProjectedWeather *, const std::string &prefix);
    /// @brief 在共享前向材质组绑定探针帧缓冲及只读采样资源。
    void bind_map_reflection(std::vector<PassBinding> &, const std::string &prefix);
    /// @brief 在共享前向材质组绑定原天空间接光的静态帧资源。
    void bind_map_sky_irradiance(std::vector<PassBinding> &, const std::string &prefix);
    /// @brief 返回供帧录制更新的天空间接光参数 buffer 标识。
    std::string map_sky_irradiance_parameters_resource(const std::string &prefix);
    /** @brief 声明全局帧目标、环境和帧数据；材质只提供实际 stencil 及样本网格需求。 */
    bool append_frame_resources(PassPlan &,
        const ViewConfiguration &,
        const std::string &prefix,
        std::array<std::uint32_t, 2> sample_grid,
        bool stencil,
        diagnostics::Failure &);
    /** @brief 为路径背景后的相机合成创建真实四采样附件及独立帧 UBO，灯光和来源图像仍借用本视图。 */
    bool append_camera_composition_resources(PassPlan &,
        const ViewConfiguration &,
        const std::string &prefix,
        std::array<std::uint32_t, 2> sample_grid,
        bool stencil,
        diagnostics::Failure &);
    RenderPass depth_reconstruction(const ViewConfiguration &,
        const std::string &prefix,
        std::array<std::uint32_t, 2> sample_grid,
        bool per_sample);
    RenderPass visibility_reconstruction(
        const ViewConfiguration &, const std::string &prefix, std::array<std::uint32_t, 2> sample_grid);
    /** @brief 在最终显示之前用当前视图的线性 HDR 构造地图 Veil，资源随视图分配。 */
    std::vector<RenderPass> veil_filter_passes(const ViewConfiguration &, const std::string &prefix);
    /** @brief 统计场景亮度并在显示合成前写入局部曝光修正的 HDR。 */
    std::vector<RenderPass> local_exposure_passes(const ViewConfiguration &, const std::string &prefix);
    RenderPass display_composite(const ViewConfiguration &, const std::string &prefix);
    /** @brief 读取真实颜色和深度，在线性 HDR 中对可见表面执行静态雾散射。 */
    RenderPass atmospheric_fog_pass(const ViewConfiguration &, const std::string &prefix);
    /** @brief 用场景深度裁剪前向云密度积分或静态云形检查。 */
    RenderPass cloud_shape_pass(const ViewConfiguration &, const std::string &prefix);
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
    /**
     * @brief 每个完整路径样本的相机屏幕处理：材料方提供真实发布和 resolve，Render 随后提交历史均值。
     * @note 资源仅属本视图；处理阶段复用本次成功记录的帧序号，不重释路径样本序号。
     */
    struct RaySampleProcessing {
        /// @brief 与 path_common.hlsl 对应的真实 GPU 结构步长；不含原生私有 packet。
        static constexpr std::uint64_t split_state_bytes = 48, sample_bytes = 96;
        /// @brief 材料方声明的真实共享处理组，不解析来源游戏的私有选择器。
        std::string group;
        /// @brief 48 字节每 tile 像素分量状态、96 字节每视口像素载荷、正显示深度及 resolve 四层图像的资源键。
        std::string split_states, samples, depth, resolved;
        /// @brief 全部 tile 完成后的 typed 发布、深度准备及 resolve；由调度者为每个路径样本标记预算边界。
        std::vector<RenderPass> complete;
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
    RenderPass deferred_lighting_pass(std::string prefix,
        VkExtent2D,
        std::string hdr,
        std::vector<PassBinding> frame_bindings,
        const std::array<std::string, 5> &);
    /** @brief 核验整帧技术限制并准备采样网格及灯光 / 环境帧值；模型变换由场景装配者提供。 */
    bool prepare_view_configuration(ViewConfiguration &, std::array<std::uint32_t, 2> &, diagnostics::Failure &);
    /** @brief 材质局部贡献点；Render 固定全帧技术顺序，Preview 在该点追加真实材质 pass。 */
    enum class ViewContribution {
        inputs,
        gbuffer,
        residual,
        opaque,
        opaque_groups,
        additive_groups,
        composite,
        transparent,
        wire
    };
    /** @brief 单视图的帧请求，绑定资源由装配者提供，返回序列不持有回调或执行器。 */
    struct ViewPassRequest {
        ViewConfiguration frame;
        std::string prefix;
        std::array<std::uint32_t, 2> sample_grid;
        bool stencil = false, opaque_snapshot = false;
        std::vector<PassBinding> frame_bindings;
    };
    using ViewPassStep = std::variant<RenderPass, ViewContribution>;
    std::vector<ViewPassStep> view_pass_sequence(const ViewPassRequest &, const std::array<std::string, 5> &gbuffers);
    /** @brief 收集实际入口，重建入口在材质反射确认资源需求后准备；名称只用于诊断。 */
    enum class ViewShaderSelection {
        surfaces,
        opaque_reconstruction
    };
    bool view_shader_requests(const PassPlan &,
        std::vector<shader::Request> &,
        diagnostics::Failure &,
        std::stop_token,
        ViewShaderSelection = ViewShaderSelection::surfaces);
    /** @brief 核验不透明完成边界，保留 shader 或显式捕获实际消费的深度重建。 */
    bool complete_opaque_depth_requirements(
        PassPlan &, const std::string &prefix, diagnostics::Failure &, std::stop_token, bool capture_sample_depth);
} // namespace qcodex::render

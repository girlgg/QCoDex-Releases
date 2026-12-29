#pragma once
#include <qcodex/render/pass_renderer.hpp>
#include <qcodex/render/environment.hpp>
#include <span>
namespace qcodex::asset {
    struct SceneDistantLighting;
}
namespace qcodex::render {
    /** @brief 球面天空所用的渐变、混合遮罩和角度查找纹理。 */
    struct SkyPanoramaProjection {
        PassResource gradient, mask, angle_lookup;
        std::array<std::array<float, 4>, 6> mapping;
        std::shared_ptr<const asset::SceneDistantLighting> distant_lighting;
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
    /** @brief 一条绑定到原始纹理图层的静态水面实例，供 common_scene.hlsl 读取。 */
    struct WaterCoverageTile {
        std::array<float, 4> origin_size;
        std::uint32_t mask_layer, height_layer;
        float height_scale;
        /// @brief 原基态高度法线的块内差分步长。零表示未准备这条输入。
        float height_delta;
        std::array<float, 2> height_uv, wave_fade_distance;
        std::array<float, 2> optical_uv{};
        std::uint32_t optical_first = 0, optical_count = 0;
        /// @brief 共用水深红通道的仿射系数及数组层。类型 1 采样原图，2 为原常量零。
        std::array<float, 2> depth_scale_bias{};
        std::uint32_t depth_layer = 0, depth_type = 0;
        /// @brief 独立顶点水深。0 共用片段水深，1 为原常量零，2 为来源不可用，3 起索引独立图集。
        std::array<float, 2> wave_depth_scale_bias{};
        std::uint32_t wave_depth_layer = 0, wave_depth_type = 0;
        /// @brief 岸线段首行与行数。零行表示顶点不受岸线衰减。
        std::array<std::uint32_t, 2> wave_shore_range{};
        /// @brief 薄膜瓦片深度的原采样尺寸、红通道仿射项及数组层。
        float thin_film_depth_extent = 0.0f;
        std::uint32_t thin_film_depth_type = 0;
        std::array<float, 2> thin_film_depth_scale_bias{};
        /// @brief 类型 0 无输入，1 原零纹素，2 起索引薄膜水深图集。
        std::uint32_t thin_film_depth_layer = 0, thin_film_depth_padding = 0;
    };
    static_assert(sizeof(WaterCoverageTile) == 128);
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
        /// @brief 波峰仿射值与左右相位宽度，按近网格顶点计算。
        std::array<float, 4> vertex_foam{};
        /// @brief 原常量泡沫色与反射率，纹理启用时由原色图取值。
        std::array<float, 4> foam_response{};
        /// @brief 原色图反射率倍率、偏置、纵坐标及泡沫平滑度。
        std::array<float, 4> foam_sampling{};
        std::uint32_t foam_color_layer = UINT32_MAX;
        /// @brief 位 0 表示来源完整，位 1 启用反向遮罩，位 2 饱和剖面响应。
        std::uint32_t foam_flags = 0;
        /// @brief 局部泡沫片段输入。最大值表示当前光学行缺少已核验的输入。
        std::uint32_t local_foam = UINT32_MAX;
        /// @brief 正值使原瓦片深度缩放垂直位移。
        float wave_depth_scale = 0.0f;
        /// @brief 原剖面选择的相机距离窗口，终点为零时使用水块窗口。
        std::array<float, 2> wave_distance{};
        /// @brief 原薄膜遮罩图集及层号。最大图集号直接使用瓦片深度，最大层号使用遮罩常量红值。
        std::uint32_t thin_film_atlas = 0, thin_film_layer = UINT32_MAX;
        /// @brief 薄膜厚度仿射项、原遮罩 XY 倍率及无需采样时的红值。
        std::array<float, 4> thin_film_sampling{};
    };
    static_assert(sizeof(WaterOpticalLayer) == 176);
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
    /** @brief 水面片段使用的原剖面覆盖系数及局部双相位输入。 */
    struct WaterLocalFoamProfile {
        std::array<float, 4> base_alpha, coverage_scale_bias, coordinates, phase, response;
        std::array<float, 2> drive;
        float remap_width = -1, constant_mask = 0;
        std::array<float, 3> constant_direction{};
        std::uint32_t direction_layer = UINT32_MAX, mask_layer = UINT32_MAX;
        std::uint32_t mask_atlas = 0;
        /// @brief 细节原图的位置。最大图层索引表示该剖面没有细节绑定。
        std::uint32_t detail_atlas = 0, detail_layer = UINT32_MAX;
        /// @brief 细节双相位的 UV 倍率、边沿宽度和原指数。
        std::array<float, 4> detail_sampling{};
        /// @brief 原 R 倍率、R 偏置、G/A 坡度系数和细节覆盖倍率。
        std::array<float, 4> detail_response{};
    };
    static_assert(sizeof(WaterLocalFoamProfile) == 160);
    /** @brief 已为当前水块准备的原局部泡沫图集和片段输入。 */
    struct WaterLocalFoam {
        PassResource phase;
        /// @brief 各原格式与尺寸独立成组，按剖面的 mask_atlas 选择。
        std::vector<PassResource> masks;
        /// @brief 按原格式和尺寸独立成组的线性细节图，保留各图的 mip 链。
        std::vector<PassResource> details;
        std::optional<PassResource> directions, flows;
        std::vector<WaterLocalFoamProfile> profiles;
        std::vector<WaterFlowTile> tiles;
        float tile_extent, flow_scale;
    };
    /** @brief 原水面薄膜的颜色查表和两路按原尺寸分组的遮罩。 */
    struct WaterThinFilm {
        PassResource lut;
        std::vector<PassResource> masks, depths;
    };
    struct WaterTransmission {
        PassResource masks;
        std::vector<WaterOpticalLayer> layers;
        std::vector<WaterWave> waves;
        /// @brief 当前瓦片选择中有可用于静态水面参考的原始响应。
        bool constant_surface_response = false;
        /// @brief 光学数据布局具备原太阳直射所需的表面响应。
        bool native_water_sunlight = false;
        /// @brief 静态日光投影、已解释的深度树和原瓦片索引。
        std::optional<PassResource> static_sun_depth;
        /// @brief 原角度查表保持实际线性图像和原 mip0。
        std::optional<PassResource> environment_brdf;
        /// @brief 由原 BC4 切片解码的线性 R8 体，用于水的方向光散射。
        std::optional<PassResource> hg_phase;
        std::optional<WaterMovingNormals> moving_normals;
        std::optional<PassResource> foam_colors;
        std::optional<WaterLocalFoam> local_foam;
        std::optional<WaterThinFilm> thin_film;
        /// @brief 片段水深及复用此源的波浪顶点图集。
        std::optional<PassResource> depths;
        /// @brief 顶点拥有独立原水深时使用的图集。
        std::vector<PassResource> wave_depths;
        /// @brief 原来源方形基准尺寸，供两路水深选择 mip。
        std::uint32_t depth_reference_extent = 0;
        bool vertex_foam = false;
        /// @brief 原始地图 XY 线段表。水块的岸线区间索引此表。
        std::vector<std::array<float, 4>> wave_shore_segments;
        /// @brief 岸线距离映射到线性波幅的乘数及偏移。
        std::array<float, 2> wave_shore_scale_bias{};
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
        /// @brief xyz 是纹素跨度，w 为真时方向矩用 RGB 求和，否则用亮度。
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
    /** @brief 用于生成静态全局风页的两张原图与有限来源参数。 */
    struct GlobalWindResources {
        PassResource flow, ripple;
        /// @brief 第一行为 XY 方向、原速度和格大小，第二行为噪声系数。
        std::array<std::array<float, 4>, 2> settings{};
    };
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
    /** @brief 区域天气页的存储缓冲记录。字段顺序与 EngineClassifiedWeatherVolume 相同。 */
    struct MapSpatialWeatherVolume {
        std::array<float, 4> center, x, y, z, transform, projection, second_transform, second_projection;
        std::array<std::uint32_t, 4> mask, second_mask;
        /// @brief 原积水值、选定边界色通道、是否采样首图及保留值。
        std::array<float, 4> puddle;
        std::array<std::uint32_t, 4> puddle_mask;
        /// @brief 二维基础湿润的首图边界色和采样启用值。
        std::array<float, 4> wetness_projection;
        std::array<std::uint32_t, 4> wetness_mask;
        /// @brief 第三投影的原 UV 参数、越界红值与是否启用。
        std::array<float, 4> precipitation_transform, precipitation_projection;
        std::array<std::uint32_t, 4> precipitation_mask;
    };
    static_assert(sizeof(MapSpatialWeatherVolume) == 17 * 16);
    /** @brief 活动天气行的区域及投影遮罩，跨视图共享只读数据。 */
    struct MapClassifiedWeatherRegions {
        PassResource volumes, masks;
        std::uint32_t count = 0;
        /// @brief 第二组投影的 R 通道参与该分类层的区域体数。
        std::uint32_t secondary_count = 0;
        /// @brief 三维积水页的原区域数，包含参与覆盖的零强度区域。
        std::uint32_t puddle_count = 0;
        /// @brief 使用首组投影的二维积水页的完整原区域数。
        std::uint32_t nearest_puddle_count = 0;
        /// @brief 其中实际使用首图或其边界乘数的区域数。
        std::uint32_t nearest_puddle_projected = 0;
        /// @brief 准备完毕的二维基础湿润区域数及其中使用首图投影的区域数。
        std::uint32_t nearest_wetness_count = 0, nearest_wetness_projected = 0;
        /// @brief 二维累计和降雨的完整区域数及实际绑定第三投影的区域数。
        std::uint32_t nearest_rain_count = 0, nearest_rain_projected = 0;
    };
    /** @brief 当前视图原二维天气页的区域输入。轴和距离使用原场景单位。 */
    struct MapRegionalRainVolume {
        static constexpr std::uint32_t rain_channels = 1, puddle_channel = 2, base_wetness_channel = 4;
        /// @brief 中心 XY、边缘倒宽及原 B 通道积水强度。
        std::array<float, 4> center_edge_puddle;
        std::array<float, 4> axes;
        /// @brief XY 半长、原 R 通道基底湿润及对齐占位。
        std::array<float, 4> extents_moisture;
        /// @brief 雨强、雨水累积、原覆盖位、已准备的通道组位。末项为零的行结束有效序列。
        std::array<float, 4> rain;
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
        /// @brief 行 0–3 为层权重、通道解码及贴图状态，行 4–23 为 10 个分类的坡度与遮罩参数。
        std::array<std::array<float, 4>, 24> parameters{};
        std::optional<MapClassifiedWeatherSparse> sparse;
    };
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
        PassResource octahedra;
        /// @brief 场景提供的原 GGX 表。材质与水面独立提供能量表的线性八面体路径留空。
        std::optional<PassResource> surface_ggx;
        /// @brief 场景自身的镜面可见性体，按遮蔽、粗糙度和观察角采样。
        std::optional<PassResource> specular_visibility;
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
            std::array<float, 3> coefficient_scale{};
            /// @brief 原 World 直属布局使用自身的块方向和高处回退规则。
            std::uint32_t direct_world = 0;
            BoundaryCoefficients basis_bias{}, boundary{};
            std::array<std::array<float, 4>, 3> color{};
            std::array<float, 4> block_scale{}, block_extent_distance{};
            FallbackCoefficients fallback{};
        } parameters;
    };
    static_assert(sizeof(MapSkyIrradiance::Parameters) == 19 * 16);
} // namespace qcodex::render

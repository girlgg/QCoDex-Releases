#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/asset/model.hpp>
#include <qcodex/asset/asset_ref.hpp>
#include <qcodex/asset/diagnostic.hpp>
#include <functional>
#include <memory>
#include <numbers>
#include <span>
#include <variant>

namespace qcodex::asset {
    using SceneTransform = std::array<float, 16>;
    /**
     * @brief 场景分区显示标签和提供方私有定位载荷。
     */
    struct ScenePartition {
        localization::Text label;
        ProviderPayload payload;
    };
    /**
     * @brief 场景 mesh 放置、分区索引与来源变换。
     */
    struct SceneInstance {
        std::uint32_t mesh_index = 0, partition = 0;
        SceneTransform transform{};
    };
    /**
     * @brief 场景模型的距离上限与所用网格索引。
     */
    struct SceneModelLod {
        float max_distance = 0;
        std::vector<std::uint32_t> meshes;
    };
    /**
     * @brief 场景模型的参考垂直视场角（弧度）及 LOD 选择数据。
     */
    struct SceneModel {
        float reference_vertical_fov_radians = 0;
        std::vector<SceneModelLod> lods;
        /// @brief 由场景效果逐帧提供放置，静态放置表不为它生成实例。
        bool dynamic_instances = false;
    };
    /**
     * @brief 场景模型放置及其私有来源载荷。
     */
    struct SceneModelInstance {
        std::uint32_t model_index = 0, partition = 0;
        SceneTransform transform{};
        ProviderPayload payload;
        /// @brief 放置自身禁止接收表面印记，不改变共享子面材质。
        bool blocks_marks = false;
    };
    /**
     * @brief 已核验的相邻天空帧与运动图。
     * @note 运动图以序列下标 n 为来源，next_color 对应 n+1。四个分量按 scale.xy、bias.zw 解码 RG。
     */
    struct SceneSkyInterval {
        AssetRef next_ref, motion_ref;
        ImageData next_color, motion;
        std::array<float, 4> displacement{};
    };
    /** @brief 地图天空原图的方向编码。 */
    enum class SceneSkyProjection : std::uint8_t {
        upper_hemisphere,
        packed_hemispheres
    };
    /** @brief 同一方向投影的第二张天空色图、原绿色通道遮罩及作者混合参数。 */
    struct SceneSkyMaskBlend {
        AssetRef color_ref, mask_ref;
        ImageData color, mask;
        /// @brief 原混合位置和阈值半宽。后者的原有效范围为 [0.001, 1]。
        Vec2 position_width{};
    };
    /** @brief 普通天空主层的原方向位移图、过渡权重图及材质常量。 */
    struct SceneSkyDistortion {
        AssetRef vectors_ref, blend_ref;
        ImageData vectors, blend;
        /// @brief 混合图 UV 倍率、过渡宽度、方向位移速率及采样周期。
        std::array<float, 4> sampling{};
    };
    /**
     * @brief 已核验的地图天空参考帧，携带精确来源和线性 HDR 图集。
     * @note timeline 仅在作者绑定序列时有效。sample 是序列原始行号，与产品帧时间无关。
     */
    struct SceneSky {
        AssetRef map_metadata, material, timeline, image_ref;
        std::uint32_t sample = 0;
        float radiance_scale = 1;
        ImageData image;
        /// @brief 已核验的原始连续区间，从本参考帧起，保留逐区间运动图、颜色和来源。
        std::vector<SceneSkyInterval> intervals;
        SceneSkyProjection projection = SceneSkyProjection::upper_hemisphere;
        std::optional<SceneSkyMaskBlend> mask_blend;
        std::optional<SceneSkyDistortion> distortion;

        /** @brief 核验图集、原辐亮度及已冻结的序列区间。 */
        bool valid() const {
            const bool upper = projection == SceneSkyProjection::upper_hemisphere && image.width == image.height;
            const bool packed = projection == SceneSkyProjection::packed_hemispheres && image.width % 2 == 0 &&
                image.width / 2 == image.height && timeline.asset_id.empty();
            const bool blend_valid = !mask_blend ||
                (timeline.asset_id.empty() && !mask_blend->color_ref.asset_id.empty() &&
                    !mask_blend->mask_ref.asset_id.empty() && mask_blend->color.dimension == ImageDimension::d2 &&
                    mask_blend->mask.dimension == ImageDimension::d2 && !mask_blend->color.srgb &&
                    mask_blend->color.width == image.width && mask_blend->color.height == image.height &&
                    !mask_blend->color.native_payload().empty() && !mask_blend->mask.native_payload().empty() &&
                    std::isfinite(mask_blend->position_width[0]) && mask_blend->position_width[0] >= 0 &&
                    mask_blend->position_width[0] <= 1 && std::isfinite(mask_blend->position_width[1]) &&
                    mask_blend->position_width[1] >= .001f && mask_blend->position_width[1] <= 1);
            const bool distortion_valid = !distortion ||
                (packed && image.width > 16 && image.height > 8 && !mask_blend &&
                    !distortion->vectors_ref.asset_id.empty() && !distortion->blend_ref.asset_id.empty() &&
                    distortion->vectors.dimension == ImageDimension::d2 &&
                    distortion->blend.dimension == ImageDimension::d2 && distortion->vectors.dxgi_format == 84 &&
                    distortion->blend.dxgi_format == 95 && !distortion->vectors.srgb && !distortion->blend.srgb &&
                    distortion->vectors.width > 16 && distortion->vectors.height > 8 &&
                    distortion->vectors.width / 2 == distortion->vectors.height &&
                    distortion->vectors.width == distortion->blend.width &&
                    distortion->vectors.height == distortion->blend.height &&
                    !distortion->vectors.native_payload().empty() && !distortion->blend.native_payload().empty() &&
                    std::ranges::all_of(distortion->sampling,
                        [](float value) {
                return std::isfinite(value);
            }) && distortion->sampling[0] > 0 &&
                    distortion->sampling[1] > 0 && distortion->sampling[1] <= 1 && distortion->sampling[3] > 0);
            return std::isfinite(radiance_scale) && radiance_scale >= 0 && !map_metadata.asset_id.empty() &&
                !material.asset_id.empty() && !image_ref.asset_id.empty() && image.dimension == ImageDimension::d2 &&
                !image.srgb && !image.native_payload().empty() && (upper || packed) &&
                (!timeline.asset_id.empty() || (!sample && intervals.empty())) && blend_valid && distortion_valid &&
                std::ranges::all_of(intervals, [](const SceneSkyInterval &value) {
                return !value.next_ref.asset_id.empty() && !value.motion_ref.asset_id.empty() &&
                    value.next_color.dimension == ImageDimension::d2 && value.motion.dimension == ImageDimension::d2 &&
                    !value.next_color.srgb && !value.motion.srgb && !value.next_color.native_payload().empty() &&
                    !value.motion.native_payload().empty() &&
                    std::ranges::all_of(value.displacement, [](float component) {
                    return std::isfinite(component);
                });
            });
        }
    };
    /** @brief 静态远景光照的线性调色。方向在原始世界空间，独立于视图曝光。 */
    struct SceneDistantLighting {
        /// @brief 0 插值、1 相加、2 相乘，其他值保留采样颜色。
        std::uint32_t operation = 3;
        float opacity = 0;
        std::array<float, 3> upper{}, lower{};
        /// @brief 两个方向的颜色和角度衰减倒数，先计算第一方向再叠加第二方向。
        std::array<std::array<float, 3>, 2> direction{}, color{};
        std::array<float, 2> inverse_falloff{};
        /// @brief 调色后仅替换世界方向 Y 小于零的样本。
        std::optional<std::array<float, 3>> lower_hemisphere;
        /// @brief 检查归档数据能否作为有限的 GPU 参数使用。
        bool valid() const {
            const auto rgb = [](const auto &values) {
                return std::ranges::all_of(values, [](float v) {
                    return std::isfinite(v);
                });
            };
            return std::isfinite(opacity) && rgb(upper) && rgb(lower) && rgb(inverse_falloff) &&
                std::ranges::all_of(direction, rgb) && std::ranges::all_of(color, rgb) &&
                (!lower_hemisphere || rgb(*lower_hemisphere));
        }
    };
    /** @brief 原始天空图层的静态球面投影，保留线性图像与已核验的来源。 */
    struct ScenePanoramaSky {
        AssetRef profile;
        /// @brief 顺序为渐变、全景颜色和混合遮罩，均使用各自的冻结资产发生项。
        std::array<AssetRef, 3> images;
        std::array<ImageData, 3> textures;
        /// @brief 全景 UV 的缩放和偏移，按 xy、zw 排列，角度来自来源空间。
        std::array<float, 4> panorama_uv{};
        /// @brief 渐变图的独立 UV 缩放与偏移，旋转前饱和。
        std::array<float, 4> gradient_uv{};
        /// @brief 静态太阳散射的线性 RGB 和原始相位参数。
        std::array<float, 4> solar_scattering{};
        /// @brief 与当前全景同一来源配置的远景调色和下半球替换。
        std::optional<SceneDistantLighting> distant_lighting;
        /// @brief 原生天空的入射方向和全景亮度倍率，独立于主灯照度。
        std::array<float, 4> direction_luminance{};
        /// @brief 从原始亮度换算到工作台场景照明单位的比例。
        float preview_radiance_scale = 0;
        /// @brief 横向先偏移再缩放。后两项为遮罩权重的缩放和偏移。
        std::array<float, 4> rotation_blend{};
    };
    /** @brief 可按相机来源坐标选择的原始天空区，顺序由格式提供方确定。 */
    struct SceneSkyRegion {
        std::uint32_t row = 0;
        /// @brief 缺省表示本区无已验证图集，0 为默认图集，其余索引依次指向备选图集。
        std::optional<std::uint32_t> atlas;
        /// @brief 各凸组的平面系数，使用点积小于等于第四个分量的原始约定。
        std::vector<std::vector<std::array<float, 4>>> groups;
    };
    /** @brief 原 World 和碰撞图共同声明可重放的环境状态。 */
    struct SceneEnvironmentOverrides {
        /// @brief 状态 1 对应的原碰撞行。其后按原状态编号递增。
        std::uint32_t first_row = 0;
        /// @brief 各可选状态的原天空图集，空值表示该状态未冻结可用图集。
        std::vector<std::optional<std::uint32_t>> sky_atlases;
    };
    /** @brief 原环境回退探针的 27 个 RGB 球谐系数和两个附加半精度字段。 */
    using SceneFallbackProbe = std::array<std::uint16_t, 29>;
    /** @brief 光照状态中已冻结的高处回退照度图及其原流来源。 */
    struct SceneSkyFallbackTextures {
        AssetRef source;
        std::uint64_t stream_key = 0;
        ImageData dc, bands;

        [[nodiscard]] bool valid() const {
            const auto image_matches =
                [](const ImageData &image, ImageDimension dimension, std::uint32_t format, std::uint32_t layers) {
                return !image.diagnostic && !image.srgb && image.dimension == dimension &&
                    image.dxgi_format == format && image.width && image.height && image.depth == 1 &&
                    image.array_layers == layers && image.mip_count == 1 && image.selected_mip == 0 &&
                    image.native_payload().size() == std::uint64_t(image.width) * image.height * layers * 4;
            };
            return !source.asset_id.empty() && stream_key && image_matches(dc, ImageDimension::d2, 26, 1) &&
                image_matches(bands, ImageDimension::d2_array, 31, 6) && dc.width == bands.width &&
                dc.height == bands.height;
        }
    };
    /** @brief 使用光照状态掩码选择的原探针行。旧布局可以只核验系数。 */
    struct SceneFallbackProbeState {
        SceneFallbackProbe coefficients{};
        std::optional<std::uint64_t> selection_mask;
        /// @brief 原照度储存尺度的二进制指数，也用于光照状态间的系数换算。
        std::optional<std::int32_t> scale_exponent;
        /// @brief 原状态声明回退纹理时记录作者门控。旧归档和没有独立门控的格式缺省。
        std::optional<bool> sky_texture_gate;
        std::optional<SceneSkyFallbackTextures> sky_textures;
    };
    /** @brief 原根视区严格包含测试使用的中心与半宽，均使用来源单位。 */
    struct SceneFallbackProbeRegion {
        Vec3 center{}, half_extent{};
        [[nodiscard]] bool valid() const {
            return std::ranges::all_of(center,
                       [](float value) {
                return std::isfinite(value);
            }) &&
                std::ranges::all_of(half_extent, [](float value) {
                return std::isfinite(value) && value > 0.f;
            });
        }
    };
    /** @brief 普通 World 根视区选择的已冻结行及作者回退标志。 */
    struct SceneFallbackProbeViewRegions {
        /// @brief 顺序与原索引一致。根视区构造时被跳过的行保存为空。
        std::vector<std::optional<SceneFallbackProbeRegion>> rows;
        bool first_on_miss = false;
    };
    /** @brief 地图 World 内联探针和实际冻结的变体／光照状态源记录。 */
    struct SceneFallbackProbes {
        SceneFallbackProbe inline_probe{};
        std::vector<SceneFallbackProbe> variants;
        std::vector<SceneFallbackProbeState> states;
        /// @brief 可显式选择的 World 光照状态上限，不含碰撞备用行限制。旧归档缺省。
        std::optional<std::uint32_t> lighting_state_limit;
        /// @brief 单一 World 根视区的源选择。未冻结时继续使用已有的独立光照输入。
        std::optional<SceneFallbackProbeViewRegions> root_view_regions;
    };
    /** @brief 所选场景配置对云入射探针辐亮度的无量纲增益。 */
    struct SceneCloudProbeGain {
        AssetRef configuration;
        float gain = 1;
        /// @brief 原配置显式给出该值。缺省时使用格式描述表中的默认值。
        bool authored = false;
        /// @brief 核验为使用唯一 World 探针的原分区。原网格作者采样关闭时保留该来源。
        std::optional<AssetRef> world_fallback_partition;
        /// @brief 沿相机主视轴评价球谐探针的原 Vision 相函数系数，缺省时按像素视线评价。
        std::optional<float> camera_phase;
    };
    /** @brief 地图光学散射使用的原 64×64×16 BC4 mip0 查表。 */
    inline bool valid_hg_phase_image(const AssetRef &source, const ImageData &image) {
        return !source.asset_id.empty() && image.dimension == ImageDimension::d3 && !image.srgb &&
            image.dxgi_format == 80 && image.width == 64 && image.height == 64 && image.depth == 16 &&
            image.array_layers == 1 && image.mip_count == 1 && image.selected_mip == 0 &&
            image.native_payload().size() == (64 / 4) * (64 / 4) * 16 * 8;
    }
    /** @brief 水体使用的原始纹理及冻结来源。 */
    struct SceneWaterImage {
        AssetRef source;
        ImageData image;

        /// @brief 单纹素水面代码图的线性 UNORM 红通道，保留原图字节。
        std::optional<std::uint8_t> constant_red() const {
            const auto &bytes = image.native_payload();
            if (image.width != 1 || image.height != 1 || image.depth != 1 || image.array_layers != 1 ||
                image.mip_count != 1 || image.selected_mip != 0 || bytes.size() != 4) {
                return std::nullopt;
            }
            const auto red = bytes.front();
            if ((image.dimension == ImageDimension::d2_array && image.dxgi_format == 28 && !image.srgb) ||
                (image.dimension == ImageDimension::d2 && image.dxgi_format == 29 && image.srgb &&
                    (red == 0 || red == 255))) {
                return red;
            }
            return std::nullopt;
        }
    };
    /** @brief 水块基态的高度图层和 UNORM 数值到原始地图单位的倍率。 */
    struct SceneWaterHeight {
        std::uint32_t image = 0, layer = 0;
        float scale = 0;
    };
    /** @brief 基态流向采样使用的图像与原数组层。 */
    struct SceneWaterFlow {
        std::uint32_t image = 0, layer = 0;
        /// @brief 原帧还启用了第二流向输入。只有基态层可用时保留该声明。
        bool uses_alternate = false;
    };
    /** @brief 原水面剖面的基态平滑度与视深修正。视深使用地图来源单位。 */
    struct SceneWaterSmoothness {
        float base = 0;
        std::array<float, 4> distance_curve{};

        bool valid() const {
            return std::isfinite(base) && std::ranges::all_of(distance_curve, [](float value) {
                return std::isfinite(value);
            });
        }
    };
    /** @brief 原剖面的浅水模拟投影开关及调制输入。 */
    struct SceneWaterProjectedFoam {
        /// @brief WaterVis 图像坐标使用的地图 XY 倍率。作者关闭投影时缺失。
        std::optional<float> world_frequency;
        /// @brief 原水剖面选中的 WaterVis，来源无法冻结时缺失。
        std::optional<AssetRef> configuration;
        /// @brief WaterVis 原图像槽是否声明了图像。
        bool image_declared = false;
        /// @brief 已冻结的调制图在 SceneWaterOptics::projected_foam_masks 中的索引。
        std::optional<std::uint32_t> texture;

        bool valid() const {
            return (!world_frequency || std::isfinite(*world_frequency)) &&
                (!configuration || (world_frequency && !configuration->asset_id.empty())) &&
                (!image_declared || configuration.has_value()) && (!texture || image_declared);
        }
    };
    /** @brief 原水剖面参与近处顶点泡沫权重计算的输入。 */
    struct SceneWaterVertexFoam {
        /// @brief 分别乘以原波形响应的补值并相加的倍率与偏置。无波时只剩偏置。
        Vec2 wave_response_scale_bias{};
        /// @brief 为 true 时，当前剖面还乘以光学遮罩的补值。
        bool multiply_inverse_mask = false;
        /// @brief 为 true 时，原计算在加权前将单剖面的仿射响应限制到 [0, 1]。
        bool clamp_profile_response = false;
        /// @brief 原波峰窗口左右两段占一个完整波周期的宽度。旧归档缺失。
        std::optional<Vec2> crest_phase_widths;
        /// @brief 原泡沫基态平滑度。未核验的来源或旧归档缺失。
        std::optional<float> surface_smoothness;

        bool valid() const {
            const auto finite = [](float value) {
                return std::isfinite(value);
            };
            return std::ranges::all_of(wave_response_scale_bias, finite) &&
                (!crest_phase_widths || std::ranges::all_of(*crest_phase_widths, finite)) &&
                (!surface_smoothness || finite(*surface_smoothness));
        }
    };
    /** @brief 一个原局部泡沫图像槽的声明和已冻结图像。 */
    struct SceneWaterLocalFoamImage {
        bool declared = false;
        /// @brief 指向所属图像池的索引。声明后的加载失败保留空索引。
        std::optional<std::uint32_t> texture;
        /// @brief 空槽按原渲染器选择代码图像。即使源图未能读取也保留所选分支。
        bool code_image_selected = false;

        /** @brief 检查已选来源与已冻结图像的关系。 */
        bool valid(bool has_configuration) const {
            const bool selected = declared || code_image_selected;
            return !(declared && code_image_selected) && (!selected || has_configuration) && (!texture || selected);
        }
    };
    /** @brief 原剖面 bit 2 启用的局部动画输入。原时间和地图坐标均使用来源单位。 */
    struct SceneWaterLocalFoamMotion {
        /// @brief 原局部红色遮罩和粗方向图各自乘在地图 XY 上的频率。
        Vec2 mask_direction_frequency{};
        /// @brief 原坐标偏移、方向图 B 振幅及原水块流向参与运动的各自系数。
        float coordinate_offset_scale = 0, direction_strength = 0, tile_flow_mix = 0;
        /// @brief 原双相位速度、周期、频率与附加相位扰动频率。
        float phase_speed = 0, phase_period = 0, phase_frequency = 0, phase_variation_frequency = 0;
        /// @brief 局部红色响应及其视线驱动量的原仿射系数。
        Vec2 mask_scale_bias{}, drive_scale_bias{};
        std::optional<AssetRef> configuration;
        /// @brief 主泡沫遮罩在 projected_foam_masks 中，与浅水调制读取同一原 WaterVis 槽。
        SceneWaterLocalFoamImage animated_mask;
        /// @brief 粗方向图在 local_foam_images 中。
        SceneWaterLocalFoamImage direction;

        bool valid() const {
            const std::array scalars{coordinate_offset_scale,
                direction_strength,
                tile_flow_mix,
                phase_speed,
                phase_period,
                phase_frequency,
                phase_variation_frequency};
            const auto finite = [](float value) {
                return std::isfinite(value);
            };
            return std::ranges::all_of(scalars, finite) && std::ranges::all_of(mask_direction_frequency, finite) &&
                std::ranges::all_of(mask_scale_bias, finite) && std::ranges::all_of(drive_scale_bias, finite) &&
                (!configuration || !configuration->asset_id.empty()) &&
                animated_mask.valid(configuration.has_value()) && direction.valid(configuration.has_value());
        }
    };
    /** @brief 原水面片段 bit 6 启用的细节覆盖输入，使用主遮罩动画的采样坐标。 */
    struct SceneWaterLocalFoamDetail {
        /// @brief 原两轴采样频率，乘在局部动画的两组相位坐标上。
        Vec2 uv_scale{};
        /// @brief 边沿判定的原宽度与幂指数，以及帧淡出之后的剖面倍率。
        Vec2 edge_width_power{};
        float coverage_scale = 0;
        /// @brief 原 WaterVis 配置和局部泡沫图像池中的单张细节图。
        std::optional<AssetRef> configuration;
        SceneWaterLocalFoamImage image;
        /// @brief R 的仿射倍率、偏置及 G/A 的坡度倍率，来自原图描述符的低三个字节。
        std::optional<Vec3> red_scale_bias_slope;

        bool valid() const {
            const auto finite = [](float value) {
                return std::isfinite(value);
            };
            return std::ranges::all_of(uv_scale, finite) && std::ranges::all_of(edge_width_power, finite) &&
                finite(coverage_scale) && (!configuration || !configuration->asset_id.empty()) &&
                image.valid(configuration.has_value()) &&
                image.texture.has_value() == red_scale_bias_slope.has_value() &&
                (!red_scale_bias_slope || std::ranges::all_of(*red_scale_bias_slope, finite));
        }
    };
    /** @brief 原片段泡沫的基础覆盖和局部动画声明。旧归档可缺失整项。 */
    struct SceneWaterLocalFoam {
        bool animation_enabled = false;
        /// @brief 分别作用于水体原深度输入和基底纹理响应，然后与顶点泡沫解码值合并。
        Vec2 depth_coverage_scale_bias{}, texture_coverage_scale_bias{};
        /// @brief 原剖面 bit 3 启用时的覆盖重映射宽度。
        std::optional<float> coverage_remap_width;
        /// @brief 作者启用且原系数有效时存在，图像的来源和绑定状态独立保留。
        std::optional<SceneWaterLocalFoamMotion> motion;
        /// @brief 原剖面 bit 6 在主遮罩后启用细节覆盖。缺失表示未核验或此片段没有该分支。
        std::optional<bool> detail_coverage_enabled;
        /// @brief 已读取的细节采样参数和图像来源。旧归档可能只知道作者开关。
        std::optional<SceneWaterLocalFoamDetail> detail;

        bool valid() const {
            const auto finite = [](float value) {
                return std::isfinite(value);
            };
            return std::ranges::all_of(depth_coverage_scale_bias, finite) &&
                std::ranges::all_of(texture_coverage_scale_bias, finite) &&
                (!coverage_remap_width || finite(*coverage_remap_width)) &&
                (!motion || (animation_enabled && motion->valid())) &&
                (!detail || (detail_coverage_enabled.value_or(false) && detail->valid()));
        }
    };
    /** @brief 原剖面的泡沫表面响应，按原帧泡沫权重与基态混合。 */
    struct SceneWaterFoamResponse {
        /// @brief 未启用原色图时参与混合的线性色和反射率。
        Vec3 constant_color{};
        float constant_reflectance = 0;
        /// @brief 原色图 mip 0 的归一化纵坐标，缺失表示当前剖面不走已核验的色图分支。
        std::optional<float> texture_row;
        /// @brief 已核验的逐层调制声明。旧归档未保存该声明。
        std::optional<SceneWaterProjectedFoam> projected;
        /// @brief 已由近水面计算程序核验的原顶点参数。旧归档或未知版式可缺失。
        std::optional<SceneWaterVertexFoam> vertex;
        /// @brief 已由原片段程序核验的局部泡沫来源和混合输入。
        std::optional<SceneWaterLocalFoam> local;

        bool valid() const {
            return std::isfinite(constant_reflectance) && (!texture_row || std::isfinite(*texture_row)) &&
                (!projected || projected->valid()) && (!vertex || vertex->valid()) && (!local || local->valid()) &&
                std::ranges::all_of(constant_color, [](float channel) {
                return std::isfinite(channel);
            });
        }
    };
    /** @brief 原水面材质剖面中参与分配漫反射与镜面反射的作者输入。 */
    struct SceneWaterSurfaceResponse {
        Vec3 color{};
        float reflectance = 0;
        /// @brief 作者启用了泡沫色图输入。图像按泡沫权重混合到基态色和反射系数。
        bool textured = false;
        /// @brief 选择表实际引用的原生配置。在原布局可读时保留，即使图像数据缺失。
        std::optional<AssetRef> color_configuration;
        /// @brief 已冻结的色图在 SceneWaterOptics::surface_colors 中的索引。
        std::optional<std::uint32_t> color_texture;
        /// @brief 原泡沫色图 alpha 到泡沫反射系数的线性倍率与偏移。
        Vec2 texture_reflectance{};
        /// @brief 原平滑度及视深修正。旧归档缺少这些字段时不启用角度查表。
        std::optional<SceneWaterSmoothness> smoothness;
        /// @brief 由对应原生程序布局验证的第二组表面输入。缺失时无法从此归档确认泡沫响应。
        std::optional<SceneWaterFoamResponse> foam;

        bool valid() const {
            return std::isfinite(reflectance) &&
                std::ranges::all_of(color,
                    [](float channel) {
                return std::isfinite(channel);
            }) &&
                std::ranges::all_of(texture_reflectance,
                    [](float channel) {
                return std::isfinite(channel);
            }) &&
                (!color_configuration || !color_configuration->asset_id.empty()) &&
                (!color_texture || (textured && color_configuration)) && (!smoothness || smoothness->valid()) &&
                (!foam || (foam->valid() && foam->texture_row.has_value() == textured));
        }
    };
    /** @brief 原始水面 Gerstner 波分量。长度使用地图单位，相位使用弧度。 */
    struct SceneWaterWave {
        float wave_number = 0, amplitude = 0, angular_speed = 0, horizontal_strength = 0;
        Vec2 direction{};
        float phase = 0;

        bool valid() const {
            return std::isfinite(wave_number) && std::isfinite(amplitude) && std::isfinite(angular_speed) &&
                std::isfinite(horizontal_strength) && std::isfinite(direction[0]) && std::isfinite(direction[1]) &&
                std::isfinite(phase);
        }
    };
    /** @brief 原基态流向驱动的水面细节法线参数。坐标使用原地图单位。 */
    struct SceneWaterMovingNormal {
        /// @brief 原剖面选择的 WaterVis 来源。
        AssetRef configuration;
        /// @brief 已冻结的原法线图，索引指向 SceneWaterOptics::moving_normals。
        std::optional<std::uint32_t> texture;
        /// @brief 原世界坐标乘数、图像 UV 倍率与流速响应系数。
        float world_frequency = 0;
        Vec2 uv_scale{}, velocity_scale_bias{};
        /// @brief 原时间位移倍率、每块采样格尺度和格末端回到块 UV 的乘数。
        float speed_multiplier = 0, cell_frequency = 0, cell_uv_scale = 0;
        /// @brief 原计算限制的采样 mip 值及图像头声明的 G/A 法线编码倍率。
        float flow_mip_floor = 0, slope_scale = 0;
        /// @brief 选中 WaterVis 的原法线图槽是否声明图像。
        bool image_declared = false;

        bool valid() const {
            return !configuration.asset_id.empty() && (!texture || image_declared) &&
                std::ranges::all_of(std::array{world_frequency,
                                        uv_scale[0],
                                        uv_scale[1],
                                        velocity_scale_bias[0],
                                        velocity_scale_bias[1],
                                        speed_multiplier,
                                        cell_frequency,
                                        cell_uv_scale,
                                        flow_mip_floor,
                                        slope_scale},
                    [](float value) {
                return std::isfinite(value);
            });
        }
    };
    /** @brief 普通水面顶点程序从剖面选择的波幅响应。 */
    struct SceneWaterWaveResponse {
        /// @brief 相机淡出的起点与终点，单位为原地图单位。
        Vec2 distance{};
        /// @brief 正值乘原瓦片水深后限制垂直位移，水平位移仍沿原波方向。
        float vertical_depth_scale = 0.0f;
        /// @brief 原剖面 bit 8 使幅度另外乘光学遮罩的补值。
        bool multiply_inverse_mask = false;

        bool valid() const {
            return std::isfinite(distance[0]) && std::isfinite(distance[1]) && distance[0] >= 0.0f &&
                distance[1] > distance[0] && std::isfinite(vertical_depth_scale);
        }
    };
    /** @brief 原水面薄膜厚度的逐剖面输入。 */
    struct SceneWaterThinFilm {
        /// @brief 原遮罩或瓦片深度红通道的乘数与偏移。
        Vec2 scale_bias{};
        /// @brief 原地图 XY 到重复采样 UV 的倍率。
        float world_frequency = 0;
        /// @brief 实际选中的 WaterVis 来源和 SceneWaterOptics 中的遮罩索引。
        std::optional<AssetRef> configuration;
        std::optional<std::uint32_t> texture;
        /// @brief WaterVis 的空槽选择安装分区内的原单纹素图。
        bool code_image_selected = false;
        /// @brief 直接将仿射项应用于瓦片深度。缺省先对剖面遮罩求值，再乘瓦片深度。
        bool tile_depth_affine = false;

        /** @brief 判断原厚度仿射项是否恒为零。 */
        bool enabled() const {
            return scale_bias[0] != 0.0f || scale_bias[1] != 0.0f;
        }

        /** @brief 判断剖面已具备薄膜输入，瓦片水深和查表由场景准备另行核验。 */
        bool source_ready() const {
            return enabled() && (tile_depth_affine || texture.has_value());
        }

        /** @brief 校验系数与冻结的遮罩来源。 */
        bool valid() const {
            return std::isfinite(scale_bias[0]) && std::isfinite(scale_bias[1]) && std::isfinite(world_frequency) &&
                (!configuration || !configuration->asset_id.empty()) &&
                ((!texture && !code_image_selected) || configuration) &&
                (!tile_depth_affine || (!texture && !configuration && !code_image_selected && world_frequency == 0.0f));
        }
    };
    /** @brief 原水动态表中的光学系数及可查验的表面响应输入。 */
    struct SceneWaterOpticalProfile {
        float phase = 0;
        Vec3 scattering{}, absorption{};
        std::optional<SceneWaterSurfaceResponse> surface_response;
        /// @brief 原基态和三个距离层对共享表面数组的层坐标。保留原浮点输入。
        std::optional<std::array<float, 4>> base_surface_layers;
        /// @brief 基态和三个距离层的原纹理 alpha 仿射系数，顺序与层坐标一致。
        std::optional<std::array<Vec2, 4>> base_surface_alpha_scale_bias;
        /// @brief 原剖面顺序的波分量。空表表示作者未声明波分量，缺失表示归档或原始输入未能确认。
        std::optional<std::vector<SceneWaterWave>> waves;
        /// @brief 已查验配置声明的基态流向法线输入。
        std::optional<SceneWaterMovingNormal> moving_normal;
        /// @brief 已核验的普通视图波幅曲线及原剖面深度系数。旧归档可缺失。
        std::optional<SceneWaterWaveResponse> wave_response;
        /// @brief 只有已核验的剖面布局具有原薄膜输入。零厚度系数保留为作者关闭。
        std::optional<SceneWaterThinFilm> thin_film;

        bool valid() const {
            const auto channel = [](float x) {
                return std::isfinite(x) && x >= 0;
            };
            return std::isfinite(phase) && std::abs(phase) <= 1 && std::ranges::all_of(scattering, channel) &&
                std::ranges::all_of(absorption, channel) && (!surface_response || surface_response->valid()) &&
                (!waves || (waves->size() <= 5 && std::ranges::all_of(*waves, &SceneWaterWave::valid))) &&
                (!wave_response || (waves && !waves->empty() && wave_response->valid())) &&
                (!base_surface_layers ||
                    std::ranges::all_of(*base_surface_layers,
                        [](float layer) {
                return std::isfinite(layer);
            })) &&
                (!base_surface_alpha_scale_bias ||
                    (base_surface_layers &&
                        std::ranges::all_of(*base_surface_alpha_scale_bias,
                            [](const Vec2 &band) {
                return std::isfinite(band[0]) && std::isfinite(band[1]);
            }))) &&
                (!moving_normal || moving_normal->valid()) && (!thin_film || thin_film->valid());
        }
    };
    /** @brief 作者的水光学层。索引分别指向同一批次的 profile 表和原遮罩资源。 */
    struct SceneWaterOpticalLayer {
        std::uint32_t profile = 0, mask = 0, layer = 0;
    };
    /** @brief 普通水面帧的原基态表面数组或提供方已核验的空 World 槽代码图。 */
    struct SceneWaterBaseSurface {
        bool declared = false;
        /// @brief 原二维数组或代码图像在 mip 0 的完整来源和载荷。
        std::optional<SceneWaterImage> texture;
        /// @brief 所选来源无法读取时保存源诊断。
        std::optional<DataDiagnostic> diagnostic;
        /// @brief 原空 World 槽由片段参数绑定器选中代码图像。
        bool code_image_selected = false;

        /// @brief 检查原基态数组保留供片段采样的 mip 0 全部层。
        static bool valid_image(const SceneWaterImage &texture) {
            const auto &image = texture.image;
            return !texture.source.asset_id.empty() && image.dimension == ImageDimension::d2_array &&
                image.width != 0 && image.height != 0 && image.depth == 1 && image.array_layers != 0 &&
                image.selected_mip == 0 && image.mip_count != 0 && !image.native_payload().empty();
        }

        /** @brief 检查已核验的空槽代码图像为单层单纹素的 RGBA8 资源。 */
        static bool valid_code_image(const SceneWaterImage &texture) {
            const auto &image = texture.image;
            return !texture.source.asset_id.empty() && image.dimension == ImageDimension::d2 && image.width == 1 &&
                image.height == 1 && image.depth == 1 && image.array_layers == 1 && image.selected_mip == 0 &&
                (image.dxgi_format == 28 || image.dxgi_format == 29) && image.native_payload().size() == 4;
        }

        bool valid() const {
            if (declared && code_image_selected) {
                return false;
            }
            const bool selected = declared || code_image_selected;
            return texture ? selected && !diagnostic && (declared ? valid_image(*texture) : valid_code_image(*texture))
                           : selected == diagnostic.has_value();
        }
    };
    /** @brief 以地图原坐标投影的静态日光遮挡深度。四叉树使用已解释的叶片参数和同一逆深度域。 */
    struct SceneProjectedSunDepth {
        AssetRef source;
        std::array<std::array<float, 4>, 3> projection{};
        std::uint32_t extent = 0, tile_extent = 0;
        /// @brief 连续二维瓦片根表。每瓦片最多四个树头，索引 0 表示缺失。
        std::vector<std::array<std::uint32_t, 4>> tiles;
        /// @brief 树头保存首节点索引、深度缩放和偏移。节点保存四个子索引、常量叶或平面叶。
        std::vector<std::array<std::uint32_t, 4>> nodes;
        /// @brief 已替换根项的实际分区来源。未取得原运行状态的候选不进入集合。
        std::vector<AssetRef> streaming_sources;
        std::uint32_t streamed_roots = 0;
    };

    /** @brief 来自源地图的动态照明表和各水瓦片使用的源遮罩。 */
    struct SceneWaterOptics {
        AssetRef source;
        std::vector<SceneWaterOpticalProfile> profiles;
        std::vector<SceneWaterImage> masks;
        /// @brief 水块 UV 的缩放和偏移，应用于翻转 Y 后的坐标。
        Vec2 mask_uv{1, 0};
        /// @brief 原水面剖面引用的线性或颜色空间已识别的二维颜色图。
        std::vector<SceneWaterImage> surface_colors;
        /// @brief 原水面反射中的二维线性能量查表，R/G 与 B/A 属于不同输入。
        std::optional<SceneWaterImage> environment_brdf;
        /// @brief 原方向光散射的三维相函数表，原始存储为线性 BC4。
        std::optional<SceneWaterImage> hg_phase;
        /// @brief 原方向流使用的线性二维法线图及 mip 后缀。
        std::vector<SceneWaterImage> moving_normals;
        /// @brief 浅水投影调制与局部动画共用的原 WaterVis 主遮罩，保留原 mip 链。
        std::vector<SceneWaterImage> projected_foam_masks;
        /// @brief 局部泡沫的原粗方向及细节图，保留从最高可读原级别开始的连续 mip。
        std::vector<SceneWaterImage> local_foam_images;
        /// @brief 局部泡沫使用的帧相位图，只有已核验原绑定时才冻结 mip 0。
        std::optional<SceneWaterImage> local_foam_phase;
        /// @brief 缺失表示旧快照。当前 World 的空槽保留独立声明状态。
        std::optional<SceneWaterBaseSurface> base_surface;
        /// @brief WaterVis 薄膜剖面遮罩及原 t36 查表。遮罩保留原连续 mip，查表仅用第零级。
        std::vector<SceneWaterImage> thin_film_masks;
        std::optional<SceneWaterImage> thin_film_lut;
        /// @brief 水面按主光中心半角着色时，原常量缓冲发布的平滑度倍率。
        std::optional<float> center_half_smoothness_scale;
        /// @brief 与原方向光对齐的静态遮挡深度，保留到离屏和桌面帧共同使用。
        std::optional<SceneProjectedSunDepth> static_sun_depth;

        /// @brief 检查原相位图可直接作为线性二维纹理采样。
        static bool valid_local_foam_phase(const SceneWaterImage &texture) {
            const auto &image = texture.image;
            return !texture.source.asset_id.empty() && image.dimension == ImageDimension::d2 && !image.srgb &&
                image.width != 0 && image.height != 0 && image.depth == 1 && image.array_layers == 1 &&
                image.selected_mip == 0 && image.mip_count != 0 && !image.native_payload().empty();
        }

        /// @brief 检查当前光学剖面是否声明局部泡沫动画。
        bool uses_local_foam_phase() const {
            return std::ranges::any_of(profiles, [](const SceneWaterOpticalProfile &profile) {
                return profile.surface_response && profile.surface_response->foam &&
                    profile.surface_response->foam->local && profile.surface_response->foam->local->animation_enabled;
            });
        }
    };
    /** @brief 原瓦片水深图及其红通道转换。 */
    struct SceneWaterTileDepth {
        /// @brief 指向 SceneWater::depth_maps 的索引。仅在来源已冻结时有效。
        std::optional<std::uint32_t> image;
        /// @brief 纹理数组的原层号，代码图使用唯一的第零层。
        std::uint32_t layer = 0;
        /// @brief 把线性红通道转换为原水面程序深度值的乘数与偏移。
        Vec2 scale_bias{1, 0};
        /// @brief 原选择器走安装内代码图路径。
        bool code_image = false;
        /// @brief 图像或选层无法冻结的内容原因。
        std::optional<DataDiagnostic> diagnostic;
    };
    /** @brief 水块引用的原岸线线段表区间。 */
    struct SceneWaterShoreRange {
        std::uint32_t first = 0, count = 0;
    };
    /** @brief 原水面的岸线距离衰减，线段和区间均采用原地图单位。 */
    struct SceneWaterWaveShore {
        /// @brief 波幅从零恢复到全幅的起止岸线距离。
        Vec2 fade_distance{};
        /// @brief 每行按 x0、y0、x1、y1 保存原地图平面内的线段端点。
        std::vector<std::array<float, 4>> segments;
    };
    /** @brief 水面基态在地图坐标中的一个有覆盖纹理的水块。 */
    struct SceneWaterTile {
        /// @brief 水块在原始地图单位下的 XY 最小角与 Z 偏移。
        std::array<float, 3> origin{};
        std::uint32_t mask = 0, layer = 0;
        std::optional<SceneWaterHeight> height;
        /// @brief 按原生表顺序的光学层，空表示当前水块只准备覆盖和高度。
        std::vector<SceneWaterOpticalLayer> optical_layers;
        /// @brief 普通近网格的默认波幅过渡区间，距离以原地图单位计。
        std::optional<Vec2> wave_fade_distance;
        /// @brief 原水块基态流向采样输入，缺失表示未准备到该输入。
        std::optional<SceneWaterFlow> flow;
        /// @brief 原片段水深输入。顶点使用同一来源时也从此项取值，旧归档可缺失。
        std::optional<SceneWaterTileDepth> depth;
        /// @brief 顶点使用独立原水深时保留其来源与解码参数。若已声明且读取失败，诊断随原项保留。
        std::optional<SceneWaterTileDepth> wave_depth;
        /// @brief 该水块用来计算波幅衰减的原岸线线段区间。
        std::optional<SceneWaterShoreRange> wave_shore;
        /// @brief 薄膜厚度消费的第二路原水深图与解码系数。
        std::optional<SceneWaterTileDepth> thin_film_depth;
    };
    /** @brief 由原始水体的覆盖与高度确定的静态参考数据。 */
    struct SceneWater {
        AssetRef source;
        /// @brief 正方形水块的边长，单位同原始地图坐标。
        float tile_size = 0;
        std::vector<SceneWaterImage> masks;
        std::vector<SceneWaterTile> tiles;
        std::vector<SceneWaterImage> height_maps;
        /// @brief 高度纹理的 UV 缩放与偏移，应用于翻转 Y 后的块内坐标。
        std::array<float, 2> height_uv{1, 0};
        std::optional<SceneWaterOptics> optics;
        /// @brief 水块流向引用的原线性 BC5 或源代码纹理。
        std::vector<SceneWaterImage> flow_maps;
        /// @brief 原 RG 流向值到地图流速的作者倍率，使用原渲染器的默认系数。
        std::optional<float> flow_velocity_scale;
        /// @brief WaterSystem 的原方形纹理基准尺寸，用于流向 mip 与基态高度求差。零表示旧快照缺失。
        std::uint32_t texture_extent = 0;
        /// @brief 普通视图原移动法线的淡出起止距离，单位同地图坐标。
        std::optional<Vec2> moving_normal_distance;
        /// @brief 水深图的原生 mip 链及冻结来源，供瓦片深度索引引用。
        std::vector<SceneWaterImage> depth_maps;
        /// @brief 原 WaterSystem 岸线表及普通视图默认衰减距离。
        std::optional<SceneWaterWaveShore> wave_shore;

        /** @brief 检查归档中的岸线输入及各水块引用仍可供顶点计算使用。 */
        bool valid_wave_shore() const {
            if (wave_shore) {
                const auto &[distance, segments] = *wave_shore;
                if (!std::isfinite(distance[0]) || !std::isfinite(distance[1]) || distance[0] < 0 ||
                    distance[1] <= distance[0] || segments.empty() || segments.size() > UINT32_MAX ||
                    !std::ranges::all_of(segments, [](const auto &segment) {
                    return std::ranges::all_of(segment, [](float coordinate) {
                        return std::isfinite(coordinate);
                    });
                })) {
                    return false;
                }
            }
            return std::ranges::all_of(tiles, [&](const SceneWaterTile &tile) {
                return !tile.wave_shore ||
                    (wave_shore && tile.wave_shore->count != 0 &&
                        std::uint64_t(tile.wave_shore->first) + tile.wave_shore->count <= wave_shore->segments.size());
            });
        }

        /** @brief 检查瓦片水深保留完整原二维 mip 及可读载荷。 */
        static bool valid_depth_image(const ImageData &image) {
            return (image.dimension == ImageDimension::d2 || image.dimension == ImageDimension::d2_array) &&
                image.depth == 1 && image.array_layers != 0 && image.selected_mip == 0 && image.mip_count != 0 &&
                image.native_mips().size() == image.mip_count && !image.native_payload().empty();
        }

        /** @brief 校验瓦片水深层号、系数及代码图选择。 */
        bool valid_tile_depth(const SceneWaterTileDepth &depth) const {
            if (!depth.image) {
                return depth.diagnostic && !depth.diagnostic->code.empty();
            }
            if (depth.diagnostic || *depth.image >= depth_maps.size() || !std::isfinite(depth.scale_bias[0]) ||
                !std::isfinite(depth.scale_bias[1])) {
                return false;
            }
            const auto &texture = depth_maps[*depth.image];
            return !texture.source.asset_id.empty() && depth.layer < texture.image.array_layers &&
                (depth.code_image ? texture.constant_red() == 0 : valid_depth_image(texture.image));
        }

        /** @brief 水面反射使用原 64×64 线性 RGBA8 或 RGBA16F 单 mip。 */
        static bool valid_environment_brdf(const SceneWaterImage &texture) {
            const auto &image = texture.image;
            const auto texel_bytes = image.dxgi_format == 28 ? 4u : image.dxgi_format == 10 ? 8u : 0u;
            return !texture.source.asset_id.empty() && image.dimension == ImageDimension::d2 && !image.srgb &&
                image.width == 64 && image.height == 64 && image.depth == 1 && image.array_layers == 1 &&
                image.mip_count == 1 && image.selected_mip == 0 && texel_bytes &&
                image.native_payload().size() == 64 * 64 * texel_bytes;
        }

        /** @brief 确认薄膜查表保留原 64×64 BC7 sRGB 第零级。 */
        static bool valid_thin_film_lut(const SceneWaterImage &texture) {
            const auto &image = texture.image;
            return !texture.source.asset_id.empty() && image.dimension == ImageDimension::d2 && image.srgb &&
                image.width == 64 && image.height == 64 && image.depth == 1 && image.array_layers == 1 &&
                image.dxgi_format == 99 && image.mip_count == 7 && image.selected_mip == 0 &&
                image.native_payload().size() == 4096;
        }

        /** @brief 方向散射表必须保留原 64×64×16 BC4 mip0 及其物理来源。 */
        static bool valid_hg_phase(const SceneWaterImage &texture) {
            return valid_hg_phase_image(texture.source, texture.image);
        }

        /** @brief 水流细节图必须保留线性 G/A 通道及原二维 mip 载荷。 */
        static bool valid_moving_normal(const SceneWaterImage &texture) {
            const auto &image = texture.image;
            const auto first = image.selected_mip;
            const auto &mips = image.native_mips();
            return !texture.source.asset_id.empty() && !image.srgb && image.dimension == ImageDimension::d2 && first &&
                *first < image.mip_count && mips.size() == image.mip_count - *first && mips.front().level == *first &&
                !image.native_payload().empty() &&
                (image.dxgi_format == 28 || image.dxgi_format == 77 || image.dxgi_format == 98);
        }

        /** @brief 浅水投影使用隐式 LOD，校验留存的原二维 mip 链及来源。 */
        static bool valid_projected_foam_mask(const SceneWaterImage &texture) {
            const auto &image = texture.image;
            return !texture.source.asset_id.empty() && image.dimension == ImageDimension::d2 &&
                image.selected_mip == 0 && image.mip_count != 0 && image.native_mips().size() == image.mip_count &&
                !image.native_payload().empty();
        }

        /** @brief 检查供局部泡沫和薄膜隐式 LOD 采样的二维图像及连续原 mip。 */
        static bool valid_local_foam_image(const SceneWaterImage &texture) {
            const auto &image = texture.image;
            const auto first = image.selected_mip;
            const auto &mips = image.native_mips();
            return !texture.source.asset_id.empty() && image.dimension == ImageDimension::d2 && first &&
                *first < image.mip_count && mips.size() == image.mip_count - *first && mips.front().level == *first &&
                !image.native_payload().empty();
        }

        /** @brief 校验使用中的光学层索引、UV 与原始数据来源。 */
        bool valid_optics() const {
            return std::ranges::all_of(tiles,
                       [&](const SceneWaterTile &tile) {
                const auto &fade = tile.wave_fade_distance;
                return (!fade ||
                           (std::isfinite((*fade)[0]) && std::isfinite((*fade)[1]) && (*fade)[0] >= 0 &&
                               (*fade)[1] > (*fade)[0] && !tile.optical_layers.empty())) &&
                    tile.optical_layers.size() <= 8 &&
                    std::ranges::all_of(tile.optical_layers, [&](const SceneWaterOpticalLayer &layer) {
                    if (!optics || layer.profile >= optics->profiles.size() || layer.mask >= optics->masks.size()) {
                        return false;
                    }
                    const auto &mask = optics->masks[layer.mask];
                    const bool native_bc4 = mask.image.dxgi_format == 80 && !mask.image.srgb &&
                        mask.image.selected_mip && !mask.image.native_payload().empty();
                    return optics->profiles[layer.profile].valid() && !mask.source.asset_id.empty() &&
                        (native_bc4 || mask.constant_red()) && layer.layer < mask.image.array_layers;
                });
            }) &&
                (!optics ||
                    (!optics->source.asset_id.empty() && !optics->profiles.empty() && !optics->masks.empty() &&
                        std::ranges::all_of(optics->profiles,
                            [&](const SceneWaterOpticalProfile &profile) {
                const auto &surface = profile.surface_response;
                const auto &normal = profile.moving_normal;
                const auto *local = surface && surface->foam && surface->foam->local ? &*surface->foam->local : nullptr;
                const auto *motion = local && local->motion ? &*local->motion : nullptr;
                const auto *detail = local && local->detail ? &*local->detail : nullptr;
                return (!surface || !surface->color_texture ||
                           *surface->color_texture < optics->surface_colors.size()) &&
                    (!surface || !surface->foam || !surface->foam->projected || !surface->foam->projected->texture ||
                        *surface->foam->projected->texture < optics->projected_foam_masks.size()) &&
                    (!motion ||
                        ((!motion->animated_mask.texture ||
                             *motion->animated_mask.texture < optics->projected_foam_masks.size()) &&
                            (!motion->direction.texture ||
                                *motion->direction.texture < optics->local_foam_images.size()))) &&
                    (!detail || !detail->image.texture || *detail->image.texture < optics->local_foam_images.size()) &&
                    (!normal || !normal->texture || *normal->texture < optics->moving_normals.size()) &&
                    (!profile.thin_film || !profile.thin_film->texture ||
                        *profile.thin_film->texture < optics->thin_film_masks.size());
            }) &&
                        std::ranges::all_of(optics->surface_colors,
                            [](const SceneWaterImage &texture) {
                return !texture.source.asset_id.empty() && texture.image.selected_mip &&
                    texture.image.dimension == ImageDimension::d2 && !texture.image.native_payload().empty();
            }) && std::ranges::all_of(optics->moving_normals, valid_moving_normal) &&
                        std::ranges::all_of(optics->projected_foam_masks, valid_projected_foam_mask) &&
                        std::ranges::all_of(optics->local_foam_images, valid_local_foam_image) &&
                        std::ranges::all_of(optics->thin_film_masks, valid_local_foam_image) &&
                        (!optics->local_foam_phase ||
                            SceneWaterOptics::valid_local_foam_phase(*optics->local_foam_phase)) &&
                        (!optics->base_surface || optics->base_surface->valid()) &&
                        (!optics->center_half_smoothness_scale ||
                            (std::isfinite(*optics->center_half_smoothness_scale) &&
                                *optics->center_half_smoothness_scale >= 0.0f)) &&
                        (!optics->environment_brdf || valid_environment_brdf(*optics->environment_brdf)) &&
                        (!optics->thin_film_lut || valid_thin_film_lut(*optics->thin_film_lut)) &&
                        (!optics->hg_phase || valid_hg_phase(*optics->hg_phase)) && std::isfinite(optics->mask_uv[0]) &&
                        std::isfinite(optics->mask_uv[1]) && std::ranges::any_of(tiles, [](const SceneWaterTile &tile) {
                return !tile.optical_layers.empty();
            })));
        }
    };
    /** @brief 原始方向光的圆盘尺寸及直接镜面响应。 */
    struct SceneDirectionalDisk {
        /// @brief 光源圆盘的角半径，单位为弧度。
        float angular_radius = 0;
        /// @brief 作者给出的直接镜面响应倍率。
        float specular_scale = 1;

        bool operator==(const SceneDirectionalDisk &) const = default;

        /** @brief 校验进入着色程序的有限角度和镜面倍率。 */
        bool valid() const {
            return std::isfinite(angular_radius) && angular_radius >= 0 &&
                angular_radius <= std::numbers::pi_v<float> && std::isfinite(specular_scale) && specular_scale >= 0;
        }
    };

    /** @brief 原始场景记录确定的静态主方向光。 */
    struct SceneDirectionalLight {
        AssetRef source;
        /// @brief 对应同一光照值的原始场景记录 ID。
        std::vector<std::uint16_t> record_ids;
        /// @brief 原始世界空间中从表面朝向光源的单位方向。
        std::array<float, 3> direction{};
        /// @brief 线性 RGB 与源强度，使用实际帧倍率之前的原始值。
        std::array<float, 3> linear_rgb{};
        float intensity = 0;
        /// @brief 原始强度进入工作台相对辐亮度的倍率。场景快照同时保留未缩放的原始强度。
        float preview_radiance_scale = 1;
        /// @brief 原始格式已核验的圆盘参数，未提供时保留既有方向光行为。
        std::optional<SceneDirectionalDisk> disk;

        /// @brief 校验冻结来源、原始记录身份和可送入渲染的线性光照值。
        bool valid() const {
            const auto length = std::hypot(direction[0], direction[1], direction[2]);
            return !source.asset_id.empty() && !record_ids.empty() && std::isfinite(length) &&
                std::abs(length - 1.0f) <= 0.01f && std::isfinite(intensity) && intensity >= 0 &&
                std::isfinite(preview_radiance_scale) && preview_radiance_scale > 0 && (!disk || disk->valid()) &&
                std::ranges::all_of(linear_rgb, [&](float channel) {
                return std::isfinite(channel) && channel >= 0 &&
                    std::isfinite(channel * (intensity * preview_radiance_scale));
            });
        }
    };
    /** @brief 单个普通碰撞环境行的原始方向光选择。零选择器表示作者关闭。 */
    struct SceneDirectionalLightSelection {
        std::uint16_t selector = 0;
        /// @brief 非零选择器无法冻结对应灯值时保持空并报告原因。
        std::optional<SceneDirectionalLight> light;
        /// @brief 原环境行声明的太阳角直径，单位为度。旧归档或未核验的来源可缺失。
        std::optional<float> sun_angular_diameter_degrees;
        /// @brief 原太阳直射水面平滑度倍率，包含已核验的光源模式选择。
        std::optional<float> water_sun_smoothness_scale;
    };
    /** @brief 与普通环境区域共用原始相机选择的静态方向光数据。 */
    struct SceneDirectionalLighting {
        AssetRef collision;
        /// @brief 按原始环境行号排列，首项为未命中凸区时的默认行。
        std::vector<SceneDirectionalLightSelection> rows;
    };
    /** @brief 带有限光源宽度的静态距离衰减。长度均使用地图来源单位。 */
    struct SceneLocalLightSoftDistance {
        float width = 0, near_offset = 0;
        /// @brief 调整原始强度和线性颜色之后的比例，进入材质前保持线性值。
        float radiance_scale = 0;
        /// @brief 来源的镜头距离过渡。负起点表示按反向距离选择。
        float camera_fade_start = 0, camera_fade_length = 0;
        /// @brief 原始空间中用于视图筛选的影响盒，与光源中心和半径独立。
        std::array<float, 3> center{}, half_extent{};
        /// @brief 初始开关来源，未受控时为 0xffff。
        std::uint16_t state_index = 0xffff;
        bool enabled = true;
        /// @brief 锥权重参与径向窗口，采用未偏移的方向。
        bool radial_cone = false;
        /// @brief 灯空间纵轴。正近距从光源中心沿照射方向量起，零表示无局部投影请求。
        std::array<float, 3> shadow_up{};
        float shadow_near = 0;
        /// @brief 归一化的搜索范围和逆深度比较偏置，宽核沿线段分别求长短轴。
        float shadow_filter = 0, shadow_bias = 0;
        bool wide_filter = false;
        /// @brief 来源允许此灯向参与介质注入散射，独立于表面受光和投影请求。
        bool volume_scattering = false;
    };
    /** @brief 地图局部灯的相机距离渐入、渐出端点，使用地图来源单位。 */
    struct SceneLocalLightCameraWindow {
        float fade_in_start = 0, fade_in_end = 0;
        float fade_out_start = 0, fade_out_end = 0;
        /// @brief 原渐出基准为负时，渐出以负相机距离求值。
        bool reverse_fade_out = false;

        /** @brief 检查用于平滑插值的有限端点和跨度。 */
        bool valid() const {
            const float fade_in_span = fade_in_end - fade_in_start;
            const float fade_out_span = fade_out_end - fade_out_start;
            return std::isfinite(fade_in_span) && std::isfinite(fade_out_span) && fade_out_span >= 0;
        }
    };
    /** @brief 发光线段的原始宽度、带符号近距偏移及线性光色归一化比例。 */
    struct SceneLocalLightFiniteSegment {
        /// @brief 宽度与偏移均使用地图来源单位。
        float width = 0, near_offset = 0;
        float radiance_scale = 0;

        /// @brief 未施加运行时覆盖时的有效光泽倍率，以及来源是否使用八位归一化上传。
        float gloss_scale = 1;
        bool quantized_gloss = false;
        /** @brief 核验由原灯行产生的有限尺寸及光色比例。 */
        bool valid() const {
            return std::isfinite(width) && width > 0 && std::isfinite(near_offset) && std::isfinite(radiance_scale) &&
                radiance_scale > 0 && gloss_scale >= 0 && gloss_scale <= 1;
        }
    };
    /** @brief 静态地图局部灯的原始位置、几何衰减与线性颜色。 */
    struct SceneSpotLight {
        /// @brief 原始 ComMap 记录 ID，与实际记录顺序无关。
        std::uint16_t record_id = 0;
        /// @brief 原始地图坐标中的中心、朝向灯的单位方向及发光线段半轴。
        Vec3 position{}, direction{}, segment{};
        Vec3 linear_rgb{};
        float intensity = 0;
        /// @brief 半径和锥轴偏移使用原始地图单位。衰减范围为半径的比例。
        float radius = 0, fade_fraction = 0, cone_axis_offset = 0;
        float cone_scale = 0, cone_bias = 0;
        /// @brief 活动时使用带宽度的距离衰减。此模式下零锥角比例表示全向灯。
        std::optional<SceneLocalLightSoftDistance> soft_distance;
        /// @brief 局部灯的原始双段相机距离衰减，随当前视图相机求值。
        std::optional<SceneLocalLightCameraWindow> camera_window;
        /// @brief 由材质法线求代表方向及投影照度的有限宽线段灯。
        std::optional<SceneLocalLightFiniteSegment> finite_segment;

        /** @brief 返回原始光色与强度乘积之后应用的线性比例。 */
        float radiance_scale() const {
            if (finite_segment) {
                return finite_segment->radiance_scale;
            }
            return soft_distance ? soft_distance->radiance_scale : 1.0f;
        }

        /** @brief 核验源读取与归档交付给帧的静态解析值。 */
        bool valid() const {
            const auto finite = [](const Vec3 &values) {
                return std::ranges::all_of(values, [](float v) {
                    return std::isfinite(v);
                });
            };
            const auto direction_length = std::hypot(direction[0], direction[1], direction[2]);
            const bool has_cone = cone_scale > 0;
            const float linear_scale = radiance_scale();
            const bool valid_falloff = soft_distance
                ? std::isfinite(soft_distance->width) && soft_distance->width > 0 &&
                    std::isfinite(soft_distance->near_offset) && soft_distance->near_offset >= 0 &&
                    std::isfinite(soft_distance->radiance_scale) && soft_distance->radiance_scale > 0 &&
                    finite(soft_distance->shadow_up) && std::isfinite(soft_distance->shadow_near) &&
                    soft_distance->shadow_near >= 0 && std::isfinite(soft_distance->shadow_filter) &&
                    soft_distance->shadow_filter >= 0 && std::isfinite(soft_distance->shadow_bias) &&
                    finite(soft_distance->center) && finite(soft_distance->half_extent) &&
                    std::ranges::min(soft_distance->half_extent) >= 0 && fade_fraction > 0 && fade_fraction <= 1 &&
                    std::isfinite(1.0f / fade_fraction) && std::isfinite(soft_distance->camera_fade_start) &&
                    std::isfinite(soft_distance->camera_fade_length) &&
                    std::isfinite(soft_distance->camera_fade_start + soft_distance->camera_fade_length)
                : std::isfinite(fade_fraction) && fade_fraction > 0 && fade_fraction <= 1;
            return record_id && finite(position) && finite(segment) && finite(direction) &&
                (has_cone ? std::abs(direction_length - 1.0f) <= 0.01f : soft_distance && cone_scale == 0) &&
                std::isfinite(radius) && radius > 0 && valid_falloff && std::isfinite(cone_axis_offset) &&
                std::isfinite(cone_scale) && std::isfinite(cone_bias) && std::isfinite(intensity) && intensity >= 0 &&
                (!camera_window || camera_window->valid()) &&
                (!finite_segment || (!soft_distance && finite_segment->valid())) &&
                std::ranges::all_of(linear_rgb, [&](float channel) {
                return channel >= 0 && std::isfinite((channel * intensity) * linear_scale);
            });
        }
    };
    /** @brief 点状聚光灯的源角度响应。轴沿受光点指向发光点。 */
    struct ScenePointLightCone {
        Vec3 direction{};
        float scale = 0, bias = 0;
    };

    /** @brief 有方向性的原始光型在场景光型表中的取样位置和世界空间方位基。 */
    struct SceneLightProfileBinding {
        std::uint32_t layer = 0;
        Vec3 azimuth_reference{}, azimuth_tangent{};

        bool valid() const {
            const auto unit = [](const Vec3 &axis) {
                const auto length = std::hypot(axis[0], axis[1], axis[2]);
                return std::isfinite(length) && std::abs(length - 1.0f) <= 0.01f;
            };
            return unit(azimuth_reference) && unit(azimuth_tangent);
        }
    };
    /** @brief 原始定向光型图像，R16F 单平面按方位角和极角余弦索引。 */
    struct SceneLightProfile {
        static constexpr std::uint32_t side = 128;
        AssetRef source;
        ImageData image;

        bool valid() const {
            return !source.asset_id.empty() && image.width == side && image.height == side && image.dxgi_format == 54 &&
                image.dimension == ImageDimension::d2 && image.depth == 1 && image.array_layers == 1 && !image.srgb &&
                image.selected_mip == 0 && image.native_payload().size() == side * side * 2;
        }
    };
    /** @brief 地图原始点光源的静态直接照明输入，距离使用场景来源单位。 */
    struct ScenePointLight {
        AssetRef source;
        /// @brief 灯光对象在已解码来源内的偏移，与放置顺序无关。
        std::uint64_t source_offset = 0;
        Vec3 position{}, linear_rgb{};
        /// @brief 作者流明换算后的坎德拉、源衰减半径和工作台曝光尺度。
        float intensity = 0, radius = 0, preview_radiance_scale = 1;
        /// @brief 原始全向点灯为空。点状聚光保留局部角度响应。
        std::optional<ScenePointLightCone> cone;
        /// @brief 缺省为均匀光型。含光型时使用方向基和原始表层。
        std::optional<SceneLightProfileBinding> profile;

        /** @brief 核验来源、距离和入帧后的有限线性色值。 */
        bool valid() const {
            if (cone) {
                const auto &direction = cone->direction;
                const auto length = std::hypot(direction[0], direction[1], direction[2]);
                if (!std::isfinite(length) || std::abs(length - 1.0f) > 0.01f || !std::isfinite(cone->scale) ||
                    cone->scale <= 0 || !std::isfinite(cone->bias)) {
                    return false;
                }
            }
            if (profile && (!cone || !profile->valid())) {
                return false;
            }
            return !source.asset_id.empty() && source_offset && std::isfinite(radius) && radius > 0 &&
                std::isfinite(intensity) && intensity > 0 && std::isfinite(preview_radiance_scale) &&
                preview_radiance_scale > 0 &&
                std::ranges::all_of(position,
                    [](float coordinate) {
                return std::isfinite(coordinate);
            }) &&
                std::ranges::all_of(linear_rgb, [&](float channel) {
                return channel >= 0 && std::isfinite(channel * (intensity * preview_radiance_scale));
            });
        }
    };

    /** @brief 有面积的静态聚光灯。发光面和锥体使用独立的原始起点。 */
    struct SceneAreaSpotLight {
        AssetRef source;
        /// @brief 灯光对象在解码来源内的字节偏移，原始发光面中心与两条半轴均为场景空间值。
        std::uint64_t source_offset = 0;
        Vec3 position{}, half_tangent{}, half_bitangent{};
        Vec3 cone_origin{}, linear_rgb{};
        ScenePointLightCone cone;
        /// @brief 单位发光面积的线性强度、源空间衰减半径与工作台预览曝光系数。
        float radiance = 0, radius = 0, preview_radiance_scale = 1;
        /// @brief 原始光源分别启用漫反射和镜面直接响应。旧归档保留两项同时启用的行为。
        bool diffuse = true, specular = true;

        /** @brief 核验发光面、锥体与有限线性色值。 */
        bool valid() const {
            const auto finite = [](const Vec3 &value) {
                return std::ranges::all_of(value, [](float component) {
                    return std::isfinite(component);
                });
            };
            const auto length = [](const Vec3 &value) {
                return std::hypot(value[0], value[1], value[2]);
            };
            const Vec3 plane_normal{half_tangent[1] * half_bitangent[2] - half_tangent[2] * half_bitangent[1],
                half_tangent[2] * half_bitangent[0] - half_tangent[0] * half_bitangent[2],
                half_tangent[0] * half_bitangent[1] - half_tangent[1] * half_bitangent[0]};
            const auto area = length(plane_normal);
            const auto axis_length = length(cone.direction);
            return !source.asset_id.empty() && source_offset && (diffuse || specular) && finite(position) &&
                finite(cone_origin) && std::isfinite(area) && area > 0 && std::isfinite(axis_length) &&
                std::abs(axis_length - 1.0f) <= 0.01f && std::isfinite(cone.scale) && cone.scale > 0 &&
                std::isfinite(cone.bias) && std::isfinite(radius) && radius > 0 && std::isfinite(radiance) &&
                radiance > 0 && std::isfinite(preview_radiance_scale) && preview_radiance_scale > 0 &&
                std::ranges::all_of(linear_rgb, [&](float channel) {
                return channel >= 0 && std::isfinite(channel * (radiance * preview_radiance_scale));
            });
        }
    };

    /** @brief 原始单面矩形发光面。半轴遵循光源的边序，辐亮度为单位发光面积的线性强度。 */
    struct SceneRectangularLight {
        AssetRef source;
        /// @brief 灯光对象在解码资源内的字节偏移。
        std::uint64_t source_offset = 0;
        Vec3 position{}, half_tangent{}, half_bitangent{}, linear_rgb{};
        /// @brief 发光面强度、源单位衰减半径、工作台曝光系数。
        float radiance = 0, radius = 0, preview_radiance_scale = 1;
        bool diffuse = true, specular = true;

        /** @brief 核验位置、非共线半轴及有效光度。 */
        bool valid() const {
            const Vec3 plane{half_tangent[1] * half_bitangent[2] - half_tangent[2] * half_bitangent[1],
                half_tangent[2] * half_bitangent[0] - half_tangent[0] * half_bitangent[2],
                half_tangent[0] * half_bitangent[1] - half_tangent[1] * half_bitangent[0]};
            const auto area = std::hypot(plane[0], plane[1], plane[2]);
            return !source.asset_id.empty() && source_offset && (diffuse || specular) && std::isfinite(area) &&
                area > 0 && std::isfinite(radius) && radius > 0 && std::isfinite(radiance) && radiance > 0 &&
                std::isfinite(preview_radiance_scale) && preview_radiance_scale > 0 &&
                std::ranges::all_of(position,
                    [](float component) {
                return std::isfinite(component);
            }) &&
                std::ranges::all_of(linear_rgb, [&](float channel) {
                return channel >= 0 && std::isfinite(channel * (radiance * preview_radiance_scale));
            });
        }
    };

    /** @brief 用于同一组原始面光源的 LTC 变换与积分采样数据。 */
    struct SceneAreaLighting {
        static constexpr std::size_t transform_side = 64;
        static constexpr std::size_t integral_side = 128;
        /// @brief 两层按行排列的四通道 LTC 逆变换，镜面层在前，漫反射层在后。
        std::vector<Vec4> transforms;
        /// @brief 按行排列的 BRDF 积分，A 为截断球冠的余弦积分。
        std::vector<Vec4> integrals;
        std::vector<SceneAreaSpotLight> spot_lights;
        std::vector<SceneRectangularLight> rectangular_lights;

        /** @brief 核验完整表格和随同发布的原始发光面。 */
        bool valid() const {
            const auto finite = [](const Vec4 &sample) {
                return std::ranges::all_of(sample, [](float component) {
                    return std::isfinite(component);
                });
            };
            return transforms.size() == 2 * transform_side * transform_side &&
                integrals.size() == integral_side * integral_side &&
                (!spot_lights.empty() || !rectangular_lights.empty()) && std::ranges::all_of(transforms, finite) &&
                std::ranges::all_of(integrals, finite) &&
                std::ranges::all_of(spot_lights, &SceneAreaSpotLight::valid) &&
                std::ranges::all_of(rectangular_lights, &SceneRectangularLight::valid);
        }
    };

    /** @brief 同一场景及其可用作静态直接照明的局部灯与共享查找表。 */
    struct SceneLocalLighting {
        AssetRef source;
        std::vector<SceneSpotLight> spot_lights;
        std::vector<ScenePointLight> point_lights;
        std::optional<SceneAreaLighting> area;
        std::vector<SceneLightProfile> profiles;
    };
    /** @brief 地图静态调色选择及其原始三维纹理，输入和输出为 PQ 编码的 Rec.2020 RGB。 */
    struct SceneColorGrade {
        AssetRef configuration, source, image_ref;
        ImageData image;
    };
    /** @brief 普通地图 Vision 的原泛光（Veil）权重，原字段缺省为零。 */
    struct SceneVeil {
        AssetRef configuration;
        float weight = 0;
        bool authored = false;
        /// @brief 原 HDR 降采样是否在求反比例权重之前限制输入范围。
        bool clamp_hdr_input = false;
        [[nodiscard]] bool valid() const {
            return !configuration.asset_id.empty() && std::isfinite(weight) && weight >= 0 && weight <= 1 &&
                (authored || weight == 0);
        }
    };
    /** @brief 原 Legacy 局部曝光中施加 Vision 权重的位置。 */
    enum class SceneLocalExposureBlend : std::uint8_t {
        linear_multiplier,
        logarithmic_gain,
    };
    /** @brief 普通地图 Vision 声明的 Legacy 局部曝光输入。 */
    struct SceneLocalExposure {
        AssetRef configuration;
        /// @brief 原权重与自然对数亮度的死区，未声明时使用格式默认值。
        float weight = 0, log_luminance_deadzone = 4;
        bool weight_authored = false, deadzone_authored = false;
        SceneLocalExposureBlend blend = SceneLocalExposureBlend::linear_multiplier;
        /// @brief 普通原图通过多级降采样和回采样生成对数亮度导引。
        bool pyramid_guide = false;

        [[nodiscard]] bool valid() const {
            return !configuration.asset_id.empty() && std::isfinite(weight) && weight >= 0 && weight <= 1 &&
                (weight_authored || weight == 0) && std::isfinite(log_luminance_deadzone) &&
                log_luminance_deadzone >= 0 && log_luminance_deadzone <= 16 &&
                (deadzone_authored || log_luminance_deadzone == 4) &&
                (blend == SceneLocalExposureBlend::linear_multiplier ||
                    blend == SceneLocalExposureBlend::logarithmic_gain);
        }
    };
    /** @brief 地图测光曲线。输入为三档场景 EV，输出为相对中灰的档数，另有限幅区间。 */
    struct SceneExposureCurve {
        AssetRef configuration;
        Vec3 scene_ev{}, target_ev{};
        float minimum_ev = 0, maximum_ev = 0;

        [[nodiscard]] bool valid() const {
            const auto ordered = [](const Vec3 &values) {
                return values[0] < values[1] && values[1] < values[2];
            };
            return !configuration.asset_id.empty() && ordered(scene_ev) && ordered(target_ev) &&
                scene_ev[0] >= -10.16f && scene_ev[2] <= 28.81f && target_ev[0] >= -7.5f && target_ev[2] <= 7.5f &&
                minimum_ev >= -7.5f && maximum_ev <= 7.5f && minimum_ev <= maximum_ev;
        }
    };
    /** @brief 原始场景空间中的局部参与介质。消光系数按地图单位计，边缘在盒内渐隐。 */
    struct SceneMediumBox {
        Vec3 center{}, half_extent{};
        std::array<Vec3, 3> axes{};
        float extinction = 0, fade_distance = 0, anisotropy = 0;

        [[nodiscard]] bool valid() const {
            for (unsigned i = 0; i < 3; ++i) {
                const auto &axis = axes[i];
                if (!std::isfinite(center[i]) || !std::isfinite(half_extent[i]) || half_extent[i] <= 0 ||
                    !(std::abs(std::hypot(axis[0], axis[1], axis[2]) - 1.f) < 0.005f)) {
                    return false;
                }
            }
            return std::isfinite(extinction) && extinction > 0 && std::isfinite(fade_distance) && fade_distance >= 0 &&
                std::abs(anisotropy) < 1;
        }
    };
    /** @brief 静态大气雾曲线、冻结来源和已解析的场景散射参数。 */
    struct SceneAtmosphericFog {
        AssetRef configuration, source, image_ref;
        ImageData curve;
        /// @brief 曲线起点、半透距离、范围和高度雾参数，均使用原始地图坐标单位。
        float start_distance = 0, half_distance = 0, range = 0;
        float height_base = 0, height_half_distance = 0, height_clamp_depth = 0, height_density_add = 0;
        /// @brief 原始地图空间的单位太阳方向，及用于计算散射的线性 RGB 反照率。
        Vec3 direction{}, rayleigh_albedo{}, mie_albedo{};
        float mie_blend = 0, mie_anisotropy = 0, extinction_neutral_blend = 0;
        /// @brief 视图线性辐亮度空间的散射量及来源程序的瑞利相函数倍率。
        float scattering_radiance = 0, rayleigh_phase_scale = 0;
        /// @brief 核验归档或源读取交付的曲线绑定与散射值。
        bool valid() const {
            const auto finite_rgb = [](const Vec3 &rgb) {
                return std::ranges::all_of(rgb, [](float v) {
                    return std::isfinite(v) && v >= 0 && v <= 1;
                });
            };
            const auto finite_unit = [](float v) {
                return std::isfinite(v) && v >= 0 && v <= 1;
            };
            const auto length = std::hypot(direction[0], direction[1], direction[2]);
            const auto pixels = curve.native_payload();
            const bool native_curve =
                !curve.srgb && curve.dxgi_format == 54 && curve.width == 128 && pixels.size() == 256;
            const bool neutral_curve = curve.srgb && curve.dxgi_format == 29 && curve.width == 1 &&
                pixels.size() == 4 && std::ranges::all_of(pixels, [](std::uint8_t byte) {
                return byte == 0;
            });
            return !configuration.asset_id.empty() && !source.asset_id.empty() && !image_ref.asset_id.empty() &&
                curve.dimension == ImageDimension::d2 && (native_curve || neutral_curve) && curve.height == 1 &&
                curve.depth == 1 && curve.array_layers == 1 && curve.selected_mip == 0 &&
                std::isfinite(start_distance) && start_distance >= 0 && std::isfinite(half_distance) &&
                half_distance > 0 && std::isfinite(range) && range > start_distance && std::isfinite(height_base) &&
                std::isfinite(height_half_distance) && height_half_distance >= 0 && std::isfinite(height_clamp_depth) &&
                height_clamp_depth >= 0 && std::isfinite(height_density_add) && height_density_add >= 0 &&
                std::isfinite(length) && std::abs(length - 1.0f) <= 0.01f && finite_rgb(rayleigh_albedo) &&
                finite_rgb(mie_albedo) && finite_unit(mie_blend) && std::isfinite(mie_anisotropy) &&
                std::abs(mie_anisotropy) < 1 && finite_unit(extinction_neutral_blend) &&
                std::isfinite(scattering_radiance) && scattering_radiance >= 0 && std::isfinite(rayleigh_phase_scale) &&
                rayleigh_phase_scale > 0;
        }
    };
    /** @brief 原始天气状态选中且与时间无关的表面降雨输入。 */
    struct SceneWeatherRain {
        /// @brief 天气状态实际选择的原始降雨曲线来源。
        AssetRef curve_configuration;
        /// @brief 进入表面天气遮挡与距离计算前的原始降雨权重，范围 [0, 1]。
        float strength = 0;
    };
    /** @brief 从本节点到下一个节点的原始降雨曲线插值。 */
    enum class SceneWeatherRainInterpolation : std::uint8_t {
        linear,
        step,
        cubic,
        cubic_segment
    };
    /** @brief 降雨节点及其到后继节点的原始插值。 */
    struct SceneWeatherRainKnot {
        float phase = 0, value = 0;
        SceneWeatherRainInterpolation interpolation = SceneWeatherRainInterpolation::linear;
        /// @brief cubic 保存原相位的降序系数。cubic_segment 保存局部相位的三项系数及区间宽度的倒数。
        std::array<float, 4> polynomial{};
        /** @brief 在已选择的节点区间内，按原插值计算未饱和的采样值。
         * @param[in] sample_phase 以原天气时钟归一化后的相位，范围为当前节点至后继节点。
         * @param[in] next 相位大于当前节点的后继节点。
         */
        [[nodiscard]] float sample_segment(float sample_phase, const SceneWeatherRainKnot &next) const {
            using Interpolation = SceneWeatherRainInterpolation;
            switch (interpolation) {
            case Interpolation::linear:
                // MP bcd813f / SP bb5a10f 在节点间隔小于 0.001 时保持前值。
                if (const float width = next.phase - phase; width >= 0.001f) {
                    return value + (sample_phase - phase) / width * (next.value - value);
                }
                return value;
            case Interpolation::step:
                return value;
            case Interpolation::cubic: {
                // MP bcd8159 / SP bb5a129 按整条曲线的相位计算旧布局。
                const float squared = sample_phase * sample_phase;
                return squared * polynomial[0] * sample_phase + squared * polynomial[1] + sample_phase * polynomial[2] +
                    polynomial[3];
            }
            case Interpolation::cubic_segment: {
                // MP 0b500529–0b500552 先以该区间归一化，再加回左节点值。
                const float local_phase = (sample_phase - phase) * polynomial[3];
                return ((polynomial[0] * local_phase + polynomial[1]) * local_phase + polynomial[2]) * local_phase +
                    value;
            }
            }
            return value;
        }
    };
    /** @brief 取原降雨首通道，使用端点延拓及区间自己的插值。空通道取零。 */
    inline float sample_scene_weather_rain(std::span<const SceneWeatherRainKnot> knots, float phase) {
        if (knots.empty()) {
            return 0.f;
        }
        const auto next = std::ranges::upper_bound(knots, phase, {}, &SceneWeatherRainKnot::phase);
        if (next == knots.begin()) {
            return std::clamp(knots.front().value, 0.f, 1.f);
        }
        const auto &left = *std::prev(next);
        return std::clamp(next == knots.end() ? left.value : left.sample_segment(phase, *next), 0.f, 1.f);
    }
    /** @brief 降水体在活动天气行中的来源，及可从天气时钟重放的降雨与积累。 */
    struct SceneWeatherRegionRain {
        static constexpr std::size_t steps = 128;
        std::uint16_t volume = 0, cache_index = 0, accumulation_index = 0;
        AssetRef rain_source, accumulation_source;
        std::vector<SceneWeatherRainKnot> rain_knots;
        /// @brief 从原状态重置后，按 1/128 相位步进得到的累计状态。只在发布帧时饱和及限制上限。
        std::array<float, steps + 1> accumulation{};
        /** @brief 原累计组图像或白图回退在二维页使用的投影。 */
        struct Projection {
            Vec2 extent, scale, offset;
            float border = 1.f;
            /// @brief 缺席表示原白图。存在时保存原 Image 的物理来源。
            std::optional<AssetRef> image;

            [[nodiscard]] bool valid() const {
                const auto finite = [](const Vec2 &value) {
                    return std::isfinite(value[0]) && std::isfinite(value[1]);
                };
                return finite(extent) && finite(scale) && finite(offset) && std::isfinite(border) &&
                    (!image || !image->asset_id.empty());
            }
        };
        /** @brief 原二维天气页输入。原位 0–1 与位 2 各自消耗覆盖。 */
        struct NearestPage {
            std::uint32_t layer_flags;
            float base_wetness, puddle_amount;
            std::optional<Projection> precipitation_projection;
        };
        std::optional<NearestPage> nearest_page;

        [[nodiscard]] bool valid() const {
            return !rain_source.asset_id.empty() && !accumulation_source.asset_id.empty() &&
                (!nearest_page ||
                    (nearest_page->layer_flags <= 7u && std::isfinite(nearest_page->base_wetness) &&
                        std::isfinite(nearest_page->puddle_amount) &&
                        (!nearest_page->precipitation_projection ||
                            nearest_page->precipitation_projection->valid()))) &&
                std::ranges::all_of(accumulation,
                    [](float value) {
                return std::isfinite(value);
            }) &&
                std::ranges::adjacent_find(rain_knots, std::ranges::greater_equal{}, &SceneWeatherRainKnot::phase) ==
                rain_knots.end() &&
                std::ranges::all_of(rain_knots, [](const SceneWeatherRainKnot &knot) {
                return std::isfinite(knot.phase) && std::isfinite(knot.value) &&
                    knot.interpolation <= SceneWeatherRainInterpolation::cubic_segment &&
                    std::ranges::all_of(knot.polynomial, [](float value) {
                    return std::isfinite(value);
                });
            });
        }

        /** @brief 返回区域发布用降雨强度和积累，未施加像素空间权重。 */
        [[nodiscard]] Vec2 sample(float phase) const {
            if (!std::isfinite(phase)) {
                return {};
            }
            const float sample_phase = std::clamp(phase, 0.f, 1.f);
            const float position = sample_phase * static_cast<float>(steps);
            const auto cell = static_cast<std::size_t>(position);
            float amount = accumulation[cell];
            if (cell < steps) {
                const float blend = position - static_cast<float>(cell);
                amount = (1.f - blend) * amount + blend * accumulation[cell + 1];
            }
            // MP 087a6734 饱和累计结果，0879d0aa–0879d0b7 在进入区域帧记录前限制上界。
            return {sample_scene_weather_rain(rain_knots, sample_phase), std::clamp(amount, 0.f, 0.9f)};
        }
    };
    /** @brief 从地图选出的表面降雨曲线。端点以外延续原端点值。 */
    struct SceneWeatherRainCurve {
        AssetRef curve_configuration;
        std::vector<SceneWeatherRainKnot> knots;
        /// @brief 原曲线先限制在 [0, 1]，再应用该状态的作者倍率。
        float scale = 0;
        [[nodiscard]] bool valid() const {
            return !curve_configuration.asset_id.empty() && knots.size() >= 2 && std::isfinite(scale) && scale >= 0 &&
                scale <= 1 &&
                std::ranges::adjacent_find(knots, std::ranges::greater_equal{}, &SceneWeatherRainKnot::phase) ==
                knots.end() &&
                std::ranges::all_of(knots, [](const SceneWeatherRainKnot &knot) {
                return std::isfinite(knot.phase) && std::isfinite(knot.value) &&
                    knot.interpolation <= SceneWeatherRainInterpolation::cubic_segment &&
                    std::ranges::all_of(knot.polynomial, [](float coefficient) {
                    return std::isfinite(coefficient);
                });
            });
        }
    };
    /** @brief 原天气状态的时长与结尾规则，用于从流逝时间求曲线相位。 */
    struct SceneWeatherTiming {
        float duration_minutes = 0.f;
        std::uint32_t duration_milliseconds = 0;
        /// @brief 原结束字段。值 1 保持在末端，其他值按时长循环。
        std::uint8_t end_policy = 0;
    };
    /** @brief 在场景中采样的原始纹理及其冻结的物理来源。 */
    struct SceneImageSource {
        AssetRef source;
        ImageData image;
    };
    /** @brief 活动天气层的已核验表面图组及实际来源。 */
    struct SceneWeatherLayerImages {
        /// @brief 天气状态中的原层引用槽。
        std::uint32_t slot = 0;
        AssetRef source;
        /// @brief 使用当前原生分组的覆盖声明，关闭时使用原公共图组。
        bool override_images = false;
        /// @brief 颜色与反射率、法线与表面参数、覆盖及发光原图。空值表示作者未绑定该图。
        std::optional<AssetRef> colour_reflectance, normal_surface, coverage, emission;
        /// @brief 按原组中的槽位顺序借用四个引用。
        [[nodiscard]] std::array<const std::optional<AssetRef> *, 4> image_sources() const {
            return {&colour_reflectance, &normal_surface, &coverage, &emission};
        }
    };
    /** @brief 原局部遮罩在分类天气层中对两项覆盖权重的线性倍率和偏置。 */
    struct SceneWeatherLocalMaskRamps {
        /// @brief 只受原几何坡度调制的权重。
        Vec2 slope_only{};
        /// @brief 另受原基础遮挡指数调制的权重。
        Vec2 smoothness_weighted{};

        [[nodiscard]] bool valid() const {
            const auto finite = [](float value) {
                return std::isfinite(value);
            };
            return std::ranges::all_of(slope_only, finite) && std::ranges::all_of(smoothness_weighted, finite);
        }
    };
    /** @brief 原表面坡度、光滑度和局部遮罩参与空间层覆盖的参数。 */
    struct SceneWeatherSpatialSurface {
        float slope_bias = 0.f, smoothness_exponent = 0.f;
        /// @brief 原分类行的两段遮罩传递。旧归档和普通非分类项保持缺席。
        std::optional<SceneWeatherLocalMaskRamps> local_mask_ramps;
        /// @brief 原指数前对基础环境遮挡的偏置。缺席表示未核验的旧分类行或普通空间层。
        std::optional<float> occlusion_bias;

        [[nodiscard]] bool valid() const {
            return std::isfinite(slope_bias) && std::isfinite(smoothness_exponent) &&
                (!local_mask_ramps || local_mask_ramps->valid()) && (!occlusion_bias || std::isfinite(*occlusion_bias));
        }
    };
    /** @brief 原空间天气着色对选中图组的解码和覆盖输出参数。 */
    struct SceneWeatherSpatialSampling {
        /// @brief 颜色图 alpha 解码为反射率的倍率和偏置。
        Vec2 reflectance{};
        /// @brief 法线表面图 R 解码为光滑度的倍率和偏置。
        Vec2 smoothness{};
        /// @brief 法线表面图 G/A 八面体坐标的缩放。
        float normal_scale = 0.f;
        /// @brief 作者发光图有效时的原线性倍率。
        float emission_scale = 0.f;
        /// @brief 原发光采样选 RGB，否则以 G 复制三个通道。
        bool emission_rgb = false;
        /// @brief 原程序在颜色覆盖权重下混合的布尔输出目标。
        bool coverage_target = false;

        [[nodiscard]] bool valid() const {
            const auto finite = [](float value) {
                return std::isfinite(value);
            };
            return std::ranges::all_of(reflectance, finite) && std::ranges::all_of(smoothness, finite) &&
                std::isfinite(normal_scale) && std::isfinite(emission_scale);
        }
    };
    /** @brief 原像素程序选择的一条天气空间层及其地图输入。 */
    struct SceneWeatherSpatialLayer {
        /// @brief 原游戏帧表索引。图组中的 slot 则是 WeatherState 的层引用索引。
        std::uint32_t frame_slot = 0;
        /// @brief 作者关闭时仍保留帧项和层来源。
        bool author_enabled = false;
        SceneWeatherLayerImages images;
        /// @brief 每原坐标单位的投影 UV 倍率和覆盖采样过渡宽度。
        float world_uv_scale = 0.f, coverage_transition_width = 0.f;
        /// @brief 覆盖值重映射的线性倍率和偏置。
        Vec2 coverage_ramp{};
        /// @brief 首项为普通表面，存在其余项时按原材质分类 2–10 索引。
        std::vector<SceneWeatherSpatialSurface> surface_weights;
        /// @brief 选中图组的原通道参数。旧归档和作者关闭的槽不包含该项。
        std::optional<SceneWeatherSpatialSampling> sampling;
    };
    /** @brief 天气配置在区域页缺省时提供的原始空间层权重。 */
    struct SceneWeatherSpatialDefaults {
        /// @brief 空间帧槽 18–20 共用的配置强度。
        float lower_layer_amount = 0.f;
        /// @brief 用于分类帧槽 25 的配置强度，仍须经过原表面分类及区域调制。
        float classified_layer_amount = 0.f;
        /// @brief 原地形高度边缘的配置强度，独立于帧槽 25 的默认值。
        float height_mask_amount = 0.f;

        [[nodiscard]] bool valid() const {
            return std::isfinite(lower_layer_amount) && std::isfinite(classified_layer_amount) &&
                std::isfinite(height_mask_amount);
        }
    };
    /** @brief 区域天气体在 World 来源空间的原有向边界。 */
    struct SceneWeatherVolumeBounds {
        Vec3 center{};
        std::array<Vec3, 3> axes{};
        Vec3 extents{};

        [[nodiscard]] bool valid() const {
            const auto finite = [](float value) {
                return std::isfinite(value);
            };
            return std::ranges::all_of(center, finite) &&
                std::ranges::all_of(axes,
                    [&](const Vec3 &axis) {
                return std::ranges::all_of(axis, finite);
            }) &&
                std::ranges::all_of(extents, [&](float value) {
                return finite(value) && value >= 0.f;
            });
        }
    };
    /** @brief 区域天气第二组投影的原 UV 参数和图像槽。空槽与尚未解出身份的原图分别记录。 */
    struct SceneWeatherVolumeSecondaryProjection {
        Vec2 extent{}, scale{}, offset{};
        std::array<float, 4> border{};
        bool slot_empty = false;
        std::optional<AssetRef> image;

        [[nodiscard]] bool valid() const {
            const auto finite = [](const auto &values) {
                return std::ranges::all_of(values, [](float value) {
                    return std::isfinite(value);
                });
            };
            return finite(extent) && finite(scale) && finite(offset) && finite(border) &&
                (!image || (!slot_empty && !image->asset_id.empty()));
        }
    };
    /** @brief 区域天气分类权重的优先级、边缘淡化与原投影输入。 */
    struct SceneWeatherVolumeClassifiedInput {
        /// @brief 原平面边缘倒宽，单位为每来源坐标单位。零表示边界内没有边缘淡化。
        float edge_reciprocal_width = 0.f;
        std::uint8_t priority = 0;
        /// @brief 原通道选择允许累加该体的分类基础量，及是否扣除首组投影的第一个抽取通道。
        bool contributes_base = false, subtracts_projection = false;
        /// @brief 原二维投影的范围正值门控、UV 变换和越界输入。
        Vec2 projection_extent{}, projection_scale{}, projection_offset{};
        Vec3 projection_border{};
        /// @brief 原作者索引。0xffff 表示缺席。原表中的空槽触发不同的原帧回退。
        std::uint32_t projection_image_index = 0xffff;
        bool projection_slot_empty = false;
        std::optional<AssetRef> projection_image;
        /// @brief 原第二组投影的作者索引。0xffff 表示缺席，较旧归档保留未知。
        std::optional<std::uint32_t> secondary_projection_image_index;
        /// @brief 有原第二索引时的冻结输入。较旧归档保留缺席，不能据此认定原图为空。
        std::optional<SceneWeatherVolumeSecondaryProjection> secondary_projection;

        [[nodiscard]] bool valid() const {
            const auto finite = [](const auto &values) {
                return std::ranges::all_of(values, [](float value) {
                    return std::isfinite(value);
                });
            };
            return std::isfinite(edge_reciprocal_width) && finite(projection_extent) && finite(projection_scale) &&
                finite(projection_offset) && finite(projection_border) &&
                (!projection_slot_empty || (projection_image_index != 0xffff && !projection_image)) &&
                (!projection_image || (projection_image_index != 0xffff && !projection_image->asset_id.empty())) &&
                (!secondary_projection ||
                    (secondary_projection_image_index && *secondary_projection_image_index != 0xffff &&
                        secondary_projection->valid()));
        }
    };
    /** @brief 可由原天气页累加的区域积水输入。 */
    struct SceneWeatherVolumePuddleInput {
        /// @brief 原区域积水强度。缺席表示归档只保留了覆盖位。
        std::optional<float> amount;
        /// @brief 即使贡献为零，该体仍可占用原 B 通道的基础覆盖额度。
        bool claims_base = false;
        /// @brief 使用三维格、优先级及首组投影计算区域覆盖。
        bool spatial = false;
        /// @brief 原首组投影的乘数通道。二维页可选 R、G 或 B，三维页可选 R 或 G。
        std::optional<std::uint8_t> projection_channel;
    };
    /** @brief 原二维天气页的基底湿润和积水强度，及基底湿润的首图乘数通道。 */
    struct SceneWeatherVolumeNearestWetness {
        std::array<float, 2> amounts{};
        std::optional<std::uint8_t> projection_channel;
    };
    /** @brief 同一原天气行和原体序号的边界及空间天气槽声明。 */
    struct SceneWeatherVolume {
        SceneWeatherVolumeBounds bounds;
        /// @brief 原描述符 +0x14 和 +0x18 对帧槽组的输入。像素权重由运行时区域页另行计算。
        float classified_layer_amount = 0.f, lower_layer_amount = 0.f;
        /// @brief 独立于实际帧页选择的来源参数。v103 及以前缺席。
        std::optional<SceneWeatherVolumeClassifiedInput> classified_input;
        /// @brief 缺席表示原页生产方式未核验，或该区域需要未支持的投影采样。
        std::optional<SceneWeatherVolumePuddleInput> puddle_input;
        /// @brief 已核验原区域不参与运行时累计时的二维页 R 输入。
        std::optional<SceneWeatherVolumeNearestWetness> nearest_wetness;

        [[nodiscard]] bool valid() const {
            return bounds.valid() && std::isfinite(classified_layer_amount) && std::isfinite(lower_layer_amount) &&
                (!classified_input || classified_input->valid()) &&
                (!nearest_wetness ||
                    (classified_input && puddle_input && !puddle_input->spatial &&
                        std::isfinite(nearest_wetness->amounts[0]) && std::isfinite(nearest_wetness->amounts[1]) &&
                        (!nearest_wetness->projection_channel ||
                            (*nearest_wetness->projection_channel <= 1 &&
                                classified_input->projection_image_index != 0xffff)))) &&
                (!puddle_input ||
                    (classified_input && (!puddle_input->amount || std::isfinite(*puddle_input->amount)) &&
                        (puddle_input->claims_base || (!puddle_input->spatial && puddle_input->amount == 0.f)) &&
                        (!puddle_input->projection_channel ||
                            (puddle_input->amount && puddle_input->claims_base &&
                                *puddle_input->projection_channel <= (puddle_input->spatial ? 1u : 2u) &&
                                classified_input->projection_image_index != 0xffff))));
        }
    };
    /** @brief World 内一个原始天气行及可用于预览的表面天气输入。 */
    struct SceneWeatherRow {
        std::uint32_t row = 0;
        AssetRef state, configuration;
        /// @brief 不含实时累积、局部遮挡或表面系数的原始基底湿度，范围 [0, 1]。
        float base_wetness = 0;
        /// @brief 仅在所选原曲线与运行时相位无关时保存其降雨输入。
        std::optional<SceneWeatherRain> constant_rain;
        /// @brief 作者是否启用表面天气。缺席表示旧归档未核对作者开关。
        std::optional<bool> surface_enabled = true;
        /// @brief 原曲线存在变化时保留节点和来源。
        std::optional<SceneWeatherRainCurve> rain_curve;
        /// @brief 原状态具备有效时长时保留其时钟参数。
        std::optional<SceneWeatherTiming> timing;
        /// @brief 按原引用槽排序，保留原帧首组选择实际使用的贴图来源。
        std::vector<SceneWeatherLayerImages> surface_layer_images;
        /// @brief 按原帧索引排序的空间层选择及其覆盖参数。
        std::vector<SceneWeatherSpatialLayer> spatial_layers;
        /// @brief 配置发布的静态默认值，缺失表示来源未提供可核验的输入。
        std::optional<SceneWeatherSpatialDefaults> spatial_defaults;
        /// @brief 活动原行的作者空间天气体计数。旧归档缺少该字段时不能判定是否存在区域输入。
        std::optional<std::uint16_t> spatial_volume_count;
        /// @brief 已冻结的区域体，按原体索引排列。作者计数非零而列表为空时，表示来源准备尚未闭合。
        std::vector<SceneWeatherVolume> spatial_volumes;
        /// @brief 基底湿度是否已核对，包括作者关闭时的零值。降雨曲线和空间默认值分别保存。
        bool surface_parameters_verified = true;
        /// @brief 已验证的原区域降雨输入。空间覆盖和地图表面消费由帧执行路径决定。
        std::vector<SceneWeatherRegionRain> regional_rain;
        /// @brief 原配置的基底积水，范围 [0, 1]。缺席表示原字段未核对。
        std::optional<float> base_puddles;

        /** @brief 是否有可重放积水覆盖额度的完整原区域序列。 */
        [[nodiscard]] bool has_puddle_volume_inputs() const {
            return surface_enabled == true && spatial_volume_count == spatial_volumes.size() &&
                !spatial_volumes.empty() && spatial_volumes.front().puddle_input &&
                std::ranges::all_of(spatial_volumes, [&](const SceneWeatherVolume &volume) {
                return volume.puddle_input && volume.puddle_input->amount &&
                    volume.puddle_input->spatial == spatial_volumes.front().puddle_input->spatial;
            });
        }

        /** @brief 二维页 R 的完整直接输入，保留同一覆盖序列内的零强度体。 */
        [[nodiscard]] bool has_nearest_wetness() const {
            return surface_enabled == true && spatial_volume_count == spatial_volumes.size() &&
                !spatial_volumes.empty() &&
                std::ranges::all_of(spatial_volumes,
                    [](const SceneWeatherVolume &volume) {
                return volume.nearest_wetness.has_value();
            }) &&
                std::ranges::any_of(spatial_volumes, [](const SceneWeatherVolume &volume) {
                return volume.nearest_wetness->amounts[0] != 0.f || volume.puddle_input->claims_base;
            });
        }

        /** @brief 完整区域序列是否使用原三维天气页。 */
        [[nodiscard]] bool uses_spatial_puddles() const {
            return has_puddle_volume_inputs() && spatial_volumes.front().puddle_input->spatial;
        }

        /** @brief 完整的二维积水区域序列是否声明首组投影。 */
        [[nodiscard]] bool uses_projected_nearest_puddles() const {
            return has_puddle_volume_inputs() && !spatial_volumes.front().puddle_input->spatial &&
                std::ranges::any_of(spatial_volumes, [](const SceneWeatherVolume &volume) {
                return volume.puddle_input->projection_channel.has_value();
            });
        }

        /** @brief 是否需要发布区域积水值或处理对全局积水的覆盖。 */
        [[nodiscard]] bool has_prepared_puddles() const {
            return has_puddle_volume_inputs() &&
                (base_puddles.value_or(0.f) > 0.f ||
                    std::ranges::any_of(spatial_volumes, [](const SceneWeatherVolume &volume) {
                const auto &puddle = *volume.puddle_input;
                return *puddle.amount != 0.f;
            }));
        }

        /** @brief 可直接以全局值或已核对的区域混合发布的积水基底。 */
        [[nodiscard]] std::optional<float> prepared_base_puddles() const {
            if (spatial_volume_count == 0 || has_puddle_volume_inputs()) {
                return base_puddles;
            }
            return {};
        }
    };
    /** @brief 俯视天气深度树节点。四个子节点按 X 位后接 Y 位的象限序号排列。 */
    struct SceneWeatherDepthNode {
        static constexpr std::uint32_t terminal = std::numeric_limits<std::uint32_t>::max();
        static constexpr float empty_height = std::numeric_limits<float>::lowest();
        std::uint32_t first_child = terminal;
        /// @brief 叶节点的源坐标 Z。empty_height 表示该象限无遮挡。
        float height = empty_height;
    };
    /** @brief 正方形深度瓦片及原发生项。树根的四个象限占据前四个节点。 */
    struct SceneWeatherDepthTile {
        AssetRef source;
        std::uint32_t index = 0;
        Vec2 minimum_xy{};
        float extent = 0;
        std::vector<SceneWeatherDepthNode> nodes;
        [[nodiscard]] bool valid() const {
            const auto valid_node = [&](const SceneWeatherDepthNode &node) {
                return node.first_child == SceneWeatherDepthNode::terminal
                    ? std::isfinite(node.height)
                    : node.first_child % 4 == 0 && node.first_child < nodes.size() &&
                        node.first_child > static_cast<std::size_t>(&node - nodes.data());
            };
            return !source.asset_id.empty() && std::isfinite(minimum_xy[0]) && std::isfinite(minimum_xy[1]) &&
                std::isfinite(extent) && extent > 0 && nodes.size() >= 4 && nodes.size() % 4 == 0 &&
                std::ranges::all_of(nodes, valid_node);
        }
    };
    /**
     * @brief 原 World 动态俯视天气深度的默认投影输入。
     * @note 高度包络使用原始来源单位；级联由粗到细排列，步长表示一个深度纹素。
     */
    struct SceneWeatherDepthSetup {
        Vec2 authored_height_range;
        std::uint32_t edge_texels = 0;
        std::vector<std::uint32_t> cascade_steps;
        /// @brief 原网格中至少有一个瓦片来源的位置数。空值表示档案或场景尚未确定网格来源。
        std::optional<std::uint32_t> authored_tiles;
        /// @brief 普通静态预览所选瓦片的共享深度树，按原位置从小到大排列。
        std::vector<SceneWeatherDepthTile> tiles;
        [[nodiscard]] bool valid() const {
            return std::ranges::all_of(authored_height_range,
                       [](float z) {
                return std::isfinite(z);
            }) &&
                authored_height_range[0] <= authored_height_range[1] && edge_texels > 0 && !cascade_steps.empty() &&
                std::ranges::all_of(cascade_steps,
                    [](std::uint32_t step) {
                return step > 0;
            }) &&
                (tiles.empty() ||
                    (authored_tiles && tiles.size() <= *authored_tiles &&
                        std::ranges::is_sorted(tiles, {}, &SceneWeatherDepthTile::index) &&
                        std::ranges::adjacent_find(tiles, {}, &SceneWeatherDepthTile::index) == tiles.end() &&
                        std::ranges::all_of(tiles, &SceneWeatherDepthTile::valid)));
        }
    };
    /** @brief 流式虚拟纹理页中的二维 mip。偏移和长度以解压后的页为基准，单位为字节。 */
    struct SceneVirtualTextureLayerRange {
        std::uint32_t width = 0, height = 0, dxgi_format = 0;
        std::uint32_t byte_offset = 0, storage_bytes = 0, encoded_bytes = 0;
        std::uint8_t native_format = 0;

        [[nodiscard]] std::uint64_t end() const {
            return std::uint64_t{byte_offset} + storage_bytes;
        }
        [[nodiscard]] bool valid() const {
            return width && height && dxgi_format && encoded_bytes && encoded_bytes <= storage_bytes;
        }
    };
    /// @brief 虚拟纹理的一个页槽。驻留和流式图像均按原纹理编号保存。
    struct SceneVirtualTexturePage {
        std::uint64_t stream_key = 0;
        std::vector<std::optional<ImageData>> decoded_layers;
        std::vector<std::optional<SceneVirtualTextureLayerRange>> stream_layers;
        /// @brief 已请求的流式页因本地内容缺失或无效而不可用时，保留该页的失败原因。
        std::optional<DataDiagnostic> stream_diagnostic;

        [[nodiscard]] bool valid() const {
            if ((!stream_key && (!stream_layers.empty() || stream_diagnostic)) ||
                (stream_diagnostic && !decoded_layers.empty()) ||
                (stream_key && !decoded_layers.empty() && stream_layers.size() != decoded_layers.size())) {
                return false;
            }
            for (std::size_t i = 0; i < stream_layers.size(); ++i) {
                const auto &range = stream_layers[i];
                if (range && !range->valid()) {
                    return false;
                }
                if (!decoded_layers.empty()) {
                    const auto &image = decoded_layers[i];
                    if (range.has_value() != image.has_value() ||
                        (range &&
                            (range->width != image->width || range->height != image->height ||
                                range->dxgi_format != image->dxgi_format ||
                                range->native_format != image->internal_format ||
                                range->encoded_bytes != image->native_payload().size()))) {
                        return false;
                    }
                }
            }
            return std::ranges::all_of(decoded_layers, [](const auto &layer) {
                return !layer ||
                    (layer->width && layer->height && layer->depth == 1 && layer->dimension == ImageDimension::d2 &&
                        layer->array_layers == 1 && layer->mip_count == 1 && layer->selected_mip == 0u &&
                        layer->dxgi_format && !layer->native_payload().empty() && !layer->diagnostic);
            });
        }
    };
    /// @brief 原颜色索引组，记录两个选择字节，并按原四叉树行号保存每行的两个独立页槽。
    struct SceneVirtualTextureSet {
        std::array<std::uint8_t, 2> selector{};
        std::vector<std::array<SceneVirtualTexturePage, 2>> pages;
    };
    /// @brief 地图虚拟纹理的冻结输入。边界使用未转换的来源坐标，空组表表示作者没有提供页。
    struct SceneVirtualTextureSource {
        AssetRef source;
        Vec2 minimum{}, extent{};
        std::vector<SceneVirtualTextureSet> sets;
        [[nodiscard]] bool valid() const {
            return !source.asset_id.empty() &&
                (sets.empty() ||
                    (std::isfinite(minimum[0]) && std::isfinite(minimum[1]) && std::isfinite(extent[0]) &&
                        std::isfinite(extent[1]) && extent[0] > 0.f && extent[1] > 0.f &&
                        std::ranges::all_of(sets, [](const SceneVirtualTextureSet &set) {
                return std::ranges::all_of(set.pages, [](const auto &row) {
                    return std::ranges::all_of(row, &SceneVirtualTexturePage::valid);
                });
            })));
        }
    };
    /// @brief 地形贴花对作者虚拟纹理页的引用。两项按原页命令的低位索引和高位子索引保存。
    struct SceneTerrainDecalPage {
        std::uint32_t index = 0;
        std::uint16_t subindex = 0;
    };

    /// @brief 地形投影贴花实例。平面中心及半轴使用地形原始 XY 坐标和单位。
    struct SceneTerrainDecalPlacement {
        Vec2 center{}, half_axis_u{}, half_axis_v{};
        /// @brief 有页引用时，绘制使用页范围替代平面半轴。
        std::optional<SceneTerrainDecalPage> page;
        std::uint16_t definition = 0;
        std::uint8_t blend_selector = 0;
        bool flip_u = false, flip_v = false;
        Vec4 tint{};
        float saturation = 0.f;
    };

    /// @brief 原区域同一投影分支的记录，保留三个连续绘制范围的边界。
    struct SceneTerrainDecalGroup {
        std::array<std::uint32_t, 3> range_counts{};
        std::vector<SceneTerrainDecalPlacement> placements;
    };

    /// @brief 原区域表中的一个槽，依次保存平面投影组和页投影组。
    struct SceneTerrainDecalRegion {
        std::array<SceneTerrainDecalGroup, 2> groups;
        /// @brief 区域声明了流式内容但快照中的来源不可用时，记录失败原因。
        std::optional<DataDiagnostic> diagnostic;
    };

    /// @brief 地形高 LOD 绘制共用的原 16 位索引。每个网格使用连续的顶点区间及相同索引数。
    struct SceneTerrainPatchTopology {
        std::uint32_t patch_count = 0, vertices_per_patch = 0;
        std::vector<std::uint16_t> indices;

        [[nodiscard]] bool valid() const {
            const auto vertex_count = std::uint64_t{patch_count} * vertices_per_patch;
            if (!patch_count || !vertices_per_patch || indices.empty() || vertex_count > 65536 ||
                indices.size() % (std::uint64_t{patch_count} * 3) != 0) {
                return false;
            }
            const auto indices_per_patch = indices.size() / patch_count;
            const auto all_indices = std::span(indices);
            for (std::uint32_t patch = 0; patch < patch_count; ++patch) {
                const auto vertices_begin = patch * vertices_per_patch;
                const auto vertices_end = vertices_begin + vertices_per_patch;
                const auto patch_indices = all_indices.subspan(patch * indices_per_patch, indices_per_patch);
                if (!std::ranges::all_of(patch_indices, [vertices_begin, vertices_end](std::uint16_t index) {
                    return index >= vertices_begin && index < vertices_end;
                })) {
                    return false;
                }
            }
            return true;
        }
    };

    /// @brief 原地形的 R16_UNORM 高度图。有效 texel 按原行顺序紧密排列，小端字节序。
    struct SceneTerrainHeightPage {
        std::uint16_t width = 0, height = 0;
        /// @brief 非驻留页的完整原流键。驻留页为空。
        std::optional<std::uint64_t> stream_key;
        std::vector<std::uint8_t> texels;
        std::optional<DataDiagnostic> diagnostic;

        [[nodiscard]] bool valid() const {
            if (diagnostic) {
                return texels.empty() && !diagnostic->code.empty();
            }
            return width != 0 && width == height && texels.size() == std::uint64_t{width} * height * 2;
        }
    };

    /// @brief 同一原配置下的高度页树。节点顺序与文件一致，重复索引指向同一图像。
    struct SceneTerrainHeightBank {
        std::uint8_t selector = 0, levels = 0;
        Vec2 extent{};
        std::vector<std::optional<std::uint32_t>> nodes;
    };

    /// @brief 原地形位移来源。高度为 bias + scale × 原 UNORM16 值，均使用文件地图单位。
    struct SceneTerrainHeightSource {
        AssetRef source;
        Vec3 bounds_midpoint{}, bounds_half_size{};
        float height_bias = 0, height_scale = 0;
        std::vector<SceneTerrainHeightBank> banks;
        std::vector<SceneTerrainHeightPage> pages;

        [[nodiscard]] bool valid() const {
            const auto finite = [](float value) {
                return std::isfinite(value);
            };
            if (source.asset_id.empty() || !std::ranges::all_of(bounds_midpoint, finite) ||
                !std::ranges::all_of(bounds_half_size, finite) || bounds_half_size[0] <= 0 ||
                bounds_half_size[1] <= 0 || !finite(height_bias) || !finite(height_scale) || height_scale <= 0 ||
                !std::ranges::all_of(pages, &SceneTerrainHeightPage::valid)) {
                return false;
            }
            return std::ranges::all_of(banks, [this, finite](const SceneTerrainHeightBank &bank) {
                return bank.levels > 0 && bank.levels <= 8 &&
                    bank.nodes.size() == ((1u << (bank.levels * 2)) - 1) / 3 &&
                    std::ranges::all_of(bank.extent, finite) &&
                    std::ranges::all_of(bank.nodes, [this](const auto &node) {
                    return !node || *node < pages.size();
                });
            });
        }
    };

    /** @brief 原地形合成和高 LOD 绘制输入。图像行按合成顺序引用同一原索引表。 */
    struct SceneTerrainTextureBindings {
        AssetRef source;
        bool enabled = false;
        std::vector<std::optional<AssetRef>> images;
        std::vector<std::array<std::optional<std::uint16_t>, 9>> layers;
        std::vector<std::array<std::optional<std::uint16_t>, 6>> procedural_decals;
        /// @brief 地形投影贴花定义，按原绘制参数的有来源图像槽顺序保存索引。
        std::vector<std::array<std::optional<std::uint16_t>, 6>> projected_decals;
        /// @brief 原区域顺序。早期归档尚未读取区域表时保留空的 optional。
        std::optional<std::vector<SceneTerrainDecalRegion>> projected_decal_regions;
        /// @brief 地表图层和已放置贴花使用的原生图像，沿用 images 的原索引。失败槽保留图像诊断。
        std::vector<std::shared_ptr<const ImageData>> surface_textures;
        /// @brief 同一地形根的高 LOD 索引源。未声明索引或早期归档时为空。
        std::optional<SceneTerrainPatchTopology> high_lod_topology;
        /// @brief 独立冻结的同源高度页资产。旧归档或没有该资产时为空。
        std::optional<SceneTerrainHeightSource> height_source;
        /// @brief 同源地形块覆盖。由提供方冻结和解释，独立于高度页与表面图层。
        std::optional<ProviderPayload> coverage;

        [[nodiscard]] bool valid() const {
            if ((high_lod_topology && (!enabled || !high_lod_topology->valid())) ||
                (height_source && (!enabled || !height_source->valid()))) {
                return false;
            }
            const auto valid_row = [&](const auto &row) {
                return std::ranges::all_of(row, [&](const auto index) {
                    return !index || (*index < images.size() && images[*index]);
                });
            };
            if (projected_decal_regions) {
                const auto finite_vector = [](const auto &value) {
                    return std::ranges::all_of(value, [](float component) {
                        return std::isfinite(component);
                    });
                };
                for (const auto &region : *projected_decal_regions) {
                    for (std::size_t i = 0; i < region.groups.size(); ++i) {
                        const auto &group = region.groups[i];
                        const auto &counts = group.range_counts;
                        if (group.placements.size() != std::uint64_t{counts[0]} + counts[1] + counts[2] ||
                            (region.diagnostic && !group.placements.empty())) {
                            return false;
                        }
                        if (!std::ranges::all_of(group.placements, [&](const SceneTerrainDecalPlacement &placement) {
                            return placement.definition < projected_decals.size() && placement.blend_selector < 4 &&
                                placement.page.has_value() == (i == 1) && finite_vector(placement.center) &&
                                finite_vector(placement.half_axis_u) && finite_vector(placement.half_axis_v) &&
                                finite_vector(placement.tint) && std::isfinite(placement.saturation) &&
                                (!placement.page ||
                                    (placement.page->index < 0x80000u && placement.page->subindex < 0x2000u));
                        })) {
                            return false;
                        }
                    }
                }
            }
            if (!surface_textures.empty()) {
                if (surface_textures.size() != images.size() || !projected_decal_regions) {
                    return false;
                }
                for (std::size_t i = 0; i < surface_textures.size(); ++i) {
                    const auto &texture = surface_textures[i];
                    if (texture &&
                        (!images[i] ||
                            (!texture->diagnostic &&
                                (!texture->selected_mip || texture->native_payload().empty() ||
                                    texture->dimension != ImageDimension::d2 || texture->array_layers != 1)))) {
                        return false;
                    }
                }
            }
            return !source.asset_id.empty() &&
                (enabled ||
                    (images.empty() && layers.empty() && procedural_decals.empty() && projected_decals.empty() &&
                        !projected_decal_regions && surface_textures.empty())) &&
                std::ranges::all_of(images,
                    [](const auto &image) {
                return !image || !image->asset_id.empty();
            }) &&
                std::ranges::all_of(layers, valid_row) && std::ranges::all_of(procedural_decals, valid_row) &&
                std::ranges::all_of(projected_decals, valid_row);
        }
    };
    /** @brief 原稀疏天气变体的两次三维取样输入，保留着色器实际读取的格式和位值。 */
    struct SceneWeatherSparseVariant {
        std::array<Vec3, 2> coordinate_scales;
        SceneImageSource index_image, lookup_image;
        [[nodiscard]] bool valid() const {
            const auto volume = [](const SceneImageSource &texture, std::uint32_t format) {
                const auto &image = texture.image;
                return !texture.source.asset_id.empty() && image.dimension == ImageDimension::d3 && image.width &&
                    image.height && image.depth && image.array_layers == 1 && image.mip_count == 1 &&
                    image.selected_mip == 0u && image.dxgi_format == format && !image.native_payload().empty() &&
                    !image.diagnostic;
            };
            return volume(index_image, 24) && volume(lookup_image, 16) &&
                std::ranges::all_of(coordinate_scales, [](const Vec3 &scale) {
                return std::ranges::all_of(scale, [](float value) {
                    return std::isfinite(value);
                });
            });
        }
    };
    /** @brief 按原注册槽保存地图基准声明与静态预览选中的变体，数组位置为原变体编号。 */
    struct SceneWeatherSparseTile {
        std::uint16_t slot = 0, base_variant_count = 0;
        /// @brief 有值时由原 WeatherTile 发生项接管基准行，即使其变体为空。
        std::optional<AssetRef> replacement;
        /// @brief 保留原计数。未成对绑定的变体为空，具体失败保存在场景诊断。
        std::vector<std::optional<SceneWeatherSparseVariant>> variants;
    };
    /** @brief 冻结地图声明的稀疏天气网格与已绑定的原始瓦片。 */
    struct SceneWeatherSparseTiles {
        std::uint16_t grid_selector = 0;
        std::uint8_t control_byte = 0;
        std::vector<SceneWeatherSparseTile> tiles;
        [[nodiscard]] bool author_enabled() const {
            return control_byte == 1;
        }
        [[nodiscard]] bool valid() const {
            std::optional<std::uint16_t> previous;
            for (const auto &tile : tiles) {
                if (tile.slot >= 1024 || (previous && tile.slot <= *previous) ||
                    (tile.replacement && tile.replacement->asset_id.empty()) ||
                    (!tile.replacement && tile.variants.size() != tile.base_variant_count) ||
                    !std::ranges::all_of(tile.variants, [](const auto &variant) {
                    return !variant || variant->valid();
                })) {
                    return false;
                }
                previous = tile.slot;
            }
            return true;
        }
    };
    /** @brief 已闭合的原始天气表，可显式选择原行或使用共同的静态基底。 */
    struct SceneWeather {
        std::vector<SceneWeatherRow> rows;
        /// @brief 按完整来源共享的原生二维 mip 载荷。引用存在但载荷缺失时仍保留原引用。
        std::vector<SceneImageSource> surface_layer_textures;
        /// @brief World 启用动态深度时保留默认创建参数；缺值表示关闭或来源尚未核实。
        std::optional<SceneWeatherDepthSetup> dynamic_depth;
        /// @brief 原网格声明及已准备的三维瓦片，供原稀疏取样和来源诊断。
        std::optional<SceneWeatherSparseTiles> sparse_tiles;
        /// @brief 判断绑定是否具备来源和可采样的原生二维像素。
        [[nodiscard]] static bool valid_surface_layer_texture(const SceneImageSource &texture) {
            const auto &image = texture.image;
            return !texture.source.asset_id.empty() && image.dimension == ImageDimension::d2 && image.depth == 1 &&
                image.array_layers == 1 && image.width > 0 && image.height > 0 && image.dxgi_format != 0 &&
                image.selected_mip && *image.selected_mip < image.mip_count && !image.native_payload().empty() &&
                !image.diagnostic;
        }
        [[nodiscard]] std::optional<float> common_base_wetness() const {
            if (rows.empty() || !std::ranges::all_of(rows, [&](const SceneWeatherRow &row) {
                return row.surface_parameters_verified && row.base_wetness == rows.front().base_wetness;
            })) {
                return {};
            }
            return rows.front().base_wetness;
        }
        [[nodiscard]] bool valid() const {
            if ((dynamic_depth && !dynamic_depth->valid()) || (sparse_tiles && !sparse_tiles->valid())) {
                return false;
            }
            std::vector<const AssetRef *> layer_sources;
            const auto valid_layer_images = [&](const SceneWeatherLayerImages &layer, bool enabled) {
                if (layer.source.asset_id.empty()) {
                    return false;
                }
                for (const auto *image : layer.image_sources()) {
                    if (!*image) {
                        continue;
                    }
                    if (!enabled || (*image)->asset_id.empty()) {
                        return false;
                    }
                    if (!surface_layer_textures.empty()) {
                        layer_sources.push_back(&**image);
                    }
                }
                return true;
            };
            for (std::size_t i = 0; i < rows.size(); ++i) {
                const auto &row = rows[i];
                if (row.row != i || row.state.asset_id.empty() || row.configuration.asset_id.empty() ||
                    !std::isfinite(row.base_wetness) || row.base_wetness < 0 || row.base_wetness > 1 ||
                    (row.base_puddles &&
                        (!std::isfinite(*row.base_puddles) || *row.base_puddles < 0.f || *row.base_puddles > 1.f ||
                            (*row.base_puddles != 0.f && row.surface_enabled != true))) ||
                    (row.surface_parameters_verified && !row.surface_enabled.has_value()) ||
                    (!row.surface_parameters_verified && row.spatial_defaults) ||
                    ((!row.surface_parameters_verified || !row.surface_enabled.value_or(false)) &&
                        (row.base_wetness != 0 || row.constant_rain || row.rain_curve))) {
                    return false;
                }
                if (!row.spatial_volumes.empty() &&
                    (!row.spatial_volume_count || row.spatial_volumes.size() != *row.spatial_volume_count ||
                        !std::ranges::all_of(row.spatial_volumes, &SceneWeatherVolume::valid))) {
                    return false;
                }
                for (const auto &volume : row.spatial_volumes) {
                    if (const auto &input = volume.classified_input) {
                        if (input->projection_image) {
                            layer_sources.push_back(&*input->projection_image);
                        }
                        if (input->secondary_projection && input->secondary_projection->image) {
                            layer_sources.push_back(&*input->secondary_projection->image);
                        }
                    }
                }
                if (row.spatial_defaults &&
                    (!row.spatial_defaults->valid() ||
                        (!row.surface_enabled.value_or(false) &&
                            (row.spatial_defaults->lower_layer_amount != 0 ||
                                row.spatial_defaults->classified_layer_amount != 0 ||
                                row.spatial_defaults->height_mask_amount != 0)))) {
                    return false;
                }
                std::optional<std::uint32_t> previous_layer;
                for (const auto &layer : row.surface_layer_images) {
                    if ((previous_layer && *previous_layer >= layer.slot) || !valid_layer_images(layer, true)) {
                        return false;
                    }
                    previous_layer = layer.slot;
                }
                std::optional<std::uint32_t> previous_spatial_layer;
                for (const auto &layer : row.spatial_layers) {
                    if ((previous_spatial_layer && *previous_spatial_layer >= layer.frame_slot) ||
                        !valid_layer_images(layer.images, layer.author_enabled)) {
                        return false;
                    }
                    previous_spatial_layer = layer.frame_slot;
                    if (!layer.author_enabled) {
                        if (!layer.surface_weights.empty() || layer.sampling) {
                            return false;
                        }
                        continue;
                    }
                    if (!(std::isfinite(layer.world_uv_scale) && layer.world_uv_scale > 0) ||
                        !std::isfinite(layer.coverage_transition_width) ||
                        !std::ranges::all_of(layer.coverage_ramp,
                            [](float x) {
                        return std::isfinite(x);
                    }) ||
                        (layer.surface_weights.size() != 1 && layer.surface_weights.size() != 10) ||
                        (layer.sampling && !layer.sampling->valid()) ||
                        !std::ranges::all_of(layer.surface_weights, &SceneWeatherSpatialSurface::valid)) {
                        return false;
                    }
                }
                for (const auto &rain : row.regional_rain) {
                    if (rain.volume >= row.spatial_volumes.size() || !rain.valid()) {
                        return false;
                    }
                    if (rain.nearest_page && rain.nearest_page->precipitation_projection &&
                        rain.nearest_page->precipitation_projection->image) {
                        layer_sources.push_back(&*rain.nearest_page->precipitation_projection->image);
                    }
                }
                if (row.rain_curve && (row.constant_rain || !row.rain_curve->valid())) {
                    return false;
                }
                if (row.timing &&
                    (!std::isfinite(row.timing->duration_minutes) || row.timing->duration_minutes <= 0.f ||
                        row.timing->duration_milliseconds == 0)) {
                    return false;
                }
                if (row.constant_rain &&
                    (row.constant_rain->curve_configuration.asset_id.empty() ||
                        !std::isfinite(row.constant_rain->strength) || row.constant_rain->strength < 0 ||
                        row.constant_rain->strength > 1)) {
                    return false;
                }
            }
            for (auto texture = surface_layer_textures.begin(); texture != surface_layer_textures.end(); ++texture) {
                if (!valid_surface_layer_texture(*texture) ||
                    std::ranges::none_of(layer_sources,
                        [&](const AssetRef *ref) {
                    return *ref == texture->source;
                }) ||
                    std::ranges::find(
                        surface_layer_textures.begin(), texture, texture->source, &SceneImageSource::source) !=
                        texture) {
                    return false;
                }
            }
            return !rows.empty();
        }
    };
    /** @brief 天空间接光的可选块图集及其原无符号索引。 */
    struct SceneSkySvdBlocks {
        SceneImageSource indirection, atlas;
        /// @brief 将原归一化 XY 转为细网格坐标及块索引纹素坐标的倍率。
        Vec2 cell_scale{}, indirection_scale{};
        /// @brief 将以纹素为单位的图集 XY 坐标转为取样坐标的倒数尺寸。
        Vec2 atlas_inv_extent{};
        /// @brief 第二组块贡献开始的相机距离和淡入长度，旧归档缺少该原始参数。
        std::optional<Vec2> secondary_distance;
    };
    /** @brief 一个原光照掩码行与该行冻结的天空间接光纹理。 */
    struct SceneSkySvdVariant {
        std::uint64_t mask = 0, stream_key = 0;
        SceneImageSource coefficients, basis;
        Vec3 coefficient_bias{}, coefficient_scale{};
        std::array<Vec4, 2> basis_bias{};
        std::optional<std::array<Vec4, 2>> boundary_coefficients;
    };
    /** @brief 天空间接光的 SVD 重建输入，空间范围使用原地图坐标。 */
    struct SceneSkySvd {
        /// @brief 选择随原来源布局冻结的列高、球谐回退与块图求值规则。
        enum class SourceLayout : std::uint8_t {
            environment_frame,
            direct_world
        };
        SceneImageSource detail_mask, height_map, coefficients, basis;
        Vec2 minimum_xy{}, maximum_xy{};
        /// @brief 评估高度与系数图之前沿原空间材质法线偏移的距离。
        float normal_offset = 0.f;
        /// @brief 高度图两通道分别线性映射到的最小和最大原高度。
        Vec4 column_height_ranges{};
        /// @brief 各 XY 变换依次保存 X 倍率、X 偏移、Y 倍率、Y 偏移。
        Vec4 height_uv{}, basis_uv{};
        /// @brief 已归一化列高到系数体 Z 的倍率和偏移。
        Vec2 depth_uv{};
        Vec3 coefficient_bias{}, coefficient_scale{};
        /// @brief 两组重建系数的四通道基准值。
        std::array<Vec4, 2> basis_bias{};
        /// @brief 原三组重建分量到场景 RGB 照度的矩阵列。
        std::array<Vec3, 3> lighting_colors{};
        /// @brief 原默认状态在地图 XY 范围外的两组边界系数。v88 归档缺少该字段。
        std::optional<std::array<Vec4, 2>> boundary_coefficients;
        /// @brief 原作者启用的局部块修正。旧归档没有冻结该配对。
        std::optional<SceneSkySvdBlocks> blocks;
        /// @brief 有独立流的原状态按文件顺序保存，首个匹配掩码有效。
        std::vector<SceneSkySvdVariant> variants;
        /// @brief 静态模型的烘焙体距离衰减半径，单位为原地图单位。缺省表示归档没有冻结此输入。
        std::optional<std::uint32_t> baked_volume_blend_radius;
        /// @brief 作者开启边界重投影时，依原顺序保存三组对回退球谐 RGB 的投影权重。
        std::optional<std::array<Vec3, 3>> boundary_projection;
        /// @brief v152 起保留 World 直属接光的求值布局，旧归档使用环境帧布局。
        SourceLayout source_layout = SourceLayout::environment_frame;

        [[nodiscard]] bool valid() const {
            const auto finite = [](const auto &values) {
                return std::ranges::all_of(values, [](float value) {
                    return std::isfinite(value);
                });
            };
            const auto image_matches = [](const SceneImageSource &source,
                                           ImageDimension dim,
                                           std::uint32_t format,
                                           std::uint32_t layers,
                                           std::uint32_t depth) {
                const auto &image = source.image;
                return !source.source.asset_id.empty() && !image.diagnostic && !image.srgb && image.dimension == dim &&
                    image.dxgi_format == format && image.width && image.height && image.depth == depth &&
                    image.array_layers == layers && image.mip_count == 1 && image.selected_mip == 0 &&
                    !image.native_payload().empty();
            };
            if (blocks &&
                (!finite(blocks->cell_scale) || !finite(blocks->indirection_scale) ||
                    !finite(blocks->atlas_inv_extent) || blocks->cell_scale[0] <= 0.f || blocks->cell_scale[1] <= 0.f ||
                    blocks->indirection_scale[0] <= 0.f || blocks->indirection_scale[1] <= 0.f ||
                    blocks->atlas_inv_extent[0] <= 0.f || blocks->atlas_inv_extent[1] <= 0.f ||
                    (blocks->secondary_distance && !finite(*blocks->secondary_distance)) ||
                    !image_matches(blocks->indirection, ImageDimension::d2, 42, 1, 1) ||
                    (!image_matches(blocks->atlas, ImageDimension::d3, 26, 1, 16) &&
                        !image_matches(blocks->atlas, ImageDimension::d3, 95, 1, 16)))) {
                return false;
            }
            const bool valid_textures = variants.empty()
                ? image_matches(coefficients, ImageDimension::d3, 96, 1, 8) &&
                    image_matches(basis, ImageDimension::d2_array, 10, 6, 1)
                : std::ranges::all_of(variants, [&](const SceneSkySvdVariant &variant) {
                return variant.stream_key && finite(variant.coefficient_bias) && finite(variant.coefficient_scale) &&
                    std::ranges::all_of(variant.basis_bias, finite) &&
                    (!variant.boundary_coefficients || std::ranges::all_of(*variant.boundary_coefficients, finite)) &&
                    image_matches(variant.coefficients, ImageDimension::d3, 96, 1, 8) &&
                    image_matches(variant.basis, ImageDimension::d2_array, 10, 6, 1);
            });
            return (source_layout == SourceLayout::environment_frame || source_layout == SourceLayout::direct_world) &&
                finite(minimum_xy) && finite(maximum_xy) && minimum_xy[0] < maximum_xy[0] &&
                minimum_xy[1] < maximum_xy[1] && std::isfinite(normal_offset) && normal_offset >= 0.f &&
                finite(column_height_ranges) && finite(height_uv) && finite(basis_uv) && finite(depth_uv) &&
                finite(coefficient_bias) && finite(coefficient_scale) && std::ranges::all_of(basis_bias, finite) &&
                std::ranges::all_of(lighting_colors, finite) &&
                (!boundary_coefficients || std::ranges::all_of(*boundary_coefficients, finite)) &&
                (!boundary_projection || std::ranges::all_of(*boundary_projection, finite)) &&
                image_matches(detail_mask, ImageDimension::d2, 80, 1, 1) &&
                image_matches(height_map, ImageDimension::d2, 83, 1, 1) && valid_textures;
        }
    };
    /** @brief 普通八面体探针的原光量、方向旋转与空间取样条件。 */
    struct SceneReflectionProbeResponse {
        /// @brief 按原活动光照状态索引的线性辐射倍率。位置与方向量仍采用原地图坐标。
        std::array<float, 4> radiance{};
        Vec4 orientation{0.f, 0.f, 0.f, 1.f};
        bool directional_edge_fade = false;
        bool bypass_parallax = false;
        bool limit_to_scene_irradiance = false;
        /// @brief 依赖原引擎活动状态或混合遮罩，普通静态路径需要另行核验。
        bool runtime_selection = false;
    };
    /** @brief 反射探针候选的原方向盒和视差平面，位置、尺寸及衰减距离使用原 World 单位。 */
    struct SceneReflectionProbe {
        std::uint32_t candidate = 0;
        std::uint16_t descriptor = 0;
        std::uint8_t priority = 0;
        bool statically_disabled = false;
        Vec3 origin{}, center{}, half_extent{};
        std::array<Vec3, 3> axes{};
        Vec3 negative_fade_width{}, positive_fade_width{};
        /// @brief XYZ 是平面法向，W 是在来源坐标中点乘所用的平面常数。
        std::array<Vec4, 6> parallax_planes{};
        /// @brief 原默认光照状态的辐射图，索引借用所属 SceneReflectionProbes 的图像。
        std::optional<std::uint32_t> octahedron;
        /// @brief v86 起保存的源响应，早期归档没有此值。
        std::optional<SceneReflectionProbeResponse> response;

        bool valid() const {
            const auto finite = [](const auto &values) {
                return std::ranges::all_of(values, [](float value) {
                    return std::isfinite(value);
                });
            };
            return finite(origin) && finite(center) && finite(half_extent) && std::ranges::all_of(axes, finite) &&
                finite(negative_fade_width) && finite(positive_fade_width) &&
                std::ranges::all_of(parallax_planes, finite) &&
                (!response || (finite(response->radiance) && finite(response->orientation)));
        }
    };
    /** @brief 同一个冻结分区来源的候选，候选号在 World 内唯一。 */
    struct SceneReflectionProbePartition {
        std::uint32_t partition = 0;
        AssetRef source;
        std::vector<SceneReflectionProbe> probes;
    };
    /** @brief 供反射探针着色共享的原生输入，包含源分区和线性查表图。 */
    struct SceneReflectionProbes {
        std::vector<SceneReflectionProbePartition> partitions;
        /// @brief 提供方使用角度、粗糙度查找路径时成对保存的原图。仅冻结八面体源时留空。
        SceneImageSource angular_lut, roughness_lut;
        std::vector<SceneImageSource> octahedra;
        /// @brief 原 t35/space2 GGX 能量表，线性 RGBA16F，B 与 A 分别乘加到反射率。
        std::optional<SceneImageSource> environment_brdf;
        /// @brief 以遮蔽、粗糙度和观察角为坐标的镜面可见性体。
        std::optional<SceneImageSource> specular_visibility;

        static bool valid_visibility(const SceneImageSource &table) {
            const auto &image = table.image;
            return !table.source.asset_id.empty() && image.dimension == ImageDimension::d3 && !image.srgb &&
                image.dxgi_format == 80 && image.width == 16 && image.height == 16 && image.depth == 16 &&
                image.array_layers == 1 && image.mip_count == 1 && image.selected_mip == 0 &&
                image.native_payload().size() == 4 * 4 * 16 * 8;
        }

        /// @brief 核对默认状态线性 BC6H 八面体纹理的完整原 mip 链。
        static bool valid_octahedron(const SceneImageSource &input) {
            const auto &image = input.image;
            const auto &mips = image.native_mips();
            const bool planar = image.dimension == ImageDimension::d2 || image.dimension == ImageDimension::d2_array;
            if (input.source.asset_id.empty() || !planar || image.dxgi_format != 95 || image.srgb ||
                image.width != 256 || image.height != 256 || image.depth != 1 || image.array_layers != 1 ||
                image.selected_mip != 0 || image.mip_count != 6 || mips.size() != image.mip_count) {
                return false;
            }
            for (std::size_t level = 0; level < mips.size(); ++level) {
                const auto edge = image.width >> level;
                const auto &mip = mips[level];
                if (mip.level != level || mip.width != edge || mip.height != edge || mip.depth != 1 ||
                    mip.array_layers != 1 || mip.bytes.size() != std::size_t(edge) * edge) {
                    return false;
                }
            }
            return true;
        }

        static bool valid_lut(const SceneImageSource &input,
            ImageDimension dimension,
            std::uint32_t width,
            std::uint32_t height,
            std::uint32_t depth) {
            const auto &image = input.image;
            return !input.source.asset_id.empty() && image.dimension == dimension && image.dxgi_format == 10 &&
                !image.srgb && image.selected_mip == 0 && image.mip_count == 1 && image.array_layers == 1 &&
                image.width == width && image.height == height && image.depth == depth &&
                image.native_payload().size() == std::uint64_t(width) * height * depth * 8;
        }

        bool valid() const {
            const bool has_lookup = valid_lut(angular_lut, ImageDimension::d3, 32, 32, 32) &&
                valid_lut(roughness_lut, ImageDimension::d2, 64, 1, 1);
            const bool no_shape_lookup = angular_lut.source.asset_id.empty() && roughness_lut.source.asset_id.empty();
            return !partitions.empty() && (has_lookup || no_shape_lookup) &&
                std::ranges::all_of(octahedra, valid_octahedron) &&
                (!environment_brdf || valid_lut(*environment_brdf, ImageDimension::d2, 64, 64, 1)) &&
                (!specular_visibility || valid_visibility(*specular_visibility)) &&
                std::ranges::all_of(partitions, [&](const SceneReflectionProbePartition &input) {
                return !input.source.asset_id.empty() && !input.probes.empty() &&
                    std::ranges::all_of(input.probes, [&](const SceneReflectionProbe &probe) {
                    return probe.valid() && (!probe.octahedron || *probe.octahedron < octahedra.size());
                });
            });
        }
    };
    /** @brief 原地图坐标中的环境区域包围盒。边界等于半轴长度时不算区内。 */
    struct SceneEnvironmentCellBounds {
        Vec3 center{};
        Vec3 half_extent{};

        bool valid() const {
            return std::ranges::all_of(center,
                       [](float value) {
                return std::isfinite(value);
            }) &&
                std::ranges::all_of(half_extent, [](float value) {
                return std::isfinite(value) && value >= 0;
            });
        }
        bool contains(const Vec3 &position) const {
            return std::abs(position[0] - center[0]) < half_extent[0] &&
                std::abs(position[1] - center[1]) < half_extent[1] &&
                std::abs(position[2] - center[2]) < half_extent[2];
        }
    };
    /** @brief 一个原始降雨深度图及其来源坐标变换。 */
    struct SceneWeatherProjection {
        SceneImageSource depth;
        /// @brief 三行直接将原始地图坐标映射到归一化 (u,v,depth)。
        std::array<Vec4, 3> projection{};
        /// @brief 深度比较的随机偏置和 UV 采样半径。
        float depth_jitter = 0, radius = 0;

        static bool texture_valid(const SceneImageSource &source, std::uint32_t format, std::uint32_t bytes_per_pixel) {
            const auto &image = source.image;
            return !source.source.asset_id.empty() && image.dimension == ImageDimension::d2 &&
                image.dxgi_format == format && !image.srgb && image.selected_mip == 0 && image.mip_count > 0 &&
                image.array_layers == 1 && image.depth == 1 && image.width > 0 && image.width == image.height &&
                image.width <= 8192 &&
                image.native_payload().size() == std::uint64_t(image.width) * image.height * bytes_per_pixel;
        }
        bool valid() const {
            return texture_valid(depth, 56, 2) && std::isfinite(depth_jitter) && depth_jitter >= 0 &&
                depth_jitter <= 1 && std::isfinite(radius) && radius > 0 && radius <= 1 &&
                std::ranges::all_of(projection, [](const Vec4 &row) {
                return std::ranges::all_of(row, [](float value) {
                    return std::isfinite(value);
                });
            });
        }
    };
    /** @brief 保留一个原始相机选择行，即使该区未发布深度图。 */
    struct SceneProjectedWeatherRegion {
        /// @brief 旧的单区文档未保存边界，选用它原先固定的投影。
        std::optional<SceneEnvironmentCellBounds> bounds;
        /// @brief 原选择器跳过无几何的区。
        bool has_geometry = false;
        std::optional<SceneWeatherProjection> projection;
    };
    /** @brief 地图固定降雨投影集合及配置提供的表面天气权重。 */
    struct SceneProjectedWeather {
        AssetRef configuration;
        std::optional<SceneImageSource> rain;
        float wetness = 0, rain_strength = 0;
        /// @brief 顺序保持原世界表索引。相机选择逆序，未命中时使用第一个可选行。
        std::vector<SceneProjectedWeatherRegion> regions;
        /// @brief 经提供方核验原天气通路的材质在本快照外观表中的索引。
        std::vector<std::uint32_t> receivers;

        /** @brief 核验绑定的 R16_UNORM 深度图以及可选的线性雨滴法线。 */
        bool valid() const {
            const auto unit = [](float value) {
                return std::isfinite(value) && value >= 0 && value <= 1;
            };
            return !configuration.asset_id.empty() && !regions.empty() && unit(wetness) && unit(rain_strength) &&
                (!rain || SceneWeatherProjection::texture_valid(*rain, 28, 4)) &&
                (rain_strength == 0 || rain.has_value()) &&
                std::ranges::all_of(regions, [](const SceneProjectedWeatherRegion &region) {
                return (!region.bounds || region.bounds->valid()) && (!region.projection || region.projection->valid());
            });
        }
    };
    using SceneCloudOpticalImage = SceneImageSource;
    /** @brief 只使用原作者全局输入、未放置局部向量场的静态风纹参考。 */
    struct SceneGlobalWind {
        /// @brief 当前 World 的原天气定义与实际解析局部向量场计数的 MapEnts。
        AssetRef configuration, entities;
        /// @brief 原风角噪声与最后应用于前向表面的有符号两通道法线纹理。
        SceneImageSource flow, ripple;
        /// @brief 原世界 XY 单位方向和原始每秒速度。观察页的尺寸在渲染合同中为 8×8。
        Vec2 direction{};
        float speed = 0, cell_size = 0;
        /// @brief 源坐标采样频率、幅值弧度及原速度到 [0,1] 输出的倍率。
        float noise_frequency = 0, angular_noise_radians = 0, speed_encoding_scale = 0;

        /** @brief 核对冻结的原始输入和该有限页的数值范围。 */
        bool valid() const {
            const auto valid_texture =
                [](const SceneImageSource &input, std::uint32_t size, std::uint32_t format, std::size_t payload_size) {
                const auto &image = input.image;
                return !input.source.asset_id.empty() && image.dimension == ImageDimension::d2 &&
                    image.dxgi_format == format && !image.srgb && image.selected_mip == 0 && image.mip_count != 0 &&
                    image.width == size && image.height == size && image.depth == 1 && image.array_layers == 1 &&
                    image.native_payload().size() == payload_size;
            };
            const auto positive = [](float x) {
                return std::isfinite(x) && x > 0.f;
            };
            const auto norm = std::hypot(direction[0], direction[1]);
            return !configuration.asset_id.empty() && !entities.asset_id.empty() && std::isfinite(norm) &&
                std::abs(norm - 1.f) < 0.001f && positive(speed) && positive(cell_size) && positive(noise_frequency) &&
                positive(angular_noise_radians) && positive(speed_encoding_scale) &&
                valid_texture(flow, 128, 80, 8192) && valid_texture(ripple, 256, 84, 65536);
        }
    };
    /** @brief 由云体直接引用的 R8 类型编码图与 256 列垂直密度剖面。 */
    struct SceneCloudProfile {
        SceneCloudOpticalImage type_map, profiles;

        /** @brief 核对双图的原始 mip 0、无色彩变换的单层布局与原类型编码范围。 */
        bool valid() const {
            const auto is_r8 = [](const SceneCloudOpticalImage &input) {
                const auto &image = input.image;
                return !input.source.asset_id.empty() && image.dimension == ImageDimension::d2 &&
                    image.dxgi_format == 61 && !image.srgb && image.selected_mip == 0 && image.mip_count != 0 &&
                    image.array_layers == 1 && image.width && image.height && image.depth == 1 &&
                    image.native_payload().size() == std::uint64_t(image.width) * image.height;
            };
            return is_r8(type_map) && is_r8(profiles) && profiles.image.width == 256;
        }
    };
    /** @brief 云密度的双频线性扰动参数，偏移为原 b3 输入的归一化坐标。 */
    struct SceneCloudLinearNoise {
        Vec3 offset{};
        float center = 0;
        [[nodiscard]] bool valid() const {
            return std::isfinite(center) && std::ranges::all_of(offset, [](float value) {
                return std::isfinite(value);
            });
        }
    };
    /** @brief 原云积分用于像素和时间采样的二维蓝噪声数组。 */
    struct SceneCloudJitter {
        SceneCloudOpticalImage texture;

        [[nodiscard]] bool valid() const {
            const auto &image = texture.image;
            return !texture.source.asset_id.empty() && image.dimension == ImageDimension::d2_array &&
                image.dxgi_format == 61 && !image.srgb && image.selected_mip == 0 && image.mip_count == 1 &&
                image.width == 128 && image.height == 128 && image.depth == 1 && image.array_layers == 64 &&
                image.native_payload().size() == 128u * 128u * 64u;
        }
    };
    /** @brief 云区域的球形权重。距离、球心和固定朝向使用来源空间。 */
    struct SceneCloudBlendSphere {
        Vec3 center{}, direction{};
        float squared_radius = 0;
        float distance_scale = 0, distance_offset = 0;
        float direction_scale = 0, direction_offset = 0;
        /// @brief 分别启用区域朝向和相机视线对球形权重的影响。
        bool fixed_direction = false, view_direction = false;
    };
    /** @brief 降低原区域内部权重的定向盒，位置与半长使用来源单位。 */
    struct SceneCloudBlendExclusion {
        std::array<Vec3, 3> axes{};
        Vec3 center{}, half_extent{}, negative_scale{}, positive_scale{};
    };
    /** @brief 按原连续权重影响云散射的空间形状。 */
    struct SceneCloudBlendShape {
        std::array<Vec4, 6> planes{};
        std::array<float, 6> plane_scales{};
        /// @brief 有球形参数时按球形求值，其余形状使用平面衰减乘积。
        std::optional<SceneCloudBlendSphere> sphere;
        std::vector<SceneCloudBlendExclusion> exclusions;
    };
    /** @brief 指定形状、混合顺序和方向散射倍率的区域行。 */
    struct SceneCloudBlendRegion {
        std::uint32_t shape = 0, priority = 0;
        float weight = 0, gain = 0;
    };
    /** @brief 普通参考环境内由相机位置和方向选择的云散射倍率。 */
    struct SceneCloudGainField {
        AssetRef source;
        float fallback_gain = 0;
        Vec3 minimum{}, maximum{};
        std::array<std::int32_t, 3> grid_origin{}, grid_step{};
        std::array<std::uint16_t, 3> grid_extent{};
        /// @brief 格内元素选择 cells，X 轴连续。格外或无分格时使用首个单元。
        std::vector<std::uint16_t> grid;
        /// @brief 各单元的 local_regions 索引，按来源顺序累加。
        std::vector<std::vector<std::uint16_t>> cells;
        std::vector<SceneCloudBlendRegion> local_regions, global_regions;
        std::vector<SceneCloudBlendShape> shapes;

        /** @brief 核验源空间坐标、形状参数和归档索引。 */
        [[nodiscard]] bool valid() const {
            const auto finite = [](const auto &lanes) {
                return std::ranges::all_of(lanes, [](float value) {
                    return std::isfinite(value);
                });
            };
            if (source.asset_id.empty() || !std::isfinite(fallback_gain) || fallback_gain < 0.f || !finite(minimum) ||
                !finite(maximum) || (grid.empty() && cells.size() > 1)) {
                return false;
            }
            if (!grid.empty()) {
                std::uint64_t count = 1;
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    if (minimum[axis] > maximum[axis] || grid_step[axis] <= 0 || grid_extent[axis] == 0) {
                        return false;
                    }
                    count *= grid_extent[axis];
                }
                if (grid.size() != count || !std::ranges::all_of(grid, [&](std::uint16_t cell) {
                    return cell < cells.size();
                })) {
                    return false;
                }
            }
            const auto valid_region = [&](const SceneCloudBlendRegion &region) {
                return region.shape < shapes.size() && region.priority < 4 && std::isfinite(region.weight) &&
                    region.weight >= 0.f && std::isfinite(region.gain) && region.gain >= 0.f;
            };
            return std::ranges::all_of(local_regions, valid_region) &&
                std::ranges::all_of(global_regions, valid_region) &&
                std::ranges::all_of(cells,
                    [&](const auto &cell) {
                return std::ranges::all_of(cell, [&](std::uint16_t region) {
                    return region < local_regions.size();
                });
            }) &&
                std::ranges::all_of(shapes, [&](const SceneCloudBlendShape &shape) {
                if (shape.sphere) {
                    const auto &sphere = *shape.sphere;
                    if (!finite(sphere.center) || !finite(sphere.direction) || sphere.squared_radius < 0.f ||
                        !finite(std::array{sphere.squared_radius,
                            sphere.distance_scale,
                            sphere.distance_offset,
                            sphere.direction_scale,
                            sphere.direction_offset})) {
                        return false;
                    }
                } else if (!std::ranges::all_of(shape.planes, finite) || !finite(shape.plane_scales)) {
                    return false;
                }
                return std::ranges::all_of(shape.exclusions, [&](const SceneCloudBlendExclusion &box) {
                    return std::ranges::all_of(box.axes, finite) && finite(box.center) && finite(box.half_extent) &&
                        finite(box.negative_scale) && finite(box.positive_scale);
                });
            });
        }
    };
    /** @brief 原云方向散射的来源、相函数与短射线参数。 */
    struct SceneCloudDirectLight {
        AssetRef configuration;
        SceneCloudOpticalImage phase_table;
        float gain = 0, anisotropy = 0, shadow_density_scale = 0;
        /// @brief 固定短射线的长度，单位为地图原始坐标。抖动采样分支从原云纹素大小求此值。
        float shadow_distance = 0;
        /// @brief 两个原解析相函数的参数及混合权重。缺省时读取原 HG 体纹理。
        std::optional<Vec4> phase_coefficients;
        bool jittered_shadow = false;

        bool valid() const {
            return !configuration.asset_id.empty() && valid_hg_phase_image(phase_table.source, phase_table.image) &&
                std::isfinite(gain) && gain >= 0 && std::isfinite(anisotropy) && anisotropy >= -1 && anisotropy <= 1 &&
                std::isfinite(shadow_density_scale) && shadow_density_scale >= 0 && std::isfinite(shadow_distance) &&
                shadow_distance >= 0 &&
                (!phase_coefficients || std::ranges::all_of(*phase_coefficients, [](float value) {
                return std::isfinite(value);
            }));
        }
    };
    /** @brief 静态有界云的类型、密度剖面、双频噪声和原始散射参数。 */
    struct SceneCloudOptics {
        SceneCloudOpticalImage type_map, profiles, noise_volume;
        Vec3 color{};
        /// @brief 原相函数的有符号角向参数。视线消光由局部密度积分决定。
        float phase_anisotropy = 0;
        /// @brief 早期密度偏置、强度、有理函数系数和剖面上限。
        Vec4 density{};
        /// @brief 前两项是归一化频率，第三项是噪声量。
        Vec3 noise{};
        /// @brief 原密度 mode 1 使用线性噪声；空值采用原 mode 0 的幂函数侵蚀。
        std::optional<SceneCloudLinearNoise> linear_noise;
        /// @brief 原云体可用稳定空间变换时的自遮挡密度倍率，缺省表示未准备。
        std::optional<float> ambient_occlusion_scale;
        /// @brief 已核验并绑定的方向光散射。仅在有真实场景灯时实际发光。
        std::optional<SceneCloudDirectLight> direct_light;

        /** @brief 验证前向密度路径消费的原始图像布局和系数域。 */
        bool valid() const {
            const auto image_matches = [](const SceneCloudOpticalImage &input,
                                           ImageDimension dimension,
                                           std::uint32_t format,
                                           std::uint32_t limit) {
                const auto &image = input.image;
                return !input.source.asset_id.empty() && image.dimension == dimension && image.dxgi_format == format &&
                    !image.srgb && image.selected_mip == 0 && image.mip_count == 1 && image.array_layers == 1 &&
                    image.width && image.height && image.depth && image.width <= limit && image.height <= limit &&
                    image.depth <= limit;
            };
            const auto nonnegative_finite = [](float value) {
                return std::isfinite(value) && value >= 0;
            };
            const auto &types = type_map.image;
            const auto &profile = profiles.image;
            const auto &volume = noise_volume.image;
            return image_matches(type_map, ImageDimension::d2, 56, 16384) && types.depth == 1 &&
                types.native_payload().size() == std::uint64_t(types.width) * types.height * 2 &&
                image_matches(profiles, ImageDimension::d2, 61, 16384) && profile.depth == 1 &&
                profile.native_payload().size() == std::uint64_t(profile.width) * profile.height &&
                image_matches(noise_volume, ImageDimension::d3, 98, 256) &&
                volume.native_payload().size() ==
                std::uint64_t((volume.width + 3) / 4) * ((volume.height + 3) / 4) * volume.depth * 16 &&
                std::ranges::all_of(color, nonnegative_finite) && std::isfinite(phase_anisotropy) &&
                std::ranges::all_of(density, nonnegative_finite) && density[3] > 0 && density[3] < 1 &&
                std::ranges::all_of(noise, nonnegative_finite) && noise[2] < 10 &&
                (!linear_noise || linear_noise->valid()) &&
                (!ambient_occlusion_scale ||
                    (nonnegative_finite(*ambient_occlusion_scale) && *ambient_occlusion_scale > 0)) &&
                (!direct_light || direct_light->valid());
        }
    };
    /** @brief 在各线性通道分别采样三维噪声的有界云密度输入。 */
    struct SceneCloudRgbNoise {
        SceneCloudOpticalImage noise_volume;
        Vec3 color{}, frequencies{};
        /// @brief 原局部密度的偏置、强度、有理函数系数与剖面倒数。
        Vec4 density{};
        float exponent = 0;
        /// @brief 按投影视锥和原图像尺寸求 mip 时使用的分辨率倍率。
        float lod_scale = 1;
        std::optional<SceneCloudDirectLight> direct_light;

        /** @brief 核验完整线性 BC7 体 mip 链及解析后的非负系数。 */
        bool valid() const {
            const auto &image = noise_volume.image;
            const auto nonnegative = [](float value) {
                return std::isfinite(value) && value >= 0;
            };
            const auto positive = [](float value) {
                return std::isfinite(value) && value > 0;
            };
            if (noise_volume.source.asset_id.empty() || image.dimension != ImageDimension::d3 ||
                image.dxgi_format != 98 || image.srgb || image.selected_mip != 0 || image.array_layers != 1 ||
                !image.width || !image.height || !image.depth || image.width > 256 || image.height > 256 ||
                image.depth > 256 || image.mip_count == 0 || image.mip_count > 9 ||
                image.native_mips().size() != image.mip_count || !std::ranges::all_of(color, nonnegative) ||
                !std::ranges::all_of(frequencies, positive) || !std::ranges::all_of(density, nonnegative) ||
                density[1] <= 0 || density[3] < 1 || !nonnegative(exponent) || !positive(lod_scale) ||
                (direct_light && !direct_light->valid())) {
                return false;
            }
            for (std::uint32_t level = 0; level < image.mip_count; ++level) {
                const auto &mip = image.native_mips()[level];
                const auto width = (std::max)(1u, image.width >> level);
                const auto height = (std::max)(1u, image.height >> level);
                const auto depth = (std::max)(1u, image.depth >> level);
                if (mip.level != level || mip.width != width || mip.height != height || mip.depth != depth ||
                    mip.array_layers != 1 ||
                    mip.bytes.size() != std::uint64_t((width + 3) / 4) * ((height + 3) / 4) * depth * 16) {
                    return false;
                }
            }
            return true;
        }
    };
    /** @brief 由地图作者数据声明的静态有符号距离场、坐标范围及可选光学参数。 */
    struct SceneCloudShape {
        AssetRef source, image_ref;
        ImageData distance_field;
        /// @brief 地图来源单位下的范围起点和三轴长度。
        Vec3 minimum{}, extent{};
        std::optional<SceneCloudOptics> optics;
        /// @brief 可独立于光学积分验证的原 R8 类型图和剖面。
        std::optional<SceneCloudProfile> profile;
        /// @brief 三通道有界密度使用独立的 R8 类型与垂直剖面。
        std::optional<SceneCloudRgbNoise> rgb_noise;

        /** @brief 检查几何预览可直接消费的来源、范围及 R8 原始纹理。 */
        bool valid() const {
            const auto &image = distance_field;
            return !source.asset_id.empty() && !image_ref.asset_id.empty() &&
                std::ranges::all_of(minimum,
                    [](float value) {
                return std::isfinite(value);
            }) &&
                std::ranges::all_of(extent,
                    [](float value) {
                return std::isfinite(value) && value > 0;
            }) &&
                image.dimension == ImageDimension::d3 && image.array_layers == 1 && image.mip_count == 1 &&
                image.selected_mip == 0 && image.dxgi_format == 61 && !image.srgb && image.width && image.height &&
                image.depth && image.width <= 65535 && image.height <= 65535 && image.depth <= 65535 &&
                image.native_payload().size() == std::uint64_t(image.width) * image.height * image.depth &&
                (!optics || optics->valid()) && (!profile || (!optics && profile->valid())) &&
                (!rgb_noise || (profile && rgb_noise->valid()));
        }
    };
    /** @brief 多个原始天气行的云体选择。空槽表示该行没有已准备的云体。 */
    struct SceneWeatherClouds {
        std::vector<SceneCloudShape> shapes;
        std::vector<std::optional<std::uint32_t>> rows;
        [[nodiscard]] bool valid() const {
            return rows.size() > 1 && !shapes.empty() &&
                std::ranges::all_of(rows,
                    [&](const auto &slot) {
                return !slot || *slot < shapes.size();
            }) &&
                std::ranges::all_of(shapes, &SceneCloudShape::valid);
        }
    };
    /** @brief 本分区的一条静态体光照采样位置。 */
    struct SceneBakedSample {
        /// @brief 将原始地图位置变换到归一化的三轴采样范围，每行作用于 (x, y, z, 1)。
        std::array<std::array<float, 4>, 3> rows{};
        /// @brief 体纹素坐标中的首个采样位置及采样跨度。
        std::array<std::uint16_t, 3> origin{}, span{};
    };
    /** @brief 经过源索引核对的一项模型放置与本区采样记录的关联。 */
    struct SceneBakedPlacement {
        std::uint32_t instance = 0, sample = 0;
    };
    /** @brief 描述从 RGB 球谐系数计算方向矩的颜色权重。 */
    enum class SceneBakedMomentWeight : std::uint8_t {
        /// @brief 按线性亮度加权。
        luminance,
        /// @brief 三个颜色通道直接求和。
        rgb_sum
    };
    /** @brief 地图分区内嵌的烘焙体纹理及其来源。 */
    struct SceneBakedLighting {
        AssetRef zone;
        /// @brief 分区在原 World 表中的索引。
        std::uint32_t partition = 0;
        /// @brief 分区内已声明的采样记录数，纹理与记录共享同一来源。
        std::uint32_t sample_count = 0;
        ImageData lighting, high_bands;
        /// @brief 保留分区记录序号。非静态或未建立的采样记录为空。
        std::vector<std::optional<SceneBakedSample>> samples;
        /// @brief 模型放置对本区记录的索引，使用 SceneGeometry::model_instances 的下标。
        std::vector<SceneBakedPlacement> placements;
        SceneBakedMomentWeight moment_weight = SceneBakedMomentWeight::luminance;

        /** @brief 核对两张线性三维纹理及系数页在原始体纹理中的排列。 */
        bool valid() const {
            const auto valid_image = [](const ImageData &image, std::uint32_t format) {
                return image.dimension == ImageDimension::d3 && image.dxgi_format == format && !image.srgb &&
                    image.width && image.width <= 65535 && image.height && image.height <= 65535 && image.depth &&
                    image.depth <= 65535 && image.array_layers == 1 && image.mip_count == 1 &&
                    image.selected_mip == 0 &&
                    image.native_payload().size() == 4ull * image.width * image.height * image.depth;
            };
            const std::array dimensions{lighting.width, lighting.height, lighting.depth};
            const bool known_weight =
                moment_weight == SceneBakedMomentWeight::luminance || moment_weight == SceneBakedMomentWeight::rgb_sum;
            return known_weight && !zone.asset_id.empty() && sample_count != 0 && valid_image(lighting, 26) &&
                valid_image(high_bands, 28) && high_bands.width == 2 * lighting.width &&
                high_bands.height == 3 * lighting.height && high_bands.depth == lighting.depth &&
                (samples.empty() || samples.size() == sample_count) &&
                std::ranges::all_of(samples,
                    [&](const std::optional<SceneBakedSample> &sample) {
                if (!sample) {
                    return true;
                }
                for (std::size_t axis = 0; axis < dimensions.size(); ++axis) {
                    if (std::uint32_t(sample->origin[axis]) + sample->span[axis] >= dimensions[axis] ||
                        !std::ranges::all_of(sample->rows[axis], [](float value) {
                        return std::isfinite(value);
                    })) {
                        return false;
                    }
                }
                return true;
            }) &&
                std::ranges::all_of(placements, [&](const SceneBakedPlacement &placement) {
                return placement.sample < samples.size() && samples[placement.sample].has_value();
            });
        }
    };
    /** @brief 可从原始表面 UV 采样的原生分区光照图层。 */
    struct SceneSurfaceLightmap {
        /** @brief 一组原始几何顶点的光照图坐标，与 SceneGeometry::meshes 的顶点顺序相同。 */
        struct Receiver {
            std::uint32_t mesh = 0;
            std::vector<Vec2> coordinates;
        };
        AssetRef zone;
        /// @brief 原 World 分区在原生表中的索引和该分区内的图集层号。
        std::uint32_t partition = 0, layer = 0;
        ImageData weight, lighting, direction;
        std::vector<Receiver> receivers;
        /** @brief 检查等尺寸线性光照图及其格式。 */
        bool valid(MeshView meshes) const {
            const auto valid_image = [&](const ImageData &image, std::uint32_t format) {
                return image.dimension == ImageDimension::d2 && image.width == lighting.width &&
                    image.height == lighting.height && image.width > 0 && image.height > 0 && image.depth == 1 &&
                    image.array_layers == 1 && image.mip_count == 1 && image.selected_mip == 0 && !image.srgb &&
                    image.dxgi_format == format && !image.native_payload().empty();
            };
            const bool compressed_channels = valid_image(weight, 80) && valid_image(direction, 83);
            const bool linear_channels = valid_image(weight, 61) && valid_image(direction, 49);
            const bool supported_images =
                (compressed_channels && (valid_image(lighting, 26) || valid_image(lighting, 95))) ||
                (linear_channels && valid_image(lighting, 26));
            return !zone.asset_id.empty() && !receivers.empty() && supported_images &&
                std::ranges::all_of(receivers, [&](const Receiver &surface) {
                return surface.mesh < meshes.size() &&
                    surface.coordinates.size() == meshes[surface.mesh].positions.size() &&
                    std::ranges::all_of(surface.coordinates, [](const Vec2 &uv) {
                    return std::isfinite(uv[0]) && std::isfinite(uv[1]);
                });
            });
        }
    };
    /** @brief 贴花材质实际声明的原生图像及冻结来源。 */
    struct SceneDecalTexture {
        AssetRef source;
        /// @brief 同一冻结图像可由多个分区持有；各分区仍保留自己的完整来源引用。
        std::shared_ptr<const ImageData> image;
    };
    /// @brief 贴花遮罩槽的原始来源选择。
    enum class SceneDecalMaskOrigin : std::uint8_t {
        asset,
        coverage,
        code_image
    };
    /// @brief 贴花投影法线与接收面法线的已核验合成方式。
    enum class SceneDecalNormalMode : std::uint8_t {
        interpolate,
        add_vector,
        add_in_source_plane
    };
    /** @brief 静态投影贴花使用的已冻结材质、遮罩及表面资源。 */
    struct SceneDecalImages {
        AssetRef material_binding, material;
        /// @brief 独立遮罩资产的来源。原生分支选择覆盖图或代码图像时为空。
        AssetRef mask;
        SceneDecalMaskOrigin mask_origin = SceneDecalMaskOrigin::asset;
        AssetRef color_image, coverage_image, modulation_image, mask_image;
        /// @brief 颜色贴图的原始 RGB 调制系数，取值范围为 [0, 1]。空 modulation_image 表示整张贴图使用同一系数。
        Vec3 modulation_color{};
        /// @brief 使用 G/A 八面体法线的原始线性合并表面图。无此输入时仅准备颜色投影。
        AssetRef surface_image;
        /// @brief 合并表面图中心化后的原始法线增益，取值范围为 [0, 1]。
        float projected_normal_strength = 0.0f;
        /// @brief 增益和偏移分别作用于颜色图 A 与表面图 R，结果为原着色器的反射率和光泽。
        std::optional<Vec2> projected_reflectance_range, projected_gloss_range;
    };
    /** @brief 静态贴花的世界到投影空间的变换，以及两组原始纹理坐标。 */
    struct SceneDecalProjection {
        std::uint32_t record_index = 0, images = 0;
        /// @brief 对地图来源单位的位置 (x, y, z, 1) 求点积；投影坐标三轴均取 [0, 1)。
        std::array<std::array<float, 4>, 3> projection_rows{};
        /// @brief 原始地图坐标中的单位朝向，与表面法线作有符号点积。
        Vec3 facing{};
        /// @brief 两组纹理 UV 的 2×3 仿射行，各行作用于 (投影 u, 投影 v, 1)。
        std::array<std::array<float, 3>, 2> surface_uv{}, mask_uv{};
        /// @brief 原始按轴边缘衰减比例，应用于投影空间距边的归一化坐标。
        Vec3 edge_fade{};
        /// @brief 遮罩取样的下界、上界与增益，取值单位与原始采样一致。
        Vec3 mask_range{};
        /// @brief 原始地图坐标中的中心和最大面内半长，用于计算摄像机距离。
        Vec3 center{};
        float plane_radius = 0;
        /// @brief 原始不透明度、作用于距离的倍率及原始 LOD 渐隐档位。
        float opacity = 1, distance_scale = 0;
        std::uint8_t distance_class = 0;
        /// @brief 原始法线合成方式。面内相加在地图 XY 轴执行，归一化后再按遮罩权重插值。
        SceneDecalNormalMode normal_mode = SceneDecalNormalMode::interpolate;
    };

    /// @brief 来源空间的静态贴花保守包围盒。
    struct SceneProjectionBounds {
        Vec3 min, max;
    };

    /// @brief 根据投影行反求来源空间保守范围，供纹理调度与绘制共同使用。
    inline SceneProjectionBounds projection_bounds(const SceneDecalProjection &source) {
        // 前两行将平面全宽映射到 [0, 1]，第三行将有符号半深映射到 [-1, 1]。
        Vec3 radius{};
        for (std::size_t s = 0; s < source.projection_rows.size(); ++s) {
            const auto &axis = source.projection_rows[s];
            const float squared = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
            const float half = (s == 2 ? 1.0f : 0.5f) / squared;
            for (std::size_t n = 0; n < radius.size(); ++n) {
                radius[n] += std::abs(axis[n]) * half;
            }
        }
        SceneProjectionBounds bounds;
        for (std::size_t n = 0; n < radius.size(); ++n) {
            const float padding = 0.001f + std::abs(source.center[n]) * 0.000001f;
            bounds.min[n] = source.center[n] - radius[n] - padding;
            bounds.max[n] = source.center[n] + radius[n] + padding;
        }
        return bounds;
    }

    /** @brief 一个地图静态分区中已准备颜色或表面投影的贴花。 */
    struct SceneDecals {
        AssetRef zone;
        /// @brief 分区在原 World 表中的原始索引。
        std::uint32_t partition = 0;
        /// @brief 原始分区的记录总数，包含当前着色分支不支持的记录。
        std::uint32_t source_count = 0;
        std::vector<SceneDecalImages> images;
        std::vector<SceneDecalProjection> volumes;
        /// @brief 归档的各唯一原生图像，按完整来源引用绑定到材质使用的图像槽。
        std::vector<SceneDecalTexture> textures;

        /** @brief 核验分区、图像引用及颜色和表面投影的归档合同。 */
        bool valid() const {
            const auto finite = [](auto values) {
                return std::ranges::all_of(values, [](float value) {
                    return std::isfinite(value);
                });
            };
            const auto unit = [](float value) {
                return std::isfinite(value) && value >= 0 && value <= 1;
            };
            const auto available = [&](const AssetRef &ref) {
                return !ref.asset_id.empty() &&
                    (textures.empty() ||
                        std::ranges::find(textures, ref, &SceneDecalTexture::source) != textures.end());
            };
            return !zone.asset_id.empty() && source_count != 0 && !images.empty() && !volumes.empty() &&
                volumes.size() <= source_count &&
                std::ranges::all_of(images,
                    [&](const SceneDecalImages &input) {
                const bool has_color = !input.color_image.asset_id.empty();
                const bool has_surface = !input.surface_image.asset_id.empty();
                const bool mask_valid =
                    (input.mask_origin == SceneDecalMaskOrigin::asset && !input.mask.asset_id.empty()) ||
                    (input.mask_origin == SceneDecalMaskOrigin::coverage && input.mask.asset_id.empty() &&
                        input.mask_image == input.coverage_image) ||
                    (input.mask_origin == SceneDecalMaskOrigin::code_image && input.mask.asset_id.empty());
                return !input.material_binding.asset_id.empty() && !input.material.asset_id.empty() && mask_valid &&
                    (has_color || has_surface) && (!has_color || available(input.color_image)) &&
                    available(input.coverage_image) && (!has_surface || available(input.surface_image)) &&
                    (input.modulation_image.asset_id.empty() || available(input.modulation_image)) &&
                    available(input.mask_image) && std::ranges::all_of(input.modulation_color, unit) &&
                    unit(input.projected_normal_strength) &&
                    (!input.projected_reflectance_range ||
                        (has_color && std::ranges::all_of(*input.projected_reflectance_range, unit))) &&
                    (!input.projected_gloss_range ||
                        (has_surface && std::ranges::all_of(*input.projected_gloss_range, unit)));
            }) &&
                std::ranges::all_of(volumes,
                    [&](const SceneDecalProjection &volume) {
                const auto length = std::hypot(volume.facing[0], volume.facing[1], volume.facing[2]);
                return volume.record_index < source_count && volume.images < images.size() &&
                    std::abs(length - 1.0f) < 0.01f && std::ranges::all_of(volume.projection_rows, finite) &&
                    std::ranges::all_of(volume.surface_uv, finite) && std::ranges::all_of(volume.mask_uv, finite) &&
                    finite(volume.edge_fade) && volume.mask_range[0] >= 0 && volume.mask_range[1] <= 1 &&
                    volume.mask_range[0] < volume.mask_range[1] && std::isfinite(volume.mask_range[2]) &&
                    volume.mask_range[2] > 0 && finite(volume.center) && std::isfinite(volume.plane_radius) &&
                    volume.plane_radius >= 0 && unit(volume.opacity) && std::isfinite(volume.distance_scale) &&
                    volume.distance_scale >= 0 && volume.distance_class < 3 &&
                    volume.normal_mode <= SceneDecalNormalMode::add_in_source_plane;
            }) &&
                std::ranges::all_of(textures, [](const SceneDecalTexture &texture) {
                const auto &image = texture.image;
                return !texture.source.asset_id.empty() && image && image->dimension == ImageDimension::d2 &&
                    image->array_layers == 1 && image->depth == 1 && image->width && image->height &&
                    image->selected_mip && *image->selected_mip < image->mip_count && !image->native_payload().empty();
            });
        }
    };
    /**
     * @brief 场景网格、模型与放置数据及其原始材质键。
     */
    struct SceneGeometry {
        /// @brief 提供方核验的每米来源单位数；0 表示未知，不改变原始坐标。
        float source_units_per_meter = 0;
        std::string logical_key;
        SceneMeshes meshes;
        std::vector<std::optional<std::string>> material_keys;
        std::vector<SceneInstance> instances;
        std::vector<SceneModel> models;
        std::vector<SceneModelInstance> model_instances;
        std::vector<ScenePartition> partitions;
        std::vector<DataDiagnostic> diagnostics;
        std::optional<SceneSky> sky;
        std::optional<ScenePanoramaSky> panorama_sky;
        std::optional<DataDiagnostic> sky_issue;
        std::optional<SceneWater> water;
        std::optional<SceneDirectionalLight> directional_light;
        std::optional<SceneColorGrade> color_grade;
        std::optional<SceneVeil> veil;
        std::optional<SceneLocalExposure> local_exposure;
        std::optional<SceneAtmosphericFog> atmospheric_fog;
        std::optional<SceneCloudShape> cloud_shape;
        std::optional<SceneLocalLighting> local_lighting;
        std::vector<SceneDecals> decals;
        std::vector<SceneBakedLighting> baked_lighting;
        /// @brief 供动态对象取样的空间光照来源，布局由对应格式和管线解释。
        std::vector<ProviderPayload> illumination_fields;
        /// @brief 不可变的场景特效来源。运行实例和视图资源由对应管线单独持有。
        std::vector<ProviderPayload> effect_sources;
        /// @brief 非网格特效请求的原生二维图像，按当前场景外观表去重。
        std::vector<std::uint32_t> effect_images;
        std::vector<SceneSurfaceLightmap> surface_lightmaps;
        std::optional<SceneWeather> weather;
        std::optional<SceneGlobalWind> global_wind;
        std::optional<SceneProjectedWeather> projected_weather;
        /// @brief 原生竖直方向，供观察镜头使用，原始放置和几何保留来源坐标。
        SourceUpAxis source_up_axis = SourceUpAxis::unspecified;
        std::optional<SceneWeatherClouds> weather_clouds;
        /// @brief 按源场景优先级排序的非默认天空区及其共用图集。
        std::vector<SceneSky> sky_alternatives;
        std::vector<SceneSkyRegion> sky_regions;
        std::optional<SceneDirectionalLighting> directional_lighting;
        std::optional<SceneEnvironmentOverrides> environment_overrides;
        std::optional<SceneFallbackProbes> fallback_probes;
        /// @brief 场景共用的烘焙照度解码倍率。独立光照状态可提供自己的尺度。
        std::optional<float> baked_light_scale;
        std::vector<SceneMediumBox> medium_boxes;
        std::optional<SceneExposureCurve> exposure_curve;
        /// @brief 由同一原始 Vision 与 Fogspline 绑定的其他可选雾状态。
        std::vector<SceneAtmosphericFog> atmospheric_fog_states;
        std::optional<SceneCloudProbeGain> cloud_probe_gain;
        /// @brief 原空间区具有不同方向散射倍率时保存连续选择。
        std::optional<SceneCloudGainField> cloud_gain_field;
        /// @brief 多个天气云体共用的原代码图。各云体保留自己的自遮挡倍率。
        std::optional<SceneCloudJitter> cloud_jitter;
        /// @brief 世界表选定的反射探针及着色纹理的完整原生来源。
        std::optional<SceneReflectionProbes> reflection_probes;
        /// @brief 普通静态天空间接光的原图和重建参数。
        std::optional<SceneSkySvd> sky_svd;
        /// @brief 原虚拟纹理页的来源、范围及冻结驻留图层。
        std::optional<SceneVirtualTextureSource> virtual_texture;
        /// @brief 原地形层及程序化贴花合成使用的冻结图像引用，独立于地图颜色索引页。
        std::optional<SceneTerrainTextureBindings> terrain_texture_bindings;
        bool validate(diagnostics::Failure &operation_failure) const {
            if (!std::isfinite(source_units_per_meter) || source_units_per_meter < 0) {
                operation_failure = {"invalid_source_scale",
                    "Source units per metre must be finite and nonnegative; zero means unknown"};
                return false;
            }
            if (!valid_source_up_axis(source_up_axis)) {
                operation_failure = {"invalid_source_axis", "Source up axis declaration is invalid"};
                return false;
            }

            const auto invalid = [](localization::Text reason) {
                return diagnostics::Failure{"invalid_content", std::move(reason)};
            };
            if (reflection_probes && !reflection_probes->valid()) {
                operation_failure = invalid("Scene reflection probe source or lookup image is invalid");
                return false;
            }
            if (sky_svd && !sky_svd->valid()) {
                operation_failure = invalid("Scene sky SVD source or reconstruction inputs are invalid");
                return false;
            }
            if (virtual_texture && !virtual_texture->valid()) {
                operation_failure = invalid("Scene virtual texture source or resident pages are invalid");
                return false;
            }
            if (terrain_texture_bindings && !terrain_texture_bindings->valid()) {
                operation_failure = invalid("Scene terrain texture source or binding indices are invalid");
                return false;
            }
            if (exposure_curve && !exposure_curve->valid()) {
                return false;
            }
            if (!std::ranges::all_of(medium_boxes, &SceneMediumBox::valid)) {
                return false;
            }
            if (baked_light_scale && (!std::isfinite(*baked_light_scale) || *baked_light_scale <= 0.f)) {
                operation_failure = invalid("Invalid baked illumination scale");
                return false;
            }
            if (fallback_probes && !std::ranges::all_of(fallback_probes->states, [](const auto &state) {
                return !state.sky_textures || (state.sky_texture_gate == true && state.sky_textures->valid());
            })) {
                operation_failure = invalid("Scene high sky fallback texture source is invalid");
                return false;
            }
            if (fallback_probes && fallback_probes->root_view_regions &&
                !std::ranges::all_of(fallback_probes->root_view_regions->rows, [](const auto &region) {
                return !region || region->valid();
            })) {
                operation_failure = invalid("Scene sky fallback view region bounds are invalid");
                return false;
            }
            if (!std::ranges::all_of(atmospheric_fog_states, &SceneAtmosphericFog::valid)) {
                operation_failure = invalid("Scene atmospheric fog states contain an invalid source or curve");
                return false;
            }
            if (cloud_probe_gain) {
                const auto &gain = *cloud_probe_gain;
                if (gain.configuration.asset_id.empty() || !std::isfinite(gain.gain) || gain.gain < 0 ||
                    (gain.camera_phase &&
                        (!gain.world_fallback_partition || !std::isfinite(*gain.camera_phase) ||
                            std::abs(*gain.camera_phase) > 1))) {
                    operation_failure =
                        invalid("Scene cloud probe gain has an invalid original configuration or value");
                    return false;
                }
                if (gain.world_fallback_partition &&
                    (gain.world_fallback_partition->asset_id.empty() || !fallback_probes ||
                        (gain.camera_phase ? fallback_probes->variants.size() != 1
                                           : fallback_probes->states.size() != 1 ||
                                    !fallback_probes->states.front().scale_exponent))) {
                    operation_failure = invalid("Scene cloud lighting has an invalid World fallback probe binding");
                    return false;
                }
            }
            if (projected_weather && (!projected_weather->valid() || weather)) {
                operation_failure = invalid("Scene projected weather has an invalid source or projection");
                return false;
            }
            if (directional_light && !directional_light->valid()) {
                operation_failure = invalid("Scene directional light has an invalid source or authored value");
                return false;
            }
            if (directional_lighting &&
                (directional_lighting->collision.asset_id.empty() || directional_lighting->rows.empty() ||
                    !std::ranges::all_of(directional_lighting->rows, [](const SceneDirectionalLightSelection &row) {
                return (!row.light || (row.selector && row.light->valid())) &&
                    (!row.sun_angular_diameter_degrees || std::isfinite(*row.sun_angular_diameter_degrees)) &&
                    (!row.water_sun_smoothness_scale || (row.light && std::isfinite(*row.water_sun_smoothness_scale)));
            }) || !std::ranges::all_of(sky_regions, [&](const SceneSkyRegion &region) {
                return region.row < directional_lighting->rows.size();
            }))) {
                operation_failure = invalid("Scene directional lighting has invalid original environment selections");
                return false;
            }
            if (local_lighting &&
                (local_lighting->source.asset_id.empty() ||
                    (!local_lighting->area && local_lighting->spot_lights.empty() &&
                        local_lighting->point_lights.empty()) ||
                    !std::ranges::all_of(local_lighting->spot_lights, &SceneSpotLight::valid) ||
                    !std::ranges::all_of(local_lighting->point_lights, &ScenePointLight::valid) ||
                    !std::ranges::all_of(local_lighting->profiles, &SceneLightProfile::valid) ||
                    !std::ranges::all_of(local_lighting->point_lights, [&](const ScenePointLight &light) {
                return !light.profile || light.profile->layer < local_lighting->profiles.size();
            }) || (local_lighting->area && !local_lighting->area->valid()))) {
                operation_failure = invalid("Scene local lighting has an invalid source or light");
                return false;
            }
            if (color_grade) {
                const auto &grade = *color_grade;
                const auto &image = grade.image;
                if (grade.configuration.asset_id.empty() || grade.source.asset_id.empty() ||
                    grade.image_ref.asset_id.empty() || image.dimension != ImageDimension::d3 || image.srgb ||
                    image.width != 32 || image.height != 32 || image.depth != 32 || image.array_layers != 1 ||
                    image.selected_mip != 0 || image.native_payload().empty()) {
                    operation_failure = invalid("Scene color grade has an invalid source or volume layout");
                    return false;
                }
            }
            if (atmospheric_fog && !atmospheric_fog->valid()) {
                operation_failure = invalid("Scene atmospheric fog has an invalid source, curve or scattering value");
                return false;
            }
            if (veil && !veil->valid()) {
                operation_failure = invalid("Scene veil has an invalid Vision source or weight");
                return false;
            }
            if (local_exposure && !local_exposure->valid()) {
                operation_failure = invalid("Scene local exposure has an invalid Vision source or parameters");
                return false;
            }
            if (global_wind && !global_wind->valid()) {
                operation_failure = invalid("Scene global wind has an invalid source, layout or authored value");
                return false;
            }
            if (weather && !weather->valid()) {
                operation_failure = {"invalid_content", "Map weather has invalid authored rows or source references"};
                return false;
            }
            if (cloud_shape && !cloud_shape->valid()) {
                operation_failure = invalid("Scene cloud shape has an invalid source, extent or distance texture");
                return false;
            }
            if (cloud_jitter && !cloud_jitter->valid()) {
                operation_failure = invalid("Scene cloud jitter does not contain its original image array");
                return false;
            }
            if (weather_clouds &&
                (cloud_shape || !weather_clouds->valid() ||
                    (weather && weather->rows.size() != weather_clouds->rows.size()))) {
                operation_failure = invalid("Scene cloud weather selections differ from their authored rows");
                return false;
            }
            if (cloud_gain_field && ((!cloud_shape && !weather_clouds) || !cloud_gain_field->valid())) {
                operation_failure = invalid("Scene cloud directional gain field has invalid spatial inputs");
                return false;
            }
            if (std::ranges::any_of(decals, [](const auto &partition) {
                return !partition.valid();
            })) {
                operation_failure = invalid("Scene decals have an invalid source or projection");
                return false;
            }
            if (!baked_lighting.empty()) {
                std::vector<bool> assigned(model_instances.size());
                for (const auto &volume : baked_lighting) {
                    if (!volume.valid()) {
                        operation_failure = invalid("Scene baked lighting has an invalid volume layout");
                        return false;
                    }
                    for (const auto &placement : volume.placements) {
                        if (placement.instance >= assigned.size() || assigned[placement.instance]) {
                            operation_failure = invalid("Scene baked lighting has an invalid or repeated placement");
                            return false;
                        }
                        assigned[placement.instance] = true;
                    }
                }
            }
            if (!surface_lightmaps.empty()) {
                std::vector<bool> assigned(meshes.size());
                for (const auto &atlas : surface_lightmaps) {
                    if (!atlas.valid(meshes)) {
                        operation_failure = invalid("Scene surface lightmap has an invalid source, atlas or receiver");
                        return false;
                    }
                    for (const auto &receiver : atlas.receivers) {
                        if (assigned[receiver.mesh]) {
                            operation_failure = invalid("Scene surface has more than one lightmap receiver binding");
                            return false;
                        }
                        assigned[receiver.mesh] = true;
                    }
                }
            }
            if (water &&
                (water->source.asset_id.empty() || !std::isfinite(water->tile_size) || water->tile_size <= 0 ||
                    water->tiles.empty() || water->masks.empty())) {
                operation_failure = invalid("Scene water reference has no valid source or tile set");
                return false;
            }
            if (water && std::ranges::any_of(water->tiles, [&](const SceneWaterTile &tile) {
                return tile.mask >= water->masks.size() || tile.layer >= water->masks[tile.mask].image.array_layers ||
                    (tile.height &&
                        (tile.height->image >= water->height_maps.size() ||
                            tile.height->layer >= water->height_maps[tile.height->image].image.array_layers ||
                            !std::isfinite(tile.height->scale) || tile.height->scale == 0)) ||
                    (tile.flow &&
                        (tile.flow->image >= water->flow_maps.size() ||
                            tile.flow->layer >= water->flow_maps[tile.flow->image].image.array_layers)) ||
                    !std::ranges::all_of(tile.origin, [](float value) {
                    return std::isfinite(value);
                });
            })) {
                operation_failure = invalid("Scene water has an invalid tile origin or texture layer");
                return false;
            }
            if (water && !water->valid_optics()) {
                operation_failure = invalid("Scene water optical layer refers to invalid source parameters or texture");
                return false;
            }
            if (water && !water->valid_wave_shore()) {
                operation_failure = invalid("Scene water has an invalid native wave shoreline input");
                return false;
            }
            if (water && std::ranges::any_of(water->tiles, [&](const SceneWaterTile &tile) {
                return (tile.depth && !water->valid_tile_depth(*tile.depth)) ||
                    (tile.wave_depth && !water->valid_tile_depth(*tile.wave_depth)) ||
                    (tile.thin_film_depth && !water->valid_tile_depth(*tile.thin_film_depth));
            })) {
                operation_failure = invalid("Scene water has an invalid native tile depth input");
                return false;
            }
            if (water && std::ranges::any_of(water->flow_maps, [](const SceneWaterImage &texture) {
                const auto &image = texture.image;
                const bool flow = image.dxgi_format == 83 && !image.srgb && image.selected_mip == 0 &&
                    image.dimension == ImageDimension::d2_array && !image.native_payload().empty();
                return texture.source.asset_id.empty() || (!flow && texture.constant_red() != 0);
            })) {
                operation_failure = invalid("Scene water has an invalid native flow image");
                return false;
            }
            if (water && water->flow_velocity_scale && !std::isfinite(*water->flow_velocity_scale)) {
                operation_failure = invalid("Scene water has an invalid native flow speed");
                return false;
            }
            if (water && water->moving_normal_distance) {
                const auto &distance = *water->moving_normal_distance;
                if (!std::isfinite(distance[0]) || !std::isfinite(distance[1]) || distance[0] < 0 ||
                    distance[1] <= distance[0] || water->texture_extent == 0 || !water->flow_velocity_scale) {
                    operation_failure = invalid("Scene water has invalid native moving-normal frame parameters");
                    return false;
                }
            }
            if (water && (!std::isfinite(water->height_uv[0]) || !std::isfinite(water->height_uv[1]))) {
                operation_failure = invalid("Scene water has invalid texture coordinates");
                return false;
            }
            if ((sky && (sky_issue || !sky->valid())) || !std::ranges::all_of(sky_alternatives, &SceneSky::valid)) {
                operation_failure = invalid("Scene sky has an invalid source, atlas, radiance scale or interval");
                return false;
            }
            if (!std::ranges::all_of(sky_regions, [&](const SceneSkyRegion &region) {
                return region.row && !region.groups.empty() &&
                    (!region.atlas ||
                        (*region.atlas == 0 ? sky.has_value() : *region.atlas <= sky_alternatives.size())) &&
                    std::ranges::all_of(region.groups, [](const auto &group) {
                    return std::ranges::all_of(group, [](const auto &plane) {
                        return std::ranges::all_of(plane, [](float coefficient) {
                            return std::isfinite(coefficient);
                        });
                    });
                });
            })) {
                operation_failure = invalid("Scene sky region has invalid planes or a missing atlas");
                return false;
            }
            if (panorama_sky) {
                const auto &panorama = *panorama_sky;
                const auto finite = [](float value) {
                    return std::isfinite(value);
                };
                if (sky || sky_issue || panorama.profile.asset_id.empty() ||
                    !std::ranges::all_of(panorama.panorama_uv, finite) ||
                    !std::ranges::all_of(panorama.gradient_uv, finite) ||
                    !std::ranges::all_of(panorama.solar_scattering, finite) ||
                    (panorama.distant_lighting && !panorama.distant_lighting->valid()) ||
                    !std::ranges::all_of(panorama.direction_luminance, finite) ||
                    !finite(panorama.preview_radiance_scale) || panorama.preview_radiance_scale <= 0 ||
                    !std::ranges::all_of(panorama.rotation_blend, finite) ||
                    std::ranges::any_of(panorama.images,
                        [](const auto &ref) {
                    return ref.asset_id.empty();
                }) ||
                    std::ranges::any_of(panorama.textures, [](const auto &image) {
                    return image.dimension != ImageDimension::d2 || image.srgb || image.native_payload().empty();
                })) {
                    operation_failure = invalid("Scene panorama sky has an invalid original image or projection");
                }
            }
            if (environment_overrides) {
                const auto &states = *environment_overrides;
                if (!states.first_row || states.sky_atlases.empty() ||
                    !std::ranges::all_of(sky_regions,
                        [&](const SceneSkyRegion &region) {
                    return region.row < states.first_row;
                }) ||
                    (directional_lighting &&
                        directional_lighting->rows.size() != states.first_row + states.sky_atlases.size()) ||
                    !std::ranges::all_of(states.sky_atlases, [&](std::optional<std::uint32_t> atlas) {
                    return !atlas || (*atlas == 0 ? sky.has_value() : *atlas <= sky_alternatives.size());
                })) {
                    operation_failure = invalid("Scene environment states have invalid row or atlas bindings");
                    return false;
                }
            }
            const auto transform = [&](const SceneTransform &m) -> bool {
                if (!std::ranges::all_of(m,
                        [](float v) {
                    return std::isfinite(v);
                }) ||
                    m[3] != 0 || m[7] != 0 || m[11] != 0 || m[15] != 1) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.scene.scene_instance_transform_is_not_finite_affine"));
                    return false;
                }
                return true;
            };
            const bool independent_effect = !effect_sources.empty() &&
                (std::ranges::any_of(models, &SceneModel::dynamic_instances) ||
                    (meshes.empty() && !effect_images.empty()));
            if (logical_key.empty() || (instances.empty() && model_instances.empty() && !independent_effect)) {
                operation_failure =
                    invalid(qcodex::localization::message("message.scene.scene_has_no_placed_geometry"));
                return false;
            }
            for (std::size_t i = 0; i < meshes.size(); ++i) {
                if (!meshes[i].validate(operation_failure)) {
                    return false;
                }

                if (meshes.slot(i) >= material_keys.size()) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.scene.scene_material_slot_is_out_of_range"));
                    return false;
                }
            }
            for (const auto &instance : instances) {
                if (instance.mesh_index >= meshes.size() || instance.partition >= partitions.size()) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.scene.scene_mesh_instance_is_out_of_range"));
                    return false;
                }
                if (!transform(instance.transform)) {
                    return false;
                }
            }
            for (const auto &model : models) {
                if (model.lods.empty() || !std::isfinite(model.reference_vertical_fov_radians) ||
                    model.reference_vertical_fov_radians <= 0 || model.reference_vertical_fov_radians >= 3.141592654f) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.scene.scene_model_lod_reference_is_invalid"));
                    return false;
                }
                for (const auto &lod : model.lods) {
                    if (!std::isfinite(lod.max_distance) || lod.max_distance < 0) {
                        operation_failure =
                            invalid(qcodex::localization::message("message.scene.scene_model_lod_distance_is_invalid"));
                        return false;
                    }
                    for (auto mesh : lod.meshes) {
                        if (mesh >= meshes.size()) {
                            operation_failure = invalid(
                                qcodex::localization::message("message.scene.scene_model_lod_mesh_is_out_of_range"));
                            return false;
                        }
                    }
                }
            }
            for (const auto &instance : model_instances) {
                if (instance.model_index >= models.size() || instance.partition >= partitions.size()) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.scene.scene_model_instance_is_out_of_range"));
                    return false;
                }
                if (!transform(instance.transform)) {
                    return false;
                }
            }
            return true;
        }
    };
    /** @brief 来源有序槽中的显式场景变体选择。 */
    struct SceneVariantSelection {
        /// @brief 来源有序槽以及槽内变体的零基序号。
        std::uint32_t slot, variant;
    };

    /** @brief 原始载具坐标中的车体运动输入。前向为原始变换的前向列。 */
    struct VehicleTrackBodyMotion {
        Vec3 angular_velocity, linear_velocity, forward;
    };

    /** @brief 原生悬挂查询的一次结果。命中距离以米计，无命中和待完成分别保留原查询状态。 */
    struct VehicleSuspensionContact {
        enum class State {
            hit,
            miss,
            pending
        };

        State state;
        float distance_metres = 0.0f;
    };

    /** @brief 原负重轮程序从有效实体读取的种子和侧别健康值。 */
    struct VehicleRoadWheelState {
        /// @brief 原载具实体的 32 位随机种子输入。
        std::uint32_t entity_seed;
        /// @brief 左、右原区域的归一化健康值，范围为 [0, 1]。
        std::array<float, 2> side_health;
    };

    /** @brief 履带重放的一步。时间以秒计，轮速输入沿用来源回调的顺序和标量单位。 */
    struct VehicleTrackMotionStep {
        float delta_seconds;
        std::variant<std::array<float, 2>, VehicleTrackBodyMotion> motion;
        /// @brief 左、右侧各按原编译图的负重轮顺序排列。空值沿用上一帧输入状态。
        std::optional<std::array<std::vector<VehicleSuspensionContact>, 2>> suspension_contacts;
        /// @brief 本步原负重轮局部写入所需的运行时输入。空值保留上次已回放的局部写入。
        std::optional<VehicleRoadWheelState> road_wheel_state;
    };

    /// @brief 来源空间模型边界。对于已经变形到世界空间的实例，配套变换为单位矩阵。
    struct SceneModelBounds {
        Vec3 minimum{}, maximum{};
    };

    /**
     * @brief 按模型声明选择本批次需要的档。返回值第 n 位请求原始第 n 档，零表示跳过此放置。
     * @note 仅同步借用，最多 32 档。边界缺失时保留候选，不能据此判定不可见。
     */
    using SceneLodSelection = std::function<std::uint32_t(const SceneModelBounds *,
        const SceneTransform &,
        std::span<const float>,
        float reference_vertical_fov_radians)>;

    /// @brief 仅对相机可见性有要求的投影体。未指定时全部保留。
    using SceneProjectionSelection = std::function<bool(const SceneProjectionBounds &)>;

    struct SourceGeometryPreview;

    /** @brief 场景外观、图像、引用和已声明的原生选择值。 */
    struct SceneReadOptions {
        bool materials = false, shaders = false, images = false;
        StreamProgressSink stream_progress;
        ImageReadOptions image_options;
        bool all_images = false;
        bool discover_references = false;
        bool inspect_materials = false;
        /// @brief FF25 地图基础预览只准备普通静模最粗可读档，保留原生 LOD 档号和阈值。
        bool coarse_static_lods = false;
        /// @brief 视图驱动的地图读取请求，空时读取独立文档所需内容。
        SceneLodSelection select_model_lods;
        SceneProjectionSelection select_projection;
        /// @brief 仅为首帧取景读取世界表面与灯光。需要绑定原始来源才能加载其余地图资源。
        bool map_overview = false;
        /// @brief 当前场景消费者需要静态投射体及其纹理。独立读取默认保留完整输入。
        bool static_decals = true;
        /// @brief 同步读取期间借用原地图取景来源。提供方核验后才可复用，不参与来源选择。
        const SourceGeometryPreview *map_base = nullptr;
        /// @brief FF25 地图普通二维材质纹理的首开长边上限；从选中 mip 保留至最粗级。
        std::optional<std::uint32_t> base_material_texture_edge;
        /// @brief 可选的本次预览读取进度；不参与来源选择或缓存身份。
        GeometryReadProgressSink read_progress;
        /// @brief 原生模式声明的零基序号；空值请求无模式条件的场景内容。
        std::optional<std::uint32_t> mode_ordinal;
        /// @brief 显式选择世界原始成员表中的环境预设序号。空值沿提供方的原始环境选择准备。
        std::optional<std::uint32_t> environment_member;
        /// @brief BF 单帧 PCSS 的比较与搜索次数、尺度、上限、角度（度）、近层倍率及起始噪声层。
        std::optional<std::array<float, 7>> shadow_sampling;
        /// @brief 独立场景显式绑定的同目录视觉环境预设或世界环境来源。由来源提供方复核身份和适用范围。
        std::optional<AssetRef> visual_environment;
        /// @brief 原生槽中的显式选择。每个槽至多一项，未列出的槽继续按来源准备。
        std::vector<SceneVariantSelection> variant_selections;
        /// @brief 同安装中显式选取的原始载具配置。提供方核对它指向当前载具后为未指定槽准备部件。
        std::optional<AssetRef> vehicle_context;
        /// @brief 左、右履带各一项归一化相位。显式值替换参考帧中的对应原生材质参数。
        std::optional<std::array<float, 2>> vehicle_track_phases;
        /// @brief 从原始参考状态依序重放至预览帧，与显式相位互斥。支持的运动输入由来源提供方核验。
        std::vector<VehicleTrackMotionStep> vehicle_track_motion;
        /// @brief 角色来源声明的徽章部件包 URI；由提供方核对类别、素材与当前场景类型。
        std::vector<std::string> character_patch_bundles;
        /// @brief 预览显式提供的左右眼双轴控制值，每项在 [-1,1] 内。未提供时保留原始参考姿态。
        std::optional<std::array<float, 4>> character_eye_channels;
        /** @brief BF 面部图的 C[66..69,100..102,107]、A[11,14,15..17,20] 单帧输入，与直接眼部通道互斥。 */
        std::optional<std::array<float, 14>> character_eye_target;
        /// @brief 角色预览显式给出的原生表面标量。字段身份与适用范围由来源提供方核对。
        std::vector<std::pair<std::string, float>> character_surface_scalars;
        /** @brief 预览读取时请求细化地表的世界坐标 X、Z，使用来源单位。 */
        std::optional<std::array<float, 2>> terrain_focus_xz;
        /// @brief 独立地图导出读取原始材质与静态地表，禁止视图裁剪和程序准备。
        bool native_fields = false;
    };
} // namespace qcodex::asset

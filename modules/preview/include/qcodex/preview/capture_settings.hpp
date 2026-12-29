#pragma once
#include <qcodex/asset/scene_objects.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/pipeline/kind.hpp>
#include <qcodex/preview/rendering.hpp>
#include <qcodex/render/camera.hpp>
#include <qcodex/render/environment_input.hpp>
#include <array>
#include <map>
#include <optional>
#include <vector>
#include <string>
#include <stop_token>
#include <filesystem>
namespace qcodex::preview {
    inline constexpr std::array<std::string_view, 12> capture_views = {"lit",
        "base_color",
        "world_normal",
        "roughness",
        "specular",
        "ambient_occlusion",
        "emissive",
        "sun_visibility",
        "sun_depth",
        "indirect_diffuse",
        "indirect_specular",
        "screen_visibility"};
    /**
     * @brief 显式环境来源与显示旋转 / 强度、背景选择。
     */
    struct CaptureEnvironment {
        std::optional<std::filesystem::path> path;
        float rotation = 0, strength = 1;
        bool background = true;
    };
    /**
     * @brief 带格式和所有者约束的原始输出捕获选择，max_bytes 为字节预算。
     */
    struct CaptureRawOutputs {
        source::FormatIdentity identity;
        std::string owner;
        /// @brief 可选的保留来源资产 ID，与逻辑键共同选择 owner；不隔离场景几何。
        std::optional<std::string> owner_source_asset;
        std::vector<std::string> resources;
        bool sample_depth = false;
        std::uint64_t max_bytes = 0;
    };
    /** @brief 一组原骨骼索引和位置控制骨。可选补偿骨在参考姿态下保留锚点偏移。 */
    struct CaptureDismembermentGroup {
        std::uint32_t point_bone = 0;
        std::optional<std::uint32_t> compensation_bone;
        std::vector<std::uint32_t> bones;
    };
    /** @brief 离线预览提供的 FF25 实例骨组，须绑定到同一来源模型。 */
    struct CaptureDismemberment {
        std::string asset;
        bool detached = false;
        bool weight_blend = true;
        std::vector<CaptureDismembermentGroup> groups;
    };
    /**
     * @brief 显式捕获的像素尺寸、渲染技术、采样与材质 / 灯光参数，不修改桌面显示状态。
     */
    struct CaptureSettings {
        /// @brief 空集合直接使用当前来源，显式集合以空 source 引用当前来源。
        asset::Scene scene;
        /// @brief 当前管线内的渲染器请求，auto 按场景根来源选择。
        std::string renderer = "auto";
        /// @brief 文档来源就绪后再确定实际管线及未指定的遮蔽默认值。
        bool automatic_pipeline = true;
        bool explicit_screen_occlusion = false;
        pipeline::Kind pipeline_kind = pipeline::Kind::qcodex;
        std::uint32_t path_samples = 64, path_max_depth = 8;
        render::DenoiseOptions denoise;
        material::Values parameters;
        render::Technique technique = render::Technique::forward;
        /// @brief 明确的几何检查材质，独立于渲染技术；不声明原生材质成功。
        pipeline::MaterialDisplay material_display = pipeline::MaterialDisplay::native;
        std::uint32_t width = 0, height = 0;
        std::uint32_t edge = 1024, view = 0, flags = 0;
        /// @brief 显式观察方向与画面向上方向，使用源坐标。未指定的向量按来源约定选取。
        std::optional<std::array<float, 3>> eye, up;
        std::optional<std::array<float, 3>> center;
        std::optional<float> radius;
        /// @brief 空值按视距选择，手动档仍遵守已准备网格的可用性。
        std::optional<std::uint32_t> model_lod;
        /// @brief 仅显式绑定安装的捕获才从本地补图，最高档仍受来源可用性约束。
        std::optional<source::SourceContext> map_installation;
        bool highest_visible_mips = false;
        render::CameraLens lens;
        /// @brief 旧归档缺少单位声明时的显式每米来源单位数；已声明尺度不可被覆盖。
        std::optional<float> source_units_per_meter;
        std::optional<CaptureDismemberment> dismemberment;
        float exposure = 0;
        std::optional<CaptureEnvironment> environment;
        std::optional<std::array<float, 3>> background;
        /// @brief 地图天空的原始样本坐标，整数对应原图，小数在相邻两帧之间插值。
        std::optional<float> map_sky_sample;
        /// @brief 可显式重放的原地图环境状态，按源状态从 1 编号。
        std::optional<std::uint32_t> map_environment_state;
        /// @brief 本次前向合成是否使用已准备的地图调色纹理。
        /// @brief 合成当前地图准备好的原始天空背景。
        bool map_sky = true;
        bool map_color_grade = true;
        /// @brief 本次正常前向 Lit 显示中执行地图原 Veil。
        bool map_veil = true;
        /// @brief FF 普通受光视图按线性场景亮度测光，曝光值用作 EV 补偿。
        /// @brief 独立资产默认固定曝光。地图保留原生曝光，显式配置可覆盖。
        std::optional<bool> auto_exposure;
        std::optional<std::string> lighting_preset;
        /// @brief 本次前向原生 Lit 启用来自地图 Vision 的局部曝光。
        bool map_local_exposure = true;
        bool map_atmospheric_fog = true;
        /// @brief 0 使用地图默认设置，正数选择预览文档中的原静态雾状态。
        std::optional<std::uint32_t> map_atmospheric_fog_state;
        bool map_water_coverage = true;
        bool map_water_reflection = true;
        /// @brief 允许粒子先累加屏幕偏移。关闭时由各批直接取样冻结的场景颜色。
        bool effect_distortion_vectors = true;
        bool map_water_hg_phase = true;
        bool map_water_waves = true;
        /// @brief 从水块高度图求差建立原基态反射法线。
        bool map_water_height_normals = true;
        bool map_water_vertex_foam = false;
        bool map_water_local_foam = true;
        /// @brief 保留主泡沫覆盖时单独切换 FF25 原细节图响应。
        bool map_water_local_foam_detail = true;
        /// @brief 独立对照原水面薄膜的反射响应。
        bool map_water_thin_film = true;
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
        /// @brief 启用 FF24 稳定矩阴影捕获，使用同一原静态深度来源。
        bool map_water_moment_sun_shadow = false;
        /// @brief FF24 稳定矩阴影的原生边长档位，单位为纹素。
        std::uint32_t map_water_moment_sun_edge = 512;
        /// @brief 启用矩阴影级联插值，可单独停用以比较同一机位的结果。
        bool map_water_moment_sun_blend = true;
        /// @brief 启用 FF24 水面矩阴影原瓦片边界采样，可单独关闭以作固定机位对照。
        bool map_water_moment_sun_tile_filter = true;
        /// @brief 原矩纹理时域更新次数，0 使用单次稳定求值；原默认质量在 4 帧后收敛。
        std::uint32_t map_water_moment_sun_history_frames = 0;
        /// @brief BF 或 FF 固定机位连续提交总帧数。0 保持单帧，正数取最后一帧。
        std::uint32_t temporal_frames = 0;
        /// @brief BF 连续捕获的材质与特效时钟步长（秒）。最后一帧取 effect_time_seconds。
        double bf_history_step_seconds = 0;
        /// @brief 显式 BF 时域运动除数，零关闭。正值来自视图参数，不能由帧号推断。
        float bf_temporal_motion_divisor = 0;
        /// @brief BF 运动模糊快门倍率，零关闭。
        float bf_motion_shutter = 0;
        /// @brief BF 原生空间近景起止、远景起止距离和全分辨率弥散圈尺度（像素）。
        std::optional<std::array<float, 5>> bf_circular_dof;
        /// @brief 在原水面反射中使用已准备的移动法线，可单独停用以比较。
        bool map_water_moving_normals = true;
        /// @brief 相位按原地图水面时钟的秒坐标计算，缺省 0 可复现。
        float map_water_wave_time = 0;
        bool map_cloud_shape = true;
        /// @brief 在光照和云密度保持原样时单独切换云内的方向散射。
        bool map_cloud_directional_scattering = true;
        /// @brief 分别控制原主光与局部灯，以便用同一视图比较。
        bool map_directional_lighting = true;
        bool map_spot_lighting = true;
        bool map_baked_lighting = true;
        bool map_reflection_probes = true;
        /// @brief 是否在原生 Lit 中使用地图静态天空间接光。
        bool map_sky_irradiance = true;
        /// @brief 重放原高处回退球谐常量的状态插值，权重范围为 0–1。
        std::optional<pipeline::SkyIrradianceFallbackTransition> map_sky_irradiance_fallback_transition;
        /// @brief 独立选择作者启用的天空间接光局部块。
        bool map_sky_irradiance_blocks = true;
        /// @brief 独立控制特效放置门槛、组件质量及静帧采样时间。序列沿用自身时钟。
        std::uint32_t effect_detail = 3, effect_quality = 3;
        bool map_effects = true;
        double effect_time_seconds = 0;
        /// @brief 独立粒子的停止发射秒数与单独显示的根组件序号。
        std::optional<double> effect_stop_seconds;
        std::optional<std::uint32_t> effect_component;
        /// @brief 总光照开关打开时独立控制分区烘焙体。
        bool map_baked_volumes = true;
        /// @brief 总光照开关打开时独立控制表面光照图。
        bool map_surface_lightmap = true;
        bool map_static_decals = true;
        bool map_surface_weather = true;
        /// @brief 保持降雨和湿润设置，独立启用已准备的区域积水。
        bool map_surface_puddles = true;
        /// @brief 单独启用二维区域积水页的首组投影乘数。
        bool map_nearest_puddle_projection = true;
        bool map_nearest_wetness_projection = true;
        bool map_nearest_rain_projection = true;
        /// @brief 是否在原表面天气内应用已准备的原分类层。
        bool map_classified_weather = true;
        /// @brief 单独控制分类层第二组投影的贡献，保留天气行及区域覆盖。
        bool map_classified_weather_secondary_projection = true;
        /// @brief 开关原稀疏三维天气的槽 25 分类层取样。
        bool map_classified_weather_sparse = true;
        /// @brief 独立控制已核验的 FF25 分类层逐像素深度滤波。
        bool map_classified_weather_pixel_occlusion = true;
        /// @brief 保留原湿度和降雨时，是否为材质生成原全局风页。
        bool map_global_wind = true;
        /// @brief 可显式选用的原始 World 天气行。缺省时只使用各行共同的静态基底。
        std::optional<std::uint32_t> map_weather_row;
        /// @brief 明确指定原降雨曲线相位，优先于天气时钟。
        std::optional<float> map_weather_phase;
        /// @brief 原天气行自启动起经过的秒数，也用于同一帧的雨和风动画。
        std::optional<double> map_weather_time;
        std::optional<std::vector<render::SceneLight>> lights;
        /// @brief 显式灯列表中被选作太阳的方向光下标。
        std::optional<std::uint32_t> sun_light;
        std::optional<std::uint32_t> only_material;
        std::optional<source::FormatIdentity> identity;
        std::map<std::string, material::Values, std::less<>> overrides;
        std::optional<CaptureRawOutputs> raw_outputs;
        /// @brief 已验证的完整输入文本；保留原始字段存在性、整数宽度和显式 null。
        std::string supplied_json;
    };
    /// @brief 严格读取已知捕获配置并核验字段/范围；成功才发布设置及完整原始 JSON 文本。
    bool read_capture_settings(
        std::string_view, CaptureSettings &, diagnostics::Failure &, const render::DenoiseOptions &defaults = {});
    /// @brief 核验 BF 圆形景深近远距离的顺序及弥散圈尺度的半精度范围。
    bool valid_bf_circular_dof(const std::array<float, 5> &range);
    bool validate_capture_settings(const CaptureSettings &, diagnostics::Failure &);
    /// @brief 返回已验证的原始配置文本；程序构造的设置按实际技术与尺寸直接编码。
    bool capture_settings_json(const CaptureSettings &, std::string &, diagnostics::Failure &);
}

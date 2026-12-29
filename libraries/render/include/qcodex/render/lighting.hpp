#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <vector>
namespace qcodex::render {
    /**
     * @brief 统一光源 ABI，以 source、radiance 和轴向量描述灯光。
     * @note 当 source.w 为零且 axis_u.w 为一时，axis_u.xyz 保存方向光圆盘角半径的余弦、正弦和镜面倍率。
     */
    struct SceneLight {
        std::array<float, 4> source{}, radiance{}, axis_u{}, axis_v{};
    };
    inline constexpr std::uint32_t max_scene_lights = 8;
    /** @brief Vulkan 局部灯记录。空间值已经转换为该几何视图的显示坐标。 */
    struct MapSpotLight {
        std::array<float, 4> position_inverse_radius{}, direction_cone_scale{}, segment_cone_bias{},
            radiance_cone_offset{};
        /// @brief 有限宽衰减为镜头过渡起点、宽度、近距偏移、有符号过渡倒数。普通聚光仅用 x 保存衰减比例倒数。
        std::array<float, 4> falloff{};
        /// @brief 原单位下的渐入起止与渐出起止。
        std::array<float, 4> camera_window{};
        /// @brief x 将显示距离转换为源单位。y 为渐出的距离符号，零表示没有相机窗口。
        std::array<float, 4> camera_window_scale{};
        /// @brief 线段灯的显示宽度、带符号近距偏移、原半轴平方是否达到 0.1、光泽倍率。零宽度表示未绑定。
        std::array<float, 4> finite_segment{};
        /// @brief 点灯的显示坐标到米的比例。零选择现有聚光和有限宽度算法。
        float point_meters_per_display_unit = 0;
        /// @brief 与 point_parameters.y 对齐，仅有限线段指示来源的光泽量化方式。
        float quantized_gloss = 0;
        /// @brief 有限宽光源的径向过渡比例倒数及是否将锥权重并入径向窗口。
        float inverse_fade_fraction = 0, radial_cone = 0;
        /// @brief 方位角参考轴与切线。参考轴 w 保存原始光型数组层加一，零表示均匀光型。
        std::array<float, 4> profile_reference{}, profile_tangent{};
    };
    static_assert(sizeof(MapSpotLight) == 176);
    /** @brief Vulkan 面光源的原始形状与亮度，空间值为该视图的显示坐标。 */
    struct MapAreaLight {
        std::array<float, 4> position_inverse_radius_squared{};
        /// @brief xyz 为显示空间半轴，w 分别启用漫反射和镜面直接响应。
        std::array<float, 4> half_tangent{}, half_bitangent{};
        /// @brief 原始锥体和辐亮度。锥体比例为零时使用单面矩形。
        std::array<float, 4> cone_origin_scale{}, cone_direction_bias{}, radiance{};
    };
    static_assert(sizeof(MapAreaLight) == 96);
    /** @brief 几何准备持有的静态面光和不可变线性查找表。 */
    struct MapAreaLighting {
        std::vector<MapAreaLight> lights;
        /// @brief 末尾的矩形光源数量，锥体比例为零。
        std::uint32_t rectangular_light_count = 0;
        /// @brief 两层 64×64 逆矩阵以及随后的一层 128×128 预积分 BRDF。
        std::vector<std::array<float, 4>> lookup;
    };
    /** @brief 一个普通八面体探针的前向记录。盒、旋转和视差平面采用原场景空间。 */
    struct MapReflectionProbe {
        std::array<float, 4> center_radiance{}, origin_parallax{}, orientation{};
        /// @brief 每行 XYZ 是原盒轴，W 是对应半轴长度。
        std::array<std::array<float, 4>, 3> axes{};
        std::array<float, 4> inverse_fade_positive{}, inverse_fade_negative{};
        std::array<std::array<float, 4>, 6> planes{};
        /// @brief 图像索引、原优先级、页边长及首槽发布的帧行数与采样标志。
        std::array<std::uint32_t, 4> indices{};
    };
    static_assert(sizeof(MapReflectionProbe) == 240);
    inline constexpr std::uint32_t max_map_reflection_probes = 96;
    /// @brief 首槽行数字的高位。置位时按原线性八面体取样，材质独立提供能量表。
    inline constexpr std::uint32_t map_reflection_linear_sampling = 0x8000'0000u;
    /** @brief 已选主光的无阴影水面直射输入。 */
    struct WaterSunlight {
        /// @brief 原太阳圆盘半径，单位为弧度。仅使用光源中心时为空。
        std::optional<float> radius_radians;
        float smoothness_scale = 0.0f;
    };
    /**
     * @brief 实际帧使用的光源、曝光及环境开关值。
     */
    struct SceneLighting {
        std::array<SceneLight, max_scene_lights> lights{};
        std::uint32_t count = 0, material_view = 0;
        float exposure = 0, environment_rotation = 0, environment_strength = 1;
        /// @brief 独立资产灯架，漫反射和镜面倍率叠加在环境总强度上，背景独立计量。
        float diffuse_gain = 1, specular_gain = 1, background_gain = 1;
        bool follow_camera = false, y_up = false, asset_meter = false;
        /// @brief 0 为不绘制底色，1 为纯色，2 为垂直渐变。颜色为线性 RGB。
        int backdrop = 0;
        std::array<float, 3> background_top{}, background_bottom{};
        int studio = 0;
        bool environment_enabled = false, environment_background = false, environment_illumination = true;
        /// @brief 第一条灯光来自本帧选中的原地图方向光。
        bool map_directional_lighting = false;
        /// @brief 已上传灯数组中显式选中的方向光索引，空值关闭方向光投影。
        std::optional<std::uint32_t> sun_light;
        /// @brief 当前原地图方向光的水面输入。工作台灯和缺少原字段的归档保持为空。
        std::optional<WaterSunlight> water_sunlight;
        /// @brief 是否启用几何文档提供的静态地图局部灯。
        bool map_spot_lighting = true;
        /// @brief 场景静态烘焙光总开关。
        bool map_baked_lighting = true;
        /// @brief 允许采样当前原生分区的放置烘焙体。
        bool map_baked_volumes = true;
        /// @brief 允许原生受体采样绑定的表面光照图。
        bool map_surface_lightmap = true;
        /// @brief 原 World 光照状态给出的表面图集线性倍率。缺省使用单位倍率。
        std::optional<float> map_surface_lightmap_scale;
        /// @brief 在原生前向视图使用已准备的地图反射探针。
        bool map_reflection_probes = true;
        /// @brief 允许原生前向材质使用已准备的静态天空间接光。
        bool map_sky_irradiance = true;
        /// @brief 允许天空间接光采样作者启用的局部块图集。
        bool map_sky_irradiance_blocks = true;
    };
}

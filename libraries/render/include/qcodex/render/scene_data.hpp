#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/render/graphics_pipeline.hpp>
#include <array>
#include <qcodex/render/lighting.hpp>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace qcodex::render {
    using Matrix = std::array<float, 16>;
    inline constexpr Matrix identity_matrix{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    inline constexpr std::uint8_t direction_normal = 1, direction_tangent = 2;
    inline constexpr std::uint32_t surface_lightmap_sample = 0x80000000u;
    /** @brief 以来源优先级排列的天空区，图集索引与视图的不可变资源一致。 */
    struct SkyRegion {
        std::uint32_t row = 0;
        std::optional<std::uint32_t> atlas;
        std::vector<std::vector<std::array<float, 4>>> groups;
    };
    /** @brief 依照已排定的来源顺序选取包含相机的区，未命中时返回空以使用默认图集。 */
    const SkyRegion *select_sky_region(
        std::span<const SkyRegion>, const Matrix &display_model, const std::array<float, 3> &display_eye);
    /**
     * @brief 渲染统一顶点 ABI，字段布局与配套 HLSL 保持一致。
     * @note 与共享场景 HLSL 共用物理布局；关节对保留精确 low/high u16 分量，额外 float4 顶点流从 location 19 起。
     */
    struct SceneVertex {
        std::array<float, 3> position{};
        /// @brief location 0 的第四分量；负值使用线性蒙皮，[0,1] 使用 DQ / 线性位置及四元数框架混合。
        float weight_blend = -1;
        std::array<float, 3> normal{};
        std::array<float, 4> tangent{}, texcoords_01{}, color{};
        std::array<std::uint32_t, 4> joints{};
        std::array<float, 4> weights0{}, texcoords_23{}, weights1{};
        std::array<std::array<float, 4>, 3> normal_transforms{};
    };
    /**
     * @brief 渲染实例 ABI，显式保存变换、法线列及声明的材质通道值。
     */
    struct SceneInstance {
        Matrix transform = identity_matrix;
        std::array<std::array<float, 4>, 3> normal_columns{{{1, 0, 0, 1}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
        /// @brief 表面绘制以第二法线列的空闲 w 携带放置许可，空间重排时随变换移动。
        void block_marks(bool blocked) {
            normal_columns[1][3] = blocked ? 1.f : 0.f;
        }
        bool blocks_marks() const {
            return normal_columns[1][3] != 0.f;
        }
        std::uint32_t material_channels = 0;
        /// @brief 区内烘焙采样索引加一或表面光照标记，0 表示此放置没有可用记录。
        std::uint32_t baked_sample = 0;
        /// @brief 用于按烘焙体分组绘制的 CPU 索引加一，占原有实例对齐槽。
        std::uint32_t baked_volume = 0;
        /// @brief 网格放置在来源序列中的零基序号。空间划分会重排实例，依放置准备的附加表须按此回查。
        std::uint32_t placement_index = 0;
        std::array<std::array<float, 4>, 4> material_values{};
    };
    /// @note 沿用仿射实例 ABI：精确逆矩阵、float 法线列和行列式符号；非法或不可表示的变换不产生绘制输出。
    std::optional<SceneInstance> make_scene_instance(const Matrix &);
    /**
     * @brief 渲染帧统一数据 ABI，包含模型 / 视图矩阵、相机与环境参数。
     */
    struct SceneFrame {
        Matrix model = identity_matrix, view_projection = identity_matrix, inverse_view_projection = identity_matrix;
        std::array<float, 4> camera_exposure{}, environment{};
        std::array<std::array<float, 4>, 9> diffuse_sh{};
        /// @brief x 为光源数，z 为原生 MSAA 数。w 在前向路径标记原地图方向光，在路径追踪中保存种子。
        std::array<std::uint32_t, 4> light_count{};
        std::array<std::uint32_t, 4> viewport{};
        std::array<std::array<float, 4>, 3> model_direction{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
        /// @brief 本视图录制次数的 low/high u32、碰撞选择和当前天空图集索引。
        std::array<std::uint32_t, 4> frame_sequence{};
        /// @brief x 选择天空源记录，y/z 为局部灯启用和输入状态，w 的低两位独立控制烘焙体与表面图集。
        std::array<float, 4> map_environment{};
        /// @brief 前向地图环境参数，依次为基底湿度、降雨强度、相位秒数和全局风页启用值。
        std::array<float, 4> map_weather{};
        /// @brief x 为云直射倍率，负值沿用准备值。y 为表面图集的线性照度倍率。
        /// @note z/w 分别启用天空间接光及其局部块图集。
        std::array<float, 4> map_environment_gain{-1.f, 1.f, 0.f, 0.f};
        /// @brief x 为地图时间，y 为原天气基底积水量，z 为独立材质时间。时间单位为秒。
        /// @note w 为地图每米来源单位数，未知或非地图时为零。
        std::array<float, 4> map_time{};
        /// @brief 水面主光的 sin、cos、tan 半径与平滑度倍率。
        /// @note x 为空帧标记 0，中心半角使用 -1，圆盘使用正的 sin。
        std::array<float, 4> water_sunlight{};
    };
    /**
     * @brief 当前渲染技术选择，具体 pass 由场景计划构建。
     */
    enum class Technique {
        forward = 0,
        deferred = 2,
        path_tracing = 3
    };
    std::string_view technique_name(Technique);
    /**
     * @brief 视口表面显示模式，属于运行状态。
     */
    enum class SurfaceMode : std::uint32_t {
        lit,
        unlit,
        wire,
        normals
    };
    inline constexpr std::uint32_t display_normals = 1, display_tangents = 2, display_skeleton = 4, display_facing = 8;
    inline constexpr std::uint32_t display_collision = 16;
    /**
     * @brief 单次绘制的状态 ABI，与 HLSL 声明共同维护。
     */
    struct SceneDrawUniform {
        std::array<std::uint32_t, 4> state{};
    };
    static_assert(sizeof(SceneVertex) == 188 && offsetof(SceneVertex, normal_transforms) == 140);
    static_assert(sizeof(SceneInstance) == 192 && offsetof(SceneInstance, material_values) == 128);
    static_assert(sizeof(SceneFrame) == 544 && offsetof(SceneFrame, model_direction) == 400 &&
        offsetof(SceneFrame, frame_sequence) == 448 && offsetof(SceneFrame, map_environment) == 464 &&
        offsetof(SceneFrame, map_weather) == 480 && offsetof(SceneFrame, map_environment_gain) == 496 &&
        offsetof(SceneFrame, map_time) == 512 && offsetof(SceneFrame, water_sunlight) == 528);
    static_assert(sizeof(SceneLight) == 64 && sizeof(SceneDrawUniform) == 16);
    bool scene_vertex_state(GraphicsState &operation_output,
        diagnostics::Failure &operation_failure,
        std::uint32_t vertex_channels = 0,
        std::uint32_t instance_channels = 0);
} // namespace qcodex::render

#pragma once
#include <optional>
#include <array>
#include <algorithm>
#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 一份放置表的不可变来源。行号只在表内有效，场景来源修订由外层租约固定。
    struct WorldEffects {
        std::uint64_t key = 0;
        std::uint32_t count = 0;
        std::uint32_t spatial = 0;
    };

    /// @brief 普通地图特效的启动输入，位置和半径沿用来源单位，偏移为带符号毫秒。
    struct EffectPlacement {
        std::uint64_t system = 0;
        std::array<float, 3> position{}, angles{};
        float radius = 0;
        std::int32_t start_offset_ms = 0;
        std::uint32_t condition = 0;
        std::uint8_t threshold = 0, selector = 255, value = 0, disabled = 0;
    };

    static_assert(sizeof(WorldEffects) == 16 && std::is_trivially_copyable_v<WorldEffects>);
    static_assert(sizeof(EffectPlacement) == 48 && std::is_trivially_copyable_v<EffectPlacement>);

    /// @brief 归一化曲线键，区间倒数保存在右端点。
    struct ParticleKey {
        float time = 0, value = 0, inverse_interval = 0;
    };

    /// @brief 编译后的等距采样表。每个键按原顺序存一组或两组标量、XYZ 或 RGBA。
    struct ParticleSamples {
        std::uint32_t flags = 0;
        std::array<float, 6> scale{1, 1, 1, 1, 1, 1};
        std::vector<float> values;
    };

    /// @brief 天气行中的程序向量场。边界在场内，方向和位置在场景空间。
    struct ParticleField {
        std::uint32_t flags = 0, octaves = 0, iterations = 0;
        std::array<float, 3> origin{}, minimum{}, maximum{}, direction{}, tangent{};
        std::array<float, 2> x{}, y{}, frequency{};
        float magnitude = 0, gain = 0, speed = 0, speed_decay = 0, slope = 0, pivot = 0;
        float amplitude = 0, weight = 0, time_offset = 0, scale = 0, bias = 0, ceiling = 0, edge = 0;
    };
    using ParticleWeather = std::vector<std::vector<ParticleField>>;

    /// @brief 从定义段和实例段解出的四边形参数，不携带原始地址或 GPU 句柄。
    struct CompiledSimulation {
        float field_limit = 0;
        std::uint32_t flags = 0;
        ParticleSamples phase, color, emission, size, field, motion, drag, intensity;
        /// @brief 出生速度为两个端点，颜色、寿命（秒）和场景加速度倍率为起点与跨度。
        std::array<float, 3> velocity_low{}, velocity_high{}, direction_offset{};
        std::array<float, 4> color_base{}, color_span{};
        std::array<float, 2> lifetime{}, acceleration{};
        std::uint32_t seed = 0;
        float weight_rate = 0;
        std::array<float, 2> offset{}, span{};
        /// @brief 编译定义 +24、+36、+60。盒体直接插值，球壳将各轴半径乘单位方向。
        std::array<float, 3> minimum{}, extent{}, center{}, size_low{}, size_high{};
        std::uint32_t shape_flags = 0;
        std::array<float, 4> fade{};
    };

    /// @brief 保留原候选位置。已找到但布局不支持的来源与空槽分开报告。
    struct ParticleChild {
        std::uint64_t key = 0;
        bool unsupported = false;
    };

    /// @brief 普通四边形与模型按年龄采样的 RGB 与独立标量。每组四条，第二组仅双曲线时存在。
    struct ParticleColorCurve {
        std::vector<std::vector<ParticleKey>> channels;
        std::array<float, 8> scale{};
        bool independent = false;
    };

    /// @brief 原生组内顺序及主体标志。禁用项只保留在原始检查报告。
    struct ParticleModule {
        std::uint16_t tag = 0;
        std::uint32_t flags = 0;
    };
    enum class ParticleOutput {
        unsupported,
        controller,
        billboard,
        oriented,
        streak,
        impact_mark,
        model
    };
    enum class ParticleForce {
        drag,
        gravity
    };
    /// @brief 已验证的单状态执行方案。普通积分与编译参数求值互斥。
    struct ParticlePlan {
        std::array<std::vector<ParticleModule>, 3> groups;
        std::uint64_t column_mask = 0;
        ParticleOutput output = ParticleOutput::unsupported;
        bool compiled = false, angular = false, option19 = false;
        enum class Shape {
            point,
            box,
            cylinder,
            shell,
            ellipsoid
        };
        Shape shape = Shape::point;
        /// @brief 仅普通模拟使用。曲线先覆盖速度，再执行按状态排序的力。
        bool velocity_curve = false;
        std::vector<ParticleForce> forces;
        std::string rejection;
        bool has(unsigned phase, unsigned tag) const {
            return std::ranges::contains(groups[phase], tag, &ParticleModule::tag);
        }
    };
    /// @brief 普通出生的初值与形状参数。
    struct ParticleBirth {
        std::array<float, 3> min_size{}, max_size{}, min_velocity{}, max_velocity{}, center{};
        std::array<float, 4> min_color{}, max_color{}, rotation{};
        std::uint32_t initial_mode = 0, shape_mode = 0;
        /// @brief 33 号局部盒的两个端点，按轴独立插值。
        /// @brief 输出中心相对半尺寸的偏移区间。仅出生时采样，不改变物理位置。
        std::array<float, 2> pivot_low{}, pivot_high{};
        bool independent_pivot = false;
        std::array<float, 3> box_low{}, box_high{};
        float half_height = 0, inner_radius = 0, outer_radius = 0;
    };
    /// @brief 普通积分参数。
    struct ParticleForces {
        /// @brief 速度衰减按粒子年龄或组件进度取值，重力倍数按出生种子取值。
        std::uint32_t drag_flags = 0;
        std::array<std::vector<ParticleKey>, 2> drag_curves;
        std::array<float, 2> drag_scale{}, gravity_scale{};
    };
    /// @brief 四边形输出输入，保留父控制声明的材质候选供来源检查。
    struct QuadInputs {
        /// @brief 定向面片在系统局部空间的横、纵单位轴。仅 oriented 输出使用。
        std::array<std::array<float, 3>, 2> local_axes{};
        /// @brief 17 号组件的视图采样参数，位 19 控制场景颜色的显式级别。
        std::array<float, 4> scene_mip{};
        /// @brief 17 位 4 的覆盖阈值宽度与采样倍率，对应实例 +64.xz。
        float coverage_width = 0, coverage_scale = 0;
        std::uint32_t surface_flags = 0;
        std::array<std::uint32_t, 3> option19{};
        /// @brief 状态 13 的速度拉伸方向、长度倍率开关以及半长限制，双零表示不限幅。
        bool reverse_streak = false, stretch_by_speed = false;
        std::array<float, 2> streak_limits{};
        /// @brief 与当前文档的原生材质表同序，保留多候选的原始顺序和重复项。
        std::vector<std::uint32_t> materials;
    };
    /// @brief ff.world_mark_receivers 每个场景材质槽一字节，未解析的槽不允许投影。
    enum class MarkReception : std::uint8_t {
        unresolved,
        allowed,
        material_disabled,
        surface_disabled
    };

    /// @brief 投影材质保留原候选槽。无效图像索引表示该候选不可提交。
    struct ImpactMaterial {
        std::uint64_t key = 0;
        std::uint32_t flags = 0;
        std::array<std::uint32_t, 4> images{UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX};
        std::array<float, 4> tint{};
        /// @brief 图像通道区间，前两项对应反射率，后两项对应光泽度，均为缩放、偏移。
        std::array<float, 4> ranges{1, 0, 1, 0};
        float normal_strength = 1;
        bool bound() const {
            return images[2] != UINT32_MAX && (images[0] != UINT32_MAX || images[1] != UINT32_MAX);
        }
        auto operator<=>(const ImpactMaterial &) const = default;
    };
    /// @brief FF 发射组件的不可变输入。候选键仅在所属放置表内解析。
    struct EmitterDefinition {
        /// @brief 隔离失败的组件保留原始槽与首个读取错误，不携带部分输入。
        std::string read_failure;
        std::uint32_t index = 0, capacity = 0, seed = 0;
        std::uint64_t flags = 0;
        std::uint64_t state_flags = 0;
        std::uint32_t state_type = 0, size_mode = 0, motion_mode = 0, atlas_mode = 0, size_flags = 0, atlas_flags = 0,
                      start_frame = 0, atlas_cycles = 0;
        std::array<float, 2> lifetime{}, distance_squared{}, rate{}, delay{}, period{}, distance_rate{};
        /// @brief 组件开始前的等待秒数范围，区别于逐粒延迟 delay。
        std::array<float, 2> start_delay{};
        std::array<std::int32_t, 2> burst{};
        float fade_start = 0;
        ParticlePlan plan;
        ParticleBirth birth;
        ParticleForces forces;
        QuadInputs quad;
        /// @brief 印记的质量门槛和有序候选，与图集初始化的 17 号引用独立。
        std::uint32_t mark_quality = 0;
        /// @brief 来源局部投影方向，按负、正两项依次排列 X、Y、Z。
        std::uint32_t mark_axis = 0;
        /// @brief 出生印记在粒子死亡后由播放场景持有。时长单位为 125 毫秒。
        struct BirthMark {
            std::uint16_t fade_in = 0, fade_out = 0, hold = 0, transition = 0, attenuation = 0;
            /// @brief 当前请求允许叠放的同组数量，由正文模式位选择。
            bool multiple = false;
            std::array<float, 4> terminal{};
        };
        std::optional<BirthMark> birth_mark;
        std::vector<ImpactMaterial> marks;
        /// @brief 普通发射器按来源空间的原点位移计数，与按观察距离缩放尺寸独立。
        bool emits_by_distance() const {
            return (flags & (1ull << 9)) != 0;
        }
        /// @brief 距离发射的低速时间回退许可。
        bool permits_time_fallback() const {
            return (flags & (1ull << 32)) != 0;
        }
        bool draws_model() const {
            return plan.output == ParticleOutput::model;
        }
        bool projects_mark() const {
            return plan.output == ParticleOutput::impact_mark;
        }
        /// @brief 可沿四边形材质链提交的状态，父控制状态不分配绘制资源。
        bool draws_quad() const {
            return plan.output == ParticleOutput::billboard || plan.output == ParticleOutput::oriented ||
                plan.output == ParticleOutput::streak;
        }
        bool ready() const {
            return read_failure.empty() && plan.rejection.empty() && plan.output != ParticleOutput::unsupported;
        }
        std::array<float, 2> phase_rate{};
        std::array<float, 6> size_scale{}, motion_scale{};
        ParticleColorCurve tint, emission;
        std::vector<ParticleKey> fade;
        std::array<std::vector<ParticleKey>, 2> phase;
        std::array<std::vector<ParticleKey>, 6> size_curves, motion_curves;
        /// @brief 保留候选次序、重复和空槽，父粒子只在出生时选择一次。
        std::vector<ParticleChild> children;
        /// @brief 按原始候选顺序保存场景模型序号，重复引用保持抽样权重。
        std::vector<std::uint32_t> models;
        bool sequential_model = false;
        /// @brief 出生时叠加至三轴初角的向量候选，与模型表独立选择。
        std::vector<std::array<float, 3>> angle_offsets;
        bool sequential_angle = false;
        /// @brief 26 号位置模式和运动参考基。显式零模式由 plan 区分。
        std::uint8_t space_mode = 0, motion_basis = 0;
        /// @brief 形状 +16 只参与模式 2 的方向构造，不改变出生点。
        std::array<float, 3> direction_offset{};
        bool transform_offset = false;
        /// @brief 28 号角度与角速度上下界，单位为弧度和弧度每秒。
        std::array<std::array<float, 3>, 4> angular_range{};
        /// @brief 29 号链接控制。跟随与父退出时的停发、销毁独立。
        std::uint8_t follow = 0, stop_child = 0, kill_child = 0, child_extra = 0;
        std::uint8_t follow_rotation = 0, direction_reference = 0, direction = 0, direction_extra = 0;
        CompiledSimulation compiled;
        std::uint32_t distance_flags = 0;
        float distance_range = 0;
        std::array<float, 2> distance_scale{};
        std::array<std::vector<ParticleKey>, 2> distance_curves;
    };

    /// @brief 由原生技术和已核验层布局产生的四边形材质，图像序号属于当前外观表。
    struct QuadMaterial {
        std::uint32_t index = 0, requests = 0;
        std::uint32_t color = UINT32_MAX, modulation = UINT32_MAX;
        /// @brief 图像索引允许指向同一底图，采样语义独立。缺省输入不占驻留。
        std::uint32_t emission = UINT32_MAX, coverage = UINT32_MAX, normal = UINT32_MAX;
        std::uint32_t emission_ramp = UINT32_MAX, color_ramp = UINT32_MAX, distortion = UINT32_MAX,
                      detail_mask = UINT32_MAX;
        std::uint32_t flow = UINT32_MAX, flow_mask = UINT32_MAX;
        /// @brief 单独记录颜色之外的深度和额外受光依赖，不能据此声明已消费。
        bool depth_response = false, extra_lighting = false;
        /// @brief 前缀的速度与缩放，或偏移材质的平移和旋转速度。
        std::array<float, 4> uv_motion{};
        bool rotate_uv = false, weighted_frames = false, rgb_normal = false;
        /// @brief frames 为零表示已核验的直接 UV，不读取图集尺寸和帧相位。
        std::uint32_t columns = 0, rows = 0, frames = 0;
        /// @brief 每项保留原始位模式，混合的定点值和控制位不能做浮点转换。
        std::array<std::array<std::uint32_t, 4>, 4> layer{};
        /// @brief 前缀 R41 与 C55。仅持有扰动图像序号和比例，背景颜色归当前视图。
        std::uint32_t displacement = UINT32_MAX;
        std::array<float, 4> offset_scale{};
        /// @brief 与 images() 对应的原生资源号，允许同一图像分别参与不同运算。
        static constexpr std::array slots{71, 74, 77, 72, 73, 26, 25, 0, 41, 27, 1, 2};
        /// @brief 选中表面的全部图像。提交、驻留和报告按同一顺序枚举。
        auto images() const {
            return std::array{color,
                coverage,
                modulation,
                normal,
                emission,
                emission_ramp,
                color_ramp,
                distortion,
                displacement,
                detail_mask,
                flow,
                flow_mask};
        }
        /// @brief 已核验的发光、覆盖和透射联合响应。
        bool covered_emission() const {
            return emission != UINT32_MAX && coverage != UINT32_MAX;
        }
        /// @brief 投影遮罩需要实例空间输入，不能按普通 UV 消费。
        bool projected_detail(const EmitterDefinition &item) const {
            return detail_mask != UINT32_MAX && (item.quad.surface_flags & ((1u << 10) | (1u << 25)));
        }
        /// @brief 只要求已启用的动态列。未开启列 9 时原生发光初始化为全一。
        bool accepts(const EmitterDefinition &item) const {
            if (emission == UINT32_MAX) {
                return true;
            }
            constexpr auto optional_columns = (1ull << 42) | (1ull << 50);
            const bool needs_curve = item.state_flags & (1ull << 21);
            return !(item.state_flags & optional_columns) && !(item.quad.surface_flags & (1u << 20)) &&
                (!needs_curve || !item.emission.channels.empty() || !item.compiled.emission.values.empty());
        }
        bool operator==(const QuadMaterial &) const = default;
    };

    /// @brief key 是本次表内定义序号，放置和子候选用相同序号回查。原始键留在来源记录。
    struct ParticleDefinition {
        std::uint64_t table = 0, key = 0;
        std::vector<EmitterDefinition> emitters;
        std::vector<QuadMaterial> materials;
    };
}

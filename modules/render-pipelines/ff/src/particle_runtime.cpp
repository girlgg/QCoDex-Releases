#include "particles.hpp"
#include <qcodex/render/scene_source.hpp>
#include <qcodex/render/environment.hpp>
#include <qcodex/asset_readers/iw_fastfile/world_effects.hpp>
#include <qcodex/serialization/cbor.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <map>
#include <limits>
#include <mutex>
#include <numbers>

namespace qcodex::pipeline::ff {
    namespace {
        using namespace asset_readers::iw_fastfile;
        using render::Point3;
        using SystemKey = std::pair<std::uint64_t, std::uint64_t>;
        using ComponentKey = std::tuple<SystemKey, std::uint32_t, std::uint32_t>;
        constexpr int ticks_per_second = 60;
        constexpr float default_gravity = -386.09f;

        using Basis = std::array<Point3, 3>;
        constexpr Basis identity_axes{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
        struct Row {
            WorldEffects table;
            EffectPlacement placement;
            std::uint32_t index;
            Basis axes = identity_axes;
        };
        enum class ChildState {
            unselected,
            missing,
            unsupported,
            filtered,
            active
        };
        struct Particle {
            std::uint32_t seed;
            ChildState child = ChildState::unselected;
            bool field_hit = false;
            std::uint32_t serial = 0;
            std::uint32_t model_candidate = UINT32_MAX;
            float birth, life, angle, spin, phase;
            Point3 position, velocity, size;
            std::array<float, 2> pivot{};
            /// @brief 模式 2 的年龄曲线使用出生时的世界方向，父组件后续转动不改变它。
            Point3 birth_direction{};
            Point3 angles{}, angular_velocity{};
            std::array<float, 4> color;
        };
        /// @brief 每代根与其子代共用累计值，子代回收不抹去已提交的数量。
        struct DistanceCounts {
            std::uint32_t submitted = 0, fallback = 0, activated = 0;
        };
        struct Generation {
            DistanceCounts distance;
            std::int64_t start = 0, tick = -1;
            std::uint32_t seed = 0;
            float submitted = 0, carry = 0;
            /// @brief 上次发射提交的世界原点。兄弟发射器独立提交，排队时即推进。
            Point3 submitted_origin{};
            bool stopped = false;
            std::vector<Particle> live;
            std::vector<std::pair<float, std::uint32_t>> waiting;
            std::uint32_t serial = 0;
            /// @brief 子代使用父粒子的出生序号，尾替不改变关联。只存定义键，不持有上一帧的资源。
            std::uint32_t parent = 0, emitter = 0;
            std::optional<std::uint32_t> parent_slot;
            std::uint64_t system = 0;
            Row origin{};
            std::uint32_t spawns = 0, soft_stops = 0, hard_stops = 0, child_births = 0;
            std::vector<Generation> children;
            void stop_emission() {
                stopped = true;
                waiting.clear();
            }
        };
        struct Playback {
            std::mutex mutex;
            BirthImpacts impacts;
            Point3 observer{};
            std::optional<std::uint32_t> weather_row;
            unsigned detail = 3, quality = 3;
            std::int64_t time = -1;
            std::uint64_t generation = 0;
            std::optional<std::int64_t> stop_tick;
            std::map<ComponentKey, std::vector<Generation>> components;
        };

        struct ParticleScene final : SceneEffects {
            bool independent = false;
            std::map<std::uint32_t, QuadBudget> budgets;
            ImpactBudgets impact_budgets;
            std::map<std::uint32_t, std::uint64_t> model_capacity;
            ModelStreams streams;
            std::vector<std::uint8_t> world_receivers;
            std::uint32_t disabled = 0, pending = 0, missing = 0;
            std::vector<Row> rows;
            ParticleWeather weather;
            std::span<const ParticleField> fields() const {
                const auto row = playback->weather_row.value_or(weather.size() == 1 ? 0u : UINT32_MAX);
                if (row >= weather.size()) {
                    return {};
                }
                return weather[row];
            }
            ParticleSystems systems;
            std::shared_ptr<Playback> playback = std::make_shared<Playback>();
            void inherit_playback(const SceneEffects &previous) override {
                if (const auto *old = dynamic_cast<const ParticleScene *>(&previous)) {
                    playback = old->playback;
                }
            }
        };

        /// @brief 保留原通道的相对随机索引，预览用确定性整数混合代替原游戏的浮点表。
        float random_unit(std::uint32_t index) {
            auto v = index + 0x9e3779b9u;
            v = (v ^ (v >> 16)) * 0x7feb352du;
            v = (v ^ (v >> 15)) * 0x846ca68bu;
            v ^= v >> 16;
            return float(v >> 8) * 0x1p-24f;
        }
        float fraction(std::uint32_t index) {
            return float(std::bit_cast<std::uint32_t>(random_unit(index)) & 65535u) / 65536.f;
        }
        float mix(const std::array<float, 2> &range, std::uint32_t index) {
            return std::lerp(range[0], range[1], random_unit(index));
        }
        float curve(const std::vector<ParticleKey> &keys, float t) {
            if (keys.empty()) {
                return 1;
            }
            if (t <= keys.front().time) {
                return keys.front().value;
            }
            for (std::size_t i = 1; i < keys.size(); ++i) {
                const auto &right = keys[i];
                if (t <= right.time) {
                    const auto &left = keys[i - 1];
                    return std::lerp(left.value, right.value, (t - left.time) * right.inverse_interval);
                }
            }
            return keys.back().value;
        }
        /// @brief 将局部向量变换到世界空间。只有出生点再加一次平移。
        Point3 transform_vector(const Point3 &v, const Basis &axes) {
            Point3 result{};
            for (unsigned i = 0; i < 3; ++i) {
                result[i] = axes[0][i] * v[0] + axes[1][i] * v[1] + axes[2][i] * v[2];
            }
            return result;
        }

        Basis rotated_axes(const Basis &base, const Point3 &angles, float scale = 1.f) {
            auto axes = identity_axes;
            const auto turn = [&](int a, int b, float angle) {
                const auto c = std::cos(angle * scale), s = std::sin(angle * scale);
                for (auto &v : axes) {
                    const auto x = v[a], y = v[b];
                    v[a] = x * c - y * s;
                    v[b] = x * s + y * c;
                }
            };
            turn(1, 2, angles[2]);
            turn(2, 0, angles[0]);
            turn(0, 1, angles[1]);
            for (auto &v : axes) {
                v = transform_vector(v, base);
            }
            return axes;
        }

        /// @brief 沿方向构造正交基，将方向放到指定轴。零向量从单位基开始换轴。
        Basis direction_axes(Point3 v, unsigned axis) {
            const auto unit = [](Point3 a) {
                const auto length = std::hypot(a[0], a[1], a[2]);
                for (auto &x : a) {
                    x /= length;
                }
                return a;
            };
            auto axes = identity_axes;
            if (std::ranges::any_of(v, [](float x) {
                return std::abs(x) > .001f;
            })) {
                v = unit(v);
                // 普通支取 v × Z，接近竖直时用带符号 X 避免叉积退化。
                const Point3 side = v[2] > .999f ? Point3{1, 0, 0}
                    : v[2] < -.999f              ? Point3{-1, 0, 0}
                                                 : Point3{v[1], -v[0], 0};
                const auto up = unit(particle_cross(side, v));
                axes = {unit(particle_cross(v, up)), v, up};
            }
            if (axis == 1) {
                return axes;
            }
            std::swap(axes[1], axes[axis]);
            for (auto &x : axes[1]) {
                x = -x;
            }
            return axes;
        }

        Point3 transform_point(const Point3 &point, const Row &row) {
            auto result = transform_vector(point, row.axes);
            for (unsigned i = 0; i < 3; ++i) {
                result[i] += row.placement.position[i];
            }
            return result;
        }

        /// @brief 模式 5 在实例局部空间积分，消费时才使用本代变换，不回写模拟位置。
        Point3 world_position(const EmitterDefinition &e, const Row &row, const Particle &p) {
            return e.space_mode == 5 ? transform_point(p.position, row) : p.position;
        }

        void child_pose(Row &child, const Row &row, const EmitterDefinition &e, const Particle &p, bool birth_pose) {
            child.placement.position = world_position(e, row, p);
            const bool angular = (e.state_flags & 0xf0u) != 0;
            const auto direction = e.direction && angular && (birth_pose || e.follow_rotation) ? 1u : e.direction;
            if (direction >= 3 && direction <= 5) {
                // AD52614、ADDE52B。方向参考非零在准入时排除。
                constexpr unsigned axes[] = {1, 0, 2};
                const bool rotate = e.space_mode == 5 || (e.space_mode == 2 && (e.state_flags & 0x100u));
                child.axes =
                    direction_axes(rotate ? transform_vector(p.velocity, row.axes) : p.velocity, axes[direction - 3]);
            } else {
                const auto &base = direction == 2 ? row.axes : identity_axes;
                child.axes = direction && angular ? rotated_axes(base, p.angles) : base;
            }
        }

        /// @brief 父退出后没有停止指令的子代必须能自行排空。
        bool permits_child(const EmitterDefinition &parent, const EmitterDefinition &item) {
            return item.ready() && (item.draws_quad() || item.projects_mark() || item.draws_model()) &&
                (parent.stop_child || parent.kill_child || (item.flags & 2u));
        }
        /// @brief 计算着色器使用低 16 位的移位序列。每次按粒子重建，不依赖渲染次数。
        float next_unit(std::uint32_t &state) {
            state &= 65535u;
            state ^= (state << 7) & 65535u;
            state ^= state >> 9;
            state ^= (state << 8) & 65535u;
            return float(state) / 65535.f;
        }
        /// @brief 先在等间距键间插值，再施加实例倍率、可选平方和双组混合。
        template<std::size_t N>
        std::array<float, N> sampled(const ParticleSamples &table, float t, std::uint32_t seed) {
            const auto width = N * (1 + (table.flags & 1u));
            const auto count = table.values.size() / width;
            if (count < 2) {
                return {};
            }
            const auto u = std::clamp(t, 0.f, 1.f) * float(count - 1);
            const auto left = std::min(std::size_t(u), count - 2);
            const auto value = [&](std::size_t lane) {
                const auto index = left * width + lane;
                const auto v = std::lerp(table.values[index], table.values[index + width], u - float(left));
                if constexpr (N == 4) {
                    if (lane % 4 == 3) {
                        return v * table.scale[lane / 4];
                    }
                    return table.flags & 16 ? v * v : v;
                } else {
                    const auto scaled = v * table.scale[lane];
                    return table.flags & 16 ? scaled * scaled : scaled;
                }
            };
            std::array<float, N> result{};
            float weight = next_unit(seed);
            for (std::size_t i = 0; i < N; ++i) {
                if (i && (table.flags & 2u)) {
                    weight = next_unit(seed);
                }
                result[i] = width == N ? value(i) : std::lerp(value(i), value(i + N), weight);
            }
            return result;
        }

        /// @brief 19344。批内序号和定义种子混合，预览用发射毫秒代替游戏帧盐。
        std::uint32_t compiled_seed(unsigned index, unsigned definition, unsigned clock) {
            const auto hash = [](std::uint32_t x) {
                x = ((x ^ 61u) ^ (x >> 16)) * 9u;
                x = (x ^ (x >> 4)) * 668265261u;
                return x ^ (x >> 15);
            };
            return hash(hash(index) ^ definition ^ clock) & 65535u;
        }
        void advance_random(std::uint32_t &seed, unsigned count) {
            for (unsigned i = 0; i < count; ++i) {
                next_unit(seed);
            }
        }
        /// @brief 出生消耗与形状相关的随机数。后续更新和绘制各自从状态低半重新开始。
        void compiled_birth(const CompiledSimulation &c, const Row &row, Particle &p) {
            auto rng = p.seed;
            auto point = c.minimum;
            for (unsigned i = 0; i < 3; ++i) {
                const auto u = next_unit(rng);
                if (!i) {
                    p.life = c.lifetime[0] + u * c.lifetime[1];
                }
                point[i] += u * c.extent[i];
            }
            next_unit(rng);
            if (!(c.shape_flags & 512u)) {
                const auto pair = std::ranges::count_if(point, [](float x) {
                    return x != 0;
                }) == 2;
                const auto h = pair ? 0.f : 2 * next_unit(rng) - 1;
                const auto a = 2 * std::numbers::pi_v<float> * next_unit(rng);
                const auto r = std::sqrt(std::max(0.f, 1 - h * h));
                const Point3 factors{r * std::cos(a), r * std::sin(a), h};
                unsigned axis = 0;
                for (auto &x : point) {
                    if (!pair || x != 0) {
                        x *= factors[axis++];
                    }
                }
            }
            Point3 direction{};
            for (unsigned i = 0; i < 3; ++i) {
                const auto sign = (c.shape_flags >> (2 * i)) & 3u;
                auto &x = point[i];
                x = c.center[i] + (sign == 0 ? 0.f : sign == 1 ? std::abs(x) : sign == 2 ? -std::abs(x) : x);
                direction[i] = x + c.direction_offset[i];
                p.velocity[i] = std::lerp(c.velocity_low[i], c.velocity_high[i], next_unit(rng));
            }
            next_unit(rng);
            if (c.flags & (1u << 23)) {
                advance_random(rng, 8);
            }
            p.seed = rng;
            if ((c.shape_flags & 64u) && std::ranges::any_of(direction, [](float x) {
                return std::abs(x) > .001f;
            })) {
                const auto axis = c.shape_flags & 128u ? 0u : c.shape_flags & 256u ? 2u : 1u;
                p.velocity = transform_vector(p.velocity, direction_axes(direction, axis));
            }
            p.position = transform_point(point, row);
            p.velocity = transform_vector(p.velocity, row.axes);
        }
        /// @brief 普通 38 以标量半径和球面方向生成局部点，34 沿用圆柱采样。方向不写入速度列。
        Point3 birth_position(const EmitterDefinition &e, std::uint32_t seed) {
            // ADA2DA6、ADA2E7A。三轴使用连续随机列，保留原始端点次序。
            if (e.plan.shape == ParticlePlan::Shape::box) {
                Point3 point{};
                for (unsigned i = 0; i < 3; ++i) {
                    point[i] = std::lerp(e.birth.box_low[i], e.birth.box_high[i], random_unit(seed + 6 + i));
                }
                return point;
            }
            const auto angle = 2 * std::numbers::pi_v<float> * random_unit(seed + 9);
            const auto height = random_unit(seed + 10);
            // COD26 ADA37A6、ADA3A52、ADA5562。圆柱侧面与固定球面均跳过半径插值。
            const auto radius = (e.birth.shape_mode & 0x100u)
                ? e.birth.outer_radius
                : std::lerp(e.birth.inner_radius, e.birth.outer_radius, random_unit(seed + 11));
            if (e.plan.shape == ParticlePlan::Shape::shell) {
                const auto z = radius * (2.f * height - 1.f);
                const auto rho = std::sqrt(std::max(0.f, radius * radius - z * z));
                return {e.birth.center[0] + rho * std::cos(angle),
                    e.birth.center[1] + rho * std::sin(angle),
                    e.birth.center[2] + z};
            }
            return {e.birth.center[0] + radius * std::sin(angle),
                e.birth.center[1] + radius * std::cos(angle),
                e.birth.center[2] + std::lerp(-e.birth.half_height, e.birth.half_height, height)};
        }
        /// @brief ADDA820、ADDF340。无形状使用单位基，有形状但方向为零仍须按轴换列。
        Point3 rotate_birth_velocity(const EmitterDefinition &e, const Particle &p) {
            if (!e.birth.shape_mode) {
                return p.velocity;
            }
            return transform_vector(p.velocity, direction_axes(p.birth_direction, (e.birth.shape_mode >> 16) & 255u));
        }
        Particle birth(const EmitterDefinition &e, const Row &row, float time, std::uint32_t seed) {
            Particle p{};
            p.seed = seed;
            p.birth = time;

            p.angle = std::lerp(e.birth.rotation[0], e.birth.rotation[1], random_unit(seed + 37));
            if (e.plan.angular) {
                const auto &a = e.angular_range;
                for (unsigned i = 0; i < 3; ++i) {
                    p.angles[i] = std::lerp(a[0][i], a[1][i], random_unit(seed + 37 + i));
                    p.angular_velocity[i] = std::lerp(a[2][i], a[3][i], random_unit(seed + 40 + i));
                }
            }
            p.spin = std::lerp(e.birth.rotation[2], e.birth.rotation[3], random_unit(seed + 40));
            p.phase = e.atlas_mode ? 0.f : float(e.start_frame);
            if (e.plan.compiled) {
                compiled_birth(e.compiled, row, p);
                return p;
            }
            if (e.birth.pivot_low == e.birth.pivot_high) {
                p.pivot = e.birth.pivot_low;
            } else {
                for (unsigned i = 0; i < 2; ++i) {
                    const auto offset = e.birth.independent_pivot ? 65u + i : 64u;
                    p.pivot[i] = std::lerp(e.birth.pivot_low[i], e.birth.pivot_high[i], random_unit(seed + offset));
                }
            }
            p.life = mix(e.lifetime, seed + 18);
            p.position = birth_position(e, seed);
            if (e.space_mode == 2 && e.birth.shape_mode) {
                auto direction = p.position;
                for (unsigned i = 0; i < 3; ++i) {
                    direction[i] += e.direction_offset[i];
                }
                p.birth_direction = transform_vector(direction, row.axes);
            }
            if (e.space_mode != 5) {
                p.position = transform_point(p.position, row);
            }
            for (unsigned i = 0; i < 3; ++i) {
                p.size[i] = std::lerp(e.birth.min_size[i],
                    e.birth.max_size[i],
                    random_unit(seed + 43 + (e.birth.initial_mode & 0x100u ? i : 0u)));
                p.velocity[i] = std::lerp(e.birth.min_velocity[i], e.birth.max_velocity[i], random_unit(seed + i));
            }
            // 1、6 只在出生时变换点，5 保留局部点和速度。模式 2 由状态位选择出生或更新时旋转。
            if (e.space_mode == 0) {
                p.velocity = transform_vector(p.velocity, row.axes);
            } else if (e.space_mode == 2 && !(e.state_flags & 0x300u)) {
                p.velocity = rotate_birth_velocity(e, p);
            }
            for (unsigned i = 0; i < 4; ++i) {
                p.color[i] = std::lerp(e.birth.min_color[i],
                    e.birth.max_color[i],
                    random_unit(seed + 24 + ((e.birth.initial_mode & 1u) && i < 3 ? i : 0u)));
            }
            return p;
        }
        float vector_component(const std::array<std::vector<ParticleKey>, 6> &keys,
            const std::array<float, 6> &scale,
            unsigned axis,
            float t,
            std::uint32_t flags,
            std::uint32_t seed) {
            const float first = scale[axis] * curve(keys[axis], t);
            if (!(flags & 16)) {
                return first;
            }
            return std::lerp(
                first, scale[axis + 3] * curve(keys[axis + 3], t), random_unit(seed + ((flags & 32) ? axis : 0)));
        }
        /// @brief 从原始 RGB 转入线性域，保留覆盖或强度标量。
        std::array<float, 4> linear_color(std::array<float, 4> value) {
            for (unsigned i = 0; i < 3; ++i) {
                value[i] *= value[i];
            }
            return value;
        }

        /// @brief 逐粒按出生种子选取两组曲线之间的固定权重，重复观察同一帧不会再次累乘。
        std::array<float, 4> sample_color(const ParticleColorCurve &input, float age, std::uint32_t seed) {
            std::array<float, 4> output{};
            for (unsigned i = 0; i < 4; ++i) {
                output[i] = input.scale[i] * curve(input.channels[i], age);
                if (input.channels.size() == 8) {
                    const auto second = input.scale[i + 4] * curve(input.channels[i + 4], age);
                    output[i] = std::lerp(output[i], second, random_unit(seed + (input.independent ? i : 0)));
                }
            }
            return linear_color(output);
        }
        float cubic(float t) {
            return t * t * (3.f - 2.f * t);
        }

        float field_noise(float x, float y) {
            auto hash = [](float i, float j) {
                auto frac = [](float v) {
                    return v - std::floor(v);
                };
                const float a = frac(i * 0.12890625f), b = frac(j * 0.12890625f);
                constexpr float k = 3.33203125f;
                const float d = a * (b + k) + b * (a + k) + a * (a + k);
                return frac((a + b + 2 * d) * (a + d));
            };
            const float i = std::floor(x), j = std::floor(y);
            const float u = cubic(x - i), v = cubic(y - j);
            return std::lerp(
                std::lerp(hash(i, j), hash(i + 1, j), u), std::lerp(hash(i, j + 1), hash(i + 1, j + 1), u), v);
        }

        float projection(const Point3 &p, const Point3 &axis) {
            return p[0] * axis[0] + p[1] * axis[1] + p[2] * axis[2];
        }

        /// @brief 编译更新程序的嵌套噪声。每次外循环把上一轮的值反馈到第一轴。
        float field_speed(const ParticleField &field, const Point3 &p, float time) {
            float x = projection(p, field.direction) * field.frequency[0];
            float y = projection(p, field.tangent) * field.frequency[1];
            float sum = 0;
            for (unsigned i = 0; i < std::min(field.iterations, 8u); ++i) {
                float u = x + sum, v = y, weight = field.weight, shift = (time + field.time_offset) * field.speed;
                sum = 0;
                for (unsigned j = 0; j < std::min(field.octaves, 8u); ++j) {
                    u += shift;
                    sum += weight * field_noise(u, v);
                    u *= 2;
                    v *= 2;
                    weight *= 0.5f;
                    shift *= field.speed_decay;
                }
                x *= field.gain;
                y *= field.gain;
            }
            const float w = std::clamp(sum, 0.f, 1.f);
            const float s = (field.pivot - w) * field.slope;
            const float shape = w < field.pivot
                ? w * field.pivot / (w + 1.e-6f + s)
                : (w == 1.f ? 1.f : 1.f + (w - 1.f) * (1.f - field.pivot) / (1.f - w - s));
            const float value = field.magnitude + shape * field.amplitude;
            return field.flags & 16 ? std::min(value * field.scale + field.bias, field.ceiling) : value;
        }

        /// @brief 全局场跳过包围盒，局部场在自己的基中计算到最近面的距离。
        float field_weight(const ParticleField &field, const Point3 &p) {
            if (field.flags & 2) {
                return 1;
            }
            const float x = p[0] - field.origin[0], y = p[1] - field.origin[1];
            const Point3 local{
                x * field.x[0] + y * field.x[1], x * field.y[0] + y * field.y[1], p[2] - field.origin[2]};
            float edge = std::numeric_limits<float>::max();
            for (unsigned i = 0; i < 3; ++i) {
                edge = std::min({edge, local[i] - field.minimum[i], field.maximum[i] - local[i]});
            }
            if (edge < 0) {
                return 0;
            }
            return field.edge == 0 ? 1.f : cubic(std::min(1.f, edge * field.edge));
        }

        Point3 field_velocity(const CompiledSimulation &q,
            Particle &p,
            std::uint32_t seed,
            float age,
            float time,
            std::span<const ParticleField> fields) {
            p.field_hit = false;
            if (fields.empty() || !(q.flags & 128u)) {
                return {};
            }
            const float strength = q.field.values.empty() ? 1.f : sampled<1>(q.field, age, seed)[0];
            Point3 capped{}, extra{};
            float remaining = 1;
            for (const auto &field : fields) {
                auto weight = field_weight(field, p.position);
                if (field.flags & 8) {
                    weight = std::min(weight, remaining);
                    remaining -= weight;
                }
                if (weight <= 0) {
                    continue;
                }
                const float speed = weight * strength * field_speed(field, p.position, time);
                if (!std::isfinite(speed)) {
                    continue;
                }
                p.field_hit = true;
                auto &velocity = ((field.flags & 16) || !(q.field.flags & 32)) ? capped : extra;
                for (unsigned i = 0; i < 3; ++i) {
                    velocity[i] += speed * field.direction[i];
                }
            }
            const float length = std::sqrt(projection(capped, capped));
            const float scale = length > q.field_limit && length > 0 ? q.field_limit / length : 1.f;
            for (unsigned i = 0; i < 3; ++i) {
                extra[i] += scale * capped[i];
            }
            return extra;
        }

        /// @brief COD26 ADD214E、ADC0EE0、ADC14E0。对当前速度通道施加阻力和重力，位置只积分一次。
        void apply_forces(
            const EmitterDefinition &e, const Basis &axes, Particle &p, float age, float progress, float dt) {
            const auto drag = [&] {
                if (e.forces.drag_curves[0].empty()) {
                    return;
                }
                const auto t = (e.forces.drag_flags & 4u) ? progress : age;
                float rate = e.forces.drag_scale[0] * curve(e.forces.drag_curves[0], t);
                if (e.forces.drag_flags & 16u) {
                    const auto other = e.forces.drag_scale[1] * curve(e.forces.drag_curves[1], t);
                    rate = std::lerp(rate, other, random_unit(p.seed + 15));
                }
                const auto factor = std::clamp(1.f - rate * dt, 0.f, 1.f);
                for (auto &v : p.velocity) {
                    v *= factor;
                }
            };
            for (const auto force : e.plan.forces) {
                if (force == ParticleForce::drag) {
                    drag();
                    continue;
                }
                // AD755D4 的场景默认值，尚无 AD98450 的运行时覆盖输入。
                const auto delta = default_gravity * mix(e.forces.gravity_scale, p.seed + 47) * dt;
                if (e.space_mode == 5) {
                    for (unsigned i = 0; i < 3; ++i) {
                        p.velocity[i] += axes[i][2] * delta;
                    }
                } else {
                    p.velocity[2] += delta;
                }
            }
        }

        /// @brief 临时场速和运动曲线不写回粒子持久速度。
        void integrate_compiled(const CompiledSimulation &c,
            const Row &row,
            Particle &p,
            float age,
            float dt,
            float time,
            std::span<const ParticleField> fields) {
            // 19602。无碰撞时权重从 1 开始，非负速率下饱和为 1。场与曲线仅参与本步。

            age = std::min(1.f, age + dt / p.life);
            auto rng = p.seed;
            advance_random(rng, 5);
            const float gravity = c.acceleration[0] + next_unit(rng) * c.acceleration[1];
            p.velocity[2] += default_gravity * gravity * dt;
            const auto field = field_velocity(c, p, rng, age, time, fields);
            if (!c.field.values.empty()) {
                next_unit(rng);
            }
            auto motion = sampled<3>(c.motion, age, rng);
            if (!c.motion.values.empty()) {
                advance_random(rng, 4);
                if (!(c.motion.flags & 8u)) {
                    motion = transform_vector(motion, row.axes);
                }
            }
            const auto drag = sampled<1>(c.drag, age, rng)[0];
            const auto factor = std::clamp(1.f - drag * dt, 0.f, 1.f);
            for (unsigned i = 0; i < 3; ++i) {
                p.velocity[i] *= factor;
                p.position[i] += (p.velocity[i] + field[i] + motion[i]) * dt;
            }
        }

        void integrate(const EmitterDefinition &e,
            const Row &row,
            Particle &p,
            float age,
            float progress,
            float dt,
            float time,
            std::span<const ParticleField> fields) {
            if (e.plan.compiled) {
                integrate_compiled(e.compiled, row, p, age, dt, time, fields);
                p.angle += p.spin * dt;
                return;
            } else if (e.plan.velocity_curve) {
                for (unsigned i = 0; i < 3; ++i) {
                    p.velocity[i] = vector_component(e.motion_curves, e.motion_scale, i, age, e.motion_mode, p.seed);
                }
                // ADD1F87。只旋转本步曲线新写入的速度，不重复旋转持久速度。
                if (e.space_mode == 2 && (e.state_flags & 0x10cu) == 0x104u) {
                    p.velocity = rotate_birth_velocity(e, p);
                } else if (e.space_mode == 5 && (e.motion_mode & 0x80u)) {
                    // 局部积分且曲线使用世界方向，按当前实例的正交基逆变换向量。
                    const auto world = p.velocity;
                    for (unsigned i = 0; i < 3; ++i) {
                        const auto &axis = row.axes[i];
                        p.velocity[i] = axis[0] * world[0] + axis[1] * world[1] + axis[2] * world[2];
                    }
                }
            }
            apply_forces(e, row.axes, p, age, progress, dt);
            for (unsigned i = 0; i < 3; ++i) {
                p.position[i] += p.velocity[i] * dt;
            }
            p.angle += p.spin * dt;
            if (e.plan.angular) {
                for (unsigned i = 0; i < 3; ++i) {
                    p.angles[i] += p.angular_velocity[i] * dt;
                }
            }
            const auto first = e.phase_rate[0] * curve(e.phase[0], age);
            p.phase += dt *
                ((e.atlas_flags & 16)
                        ? std::lerp(first, e.phase_rate[1] * curve(e.phase[1], age), random_unit(p.seed + 50))
                        : first);
        }

        /// @brief COD26 AD47401–AD47428，取随机表低半字，在含两个端点的整数区间选取批量。
        std::uint32_t initial_count(const EmitterDefinition &e, std::uint32_t seed) {
            const auto span = std::uint64_t(e.burst[1] - e.burst[0]) + 1;
            const auto bits = std::bit_cast<std::uint32_t>(random_unit(seed + 20)) & 65535u;
            return std::uint32_t(e.burst[0]) + std::uint32_t((span * bits) >> 16);
        }

        /// @brief COD26 AD50DF4–AD50F24。只修改本批新生尾段，历史端点由上一批占用。
        void distribute_births(
            std::span<Particle> batch, const Generation &g, const EmitterDefinition &e, const Row &row, float clock) {
            if (batch.size() < 2) {
                return;
            }
            const auto &origin = row.placement.position;
            Point3 delta{};
            for (unsigned i = 0; i < 3; ++i) {
                delta[i] = g.submitted_origin[i] - origin[i];
            }
            // birth 已把其他模式转换到世界空间。模式 5 仍须将世界位移投到当前子轴。
            if (e.space_mode == 5) {
                const auto world = delta;
                for (unsigned i = 0; i < 3; ++i) {
                    const auto &axis = row.axes[i];
                    delta[i] = world[0] * axis[0] + world[1] * axis[1] + world[2] * axis[2];
                }
            }
            const float interval = std::max(0.f, clock - g.submitted);
            const float increment = 1.f / float(batch.size());
            float weight = 0;
            for (auto &p : batch) {
                for (unsigned i = 0; i < 3; ++i) {
                    p.position[i] += delta[i] * weight;
                }
                p.birth -= interval * weight;
                weight += increment;
            }
        }

        void activate_due(Generation &g, const EmitterDefinition &e, const Row &row, float clock) {
            const auto first = g.live.size();
            std::erase_if(g.waiting, [&](const auto &pending) {
                if (pending.first > clock) {
                    return false;
                }
                g.live.push_back(birth(e, row, clock, pending.second));
                auto &p = g.live.back();
                p.serial = ++g.serial;
                if (e.draws_model()) {
                    // 列 19 按出生序号取余，随机路径取种子偏移 22 的低字。压紧与切档都不改变候选。
                    const auto choose = [&](const auto &table, bool sequential, unsigned offset) {
                        const auto count = static_cast<std::uint32_t>(table.size());
                        const auto word = std::bit_cast<std::uint32_t>(random_unit(p.seed + offset)) & 65535u;
                        return sequential ? (p.serial - 1) % count : (word * count) >> 16;
                    };
                    p.model_candidate = choose(e.models, e.sequential_model, 22);
                    if (!e.angle_offsets.empty()) {
                        const auto &extra = e.angle_offsets[choose(e.angle_offsets, e.sequential_angle, 37)];
                        for (unsigned axis = 0; axis < 3; ++axis) {
                            p.angles[axis] += extra[axis];
                        }
                    }
                }
                return true;
            });
            if (e.emits_by_distance()) {
                distribute_births(std::span(g.live).subspan(first), g, e, row, clock);
            }
        }

        float separation(const Point3 &a, const Point3 &b) {
            return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
        }

        void emit(Generation &g,
            const EmitterDefinition &e,
            const Row &row,
            const Point3 &previous_origin,
            float clock,
            DistanceCounts &counts) {
            if (g.stopped) {
                return;
            }
            const auto &origin = row.placement.position;
            const bool by_distance = e.emits_by_distance();
            const auto wait = mix(e.start_delay, g.seed + 19);
            if (by_distance && g.tick == 0) {
                g.submitted_origin = origin;
            }
            if (clock < wait) {
                // AD4813E–180。启动等待只走等待时钟，保留初始原点，首个有效区间从零计时。
                g.submitted = by_distance ? float(g.tick) / ticks_per_second : clock;
                return;
            }
            const auto duration = mix(e.period, g.seed + 18);
            if ((e.period[0] || e.period[1]) && clock - wait >= duration) {
                g.waiting.clear();
                return;
            }
            // AD48BF1、AD4A628。延期批先用旧快照激活，新提交不得覆盖本轮历史。
            const bool delayed_distance = by_distance && (e.delay[0] > 0 || e.delay[1] > 0);
            if (delayed_distance && !g.waiting.empty()) {
                activate_due(g, e, row, clock);
            }
            const auto room = e.capacity - g.live.size() - g.waiting.size();
            if (by_distance && !room) {
                return;
            }
            const auto previous = float(std::max<std::int64_t>(0, g.tick - 2)) / ticks_per_second;
            const bool first = !by_distance && (g.tick == 0 || previous < wait);
            const auto rate = mix(e.rate, g.seed + 20);
            const auto elapsed = clock - g.submitted;
            const bool burst = (e.flags & 2u) != 0;
            // 回退比较相邻系统位置，但阈值的时间从上次发射提交算起。
            const bool fallback =
                by_distance && e.permits_time_fallback() && separation(origin, previous_origin) <= 10.f * elapsed;
            float demand = elapsed * rate + g.carry;
            if (by_distance && !fallback) {
                demand = separation(origin, g.submitted_origin) * mix(e.distance_rate, g.seed + 21) + g.carry;
            } else if (burst) {
                demand = first ? float(initial_count(e, g.seed)) : 0.f;
            }
            if (!room) {
                g.carry = std::min(1.f, demand);
                g.submitted = clock;
            } else if (demand >= 1 || (first && !burst && rate > 0)) {
                const auto count = std::min(float(room),
                    !burst && first ? std::max(1.f, std::floor(rate / ticks_per_second)) : std::floor(demand));
                const auto frame_ms =
                    std::uint32_t(g.start + std::max<std::int64_t>(0, g.tick - 1) * 1000 / ticks_per_second);
                for (unsigned i = 0; i < unsigned(count); ++i) {
                    const auto seed = (g.seed + row.index + frame_ms + 10111u * (i & 255u)) % 16361u;
                    g.waiting.emplace_back(clock + std::max(0.f, mix(e.delay, seed + 19)),
                        e.plan.compiled ? compiled_seed(i, e.compiled.seed, frame_ms) : seed);
                }
                if (by_distance) {
                    counts.submitted += unsigned(count);
                    if (fallback) {
                        counts.fallback += unsigned(count);
                    }
                    if (!delayed_distance) {
                        activate_due(g, e, row, clock);
                    }
                    g.submitted_origin = origin;
                }
                g.carry = demand - std::floor(demand);
                g.submitted = clock;
            }
            if (!by_distance) {
                activate_due(g, e, row, clock);
            }
        }

        Basis projection_axes(const Basis &, unsigned, float);
        ImpactSample projection_sample(const Row &row,
            const EmitterDefinition &e,
            const Particle &p,
            Point3 position,
            Point3 size,
            std::array<float, 4> color,
            std::uint32_t component) {
            const auto [x, y, z] = size;
            for (auto &v : color) {
                v = std::round(std::clamp(v, 0.f, 1.f) * 255.f) / 255.f;
            }
            const auto slot = std::size_t(fraction(p.seed + 22) * float(e.marks.size()));
            const Point3 extent{z == 0 ? std::max(x, y) : z, x, y == 0 ? x : y};
            const auto axes = projection_axes(row.axes, e.mark_axis, p.angle);
            // 原生 2..5 交换面内轴。预览的第二面内轴已为贴图方向取反。
            const auto dx = p.pivot[0] * extent[1];
            const auto dy = p.pivot[1] * extent[2];
            for (unsigned i = 0; i < 3; ++i) {
                position[i] += axes[2][i] * (e.mark_axis < 2 ? dy : dx) - axes[1][i] * (e.mark_axis < 2 ? dx : dy);
            }
            return {&e.marks[slot], position, extent, axes, color, component, e.birth_mark.has_value()};
        }
        /// @brief 仅消费 emit 实际追加的尾段，延迟队列、视图重采样和父组件跟随均不重复发起。
        void request_marks(Playback &playback,
            const Row &row,
            const EmitterDefinition &e,
            std::span<const Particle> born,
            std::int64_t clock,
            std::uint32_t root) {
            auto &pool = playback.impacts;
            for (const auto &p : born) {
                ++pool.counters.requests;
                auto sample = projection_sample(row, e, p, world_position(e, row, p), p.size, p.color, root);
                if (playback.quality < e.mark_quality || std::ranges::max(sample.size) < 0.1f ||
                    !std::ranges::all_of(sample.size, [](float x) {
                    return x > 0 && std::isfinite(x);
                })) {
                    ++pool.counters.filtered;
                    continue;
                }
                if (!sample.material->bound()) {
                    ++pool.counters.unbound;
                    continue;
                }
                const auto slot = std::uint32_t(sample.material - e.marks.data());
                sample.material = nullptr;
                pool.pending.push_back({sample,
                    *e.birth_mark,
                    row.table.key,
                    row.placement.system,
                    e.marks[slot].key,
                    e.index,
                    slot,
                    clock,
                    clock - 1});
            }
        }

        /// @brief 零时刻只建批。后续在区间起点取到期行，按起始年龄积分一次，再按终点年龄回收。
        void step(Generation &g,
            const EmitterDefinition &e,
            const Row &row,
            const ParticleScene &scene,
            std::uint32_t root,
            const Point3 &previous_origin,
            DistanceCounts &counts) {
            const auto end = float(g.tick) / ticks_per_second;
            const auto start = g.tick > 0 ? float(g.tick - 1) / ticks_per_second : 0.f;
            // COD26 AD4A5A7、AD4A642、AD50A10。延迟只控制准入，出生起点重设为本轮时钟。
            const auto first = g.live.size();
            emit(g, e, row, previous_origin, start, counts);
            if (e.emits_by_distance()) {
                counts.activated += std::uint32_t(g.live.size() - first);
            }
            if (e.birth_mark && g.live.size() > first) {
                request_marks(*scene.playback,
                    row,
                    e,
                    std::span(g.live).subspan(first),
                    g.start + std::max<std::int64_t>(0, g.tick - 1) * 1000 / ticks_per_second,
                    root);
            }
            if (!g.tick) {
                return;
            }
            const float duration = mix(e.period, g.seed + 18);
            const float progress =
                duration > 0 ? std::max(0.f, start - mix(e.start_delay, g.seed + 19)) / duration : 0.f;
            for (std::size_t i = 0; i < g.live.size();) {
                auto &p = g.live[i];
                integrate(e,
                    row,
                    p,
                    (start - p.birth) / p.life,
                    progress,
                    1.f / ticks_per_second,
                    float(g.start) * 0.001f + start,
                    scene.fields());
                if (end - p.birth >= p.life) {
                    p = g.live.back();
                    g.live.pop_back();
                } else {
                    ++i;
                }
            }
        }

        // COD26 84B145E、84B15FE → 2696C88。普通视图用垂直半视场角正切，组件位 22 绕过。
        constexpr float particle_view_scale = 2.118673086166382f;

        /// @brief 63 号按修正后的逐粒视距采样，两个尺寸轴共用同一随机权重。
        float distance_size(const EmitterDefinition &e, float distance, std::uint32_t seed) {
            const auto u = std::clamp(distance / e.distance_range, 0.f, 1.f);
            const auto first = curve(e.distance_curves[0], u) * e.distance_scale[0];
            if (!(e.distance_flags & 0x10u)) {
                return first;
            }
            const auto second = curve(e.distance_curves[1], u) * e.distance_scale[1];
            return std::lerp(first, second, random_unit(seed + 55));
        }

        /// @brief 19408。每个可选通道按程序推进随机序列，缺省颜色与颜色表均占四次。
        void sample_compiled(const CompiledSimulation &c,
            const Particle &p,
            float age,
            float d,
            float distance_scale,
            float fade,
            QuadSample &q) {
            auto rng = p.seed;
            advance_random(rng, 5);
            if (c.size.values.empty()) {
                const auto a = next_unit(rng);
                const auto b = next_unit(rng);
                for (unsigned i = 0; i < 2; ++i) {
                    const auto weight = (c.flags & 2048u) ? age : (i && (c.flags & 4096u)) ? b : a;
                    q.size[i] = std::lerp(c.size_low[i], c.size_high[i], weight);
                }
            } else {
                q.size = sampled<3>(c.size, age, p.seed);
            }
            const auto x = next_unit(rng);
            const auto second = next_unit(rng);
            const auto y = c.flags & (1u << 20) ? second : x;
            if (!c.emission.values.empty()) {
                q.emission = sampled<4>(c.emission, age, rng);
                advance_random(rng, 4);
            }
            if (c.color.values.empty()) {
                float first = 0;
                for (unsigned i = 0; i < 4; ++i) {
                    const auto u = next_unit(rng);
                    if (!i) {
                        first = u;
                    }
                    q.color[i] = c.color_base[i] + c.color_span[i] * ((c.flags & 8192u) ? u : first);
                }
            } else {
                q.color = sampled<4>(c.color, age, rng);
                advance_random(rng, 4);
            }
            if (!c.intensity.values.empty()) {
                const auto intensity = sampled<1>(c.intensity, age, rng)[0];
                for (unsigned i = 0; i < 3; ++i) {
                    q.color[i] *= intensity;
                }
            }
            const auto distance = (c.flags & (1u << 21)) ? d * distance_scale : d;
            q.color[3] *= fade * std::clamp((distance - c.fade[0]) * c.fade[1], 0.f, 1.f) *
                (1.f - std::clamp((distance - c.fade[2]) * c.fade[3], 0.f, 1.f));

            q.pivot = {c.offset[0] + x * c.span[0], c.offset[1] + y * c.span[1]};
            q.phase = sampled<1>(c.phase, age, p.seed)[0];
        }

        /// @brief 投影轴固定在来源基中。绕该轴旋转切线，提交时按贴花坐标翻转 V。
        Basis projection_axes(const Basis &base, unsigned mode, float angle) {
            const auto axis = mode / 2;
            auto normal = identity_axes[axis];
            if (!(mode & 1)) {
                normal[axis] = -1;
            }
            const auto &start = identity_axes[axis == 2 ? 1 : 2];
            const auto turn = particle_cross(normal, start);
            if (axis == 2) {
                angle -= std::numbers::pi_v<float> * 0.5f;
            }
            const auto c = std::cos(angle), s = std::sin(angle);
            Point3 tangent;
            for (unsigned i = 0; i < 3; ++i) {
                tangent[i] = start[i] * c + turn[i] * s;
            }
            const auto other = particle_cross(tangent, normal);
            Basis axes{normal, axis == 1 ? tangent : other, axis == 1 ? other : tangent};
            for (auto &v : axes[2]) {
                v = -v;
            }
            for (auto &v : axes) {
                v = transform_vector(v, base);
            }
            return axes;
        }

        void collect(const Generation &g,
            const Row &row,
            const EmitterDefinition &e,
            std::uint32_t root_component,
            float distance,
            const render::VisibilityView &view,
            ParticleFrame &out) {
            if (e.birth_mark) {
                return;
            }
            const auto &eye = view.source_eye;
            const auto distance_scale = (e.flags & (1ull << 22)) ? 1.f : view.tan_half_fov * particle_view_scale;
            const float fade = e.fade_start > 0 ? curve(e.fade, distance / e.fade_start) : 1.f;
            const bool oriented = e.plan.output == ParticleOutput::oriented;
            Point3 horizontal{}, vertical{};
            if (oriented) {
                horizontal = transform_vector(e.quad.local_axes[0], row.axes);
                vertical = transform_vector(e.quad.local_axes[1], row.axes);
            }
            for (const auto &p : g.live) {
                out.field_hits += p.field_hit;
                QuadSample q;
                const float age = (float(g.tick) / ticks_per_second - p.birth) / p.life;
                if (!e.plan.compiled && !e.draws_model()) {
                    q.color = e.tint.channels.empty() ? p.color : sample_color(e.tint, age, p.seed + 24);
                    if (!e.emission.channels.empty()) {
                        q.emission = sample_color(e.emission, age, p.seed + 28);
                        q.emission[3] *= fade;
                    }
                    q.color[3] *= fade;
                    if (q.color[3] <= 0) {
                        continue;
                    }
                }
                q.position = world_position(e, row, p);
                q.size = p.size;
                if (!e.size_curves[0].empty()) {
                    for (unsigned i = 0; i < 3; ++i) {
                        const auto size =
                            vector_component(e.size_curves, e.size_scale, i, age, e.size_flags, p.seed + 43);
                        q.size[i] = e.size_mode ? size : size * p.size[i];
                    }
                }
                if (e.draws_model()) {
                    if (!e.distance_curves[0].empty()) {
                        const auto d =
                            std::hypot(eye[0] - q.position[0], eye[1] - q.position[1], eye[2] - q.position[2]);
                        const auto factor = distance_size(e, d * distance_scale, p.seed);
                        for (auto &axis : q.size) {
                            axis *= factor;
                        }
                    }
                    if (!std::ranges::all_of(q.size, [](float size) {
                        return size > 0 && std::isfinite(size);
                    })) {
                        continue;
                    }
                    const auto axes = e.plan.angular ? rotated_axes(row.axes, p.angles) : row.axes;
                    auto transform = render::identity_matrix;
                    for (unsigned i = 0; i < 3; ++i) {
                        for (unsigned j = 0; j < 3; ++j) {
                            transform[4 * i + j] = axes[i][j] * q.size[i];
                        }
                        transform[12 + i] = q.position[i];
                    }
                    // 驻留换档会继承播放状态，场景模型序号必须按当前定义重新解析。
                    if (p.model_candidate < e.models.size()) {
                        auto &sample = out.models.emplace_back(ModelSample{e.models[p.model_candidate], transform});
                        // 普通模型走独立实例记录。出生颜色仍是原值，曲线采样已完成 RGB 平方。
                        if (e.state_flags & (1ull << 19)) {
                            sample.color = e.tint.channels.empty() ? linear_color(p.color)
                                                                   : sample_color(e.tint, age, p.seed + 24);
                        }
                        if (!e.emission.channels.empty()) {
                            sample.emission = sample_color(e.emission, age, p.seed + 28);
                        }
                    }
                    continue;
                }
                if (e.projects_mark()) {
                    if (out.quality >= e.mark_quality && e.mark_axis < 6 && !e.marks.empty()) {
                        out.marks.push_back(projection_sample(row, e, p, q.position, q.size, q.color, root_component));
                    }
                    continue;
                }
                q.angle = p.angle;
                q.phase = p.phase;
                q.random_start = e.atlas_mode ? fraction(p.seed + 23) : 0;
                // 普通四边形的两个方向各有固定位与随机覆盖位，随机表索引相对出生种子。
                if (!e.plan.compiled) {
                    // AD6E87B：定向面片沿固定的两轴偏移，单轴自旋只进入绘制。
                    if (oriented) {
                        q.horizontal = horizontal;
                        q.vertical = vertical;
                        q.pivot = p.pivot;
                    } else {
                        q.pivot = {p.pivot[0], -p.pivot[1]};
                    }
                    const auto flip = [&](unsigned bit, unsigned offset) {
                        return (e.state_flags & (2ull << bit)) ? fraction(p.seed + offset) >= 0.5f
                                                               : (e.state_flags & (1ull << bit)) != 0;
                    };
                    q.uv_flip = unsigned(flip(11, 51)) | (unsigned(flip(13, 52)) << 1);
                }
                const bool scale_by_distance =
                    !e.distance_curves[0].empty() || (e.plan.compiled && e.distance_range > 0);
                const auto d = (e.plan.compiled || scale_by_distance)
                    ? std::hypot(eye[0] - q.position[0], eye[1] - q.position[1], eye[2] - q.position[2])
                    : 0.f;
                if (e.plan.compiled) {
                    ++out.compiled;
                    sample_compiled(e.compiled, p, age, d, distance_scale, fade, q);
                    if (q.color[3] <= 0) {
                        continue;
                    }
                }
                if (scale_by_distance) {
                    const auto factor = distance_size(e, d * distance_scale, p.seed);
                    q.size[0] *= factor;
                    q.size[1] *= factor;
                    if (q.size[0] == 0 || q.size[1] == 0) {
                        continue;
                    }
                }
                if (e.plan.output == ParticleOutput::streak) {
                    // AD703D4、AD73770。先按粒子速度改变半长和中心，再以视点求横轴。
                    const auto v = e.space_mode == 5 ? transform_vector(p.velocity, row.axes) : p.velocity;
                    const float speed = std::hypot(v[0], v[1], v[2]);
                    if (!(speed > 0)) {
                        continue;
                    }
                    if (e.quad.stretch_by_speed) {
                        q.size[1] *= speed;
                        const auto [low, high] = e.quad.streak_limits;
                        if (low != 0 || high != 0) {
                            q.size[1] = std::min(high, std::max(low, q.size[1]));
                        }
                    }
                    for (unsigned i = 0; i < 3; ++i) {
                        q.vertical[i] = v[i] / speed;
                        q.position[i] += q.vertical[i] * (e.quad.reverse_streak ? -q.size[1] : q.size[1]);
                    }
                }
                q.root_component = root_component;
                q.parent_slot = g.parent_slot;
                q.emitter = &e;
                q.definition = row.placement.system;
                q.candidate = std::uint32_t(fraction(p.seed + 22) * float(e.quad.materials.size()));
                q.material = e.quad.materials[q.candidate];
                out.quads.push_back(q);
            }
        }

        /// @brief 29 只在新生区间选一次。子系统独立计时，死亡后按父定义决定清除或停发。
        void advance_children(const ParticleScene &scene, Generation &g, const Row &row, const EmitterDefinition &e) {
            for (auto &p : g.live) {
                if (p.child != ChildState::unselected) {
                    continue;
                }
                p.child = ChildState::missing;
                const auto slot = std::uint32_t(fraction(p.seed + 22) * float(e.children.size()));
                const auto candidate = e.children[slot];
                if (candidate.unsupported) {
                    p.child = ChildState::unsupported;
                    continue;
                }
                const auto key = candidate.key;
                auto found = scene.systems.find({row.table.key, key});
                if (found == scene.systems.end()) {
                    continue;
                }
                p.child = ChildState::unsupported;
                for (const auto &emitter : found->second.emitters) {
                    if (!permits_child(e, emitter)) {
                        continue;
                    }
                    if (emitter.flags & (1ull << (23 + scene.playback->quality))) {
                        if (p.child != ChildState::active) {
                            p.child = ChildState::filtered;
                        }
                        continue;
                    }
                    auto &child = g.children.emplace_back();
                    ++g.spawns;
                    child.parent = p.serial;
                    child.system = key;
                    child.emitter = emitter.index;
                    child.parent_slot = slot;
                    child.start = g.start + g.tick * 1000 / ticks_per_second;
                    child.seed = (emitter.seed + p.seed + p.serial) % 16361u;
                    child.origin.table = row.table;
                    child.origin.index = row.index;
                    child.origin.placement.system = key;
                    child_pose(child.origin, row, e, p, true);
                    p.child = ChildState::active;
                }
            }
            std::erase_if(g.children, [&](Generation &child) {
                const auto previous_origin = child.origin.placement.position;
                const auto parent = std::ranges::find(g.live, child.parent, &Particle::serial);
                if (parent == g.live.end()) {
                    if (e.kill_child) {
                        ++g.hard_stops;
                        return true;
                    }
                    if (e.stop_child && !child.stopped) {
                        ++g.soft_stops;
                        child.stop_emission();
                    }
                } else if (e.follow == 1 && child.tick >= 0) {
                    child_pose(child.origin, row, e, *parent, false);
                }
                const auto found = scene.systems.find({row.table.key, child.system});
                if (found == scene.systems.end() || child.emitter >= found->second.emitters.size()) {
                    return true;
                }
                ++child.tick;
                const auto serial = child.serial;
                step(child,
                    found->second.emitters[child.emitter],
                    child.origin,
                    scene,
                    e.index,
                    previous_origin,
                    g.distance);
                g.child_births += child.serial - serial;
                const auto &item = found->second.emitters[child.emitter];
                const auto elapsed = float(std::max<std::int64_t>(0, child.tick - 1)) / ticks_per_second;
                const auto emitting = elapsed - mix(item.start_delay, child.seed + 19);
                const bool finished = (item.flags & 2u)
                    ? emitting >= 0
                    : (item.period[0] || item.period[1]) && emitting >= mix(item.period, child.seed + 18);
                return (child.stopped || finished) && child.live.empty() && child.waiting.empty();
            });
        }

        /// @brief 印记和距离提交历史须从实际出生时刻重放，不能套用活粒子的十秒窗口。
        bool needs_full_history(const ParticleScene &scene, const Row &row, const EmitterDefinition &e) {
            return e.birth_mark || e.emits_by_distance() || std::ranges::any_of(e.children, [&](const auto &child) {
                const auto it = scene.systems.find({row.table.key, child.key});
                return it != scene.systems.end() && std::ranges::any_of(it->second.emitters, [](const auto &item) {
                    return item.ready() && (item.birth_mark || item.emits_by_distance());
                });
            });
        }

        /// @brief 固定步推进，仅操作实例，不持有视图或绘制记录。
        void advance_generation(const ParticleScene &scene, const Row &row, const EmitterDefinition &e, Generation &g) {
            constexpr auto max_replay_ticks = ticks_per_second * 10;
            const auto &playback = *scene.playback;

            const auto elapsed = playback.time - g.start;
            if (elapsed < 0) {
                return;
            }
            const auto target = elapsed * ticks_per_second / 1000;
            // 限制大跨度跳转的补算成本，正常逐帧采样保留累计余量。
            // -1 表示尚未执行第零步，不能把出生步算进已流逝的十秒。
            if (target - std::max<std::int64_t>(0, g.tick) > max_replay_ticks && !needs_full_history(scene, row, e)) {
                g.live.clear();
                g.children.clear();
                g.spawns = g.soft_stops = g.hard_stops = g.child_births = 0;
                g.waiting.clear();
                g.tick = target - max_replay_ticks;
                g.submitted = float(g.tick) / ticks_per_second;
                g.carry = 0;
            }
            while (g.tick < target) {
                if (g.tick >= 0 && g.live.empty() && g.waiting.empty() && g.children.empty() &&
                    (g.stopped || ((e.flags & 2u) && g.serial))) {
                    g.tick = target;
                    break;
                }
                ++g.tick;
                if (playback.stop_tick && g.tick >= *playback.stop_tick) {
                    g.stop_emission();
                }
                step(g, e, row, scene, e.index, row.placement.position, g.distance);
                if (e.plan.output == ParticleOutput::controller) {
                    advance_children(scene, g, row, e);
                }
            }
        }
        /// @brief 同一步可以多视图读取，特写筛选只影响输出。
        void sample_generations(const ParticleScene &scene,
            const Row &row,
            const EmitterDefinition &e,
            std::span<const Generation> generations,
            float squared,
            const render::VisibilityView &view,
            ParticleFrame &out,
            bool visible) {
            for (const auto &g : generations) {
                if (g.tick < 0) {
                    continue;
                }
                out.root_births += g.serial;
                out.distance_submitted += g.distance.submitted;
                out.distance_fallback += g.distance.fallback;
                out.distance_activated += g.distance.activated;
                out.waiting += std::uint32_t(g.waiting.size());
                out.live += std::uint32_t(g.live.size());
                if (g.stopped) {
                    out.draining += std::uint32_t(g.live.size());
                }
                if (e.draws_quad() || e.projects_mark() || e.draws_model()) {
                    if (visible) {
                        collect(g, row, e, e.index, std::sqrt(squared), view, out);
                    }
                    continue;
                }
                out.parents += std::uint32_t(g.live.size());
                out.spawns += g.spawns;
                out.soft_stops += g.soft_stops;
                out.hard_stops += g.hard_stops;
                out.child_births += g.child_births;
                for (const auto &parent : g.live) {
                    out.missing_children += parent.child == ChildState::missing;
                    out.unsupported_children += parent.child == ChildState::unsupported;
                    out.filtered_children += parent.child == ChildState::filtered;
                }
                for (const auto &child : g.children) {
                    const auto it = scene.systems.find({row.table.key, child.system});
                    if (it == scene.systems.end() || child.emitter >= it->second.emitters.size()) {
                        continue;
                    }
                    ++out.children;
                    out.live += std::uint32_t(child.live.size());
                    out.waiting += std::uint32_t(child.waiting.size());
                    if (child.stopped) {
                        out.draining += std::uint32_t(child.live.size());
                    }
                    if (visible) {
                        collect(child,
                            child.origin,
                            it->second.emitters[child.emitter],
                            e.index,
                            std::sqrt(squared),
                            view,
                            out);
                    }
                }
            }
        }
        /// @brief 仅在播放时刻变化时进行空间重入、退出与回收。
        void advance_component(const ParticleScene &scene,
            const Row &row,
            const EmitterDefinition &e,
            const ComponentKey &id,
            bool inside,
            bool first,
            bool stopped) {
            auto &playback = *scene.playback;
            const auto &p = row.placement;
            if (!inside && !playback.components.contains(id)) {
                return;
            }
            auto &generations = playback.components[id];
            if (inside) {
                if ((first || !stopped) && (generations.empty() || generations.back().stopped)) {
                    auto &g = generations.emplace_back();
                    g.start = (first ? 0 : playback.time) + p.start_offset_ms;
                    g.seed = (e.seed + std::uint32_t(g.start) + row.index) % 16361u;
                }
            } else if (!generations.empty()) {
                generations.back().stop_emission();
            }

            for (auto &g : generations) {
                advance_generation(scene, row, e, g);
            }
            if (scene.independent) {
                return;
            }
            std::erase_if(generations, [](const auto &g) {
                return g.stopped && g.live.empty() && g.children.empty();
            });
            if (generations.empty()) {
                playback.components.erase(id);
            }
        }
    }

    namespace {
        /// @brief 定义与放置就绪后只统计一次，渲染执行器不遍历实例或子系统。
        void prepare_budgets(ParticleScene &scene) {
            for (const auto &[key, system] : scene.systems) {
                for (const auto &material : system.materials) {
                    scene.budgets.try_emplace(material.index, QuadBudget{material});
                }
            }
            for (const auto &row : scene.rows) {
                const auto system = scene.systems.find({row.table.key, row.placement.system});
                if (system == scene.systems.end()) {
                    continue;
                }
                for (const auto &e : system->second.emitters) {
                    if (!e.ready()) {
                        continue;
                    }
                    const auto reserve = [&](const EmitterDefinition &item, std::uint32_t copies) {
                        for (const auto model : item.models) {
                            scene.model_capacity[model] += 2ull * item.capacity * copies;
                        }
                        for (const auto &mark : item.marks) {
                            if (mark.bound()) {
                                auto &budget = scene.impact_budgets[mark];
                                budget.births |= item.birth_mark.has_value();
                                budget.capacity +=
                                    item.birth_mark ? BirthImpacts::capacity : 2ull * item.capacity * copies;
                            }
                        }
                        for (const auto index : item.quad.materials) {
                            if (auto it = scene.budgets.find(index);
                                it != scene.budgets.end() && it->second.material.accepts(item)) {
                                auto &capacity = it->second.capacity;
                                capacity += 2ull * item.capacity * copies;
                            }
                        }
                    };
                    if (e.draws_quad() || e.projects_mark() || e.draws_model()) {
                        reserve(e, 1);
                    }
                    for (auto candidate : e.children) {
                        const auto child = scene.systems.find({row.table.key, candidate.key});
                        if (child == scene.systems.end()) {
                            continue;
                        }
                        for (const auto &item : child->second.emitters) {
                            if (permits_child(e, item)) {
                                reserve(item, e.capacity);
                            }
                        }
                    }
                }
            }
        }
        /// @brief 独立预览在固定步取整，地图保留放置偏移所需的毫秒精度。
        struct PlaybackRequest {
            float seconds;
            std::int64_t milliseconds;
            std::optional<std::int64_t> stop_tick;
            std::optional<std::uint32_t> focus;
        };
        PlaybackRequest playback_request(bool independent, const render::FrameSnapshot &snapshot) {
            const double seconds = snapshot.effect_time_seconds;
            const double time = std::clamp(std::isfinite(seconds) ? seconds : 0., 0., 1e9);

            // 独立预览先选固定步，再向上取整到毫秒，避免单步 2/60 秒回落到第 1 步。
            const auto tick = std::int64_t(std::floor(time * ticks_per_second + 1e-6));
            const auto now =
                independent ? (tick * 1000 + ticks_per_second - 1) / ticks_per_second : std::llround(time * 1000);
            const auto stop_tick = independent && snapshot.effect_stop_seconds
                ? std::optional<std::int64_t>{std::int64_t(
                      std::floor(*snapshot.effect_stop_seconds * ticks_per_second + 1e-6))}
                : std::nullopt;

            return {static_cast<float>(time), now, stop_tick, independent ? snapshot.effect_component : std::nullopt};
        }

        /// @brief 复用实际出生与更新路径，按开场一秒的可绘制范围固定取景。试算状态不交给播放标签。
        bool frame_root(ParticleScene &scene, const ParticleDefinition &system, const asset::SceneGeometry &source) {
            const auto drawable = [](const ParticleDefinition &definition, const EmitterDefinition &item) {
                if (item.projects_mark() || item.draws_model()) {
                    return item.ready();
                }
                return item.draws_quad() && item.ready() &&
                    std::ranges::any_of(definition.materials, [&](const auto &material) {
                    return material.requests && material.accepts(item) &&
                        std::ranges::contains(item.quad.materials, material.index);
                });
            };
            for (const auto &emitter : system.emitters) {
                if (!emitter.ready()) {
                    continue;
                }
                if (drawable(system, emitter) || std::ranges::any_of(emitter.children, [&](const auto &candidate) {
                    const auto found = scene.systems.find({system.table, candidate.key});
                    return found != scene.systems.end() &&
                        std::ranges::any_of(found->second.emitters, [&](const auto &item) {
                        return permits_child(emitter, item) && drawable(found->second, item);
                    });
                })) {
                    scene.preview_components.push_back(emitter.index);
                }
            }
            if (scene.preview_components.empty()) {
                return false;
            }

            render::SpatialBounds bounds{{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
            const auto include = [&](const Point3 &position, const auto &size) {
                const float extent = std::max({.1f, std::abs(size[0]), std::abs(size[1])});
                for (unsigned axis = 0; axis < 3; ++axis) {
                    bounds.min[axis] = std::min(bounds.min[axis], position[axis] - extent);
                    bounds.max[axis] = std::max(bounds.max[axis], position[axis] + extent);
                }
            };
            scene.independent = true;
            std::map<std::uint32_t, render::SpatialBounds> model_bounds;
            for (std::uint32_t i = 0; i < source.models.size(); ++i) {
                const auto &model = source.models[i];
                if (!model.dynamic_instances) {
                    continue;
                }
                auto local = bounds;
                for (const auto &level : model.lods) {
                    for (const auto slot : level.meshes) {
                        for (const auto &point : source.meshes[slot].positions) {
                            for (unsigned axis = 0; axis < 3; ++axis) {
                                local.min[axis] = std::min(local.min[axis], point[axis]);
                                local.max[axis] = std::max(local.max[axis], point[axis]);
                            }
                        }
                    }
                }
                model_bounds.emplace(i, local);
            }
            ParticleFrame frame;
            render::FrameSnapshot snapshot{};
            // 开场边界不依赖尚未建立的相机，按单位视距倍率试算。
            render::VisibilityView reference_view;
            reference_view.tan_half_fov = 1.f / particle_view_scale;
            // 短寿命闪光可能从零尺寸长大，并在第 5 步前结束。按与播放相同的固定步收集边界。
            for (int step = 0; step <= ticks_per_second; ++step) {
                snapshot.effect_time_seconds = double(step) / ticks_per_second;
                sample_particles(scene, snapshot, reference_view, std::nullopt, frame);
                for (const auto &sample : frame.models) {
                    const auto world = render::placement_bounds(model_bounds.at(sample.model), sample.transform);
                    include(world.min, Point3{});
                    include(world.max, Point3{});
                }
                for (const auto &mark : frame.marks) {
                    include(mark.position, mark.size);
                }
                for (const auto &q : frame.quads) {
                    include(q.position, q.size);
                }
            }
            scene.playback = std::make_shared<Playback>();
            // 长延迟或当前档位不可见时，保留来源空间的出生范围。
            if (!render::display_normalization(bounds)) {
                for (const auto &e : system.emitters) {
                    if (std::ranges::contains(scene.preview_components, e.index)) {
                        for (unsigned i = 0; i < 16; ++i) {
                            const auto &row = scene.rows.front();
                            const auto particle = birth(e, row, 0, (e.seed + i * 997u) % 16361u);
                            include(world_position(e, row, particle), particle.size);
                        }
                    }
                }
            }
            if (!render::display_normalization(bounds)) {
                return false;
            }
            scene.preview_bounds = std::array{bounds.min, bounds.max};
            return true;
        }
    }

    const std::map<std::uint32_t, QuadBudget> &quad_budgets(const SceneEffects &effects) {
        return static_cast<const ParticleScene &>(effects).budgets;
    }

    const ImpactBudgets &impact_budgets(const SceneEffects &effects) {
        return static_cast<const ParticleScene &>(effects).impact_budgets;
    }

    const ModelStreams &model_streams(const SceneEffects &effects) {
        return static_cast<const ParticleScene &>(effects).streams;
    }

    bool prepare_particles(
        const asset::SceneGeometry &source_scene, SceneGeometry &geometry, diagnostics::Failure &failure) {
        auto scene = std::make_shared<ParticleScene>();
        std::optional<SystemKey> root;
        for (const auto &source : source_scene.effect_sources) {
            if (source.provider_id != "native" || source.version != 1) {
                failure = {"unsupported_layout", "Unsupported effect payload"};
                return false;
            }
            if (source.format == "ff.world_mark_receivers") {
                scene->world_receivers = source.bytes;
                continue;
            }
            if (source.format == "ff.particle_fields") {
                constexpr glz::opts options{.format = glz::CBOR};
                if (const auto error = glz::read<options>(scene->weather, source.bytes)) {
                    failure = {"invalid_content", glz::format_error(error, source.bytes)};
                    return false;
                }
                continue;
            }
            if (source.format == "ff.particle_system") {
                ParticleDefinition system;
                constexpr glz::opts options{.format = glz::CBOR};
                if (const auto error = glz::read<options>(system, source.bytes)) {
                    failure = {"invalid_content", glz::format_error(error, source.bytes)};
                    return false;
                }
                // 文档可能来自外部。核对槽和执行所需的数组边界，不重复推断原生模块。
                const auto valid_color = [](const ParticleColorCurve &curve) {
                    const auto count = curve.channels.size();
                    return count == 0 || count == 4 || count == 8;
                };
                const auto invalid_output = [&](const EmitterDefinition &item) {
                    if (item.projects_mark()) {
                        return item.marks.empty() || item.mark_axis >= 6;
                    }
                    if (item.draws_model()) {
                        return item.models.empty() || item.models.size() > 65536 || item.angle_offsets.size() > 65536 ||
                            std::ranges::any_of(item.models, [&](auto index) {
                            return index >= source_scene.models.size() || !source_scene.models[index].dynamic_instances;
                        });
                    }
                    return item.draws_quad() ? item.quad.materials.empty() : item.children.empty();
                };
                for (std::size_t slot = 0; slot < system.emitters.size(); ++slot) {
                    const auto &item = system.emitters[slot];
                    if ((item.birth_mark && !item.projects_mark()) || item.index != slot ||
                        (item.ready() &&
                            (!item.capacity || item.capacity > 65536 || invalid_output(item) ||
                                (item.plan.velocity_curve && item.motion_curves[0].empty()) ||
                                !valid_color(item.tint) || !valid_color(item.emission)))) {
                        failure = {"invalid_content", "Invalid particle plan slot or input range"};
                        return false;
                    }
                }
                if (!scene->systems.emplace(SystemKey{system.table, system.key}, std::move(system)).second) {
                    failure = {"invalid_content", "Duplicate effect definition"};
                    return false;
                }
                continue;
            }
            if (source.format == "ff.particle_root") {
                std::array<std::uint64_t, 2> identity;
                if (root || source.bytes.size() != sizeof(identity)) {
                    failure = {"invalid_content", "Invalid independent effect root"};
                    return false;
                }
                std::memcpy(identity.data(), source.bytes.data(), sizeof(identity));
                root.emplace(identity[0], identity[1]);
                continue;
            }
            WorldEffects table;
            if (source.format != "ff.world_effects" || source.bytes.size() < sizeof(table)) {
                failure = {"unsupported_layout", "Missing effect table header"};
                return false;
            }
            std::memcpy(&table, source.bytes.data(), sizeof(table));
            if (source.bytes.size() != sizeof(table) + sizeof(EffectPlacement) * table.count) {
                failure = {"invalid_content", "Invalid effect placement count"};
                return false;
            }
            for (std::uint32_t i = 0; i < table.count; ++i) {
                EffectPlacement p;
                std::memcpy(&p, source.bytes.data() + sizeof(table) + sizeof(p) * i, sizeof(p));
                if (!p.system) {
                    ++scene->missing;
                } else if (p.disabled) {
                    ++scene->disabled;
                } else if (p.selector != 255 || (p.condition & 0xfffffu)) {
                    ++scene->pending;
                } else {
                    scene->rows.push_back(
                        {table, p, i, rotated_axes(identity_axes, p.angles, std::numbers::pi_v<float> / 180.f)});
                }
            }
        }
        if (root) {
            const auto system = scene->systems.find(*root);
            if (system == scene->systems.end() || !scene->rows.empty()) {
                failure = {"invalid_content", "Missing or conflicting independent effect root"};
                return false;
            }
            Row row{};
            row.table.key = root->first;
            row.placement.system = root->second;
            scene->rows.push_back(row);
            if (!frame_root(*scene, system->second, source_scene)) {
                std::string reasons;
                for (const auto &emitter : system->second.emitters) {
                    const auto issue = emitter.read_failure.empty() ? emitter.plan.rejection : emitter.read_failure;
                    reasons += std::format(
                        " #{} ({})", emitter.index, issue.empty() ? "material or child unavailable" : issue);
                    if (reasons.size() > 1024) {
                        break;
                    }
                }
                failure = {"unsupported_layout", "Independent particle emitter rejected" + reasons};
                return false;
            }
        }
        prepare_budgets(*scene);
        if (!prepare_model_instances(source_scene, geometry, scene->model_capacity, scene->streams, failure)) {
            return false;
        }
        geometry.effects = std::move(scene);
        return true;
    }

    std::span<const std::uint8_t> mark_slots(const SceneEffects &effects) {
        return static_cast<const ParticleScene &>(effects).world_receivers;
    }

    bool world_mark_receiver(const SceneEffects &effects, const PreparedMeshGeometry &mesh) {
        const auto mask = mark_slots(effects);
        // 世界许可只随原始材质槽改变。相机深度配对和程序可用性属于绘制阶段。
        return !mesh.placed_model && mesh.material_slot < mask.size() &&
            mask[mesh.material_slot] == static_cast<std::uint8_t>(MarkReception::allowed);
    }

    void sample_particles(SceneEffects &effects,
        const render::FrameSnapshot &snapshot,
        const render::VisibilityView &view,
        std::optional<std::uint32_t> weather_row,
        ParticleFrame &out,
        std::span<const PreparedMeshGeometry> meshes) {
        out = {};
        if (!snapshot.map_effects) {
            return;
        }

        const auto quality = std::min(3u, snapshot.effect_quality);
        out.quality = quality;
        const auto &scene = static_cast<const ParticleScene &>(effects);
        auto &playback = *scene.playback;
        std::scoped_lock lock(playback.mutex);
        const auto request = playback_request(scene.independent, snapshot);
        out.seconds = request.seconds;
        const auto now = request.milliseconds;
        const auto stop_tick = request.stop_tick;
        if (playback.generation != snapshot.effect_generation || playback.stop_tick != stop_tick ||
            now < playback.time || playback.quality != quality || playback.detail != snapshot.effect_detail ||
            playback.weather_row != weather_row) {
            playback.generation = snapshot.effect_generation;
            playback.stop_tick = stop_tick;
            playback.weather_row = weather_row;
            playback.components.clear();
            playback.impacts = {};
            playback.time = -1;
            playback.quality = quality;
            playback.detail = snapshot.effect_detail;
        }
        const auto first = playback.time < 0;
        // 同一播放时刻只有首个视图更新空间活动集，各视图之后独立裁剪。
        const bool advance = now != playback.time;
        if (advance) {
            playback.observer = view.source_eye;
        }
        playback.time = now;
        out.definitions = static_cast<std::uint32_t>(scene.systems.size());
        out.fields = std::uint32_t(scene.fields().size());
        out.pending = scene.pending;
        out.disabled = scene.disabled;
        out.missing = scene.missing;
        for (const auto &row : scene.rows) {
            const auto &p = row.placement;
            if (p.threshold > playback.detail) {
                ++out.filtered;
                continue;
            }
            if (row.table.spatial && p.radius > 0) {
                ++out.spatial;
            } else {
                ++out.initial;
            }
            auto found = scene.systems.find({row.table.key, p.system});
            if (found == scene.systems.end()) {
                ++out.unsupported;
                ++out.missing_systems;
                continue;
            }
            float squared = 0;
            for (unsigned i = 0; i < 3; ++i) {
                const float delta = playback.observer[i] - p.position[i];
                squared += delta * delta;
            }
            for (const auto &e : found->second.emitters) {
                if (!e.read_failure.empty()) {
                    ++out.read_failed;
                    ++out.unsupported;
                    continue;
                }
                if (e.flags & (1ull << (23 + quality))) {
                    ++out.quality_excluded;
                    continue;
                }
                if (!e.ready()) {
                    ++out.rejected;
                    ++out.unsupported;
                    continue;
                }
                ++out.eligible;
                if (e.plan.option19) {
                    ++out.option19;
                }
                const bool visible = !request.focus || *request.focus == e.index;
                const bool inside = scene.independent ||
                    ((!row.table.spatial || p.radius <= 0 || squared <= p.radius * p.radius) &&
                        squared >= e.distance_squared[0] &&
                        (e.distance_squared[1] <= 0 || squared <= e.distance_squared[1]));
                const bool stopped =
                    playback.stop_tick && playback.time * ticks_per_second / 1000 >= *playback.stop_tick;
                out.outside += !inside;
                out.active += inside && !stopped;
                const ComponentKey id{{row.table.key, p.system}, row.index, e.index};
                if (advance) {
                    advance_component(scene, row, e, id, inside, first, stopped);
                }
                if (auto entry = playback.components.find(id); entry != playback.components.end()) {
                    sample_generations(scene, row, e, entry->second, squared, view, out, visible);
                }
            }
        }
        if (advance) {
            playback.impacts.resolve(scene, meshes, view, now, scene.independent);
        }
        playback.impacts.sample(now, request.focus, scene.systems, out);
    }
}

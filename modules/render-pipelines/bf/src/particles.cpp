#include "frame.hpp"
#include <qcodex/materials/image_uploads.hpp>
#include <qcodex/render/camera.hpp>
#include <qcodex/pipeline/bf_programs.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <format>

namespace qcodex::pipeline::bf {
    namespace {
        /** @brief bf.emitter_clock 的每个档位按 16 个小端字保存，时间单位为秒。
         * @note 仅由 BF 提供方和管线解释，不能按 FF 的发射参数读取。
         */
        struct Profile {
            std::uint32_t member, mode, limit, capacity, width, initial;
            float duration, lifetime, rate, minimum, maximum;
            std::uint32_t modifiers;
            float warm;
            std::uint32_t retirement, stride, threads;

            bool valid() const {
                if (mode > 1 || !limit || limit > 0x100000 || !stride || stride % 4 || threads != 64 ||
                    !std::isfinite(duration) || (mode == 1 && duration < 0) || !std::isfinite(lifetime) ||
                    lifetime < 0 || !std::isfinite(warm) || warm < 0 || !std::isfinite(rate) ||
                    !std::isfinite(minimum) || !std::isfinite(maximum) || minimum > maximum ||
                    std::uint64_t{capacity} * stride > 0xffffffffull) {
                    return false;
                }
                if (mode == 1) {
                    return !width && capacity == limit;
                }
                return width == std::clamp(limit / 8, 1u, 64u) && capacity == ((limit + width - 1) / width) * width;
            }
        };
        static_assert(sizeof(Profile) == 64 && std::endian::native == std::endian::little);

        /// @brief 每成员的局部变换和调速记录。参数按原始位型保存，曲线为两个 28 字节节点。
        struct EmitterSource {
            std::array<float, 12> rows;
            std::uint32_t kind;
            std::array<std::uint32_t, 14> words;
            float scalar(std::size_t i) const {
                return std::bit_cast<float>(words[i]);
            }
        };
        static_assert(sizeof(EmitterSource) == 108);

        /// @brief 粒子纹理的顶层尺寸、图像区内字节偏移和长度。
        struct ParticleImage {
            std::uint32_t width, height, depth, offset, length;
            bool valid(std::size_t size, bool volume) const {
                if (!width || !height || width > 16384 || height > 16384 || depth > 2048 || offset > size ||
                    length > size - offset) {
                    return false;
                }
                return volume ? depth > 1 && length == std::uint64_t((width + 3) / 4) * ((height + 3) / 4) * 16 * depth
                              : depth == 1 && height >= 8 && length == width * height * 4;
            }
        };

        /// @brief 生效的图参数、两段 DXBC 摘要与模拟、生成的纹理引用。
        struct ParameterSource {
            std::uint32_t bytes;
            std::array<std::uint32_t, 256> parameters;
            std::array<char, 64> simulation, spawn;

            std::array<ParticleImage, 2> images;

            bool atlas() const {
                return std::string_view(spawn.data(), spawn.size()) ==
                    "1610f4ad17d0d3bc8fcfaddf1e41d2f1c867895dfd2682669521fb4bc151ae1b" &&
                    std::string_view(simulation.data(), simulation.size()) ==
                    "c535704981dc1fab1a25ff6ad077e8ab51173c1b15dfdcab84c2efd8f1729d89";
            }
            bool shell() const {
                return std::string_view(spawn.data(), spawn.size()) ==
                    "c85f7c97d9e41eebce2fb0721391d13bd29a8c521afac0c380687bc09dd68978" &&
                    std::string_view(simulation.data(), simulation.size()) ==
                    "02a30ee933ffcaddda85987d697d0949f8a7b851715e809289a595a88f3c8784";
            }
            bool anchored() const {
                return std::string_view(spawn.data(), spawn.size()) ==
                    "2fca4f3d33065306fe50b417804a2dc4976aa6bc931e21a610f9e86691056621" &&
                    std::string_view(simulation.data(), simulation.size()) ==
                    "c2d1dc36e694be4ccd15738b29c6ec98aad2ac11355f310d18ffb73f6c0b7677";
            }
            bool cluster() const {
                return anchored() ||
                    std::string_view(spawn.data(), spawn.size()) ==
                        "849597f32f121a9126be9a85e2054b73ca304fe8d4d21da9ba0954be1836916d" &&
                    std::string_view(simulation.data(), simulation.size()) ==
                        "3c24016ef9c737692dfb856da552ebc9e52e8d4a90a95e41ff80811a37c8aa52";
            }
            unsigned required() const {
                return atlas() ? 420u : shell() ? 252u : anchored() ? 228u : cluster() ? 256u : polar() ? 412u : 352u;
            }

            bool polar() const {
                return std::string_view(spawn.data(), spawn.size()) ==
                    "40d5f16496704b16f2afb0b250b83b812fa44d9a8e9c83be50642551d5a182dd" &&
                    std::string_view(simulation.data(), simulation.size()) ==
                    "7791de11c579982fb8c7129debadd3807f7e2400724d2080a5fd3d3d9bc4f31f";
            }

            bool debris() const {
                return std::string_view(spawn.data(), spawn.size()) ==
                    "d642badf1928ec328ca8b2edd176deed0f4405f978558e608cbba79478025c30" &&
                    std::string_view(simulation.data(), simulation.size()) ==
                    "97739489c059f7c8e7c959870ac678dceb09ab16263e679c0ca222395aa46380";
            }

            bool valid() const {
                const auto hex = [](char c) {
                    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
                };
                return bytes <= sizeof(parameters) && bytes % 4 == 0 && std::ranges::all_of(simulation, hex) &&
                    std::ranges::all_of(spawn, hex);
            }
        };
        static_assert(sizeof(ParameterSource) == 1196);

        /// @brief 038EAAC0 的属性记录。地图实例只标记已解析的世界变换、时钟与参数。
        void assemble_properties(const EmitterSource &src,
            const ParameterSource &input,
            const Profile &p,
            const std::array<float, 12> &previous,
            float time,
            std::uint32_t base,
            bool world,
            EmitterClock &state) {
            auto &out = state.properties;
            out.known.reset();
            out.simulation_sha256.assign(input.simulation.data(), input.simulation.size());
            out.spawn_sha256.assign(input.spawn.data(), input.spawn.size());
            const auto put = [&](std::size_t offset, auto value) {
                out.words[offset / 4] = std::bit_cast<std::uint32_t>(value);
                out.known.set(offset / 4);
            };
            const auto &rows = src.rows;
            for (std::size_t i = 0; i < 12; ++i) {
                put(4 * i, rows[i]);
                put(64 + 4 * i, previous[i]);
            }
            if (!world) {
                for (std::size_t i = 0; i < 3; ++i) {
                    for (std::size_t j = 0; j < 3; ++j) {
                        put(128 + 16 * i + 4 * j, rows[j * 4 + i]);
                    }
                    put(140 + 16 * i, -(rows[i] * rows[3] + rows[i + 4] * rows[7] + rows[i + 8] * rows[11]));
                }
                for (auto offset : {48u, 112u, 176u}) {
                    put(offset, 0.f);
                    put(offset + 4, 0.f);
                    put(offset + 8, 0.f);
                    put(offset + 12, 1.f);
                }
            }
            const float progress = p.duration == 0 ? 0.f : time / p.duration;
            put(192, time);
            put(196, p.duration);
            // 预览管理器按已启动的直接实例顺序分配构造采样。
            put(200, state.initial_random);
            put(204, p.lifetime);
            put(208, progress);
            put(212, p.duration - time);
            put(216, 1.f - progress);
            put(260, p.retirement);
            put(368, state.first * p.width);
            put(372, state.live);
            put(376, p.capacity);
            if (!p.mode) {
                put(380, state.rate);
            }
            // 039E096E..039E099A 从零开始累计三类场景列表。独立模型没有场景输入，
            // 038ECF99..038ED02E 三项计数皆为零，因此各成员共享空列表起点。
            if (!world) {
                put(384, 0u);
                put(388, 0u);
                put(392, 0u);
                put(396, 0u);
                put(400, base);
                put(412, 0x7fffffffu);
            }
            put(404, p.stride);
            for (std::size_t i = 0; i < input.bytes / 4; ++i) {
                put(416 + 4 * i, input.parameters[i]);
            }
            if (world) {
                return;
            }
            // 0388D73E 初始化八个 float4，038EAE7C 将它们复制到记录。
            for (std::size_t at = 1440; at < 1568; at += 4) {
                put(at, 1.f);
            }
            // 038EAFF9 先清空尾部再复制映射。038ECA5F 写入的是子实例，
            // 直接匹配网格的根实例保留构造时的空映射。
            for (std::size_t at = 1616; at < 1632; at += 4) {
                put(at, 0u);
            }
        }

        using Layout = ParticleExecution::Layout;
        constexpr auto record_bytes = sizeof(EmitterSource) + 4 * sizeof(Profile) + sizeof(ParameterSource);

        constexpr auto world_bytes = record_bytes - sizeof(ParameterSource::images);
        static_assert(world_bytes == 1520);
        /// @brief 在建立描述符前核验 27309814 的两段 DXIL 对属性区的读取范围。
        /** @brief v5 的成员表后跟两阶段共享的只读纹理区。 */
        struct ParticleSources {
            std::span<const std::uint8_t> records, images;
            explicit ParticleSources(const asset::ProviderPayload &source) {
                if (source.provider_id != "native" || source.format != "bf.emitter_clock" || source.version != 5 ||
                    source.bytes.size() < 4) {
                    return;
                }
                std::uint32_t count;
                std::memcpy(&count, source.bytes.data(), 4);
                auto data = std::span(source.bytes).subspan(4);
                if (count > 4096 || count > data.size() / record_bytes) {
                    return;
                }
                records = data.first(count * record_bytes);
                images = data.subspan(records.size());
            }
        };

        bool validate_debris(const EmitterProperties &props, Layout layout, diagnostics::Failure &failure) {
            const auto known = [&](unsigned offset, unsigned count) {
                for (unsigned i = 0; i < count; ++i) {
                    if (!props.known.test(offset / 4 + i)) {
                        return false;
                    }
                }
                return true;
            };
            if (layout == Layout::shell || layout == Layout::atlas) {
                const bool atlas = layout == Layout::atlas;
                if (props.words[101] != (atlas ? 100u : 164u) || !known(0, 12) || !known(64, 12) || !known(192, 1) ||
                    !known(200, 2) || !known(368, 3) || !known(384, 6) || !known(412, atlas ? 106 : 64) ||
                    !known(1440, atlas ? 11 : 1) || !known(1456, 1) || !known(1616, 1)) {
                    failure = {"bf_particle_layout_invalid", "Incomplete BF mesh particle t4 record"};
                    return false;
                }
                return true;
            }
            if (layout == Layout::cluster || layout == Layout::anchored) {
                const bool inputs =
                    layout == Layout::anchored ? known(64, 12) && known(428, 54) : known(432, 60) && known(1440, 8);
                if (props.words[101] != 156 || !known(0, 12) || !known(192, 1) || !known(200, 2) || !known(368, 3) ||
                    !known(384, 6) || !known(412, 4) || !inputs || !known(1616, 1)) {
                    failure = {"bf_particle_layout_invalid", "Incomplete BF eight-point particle t4 record"};
                    return false;
                }
                return true;
            }
            const bool polar = layout == Layout::polar;
            const unsigned shift = polar ? 64 : 0;
            const bool spawn_layout = polar ? known(532, 7) && known(572, 30) && known(796, 8) && known(1440, 3)
                                            : known(532, 24) && known(732, 9) && known(1456, 3) && known(1472, 3);
            if (props.words[101] != 88 || !known(0, 12) || !known(192, 1) || !known(200, 2) || !known(372, 2) ||
                !known(400, 2) || !known(412, 1) || !known(436, 8) || !spawn_layout) {
                failure = {"bf_particle_layout_invalid",
                    "BF debris spawn needs a valid t4 record and 88-byte particle stride"};
                return false;
            }
            if (!known(192, 1) || !known(200, 2) || !known(368, 3) || !known(384, 6) || !known(412, 1) ||
                !known(468, 16) || !known(616 + shift, 2) || !known(628 + shift, 26) || !known(756 + shift, 2) ||
                !known(1616, 1)) {
                failure = {"bf_particle_layout_invalid", "BF debris simulation requires complete t4 inputs"};
                return false;
            }
            return true;
        }

        /// @brief 0269DE70 的两次 31 位乘法折叠。预览管理器从 038F6DD0 的初值开始。
        std::uint32_t advance_seed(std::uint32_t &seed) {
            constexpr std::uint64_t modulus = 0x7fffffffu;
            auto value = std::uint64_t{seed ? seed : 1u};
            value = (value * 0x5e30u) % modulus;
            seed = static_cast<std::uint32_t>((value * 0x661fu) % modulus);
            return seed;
        }

        float random_factor(std::uint32_t &seed) {
            return static_cast<float>(((advance_seed(seed) | 128u) >> 7) + 1u) * 0x1p-24f;
        }

        /** @brief 00588780 与 005881A0 的双节点曲线。用横坐标反求参数，再按纵坐标求值。
         * @note 独立网格未接收外部效果参数事件，038EB24E、038EB375 将初值设为 1。
         */
        float rate_curve(const EmitterSource &src, float x) {
            const auto x0 = src.scalar(0), x1 = src.scalar(7), y0 = src.scalar(5), y1 = src.scalar(12);
            if (x > x1) {
                return std::abs(src.scalar(9)) <= 1e-6f ? y1 : y1 + (x - x1) * src.scalar(13) / src.scalar(9);
            }
            if (x1 <= x0) {
                return (y1 + y0) * 0.5f;
            }
            if (x < x0) {
                return y0 + (x - x0) * src.scalar(3) / src.scalar(4);
            }
            const auto left = x0 + src.scalar(4), right = x1 + src.scalar(9);
            const auto a = left > x1 ? x1 - 0.01f : left;
            const auto b = right < x0 ? x0 + 0.01f : right;
            const auto c3 = (a - b) * 3.f - x0 + x1, c2 = x0 - (a + a) + b, c1 = (a - x0) * 3.f;
            float t = (x - x0) / (x1 - x0);
            for (int iteration = 0; iteration < 10; ++iteration) {
                const auto slope = (((a - b) * 3.f * 3.f - x0 * 3.f + x1 * 3.f) * t + c2 * 6.f) * t + c1;
                if (std::abs(slope) < 1e-6f) {
                    break;
                }
                const auto next = t - (((c3 * t + c2 * 3.f) * t + c1) * t + (x0 - x)) / slope;
                if (std::abs(next - t) < 1e-4f) {
                    break;
                }
                t = next;
            }
            const auto first = y0 + src.scalar(3), second = y1 + src.scalar(13);
            return ((((first - second) * 3.f - y0 + y1) * t + (y0 - (first + first) + second) * 3.f) * t +
                       src.scalar(3) * 3.f) *
                t +
                y0;
        }

        /// @brief 038EB9B0..038EBDCA。先乘修饰量再限幅，距离分支保留原生的有符号余量。
        bool emission_rate(
            const EmitterSource &src, const Profile &p, EmitterClock &state, float delta, double elapsed, float &rate) {
            float factor = 1.f;
            if (src.kind == 1) {
                if (!(src.scalar(0) > 0 && p.rate > 0)) {
                    return false;
                }
                const auto inverse = 1.f / p.rate;
                const auto step = inverse * src.scalar(0);
                float square = 0;
                if (elapsed > 0) {
                    for (std::size_t i = 0; i < 3; ++i) {
                        const auto diff = src.rows[i * 4 + 3] - state.rows[i * 4 + 3];
                        square += diff * diff;
                    }
                }
                const auto distance = std::sqrt(square);
                state.distance += distance;
                if (state.distance >= step) {
                    const auto count = std::floor(distance / step) + 1.f;
                    state.distance -= step * count;
                    factor = (count / delta) * inverse;
                }
            } else if (src.kind == 2) {
                if (src.words[1] == 0) {
                    factor = random_factor(state.seed) * (src.scalar(0) - src.scalar(2)) + src.scalar(2);
                } else if (src.words[1] == 1) {
                    factor = src.scalar(0) * state.initial_random + src.scalar(2);
                } else {
                    return false;
                }
            } else if (src.kind >= 3 && src.kind <= 5) {
                if (src.words[1] || src.words[8]) {
                    return false;
                }
                // 038ED168 先求速率，038ED30C 才递增时间。无外部事件时参数初值为 1。
                const auto progress = p.duration == 0 ? 0.f : static_cast<float>(elapsed) / p.duration;
                factor = rate_curve(src, src.kind == 3 ? 1.f : src.kind == 4 ? 1.f - progress : progress);
            } else if (src.kind == 6) {
                factor = 1.f;
            }
            state.rows = src.rows;
            rate = std::clamp(std::max(factor, 0.f) * p.rate, p.minimum, p.maximum);
            return std::isfinite(factor) && std::isfinite(state.distance) && std::isfinite(rate);
        }

        /// @brief 039BFF04..039C00A8。先按组递减寿命，尾组可以尚未填满，留到本帧生成后裁决。
        void retire_groups(const Profile &p, EmitterClock &state, float delta) {
            const auto count = static_cast<std::uint32_t>(state.remaining.size());
            const auto tail = state.last + (state.last < state.first ? count : 0);
            for (auto i = state.first; i <= tail; ++i) {
                auto &seconds = state.remaining[i % count];
                seconds -= delta;
                if (seconds <= 0 && state.first < tail) {
                    ++state.first;
                    state.live -= p.width;
                }
            }
            state.first %= count;
        }

        /// @brief 039C00AC..039C035B。累积小数，按逻辑上限限流，以物理容量回绕。
        bool emit_grouped(const Profile &p,
            EmitterClock &state,
            float delta,
            float rate,
            bool active,
            std::uint32_t &start,
            std::uint32_t &spawn) {
            retire_groups(p, state, delta);
            const auto room = p.limit - state.live;
            if (active && room && delta > 0) {
                const float product = delta * rate;
                const auto total = product + state.accumulator;
                if (!(total >= 0 && total < 2147483648.f)) {
                    return false;
                }
                const auto requested = static_cast<std::uint32_t>(total);
                state.accumulator = total - static_cast<float>(requested);
                state.generated += requested;
                spawn = std::min(requested, room);
                if (spawn) {
                    start = (state.first * p.width + state.live) % p.capacity;
                    state.live += spawn;
                    const auto last = (start + spawn - 1) / p.width;
                    for (auto i = start / p.width; i <= last; ++i) {
                        state.last = i % static_cast<std::uint32_t>(state.remaining.size());
                        state.remaining[state.last] = p.lifetime;
                    }
                }
            }
            if (state.first == state.last && state.remaining[state.first] <= 0) {
                state.live = 0;
            }
            return true;
        }
    }

    std::optional<render::SpatialBounds> spawn_bounds(const SceneGeometry &scene) {
        if (!scene.model_effect) {
            return {};
        }
        render::Point3 extent{};
        for (const auto &mesh : scene.meshes) {
            if (!mesh.placements) {
                return {};
            }
            for (const auto &box : mesh.placements->placement_bounds()) {
                for (std::size_t i = 0; i < 3; ++i) {
                    extent[i] = std::max({extent[i], std::abs(box.min[i]), std::abs(box.max[i])});
                }
            }
        }
        std::optional<render::SpatialBounds> bounds;
        const auto bytes = ParticleSources(*scene.model_effect).records;
        for (std::size_t offset = 0; offset < bytes.size(); offset += record_bytes) {
            EmitterSource src{};
            ParameterSource input{};
            const auto *record = bytes.data() + offset;
            std::memcpy(&src, record, sizeof(src));
            std::memcpy(&input, record + record_bytes - sizeof(input), sizeof(input));
            if (!input.valid() ||
                (!input.debris() && !input.polar() && !input.cluster() && !input.shell() && !input.atlas()) ||
                input.bytes < input.required()) {
                return {};
            }
            // 独立根实例的生成区域和尺寸不随档位变化。动态向量沿用属性表初始化值。
            EmitterClock state;
            assemble_properties(src, input, Profile{}, src.rows, 0, 0, false, state);
            const auto value = [&](std::size_t at) {
                return std::abs(std::bit_cast<float>(state.properties.words[at / 4]));
            };
            render::Point3 size{}, spread{};
            for (std::size_t j = 0; j < 3; ++j) {
                size[j] = extent[j] * std::max(value(436 + 8 * j), value(440 + 8 * j));
                const float norm = std::hypot(src.rows[j], src.rows[4 + j], src.rows[8 + j]);
                if (!(norm > 0)) {
                    return {};
                }
                if (input.shell()) {
                    size[j] = extent[j] * value(612 + 4 * j);
                    spread[j] = (value(568) + value(636)) * std::abs(src.rows[4 * j + 1]) /
                        std::hypot(src.rows[1], src.rows[5], src.rows[9]);
                    continue;
                }
                if (input.anchored()) {
                    size[j] = extent[j] * value(596 + 4 * j);
                    for (std::size_t i = 0; i < 3; ++i) {
                        if (state.properties.words[636 / 4]) {
                            spread[i] += value(428) * std::abs(src.rows[4 * i + j]);
                        }
                        if (j == 1) {
                            spread[i] += value(568);
                        }
                    }
                    continue;
                }
                if (input.cluster()) {
                    const auto axis = state.properties.words[668 / 4] ? j : 0;
                    size[j] = extent[j] * value(644 + 4 * axis) * std::max(1.f, value(656 + 4 * axis));
                    const float stretch =
                        state.properties.words[636 / 4] ? 2 * std::hypot(value(1440), value(1444), value(1448)) : 1.f;
                    const bool aligned = value(568) == 0 && value(572) == 0 && value(576) == 0;
                    const float shape = aligned ? value(580 + 4 * j) : std::hypot(value(580), value(584), value(588));
                    const float reach = value(556 + 4 * j) + stretch * shape * std::max(1.f, value(592));
                    const auto basis = state.properties.words[632 / 4];
                    for (std::size_t i = 0; i < 3; ++i) {
                        spread[i] += reach *
                            (basis == 0                    ? std::abs(src.rows[4 * i + j])
                                    : basis == 2 && i != j ? 0.f
                                                           : norm);
                    }
                    continue;
                }
                if (input.polar() || input.atlas()) {
                    const auto box = [&](std::size_t axis) {
                        return 0.5f * value(664 + 4 * axis) + value(676 + 4 * axis);
                    };
                    const auto atlas_reach = [&]() {
                        if (!state.properties.words[688 / 4]) {
                            return box(j);
                        }
                        if (!state.properties.words[692 / 4]) {
                            return box(j) * value(1456 + 4 * j);
                        }
                        const float length = std::hypot(value(1440), value(1444), value(1448));
                        return 2 * std::hypot(box(0) * value(1472), box(1) * value(1476), box(2) * value(1480)) *
                            (1 + 2 * length * (length + value(1452)));
                    };
                    const float scale = state.properties.words[676 / 4] ? value(1440 + 4 * j) : 1.f;
                    const float reach = input.atlas()
                        ? atlas_reach()
                        : scale * (value(652 + 4 * j) + 0.5f * value(664 + 4 * j) * std::max(value(628), value(632)));
                    for (std::size_t i = 0; i < 3; ++i) {
                        const auto basis = state.properties.words[620 / 4];
                        spread[i] += reach *
                            (basis == 0                    ? std::abs(src.rows[4 * i + j])
                                    : basis == 2 && i != j ? 0.f
                                                           : norm);
                    }
                    continue;
                }
                for (std::size_t i = 0; i < 3; ++i) {
                    spread[i] += 0.5f * value(1472 + 4 * j) * std::abs(src.rows[4 * i + j]) / norm;
                }
            }
            const float radius = std::hypot(size[0], size[1], size[2]) *
                (input.cluster() || input.shell() ? 1.f : std::max(value(460), value(464)));
            const render::Point3 origin{src.rows[3], src.rows[7], src.rows[11]};
            if (!bounds) {
                bounds = render::SpatialBounds{origin, origin};
            }
            for (std::size_t i = 0; i < 3; ++i) {
                const float reach = spread[i] + radius;
                if (!std::isfinite(reach) || !std::isfinite(origin[i])) {
                    return {};
                }
                bounds->min[i] = std::min(bounds->min[i], origin[i] - reach);
                bounds->max[i] = std::max(bounds->max[i], origin[i] + reach);
            }
        }
        return bounds;
    }

    bool WorldParticles::append(
        ModelDraws &model, const materials::PreparedImageUploads &uploads, diagnostics::Failure &failure) {
        using namespace render;
        const auto &source = *model.draft.source->world_effect;
        if (source.provider_id != "native" || source.version != 2 || source.format != "bf.world_emitter_clock" ||
            source.bytes.size() <= sizeof(wind) || (source.bytes.size() - sizeof(wind)) % world_bytes) {
            failure = {"bf_emitter_clock_invalid", "Invalid BF world emitter records"};
            return false;
        }
        const auto record_count = (source.bytes.size() - sizeof(wind)) / world_bytes;
        std::memcpy(wind.data(), source.bytes.data() + record_count * world_bytes, sizeof(wind));
        if (wind[0] != 0 && (wind[0] != 16 || !std::ranges::all_of(std::span(wind).subspan(1), [](auto bits) {
            return std::isfinite(std::bit_cast<float>(bits));
        }))) {
            failure = {"bf_wind_invalid", "Invalid BF static wind payload"};
            return false;
        }
        // 生成与模拟分别核对原生程序。只有已还原两个阶段的成员进入模拟。
        struct Program {
            std::string_view digest;
            std::uint32_t stride;
            PassSource shader;
            const char *entry;
            std::string_view simulation{};
        };
        static const auto shader = std::make_shared<const std::string>(bf_programs().files.at("world_spawn.hlsl"));
        static const auto basis = std::make_shared<const std::string>(bf_programs().files.at("world_basis.hlsl"));
        static const PassSource update{
            "bf/world-basis-update", std::make_shared<const std::string>("#define BF_WORLD_UPDATE 1\n" + *basis)};
        static const Program programs[]{{"60b32245f197732b521021a0ffa91c9f05f94867f9845b8e0f04e76ab1349b28",
                                            72,
                                            {"bf/world-basis", basis},
                                            "worldBasis",
                                            "463a74f56303de6584252352bb06fd3356bf6128064a5e8bdc0b1441e8e7db25"},
            {"83b81de626e02b18bb98de7370db538b22b9654f2a7873c6e45605a1adc1ff20",
                60,
                {"bf/point60", shader},
                "spawnPoint"},
            {"cc3193294d2b668774bb6a840f6f60c6c573c6e997a4b2d46d453a48a0144dad",
                64,
                {"bf/point64", std::make_shared<const std::string>("#define BF_SPAWN_POINT64 1\n" + *shader)},
                "spawnPoint"},
            {"1631c12553b82e9dc664cee6c145f90d67be6ed179b9f57263afa278d217d014",
                80,
                {"bf/basis80", shader},
                "spawnBasis"},
            {"51e37735bb3d68ade536c9e01c7bb6f5a5214d355aa01120623e314f4b533823",
                100,
                {"bf/basis100", std::make_shared<const std::string>("#define BF_SPAWN_BASIS100 1\n" + *shader)},
                "spawnBasis"}};
        std::array<VkDeviceSize, 4> sizes{};
        std::vector<const Program *> selected;
        for (std::size_t i = 0; i < record_count; ++i) {
            const auto *record = source.bytes.data() + i * world_bytes;
            const std::string_view digest(reinterpret_cast<const char *>(record + world_bytes - 64), 64);
            const auto program = std::ranges::find(programs, digest, &Program::digest);
            if (program == std::end(programs)) {
                continue;
            }
            const bool simulate = !program->simulation.empty();
            if (simulate) {
                const std::string_view simulation(reinterpret_cast<const char *>(record + world_bytes - 128), 64);
                if (simulation != program->simulation) {
                    continue;
                }
                ParameterSource input{};
                constexpr auto header = sizeof(EmitterSource) + 4 * sizeof(Profile);
                std::memcpy(&input, record + header, world_bytes - header);
                if (!input.valid() || input.bytes < 224) {
                    failure = {"bf_particle_layout_invalid", "Incomplete BF world basis parameters"};
                    return false;
                }
                // 60b32245 %121..124 的整数比较决定是否访问场景表。
                if (input.parameters[(484 - 416) / 4] != 0 && input.parameters[(468 - 416) / 4] == 0 && !wind[0]) {
                    ++scene_required;
                    continue;
                }
            }
            std::array<Profile, 4> profiles{};
            std::memcpy(profiles.data(), record + sizeof(EmitterSource), sizeof(profiles));
            if (!std::ranges::all_of(profiles, [&](const Profile &p) {
                return p.valid() && p.stride == program->stride && p.mode == 1 && !p.warm && !p.retirement;
            })) {
                continue;
            }
            for (std::size_t q = 0; q < sizes.size(); ++q) {
                sizes[q] += VkDeviceSize{profiles[q].capacity} * program->stride;
            }
            members.push_back({i, simulate, std::ranges::max_element(profiles, {}, &Profile::capacity)->capacity});
            selected.push_back(program);
        }
        if (const auto &input = model.draft.source->world_volumes) {
            if (input->provider_id != "native" || input->version != 2 || input->bytes.empty()) {
                failure = {"bf_volume_invalid", "Invalid BF volume decal material table"};
                return false;
            }
            std::span<const std::uint8_t> bytes(input->bytes);
            while (!bytes.empty()) {
                // 每个区段保留编译键、三个计数、五张贴图、两个 cb1 和加法阶段的 cb2 基础集合，然后是位置、三角形和时钟行。
                constexpr std::size_t header = 40 + 3 * 64;
                if (bytes.size() < header) {
                    failure = {"bf_volume_invalid", "Truncated BF volume decal section"};
                    return false;
                }
                const auto word = [&](std::size_t offset) {
                    std::uint32_t value;
                    std::memcpy(&value, bytes.data() + offset, sizeof(value));
                    return value;
                };
                const auto vertices = word(8), triangles = word(12), rows = word(16);
                const auto indices = header + 12ull * vertices;
                const auto placements = indices + 12ull * triangles;
                const auto end = placements + 4ull * rows;
                if (!vertices || !triangles || !rows || placements > UINT32_MAX || end > bytes.size() ||
                    (!word(0) && !word(4))) {
                    failure = {"bf_volume_invalid", "Invalid BF volume decal ranges"};
                    return false;
                }
                for (auto at = header; at < placements; at += 4) {
                    if (at < indices ? !std::isfinite(std::bit_cast<float>(word(at))) : word(at) >= vertices) {
                        failure = {"bf_volume_invalid", "Invalid BF volume decal geometry"};
                        return false;
                    }
                }
                auto &volume = volumes.emplace_back();
                volume.section = bytes.first(placements);
                for (std::size_t slot = 0; slot < volume.images.size(); ++slot) {
                    const auto image = uploads.resolve({material::SceneTextureId{word(20 + 4 * slot)},
                        material::TextureView::native,
                        material::TextureDimension::d2,
                        {}});
                    if (!image || image->dimension != material::TextureDimension::d2) {
                        failure = {"bf_volume_image_missing", std::format("Missing BF volume decal t{}", slot + 32)};
                        return false;
                    }
                    volume.images[slot] = image->resource;
                }
                for (auto at = placements; at < end; at += 4) {
                    const auto row = word(at);
                    if (row >= record_count) {
                        failure = {"bf_volume_invalid", "BF volume decal references an absent world emitter"};
                        return false;
                    }
                    const auto it = std::ranges::lower_bound(members, row, {}, &Member::index);
                    if (it == members.end() || it->index != row || !it->simulate || word(52) != 0 || word(152) != 0) {
                        ++volume_deferred;
                        continue;
                    }
                    if (it->capacity > 0x100000 || it->capacity > UINT32_MAX - volume.capacity) {
                        failure = {"bf_volume_invalid", "BF volume instance range overflow"};
                        return false;
                    }
                    volume.capacity += it->capacity;
                    volume.properties.push_back(static_cast<std::uint32_t>(it - members.begin()));
                }
                bytes = bytes.subspan(end);
            }
        }
        if (members.empty()) {
            return true;
        }
        const auto total = *std::ranges::max_element(sizes);
        if (total > UINT32_MAX || members.size() > 4096) {
            failure = {"bf_particle_layout_invalid", "BF world particle buffer exceeds the native address range"};
            return false;
        }
        root = model.draft.prefix + "/bf/particles";
        auto &plan = model.plan;
        const auto input = [&](const std::string &name, VkBufferUsageFlags usage, VkDeviceSize size) {
            plan.resources.emplace_back(name, PassBuffer{size, usage});
            model.draft.result.execution.frame_inputs.push_back(name);
        };
        for (auto &volume : volumes) {
            if (volume.capacity) {
                volume.instances = root + "/volume/" + std::to_string(&volume - volumes.data());
                input(volume.instances, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, 4ull * volume.capacity);
            }
        }
        input(root + "/properties", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, 1632 * members.size());
        input(root + "/dispatch",
            VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
            sizeof(VkDispatchIndirectCommand) *
                (members.size() + std::ranges::count(members, true, &Member::simulate)));
        plan.resources.emplace_back(root + "/data",
            PassBuffer{total,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                    VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                {},
                false},
            false,
            ResourceLifetime::view_history);
        std::size_t command = 0;
        for (std::size_t i = 0; i < members.size(); ++i) {
            for (unsigned phase = 0; phase <= (members[i].simulate ? 1u : 0u); ++phase) {
                const auto name = std::format("{}/{}/{}", root, phase ? "simulation" : "spawn", i);
                input(name, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, phase ? 64 : 48);
                PassCompute pass{phase ? update : selected[i]->shader,
                    selected[i]->entry,
                    {1, 1, 1},
                    {{0, 0, name}, {0, 1, root + "/properties"}, {0, 2, root + "/data"}}};
                pass.indirect = {root + "/dispatch", command++ * sizeof(VkDispatchIndirectCommand)};
                plan.passes.emplace_back(name, std::move(pass));
            }
        }
        return true;
    }

    bool WorldParticles::write(render::PassRenderer &execution,
        const ParticleFrame &frame,
        bool advance,
        ViewObservations &observations,
        diagnostics::Failure &failure) const {
        auto &counts = observations.particles;
        counts["bf_world_basis_scene_required"] = scene_required;
        counts["bf_world_static_wind_mask"] = wind[0];
        counts["bf_world_volume_sections"] = static_cast<std::uint32_t>(volumes.size());
        counts["bf_world_volume_deferred"] = volume_deferred;
        std::uint32_t linked = 0, live_slots = 0;
        for (const auto &volume : volumes) {
            if (!volume.capacity) {
                continue;
            }
            std::vector<std::uint32_t> instances;
            for (const auto property : volume.properties) {
                ++linked;
                const auto &member = members[property];
                const auto live = frame.emitters[member.index].live;
                if (live > member.capacity) {
                    failure = {"bf_volume_invalid", "BF volume live count exceeds capacity"};
                    return false;
                }
                live_slots += live;
                for (std::uint32_t slot = 0; slot < live; ++slot) {
                    instances.push_back((property << 20) | slot);
                }
            }
            if (!execution.write_buffer(volume.instances, std::as_bytes(std::span(instances)), failure)) {
                return false;
            }
        }
        counts["bf_world_volume_linked"] = linked;
        counts["bf_world_volume_live_slots"] = live_slots;
        counts["bf_world_spawn_sources"] = static_cast<std::uint32_t>(members.size());
        if (members.empty()) {
            return true;
        }
        std::vector<VkDispatchIndirectCommand> commands;
        std::vector<std::array<std::uint32_t, 408>> properties;
        std::uint32_t base = 0, slots = 0, simulated = 0;
        for (std::size_t i = 0; i < members.size(); ++i) {
            const auto &state = frame.emitters[members[i].index];
            const auto &props = state.properties;
            const auto stride = props.words[101];
            if (!props.known[94] || !props.known[101] || !props.known[51] || (stride == 60 && !props.known[171]) ||
                (stride >= 80 && !(props.known[3] && props.known[7] && props.known[11])) ||
                state.requested > props.words[94]) {
                failure = {"bf_particle_layout_invalid", "Incomplete BF world spawn record"};
                return false;
            }
            auto &words = properties.emplace_back(props.words);
            words[100] = base;
            words[103] = 0x7fffffffu;
            base += words[94] * stride;
            slots += state.requested;
            if (members[i].simulate) {
                // 60b32245、463a74f5 的原生参数截至 +639。使用上传副本空闲区传递独立的静态场及毫秒时钟。
                if (words[484 / 4] && !words[468 / 4]) {
                    std::ranges::copy(wind, words.begin() + 320);
                    words[361] = static_cast<std::uint32_t>(static_cast<std::uint64_t>(frame.time * 1000.0));
                }
                words[404] = 0;
            }
            auto constants = state.spawn_constants;
            constants[5] = static_cast<std::uint32_t>(i);
            commands.push_back({(state.requested + 63) / 64, 1, 1});
            if (!execution.write_buffer(
                    std::format("{}/spawn/{}", root, i), std::as_bytes(std::span(constants)), failure)) {
                return false;
            }
            if (members[i].simulate) {
                auto simulation = state.simulation_constants;
                simulation[9] = static_cast<std::uint32_t>(i);
                const auto live = advance ? state.live : 0u;
                simulated += live;
                commands.push_back({(live + 63) / 64, 1, 1});
                if (!execution.write_buffer(
                        std::format("{}/simulation/{}", root, i), std::as_bytes(std::span(simulation)), failure)) {
                    return false;
                }
            }
        }
        if (!execution.write_buffer(root + "/properties", std::as_bytes(std::span(properties)), failure) ||
            !execution.write_buffer(root + "/dispatch", std::as_bytes(std::span(commands)), failure)) {
            return false;
        }
        counts["bf_world_simulation_slots"] = simulated;
        counts["bf_world_simulation_sources"] = static_cast<std::uint32_t>(commands.size() - members.size());
        counts["bf_world_spawn_slots"] = slots;
        counts["bf_world_spawn_bytes"] = base;
        return true;
    }

    bool ParticleExecution::append(ModelDraws &model, diagnostics::Failure &failure) {
        using namespace render;
        const auto &source = *model.draft.source->model_effect;
        const ParticleSources sources(source);
        if (sources.records.empty()) {
            failure = {"bf_emitter_clock_invalid", "Invalid BF emitter source for compute layout"};
            return false;
        }
        const auto members = sources.records.size() / record_bytes;
        std::array<VkDeviceSize, 4> sizes{}, capacities{};
        std::vector<std::array<ParticleImage, 2>> images;
        for (std::size_t i = 0; i < members; ++i) {
            const auto *record = sources.records.data() + i * record_bytes;
            ParameterSource input{};
            std::memcpy(&input, record + record_bytes - sizeof(input), sizeof(input));
            if (!input.valid()) {
                failure = {"bf_particle_layout_invalid", "Invalid BF particle parameters or program identity"};
                return false;
            }
            if (!input.debris() && !input.polar() && !input.cluster() && !input.shell() && !input.atlas()) {
                unavailable = " BF particle compute pair is unresolved.";
                return true;
            }
            layouts.push_back(input.atlas() ? Layout::atlas
                    : input.shell()         ? Layout::shell
                    : input.anchored()      ? Layout::anchored
                    : input.cluster()       ? Layout::cluster
                    : input.polar()         ? Layout::polar
                                            : Layout::box);
            images.push_back(input.images);
            if ((input.anchored() && input.images[1].height < 10) ||
                !input.images[0].valid(sources.images.size(), true) ||
                ((input.cluster() || input.shell()) && !input.images[1].valid(sources.images.size(), false))) {
                failure = {"bf_particle_layout_invalid", "Invalid BF particle t34 bindings"};
                return false;
            }
            if (input.bytes < input.required()) {
                failure = {"bf_particle_layout_invalid", "Truncated BF debris parameters"};
                return false;
            }
            for (std::size_t q = 0; q < sizes.size(); ++q) {
                Profile p{};
                std::memcpy(&p, record + sizeof(EmitterSource) + q * sizeof(Profile), sizeof(p));
                if (!p.valid() ||
                    p.stride !=
                        (input.atlas()            ? 100u
                                : input.shell()   ? 164u
                                : input.cluster() ? 156u
                                                  : 88u)) {
                    failure = {"bf_particle_layout_invalid", "Invalid BF debris capacity or stride"};
                    return false;
                }
                capacities[q] += p.capacity;
                sizes[q] += VkDeviceSize{p.capacity} * p.stride;
            }
        }
        const auto total = *std::ranges::max_element(sizes);
        if (total > UINT32_MAX || members > 4096) {
            failure = {"bf_particle_layout_invalid", "BF particle buffer exceeds the native address range"};
            return false;
        }

        capacity = static_cast<std::uint32_t>(*std::ranges::max_element(capacities));
        count = members;
        root = model.draft.prefix + "/bf/particles";
        auto &plan = model.plan;
        const auto input = [&](const std::string &name, VkBufferUsageFlags usage, VkDeviceSize size) {
            plan.resources.emplace_back(name, PassBuffer{size, usage});
            model.draft.result.execution.frame_inputs.push_back(name);
        };
        input(root + "/instances", VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 4ull * capacity);
        input(root + "/views", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, sizeof(ParticleView));
        input(root + "/globals", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, sizeof(ParticleGlobals));
        input(root + "/properties", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, 1632 * count);
        input(root + "/dispatch", VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, 2 * count * sizeof(VkDispatchIndirectCommand));
        plan.resources.emplace_back(root + "/data",
            PassBuffer{total,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                    VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                {},
                false},
            false,
            ResourceLifetime::view_history);
        VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        plan.resources.emplace_back(root + "/depth-sampler", sampler, true);

        sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sampler.minFilter = sampler.magFilter = VK_FILTER_LINEAR;
        plan.resources.emplace_back(root + "/volume-sampler", sampler, true);
        static const auto shader = std::make_shared<const std::string>(bf_programs().files.at("debris.hlsl"));
        static const PassSource atlas_spawn{
            "bf/atlas-spawn", std::make_shared<const std::string>("#define BF_ATLAS 1\n" + *shader)};
        static const PassSource atlas_simulation{"bf/atlas-simulation",
            std::make_shared<const std::string>("#define BF_ATLAS 1\n#define BF_DEBRIS_SIMULATION 1\n" + *shader)};
        static const PassSource shell_spawn{"bf/shell-spawn",
            std::make_shared<const std::string>("#define BF_CLUSTER 1\n#define BF_SHELL 1\n" + *shader)};
        static const PassSource shell_simulation{"bf/shell-simulation",
            std::make_shared<const std::string>(
                "#define BF_CLUSTER 1\n#define BF_SHELL 1\n#define BF_DEBRIS_SIMULATION 1\n" + *shader)};
        static const PassSource anchored_spawn{"bf/anchored-spawn",
            std::make_shared<const std::string>("#define BF_CLUSTER 1\n#define BF_ANCHORED 1\n" + *shader)};
        static const PassSource anchored_simulation{"bf/anchored-simulation",
            std::make_shared<const std::string>(
                "#define BF_CLUSTER 1\n#define BF_ANCHORED 1\n#define BF_DEBRIS_SIMULATION 1\n" + *shader)};
        static const PassSource cluster_spawn{
            "bf/cluster-spawn", std::make_shared<const std::string>("#define BF_CLUSTER 1\n" + *shader)};
        static const PassSource cluster_simulation{"bf/cluster-simulation",
            std::make_shared<const std::string>("#define BF_CLUSTER 1\n#define BF_DEBRIS_SIMULATION 1\n" + *shader)};
        static const PassSource polar_spawn{
            "bf/debris-polar-spawn", std::make_shared<const std::string>("#define BF_DEBRIS_POLAR 1\n" + *shader)};
        static const PassSource polar_simulation{"bf/debris-polar-simulation",
            std::make_shared<const std::string>(
                "#define BF_DEBRIS_POLAR 1\n#define BF_DEBRIS_SIMULATION 1\n" + *shader)};
        static const PassSource spawn{"bf/debris-spawn", shader};
        static const PassSource simulation{
            "bf/debris-simulation", std::make_shared<const std::string>("#define BF_DEBRIS_SIMULATION 1\n" + *shader)};
        for (std::size_t i = 0; i < count; ++i) {
            for (unsigned phase = 0; phase < 2; ++phase) {
                const auto name = std::format("{}/{}/{}", root, phase ? "simulation" : "spawn", i);
                input(name, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, phase ? 64 : 48);
                const bool anchored = layouts[i] == Layout::anchored;
                PassCompute pass{layouts[i] == Layout::atlas ? (phase ? atlas_simulation : atlas_spawn)
                        : layouts[i] == Layout::shell        ? (phase ? shell_simulation : shell_spawn)
                        : anchored                           ? (phase ? anchored_simulation : anchored_spawn)
                        : layouts[i] == Layout::cluster      ? (phase ? cluster_simulation : cluster_spawn)
                        : layouts[i] == Layout::polar        ? (phase ? polar_simulation : polar_spawn)
                                                             : (phase ? simulation : spawn),
                    phase ? "simulateDebris" : "spawnDebris",
                    {1, 1, 1},
                    {{0, 0, name},
                        {0, 1, root + "/properties"},
                        {0, 2, root + "/views"},
                        {0, 3, root + "/globals"},
                        {0, 4, root + "/data"}}};
                if (phase) {
                    pass.bindings.push_back({0, 5, model.draft.prefix + "/depth"});
                    pass.bindings.push_back({0, 6, root + "/depth-sampler"});
                }
                if (phase || anchored || layouts[i] == Layout::cluster || layouts[i] == Layout::shell) {
                    const auto &texture = images[i][phase ? 0 : 1];
                    PassImage image{{{texture.width, texture.height},
                        phase ? VK_FORMAT_BC7_UNORM_BLOCK : VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_SAMPLED_BIT}};
                    if (phase) {
                        image.description.type = VK_IMAGE_TYPE_3D;
                        image.description.depth = texture.depth;
                        image.required_features = VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
                        pass.bindings.push_back({0, 8, root + "/volume-sampler"});
                    }
                    const auto bytes = std::as_bytes(sources.images.subspan(texture.offset, texture.length));
                    image.uploads.push_back({0, 0, 1, {bytes.begin(), bytes.end()}});
                    const auto key = name + (anchored && phase ? "/t35" : "/t34");
                    plan.resources.emplace_back(key, std::move(image), true);
                    pass.bindings.push_back({0, 7, key});
                    if (anchored && phase) {
                        pass.bindings.push_back({0, 9, std::format("{}/spawn/{}/t34", root, i)});
                    }
                }
                pass.indirect = {root + "/dispatch", (2 * i + phase) * sizeof(VkDispatchIndirectCommand)};
                plan.passes.emplace_back(name, std::move(pass));
            }
        }
        return true;
    }

    bool ParticleExecution::write(render::PassRenderer &execution,
        const ParticleFrame &frame,
        bool advance,
        std::string &status,
        diagnostics::Failure &failure) const {
        if (!unavailable.empty()) {
            status += unavailable;
            return true;
        }
        if (!count || frame.emitters.size() != count) {
            failure = {"bf_particle_layout_invalid", "BF particle frame does not match the view layout"};
            return false;
        }
        std::vector<VkDispatchIndirectCommand> commands;
        std::vector<std::array<std::uint32_t, 408>> properties;
        std::vector<std::uint32_t> instances;
        commands.reserve(count * 2);
        properties.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            const auto &state = frame.emitters[i];
            if (!state.properties.known.any()) {
                failure = {"bf_particle_state_required", status};
                return false;
            }
            if (!validate_debris(state.properties, layouts[i], failure)) {
                return false;
            }
            const auto &words = state.properties.words;
            if (state.simulation_constants[10] != 0x7fffffffu || words[1616 / 4] || words[388 / 4] || words[392 / 4] ||
                words[396 / 4]) {
                failure = {"bf_particle_state_required", "BF debris requires external scene inputs"};
                return false;
            }
            if (state.live > 0x100000 || state.live > capacity - instances.size()) {
                failure = {"bf_particle_layout_invalid", "Invalid live mesh particle count"};
                return false;
            }
            // 92e66bfe 按组号和顶点所在格子选槽，末组由顶点阶段逐格检查。
            auto groups = state.live;
            if (grid) {
                const auto slots = std::bit_cast<std::int32_t>((*grid)[3]);
                const auto width = slots > 0 ? static_cast<std::uint32_t>(slots) : words[376 / 4];
                if (!width) {
                    failure = {"bf_particle_layout_invalid", "Empty BF particle grid"};
                    return false;
                }
                groups = state.live / width + (state.live % width != 0);
            }
            for (std::uint32_t slot = 0; slot < groups; ++slot) {
                instances.push_back((static_cast<std::uint32_t>(i) << 20) | slot);
            }
            properties.push_back(words);
            // 重绘同一时刻不重复模拟或缩放已提交的粒子。
            const auto spawn = advance ? (state.spawn_constants[7] + 63) / 64 : 0u;
            const auto simulation = advance ? (state.live + 63) / 64 : 0u;
            commands.push_back({spawn, 1, 1});
            commands.push_back({simulation, 1, 1});
            if (!execution.write_buffer(
                    std::format("{}/spawn/{}", root, i), std::as_bytes(std::span(state.spawn_constants)), failure) ||
                !execution.write_buffer(std::format("{}/simulation/{}", root, i),
                    std::as_bytes(std::span(state.simulation_constants)),
                    failure)) {
                return false;
            }
        }
        if (!execution.write_buffer(root + "/instances", std::as_bytes(std::span(instances)), failure) ||
            !execution.write_buffer(root + "/views", std::as_bytes(std::span(&frame.view, 1)), failure) ||
            !execution.write_buffer(root + "/globals", std::as_bytes(std::span(&frame.globals, 1)), failure) ||
            !execution.write_buffer(root + "/properties", std::as_bytes(std::span(properties)), failure) ||
            !execution.write_buffer(root + "/dispatch", std::as_bytes(std::span(commands)), failure)) {
            return false;
        }
        for (std::size_t i = 0; i < count; ++i) {
            status += std::format(
                " Prepared spawnDebris x{}. Prepared simulateDebris x{}.", commands[2 * i].x, commands[2 * i + 1].x);
        }
        return true;
    }

    bool prepare_emitters(const asset::ProviderPayload &source,
        double time,
        std::uint32_t quality,
        const render::Matrix &clip,
        const std::array<float, 3> &eye,
        VkExtent2D extent,
        const ParticleFrame &previous,
        ParticleFrame &pending,
        std::string &status,
        diagnostics::Failure &failure) {
        const ParticleSources sources(source);
        const bool world =
            source.provider_id == "native" && source.format == "bf.world_emitter_clock" && source.version == 2;
        const auto stride = world ? world_bytes : record_bytes;
        constexpr auto wind_bytes = sizeof(WorldParticles::wind);
        const auto records = world && source.bytes.size() >= wind_bytes
            ? std::span<const std::uint8_t>(source.bytes).first(source.bytes.size() - wind_bytes)
            : sources.records;
        if (records.empty() || records.size() % stride || quality >= 4 || !std::isfinite(time) || time < 0 ||
            time > 1e9) {
            failure = {"bf_emitter_clock_invalid", "Invalid BF emitter timing source or frame"};
            return false;
        }
        const auto unproject = render::inverse(clip);
        const auto finite = [](float value) {
            return std::isfinite(value);
        };
        if (!extent.width || !extent.height || !unproject || !std::ranges::all_of(clip, finite) ||
            !std::ranges::all_of(*unproject, finite) || !std::ranges::all_of(eye, finite)) {
            failure = {"bf_particle_view_invalid",
                "BF particles require finite source-space projection and nonempty depth extent"};
            return false;
        }
        const auto count = records.size() / stride;
        const bool reset = previous.emitters.size() != count || time < previous.time || quality != previous.quality;
        ParticleFrame frame = reset ? ParticleFrame{} : previous;
        const auto delta = static_cast<float>(time - frame.time);
        frame.quality = quality;
        frame.emitters.resize(count);
        std::uint32_t manager_seed = 0x759dc150;
        std::uint64_t base = 0;
        // 039C758F..039C7671 复制四列矩阵和眼点。模拟阶段直接投影源空间位置，
        // 不使用光照阶段已扣除眼点的矩阵。深度纹素尺寸见 039C78E1..039C7930。
        frame.view.clip = clip;
        frame.view.unproject = *unproject;
        const auto row = clip[3] != 0 || clip[7] != 0 || clip[11] != 0 ? 3u : 2u;
        const float norm = std::hypot(clip[row], clip[row + 4], clip[row + 8]);
        if (norm > 0) {
            for (unsigned j = 0; j < 3; ++j) {
                frame.view.backward[j] = (row == 3 ? -1.f : 1.f) * clip[row + 4 * j] / norm;
            }
        }
        // 039C773E..039C7745 取 V+450h。透视矩阵的 W 行和 Y 行长度之比消去源模型的统一缩放。
        const auto vertical = std::hypot(clip[1], clip[5], clip[9]);
        if (vertical > 0) {
            frame.view.inverse_projection_y = (row == 3 ? norm : 1.f) / vertical;
        }
        frame.view.eye = eye;
        // 039C77E2..039C77EA，97739489 用这个眼点比较预测位置与深度重建位置的距离。
        frame.view.depth_eye = eye;
        frame.view.texel = {1.f / static_cast<float>(extent.width), 1.f / static_cast<float>(extent.height)};
        // 039DFF7B..039DFF87 将场景双精度时钟转换为 float。独立预览从场景零时刻开始。
        frame.globals = {static_cast<float>(time), 0.f};
        std::string report = std::format(" Particle view {}x{}, scene time {} s, terrain disabled.",
            extent.width,
            extent.height,
            frame.globals.scene_time);
        for (std::size_t i = 0; i < count; ++i) {
            EmitterSource src{};
            Profile p{};
            const auto *record = records.data() + i * stride;
            std::memcpy(&src, record, sizeof(src));
            std::memcpy(&p, record + sizeof(src) + quality * sizeof(Profile), sizeof(p));
            ParameterSource input{};
            constexpr auto header = record_bytes - sizeof(input);
            std::memcpy(&input, record + header, stride - header);
            const auto offset = static_cast<std::uint32_t>(base);
            base += std::uint64_t{p.capacity} * p.stride;
            if (base > 0xffffffffull || !input.valid() || !p.valid() || src.kind > 6 ||
                p.modifiers != (src.kind ? 1u : 0u) || (p.mode && src.kind) ||
                !std::ranges::all_of(src.rows,
                    [](float n) {
                return std::isfinite(n);
            }) ||
                !std::ranges::all_of(src.words, [](std::uint32_t n) {
                return std::isfinite(std::bit_cast<float>(n));
            })) {
                failure = {"bf_emitter_clock_invalid", "BF emitter profile has invalid limits or timing"};
                return false;
            }
            auto &state = frame.emitters[i];
            if (reset) {
                state.seed = advance_seed(manager_seed);
                state.initial_random = random_factor(state.seed);
                state.rows = src.rows;
            }
            if (p.warm != 0 || p.retirement != 0) {
                if (world) {
                    continue;
                }
                if (p.warm != 0) {
                    report += std::format(" Member {} requires {} s of pre-roll.", p.member, p.warm);
                }
                if (p.retirement) {
                    report += std::format(" Member {} requires retirement policy {}.", p.member, p.retirement);
                }
                continue;
            }
            if (reset && !p.mode) {
                state.accumulator = static_cast<float>(p.initial);
                state.remaining.resize(p.capacity / p.width);
            }
            const auto previous_rows = state.rows;
            const auto generated = state.generated;
            const auto accumulator = state.accumulator;
            std::uint32_t start = 0, spawn = 0;
            // 038ED2B7..038ED2D2 仅在正持续时间已被上一帧时钟超过时停发。
            const bool active = p.duration <= 0 || frame.time <= p.duration;
            if (reset || time > frame.time) {
                if (p.mode == 1) {
                    // 039BFE6D..039BFED2。持续时间为零时不按结束时间清空。
                    if (p.duration != 0 && static_cast<float>(time) >= p.duration + p.lifetime) {
                        state.live = 0;
                    } else if (!state.live) {
                        spawn = p.capacity;
                        state.live = spawn;
                    }
                } else {
                    float rate = 0;
                    if (!emission_rate(src, p, state, delta, frame.time, rate)) {
                        failure = {"bf_emitter_rate_invalid", "Invalid BF emitter modifier or rate"};
                        return false;
                    }
                    state.rate = rate;
                    if (src.kind && !world) {
                        report += std::format(" Member {} rate {}.", p.member, rate);
                    }
                    if (!emit_grouped(p, state, delta, rate, active, start, spawn)) {
                        failure = {"bf_emitter_clock_invalid", "BF emitter step exceeds the native count range"};
                        return false;
                    }
                }
            }
            assemble_properties(src, input, p, previous_rows, static_cast<float>(time), offset, world, state);
            state.requested = spawn;
            // 039C8330 / 039C98B0，单视图索引 0，图 +552 为 -1，未启用外部表和固定步长。
            const auto index = static_cast<std::uint32_t>(i);
            constexpr auto no_parent = 0x7fffffffu;
            const auto step = std::bit_cast<std::uint32_t>(delta);
            state.spawn_constants = {0,
                1,
                0,
                1,
                start,
                index,
                no_parent,
                spawn,
                generated,
                std::bit_cast<std::uint32_t>(std::max(accumulator, 0.f)),
                step,
                0};
            state.simulation_constants = {0, 1, 0, 0, 0, 0, 0, 0, step, index, no_parent, 0, spawn, 0, 0, 0};
            if (world) {
                continue;
            }
            const auto &props = state.properties;
            report += std::format(" Member {} t4[{}] {}/408 words, particle base {}, spawn {:.8}, simulation {:.8}.",
                p.member,
                state.simulation_constants[9],
                props.known.count(),
                props.words[100],
                props.spawn_sha256,
                props.simulation_sha256);
            report += std::format(
                " Member {} at {} s, profile {}, spawn {} from {}, live {} from {}, capacity {}, dispatch groups {}/{}.",
                p.member,
                time,
                quality,
                state.spawn_constants[7],
                state.spawn_constants[4],
                state.live,
                state.first * p.width,
                p.capacity,
                (state.spawn_constants[7] + p.threads - 1) / p.threads,
                (state.live + p.threads - 1) / p.threads);
        }
        frame.time = time;
        pending = std::move(frame);
        status = std::move(report);
        return true;
    }
}

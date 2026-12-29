#include "particle_system.hpp"
#include "geometry.hpp"
#include "cdn.hpp"
#include "fastfile/source_input.hpp"
#include <qcodex/measurement/scope.hpp>
#include <qcodex/serialization/cbor.hpp>
#include <map>
#include <set>
#include "../catalog/occurrence.hpp"
#include "../catalog/record.hpp"
#include "materials.hpp"
#include "material_layout.hpp"
#include "image_resource.hpp"
#include "../catalog/geometry_preview.hpp"
#include "model_record.hpp"
#include <qcodex/asset_readers/iw_fastfile/world_effects.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <format>
#include <iterator>
#include <ranges>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using namespace geometry;
        using fastfile::PackageGraph;
        using fastfile::zone::View;
        using iw_fastfile::EmitterDefinition;
        using iw_fastfile::ParticleKey;

        /// @brief 每一级按已绑定视图和声明宽度核对，借用同包的共享正文时也不能顺读相邻记录。
        bool child(const PackageGraph &graph,
            View parent,
            std::size_t offset,
            std::size_t bytes,
            View &result,
            diagnostics::Failure &failure) {
            std::optional<View> target;
            if (!graph.resolve(parent, offset, target, failure)) {
                return false;
            }
            if (!target || target->size < bytes) {
                failure = {"input_missing", std::format("Particle record +{} requires {} bytes", offset, bytes)};
                return false;
            }
            return graph.subview(*target, 0, bytes, result, failure);
        }

        bool floats(ByteSpan bytes, std::size_t offset, std::span<float> values, diagnostics::Failure &failure) {
            for (auto &value : values) {
                if (!f32(bytes, offset, value, failure)) {
                    return false;
                }
                if (!std::isfinite(value)) {
                    failure = {"invalid_content", "Nonfinite particle parameter"};
                    return false;
                }
                offset += 4;
            }
            return true;
        }

        bool curves(const PackageGraph &graph,
            View module,
            std::size_t offset,
            std::span<std::vector<ParticleKey>> output,
            diagnostics::Failure &failure,
            unsigned first = 0,
            unsigned extent = 0) {
            View descriptors;
            ByteSpan bytes;
            if (!child(graph, module, offset, (extent ? extent : output.size()) * 16, descriptors, failure) ||
                !graph.bytes(descriptors, bytes, failure)) {
                return false;
            }
            for (std::size_t i = 0; i < output.size(); ++i) {
                std::uint32_t count;
                if (!u32(bytes, (first + i) * 16 + 8, count, failure)) {
                    return false;
                }
                if (!count) {
                    continue;
                }
                View rows;
                ByteSpan keys;
                if (!child(graph, descriptors, (first + i) * 16, std::size_t(count) * 16, rows, failure) ||
                    !graph.bytes(rows, keys, failure)) {
                    return false;
                }
                auto &curve = output[i];
                curve.reserve(count);
                for (std::size_t j = 0; j < count; ++j) {
                    std::array<float, 3> key;
                    if (!floats(keys, j * 16, key, failure)) {
                        return false;
                    }
                    if (!curve.empty() && key[0] <= curve.back().time) {
                        failure = {"unsupported_layout", "Particle curve is not strictly increasing"};
                        return false;
                    }
                    curve.push_back({key[0], key[1], key[2]});
                }
            }
            return true;
        }

        bool unpack(ByteSpan bytes, std::size_t start, std::span<float> output, diagnostics::Failure &failure) {
            for (auto &v : output) {
                std::uint16_t bits;
                if (!u16(bytes, start, bits, failure)) {
                    return false;
                }
                v = half(bits);
                if (!std::isfinite(v)) {
                    failure = {"invalid_content", "Nonfinite particle sample"};
                    return false;
                }
                start += 2;
            }
            return true;
        }

        /// @brief 按更新与绘制准备程序的掩码秩读取描述。偏移以四字节计，键及实例倍率为半精度。
        bool samples(ByteSpan definition,
            ByteSpan instance,
            std::uint32_t mask,
            unsigned bit,
            unsigned width,
            iw_fastfile::ParticleSamples &out,
            diagnostics::Failure &failure) {
            const auto feature = 1u << bit;
            if (!(mask & feature)) {
                return true;
            }
            constexpr std::size_t base = 348;
            const auto entry = base + 8 * std::popcount(mask & (feature - 1));
            std::uint16_t flags, multiplier, offset, count;
            if (!u16(definition, entry, flags, failure) || !u16(definition, entry + 2, multiplier, failure) ||
                !u16(definition, entry + 4, offset, failure) || !u16(definition, entry + 6, count, failure)) {
                return false;
            }
            const auto sets = 1u + (flags & 1u);
            const auto length = count * width * sets;
            const auto begin = base + 4u * offset;
            if (count < 2 || begin < base + 8 * std::popcount(mask) || begin + 2 * length > definition.size()) {
                failure = {"invalid_content", "Particle sample table exceeds its definition"};
                return false;
            }
            out.flags = flags;
            out.values.resize(length);
            const auto scales = width == 4 ? 2u : width * sets;
            return unpack(definition, begin, out.values, failure) &&
                ((flags & 4u) || unpack(instance, 48u + 4u * multiplier, std::span(out.scale).first(scales), failure));
        }

        /// @brief 只解包普通编译四边形，不把缺失的 GPU 输入降级成普通 CPU 模块。
        bool compiled_quad(const PackageGraph &graph,
            View module,
            ByteSpan bytes,
            EmitterDefinition &out,
            diagnostics::Failure &failure,
            asset::ParticleModuleRecord *record) {
            if ((bytes.size() != 96 && bytes.size() != 112) || !(out.flags & (1ull << 27)) ||
                (out.flags & (1ull << 42)) || out.state_type != 0) {
                failure = {"unsupported_layout", "Unverified particle byte buffer layout"};
                return false;
            }
            const auto first = bytes.size() - 48;
            std::array<ByteSpan, 2> inputs;
            for (std::size_t i = 0; i < 3; ++i) {
                std::uint32_t size;
                if (!u32(bytes, first + 24 + 4 * i, size, failure)) {
                    return false;
                }
                if (i == 2 && !size) {
                    break;
                }
                if (i == 2 || size < (i ? 48u : 348u)) {
                    failure = {"unsupported_layout", "Unsupported particle definition or instance extent"};
                    return false;
                }
                View part;
                if (!child(graph, module, first + i * 8, size, part, failure) ||
                    !graph.bytes(part, inputs[i], failure)) {
                    return false;
                }
            }
            auto &q = out.compiled;
            const auto [definition, instance] = inputs;
            std::uint32_t mask, capacity;
            std::uint16_t limit;
            if (!u32(definition, 0, q.flags, failure) || !u32(definition, 4, mask, failure) ||
                !u32(definition, 16, capacity, failure) || !u16(definition, 106, limit, failure)) {
                return false;
            }
            q.field_limit = half(limit);
            constexpr auto channels =
                (1u << 0) | (1u << 4) | (1u << 6) | (1u << 7) | (1u << 10) | (1u << 12) | (1u << 15) | (1u << 16);
            if (record) {
                record->inputs = {{"channels", mask},
                    {"unknown_channels", mask & ~channels},
                    {"capacity", capacity},
                    {"component_capacity", out.capacity}};
            }
            if (capacity != out.capacity || (mask & ~channels)) {
                failure = {"unsupported_layout", "Unsupported compiled particle channels or capacity"};
                return false;
            }
            // 靶场 19408。尺寸曲线缺席时消费运行记录 +140、+152，对应原始实例 +24、+36。
            if (!(mask & (1u << 12)) &&
                (!floats(instance, 24, q.size_low, failure) || !floats(instance, 36, q.size_high, failure))) {
                return false;
            }
            return u32(definition, 8, q.shape_flags, failure) && floats(definition, 24, q.minimum, failure) &&
                floats(definition, 36, q.extent, failure) && floats(definition, 60, q.center, failure) &&
                u32(definition, 20, q.seed, failure) && floats(instance, 0, q.velocity_low, failure) &&
                floats(instance, 12, q.velocity_high, failure) && floats(definition, 48, q.direction_offset, failure) &&
                floats(definition, 72, q.lifetime, failure) &&
                unpack(definition, 96, std::span(&q.weight_rate, 1), failure) &&
                unpack(definition, 116, q.acceleration, failure) &&
                ((mask & 16u) ||
                    (unpack(definition, 320, q.color_base, failure) &&
                        unpack(definition, 328, q.color_span, failure))) &&
                floats(definition, 220, q.fade, failure) && floats(definition, 236, q.offset, failure) &&
                floats(definition, 244, q.span, failure) &&
                samples(definition, instance, mask, 0, 1, q.phase, failure) &&
                samples(definition, instance, mask, 4, 4, q.color, failure) &&
                samples(definition, instance, mask, 6, 1, q.drag, failure) &&
                samples(definition, instance, mask, 7, 4, q.emission, failure) &&
                samples(definition, instance, mask, 10, 1, q.intensity, failure) &&
                samples(definition, instance, mask, 12, 3, q.size, failure) &&
                samples(definition, instance, mask, 15, 1, q.field, failure) &&
                samples(definition, instance, mask, 16, 3, q.motion, failure);
        }

        /// @brief 两种布局共用前四个时长，只有扩展正文在控制字节前增加独立衰减。
        bool birth_mark(ByteSpan data, iw_fastfile::EmitterDefinition::BirthMark &mark, diagnostics::Failure &failure) {
            mark.multiple = (data[data.size() - 36] & 2u) != 0;
            return u16(data, 4, mark.fade_in, failure) && u16(data, 6, mark.fade_out, failure) &&
                u16(data, 8, mark.hold, failure) && u16(data, 10, mark.transition, failure) &&
                (data.size() == 48 || u16(data, 12, mark.attenuation, failure)) &&
                floats(data, data.size() - 16, mark.terminal, failure);
        }

        /// @brief 材质与子系统的候选都是有序 16 字节行，保留真实槽供依赖解析。
        bool candidate_rows(const PackageGraph &graph,
            View module,
            ByteSpan body,
            std::uint16_t tag,
            View &rows,
            std::uint32_t &count,
            diagnostics::Failure &failure) {
            if (tag == 4 && body.size() != 48 && body.size() != 64) {
                failure = {"unsupported_layout", "Unknown impact mark layout"};
                return false;
            }
            if (tag != 4 && tag != 17 && tag != 20 && tag != 29) {
                failure = {"unsupported_layout", "Unknown particle candidate type"};
                return false;
            }
            const auto offset = tag == 4 ? body.size() - 32 : tag == 29 ? 80u : 16u;
            return u32(body, offset + 8, count, failure) &&
                (!count || child(graph, module, offset, std::size_t(count) * 16, rows, failure));
        }

        struct MaterialRows {
            View rows{};
            std::uint32_t count = 0;
        };

        /// @brief 只对已经核对的功能读取参数。候选材质延至组件完整解析后交给原生材质读取器。
        /// @brief 普通更新的 48 与 51 共用颜色插值。51 每组第五条属于额外标量，不占强度通道。
        bool color_curve(const PackageGraph &graph,
            View module,
            ByteSpan data,
            bool emission,
            EmitterDefinition &out,
            diagnostics::Failure &failure) {
            std::uint32_t flags, mode;
            if (!u32(data, 0, flags, failure) || !u32(data, 4, mode, failure)) {
                return false;
            }
            if ((!out.draws_quad() && !out.draws_model()) || out.plan.compiled) {
                failure = {"unsupported_layout", "Particle colour requires ordinary quad or model output"};
                return false;
            }
            if (!emission && out.draws_model() && !(out.state_flags & (1ull << 19))) {
                failure = {"unsupported_layout", "Model colour curve without instance colour"};
                return false;
            }
            if (emission && (!(out.state_flags & (1ull << 21)) || (out.state_flags & (1ull << 42)))) {
                failure = {"unsupported_layout", "Unsupported particle emission state"};
                return false;
            }
            if (flags & ~0x30u) {
                failure = {"unsupported_layout", "Unsupported particle colour curve flags"};
                return false;
            }
            // ADBB661：48 在 +5 关闭时不消费 +6。51 的第五标量和控制字另行约束。
            const auto [replace, premultiply, keep_alpha, reserved] = std::bit_cast<std::array<std::uint8_t, 4>>(mode);
            if (replace != 1 || premultiply || keep_alpha > 1 || (emission && keep_alpha) || reserved) {
                failure = {"unsupported_layout", "Unsupported particle colour operation"};
                return false;
            }
            auto &result = emission ? out.emission : out.tint;
            result.independent = (flags & 32u) != 0;
            const unsigned stride = emission ? 5 : 4;
            const unsigned groups = (flags & 16u) ? 2 : 1;
            result.channels.resize(4 * groups);
            for (unsigned i = 0; i < groups; ++i) {
                auto channels = std::span(result.channels).subspan(i * 4, 4);
                if (!curves(graph, module, 8, channels, failure, i * stride, 2 * stride) ||
                    !floats(data, 16 + 4 * i * stride, std::span(result.scale).subspan(i * 4, 4), failure)) {
                    return false;
                }
                for (unsigned c = 0; c < 4; ++c) {
                    if (channels[c].empty() ||
                        (c < 3 &&
                            !std::ranges::equal(
                                channels[0], channels[c], {}, &ParticleKey::time, &ParticleKey::time))) {
                        failure = {"unsupported_layout", "Missing or mismatched particle colour keys"};
                        return false;
                    }
                }
            }
            return true;
        }

        bool read_module(const PackageGraph &graph,
            View module,
            ByteSpan data,
            std::uint16_t tag,
            EmitterDefinition &out,
            std::vector<EffectReference> &children,
            MaterialRows &pending,
            diagnostics::Failure &failure,
            asset::ParticleModuleRecord *record = nullptr) {
            if (tag == 33 || tag == 34 || tag == 38) {
                if (!u32(data, 4, out.birth.shape_mode, failure) || !floats(data, 16, out.direction_offset, failure)) {
                    return false;
                }
                out.transform_offset = (data[0] & 128u) != 0;
                if (record) {
                    record->inputs = {{"axis", (out.birth.shape_mode >> 16) & 255u}};
                }
            }
            switch (tag) {
            case 0:
                return u32(data, 0, out.atlas_flags, failure) && u32(data, 4, out.start_frame, failure) &&
                    u32(data, 8, out.atlas_cycles, failure) && u32(data, 12, out.atlas_mode, failure) &&
                    floats(data, 32, out.phase_rate, failure) && curves(graph, module, 24, out.phase, failure);
            case 1: {
                std::uint32_t sizes, velocities;
                if (!u32(data, 120, sizes, failure) || !u32(data, 136, velocities, failure)) {
                    return false;
                }
                if (sizes || velocities) {
                    failure = {"unsupported_layout", "Particle birth requires an additional vector table"};
                    return false;
                }
                return u32(data, 4, out.birth.initial_mode, failure) && floats(data, 16, out.birth.min_size, failure) &&
                    floats(data, 32, out.birth.max_size, failure) && floats(data, 48, out.birth.min_color, failure) &&
                    floats(data, 64, out.birth.max_color, failure) &&
                    floats(data, 80, out.birth.min_velocity, failure) &&
                    floats(data, 96, out.birth.max_velocity, failure);
            }
            case 4: {
                View rows;
                std::uint32_t count;
                if (!candidate_rows(graph, module, data, tag, rows, count, failure)) {
                    return false;
                }
                if (out.state_type != 2 || !count || count > 65536) {
                    failure = {"unsupported_layout", "Invalid impact mark state or candidates"};
                    return false;
                }
                const auto controls = data.size() - 36;
                out.mark_axis = data[controls + 1];
                out.mark_quality = data[controls + 2];
                if (!(data[controls] & 1) && !birth_mark(data, out.birth_mark.emplace(), failure)) {
                    return false;
                }
                if (out.mark_axis >= 6 || pending.count) {
                    failure = {"unsupported_layout", "Invalid impact axis or repeated projection"};
                    return false;
                }
                pending = {rows, count};
                return true;
            }
            case 7:
                return compiled_quad(graph, module, data, out, failure, record);
            case 17: {
                if (out.projects_mark()) {
                    return true;
                }
                std::uint32_t count;
                View rows;
                if (!candidate_rows(graph, module, data, tag, rows, count, failure)) {
                    return false;
                }
                // 普通模型的 17 只提供实例控制，候选表不替换 20 的模型或子面材质。
                if (out.draws_model()) {
                    std::uint32_t controls;
                    if (!u32(data, 220, controls, failure)) {
                        return false;
                    }
                    if (record) {
                        record->inputs["model_controls"] = controls;
                    }
                    if (!count || (controls & ((1u << 4) | (1u << 28)))) {
                        failure = {"unsupported_layout", "Special model material controls or empty candidates"};
                        return false;
                    }
                    return true;
                }
                if (!count || pending.count) {
                    failure = {"unsupported_layout", "Particle material array is empty or repeated"};
                    return false;
                }
                if (!floats(data, 176, out.quad.scene_mip, failure) ||
                    !u32(data, 220, out.quad.surface_flags, failure)) {
                    return false;
                }
                if ((out.quad.surface_flags & (1u << 4)) &&
                    (!geometry::f32(data, 96, out.quad.coverage_width, failure) ||
                        !geometry::f32(data, 104, out.quad.coverage_scale, failure))) {
                    return false;
                }
                pending = {rows, count};
                return true;
            }
            case 20: {
                if (out.state_type != 10 || data.size() < 28 || data[4] || data[5] || data[6] || pending.count) {
                    failure = {"unsupported_layout", "Special model particle layout or mixed candidates"};
                    return false;
                }
                if (!candidate_rows(graph, module, data, tag, pending.rows, pending.count, failure)) {
                    return false;
                }
                if (!pending.count || pending.count > 65536) {
                    failure = {"unsupported_layout", "Invalid model particle candidate count"};
                    return false;
                }
                out.sequential_model = data[7] != 0;
                if (record) {
                    record->inputs["sequential"] = out.sequential_model;
                }
                return true;
            }
            case 19:
                return u32(data, 4, out.quad.option19[0], failure) && u32(data, 8, out.quad.option19[1], failure) &&
                    u32(data, 12, out.quad.option19[2], failure);
            case 41:
                // AD73770。方向修正与额外输入列不能按普通速度轴解释。
                if (out.state_type != 13 || data.size() < 32 || data[10] || (out.flags & (1ull << 27)) ||
                    ((out.state_flags & (1ull << 46)) && (out.state_flags & 0x1800000))) {
                    failure = {"unsupported_layout", "Unsupported streak direction or compiled stream"};
                    return false;
                }
                out.quad.reverse_streak = data[8] != 0;
                out.quad.stretch_by_speed = data[9] == 1;
                return floats(data, 12, out.quad.streak_limits, failure);
            case 48:
            case 51: {
                if (out.flags & (1ull << 27)) {
                    return true;
                }
                return color_curve(graph, module, data, tag == 51, out, failure);
            }
            case 22: {
                constexpr auto special = 0xa2ull | (1ull << 26) | (1ull << 45) | (1ull << 52);
                if (out.state_type != 11 || out.plan.compiled || (out.state_flags & special)) {
                    failure = {"unsupported_layout", "Unsupported oriented particle basis"};
                    return false;
                }
                std::array<float, 4> rotation;
                if (!floats(data, 16, rotation, failure)) {
                    return false;
                }
                // AD6D529–AD6D64F。先展开固定旋转，运行时再按当前系统基变换。
                const auto [x, y, z, w] = rotation;
                const auto norm = x * x + y * y + z * z + w * w;
                if (!std::isfinite(norm) || std::abs(norm - 1.f) > 0.0002f) {
                    failure = {"unsupported_layout", "Invalid oriented particle rotation"};
                    return false;
                }
                out.quad.local_axes[0] = {1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y)};
                out.quad.local_axes[1] = {2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x)};
                return true;
            }
            case 24:
                // 编译模拟从 7 号取偏移。普通模拟仅在状态消费列 5 时使用该组端点。
                if (out.plan.compiled || !(out.state_flags & (1ull << 43))) {
                    return true;
                }
                if (!floats(data, 16, out.birth.pivot_low, failure) ||
                    !floats(data, 32, out.birth.pivot_high, failure)) {
                    return false;
                }
                out.birth.independent_pivot = data[4] != 0;
                return true;
            case 69:
                // 编译路径使用 7 号的偏移、颜色和场采样表。
                if (!(out.flags & (1ull << 27))) {
                    failure = {"unsupported_layout", std::format("Unsupported CPU particle module {}", tag)};
                    return false;
                }
                return true;
            case 26:
                if (data.size() < 6) {
                    failure = {"unsupported_layout", "Short particle space module"};
                    return false;
                }
                out.space_mode = data[4];
                out.motion_basis = data[5];
                if (record) {
                    record->inputs = {
                        {"space", out.space_mode}, {"reference", out.motion_basis}, {"state_flags", out.state_flags}};
                }
                if (out.motion_basis ||
                    (out.space_mode != 0 && out.space_mode != 1 && out.space_mode != 2 && out.space_mode != 5 &&
                        out.space_mode != 6)) {
                    failure = {"unsupported_layout",
                        std::format("Particle space {} motion basis {}", out.space_mode, out.motion_basis)};
                    return false;
                }
                return true;
            case 28: {
                if (out.state_type == 10 && (data.size() < 108 || data[8] || data[9])) {
                    failure = {"unsupported_layout", "Special model rotation basis"};
                    return false;
                }
                std::uint32_t count;
                if (!u32(data, 88, count, failure)) {
                    return false;
                }
                if (count) {
                    if (out.state_type != 10 || count > 65536) {
                        failure = {"unsupported_layout", "Unsupported additional rotation table"};
                        return false;
                    }
                    View rows;
                    ByteSpan offsets;
                    if (!child(graph, module, 80, count * 16, rows, failure) || !graph.bytes(rows, offsets, failure)) {
                        return false;
                    }
                    out.sequential_angle = data[10] != 0;
                    out.angle_offsets.resize(count);
                    for (unsigned i = 0; i < count; ++i) {
                        if (!floats(offsets, i * 16, out.angle_offsets[i], failure)) {
                            return false;
                        }
                    }
                }
                for (std::size_t i = 0; i < out.angular_range.size(); ++i) {
                    if (!floats(data, 16 + i * 16, out.angular_range[i], failure)) {
                        return false;
                    }
                }
                return true;
            }
            case 27:
                return floats(data, 4, out.birth.rotation, failure);
            case 29: {
                View links;
                std::uint32_t count;
                if (!candidate_rows(graph, module, data, tag, links, count, failure)) {
                    return false;
                }
                out.follow = data[4];
                out.stop_child = data[5];
                out.kill_child = data[6];
                out.child_extra = data[7];
                out.follow_rotation = data[8];
                out.direction_reference = data[9];
                out.direction = data[10];
                out.direction_extra = data[11];
                if (out.state_type != 12 || !count || count > 65536) {
                    failure = {"unsupported_layout", "Invalid particle child state or candidate count"};
                    return false;
                }
                ByteSpan rows;
                if (!graph.bytes(links, rows, failure)) {
                    return false;
                }
                for (std::size_t i = 0; i < count; ++i) {
                    std::uint64_t key;
                    if (!u64(rows, i * 16, key, failure)) {
                        return false;
                    }
                    key &= fastfile::zone::name_mask;
                    if (key && key != fastfile::zone::name_mask) {
                        children.push_back({links, i * 16, key});
                    }
                    out.children.push_back({key});
                }
                return true;
            }
            case 32:
                return curves(graph, module, 16, {&out.fade, 1}, failure);
            case 35:
            case 56:
                if (!(out.flags & (1ull << 27))) {
                    failure = {"unsupported_layout", "Particle module requires a compiled quad"};
                    return false;
                }
                return true;
            case 33: {
                if (out.flags & (1ull << 27)) {
                    return true;
                }
                if (!floats(data, 48, out.birth.box_low, failure) || !floats(data, 64, out.birth.box_high, failure)) {
                    return false;
                }
                // ADA21F2、ADA2DC6。外部边界、动态曲线、替代种子及额外旋转各有独立分支。
                if (out.transform_offset || (out.birth.shape_mode & 0xffffu) != 63u || data[88] ||
                    (out.state_flags & (1ull << 45))) {
                    failure = {"unsupported_layout", "Unsupported box bounds or sampling mode"};
                    return false;
                }
                return true;
            }
            case 34:
                return floats(data, 32, out.birth.center, failure) && f32(data, 52, out.birth.half_height, failure) &&
                    f32(data, 56, out.birth.inner_radius, failure) && f32(data, 60, out.birth.outer_radius, failure);
            case 38: {
                if (!floats(data, 32, out.birth.center, failure) || !f32(data, 48, out.birth.inner_radius, failure) ||
                    !f32(data, 52, out.birth.outer_radius, failure)) {
                    return false;
                }
                // COD26 ADA54AF..5545 只旋转中心向量，零向量在任意基下均不变。
                if (out.transform_offset && !(out.flags & (1ull << 27)) && out.birth.center != std::array<float, 3>{}) {
                    failure = {"unsupported_layout", "Particle shell requires a transformed center"};
                    return false;
                }
                return true;
            }
            case 53:
                if (out.flags & (1ull << 27)) {
                    return true;
                }
                return u32(data, 0, out.forces.drag_flags, failure) &&
                    curves(graph, module, 8, out.forces.drag_curves, failure) &&
                    floats(data, 16, out.forces.drag_scale, failure);
            case 55:
                if (out.flags & (1ull << 27)) {
                    return true;
                }
                return floats(data, 4, out.forces.gravity_scale, failure);
            case 63:
                return u32(data, 0, out.distance_flags, failure) && f32(data, 4, out.distance_range, failure) &&
                    curves(graph, module, 24, out.distance_curves, failure) &&
                    floats(data, 32, out.distance_scale, failure);
            case 65:
                if (out.flags & (1ull << 27)) {
                    return true;
                }
                return u32(data, 0, out.size_flags, failure) && u32(data, 4, out.size_mode, failure) &&
                    floats(data, 16, out.size_scale, failure) && curves(graph, module, 8, out.size_curves, failure);
            case 71:
                if (out.flags & (1ull << 27)) {
                    return true;
                }
                return u32(data, 0, out.motion_mode, failure) && floats(data, 16, out.motion_scale, failure) &&
                    curves(graph, module, 8, out.motion_curves, failure);
            default:
                failure = {"unsupported_layout", std::format("Unsupported particle module {}", tag)};
                return false;
            }
        }

        /// @brief 在组件边界内依次访问状态及三组模块，检查与执行沿用同一寻址。
        bool visit_states(const PackageGraph &graph,
            View component,
            std::uint32_t count_states,
            const auto &state_header,
            const auto &visit,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (!count_states) {
                return true;
            }
            View states;
            if (!child(graph, component, 8, std::size_t(count_states) * 32, states, failure)) {
                return false;
            }
            for (std::uint32_t state = 0; state < count_states; ++state) {
                View group, phases;
                ByteSpan group_bytes, phase_bytes;
                std::uint32_t type;
                std::uint64_t flags;
                if (!graph.subview(states, std::size_t(state) * 32, 32, group, failure) ||
                    !graph.bytes(group, group_bytes, failure) || !u32(group_bytes, 8, type, failure) ||
                    !u64(group_bytes, 16, flags, failure)) {
                    return false;
                }
                state_header(type, flags);
                if (!child(graph, group, 0, 48, phases, failure) || !graph.bytes(phases, phase_bytes, failure)) {
                    return false;
                }
                for (std::size_t i = 0; i < 3; ++i) {
                    std::uint32_t count;
                    if (!u32(phase_bytes, i * 16 + 8, count, failure)) {
                        return false;
                    }
                    if (!count) {
                        continue;
                    }
                    View wrappers;
                    ByteSpan tags;
                    if (!child(graph, phases, i * 16, std::size_t(count) * 32, wrappers, failure) ||
                        !graph.bytes(wrappers, tags, failure)) {
                        return false;
                    }
                    for (std::size_t j = 0; j < count; ++j) {
                        if (stop.stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        std::uint16_t tag;
                        std::optional<View> module;
                        if (!u16(tags, j * 32 + 18, tag, failure)) {
                            return false;
                        }
                        if (!graph.resolve(wrappers, j * 32, module, failure)) {
                            return false;
                        }
                        if (!module || !module->size) {
                            failure = {"input_missing", std::format("Particle module {} has no body", tag)};
                            return false;
                        }
                        ByteSpan body;
                        if (!graph.bytes(*module, body, failure)) {
                            return false;
                        }
                        if (!visit(state, static_cast<std::uint32_t>(i), tag, *module, body)) {
                            return false;
                        }
                    }
                }
            }
            return true;
        }

        std::string_view unsupported_reason(const EmitterDefinition &e) {
            if (e.state_type == 11 && e.space_mode != 0 && e.space_mode != 5) {
                return "unsupported oriented particle space";
            }
            if (e.space_mode != 0 &&
                ((e.plan.compiled && e.space_mode != 2) || (e.flags & (1ull << 47)) ||
                    (e.state_flags & (1ull << 26)))) {
                return "special particle space or offset";
            }
            if (!e.plan.compiled && e.space_mode == 2 &&
                (((e.birth.shape_mode >> 16) & 255u) > 2 ||
                    (e.transform_offset && e.direction_offset != std::array<float, 3>{}) ||
                    (e.state_flags & ((1ull << 45) | (1ull << 52))))) {
                return "unsupported particle birth axis or transform";
            }
            const bool angular = e.plan.has(0, 28u);
            if (angular &&
                ((e.state_type != 12 && e.state_type != 10) || !(e.state_flags & 0xf0u) || (e.state_flags & 0x10000u) ||
                    e.plan.has(0, 27u))) {
                return "unsupported three-axis rotation state";
            }
            const bool motion = !e.plan.compiled && e.plan.has(1, 71u);
            if (motion) {
                // 71 的普通年龄曲线覆盖运动列。额外时间源、相加和特殊参考基需要独立的更新分支。
                constexpr auto special =
                    2ull | (1ull << 20) | (1ull << 26) | (1ull << 34) | (1ull << 45) | (1ull << 52);
                if ((e.motion_mode & ~0xb0u) || (e.state_flags & special) || e.motion_curves[0].empty()) {
                    return "unsupported motion curve or basis";
                }
            }
            if (!e.plan.compiled && e.plan.has(0, 26u) && (e.state_flags & 0x300u)) {
                const auto expected = (e.motion_mode & 0x80u) ? 0x200u : 0x100u;
                if (!motion || !e.space_mode || (e.state_flags & 0x300u) != expected) {
                    return "special position or motion transform";
                }
            }
            if (e.state_type == 12) {
                // 29 号 +7、+9 只在方向 3..5 分流，方向 2 不消费这两个字节。
                if (e.children.empty() || e.plan.compiled || e.follow > 1 ||
                    (e.direction >= 3 && (e.child_extra || e.direction_reference)) || e.direction_extra ||
                    e.direction > 5 || (!e.stop_child && !e.kill_child && (e.flags & (1ull << 47)))) {
                    return "child options or orientation";
                }
            } else if (e.state_type == 10) {
                constexpr auto special =
                    2ull | (1ull << 10) | (1ull << 26) | (1ull << 34) | (1ull << 45) | (1ull << 47) | (1ull << 52);
                if (e.plan.compiled || !e.plan.has(0, 20) || (e.state_flags & special) ||
                    (e.space_mode != 0 && e.space_mode != 5) || (e.state_flags & 0xf0u) != (angular ? 0x80u : 0u)) {
                    return "special model simulation or orientation";
                }
            } else if (e.projects_mark()) {
                if (e.plan.compiled || !e.plan.has(0, 4) ||
                    !std::ranges::any_of(e.marks, &iw_fastfile::ImpactMaterial::bound)) {
                    return "no supported impact projection";
                }
            } else if (!e.draws_quad() || e.quad.materials.empty() || e.quad.materials.size() > 65536) {
                return "state type or material candidates";
            } else if (e.plan.compiled) {
                const auto &q = e.compiled;
                const bool box = (q.shape_flags & 512u) != 0;
                const auto shape = [&](unsigned tag) {
                    return e.plan.has(0, tag);
                };
                if (shape(33) != box || shape(33) + shape(35) + shape(38) != 1 || shape(34) ||
                    (q.shape_flags & 1024u) || (q.flags & 4u)) {
                    return "compiled birth shape or local space";
                }
                if ((q.flags & 3u) == 2u || !(q.lifetime[0] > 0 && q.lifetime[0] + q.lifetime[1] > 0) ||
                    q.weight_rate < 0 || (e.plan.has(1, 56u) && q.intensity.values.empty()) ||
                    (e.plan.has(1, 53u) && q.drag.values.empty())) {
                    return "compiled lifetime, motion weight or scalar input";
                }
                if (std::isnan(q.field_limit) || q.field_limit < 0 || e.distance_flags ||
                    !std::isfinite(e.distance_range) || (e.plan.has(1, 63u) && e.distance_range <= 0) ||
                    (e.plan.has(1, 51u) && q.emission.values.empty())) {
                    return "compiled curves, shape or distance";
                }
            } else if (e.state_flags & (1ull << 34)) {
                return "ordinary emitter with field";
            }
            if (!e.plan.compiled && e.plan.has(1, 63u)) {
                if ((!e.draws_quad() && !e.draws_model()) || !(e.state_flags & (1ull << 33)) ||
                    (e.distance_flags & ~0x10u) || !std::isfinite(e.distance_range) || e.distance_range <= 0 ||
                    e.distance_curves[0].empty() || ((e.distance_flags & 0x10u) && e.distance_curves[1].empty())) {
                    return "unsupported distance size curve";
                }
            }
            if (!e.plan.compiled && e.plan.has(1, 53u) &&
                (e.forces.drag_curves[0].empty() || ((e.forces.drag_flags & 16u) && e.forces.drag_curves[1].empty()))) {
                return "missing drag curve";
            }
            // 位 49 改变 CPU 的速度合并，编译路径从独立运动通道取值。
            if ((e.state_flags & 8u) || (!e.plan.compiled && (e.state_flags & (1ull << 49)))) {
                return "state or component flags";
            }
            const auto nonnegative = [](float value) {
                return std::isfinite(value) && value >= 0;
            };
            if (e.emits_by_distance()) {
                if (e.plan.compiled || (e.flags & 2u)) {
                    return "compiled or burst distance emission";
                }
                // COD26 AD50E28–E83。仅开放普通系统基，视图相关位与专用覆盖分开核对。
                constexpr auto special_basis = (1ull << 26) | (1ull << 52) | (1ull << 45) | 2ull;
                if ((e.flags & ((1ull << 47) | (1ull << 31))) || (e.state_flags & special_basis)) {
                    return "special distance emission basis or control";
                }
                if (!std::ranges::all_of(e.distance_rate, nonnegative) || !std::ranges::all_of(e.delay, nonnegative)) {
                    return "invalid distance rate or delay";
                }
            }
            if ((e.flags & 2u) && (e.burst[0] < 0 || e.burst[1] <= 0 || e.burst[1] < e.burst[0])) {
                return "unsupported initial batch";
            }
            if (e.plan.has(0, 33u) && (e.plan.has(0, 34u) || e.plan.has(0, 38u))) {
                return "unsupported box shape combination";
            }
            if (!e.plan.compiled && e.plan.has(0, 38u)) {
                const auto mode = e.birth.shape_mode & 0xffffu;
                if ((mode != 0x3fu && mode != 0x13fu) || e.plan.has(0, 34u) || !std::isfinite(e.birth.inner_radius) ||
                    !std::isfinite(e.birth.outer_radius) || e.birth.inner_radius < 0 ||
                    e.birth.outer_radius < e.birth.inner_radius || (e.state_flags & (1ull << 45))) {
                    return "unsupported shell shape or scaling";
                }
            }
            if (!std::ranges::all_of(e.period, nonnegative) || !std::ranges::all_of(e.start_delay, nonnegative)) {
                return "invalid emission timing";
            }
            if (!e.capacity || e.capacity > 65536 || (e.birth.initial_mode & ~0x101u) != 0) {
                return "capacity or initial mode";
            }
            // 圆柱的轴掩码和分流位只占 +4、+5，相邻两字节不参与此判断。
            // 34 的 +5 bit0 与 38 相同，取外半径。其余位仍需要独立的原生采样分支。
            if (e.plan.has(0, 34u) && (e.birth.shape_mode & 0xfeffu) != 63u) {
                return "cylinder axis mask";
            }
            if ((e.motion_mode & 0x400) || e.size_mode > 1) {
                return "motion or size mode";
            }
            if (!std::ranges::all_of(e.lifetime,
                    [](float v) {
                return v > 0 && std::isfinite(v);
            }) ||
                !std::ranges::all_of(e.rate, nonnegative)) {
                return "invalid lifetime or rate";
            }
            return {};
        }
        /// @brief 只为已解码的单状态生成操作。bit9 限制普通更新回调，不抹掉专门积分输入。
        void prepare_plan(EmitterDefinition &e) {
            auto &plan = e.plan;
            using Shape = iw_fastfile::ParticlePlan::Shape;
            using iw_fastfile::ParticleForce;
            plan.angular = plan.has(0, 28);
            plan.option19 = plan.has(0, 19);
            if (plan.has(0, 33)) {
                plan.shape = Shape::box;
            } else if (plan.has(0, 38)) {
                plan.shape = Shape::shell;
            } else if (plan.has(0, 34)) {
                plan.shape = Shape::cylinder;
            } else if (plan.has(0, 35)) {
                plan.shape = Shape::ellipsoid;
            }
            plan.rejection = unsupported_reason(e);
            if (!plan.rejection.empty() || plan.compiled) {
                return;
            }
            for (const auto &op : plan.groups[1]) {
                if (op.tag == 71) {
                    if (op.flags & 0x200u) {
                        plan.rejection = "motion curve without ordinary callback";
                        return;
                    }
                    plan.velocity_curve = true;
                }
            }
            const bool gravity_first = e.state_flags & (1ull << 58);
            if (gravity_first && plan.has(1, 55)) {
                plan.forces.push_back(ParticleForce::gravity);
            }
            if (plan.has(1, 53)) {
                plan.forces.push_back(ParticleForce::drag);
            }
            if (!gravity_first && plan.has(1, 55)) {
                plan.forces.push_back(ParticleForce::gravity);
            }
        }

        bool update_tag(std::uint16_t tag) {
            return tag == 48 || tag == 51 || tag == 53 || tag == 55 || tag == 56 || tag == 63 || tag == 65 ||
                tag == 69 || tag == 71;
        }

        /// @brief 原始报告和执行读取共用阶段、重复及主体标志解释。
        bool append_module(EmitterDefinition &e, unsigned phase, std::uint16_t tag, ByteSpan body) {
            if (phase != (update_tag(tag) ? 1u : 0u) || e.plan.has(phase, tag)) {
                return false;
            }
            std::uint32_t flags = 0;
            std::memcpy(&flags, body.data(), std::min(body.size(), sizeof(flags)));
            e.plan.groups[phase].push_back({tag, flags});
            return true;
        }

        /// @brief 无 1 号出生模块时，普通四边形必须独立生成位置、颜色、两轴尺寸与速度。
        bool has_independent_birth_inputs(const EmitterDefinition &out) {
            if (out.state_type || (out.flags & (1ull << 27)) || !out.plan.has(0, 38u) || out.tint.channels.empty() ||
                out.size_mode != 1 || out.size_curves[0].empty() || out.size_curves[1].empty() ||
                ((out.size_flags & 16u) && (out.size_curves[3].empty() || out.size_curves[4].empty()))) {
                return false;
            }
            if (!out.plan.has(1, 71u)) {
                return (out.flags & 2u) && out.birth.inner_radius == 0 && out.birth.outer_radius == 0;
            }
            // 71 的普通覆盖路径在年龄零写入速度。需要累加旧值或外部时间源的路径另行核对。
            const auto axes = (out.motion_mode & 0x10u) ? 6u : 3u;
            const auto starts_at_birth = [](const auto &curve) {
                return !curve.empty() && curve.front().time == 0;
            };
            return !(out.motion_mode & ~0xb0u) &&
                std::ranges::all_of(std::span(out.motion_curves).first(axes), starts_at_birth);
        }

        /// @brief 在任何模块解码前确定状态输出。原始检查允许多个状态，每个状态重新开始。
        void begin_state(EmitterDefinition &out, std::uint32_t type, std::uint64_t flags) {
            out.state_type = type;
            using iw_fastfile::ParticleOutput;
            out.plan.compiled = (out.flags & (1ull << 27)) != 0;
            switch (type) {
            case 0:
                out.plan.output = ParticleOutput::billboard;
                break;
            case 2:
                out.plan.output = ParticleOutput::impact_mark;
                break;
            case 10:
                out.plan.output = ParticleOutput::model;
                break;
            case 11:
                out.plan.output = ParticleOutput::oriented;
                break;
            case 12:
                out.plan.output = ParticleOutput::controller;
                break;
            case 13:
                out.plan.output = ParticleOutput::streak;
                break;
            }
            out.state_flags = flags;
        }

        bool read_emitter(const PackageGraph &graph,
            View component,
            EmitterDefinition &out,
            std::vector<EffectReference> &children,
            std::vector<View> &candidates,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            ByteSpan data;
            std::uint32_t groups;
            if (!graph.bytes(component, data, failure) || !u32(data, 24, groups, failure)) {
                return false;
            }
            if (groups != 1) {
                failure = {"unsupported_layout", std::format("Particle component needs {} states", groups)};
                return false;
            }
            if (!floats(data, 16, out.rate, failure) || !u32(data, 28, out.capacity, failure) ||
                !floats(data, 32, out.lifetime, failure) || !floats(data, 40, out.delay, failure) ||
                !floats(data, 48, out.distance_squared, failure) || !u32(data, 56, out.seed, failure) ||
                !u64(data, 64, out.flags, failure)) {
                return false;
            }
            View settings;
            if (!child(graph, component, 0, 112, settings, failure) || !graph.bytes(settings, data, failure)) {
                return false;
            }
            std::uint32_t low, high;
            if (!u32(data, 0, low, failure) || !u32(data, 4, high, failure) || !floats(data, 8, out.period, failure) ||
                !floats(data, 16, out.start_delay, failure) || !f32(data, 24, out.fade_start, failure) ||
                !floats(data, 64, out.distance_rate, failure) || !u64(data, 80, out.plan.column_mask, failure)) {
                return false;
            }
            out.burst = {std::bit_cast<std::int32_t>(low), std::bit_cast<std::int32_t>(high)};
            MaterialRows pending;
            if (!visit_states(graph, component, groups, [&](auto type, auto flags) {
                begin_state(out, type, flags);
            }, [&](auto, auto i, auto tag, View module, ByteSpan body) {
                if (body.front() & 1) {
                    return true;
                }
                if (!append_module(out, i, tag, body)) {
                    failure = {"unsupported_layout", std::format("Unsupported particle module {} in phase {}", tag, i)};
                    return false;
                }
                if (!read_module(graph, module, body, tag, out, children, pending, failure)) {
                    return false;
                }
                return true;
            }, failure, stop)) {
                return false;
            }
            if (out.state_type == 11 && !out.plan.has(0, 22u)) {
                failure = {"input_missing", "Oriented particle has no rotation module"};
                return false;
            }
            if ((out.state_type == 13 && !out.plan.has(0, 41u)) ||
                (out.state_type == 12 ? out.children.empty() : !pending.count) ||
                ((out.flags & (1ull << 27)) && !out.plan.has(0, 7u))) {
                failure = {"unsupported_layout", "Particle component has no material, child or compiled input"};
                return false;
            }
            if (!out.plan.has(0, 1u) && !has_independent_birth_inputs(out)) {
                failure = {"unsupported_layout", "Incomplete particle birth position, colour, size or velocity"};
                return false;
            }
            if (out.state_type == 10 && !out.plan.has(0, 20)) {
                failure = {"unsupported_layout", "Missing particle model table"};
                return false;
            }
            // 未通过全部模块检查的组件不会消耗材质，避免为它加载外部包。
            for (std::size_t i = 0; i < pending.count; ++i) {
                std::optional<View> candidate;
                if (!graph.asset_field(pending.rows, i * 16, out.state_type == 10 ? 8 : 10, candidate, failure)) {
                    if (out.state_type == 10) {
                        failure.message =
                            failure.message + std::format(" [candidate={}, owner={}]", i, pending.rows.owner);
                    }
                    return false;
                }
                if (!candidate) {
                    failure = {"input_missing", "Particle asset candidate is absent"};
                    return false;
                }
                candidates.push_back(*candidate);
            }
            return true;
        }
    }

    bool MaterialReader::impact_material(
        View wrapper, iw_fastfile::ImpactMaterial &out, diagnostics::Failure &failure) {
        const MaterialLayouts *layouts;
        fastfile::ByteSpan header;
        if (!material_layouts(graph, wrapper, layouts, failure) || !graph.bytes(wrapper, header, failure)) {
            return false;
        }
        const auto *root = layouts->for_size(wrapper.size);
        std::optional<View> material;
        if (!root ||
            fastfile::zone::decode<std::uint64_t>(header.subspan(root->at("technique_discriminator"), 8)) !=
                layouts->decal_discriminator) {
            failure = {"unsupported_layout", "Impact requires volume material"};
            return false;
        }
        if (!graph.asset_field(wrapper, root->at("technique"), 125, material, failure)) {
            return false;
        }
        if (!material) {
            failure = {"missing_dependency", "Missing impact volume material"};
            return false;
        }
        const auto *profile = graph.model_layouts(*material, failure);
        if (!profile || !graph.bytes(*material, header, failure)) {
            return false;
        }
        const auto *layout = profile->features.root_for_extent(125, material->size);
        if (!layout || header.size() < 88) {
            failure = {"unsupported_layout", "Unknown volume material layout"};
            return false;
        }
        iw_fastfile::ImpactMaterial decoded;
        decoded.key = fastfile::zone::decode<std::uint64_t>(header.first(8)) & fastfile::zone::name_mask;
        decoded.flags = fastfile::zone::decode<std::uint32_t>(header.subspan(layout->wire.at("projection_flags"), 4));
        if (!(decoded.flags & 12u)) {
            failure = {"unsupported_layout", "Impact volume has no supported surface channels"};
            return false;
        }
        for (unsigned i = 0; i < 4; ++i) {
            decoded.tint[i] = float(header[84 + i]) / 255.f;
            if ((i == 1 && !(decoded.flags & 8)) || ((i == 0 || i == 3) && !(decoded.flags & 4))) {
                continue;
            }
            std::optional<View> texture;
            if (!graph.asset_field(*material, 8 + i * 8, 14, texture, failure, true)) {
                return false;
            }
            if (!texture) {
                failure = {"missing_dependency", "Missing impact projection texture"};
                return false;
            }
            if (i < 2) {
                fastfile::ByteSpan metadata;
                if (!graph.bytes(*texture, metadata, failure)) {
                    return false;
                }
                // 与世界贴花相同的 64 B 图像头，颜色 A 与表面 R 各有独立区间。
                if (metadata.size() == 64) {
                    decoded.ranges[2 * i] = float(metadata[28]) / 255.f;
                    decoded.ranges[2 * i + 1] = float(metadata[29]) / 255.f;
                    if (i == 1) {
                        decoded.normal_strength = float(metadata[30]) / 255.f;
                    }
                }
            }
            if (!image(*texture, decoded.images[i], failure)) {
                return false;
            }
        }
        for (auto index : decoded.images) {
            if (index != UINT32_MAX) {
                effect_image_indices.insert(index);
            }
        }
        out = decoded;
        return true;
    }

    bool MaterialReader::quad_material(
        std::uint32_t index, iw_fastfile::QuadMaterial &out, diagnostics::Failure &failure) const {
        const auto &source = result.materials.at(index);
        material_evidence::MaterialSnapshot raw;
        if (!material_evidence::read(source.payload, raw, failure)) {
            return false;
        }
        if (!raw.gpu_layout || raw.gpu_layout->matches_header != true || raw.gpu_layout->layer_count != 1) {
            failure = {"unsupported_layout", "Quad requires a verified single layer"};
            return false;
        }
        iw_fastfile::QuadMaterial selected;
        selected.index = index;
        MaterialError issue;
        for (const auto request : {8u, 9u, 14u, 16u}) {
            const material_evidence::Technique *technique = nullptr;
            if (require_material_pass(raw, request, technique, issue) && technique->shaders.size() >= 2 &&
                technique->shaders[0] && technique->shaders[1] && technique->shaders[0]->stage == "vs" &&
                technique->shaders[1]->stage == "ps") {
                selected.requests |= 1u << request;
            }
        }
        if (!(selected.requests & (1u << 9))) {
            failure = {"unsupported_layout",
                std::format("Quad material {} lacks verified colour request 9", source.logical_key)};
            return false;
        }
        const auto packet = MaterialPacket::program_inputs(raw, result.images.size());
        const auto &layout = *raw.gpu_layout;
        const auto declared = [&](unsigned resource) {
            return std::ranges::any_of(layout.binding_offsets, [&](const auto &field) {
                return field.kind == "texture" && field.resource == resource &&
                    field.offset >= layout.first_layer_offset &&
                    field.offset - layout.first_layer_offset < layout.layer_stride;
            });
        };
        const auto prefix = [&](std::string_view kind, unsigned resource) {
            return std::ranges::any_of(layout.binding_offsets, [&](const auto &field) {
                return field.kind == kind && field.resource == resource && field.offset < layout.first_layer_offset;
            });
        };
        const auto operand_failure = [&](std::string_view section, char kind, std::uint8_t resource) {
            failure = material_failure(issue);
            failure.message = std::format("request 9 {} {}{}: ", section, kind, resource) + failure.message;
            return false;
        };
        const auto texture = [&](std::uint8_t resource, std::uint32_t &image) {
            return packet.scoped_texture(resource, 0u, image, issue) || operand_failure("layer 0", 'R', resource);
        };
        const bool has_atlas = prefix("constant", 27) || prefix("constant", 28);
        const bool displacement = prefix("texture", 41) && !declared(71) && !declared(73);
        const auto read_vector = [&](std::uint8_t resource, std::array<float, 4> &values) {
            fastfile::ByteSpan bytes;
            if (!packet.scoped_constant(resource, {}, bytes, issue)) {
                return operand_failure("prefix", 'C', resource);
            }
            return floats(bytes, 0, values, failure);
        };
        if (displacement) {
            selected.rotate_uv = prefix("constant", 4);
            if (layout.binding_offsets.size() != 4u + 2u * has_atlas + selected.rotate_uv || !prefix("constant", 55) ||
                !prefix("constant", 56) || !prefix("constant", 57) || (has_atlas && selected.rotate_uv)) {
                failure = {"unsupported_layout", "Unverified R41 coordinate layout"};
                return false;
            }
            if (selected.rotate_uv && !read_vector(4, selected.uv_motion)) {
                return false;
            }
        } else if ((!declared(71) && !declared(73)) || (declared(72) && !declared(71)) || !prefix("constant", 8)) {
            failure = {"unsupported_layout", "Request 9 requires a base or emission layer and C8"};
            return false;
        }
        if (has_atlas) {
            fastfile::ByteSpan atlas, indices;
            if (!packet.scoped_constant(27, {}, atlas, issue)) {
                return operand_failure("prefix", 'C', 27);
            }
            if (!packet.scoped_constant(28, {}, indices, issue)) {
                return operand_failure("prefix", 'C', 28);
            }
            std::uint32_t mask, shift;
            float columns, rows;
            if (!geometry::f32(atlas, 0, columns, failure) || !geometry::f32(atlas, 4, rows, failure) ||
                !geometry::u32(indices, 0, selected.frames, failure) || !geometry::u32(indices, 4, mask, failure) ||
                !geometry::u32(indices, 8, shift, failure)) {
                return false;
            }
            if (shift > 15 || columns != float(1u << shift) || mask != (1u << shift) - 1 ||
                !(rows >= 1 && rows <= 65536 && std::floor(rows) == rows) || !selected.frames ||
                selected.frames > columns * rows) {
                failure = {"unsupported_layout",
                    std::format("Inconsistent quad atlas {} x {}, frames {}, mask {}, shift {}",
                        columns,
                        rows,
                        selected.frames,
                        mask,
                        shift)};
                return false;
            }
            selected.columns = 1u << shift;
            selected.rows = static_cast<std::uint32_t>(rows);
        }
        if (displacement) {
            if (!read_vector(55, selected.offset_scale)) {
                return false;
            }
            if (!packet.scoped_texture(41, {}, selected.displacement, issue)) {
                return operand_failure("prefix", 'R', 41);
            }
            // 只对已确认的偏移布局核对双路径，不能由普通颜色请求推断偏移能力。
            for (const auto request : {9u, 16u}) {
                if (!(selected.requests & (1u << request))) {
                    continue;
                }
                const material_evidence::Technique *technique = nullptr;
                NativePassState state;
                if (!require_material_pass(raw, request, technique, issue) ||
                    !material_pass_state(*technique, state, issue) ||
                    state.blend != (request == 16 ? "additive" : "premultiplied") || state.depth_write) {
                    failure = {"unsupported_layout", std::format("Unverified R41 request {} output", request)};
                    return false;
                }
            }
            out = selected;
            return true;
        }
        fastfile::ByteSpan options;
        std::uint32_t flags;
        if (!packet.scoped_constant(8, {}, options, issue)) {
            return operand_failure("prefix", 'C', 8);
        }
        if (!geometry::u32(options, 0, flags, failure)) {
            return false;
        }
        selected.weighted_frames = has_atlas && declared(74) && (flags & (1u << 31));
        selected.rgb_normal = declared(72) && !declared(74);
        // 原生 C8 位 28 将发光预曝光乘回其倒数。本管线写线性 HDR，预曝光为 1。
        const auto auxiliary = [&](std::uint8_t resource, std::uint32_t &image) {
            return !prefix("texture", resource) || packet.scoped_texture(resource, {}, image, issue) ||
                operand_failure("prefix", 'R', resource);
        };
        if ((declared(71) && !texture(71, selected.color)) || (declared(72) && !texture(72, selected.normal)) ||
            (declared(73) && !texture(73, selected.emission)) || (declared(74) && !texture(74, selected.coverage)) ||
            (declared(77) && !texture(77, selected.modulation)) || !auxiliary(25, selected.color_ramp) ||
            !auxiliary(26, selected.emission_ramp) || !auxiliary(0, selected.distortion) ||
            !auxiliary(27, selected.detail_mask) || !auxiliary(1, selected.flow) || !auxiliary(2, selected.flow_mask)) {
            return false;
        }
        selected.depth_response = prefix("texture", 68);
        selected.extra_lighting = declared(83) || declared(86);
        const bool flow = selected.flow != UINT32_MAX;
        if (flow != (selected.flow_mask != UINT32_MAX) ||
            unsigned(flow) + unsigned(selected.distortion != UINT32_MAX) +
                    unsigned(selected.detail_mask != UINT32_MAX) >
                1 ||
            (flow && (has_atlas || declared(71) || !declared(73)))) {
            failure = {"unsupported_layout", "Unverified request 9 coordinate combination"};
            return false;
        }
        if ((selected.distortion != UINT32_MAX && !read_vector(25, selected.uv_motion)) ||
            (selected.detail_mask != UINT32_MAX && prefix("constant", 29) && !read_vector(29, selected.uv_motion)) ||
            (flow && !read_vector(24, selected.uv_motion))) {
            return false;
        }
        if (flow && !(selected.uv_motion[1] > 0)) {
            failure = {"unsupported_layout", "Invalid quad flow period"};
            return false;
        }
        // 特殊视图的 R4/R5 不进入普通颜色。其余未知前缀不得静默丢弃。
        for (const auto &field : layout.binding_offsets) {
            if (field.kind != "texture") {
                continue;
            }
            const auto id = field.resource;
            const bool known = field.offset < layout.first_layer_offset
                ? id == 0 || id == 1 || id == 2 || id == 4 || id == 5 || id == 25 || id == 26 || id == 27 || id == 41 ||
                    id == 68
                : id == 71 || id == 72 || id == 73 || id == 74 || id == 77 || id == 83 || id == 86;
            if (!known) {
                failure = {"unsupported_layout", std::format("Unsupported request 9 texture R{}", id)};
                return false;
            }
        }
        constexpr std::array<std::uint8_t, 4> resources{86, 87, 88, 92};
        for (std::size_t i = 0; i < resources.size(); ++i) {
            fastfile::ByteSpan bytes;
            if (!packet.scoped_constant(resources[i], 0u, bytes, issue)) {
                return operand_failure("layer 0", 'C', resources[i]);
            }
            for (std::size_t j = 0; j < 4; ++j) {
                if (!geometry::u32(bytes, j * 4, selected.layer[i][j], failure)) {
                    return false;
                }
            }
        }
        out = selected;
        return true;
    }

    void MaterialReader::request_quad_images(const iw_fastfile::QuadMaterial &material) {
        for (const auto image : material.images()) {
            if (image != UINT32_MAX) {
                effect_image_indices.insert(image);
            }
        }
    }

    namespace {
        bool components_of(const PackageGraph &graph,
            View root,
            std::uint64_t key,
            View &components,
            std::uint32_t &count,
            diagnostics::Failure &failure) {
            if (root.size != 128) {
                failure = {
                    "unsupported_layout", std::format("Particle system {:016x} requires a verified FF25 header", key)};
                return false;
            }
            ByteSpan header;
            std::uint64_t actual;

            if (!graph.bytes(root, header, failure) || !u64(header, 0, actual, failure) ||
                !u32(header, 20, count, failure)) {
                return false;
            }
            if ((actual & fastfile::zone::name_mask) != key) {
                failure = {"invalid_content", std::format("Particle system {:016x} does not match its reference", key)};
                return false;
            }
            if (!count) {
                return true;
            }
            if (!child(graph, root, 8, std::size_t(count) * 112, components, failure)) {
                return false;
            }
            return true;
        }

        bool inspect_component(const PackageGraph &graph,
            View component,
            asset::ParticleComponentRecord &report,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            ByteSpan bytes;
            EmitterDefinition emitter;
            std::uint32_t capacity;
            std::uint64_t component_flags;
            if (!graph.bytes(component, bytes, failure) || !u32(bytes, 24, report.states, failure) ||
                !u32(bytes, 28, capacity, failure) || !u64(bytes, 64, component_flags, failure)) {
                return false;
            }
            if (report.states != 1) {
                report.issues.push_back("state_count:" + std::to_string(report.states));
            }
            return visit_states(graph, component, report.states, [&](auto type, auto flags) {
                report.state_types.push_back(type);
                // 检查多状态时不能沿用上一个状态的曲线、候选和输出类型。
                emitter = {};
                emitter.capacity = capacity;
                emitter.flags = component_flags;
                begin_state(emitter, type, flags);
            }, [&](auto state, auto phase, auto tag, View module, ByteSpan body) {
                auto &item = report.modules.emplace_back();
                item.state = state;
                item.phase = phase;
                item.tag = tag;
                item.enabled = !(body.front() & 1);
                if (tag == 4 || tag == 17 || tag == 20 || tag == 29) {
                    std::uint32_t count;
                    View rows;
                    if (!candidate_rows(graph, module, body, tag, rows, count, failure)) {
                        return false;
                    }
                    if (count) {
                        ByteSpan data;
                        if (!graph.bytes(rows, data, failure)) {
                            return false;
                        }
                        for (std::size_t j = 0; j < count; ++j) {
                            std::uint64_t key;
                            if (!u64(data, j * 16, key, failure)) {
                                return false;
                            }
                            item.candidates.push_back(std::format("{:016x}", key & fastfile::zone::name_mask));
                        }
                    }
                }
                if (tag == 4 && (body.size() == 48 || body.size() == 64)) {
                    const auto offset = body.size() - 36;
                    item.inputs = {
                        {"live_projection", body[offset] & 1u}, {"quality", body[offset + 2]}, {"flags", body[offset]}};
                    item.inputs["axis"] = body[offset + 1];
                    if (!(body[offset] & 1)) {
                        iw_fastfile::EmitterDefinition::BirthMark mark;
                        if (!birth_mark(body, mark, failure)) {
                            return false;
                        }
                        item.inputs["fade_in"] = mark.fade_in;
                        item.inputs["fade_out"] = mark.fade_out;
                        item.inputs["hold"] = mark.hold;
                        item.inputs["transition"] = mark.transition;
                        item.inputs["attenuation"] = mark.attenuation;
                        for (unsigned channel = 0; channel < 4; ++channel) {
                            item.inputs[std::format("terminal_bits_{}", channel)] =
                                std::bit_cast<std::uint32_t>(mark.terminal[channel]);
                        }
                    }
                }
                if (!*item.enabled) {
                    return true;
                }
                if (!append_module(emitter, phase, tag, body)) {
                    report.issues.push_back("phase_or_repeat:" + std::to_string(tag));
                } else if ((tag == 17 && !emitter.draws_model()) || tag == 29) {
                    if (item.candidates.empty() ||
                        (tag == 29 && (emitter.state_type != 12 || item.candidates.size() > 65536))) {
                        report.issues.push_back("candidate_layout:" + std::to_string(tag));
                    }
                } else {
                    std::vector<EffectReference> children;
                    MaterialRows materials;
                    diagnostics::Failure issue;
                    if (!read_module(graph, module, body, tag, emitter, children, materials, issue, &item)) {
                        if (!asset::isolatable_content_error(issue.code)) {
                            failure = std::move(issue);
                            return false;
                        }
                        report.issues.push_back(
                            std::format("{}:{}:", issue.code, tag) + localization::render(issue.message, "en"));
                    }
                }
                return true;
            }, failure, stop);
        }
    }

    namespace {
        bool append_component(const PackageGraph &graph,
            View component,
            std::vector<asset::ParticleComponentRecord> &records,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            auto &entry = records.emplace_back();
            diagnostics::Failure issue;
            if (inspect_component(graph, component, entry, issue, stop)) {
                return true;
            }
            if (!asset::isolatable_content_error(issue.code)) {
                failure = std::move(issue);
                return false;
            }
            entry.issues.push_back("incomplete:" + issue.code + ":" + localization::render(issue.message, "en"));
            return true;
        }

        /// @brief 沿目录定位一次核验根，返回的视图只在包图存活期间借用。
        bool particle_root(fastfile::PackageRequest &request,
            const asset::AssetRef &ref,
            std::shared_ptr<const PackageGraph> &graph,
            EffectReference &root,
            diagnostics::Failure &failure) {
            catalog_detail::Occurrence target;
            if (!catalog_detail::occurrence(ref, target, failure)) {
                return false;
            }
            if (target.type != 0xb10e2d1eu) {
                failure = {"unsupported_asset", "Expected a particle system occurrence"};
                return false;
            }
            const fastfile::zone::Scope scope{
                .mode = fastfile::zone::Scope::Mode::through, .type_hash = target.type, .isolate_failures = true};

            // 原生准备按物理输入、区域和目录视图复用，发生项仍逐条核验。
            if (!request.open(ref.source_path, scope, true, graph, failure, {}, target.region)) {
                return false;
            }
            const auto &zone = graph->zones().front();
            const auto &records = zone.session->records();
            if (zone.source.input_sha256 != ref.source_revision || target.ordinal >= records.size()) {
                failure = {"source_changed", "Particle source or ordinal changed"};
                return false;
            }
            const auto &record = records[target.ordinal];
            if (record.diagnostic) {
                failure = {record.diagnostic->code, record.diagnostic->message};
                return false;
            }
            if (record.type_hash != target.type || record.kind != 58 || !record.name_key ||
                (ref.native_key && ref.native_key != std::format("0x{:016x}", *record.name_key))) {
                failure = {"source_changed", "Particle occurrence differs from the catalog"};
                return false;
            }
            if (!record.header) {
                failure = {"input_missing", "Particle occurrence has no local definition"};
                return false;
            }
            root = {*record.header, std::nullopt, *record.name_key & fastfile::zone::name_mask};
            return true;
        }
    }

    /// @brief 独立文档在包图有效期间解析精确跳转目标。匿名内联记录仍可查看，禁止按名称键猜测。
    struct ParticleInspection {
        const PackageGraph &graph;
        const catalog::IReferences *references;
        asset::SourceScene &source;
        asset::ParticlePreview &preview;
        std::map<std::uint32_t, View> materials;

        bool link(View view, std::uint32_t kind, std::uint32_t type, std::string &id, diagnostics::Failure &failure) {
            if (!references) {
                return true;
            }
            std::optional<asset::AssetRef> ref;
            diagnostics::Failure issue;
            if (!catalog_detail::typed_record_ref(graph, view, kind, type, *references, ref, issue)) {
                if (issue.code == "source_changed" || issue.kind == diagnostics::FailureKind::cancelled) {
                    failure = std::move(issue);
                    return false;
                }
                return true;
            }
            if (ref) {
                id = ref->asset_id;
                if (!std::ranges::contains(source.dependencies, *ref)) {
                    source.dependencies.push_back(std::move(*ref));
                }
            }
            return true;
        }
    };

    bool particle_preview(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const fastfile::PackageLoader &packages,
        const catalog::IReferences *references,
        const material::IProgramInputsResolver &programs,
        CdnStore &cdn,
        const asset::SceneReadOptions &options,
        asset::GeometryPreviewSource &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        fastfile::PackageRequest request(
            packages, installation, references, stop, {}, fastfile::PackageRequest::DependencySelection::map_catalog);
        std::shared_ptr<const PackageGraph> graph;
        EffectReference root;
        if (!particle_root(request, ref, graph, root, failure)) {
            return false;
        }
        auto result = std::make_shared<asset::SourceScene>();
        const auto &zone = graph->zones().front();
        static_cast<asset::SourceReceipt &>(*result) = zone.source;
        catalog_detail::describe_geometry_origin(*result, installation, zone);
        result->asset = ref;
        result->map_scene = false;
        auto &scene = result->scene;
        scene.logical_key = std::format("{:016x}", root.key);
        scene.source_units_per_meter = 1.f / .0254f;
        scene.source_up_axis = asset::SourceUpAxis::positive_z;
        MaterialReader materials(*graph, stop, programs);
        std::vector<std::uint64_t> ids;
        auto preview = std::make_shared<asset::ParticlePreview>();
        ParticleInspection inspection{*graph, references, *result, *preview};
        std::optional<Streams> geometry;
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
        const ModelStreamReader stream =
            [&](std::uint64_t key, std::size_t size, fastfile::Bytes &bytes, diagnostics::Failure &issue) {
            if (!geometry) {
                Streams local;
                if (!Streams::open(installation, local, issue, stop)) {
                    return false;
                }
                geometry.emplace(std::move(local));
            }
            StreamData data;
            diagnostics::Failure local_issue;
            if (!geometry->read(key, size, data, local_issue, stop)) {
                if (local_issue.code != "missing_stream") {
                    issue = std::move(local_issue);
                    return false;
                }
                CdnData remote;
                if (!cdn.read(
                        installation.asset_root, *geometry, key, size, remote, issue, stop, options.stream_progress)) {
                    return false;
                }
                files.insert(files.end(), remote.leases.begin(), remote.leases.end());
                data = std::move(remote.data);
            }
            bytes = std::move(data.bytes);
            return true;
        };
        if (!read_particle_definitions(*graph,
                {&root, 1},
                root.key,
                materials,
                scene,
                stream,
                ids,
                failure,
                stop,
                nullptr,
                nullptr,
                &inspection)) {
            return false;
        }
        if (materials.effect_images().empty() && scene.models.empty()) {
            failure = {"unsupported_layout", "No drawable particle components or image bindings"};
            if (!scene.diagnostics.empty()) {
                failure = {scene.diagnostics.front().code, scene.diagnostics.front().message};
            }
            return false;
        }
        scene.effect_images.assign(materials.effect_images().begin(), materials.effect_images().end());
        asset::ProviderPayload start{"native", "ff.particle_root", 1};
        const std::array<std::uint64_t, 2> identity{root.key, ids.front()};
        start.bytes.resize(sizeof(identity));
        std::memcpy(start.bytes.data(), identity.data(), sizeof(identity));
        scene.effect_sources.push_back(std::move(start));
        ImageStreams streams(installation, cdn, options.image_options.mip, options.stream_progress, stop);
        const auto extract = [&](std::uint64_t key, std::size_t size, StreamData &data, diagnostics::Failure &issue) {
            return streams.read(key, size, data, issue);
        };
        MaterialError issue;
        if (!materials.acquire_images(extract, issue, options.image_options, false, options.read_progress)) {
            failure = material_failure(issue);
            return false;
        }
        if (!catalog_detail::bind_material_images(materials, *graph, references, *result, failure)) {
            return false;
        }
        result->particle_preview = std::move(preview);
        if (scene.models.empty()) {
            result->appearance = materials.take_native();
        } else {
            asset::AppearanceData appearance;
            if (!materials.prepare_vertices(scene.meshes, issue) ||
                !materials.take(appearance, issue, options.inspect_materials)) {
                failure = material_failure(issue);
                return false;
            }
            result->appearance = std::move(appearance);
        }
        for (auto index : scene.effect_images) {
            const auto &image = result->appearance->images.at(index);
            if (image.diagnostic) {
                failure = {image.diagnostic->code, image.diagnostic->message};
                return false;
            }
        }
        graph->append_equivalent_dependencies(result->dependencies);
        result->lease = graph->source_lease();
        if (geometry) {
            const auto local = geometry->leases();
            files.insert(files.end(), local.begin(), local.end());
            result->lease = fastfile::source_lease(std::move(files), geometry->bind_lease(result->lease));
        }
        if (!streams.bind(*result, failure) || !result->lease->verify(failure) || !scene.validate(failure)) {
            return false;
        }
        output = std::shared_ptr<const asset::SourceScene>(std::move(result));
        return true;
    }

    bool inspect_particle_components(const PackageGraph &graph,
        View owner,
        std::uint64_t key,
        asset::ParticleRecord &report,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        View components;
        std::uint32_t count;
        if (!components_of(graph, owner, key, components, count, failure)) {
            return false;
        }
        for (std::size_t i = 0; i < count; ++i) {
            View component;
            if (!graph.subview(components, i * 112, 112, component, failure)) {
                return false;
            }
            if (!append_component(graph, component, report.components, failure, stop)) {
                return false;
            }
        }
        return true;
    }

    bool inspect_particles(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const fastfile::PackageLoader &packages,
        const catalog::IReferences *references,
        const material::IProgramInputsResolver *programs,
        std::shared_ptr<const asset::SourceRecord> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        fastfile::PackageRequest request(packages,
            installation,
            references,
            stop,
            {},
            programs ? fastfile::PackageRequest::DependencySelection::map_catalog
                     : fastfile::PackageRequest::DependencySelection::unique);
        std::shared_ptr<const PackageGraph> graph;
        EffectReference root;
        if (!particle_root(request, ref, graph, root, failure)) {
            return false;
        }
        const auto &zone = graph->zones().front();
        const auto key = root.key;
        auto report = std::make_shared<asset::ParticleRecord>();
        if (!inspect_particle_components(*graph, root.owner, key, *report, failure, stop)) {
            return false;
        }
        if (programs && !report->components.empty()) {
            auto &dependencies = report->dependencies.emplace();
            MaterialReader materials(*graph, stop, *programs);
            asset::SceneGeometry scene;
            std::vector<std::uint64_t> ids;

            if (!read_particle_definitions(
                    *graph, {&root, 1}, key, materials, scene, {}, ids, failure, stop, nullptr, &dependencies)) {
                return false;
            }
            for (const auto &issue : scene.diagnostics) {
                dependencies.issues.push_back(issue.code + ":" + localization::render(issue.message, "en"));
            }
            const auto appearance = materials.take_native();
            for (const auto &material : appearance.materials) {
                dependencies.materials.push_back(material.logical_key);
            }
            for (const auto image : materials.effect_images()) {
                dependencies.images.push_back(appearance.images.at(image).description.logical_key);
            }
        }
        auto out = std::make_shared<asset::SourceRecord>();
        static_cast<asset::SourceReceipt &>(*out) = zone.source;
        graph->append_equivalent_dependencies(out->dependencies);
        out->lease = graph->source_lease();
        out->asset = ref;
        out->record.logical_key = std::format("{:016x}", key);
        out->particles = std::move(report);
        output = std::move(out);
        return true;
    }

    namespace {
        /// @brief 只隔离可定位到可选特效引用的内容缺口。取消、IO 和来源变化仍终止整次读取。
        bool optional_effect_gap(std::string_view code) {
            return asset::isolatable_content_error(code) || code == "ambiguous_dependency" ||
                code == "dependency_index_incomplete" || code == "dependency_visibility_unsupported_layout";
        }

        /// @brief 仅在一次包图读取期间按实际模型 View 共享。报告只核对子面声明，不读取顶点流。
        struct ParticleModels {
            const PackageGraph &graph;
            MaterialReader &materials;
            asset::SceneGeometry &scene;
            const ModelStreamReader &stream;
            std::stop_token stop;
            const SceneModelCoverage *target;
            std::map<View, std::uint32_t> resolved;

            bool bind(View view,
                std::uint64_t root,
                std::uint32_t component,
                std::size_t candidate,
                std::uint32_t &index,
                diagnostics::Failure &failure) {
                if (const auto it = resolved.find(view); it != resolved.end()) {
                    index = it->second;
                    return true;
                }
                std::vector<float> distances;
                asset::ModelGeometry declaration;
                if (!static_model_lod_distances(graph, view, distances, failure) ||
                    !read_model_material_declaration(graph, view, declaration, failure, stop)) {
                    return false;
                }
                if (distances.size() != declaration.lods.size() || distances.empty() ||
                    scene.models.size() >= UINT32_MAX ||
                    declaration.material_keys.size() > UINT32_MAX - scene.material_keys.size()) {
                    failure = {"invalid_content", "Invalid particle model LOD or material slots"};
                    return false;
                }
                const auto base = static_cast<std::uint32_t>(scene.material_keys.size());
                asset::SceneModel model;
                model.dynamic_instances = true;
                model.reference_vertical_fov_radians = static_model_reference_fov();
                std::vector<std::shared_ptr<const asset::MeshData>> staged;
                asset::GeometryCoverage proofs;
                std::uint32_t available = 0;
                for (std::uint32_t level = 0; level < distances.size(); ++level) {
                    auto &lod = model.lods.emplace_back();
                    lod.max_distance = distances[level];
                    if (!stream || !declaration.lods[level].surface_count) {
                        continue;
                    }
                    ModelUnits loaded;
                    auto &decoded = loaded.data;
                    diagnostics::Failure issue;
                    constexpr auto purpose = ModelAssemblyPurpose::static_reference;
                    const bool read = target
                        ? read_model_units(graph, view, level, stream, loaded, issue, stop, target->source, purpose)
                        : read_model(graph, view, level, stream, decoded, issue, stop, purpose);
                    if (!read) {
                        if (!optional_effect_gap(issue.code)) {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.diagnostics.push_back({issue.code,
                            std::format("Particle {:016x} component {} model {} LOD {} [owner={}]: ",
                                root,
                                component,
                                candidate,
                                level,
                                view.owner) +
                                issue.message});
                        continue;
                    }
                    if ((!decoded.meshes.empty() && decoded.material_keys.size() != declaration.material_keys.size()) ||
                        decoded.meshes.size() > UINT32_MAX - scene.meshes.size() - staged.size()) {
                        failure = {"invalid_content", "Particle model surface or slot count mismatch"};
                        return false;
                    }
                    if (target) {
                        append_model_coverage(proofs,
                            std::move(loaded.coverage),
                            std::format("particle:{:016x}/component:{}/model:{}", root, component, candidate),
                            base,
                            static_cast<std::uint32_t>(scene.meshes.size() + staged.size()));
                    }
                    if (decoded.meshes.empty()) {
                        continue;
                    }
                    available |= 1u << level;
                    for (auto &mesh : decoded.meshes) {
                        const auto slot = mesh.material_slot;
                        if (slot >= declaration.material_keys.size()) {
                            failure = {"invalid_content", "Particle model material slot out of range"};
                            return false;
                        }
                        declaration.material_keys[slot] = decoded.material_keys[slot];
                        lod.meshes.push_back(static_cast<std::uint32_t>(scene.meshes.size() + staged.size()));
                        staged.push_back(std::make_shared<const asset::MeshData>(std::move(mesh)));
                    }
                }
                if (stream && !available) {
                    failure = {"missing_dependency", "No resident particle model LOD"};
                    return false;
                }
                if (!materials.model(view, declaration, failure, !stream, base, available)) {
                    return false;
                }
                if (target) {
                    target->coverage.units.append_range(proofs.units | std::views::as_rvalue);
                }
                for (auto &mesh : staged) {
                    const auto slot = base + mesh->material_slot;
                    scene.meshes.share(std::move(mesh), slot);
                }
                scene.material_keys.insert(
                    scene.material_keys.end(), declaration.material_keys.begin(), declaration.material_keys.end());
                index = static_cast<std::uint32_t>(scene.models.size());
                scene.models.push_back(std::move(model));
                resolved.emplace(view, index);
                return true;
            }
        };

        bool read_particle_system(const fastfile::PackageGraph &graph,
            View root,
            std::uint64_t key,
            std::uint64_t table,
            std::vector<EffectReference> &children,
            ParticleModels &models,
            MaterialReader &materials,
            std::vector<asset::DataDiagnostic> &issues,
            iw_fastfile::ParticleDefinition &result,
            ParticleInspection *inspection,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            View components;
            std::uint32_t count;
            if (!components_of(graph, root, key, components, count, failure)) {
                return false;
            }
            if (!count) {
                failure = {"unsupported_layout", "Empty particle system"};
                return false;
            }
            iw_fastfile::ParticleDefinition system{table, key};
            bool any = false;
            for (std::uint32_t i = 0; i < count; ++i) {
                View component;
                EmitterDefinition emitter;
                emitter.index = i;
                std::vector<View> candidates;
                if (!graph.subview(components, std::size_t(i) * 112, 112, component, failure)) {
                    return false;
                }
                if (inspection &&
                    !append_component(graph, component, inspection->preview.systems.back().components, failure, stop)) {
                    return false;
                }
                std::vector<EffectReference> edges;
                diagnostics::Failure component_issue;
                if (!read_emitter(graph, component, emitter, edges, candidates, component_issue, stop)) {
                    if (!optional_effect_gap(component_issue.code)) {
                        failure = std::move(component_issue);
                        return false;
                    }
                    issues.push_back({component_issue.code,
                        std::format("Particle {:016x} component {}: ", key, i) + component_issue.message});
                    // 子实例按原始序号回查，失败位置不压缩，也不发布其已经读到的边。
                    auto &rejected = system.emitters.emplace_back();
                    rejected.index = i;
                    rejected.read_failure = localization::render(component_issue.message, "en");
                    continue;
                }
                if (emitter.state_type == 10) {
                    prepare_plan(emitter);
                    if (emitter.plan.rejection.empty()) {
                        for (const auto view : candidates) {
                            std::uint32_t index;
                            if (!models.bind(view, key, i, emitter.models.size(), index, component_issue)) {
                                if (!optional_effect_gap(component_issue.code)) {
                                    failure = std::move(component_issue);
                                    return false;
                                }
                                issues.push_back({component_issue.code,
                                    std::format(
                                        "Particle {:016x} component {} model {}: ", key, i, emitter.models.size()) +
                                        component_issue.message});
                                emitter.plan.rejection = "model dependency: " + component_issue.code;
                                break;
                            }
                            emitter.models.push_back(index);
                        }
                    }
                    if (inspection && !emitter.plan.rejection.empty()) {
                        inspection->preview.systems.back().components.back().issues.push_back(
                            "execution:" + emitter.plan.rejection);
                    }
                    any = true;
                    system.emitters.push_back(std::move(emitter));
                    continue;
                }
                any = true;
                children.insert(children.end(), edges.begin(), edges.end());
                for (std::size_t slot = 0; slot < candidates.size(); ++slot) {
                    const auto view = candidates[slot];
                    if (emitter.projects_mark()) {
                        diagnostics::Failure issue;
                        if (!materials.impact_material(view, emitter.marks.emplace_back(), issue)) {
                            if (!asset::isolatable_content_error(issue.code)) {
                                failure = std::move(issue);
                                return false;
                            }
                            issues.push_back({issue.code,
                                std::format("Impact {:016x} component {} candidate {}: ", key, i, slot) +
                                    issue.message});
                        }
                        continue;
                    }
                    std::uint32_t material;
                    if (!materials.material(view, material, failure)) {
                        return false;
                    }
                    if (inspection) {
                        inspection->materials.try_emplace(material, view);
                    }
                    emitter.quad.materials.push_back(material);
                    // 类型 12 保留 17 号声明与来源，实际四边形由 29 号关联的子定义准备。
                    if (!emitter.draws_quad()) {
                        continue;
                    }
                    auto found = std::ranges::find(system.materials, material, &iw_fastfile::QuadMaterial::index);
                    if (found == system.materials.end()) {
                        iw_fastfile::QuadMaterial binding;
                        diagnostics::Failure issue;
                        if (!materials.quad_material(material, binding, issue)) {
                            if (!asset::isolatable_content_error(issue.code) &&
                                issue.code != "material_contract_unsatisfied") {
                                failure = std::move(issue);
                                return false;
                            }
                            issues.push_back({issue.code,
                                std::format(
                                    "Effect {:016x} component {} candidate {} material {}: ", key, i, slot, material) +
                                    issue.message});
                            // 输入不完整时仍可独立检查模拟，不能提交缺图的候选。
                            binding.index = material;
                            system.materials.push_back(binding);
                            continue;
                        }
                        system.materials.push_back(binding);
                        found = std::prev(system.materials.end());
                    }
                    const auto &chosen = *found;
                    // 表面位 21 在反射与发光求和后改用实例 +192 的视图权重，不影响列 9 或纹理准入。
                    const bool view_weight = chosen.emission != UINT32_MAX && (emitter.quad.surface_flags & (1u << 21));
                    const bool projected = chosen.projected_detail(emitter);
                    if (chosen.depth_response || chosen.extra_lighting || view_weight || projected) {
                        issues.push_back({"unsupported_layout",
                            std::format(
                                "Effect {:016x} component {} candidate {} material {}: partial request 9{}{}{}{}",
                                key,
                                i,
                                slot,
                                material,
                                chosen.depth_response ? " R68 depth" : "",
                                chosen.extra_lighting ? " R83/R86 directional response" : "",
                                view_weight ? " instance view weight" : "",
                                projected ? " projected R27" : "")});
                    }
                    if (!chosen.accepts(emitter)) {
                        issues.push_back({"unsupported_layout",
                            std::format("Effect {:016x} component {} candidate {} material {}: request 9 "
                                        "unsupported surface controls",
                                key,
                                i,
                                slot,
                                material)});
                    }
                }
                prepare_plan(emitter);
                if (inspection && !emitter.plan.rejection.empty()) {
                    inspection->preview.systems.back().components.back().issues.push_back(
                        "execution:" + emitter.plan.rejection);
                }
                system.emitters.push_back(std::move(emitter));
            }
            if (!any) {
                failure = {"unsupported_layout", "No readable particle components"};
                return false;
            }
            for (const auto &binding : system.materials) {
                if (binding.requests) {
                    materials.request_quad_images(binding);
                }
            }
            result = std::move(system);
            return true;
        }
    }

    bool read_particle_definitions(const PackageGraph &graph,
        std::span<const EffectReference> roots,
        std::uint64_t table,
        MaterialReader &materials,
        asset::SceneGeometry &scene,
        const ModelStreamReader &stream,
        std::vector<std::uint64_t> &ids,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const SceneModelCoverage *target,
        asset::ParticleDependencies *report,
        ParticleInspection *inspection) {
        struct Definition {
            View view;
            std::uint64_t key, id;
        };
        ParticleModels models{graph, materials, scene, stream, stop, target};
        std::map<View, std::uint64_t> resolved;
        std::vector<Definition> pending;
        std::vector<iw_fastfile::ParticleDefinition> definitions;
        std::set<std::uint64_t> unsupported;
        std::uint64_t serial = 0;
        const auto resolve = [&](const EffectReference &ref, std::uint64_t &id) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::optional<View> view;
            diagnostics::Failure issue;
            if (!ref.slot) {
                view = ref.owner;
            } else if (!graph.asset_field(ref.owner, *ref.slot, 58, view, issue) || !view) {
                if (issue.code.empty()) {
                    issue = {"input_missing", "Missing particle definition"};
                }
                if (!optional_effect_gap(issue.code)) {
                    failure = std::move(issue);
                    return false;
                }
                scene.diagnostics.push_back(
                    {issue.code, std::format("Particle {:016x} slot {}: ", ref.key, *ref.slot) + issue.message});
                id = ++serial;
                return true;
            }
            const auto [it, inserted] = resolved.try_emplace(*view, serial + 1);
            id = it->second;
            if (inserted) {
                ++serial;
                pending.push_back({*view, ref.key, id});
            }
            return true;
        };
        for (const auto &ref : roots) {
            if (!resolve(ref, ids.emplace_back())) {
                return false;
            }
        }
        QCODEX_MEASURE_COUNT(Ff25::EffectSystemReferences, pending.size());
        for (std::size_t next = 0; next < pending.size(); ++next) {
            const auto source = pending[next];
            diagnostics::Failure issue;
            iw_fastfile::ParticleDefinition definition;
            std::vector<EffectReference> edges;
            if (inspection) {
                auto &system = inspection->preview.systems.emplace_back();
                system.id = source.id;
                system.key = std::format("{:016x}", source.key);
                if (next == 0) {
                    system.source_asset_id = inspection->source.asset.asset_id;
                } else if (!inspection->link(source.view, 58, 0xb10e2d1e, system.source_asset_id, failure)) {
                    return false;
                }
            }
            if (!read_particle_system(graph,
                    source.view,
                    source.key,
                    table,
                    edges,
                    models,
                    materials,
                    scene.diagnostics,
                    definition,
                    inspection,
                    issue,
                    stop)) {
                if (!optional_effect_gap(issue.code)) {
                    failure = std::move(issue);
                    return false;
                }
                if (issue.code == "unsupported_layout") {
                    unsupported.insert(source.id);
                }
                scene.diagnostics.push_back(
                    {issue.code, std::format("Particle system {:016x}: ", source.key) + issue.message});
                continue;
            }
            if (report) {
                for (const auto &emitter : definition.emitters) {
                    if (!emitter.plan.rejection.empty()) {
                        report->issues.push_back(
                            std::format("execution:{:016x}:{}:{}", source.key, emitter.index, emitter.plan.rejection));
                    }
                }
                for (const auto &emitter : definition.emitters) {
                    for (const auto &mark : emitter.marks) {
                        if (mark.bound()) {
                            report->materials.push_back(std::format("{:016x}", mark.key));
                        }
                    }
                }
                report->definitions.push_back(std::format("{:016x}", source.key));
            }
            definition.key = source.id;
            std::size_t edge = 0;
            for (auto &emitter : definition.emitters) {
                for (auto &candidate : emitter.children) {
                    if (!candidate.key || candidate.key == fastfile::zone::name_mask) {
                        candidate.key = 0;
                        continue;
                    }
                    if (!resolve(edges.at(edge++), candidate.key)) {
                        return false;
                    }
                }
            }
            if (inspection) {
                auto &preview = inspection->preview;
                for (const auto &emitter : definition.emitters) {
                    auto &input = preview.systems.back().inputs.emplace_back();
                    input.materials = emitter.quad.materials;
                    for (const auto &child : emitter.children) {
                        input.children.push_back(child.key);
                    }
                }
                for (const auto &binding : definition.materials) {
                    auto found = inspection->materials.find(binding.index);
                    if (found == inspection->materials.end()) {
                        continue;
                    }
                    auto &row = preview.bindings.emplace_back();
                    row.material = binding.index;
                    if (!inspection->link(found->second, 10, 0xd2e4d060, row.source_asset_id, failure)) {
                        return false;
                    }
                    inspection->materials.erase(found);
                    for (const auto request : {8u, 9u, 14u, 16u}) {
                        if (binding.requests & (1u << request)) {
                            row.requests.push_back(request);
                        }
                    }
                    constexpr auto slots = iw_fastfile::QuadMaterial::slots;
                    const auto images = binding.images();
                    static_assert(slots.size() == images.size());
                    for (std::size_t slot = 0; slot < slots.size(); ++slot) {
                        if (images[slot] != UINT32_MAX) {
                            row.images[std::to_string(slots[slot])] = images[slot];
                        }
                    }
                }
            }
            definitions.push_back(std::move(definition));
        }
        // 等待子定义消费共享材质，剩余的仅提供来源导航，不制造绘制请求。
        if (inspection) {
            for (const auto &[index, view] : inspection->materials) {
                auto &row = inspection->preview.bindings.emplace_back();
                row.material = index;
                if (!inspection->link(view, 10, 0xd2e4d060, row.source_asset_id, failure)) {
                    return false;
                }
            }
        }
        if (report) {
            return true;
        }
        for (auto &definition : definitions) {
            for (auto &emitter : definition.emitters) {
                for (auto &candidate : emitter.children) {
                    candidate.unsupported = unsupported.contains(candidate.key);
                }
            }
            asset::ProviderPayload source{"native", "ff.particle_system", 1};
            constexpr glz::opts options{.format = glz::CBOR, .skip_null_members = false};
            if (const auto error = glz::write<options>(definition, source.bytes)) {
                failure = {"invalid_content", glz::format_error(error, source.bytes)};
                return false;
            }
            scene.effect_sources.push_back(std::move(source));
            QCODEX_MEASURE_COUNT(Ff25::EffectSystems, 1);
        }
        return true;
    }
}

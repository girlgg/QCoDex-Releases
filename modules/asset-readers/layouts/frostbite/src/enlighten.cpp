#include "enlighten.hpp"
#include "ebx.hpp"

#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <immintrin.h>
#include <limits>
#include <numbers>

namespace qcodex::asset_readers::frostbite {
    namespace {
        /** @brief 60544f0..605475b 生成六面方向，6408420..640876a 从本级逐面归并 2×2。
         * 单像素侧面为混合结果或 Y=0，六面平均也不能按下半球常量处理。
         */
        bool lower_hemisphere_slot(std::uint32_t edge, std::uint32_t slot) {
            for (; edge != 0; edge >>= 1) {
                const auto area = edge * edge;
                if (slot < 6 * area) {
                    const auto face = slot / area;
                    const auto row = (slot % area) / edge;
                    return face == 3 || (face != 2 && edge > 1 && row >= edge / 2);
                }
                slot -= 6 * area;
            }
            return false;
        }

        /** @brief 641e978..641ea2e。只处理有限非负照度，中点向上，超过有限范围则饱和。 */
        std::uint16_t irradiance_half(float value) {
            value = std::min(value, 65504.0f);
            const auto biased = std::bit_cast<std::int32_t>(value) + 0x1000 - 0x38000000;
            if (biased < 0x00800000) {
                return static_cast<std::uint16_t>((static_cast<std::uint32_t>(value * 0x1p40f) + 0x8000u) >> 16);
            }
            return static_cast<std::uint16_t>(biased >> 13);
        }

        /** @brief 27309814 RVA 8d6b030。Hammersley 球面方向量化到六位小数，零号仅传递亮度。 */
        const auto &solver_directions() {
            static const auto directions = [] {
                std::array<std::array<float, 3>, 256> values{};
                const auto quantize = [](float value) {
                    return static_cast<float>(std::round(static_cast<double>(value) * 1000000.0) / 1000000.0);
                };
                for (unsigned i = 0; i < 255; ++i) {
                    unsigned reverse = 0;
                    for (unsigned bit = 0; bit < 8; ++bit) {
                        reverse = (reverse << 1) | ((i >> bit) & 1u);
                    }
                    const float z = static_cast<float>(reverse) / 128.0f - 1.0f;
                    const float radius = std::sqrt(1.0f - z * z);
                    const float angle = (static_cast<float>(i) + 0.5f) / 255.0f * (2.0f * std::numbers::pi_v<float>);
                    values[i + 1] = {
                        quantize(radius * std::cos(angle)), quantize(radius * std::sin(angle)), quantize(z)};
                }
                return values;
            }();
            return directions;
        }

        using DirectionSample = std::array<float, 4>;

        /** @brief 6411580..6411939 将半分辨率方向按掩码展开为 2×2 RGBA8。只处理完整单方向静态解。 */
        bool expand_directions(View mask,
            std::uint32_t width,
            std::span<const DirectionSample> samples,
            std::span<const std::uint32_t> reduced,
            std::span<const std::uint32_t> outputs,
            EnlightenDirections &stats,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto stride = width / 2;
            for (const auto index : reduced) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto x = index % width;
                const auto y = index / width;
                const auto center = y * stride + x;
                const auto bits = mask[center];
                // 左右、上下、左上、左下、右上、右下。未置位的斜角由两侧外推。
                constexpr int dx[] = {-1, 1, 0, 0, -1, -1, 1, 1};
                constexpr int dy[] = {0, 0, -1, 1, -1, 1, -1, 1};
                std::array<std::size_t, 8> neighbors{};
                for (std::size_t i = 0; i < neighbors.size(); ++i) {
                    if (!(bits & (1u << i))) {
                        neighbors[i] = center;
                        continue;
                    }
                    const auto nx = static_cast<int>(x) + dx[i];
                    const auto ny = static_cast<int>(y) + dy[i];
                    if (nx < 0 || ny < 0 || static_cast<std::uint32_t>(nx) >= stride ||
                        static_cast<std::uint32_t>(ny) >= samples.size() / stride) {
                        return invalid_content(failure, "Frostbite Enlighten direction mask leaves its region");
                    }
                    neighbors[i] = static_cast<std::size_t>(ny) * stride + nx;
                }
                for (unsigned column = 0; column < 2; ++column) {
                    for (unsigned row = 0; row < 2; ++row) {
                        const auto diagonal = 4 + 2 * column + row;
                        for (std::size_t c = 0; c < 4; ++c) {
                            const float value = samples[center][c];
                            const float horizontal = samples[neighbors[column]][c];
                            const float vertical = samples[neighbors[2 + row]][c];
                            const float corner = bits & (1u << diagonal) ? samples[neighbors[diagonal]][c]
                                                                         : horizontal + vertical - value;
                            const float filtered =
                                ((horizontal * 0.1875f + value * 0.5625f) + vertical * 0.1875f) + corner * 0.0625f;
                            stats.packed_sum[c] += static_cast<std::uint8_t>(std::clamp(filtered, 0.0f, 1.0f) * 255.0f);
                        }
                    }
                }
                stats.expanded += 4;
            }
            for (const auto pixel : outputs) {
                const auto block = (pixel / width / 2) * width + (pixel % width / 2);
                stats.uncovered += !std::ranges::binary_search(reduced, block);
            }
            return true;
        }

        float refined_inverse_length(float square) {
            float inv = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(square)));
            for (int step = 0; step < 2; ++step) {
                inv += (0.5f - inv * inv * (square * 0.5f)) * inv;
            }
            return inv;
        }
    }

    bool enlighten_environment(View outdoor,
        View gi,
        View sky,
        const asset::SceneDirectionalLight &light,
        EnlightenEnvironment &out,
        diagnostics::Failure &failure) {
        if (outdoor.size() < 464 || gi.size() < 256 || sky.size() < 0x2e0) {
            return invalid_content(failure, "Frostbite GI environment component is truncated");
        }
        // 60a309e..60a315b。GEVS 使用校正方向。84e32be 初始化的 +dc 为 1 时点积也使用该方向。
        const auto vertical = std::bit_cast<float>(little<std::uint32_t>(outdoor, 0x170));
        const auto gain = std::bit_cast<float>(little<std::uint32_t>(gi, 0xd4));
        if (!std::isfinite(vertical) || !std::isfinite(gain)) {
            return invalid_content(failure, "Frostbite GI environment scales are invalid");
        }
        EnlightenEnvironment result{};
        result.gain = std::max(0.f, gain);
        // 603f78c..603f817 先产生非负日光 RGB。61fca80..61fcaa5 再乘增益与 1/π。
        const auto gain_over_pi = result.gain * 0.31830987f;
        for (std::size_t c = 0; c < result.radiance.size(); ++c) {
            result.radiance[c] = std::max(0.f, light.linear_rgb[c] * light.intensity) * gain_over_pi;
            if (!std::isfinite(result.radiance[c])) {
                return invalid_content(failure, "Frostbite GI directional radiance is invalid");
            }
        }
        const auto &towards_sun = light.direction;
        auto &direction = result.incident;
        direction = {-towards_sun[0], -towards_sun[1] * (1.f / std::max(0.0001f, vertical)), -towards_sun[2]};
        const float square = direction[1] * direction[1] + direction[0] * direction[0] + direction[2] * direction[2];
        if (!(square > 0) || !std::isfinite(square)) {
            return invalid_content(failure, "Frostbite GI solar direction is invalid");
        }
        const auto inverse = refined_inverse_length(square);
        for (auto &axis : direction) {
            axis *= inverse;
        }
        // 60a36dc..60a370d 按变化量更新。此处只解析选中配置的目标值，不模拟上一帧。
        // 62002e4..6200402 特殊键保留 RGB 并令 W = 1，再按 6411a55 限制范围。
        for (std::size_t c = 0; c < 3; ++c) {
            const auto value = std::bit_cast<float>(little<std::uint32_t>(gi, 0x80 + 4 * c));
            if (!std::isfinite(value)) {
                return invalid_content(failure, "Frostbite GI special material color is invalid");
            }
            result.special_albedo[c] = std::clamp(value, 0.f, 1.f);
        }
        result.special_albedo[3] = 1;
        auto &distant = result.distant;
        if (gi[0xfc]) {
            // 6057fa5..60585dd。第一方向是未做垂直校正的太阳方向，第二方向由 Gi 独立给出。
            const auto real = [&](std::size_t offset) {
                return std::bit_cast<float>(little<std::uint32_t>(gi, offset));
            };
            const auto color = [&](std::size_t offset) {
                return std::array{real(offset), real(offset + 4), real(offset + 8)};
            };
            const auto falloff = [&](std::size_t offset) {
                return 1.f / std::max(std::numeric_limits<float>::min(), real(offset) * 0.5f);
            };
            distant.operation = little<std::uint32_t>(gi, 0xf0);
            distant.opacity = real(0xf8);
            if (distant.opacity < 1.e-6f) {
                distant.opacity = 0;
            }
            distant.upper = color(0x90);
            distant.lower = color(0xa0);
            distant.color = {color(0xb0), color(0xc0)};
            const auto azimuth = real(0xec) * (std::numbers::pi_v<float> / 180);
            const auto elevation = real(0xe8) * (std::numbers::pi_v<float> / 180);
            const auto horizontal = std::cos(elevation);
            distant.direction[0] = towards_sun;
            distant.direction[1] = {
                std::sin(azimuth) * horizontal, std::sin(elevation), std::cos(azimuth) * horizontal};
            distant.inverse_falloff = {falloff(0xdc), falloff(0xe0)};
            if (!std::isfinite(real(0xdc)) || !std::isfinite(real(0xe0)) || !distant.valid()) {
                return invalid_content(failure, "Frostbite GI distant lighting parameters are invalid");
            }
        }
        // 605863d..60586d5。属性对象 +2afh、+a0h 分别来自 EBX +2d4h、+d0h。
        if (sky[0x2d4]) {
            auto &color = distant.lower_hemisphere.emplace();
            for (std::size_t c = 0; c < color.size(); ++c) {
                color[c] = std::bit_cast<float>(little<std::uint32_t>(sky, 0xd0 + 4 * c));
                if (!std::isfinite(color[c])) {
                    return invalid_content(failure, "Frostbite GI lower hemisphere override is invalid");
                }
            }
        }
        out = result;
        return true;
    }

    bool enlighten_shaders(
        const Body &body, View bytes, EnlightenShaders &out, diagnostics::Failure &failure, std::stop_token stop) {
        Bytes metadata;
        if (!decode_resmeta(body.location.metadata, metadata, failure)) {
            return false;
        }
        if (!contains(metadata, 0, 16) || little<std::uint32_t>(metadata, 0) != bytes.size()) {
            return invalid_content(failure, "Frostbite Enlighten shader database size mismatch");
        }
        // 27309814 RVA 60aa13b..60aa1b7 按 80 字节步长登记完整键，随后读取附表。
        const auto count = little<std::uint32_t>(metadata, 4);
        auto cursor = std::uint64_t{count} * 80;
        for (const auto stride : {20u, 4u, 4u}) {
            if (!contains(bytes, cursor, 4)) {
                return invalid_content(failure, "Frostbite Enlighten shader table count is truncated");
            }
            const auto length = little<std::uint32_t>(bytes, cursor);
            cursor += 4;
            if (stride == 20 && !length) {
                break;
            }
            if (!contains(bytes, cursor, std::uint64_t{length} * stride)) {
                return invalid_content(failure, "Frostbite Enlighten shader table exceeds its source");
            }
            cursor += std::uint64_t{length} * stride;
        }
        EnlightenShaders index;
        for (std::uint32_t i = 0; i < count; ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            EnlightenShaderKey key;
            std::ranges::copy(bytes.subspan(std::size_t{i} * 80, 16), key.begin());
            // 61ff52c..61ff56c 无覆盖路径。84e31db 的 +68 初值经 61e9129 传入 +18b0。
            EnlightenShader shader{i};
            const auto record = bytes.subspan(std::size_t{i} * 80, 80);
            for (std::size_t c = 0; c < 4; ++c) {
                const auto value = std::bit_cast<float>(little<std::uint32_t>(record, c == 3 ? 56 : 32 + c * 4));
                if (c == 3 && !(little<std::uint32_t>(record, 64) & 1u)) {
                    shader.albedo[c] = 0;
                } else if (!std::isfinite(value)) {
                    return invalid_content(failure, "Frostbite Enlighten shader albedo is not finite");
                } else {
                    shader.albedo[c] = std::clamp(value, 0.f, 1.f);
                }
            }
            if (!index.emplace(key, shader).second) {
                return unavailable_content(failure, "Frostbite Enlighten shader database has ambiguous keys");
            }
        }
        out = std::move(index);
        return true;
    }

    namespace {
        /** @brief 27309814 RVA 64051f0、64052d8..64052fd 组合两级序号与原始 ID，反查工作区着色键。 */
        bool material_keys(View data,
            std::map<std::uint64_t, EnlightenShaderKey> &keys,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            View variants, groups, subsets, materials;
            auto table = [&](std::size_t at, std::uint32_t stride, View &out) {
                const auto start = little<std::uint32_t>(data, at + 4);
                const auto length = std::uint64_t{little<std::uint32_t>(data, at)} * stride;
                if (!contains(data, start, length) || (length && start < 40)) {
                    return invalid_content(failure, "Frostbite Enlighten material GUID array exceeds its block");
                }
                out = data.subspan(start, length);
                return true;
            };
            if (!table(4, 24, variants) || !table(12, 8, groups) || !table(20, 32, subsets) ||
                !table(28, 24, materials)) {
                return false;
            }
            for (std::size_t v = 0; v < variants.size(); v += 24) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto variant = variants.subspan(v, 16);
                const bool base = std::ranges::all_of(variant, [](auto b) {
                    return b == 0xff;
                });
                if (!base && std::ranges::any_of(variant.first(12), [](auto b) {
                    return b != 0;
                })) {
                    return unavailable_content(failure, "Frostbite Enlighten material variant has an unsupported GUID");
                }
                const auto group = std::uint64_t{little<std::uint32_t>(variants, v + 16)} * 8;
                if (!contains(groups, group, 8)) {
                    return invalid_content(failure, "Frostbite Enlighten material group is outside its table");
                }
                const auto first = std::uint64_t{little<std::uint32_t>(groups, group + 4)} * 32;
                const auto length = std::uint64_t{little<std::uint32_t>(groups, group)} * 32;
                if (!contains(subsets, first, length)) {
                    return invalid_content(failure, "Frostbite Enlighten material subset range is invalid");
                }
                for (auto s = first; s < first + length; s += 32) {
                    const auto begin = std::uint64_t{little<std::uint32_t>(subsets, s + 24)} * 24;
                    const auto size = std::uint64_t{little<std::uint32_t>(subsets, s + 20)} * 24;
                    if (!contains(materials, begin, size)) {
                        return invalid_content(failure, "Frostbite Enlighten material key range is invalid");
                    }
                    const auto prefix = (std::uint64_t{little<std::uint16_t>(variants, v + 20)} << 48) |
                        (std::uint64_t{little<std::uint16_t>(subsets, s + 28)} << 32);
                    for (auto m = begin; m < begin + size; m += 24) {
                        EnlightenShaderKey key;
                        std::ranges::copy(materials.subspan(m, 16), key.begin());
                        // 61ff446..61ff477 把键的第三个 DWORD 拆回变体的末 DWORD。
                        if (little<std::uint32_t>(materials, m + 8)) {
                            return unavailable_content(
                                failure, "Frostbite Enlighten material key already carries a variant");
                        }
                        if (!base) {
                            std::ranges::copy(variant.last(4), key.begin() + 8);
                        }
                        const auto id = prefix | little<std::uint32_t>(materials, m + 16);
                        const auto [entry, inserted] = keys.emplace(id, key);
                        if (!inserted && entry->second != key) {
                            return unavailable_content(
                                failure, "Frostbite Enlighten material ID has conflicting shader keys");
                        }
                    }
                }
            }
            return true;
        }

        /** @brief 读取类型 6 的逐簇采样分布，核验 GEIW 总量，保留原始材质序号与类型 8 键。 */
        bool cluster_materials(View data,
            std::size_t row,
            EnlightenTables::Input &input,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto descriptor = little<std::uint64_t>(data, row + 176);
            if (!descriptor) {
                return true;
            }
            if (descriptor < 240 || !contains(data, descriptor, 48) ||
                !std::ranges::equal(data.subspan(descriptor, 16), data.subspan(row + 248, 16))) {
                return invalid_content(failure, "Frostbite Enlighten cluster material workspace identity mismatch");
            }
            if (little<std::uint16_t>(data, descriptor + 28) != 6 ||
                little<std::uint16_t>(data, descriptor + 44) != 8) {
                return unavailable_content(failure, "Frostbite Enlighten cluster material block types are unsupported");
            }
            auto block = [&](std::size_t field, View &result) {
                const auto offset = little<std::uint64_t>(data, descriptor + field);
                const auto length = little<std::uint32_t>(data, descriptor + field + 8);
                if (offset < 240 || length < 40 || !contains(data, offset, length) ||
                    little<std::uint32_t>(data, offset) != length) {
                    return invalid_content(failure, "Frostbite Enlighten cluster material block size mismatch");
                }
                result = data.subspan(offset, length);
                return true;
            };
            View weights, guids;
            if (!block(16, weights) || !block(32, guids)) {
                return false;
            }
            std::map<std::uint64_t, EnlightenShaderKey> keys;
            if (!material_keys(guids, keys, failure, stop)) {
                return false;
            }
            const auto count = little<std::uint32_t>(weights, 4);
            const auto ids = little<std::uint32_t>(weights, 16);
            const auto counts = little<std::uint32_t>(weights, 20);
            std::size_t cursor = little<std::uint32_t>(weights, 24);
            const auto end = little<std::uint32_t>(weights, 28);
            if (little<std::uint32_t>(weights, 8) != input.clusters ||
                !contains(weights, ids, std::uint64_t{count} * 8) ||
                !contains(weights, counts, std::uint64_t{input.clusters} * 2) || cursor > end || end > weights.size()) {
                return invalid_content(failure, "Frostbite Enlighten cluster material arrays disagree with GEIW");
            }
            const auto at = little<std::uint64_t>(data, row + 104);
            const auto workspace_count = little<std::uint32_t>(data, row + 84);
            const auto workspace = workspace_count ? data.subspan(at, std::size_t{workspace_count} * 16) : View{};
            for (std::size_t i = 0; i < count; ++i) {
                const auto id = little<std::uint64_t>(weights, ids + i * 8);
                const auto key = keys.find(id);
                if (key == keys.end()) {
                    return unavailable_content(failure, "Frostbite Enlighten cluster material has no shader key");
                }
                std::size_t k = 0;
                while (k < workspace.size() && !std::ranges::equal(workspace.subspan(k, 16), key->second)) {
                    k += 16;
                }
                if (k == workspace.size()) {
                    return unavailable_content(
                        failure, "Frostbite Enlighten cluster shader is absent from workspace keys");
                }
                input.materials.push_back({id, key->second});
            }
            const auto points = input.block + little<std::uint32_t>(data, input.block + 68) + 16;
            std::uint64_t total = 0;
            for (std::size_t cluster = 0; cluster < input.clusters; ++cluster) {
                const auto before = total;
                const auto entries = little<std::uint16_t>(weights, counts + cluster * 2);
                if (entries * 4u > end - cursor) {
                    return invalid_content(failure, "Frostbite Enlighten cluster sample distribution is truncated");
                }
                for (std::size_t j = 0; j < entries; ++j) {
                    const auto samples = little<std::uint16_t>(weights, cursor);
                    const auto slot = little<std::uint16_t>(weights, cursor + 2);
                    if (slot >= count) {
                        return invalid_content(
                            failure, "Frostbite Enlighten cluster references an invalid material slot");
                    }
                    input.distribution.push_back({static_cast<std::uint32_t>(cluster), slot, samples});
                    total += samples;
                    cursor += 4;
                }
                // 640771d..64077af 按 GEDG 头后的单字节计数乘四。
                if (total - before != data[points + cluster] * 4u) {
                    return invalid_content(
                        failure, "Frostbite Enlighten material sample count differs from its cluster");
                }
            }
            if (cursor != end || total != input.samples) {
                return invalid_content(failure, "Frostbite Enlighten material samples disagree with GEIW");
            }
            return true;
        }
    }

    bool enlighten_tables(
        const Body &body, View bytes, EnlightenTables &out, diagnostics::Failure &failure, std::stop_token stop) {
        Bytes metadata;
        if (!decode_resmeta(body.location.metadata, metadata, failure)) {
            return false;
        }
        if (!contains(metadata, 0, 16)) {
            return invalid_content(failure, "Frostbite Enlighten resource metadata is truncated");
        }
        const auto size = little<std::uint32_t>(metadata, 0);
        const auto fixups = little<std::uint32_t>(metadata, 4);
        if (size < 240 || std::uint64_t{size} + fixups != bytes.size()) {
            return invalid_content(failure, "Frostbite Enlighten body and relocation sizes disagree with the source");
        }
        const auto data = bytes.first(size);
        const auto keys = little<std::uint32_t>(data, 72);
        const auto values = little<std::uint32_t>(data, 80);
        const auto workspaces = little<std::uint32_t>(data, 108);
        auto table = [&](std::size_t field, std::uint64_t length, View &result) {
            const auto offset = little<std::uint64_t>(data, field);
            if (!contains(data, offset, length) || (length && offset < 240)) {
                return invalid_content(failure, "Frostbite Enlighten table exceeds the original body");
            }
            result = data.subspan(offset, length);
            return true;
        };
        EnlightenTables tables{data};
        // 60aa317..60aa32a、60a5573、61f851f..61f8535 仅改 bit 15，61f9ddd..61f9e2d 取 bit 12。
        tables.scale_direction = (little<std::uint32_t>(metadata, 8) & 0x1000u) != 0;
        // 60af6ad..60af6f0 控制初始描述符的主资源对和附加资源对。
        tables.single_direction_pair = (little<std::uint32_t>(metadata, 8) & 2u) && !data[52];
        // 60a6085..60a6115、61f9df8..61f9e0d、641da9f..641db13。其他打包类型独立处理。
        if ((little<std::uint32_t>(metadata, 8) & 2u) && little<std::uint32_t>(data, 24) == 0) {
            const auto gain = std::bit_cast<float>(little<std::uint32_t>(data, 28));
            if (!std::isfinite(gain) || gain < 0) {
                return invalid_content(failure, "Frostbite Enlighten FP16 irradiance gain is invalid");
            }
            if ((little<std::uint32_t>(metadata, 8) & 1u) && gain > 0 && std::isfinite(1.f / gain)) {
                tables.lightmap_exposure = gain;
            }
            tables.fp16_gain = gain * (tables.scale_direction ? 0.5f : 1.0f);
        }
        if (!table(84, std::uint64_t{keys} * 32, tables.lookup) ||
            !table(92, std::uint64_t{values} * 16, tables.values) ||
            !table(100, std::uint64_t{values} * 16, tables.transforms) ||
            !table(112, std::uint64_t{workspaces} * 272, tables.workspaces)) {
            return false;
        }
        const auto base = little<std::uint64_t>(data, 92);
        const auto lookup = tables.lookup;
        for (std::size_t offset = 0; offset < lookup.size(); offset += 32) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            // 27309814 RVA 60a3940 从 +48h 读键数，从 +54h 读首地址，按 u32 做 lower_bound。
            if (offset && little<std::uint32_t>(lookup, offset) < little<std::uint32_t>(lookup, offset - 32)) {
                return invalid_content(failure, "Frostbite Enlighten placement keys are not sorted");
            }
            const auto count = little<std::uint32_t>(lookup, offset + 4);
            const auto address = little<std::uint64_t>(lookup, offset + 8);
            if (address < base || (address - base) % 4 ||
                !contains(tables.values, address - base, std::uint64_t{count} * 4)) {
                return invalid_content(
                    failure, "Frostbite Enlighten placement lookup exceeds the original value table");
            }
        }
        // 60a92cb..60a92ef、60a94b3..60a9525。按工作区序号取有符号偏移，单位为 u32。
        View offsets, placement_groups;
        if (little<std::uint64_t>(data, 200)) {
            const auto count = little<std::uint32_t>(data, 196);
            const auto words = little<std::uint32_t>(data, 208);
            if (count < workspaces || !table(200, 4ull * count, offsets) ||
                !table(212, 4ull * words, placement_groups)) {
                return invalid_content(failure, "Frostbite Enlighten workspace placement directory is truncated");
            }
        }
        tables.placement_indices.resize(workspaces);
        const auto rows = little<std::uint64_t>(data, 112);
        for (std::size_t i = 0; i < workspaces; ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = rows + 272 * i;
            if (!offsets.empty() && !(little<std::uint32_t>(data, row + 264) & 4u)) {
                const auto index = little<std::uint32_t>(offsets, 4 * i);
                if (index < 0x80000000u) {
                    const auto at = std::size_t{index} * 4;
                    if (!contains(placement_groups, at, 4)) {
                        return invalid_content(failure, "Frostbite Enlighten placement group is out of range");
                    }
                    const auto count = little<std::uint32_t>(placement_groups, at);
                    if (!contains(placement_groups, at + 4, 4ull * count)) {
                        return invalid_content(failure, "Frostbite Enlighten placement group exceeds its directory");
                    }
                    const auto indices = placement_groups.subspan(at + 4, 4ull * count);
                    for (std::size_t pos = 0; pos < indices.size(); pos += 4) {
                        if (little<std::uint32_t>(indices, pos) >= keys) {
                            return invalid_content(
                                failure, "Frostbite Enlighten workspace references an unknown placement");
                        }
                    }
                    tables.placement_indices[i] = indices;
                }
            }
            const auto keys_at = little<std::uint64_t>(data, row + 104);
            const auto key_count = little<std::uint32_t>(data, row + 84);
            if (key_count && (keys_at < 240 || !contains(data, keys_at, std::uint64_t{key_count} * 16))) {
                return invalid_content(failure, "Frostbite Enlighten workspace shader keys exceed the database");
            }
            for (std::size_t k = 0; k < key_count; ++k) {
                std::ranges::copy(data.subspan(keys_at + k * 16, 16), tables.shader_keys.emplace_back().begin());
            }
            const auto descriptor = little<std::uint64_t>(data, row + 160);
            if (!descriptor) {
                continue;
            }
            if (descriptor < 240 || !contains(data, descriptor, 32) ||
                !std::ranges::equal(data.subspan(descriptor, 16), data.subspan(row + 248, 16))) {
                return invalid_content(failure, "Frostbite Enlighten input workspace identity mismatch");
            }
            // 27309814 RVA 61fa649..61fa672 先按块类型和 GEIW 签名核验工作区。
            if (little<std::uint16_t>(data, descriptor + 28) != 4) {
                continue;
            }
            const auto block = little<std::uint64_t>(data, descriptor + 16);
            const auto length = little<std::uint32_t>(data, descriptor + 24);
            if (block < 240 || length < 80 || !contains(data, block, length)) {
                return invalid_content(failure, "Frostbite Enlighten input workspace exceeds its source");
            }
            const auto bytes_view = data.subspan(block, length);
            if (little<std::uint32_t>(bytes_view, 32) != 0x57494547u) {
                continue;
            }
            const auto samples = little<std::uint32_t>(bytes_view, 36);
            const auto clusters = little<std::uint32_t>(bytes_view, 40);
            const auto capacity = little<std::uint32_t>(bytes_view, 44);
            const auto links = little<std::uint32_t>(bytes_view, 68);
            if (!contains(bytes_view, little<std::uint32_t>(bytes_view, 48), std::uint64_t{samples} * 4) ||
                !contains(bytes_view, little<std::uint32_t>(bytes_view, 52), std::uint64_t{clusters} * 32) ||
                !contains(bytes_view, links, std::uint64_t{clusters} + 16)) {
                return invalid_content(failure, "Frostbite Enlighten input arrays exceed their GEIW block");
            }
            if (little<std::uint32_t>(bytes_view, links) != 0x47444547u ||
                little<std::uint32_t>(bytes_view, links + 4) != 12) {
                continue;
            }
            if (little<std::uint32_t>(bytes_view, links + 8) != clusters ||
                std::uint64_t{clusters} + little<std::uint32_t>(bytes_view, links + 12) != capacity) {
                return invalid_content(failure, "Frostbite Enlighten GEDG and GEIW cluster counts disagree");
            }
            // 62183a2..62183c0 按相邻前缀取四点组区间。GEDG 保存相同单位的逐簇计数。
            const auto prefix = little<std::uint32_t>(bytes_view, 64);
            if (!contains(bytes_view, prefix, (std::uint64_t{clusters} + 1) * 4) ||
                little<std::uint32_t>(bytes_view, prefix) != 0) {
                return invalid_content(failure, "Frostbite GEIW cluster sample prefix is invalid");
            }
            std::uint64_t groups = 0;
            for (std::size_t cluster = 0; cluster < clusters; ++cluster) {
                groups += bytes_view[links + 16 + cluster];
                if (groups != little<std::uint32_t>(bytes_view, prefix + (cluster + 1) * 4)) {
                    return invalid_content(failure, "Frostbite GEIW sample ranges disagree with GEDG");
                }
            }
            if (groups * 4 != samples) {
                return invalid_content(failure, "Frostbite GEIW sample groups do not cover their workspace");
            }
            std::array<std::uint8_t, 16> id;
            std::ranges::copy(data.subspan(descriptor, 16), id.begin());
            // 64078a3..64078c0。归并扇入紧随簇计数，随后是按子节点顺序排列的字节权重。
            const auto fan_in = std::size_t{links} + 16 + clusters;
            const auto children = std::size_t{links} + 16 + capacity;
            if (!contains(bytes_view, links, std::uint64_t{capacity} + 16)) {
                return invalid_content(failure, "Frostbite GEDG node table exceeds its source");
            }
            std::size_t consumed = 0;
            for (std::size_t node = 0; node < capacity - clusters; ++node) {
                consumed += bytes_view[fan_in + node];
                if (consumed > clusters + node) {
                    return invalid_content(failure, "Frostbite GEDG node references an unfinished input");
                }
            }
            if (!contains(bytes_view, children, consumed)) {
                return invalid_content(failure, "Frostbite GEDG weights exceed their source");
            }
            EnlightenTables::Input input{i, block, samples, clusters, capacity};
            if (!cluster_materials(data, row, input, failure, stop)) {
                return false;
            }
            if (!tables.inputs.emplace(id, std::move(input)).second) {
                return invalid_content(failure, "Frostbite Enlighten input workspace identity is ambiguous");
            }
        }
        out = std::move(tables);
        return true;
    }

    bool enlighten_solver(const EnlightenTables &tables,
        std::size_t workspace,
        EnlightenSolver &out,
        diagnostics::Failure &failure,
        std::stop_token stop,
        std::optional<Bytes> *transfer) {
        const auto data = tables.data;
        if (!contains(data, 0, 240) || !contains(data, workspace, 272)) {
            return invalid_content(failure, "Frostbite Enlighten workspace is truncated");
        }
        const auto origin_x = little<std::uint32_t>(data, workspace + 64);
        const auto origin_y = little<std::uint32_t>(data, workspace + 68);
        const auto width = little<std::uint32_t>(data, workspace + 72);
        const auto height = little<std::uint32_t>(data, workspace + 76);
        const auto descriptor = little<std::uint64_t>(data, workspace + 120);
        const auto atlas_width = little<std::uint32_t>(data, 0);
        const auto atlas_height = little<std::uint32_t>(data, 4);
        if (descriptor < 240 || !contains(data, descriptor, 64) ||
            !std::ranges::equal(data.subspan(descriptor, 16), data.subspan(workspace + 248, 16))) {
            return invalid_content(failure, "Frostbite Enlighten atlas region has no matching output descriptor");
        }
        if (!width || !height || std::uint64_t{origin_x} + width > atlas_width ||
            std::uint64_t{origin_y} + height > atlas_height || little<std::uint32_t>(data, descriptor + 16) != width ||
            little<std::uint32_t>(data, descriptor + 20) != height) {
            return invalid_content(failure, "Frostbite Enlighten atlas region dimensions disagree with its source");
        }
        const auto source = little<std::uint64_t>(data, descriptor + 48);
        const auto length = little<std::uint32_t>(data, descriptor + 56);
        const auto type = little<std::uint16_t>(data, descriptor + 60);
        if (source < 240 || length < 32 || !contains(data, source, length)) {
            return invalid_content(failure, "Frostbite Enlighten solver block exceeds the original body");
        }
        // RadSystemCore 校验入口 RVA 6406003..640607d。
        if ((type != 1 && type != 33) || little<std::uint32_t>(data, source) != 0x47534547u ||
            little<std::uint32_t>(data, source + 4) != 37) {
            out = {};
            return true;
        }
        const auto groups = little<std::uint32_t>(data, source + 8);
        const auto inputs = little<std::uint32_t>(data, source + 12);
        const auto texels = little<std::uint32_t>(data, source + 24);
        const auto directory_bytes = 32 + std::uint64_t{groups} * 32 + std::uint64_t{inputs} * 20;
        if (little<std::uint16_t>(data, source + 16) != width || little<std::uint16_t>(data, source + 18) != height ||
            texels > std::uint64_t{width} * height || directory_bytes > length ||
            little<std::uint32_t>(data, descriptor + 32) != texels) {
            return invalid_content(failure, "Frostbite Enlighten solver directory disagrees with the output area");
        }
        const auto identifiers = source + 32 + std::uint64_t{groups} * 32;
        const auto capacities = identifiers + std::uint64_t{inputs} * 16;
        // 6403ca0、6421900..6421948。容量表以四个 u32 对齐，随后是半尺寸方向邻域掩码。
        const auto mask_start = capacities + ((std::uint64_t{inputs} + 3) & ~3ull) * 4;
        const auto mask_size = std::uint64_t{width / 2} * (height / 2);
        bool expandable = width % 2 == 0 && height % 2 == 0 && mask_start + mask_size <= source + length;
        std::vector<DirectionSample> samples;
        std::uint32_t bound_inputs = 0, special_inputs = 0;
        std::uint32_t environment_edge = 0;
        std::uint64_t environment_terms = 0;
        std::optional<std::size_t> environment;
        using Input = EnlightenTables::Input;
        std::vector<const Input *> sources(inputs);
        bool have_response = false;
        std::vector<Input::Response> reflected;
        std::uint32_t resolved = 0, positive = 0;
        EnlightenDirections directions;
        EnlightenIrradiance irradiance;
        const auto &vectors = solver_directions();
        std::array<float, 3> peak{};
        for (std::size_t i = 0; i < inputs; ++i) {
            std::array<std::uint8_t, 16> guid;
            std::ranges::copy(data.subspan(identifiers + i * 16, 16), guid.begin());
            const auto capacity = little<std::uint32_t>(data, capacities + i * 4);
            if (const auto match = tables.inputs.find(guid); match != tables.inputs.end()) {
                if (match->second.capacity != capacity) {
                    return invalid_content(
                        failure, "Frostbite Enlighten solver input capacity differs from its GEIW source");
                }
                sources[i] = &match->second;
                have_response |= !match->second.reflected.empty();
                ++bound_inputs;
            } else if (little<std::uint64_t>(guid, 0) == 0 && little<std::uint64_t>(guid, 8) == 0xfffffffeu) {
                // 61e714e、640970c..6409759 特殊环境缓冲多一个保留项。640808b..64080e7 要求容量为 8*N*N。
                const auto slots = std::uint64_t{capacity} + 1;
                const auto edge = static_cast<std::uint32_t>(std::sqrt(static_cast<double>(slots) / 8.0));
                if (environment || 8ull * edge * edge != slots || !std::has_single_bit(edge)) {
                    return unavailable_content(
                        failure, "Frostbite Enlighten environment input has an unsupported extent");
                }
                environment_edge = edge;
                environment = i;
                ++special_inputs;
            } else if (std::ranges::all_of(guid, [](auto byte) {
                return byte == 0xff;
            })) {
                ++special_inputs;
            }
        }
        std::uint64_t terms = 0, sentinels = 0;
        std::vector<std::uint32_t> output_indices, reduced_indices;
        std::vector<float> column_scales;
        EnlightenEnvironmentCoverage environment_coverage;
        enum class EnvironmentInput : std::uint8_t {
            none,
            constant,
            readback
        };
        std::vector<EnvironmentInput> environment_columns;
        std::vector<std::uint32_t> environment_slots;
        double peak_row_sum = 0;
        for (std::uint32_t n = 0; n < groups; ++n) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = source + 32 + std::uint64_t{n} * 32;
            const auto pixels = little<std::uint16_t>(data, row);
            const auto reduced_pixels = little<std::uint16_t>(data, row + 2);
            const auto weights = little<std::uint16_t>(data, row + 8);
            const auto shift = data[row + 10];
            const auto input_table = little<std::uint16_t>(data, row + 12);
            const auto relative = little<std::uint32_t>(data, row + 16);
            const auto start = row + relative;
            expandable &= shift == 1 && little<std::uint16_t>(data, row + 6) == 0 && start >= mask_start + mask_size;
            if (expandable && have_response && samples.empty()) {
                // 641dbce..641dbde 未写入的临时向量为零。只有实际计算的中心会触发展开。
                samples.resize(mask_size);
            }
            if (relative > 0x7fffffffu || start < source + directory_bytes || shift > 1 || input_table != inputs) {
                return invalid_content(failure, "Frostbite Enlighten solver group has an invalid source layout");
            }
            const auto lists = (start + 2 * std::uint64_t{weights} + 3) & ~std::uint64_t{3};
            const auto matrix = (lists + 4 * (std::uint64_t{weights} + input_table) + 15) & ~std::uint64_t{15};
            if (reduced_pixels > pixels || (shift && (weights & 1u))) {
                return invalid_content(failure, "Frostbite Enlighten group has inconsistent matrix dimensions");
            }
            const auto coefficients = matrix + std::uint64_t{reduced_pixels} * weights;
            const auto coordinates =
                (coefficients + ((std::uint64_t{pixels} * weights) >> shift) + 3) & ~std::uint64_t{3};
            if (pixels > texels - output_indices.size() || coordinates + 4 * std::uint64_t{pixels} > source + length) {
                return invalid_content(failure, "Frostbite Enlighten solver pixel table exceeds its source");
            }
            // 6403c30..6403c9e。中间另有 row+4 个八字节项，不属于坐标或法线。
            const auto normals = coordinates + 4ull * pixels + 8ull * little<std::uint16_t>(data, row + 4);
            if (shift && reduced_pixels && normals + 4ull * reduced_pixels > source + length) {
                return invalid_content(failure, "Frostbite Enlighten solver normal table exceeds its source");
            }
            // 27309814 RVA 640ab7e..640ad16。每个输入按 u16 数量消费连续 u32 下标。
            const auto counts = lists + 4 * std::uint64_t{weights};
            reflected.clear();
            environment_columns.assign(weights, EnvironmentInput::none);
            if (transfer && *transfer) {
                if (!have_response || shift != 1 || little<std::uint16_t>(data, row + 6) != 0 ||
                    environment_edge > 16) {
                    transfer->reset();
                } else {
                    environment_slots.assign(weights, UINT32_MAX);
                }
            }
            std::size_t consumed = 0;
            for (std::size_t index = 0; index < inputs; ++index) {
                const auto count = little<std::uint16_t>(data, counts + 2 * index);
                if (count > weights - consumed) {
                    return invalid_content(failure, "Frostbite Enlighten group exceeds its weight count");
                }
                if (environment == index) {
                    environment_terms += count;
                }
                const auto capacity = little<std::uint32_t>(data, capacities + 4 * index);
                for (std::size_t term = 0; term < count; ++term) {
                    const auto slot = little<std::uint32_t>(data, lists + 4 * consumed);
                    if (index == environment) {
                        // 61a4870..61a48a6 只为 16、8、4、2、1 五种边长提供输入。
                        const bool fixed = tables.replace_lower_hemisphere && environment_edge <= 16 &&
                            lower_hemisphere_slot(environment_edge, slot);
                        if (transfer && *transfer) {
                            environment_slots[consumed] = slot;
                        }
                        environment_columns[consumed] = fixed ? EnvironmentInput::constant : EnvironmentInput::readback;
                    }
                    ++consumed;
                    if (have_response) {
                        const auto *input = sources[index];
                        if (input && slot < input->reflected.size()) {
                            reflected.push_back(input->reflected[slot]);
                        } else if (index == environment || slot == 0xffffffffu) {
                            // 环境列和哨兵不属于本次方向光反射的输入。
                            reflected.emplace_back(std::array<float, 3>{});
                        } else {
                            reflected.emplace_back();
                        }
                    }
                    if (slot < capacity) {
                        continue;
                    }
                    const auto guid = data.subspan(identifiers + 16 * index, 16);
                    if (slot != 0xffffffffu || capacity != 0 || !std::ranges::all_of(guid, [](auto byte) {
                        return byte == 0xff;
                    })) {
                        return invalid_content(failure, "Frostbite Enlighten group references an invalid input slot");
                    }
                    ++sentinels;
                }
            }
            if (consumed != weights) {
                return invalid_content(failure, "Frostbite Enlighten group does not cover its weight array");
            }
            terms += weights;
            // RVA 6419336..6419361 和 640aa9b..640ac44。原始列权重先做单精度缩放。
            const auto scale = shift ? 1.0f / (225.0f * 65535.0f) : 1.0f / (255.0f * 65535.0f);
            column_scales.resize(weights);
            for (std::size_t column = 0; column < weights; ++column) {
                column_scales[column] = little<std::uint16_t>(data, start + column * 2) * scale;
                if (have_response && reflected[column]) {
                    for (auto &value : *reflected[column]) {
                        value *= column_scales[column];
                    }
                }
            }
            // 每组保存四项计数、列输入、图集坐标、半字节系数，再保存方向样本和方向矩阵。
            // 6419336 的列缩放先于 64199d5 的编码平方，不能把二者预先相乘。
            if (transfer && *transfer && pixels) {
                auto &packet = **transfer;
                const auto word = [&](std::uint32_t v) {
                    const auto bytes = std::bit_cast<std::array<std::uint8_t, 4>>(v);
                    packet.insert(packet.end(), bytes.begin(), bytes.end());
                };
                word(pixels);
                word(weights);
                word(environment_edge);
                const auto centers = expandable && ((origin_x | origin_y) & 1u) == 0 ? reduced_pixels : UINT32_MAX;
                word(centers);
                for (std::size_t column = 0; column < weights; ++column) {
                    if (environment_slots[column] == UINT32_MAX) {
                        for (const auto v : reflected[column].value_or(std::array<float, 3>{})) {
                            word(std::bit_cast<std::uint32_t>(v));
                        }
                    } else {
                        word(std::bit_cast<std::uint32_t>(column_scales[column]));
                        word(0);
                        word(0);
                    }
                    word(environment_slots[column]);
                }
                for (std::uint32_t i = 0; i < pixels; ++i) {
                    const auto x = origin_x + little<std::uint16_t>(data, coordinates + i * 2);
                    const auto y = origin_y + little<std::uint16_t>(data, coordinates + (i + pixels) * 2);
                    word(x | (y << 16));
                }
                const auto codes = data.subspan(coefficients, std::size_t{pixels} * weights / 2);
                packet.insert(packet.end(), codes.begin(), codes.end());
                packet.resize((packet.size() + 3) & ~std::size_t{3});
                if (centers != UINT32_MAX) {
                    for (std::size_t i = 0; i < centers; ++i) {
                        const auto x = little<std::uint16_t>(data, coordinates + i * 2);
                        const auto y = little<std::uint16_t>(data, coordinates + (i + pixels) * 2);
                        if (x >= width || y >= height) {
                            return invalid_content(failure, "Frostbite GESG center outside its region");
                        }
                        const auto bits = data[mask_start + (y / 2) * (width / 2) + x / 2];
                        const auto normal = little<std::uint32_t>(data, normals + 4 * i);
                        word((normal & 0xffffffu) | (std::uint32_t{bits} << 24));
                    }
                    const auto axes = data.subspan(matrix, std::size_t{centers} * weights);
                    packet.insert(packet.end(), axes.begin(), axes.end());
                    packet.resize((packet.size() + 3) & ~std::size_t{3});
                }
            }
            for (std::uint16_t pixel = 0; pixel < pixels; ++pixel) {
                const auto x = little<std::uint16_t>(data, coordinates + 2 * std::size_t{pixel});
                const auto y = little<std::uint16_t>(data, coordinates + 2 * (std::size_t{pixels} + pixel));
                if (x >= width || y >= height) {
                    return invalid_content(failure, "Frostbite Enlighten solver pixel is outside its output area");
                }
                output_indices.push_back(y * width + x);
                if (pixel < reduced_pixels) {
                    reduced_indices.push_back((y / 2) * width + x / 2);
                }
                // RVA 64199d5..6419a5f 按低、高半字节展开并平方。640ae00..640ae90 直接用 8 位列。
                const auto line = coefficients + ((std::size_t{pixel} * weights) >> shift);
                double sum = 0;
                bool complete = have_response;
                bool affected = false, readback = false;
                const bool directional = shift && pixel < reduced_pixels;
                std::array<std::array<float, 4>, 2> moments{};
                std::array<float, 3> rgb{};
                std::array<std::array<float, 3>, 8> lanes{};
                for (std::size_t column = 0; column < weights; ++column) {
                    const auto packed = data[line + (column >> shift)];
                    const auto code = shift ? (packed >> ((column & 1u) * 4)) & 15u : packed;
                    const auto factor = static_cast<float>(shift ? code * code : code);
                    sum += column_scales[column] * factor;
                    if (!code || !column_scales[column]) {
                        continue;
                    }
                    affected |= environment_columns[column] != EnvironmentInput::none;
                    readback |= environment_columns[column] == EnvironmentInput::readback;
                    if (!complete) {
                        continue;
                    }
                    if (!reflected[column]) {
                        complete = false;
                        continue;
                    }
                    for (std::size_t c = 0; c < rgb.size(); ++c) {
                        if (shift) {
                            auto &lane = lanes[column & 7u][c];
                            lane = std::fma((*reflected[column])[c], factor, lane);
                        } else {
                            rgb[c] += (*reflected[column])[c] * factor;
                        }
                    }
                    if (directional) {
                        // 641e269..641e2ab、641e43f..641e673。按偶、奇列分两路累积。
                        const auto &color = *reflected[column];
                        const float weight = ((color[0] * 0.2126f + color[1] * 0.7152f) + color[2] * 0.0722f) * factor;
                        const auto &v = vectors[data[matrix + std::size_t{pixel} * weights + column]];
                        auto &moment = moments[column & 1u];
                        for (std::size_t c = 0; c < v.size(); ++c) {
                            moment[c] = std::fma(weight, v[c], moment[c]);
                        }
                        moment[3] += weight;
                    }
                }
                environment_coverage.affected += affected;
                environment_coverage.readback += readback;
                if (!complete && transfer) {
                    transfer->reset();
                }
                if (complete && shift) {
                    // 641e221..641e2cf、641e5c1..641e73c、61dac60。先合并奇偶列，再按 xz、yw 归约。
                    for (std::size_t c = 0; c < rgb.size(); ++c) {
                        rgb[c] = ((lanes[0][c] + lanes[1][c]) + (lanes[4][c] + lanes[5][c])) +
                            ((lanes[2][c] + lanes[3][c]) + (lanes[6][c] + lanes[7][c]));
                    }
                    if (tables.fp16_gain && little<std::uint16_t>(data, row + 6) == 0) {
                        bool nonzero = false, clipped = false;
                        for (std::size_t c = 0; c < rgb.size(); ++c) {
                            const auto value = std::max(0.0f, rgb[c] * *tables.fp16_gain);
                            const auto bits = irradiance_half(value);
                            nonzero |= bits != 0;
                            clipped |= value > 65504.0f;
                            irradiance.peak[c] = std::max(irradiance.peak[c], model::half_float(bits));
                        }
                        ++irradiance.packed;
                        irradiance.positive += nonzero;
                        irradiance.clipped += clipped;
                    }
                }
                if (complete) {
                    ++resolved;
                    positive += std::ranges::max(rgb) > 0;
                    for (std::size_t c = 0; c < rgb.size(); ++c) {
                        peak[c] = std::max(peak[c], rgb[c]);
                    }
                }
                if (complete && directional) {
                    ++directions.resolved;
                    // 641f046..641f102。法线直接解码，不再归一化。此处尚未合入环境和动态项。
                    const float energy = moments[0][3] + moments[1][3];
                    DirectionSample encoded{};

                    const float inverse = 1.0f / std::max(energy, 0.001f);
                    const float direction_scale = tables.scale_direction ? std::numbers::inv_sqrt3_v<float> : 1.0f;
                    const float floor = tables.scale_direction ? 1.0f : 0.5f;
                    std::array<float, 3> projected{};
                    for (std::size_t c = 0; c < projected.size(); ++c) {
                        const auto normal = data[normals + 4ull * pixel + c] * (2.0f / 255.0f) - 1.0f;
                        const float component = (moments[0][c] + moments[1][c]) * inverse;
                        projected[c] = normal * component;
                        encoded[c] = component * direction_scale * 0.5f + 0.5f;
                    }
                    const float response = (1.0f + ((projected[0] + projected[2]) + projected[1])) * 0.5f;
                    encoded[3] = std::max(floor, response);
                    if (expandable) {
                        samples[(y / 2) * (width / 2) + x / 2] = encoded;
                    }
                    if (energy > 0) {
                        ++directions.positive;
                        directions.response_sum += response;
                        directions.clamped += response < floor;
                        for (std::size_t c = 0; c < encoded.size(); ++c) {
                            directions.encoded_sum[c] += encoded[c];
                        }
                    }
                }
                peak_row_sum = std::max(peak_row_sum, sum);
            }
        }
        std::ranges::sort(output_indices);
        if (output_indices.size() != texels || std::ranges::adjacent_find(output_indices) != output_indices.end()) {
            return invalid_content(failure, "Frostbite Enlighten solver pixel coverage disagrees with its directory");
        }

        const auto reduced = little<std::uint32_t>(data, source + 28);
        std::ranges::sort(reduced_indices);
        if (reduced_indices.size() != reduced || std::ranges::adjacent_find(reduced_indices) != reduced_indices.end()) {
            return invalid_content(
                failure, "Frostbite Enlighten reduced coordinate count disagrees with its directory");
        }
        if (expandable && reduced && directions.resolved == reduced &&
            !expand_directions(data.subspan(mask_start, mask_size),
                width,
                samples,
                reduced_indices,
                output_indices,
                directions,
                failure,
                stop)) {
            return false;
        }
        out = {source,
            groups,
            inputs,
            texels,
            terms,
            sentinels,
            reduced,
            peak_row_sum,
            bound_inputs,
            special_inputs,
            environment_edge,
            environment_terms,
            resolved,
            positive,
            peak,
            directions,
            irradiance,
            environment_coverage};
        return true;
    }

    namespace {
        /** @brief 27309814 RVA 640c9e1..640ca8a。每组方向共享一段 RLE，解码后按方向切片。 */
        bool visibility_slice(
            View block, std::uint32_t direction, std::size_t stride, Bytes &out, diagnostics::Failure &failure) {
            const auto span = little<std::uint32_t>(block, 52);
            const auto total = little<std::uint32_t>(block, 60);
            const auto count = little<std::uint32_t>(block, 48);
            const auto index = little<std::uint32_t>(block, 36);
            const auto bytes = little<std::uint32_t>(block, 40);
            const auto payload = little<std::uint32_t>(block, 44);
            if (!span || direction >= total || count != (total - 1) / span + 1 ||
                std::uint64_t{count} * 4 != little<std::uint32_t>(block, 32) ||
                !contains(block, index, std::uint64_t{count} * 4) || !contains(block, payload, bytes)) {
                return invalid_content(failure, "Frostbite GEVS direction directory exceeds its source");
            }
            const auto id = direction / span;
            const auto at = index + std::size_t{id} * 4;
            const auto first = little<std::uint32_t>(block, at);
            const auto limit = id + 1 < count ? little<std::uint32_t>(block, at + 4) : bytes;
            if (first > limit || limit > bytes) {
                return invalid_content(failure, "Frostbite GEVS compressed span is invalid");
            }
            const auto stream = block.subspan(std::size_t{payload} + first, limit - first);
            const auto expected = stride * std::min(total - id * span, span);
            const auto begin = stride * (direction % span);
            std::size_t cursor = 0;
            out.clear();
            out.reserve(stride);
            for (std::size_t pos = 0; pos < stream.size();) {
                const auto code = stream[pos++];
                const auto length = static_cast<std::size_t>(code & 127u);
                const auto consumed = code >= 128 ? 1u : length;
                if (consumed > stream.size() - pos || length > expected - cursor) {
                    return invalid_content(failure, "Frostbite GEVS run exceeds its direction block");
                }
                const auto left = std::max(cursor, begin);
                const auto right = std::min(cursor + length, begin + stride);
                for (auto i = left; i < right; ++i) {
                    out.push_back(stream[pos + (code >= 128 ? 0 : i - cursor)]);
                }
                cursor += length;
                pos += consumed;
            }
            return (cursor == expected && out.size() == stride) ||
                invalid_content(failure, "Frostbite GEVS direction block is incomplete");
        }

        /** @brief 将已冻结的表面到太阳方向映射到 GEVS 的两个纬圈，各取一对环绕样本。 */
        bool directional_visibility(const EnlightenTables &tables,
            const EnlightenTables::Input &input,
            const std::array<float, 3> &sun,
            Bytes &result,
            diagnostics::Failure &failure) {
            const auto workspace = tables.workspaces.subspan(input.workspace * 272, 272);
            const auto offset = little<std::uint64_t>(workspace, 168);
            result.clear();
            if (!offset || !input.clusters) {
                return true;
            }
            if (offset < 240 || !contains(tables.data, offset, 320)) {
                return invalid_content(failure, "Frostbite GEVS workspace exceeds the database");
            }
            const auto block = tables.data.subspan(offset);
            if (little<std::uint32_t>(block, 0) != 0x53564547u || little<std::uint32_t>(block, 4) != 4) {
                return true;
            }
            const auto rings = little<std::uint32_t>(block, 56);
            const auto pack = little<std::uint32_t>(block, 28);
            if (!std::ranges::equal(block.subspan(8, 16), workspace.subspan(248, 16)) || !rings || rings > 64 ||
                !std::has_single_bit(pack) || pack > 8) {
                return invalid_content(failure, "Frostbite GEVS workspace identifier or packing is invalid");
            }
            // 640c649 将入射方向取反，调用 640c310。这里 sun 已是朝向光源的方向。
            const auto length = std::hypot(sun[0], sun[1], sun[2]);
            if (!(length > 0 && std::isfinite(length))) {
                return invalid_content(failure, "Frostbite GEVS requires a finite sun direction");
            }
            const auto latitude =
                std::acos(std::clamp(sun[1] / length, -1.f, 1.f)) * static_cast<float>(rings - 1) * 0.31830987f;
            const auto longitude = std::atan2(sun[2], -sun[0]) * 0.15915494f + 0.5f;
            const auto first = std::min(static_cast<std::uint32_t>(latitude), rings - 1);
            const float fraction = latitude - static_cast<float>(first);
            const auto stride = (std::size_t{input.clusters} + pack - 1) / pack;
            std::array<Bytes, 4> samples;
            std::array<unsigned, 4> weights{};
            for (std::size_t i = 0; i < 2; ++i) {
                const auto ring = std::min(first + static_cast<std::uint32_t>(i), rings - 1);
                const auto start = little<std::uint16_t>(block, 64 + 2 * ring);
                const auto width = little<std::uint16_t>(block, 192 + 2 * ring);
                if (!width) {
                    return invalid_content(failure, "Frostbite GEVS latitude has no samples");
                }
                const auto position = longitude * width;
                const auto left = std::clamp(static_cast<int>(position), 0, static_cast<int>(width) - 1);
                const float mix = position - static_cast<float>(left);
                const auto band = i ? fraction : 1.f - fraction;
                weights[2 * i] = static_cast<unsigned>((1.f - mix) * band * 255.f);
                weights[2 * i + 1] = static_cast<unsigned>(mix * band * 255.f);
                if (!visibility_slice(block, start + left, stride, samples[2 * i], failure) ||
                    !visibility_slice(block, start + (left + 1) % width, stride, samples[2 * i + 1], failure)) {
                    return false;
                }
            }
            // 640c656..640c7a9 后三项截断到字节，第一项接收余量。四个方向先加权再整除。
            weights[0] = 255 - weights[1] - weights[2] - weights[3];
            const auto bits = 8 / pack;
            const auto mask = (1u << bits) - 1;
            result.resize(input.clusters);
            for (std::size_t j = 0; j < result.size(); ++j) {
                unsigned sum = 0;
                for (std::size_t i = 0; i < 4; ++i) {
                    sum += weights[i] * ((samples[i][j / pack] >> ((j % pack) * bits)) & mask);
                }
                result[j] = static_cast<std::uint8_t>(sum / mask);
            }
            return true;
        }
    }

    namespace {
        /** @brief 分别累计单位方向响应和使用原始光色及静态增益的一次反射。 */
        void directional_response(View data,
            EnlightenTables::Input &input,
            const EnlightenEnvironment &environment,
            View visibility,
            EnlightenLayer &layer) {
            if (visibility.empty()) {
                return;
            }
            const auto &incident = environment.incident;
            input.reflected.resize(input.capacity);
            const auto block = data.subspan(input.block);
            const auto points = little<std::uint32_t>(block, 48);
            const auto prefix = little<std::uint32_t>(block, 64);
            for (std::size_t cluster = 0; cluster < visibility.size(); ++cluster) {
                const auto first = little<std::uint32_t>(block, prefix + cluster * 4);
                const auto end = little<std::uint32_t>(block, prefix + (cluster + 1) * 4);
                const float weight = visibility[cluster] * (1.f / 255.f);
                float sum = 0;
                std::array<float, 3> lighting{};
                for (auto group = first; group < end; ++group) {
                    // 6218c8d..6218d24 每组四点共用一个法线。第四个高字节不参与点积。
                    const auto base = points + std::size_t{group} * 16;
                    const auto normal = [&](std::size_t lane) {
                        return 1.f + block[base + lane * 4 + 3] * (-1.f / 127.f);
                    };
                    // 622f745..622f758 与 622455c..622461e。逐簇可见度分支四路相同，均值等于单路。
                    const auto cosine = incident[1] * normal(1) + incident[0] * normal(0) + incident[2] * normal(2);
                    const auto contribution = std::max(0.f, cosine) * weight;
                    sum += contribution;
                    for (std::size_t c = 0; c < lighting.size(); ++c) {
                        lighting[c] += contribution * environment.radiance[c];
                    }
                }
                // 6218898..62188c5 使用 RCPPS，保留其倒数精度。
                const float count = static_cast<float>(std::max(1u, end - first));
                const auto inverse = _mm_cvtss_f32(_mm_rcp_ss(_mm_set_ss(count)));
                const auto response = sum * inverse;
                layer.lit_clusters += response > 0;
                layer.response_sum += response;
                const auto albedo = layer.albedo.find({input.workspace, static_cast<std::uint32_t>(cluster)});
                if (albedo == layer.albedo.end()) {
                    continue;
                }
                // 622952d..622955a 和 6229715..6229720。只取方向光输入的线性贡献，不合入自发光。
                auto &rgb = input.reflected[cluster].emplace();
                for (std::size_t c = 0; c < rgb.size(); ++c) {
                    const auto encoded = albedo->second[c] * (1.f / 255.f);
                    rgb[c] = (lighting[c] * inverse) * (encoded * encoded);
                }
            }
            // 64079a0..6407d8c 顺序消耗子节点，允许引用前面已算出的归并结果，不重新归一化权重。
            const auto counts = std::size_t{little<std::uint32_t>(block, 68)} + 16;
            const auto weights = counts + input.capacity;
            std::size_t child = 0;
            for (std::size_t node = input.clusters; node < input.capacity; ++node) {
                const auto end = child + block[counts + node];
                std::array<float, 3> sum{};
                bool valid = true;
                for (; child < end; ++child) {
                    const auto weight = block[weights + child];
                    if (!weight) {
                        continue;
                    }
                    const auto &rgb = input.reflected[child];
                    if (!rgb) {
                        valid = false;
                        continue;
                    }
                    for (std::size_t c = 0; c < sum.size(); ++c) {
                        sum[c] += (*rgb)[c] * weight;
                    }
                }
                if (valid) {
                    for (auto &value : sum) {
                        value *= 1.f / 255.f;
                    }
                    input.reflected[node] = sum;
                }
            }
        }

        /** @brief 640da60..640dbba 静态初始化路径。缺少任一着色输入时整簇不发布。 */
        void static_albedo(const EnlightenTables::Input &input,
            const EnlightenShaders &shaders,
            const std::optional<EnlightenEnvironment> &environment,
            EnlightenLayer &layer) {
            auto item = input.distribution.begin();
            for (std::uint32_t cluster = 0; cluster < input.clusters; ++cluster) {
                std::array<float, 4> sum{};
                unsigned count = 0;
                bool valid = true;
                while (item != input.distribution.end() && item->cluster == cluster) {
                    const auto &key = input.materials[item->slot].key;
                    const std::array<float, 4> *albedo = nullptr;
                    if (key == enlighten_special_key) {
                        if (environment) {
                            albedo = &environment->special_albedo;
                        }
                    } else if (const auto record = shaders.find(key); record != shaders.end()) {
                        albedo = &record->second.albedo;
                    }
                    if (!albedo) {
                        valid = false;
                    } else {
                        for (std::size_t c = 0; c < 4; ++c) {
                            sum[c] += (*albedo)[c] * item->samples;
                        }
                    }
                    count += item->samples;
                    ++item;
                }
                if (!valid || !count) {
                    continue;
                }
                const auto inverse = 1.f / static_cast<float>(count);
                auto &packed = layer.albedo[{input.workspace, cluster}];
                for (std::size_t c = 0; c < 4; ++c) {
                    const auto value = sum[c] * inverse;
                    const auto encoded = c == 3 ? value : std::sqrt(value);
                    packed[c] = static_cast<std::uint8_t>(std::min(255.f, encoded * 255.f + 0.5f));
                }
            }
        }
    }

    namespace {
        void append_solver_directions(Bytes &packet) {
            for (const auto &axis : solver_directions()) {
                for (const float value : axis) {
                    const auto component = std::bit_cast<std::array<std::uint8_t, 4>>(value);
                    packet.insert(packet.end(), component.begin(), component.end());
                }
            }
        }

        /** @brief 6403cc0..6403d9b 定位每组输入和输出，640dc80 的四系数路径只累计普通列的一次反射。 */
        bool probe_transfer(View sh,
            std::uint32_t positions,
            const EnlightenTables &tables,
            EnlightenLayer &layer,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto groups = little<std::uint32_t>(sh, 8);
            const auto inputs = little<std::uint32_t>(sh, 12);
            const auto ids = 16ull + 16ull * groups;
            const auto capacities = ids + 16ull * inputs;
            const auto start = capacities + 4ull * inputs;
            if (start > sh.size() || groups > positions || inputs > UINT16_MAX) {
                return invalid_content(failure, "Frostbite GESH input table exceeds its block");
            }
            using Input = EnlightenTables::Input;
            std::vector<const Input *> ordinary(inputs);
            std::uint32_t environment_base = 0;
            auto &packet = layer.probe_transfer;
            const auto word = [&](std::uint32_t v) {
                const auto bytes = std::bit_cast<std::array<std::uint8_t, 4>>(v);
                packet.insert(packet.end(), bytes.begin(), bytes.end());
            };
            std::optional<std::uint32_t> environment;
            for (std::uint32_t i = 0; i < inputs; ++i) {
                std::array<std::uint8_t, 16> guid;
                std::ranges::copy(sh.subspan(ids + 16ull * i, 16), guid.begin());
                const auto capacity = little<std::uint32_t>(sh, capacities + 4ull * i);
                const auto found = tables.inputs.find(guid);
                if (found != tables.inputs.end()) {
                    if (found->second.capacity != capacity) {
                        return invalid_content(failure, "Frostbite GESH input capacity differs from GEIW");
                    }
                    ordinary[i] = &found->second;
                } else if (little<std::uint64_t>(guid, 0) == 0 && little<std::uint64_t>(guid, 8) == 0xfffffffeu) {
                    if (environment) {
                        return invalid_content(failure, "Frostbite GESH has duplicate environment buffers");
                    }
                    const auto slots = std::uint64_t{capacity} + 1;
                    const auto edge = static_cast<std::uint32_t>(std::sqrt(static_cast<double>(slots) / 8));
                    if (!std::has_single_bit(edge) || edge > 16 || slots != 8ull * edge * edge) {
                        return unavailable_content(failure, "Frostbite GESH environment extent is unsupported");
                    }
                    environment_base = 8 * ((256 - edge * edge) * 4 / 3);
                    environment = i;
                } else if (capacity || !std::ranges::all_of(guid, [](auto b) {
                    return b == 255;
                })) {
                    return unavailable_content(failure, "Frostbite GESH input has no matching GEIW workspace");
                }
            }
            std::vector<bool> assigned(positions);
            std::vector<Input::Response> colors;
            const auto &vectors = solver_directions();
            for (std::size_t group = 0; group < groups; ++group) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto at = 16 + group * 16;
                const auto rows = little<std::uint16_t>(sh, at);
                const auto cols = little<std::uint16_t>(sh, at + 2);
                const auto gains = at + little<std::uint32_t>(sh, at + 8);
                const auto slots = (gains + 2 * cols + 3) & ~std::size_t{3};
                const auto counts = slots + 4 * cols;
                const auto levels = counts + 4 * inputs;
                const auto weights = levels + 14;
                const auto pitch = (cols + 1u) / 2;
                const auto axes = weights + std::size_t{rows} * pitch;
                const auto output = (axes + std::size_t{rows} * cols + 3) & ~std::size_t{3};
                if (gains < start || !contains(sh, output, 4ull * rows) ||
                    little<std::uint16_t>(sh, at + 4) != inputs) {
                    return invalid_content(failure, "Frostbite GESH group ranges disagree with its source table");
                }
                if (cols && (sh[at + 6] || little<std::uint16_t>(sh, levels) != rows)) {
                    return unavailable_content(failure, "Frostbite GESH requires a different probe resolution");
                }
                if (!packet.empty()) {
                    word(rows);
                    word(cols);
                }
                colors.clear();
                for (std::uint32_t i = 0; i < inputs; ++i) {
                    const auto count = little<std::uint16_t>(sh, counts + 2 * i);
                    if (colors.size() + count > cols) {
                        return invalid_content(failure, "Frostbite GESH input span exceeds its columns");
                    }
                    const auto capacity = little<std::uint32_t>(sh, capacities + 4 * i);
                    for (std::size_t j = 0; j < count; ++j) {
                        const auto col = colors.size();
                        const auto slot = little<std::uint32_t>(sh, slots + 4 * col);
                        if (slot >= capacity && (ordinary[i] || environment == i || slot != UINT32_MAX)) {
                            return invalid_content(failure, "Frostbite GESH column references an invalid input slot");
                        }
                        if (environment == i) {
                            ++layer.probe_environment_columns;
                        }
                        const auto gain = little<std::uint16_t>(sh, gains + 2 * col) * (1.f / (225.f * 65535.f));
                        const auto *input = ordinary[i];
                        if (!input) {
                            colors.emplace_back(std::array<float, 3>{});
                        } else if (slot >= input->reflected.size() || !input->reflected[slot]) {
                            colors.emplace_back();
                        } else {
                            auto color = *input->reflected[slot];
                            for (auto &c : color) {
                                c *= gain;
                            }
                            colors.emplace_back(color);
                        }
                        if (!packet.empty()) {
                            const auto rgb = colors.back().value_or(std::array<float, 3>{});
                            word(std::bit_cast<std::uint32_t>(environment == i ? gain : rgb[0]));
                            word(std::bit_cast<std::uint32_t>(rgb[1]));
                            word(std::bit_cast<std::uint32_t>(rgb[2]));
                            word(environment == i ? environment_base + slot
                                                  : (colors.back() ? UINT32_MAX : UINT32_MAX - 1));
                        }
                    }
                }
                if (colors.size() != cols) {
                    return invalid_content(failure, "Frostbite GESH input spans do not cover its columns");
                }
                ++layer.probe_groups;
                layer.probe_terms += std::uint64_t{rows} * cols;
                for (std::size_t row = 0; row < rows; ++row) {
                    const auto index = little<std::uint32_t>(sh, output + row * 4);
                    if (index >= positions || assigned[index]) {
                        return invalid_content(failure, "Frostbite GESH output is repeated or outside the volume");
                    }
                    assigned[index] = true;
                    if (!packet.empty()) {
                        word(static_cast<std::uint32_t>(layer.probe_positions + index));
                    }
                    if (!cols) {
                        ++layer.empty_probe_rows;
                        continue;
                    }
                    bool resolved = true;
                    std::array<DirectionSample, 3> coefficients{};
                    // 640e310..640e538 每十六项分偶、奇列累加，尾组填零。640e793..640e7a9 按 RGB 各写 float4。
                    for (std::size_t block = 0; block < cols; block += 16) {
                        for (std::size_t parity = 0; parity < 2; ++parity) {
                            for (auto col = block + parity; col < block + 16 && col < cols; col += 2) {
                                const auto pair = sh[weights + row * pitch + col / 2];
                                const auto value = (pair >> (4 * parity)) & 15;
                                if (!value) {
                                    continue;
                                }
                                if (!colors[col]) {
                                    resolved = false;
                                    continue;
                                }
                                const auto &dir = vectors[sh[axes + row * cols + col]];
                                const auto weight = static_cast<float>(value * value);
                                for (std::size_t c = 0; c < 3; ++c) {
                                    const auto light = (*colors[col])[c];
                                    coefficients[c][0] += weight * light;
                                    for (std::size_t k = 0; k < 3; ++k) {
                                        coefficients[c][k + 1] += (weight * dir[k]) * light;
                                    }
                                }
                            }
                        }
                    }
                    if (resolved) {
                        ++layer.resolved_probe_rows;
                        bool positive = false;
                        for (const auto &channel : coefficients) {
                            positive |= channel[0] > 0;
                            for (std::size_t k = 0; k < 4; ++k) {
                                if (!std::isfinite(channel[k])) {
                                    return invalid_content(failure, "Frostbite GESH probe coefficients overflow");
                                }
                                layer.probe_peak[k] = std::max(layer.probe_peak[k], std::abs(channel[k]));
                            }
                        }
                        layer.positive_probe_rows += positive;
                    }
                }
                if (!packet.empty()) {
                    const auto matrix = sh.subspan(weights, axes - weights + std::size_t{rows} * cols);
                    packet.insert(packet.end(), matrix.begin(), matrix.end());
                    packet.resize((packet.size() + 3) & ~std::size_t{3});
                }
            }
            if (!std::ranges::all_of(assigned, [](bool v) {
                return v;
            })) {
                return invalid_content(failure, "Frostbite GESH outputs do not cover the probe volume");
            }
            return true;
        }

        /** @brief 核对数据库 +78h 的体积、位置和两段预计算输入。流式块由当前数据库的所属 TOC 解析。 */
        /** @brief 620d386、620eb81..620ee33。密集体积按源记录转置逆矩阵并换算两侧的局部衰减。
         * 图集地址保留为本层 GEPI 起点，运行时分配由 BF 渲染器负责。
         */
        bool append_dense_volume(View volume, Bytes &table, diagnostics::Failure &failure) {
            if (!(volume[234] & 4) || !volume[233]) {
                return true;
            }
            const auto component = [&](std::size_t offset) {
                return std::bit_cast<float>(little<std::uint32_t>(volume, offset));
            };
            std::array<std::uint32_t, 28> words{};
            for (std::size_t axis = 0; axis < 3; ++axis) {
                for (std::size_t column = 0; column < 4; ++column) {
                    const auto value = component(80 + column * 16 + axis * 4);
                    if (!std::isfinite(value)) {
                        return invalid_content(failure, "Non-finite BF dense probe transform");
                    }
                    words[4 * axis + column] = std::bit_cast<std::uint32_t>(value);
                }
                const auto x = component(16 + axis * 16);
                const auto y = component(20 + axis * 16);
                const auto z = component(24 + axis * 16);
                const auto length = std::sqrt(x * x + y * y + z * z);
                if (!std::isfinite(length) || length <= 0) {
                    return invalid_content(failure, "Invalid BF dense probe axis length");
                }
                for (std::size_t side = 0; side < 2; ++side) {
                    const auto falloff = component(176 + side * 16 + axis * 4) / length;
                    if (!std::isfinite(falloff)) {
                        return invalid_content(failure, "Non-finite BF dense probe falloff");
                    }
                    words[20 + 4 * side + axis] = std::bit_cast<std::uint32_t>(falloff);
                }
            }
            if (!std::isfinite(component(236)) || !std::isfinite(component(240))) {
                return invalid_content(failure, "Non-finite BF dense probe offset or strength");
            }
            words[12] = little<std::uint32_t>(volume, 228);
            words[14] = (volume[234] >> 4) & 1;
            for (std::size_t i = 0; i < 4; ++i) {
                words[16 + i] = little<std::uint32_t>(volume, 208 + 4 * i);
            }
            words[23] = little<std::uint32_t>(volume, 236);
            words[27] = little<std::uint32_t>(volume, 240);
            const auto bytes = std::bit_cast<std::array<std::uint8_t, 112>>(words);
            table.insert(table.end(), bytes.begin(), bytes.end());
            return true;
        }

        bool read_probe_volumes(ContentRead &read,
            const Body &body,
            const EnlightenTables &tables,
            EnlightenLayer &layer,
            diagnostics::Failure &failure) {
            const auto data = tables.data;
            const auto count = little<std::uint32_t>(data, 120);
            const auto base = little<std::uint64_t>(data, 124);
            constexpr std::size_t stride = 0x130;
            if (count && (base < 240 || !contains(data, base, std::uint64_t{count} * stride))) {
                return invalid_content(failure, "Frostbite Enlighten probe volume table exceeds the database");
            }
            std::uint64_t embedded_positions = 0;
            Bytes remapped, dense;
            for (std::size_t index = 0; index < count; ++index) {
                if (read.stop().stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto volume = data.subspan(base + index * stride, stride);
                const auto positions = little<std::uint32_t>(volume, 224);
                const auto xy = std::uint64_t{little<std::uint32_t>(volume, 208)} * little<std::uint32_t>(volume, 212);
                const auto points = little<std::uint64_t>(volume, 252);
                if (!positions || xy > positions || xy * little<std::uint32_t>(volume, 216) != positions ||
                    little<std::uint32_t>(volume, 228) != layer.probe_positions || points < 240 ||
                    !contains(data, points, std::uint64_t{positions} * 16)) {
                    return invalid_content(failure, "Frostbite Enlighten probe grid and position range disagree");
                }
                // 61dcb5d..61dcbb9 检查 +ea 的 bit 1，以 +114 和 +128 提交分块标识和长度。
                const bool streamed = (volume[234] & 2) != 0;
                const auto record = little<std::uint64_t>(volume, 268);
                Body chunk;
                View source = data;
                if (streamed) {
                    const auto size = little<std::uint32_t>(volume, 296);
                    if (record || size < 272) {
                        return invalid_content(failure, "Frostbite streamed probe set has an invalid header");
                    }
                    if (!read.body(body.ref, chunk_type, hex_bytes(volume.subspan(276, 16)), chunk, failure, size)) {
                        return false;
                    }
                    source = chunk.bytes;
                } else if (record < 240) {
                    return invalid_content(failure, "Frostbite embedded probe set has no data");
                }
                if (!contains(source, record, 256)) {
                    return invalid_content(failure, "Frostbite probe set exceeds its source");
                }
                const auto header = source.subspan(record, 256);
                if (!std::ranges::equal(header.first(16), volume.first(16)) ||
                    little<std::uint32_t>(header, 16) != positions || little<std::uint32_t>(header, 20) != positions) {
                    return invalid_content(
                        failure, "Frostbite probe set identity or position count disagrees with its volume");
                }
                const auto sh_size = little<std::uint32_t>(header, 216);
                const auto pi_size = little<std::uint32_t>(header, 232);
                const auto sh = streamed ? 272ull : little<std::uint64_t>(header, 208);
                const auto pi = streamed ? sh + sh_size : little<std::uint64_t>(header, 224);
                if (!contains(source, sh, sh_size) || !contains(source, pi, pi_size) ||
                    (streamed && pi + pi_size != source.size()) || sh_size < 32 ||
                    pi_size < 16 + std::uint64_t{positions} * 17 || little<std::uint32_t>(source, sh) != 0x48534547u ||
                    little<std::uint32_t>(source, pi) != 0x49504547u ||
                    little<std::uint32_t>(source, pi + 12) != positions) {
                    return invalid_content(
                        failure, "Frostbite Enlighten GESH or GEPI range, signature or count is invalid");
                }
                if (little<std::uint32_t>(source, sh + 4) != 40 || little<std::uint32_t>(source, pi + 4) != 40 ||
                    little<std::uint32_t>(source, pi + 8) != 4) {
                    return unavailable_content(failure, "Frostbite Enlighten probe set encoding is unsupported");
                }
                if (little<std::uint16_t>(header, 236) != 18 || little<std::uint32_t>(header, 24) != 4 ||
                    little<std::uint32_t>(header, 28) != 4 || little<std::uint32_t>(header, 60) != 0x03020100u) {
                    return unavailable_content(failure, "Frostbite probe basis layout is unsupported");
                }
                // 61dc526..61dc727，bit 3 置位时直接寻址，否则先读体积 +104h 的映射。
                const bool direct = (volume[234] & 8) != 0;
                const auto mapping = little<std::uint64_t>(volume, 260);
                if (!direct && (mapping < 240 || !contains(data, mapping, 4ull * positions))) {
                    return invalid_content(failure, "Frostbite GEPI remap exceeds the probe database");
                }
                if (layer.probe_positions + positions > UINT32_MAX) {
                    return unavailable_content(failure, "Frostbite probe output exceeds storage range");
                }
                for (std::size_t i = 0; i < positions; ++i) {
                    const auto mapped_position =
                        direct ? static_cast<std::uint32_t>(i) : little<std::uint32_t>(data, mapping + 4 * i);
                    if (mapped_position >= positions) {
                        return invalid_content(failure, "Frostbite GEPI remap exceeds its probe volume");
                    }
                    const auto coefficients = source.subspan(pi + 16 + 16ull * mapped_position, 16);
                    // 640cc18..640cc34 的 ff 标志需要外部九系数数据，不能作为普通输入处理。
                    const bool external = !direct && source[pi + 16 + 16ull * positions + mapped_position] == 255;
                    layer.external_probe_rows += external;
                    if (!layer.probe_transfer.empty()) {
                        const auto id =
                            external ? UINT32_MAX : static_cast<std::uint32_t>(layer.probe_positions + mapped_position);
                        const auto bits = std::bit_cast<std::array<std::uint8_t, 4>>(id);
                        remapped.insert(remapped.end(), bits.begin(), bits.end());
                        remapped.insert(remapped.end(), coefficients.begin(), coefficients.end());
                    }
                }
                if (!layer.probe_transfer.empty() && !append_dense_volume(volume, dense, failure)) {
                    return false;
                }
                if (!probe_transfer(source.subspan(sh, sh_size), positions, tables, layer, failure, read.stop())) {
                    return false;
                }
                if (streamed) {
                    ++layer.streamed_volumes;
                } else {
                    ++layer.inline_volumes;
                    embedded_positions += positions;
                }
                layer.probe_positions += positions;
            }
            if (!layer.probe_transfer.empty()) {
                auto &packet = layer.probe_transfer;
                packet.insert(packet.end(), remapped.begin(), remapped.end());
                const auto count_bytes =
                    std::bit_cast<std::array<std::uint8_t, 4>>(static_cast<std::uint32_t>(layer.probe_positions));
                packet.insert(packet.end(), count_bytes.begin(), count_bytes.end());
                packet.insert(packet.end(), dense.begin(), dense.end());
                const auto volume_count =
                    std::bit_cast<std::array<std::uint8_t, 4>>(static_cast<std::uint32_t>(dense.size() / 112));
                packet.insert(packet.end(), volume_count.begin(), volume_count.end());
            }
            if (embedded_positions != little<std::uint32_t>(data, 132)) {
                return invalid_content(failure, "Frostbite embedded probe totals disagree with the database");
            }
            return true;
        }

        /** @brief 619238d..6192426 和 61924c4..6192544。只复核重定位表及相对区间，不改写分块。 */
        bool grid_section(View &block, std::uint32_t tag, View &section, diagnostics::Failure &failure) {
            if (block.size() < 8 || little<std::uint32_t>(block, 0) != 0x45585452) {
                return invalid_content(failure, "Missing BF grid RTXE header");
            }
            const auto skip = 8ull + little<std::uint32_t>(block, 4);
            if (!contains(block, skip, 8) || little<std::uint32_t>(block, skip) != tag) {
                return invalid_content(failure, "Unexpected BF grid section tag");
            }
            const auto size = little<std::uint32_t>(block, skip + 4);
            const auto table = skip + 8 + size;
            if (!contains(block, table, 8) || little<std::uint32_t>(block, table) != tag + 2) {
                return invalid_content(failure, "Missing BF grid relocation table");
            }
            const auto bytes = little<std::uint32_t>(block, table + 4);
            if (bytes % 4 || !contains(block, table + 8, bytes)) {
                return invalid_content(failure, "Invalid BF grid relocation table size");
            }
            section = block.subspan(skip + 8, size);
            for (std::size_t i = 0; i < bytes; i += 4) {
                const auto field = little<std::uint32_t>(block, table + 8 + i);
                if (!contains(section, field, 8) || !little<std::uint64_t>(section, field) ||
                    little<std::uint64_t>(section, field) >= section.size()) {
                    return invalid_content(failure, "BF probe grid relocation exceeds section");
                }
            }
            block = block.subspan(table + 8 + bytes);
            return true;
        }

        struct GridVolume {
            std::uint32_t base, count;
        };
        struct GridSlice {
            std::vector<GridVolume> volumes;
            std::uint32_t rows = 0;
        };

        /** @brief 每格保留分支节点、八点地址和反向写入列表，局部砖号与运行时图集位置分离。 */
        struct GridCell {
            std::vector<std::uint32_t> levels;
            std::uint32_t slots = 0;
            std::vector<GridSlice> slices;
            Bytes packet;

            void append(std::uint32_t value) {
                const auto bytes = std::bit_cast<std::array<std::uint8_t, 4>>(value);
                packet.insert(packet.end(), bytes.begin(), bytes.end());
            }

            void append(View data) {
                packet.insert(packet.end(), data.begin(), data.end());
            }

            bool topology(View index, std::size_t blocks, diagnostics::Failure &failure) {
                const auto origin = little<std::uint64_t>(index, 8);
                const auto nodes = little<std::uint32_t>(index, 16);
                const auto tree = little<std::uint64_t>(index, 20);
                const auto addresses = little<std::uint32_t>(index, 28);
                const auto lookup = little<std::uint64_t>(index, 32);
                const auto mapping = little<std::uint64_t>(index, 52);
                if (!nodes || !addresses || !tree || !lookup || !mapping || !contains(index, tree, 16ull * nodes) ||
                    !contains(index, lookup, 4ull * addresses) || !contains(index, mapping, 32)) {
                    return invalid_content(failure, "Invalid BF probe grid topology");
                }
                const auto bricks = little<std::uint32_t>(index, origin + 24);
                if (!bricks || bricks > 65536 || little<std::uint32_t>(index, origin + 28) != 8) {
                    return unavailable_content(failure, "Unsupported BF probe grid brick layout");
                }
                slots = little<std::uint32_t>(index, mapping);
                const auto spans = little<std::uint64_t>(index, mapping + 12);
                const auto links = little<std::uint32_t>(index, mapping + 20);
                const auto targets = little<std::uint64_t>(index, mapping + 24);
                if (!slots || !spans || !targets || !contains(index, spans, 8ull * slots) ||
                    !contains(index, targets, 4ull * links)) {
                    return invalid_content(failure, "Invalid BF grid scatter table");
                }
                levels.assign(bricks, UINT32_MAX);
                append(index.subspan(origin, 16));
                append(nodes);
                append(addresses);
                append(bricks);
                append(slots);
                append(links);
                append(static_cast<std::uint32_t>(blocks));
                append(index.subspan(tree, 16ull * nodes));
                append(index.subspan(lookup, 4ull * addresses));
                append(index.subspan(spans, 8ull * slots));
                append(index.subspan(targets, 4ull * links));
                return true;
            }

            bool payload(View data, std::size_t level, diagnostics::Failure &failure) {
                const auto bricks = little<std::uint32_t>(data, 20);
                const auto ids = little<std::uint64_t>(data, 24);
                const auto virtual_count = little<std::uint32_t>(data, 52);
                const auto virtuals = little<std::uint64_t>(data, 56);
                const auto stitching_count = little<std::uint32_t>(data, 76);
                const auto stitching = little<std::uint64_t>(data, 80);
                if (!bricks || !ids || !contains(data, ids, 4ull * bricks) ||
                    (virtual_count && (!virtuals || !contains(data, virtuals, 16ull * virtual_count))) ||
                    (stitching_count && (!stitching || !contains(data, stitching, 16ull * stitching_count)))) {
                    return invalid_content(failure, "Invalid BF grid brick or interpolation table");
                }
                for (std::size_t i = 0; i < bricks; ++i) {
                    const auto id = little<std::uint32_t>(data, ids + 4 * i);
                    if (id >= levels.size() || levels[id] != UINT32_MAX) {
                        return invalid_content(failure, "Invalid or repeated BF grid brick");
                    }
                    levels[id] = static_cast<std::uint32_t>(level);
                }
                const auto &slice = slices[level];
                append(slice.rows);
                append(virtual_count);
                append(stitching_count);
                if (slice.rows) {
                    const auto table = little<std::uint64_t>(data, 44);
                    auto at = little<std::uint64_t>(data, table + 4);
                    for (const auto &volume : slice.volumes) {
                        for (std::uint32_t i = 0; i < volume.count; ++i) {
                            const auto slot = little<std::uint32_t>(data, at);
                            if (slot >= slots) {
                                return invalid_content(failure, "Invalid BF grid transfer slot");
                            }
                            append(volume.base + i);
                            append(slot);
                            at += 4;
                        }
                    }
                }
                if (virtual_count) {
                    append(data.subspan(virtuals, 16ull * virtual_count));
                }
                if (stitching_count) {
                    append(data.subspan(stitching, 16ull * stitching_count));
                }
                return true;
            }
        };

        /** @brief PIPC 表按块划分体积标识，块内位置由 +80 的偏移和数据库位置数共同确定。 */
        bool grid_ranges(View index,
            const EnlightenGrid &grid,
            const EnlightenGrid::Cell &cell,
            const std::map<std::string, GridVolume> &positions,
            std::set<std::string> &resolved,
            GridCell &output,
            diagnostics::Failure &failure) {
            if (index.size() < 112 || little<std::uint32_t>(index, 0) != 12 || little<std::uint32_t>(index, 4) != 2) {
                return unavailable_content(failure, "Unsupported BF grid index version");
            }
            const auto origin = little<std::uint64_t>(index, 8);
            const auto levels = little<std::uint32_t>(index, 40);
            const auto count = little<std::uint32_t>(index, 60);
            const auto ids = little<std::uint64_t>(index, 64);
            const auto slices = little<std::uint64_t>(index, 72);
            const auto offsets = little<std::uint64_t>(index, 80);
            if (!origin || !contains(index, origin, 32) || levels < cell.blocks.size() || !slices ||
                !contains(index, slices, 12ull * levels) ||
                (count &&
                    (!ids || !offsets || !contains(index, ids, 16ull * count) ||
                        !contains(index, offsets, 4ull * count)))) {
                return invalid_content(failure, "Invalid BF probe grid index ranges");
            }
            for (std::size_t axis = 0; axis < 4; ++axis) {
                const auto value = std::bit_cast<float>(little<std::uint32_t>(index, origin + axis * 4));
                const auto expected = axis == 3 ? grid.edge : grid.edge * cell.coordinates[(axis + 1) % 3];
                if (value != expected) {
                    return invalid_content(failure, "BF probe grid origin or size disagrees with its world cell");
                }
            }
            for (std::size_t level = 0; level < levels; ++level) {
                const auto at = slices + 12 * level;
                const auto first = little<std::uint32_t>(index, at);
                const auto length = little<std::uint32_t>(index, at + 4);
                // 27309814 62127c1、6212842 按块序号取首项和长度。+8 可跳号，不能当作块序号校验。
                if (first > count || length > count - first) {
                    return invalid_content(failure, "Invalid BF grid volume slice");
                }
                auto &slice = output.slices.emplace_back();
                std::uint64_t rows = 0;
                for (std::size_t i = first; i < first + length; ++i) {
                    if (little<std::uint32_t>(index, offsets + 4 * i) != rows) {
                        return invalid_content(failure, "BF grid volume offset disagrees with the database");
                    }
                    const auto key = hex_bytes(index.subspan(ids + 16 * i, 16));
                    const auto found = positions.find(key);
                    if (found != positions.end()) {
                        if (!resolved.insert(key).second) {
                            return invalid_content(failure, "Repeated BF grid volume reference");
                        }
                        slice.volumes.push_back(found->second);
                        rows += found->second.count;
                    }
                }
                if (rows > UINT32_MAX || (rows && level >= cell.blocks.size())) {
                    return invalid_content(failure, "Missing BF probe grid data block");
                }
                slice.rows = static_cast<std::uint32_t>(rows);
            }
            return output.topology(index, cell.blocks.size(), failure);
        }

        bool read_probe_grid(ContentRead &read,
            const EnlightenGrid &grid,
            View data,
            EnlightenLayer &layer,
            diagnostics::Failure &failure) {
            std::map<std::string, GridVolume> positions;
            const auto start = little<std::uint64_t>(data, 124);
            const auto count = little<std::uint32_t>(data, 120);
            for (std::size_t i = 0; i < count; ++i) {
                const auto volume = data.subspan(start + 304 * i, 304);
                if ((volume[234] & 2) &&
                    !positions
                        .emplace(hex_bytes(volume.first(16)),
                            GridVolume{little<std::uint32_t>(volume, 228), little<std::uint32_t>(volume, 224)})
                        .second) {
                    return invalid_content(failure, "Repeated BF streamed volume identity");
                }
            }
            std::set<std::string> resolved;
            std::uint64_t rows = 0, blocks = 0;
            Bytes packet;
            if (!layer.probe_transfer.empty()) {
                const std::array header{grid.component, grid.index, grid.layer, grid.initial_index};
                const auto bytes = std::bit_cast<std::array<std::uint8_t, 16>>(header);
                packet.assign(bytes.begin(), bytes.end());
            }
            for (const auto &cell : grid.cells) {
                GridCell output;
                for (std::size_t i = 0; i < cell.blocks.size(); ++i) {
                    if (read.stop().stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto &[key, size] = cell.blocks[i];
                    Body source;
                    if (!read.body(grid.owner, chunk_type, key, source, failure, size)) {
                        return false;
                    }
                    View block = source.bytes;
                    if (!i) {
                        View index;
                        if (!grid_section(block, 0x43504950, index, failure) ||
                            !grid_ranges(index, grid, cell, positions, resolved, output, failure)) {
                            return false;
                        }
                    }
                    View payload;
                    if (!grid_section(block, 0x43504250, payload, failure)) {
                        return false;
                    }
                    if (!block.empty() || payload.size() < 96 || little<std::uint32_t>(payload, 0) != 14 ||
                        little<std::uint32_t>(payload, 8) != 4) {
                        return unavailable_content(failure, "Unsupported BF probe grid block");
                    }
                    const auto table = little<std::uint64_t>(payload, 44);
                    if (little<std::uint32_t>(payload, 4) != i || (table && !contains(payload, table, 12)) ||
                        (table ? little<std::uint32_t>(payload, table) : 0) != output.slices[i].rows) {
                        return invalid_content(failure, "BF grid position table disagrees with its streamed volumes");
                    }
                    if (output.slices[i].rows) {
                        const auto offset = little<std::uint64_t>(payload, table + 4);
                        if (!offset || !contains(payload, offset, 4ull * output.slices[i].rows)) {
                            return invalid_content(failure, "BF grid position indices exceed the block");
                        }
                    }
                    if (!output.payload(payload, i, failure)) {
                        return false;
                    }
                    rows += output.slices[i].rows;
                    ++blocks;
                }
                if (std::ranges::contains(output.levels, UINT32_MAX)) {
                    return invalid_content(failure, "BF probe grid lacks brick levels");
                }
                if (!layer.probe_transfer.empty()) {
                    for (const auto level : output.levels) {
                        output.append(level);
                    }
                    packet.insert(packet.end(), output.packet.begin(), output.packet.end());
                }
            }
            if (!packet.empty()) {
                layer.grid_transfers.push_back(std::move(packet));
            }
            layer.grid_cells += grid.cells.size();
            layer.grid_blocks += blocks;
            layer.grid_rows += rows;
            layer.grid_volumes += resolved.size();
            return true;
        }
    }

    bool collect_probe_grids(const Ebx &ebx,
        const asset::AssetRef &owner,
        std::size_t object,
        std::vector<EnlightenGrid> &grids,
        diagnostics::Failure &failure) {
        View entries;
        if (!contains(ebx.bytes.first(ebx.data_end), object, 72)) {
            return invalid_content(failure, "Truncated BF grid component");
        }
        if (!ebx.array(object + 48, 48, entries, failure)) {
            return false;
        }
        for (std::size_t i = 0; i < entries.size(); i += 48) {
            View layers;
            if (!ebx.array(entries.data() - ebx.bytes.data() + i + 16, 24, layers, failure)) {
                return false;
            }
            for (std::size_t j = 0; j < layers.size(); j += 24) {
                View cells;
                if (!ebx.array(layers.data() - ebx.bytes.data() + j, 32, cells, failure)) {
                    return false;
                }
                if (cells.empty()) {
                    continue;
                }
                EnlightenGrid grid;
                grid.owner = owner;
                if (object > UINT32_MAX || i / 48 > UINT32_MAX || j / 24 > UINT32_MAX) {
                    return invalid_content(failure, "BF grid component exceeds EBX offset range");
                }
                grid.component = static_cast<std::uint32_t>(object);
                grid.index = static_cast<std::uint32_t>(i / 48);
                // b803460 与 b71c1c0 共享 fbeaf54b，分别位于组件 +38h 和初始输入 +0。
                grid.initial_index = little<std::uint32_t>(ebx.bytes, object + 56);
                grid.layer = static_cast<std::uint32_t>(j / 24);
                grid.database = hex_bytes(layers.subspan(j + 8, 16));
                grid.edge = std::bit_cast<float>(little<std::uint32_t>(entries, i + 12));
                if (!std::isfinite(grid.edge) || grid.edge <= 0) {
                    return invalid_content(failure, "Invalid BF probe grid extent");
                }
                for (std::size_t k = 0; k < cells.size(); k += 32) {
                    const auto at = cells.data() - ebx.bytes.data() + k;
                    View sizes, keys;
                    if (!ebx.array(at, 4, sizes, failure) || !ebx.array(at + 8, 16, keys, failure)) {
                        return false;
                    }
                    if (sizes.size() / 4 != keys.size() / 16 || sizes.empty()) {
                        return invalid_content(failure, "BF probe grid chunk sizes and identifiers disagree");
                    }
                    auto &cell = grid.cells.emplace_back();
                    for (int axis = 0; axis < 3; ++axis) {
                        cell.coordinates[axis] =
                            std::bit_cast<std::int32_t>(little<std::uint32_t>(cells, k + 16 + 4 * axis));
                    }
                    for (std::size_t block = 0; block < keys.size() / 16; ++block) {
                        cell.blocks.emplace_back(
                            hex_bytes(keys.subspan(block * 16, 16)), little<std::uint32_t>(sizes, block * 4));
                    }
                }
                grids.push_back(std::move(grid));
            }
        }
        return true;
    }

    bool read_enlighten_layer(ContentRead &read,
        const EnlightenShaders &shaders,
        const std::optional<EnlightenEnvironment> &environment,
        std::span<const EnlightenGrid> grids,
        EnlightenLayer &layer,
        diagnostics::Failure &failure) {
        Body body;
        EnlightenTables tables;
        if (!read.body(layer.owner, enlighten_database_type, layer.database, body, failure) ||
            !enlighten_tables(body, body.bytes, tables, failure, read.stop())) {
            return false;
        }
        tables.replace_lower_hemisphere = environment && environment->distant.lower_hemisphere.has_value();
        layer.single_direction_pair = tables.single_direction_pair;
        layer.lightmap_exposure = tables.lightmap_exposure;
        layer.fp16_gain = tables.fp16_gain;
        layer.shader_keys = std::move(tables.shader_keys);
        for (const auto &[guid, input] : tables.inputs) {
            static_albedo(input, shaders, environment, layer);
            layer.material_slots += input.materials.size();
            for (const auto &material : input.materials) {
                if (material.key == enlighten_special_key) {
                    ++layer.special_slots;
                }
            }
            for (const auto &item : input.distribution) {
                layer.material_samples += item.samples;
            }
        }
        const auto base = little<std::uint64_t>(tables.data, 92);
        const auto lookup = tables.lookup;
        std::vector<std::array<float, 4>> transforms;
        transforms.reserve(tables.transforms.size() / 16);
        for (std::size_t offset = 0; offset < tables.transforms.size(); offset += 16) {
            if (read.stop().stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            auto &uv = transforms.emplace_back();
            for (std::size_t c = 0; c < 4; ++c) {
                uv[c] = std::bit_cast<float>(little<std::uint32_t>(tables.transforms, offset + 4 * c));
                if (!std::isfinite(uv[c])) {
                    return invalid_content(failure, "Frostbite Enlighten placement has a non-finite UV transform");
                }
            }
        }
        // 50d0757、50d07dc..50d07ec 从各记录 +8 连续复制 count 个 u32。
        // 索引表间的对齐填充不参与变换选择。只校验记录实际引用的部分。
        std::vector<std::uint32_t> mappings(tables.values.size() / 4);
        std::vector<EnlightenLayer::Entry> entries;
        entries.reserve(lookup.size() / 32);
        for (std::size_t at = 0; at < lookup.size(); at += 32) {
            const auto first = (little<std::uint64_t>(lookup, at + 8) - base) / 4;
            const auto count = little<std::uint32_t>(lookup, at + 4);
            for (std::size_t i = first; i < first + count; ++i) {
                const auto index = little<std::uint32_t>(tables.values, 4 * i);
                if ((index & 0x7fffffffu) >= transforms.size()) {
                    return unavailable_content(
                        failure, "Frostbite Enlighten placement uses an unresolved transform index");
                }
                mappings[i] = index;
            }
            entries.push_back({little<std::uint32_t>(lookup, at), first, count});
        }
        if (environment) {
            const auto &incident = environment->incident;
            const std::array sun{-incident[0], -incident[1], -incident[2]};
            Bytes visibility;
            for (auto &[id, input] : tables.inputs) {
                if (read.stop().stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (!directional_visibility(tables, input, sun, visibility, failure)) {
                    return false;
                }
                layer.clusters += input.clusters;
                directional_response(tables.data, input, *environment, visibility, layer);
                layer.sampled += visibility.size();
                layer.exposed += std::ranges::count_if(visibility, [](auto value) {
                    return value != 0;
                });
            }
        }
        if (environment && layer.initially_enabled && little<std::uint32_t>(tables.data, 120)) {
            append_solver_directions(layer.probe_transfer);
        }
        if (!read_probe_volumes(read, body, tables, layer, failure)) {
            return false;
        }
        if (layer.streamed_volumes && layer.initially_enabled) {
            const auto database = hex_bytes(tables.data.subspan(56, 16));
            for (const auto &grid : grids) {
                if (grid.database == database && !read_probe_grid(read, grid, tables.data, layer, failure)) {
                    return false;
                }
            }
        }
        if (environment && layer.initially_enabled && little<std::uint32_t>(tables.data, 0) <= UINT16_MAX &&
            little<std::uint32_t>(tables.data, 4) <= UINT16_MAX) {
            auto &packet = layer.transfer.emplace(tables.data.begin(), tables.data.begin() + 8);
            // 641da9f..641db13。只有声明 FP16 的数据库提供有效增益，负值表示不可写该格式。
            const auto gain = std::bit_cast<std::array<std::uint8_t, 4>>(tables.fp16_gain.value_or(-1.f));
            packet.insert(packet.end(), gain.begin(), gain.end());
            packet.insert(packet.end(), {static_cast<std::uint8_t>(tables.scale_direction), 0, 0, 0});
            append_solver_directions(packet);
        }
        const auto start = little<std::uint64_t>(tables.data, 112);
        for (std::size_t offset = 0; offset < tables.workspaces.size(); offset += 272) {
            if (!(little<std::uint32_t>(tables.workspaces, offset + 264) & 2u)) {
                continue;
            }
            EnlightenSolver solver;
            if (!enlighten_solver(tables, start + offset, solver, failure, read.stop(), &layer.transfer)) {
                return false;
            }
            if (!solver.source) {
                layer.transfer.reset();
                ++layer.unresolved;
                continue;
            }
            ++layer.regions;
            const auto indices = tables.placement_indices[offset / 272];
            for (std::size_t pos = 0; pos < indices.size(); pos += 4) {
                ++entries[little<std::uint32_t>(indices, pos)].region_count;
            }
            layer.texels += solver.texels;
            layer.terms += solver.terms;
            layer.sentinels += solver.sentinels;
            layer.environment_terms += solver.environment_terms;
            layer.environment_coverage.affected += solver.environment_coverage.affected;
            layer.environment_coverage.readback += solver.environment_coverage.readback;
            layer.resolved_texels += solver.resolved_texels;
            layer.positive_texels += solver.positive_texels;
            layer.irradiance.packed += solver.irradiance.packed;
            layer.irradiance.positive += solver.irradiance.positive;
            layer.irradiance.clipped += solver.irradiance.clipped;
            layer.directions.resolved += solver.directions.resolved;
            layer.directions.positive += solver.directions.positive;
            layer.directions.response_sum += solver.directions.response_sum;
            layer.directions.clamped += solver.directions.clamped;
            layer.directions.expanded += solver.directions.expanded;
            layer.directions.uncovered += solver.directions.uncovered;
            for (std::size_t c = 0; c < layer.directions.encoded_sum.size(); ++c) {
                layer.directions.encoded_sum[c] += solver.directions.encoded_sum[c];
                layer.directions.packed_sum[c] += solver.directions.packed_sum[c];
            }
            for (std::size_t c = 0; c < layer.peak_reflected.size(); ++c) {
                layer.irradiance.peak[c] = std::max(layer.irradiance.peak[c], solver.irradiance.peak[c]);
                layer.peak_reflected[c] = std::max(layer.peak_reflected[c], solver.peak_reflected[c]);
            }
        }
        layer.mappings = std::move(mappings);
        layer.transforms = std::move(transforms);
        layer.entries = std::move(entries);
        return true;
    }

    std::optional<std::uint32_t> enlighten_key(View guid, const asset::SceneTransform &world) {
        if (guid.size() != 16) {
            return {};
        }
        // 27309814 RVA 61da550..61da971。先按原指令执行两次倒平方根迭代，负行列式仅反转第一列。
        float axes[3][3]{};
        float scales[3]{};
        for (int i = 0; i < 3; ++i) {
            const auto *v = world.data() + 4 * i;
            const float s = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
            if (!(s > 0) || !std::isfinite(s)) {
                return {};
            }
            scales[i] = std::sqrt(s);
            const float inv = refined_inverse_length(s);
            for (int j = 0; j < 3; ++j) {
                axes[i][j] = v[j] * inv;
            }
        }
        const float det = (world[1] * world[6] - world[2] * world[5]) * world[8] +
            (world[2] * world[4] - world[0] * world[6]) * world[9] +
            (world[0] * world[5] - world[1] * world[4]) * world[10];
        if (!std::isfinite(det) || det == 0) {
            return {};
        }
        if (det < 0) {
            for (auto &x : axes[0]) {
                x = -x;
            }
        }
        float rotation[4]{};
        const auto trace = axes[0][0] + axes[1][1] + axes[2][2];
        if (trace > 0) {
            const auto root = std::sqrt(trace + 1.0f);
            rotation[3] = root * 0.5f;
            for (int i = 0; i < 3; ++i) {
                const int j = (i + 1) % 3, k = (i + 2) % 3;
                rotation[i] = (axes[j][k] - axes[k][j]) * (0.5f / root);
            }
        } else {
            const int i = axes[0][0] > axes[1][1] && axes[0][0] > axes[2][2] ? 0 : axes[1][1] > axes[2][2] ? 1 : 2;
            const int j = (i + 1) % 3, k = (i + 2) % 3;
            const auto root = std::sqrt((axes[i][i] - (axes[j][j] + axes[k][k])) + 1.0f);
            rotation[i] = root * 0.5f;
            rotation[j] = (axes[i][j] + axes[j][i]) * (0.5f / root);
            rotation[k] = (axes[i][k] + axes[k][i]) * (0.5f / root);
            rotation[3] = (axes[j][k] - axes[k][j]) * (0.5f / root);
        }
        // RVA 61da974..61daa69。负数同样加正偏置后向零截断。FNV-1 输入含 GUID、十个小端整数和符号掩码。
        std::array<std::int32_t, 11> words{};
        for (std::size_t i = 0; i < 10; ++i) {
            const auto value = i < 3 ? world[12 + i] * 100.0f
                : i < 7              ? rotation[i - 3] * 10000.0f
                                     : scales[i - 7] * 100.0f;
            const float biased = value + 0.4999f;
            if (!(biased >= -2147483648.0f && biased < 2147483648.0f)) {
                return {};
            }
            words[i] = static_cast<std::int32_t>(biased);
        }
        words[10] = det < 0 ? -1 : 0;
        std::uint32_t hash = 0x811c9dc5;
        for (auto byte : guid) {
            hash = hash * 0x1000193u ^ byte;
        }
        for (auto word : words) {
            for (int shift = 0; shift < 32; shift += 8) {
                hash = hash * 0x1000193u ^ ((static_cast<std::uint32_t>(word) >> shift) & 255u);
            }
        }
        return hash;
    }
}

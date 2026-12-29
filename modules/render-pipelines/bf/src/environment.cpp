#include "frame.hpp"
#include <qcodex/asset/scene.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/pipeline/bf_programs.hpp>
#include <qcodex/render/camera.hpp>
#include <qcodex/render/spatial.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace qcodex::pipeline::bf {
    using namespace render;
    namespace {
        using Row = std::array<float, 4>;

        /// @brief 一组最多 64 行。组头相对于本层字节流，行偏移相对于本组。
        using Batch = std::array<std::uint32_t, 4>;

        // 5129cf0。四个角的有向立体角，用单精度重现预计算表的相减顺序。
        float cube_solid_angle(float x, float y, float step) {
            const auto corner = [](float u, float v) {
                return std::atan2(u * v, std::sqrt(u * u + v * v + 1.0f));
            };
            return corner(x - step, y - step) - corner(x - step, y + step) - corner(x + step, y - step) +
                corner(x + step, y + step);
        }

        /// @brief 512a1e0。首项是源图立体角，其后 16×16 项修正镜面采样的 LOD。
        template<unsigned Width> const auto &reflection_angles() {
            static const auto angles = [] {
                std::array<float, 257> result{};
                result[0] = cube_solid_angle(0.5f, 0.5f, 1.0f / Width);
                constexpr float step = 1.0f / 32;
                const auto center = cube_solid_angle(0.5f, 0.5f, step);
                for (unsigned y = 0; y < 16; ++y) {
                    for (unsigned x = 0; x < 16; ++x) {
                        const auto area = cube_solid_angle(0.5f + float(x) * step, 0.5f + float(y) * step, step);
                        result[1 + y * 16 + x] = 0.5f * std::log2(center / area);
                    }
                }
                return result;
            }();
            return angles;
        }

        /// @brief 远景镜面卷积取独立的面序、缩小边界和样点分布。
        void append_reflection_cube(
            PassPlan &plan, const PassSource &source, const std::string &root, const std::string &cube) {
            const auto angles = root + "/reflection-angles";
            const auto kernel = root + "/reflection-kernel";
            const auto tail = root + "/reflection-tail";
            const auto target = root + "/reflection-cube";
            upload_storage(plan, angles, reflection_angles<128>());
            constexpr auto usage =
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            plan.resources.emplace_back(kernel, PassImage{{{32, 5}, VK_FORMAT_R32G32B32A32_SFLOAT, usage}});
            plan.resources.emplace_back(tail, PassImage{{{85, 6}, VK_FORMAT_R16G16B16A16_SFLOAT, usage}});
            plan.resources.emplace_back(target, PassImage{{{1365, 96}, VK_FORMAT_R16G16B16A16_SFLOAT, usage}});
            plan.passes.push_back({kernel,
                PassCompute{source, "bfReflectionKernel", {1, 5, 1}, {{0, 45, angles}, {0, 46, kernel, true}}}});
            plan.passes.push_back(
                {tail, PassCompute{source, "bfReflectionTail", {1, 1, 6}, {{0, 44, cube}, {0, 35, tail, true}}}});
            plan.passes.push_back({target,
                PassCompute{source,
                    "bfReflectionCube",
                    {342, 6, 1},
                    {{0, 44, cube}, {0, 45, angles}, {0, 47, kernel}, {0, 48, tail}, {0, 35, target, true}}}});
        }

        const PassSource &transfer_program() {
            static const PassSource shader{
                "bf/transfer", std::make_shared<const std::string>(bf_programs().files.at("transfer.hlsl"))};
            return shader;
        }

        PassCompute transfer_pass(ModelDraws &model,
            const std::string &name,
            const std::string &entry,
            const std::string &environment,
            const std::string &target,
            std::span<const Batch> batches,
            std::span<const std::uint8_t> data) {
            auto &plan = model.plan;
            upload_storage(plan, name + "/batches", batches);
            upload_storage(plan, name + "/groups", data);
            return PassCompute{transfer_program(),
                entry,
                {static_cast<std::uint32_t>(batches.size()), 1, 1},
                {{0, 0, environment}, {0, 1, name + "/batches"}, {0, 2, name + "/groups"}, {0, 3, target}}};
        }

        // 前三行是逆变换，第四行存当前图集中的位置和层，末三行为尺寸、优先级和衰减。
        using DenseVolume = std::array<std::uint32_t, 28>;

        /** @brief 按逆变换、法线偏移和两侧衰减建立保守候选格。格内仍由着色器逐体积判定。
         * 单独的索引表让同优先级体积保持数据库顺序，不要求复现原设备的图集分配地址。
         */
        bool prepare_dense_grid(PassPlan &plan,
            const std::string &root,
            std::vector<DenseVolume> &volumes,
            const std::vector<std::uint32_t> &mapping,
            diagnostics::Failure &failure) {
            if (volumes.empty()) {
                failure = {"bf_probe_unavailable", "No active BF dense probe volumes"};
                return false;
            }
            std::stable_sort(volumes.begin(), volumes.end(), [](const auto &left, const auto &right) {
                return left[19] > right[19];
            });
            struct Bounds {
                Point3 low, high;
            };
            std::vector<Bounds> bounds;
            Bounds scene{};
            for (const auto &volume : volumes) {
                const auto values = std::bit_cast<std::array<float, 28>>(volume);
                Matrix inverse_transform{};
                for (int i = 0; i < 3; ++i) {
                    for (int j = 0; j < 4; ++j) {
                        inverse_transform[4 * j + i] = values[4 * i + j];
                    }
                }
                inverse_transform[15] = 1;
                const auto transform = render::inverse(inverse_transform);
                if (!transform) {
                    failure = {"bf_probe_format", "Singular BF dense volume transform"};
                    return false;
                }
                Bounds box{};
                for (int i = 0; i < 3; ++i) {
                    auto lo = (*transform)[12 + i] - std::abs(values[23]);
                    auto hi = (*transform)[12 + i] + std::abs(values[23]);
                    for (int j = 0; j < 3; ++j) {
                        const auto axis = (*transform)[4 * j + i];
                        const auto a = axis * (-0.5f - std::max(0.001f, values[20 + j]));
                        const auto b = axis * (0.5f + std::max(0.001f, values[24 + j]));
                        lo += std::min(a, b);
                        hi += std::max(a, b);
                    }
                    if (!std::isfinite(lo) || !std::isfinite(hi) || !(hi > lo)) {
                        failure = {"bf_probe_format", "Invalid BF dense volume bounds"};
                        return false;
                    }
                    box.low[i] = lo;
                    box.high[i] = hi;
                    scene.low[i] = bounds.empty() ? lo : std::min(scene.low[i], lo);
                    scene.high[i] = bounds.empty() ? hi : std::max(scene.high[i], hi);
                }
                bounds.push_back(box);
            }
            // 32³ 仅改变候选列表长度，不改变插值精度或图集分辨率。
            constexpr int edge = 32;
            std::vector<std::vector<std::uint32_t>> cells(edge * edge * edge);
            std::vector<std::uint32_t> grid(8 + 2 * cells.size());
            Point3 scale{};
            for (int i = 0; i < 3; ++i) {
                scale[i] = edge / (scene.high[i] - scene.low[i]);
                if (!std::isfinite(scale[i]) || scale[i] <= 0) {
                    failure = {"bf_probe_format", "Invalid BF dense grid extent"};
                    return false;
                }
                grid[i] = std::bit_cast<std::uint32_t>(scene.low[i]);
                grid[4 + i] = std::bit_cast<std::uint32_t>(scale[i]);
            }
            grid[3] = edge;
            std::size_t entries = grid.size();
            for (std::size_t k = 0; k < bounds.size(); ++k) {
                std::array<int, 3> first, last;
                for (int i = 0; i < 3; ++i) {
                    first[i] = std::clamp(int((bounds[k].low[i] - scene.low[i]) * scale[i]), 0, edge - 1);
                    last[i] = std::clamp(int((bounds[k].high[i] - scene.low[i]) * scale[i]), 0, edge - 1);
                }
                entries += (last[0] - first[0] + 1) * (last[1] - first[1] + 1) * (last[2] - first[2] + 1);
                if (entries > (128ull << 20) / sizeof(std::uint32_t)) {
                    failure = {"bf_probe_format", "BF dense grid exceeds the storage buffer range"};
                    return false;
                }
                for (int z = first[2]; z <= last[2]; ++z) {
                    for (int y = first[1]; y <= last[1]; ++y) {
                        for (int x = first[0]; x <= last[0]; ++x) {
                            cells[(z * edge + y) * edge + x].push_back(static_cast<std::uint32_t>(k));
                        }
                    }
                }
            }
            grid.reserve(entries);
            for (std::size_t i = 0; i < cells.size(); ++i) {
                grid[8 + 2 * i] = static_cast<std::uint32_t>(grid.size());
                grid[9 + 2 * i] = static_cast<std::uint32_t>(cells[i].size());
                grid.insert(grid.end(), cells[i].begin(), cells[i].end());
            }
            upload_storage(plan, root + "/dense-volumes", volumes);
            upload_storage(plan, root + "/dense-grid", grid);
            upload_storage(plan, root + "/dense-mapping", mapping);
            return true;
        }

        /** @brief 复核每层探针行号和压缩区间，按数据库内位置号输出三个四系数向量。 */
        bool append_probe_transfer(ModelDraws &model,
            const std::string &environment,
            bool dense,
            bool grid,
            ProbeLighting &lighting,
            diagnostics::Failure &failure) {
            const auto &fields = model.draft.source->illumination_fields;
            if (!fields) {
                failure = {"bf_probe_unavailable", "No BF illumination fields"};
                return false;
            }
            auto &plan = model.plan;
            const auto target = model.draft.prefix + "/bf/probe-transfer";
            std::uint32_t height = 0;
            const auto converted = model.draft.prefix + "/bf/probe-coefficients";
            std::vector<PassCompute> layers, conversions;
            std::vector<DenseVolume> volumes;
            std::vector<std::uint32_t> remap;
            std::vector<ProbeGridLayer> grids;
            std::uint32_t layer_row = 0, layer_size = 0;
            for (const auto &field : *fields) {
                if (field.format == "bf.gigrid") {
                    if (field.provider_id != "native" || field.version != 2 || field.bytes.size() <= 16 ||
                        !layer_size) {
                        failure = {"bf_grid_format", "Missing GESH layer for BF grid"};
                        return false;
                    }
                    std::array<std::uint32_t, 4> header_words;
                    std::memcpy(header_words.data(), field.bytes.data(), sizeof(header_words));
                    // EBX 的 fbeaf54b 经 3e4a7d9、3e3080c 给出原始编号，不能用密集序号或画质档代替。
                    const bool selected = header_words[1] == header_words[3];
                    if (selected) {
                        if (lighting.active) {
                            failure = {"bf_grid_unavailable",
                                "Multiple active BF probe grids require runtime layer selection"};
                            return false;
                        }
                        lighting.active = static_cast<std::uint32_t>(grids.size());
                    }
                    if (selected || grid) {
                        grids.push_back({std::span(field.bytes).subspan(16), layer_row, layer_size});
                    }
                    continue;
                }
                layer_size = 0;
                if (field.format != "bf.gesh") {
                    continue;
                }
                const auto &data = field.bytes;
                constexpr std::size_t header = 256 * 12;
                if (field.provider_id != "native" || field.version != 3 || data.size() < header + 8 ||
                    data.size() > UINT32_MAX) {
                    failure = {"bf_probe_format", "Invalid BF GESH transfer packet"};
                    return false;
                }
                const auto word = [&](std::size_t at) {
                    std::uint32_t value;
                    std::memcpy(&value, data.data() + at, 4);
                    return value;
                };
                const auto volume_count = word(data.size() - 4);
                if (112ull * volume_count > data.size() - header - 8) {
                    failure = {"bf_probe_format", "Invalid BF dense volume table size"};
                    return false;
                }
                const auto volume_table = data.size() - 4 - 112ull * volume_count;
                const auto positions = word(volume_table - 4);
                if (!positions || 20ull * positions > volume_table - header - 4) {
                    failure = {"bf_probe_format", "Invalid GEPI table size"};
                    return false;
                }
                const auto mapping = volume_table - 4 - 20ull * positions;
                for (std::size_t at = volume_table; at < data.size() - 4; at += 112) {
                    const auto first = word(at + 48);
                    const auto xy = std::uint64_t{word(at + 64)} * word(at + 68);
                    const auto z = word(at + 72);
                    if (!xy || !z || first >= positions || xy > positions || xy * z > positions - first ||
                        word(at + 52) || word(at + 56) > 1 || word(at + 60)) {
                        failure = {"bf_probe_format", "Invalid BF dense probe volume"};
                        return false;
                    }
                    for (std::size_t j = 0; j < 112; j += 4) {
                        if ((j < 48 || j >= 80) && !std::isfinite(std::bit_cast<float>(word(at + j)))) {
                            failure = {"bf_probe_format", "Non-finite BF dense probe parameters"};
                            return false;
                        }
                    }
                }
                if (volume_count) {
                    if (remap.size() + positions > (128ull << 20) / sizeof(std::uint32_t)) {
                        failure = {"bf_probe_format", "Dense remap exceeds the storage buffer range"};
                        return false;
                    }
                    for (auto at = volume_table; at < data.size() - 4; at += 112) {
                        DenseVolume volume{};
                        std::memcpy(volume.data(), data.data() + at, 112);
                        if (volume[14]) {
                            failure = {"bf_probe_unavailable", "Alternate BF dense probe atlas is unsupported"};
                            return false;
                        }
                        volume[13] = static_cast<std::uint32_t>(remap.size()) + volume[12];
                        volume[14] = height;
                        volumes.push_back(volume);
                    }
                }
                for (std::size_t i = 0; i < positions; ++i) {
                    const auto index = word(mapping + i * 20);
                    if (volume_count) {
                        remap.push_back(index);
                    }
                    if (index != UINT32_MAX && index >= positions) {
                        failure = {"bf_probe_format", "Invalid GEPI source index"};
                        return false;
                    }
                    for (std::size_t offset = 4; offset <= 16; offset += 4) {
                        if (!std::isfinite(std::bit_cast<float>(word(mapping + i * 20 + offset)))) {
                            failure = {"bf_probe_format", "Non-finite GEPI coefficient"};
                            return false;
                        }
                    }
                }
                for (std::size_t at = 0; at < header; at += 4) {
                    if (!(std::abs(std::bit_cast<float>(word(at))) <= 1.f)) {
                        failure = {"bf_probe_format", "Invalid BF GESH direction"};
                        return false;
                    }
                }
                std::vector<Batch> batches;
                std::vector<std::uint32_t> indices;
                for (std::size_t at = header; at < mapping;) {
                    if (model.cancel.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (mapping - at < 8) {
                        failure = {"bf_probe_format", "Truncated GESH group"};
                        return false;
                    }
                    const auto rows = word(at);
                    const auto cols = word(at + 4);
                    const auto outputs = at + 8 + 16ull * cols;
                    const auto end = (outputs + rows * (4ull + cols + (cols + 1ull) / 2) + 3) & ~3ull;
                    if (!rows || rows > UINT16_MAX || cols > UINT16_MAX || end > mapping) {
                        failure = {"bf_probe_format", "Invalid GESH transfer ranges"};
                        return false;
                    }
                    for (auto pos = at + 8; pos < outputs; pos += 16) {
                        const auto slot = word(pos + 12);
                        if ((slot >= 2728 && slot < UINT32_MAX - 1) ||
                            !std::isfinite(std::bit_cast<float>(word(pos))) ||
                            !std::isfinite(std::bit_cast<float>(word(pos + 4))) ||
                            !std::isfinite(std::bit_cast<float>(word(pos + 8)))) {
                            failure = {"bf_probe_format", "Invalid GESH input column"};
                            return false;
                        }
                    }
                    for (std::uint32_t i = 0; i < rows; ++i) {
                        indices.push_back(word(outputs + 4 * i));
                        if (i % 64 == 0) {
                            batches.push_back({static_cast<std::uint32_t>(at), i, height, 0});
                        }
                    }
                    at = end;
                }
                std::ranges::sort(indices);
                const auto lines = (indices.size() + 255) / 256;
                if (indices.size() != positions || batches.empty() || batches.size() > 65535 ||
                    lines > 65535 - height || indices.back() != indices.size() - 1 ||
                    std::ranges::adjacent_find(indices) != indices.end()) {
                    failure = {"bf_probe_format", "Missing, overlapping or oversized GESH outputs"};
                    return false;
                }
                // 使用相同的映射缓冲和独立行跨度，避免把分组输出顺序当作空间顺序。
                std::vector<Batch> rows;
                for (std::uint32_t i = 0; i < positions; i += 64) {
                    rows.push_back({static_cast<std::uint32_t>(mapping), i, height, positions});
                }
                if (rows.size() > 65535) {
                    failure = {"bf_probe_format", "GEPI dispatch exceeds supported dimensions"};
                    return false;
                }
                const auto key = converted + "/" + std::to_string(layers.size());
                upload_storage(plan, key + "/rows", rows);
                conversions.push_back(PassCompute{transfer_program(),
                    "bfProbeCoefficients",
                    {static_cast<std::uint32_t>(rows.size()), 1, 1},
                    {{0, 1, key + "/rows"},
                        {0, 2, target + "/" + std::to_string(layers.size()) + "/groups"},
                        {0, 6, target},
                        {0, 3, converted}}});
                layer_row = height;
                layer_size = positions;
                height += static_cast<std::uint32_t>(lines);
                const auto name = target + "/" + std::to_string(layers.size());
                layers.push_back(transfer_pass(model, name, "bfProbeTransfer", environment, target, batches, data));
            }
            if (layers.empty()) {
                failure = {"bf_probe_unavailable", "No GESH transfer for the selected environment"};
                return false;
            }
            lighting.slices = static_cast<std::uint32_t>(grids.size());
            lighting.dense = !volumes.empty();
            if ((dense || lighting.dense) &&
                !prepare_dense_grid(plan, model.draft.prefix + "/bf", volumes, remap, failure)) {
                return false;
            }
            plan.resources.emplace_back(target,
                PassImage{{{1024, height},
                    VK_FORMAT_R32G32B32A32_SFLOAT,
                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                        VK_IMAGE_USAGE_SAMPLED_BIT}});
            plan.passes.push_back({target + "/clear", PassImageClear{target}});
            for (std::size_t i = 0; i < layers.size(); ++i) {
                plan.passes.push_back({target + "/" + std::to_string(i), std::move(layers[i])});
            }
            plan.resources.emplace_back(converted,
                PassImage{{{1024, height},
                    VK_FORMAT_R32G32B32A32_SFLOAT,
                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                        VK_IMAGE_USAGE_SAMPLED_BIT}});
            plan.passes.push_back({converted + "/clear", PassImageClear{converted}});
            for (std::size_t i = 0; i < conversions.size(); ++i) {
                plan.passes.push_back({converted + "/" + std::to_string(i), std::move(conversions[i])});
            }
            return (!grid && grids.empty()) || append_probe_grid(model, grids, failure);
        }

        /// @brief 将完整 GESG 图集按层纵向排列。每一层仍用自己的原始坐标，未写入区域由清除值标识。
        bool append_transfer(ModelDraws &model,
            const std::string &environment,
            bool irradiance,
            bool directional,
            bool expand,
            diagnostics::Failure &failure) {
            const auto &fields = model.draft.source->illumination_fields;
            if (!fields || fields->empty()) {
                failure = {"bf_transfer_unavailable", "No complete static GESG atlas for the selected environment"};
                return false;
            }
            auto &plan = model.plan;
            const auto target = model.draft.prefix + "/bf/static-transfer";
            const auto packed = model.draft.prefix + "/bf/static-irradiance";
            std::uint32_t width = 0, height = 0;
            std::vector<PassCompute> layers, expansions;
            const auto centers = model.draft.prefix + "/bf/direction-centers";
            const auto directions = model.draft.prefix + "/bf/static-direction";
            constexpr std::size_t header = 16 + 256 * 12;
            for (const auto &field : *fields) {
                if (field.provider_id == "native" &&
                    ((field.format == "bf.lightmap" && field.version == 1) ||
                        (field.format == "bf.gesh" && field.version == 3) ||
                        (field.format == "bf.iblbox" && field.version == 6) ||
                        (field.format == "bf.shadow_sampling" && field.version == 1) ||
                        (field.format == "bf.gigrid" && field.version == 2))) {
                    continue;
                }
                if (field.provider_id != "native" || field.format != "bf.gesg" || field.version != 2) {
                    failure = {"bf_transfer_format", "Unexpected BF static lighting payload"};
                    return false;
                }
                const auto &data = field.bytes;
                if (data.size() < header || data.size() > UINT32_MAX) {
                    failure = {"bf_transfer_data", "Invalid GESG atlas byte count"};
                    return false;
                }
                const auto word = [&](std::size_t offset) {
                    std::uint32_t v;
                    std::memcpy(&v, data.data() + offset, 4);
                    return v;
                };
                const auto gain = std::bit_cast<float>(word(8));
                if (irradiance && (!std::isfinite(gain) || gain < 0)) {
                    failure = {"bf_transfer_format", "The GESG database has no verified FP16 irradiance scale"};
                    return false;
                }
                const auto w = word(0);
                const auto h = word(4);
                if (!w || !h || w > UINT16_MAX || h > UINT16_MAX - height) {
                    failure = {"bf_transfer_data", "Invalid GESG atlas extent"};
                    return false;
                }
                if (directional) {
                    if (((w | h) & 1u) || word(12) > 1) {
                        failure = {"bf_direction_format", "Invalid GESG direction atlas dimensions or scale"};
                        return false;
                    }
                    for (std::size_t i = 16; i < header; i += 4) {
                        if (!(std::abs(std::bit_cast<float>(word(i))) <= 1.f)) {
                            failure = {"bf_direction_format", "Invalid GESG direction vector"};
                            return false;
                        }
                    }
                }
                std::vector<std::uint32_t> reduced;
                std::vector<Batch> batches;
                std::vector<std::uint32_t> coordinates;
                for (std::size_t at = header; at < data.size();) {
                    if (model.cancel.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (data.size() - at < 16) {
                        failure = {"bf_transfer_data", "Truncated GESG group header"};
                        return false;
                    }
                    const auto pixels = word(at);
                    const auto weights = word(at + 4);
                    const auto edge = word(at + 8);
                    if (!pixels || pixels > UINT16_MAX || weights > UINT16_MAX || (weights & 1) || edge > 16 ||
                        (edge && !std::has_single_bit(edge))) {
                        failure = {"bf_transfer_data", "Invalid GESG group dimensions"};
                        return false;
                    }
                    const auto count = word(at + 12);
                    if (count > pixels && (count != UINT32_MAX || directional)) {
                        failure = {"bf_direction_format", "The requested GESG direction matrix is unavailable"};
                        return false;
                    }
                    const auto terms = at + 16;
                    const auto xy = terms + 16ull * weights;
                    const auto normals =
                        xy + 4ull * pixels + ((std::size_t{pixels} * weights / 2 + 3) & ~std::size_t{3});
                    const auto end = count == UINT32_MAX
                        ? normals
                        : normals + 4ull * count + ((std::size_t{count} * weights + 3) & ~std::size_t{3});
                    if (end > data.size()) {
                        failure = {"bf_transfer_data", "Truncated GESG group"};
                        return false;
                    }
                    for (auto i = terms; i < xy; i += 16) {
                        const auto index = word(i + 12);
                        if ((index != UINT32_MAX && (!edge || index >= 8 * edge * edge - 1)) ||
                            !std::isfinite(std::bit_cast<float>(word(i))) ||
                            !std::isfinite(std::bit_cast<float>(word(i + 4))) ||
                            !std::isfinite(std::bit_cast<float>(word(i + 8)))) {
                            failure = {"bf_transfer_data", "Invalid GESG input column"};
                            return false;
                        }
                    }
                    for (std::uint32_t i = 0; i < pixels; ++i) {
                        const auto uv = word(xy + 4 * i);
                        if ((uv & 65535u) >= w || (uv >> 16) >= h) {
                            failure = {"bf_transfer_data", "GESG texel outside atlas"};
                            return false;
                        }
                        if (directional && i < count) {
                            const auto x = (uv & 65535u) / 2;
                            const auto y = uv >> 17;
                            const auto mask = word(normals + 4 * i) >> 24;
                            if ((!x && (mask & 0x31u)) || (!y && (mask & 0x54u)) ||
                                (x + 1 == w / 2 && (mask & 0xc2u)) || (y + 1 == h / 2 && (mask & 0xa8u))) {
                                failure = {"bf_direction_format", "GESG expansion mask crosses an atlas boundary"};
                                return false;
                            }
                            reduced.push_back((y << 16) | x);
                        }
                        coordinates.push_back(uv);
                        if (i % 64 == 0) {
                            batches.push_back(
                                {static_cast<std::uint32_t>(at), i, height, static_cast<std::uint32_t>(normals)});
                        }
                    }
                    at = end;
                }
                if (directional) {
                    std::ranges::sort(reduced);
                    if (reduced.empty() || std::ranges::adjacent_find(reduced) != reduced.end()) {
                        failure = {"bf_direction_format", "Empty or overlapping GESG direction centers"};
                        return false;
                    }
                }
                std::ranges::sort(coordinates);
                if (batches.empty() || batches.size() > 65535 ||
                    std::ranges::adjacent_find(coordinates) != coordinates.end()) {
                    failure = {"bf_transfer_data", "Empty, oversized or overlapping GESG atlas"};
                    return false;
                }
                const auto name = target + "/" + std::to_string(layers.size());
                layers.push_back(transfer_pass(model,
                    name,
                    irradiance ? "bfStaticIrradiance" : "bfStaticTransfer",
                    environment,
                    target,
                    batches,
                    data));
                if (irradiance) {
                    layers.back().bindings.push_back({0, 4, packed});
                }
                if (directional) {
                    layers.back().entry = irradiance ? "bfIrradianceMoments" : "bfStaticMoments";
                    layers.back().bindings.push_back({0, 5, centers});
                    if (expand) {
                        expansions.push_back(PassCompute{transfer_program(),
                            "bfExpandDirections",
                            layers.back().groups,
                            {{0, 1, name + "/batches"},
                                {0, 2, name + "/groups"},
                                {0, 6, centers},
                                {0, 7, directions}}});
                    }
                }
                width = std::max(width, w);
                height += h;
            }
            plan.resources.emplace_back(target,
                PassImage{{{width, height},
                    VK_FORMAT_R32G32B32A32_SFLOAT,
                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT}});
            plan.passes.push_back({target + "/clear", PassImageClear{target}});
            if (irradiance) {
                plan.resources.emplace_back(packed,
                    PassImage{{{width, height},
                        VK_FORMAT_R16G16B16A16_SFLOAT,
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                            VK_IMAGE_USAGE_SAMPLED_BIT}});
                plan.passes.push_back({packed + "/clear", PassImageClear{packed}});
            }
            if (directional) {
                plan.resources.emplace_back(centers,
                    PassImage{{{width / 2, height / 2},
                        VK_FORMAT_R32G32B32A32_SFLOAT,
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                            VK_IMAGE_USAGE_SAMPLED_BIT}});
                plan.passes.push_back({centers + "/clear", PassImageClear{centers}});
            }
            for (std::size_t i = 0; i < layers.size(); ++i) {
                plan.passes.push_back({target + "/" + std::to_string(i), std::move(layers[i])});
            }
            if (expand) {
                plan.resources.emplace_back(directions,
                    PassImage{{{width, height},
                        VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                            VK_IMAGE_USAGE_SAMPLED_BIT}});
                plan.passes.push_back({directions + "/clear", PassImageClear{directions}});
                for (std::size_t i = 0; i < expansions.size(); ++i) {
                    plan.passes.push_back({directions + "/" + std::to_string(i), std::move(expansions[i])});
                }
            }
            return true;
        }
    }

    void append_box_cube(PassPlan &plan, const std::string &root, bool project_sh) {
        const auto &source = bf_panorama_source();
        const auto angles = root + "/box-angles";
        const auto kernel = root + "/box-kernel";
        const auto head = root + "/box-head";
        const auto tail = root + "/box-tail";
        const auto target = root + "/box-cube";
        upload_storage(plan, angles, reflection_angles<256>());
        constexpr auto usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        plan.resources.emplace_back(kernel, PassImage{{{32, 6}, VK_FORMAT_R32G32B32A32_SFLOAT, usage}});
        plan.resources.emplace_back(head, PassImage{{{1360, 384}, VK_FORMAT_R16G16B16A16_SFLOAT, usage}});
        plan.resources.emplace_back(tail, PassImage{{{340, 6}, VK_FORMAT_R16G16B16A16_SFLOAT, usage}});
        plan.resources.emplace_back(
            target, PassImage{{{2032, 258}, VK_FORMAT_R32G32B32A32_SFLOAT, usage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}});
        plan.passes.push_back(
            {kernel, PassCompute{source, "bfReflectionKernel", {1, 6, 1}, {{0, 45, angles}, {0, 46, kernel, true}}}});
        plan.passes.push_back(
            {head, PassCompute{source, "bfBoxHead", {16, 16, 6}, {{0, 49, root + "/box-post"}, {0, 35, head, true}}}});
        plan.passes.push_back(
            {tail, PassCompute{source, "bfBoxTail", {2, 2, 6}, {{0, 50, head}, {0, 35, tail, true}}}});
        plan.passes.push_back({target,
            PassCompute{source,
                "bfBoxCube",
                {1366, 6, 1},
                {{0, 45, angles}, {0, 47, kernel}, {0, 50, head}, {0, 51, tail}, {0, 52, target, true}}}});
        if (project_sh) {
            const auto partial = root + "/box-sh-partial";
            const auto coefficients = root + "/box-sh";
            plan.resources.emplace_back(partial, PassImage{{{9, 96}, VK_FORMAT_R32_SFLOAT, usage}});
            plan.resources.emplace_back(
                coefficients, PassImage{{{9, 2}, VK_FORMAT_R32_SFLOAT, usage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}});
            plan.passes.push_back(
                {partial, PassCompute{source, "bfBoxProject", {96, 1, 1}, {{0, 53, target}, {0, 54, partial, true}}}});
            plan.passes.push_back({coefficients,
                PassCompute{source, "bfBoxNormalize", {1, 1, 1}, {{0, 55, partial}, {0, 54, coefficients, true}}}});
        }
    }

    bool append_environment(ModelDraws &model,
        const PassGraphics &sky,
        bool sample_lightmaps,
        ProbeLighting &lighting_plan,
        diagnostics::Failure &failure) {
        auto &draft = model.draft;
        auto &plan = model.plan;
        const auto &outputs = draft.frame.raw_outputs;
        const auto requested = [&](std::string_view name) {
            return outputs && std::ranges::contains(outputs->resources, name);
        };
        const auto root = draft.prefix + "/bf";
        const bool irradiance = sample_lightmaps || requested("bf_static_irradiance");
        const bool expand = sample_lightmaps || requested("bf_static_direction");
        const bool directional = expand || requested("bf_direction_centers");
        const bool transfer = irradiance || directional || requested("bf_static_transfer");
        const bool dense = requested("bf_dense_irradiance") || requested("bf_probe_irradiance");
        const bool grid =
            requested("bf_grid_transfer") || requested("bf_grid_irradiance") || requested("bf_probe_irradiance");
        const auto &fields = draft.source->illumination_fields;
        const bool source_probes = fields && std::ranges::any_of(*fields, [](const auto &field) {
            return field.format == "bf.gesh";
        });
        const bool probes =
            source_probes || dense || grid || requested("bf_probe_coefficients") || requested("bf_probe_transfer");
        const bool capture_input = probes || transfer || requested("bf_environment_input");
        const bool capture_lighting = capture_input || requested("bf_distant_lighting");
        const bool decode = capture_lighting || requested("bf_distant_sky");
        const bool default_probe = source_probes || dense || grid || requested("bf_default_probe");
        const bool readback = decode || requested("bf_distant_fp16");
        // SkyEnvmapResolution 默认 128，六面前五级紧排。默认探针采源图，GI 只取末五级。
        const auto cube = root + "/sky-cube";
        plan.resources.emplace_back(cube,
            PassImage{{{128, 1023},
                VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT}});
        PassCompute distant{sky.source, "bfDistantSky", {8, 8, 6}, sky.bindings};
        std::erase_if(distant.bindings, [](const auto &binding) {
            return binding.binding == 0;
        });
        distant.bindings.push_back({0, 35, cube, true});
        plan.passes.push_back({cube, std::move(distant)});
        append_reflection_cube(plan, sky.source, root, cube);
        if (default_probe) {
            const auto probe = root + "/default-probe";
            plan.resources.emplace_back(probe,
                PassImage{{{9, 1},
                    VK_FORMAT_R32G32B32A32_SFLOAT,
                    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT}});
            plan.passes.push_back(
                {probe, PassCompute{sky.source, "bfDefaultProbe", {1, 1, 1}, {{0, 44, cube}, {0, 43, probe, true}}}});
        }
        if (!readback) {
            return true;
        }
        const auto storage = root + "/distant-fp16";
        plan.resources.emplace_back(storage,
            PassImage{{{341, 6},
                VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT}});
        plan.passes.push_back(
            {storage, PassCompute{sky.source, "bfDistantTail", {1, 1, 6}, {{0, 44, cube}, {0, 35, storage, true}}}});
        if (!decode) {
            return true;
        }
        const auto samples = root + "/distant-sky";
        plan.resources.emplace_back(samples,
            PassImage{{{341, 6},
                VK_FORMAT_R32G32B32A32_SFLOAT,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT}});
        plan.passes.push_back({samples,
            PassCompute{sky.source, "bfDistantReadback", {6, 6, 1}, {{0, 41, storage}, {0, 42, samples, true}}}});
        if (!capture_lighting) {
            return true;
        }
        const auto &settings = draft.frame.sky_atlas->panorama->distant_lighting;
        if (!settings) {
            failure = {"bf_distant_lighting_unavailable", "The selected sky lacks matching static GI parameters"};
            return false;
        }
        const auto row = [](const std::array<float, 3> &v, float w) {
            return Row{v[0], v[1], v[2], w};
        };
        const auto &lower = settings->lower_hemisphere;
        const std::array values{row(settings->upper, float(settings->operation)),
            row(settings->lower, settings->opacity),
            row(settings->direction[0], settings->inverse_falloff[0]),
            row(settings->direction[1], settings->inverse_falloff[1]),
            row(settings->color[0], 0),
            row(settings->color[1], 0),
            lower ? row(*lower, 1) : Row{}};
        const auto parameters = root + "/distant-parameters";
        const auto lighting = root + "/distant-lighting";
        const auto bytes = std::as_bytes(std::span(values));
        plan.resources.emplace_back(parameters,
            PassBuffer{bytes.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, {bytes.begin(), bytes.end()}, false},
            true);
        plan.resources.emplace_back(lighting,
            PassImage{{{341, 6},
                VK_FORMAT_R32G32B32A32_SFLOAT,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT}});
        plan.passes.push_back({lighting,
            PassCompute{sky.source,
                "bfDistantLighting",
                {6, 6, 1},
                {{0, 36, samples}, {0, 37, parameters}, {0, 38, lighting, true}}}});
        if (!capture_input) {
            return true;
        }
        const auto environment = root + "/environment-input";
        plan.resources.emplace_back(environment,
            PassImage{{{2728, 1},
                VK_FORMAT_R32G32B32A32_SFLOAT,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT}});
        plan.passes.push_back({environment,
            PassCompute{sky.source, "bfEnvironmentInput", {5, 1, 1}, {{0, 39, lighting}, {0, 40, environment, true}}}});
        if (probes && !append_probe_transfer(model, environment, dense, grid, lighting_plan, failure)) {
            return false;
        }
        return !transfer || append_transfer(model, environment, irradiance, directional, expand, failure);
    }
}

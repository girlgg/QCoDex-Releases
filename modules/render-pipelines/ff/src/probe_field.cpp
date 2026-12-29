#include "frame.hpp"
#include "particles.hpp"
#include <qcodex/asset_readers/iw_fastfile/probe_field.hpp>
#include <qcodex/forward/scene_techniques.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace qcodex::pipeline::ff {
    using namespace render;
    namespace {
        using asset_readers::iw_fastfile::ProbeField;
        struct Query {
            asset::Vec3 position;
            std::uint32_t texel;
        };
        static_assert(sizeof(Query) == 16);

        /** @brief 一个状态分区的紧密采样表，图集行宽固定为 64，按需增长深度。 */
        struct Atlas {
            ProbeField header;
            std::span<const std::uint8_t> data;
            unsigned network_stride = 0;
            std::vector<BakedVolumeSample> samples{BakedVolumeSample{}};
            std::vector<Query> queries;
            unsigned x = 0, y = 0, z = 0, row = 0, layer = 0;

            bool accepts(const SpatialBounds &bounds) const {
                for (unsigned i = 0; i < 3; ++i) {
                    if (!(bounds.min[i] > header.minimum[i] && bounds.max[i] < header.maximum[i])) {
                        return false;
                    }
                }
                return true;
            }

            std::uint32_t allocate(const SpatialBounds &bounds, float spacing, float edge_fraction) {
                std::array<unsigned, 3> count{};
                BakedVolumeSample sample;
                for (unsigned axis = 0; axis < 3; ++axis) {
                    const float width = bounds.max[axis] - bounds.min[axis];
                    count[axis] =
                        static_cast<unsigned>(std::clamp(std::ceil(width / spacing), 1.f, axis == 2 ? 15.f : 16.f));
                    if (count[axis] > 1) {
                        sample.rows[axis][axis] = 1.f / width;
                        sample.rows[axis][3] = -bounds.min[axis] / width;
                    }
                    sample.span[axis] = float(count[axis] - 1);
                }
                if (x + count[0] > 64) {
                    x = 0;
                    y += row;
                    row = 0;
                }
                if (y + count[1] > 64) {
                    x = y = row = 0;
                    z += layer;
                    layer = 0;
                }
                if (z + count[2] > 16 || samples.size() > 16384) {
                    return 0;
                }
                sample.origin = {float(x), float(y), float(z), 0};
                sample.span[3] = header.ranges[9].size ? 1.f : 0.f;
                const auto index = static_cast<std::uint32_t>(samples.size());
                samples.push_back(sample);
                for (unsigned k = 0; k < count[2]; ++k) {
                    for (unsigned j = 0; j < count[1]; ++j) {
                        for (unsigned i = 0; i < count[0]; ++i) {
                            const std::array<unsigned, 3> cell{i, j, k};
                            Query query{};
                            for (unsigned a = 0; a < 3; ++a) {
                                const float t = count[a] == 1 ? .5f : float(cell[a]) / sample.span[a];
                                // FF24 神经网格 CS %235–298。单点取中心，多点在两端各内收 0.1 个间隔。
                                const float inset = sample.span[a] > 0.f ? edge_fraction / sample.span[a] : 0.f;
                                query.position[a] =
                                    std::lerp(bounds.min[a], bounds.max[a], std::clamp(t, inset, 1.f - inset));
                            }
                            query.texel = x + i + 64 * (y + j + 64 * (z + k));
                            queries.push_back(query);
                        }
                    }
                }
                x += count[0];
                row = std::max(row, count[1]);
                layer = std::max(layer, count[2]);
                return index;
            }
        };

        /// @brief 对归档重新核验每个可寻址表和网络步长。不能从程序注册键推断参数精度。
        bool open_field(const asset::ProviderPayload &source, Atlas &atlas) {
            auto &h = atlas.header;
            if (source.provider_id != "native" || source.format != "ff.probe_field" || source.version != 1 ||
                source.bytes.size() < sizeof(h) || source.bytes.size() > (128u << 20)) {
                return false;
            }
            std::memcpy(&h, source.bytes.data(), sizeof(h));
            std::size_t offset = sizeof(h);
            for (const auto &r : h.ranges) {
                if (r.offset != offset || r.size % 4 || r.size > source.bytes.size() - offset) {
                    return false;
                }
                offset += r.size;
            }
            for (unsigned i = 0; i < 3; ++i) {
                if (!h.cells[i] || h.cells[i] >= (1u << 19) || !std::isfinite(h.minimum[i]) ||
                    !std::isfinite(h.maximum[i]) || h.minimum[i] >= h.maximum[i]) {
                    return false;
                }
            }
            const auto &r = h.ranges;
            const bool separate = r[9].size != 0;
            const auto &light = r[separate ? 9 : 8];
            const auto &weights = r[separate ? 8 : 7];
            if (offset != source.bytes.size() || (separate && (h.cell_shift < 2 || h.cell_shift > 30)) ||
                std::uint64_t(h.cells[0]) * h.cells[1] * 16 != r[0].size || r[2].size % 16 ||
                r[2].size / 4 != r[3].size || r[3].size != r[4].size || !r[6].size || r[6].size % 16 ||
                light.size / 2 != r[6].size || (separate && r[7].size != r[6].size / 4)) {
                return false;
            }
            std::uint32_t last = 0;
            for (unsigned i = 0; i < r[6].size / 16; ++i) {
                const auto at = separate ? r[7].offset + 4 * i : light.offset + 32 * i + 28;
                std::uint32_t index;
                std::memcpy(&index, source.bytes.data() + at, sizeof(index));
                last = std::max(last, index);
            }
            const auto records = std::uint64_t(last) + 1;
            // 29 个 typed float4 在磁盘上可以是 29×8 字节。结构化半精度布局按 15×16 对齐。
            atlas.network_stride = static_cast<unsigned>(weights.size / records);
            if (weights.size % records ||
                (atlas.network_stride != 232 && atlas.network_stride != 464 &&
                    (separate || atlas.network_stride != 240))) {
                return false;
            }
            atlas.data = source.bytes;
            return true;
        }

        void append_atlas(PassPlan &plan,
            const Atlas &atlas,
            const std::string &prefix,
            std::uint32_t volume,
            std::string_view shader,
            std::vector<VkDispatchIndirectCommand> &dispatches) {
            const auto names = volume_resources(prefix, volume);
            const auto buffer = [&](const std::string &name, auto &values) {
                const auto bytes = std::as_bytes(std::span(values));
                plan.resources.emplace_back(name,
                    PassBuffer{bytes.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, {bytes.begin(), bytes.end()}},
                    true);
            };
            buffer(names[0], atlas.samples);
            buffer(names[0] + "/queries", atlas.queries);
            for (unsigned i = 1; i <= 2; ++i) {
                vulkan::ImageDescription desc{i == 1 ? VkExtent2D{64, 64} : VkExtent2D{128, 192},
                    VK_FORMAT_R16G16B16A16_SFLOAT,
                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT};
                desc.type = VK_IMAGE_TYPE_3D;
                desc.depth = atlas.z + atlas.layer;
                plan.resources.emplace_back(names[i], PassImage{desc, {}}, false, ResourceLifetime::view_history);
            }
            auto code = std::make_shared<std::string>();
            code->append("#define FF_NETWORK_STRIDE " + std::to_string(atlas.network_stride) + "\n");
            if (atlas.header.ranges[9].size) {
                code->append("#define FF_SEPARATE_PROBES 1\n");
            }
            code->append(shader);
            PassCompute pass{{"ff-probe-field.hlsl", code},
                "cs_probe_field",
                {static_cast<std::uint32_t>((atlas.queries.size() + 63) / 64), 1, 1},
                {{0, 0, names[0] + "/field"},
                    {0, 1, names[0] + "/queries"},
                    {0, 2, names[1], true},
                    {0, 3, names[2], true}}};
            pass.indirect = {prefix + "/probe-dispatch", dispatches.size() * sizeof(VkDispatchIndirectCommand)};
            dispatches.push_back({pass.groups[0], 1, 1});
            plan.passes.push_back({names[0] + "/sample", std::move(pass)});
        }
    }

    bool append_probe_fields(ModelDraws &model,
        const QuadDraws &quads,
        std::string_view shader,
        std::vector<VkDispatchIndirectCommand> &dispatches,
        diagnostics::Failure &failure) {
        auto &draft = model.draft;
        const auto &scene = *draft.source;
        if (!scene.illumination_fields ||
            (!quads.has_color && !std::ranges::any_of(scene.meshes, &PreparedMeshGeometry::placed_model))) {
            return true;
        }
        const auto state = draft.frame.map_environment_replay ? draft.frame.map_environment_replay->light_state : 0;
        std::vector<Atlas> atlases;
        for (const auto &source : *scene.illumination_fields) {
            Atlas atlas;
            if (open_field(source, atlas) && atlas.header.state == state) {
                atlases.push_back(std::move(atlas));
            }
        }
        if (atlases.empty()) {
            return true;
        }
        struct Region {
            SpatialBounds bounds;
            std::uint32_t volume = 0, sample = 0;
        };
        std::map<std::uint64_t, Region> regions;
        for (const auto &mesh : scene.meshes) {
            if (!mesh.placed_model || !mesh.placements) {
                continue;
            }
            for (const auto &bounds : mesh.placements->placement_bounds()) {
                auto &box = regions.try_emplace(mesh.object_id, Region{bounds}).first->second.bounds;
                for (unsigned a = 0; a < 3; ++a) {
                    box.min[a] = std::min(box.min[a], bounds.min[a]);
                    box.max[a] = std::max(box.max[a], bounds.max[a]);
                }
            }
        }
        // 无实例密度覆盖时的预览估计。FF24 实测 78.75 单点、160 两点、224 三点，不能唯一反推间距。
        const bool linear = renderer(draft.frame).linear_probes;
        const float spacing = linear ? 96.f : 16.f;
        std::map<std::uint32_t, std::uint32_t> selections;
        auto &stats = draft.result.updates->observations;
        const auto first = static_cast<std::uint32_t>(scene.baked_volumes.size() + 1);
        for (auto &draw : draft.draws) {
            const auto &mesh = scene.meshes[draw.mesh];
            if (!mesh.placed_model || draw.baked_volume || mesh.surface_lightmap || !regions.contains(mesh.object_id)) {
                continue;
            }
            const auto &instance = *draft.materials[draw.material].instance;
            const auto &params = instance.description.params;
            const auto found = params.find("irradiance_interface");
            const auto *mode =
                found == params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&found->second);
            if (!mode || mode->empty() || !mode->front() || !instance.program->surface_response) {
                continue;
            }
            auto &region = regions.at(mesh.object_id);
            if (!region.sample) {
                for (unsigned i = 0; i < atlases.size(); ++i) {
                    if (atlases[i].accepts(region.bounds)) {
                        region.sample = atlases[i].allocate(region.bounds, spacing, linear ? .1f : 0.f);
                        if (region.sample) {
                            region.volume = first + i;
                            ++stats.probe_regions;
                            break;
                        }
                    }
                }
            }
            if (region.sample) {
                draw.baked_volume = region.volume;
                selections[mesh.mesh] = region.sample;
                if (mode->front() == 2) {
                    ++stats.probe_sh_draws;
                } else {
                    ++stats.probe_irradiance_draws;
                }
            }
        }
        for (auto &binding : draft.result.execution.draw_uniforms) {
            if (const auto it = selections.find(binding.mesh_index); it != selections.end()) {
                binding.illumination_sample = it->second;
            }
        }
        for (unsigned i = 0; i < atlases.size(); ++i) {
            if (model.cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto &atlas = atlases[i];
            if (atlas.queries.empty() && !quads.has_color) {
                continue;
            }
            const auto field = volume_resources(draft.prefix, first + i)[0] + "/field";
            const auto bytes = std::as_bytes(std::span(atlas.data));
            model.plan.resources.emplace_back(field,
                PassBuffer{bytes.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, {bytes.begin(), bytes.end()}},
                true);
            if (quads.has_color) {
                auto code = std::make_shared<std::string>("#define FF_QUAD_PROBES 1\n#define FF_NETWORK_STRIDE " +
                    std::to_string(atlas.network_stride) + "\n");
                if (atlas.header.ranges[9].size) {
                    code->append("#define FF_SEPARATE_PROBES 1\n");
                }
                code->append(shader);
                for (const auto &[index, batch] : quads.batches) {
                    if (batch.material.displacement != UINT32_MAX) {
                        continue;
                    }
                    PassCompute pass{{"ff-probe-field.hlsl", code},
                        "cs_probe_field",
                        {1, 1, 1},
                        {{0, 0, field}, {0, 1, batch.records}, {0, 2, batch.records + "/dc"}}};
                    pass.indirect = {batch.records + "/dispatch", 0};
                    model.plan.passes.push_back({field + "/quads/" + std::to_string(index), std::move(pass)});
                }
            }
            if (!atlases[i].queries.empty()) {
                stats.probe_queries += static_cast<std::uint32_t>(atlases[i].queries.size());
                append_atlas(model.plan, atlases[i], draft.prefix, first + i, shader, dispatches);
            }
        }
        if (!dispatches.empty()) {
            const auto id = draft.prefix + "/probe-dispatch";
            model.plan.resources.emplace_back(id,
                PassBuffer{dispatches.size() * sizeof(VkDispatchIndirectCommand), VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT});
            draft.result.execution.frame_inputs.push_back(id);
        }
        return true;
    }
}

#include "particles.hpp"
#include <qcodex/render/scene_source.hpp>
#include <qcodex/forward/scene_techniques.hpp>
#include <qcodex/render/environment.hpp>
#include <qcodex/material/surface_shader.hpp>
#include <qcodex/material_library/bundle.hpp>
#include <qcodex/asset_readers/iw_fastfile/world_effects.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <limits>
#include <numbers>

namespace qcodex::pipeline::ff {
    bool prepare_model_instances(const asset::SceneGeometry &source,
        SceneGeometry &geometry,
        const std::map<std::uint32_t, std::uint64_t> &capacity,
        ModelStreams &streams,
        diagnostics::Failure &failure) {
        std::map<std::uint32_t, PreparedMeshGeometry *> meshes;
        for (auto &mesh : geometry.meshes) {
            meshes.emplace(mesh.mesh, &mesh);
        }
        std::set<std::uint32_t> unused;
        for (std::uint32_t i = 0; i < source.models.size(); ++i) {
            const auto &model = source.models[i];
            if (!model.dynamic_instances) {
                continue;
            }
            const auto demand = capacity.find(i);
            if (demand == capacity.end()) {
                for (const auto &level : model.lods) {
                    unused.insert(level.meshes.begin(), level.meshes.end());
                }
                continue;
            }
            auto &levels = streams[i];
            levels.capacity = static_cast<std::uint32_t>(std::min<std::uint64_t>(65536, demand->second));
            levels.lod.reference_tan_half_fov = std::tan(model.reference_vertical_fov_radians * .5f);
            for (const auto &level : model.lods) {
                std::shared_ptr<const render::InstanceSet> shared;
                for (auto slot : level.meshes) {
                    const auto found = meshes.find(slot);
                    if (found == meshes.end()) {
                        continue;
                    }
                    auto &mesh = *found->second;
                    if (mesh.material->program->execution.material_instance_channels) {
                        failure = {"unsupported_layout", "Particle model conflicts with placement material inputs"};
                        return false;
                    }
                    if (!render::scene_vertex_state(mesh.vertex_state, failure, mesh.vertex_channels, 2)) {
                        return false;
                    }
                    if (!shared) {
                        // 这里只保留布局。视锥与选档使用本帧真实变换，不按单位矩阵裁剪。
                        if (!render::InstanceSet::prepare({render::SceneInstance{}},
                                mesh.placements->placement_bounds().front(),
                                false,
                                shared,
                                failure)) {
                            return false;
                        }
                    }
                    mesh.placements = shared;
                    mesh.placed_model = true;
                    mesh.dynamic_capacity = levels.capacity;
                }
                levels.streams.push_back(shared.get());
                levels.lod.thresholds.push_back(level.max_distance);
                levels.lod.available.push_back(bool(shared));
            }
        }
        std::erase_if(geometry.meshes, [&](const auto &mesh) {
            return unused.contains(mesh.mesh);
        });
        return true;
    }

    void ModelParticles::prepare(SceneDraft &draft) {
        if (!draft.source->effects) {
            return;
        }
        for (const auto &[model, levels] : model_streams(*draft.source->effects)) {
            for (const auto *set : levels.streams) {
                if (!set) {
                    continue;
                }
                auto &batch = batches[set];
                batch.resource = draft.recipe->instance_buffers.at(set);
                draft.result.execution.frame_inputs.push_back(batch.resource);
            }
        }
    }

    bool ModelParticles::write(render::PassRenderer &execution,
        const SceneEffects &effects,
        const render::VisibilityView &view,
        const ParticleFrame &frame,
        ViewObservations &observations,
        diagnostics::Failure &failure) {
        auto &stats = observations.particles;
        stats["model_samples"] = static_cast<std::uint32_t>(frame.models.size());
        const auto &models = model_streams(effects);
        for (auto &[set, batch] : batches) {
            batch.instances.clear();
        }
        for (const auto &sample : frame.models) {
            const auto found = models.find(sample.model);
            if (found == models.end() || std::ranges::none_of(found->second.lod.available, std::identity{})) {
                ++stats["model_unavailable"];
                continue;
            }
            const auto &levels = found->second;
            const auto &m = sample.transform;
            auto instance = render::make_scene_instance(m);
            if (!instance || instance->normal_columns[0][3] < 0) {
                ++stats["model_invalid_transform"];
                continue;
            }
            const float scale =
                std::max({std::hypot(m[0], m[1], m[2]), std::hypot(m[4], m[5], m[6]), std::hypot(m[8], m[9], m[10])});
            const float distance =
                std::hypot(m[12] - view.source_eye[0], m[13] - view.source_eye[1], m[14] - view.source_eye[2]) *
                view.tan_half_fov / (scale * levels.lod.reference_tan_half_fov);
            const auto &limits = levels.lod.thresholds;
            const auto target = view.manual_lod ? std::size_t(*view.manual_lod)
                                                : std::size_t(std::ranges::find_if(limits, [&](float threshold) {
                return distance < threshold;
            }) - limits.begin());
            if (!view.manual_lod && target == limits.size() && limits.back() > 0) {
                ++stats["model_distance_cut"];
                continue;
            }
            const auto actual = levels.lod.available_level(target);
            auto &batch = batches.at(levels.streams[actual]);
            if (batch.instances.size() >= levels.capacity) {
                ++stats["model_capacity_exceeded"];
                continue;
            }
            instance->material_channels = 2;
            instance->material_values[0] = sample.color;
            instance->material_values[1] = sample.emission;
            constexpr std::array<float, 4> neutral{1, 1, 1, 1};
            stats["model_color_instances"] += sample.color != neutral;
            stats["model_emission_instances"] += sample.emission != neutral;
            batch.instances.push_back(*instance);
            ++stats["model_instances"];
            ++stats[std::format("model_lod_{}", actual)];
            stats["model_lod_fallback"] += actual != target;
        }
        for (auto &[set, batch] : batches) {
            if (!execution.write_buffer(batch.resource, std::as_bytes(std::span(batch.instances)), failure)) {
                return false;
            }
        }
        return true;
    }

    namespace {
        using namespace asset_readers::iw_fastfile;
        using render::Point3;

        /// @brief 从非负浮点数舍入到 11/11/10 位浮点分量，最大值限制为有限数。
        std::uint32_t emission_channel(float value, unsigned bits) {
            const auto half = render::environment_half(std::clamp(value, 0.f, 65504.f));
            const unsigned shift = 15 - bits;
            return std::min((half + (1u << (shift - 1))) >> shift, (31u << (bits - 5)) - 1);
        }
        bool streak_width_axis(const QuadSample &q, const Point3 &eye, Point3 &x) {
            const auto &y = q.vertical;
            x = particle_cross(y, {eye[0] - q.position[0], eye[1] - q.position[1], eye[2] - q.position[2]});
            const float length = std::hypot(x[0], x[1], x[2]);
            if (!(length > 0)) {
                return false;
            }
            for (auto &v : x) {
                v /= length;
            }
            return true;
        }

        /// @brief 与 VS 的三分量编码对应。选择最大分量为正，保留另外三个分量的原始顺序。
        void pack_axes(QuadRecord &out, const Point3 &x, const Point3 &y) {
            const auto z = particle_cross(x, y);
            const std::array<float, 4> squares{
                1 + x[0] - y[1] - z[2], 1 - x[0] + y[1] - z[2], 1 - x[0] - y[1] + z[2], 1 + x[0] + y[1] + z[2]};
            const auto omitted = unsigned(std::ranges::max_element(squares) - squares.begin());
            // 四元数各分量与最大分量的四倍乘积。
            const std::array<Point3, 4> products{Point3{y[0] + x[1], z[0] + x[2], y[2] - z[1]},
                Point3{y[0] + x[1], z[1] + y[2], z[0] - x[2]},
                Point3{z[0] + x[2], z[1] + y[2], x[1] - y[0]},
                Point3{y[2] - z[1], z[0] - x[2], x[1] - y[0]}};
            const auto scale = 0.5f * std::numbers::sqrt2_v<float> / std::sqrt(squares[omitted]);
            const auto encode = [&](unsigned i) {
                return std::uint32_t(std::clamp(products[omitted][i] * scale + 1.f, 0.f, 2.f) * 32767.5f + .5f);
            };
            out.shape[1] = (out.shape[1] & 0xfffc0000u) | (encode(2) << 2) | omitted;
            out.shape[2] = encode(0) | (encode(1) << 16);
            out.control |= 1u;
        }

        QuadRecord pack(const QuadSample &q, const QuadMaterial &material) {
            QuadRecord out;
            out.position = q.position;
            const auto width = std::bit_cast<std::uint32_t>(q.size[0]);
            const auto height = std::bit_cast<std::uint32_t>(q.size[1]);
            const float z = std::sin(q.angle * 0.5f), w = std::cos(q.angle * 0.5f);
            const bool omit_z = std::abs(z) > std::abs(w);
            const float component = (omit_z ? w : z) * ((omit_z ? z : w) < 0 ? -1.f : 1.f);
            const auto c = std::uint32_t(
                std::clamp((component * std::numbers::sqrt2_v<float> + 1.f) * 32767.5f + 0.5f, 0.f, 65535.f));
            out.shape = {(width & 0xfffffe00u) | (height >> 23),
                ((height << 9) & 0xfffc0000u) | (c << 2) | (omit_z ? 2u : 3u),
                0x80008000u};
            for (unsigned i = 0; i < 2; ++i) {
                out.tint[i] = render::environment_half(q.color[2 * i]) |
                    (std::uint32_t(render::environment_half(q.color[2 * i + 1])) << 16);
            }
            if (material.emission != UINT32_MAX) {
                const auto glow = (q.emitter->state_flags & (1ull << 21)) ? q.emission : std::array{1.f, 1.f, 1.f, 1.f};
                out.emission = emission_channel(glow[0], 11) | (emission_channel(glow[1], 11) << 11) |
                    (emission_channel(glow[2], 10) << 22);
                out.intensity = render::environment_half(glow[3]);
                // 状态位 50 关闭时原生透射指数固定为 1，邻接的 mip 权重独立。
                if (material.modulation != UINT32_MAX) {
                    out.weight = 255u << 8;
                }
            }
            if (material.displacement != UINT32_MAX && (q.emitter->quad.surface_flags & (1u << 19))) {
                // 无 47、角度调制和深度软化的普通路径。+12 在本地批次中无需保存原生材质地址。
                const auto &p = q.emitter->quad.scene_mip;
                out.scene_level = p[0] * (1.f - p[2]);
            }
            out.control = q.uv_flip << 24;
            if (material.displacement == UINT32_MAX) {
                // +12 在普通表面复用为覆盖宽度；+56 高半与透射指数独立。
                if (q.emitter->quad.surface_flags & (1u << 4)) {
                    out.control |= 4u;
                    out.scene_level = q.emitter->quad.coverage_width;
                    out.weight |= std::uint32_t(render::environment_half(q.emitter->quad.coverage_scale)) << 16;
                }
                if (q.emitter->quad.surface_flags & (1u << 23)) {
                    out.control |= 8u;
                }
                if (material.projected_detail(*q.emitter)) {
                    out.control |= 16u;
                }
            }
            if (!material.frames) {
                return out;
            }
            const float count = float(material.frames);
            float phase = std::fmod(q.phase + std::floor(q.random_start * count), count);
            if (phase < 0) {
                phase += count;
            }
            out.phase = render::environment_half(phase);
            return out;
        }
    }
    void ImpactDraws::prepare(ModelDraws &model, const materials::PreparedImageUploads &uploads) {
        using namespace render;
        const auto &draft = model.draft;
        if (!draft.source->effects || draft.frame.material_display != MaterialDisplay::native) {
            return;
        }
        preview = draft.source->effects->preview_bounds.has_value();
        for (const auto &[input, budget] : impact_budgets(*draft.source->effects)) {
            Batch batch;
            bool complete = true;
            for (unsigned i = 0; i < input.images.size(); ++i) {
                if (input.images[i] == UINT32_MAX) {
                    continue;
                }
                const auto image = uploads.resolve({material::SceneTextureId{input.images[i]},
                    material::TextureView::native,
                    material::TextureDimension::d2,
                    {}});
                if (!image || image->dimension != material::TextureDimension::d2) {
                    complete = false;
                    break;
                }
                batch.textures[i] = image->resource;
            }
            if (!complete || !budget.capacity) {
                continue;
            }
            batch.births = budget.births;
            births |= budget.births;
            batch.records = draft.prefix + "/impact/" + std::to_string(batches.size());
            batch.capacity = std::uint32_t(std::min<std::uint64_t>(BirthImpacts::capacity, budget.capacity));
            model.plan.resources.push_back(
                {batch.records, PassBuffer{batch.capacity * sizeof(Record), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT}});
            model.draft.result.execution.frame_inputs.push_back(batch.records);
            batches.emplace(input, std::move(batch));
        }
        if (!preview && !batches.empty()) {
            using asset_readers::iw_fastfile::MarkReception;
            for (auto value : mark_slots(*draft.source->effects)) {
                switch (static_cast<MarkReception>(value)) {
                case MarkReception::allowed:
                    ++allowed_slots;
                    break;
                case MarkReception::unresolved:
                    ++unresolved_slots;
                    break;
                case MarkReception::material_disabled:
                    ++material_disabled_slots;
                    break;
                case MarkReception::surface_disabled:
                    ++surface_disabled_slots;
                    break;
                }
            }
            for (const auto &mesh : draft.source->meshes) {
                if (world_mark_receiver(*draft.source->effects, mesh)) {
                    ++world_meshes;
                    paired_meshes += mesh.camera_depth_prepass.has_value();
                }
            }
        }
    }

    bool ImpactDraws::write(render::PassRenderer &execution,
        const ParticleFrame &frame,
        ViewObservations &observations,
        diagnostics::Failure &failure) {
        auto &stats = observations.particles;
        for (auto &[key, batch] : batches) {
            batch.instances.clear();
        }
        unsigned total = 0;
        for (const auto &sample : frame.marks) {
            if (!active) {
                ++stats[batches.empty() ? "impact_unbound" : "impact_no_receiver"];
                continue;
            }
            auto it = batches.find(*sample.material);
            if (it == batches.end()) {
                ++stats["impact_unbound"];
                continue;
            }
            auto &batch = it->second;
            if (total >= BirthImpacts::capacity || batch.instances.size() >= batch.capacity) {
                ++stats["impact_overflow"];
                continue;
            }
            const auto &s = sample.size;
            if (!std::ranges::all_of(s, [](float x) {
                return x > 0 && std::isfinite(x);
            })) {
                ++stats["impact_empty_extent"];
                continue;
            }
            const auto vector = [](const render::Point3 &a, float w) {
                return std::array<float, 4>{a[0], a[1], a[2], w};
            };
            auto &row = batch.instances.emplace_back();
            row.center = vector(sample.position, sample.material->normal_strength);
            row.ranges = sample.material->ranges;
            // 半深绝对值为几何尺寸，负号只在本管线的上传 ABI 内标记世界出生印记。
            row.axis = vector(sample.axes[0], sample.persistent ? -s[0] : s[0]);
            row.u = vector(sample.axes[1], s[1]);
            row.v = vector(sample.axes[2], s[2]);
            row.tint = sample.material->tint;
            row.color = sample.color;
            ++total;
            ++stats[std::format("component_{}_marks", sample.component)];
        }
        for (auto &[key, batch] : batches) {
            if (!execution.write_buffer(batch.records, std::as_bytes(std::span(batch.instances)), failure)) {
                return false;
            }
        }
        const auto &marks = frame.births;
        stats["mark_allowed_slots"] = allowed_slots;
        stats["mark_unresolved_slots"] = unresolved_slots;
        stats["mark_material_disabled_slots"] = material_disabled_slots;
        stats["mark_surface_disabled_slots"] = surface_disabled_slots;
        stats["mark_world_meshes"] = world_meshes;
        stats["mark_paired_meshes"] = paired_meshes;
        stats["mark_receiver_draws"] = receiver_draws;
        stats["mark_supplemental_draws"] = supplemental_draws;
        stats["mark_requests"] = marks.requests;
        stats["mark_filtered"] = marks.filtered;
        stats["mark_unbound"] = marks.unbound;
        stats["mark_missed"] = marks.missed;
        stats["mark_overlap"] = marks.overlap;
        stats["mark_accepted"] = marks.accepted;
        stats["mark_resident"] = marks.resident;
        stats["mark_expired"] = marks.expired;
        stats["mark_evicted"] = marks.evicted;
        stats["impact_samples"] = std::uint32_t(frame.marks.size());
        stats["impact_bindings"] = std::uint32_t(batches.size());
        stats["impact_instances"] = total;
        return true;
    }

    void ImpactDraws::append(ModelDraws &model, std::string_view shader, bool supplemental) {
        using namespace render;
        const auto &draft = model.draft;
        const auto &prefix = draft.prefix;
        if (batches.empty() ||
            (!supplemental && !preview && !draft.result.updates->observations.camera_prepass_draws.value_or(0))) {
            return;
        }
        active = true;
        constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
        const auto samples = draft.frame.samples;
        const bool multi = samples != VK_SAMPLE_COUNT_1_BIT;
        const auto target = supplemental ? prefix + "/world" : prefix;
        const std::array targets{target + "/impact-color", target + "/impact-normal", target + "/impact-surface"};
        if (!preview) {
            for (const auto &id : targets) {
                vulkan::ImageDescription desc{draft.frame.extent,
                    format,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT,
                    samples};
                model.plan.resources.emplace_back(id, PassImage{desc, {}}, false, ResourceLifetime::transient);
            }
        }
        bool first = true;
        for (const auto &[input, batch] : batches) {
            if (supplemental && !batch.births) {
                continue;
            }
            PassGraphics pass;
            auto code = std::make_shared<std::string>();
            if (preview) {
                code->append("#define IMPACT_PREVIEW 1\n");
            } else if (supplemental) {
                code->append("#define IMPACT_BIRTH_ONLY 1\n");
            }
            if (multi) {
                code->append("#define FF_MULTISAMPLE 1\n");
            }
            if (input.flags & 4) {
                code->append("#define IMPACT_COLOR 1\n");
            }
            if (input.flags & 8) {
                code->append("#define IMPACT_NORMAL 1\n");
            }
            code->append(decal_surface_source()).append("\n").append(shader);
            pass.source = {"ff/impact.hlsl", code};
            pass.vertex = "mark_vertex";
            pass.fragment = "mark_fragment";
            pass.extent = draft.frame.extent;
            pass.state.samples = samples;
            pass.state.sample_shading = multi;
            pass.bindings = {{0, 0, prefix + "/frame"}, {0, 1, batch.records}, {0, 2, prefix + "/sampler"}};
            for (unsigned i = 0; i < 4; ++i) {
                if (!batch.textures[i].empty()) {
                    pass.bindings.push_back({0, 3 + i, batch.textures[i]});
                }
            }
            if (preview) {
                pass.colors = {{prefix + (multi ? "/hdr-msaa" : "/hdr"),
                    model.context.hdr_resolve,
                    VK_ATTACHMENT_LOAD_OP_LOAD,
                    {}}};
            } else {
                pass.bindings.push_back({0, 116, target + "/ff-receiver"});
                for (const auto &id : targets) {
                    pass.colors.push_back(
                        {id, {}, first ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                }
            }
            for (std::size_t i = 0; i < pass.colors.size(); ++i) {
                pass.state.colors.push_back({format});
                auto &blend = pass.state.colors.back().blend;
                if (i == 2) {
                    // 只改写本候选具备的通道，防止单通道印记擦除底层另一分量。
                    blend.colorWriteMask = ((input.flags & 4) ? VK_COLOR_COMPONENT_R_BIT : 0u) |
                        ((input.flags & 8) ? VK_COLOR_COMPONENT_G_BIT : 0u);
                }
                blend.blendEnable = VK_TRUE;
                blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            }
            auto &draw = pass.draws.emplace_back();
            draw.count = 6;
            draw.instances = batch.capacity;
            draw.uploaded_instances = {{batch.records, static_cast<unsigned>(sizeof(Record))}};
            model.plan.passes.push_back(
                {batch.records + (supplemental ? "/world-project" : "/project"), std::move(pass)});
            first = false;
        }
    }

    void QuadDraws::prepare(ModelDraws &model, const materials::PreparedImageUploads &uploads) {
        using namespace render;
        const auto &draft = model.draft;
        if (!draft.source->effects || draft.frame.material_display != MaterialDisplay::native) {
            return;
        }
        independent = draft.source->effects->preview_bounds.has_value();
        const auto prefix = draft.prefix + "/quads";
        for (const auto &[index, demand] : quad_budgets(*draft.source->effects)) {
            const auto &material = demand.material;
            if (!demand.capacity) {
                missing.emplace(index, "capacity");
                continue;
            }
            if (!material.requests) {
                missing.emplace(material.index, material.displacement == UINT32_MAX ? "unprepared" : "scene");
                continue;
            }
            Batch batch;
            batch.material = material;
            const auto images = material.images();
            bool complete = true;
            for (std::size_t i = 0; i < images.size(); ++i) {
                if (images[i] == UINT32_MAX) {
                    continue;
                }
                const auto texture = uploads.resolve({material::SceneTextureId{images[i]},
                    material::TextureView::native,
                    material::TextureDimension::d2,
                    {}});
                if (!texture || texture->dimension != material::TextureDimension::d2) {
                    complete = false;
                    break;
                }
                batch.textures[i] = texture->resource;
            }
            if (!complete) {
                missing.emplace(material.index, "upload");
                ++unbound;
                continue;
            }
            batch.records = prefix + "/" + std::to_string(material.index);
            // 每批 64×64 个记录槽，实际溢出仍由写入端报告。
            batch.capacity = std::uint32_t(std::min<std::uint64_t>(4096, demand.capacity));
            batches.emplace(index, std::move(batch));
        }
        if (batches.empty()) {
            return;
        }
        // 一个视图内统一选择偏移路径。仅在全部实际批次具备向量技术时启用预通道。
        vector_path = draft.frame.effect_distortion_vectors && std::ranges::all_of(batches, [](const auto &entry) {
            const auto &m = entry.second.material;
            return m.displacement == UINT32_MAX || (m.requests & (1u << 16));
        });
        indices = prefix + "/indices";
        constexpr std::array corners{0u, 1u, 2u, 2u, 1u, 3u};
        const auto bytes = std::as_bytes(std::span(corners));
        PassBuffer index_buffer{bytes.size(), VK_BUFFER_USAGE_INDEX_BUFFER_BIT};
        index_buffer.initial.assign(bytes.begin(), bytes.end());
        model.plan.resources.push_back({indices, std::move(index_buffer), true});
        for (const auto &[index, batch] : batches) {
            model.plan.resources.push_back(
                {batch.records, PassBuffer{batch.capacity * sizeof(QuadRecord), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT}});
            model.draft.result.execution.frame_inputs.push_back(batch.records);
            if (batch.material.displacement != UINT32_MAX) {
                if (!has_offset && std::max(draft.frame.extent.width, draft.frame.extent.height) > 1) {
                    filter_dispatch = prefix + "/filter-dispatch";
                    model.plan.resources.emplace_back(
                        filter_dispatch, PassBuffer{sizeof(filter_groups), VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT});
                    model.draft.result.execution.frame_inputs.push_back(filter_dispatch);
                    for (unsigned i = 0; i < filter_groups.size(); ++i) {
                        const auto size = draft.frame.extent;
                        filter_groups[i] = {(std::max(1u, size.width >> (i + 1)) + 7) / 8,
                            (std::max(1u, size.height >> (i + 1)) + 7) / 8,
                            1};
                    }
                }
                has_offset = true;
                continue;
            }
            has_color = true;
            model.plan.resources.emplace_back(batch.records + "/dispatch",
                PassBuffer{sizeof(VkDispatchIndirectCommand), VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT});
            model.draft.result.execution.frame_inputs.push_back(batch.records + "/dispatch");
            PassBuffer probes{
                batch.capacity * 16u, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
            probes.host_visible = false;
            model.plan.resources.emplace_back(
                batch.records + "/dc", std::move(probes), false, ResourceLifetime::transient);
            model.plan.passes.push_back({batch.records + "/reset", PassBufferFill{batch.records + "/dc", 0}});
        }
    }

    bool QuadDraws::write(render::PassRenderer &execution,
        const render::VisibilityView &view,
        const ParticleFrame &frame,
        ViewObservations &observations,
        diagnostics::Failure &failure) {
        for (auto &[index, batch] : batches) {
            batch.packed.clear();
        }
        std::uint32_t culled = 0, overflow = 0, packed = 0, unavailable = 0;
        std::array<std::uint32_t, QuadMaterial::slots.size()> layouts{};
        std::uint32_t direct_uv = 0, displaced = 0;
        const auto axis = [&](std::size_t row) {
            const auto &m = view.source_clip;
            const auto len = std::max(1e-8f, std::hypot(m[row], m[row + 4], m[row + 8]));
            return Point3{m[row] / len, m[row + 4] / len, m[row + 8] / len};
        };
        const auto right = axis(0), up = axis(1);
        std::map<std::uint32_t, std::uint32_t> components;
        observations.particle_focus.reset();
        for (auto q : frame.quads) {
            auto found = batches.find(q.material);
            if (found == batches.end() || !found->second.material.accepts(*q.emitter)) {
                if (independent) {
                    const auto reason = missing.find(q.material);
                    ++observations.particles[std::format("unbound_{}_{}_{}_{}_{}",
                        q.definition,
                        q.emitter->index,
                        q.candidate,
                        q.material,
                        reason == missing.end() ? "controls" : reason->second)];
                }
                ++unavailable;
                continue;
            }
            // AD73770 先以伸长后的中心求横轴，偏移与四元数共用同一组轴。
            const bool streak = q.emitter->plan.output == ParticleOutput::streak;
            const bool oriented = q.emitter->plan.output == ParticleOutput::oriented;
            auto horizontal = oriented ? q.horizontal : right;
            if (streak && !streak_width_axis(q, view.source_eye, horizontal)) {
                ++culled;
                continue;
            }
            auto vertical = streak || oriented ? q.vertical : up;
            const float radius = std::hypot(q.size[0], q.size[1]);
            const auto dx = q.pivot[0] * q.size[0], dy = q.pivot[1] * q.size[1];
            const auto c = std::cos(q.angle), s = std::sin(q.angle);
            const auto offset_x = oriented ? dx : c * dx - s * dy;
            const auto offset_y = oriented ? dy : s * dx + c * dy;
            render::SpatialBounds box;
            for (std::size_t i = 0; i < 3; ++i) {
                q.position[i] -= horizontal[i] * offset_x + vertical[i] * offset_y;
                if (oriented) {
                    horizontal[i] = c * q.horizontal[i] + s * q.vertical[i];
                    vertical[i] = c * q.vertical[i] - s * q.horizontal[i];
                }
                box.min[i] = q.position[i] - radius;
                box.max[i] = q.position[i] + radius;
            }
            if (view.cull_frustum && !render::intersects_view(view, box)) {
                ++culled;
                continue;
            }
            auto &batch = found->second;
            if (batch.packed.size() >= batch.capacity) {
                ++overflow;
                continue;
            }
            const auto tile = static_cast<unsigned>(batch.packed.size());
            auto record = pack(q, batch.material);
            if (batch.material.rotate_uv || batch.material.distortion != UINT32_MAX ||
                batch.material.detail_mask != UINT32_MAX || batch.material.flow != UINT32_MAX) {
                // 保留完整时间精度。+52 低半为帧相位，+28 的高低字节分别用于翻转和形状。
                const auto time = std::bit_cast<std::uint32_t>(frame.seconds);
                record.phase |= time & 0xffff0000u;
                record.control |= (time & 0xffffu) << 8;
            }
            if (streak || oriented) {
                pack_axes(record, horizontal, vertical);
                ++observations.particles[oriented ? "packed_oriented" : "packed_streaks"];
            }
            direct_uv += !batch.material.frames;
            const auto image_count = std::ranges::count_if(batch.textures, [](const auto &texture) {
                return !texture.empty();
            });
            ++layouts[image_count - 1];
            record.light_uv = ((tile % 64 * 8) << 13) | (tile / 64 * 8);
            batch.packed.push_back(record);
            ++packed;
            if (independent) {
                ++components[q.root_component];
                if (q.parent_slot) {
                    ++observations.particles[std::format("child_packed_{}_{}_{:016x}_{}_{}_{}",
                        q.root_component,
                        *q.parent_slot,
                        q.definition,
                        q.emitter->index,
                        q.candidate,
                        q.material)];
                }
                if (batch.material.covered_emission()) {
                    ++observations.particles["packed_covered_emission"];
                }
                if (radius > 0 && (!observations.particle_focus || radius > observations.particle_focus->radius)) {
                    observations.particle_focus = ParticleFocus{q.position, radius};
                }
            }
        }
        for (auto &[index, batch] : batches) {
            if (independent) {
                observations.particles[std::format("material_{}_packed", index)] = std::uint32_t(batch.packed.size());
            }
            const VkDispatchIndirectCommand dispatch{static_cast<unsigned>(batch.packed.size()), 1, 1};
            if (batch.material.displacement != UINT32_MAX) {
                displaced += dispatch.x;
            }
            if ((batch.material.displacement == UINT32_MAX &&
                    !execution.write_buffer(
                        batch.records + "/dispatch", std::as_bytes(std::span(&dispatch, 1)), failure)) ||
                !execution.write_buffer(batch.records, std::as_bytes(std::span(batch.packed)), failure)) {
                return false;
            }
        }
        if (!filter_dispatch.empty()) {
            const decltype(filter_groups) idle{};
            const auto &groups = displaced ? filter_groups : idle;
            if (!execution.write_buffer(filter_dispatch, std::as_bytes(std::span(groups)), failure)) {
                return false;
            }
        }
        auto &stats = observations.particles;
        for (const auto &[index, count] : components) {
            stats[std::format("component_{}_packed", index)] = count;
        }
        stats["bound_materials"] = std::uint32_t(batches.size());
        stats["missing_uploads"] = unbound;
        stats["unbound_samples"] = unavailable;
        stats["frustum_culled"] = culled;
        stats["overflow"] = overflow;
        if (has_offset) {
            stats["packed_displacement"] = displaced;
            stats["displacement_request"] = vector_path ? 16u : 9u;
        }
        stats["packed"] = packed;
        stats["packed_direct_uv"] = direct_uv;
        stats["packed_one_image"] = layouts[0];
        stats["packed_two_images"] = layouts[1];
        stats["packed_three_images"] = layouts[2];
        stats["packed_four_images"] = layouts[3];
        stats["packed_five_images"] = layouts[4];
        stats["packed_six_images"] = layouts[5];
        stats["record_bytes"] = packed * sizeof(QuadRecord);
        return true;
    }
    namespace {
        render::PassGraphics quad_pass(ModelDraws &model,
            const QuadDraws::Batch &batch,
            const std::string &indices,
            const std::shared_ptr<std::string> &code) {
            using namespace render;
            const auto &draft = model.draft;
            PassGraphics pass;
            pass.source = {"ff/quad.hlsl", code};
            pass.vertex = "quadVertex";
            pass.extent = draft.frame.extent;
            pass.state.samples = draft.frame.samples;
            pass.state.depth_format = draft.depth_format;
            pass.state.stencil_format = draft.stencil ? draft.depth_format : VK_FORMAT_UNDEFINED;
            pass.state.depth_test = true;
            pass.state.depth_write = false;
            pass.state.depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
            pass.depth = PassDepth{draft.prefix + "/depth"};
            pass.bindings = {{0, 0, draft.prefix + "/frame"},
                {0, 1, batch.records + "/material"},
                {0, 2, batch.records},
                {0, 5, draft.prefix + "/sampler"}};
            std::string defines;
            const auto bind = [&](unsigned index, unsigned slot, std::string_view feature) {
                if (!batch.textures[index].empty()) {
                    pass.bindings.push_back({0, slot, batch.textures[index]});
                    defines += std::format("#define {} 1\n", feature);
                }
            };
            bind(0, 8, "QUAD_BASE");
            bind(1, 3, "QUAD_MASK");
            bind(2, 4, "QUAD_FILTER");
            bind(4, 13, "QUAD_EMISSION");
            bind(5, 14, "QUAD_EMISSION_RAMP");
            bind(6, 15, "QUAD_COLOR_RAMP");
            bind(7, 16, "QUAD_DISTORT");
            bind(8, 8, "QUAD_DISPLACEMENT");
            bind(9, 17, "QUAD_DETAIL");
            bind(10, 18, "QUAD_FLOW");
            if (batch.material.flow_mask != UINT32_MAX) {
                pass.bindings.push_back({0, 19, batch.textures[11]});
            }
            if (batch.material.weighted_frames) {
                defines += "#define QUAD_WEIGHTED 1\n";
            }
            if (batch.material.rotate_uv) {
                defines += "#define QUAD_ROTATE 1\n";
            }
            if (!defines.empty()) {
                pass.source = {"ff/quad.hlsl", std::make_shared<std::string>(defines + *code)};
            }
            auto &draw = pass.draws.emplace_back();
            draw.index_buffer = indices;
            draw.count = 6;
            draw.instances = batch.capacity;
            draw.uploaded_instances = {{batch.records, static_cast<unsigned>(sizeof(QuadRecord))}};
            return pass;
        }
    }
    void QuadDraws::extinction(ModelDraws &model, std::string_view source) const {
        using namespace render;
        if (batches.empty()) {
            return;
        }
        const auto &frame = model.draft.frame;
        const VkExtent2D grid{(frame.extent.width + 7) / 8, (frame.extent.height + 7) / 8};
        auto &plan = model.plan;
        const auto prefix = model.draft.prefix + "/quads";
        const auto columns = prefix + "/columns", volume = prefix + "/transmission";
        PassBuffer storage{VkDeviceSize(grid.width) * grid.height * 34 * sizeof(std::uint32_t),
            VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
        storage.host_visible = false;
        plan.resources.emplace_back(columns, std::move(storage), false, ResourceLifetime::transient);
        plan.passes.push_back({columns + "/reset", PassBufferFill{columns, 0}});
        auto code = std::make_shared<std::string>("#define QUAD_VBT 1\n");
        code->append(material::quad_surface_source()).append("\n").append(source);
        for (const auto &[index, batch] : batches) {
            const auto &m = batch.material;
            if (m.displacement != UINT32_MAX) {
                continue;
            }
            const auto motion = std::bit_cast<std::array<std::uint32_t, 4>>(m.uv_motion);
            const std::array constants{m.columns,
                m.rows,
                m.frames,
                m.requests,
                m.layer[0][0],
                m.layer[1][0],
                m.layer[2][0],
                m.layer[3][0],
                grid.width,
                grid.height,
                frame.extent.width,
                frame.extent.height,
                m.layer[0][1],
                m.layer[1][1],
                m.layer[3][2],
                0u,
                motion[0],
                motion[1],
                motion[2],
                motion[3]};
            const auto bytes = std::as_bytes(std::span(constants));
            PassBuffer params{bytes.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT};
            params.initial.assign(bytes.begin(), bytes.end());
            plan.resources.emplace_back(batch.records + "/material", std::move(params), true);
            if ((m.modulation != UINT32_MAX || m.coverage != UINT32_MAX) && (m.requests & (1u << 14))) {
                auto pass = quad_pass(model, batch, indices, code);
                pass.fragment = "quadExtinction";
                pass.bindings.push_back({0, 6, columns});
                plan.passes.push_back({batch.records + "/extinction", std::move(pass)});
            }
        }
        vulkan::ImageDescription image{
            grid, VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT};
        image.type = VK_IMAGE_TYPE_3D;
        image.depth = 128;
        plan.resources.emplace_back(volume, PassImage{image, {}}, false, ResourceLifetime::transient);
        PassCompute integrate{{"ff/quad.hlsl", code},
            "integrateColumns",
            {(grid.width + 7) / 8, (grid.height + 7) / 8, 1},
            {{0, 6, columns}, {0, 7, volume, true}}};
        plan.passes.push_back({volume, std::move(integrate)});
    }

    void QuadDraws::composite(
        ModelDraws &model, std::string_view source, std::string_view lighting, std::string_view grid) const {
        using namespace render;
        auto &plan = model.plan;
        const auto &draft = model.draft;
        const auto &prefix = draft.prefix;
        auto light = std::make_shared<std::string>("#define QCODEX_MAP_VERTEX_SKY_IRRADIANCE 1\n");
        light->append(scene_shader_source()).append("\n").append(material::quad_surface_source());
        if (!grid.empty()) {
            light->append("\n#define FF_LIGHT_GRID 1\n").append(grid);
        }
        light->append("\n").append(lighting);
        auto color = std::make_shared<std::string>("#define QUAD_COLOR 1\n");
        color->append(material::quad_surface_source()).append("\n").append(source);
        for (const auto &[index, batch] : batches) {
            if (batch.material.displacement != UINT32_MAX) {
                continue;
            }
            const auto &base = batch.records;
            const auto atlas = base + "/light", temp = base + "/scatter", medium = base + "/medium";
            vulkan::ImageDescription image{{8 * std::min(batch.capacity, 64u), 8 * ((batch.capacity + 63) / 64)},
                VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT};
            const bool with_normal = batch.material.normal != UINT32_MAX;
            if (with_normal) {
                image.array_layers = 3;
                image.array_view = true;
            }
            plan.resources.emplace_back(atlas, PassImage{image, {}}, false, ResourceLifetime::transient);
            plan.resources.emplace_back(temp, PassImage{image, {}}, false, ResourceLifetime::transient);
            image.array_layers = 2;
            image.array_view = true;
            plan.resources.emplace_back(medium, PassImage{image, {}}, false, ResourceLifetime::transient);
            const auto variant = [&](const auto &source_code) {
                auto code = std::make_shared<std::string>(batch.material.rgb_normal
                        ? "#define QUAD_NORMAL 1\n#define QUAD_RGB_NORMAL 1\n"
                        : "#define QUAD_NORMAL 1\n");
                code->append(material_library::material_bundle().files.at("lib/cod/cod_nog.hlsl"));
                code->append("\n").append(*source_code);
                return code;
            };
            const auto program =
                with_normal ? std::make_shared<std::string>("#define QUAD_NORMAL 1\n" + *light) : light;
            const auto dispatch = [&](std::string entry, std::vector<PassBinding> bindings) {
                PassCompute pass{{"ff/quad_light.hlsl", program}, entry, {1, 1, 1}, std::move(bindings)};
                pass.indirect = {base + "/dispatch", 0};
                plan.passes.push_back({base + "/" + entry, std::move(pass)});
            };
            std::vector<PassBinding> inputs{{0, 0, prefix + "/frame"},
                {0, 2, prefix + "/lights"},
                {0, 200, base},
                {0, 201, base + "/dc"},
                {0, 203, atlas, true},
                {0, 204, medium, true}};
            bind_map_sky_irradiance(inputs, prefix);
            bind_map_baked_lighting(inputs, prefix);
            if (!grid.empty()) {
                inputs.push_back({0, 17, prefix + "/map-spot-lights"});
                inputs.push_back({0, 112, prefix + "/ff-light-grid"});
            }
            dispatch("quadLight", std::move(inputs));
            dispatch("scatterX", {{0, 200, base}, {0, 202, atlas}, {0, 203, temp, true}});
            dispatch("scatterY", {{0, 200, base}, {0, 202, temp}, {0, 203, atlas, true}});
            auto pass = quad_pass(model, batch, indices, with_normal ? variant(color) : color);
            if (with_normal) {
                pass.bindings.push_back({0, 11, batch.textures[3]});
                if (!batch.material.rgb_normal) {
                    pass.bindings.push_back({0, 12, prefix + "/ff-energy"});
                }
            }
            pass.fragment = "quadColor";
            const bool multi = draft.frame.samples != VK_SAMPLE_COUNT_1_BIT;
            pass.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
            pass.colors = {
                {prefix + (multi ? "/hdr-msaa" : "/hdr"), model.context.hdr_resolve, VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
            auto &blend = pass.state.colors.front().blend;
            blend.blendEnable = VK_TRUE;
            blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
            blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
            blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
            blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            pass.bindings.insert(pass.bindings.end(),
                {{0, 6, prefix + "/quads/columns"},
                    {0, 7, prefix + "/quads/transmission"},
                    {0, 9, atlas},
                    {0, 10, medium}});
            plan.passes.push_back({base + "/color", std::move(pass)});
        }
    }
    namespace {
        /// @brief COD26 动态半径路径。源和目标等宽时按整数位置成对积分，中心只计半份。
        struct OffsetKernel {
            std::uint32_t radius = 0;
            float spacing = 1;
            float padding[2]{};
            std::array<float, 516> weights{};
        };

        OffsetKernel offset_kernel(unsigned width, unsigned level) {
            OffsetKernel kernel;
            const double scale = double(width) * level / 1280.;
            const auto point = [scale](double x) {
                return std::exp(-.5 * x * x / (scale * scale));
            };
            double sum = 0;
            for (unsigned i = 0; i < 256; ++i) {
                const double pair = (i ? point(2 * i) : .5) + point(2 * i + 1);
                sum += pair;
                kernel.weights[i] = float(pair);
            }
            unsigned count = 256;
            while (count > 1 && kernel.weights[count - 1] < .02 * sum) {
                --count;
            }
            kernel.radius = std::min(511u, 2 * count + 1);
            const double sigma = (.4 * kernel.radius + .5) * std::numbers::sqrt2;
            const double norm = 2 * std::erf((kernel.radius + .5) / sigma);
            for (unsigned i = 0; i <= kernel.radius; ++i) {
                kernel.weights[i] = float((std::erf((i + .5) / sigma) - std::erf((i - .5) / sigma)) / norm);
            }
            return kernel;
        }

        /// @brief 在透明主色完成后冻结图像。前一级独立采样，最终链只在全部写完后读取。
        void scene_chain(
            ModelDraws &model, const std::string &chain, std::string_view filter, const std::string &dispatch_buffer) {
            using namespace render;
            auto &plan = model.plan;
            const auto &draft = model.draft;
            const auto size = draft.frame.extent;
            const auto levels = std::min<unsigned>(5u, std::bit_width(std::max(size.width, size.height)));
            constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
            constexpr auto usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            plan.resources.emplace_back(chain,
                PassImage{{size, format, usage, VK_IMAGE_ASPECT_COLOR_BIT, VK_SAMPLE_COUNT_1_BIT, levels}},
                false,
                ResourceLifetime::transient);
            auto input = draft.prefix + "/hdr";
            plan.passes.emplace_back(chain + "/0", PassImageCopy{input, chain});
            auto code = std::make_shared<std::string>("#define OFFSET_FILTER 1\n");
            code->append(filter);
            const PassSource source{"ff/displacement.hlsl", code};
            for (unsigned i = 1; i < levels; ++i) {
                const VkExtent2D extent{std::max(1u, size.width >> i), std::max(1u, size.height >> i)};
                const auto name = chain + "/" + std::to_string(i);
                const auto kernel = offset_kernel(size.width, i);
                const auto bytes = std::as_bytes(std::span(&kernel, 1));
                PassBuffer params{bytes.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT};
                params.initial.assign(bytes.begin(), bytes.end());
                plan.resources.emplace_back(name + "/kernel", std::move(params), true);
                constexpr auto flags = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
                plan.resources.emplace_back(name,
                    PassImage{{extent, format, flags | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}},
                    false,
                    ResourceLifetime::transient);
                plan.resources.emplace_back(
                    name + "/temp", PassImage{{extent, format, flags}}, false, ResourceLifetime::transient);
                const auto dispatch = [&](std::string entry, const std::string &from, const std::string &to) {
                    PassCompute pass{source, entry, {}, {{0, 0, from}, {0, 1, to, true}, {0, 3, name + "/kernel"}}};
                    pass.indirect = {dispatch_buffer, (i - 1) * sizeof(VkDispatchIndirectCommand)};
                    if (entry == "downsample") {
                        pass.bindings.push_back({0, 2, draft.prefix + "/sampler"});
                    }
                    plan.passes.emplace_back(name + "/" + entry, std::move(pass));
                };
                dispatch("downsample", input, name);
                dispatch("vertical", name, name + "/temp");
                dispatch("horizontal", name + "/temp", name);
                plan.passes.emplace_back(name + "/copy", PassImageCopy{name, chain, i});
                input = name;
            }
        }
    }

    void QuadDraws::offset(ModelDraws &model, std::string_view quad, std::string_view filter) const {
        using namespace render;
        const auto &draft = model.draft;
        auto &plan = model.plan;
        const auto &prefix = draft.prefix;
        const auto chain = prefix + "/offset-scene", vectors = prefix + "/offset-vectors";
        const auto samples = draft.frame.samples;
        const bool multi = samples != VK_SAMPLE_COUNT_1_BIT;
        const auto hdr = prefix + (multi ? "/hdr-msaa" : "/hdr");
        constexpr auto format = VK_FORMAT_R8G8B8A8_SNORM;
        const auto composite = [&](PassGraphics &pass) {
            pass.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
            auto &blend = pass.state.colors.front().blend;
            blend.blendEnable = VK_TRUE;
            blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
            blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
            blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            pass.colors = {{hdr, model.context.hdr_resolve, VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
        };
        bool first = true;
        for (const auto &[index, batch] : batches) {
            const auto &m = batch.material;
            if (m.displacement == UINT32_MAX) {
                continue;
            }
            const auto size = draft.frame.extent;
            const auto c = std::bit_cast<std::array<std::uint32_t, 4>>(m.offset_scale);
            const auto motion = std::bit_cast<std::array<std::uint32_t, 4>>(m.uv_motion);
            const std::array constants{m.columns,
                m.rows,
                m.frames,
                m.requests,
                c[0],
                c[1],
                c[2],
                c[3],
                0u,
                0u,
                size.width,
                size.height,
                0u,
                0u,
                0u,
                0u,
                motion[0],
                motion[1],
                motion[2],
                motion[3]};
            const auto bytes = std::as_bytes(std::span(constants));
            PassBuffer params{bytes.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT};
            params.initial.assign(bytes.begin(), bytes.end());
            plan.resources.emplace_back(batch.records + "/material", std::move(params), true);
            auto code = std::make_shared<std::string>("#define QUAD_OFFSET 1\n");
            if (!vector_path) {
                code->append("#define QUAD_DIRECT 1\n");
            }
            code->append(material::quad_surface_source()).append("\n").append(quad);
            auto pass = quad_pass(model, batch, indices, code);
            pass.fragment = "quadOffset";
            if (vector_path) {
                if (first) {
                    plan.resources.emplace_back(vectors,
                        PassImage{{size,
                            format,
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                            VK_IMAGE_ASPECT_COLOR_BIT,
                            samples}},
                        false,
                        ResourceLifetime::transient);
                }
                pass.state.colors = {{format}};
                pass.colors = {{vectors, {}, first ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                auto &blend = pass.state.colors.front().blend;
                blend.blendEnable = VK_TRUE;
                blend.srcColorBlendFactor = blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.srcAlphaBlendFactor = blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            } else {
                if (first) {
                    scene_chain(model, chain, filter, filter_dispatch);
                }
                pass.bindings.push_back({0, 9, chain});
                composite(pass);
            }
            first = false;
            plan.passes.emplace_back(batch.records + "/offset", std::move(pass));
        }
        if (!vector_path || first) {
            return;
        }
        scene_chain(model, chain, filter, filter_dispatch);
        PassGraphics pass;
        auto code = std::make_shared<std::string>(multi ? "#define OFFSET_MS 1\n" : "");
        code->append(filter);
        pass.source = {"ff/displacement.hlsl", code};
        pass.vertex = "screen";
        pass.fragment = "resolveOffset";
        pass.extent = draft.frame.extent;
        pass.state.samples = samples;
        pass.state.sample_shading = multi;
        composite(pass);
        pass.bindings = {{0, 0, chain}, {0, 1, vectors}, {0, 2, prefix + "/sampler"}};
        pass.draws = {{}};
        plan.passes.emplace_back(prefix + "/offset-resolve", std::move(pass));
    }
}

#include <qcodex/forward/frame_inputs.hpp>
#include <qcodex/forward/model_plan.hpp>
#include <chrono>
#include <cstring>
#include <qcodex/localization/message.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/pipeline/scene_plan.hpp>
#include <qcodex/forward/display_geometry.hpp>
#include <qcodex/forward/scene_capture.hpp>
#include <qcodex/render/scene_source.hpp>
#include <qcodex/forward/scene_techniques.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <set>
#include <unordered_map>

namespace qcodex::pipeline {
    using namespace materials;
    using namespace render;
    namespace {
        using render::frame_inputs::bytes;
        /// @brief 延迟顶点只保留转换来源，直接生成的顶点借用已冻结的几何。
        class VertexUploadSource final : public BufferSource {
        public:
            VertexUploadSource(const std::shared_ptr<const SceneGeometry> &owner, std::size_t mesh) {
                const auto &vertices = owner->meshes.at(mesh).vertices;
                if (vertices.streamed()) {
                    source = std::make_shared<const GeometryVertices>(vertices);
                } else {
                    source = std::shared_ptr<const GeometryVertices>(owner, &vertices);
                }
            }
            // 仅在整块逐位相同的情况下合并属性。四路 UV 与法线变换始终保留原值。
            std::uint32_t choose_stride(std::stop_token stop) {
                bool uv_zero = true;
                for (std::size_t i = 0; i < source->size(); ++i) {
                    if ((i & 4095) == 0 && stop.stop_requested()) {
                        return stride;
                    }
                    const auto v = source->at(i);
                    const auto &normal = v.normal_transforms;
                    constexpr std::array<float, 4> zero{};
                    if (std::memcmp(&v.joints, &zero, sizeof(zero)) || std::memcmp(&v.weights0, &zero, sizeof(zero)) ||
                        std::memcmp(&v.weights1, &zero, sizeof(zero)) ||
                        std::memcmp(&normal[0], &normal[1], sizeof(zero)) ||
                        std::memcmp(&normal[0], &normal[2], sizeof(zero))) {
                        return stride;
                    }
                    uv_zero = uv_zero && !std::memcmp(&v.texcoords_23, &zero, sizeof(zero));
                }
                stride = offsetof(SceneVertex, joints) + (uv_zero ? 2 : 3) * sizeof(asset::Vec4);
                return stride;
            }
            std::size_t size() const override {
                return source->size() * stride;
            }
            bool read(std::size_t offset,
                std::span<std::byte> output,
                diagnostics::Failure &failure,
                std::stop_token stop) const override {
                if (stride == sizeof(SceneVertex)) {
                    return source->read_bytes(offset, output, failure, stop);
                }
                if (offset > size() || output.size() > size() - offset) {
                    failure = {"invalid_render_input", "Vertex range exceeds packed source"};
                    return false;
                }
                while (!output.empty()) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    auto v = source->at(offset / stride);
                    v.weights0 = v.normal_transforms[0];
                    const auto begin = offset % stride;
                    const auto bytes = (std::min)(output.size(), stride - begin);
                    std::memcpy(output.data(), reinterpret_cast<const std::byte *>(&v) + begin, bytes);
                    output = output.subspan(bytes);
                    offset += bytes;
                }
                return true;
            }

        private:
            std::uint32_t stride = sizeof(SceneVertex);
            std::shared_ptr<const GeometryVertices> source;
        };

        /// @brief 与可见性和捕获共用同一份拓扑，按请求范围直接写入目标。
        class IndexUploadSource final : public BufferSource {
        public:
            explicit IndexUploadSource(GeometryIndices indices) : indices(std::move(indices)) {}
            std::span<const std::byte> contiguous() const override {
                return indices.bytes();
            }
            std::size_t size() const override {
                return indices.bytes().size();
            }
            bool read(std::size_t offset,
                std::span<std::byte> output,
                diagnostics::Failure &failure,
                std::stop_token stop) const override {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (offset > size() || output.size() > size() - offset) {
                    failure = {"invalid_render_input", "Index read exceeds topology"};
                    return false;
                }
                std::ranges::copy(indices.bytes().subspan(offset, output.size()), output.begin());
                return true;
            }

        private:
            GeometryIndices indices;
        };
        void buffer(PassPlan &plan, std::string id, VkBufferUsageFlags usage, std::vector<std::byte> initial) {
            const auto size = initial.size();
            plan.resources.push_back({std::move(id),
                PassBuffer{size, usage, std::move(initial)},
                (usage & (VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT)) != 0});
        }
        /** @brief 视图私有的蒙皮结果先于使用该结果的绘制与加速结构更新。 */
        void append_skin_frame_passes(const SceneGeometry &geometry,
            const std::string &prefix,
            const std::string &joints,
            const std::string &control,
            bool ray_geometry,
            PassPlan &plan) {
            static_assert(sizeof(asset::FrameRebuildTriangle) == 16 && sizeof(asset::Vec2) == 8);
            const auto shader = PassSource{"skin-frame-deformation",
                std::make_shared<const std::string>(frame_shader_source(FrameShader::skin_frame_deformation))};
            const auto group_ids = prefix + "/skin-dismemberment-groups";
            const auto group_points = prefix + "/skin-dismemberment-points";
            if (const auto &dismemberment = geometry.dismemberment) {
                static_assert(sizeof(PreparedDismemberment::Point) == 20);
                const std::uint32_t mode =
                    (dismemberment->detached ? 1u : 0u) | (dismemberment->weight_blend ? 2u : 0u);
                auto points = bytes(mode);
                const auto records = std::as_bytes(std::span(dismemberment->points));
                points.insert(points.end(), records.begin(), records.end());
                buffer(
                    plan, group_ids, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, bytes(std::span(dismemberment->bone_groups)));
                buffer(plan, group_points, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, std::move(points));
            }
            std::vector<RenderPass> passes;
            for (const auto &mesh : geometry.meshes) {
                if (!mesh.frame_deformation || mesh.indices.empty() || mesh.vertices.empty()) {
                    continue;
                }
                const auto base = prefix + "/mesh/" + std::to_string(mesh.mesh);
                const auto result = base + "/vertices";
                PassBuffer vertices;
                vertices.size = mesh.vertices.size() * sizeof(SceneVertex);
                vertices.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
                if (ray_geometry) {
                    vertices.usage |= VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                        VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
                }
                vertices.host_visible = false;
                plan.resources.push_back({result, std::move(vertices)});
                const auto upload = [&](const std::string &id, std::vector<std::byte> data) {
                    if (data.empty()) {
                        data.resize(16);
                    }
                    const auto size = data.size();
                    plan.resources.push_back(
                        {id, PassBuffer{size, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, std::move(data)}, true});
                };
                const auto groups =
                    std::array<std::uint32_t, 3>{static_cast<std::uint32_t>((mesh.vertices.size() + 63) / 64), 1, 1};
                // begin_skin_frame 在检查姿态开关前已复制完整顶点。仅首个蒙皮通道初始化结果，
                // 后续切线帧重建与细分通道仍须读取上一步的输出。
                std::vector<PassBinding> skin_bindings{
                    {0, 1, joints}, {3, 0, base + "/source-vertices"}, {3, 1, result, true}, {3, 2, control}};
                const auto &skin = *mesh.frame_deformation;
                const auto &source_counts = skin.source_influence_counts();
                const auto base_vertices = skin.weights.size();
                const bool masked = geometry.dismemberment && source_counts.size() == base_vertices;
                if (masked) {
                    const auto counts = base + "/skin-influence-counts";
                    const std::vector<std::uint32_t> counts_data(source_counts.begin(), source_counts.end());
                    upload(counts, bytes(std::span(counts_data)));
                    skin_bindings.insert(
                        skin_bindings.end(), {{3, 6, group_ids}, {3, 7, group_points}, {3, 8, counts}});
                }
                if (const auto &rebuild = skin.frame_rebuild) {
                    const auto offsets = base + "/frame-offsets", triangles = base + "/frame-triangles";
                    upload(offsets, bytes(std::span(rebuild->offsets)));
                    upload(triangles, bytes(std::span(rebuild->triangles)));
                    passes.push_back({base + "/skin-for-frame-rebuild",
                        PassCompute{shader,
                            masked ? "cs_skin_dismembered" : "cs_skin_for_frame_rebuild",
                            groups,
                            std::move(skin_bindings)}});
                    passes.push_back({base + "/rebuild-skin-frame",
                        PassCompute{shader,
                            masked ? "cs_rebuild_dismembered_skin_frame" : "cs_rebuild_skin_frame",
                            groups,
                            {{3, 1, result}, {3, 2, control}, {3, 3, offsets}, {3, 4, triangles}}}});
                } else if (const auto &factors = skin.frame_factors) {
                    const auto data = base + "/frame-factors";
                    upload(data, bytes(std::span(factors->coefficients)));
                    skin_bindings.push_back({3, 5, data});
                    const char *entry =
                        masked ? "cs_skin_dismembered_with_frame_factors" : "cs_skin_with_frame_factors";
                    passes.push_back({base + "/skin-with-frame-factors",
                        PassCompute{shader, entry, groups, std::move(skin_bindings)}});
                } else if (masked || mesh.subdivision) {
                    passes.push_back({base + (masked ? "/skin-dismembered" : "/skin-for-subdivision"),
                        PassCompute{shader,
                            masked ? "cs_skin_dismembered" : "cs_skin_for_frame_rebuild",
                            groups,
                            std::move(skin_bindings)}});
                }
                if (const auto &sub = mesh.subdivision) {
                    static_assert(sizeof(asset::SubdivisionPoint) == 12 && sizeof(asset::SubdivisionWeight) == 8);
                    const auto parameters = base + "/subdivision-parameters", points = base + "/subdivision-points",
                               weights = base + "/subdivision-weights", seeds = base + "/subdivision-tangent-sources",
                               fans = base + "/subdivision-normal-pairs";
                    const std::array<std::uint32_t, 5> values{static_cast<std::uint32_t>(base_vertices),
                        static_cast<std::uint32_t>(sub->positions.size()),
                        sub->face_point_count,
                        std::bit_cast<std::uint32_t>(sub->position_radius),
                        masked ? 1u : 0u};
                    upload(parameters, bytes(std::span<const std::uint32_t>(values)));
                    upload(points, bytes(std::span(sub->points)));
                    upload(weights, bytes(std::span(sub->position_weights)));
                    upload(seeds, bytes(std::span(sub->tangent_sources)));
                    upload(fans, bytes(std::span(sub->normal_pairs)));
                    const auto face_groups = std::array<std::uint32_t, 3>{(sub->face_point_count + 63) / 64, 1, 1};
                    const auto remaining = static_cast<std::uint32_t>(sub->positions.size()) - sub->face_point_count;
                    const auto point_groups = std::array<std::uint32_t, 3>{(remaining + 63) / 64, 1, 1};
                    const auto normal_groups = std::array<std::uint32_t, 3>{
                        static_cast<std::uint32_t>((sub->positions.size() + 63) / 64), 1, 1};
                    const std::vector<PassBinding> point_bindings{{3, 1, result},
                        {3, 2, control},
                        {3, 9, parameters},
                        {3, 10, points},
                        {3, 11, weights},
                        {3, 12, seeds}};
                    passes.push_back({base + "/subdivide-faces",
                        PassCompute{shader, "cs_subdivide_skin_faces", face_groups, point_bindings}});
                    passes.push_back({base + "/subdivide-edges-and-vertices",
                        PassCompute{shader, "cs_subdivide_skin_points", point_groups, point_bindings}});
                    passes.push_back({base + "/subdivide-normals",
                        PassCompute{shader,
                            "cs_subdivide_skin_normals",
                            normal_groups,
                            {{3, 1, result}, {3, 2, control}, {3, 9, parameters}, {3, 10, points}, {3, 13, fans}}}});
                }
            }
            plan.passes.insert(
                plan.passes.begin(), std::make_move_iterator(passes.begin()), std::make_move_iterator(passes.end()));
        }
    }
    void bind_lightmap_coordinates(std::vector<PassBinding> &bindings, const std::string &resource) {
        const auto coordinates = std::ranges::find_if(bindings, [](const auto &binding) {
            return binding.group == 2 && binding.binding == 3;
        });
        if (coordinates != bindings.end()) {
            coordinates->resource = resource;
        }
    }
    PassSource source(const Instance &material) {
        const auto &p = material.program->phase("main");
        return {material.program->execution.id + "/main",
            std::shared_ptr<const std::string>(material.program, &p.source.text)};
    }
    bool preserve_order(const Instance &i) {
        return i.state.depth_stencil &&
            (i.state.depth_stencil->stencil ||
                (i.state.depth_stencil->depth_test && i.state.depth_stencil->compare != material::Compare::less_equal));
    }
    /** @brief 只有已启用的显式相机累积合同才分流；禁用累积不隐式授予 ray transport。 */
    bool camera_composition(const Instance &instance) {
        return instance.accumulation_enabled && instance.program->execution.camera_composition;
    }

    /** @brief 共用已准备位置和实例流，只绑定并更新当前相机的深度附件。 */
    void setup_camera_depth_prepass(PassGraphics &pass, const asset::CameraDepthPrepass &depth, bool masked) {
        if (masked) {
            for (auto &color : pass.state.colors) {
                color.blend.colorWriteMask = 0;
            }
        } else {
            pass.fragment.clear();
            pass.state.colors.clear();
            pass.colors.clear();
        }
        pass.state.cull = depth.two_sided ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
        pass.state.depth_bias_constant = depth.bias.bias_constant;
        pass.state.depth_bias_slope = depth.bias.bias_slope;
        pass.state.depth_test = true;
        pass.state.depth_write = true;
        pass.state.depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
        pass.state.stencil.reset();
        pass.state.sample_shading = masked && pass.state.samples != VK_SAMPLE_COUNT_1_BIT;
        pass.state.alpha_to_coverage = false;
    }

    int phase(const Instance &i) {
        if (i.program->execution.depth_only) {
            return depth_only_phase;
        }
        if (i.program->execution.receiver_overlay) {
            return receiver_overlay_phase;
        }
        if (i.program->instance_schema.accumulation_mode == AccumulationMode::additive_surface ||
            i.state.alpha == AlphaMode::accumulation) {
            return 3;
        }
        if (i.state.alpha == AlphaMode::scene_composite) {
            return 1;
        }
        return i.state.alpha == AlphaMode::blended || i.state.blend != BlendEquation::disabled ? 2 : 0;
    }
    namespace {
        asset::Vec3 transform(const Matrix &m, asset::Vec3 v) {
            asset::Vec3 out{};
            for (std::size_t a = 0; a < 3; ++a) {
                out[a] = ((m[a] * v[0] + m[4 + a] * v[1]) + m[8 + a] * v[2]) + m[12 + a];
            }
            return out;
        }
        asset::Vec3 centroid(const PreparedMeshGeometry &mesh) {
            std::array<double, 3> sum{};
            for (const auto &v : mesh.vertices) {
                for (std::size_t a = 0; a < 3; ++a) {
                    sum[a] += v.position[a];
                }
            }
            asset::Vec3 out{};
            if (!mesh.vertices.empty()) {
                for (std::size_t a = 0; a < 3; ++a) {
                    out[a] = static_cast<float>(sum[a] / double(mesh.vertices.size()));
                }
            }
            return out;
        }
        double distance(asset::Vec3 point, const SceneFrame &frame) {
            float squared = 0;
            for (std::size_t a = 0; a < 3; ++a) {
                const auto delta = point[a] - frame.camera_exposure[a];
                squared += delta * delta;
            }
            return squared;
        }

    } // namespace
    void apply_vertex_stride(GraphicsState &state, std::uint32_t stride) {
        if (stride == sizeof(SceneVertex)) {
            return;
        }
        for (auto &binding : state.vertices) {
            if (binding.binding == 0) {
                binding.stride = stride;
            }
        }
        for (auto &a : state.attributes) {
            if (a.binding != 0) {
                continue;
            }
            if (a.location == 6 || a.location == 8 ||
                (a.location == 7 && stride == offsetof(SceneVertex, texcoords_23))) {
                a.offset = offsetof(SceneVertex, joints);
            } else if (a.location >= 16 && a.location <= 18) {
                a.offset = offsetof(SceneVertex, weights0);
            }
        }
    }
    namespace {
        bool prepare_geometry_recipe(std::shared_ptr<const SceneGeometry> source,
            const std::string &prefix,
            std::shared_ptr<const SceneGeometryRecipe> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel,
            bool ray_geometry,
            bool share_static_attributes) {
            QCODEX_MEASURE_SCOPE(Preview::PrepareSceneGeometryRecipe);
            auto result = std::make_shared<SceneGeometryRecipe>();
            result->source = std::move(source);
            result->prefix = prefix;
            result->ray_geometry = ray_geometry;
            result->share_static_attributes = share_static_attributes;
            const auto &geometry = *result->source;
            auto &plan = result->inputs;
            auto &materials = result->materials;
            auto &draws = result->draws;
            auto &material_ids = result->material_ids;
            auto &instance_buffers = result->instance_buffers;
            // 一份冻结几何内，索引总是整块读取且 usage 相同。共享定义，仍为每个绘制保留原资源名。
            std::unordered_map<const std::byte *, std::size_t> topology;
            std::uint64_t shared_index_bytes = 0;
            std::vector<std::uint32_t> strides(geometry.meshes.size(), sizeof(SceneVertex));
            std::uint64_t saved = 0;
            const auto ray_usage = ray_geometry ? VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                    VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT
                                                : 0;
            for (std::size_t n = 0; n < geometry.meshes.size(); ++n) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &mesh = geometry.meshes[n];
                const auto &instances = mesh.placements->values();
                if (mesh.indices.empty() || mesh.vertices.empty()) {
                    continue;
                }
                const auto [id, inserted] = material_ids.try_emplace(mesh.material.get(), materials.size());
                const auto material = id->second;
                if (inserted) {
                    SceneMaterial entry;
                    entry.id = material;
                    entry.instance = mesh.material;
                    materials.push_back(std::move(entry));
                }
                const auto base = prefix + "/mesh/" + std::to_string(mesh.mesh);
                const auto draw_uniform = base + "/draw";
                buffer(plan, draw_uniform, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, bytes(SceneDrawUniform{}));
                if (!mesh.source_buffer.empty()) {
                    const auto source_bytes = std::as_bytes(std::span(mesh.source_buffer));
                    PassBuffer source_buffer;
                    source_buffer.size = source_bytes.size();
                    source_buffer.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
                    source_buffer.initial.assign(source_bytes.begin(), source_bytes.end());
                    source_buffer.host_visible = false;
                    plan.resources.push_back({base + "/source-buffer", std::move(source_buffer), true});
                }
                if (!mesh.lightmap_coordinates.empty()) {
                    auto coordinates = bytes(std::span<const asset::Vec2>(mesh.lightmap_coordinates));
                    plan.resources.push_back({base + "/lightmap-coordinates",
                        PassBuffer{coordinates.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, std::move(coordinates)},
                        true});
                }
                result->draw_uniforms.push_back({draw_uniform, mesh.mesh, mesh.projected_weather_receiver});
                // 准备阶段不带高亮，但保留与主通道相同的实际网格身份。
                const auto preparation_draw_uniform = base + "/preparation-draw";
                SceneDrawUniform preparation_identity{};
                preparation_identity.state[1] = mesh.mesh + 1;
                buffer(plan, preparation_draw_uniform, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, bytes(preparation_identity));
                plan.resources.back().immutable = true;
                auto vertices = std::make_shared<VertexUploadSource>(result->source, n);
                if (share_static_attributes && !mesh.frame_deformation && !mesh.dynamic_capacity) {
                    strides[n] = vertices->choose_stride(cancel);
                    saved += (sizeof(SceneVertex) - strides[n]) * mesh.vertices.size();
                }
                PassBuffer vertex_buffer;
                vertex_buffer.size = vertices->size();
                vertex_buffer.usage = mesh.frame_deformation ? VK_BUFFER_USAGE_STORAGE_BUFFER_BIT
                                                             : VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | ray_usage;
                vertex_buffer.source = std::move(vertices);
                plan.resources.push_back({base + (mesh.frame_deformation ? "/source-vertices" : "/vertices"),
                    std::move(vertex_buffer),
                    true});
                if (!mesh.wire_indices.empty()) {
                    buffer(plan,
                        base + "/wire",
                        VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                        bytes(std::span<const std::uint32_t>(mesh.wire_indices)));
                }
                const auto indices = mesh.indices.bytes();
                const auto [entry, unique] = topology.try_emplace(indices.data(), plan.resources.size());
                if (unique) {
                    PassBuffer index_buffer;
                    index_buffer.size = mesh.indices.bytes().size();
                    index_buffer.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT | ray_usage;
                    index_buffer.source = std::make_shared<IndexUploadSource>(mesh.indices);
                    plan.resources.push_back({base + "/indices", std::move(index_buffer), true});
                } else {
                    auto resource = plan.resources[entry->second];
                    resource.id = base + "/indices";
                    plan.resources.push_back(std::move(resource));
                    shared_index_bytes += indices.size();
                }
                const auto [instance_buffer, upload_instances] =
                    instance_buffers.try_emplace(mesh.placements.get(), base + "/instances");
                if (upload_instances && mesh.dynamic_capacity) {
                    plan.resources.push_back({instance_buffer->second,
                        PassBuffer{mesh.dynamic_capacity * sizeof(SceneInstance), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT}});
                } else if (upload_instances) {
                    buffer(plan,
                        instance_buffer->second,
                        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | (ray_geometry ? VK_BUFFER_USAGE_STORAGE_BUFFER_BIT : 0),
                        bytes(std::span<const SceneInstance>(instances)));
                }
                PassDraw draw;
                draw.vertex_buffers = {{0, base + "/vertices"}, {1, instance_buffer->second}};
                draw.index_buffer = base + "/indices";
                draw.count = static_cast<std::uint32_t>(mesh.indices.size());
                draw.instances = static_cast<std::uint32_t>(instances.size());
                draw.stencil_reference = mesh.material->state.stencil_reference;
                draw.visibility_key = static_cast<std::uint32_t>(n);
                draw.activity_key = static_cast<std::uint32_t>(n);
                if (mesh.vertex_channels) {
                    buffer(plan,
                        base + "/material-values",
                        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | (ray_geometry ? VK_BUFFER_USAGE_STORAGE_BUFFER_BIT : 0),
                        bytes(std::span<const asset::Vec4>(mesh.material_values)));
                    draw.vertex_buffers.push_back({2, base + "/material-values"});
                }
                if (instances.empty()) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.scene.scene_has_no_placement_stream")};
                    return false;
                }
                const auto mirrored = std::size_t(mesh.placements->positive_count());
                const auto selected_phase = phase(*mesh.material);
                const bool separate = selected_phase == 1 || selected_phase == 2;
                for (unsigned winding = 0; winding < 2; ++winding) {
                    const auto first = winding ? mirrored : 0;
                    const auto end_instance = winding ? instances.size() : mirrored;
                    if (first == end_instance) {
                        continue;
                    }
                    SceneDraw item;
                    item.vertex_layout = mesh.vertex_state;
                    apply_vertex_stride(item.vertex_layout, strides[n]);
                    item.draw_uniform = draw_uniform;
                    if (!mesh.source_buffer.empty()) {
                        item.source_buffer = base + "/source-buffer";
                    }
                    if (!mesh.lightmap_coordinates.empty()) {
                        item.lightmap_coordinates = base + "/lightmap-coordinates";
                    }
                    item.preparation_draw_uniform = preparation_draw_uniform;
                    item.activity_key = static_cast<std::uint32_t>(n);
                    item.visible = false;
                    if (winding) {
                        item.vertex_layout.front = item.vertex_layout.front == VK_FRONT_FACE_COUNTER_CLOCKWISE
                            ? VK_FRONT_FACE_CLOCKWISE
                            : VK_FRONT_FACE_COUNTER_CLOCKWISE;
                    }
                    auto preparation = draw;
                    preparation.first_instance = static_cast<std::uint32_t>(first);
                    preparation.instances = mesh.dynamic_capacity ? mesh.dynamic_capacity
                                                                  : static_cast<std::uint32_t>(end_instance - first);
                    if (mesh.dynamic_capacity) {
                        preparation.uploaded_instances = {
                            {instance_buffer->second, static_cast<unsigned>(sizeof(SceneInstance))}};
                    }
                    preparation.visibility_key.reset();
                    item.preparation_draws = {preparation};
                    for (std::size_t begin = first; begin < end_instance;) {
                        auto end = separate ? begin + 1 : end_instance;
                        if (!separate && !geometry.baked_volumes.empty()) {
                            end = begin + 1;
                            while (end < end_instance && instances[end].baked_volume == instances[begin].baked_volume) {
                                ++end;
                            }
                        }
                        auto visible = draw;
                        visible.first_instance = static_cast<std::uint32_t>(begin);
                        visible.instances = static_cast<std::uint32_t>(end - begin);
                        if (mesh.dynamic_capacity) {
                            visible = preparation;
                        }
                        item.draws.push_back(std::move(visible));
                        item.visible = true;
                        begin = end;
                    }
                    if (item.visible) {
                        const auto local = centroid(mesh);
                        const auto append = [&](std::optional<std::uint32_t> instance) {
                            const auto placement = item.draws[instance.value_or(0)].first_instance;
                            const auto point =
                                transform(geometry.display_model, transform(instances[placement].transform, local));
                            const auto suffix = instance
                                ? (separate ? "/instance/" : "/instances/") + std::to_string(placement)
                                : winding ? "/mirrored"
                                          : "";
                            const auto name = prefix + "/surface/" + std::to_string(mesh.mesh) + suffix;
                            draws.push_back({n,
                                material,
                                materials[material].meshes.size(),
                                instance,
                                instances[placement].baked_volume,
                                selected_phase,
                                point,
                                0,
                                name});
                        };
                        if (separate || item.draws.size() > 1) {
                            for (std::size_t index = 0; index < item.draws.size(); ++index) {
                                append(static_cast<std::uint32_t>(index));
                            }
                        } else {
                            append({});
                        }
                    }
                    materials[material].meshes.push_back(std::move(item));
                }
            }
            DisplayGeometry read_1;
            if (!prepare_display_geometry(plan, geometry, prefix, read_1, operation_failure, cancel)) {
                return false;
            }
            result->display = std::move(read_1);
            result->display.vertex_strides = std::move(strides);
            QCODEX_MEASURE_COUNT(Render::SharedVertexAttributeBytes, saved);
            auto scene = std::make_shared<render::RenderScene>();
            scene->resources = plan.resources;
            scene->display_model = geometry.display_model;
            scene->reference_joints = geometry.reference_joints;
            scene->skeleton = geometry.skeleton;
            for (const auto &mesh : geometry.meshes) {
                const auto base = prefix + "/mesh/" + std::to_string(mesh.mesh);
                const auto instances = instance_buffers.find(mesh.placements.get());
                scene->meshes.push_back({base + "/vertices",
                    base + "/indices",
                    instances == instance_buffers.end() ? std::string{} : instances->second,
                    {mesh.placements, mesh.lod_level, mesh.mesh},
                    mesh.vertices.size(),
                    mesh.indices.size(),
                    mesh.visibility_bone});
            }
            result->render_scene = std::move(scene);
            QCODEX_MEASURE_COUNT(Render::SharedIndexDefinitionBytes, shared_index_bytes);
            operation_output = std::move(result);
            return true;
        }
    }
    bool ModelDraws::begin(const PreparedImageUploads &uploads, diagnostics::Failure &operation_failure) {
        auto &result = draft.result;
        auto &frame = draft.frame;
        const auto &prefix = draft.prefix;
        const auto &source_geometry = draft.source;
        const auto &geometry = *source_geometry;
        auto &recipe = draft.recipe;
        auto &grid = draft.grid;
        auto &stencil = draft.stencil;
        auto &depth_format = draft.depth_format;
        auto &materials = draft.materials;
        auto &draws = draft.draws;
        const bool deferred = frame.technique == render::Technique::deferred;
        const bool receiver_overlay_view = deferred && frame.material_display == MaterialDisplay::native;
        const bool path_tracing = frame.technique == render::Technique::path_tracing;
        const bool share_static_attributes = draft.share_static_attributes && !path_tracing;
        const bool ray_geometry = path_tracing || (frame.ray_capable && !share_static_attributes);
        result.execution.frame = frame.values;
        result.execution.extent = frame.extent;
        result.execution.technique = frame.technique;
        result.execution.fixed_visibility = frame.fixed_visibility;
        result.execution.output = prefix + "/output";
        result.execution.frame_uniform = prefix + "/frame";
        plan.compilation = frame.compilation;
        plan.device_programs = frame.device_programs;
        plan.resources = uploads.resources;
        result.execution.joints_buffer = prefix + "/joints";
        if (!geometry.skeleton.joints.empty()) {
            result.execution.skeleton_joints_buffer = prefix + "/skeleton/joints";
        }
        if (!geometry.skeleton.bones.empty()) {
            result.execution.skeleton_bones_buffer = prefix + "/skeleton/bones";
        }
        buffer(plan,
            result.execution.joints_buffer,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            bytes(std::span<const Matrix>(geometry.reference_joints)));
        const auto hdr = prefix + "/hdr";
        const auto msaa = frame.samples == VK_SAMPLE_COUNT_1_BIT ? hdr : prefix + "/hdr-msaa";
        const auto depth = prefix + "/depth", scene = prefix + "/scene", nearest = prefix + "/scene-depth",
                   samples = prefix + "/sample-depth", visibility = prefix + "/visibility",
                   sample_visibility = prefix + "/sample-visibility";
        for (const auto &mesh : geometry.meshes) {
            if (mesh.material->state.depth_stencil && mesh.material->state.depth_stencil->stencil) {
                stencil = true;
            }
        }
        depth_format = stencil ? VK_FORMAT_D32_SFLOAT_S8_UINT : VK_FORMAT_D32_SFLOAT;
        if (!append_frame_resources(plan, frame, prefix, grid, stencil, operation_failure)) {
            return false;
        }
        const auto environment_background = frame.environment ? prefix + "/environment-background" : prefix + "/black";
        const auto environment_specular = frame.environment && !frame.environment->specular.empty()
            ? prefix + "/environment-specular"
            : environment_background;
        context = ProcessingContext{prefix,
            frame.extent,
            frame.samples,
            depth,
            msaa,
            msaa == hdr ? "" : hdr,
            {{0, 0, result.execution.frame_uniform},
                {0, 1, prefix + "/joints"},
                {0, 2, prefix + "/lights"},
                {0, 3, environment_background},
                {0, 4, environment_specular},
                {0, 5, prefix + "/environment-sampler"},
                {0, 6, scene},
                {0, 7, nearest},
                {0, 8, samples},
                {0, 9, sample_visibility},
                {0, 17, prefix + "/map-spot-lights"},
                {0, 65, prefix + "/map-area-spot-lights"},
                {0, 66, prefix + "/map-area-lookup"},
                {0, 67, prefix + "/map-light-profiles"},
                {0, 68, prefix + "/map-light-profile-sampler"}},
            false};
        bind_map_baked_lighting(context.frame_bindings, prefix);
        bind_map_reflection(context.frame_bindings, prefix);
        bind_map_sky_irradiance(context.frame_bindings, prefix);
        bind_map_decals(context.frame_bindings, prefix);
        bind_map_wind(context.frame_bindings, frame.global_wind.get(), prefix);
        bind_projected_weather(context.frame_bindings, frame.projected_weather.get(), prefix);
        bind_map_classified_weather(
            context.frame_bindings, frame.map_classified_weather.get(), bool(frame.map_weather_depth), prefix);
        context.path_tracing = path_tracing;
        if (!recipe || recipe->source != source_geometry || recipe->prefix != prefix ||
            recipe->ray_geometry != ray_geometry || recipe->share_static_attributes != share_static_attributes) {
            std::shared_ptr<const SceneGeometryRecipe> read_1;
            if (!prepare_geometry_recipe(source_geometry,
                    prefix,
                    read_1,
                    operation_failure,
                    cancel,
                    ray_geometry,
                    share_static_attributes)) {
                return false;
            }
            recipe = std::move(read_1);
        }
        result.geometry = recipe;
        result.render_scene = recipe->render_scene;
        result.execution.draw_uniforms = recipe->draw_uniforms;
        plan.resources.insert(plan.resources.end(), recipe->inputs.resources.begin(), recipe->inputs.resources.end());
        plan.shaders = recipe->inputs.shaders;
        materials = recipe->materials;
        std::map<std::size_t, diagnostics::Failure> execution_failures;
        {
            QCODEX_MEASURE_SCOPE(Preview::BindSceneMaterials);
            MaterialPassBindings bindings(plan);
            for (auto &entry : materials) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                diagnostics::Failure native_ray_failure;
                if (frame.material_display != MaterialDisplay::native) {
                    entry.instance = frame.material_display == MaterialDisplay::wire  ? geometry.wire_material
                        : frame.material_display == MaterialDisplay::face_orientation ? geometry.facing_material
                                                                                      : geometry.inspection_material;
                } else if (!uploads.ready(*entry.instance, native_ray_failure)) {
                    if (native_ray_failure.code == "source_changed" || native_ray_failure.code == "cancelled") {
                        operation_failure = native_ray_failure.code == "cancelled" ? diagnostics::cancellation_failure()
                                                                                   : std::move(native_ray_failure);
                        return false;
                    }
                    execution_failures.emplace(entry.id, std::move(native_ray_failure));
                    entry.instance = geometry.diagnostic_material;
                } else if (path_tracing && !camera_composition(*entry.instance) &&
                    !entry.instance->program->execution.receiver_overlay &&
                    !materials::ray_material_supported(*entry.instance, true, native_ray_failure)) {
                    execution_failures.emplace(entry.id, std::move(native_ray_failure));
                    entry.instance = geometry.diagnostic_material;
                }
                if (!entry.instance ||
                    (path_tracing && !camera_composition(*entry.instance) &&
                        !entry.instance->program->execution.receiver_overlay &&
                        !materials::ray_material_supported(*entry.instance, true, operation_failure))) {
                    if (!entry.instance) {
                        operation_failure = {
                            "material_execution_unavailable", "The selected execution material is unavailable"};
                    }
                    return false;
                }
                if ((path_tracing || deferred) && camera_composition(*entry.instance)) {
                    camera_materials.insert(entry.id);
                }
                const auto id = prefix + "/material/" + std::to_string(entry.id);
                BoundMaterial read_2;
                if (!bindings.bind(*entry.instance, id, [&](const auto &input) {
                    return uploads.resolve(input);
                }, read_2, operation_failure, cancel)) {
                    return false;
                }
                entry.bound = std::move(read_2);
                SceneDrawUniform owner{};
                owner.state[0] = static_cast<std::uint32_t>(entry.id + 1);
                if (!bindings.append({id + "/visibility",
                                         PassBuffer{sizeof(owner), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, bytes(owner)},
                                         true},
                        operation_failure)) {
                    return false;
                }
                entry.bound.bindings.push_back({2, 1, id + "/visibility"});
            }
        }
        const auto &material_ids = recipe->material_ids;
        const bool preserve_map_read_only_blend = geometry.map_scene && frame.technique == render::Technique::forward &&
            frame.material_display == MaterialDisplay::native;
        const auto diagnostic_material = [](const PreparedMeshGeometry &mesh, const auto &instance) {
            return instance->description.algorithm == "engine.error" &&
                (!mesh.material_inputs_prepared || instance != mesh.material);
        };
        const auto omits_diagnostic_draw = [&](const PreparedMeshGeometry &mesh, const auto &instance) {
            return preserve_map_read_only_blend && !mesh.placed_model && mesh.native_read_only_blend &&
                diagnostic_material(mesh, instance);
        };
        for (const auto &mesh : geometry.meshes) {
            if (mesh.vertices.empty() || mesh.indices.empty()) {
                continue;
            }
            const auto &selected = materials.at(material_ids.at(mesh.material.get())).instance;
            const bool inactive_receiver = !receiver_overlay_view &&
                frame.material_display == MaterialDisplay::native &&
                selected->program->execution.receiver_overlay.has_value();
            if (!inactive_receiver && !diagnostic_material(mesh, selected)) {
                continue;
            }
            diagnostics::Failure reason;
            if (inactive_receiver) {
                reason = {"native_view_unsupported", "Receiver overlays require the deferred raster view"};
            } else if (mesh.material_diagnostic) {
                reason = {mesh.material_diagnostic->code, mesh.material_diagnostic->message};
            } else if (const auto issue = execution_failures.find(material_ids.at(mesh.material.get()));
                issue != execution_failures.end()) {
                reason = issue->second;
            } else if (!materials::ray_material_supported(*mesh.material, true, reason)) {
                // 保留本次技术拒绝原生程序的实际原因。
            } else {
                reason = {"native_material_unavailable", "The native material was not prepared for the selected view"};
            }
            const auto &key = mesh.native_program;
            const bool omitted = inactive_receiver || omits_diagnostic_draw(mesh, selected);
            result.material_issues.push_back({mesh.mesh,
                mesh.material_slot,
                mesh.source,
                mesh.material_key,
                key.algorithm,
                key.program,
                key.variant,
                omitted ? std::string{} : selected->description.algorithm,
                reason.code,
                localization::render(reason.message),
                mesh.material_support.checked ? std::string(material::support_level_name(mesh.material_support.level))
                                              : "unchecked",
                omitted});
        }
        using Draw = SceneGeometryRecipe::Draw;
        draws = recipe->draws;
        if (preserve_map_read_only_blend) {
            std::erase_if(draws, [&](const Draw &draw) {
                return omits_diagnostic_draw(geometry.meshes[draw.mesh], materials[draw.material].instance);
            });
        }
        for (auto &draw : draws) {
            draw.ordinal = static_cast<std::size_t>(&draw - draws.data());
            draw.phase = phase(*materials[draw.material].instance);
            draw.distance = distance(draw.center, frame.values);
        }
        // The planner owns its copy of scene inputs. Draw descriptions below keep
        // immutable program/binding values and only request group3 surface bindings.
        auto background_materials = materials;
        std::erase_if(background_materials, [&](const auto &material) {
            return camera_materials.contains(material.id);
        });
        if (!MaterialPassPlanner::open(
                plan, context, std::move(background_materials), planner, operation_failure, cancel)) {
            return false;
        }
        return true;
    }

    std::vector<ModelDraws::Draw> ModelDraws::ordered(int selected) const {
        auto &frame = draft.frame;
        const auto &source_geometry = draft.source;
        const auto &geometry = *source_geometry;
        auto &materials = draft.materials;
        auto &draws = draft.draws;
        const bool path_tracing = frame.technique == render::Technique::path_tracing;
        std::vector<Draw> order;
        const bool shared_depth_phase =
            selected == depth_only_phase && !path_tracing && frame.material_display == MaterialDisplay::native;
        for (const auto &d : draws) {
            const auto &mesh = geometry.meshes[d.mesh];
            if (d.phase == selected ||
                (shared_depth_phase && d.phase == 0 && mesh.camera_depth_prepass &&
                    materials[d.material].instance == mesh.material)) {
                order.push_back(d);
            }
        }
        if (selected == 1 || selected == 2) {
            std::size_t start = 0;
            for (std::size_t end = 0; end <= order.size(); ++end) {
                if (end == order.size() || preserve_order(*materials[order[end].material].instance)) {
                    std::stable_sort(order.begin() + start, order.begin() + end, [](const auto &a, const auto &b) {
                        return a.distance > b.distance;
                    });
                    start = end + 1;
                }
            }
        }
        return order;
    }
    bool ModelDraws::graphics(const Draw &d, PassGraphics &pass, diagnostics::Failure &callback_failure) {
        auto &frame = draft.frame;
        const auto &prefix = draft.prefix;
        auto &stencil = draft.stencil;
        auto &depth_format = draft.depth_format;
        auto &materials = draft.materials;
        const auto hdr = prefix + "/hdr";
        const auto msaa = frame.samples == VK_SAMPLE_COUNT_1_BIT ? hdr : prefix + "/hdr-msaa";
        const auto depth = prefix + "/depth", visibility = prefix + "/visibility";
        if ((cancel).stop_requested()) {
            callback_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto &material = materials[d.material];
        const auto &mesh = material.meshes[d.draw];
        const auto &e = material.instance->program->execution;
        pass.source = source(*material.instance);
        pass.vertex = e.vertex;
        pass.fragment = e.fragment;
        pass.extent = frame.extent;
        pass.state = mesh.vertex_layout;
        pass.state.samples = frame.samples;
        pass.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
        pass.state.depth_format = depth_format;
        pass.state.stencil_format = stencil ? depth_format : VK_FORMAT_UNDEFINED;
        qcodex::render::GraphicsState read_1;
        if (!graphics_state(*material.instance, std::move(pass.state), read_1, callback_failure)) {
            return false;
        }
        pass.state = std::move(read_1);
        // 主色仍执行裁剪时，与预通道使用相同的样本位置。
        pass.state.sample_shading = e.frequency == Frequency::sample ||
            (draft.source->meshes[d.mesh].camera_depth_prepass && material.instance->state.alpha == AlphaMode::cutout &&
                frame.samples != VK_SAMPLE_COUNT_1_BIT);
        pass.colors = {{msaa, context.hdr_resolve, VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
        pass.depth = PassDepth{depth, VK_ATTACHMENT_LOAD_OP_LOAD, 0};
        pass.bindings = context.frame_bindings;
        if (d.baked_volume) {
            bind_map_baked_volume(pass.bindings, draft.prefix, d.baked_volume);
        }
        if (mesh.lightmap_coordinates) {
            bind_lightmap_coordinates(pass.bindings, *mesh.lightmap_coordinates);
        }
        if (!draft.frame.surface_lightmaps.empty()) {
            if (const auto atlas = draft.source->meshes[d.mesh].surface_lightmap) {
                bind_map_surface_lightmap(pass.bindings, draft.prefix, *atlas);
            }
        }

        // scene 标志来自实例常量，反射仍会保留未执行分支的纹理。
        // 只有 scene_composite 实例读取不透明快照，其余实例绑定有效的空输入。
        if (material.instance->state.alpha != AlphaMode::scene_composite) {
            for (auto &binding : pass.bindings) {
                if (binding.group == 0 && binding.binding == 6) {
                    binding.resource = prefix + "/black";
                }
            }
        }
        pass.state.colors.push_back({VK_FORMAT_R32G32B32A32_UINT});
        pass.colors.push_back({visibility, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
        pass.bindings.insert(pass.bindings.end(), material.bound.bindings.begin(), material.bound.bindings.end());
        pass.bindings.push_back({2, 0, *mesh.draw_uniform});
        if (e.mesh_source_buffer && mesh.source_buffer) {
            pass.bindings.push_back({2, 2, *mesh.source_buffer});
        }
        std::vector<render::PassBinding> surface;
        if (!planner->surface_bindings(material.id, surface, callback_failure)) {
            return false;
        }
        pass.bindings.insert(pass.bindings.end(), surface.begin(), surface.end());
        pass.draws = d.instance ? std::vector<PassDraw>{mesh.draws.at(*d.instance)} : mesh.draws;
        return true;
    }
    bool ModelDraws::publish(
        int selected, const Draw &d, PassGraphics pass, std::string name, diagnostics::Failure &callback_failure) {
        const auto &geometry = *draft.source;
        const auto &e = draft.materials[d.material].instance->program->execution;
        const bool shared_depth = selected == depth_only_phase && d.phase == 0;
        if (const auto &depth_only = e.depth_only) {
            pass.state.depth_bias_constant = depth_only->bias_constant;
            pass.state.depth_bias_slope = depth_only->bias_slope;
            for (auto &color : pass.state.colors) {
                color.blend.colorWriteMask = 0;
            }
        }
        if (shared_depth) {
            setup_camera_depth_prepass(pass,
                *geometry.meshes[d.mesh].camera_depth_prepass,
                draft.materials[d.material].instance->state.alpha == AlphaMode::cutout);
        }
        if (shared_depth || e.depth_only) {
            name += "/depth-only";
        }
        RenderPass surface_pass{std::move(name), std::move(pass)};
        surface_pass.surface_modes = 3;
        if (selected == 1 || selected == 2) {
            surface_pass.sort_key = d.ordinal;
        }
        if (cancel.stop_requested()) {
            callback_failure = diagnostics::cancellation_failure();
            return false;
        }
        plan.passes.push_back(std::move(surface_pass));
        return true;
    }
    bool ModelDraws::append(int selected, diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(Preview::AppendSceneDraws);
        for (const auto &draw : ordered(selected)) {
            PassGraphics pass;
            if (!graphics(draw, pass, failure) || !publish(selected, draw, std::move(pass), draw.name, failure)) {
                return false;
            }
        }
        return true;
    }
    bool ModelDraws::complete(diagnostics::Failure &operation_failure) {
        auto &result = draft.result;
        auto &view_observations = result.updates->observations;
        view_observations.raster_samples = static_cast<std::uint32_t>(draft.frame.samples);
        view_observations.map_sky_bound = draft.frame.sky_atlas || !draft.frame.sky_alternatives.empty();
        auto &prefix = draft.prefix;
        const auto &geometry = *draft.source;
        const bool ray_geometry = draft.recipe->ray_geometry;
        if (std::ranges::any_of(geometry.meshes, [](const auto &mesh) {
            return mesh.frame_deformation && !mesh.indices.empty() && !mesh.vertices.empty();
        })) {
            result.execution.skin_frame_control = prefix + "/skin-frame-control";
            buffer(result.execution.passes,
                result.execution.skin_frame_control,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                bytes(std::uint32_t{}));
            append_skin_frame_passes(geometry,
                prefix,
                result.execution.joints_buffer,
                result.execution.skin_frame_control,
                ray_geometry,
                result.execution.passes);
        }
        if (std::ranges::none_of(geometry.meshes, [](const auto &mesh) {
            return !mesh.source_buffer.empty();
        })) {
            return true;
        }
        // 资源名借用本次场景的稳定存储。大地图中每个网格只查两次，不再反复扫描整张计划。
        std::unordered_map<std::string_view, const PassResource *> resources;
        resources.reserve(result.render_scene->resources.size());
        for (const auto &resource : result.render_scene->resources) {
            resources.emplace(resource.id, &resource);
        }
        std::unordered_map<std::string_view, std::size_t> observations;
        const bool capture = draft.frame.capture_output;
        const bool include_bytes = !geometry.map_scene || draft.frame.raw_outputs.has_value();
        for (const auto &mesh : geometry.meshes) {
            if (mesh.source_buffer.empty()) {
                continue;
            }
            QCODEX_MEASURE_SCOPE(Preview::ObserveSceneSourceBuffer);
            MeshSourceBufferObservation observation;
            observation.mesh = mesh.mesh;
            observation.surface_index = mesh.surface_index;
            observation.resource = prefix + "/mesh/" + std::to_string(mesh.mesh) + "/source-buffer";
            const auto source = resources.find(observation.resource);
            if (source == resources.end() || !source->second->immutable ||
                !std::holds_alternative<PassBuffer>(source->second->value())) {
                operation_failure = {"invalid_render_input", "Prepared mesh source buffer resource is absent"};
                return false;
            }
            const auto *resource = source->second;
            const auto &buffer = std::get<PassBuffer>(resource->value());
            std::size_t size;
            if (!buffer.initial_size(size, operation_failure)) {
                return false;
            }
            std::vector<std::byte> initial(size);
            if (!buffer.read_initial(0, initial, operation_failure, cancel)) {
                return false;
            }
            const auto expected = std::as_bytes(std::span(mesh.source_buffer));
            if (initial.size() != expected.size() || !std::ranges::equal(initial, expected)) {
                operation_failure = {"invalid_render_input", "Mesh source buffer upload differs from prepared inputs"};
                return false;
            }
            if (!capture) {
                continue;
            }
            observation.source_asset = mesh.source ? mesh.source->asset_id : std::string{};
            observation.material_key = mesh.material_key;
            observation.material_slot = mesh.material_slot;
            observation.native_algorithm = mesh.native_program.algorithm;
            if (!buffer.initial_sha256(observation.initial_sha256, operation_failure, cancel)) {
                return false;
            }
            observation.vertex_resource = prefix + "/mesh/" + std::to_string(mesh.mesh) +
                (mesh.frame_deformation ? "/source-vertices" : "/vertices");
            const auto vertex_resource = resources.find(observation.vertex_resource);
            if (vertex_resource == resources.end() ||
                !std::holds_alternative<PassBuffer>(vertex_resource->second->value())) {
                operation_failure = {"invalid_render_input", "Prepared mesh vertex buffer resource is absent"};
                return false;
            }
            const auto &vertices = std::get<PassBuffer>(vertex_resource->second->value());
            std::vector<std::byte> positions(mesh.vertices.size() * sizeof(asset::Vec3));
            for (std::size_t vertex = 0; vertex < mesh.vertices.size(); ++vertex) {
                if (!vertices.read_initial(vertex * (vertices.size / mesh.vertices.size()),
                        std::span(positions).subspan(vertex * sizeof(asset::Vec3), sizeof(asset::Vec3)),
                        operation_failure,
                        cancel)) {
                    return false;
                }
            }
            if (!crypto::sha256(positions, observation.positions_sha256, operation_failure, cancel)) {
                return false;
            }
            observation.bytes = size;
            observation.usage = buffer.usage;
            observation.immutable = resource->immutable;
            observation.host_visible = buffer.host_visible;
            if (include_bytes) {
                constexpr std::string_view digits = "0123456789abcdef";
                observation.initial_hex.reserve(size * 2);
                for (const auto value : initial) {
                    const auto byte = std::to_integer<unsigned char>(value);
                    observation.initial_hex.push_back(digits[byte >> 4]);
                    observation.initial_hex.push_back(digits[byte & 15]);
                }
            }
            observations.emplace(resource->id, result.source_buffers.size());
            result.source_buffers.push_back(std::move(observation));
        }
        if (observations.empty()) {
            return true;
        }
        std::uint64_t next_observation = 1;
        for (auto &pass : result.execution.passes.passes) {
            if (cancel.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            std::visit([&](auto &operation) {
                if constexpr (requires { operation.bindings; }) {
                    for (const auto &binding : operation.bindings) {
                        const auto found = observations.find(binding.resource);
                        if (found != observations.end()) {
                            auto &observation = result.source_buffers[found->second];
                            observation.bindings.push_back({pass.name, binding.group, binding.binding});
                            if constexpr (requires { operation.draws; }) {
                                for (auto &draw : operation.draws) {
                                    if (!draw.observation_id) {
                                        draw.observation_id = next_observation++;
                                    }
                                    observation.draws.push_back({pass.name,
                                        draw.first_vertex,
                                        draw.first_index,
                                        draw.count,
                                        draw.vertex_offset,
                                        draw.observation_id,
                                        operation.vertex,
                                        operation.fragment});
                                }
                            }
                        }
                    }
                }
            }, pass.value);
        }
        return true;
    }
    bool finish_scene_draft(SceneDraft draft,
        const PreparedImageUploads &uploads,
        ScenePlan &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        QCODEX_MEASURE_SCOPE(Preview::FinishSceneDraft);
        auto &result = draft.result;
        const auto &geometry = *draft.source;
        const auto &frame = draft.frame;
        const auto &prefix = draft.prefix;
        const auto &recipe = draft.recipe;
        const auto &materials = draft.materials;
        const auto &instance_buffers = recipe->instance_buffers;
        const auto &draws = draft.draws;
        const auto &captured_groups = draft.captured_groups;
        const auto grid = draft.grid;
        const auto stencil = draft.stencil;
        const auto depth_format = draft.depth_format;
        const auto samples = prefix + "/sample-depth";
        std::set<ProgramKey> verified;
        for (const auto &material : materials) {
            if (verified.insert(material.instance->program->description.key).second) {
                const auto &program = *material.instance->program;
                if (const auto extra = draft.surface_sources.find(&program); extra != draft.surface_sources.end()) {
                    for (const auto &[channels, source] : extra->second) {
                        for (const auto &shader : result.execution.passes.shaders) {
                            if (shader.source && *shader.source == *source &&
                                !program.validate_reflection(*shader.artifact, operation_failure)) {
                                return false;
                            }
                        }
                    }
                }
                for (const auto &phase : program.phases) {
                    if (cancel.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    for (const auto &shader : result.execution.passes.shaders) {
                        if (shader.source && *shader.source == phase.source.text) {
                            if (!program.validate_reflection(*shader.artifact, operation_failure)) {
                                return false;
                            }
                        }
                    }
                }
            }
        }
        const bool camera_capture = frame.raw_outputs && !draft.camera_composition_prefix.empty() &&
            !frame.raw_outputs->owners.empty() &&
            frame.raw_outputs->owners.front()->program->execution.camera_composition;
        const bool capture_depth = frame.raw_outputs && frame.raw_outputs->scene_sample_depth;
        if (!complete_opaque_depth_requirements(
                result.execution.passes, prefix, operation_failure, cancel, capture_depth && !camera_capture)) {
            return false;
        }
        if (!draft.camera_composition_prefix.empty() &&
            !complete_opaque_depth_requirements(result.execution.passes,
                draft.camera_composition_prefix,
                operation_failure,
                cancel,
                capture_depth && camera_capture)) {
            return false;
        }
        if (frame.raw_outputs) {
            if (!configure_scene_capture(result,
                    geometry,
                    materials,
                    uploads,
                    captured_groups,
                    *frame.raw_outputs,
                    frame.extent,
                    camera_capture ? std::array<std::uint32_t, 2>{2u, 2u} : grid,
                    camera_capture ? draft.camera_composition_prefix + "/sample-depth" : samples,
                    operation_failure)) {
                return false;
            }
        }
        // 固定单帧只允许无叠加的 Lit，不为随后必定剔除的检查视图复制全图绘制命令。
        if (!frame.fixed_visibility &&
            !append_display_passes(result.execution.passes,
                geometry,
                recipe->display,
                instance_buffers,
                prefix,
                frame.extent,
                frame.samples,
                depth_format,
                stencil,
                operation_failure)) {
            return false;
        }

        std::vector<std::optional<std::uint32_t>> sorted_passes(draws.size());
        for (std::size_t index = 0; index < result.execution.passes.passes.size(); ++index) {
            if (const auto key = result.execution.passes.passes[index].sort_key) {
                sorted_passes.at(*key) = static_cast<std::uint32_t>(index);
            }
        }
        // Keep the original phase and stencil/depth barriers. The viewport can
        // re-sort only these surface ranges as the camera moves, without compiling
        // programs or rebuilding native resources.
        for (int selected : {1, 2}) {
            std::vector<ScenePlan::SortEntry> range;
            const auto publish = [&] {
                if (range.size() > 1) {
                    result.execution.sort_ranges.push_back(std::move(range));
                }
                range.clear();
            };
            for (const auto &d : draws) {
                if (d.phase == selected) {
                    if (preserve_order(*materials[d.material].instance)) {
                        publish();
                        continue;
                    }
                    const auto pass = sorted_passes[d.ordinal];
                    if (!pass) {
                        diagnostics::fatal(localization::render(
                            qcodex::localization::message("message.scene.scene_surface_pass_is_absent")));
                    }
                    range.push_back({*pass,
                        d.center,
                        static_cast<std::uint32_t>(d.mesh),
                        materials[d.material].meshes[d.draw].draws.at(d.instance.value_or(0)).first_instance});
                }
            }
            publish();
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool plan_model(BuildDraft build_scene_draft,
        std::shared_ptr<const SceneGeometry> geometry,
        const PreparedImageUploads &uploads,
        SceneView frame,
        std::string prefix,
        ScenePlan &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::shared_ptr<const SceneGeometryRecipe> recipe) {
        const auto planning_started = std::chrono::steady_clock::now();
        SceneDraft draft;
        if (!build_scene_draft(std::move(geometry),
                uploads,
                std::move(frame),
                std::move(prefix),
                draft,
                operation_failure,
                cancel,
                std::move(recipe))) {
            return false;
        }
        const auto compilation = draft.frame.compilation;
        double shader_wait_ms = 0;
        const auto prepare_entries = [&](auto &passes, ViewShaderSelection selection) {
            std::vector<shader::Request> requests;
            if (!view_shader_requests(passes, requests, operation_failure, cancel, selection)) {
                return false;
            }
            const auto started = std::chrono::steady_clock::now();
            std::vector<shader::SharedArtifact> artifacts;
            if (compilation) {
                if (!compilation->compile_many(requests, artifacts, operation_failure, cancel)) {
                    return false;
                }
            } else {
                for (const auto &request : requests) {
                    shader::Artifact compiled;
                    if (!shader::compile(request, compiled, operation_failure, cancel)) {
                        return false;
                    }
                    artifacts.push_back(std::make_shared<const shader::Artifact>(std::move(compiled)));
                }
            }

            shader_wait_ms +=
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
            for (std::size_t index = 0; index < requests.size(); ++index) {
                passes.shaders.push_back({std::move(artifacts[index]), requests[index].source});
            }
            return true;
        };
        ScenePlan plan;
        if (!prepare_entries(draft.result.execution.passes, ViewShaderSelection::surfaces) ||
            !finish_scene_draft(std::move(draft), uploads, plan, operation_failure, cancel) ||
            !prepare_entries(plan.execution.passes, ViewShaderSelection::opaque_reconstruction)) {
            return false;
        }
        plan.cpu_plan_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - planning_started).count() -
            shader_wait_ms;
        plan.shader_wait_ms = shader_wait_ms;
        operation_output = std::move(plan);
        return true;
    }
    jobs::Work<ScenePlan> prepare_model_async(BuildDraft build_scene_draft,
        std::shared_ptr<const SceneGeometry> geometry,
        std::shared_ptr<const PreparedImageUploads> uploads,
        SceneView frame,
        std::string prefix,
        std::stop_token cancel,
        std::shared_ptr<const SceneGeometryRecipe> recipe) {
        if (!frame.compilation) {
            co_return diagnostics::Failure{
                "shader_cache_unavailable", "Background scene preparation requires the shared shader cache"};
        }
        auto compilation = frame.compilation;
        const auto priority = frame.preparation_priority;
        const auto planning_started = std::chrono::steady_clock::now();
        SceneDraft draft;
        diagnostics::Failure failure;
        if (!build_scene_draft(std::move(geometry),
                *uploads,
                std::move(frame),
                std::move(prefix),
                draft,
                failure,
                cancel,
                std::move(recipe))) {
            co_return failure;
        }
        std::vector<shader::Request> requests;
        if (!view_shader_requests(draft.result.execution.passes, requests, failure, cancel)) {
            co_return failure;
        }
        std::vector<std::shared_ptr<const std::string>> sources;
        sources.reserve(requests.size());
        for (const auto &request : requests) {
            sources.push_back(request.source);
        }
        const auto compile_started = std::chrono::steady_clock::now();
        const auto draft_ms = std::chrono::duration<double, std::milli>(compile_started - planning_started).count();
        auto compiled = co_await compilation->start_compile_many(std::move(requests), priority);
        if (!compiled) {
            co_return compiled.error();
        }
        if (cancel.stop_requested()) {
            co_return diagnostics::cancellation_failure();
        }
        const auto finishing_started = std::chrono::steady_clock::now();
        const auto shader_wait_ms =
            std::chrono::duration<double, std::milli>(finishing_started - compile_started).count();
        for (std::size_t index = 0; index < sources.size(); ++index) {
            draft.result.execution.passes.shaders.push_back(
                {std::move(compiled.value()[index]), std::move(sources[index])});
        }
        ScenePlan plan;
        if (!finish_scene_draft(std::move(draft), *uploads, plan, failure, cancel)) {
            co_return failure;
        }
        plan.shader_wait_ms = shader_wait_ms;
        std::vector<shader::Request> depth_requests;
        if (!view_shader_requests(
                plan.execution.passes, depth_requests, failure, cancel, ViewShaderSelection::opaque_reconstruction)) {
            co_return failure;
        }
        std::vector<std::shared_ptr<const std::string>> depth_sources;
        for (const auto &request : depth_requests) {
            depth_sources.push_back(request.source);
        }
        const auto depth_started = std::chrono::steady_clock::now();
        plan.cpu_plan_ms =
            draft_ms + std::chrono::duration<double, std::milli>(depth_started - finishing_started).count();
        auto depth_compiled = co_await compilation->start_compile_many(std::move(depth_requests), priority);
        const auto depth_finished = std::chrono::steady_clock::now();
        plan.shader_wait_ms += std::chrono::duration<double, std::milli>(depth_finished - depth_started).count();
        if (!depth_compiled) {
            co_return depth_compiled.error();
        }
        if (cancel.stop_requested()) {
            co_return diagnostics::cancellation_failure();
        }
        for (std::size_t index = 0; index < depth_sources.size(); ++index) {
            plan.execution.passes.shaders.push_back(
                {std::move(depth_compiled.value()[index]), std::move(depth_sources[index])});
        }
        plan.cpu_plan_ms +=
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - depth_finished).count();
        co_return plan;
    }
} // namespace qcodex::pipeline

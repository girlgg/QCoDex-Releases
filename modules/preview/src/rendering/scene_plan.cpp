#include <chrono>
#include <qcodex/localization/message.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/preview/scene_plan.hpp>
#include "display_geometry.hpp"
#include "scene_capture.hpp"
#include <qcodex/render/scene_source.hpp>
#include <qcodex/render/scene_techniques.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <set>

namespace qcodex::preview {
    using namespace materials;
    namespace {
        using namespace render;
        template<class T> std::vector<std::byte> bytes(std::span<const T> values) {
            const auto data = std::as_bytes(values);
            return {data.begin(), data.end()};
        }
        template<class T> std::vector<std::byte> bytes(const T &value) {
            return bytes(std::span<const T>(&value, 1));
        }
        class VertexUploadSource final : public BufferSource {
        public:
            VertexUploadSource(std::shared_ptr<const SceneGeometry> owner, std::size_t mesh)
                : owner(std::move(owner)), mesh(mesh) {}
            std::size_t size() const override {
                return this->owner->meshes.at(this->mesh).vertices.size() * sizeof(SceneVertex);
            }
            bool read(std::size_t offset,
                std::span<std::byte> output,
                diagnostics::Failure &failure,
                std::stop_token stop) const override {
                return this->owner->meshes.at(this->mesh).vertices.read_bytes(offset, output, failure, stop);
            }

        private:
            std::shared_ptr<const SceneGeometry> owner;
            std::size_t mesh;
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
                std::vector<PassBinding> skin_bindings{
                    {0, 1, joints}, {3, 0, base + "/source-vertices"}, {3, 1, result}, {3, 2, control}};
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
                    (i.state.depth_stencil->depth_test &&
                        i.state.depth_stencil->compare != material::Compare::less_equal));
        }
        /** @brief 只有已启用的显式相机累积合同才分流；禁用累积不隐式授予 ray transport。 */
        bool camera_composition(const Instance &instance) {
            return instance.accumulation_enabled && instance.program->execution.camera_composition;
        }
        constexpr int receiver_overlay_phase = 4, depth_only_phase = 5;

        /** @brief 共用已准备位置和实例流，只绑定并更新当前相机的深度附件。 */
        void setup_camera_depth_prepass(PassGraphics &pass, const asset::CameraDepthPrepass &depth) {
            pass.fragment.clear();
            pass.state.colors.clear();
            pass.colors.clear();
            pass.state.cull = depth.two_sided ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
            pass.state.depth_bias_constant = depth.bias.bias_constant;
            pass.state.depth_bias_slope = depth.bias.bias_slope;
            pass.state.depth_test = true;
            pass.state.depth_write = true;
            pass.state.depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
            pass.state.stencil.reset();
            pass.state.sample_shading = false;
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
    struct SceneGeometryRecipe {
        std::shared_ptr<const render::RenderScene> render_scene;
        std::shared_ptr<const SceneGeometry> source;
        std::string prefix;
        bool ray_geometry = false;
        render::PassPlan inputs;
        std::vector<SceneMaterial> materials;
        std::map<const Instance *, std::size_t> material_ids;
        std::map<const render::InstanceSet *, std::string> instance_buffers;
        struct Draw {
            std::size_t mesh, material, draw;
            std::optional<std::uint32_t> instance;
            std::uint32_t baked_volume;
            int phase;
            asset::Vec3 center;
            double distance;
            std::string name;
        };
        std::vector<Draw> draws;
        std::vector<render::SceneDrawBinding> draw_uniforms;
        DisplayGeometry display;
    };
    namespace {
        bool prepare_geometry_recipe(std::shared_ptr<const SceneGeometry> source,
            const std::string &prefix,
            std::shared_ptr<const SceneGeometryRecipe> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel,
            bool ray_geometry) {
            QCODEX_MEASURE_SCOPE(Preview::PrepareSceneGeometryRecipe);
            auto result = std::make_shared<SceneGeometryRecipe>();
            result->source = std::move(source);
            result->prefix = prefix;
            result->ray_geometry = ray_geometry;
            const auto &geometry = *result->source;
            auto &plan = result->inputs;
            auto &materials = result->materials;
            auto &draws = result->draws;
            auto &material_ids = result->material_ids;
            auto &instance_buffers = result->instance_buffers;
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
                PassBuffer vertex_buffer;
                vertex_buffer.size = vertices->size();
                vertex_buffer.usage = mesh.frame_deformation ? VK_BUFFER_USAGE_STORAGE_BUFFER_BIT
                                                             : VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | ray_usage;
                vertex_buffer.source = std::move(vertices);
                plan.resources.push_back({base + (mesh.frame_deformation ? "/source-vertices" : "/vertices"),
                    std::move(vertex_buffer),
                    true});
                buffer(plan,
                    base + "/wire",
                    VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    bytes(std::span<const std::uint32_t>(mesh.wire_indices)));
                buffer(plan,
                    base + "/indices",
                    VK_BUFFER_USAGE_INDEX_BUFFER_BIT | ray_usage,
                    bytes(std::span<const std::uint32_t>(mesh.indices)));
                const auto [instance_buffer, upload_instances] =
                    instance_buffers.try_emplace(mesh.placements.get(), base + "/instances");
                if (upload_instances) {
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
                    preparation.instances = static_cast<std::uint32_t>(end_instance - first);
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
            auto scene = std::make_shared<render::RenderScene>();
            scene->resources = plan.resources;
            scene->display_model = geometry.display_model;
            scene->reference_joints = geometry.reference_joints;
            scene->skeleton = geometry.skeleton;
            scene->sky_regions = geometry.sky_regions;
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
            operation_output = std::move(result);
            return true;
        }
        /** @brief 在单采样路径或延迟背景完成后执行真实四采样相机累积；不把光学层加入背景 TLAS 或伪造 D0。 */
        bool camera_composition_plan(const SceneView &source_frame,
            const std::string &camera_prefix,
            const std::string &background_prefix,
            bool stencil,
            const std::vector<SceneMaterial> &materials,
            const std::set<std::uint64_t> &camera_materials,
            const MaterialPassPlanner &background,
            PassPlan &output,
            std::vector<ProcessingGroup> &groups,
            std::map<std::uint64_t, std::vector<PassBinding>> &surface_bindings,
            diagnostics::Failure &failure,
            std::stop_token cancel) {
            ViewConfiguration camera = source_frame;
            camera.technique = Technique::forward;
            camera.samples = VK_SAMPLE_COUNT_4_BIT;
            std::array<std::uint32_t, 2> camera_grid{};
            if (!prepare_view_configuration(camera, camera_grid, failure)) {
                return false;
            }
            PassPlan plan;
            if (!append_camera_composition_resources(plan, camera, camera_prefix, camera_grid, stencil, failure)) {
                return false;
            }
            ProcessingContext context{camera_prefix,
                camera.extent,
                camera.samples,
                camera_prefix + "/depth",
                camera_prefix + "/hdr-msaa",
                camera_prefix + "/hdr",
                {{0, 0, camera_prefix + "/frame"},
                    {0, 1, background_prefix + "/joints"},
                    {0, 2, background_prefix + "/lights"},
                    {0,
                        3,
                        source_frame.environment ? background_prefix + "/environment-background"
                                                 : background_prefix + "/black"},
                    {0,
                        4,
                        source_frame.environment && !source_frame.environment->specular.empty()
                            ? background_prefix + "/environment-specular"
                            : source_frame.environment ? background_prefix + "/environment-background"
                                                       : background_prefix + "/black"},
                    {0, 5, background_prefix + "/environment-sampler"},
                    {0, 6, camera_prefix + "/scene"},
                    {0, 7, camera_prefix + "/scene-depth"},
                    {0, 8, camera_prefix + "/sample-depth"},
                    {0, 9, camera_prefix + "/sample-visibility"},
                    {0, 17, background_prefix + "/map-spot-lights"}},
                false};
            bind_map_baked_lighting(context.frame_bindings, background_prefix);
            bind_map_reflection(context.frame_bindings, background_prefix);
            bind_map_sky_irradiance(context.frame_bindings, background_prefix);
            bind_map_decals(context.frame_bindings, background_prefix);
            bind_map_wind(context.frame_bindings, nullptr, background_prefix);
            bind_projected_weather(context.frame_bindings, nullptr, background_prefix);
            bind_map_classified_weather(context.frame_bindings, nullptr, false, background_prefix);
            std::vector<SceneMaterial> selected;
            for (const auto &material : materials) {
                if (camera_materials.contains(material.id)) {
                    selected.push_back(material);
                }
            }
            std::unique_ptr<MaterialPassPlanner> planner;
            if (!MaterialPassPlanner::open(std::move(plan), context, std::move(selected), planner, failure, cancel)) {
                return false;
            }
            ViewPassRequest request{camera, camera_prefix, camera_grid, stencil, false, context.frame_bindings};
            for (auto &stage : view_pass_sequence(request, {})) {
                if (cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (auto *pass = std::get_if<RenderPass>(&stage)) {
                    if (pass->purpose != PassPurpose::display_composite &&
                        !planner->append_scene_pass(std::move(*pass), failure)) {
                        return false;
                    }
                    continue;
                }
                switch (std::get<ViewContribution>(stage)) {
                case ViewContribution::inputs: {
                    if (!planner->append_inputs(failure)) {
                        return false;
                    }
                    break;
                }
                case ViewContribution::opaque: {
                    for (const auto &material : materials) {
                        const auto material_phase = phase(*material.instance);
                        if (camera_materials.contains(material.id) ||
                            (material_phase != 0 && material_phase != depth_only_phase)) {
                            continue;
                        }
                        const auto &execution = material.instance->program->execution;
                        for (const auto &mesh : material.meshes) {
                            if (cancel.stop_requested()) {
                                failure = diagnostics::cancellation_failure();
                                return false;
                            }
                            if (!mesh.visible) {
                                continue;
                            }
                            PassGraphics pass;
                            pass.source = source(*material.instance);
                            pass.vertex = execution.vertex;
                            pass.fragment = material.instance->state.alpha == AlphaMode::cutout ||
                                    !material.instance->program->ray_coverage
                                ? execution.fragment
                                : "fs_path_depth";
                            pass.extent = camera.extent;
                            auto depth_state = mesh.vertex_layout;
                            depth_state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
                            if (!graphics_state(*material.instance, std::move(depth_state), pass.state, failure)) {
                                return false;
                            }
                            pass.state.samples = camera.samples;
                            pass.state.sample_shading = execution.frequency == Frequency::sample;
                            pass.state.depth_format = stencil ? VK_FORMAT_D32_SFLOAT_S8_UINT : VK_FORMAT_D32_SFLOAT;
                            pass.state.stencil_format = stencil ? pass.state.depth_format : VK_FORMAT_UNDEFINED;
                            pass.state.colors.push_back({VK_FORMAT_R32G32B32A32_UINT});
                            for (auto &color : pass.state.colors) {
                                color.blend.colorWriteMask = 0;
                            }
                            if (const auto &depth_only = execution.depth_only) {
                                pass.state.depth_bias_constant = depth_only->bias_constant;
                                pass.state.depth_bias_slope = depth_only->bias_slope;
                            }
                            pass.colors = {
                                {camera_prefix + "/hdr-msaa", camera_prefix + "/hdr", VK_ATTACHMENT_LOAD_OP_LOAD, {}},
                                {camera_prefix + "/visibility", "", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                            pass.depth = PassDepth{camera_prefix + "/depth", VK_ATTACHMENT_LOAD_OP_LOAD, 0};
                            pass.bindings = context.frame_bindings;
                            if (mesh.lightmap_coordinates) {
                                bind_lightmap_coordinates(pass.bindings, *mesh.lightmap_coordinates);
                            }
                            // 与普通不透明绘制一致：覆盖片元保留原丢弃，未启用的 scene 分支绑定有效空输入。
                            // 光学层的真实背景快照在 seed 之后产生，不由深度绘制读取。
                            for (auto &binding : pass.bindings) {
                                if (binding.group == 0 && binding.binding == 6) {
                                    binding.resource = background_prefix + "/black";
                                }
                            }
                            pass.bindings.insert(
                                pass.bindings.end(), material.bound.bindings.begin(), material.bound.bindings.end());
                            if (mesh.draw_uniform) {
                                pass.bindings.push_back({2, 0, *mesh.draw_uniform});
                            }
                            if (execution.mesh_source_buffer && mesh.source_buffer) {
                                pass.bindings.push_back({2, 2, *mesh.source_buffer});
                            }
                            std::vector<PassBinding> surface;
                            if (!background.surface_bindings(material.id, surface, failure)) {
                                return false;
                            }
                            pass.bindings.insert(pass.bindings.end(), surface.begin(), surface.end());
                            pass.draws = mesh.draws;
                            if (!planner->append_scene_pass({camera_prefix + "/opaque/" + std::to_string(material.id) +
                                                                    "/" + std::to_string(mesh.activity_key.value_or(0)),
                                                                std::move(pass),
                                                                {},
                                                                3},
                                    failure)) {
                                return false;
                            }
                        }
                    }
                    break;
                }
                case ViewContribution::additive_groups: {
                    PassGraphics seed;
                    seed.source = {"camera_composition.hlsl",
                        std::make_shared<const std::string>(frame_shader_source(FrameShader::camera_composition))};
                    seed.vertex = "vs_camera_composition";
                    seed.fragment = "fs_camera_composition";
                    seed.extent = camera.extent;
                    seed.state.samples = camera.samples;
                    seed.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
                    seed.colors = {
                        {camera_prefix + "/hdr-msaa", camera_prefix + "/hdr", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                    seed.bindings = {{3, 0, background_prefix + "/hdr"}};
                    seed.draws = {{}};
                    if (!planner->append_scene_pass(
                            {camera_prefix + "/seed-background", std::move(seed), {}, 3}, failure) ||
                        !planner->append_scene_pass({camera_prefix + "/snapshot",
                                                        PassImageCopy{camera_prefix + "/hdr", camera_prefix + "/scene"},
                                                        {},
                                                        3},
                            failure) ||
                        !planner->append_additive_groups(failure)) {
                        return false;
                    }
                    break;
                }
                default: {
                    break;
                }
                }
            }
            if (!planner->append_scene_pass({camera_prefix + "/publish",
                                                PassImageCopy{camera_prefix + "/hdr", background_prefix + "/hdr"},
                                                {},
                                                3},
                    failure)) {
                return false;
            }
            const std::vector<ProcessingGroup> *prepared_groups;
            if (!planner->groups(prepared_groups, failure)) {
                return false;
            }
            groups = *prepared_groups;
            for (const auto &material : materials) {
                if (camera_materials.contains(material.id) &&
                    !planner->surface_bindings(material.id, surface_bindings[material.id], failure)) {
                    return false;
                }
            }
            return planner->take_plan(output, failure);
        }
    } // namespace
    /** @brief CPU 规划到编译完成边界保留的自有场景数据，不包含设备可变状态。 */
    struct SceneDraft {
        ScenePlan result;
        std::shared_ptr<const SceneGeometry> source;
        SceneView frame;
        std::string prefix, camera_composition_prefix;
        std::shared_ptr<const SceneGeometryRecipe> recipe;
        std::vector<SceneMaterial> materials;
        std::vector<SceneGeometryRecipe::Draw> draws;
        std::vector<ProcessingGroup> captured_groups;
        std::array<std::uint32_t, 2> grid{};
        bool stencil = false;
        VkFormat depth_format = VK_FORMAT_UNDEFINED;
    };
    bool ray_technique_supported(
        const SceneGeometry &geometry, render::Technique technique, diagnostics::Failure &failure) {
        if (technique != render::Technique::path_tracing) {
            return true;
        }
        if (!geometry.diagnostic_material ||
            !materials::ray_material_supported(*geometry.diagnostic_material, true, failure)) {
            if (!geometry.diagnostic_material) {
                failure = {"ray_material_unavailable", "The diagnostic execution material is unavailable"};
            }
            return false;
        }
        if (!std::ranges::any_of(geometry.meshes, [](const auto &mesh) {
            return !mesh.vertices.empty() && !mesh.indices.empty() && mesh.indices.size() % 3 == 0 && mesh.placements &&
                !mesh.placements->values().empty();
        })) {
            failure = {"ray_geometry_unavailable", "The scene has no traceable indexed triangles and placements"};
            return false;
        }
        return true;
    }
    bool build_scene_draft(std::shared_ptr<const SceneGeometry> source_geometry,
        const PreparedImageUploads &uploads,
        SceneView frame,
        std::string prefix,
        SceneDraft &draft,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::shared_ptr<const SceneGeometryRecipe> recipe) {
        QCODEX_MEASURE_SCOPE(Preview::BuildSceneDraft);
        if (!source_geometry) {
            operation_failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.scene.scene_geometry_is_unavailable")};
            return false;
        }
        const auto &geometry = *source_geometry;
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!frame.extent.width || !frame.extent.height || prefix.empty()) {
            operation_failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.scene.a_scene_needs_an_extent_and_identity")};
            return false;
        }
        std::array<std::uint32_t, 2> grid{};
        frame.values.model = geometry.display_model;
        if (frame.technique != render::Technique::path_tracing && frame.material_display == MaterialDisplay::native) {
            frame.map_spot_lights = geometry.map_spot_lights;
            frame.map_light_profiles = geometry.map_light_profiles;
            if (frame.technique == render::Technique::forward) {
                frame.map_area_lighting = geometry.map_area_lighting;
                if (!frame.map_environment_replay) {
                    frame.map_reflection_lighting = geometry.map_reflection_lighting;
                }
                const auto light_state = frame.map_environment_replay ? frame.map_environment_replay->light_state : 0;
                frame.map_sky_irradiance = frame.map_sky_irradiance_fallback_override
                    ? frame.map_sky_irradiance_fallback_override
                    : geometry.sky_irradiance_for_state(light_state);
            }
        }
        if (frame.technique == render::Technique::forward &&
            (frame.material_display == MaterialDisplay::native ||
                frame.material_display == MaterialDisplay::geometry)) {
            frame.baked_volumes = geometry.baked_volumes;
            frame.surface_lightmaps = geometry.surface_lightmaps;
            if (frame.map_static_decals) {
                frame.decals = geometry.decals;
            }
        }
        if (frame.map_weather_row &&
            (!geometry.map_weather || *frame.map_weather_row >= geometry.map_weather->rows.size()) &&
            *frame.map_weather_row >= geometry.weather_cloud_shapes.size()) {
            operation_failure = {
                "invalid_capture_settings", "The selected World weather row is absent from the prepared map"};
            return false;
        }
        const auto weather = geometry.surface_weather(frame.map_weather_row, frame.map_weather_phase);
        frame.values.map_weather = {};
        frame.values.map_time[1] = 0.f;
        // 检查材质需要独立于全图包围盒的物理格距。
        frame.values.map_time[3] = geometry.map_scene ? geometry.source_units_per_meter : 0.f;
        frame.map_regional_rain.clear();
        frame.map_regional_rain_capacity = 0;
        frame.map_weather_regions.reset();
        frame.map_spatial_puddles = false;
        if (frame.map_surface_weather && frame.technique == render::Technique::forward &&
            frame.material_display == MaterialDisplay::native) {
            frame.map_classified_weather = frame.apply_map_classified_weather
                ? geometry.classified_weather_for_row(frame.map_weather_row) : nullptr;
            frame.map_weather_regions = geometry.weather_regions_for_row(frame.map_weather_row);
            frame.map_spatial_puddles = frame.map_surface_puddles && frame.map_weather_regions &&
                frame.map_weather_regions->puddle_count != 0;
            frame.map_weather_depth = geometry.map_weather_depth;
            frame.map_regional_rain = geometry.regional_rain_volumes(
                frame.map_weather_row, frame.map_weather_phase, frame.map_surface_puddles);
            frame.map_regional_rain_capacity = geometry.regional_rain_capacity();
            const bool has_base_puddles = frame.map_surface_puddles && geometry.map_weather &&
                std::ranges::any_of(geometry.map_weather->rows, [](const asset::SceneWeatherRow &row) {
                    return row.prepared_base_puddles().value_or(0.f) > 0.f;
                });
            if (frame.map_classified_weather || frame.map_regional_rain_capacity != 0 || has_base_puddles ||
                frame.map_spatial_puddles) {
                frame.map_weather_noise = geometry.map_weather_noise;
            }
            if (frame.map_global_wind) {
                frame.global_wind = geometry.global_wind;
            }
            const auto &eye = frame.values.camera_exposure;
            if (const auto *region = geometry.projected_weather_for_eye({eye[0], eye[1], eye[2]})) {
                frame.projected_weather = region->projection;
            }
            frame.values.map_weather[3] = frame.global_wind ? 1.f : 0.f;
            if (weather) {
                frame.values.map_weather[0] = weather->base_wetness;
                frame.values.map_weather[1] = weather->rain_strength.value_or(0);
                if (frame.map_surface_puddles) {
                    frame.values.map_time[1] = weather->base_puddles.value_or(0.f);
                }
            }
        }
        if (frame.map_water_coverage && geometry.water_coverage && frame.technique == render::Technique::forward) {
            frame.map_water_transmission =
                frame.material_display == MaterialDisplay::native && geometry.water_coverage->transmission.has_value();
            if (frame.map_water_transmission || frame.material_display == MaterialDisplay::geometry) {
                frame.water_coverage = geometry.water_coverage;
            }
        }
        if (auto selected_cloud = geometry.cloud_shape_for_weather(frame.map_weather_row);
            frame.map_cloud_shape && selected_cloud && frame.technique == render::Technique::forward) {
            frame.map_cloud_density = frame.material_display == MaterialDisplay::native && selected_cloud->optics;
            if (frame.map_cloud_density || frame.material_display == MaterialDisplay::geometry) {
                frame.cloud_shape = std::move(selected_cloud);
            }
        }
        if (frame.map_sky && !frame.environment && frame.technique != render::Technique::path_tracing) {
            frame.sky_atlas = geometry.sky_atlas;
            frame.sky_alternatives = geometry.sky_alternatives;
        }
        if (frame.map_color_grade && frame.technique == render::Technique::forward &&
            frame.material_display == MaterialDisplay::native) {
            frame.color_grade = geometry.color_grade;
        }
        if (frame.map_veil && frame.technique == render::Technique::forward &&
            frame.material_display == MaterialDisplay::native &&
            std::min(frame.extent.width, frame.extent.height) > 1) {
            frame.veil = geometry.veil;
        }
        if (frame.map_local_exposure && frame.technique == render::Technique::forward &&
            frame.material_display == MaterialDisplay::native) {
            frame.local_exposure = geometry.local_exposure;
        }
        if (frame.map_atmospheric_fog && frame.technique == render::Technique::forward &&
            (frame.material_display == MaterialDisplay::native ||
                frame.material_display == MaterialDisplay::geometry)) {
            frame.atmospheric_fog = geometry.fog_for_state(frame.map_atmospheric_fog_state);
        }
        if (frame.map_sky_sample) {
            const auto &eye = frame.values.camera_exposure;
            const auto *region =
                render::select_sky_region(geometry.sky_regions, geometry.display_model, {eye[0], eye[1], eye[2]});
            const auto *atlas = frame.map_environment_replay
                ? geometry.sky_for_atlas(frame.map_environment_replay->sky_atlas)
                : geometry.sky_for_region(region);
            if (!frame.map_sky || frame.environment || frame.technique == render::Technique::path_tracing || !atlas ||
                *frame.map_sky_sample > atlas->sampling[3]) {
                operation_failure = {"sky_sample_unavailable", "Requested map sky sample has no verified atlas input"};
                return false;
            }
            frame.values.map_environment[0] = *frame.map_sky_sample;
        }
        if (!prepare_view_configuration(frame, grid, operation_failure)) {
            return false;
        }
        const bool deferred = frame.technique == render::Technique::deferred;
        const bool receiver_overlay_view = deferred && frame.material_display == MaterialDisplay::native;
        const bool path_tracing = frame.technique == render::Technique::path_tracing;
        if (frame.material_display != MaterialDisplay::native) {
            frame.denoise.enabled = false;
        }
        const bool ray_geometry = path_tracing;
        if (ray_geometry && !ray_technique_supported(geometry, frame.technique, operation_failure)) {
            return false;
        }
        ScenePlan result;
        result.frame = frame.values;
        result.has_water_sun_history = frame.map_water_moment_sun_history && frame.water_moment_sun_shadow_reference();
        result.extent = frame.extent;
        result.technique = frame.technique;
        result.fixed_visibility = frame.fixed_visibility;
        result.has_environment = bool(frame.environment);
        result.output = prefix + "/output";
        result.frame_uniform = prefix + "/frame";
        if (frame.map_weather_depth) {
            result.map_weather_depth_resource = prefix + "/map-weather-depth";
        }
        if (frame.water_moment_sun_shadow_reference()) {
            result.map_water_sun_moments_resource = prefix + "/water-static-sun-moments";
        }
        result.lights_buffer = prefix + "/lights";
        if (frame.map_regional_rain_capacity != 0) {
            result.map_regional_rain_buffer = render::map_regional_rain_resource(prefix);
            result.map_regional_rain_capacity = frame.map_regional_rain_capacity;
        }
        if (frame.map_reflection_lighting) {
            result.map_reflection_lighting = frame.map_reflection_lighting;
            result.map_reflection_buffer = prefix + "/map-reflection-probes";
        }
        result.exposure_buffer = prefix + "/exposure";
        result.map_sky_irradiance = frame.map_sky_irradiance;
        if (frame.map_sky_irradiance && frame.map_sky_irradiance->updates_parameters()) {
            result.map_sky_irradiance_parameters = render::map_sky_irradiance_parameters_resource(prefix);
        }
        PassPlan plan;
        plan.compilation = frame.compilation;
        plan.device_programs = frame.device_programs;
        plan.resources = uploads.resources;
        result.joints_buffer = prefix + "/joints";
        if (!geometry.skeleton.joints.empty()) {
            result.skeleton_joints_buffer = prefix + "/skeleton/joints";
        }
        if (!geometry.skeleton.bones.empty()) {
            result.skeleton_bones_buffer = prefix + "/skeleton/bones";
        }
        buffer(plan,
            result.joints_buffer,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            bytes(std::span<const Matrix>(geometry.reference_joints)));
        const auto hdr = prefix + "/hdr";
        const auto msaa = frame.samples == VK_SAMPLE_COUNT_1_BIT ? hdr : prefix + "/hdr-msaa";
        const auto depth = prefix + "/depth", scene = prefix + "/scene", nearest = prefix + "/scene-depth",
                   samples = prefix + "/sample-depth", visibility = prefix + "/visibility",
                   sample_visibility = prefix + "/sample-visibility";
        bool stencil = false;
        for (const auto &mesh : geometry.meshes) {
            if (mesh.material->state.depth_stencil && mesh.material->state.depth_stencil->stencil) {
                stencil = true;
            }
        }
        const auto depth_format = stencil ? VK_FORMAT_D32_SFLOAT_S8_UINT : VK_FORMAT_D32_SFLOAT;
        if (!append_frame_resources(plan, frame, prefix, grid, stencil, operation_failure)) {
            return false;
        }
        const auto environment_background = frame.environment ? prefix + "/environment-background" : prefix + "/black";
        const auto environment_specular = frame.environment && !frame.environment->specular.empty()
            ? prefix + "/environment-specular"
            : environment_background;
        const auto gbuffers = deferred ? deferred_targets(plan, prefix, frame.extent) : std::array<std::string, 5>{};
        const auto &gformats = deferred_formats;
        ProcessingContext context{prefix,
            frame.extent,
            frame.samples,
            depth,
            msaa,
            msaa == hdr ? "" : hdr,
            {{0, 0, result.frame_uniform},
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
        bind_map_classified_weather(context.frame_bindings, frame.map_classified_weather.get(),
            bool(frame.map_weather_depth), prefix);
        context.path_tracing = path_tracing;
        if (!recipe || recipe->source != source_geometry || recipe->prefix != prefix ||
            recipe->ray_geometry != (ray_geometry || frame.ray_capable)) {
            std::shared_ptr<const SceneGeometryRecipe> read_1;
            if (!prepare_geometry_recipe(
                    source_geometry, prefix, read_1, operation_failure, cancel, ray_geometry || frame.ray_capable)) {
                return false;
            }
            recipe = std::move(read_1);
        }
        result.geometry = recipe;
        result.render_scene = recipe->render_scene;
        result.draw_uniforms = recipe->draw_uniforms;
        plan.resources.insert(plan.resources.end(), recipe->inputs.resources.begin(), recipe->inputs.resources.end());
        plan.shaders = recipe->inputs.shaders;
        auto materials = recipe->materials;
        std::set<std::uint64_t> camera_materials;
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
            return preserve_map_read_only_blend && mesh.native_read_only_blend && diagnostic_material(mesh, instance);
        };
        for (const auto &mesh : geometry.meshes) {
            if (mesh.vertices.empty() || mesh.indices.empty()) {
                continue;
            }
            const auto &selected = materials.at(material_ids.at(mesh.material.get())).instance;
            const bool inactive_receiver = !receiver_overlay_view && frame.material_display == MaterialDisplay::native &&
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
        const auto &instance_buffers = recipe->instance_buffers;
        using Draw = SceneGeometryRecipe::Draw;
        auto draws = recipe->draws;
        if (preserve_map_read_only_blend) {
            std::erase_if(draws, [&](const Draw &draw) {
                return omits_diagnostic_draw(geometry.meshes[draw.mesh], materials[draw.material].instance);
            });
        }
        for (auto &draw : draws) {
            draw.phase = phase(*materials[draw.material].instance);
            draw.distance = distance(draw.center, frame.values);
        }
        DeferredReceiverTargets receiver_targets;
        if (receiver_overlay_view && frame.map_static_decals &&
            std::ranges::any_of(draws, [](const Draw &draw) { return draw.phase == receiver_overlay_phase; })) {
            const bool has_color = std::ranges::any_of(draws, [&](const Draw &draw) {
                const auto &overlay = materials[draw.material].instance->program->execution.receiver_overlay;
                return overlay && overlay->writes_color;
            });
            receiver_targets = deferred_receiver_targets(plan, prefix, frame.extent, has_color);
        }
        if (receiver_overlay_view && receiver_targets.source_material.empty() && frame.raw_outputs &&
            std::ranges::contains(frame.raw_outputs->resources, "receiver_source_material")) {
            receiver_targets.source_material = deferred_receiver_source(plan, prefix, frame.extent);
        }
        // The planner owns its copy of scene inputs. Draw descriptions below keep
        // immutable program/binding values and only request group3 surface bindings.
        auto background_materials = materials;
        std::erase_if(background_materials, [&](const auto &material) {
            return camera_materials.contains(material.id);
        });
        std::unique_ptr<MaterialPassPlanner> planner;
        if (!MaterialPassPlanner::open(
                std::move(plan), context, std::move(background_materials), planner, operation_failure, cancel)) {
            return false;
        }
        enum class SurfaceSubset {
            forward,
            gbuffer,
            residual
        };
        const auto append_draws = [&](int selected,
                                      diagnostics::Failure &callback_failure,
                                      SurfaceSubset subset = SurfaceSubset::forward) -> bool {
            QCODEX_MEASURE_SCOPE(Preview::AppendSceneDraws);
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
            for (const auto &d : order) {
                if ((cancel).stop_requested()) {
                    callback_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &material = materials[d.material];
                const auto &mesh = material.meshes[d.draw];
                const auto &e = material.instance->program->execution;
                const bool shared_depth = selected == depth_only_phase && d.phase == 0;
                const auto &receiver_overlay = e.receiver_overlay;
                const bool response = material.instance->program->surface_response &&
                    !material.instance->program->instance_schema.accumulation_mode && !preserve_order(*material.instance) &&
                    (material.instance->state.alpha == AlphaMode::opaque ||
                        material.instance->state.alpha == AlphaMode::cutout);
                if (deferred && selected == 0) {
                    if (subset == SurfaceSubset::forward && response) {
                        continue;
                    }
                    if (subset != SurfaceSubset::forward && !response) {
                        continue;
                    }
                    if (subset == SurfaceSubset::residual &&
                        !material.instance->program->conditional_surface_response) {
                        continue;
                    }
                }
                PassGraphics pass;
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
                pass.state.sample_shading = e.frequency == Frequency::sample;
                pass.colors = {{msaa, context.hdr_resolve, VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                pass.depth = PassDepth{depth, VK_ATTACHMENT_LOAD_OP_LOAD, 0};
                pass.bindings = context.frame_bindings;
                if (d.baked_volume && !frame.baked_volumes.empty()) {
                    bind_map_baked_volume(pass.bindings, prefix, d.baked_volume);
                }
                if (mesh.lightmap_coordinates) {
                    bind_lightmap_coordinates(pass.bindings, *mesh.lightmap_coordinates);
                }
                if (!frame.surface_lightmaps.empty()) {
                    if (const auto atlas = geometry.meshes[d.mesh].surface_lightmap) {
                        bind_map_surface_lightmap(pass.bindings, prefix, *atlas);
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
                if (receiver_overlay) {
                    pass.state.depth_bias_constant = receiver_overlay->depth_bias_constant;
                    pass.state.depth_bias_slope = receiver_overlay->depth_bias_slope;
                    if (receiver_overlay->writes_color) {
                        pass.colors = {{receiver_targets.smoothness, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}},
                            {receiver_targets.base_color, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}},
                            {receiver_targets.metalness, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                        pass.state.colors.resize(pass.colors.size(), pass.state.colors.front());
                    } else {
                        pass.colors = {{receiver_targets.normal, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                        if (!receiver_targets.smoothness.empty()) {
                            pass.fragment = receiver_overlay->split_smoothness_fragment;
                            pass.colors.push_back({receiver_targets.smoothness, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                            pass.state.colors.push_back(pass.state.colors.front());
                        }
                    }
                    pass.bindings.push_back({3, 0, gbuffers[0]});
                    pass.bindings.push_back({3, 4, gbuffers[4]});
                } else {
                    pass.state.colors.push_back({VK_FORMAT_R32G32B32A32_UINT});
                    pass.colors.push_back({visibility, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                }
                pass.bindings.insert(
                    pass.bindings.end(), material.bound.bindings.begin(), material.bound.bindings.end());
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
                if (subset == SurfaceSubset::gbuffer) {
                    pass.fragment = receiver_targets.source_material.empty() ? "fs_gbuffer" : "fs_gbuffer_receiver";
                    pass.state.colors.clear();
                    pass.colors.clear();
                    pass.state.sample_shading = false;
                    for (std::size_t n = 0; n < gbuffers.size(); ++n) {
                        pass.state.colors.push_back({gformats[n]});
                        pass.colors.push_back({gbuffers[n], "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                    }
                    pass.state.colors.push_back({VK_FORMAT_R32G32B32A32_UINT});
                    pass.colors.push_back({visibility, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                    if (!receiver_targets.source_material.empty()) {
                        pass.state.colors.push_back({VK_FORMAT_R16G16B16A16_SFLOAT});
                        pass.colors.push_back({receiver_targets.source_material, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                    }
                } else if (subset == SurfaceSubset::residual) {
                    pass.fragment = "fs_deferred_residual";
                }
                if (const auto &depth_only = e.depth_only) {
                    pass.state.depth_bias_constant = depth_only->bias_constant;
                    pass.state.depth_bias_slope = depth_only->bias_slope;
                    for (auto &color : pass.state.colors) {
                        color.blend.colorWriteMask = 0;
                    }
                }
                if (shared_depth) {
                    setup_camera_depth_prepass(pass, *geometry.meshes[d.mesh].camera_depth_prepass);
                } else if (path_tracing) {
                    // 裁剪深度继续执行已验证的覆盖入口；颜色写入关闭，不向路径积分烘焙光照。
                    pass.fragment = material.instance->state.alpha == AlphaMode::cutout ? e.fragment : "fs_path_depth";
                    if (frame.material_display == MaterialDisplay::wire) {
                        pass.state.depth_write = false;
                    }
                    for (auto &color : pass.state.colors) {
                        color.blend.colorWriteMask = 0;
                    }
                }
                const auto name = d.name +
                    (subset == SurfaceSubset::gbuffer           ? "/gbuffer"
                            : subset == SurfaceSubset::residual ? "/forward-residual"
                            : shared_depth || e.depth_only      ? "/depth-only"
                                                                : "");
                RenderPass surface_pass{name, std::move(pass)};
                surface_pass.surface_modes = 3;
                if (!planner->append_scene_pass(std::move(surface_pass), callback_failure)) {
                    return false;
                }
            }
            return true;
        };
        std::map<std::uint64_t, std::vector<PassBinding>> camera_surface_bindings;
        const auto append_wire = [&]() -> bool {
            for (std::size_t n = 0; n < geometry.meshes.size(); ++n) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &mesh = geometry.meshes[n];
                if (mesh.wire_indices.empty() || mesh.vertices.empty()) {
                    continue;
                }
                const auto material_id = material_ids.at(mesh.material.get());
                const auto &material = materials[material_id];
                const auto &execution = material.instance->program->execution;
                const auto base = prefix + "/mesh/" + std::to_string(mesh.mesh);
                PassGraphics pass;
                pass.source = source(*material.instance);
                pass.vertex = execution.vertex;
                pass.fragment = execution.wire_fragment;
                pass.extent = frame.extent;
                pass.state = mesh.vertex_state;
                pass.state.topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
                pass.state.samples = frame.samples;
                pass.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
                pass.state.depth_format = depth_format;
                pass.state.stencil_format = stencil ? depth_format : VK_FORMAT_UNDEFINED;
                pass.state.depth_test = true;
                pass.state.depth_write = false;
                pass.state.depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
                pass.state.cull = VK_CULL_MODE_NONE;
                auto &blend = pass.state.colors[0].blend;
                blend.blendEnable = VK_TRUE;
                blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
                blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                pass.colors = {{msaa, context.hdr_resolve, VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                pass.depth = PassDepth{depth, VK_ATTACHMENT_LOAD_OP_LOAD, 0};
                pass.bindings = context.frame_bindings;
                if (!mesh.lightmap_coordinates.empty()) {
                    bind_lightmap_coordinates(pass.bindings, base + "/lightmap-coordinates");
                }
                pass.bindings.insert(
                    pass.bindings.end(), material.bound.bindings.begin(), material.bound.bindings.end());
                pass.bindings.push_back({2, 0, geometry.model_slots ? base + "/draw" : prefix + "/draw"});
                if (execution.mesh_source_buffer && !mesh.source_buffer.empty()) {
                    pass.bindings.push_back({2, 2, base + "/source-buffer"});
                }
                std::vector<render::PassBinding> inputs;
                if (camera_materials.contains(material.id)) {
                    inputs = camera_surface_bindings.at(material.id);
                } else if (!planner->surface_bindings(material.id, inputs, operation_failure)) {
                    return false;
                }
                pass.bindings.insert(pass.bindings.end(), inputs.begin(), inputs.end());
                PassDraw draw;
                draw.vertex_buffers = {{0, base + "/vertices"}, {1, instance_buffers.at(mesh.placements.get())}};
                if (mesh.vertex_channels) {
                    draw.vertex_buffers.push_back({2, base + "/material-values"});
                }
                draw.index_buffer = base + "/wire";
                draw.count = static_cast<std::uint32_t>(mesh.wire_indices.size());
                draw.instances = static_cast<std::uint32_t>(mesh.placements->values().size());
                draw.visibility_key = draw.activity_key = static_cast<std::uint32_t>(n);
                pass.draws = {std::move(draw)};
                if (!planner->append_scene_pass(
                        {prefix + "/wire/" + std::to_string(mesh.mesh), std::move(pass), {}, 4}, operation_failure)) {
                    return false;
                }
            }
            return true;
        };
        ViewPassRequest frame_request{frame,
            prefix,
            grid,
            stencil,
            std::ranges::any_of(draws,
                [](const auto &draw) {
            return draw.phase == 1;
        }),
            context.frame_bindings,
            receiver_targets};
        auto stages = view_pass_sequence(frame_request, gbuffers);
        std::optional<RenderPass> deferred_display;
        bool deferred_wire = false;
        for (auto &stage : stages) {
            if (auto *pass = std::get_if<RenderPass>(&stage)) {
                if (!camera_materials.empty() && pass->purpose == PassPurpose::display_composite) {
                    deferred_display = std::move(*pass);
                    continue;
                }
                if (!planner->append_scene_pass(std::move(*pass), operation_failure)) {
                    return false;
                }
                continue;
            }
            bool appended = false;
            switch (std::get<ViewContribution>(stage)) {
            case ViewContribution::inputs: {
                appended = planner->append_inputs(operation_failure);
                break;
            }
            case ViewContribution::gbuffer: {
                appended = append_draws(depth_only_phase, operation_failure) &&
                    append_draws(0, operation_failure, SurfaceSubset::gbuffer);
                break;
            }
            case ViewContribution::receiver_overlay: {
                appended = append_draws(receiver_overlay_phase, operation_failure);
                break;
            }
            case ViewContribution::residual: {
                appended = append_draws(0, operation_failure, SurfaceSubset::residual);
                break;
            }
            case ViewContribution::opaque: {
                appended = (deferred || append_draws(depth_only_phase, operation_failure)) &&
                    append_draws(0, operation_failure);
                break;
            }
            case ViewContribution::opaque_groups: {
                appended = planner->append_opaque_groups(operation_failure);
                break;
            }
            case ViewContribution::additive_groups: {
                appended = planner->append_additive_groups(operation_failure);
                break;
            }
            case ViewContribution::composite: {
                appended = append_draws(1, operation_failure);
                break;
            }
            case ViewContribution::transparent: {
                appended = append_draws(2, operation_failure);
                break;
            }
            case ViewContribution::wire: {
                deferred_wire = !camera_materials.empty();
                appended = deferred_wire || append_wire();
                break;
            }
            }
            if (!appended) {
                return false;
            }
        }

        PassPlan camera_plan;
        std::vector<ProcessingGroup> camera_groups;
        std::string camera_prefix;
        if (!camera_materials.empty()) {
            camera_prefix = prefix + "/camera-composition";
            if (!camera_composition_plan(frame,
                    camera_prefix,
                    prefix,
                    stencil,
                    materials,
                    camera_materials,
                    *planner,
                    camera_plan,
                    camera_groups,
                    camera_surface_bindings,
                    operation_failure,
                    cancel)) {
                return false;
            }
            result.camera_composition_frame_uniform = camera_prefix + "/frame";
        }
        if (deferred_wire && !append_wire()) {
            return false;
        }
        if (deferred_display && !planner->append_scene_pass(std::move(*deferred_display), operation_failure)) {
            return false;
        }
        std::optional<render::RaySampleProcessing> sample_processing;
        if (path_tracing && !planner->path_sample_processing(sample_processing, operation_failure)) {
            return false;
        }
        std::vector<ProcessingGroup> captured_groups;
        if (frame.raw_outputs) {
            const std::vector<ProcessingGroup> *read_3;
            if (!planner->groups(read_3, operation_failure)) {
                return false;
            }
            captured_groups = *read_3;
            captured_groups.insert(captured_groups.end(), camera_groups.begin(), camera_groups.end());
        }
        render::PassPlan read_4;
        if (!planner->take_plan(read_4, operation_failure)) {
            return false;
        }
        result.passes = std::move(read_4);
        if (ray_geometry) {
            RayScenePlan rays;
            rays.technique = frame.technique;
            rays.prefix = prefix;
            rays.frame_uniform = result.frame_uniform;
            rays.joints_buffer = result.joints_buffer;
            rays.hdr = hdr;
            result.denoise = frame.denoise;
            result.denoise_buffer = prefix + "/path/denoise";
            rays.extent = frame.extent;
            rays.frame_bindings = context.frame_bindings;
            rays.deform = !geometry.skeleton.joints.empty();
            rays.batch_samples = frame.path_batch_samples;
            rays.max_depth = frame.path_max_depth;
            rays.sample_processing = std::move(sample_processing);
            for (std::uint32_t n = 0; n < geometry.meshes.size(); ++n) {
                const auto &mesh = geometry.meshes[n];
                if (mesh.indices.empty() || mesh.vertices.empty()) {
                    continue;
                }
                RaySceneMesh input;
                input.id = prefix + "/mesh/" + std::to_string(mesh.mesh);
                input.vertices = input.id + "/vertices";
                input.indices = input.id + "/indices";
                input.placements = instance_buffers.at(mesh.placements.get());
                input.visibility_key = n;
                input.vertex_count = static_cast<std::uint32_t>(mesh.vertices.size());
                input.triangle_count = static_cast<std::uint32_t>(mesh.indices.size() / 3);
                input.instances = mesh.placements;
                const auto &execution_material = materials.at(material_ids.at(mesh.material.get()));
                const auto &instance = *execution_material.instance;
                if (camera_materials.contains(execution_material.id) ||
                    instance.program->execution.receiver_overlay) {
                    continue;
                }
                input.two_sided = instance.state.two_sided;
                const auto &vertex_entry = instance.program->execution.vertex;
                input.skeletal_skinning = vertex_entry == "vs_main" || vertex_entry == "vs_main_dual";
                input.cutout = instance.state.alpha == AlphaMode::cutout;
                input.transmission = instance.program->ray_transmission;
                input.front = mesh.vertex_state.front;
                const auto &execution = instance.program->execution;
                const bool donor = rays.sample_processing && instance.program->ray_components &&
                    execution.contribution && execution.contribution->group == rays.sample_processing->group;
                const auto phase = rays.sample_processing ? (donor ? "ray_screen_donor" : "ray_screen")
                                                          : (path_tracing || input.cutout ? "ray" : "main");
                const auto &hit_phase = instance.program->phase(phase);
                input.hit_source = {instance.program->execution.id + "/" + phase,
                    std::shared_ptr<const std::string>(instance.program, &hit_phase.source.text)};
                input.hit_bindings = execution_material.bound.bindings;
                if (execution.mesh_source_buffer && !mesh.source_buffer.empty()) {
                    input.hit_bindings.push_back({2, 2, input.id + "/source-buffer"});
                }
                if (mesh.vertex_channels) {
                    input.hit_bindings.push_back({3, 15, input.id + "/material-values"});
                }
                rays.meshes.push_back(std::move(input));
            }
            if (!append_ray_technique(result.passes, rays, operation_failure)) {
                return false;
            }

            if (path_tracing) {
                result.path_batch_samples = frame.path_batch_samples;
            }
        }
        if (!camera_plan.passes.empty()) {
            const auto display =
                std::ranges::find(result.passes.passes, PassPurpose::display_composite, &RenderPass::purpose);
            if (display == result.passes.passes.end()) {
                operation_failure = {"invalid_render_input", "Camera composition requires the final display boundary"};
                return false;
            }
            result.passes.passes.insert(display,
                std::make_move_iterator(camera_plan.passes.begin()),
                std::make_move_iterator(camera_plan.passes.end()));
            result.passes.resources.insert(result.passes.resources.end(),
                std::make_move_iterator(camera_plan.resources.begin()),
                std::make_move_iterator(camera_plan.resources.end()));
        }
        if (std::ranges::any_of(geometry.meshes, [](const auto &mesh) {
            return mesh.frame_deformation && !mesh.indices.empty() && !mesh.vertices.empty();
        })) {
            result.skin_frame_control = prefix + "/skin-frame-control";
            buffer(
                result.passes, result.skin_frame_control, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, bytes(std::uint32_t{}));
            append_skin_frame_passes(
                geometry, prefix, result.joints_buffer, result.skin_frame_control, ray_geometry, result.passes);
        }
        for (const auto &mesh : geometry.meshes) {
            if (mesh.source_buffer.empty()) {
                continue;
            }
            QCODEX_MEASURE_SCOPE(Preview::ObserveSceneSourceBuffer);
            MeshSourceBufferObservation observation;
            observation.mesh = mesh.mesh;
            observation.resource = prefix + "/mesh/" + std::to_string(mesh.mesh) + "/source-buffer";
            const auto resource =
                std::ranges::find(result.render_scene->resources, observation.resource, &PassResource::id);
            if (resource == result.render_scene->resources.end() || !resource->immutable ||
                !std::holds_alternative<PassBuffer>(resource->value())) {
                operation_failure = {"invalid_render_input", "Prepared mesh source buffer resource is absent"};
                return false;
            }
            const auto &buffer = std::get<PassBuffer>(resource->value());
            std::size_t size;
            if (!buffer.initial_size(size, operation_failure) ||
                !buffer.initial_sha256(observation.initial_sha256, operation_failure, cancel)) {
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
            observation.vertex_resource = prefix + "/mesh/" + std::to_string(mesh.mesh) +
                (mesh.frame_deformation ? "/source-vertices" : "/vertices");
            const auto vertex_resource =
                std::ranges::find(result.render_scene->resources, observation.vertex_resource, &PassResource::id);
            if (vertex_resource == result.render_scene->resources.end() ||
                !std::holds_alternative<PassBuffer>(vertex_resource->value())) {
                operation_failure = {"invalid_render_input", "Prepared mesh vertex buffer resource is absent"};
                return false;
            }
            const auto &vertices = std::get<PassBuffer>(vertex_resource->value());
            std::vector<std::byte> positions(mesh.vertices.size() * sizeof(asset::Vec3));
            for (std::size_t vertex = 0; vertex < mesh.vertices.size(); ++vertex) {
                if (!vertices.read_initial(vertex * sizeof(render::SceneVertex),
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
            constexpr std::string_view digits = "0123456789abcdef";
            observation.initial_hex.reserve(size * 2);
            for (const auto value : initial) {
                const auto byte = std::to_integer<unsigned char>(value);
                observation.initial_hex.push_back(digits[byte >> 4]);
                observation.initial_hex.push_back(digits[byte & 15]);
            }
            for (const auto &pass : result.passes.passes) {
                std::visit([&](const auto &operation) {
                    if constexpr (requires { operation.bindings; }) {
                        for (const auto &binding : operation.bindings) {
                            if (binding.resource == observation.resource) {
                                observation.bindings.push_back({pass.name, binding.group, binding.binding});
                                if constexpr (requires { operation.draws; }) {
                                    for (const auto &draw : operation.draws) {
                                        observation.draws.push_back({pass.name,
                                            draw.first_vertex,
                                            draw.first_index,
                                            draw.count,
                                            draw.vertex_offset});
                                    }
                                }
                            }
                        }
                    }
                }, pass.value);
            }
            result.source_buffers.push_back(std::move(observation));
        }
        draft.result = std::move(result);
        draft.source = std::move(source_geometry);
        draft.frame = std::move(frame);
        draft.prefix = std::move(prefix);
        draft.camera_composition_prefix = std::move(camera_prefix);
        draft.recipe = std::move(recipe);
        draft.materials = std::move(materials);
        draft.draws = std::move(draws);
        draft.captured_groups = std::move(captured_groups);
        draft.grid = grid;
        draft.stencil = stencil;
        draft.depth_format = depth_format;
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
                for (const auto &phase : program.phases) {
                    if (cancel.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    for (const auto &shader : result.passes.shaders) {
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
                result.passes, prefix, operation_failure, cancel, capture_depth && !camera_capture)) {
            return false;
        }
        if (!draft.camera_composition_prefix.empty() &&
            !complete_opaque_depth_requirements(result.passes,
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
        if (!append_display_passes(result.passes,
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

        // Keep the original phase and stencil/depth barriers. The viewport can
        // re-sort only these surface ranges as the camera moves, without compiling
        // programs or rebuilding native resources.
        for (int selected : {1, 2}) {
            std::vector<ScenePlan::SortEntry> range;
            const auto publish = [&] {
                if (range.size() > 1) {
                    result.sort_ranges.push_back(std::move(range));
                }
                range.clear();
            };
            for (const auto &d : draws) {
                if (d.phase == selected) {
                    if (preserve_order(*materials[d.material].instance)) {
                        publish();
                        continue;
                    }
                    const auto pass = std::ranges::find(result.passes.passes, d.name, &RenderPass::name);
                    if (pass == result.passes.passes.end()) {
                        diagnostics::fatal(localization::render(
                            qcodex::localization::message("message.scene.scene_surface_pass_is_absent")));
                    }
                    range.push_back({static_cast<std::uint32_t>(pass - result.passes.passes.begin()),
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
    bool plan_scene(std::shared_ptr<const SceneGeometry> geometry,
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
        std::vector<shader::Request> requests;
        if (!view_shader_requests(draft.result.passes, requests, operation_failure, cancel)) {
            return false;
        }
        const auto compile_started = std::chrono::steady_clock::now();
        const auto draft_ms = std::chrono::duration<double, std::milli>(compile_started - planning_started).count();
        std::vector<shader::SharedArtifact> artifacts;
        if (draft.frame.compilation) {
            if (!draft.frame.compilation->compile_many(requests, artifacts, operation_failure, cancel)) {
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
        const auto finishing_started = std::chrono::steady_clock::now();
        const auto shader_wait_ms =
            std::chrono::duration<double, std::milli>(finishing_started - compile_started).count();
        for (std::size_t index = 0; index < requests.size(); ++index) {
            draft.result.passes.shaders.push_back({std::move(artifacts[index]), requests[index].source});
        }
        if (!finish_scene_draft(std::move(draft), uploads, operation_output, operation_failure, cancel)) {
            return false;
        }
        operation_output.cpu_plan_ms = draft_ms +
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - finishing_started).count();
        operation_output.shader_wait_ms = shader_wait_ms;
        return true;
    }
    jobs::Work<ScenePlan> prepare_scene_async(std::shared_ptr<const SceneGeometry> geometry,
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
        if (!view_shader_requests(draft.result.passes, requests, failure, cancel)) {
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
            draft.result.passes.shaders.push_back({std::move(compiled.value()[index]), std::move(sources[index])});
        }
        ScenePlan plan;
        if (!finish_scene_draft(std::move(draft), *uploads, plan, failure, cancel)) {
            co_return failure;
        }
        plan.shader_wait_ms = shader_wait_ms;
        std::vector<shader::Request> depth_requests;
        if (!view_shader_requests(
                plan.passes, depth_requests, failure, cancel, ViewShaderSelection::opaque_reconstruction)) {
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
            plan.passes.shaders.push_back({std::move(depth_compiled.value()[index]), std::move(depth_sources[index])});
        }
        plan.cpu_plan_ms +=
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - depth_finished).count();
        co_return plan;
    }
} // namespace qcodex::preview

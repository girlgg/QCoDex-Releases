#include "part_skin.hpp"
#include <qcodex/render/camera.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <algorithm>
#include <limits>
#include <chrono>
#include <map>
#include <numeric>
#include <set>
namespace qcodex::preview {
    namespace {
        class TransformedVertices final : public render::GeometryVertexSource {
        public:
            TransformedVertices(render::GeometryVertices base,
                asset::BoneTransform transform,
                bool rigid,
                std::optional<std::uint32_t> root,
                std::vector<std::uint32_t> bones)
                : base(std::move(base)), transform(std::move(transform)), rigid(rigid), root(root),
                  bones(std::move(bones)) {}
            std::size_t size() const override {
                return this->base.size();
            }
            render::SceneVertex at(std::size_t n) const override {
                auto vertex = this->base.at(n);
                vertex.position = animation::rotate(this->transform.rotation, vertex.position);
                for (std::size_t a = 0; a < 3; ++a) {
                    vertex.position[a] += this->transform.translation[a];
                }
                vertex.normal = animation::rotate(this->transform.rotation, vertex.normal);
                const auto tangent = animation::rotate(
                    this->transform.rotation, {vertex.tangent[0], vertex.tangent[1], vertex.tangent[2]});
                std::copy(tangent.begin(), tangent.end(), vertex.tangent.begin());
                if (this->rigid) {
                    vertex.weight_blend = -1;
                    vertex.joints = {this->root.value_or(0), 0, 0, 0};
                    vertex.weights0 = this->root ? asset::Vec4{1, 0, 0, 0} : asset::Vec4{};
                    vertex.weights1 = {};
                } else {
                    for (auto &pair : vertex.joints) {
                        const auto low = this->bones.at(pair & 0xffffu), high = this->bones.at(pair >> 16);
                        pair = low | (high << 16);
                    }
                }
                return vertex;
            }

        private:
            render::GeometryVertices base;
            asset::BoneTransform transform;
            bool rigid;
            std::optional<std::uint32_t> root;
            std::vector<std::uint32_t> bones;
        };

        /** @brief 找出两个影响范围最近的共同可切换骨骼。 */
        std::optional<std::uint32_t> common_visibility_bone(std::optional<std::uint32_t> first,
            std::optional<std::uint32_t> second,
            std::span<const std::optional<std::uint32_t>> ancestors) {
            if (first == second) {
                return first;
            }
            for (auto left = first; left; left = ancestors[*left]) {
                for (auto right = second; right; right = ancestors[*right]) {
                    if (left == right) {
                        return left;
                    }
                }
            }
            return {};
        }

        /** @brief 同一原表面可同时含两支弹匣，仅按三角形的完整骨骼影响拆分绘制。 */
        std::vector<pipeline::PreparedMeshGeometry> visibility_partitions(pipeline::PreparedMeshGeometry mesh,
            std::span<const std::optional<std::uint32_t>> vertices,
            std::span<const std::optional<std::uint32_t>> ancestors,
            std::stop_token stop) {
            std::vector<pipeline::PreparedMeshGeometry> result;
            if (vertices.empty() || std::ranges::all_of(vertices, [&](const auto bone) {
                return bone == vertices.front();
            })) {
                if (!vertices.empty()) {
                    mesh.visibility_bone = vertices.front();
                }
                result.push_back(std::move(mesh));
                return result;
            }
            std::map<std::optional<std::uint32_t>, std::vector<std::uint32_t>> groups;
            for (std::size_t n = 0; n < mesh.indices.size(); n += 3) {
                if ((n & 4095) == 0 && stop.stop_requested()) {
                    return {};
                }
                const std::array triangle{mesh.indices[n], mesh.indices[n + 1], mesh.indices[n + 2]};
                const auto edge = common_visibility_bone(vertices[triangle[0]], vertices[triangle[1]], ancestors);
                const auto bone = common_visibility_bone(edge, vertices[triangle[2]], ancestors);
                groups[bone].append_range(triangle);
            }
            if (groups.size() < 2) {
                if (!groups.empty()) {
                    mesh.visibility_bone = groups.begin()->first;
                }
                result.push_back(std::move(mesh));
                return result;
            }
            const bool has_wire = !mesh.wire_indices.empty();
            mesh.indices = render::GeometryIndices{};
            mesh.wire_indices.clear();
            for (auto &[bone, indices] : groups) {
                auto part = mesh;
                part.visibility_bone = bone;
                part.indices = std::move(indices);
                if (has_wire) {
                    std::set<std::pair<std::uint32_t, std::uint32_t>> edges;
                    for (std::size_t n = 0; n < part.indices.size(); n += 3) {
                        if ((n & 4095) == 0 && stop.stop_requested()) {
                            return {};
                        }
                        for (std::size_t k = 0; k < 3; ++k) {
                            const auto a = part.indices[n + k], b = part.indices[n + (k + 1) % 3];
                            edges.insert(std::minmax(a, b));
                        }
                    }
                    part.wire_indices.reserve(edges.size() * 2);
                    for (const auto &[a, b] : edges) {
                        part.wire_indices.push_back(a);
                        part.wire_indices.push_back(b);
                    }
                }
                result.push_back(std::move(part));
            }
            return result;
        }
        using InstanceMap = std::map<const materials::Instance *, std::shared_ptr<const materials::Instance>>;
        /** @brief 每个来源使用独立纹理编号和资源名，同一来源的多个放置共用重映射结果。 */
        bool append_appearance(const PreparedGeometry &part,
            const std::string &prefix,
            std::uint64_t &next_texture,
            asset::AppearanceData *appearance,
            materials::PreparedMaterials *materials,
            materials::PreparedImageUploads *images,
            InstanceMap &instances,
            diagnostics::Failure &operation_failure) {
            std::map<std::uint32_t, std::uint32_t> texture_ids;
            const auto texture = [&](std::uint32_t id,
                                     std::uint32_t &operation_output,
                                     diagnostics::Failure &operation_failure) -> bool {
                const auto found = texture_ids.find(id);
                if (found != texture_ids.end()) {
                    operation_output = found->second;
                    return true;
                }
                if (next_texture > UINT32_MAX) {
                    operation_failure = diagnostics::Failure{"resource_limit",
                        qcodex::localization::message("message.scene-preview.scene_texture_identity_overflow")};
                    return false;
                }
                const auto value = static_cast<std::uint32_t>(next_texture++);
                texture_ids.emplace(id, value);
                operation_output = std::move(value);
                return true;
            };

            if (part.materials->appearance) {
                const auto &input = *part.materials->appearance;
                for (std::uint32_t i = 0; i < input.images.size(); ++i) {
                    std::uint32_t operation_checked;
                    if (!texture(i, operation_checked, operation_failure)) {
                        return false;
                    }
                }
                for (auto value : input.materials) {
                    for (auto &slot : value.texture_slots) {
                        if (slot.image) {
                            std::uint32_t read_2;
                            if (!texture(*slot.image, read_2, operation_failure)) {
                                return false;
                            }
                            slot.image = read_2;
                        }
                    }
                    if (value.adaptation) {
                        for (auto &candidate : value.adaptation->candidates) {
                            if (candidate.instance) {
                                for (auto &[name, ref] : candidate.instance->textures) {
                                    std::uint32_t read_3;
                                    if (!texture(ref.image, read_3, operation_failure)) {
                                        return false;
                                    }
                                    ref.image = read_3;
                                }
                            }
                        }
                    }
                    appearance->materials.push_back(std::move(value));
                }
                appearance->images.insert(appearance->images.end(), input.images.begin(), input.images.end());
            }
            for (auto resource : part.images->resources) {
                resource.id = prefix + resource.id;
                images->resources.push_back(std::move(resource));
            }
            for (const auto &[key, value] : part.images->textures) {
                auto resident = value;
                resident.resource = prefix + resident.resource;
                std::uint32_t read_4;
                if (!texture(key.first, read_4, operation_failure)) {
                    return false;
                }
                images->textures.emplace(std::pair{read_4, key.second}, std::move(resident));
            }
            for (auto diagnostic : part.images->diagnostics) {
                std::uint32_t read_5;
                if (!texture(diagnostic.image, read_5, operation_failure)) {
                    return false;
                }
                diagnostic.image = read_5;
                images->diagnostics.push_back(std::move(diagnostic));
            }
            for (const auto &[key, value] : part.images->sources) {
                std::uint32_t read_6;
                if (!texture(key.first, read_6, operation_failure)) {
                    return false;
                }
                images->sources.emplace(std::pair{read_6, key.second}, value);
            }

            const auto instance = [&](std::shared_ptr<const materials::Instance> original,
                                      std::shared_ptr<const materials::Instance> &operation_output,
                                      diagnostics::Failure &operation_failure) -> bool {
                const auto found = instances.find(original.get());
                if (found != instances.end()) {
                    operation_output = found->second;
                    return true;
                }
                auto value = std::make_shared<materials::Instance>(*original);
                for (auto &binding : value->bindings) {
                    auto *input = std::get_if<materials::TextureInput>(&binding.value);
                    if (input && input->texture) {
                        std::uint32_t read_1;
                        if (!texture(input->texture->value, read_1, operation_failure)) {
                            return false;
                        }
                        input->texture->value = read_1;
                    }
                }
                std::shared_ptr<const materials::Instance> result = std::move(value);
                instances.emplace(original.get(), result);
                operation_output = std::move(result);
                return true;
            };
            for (auto value : part.materials->materials) {
                std::shared_ptr<const materials::Instance> read_7;
                if (!instance(value.instance, read_7, operation_failure)) {
                    return false;
                }
                value.instance = std::move(read_7);
                materials->materials.push_back(std::move(value));
            }
            for (const auto &mesh : part.scene->meshes) {
                std::shared_ptr<const materials::Instance> mapped;
                if (!instance(mesh.material, mapped, operation_failure)) {
                    return false;
                }
            }
            return true;
        }
    } // namespace

    bool assemble_scene(const asset::Scene &request,
        const std::map<std::string, PreparedGeometry> &sources,
        PreparedGeometry &primary,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (!primary.scene || !primary.images || !primary.materials ||
            std::ranges::none_of(request.objects, [](const auto &o) {
            return o.visible && o.source.empty();
        })) {
            failure = {"invalid_scene", "Scene needs a visible primary source"};
            return false;
        }
        for (const auto &object : request.objects) {
            if (object.visible && !object.source.empty()) {
                const auto found = sources.find(object.source);
                if (found == sources.end() || !found->second.scene || !found->second.images ||
                    !found->second.materials || found->second.scene->pipeline != primary.scene->pipeline) {
                    failure = {"invalid_scene", "Unprepared scene object " + std::to_string(object.id)};
                    return false;
                }
            }
        }
        const auto source = [&](const asset::SceneObject &o) -> const PreparedGeometry & {
            return o.source.empty() ? primary : sources.at(o.source);
        };
        const auto &first = *std::ranges::find(request.objects, true, &asset::SceneObject::visible);
        const auto &anchor = source(first);
        const bool world = anchor.scene->map_scene || anchor.scene_source || anchor.preview_source;
        for (const auto &object : request.objects) {
            if (object.visible && object.temporal_class &&
                (object.temporal_class > 7 || anchor.scene->pipeline->kind() != pipeline::Kind::bf ||
                    source(object).scene->map_scene)) {
                failure = {"invalid_scene_temporal_class",
                    "Temporal class requires a BF model and a value in [0,7] at object " + std::to_string(object.id)};
                return false;
            }
            if (object.visible && object.foreground &&
                (!anchor.scene->map_scene || anchor.scene->pipeline->kind() != pipeline::Kind::bf ||
                    &object == &first)) {
                failure = {"invalid_scene_foreground",
                    "Foreground requires a placed model in a BF world at object " + std::to_string(object.id)};
                return false;
            }
        }
        // 普通模型沿用主输入的显示归一化，避免重排对象改变灯空间的纹素对齐。
        auto scene = std::make_shared<pipeline::SceneGeometry>(world ? *anchor.scene : *primary.scene);
        if (!world) {
            scene->meshes.clear();
        }
        scene->joint_bounds.clear();
        scene->reference_joints = primary.scene->reference_joints;
        scene->skeleton = primary.scene->skeleton;
        auto materials = std::make_shared<materials::PreparedMaterials>();
        auto appearance = std::make_shared<asset::AppearanceData>();
        auto images = std::make_shared<materials::PreparedImageUploads>();
        std::vector<GeometrySlot> slots;
        std::uint64_t next_texture = 0;
        if (world) {
            if (first.translation != asset::Vec3{} || first.rotation != asset::Vec4{0, 0, 0, 1}) {
                failure = {"invalid_scene", "World lighting requires an untransformed first object"};
                return false;
            }
            *materials = *anchor.materials;
            if (materials->appearance) {
                *appearance = *materials->appearance;
            }
            *images = *anchor.images;
            next_texture = appearance->images.size();
            for (const auto &[key, value] : images->textures) {
                next_texture = std::max<std::uint64_t>(next_texture, std::uint64_t(key.first) + 1);
            }
            slots = anchor.material_slots;
            for (auto &mesh : scene->meshes) {
                mesh.object_id = first.id;
                mesh.object_highlighted = first.highlighted;
                mesh.object_temporal_class = first.temporal_class;
            }
        }
        materials->appearance = appearance;
        materials->diagnostic_material = scene->diagnostic_material;
        materials->inspection_material = scene->inspection_material;
        materials->wire_material = scene->wire_material;
        materials->facing_material = scene->facing_material;
        struct Mapping {
            std::uint32_t base;
            InstanceMap instances;
        };
        std::map<const PreparedGeometry *, Mapping> mappings;
        for (const auto &object : request.objects) {
            if (!object.visible || (world && &object == &first)) {
                continue;
            }
            const auto &part = source(object);
            const auto &input = *part.scene;
            // BF 角色和装备由多个网格组装成 SourceScene。只有不携带独立环境的组装件可随世界放置。
            const bool placed_assembly = input.pipeline->kind() == pipeline::Kind::bf && part.scene_source &&
                !input.shading_environment && !input.sky_atlas && !input.map_directional_light &&
                input.map_spot_lights.empty() && !input.map_area_lighting && !input.map_reflection_lighting &&
                !input.map_sky_irradiance && !input.water_coverage && !input.ocean_patch &&
                input.ocean_sources.empty() && !input.model_effect && !input.color_correction && !input.bloom;
            if ((part.scene_source && !placed_assembly) || part.preview_source || input.map_scene ||
                scene->source_units_per_meter <= 0 || scene->source_up_axis == asset::SourceUpAxis::unspecified ||
                scene->source_up_axis != input.source_up_axis ||
                scene->source_units_per_meter != input.source_units_per_meter ||
                (scene->pipeline->kind() == pipeline::Kind::ff && scene->model_format != input.model_format)) {
                failure = {"incompatible_scene_object",
                    "Incompatible units, axes, lighting family or additional world at object " +
                        std::to_string(object.id)};
                return false;
            }
            if (!scene->map_scene &&
                (scene->effective_changelist != input.effective_changelist ||
                    scene->installation_candidate != input.installation_candidate)) {
                scene->effective_changelist.reset();
                scene->installation_candidate.clear();
            }
            auto [entry, fresh] = mappings.try_emplace(&part);
            auto &mapping = entry->second;
            if (fresh) {
                mapping.base = static_cast<std::uint32_t>(appearance->materials.size());
                if (!append_appearance(part,
                        "object/" + std::to_string(object.id) + "/",
                        next_texture,
                        appearance.get(),
                        materials.get(),
                        images.get(),
                        mapping.instances,
                        failure)) {
                    return false;
                }
            }
            for (const auto &prepared : input.meshes) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (materials->meshes.size() >= UINT32_MAX || prepared.mesh >= part.material_slots.size() ||
                    prepared.mesh >= part.materials->meshes.size()) {
                    failure = {"invalid_scene", "No material slot for placed mesh"};
                    return false;
                }
                auto mesh = prepared;
                mesh.object_id = object.id;
                mesh.object_highlighted = object.highlighted;
                mesh.object_foreground = object.foreground;
                mesh.object_temporal_class = object.temporal_class;
                mesh.placed_model = true;
                // 未参与绘制的世界槽仍占用来源编号。
                mesh.mesh = static_cast<std::uint32_t>(materials->meshes.size());
                mesh.material = mapping.instances.at(prepared.material.get());
                if (&part != &primary) {
                    // 外加模型以参考姿态放置，不借用主对象的关节调色板。
                    mesh.frame_deformation.reset();
                    mesh.source_control_root.reset();
                    mesh.visibility_bone.reset();
                    mesh.vertices.source(std::make_shared<TransformedVertices>(
                        prepared.vertices, asset::BoneTransform{}, true, std::nullopt, std::vector<std::uint32_t>{}));
                }
                render::SpatialBounds bounds{{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
                for (std::size_t n = 0; n < mesh.vertices.size(); ++n) {
                    if ((n & 4095) == 0 && stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto point = mesh.vertices[n].position;
                    for (std::size_t a = 0; a < 3; ++a) {
                        bounds.min[a] = std::min(bounds.min[a], point[a]);
                        bounds.max[a] = std::max(bounds.max[a], point[a]);
                    }
                }
                auto placements = prepared.placements->values();
                for (auto &placement : placements) {
                    auto m = placement.transform;
                    for (std::size_t col = 0; col < 4; ++col) {
                        const auto k = 4 * col;
                        const auto v = animation::rotate(object.rotation, {m[k], m[k + 1], m[k + 2]});
                        for (std::size_t a = 0; a < 3; ++a) {
                            m[k + a] = v[a] + (col == 3 ? object.translation[a] : 0.0f);
                        }
                    }
                    const auto instance = render::make_scene_instance(m);
                    if (!instance) {
                        failure = {"invalid_scene", "Invalid placed model transform"};
                        return false;
                    }
                    placement.transform = m;
                    placement.normal_columns = instance->normal_columns;
                }
                if (!render::InstanceSet::prepare(
                        std::move(placements), bounds, false, mesh.placements, failure, {}, stop)) {
                    return false;
                }
                auto material = part.materials->meshes.at(prepared.mesh);
                material.mesh = material.slot = mesh.mesh;
                if (material.material) {
                    *material.material += mapping.base;
                }
                material.instance = mesh.material;
                materials->meshes.push_back(std::move(material));
                auto slot = part.material_slots.at(prepared.mesh);
                slot.mesh = slot.slot = mesh.mesh;
                slots.push_back(std::move(slot));
                scene->meshes.push_back(std::move(mesh));
            }
        }
        if (!summarize_geometry(*scene, primary.geometry, failure, stop)) {
            return false;
        }
        primary.statistics.vertices = primary.geometry->vertex_count;
        primary.statistics.triangles = primary.geometry->index_count / 3;
        primary.statistics.instances = 0;
        for (const auto &mesh : scene->meshes) {
            primary.statistics.instances += mesh.placements->values().size();
        }
        primary.material_slots = std::move(slots);
        primary.scene = std::move(scene);
        primary.images = std::move(images);
        primary.materials = std::move(materials);
        return true;
    }

    bool prepare_sequence_geometry(const sequence::Scene &source,
        std::span<const std::vector<PreparedGeometry>> parts,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        std::span<const std::uint32_t> visibility_targets) {
        if (parts.size() != source.sources.size()) {
            operation_failure = diagnostics::Failure{"invalid_sequence",
                qcodex::localization::message("message.scene-preview.sequence_display_source_count_mismatch")};
            return false;
        }
        auto scene = std::make_shared<pipeline::SceneGeometry>();
        bool has_source_scale = false;
        scene->model_slots = true;
        scene->reference_joints.assign(source.skeleton.bones.size(), render::identity_matrix);
        std::vector<asset::BoneTransform> reference;
        for (const auto &bone : source.skeleton.bones) {
            reference.push_back(bone.reference_world);
        }
        qcodex::pipeline::SkeletonDisplay read_1;
        if (!pipeline::prepare_pose_skeleton(source.skeleton, reference, read_1, operation_failure, stop)) {
            return false;
        }
        scene->skeleton = std::move(read_1);
        auto materials = std::make_shared<materials::PreparedMaterials>();
        auto appearance = std::make_shared<asset::AppearanceData>();
        materials->appearance = appearance;
        auto images = std::make_shared<materials::PreparedImageUploads>();
        std::vector<GeometrySlot> rows;
        render::SpatialBounds bounds{{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
        bool any = false;
        std::uint64_t next_texture = 0;
        std::size_t triangles = 0, restricted = 0;
        using VisibilityBone = std::optional<std::uint32_t>;
        std::vector<VisibilityBone> visibility_bones, visibility_ancestors;
        if (!visibility_targets.empty()) {
            visibility_bones.resize(source.skeleton.bones.size());
            visibility_ancestors.resize(visibility_bones.size());
            std::vector<bool> resolved(visibility_bones.size());
            std::vector<std::uint32_t> pending;
            for (std::uint32_t start = 0; start < visibility_bones.size(); ++start) {
                auto bone = VisibilityBone{start};
                while (bone && !resolved[*bone]) {
                    pending.push_back(*bone);
                    bone = source.bone_parents[*bone];
                }
                auto nearest = bone ? visibility_bones[*bone] : VisibilityBone{};
                while (!pending.empty()) {
                    const auto current = pending.back();
                    pending.pop_back();
                    visibility_ancestors[current] = nearest;
                    if (std::ranges::binary_search(visibility_targets, current)) {
                        nearest = current;
                    }
                    visibility_bones[current] = nearest;
                    resolved[current] = true;
                }
            }
        }
        PartSkin skin;
        for (const auto &rig : source.objects) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &document = *source.sources[rig.source].model;
            if (parts[rig.source].size() != document.parts.size()) {
                operation_failure = diagnostics::Failure{"invalid_sequence",
                    qcodex::localization::message("message.scene-preview.prepared_object_part_count_mismatch")};
                return false;
            }
            for (std::size_t part_index = 0; part_index < document.parts.size(); ++part_index) {
                const auto &component = document.parts[part_index];
                const auto &part = parts[rig.source][part_index];
                if (component.placement_error) {
                    continue;
                }
                const auto bind_offset = skin.bind.size();
                if (!skin.append(document, component, &rig, reference.size(), operation_failure)) {
                    return false;
                }
                const bool own_bind = bind_offset != skin.bind.size();
                // 共享姿态可能把整个部件移出作者包围盒。裁剪与取景沿用实际蒙皮的位置。
                std::optional<animation::SkinningPalette> bounds_palette;
                if (own_bind) {
                    const auto binds = std::span(skin.bind).subspan(bind_offset);
                    std::vector<asset::BoneTransform> poses;
                    poses.reserve(binds.size());
                    for (const auto owner : std::span(skin.owners).subspan(bind_offset)) {
                        poses.push_back(reference[owner]);
                    }
                    if (!std::ranges::equal(binds,
                            poses,
                            [](const auto &a, const auto &b) {
                        return a.translation == b.translation && a.rotation == b.rotation;
                    }) &&
                        !animation::SkinningPalette::open(binds, poses, bounds_palette.emplace(), operation_failure)) {
                        return false;
                    }
                }
                if (!part.scene && component.meshes().empty()) {
                    continue;
                }
                if (!part.scene || !part.images || !part.materials ||
                    (part.model_source != component.source || part.preview_source != component.preview)) {
                    operation_failure = diagnostics::Failure{"invalid_sequence",
                        qcodex::localization::message("message.scene-preview.sequence_prepared_source_mismatch")};
                    return false;
                }
                if (!part.scene->pipeline || (scene->pipeline && scene->pipeline != part.scene->pipeline)) {
                    operation_failure = {"invalid_sequence", "Composition requires one rendering pipeline"};
                    return false;
                }
                scene->pipeline = part.scene->pipeline;
                if (!has_source_scale) {
                    scene->source_units_per_meter = part.scene->source_units_per_meter;
                    scene->source_up_axis = part.scene->source_up_axis;
                    scene->model_format = part.scene->model_format;
                    scene->installation_candidate = part.scene->installation_candidate;
                    scene->effective_changelist = part.scene->effective_changelist;
                    has_source_scale = true;
                } else if (scene->pipeline->kind() == pipeline::Kind::ff) {
                    if (scene->model_format != part.scene->model_format ||
                        scene->source_up_axis != part.scene->source_up_axis) {
                        operation_failure = {
                            "ff_source_mismatch", "FF composition requires matching format and up axis"};
                        return false;
                    }
                    if (scene->installation_candidate != part.scene->installation_candidate ||
                        scene->effective_changelist != part.scene->effective_changelist) {
                        scene->installation_candidate.clear();
                        scene->effective_changelist.reset();
                    }
                }
                if (scene->source_units_per_meter != part.scene->source_units_per_meter) {
                    operation_failure = {
                        "source_scale_unavailable", "Composition requires matching verified source units"};
                    return false;
                }
                if (!scene->diagnostic_material) {
                    scene->diagnostic_material = part.scene->diagnostic_material;
                    scene->inspection_material = part.scene->inspection_material;
                    scene->wire_material = part.scene->wire_material;
                    scene->facing_material = part.scene->facing_material;
                    materials->diagnostic_material = part.materials->diagnostic_material;
                    materials->inspection_material = part.materials->inspection_material;
                    materials->wire_material = part.materials->wire_material;
                    materials->facing_material = part.materials->facing_material;
                }
                const auto transform = animation::compose(rig.reference, component.reference);
                const auto prefix =
                    "sequence/object/" + std::to_string(rig.id) + "/part/" + std::to_string(part_index) + "/";
                const auto material_base = static_cast<std::uint32_t>(appearance->materials.size());
                InstanceMap instances;
                if (!append_appearance(part,
                        prefix,
                        next_texture,
                        appearance.get(),
                        materials.get(),
                        images.get(),
                        instances,
                        operation_failure)) {
                    return false;
                }
                for (const auto &prepared : part.scene->meshes) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    auto mesh = prepared;
                    const auto source_meshes = component.meshes();
                    if (prepared.mesh >= source_meshes.size()) {
                        operation_failure = diagnostics::Failure{
                            "invalid_sequence", "Prepared mesh index exceeds its verified composition source"};
                        return false;
                    }
                    const auto &original = source_meshes[prepared.mesh];
                    const bool rigid = !original.skin || original.skin->reference_pose_only || !document.skeleton ||
                        !document.skeleton->bind_pose_verified;
                    if (rigid) {
                        mesh.frame_deformation.reset();
                    }
                    if (original.skin && original.skin->reference_pose_only) {
                        ++restricted;
                    }
                    mesh.material = instances.at(prepared.material.get());
                    render::SpatialBounds local{{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
                    std::vector<std::uint32_t> bones;
                    if (!rigid) {
                        bones.reserve(component.bone_map.size());
                        for (const auto bone : component.bone_map) {
                            bones.push_back(rig.bone_map.at(bone));
                        }
                    }
                    auto rigid_root = rig.root;
                    if (document.rigid_parts_follow_roots && !component.bone_map.empty()) {
                        rigid_root = rig.bone_map.at(component.bone_map.front());
                    }
                    const bool partition = !visibility_bones.empty() &&
                        (rigid ? rigid_root && visibility_bones[*rigid_root].has_value()
                               : std::ranges::any_of(bones, [&](const auto bone) {
                        return visibility_bones[bone].has_value();
                    }));
                    std::vector<VisibilityBone> vertex_visibility;
                    if (partition && rigid) {
                        mesh.visibility_bone = visibility_bones[*rigid_root];
                    }
                    if (partition && !rigid) {
                        vertex_visibility.reserve(mesh.vertices.size());
                        for (std::size_t n = 0; n < original.skin->joints.size(); ++n) {
                            if ((n & 4095) == 0 && stop.stop_requested()) {
                                operation_failure = diagnostics::cancellation_failure();
                                return false;
                            }
                            VisibilityBone shared;
                            bool first = true;
                            for (std::size_t lane = 0; lane < original.skin->joints[n].size(); ++lane) {
                                if (original.skin->weights[n][lane] <= 0) {
                                    continue;
                                }
                                const auto joint = bones[original.skin->joints[n][lane]];
                                const auto owner = visibility_bones[joint];
                                shared = first ? owner : common_visibility_bone(shared, owner, visibility_ancestors);
                                first = false;
                            }
                            vertex_visibility.push_back(shared);
                        }
                    }
                    if (!mesh.source_buffer.empty()) {
                        // 软件流仍保留作者坐标。组合参考变换按与 TransformedVertices 相同的旋转和位移构造。
                        render::Matrix reference_transform = render::identity_matrix;
                        for (std::size_t col = 0; col < 3; ++col) {
                            asset::Vec3 axis{};
                            axis[col] = 1;
                            const auto rotated = animation::rotate(transform.rotation, axis);
                            std::ranges::copy(rotated, reference_transform.begin() + 4 * col);
                        }
                        std::ranges::copy(transform.translation, reference_transform.begin() + 12);
                        mesh.source_to_reference = render::multiply(reference_transform, prepared.source_to_reference);
                        if (rigid) {
                            mesh.source_control_root = rigid_root;
                        }
                    }
                    if (own_bind && !rigid) {
                        std::iota(
                            bones.begin(), bones.end(), static_cast<std::uint32_t>(reference.size() + bind_offset));
                    }
                    mesh.vertices.source(std::make_shared<TransformedVertices>(
                        prepared.vertices, transform, rigid, rigid_root, std::move(bones)));
                    std::vector<asset::Vec3> placed;
                    if (bounds_palette && !rigid) {
                        std::vector<asset::Vec3> positions;
                        positions.reserve(mesh.vertices.size());
                        for (std::size_t n = 0; n < mesh.vertices.size(); ++n) {
                            positions.push_back(mesh.vertices[n].position);
                        }
                        if (!bounds_palette->deform_positions(positions,
                                *original.skin,
                                placed,
                                operation_failure,
                                animation::SkinningMethod::source,
                                stop)) {
                            return false;
                        }
                    }
                    for (std::size_t n = 0; n < mesh.vertices.size(); ++n) {
                        if ((n & 4095) == 0) {
                            if ((stop).stop_requested()) {
                                operation_failure = diagnostics::cancellation_failure();
                                return false;
                            }
                        }
                        const auto position = placed.empty() ? mesh.vertices[n].position : placed[n];
                        for (std::size_t a = 0; a < 3; ++a) {
                            local.min[a] = std::min(local.min[a], position[a]);
                            local.max[a] = std::max(local.max[a], position[a]);
                            bounds.min[a] = std::min(bounds.min[a], position[a]);
                            bounds.max[a] = std::max(bounds.max[a], position[a]);
                        }
                        any = true;
                    }
                    // Sequence objects may deform by their control root. Static
                    // composition has no control root and retains reference geometry.
                    auto placements = prepared.placements->values();
                    std::shared_ptr<const qcodex::render::InstanceSet> read_9;
                    if (!render::InstanceSet::prepare(
                            std::move(placements), local, false, read_9, operation_failure, {}, stop)) {
                        return false;
                    }
                    mesh.placements = std::move(read_9);
                    auto partitions =
                        visibility_partitions(std::move(mesh), vertex_visibility, visibility_ancestors, stop);
                    if (stop.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    for (auto &draw : partitions) {
                        if (scene->meshes.size() >= UINT32_MAX) {
                            operation_failure = diagnostics::Failure{"resource_limit",
                                qcodex::localization::message("message.scene-preview.scene_mesh_identity_overflow")};
                            return false;
                        }
                        const auto mesh_index = static_cast<std::uint32_t>(scene->meshes.size());
                        draw.mesh = mesh_index;
                        auto material = part.materials->meshes.at(prepared.mesh);
                        material.mesh = material.slot = mesh_index;
                        if (material.material) {
                            material.material = *material.material + material_base;
                        }
                        material.instance = draw.material;
                        appearance->model_slots.push_back({mesh_index, material.material, material.diagnostic, {}});
                        materials->meshes.push_back(std::move(material));
                        auto row = part.material_slots.at(prepared.mesh);
                        row.slot = row.mesh = mesh_index;
                        row.source_part = part_index;
                        rows.push_back(std::move(row));
                        triangles += draw.indices.size() / 3;
                        scene->meshes.push_back(std::move(draw));
                    }
                }
            }
        }
        if (!skin.extend(reference, scene->reference_joints, operation_failure)) {
            return false;
        }
        if (!any && scene->skeleton.bounds) {
            bounds = *scene->skeleton.bounds;
        }
        const auto normalized = render::display_normalization(bounds);
        if (normalized) {
            scene->display_model = normalized->transform;
        } else if (any) {
            operation_failure = diagnostics::Failure{"geometry_unavailable",
                qcodex::localization::message(
                    "message.scene-preview.the_sequence_scene_has_no_finite_nonzero_display_bounds")};
            return false;
        }
        std::shared_ptr<const render::GeometrySummary> geometry;
        if (!summarize_geometry(*scene, geometry, operation_failure, stop)) {
            return false;
        }
        if (!source.verify(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        PreparedGeometry result;
        result.geometry = std::move(geometry);
        result.materials = std::move(materials);
        result.images = std::move(images);
        result.scene = std::move(scene);
        result.material_slots = std::move(rows);
        result.statistics = {result.geometry->vertex_count, triangles, restricted};
        operation_output = std::move(result);
        return true;
    }
    bool assemble_composition_geometry(std::shared_ptr<const composition::ModelDocument> document,
        std::span<const PreparedGeometry> parts,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (!document->verify(operation_failure)) {
            return false;
        }

        if (!document->skeleton) {
            operation_failure = diagnostics::Failure{"character_alignment_failed",
                qcodex::localization::message("message.scene-preview.composition_preview_has_no_reference_skeleton")};
            return false;
        }
        if (!document->skeleton->validate(operation_failure)) {
            return false;
        }

        sequence::Scene scene;
        scene.skeleton = *document->skeleton;
        scene.sources.push_back({1, document});
        sequence::ObjectRig rig;
        rig.id = 1;
        rig.bone_map.resize(scene.skeleton.bones.size());
        std::iota(rig.bone_map.begin(), rig.bone_map.end(), 0u);
        rig.bones = rig.bone_map;
        rig.scopes = document->scopes;
        scene.objects.push_back(std::move(rig));
        const std::vector<std::vector<PreparedGeometry>> inputs{
            std::vector<PreparedGeometry>(parts.begin(), parts.end())};
        PreparedGeometry result;
        if (!prepare_sequence_geometry(scene, inputs, result, operation_failure, stop)) {
            return false;
        }
        result.source = document->parts.front().receipt();
        result.composition_source = document;
        result.composition_parts.assign(parts.begin(), parts.end());
        for (std::size_t n = 0; n < parts.size(); ++n) {
            if (!document->parts[n].placement_error && parts[n].materials && parts[n].materials->appearance) {
                for (std::uint32_t i = 0; i < parts[n].materials->appearance->materials.size(); ++i) {
                    result.composition_materials.push_back({n, i});
                }
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool prepare_composition_geometry(std::shared_ptr<const composition::ModelDocument> document,
        const pipeline::Pipeline &backend,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (!document->verify(operation_failure)) {
            return false;
        }

        std::vector<PreparedGeometry> parts;
        for (const auto &part : document->parts) {
            if (part.placement_error || part.meshes().empty()) {
                PreparedGeometry missing;
                missing.source = part.receipt();
                missing.preview_source = part.preview;
                missing.model_source = part.source;
                parts.push_back(std::move(missing));
                continue;
            }
            PreparedGeometry value;
            if (!part.visit([&](const auto &source) {
                return prepare_geometry(source, backend, value, operation_failure, stop);
            })) {
                return false;
            }
            parts.push_back(std::move(value));
        }
        return assemble_composition_geometry(std::move(document), parts, operation_output, operation_failure, stop);
    }
} // namespace qcodex::preview

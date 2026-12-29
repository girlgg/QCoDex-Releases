#include <qcodex/localization/message.hpp>
#include <qcodex/materials/source_materials.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <map>
#include <set>
#include <unordered_map>

namespace qcodex::materials {
    bool prepare_execution_materials(
        const Compiler &compiler, PreparedMaterials &materials, diagnostics::Failure &failure, std::stop_token cancel) {
        const auto prepare =
            [&](std::string_view algorithm, std::string_view program, std::shared_ptr<const Instance> &output) {
            if (output) {
                return true;
            }
            material::InstanceDesc description;
            description.algorithm = algorithm;
            description.program = program;
            description.label = algorithm;
            Instance instance;
            InstanceFailure instance_error;
            if (!compiler.instantiate(description, {}, instance, instance_error, cancel)) {
                failure = instance_failure(instance_error);
                return false;
            }
            output = std::make_shared<const Instance>(std::move(instance));
            return true;
        };
        return prepare("engine.error", "", materials.diagnostic_material) &&
            prepare("engine.geometry", "", materials.inspection_material) &&
            prepare("engine.geometry", "wire", materials.wire_material) &&
            prepare("engine.geometry", "facing", materials.facing_material);
    }
    namespace {
        asset::DataDiagnostic missing(localization::Text message) {
            return {"required_input_missing", std::move(message)};
        }
        diagnostics::Failure invalid(localization::Text message) {
            return {"invalid_content", std::move(message)};
        }
    } // namespace
    bool prepare_source_material(const Compiler &compiler,
        const asset::AppearanceData &appearance,
        std::uint32_t index,
        PreparedSourceMaterial &output,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (index >= appearance.materials.size()) {
            failure = invalid("Material index exceeds its appearance");
            return false;
        }
        const auto &source = appearance.materials[index];
        PreparedSourceMaterial candidate;
        bool input_blocked = false;
        if (!source.adaptation || source.adaptation->selected >= source.adaptation->candidates.size()) {
            candidate.diagnostic = missing(localization::message(
                "message.source-materials.material_recognition_did_not_publish_a_selected_instance"));
        } else {
            const auto &selected = source.adaptation->candidates[source.adaptation->selected];
            candidate.support = selected.support;
            if (selected.diagnostic) {
                candidate.diagnostic = selected.diagnostic;
            } else if (!selected.instance || selected.source_preparation != asset::MaterialSourcePreparation::ready) {
                candidate.diagnostic = missing(localization::message(
                    "message.material-primitive.selected_material_source_preparation_is_incomplete"));
            } else {
                const auto resolve = [&](std::uint32_t image) -> std::optional<material::SceneTextureId> {
                    if (image >= appearance.images.size()) {
                        return {};
                    }
                    return material::SceneTextureId{image};
                };
                Instance instance;
                InstanceFailure issue;
                if (!compiler.instantiate(*selected.instance, resolve, instance, issue, cancel)) {
                    if (const auto *domain = std::get_if<InstanceError>(&issue)) {
                        candidate.diagnostic = asset::DataDiagnostic{std::string(domain->code()), domain->message()};
                        input_blocked = domain->kind() == InstanceErrorKind::required_input_missing;
                    } else {
                        failure = std::get<diagnostics::Failure>(issue);
                        return false;
                    }
                } else {
                    for (const auto &slot : instance.program->instance_schema.textures) {
                        const auto texture = selected.instance->textures.find(slot.name);
                        if (texture == selected.instance->textures.end()) {
                            continue;
                        }
                        const auto image_index = texture->second.image;
                        if (image_index >= appearance.images.size()) {
                            candidate.diagnostic = missing("Material texture refers outside its appearance");
                            input_blocked = true;
                            break;
                        }
                        const auto actual = appearance.images[image_index].description.dimension;
                        bool matches = false;
                        switch (slot.dimension) {
                        case material::TextureDimension::d2:
                            matches = actual == asset::ImageDimension::d2;
                            break;
                        case material::TextureDimension::d2_array:
                            matches = actual == asset::ImageDimension::d2_array;
                            break;
                        case material::TextureDimension::d3:
                            matches = actual == asset::ImageDimension::d3;
                            break;
                        case material::TextureDimension::cube:
                            matches = actual == asset::ImageDimension::cube;
                            break;
                        }
                        if (!matches) {
                            candidate.diagnostic = asset::DataDiagnostic{"material_resolution_failed",
                                "Material texture dimension differs from its program binding: " + slot.name};
                            input_blocked = true;
                            break;
                        }
                    }
                    if (!candidate.diagnostic) {
                        candidate.instance = std::make_shared<const Instance>(std::move(instance));
                        candidate.source_prepared = true;
                    }
                }
            }
        }
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (candidate.diagnostic && (input_blocked || candidate.diagnostic->code == "required_input_missing") &&
            candidate.support.previewable()) {
            candidate.support.level = material::SupportLevel::partial_blocked;
            candidate.support.issues.push_back({material::IssueSeverity::error,
                "inputs",
                candidate.diagnostic->code,
                "required_material_input",
                candidate.diagnostic->message});
        }
        output = std::move(candidate);
        return true;
    }
    bool scene_placements(const asset::SceneGeometry &scene,
        std::vector<std::vector<GeometryPlacement>> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        std::vector<std::vector<GeometryPlacement>> out(scene.meshes.size());
        for (std::size_t index = 0; index < scene.instances.size(); ++index) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &i = scene.instances[index];
            if (i.mesh_index >= out.size()) {
                operation_failure = invalid("Scene mesh placement is out of range");
                return false;
            }
            out[i.mesh_index].push_back(
                {GeometryPlacement::Source::scene, static_cast<std::uint32_t>(index), i.transform});
        }
        std::vector<std::set<std::uint32_t>> meshes(scene.models.size());
        for (std::size_t model = 0; model < scene.models.size(); ++model) {
            const auto &source = scene.models[model];
            for (std::size_t level = 0; level < source.lods.size(); ++level) {
                for (auto mesh : source.lods[level].meshes) {
                    if ((cancel).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    if (mesh >= out.size()) {
                        operation_failure = invalid("Scene model mesh is out of range");
                        return false;
                    }
                    if (source.dynamic_instances) {
                        // 只准备材质的局部输入。真实变换随视图上传，不向静态放置表插入模型。
                        out[mesh].emplace_back();
                    }
                    meshes[model].insert(mesh);
                }
            }
        }
        for (std::size_t index = 0; index < scene.model_instances.size(); ++index) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &i = scene.model_instances[index];
            if (i.model_index >= meshes.size()) {
                operation_failure = invalid("Scene model placement is out of range");
                return false;
            }
            for (const auto mesh : meshes[i.model_index]) {
                if (mesh >= out.size()) {
                    operation_failure = invalid("Scene model mesh is out of range");
                    return false;
                }
                out[mesh].push_back(
                    {GeometryPlacement::Source::scene_model, static_cast<std::uint32_t>(index), i.transform});
            }
        }
        operation_output = std::move(out);
        return true;
    }
    namespace {
        struct MeshInput {
            const asset::ModelMaterialBinding *binding = nullptr;
            const asset::MaterialVertexPreparation *vertex = nullptr;
            bool duplicate = false;
        };

        bool index_mesh_inputs(asset::MeshView meshes,
            const PreparedMaterials &result,
            std::vector<MeshInput> &inputs,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            // 槽号可稀疏且同槽可对应多个网格。与逐项查找一致，重复槽仅使用首条绑定。
            inputs.resize(meshes.size());
            if (result.appearance) {
                std::unordered_map<std::uint32_t, const asset::ModelMaterialBinding *> slots;
                slots.reserve(result.appearance->model_slots.size());
                for (const auto &binding : result.appearance->model_slots) {
                    if (cancel.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (!slots.try_emplace(binding.slot, &binding).second) {
                        continue;
                    }
                    for (const auto &candidate : binding.vertex_candidates) {
                        const auto n = candidate.mesh_index;
                        if (candidate.selected && n < meshes.size() && meshes.slot(n) == binding.slot) {
                            auto &input = inputs[n];
                            input.duplicate = input.vertex != nullptr;
                            input.vertex = &candidate;
                        }
                    }
                }
                for (std::size_t n = 0; n < meshes.size(); ++n) {
                    if (const auto it = slots.find(meshes.slot(n)); it != slots.end()) {
                        inputs[n].binding = it->second;
                    }
                }
            }
            return true;
        }
        bool prepare_mesh(const Compiler &compiler,
            asset::MeshView meshes,
            std::size_t mesh_index,
            const PreparedMaterials &result,
            const MeshInput &input,
            std::vector<GeometryPlacement> placements,
            std::shared_ptr<const Instance> fallback,
            PreparedMeshMaterial &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &mesh = meshes[mesh_index];
            PreparedMeshMaterial prepared;
            prepared.mesh = static_cast<std::uint32_t>(mesh_index);
            prepared.slot = meshes.slot(mesh_index);
            prepared.instance = fallback;
            prepared.placements = std::move(placements);
            prepared.instance_inputs.resize(prepared.placements.size());
            if (diagnostics::Failure preparation_failure; ![&](diagnostics::Failure &preparation_failure) -> bool {
                if (!result.appearance) {
                    preparation_failure = diagnostics::Failure{"required_input_missing",
                        qcodex::localization::message(
                            "message.source-materials.geometry_appearance_was_not_requested_or_published")};
                    return false;
                }
                const auto &source = *result.appearance;
                const auto *binding = input.binding;
                if (!binding) {
                    preparation_failure = diagnostics::Failure{"required_input_missing",
                        qcodex::localization::message(
                            "message.source-materials.geometry_material_slot_was_not_published")};
                    return false;
                }
                if (binding->diagnostic) {
                    preparation_failure = diagnostics::Failure{binding->diagnostic->code, binding->diagnostic->message};
                    return false;
                }
                if (!binding->material || *binding->material >= result.materials.size()) {
                    preparation_failure = diagnostics::Failure{"required_input_missing",
                        qcodex::localization::message(
                            "message.source-materials.geometry_material_slot_has_no_material")};
                    return false;
                }
                prepared.material = binding->material;
                const auto &selected = result.materials[*binding->material];
                prepared.support = selected.support;
                if (selected.diagnostic) {
                    preparation_failure = diagnostics::Failure{selected.diagnostic->code, selected.diagnostic->message};
                    return false;
                }
                if (!selected.source_prepared || !selected.instance) {
                    preparation_failure = diagnostics::Failure{"required_input_missing",
                        qcodex::localization::message(
                            "message.source-materials.material_source_inputs_are_unavailable")};
                    return false;
                }
                prepared.deforms_vertices = selected.instance->program->execution.deforms_vertices;
                if (!mesh.primary_uvs() && selected.instance->program->execution.textures_require_primary_uv &&
                    std::ranges::any_of(selected.instance->bindings, [](const Binding &b) {
                    const auto *texture = std::get_if<TextureInput>(&b.value);
                    return texture && texture->texture.has_value();
                })) {
                    preparation_failure = diagnostics::Failure{"required_input_missing",
                        qcodex::localization::message(
                            "message.source-materials.material_texture_bindings_require_the_geometry_primary_uv")};
                    return false;
                }
                if (input.duplicate) {
                    preparation_failure = invalid(qcodex::localization::message(
                        "message.source-materials.more_than_one_selected_material_vertex_input_for_a_mesh"));
                    return false;
                }
                if (!input.vertex) {
                    preparation_failure = diagnostics::Failure{"required_input_missing",
                        qcodex::localization::message(
                            "message.source-materials.selected_material_vertex_inputs_were_not_published")};
                    return false;
                }
                const auto overlay = result.previews.find(*binding->material);
                if (overlay != result.previews.end()) {
                    const auto &vertices = overlay->second->vertices;
                    const auto found = std::ranges::find(vertices,
                        static_cast<std::uint32_t>(mesh_index),
                        &asset::MaterialVertexPreparation::mesh_index);
                    if (found == vertices.end()) {
                        preparation_failure = diagnostics::Failure{"required_input_missing",
                            qcodex::localization::message(
                                "message.source-materials.preview_vertex_projection_is_absent")};
                        return false;
                    }
                    prepared.vertex_input = {overlay->second, &*found};
                } else {
                    prepared.vertex_input = {result.appearance, input.vertex};
                }
                const auto &vertex = *prepared.vertex_input;
                if (vertex.diagnostic) {
                    preparation_failure = diagnostics::Failure{vertex.diagnostic->code, vertex.diagnostic->message};
                    return false;
                }
                if (!vertex.inputs) {
                    preparation_failure = diagnostics::Failure{"required_input_missing",
                        qcodex::localization::message(
                            "message.source-materials.selected_material_vertex_input_preparation_failed")};
                    return false;
                }
                const auto &native = *source.materials[*binding->material].adaptation;
                const auto &desc = overlay != result.previews.end() ? overlay->second->instance
                                                                    : *native.candidates[native.selected].instance;
                qcodex::materials::ProgramKey key;
                if (!compiler.select(vertex.algorithm, vertex.program, desc.params, key, preparation_failure)) {
                    return false;
                }
                if (key != selected.instance->program->description.key || key.variant != vertex.variant) {
                    preparation_failure = invalid(qcodex::localization::message(
                        "message.source-materials.published_material_vertex_inputs_select_a_different_program"));
                    return false;
                }
                const auto &execution = selected.instance->program->execution;
                if (!vertex.inputs->validate(mesh.positions.size(), preparation_failure)) {
                    return false;
                }

                if (execution.mesh_source_buffer != !vertex.inputs->source_buffer.empty() ||
                    execution.prepared_positions != vertex.inputs->positions.has_value()) {
                    preparation_failure = {"required_input_missing",
                        "Prepared mesh source buffer or positions do not match the selected programme requirements"};
                    return false;
                }
                if (vertex.inputs->material_values.size() != execution.material_vertex_channels ||
                    vertex.instance_channels != execution.material_instance_channels) {
                    preparation_failure = invalid(qcodex::localization::message(
                        "message.source-materials.published_material_channel_count_differs_from_its_program"));
                    return false;
                }
                if (execution.material_instance_channels) {
                    const auto source_instances = vertex.instance_preparations();
                    std::map<std::uint32_t, std::uint32_t> published;
                    for (std::size_t index = 0; index < source_instances.size(); ++index) {
                        const auto &value = source_instances[index];
                        if (value.source == asset::MaterialInstanceSource::scene_model && value.placement &&
                            !published.emplace(*value.placement, static_cast<std::uint32_t>(index)).second) {
                            preparation_failure = invalid(qcodex::localization::message(
                                "message.source-materials.duplicate_scene_material_instance_source"));
                            return false;
                        }
                    }
                    for (std::size_t index = 0; index < prepared.placements.size(); ++index) {
                        if ((cancel).stop_requested()) {
                            preparation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        const auto &placement = prepared.placements[index];
                        std::uint32_t source_index = 0;
                        if (placement.source == GeometryPlacement::Source::preview) {
                            if (source_instances.size() != 1 ||
                                source_instances[0].source != asset::MaterialInstanceSource::preview_identity ||
                                source_instances[0].placement) {
                                preparation_failure = diagnostics::Failure{"required_input_missing",
                                    qcodex::localization::message(
                                        "message.source-materials.standalone_model_requires_its_explicit_preview_instance_inputs")};
                                return false;
                            }
                        } else if (placement.source == GeometryPlacement::Source::scene_model) {
                            const auto found = published.find(placement.index);
                            if (found == published.end()) {
                                for (const auto &value : source_instances) {
                                    if (value.source == asset::MaterialInstanceSource::unavailable &&
                                        !value.placement && value.diagnostic) {
                                        preparation_failure =
                                            diagnostics::Failure{value.diagnostic->code, value.diagnostic->message};
                                        return false;
                                    }
                                }
                                preparation_failure = diagnostics::Failure{"required_input_missing",
                                    qcodex::localization::message(
                                        "message.source-materials.selected_material_instance_has_no_matching_scene_placement_source")};
                                return false;
                            }
                            source_index = found->second;
                        } else {
                            preparation_failure = diagnostics::Failure{"semantic_unknown",
                                qcodex::localization::message(
                                    "message.source-materials.selected_material_declares_no_ordinary_scene_instance_producer")};
                            return false;
                        }
                        const auto &instance = source_instances[source_index];
                        if (instance.diagnostic) {
                            preparation_failure =
                                diagnostics::Failure{instance.diagnostic->code, instance.diagnostic->message};
                            return false;
                        }
                        if (!instance.inputs) {
                            preparation_failure = diagnostics::Failure{"required_input_missing",
                                qcodex::localization::message(
                                    "message.source-materials.selected_material_instance_inputs_are_unavailable")};
                            return false;
                        }
                        if (!instance.inputs->validate(execution.material_instance_channels, preparation_failure)) {
                            return false;
                        }

                        prepared.instance_inputs[index] = source_index;
                    }
                }
                prepared.instance = selected.instance;
                prepared.inputs_prepared = true;

                return true;
            }(preparation_failure)) {
                const auto &issue = preparation_failure;
                if (issue.kind == diagnostics::FailureKind::cancelled || issue.code == "source_changed") {
                    operation_failure = issue;
                    return false;
                }
                prepared.diagnostic = asset::DataDiagnostic{
                    issue.code == "material_config_invalid" ? "config_invalid" : issue.code, issue.message};
                if ((issue.code == "required_input_missing" || issue.code == "semantic_unknown" ||
                        issue.code == "material_input_unsupported") &&
                    prepared.support.checked && prepared.support.previewable()) {
                    prepared.support.level = material::SupportLevel::partial_blocked;
                    prepared.support.issues.push_back({material::IssueSeverity::error,
                        "geometry_inputs",
                        issue.code,
                        "required_geometry_or_instance_input",
                        issue.message});
                }
            }
            if (!prepared.inputs_prepared) {
                prepared.instance_inputs.clear();
            }
            operation_output = std::move(prepared);
            return true;
        }
        bool prepare_sources(const Compiler &compiler,
            asset::MeshView meshes,
            std::string label,
            std::vector<std::vector<GeometryPlacement>> placements,
            std::shared_ptr<const asset::AppearanceData> appearance,
            PreparedMaterials &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            PreparedMaterials result;
            if (!prepare_execution_materials(compiler, result, operation_failure, cancel)) {
                return false;
            }
            result.appearance = std::move(appearance);
            material::InstanceDesc error;
            error.algorithm = "engine.error";
            error.label = std::move(label);
            qcodex::materials::Instance read_1;
            if (qcodex::materials::InstanceFailure read_1_failure;
                !compiler.instantiate(error, {}, read_1, read_1_failure, cancel)) {
                operation_failure = qcodex::materials::instance_failure(read_1_failure);
                return false;
            }
            const auto fallback = std::make_shared<const Instance>(std::move(read_1));
            if (result.appearance) {
                const auto &source = *result.appearance;
                result.materials.reserve(source.materials.size());
                for (std::uint32_t index = 0; index < source.materials.size(); ++index) {
                    PreparedSourceMaterial prepared;
                    if (!prepare_source_material(compiler, source, index, prepared, operation_failure, cancel)) {
                        return false;
                    }
                    if (!prepared.instance) {
                        prepared.instance = fallback;
                    }
                    result.materials.push_back(std::move(prepared));
                }
            }
            result.meshes.reserve(meshes.size());
            if (placements.size() != meshes.size()) {
                operation_failure = invalid("Geometry placement count differs from its meshes");
                return false;
            }
            std::vector<MeshInput> inputs;
            if (!index_mesh_inputs(meshes, result, inputs, operation_failure, cancel)) {
                return false;
            }
            for (std::size_t mesh_index = 0; mesh_index < meshes.size(); ++mesh_index) {
                PreparedMeshMaterial read_2;
                if (!prepare_mesh(compiler,
                        meshes,
                        mesh_index,
                        result,
                        inputs[mesh_index],
                        std::move(placements[mesh_index]),
                        fallback,
                        read_2,
                        operation_failure,
                        cancel)) {
                    return false;
                }
                result.meshes.push_back(std::move(read_2));
            }
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            operation_output = std::move(result);
            return true;
        }
    } // namespace
    bool prepare_model_materials(const Compiler &compiler,
        const asset::ModelGeometry &model,
        std::shared_ptr<const asset::AppearanceData> appearance,
        PreparedMaterials &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        std::vector<std::vector<GeometryPlacement>> placements(model.meshes.size());
        for (std::size_t index = 0; index < placements.size(); ++index) {
            GeometryPlacement value;
            value.index = static_cast<std::uint32_t>(index);
            placements[index].push_back(value);
        }
        PreparedMaterials read_1;
        if (!prepare_sources(compiler,
                model.meshes,
                model.name.value_or(model.logical_key),
                std::move(placements),
                std::move(appearance),
                read_1,
                operation_failure,
                cancel)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    bool prepare_scene_materials(const Compiler &compiler,
        const asset::SceneGeometry &scene,
        std::shared_ptr<const asset::AppearanceData> appearance,
        PreparedMaterials &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        std::vector<std::vector<GeometryPlacement>> read_1;
        if (!scene_placements(scene, read_1, operation_failure, cancel)) {
            return false;
        }
        PreparedMaterials read_2;
        if (!prepare_sources(compiler,
                scene.meshes,
                scene.logical_key,
                std::move(read_1),
                std::move(appearance),
                read_2,
                operation_failure,
                cancel)) {
            return false;
        }
        for (const auto index : scene.effect_images) {
            read_2.scene_textures.push_back(
                {material::SceneTextureId{index}, material::TextureView::native, material::TextureDimension::d2, {}});
        }
        operation_output = std::move(read_2);
        return true;
    }
    bool apply_material_preview(const Compiler &compiler,
        const PreparedMaterials &base,
        asset::MeshView meshes,
        std::shared_ptr<const asset::MaterialPreview> preview,
        PreparedMaterials &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!preview || !base.appearance || preview->material >= base.materials.size() ||
            meshes.size() != base.meshes.size()) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.source-materials.preview_material_document_differs_from_its_prepared_geometry")};
            return false;
        }
        PreparedMaterials result = base;
        const auto index = preview->material;
        const auto &source = base.appearance->materials[index];
        if (!source.adaptation || source.adaptation->selected >= source.adaptation->candidates.size() ||
            !source.adaptation->candidates[source.adaptation->selected].instance) {
            operation_failure = diagnostics::Failure{"required_input_missing",
                qcodex::localization::message("message.source-materials.preview_has_no_source_instance")};
            return false;
        }
        const auto &selected = source.adaptation->candidates[source.adaptation->selected];
        const auto &original = *selected.instance;
        if (original.algorithm != preview->instance.algorithm || original.program != preview->instance.program) {
            operation_failure = diagnostics::Failure{"config_invalid",
                qcodex::localization::message("message.source-materials.preview_changed_the_mother_family_program")};
            return false;
        }
        const auto resolve = [&](std::uint32_t image) -> std::optional<material::SceneTextureId> {
            if (image >= base.appearance->images.size()) {
                return {};
            }
            return material::SceneTextureId{image};
        };
        qcodex::materials::Instance read_1;
        if (qcodex::materials::InstanceFailure read_1_failure;
            !compiler.instantiate(preview->instance, resolve, read_1, read_1_failure, cancel)) {
            operation_failure = qcodex::materials::instance_failure(read_1_failure);
            return false;
        }
        auto instance = std::make_shared<const Instance>(std::move(read_1));
        // 保留同一提供方来源的算法结论；本次编译和后续几何输入门分别重新核验。
        result.materials[index] = {std::move(instance), {}, true, selected.support};
        result.previews[index] = std::move(preview);
        material::InstanceDesc error;
        error.algorithm = "engine.error";
        error.label = original.label;
        qcodex::materials::Instance read_2;
        if (qcodex::materials::InstanceFailure read_2_failure;
            !compiler.instantiate(error, {}, read_2, read_2_failure, cancel)) {
            operation_failure = qcodex::materials::instance_failure(read_2_failure);
            return false;
        }
        const auto fallback = std::make_shared<const Instance>(std::move(read_2));
        std::vector<MeshInput> inputs;
        if (!index_mesh_inputs(meshes, result, inputs, operation_failure, cancel)) {
            return false;
        }
        for (std::size_t n = 0; n < result.meshes.size(); ++n) {
            if (result.meshes[n].material == index) {
                auto placements = std::move(result.meshes[n].placements);
                PreparedMeshMaterial read_3;
                if (!prepare_mesh(compiler,
                        meshes,
                        n,
                        result,
                        inputs[n],
                        std::move(placements),
                        fallback,
                        read_3,
                        operation_failure,
                        cancel)) {
                    return false;
                }
                result.meshes[n] = std::move(read_3);
            }
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }

} // namespace qcodex::materials

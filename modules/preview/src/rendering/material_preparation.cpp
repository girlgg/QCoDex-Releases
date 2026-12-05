#include <qcodex/preview/material_preparation.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <limits>
#include <qcodex/localization/message.hpp>

namespace qcodex::preview {
    namespace {
        /// @brief 只使用唯一已绑定的二维底色纹理，保留原始图像、视图和采样方式。
        std::optional<material::TextureRef> declared_base_color(const materials::Instance &instance) {
            std::optional<material::TextureRef> color;
            for (const auto &slot : instance.program->instance_schema.textures) {
                if (!slot.base_color || slot.load_only || slot.dimension != material::TextureDimension::d2) {
                    continue;
                }
                const auto found = instance.description.textures.find(slot.name);
                if (found == instance.description.textures.end()) {
                    continue;
                }
                if (color) {
                    return {};
                }
                color = found->second;
                color->view = color->view.value_or(slot.view);
                const auto sampler = slot.resolve_sampler(color->sampler);
                color->sampler = {sampler.address_u, sampler.address_v, sampler.address_w, sampler.min_filter};
            }
            return color;
        }
    } // namespace

    bool prepare_material_primitive_source(const MaterialPrimitiveRequest &request,
        const catalog::Service *catalog,
        const materials::Compiler &compiler,
        MaterialPrimitivePreparation &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (!request.appearance || request.material >= request.appearance->materials.size()) {
            failure = {"required_input_missing", "Material appearance or slot is unavailable"};
            return false;
        }
        if (!verify_source(request.source, failure)) {
            return false;
        }
        const auto &data = request.appearance->materials[request.material];
        MaterialPrimitivePreparation result;
        std::shared_ptr<const materials::Instance> instance;
        material::SupportAssessment support;
        const auto resolve = [&](std::uint32_t image) -> std::optional<material::SceneTextureId> {
            return image < request.appearance->images.size() ? std::optional{material::SceneTextureId{image}}
                                                             : std::nullopt;
        };
        const auto prepare = [&]() -> bool {
            if (!data.adaptation || data.adaptation->selected >= data.adaptation->candidates.size()) {
                failure = {"required_input_missing",
                    localization::message("message.material-primitive.no_material_source_was_selected")};
                return false;
            }
            const auto &selected = data.adaptation->candidates[data.adaptation->selected];
            support = selected.support;
            if (selected.diagnostic) {
                failure = {selected.diagnostic->code, selected.diagnostic->message};
                return false;
            }
            if (!selected.instance || selected.source_preparation != asset::MaterialSourcePreparation::ready) {
                failure = {"required_input_missing",
                    localization::message(
                        "message.material-primitive.selected_material_source_preparation_is_incomplete")};
                return false;
            }
            material::InstanceDesc authored = request.edited ? *request.edited : *selected.instance;
            if (!request.edited && request.overrides) {
                material::InstanceDesc edited;
                materials::InstanceFailure override_failure;
                if (!compiler.apply_overrides(authored, *request.overrides, edited, override_failure)) {
                    failure = materials::instance_failure(override_failure);
                    return false;
                }
                authored = std::move(edited);
            }
            material::InstanceDesc prepared;
            if (request.edited) {
                prepared = authored;
            } else if (!catalog) {
                failure = {"required_input_missing", "Native material repreparation requires its provider service"};
                return false;
            } else if (!std::visit([&](const auto &source) -> bool {
                using T = typename std::decay_t<decltype(source)>::element_type;
                asset::MaterialPreview preview;
                if constexpr (std::is_same_v<T, const composition::ModelDocument>) {
                    if (request.material >= request.composition_materials.size()) {
                        failure = {"invalid_preview", "Composition material mapping is unavailable"};
                        return false;
                    }
                    const auto [part, local] = request.composition_materials[request.material];
                    if (part >= source->parts.size() || part >= request.part_appearances.size() ||
                        !request.part_appearances[part]) {
                        failure = {"invalid_preview", "Composition material owner is unavailable"};
                        return false;
                    }
                    const auto &appearance = *request.part_appearances[part];
                    if (local >= appearance.materials.size()) {
                        failure = {"invalid_preview", "Composition local material is out of range"};
                        return false;
                    }
                    const auto &material = appearance.materials[local];
                    if (!material.adaptation ||
                        material.adaptation->selected >= material.adaptation->candidates.size() ||
                        !material.adaptation->candidates[material.adaptation->selected].instance) {
                        failure = {"required_input_missing", "Composition local material is not prepared"};
                        return false;
                    }
                    material::InstanceDesc native =
                        *material.adaptation->candidates[material.adaptation->selected].instance;
                    if (request.overrides) {
                        materials::InstanceFailure override_failure;
                        material::InstanceDesc edited;
                        if (!compiler.apply_overrides(native, *request.overrides, edited, override_failure)) {
                            failure = materials::instance_failure(override_failure);
                            return false;
                        }
                        native = std::move(edited);
                    }
                    if (!source->parts[part].visit([&](const auto &input) {
                        return catalog->material_preview(*input,
                            local,
                            native,
                            preview,
                            failure,
                            stop,
                            asset::MaterialPreviewPurpose::material_instance,
                            &appearance);
                    })) {
                        return false;
                    }
                    std::uint64_t offset = 0;
                    for (std::size_t n = 0; n < part; ++n) {
                        if (request.part_appearances[n]) {
                            offset += request.part_appearances[n]->images.size();
                        }
                    }
                    for (auto &[name, texture] : preview.instance.textures) {
                        if (offset + texture.image > std::numeric_limits<std::uint32_t>::max()) {
                            failure = {"invalid_preview", "Composition image index overflow"};
                            return false;
                        }
                        texture.image += static_cast<std::uint32_t>(offset);
                    }
                } else if constexpr (std::is_same_v<T, const asset::SourceModel> ||
                    std::is_same_v<T, const asset::SourceScene> || std::is_same_v<T, const asset::SourceMaterial> ||
                    std::is_same_v<T, const asset::SourceGeometryPreview>) {
                    if (!catalog->material_preview(*source,
                            request.material,
                            authored,
                            preview,
                            failure,
                            stop,
                            asset::MaterialPreviewPurpose::material_instance,
                            request.appearance.get())) {
                        return false;
                    }
                } else {
                    failure = {"unsupported_material_preview",
                        localization::message("message.material-primitive.no_retained_source_document_is_available")};
                    return false;
                }
                prepared = std::move(preview.instance);
                return true;
            }, request.source)) {
                return false;
            }
            materials::Instance value;
            materials::InstanceFailure instance_failure;
            if (!compiler.instantiate(prepared, resolve, value, instance_failure, stop)) {
                failure = materials::instance_failure(instance_failure);
                return false;
            }
            instance = std::make_shared<const materials::Instance>(std::move(value));
            return material_primitive_compatible(*instance->program, failure);
        };
        if (!prepare()) {
            const bool missing_channels =
                failure.code == "requires_asset_geometry" || failure.code == "primitive_instance_missing";
            if (failure.kind == diagnostics::FailureKind::cancelled || failure.code == "source_changed" ||
                (missing_channels && !request.diagnostic_for_missing_channels)) {
                return false;
            }
            result.diagnostic = failure;
            result.requires_asset_geometry = missing_channels;
            material::InstanceDesc replacement;
            replacement.algorithm = "engine.error";
            replacement.label = data.logical_key;
            if (missing_channels && instance) {
                if (const auto color = declared_base_color(*instance)) {
                    replacement.algorithm = "engine.material_base_color";
                    replacement.textures.emplace("color", *color);
                    result.base_color_only = true;
                }
            }
            materials::Instance fallback;
            materials::InstanceFailure fallback_failure;
            if (!compiler.instantiate(replacement, resolve, fallback, fallback_failure, stop)) {
                failure = materials::instance_failure(fallback_failure);
                return false;
            }
            instance = std::make_shared<const materials::Instance>(std::move(fallback));
        }
        auto inputs = std::make_shared<materials::PreparedMaterials>();
        if (!materials::prepare_execution_materials(compiler, *inputs, failure, stop)) {
            return false;
        }
        inputs->appearance = request.appearance;
        const bool drawable = !result.diagnostic || result.base_color_only;
        inputs->materials.push_back({instance, {}, drawable, support});
        materials::PreparedMeshMaterial mesh;
        mesh.material = request.material;
        mesh.instance = instance;
        mesh.inputs_prepared = drawable;
        mesh.support = support;
        mesh.placements.push_back({});
        inputs->meshes.push_back(std::move(mesh));
        materials::PreparedImageUploads images;
        SceneGeometry scene;
        if (!materials::prepare_images(*inputs, "material-primitive", images, failure, stop) ||
            !prepare_material_primitive(instance, request.shape, scene, failure, stop)) {
            return false;
        }
        scene.diagnostic_material = inputs->diagnostic_material;
        scene.inspection_material = inputs->inspection_material;
        scene.wire_material = inputs->wire_material;
        scene.facing_material = inputs->facing_material;
        scene.meshes.front().material_key = data.logical_key;
        std::visit([&](const auto &source) {
            using T = typename std::decay_t<decltype(source)>::element_type;
            if constexpr (requires { source->asset; }) {
                scene.meshes.front().source = source->asset;
            } else if constexpr (std::is_same_v<T, const composition::ModelDocument>) {
                if (request.material < request.composition_materials.size()) {
                    const auto part = request.composition_materials[request.material].first;
                    if (part < source->parts.size()) {
                        scene.meshes.front().source = source->parts[part].asset_ref();
                    }
                }
            }
        }, request.source);
        scene.meshes.front().material_inputs_prepared = drawable;
        scene.meshes.front().material_support = support;
        if (result.diagnostic) {
            scene.meshes.front().native_program = {};
            scene.meshes.front().material_diagnostic =
                asset::DataDiagnostic{result.diagnostic->code, result.diagnostic->message};
        }
        std::shared_ptr<const render::GeometrySummary> geometry;
        if (!summarize_geometry(scene, geometry, failure, stop) || !verify_source(request.source, failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        result.geometry.source = request.receipt;
        result.geometry.materials = std::move(inputs);
        result.geometry.images = std::make_shared<const materials::PreparedImageUploads>(std::move(images));
        result.geometry.scene = std::make_shared<const SceneGeometry>(std::move(scene));
        result.geometry.geometry = std::move(geometry);
        output = std::move(result);
        return true;
    }
    bool prepare_material_images(const materials::PreparedMaterials &base,
        std::shared_ptr<const asset::AppearanceData> appearance,
        std::string_view prefix,
        std::shared_ptr<const materials::PreparedMaterials> &prepared,
        std::shared_ptr<const materials::PreparedImageUploads> &images,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (!appearance) {
            failure = {"required_input_missing", "Material appearance is unavailable"};
            return false;
        }
        auto updated = std::make_shared<materials::PreparedMaterials>(base);
        updated->appearance = std::move(appearance);
        materials::PreparedImageUploads uploads;
        if (!materials::prepare_images(*updated, std::string(prefix), uploads, failure, stop)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        prepared = std::move(updated);
        images = std::make_shared<const materials::PreparedImageUploads>(std::move(uploads));
        return true;
    }
    bool prepare_material_update(const Source &source,
        const PreparedGeometry &base,
        std::shared_ptr<const asset::AppearanceData> appearance,
        const MaterialOverrides &overrides,
        const catalog::Service &catalog,
        const materials::Compiler &compiler,
        MaterialPreparation &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (!verify_source(source, failure)) {
            return false;
        }
        MaterialPreparation result;
        result.geometry = base;
        if (!std::visit([&](const auto &input) -> bool {
            using T = typename std::decay_t<decltype(input)>::element_type;
            if constexpr (std::is_same_v<T, const composition::ModelDocument>) {
                if (base.composition_parts.size() != input->parts.size()) {
                    failure = {"invalid_preview", "Prepared composition part count differs from its source"};
                    return false;
                }
                auto parts = base.composition_parts;
                std::uint64_t image_offset = 0;
                for (std::size_t n = 0; n < parts.size(); ++n) {
                    const auto &part = input->parts[n];
                    MaterialOverrides local;
                    for (const auto &[index, values] : overrides) {
                        if (index >= base.composition_materials.size()) {
                            failure = {"invalid_preview", "Composition material slot is outside its source"};
                            return false;
                        }
                        const auto [owner, slot] = base.composition_materials[index];
                        if (owner == n) {
                            local.emplace(slot, values);
                        }
                    }
                    if (!part.placement_error && !local.empty()) {
                        MaterialPreparation updated;
                        if (!part.visit([&](const auto &native) {
                            return prepare_material_update(Source{native},
                                parts[n],
                                parts[n].materials->appearance,
                                local,
                                catalog,
                                compiler,
                                updated,
                                failure,
                                stop);
                        })) {
                            return false;
                        }
                        parts[n] = std::move(updated.geometry);
                        for (const auto &[index, values] : overrides) {
                            const auto [owner, slot] = base.composition_materials[index];
                            if (owner != n) {
                                continue;
                            }
                            auto visible = std::make_shared<asset::MaterialPreview>(*updated.previews.at(slot));
                            visible->material = index;
                            for (auto &[name, texture] : visible->instance.textures) {
                                if (image_offset + texture.image > std::numeric_limits<std::uint32_t>::max()) {
                                    failure = {"invalid_preview", "Composition image index overflow"};
                                    return false;
                                }
                                texture.image += static_cast<std::uint32_t>(image_offset);
                            }
                            result.previews[index] = std::move(visible);
                        }
                    }
                    if (!part.placement_error && parts[n].materials && parts[n].materials->appearance) {
                        image_offset += parts[n].materials->appearance->images.size();
                    }
                }
                if (!overrides.empty() &&
                    !assemble_composition_geometry(input, parts, result.geometry, failure, stop)) {
                    return false;
                }
                return true;
            } else if constexpr (std::is_same_v<T, const asset::SourceModel> ||
                std::is_same_v<T, const asset::SourceScene> || std::is_same_v<T, const asset::SourceGeometryPreview> ||
                std::is_same_v<T, const asset::SourceMaterial>) {
                auto current = base.materials;
                if (!appearance && current) {
                    appearance = current->appearance;
                }
                if (!appearance) {
                    failure = {"required_input_missing", "Material appearance is unavailable"};
                    return false;
                }
                const auto meshes = [&]() -> std::span<const asset::MeshData> {
                    if constexpr (std::is_same_v<T, const asset::SourceModel>) {
                        return input->model.meshes;
                    } else if constexpr (!std::is_same_v<T, const asset::SourceMaterial>) {
                        return input->scene.meshes;
                    } else {
                        return {};
                    }
                }();
                if (current && current->appearance != appearance) {
                    auto rebound = std::make_shared<materials::PreparedMaterials>(*current);
                    rebound->appearance = appearance;
                    current = std::move(rebound);
                }
                for (const auto &[index, values] : overrides) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto &current_appearance = current ? current->appearance : appearance;
                    if (index >= current_appearance->materials.size()) {
                        failure = {"invalid_preview", "Material slot is outside its source"};
                        return false;
                    }
                    const auto &data = current_appearance->materials[index];
                    if (!data.adaptation || data.adaptation->selected >= data.adaptation->candidates.size() ||
                        !data.adaptation->candidates[data.adaptation->selected].instance) {
                        failure = {"required_input_missing", "Preview source instance is unavailable"};
                        return false;
                    }
                    material::InstanceDesc authored;
                    if (materials::InstanceFailure instance_failure;
                        !compiler.apply_overrides(*data.adaptation->candidates[data.adaptation->selected].instance,
                            values,
                            authored,
                            instance_failure)) {
                        failure = materials::instance_failure(instance_failure);
                        return false;
                    }
                    asset::MaterialPreview projection;
                    if (!catalog.material_preview(*input,
                            index,
                            authored,
                            projection,
                            failure,
                            stop,
                            asset::MaterialPreviewPurpose::geometry,
                            current_appearance.get())) {
                        return false;
                    }
                    auto preview = std::make_shared<const asset::MaterialPreview>(std::move(projection));
                    result.previews[index] = preview;
                    if (current) {
                        materials::PreparedMaterials prepared;
                        if (!materials::apply_material_preview(
                                compiler, *current, meshes, preview, prepared, failure, stop)) {
                            return false;
                        }
                        current = std::make_shared<const materials::PreparedMaterials>(std::move(prepared));
                    }
                }
                if (current && (!overrides.empty() || appearance != base.materials->appearance)) {
                    if (!prepare_material_images(*current,
                            current->appearance,
                            input->asset.asset_id,
                            result.geometry.materials,
                            result.geometry.images,
                            failure,
                            stop)) {
                        return false;
                    }
                    if (!overrides.empty()) {
                        SceneGeometry scene;
                        if constexpr (std::is_same_v<T, const asset::SourceModel>) {
                            if (!prepare_model_geometry(input->model, *current, scene, failure, stop, input)) {
                                return false;
                            }
                        } else if constexpr (std::is_same_v<T, const asset::SourceScene>) {
                            if (!prepare_scene_geometry(
                                    input->scene, *current, base.scene->display_model, scene, failure, stop, input)) {
                                return false;
                            }
                        } else if constexpr (std::is_same_v<T, const asset::SourceGeometryPreview>) {
                            if (!prepare_geometry_preview(input->scene,
                                    input->skeleton ? &*input->skeleton : nullptr,
                                    *current,
                                    base.scene->display_model,
                                    scene,
                                    failure,
                                    stop,
                                    input)) {
                                return false;
                            }
                        }
                        if constexpr (!std::is_same_v<T, const asset::SourceMaterial>) {
                            scene.map_scene = base.scene->map_scene;
                            result.geometry.scene = std::make_shared<const SceneGeometry>(std::move(scene));
                        }
                    }
                }
                return true;
            } else {
                failure = {"unsupported_material_preview", "Source has no editable material preparation"};
                return false;
            }
        }, source)) {
            return false;
        }
        if (!verify_source(source, failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        output = std::move(result);
        return true;
    }
}

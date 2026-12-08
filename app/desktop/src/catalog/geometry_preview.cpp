#include <qcodex/preview/rendering.hpp>
#include <qcodex/asset/display_name.hpp>
#include "localization/message.hpp"
#include "geometry_preview.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <algorithm>
#include <limits>
#include <chrono>
#include <set>
#include <qcodex/diagnostics/log.hpp>

namespace qcodex::desktop {
    std::vector<render::MeshViewState> GeometryPreview::mesh_states() const {
        auto states = mesh_mask ? *mesh_mask : material_slot_rows.mesh_states();
        for (const auto mesh : hidden_composition_meshes) {
            if (mesh < states.size()) {
                states[mesh] = {false, false};
            }
        }
        return states;
    }

    void GeometryPreview::set_hidden_composition_parts(std::span<const std::size_t> parts) {
        std::vector<std::uint32_t> meshes;
        for (const auto part : parts) {
            if (part < value.composition_meshes.size()) {
                const auto &owned = value.composition_meshes[part];
                meshes.insert(meshes.end(), owned.begin(), owned.end());
            }
        }
        if (hidden_composition_meshes != meshes) {
            hidden_composition_meshes = std::move(meshes);
            emit viewChanged();
        }
    }

    void GeometryPreview::set_material_slot_mask(std::optional<std::uint32_t> slot) {
        mesh_mask.reset();
        if (!slot || !value.scene) {
            return;
        }
        if (std::ranges::any_of(value.scene->meshes, [&](const auto &mesh) {
                return mesh.material_slot == *slot && mesh.material && mesh.material->program->execution.receiver_overlay;
            })) {
            return;
        }
        std::size_t state_count = 0;
        for (const auto &mesh : value.scene->meshes) {
            state_count = std::max(state_count, std::size_t(mesh.mesh) + 1);
        }
        auto &mask = mesh_mask.emplace(state_count, render::MeshViewState{false, false});
        for (const auto &row : value.slot_rows) {
            if (row.slot == *slot && row.mesh < mask.size()) {
                mask[row.mesh].visible = true;
            }
        }
    }

    bool GeometryPreview::set_surface_mask(std::optional<std::uint32_t> surface) {
        if (!value.preview_source || !value.scene) {
            return false;
        }
        const auto &meshes = value.preview_source->scene.meshes;
        if (surface && *surface >= value.preview_source->scene.partitions.size()) {
            return false;
        }
        if (surface) {
            mesh_mask.emplace(meshes.size(), render::MeshViewState{false, false});
        } else {
            mesh_mask.reset();
        }
        qulonglong vertices = 0, triangles = 0;
        for (const auto &mesh : value.scene->meshes) {
            if (mesh.mesh < meshes.size() && (!surface || meshes[mesh.mesh].surface_index == *surface)) {
                if (mesh_mask) {
                    (*mesh_mask)[mesh.mesh].visible = true;
                }
                vertices += meshes[mesh.mesh].positions.size();
                triangles += meshes[mesh.mesh].triangles.size();
            }
        }
        value.info[QStringLiteral("vertices")] = vertices;
        value.info[QStringLiteral("triangles")] = triangles;
        return true;
    }

    bool GeometryPreview::show_surface(std::optional<std::uint32_t> surface) {
        if (!set_surface_mask(surface)) {
            return false;
        }
        emit infoChanged();
        emit viewChanged();
        return true;
    }

    void GeometryPreview::log_preparation() const {
        const auto &collision = value.model_source ? value.model_source->physics_diagnostic
            : value.preview_source                 ? value.preview_source->physics_diagnostic
                                                   : std::optional<asset::DataDiagnostic>{};
        if (collision && value.info.value("kind") == "model") {
            QCODEX_LOG_WARNING("Preview.Collision",
                diagnostics::Failure{collision->code, collision->message},
                "asset={}",
                value.info.value("assetId").toString().toStdString());
        }
        if (!value.materials || value.info.value("kind") == "material") {
            return;
        }
        std::set<std::pair<std::uint32_t, std::string>> reported;
        for (const auto &mesh : value.materials->meshes) {
            if (!mesh.diagnostic || !reported.emplace(mesh.slot, mesh.diagnostic->code).second) {
                continue;
            }
            const auto material = mesh.material && value.materials->appearance &&
                    *mesh.material < value.materials->appearance->materials.size()
                ? value.materials->appearance->materials[*mesh.material].logical_key
                : std::string{};
            QCODEX_LOG_WARNING("Preview.Material",
                diagnostics::Failure{mesh.diagnostic->code, mesh.diagnostic->message},
                "asset={} slot={} material={}",
                value.info.value("assetId").toString().toStdString(),
                mesh.slot,
                material);
        }
    }
    bool GeometryPreview::verify_sources(diagnostics::Failure &operation_failure) const {
        if (value.source && value.source->lease) {
            if (!value.source->lease->verify(operation_failure)) {
                return false;
            }
        }
        if (value.composition_source) {
            if (!value.composition_source->verify(operation_failure)) {
                return false;
            }
        }
        if (sequence_playback) {
            if (!sequence_playback->scene->verify(operation_failure)) {
                return false;
            }
            for (const auto &clip : sequence_playback->clips) {
                if (!clip.source->lease->verify(operation_failure)) {
                    return false;
                }
            }
        }
        if (frame_validator) {
            if (!frame_validator(operation_failure)) {
                return false;
            }
        }
        for (const auto &lease : map_image_leases) {
            if (!lease->verify(operation_failure)) {
                return false;
            }
        }
        return true;
    }

    preview::RenderInput GeometryPreview::freeze_render_input() const {
        preview::RenderInput result;
        auto &scene = result.geometry;
        scene.source = value.source;
        scene.scene = value.scene;
        scene.images = value.images;
        scene.geometry = value.geometry;
        scene.materials = value.materials;
        scene.model_source = value.model_source;
        scene.scene_source = value.scene_source;
        scene.composition_source = value.composition_source;
        scene.preview_source = value.preview_source;
        result.mesh_states = mesh_states();
        result.evaluate = frame_evaluator;
        result.verify = frame_validator;
        if (sequence_playback) {
            result.evaluate =
                [workspace = std::make_shared<sequence::EvaluationWorkspace>(sequence_playback)](
                    double time, std::shared_ptr<const render::ScenePose> &output, diagnostics::Failure &failure) {
                return preview::evaluate_sequence_pose(*workspace, static_cast<float>(time), false, output, failure);
            };
            result.verify = [playback = sequence_playback](diagnostics::Failure &failure) {
                if (!playback->scene->verify(failure)) {
                    return false;
                }
                for (const auto &clip : playback->clips) {
                    if (!clip.source->lease->verify(failure)) {
                        return false;
                    }
                }
                return true;
            };
        }
        if (!map_image_leases.empty()) {
            result.verify = [previous = std::move(result.verify), leases = map_image_leases](diagnostics::Failure &failure) {
                if (previous && !previous(failure)) {
                    return false;
                }
                for (const auto &lease : leases) {
                    if (!lease->verify(failure)) {
                        return false;
                    }
                }
                return true;
            };
        }
        if (!result.evaluate && sampled_pose) {
            result.evaluate = [pose = sampled_pose](double,
                                  std::shared_ptr<const render::ScenePose> &output,
                                  diagnostics::Failure &) -> bool {
                output = pose;
                return true;
            };
        }
        return result;
    }

    bool GeometryPreview::prepare(std::shared_ptr<const asset::SourceModel> source,
        const materials::Compiler &compiler,
        PreparedGeometryPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        qcodex::preview::PreparedGeometry native;
        if (!preview::prepare_geometry(source, compiler, native, operation_failure, stop)) {
            return false;
        }
        const auto &ref = source->asset;
        auto model = std::shared_ptr<const asset::ModelGeometry>(source, &source->model);
        auto geometry = native.geometry;
        auto prepared_materials = native.materials;
        auto uploads = native.images;
        auto scene = native.scene;
        const auto vertices = native.statistics.vertices, triangles = native.statistics.triangles,
                   restricted = native.statistics.restricted;
        QVariantList lods;
        for (const auto &lod : model->lods) {
            lods.push_back(QVariantMap{{QStringLiteral("index"), lod.index},
                {QStringLiteral("surfaces"), lod.surface_count},
                {QStringLiteral("reason"), lod.unavailable_reason ? ui_text(*lod.unavailable_reason) : QString{}}});
        }
        std::string read_4;
        if (!io::encode_path(ref.source_path.filename(), read_4, operation_failure)) {
            return false;
        }
        QVariantMap info = {{QStringLiteral("kind"), QStringLiteral("model")},
            {QStringLiteral("name"),
                QString::fromStdString(asset::display_name(model->name.value_or(model->logical_key)))},
            {QStringLiteral("assetId"), QString::fromStdString(ref.asset_id)},
            {QStringLiteral("source"), QString::fromStdString(std::move(read_4))},
            {QStringLiteral("lod"), model->selected_lod},
            {QStringLiteral("lods"), lods},
            {QStringLiteral("meshes"), qulonglong(model->meshes.size())},
            {QStringLiteral("vertices"), qulonglong(vertices)},
            {QStringLiteral("triangles"), qulonglong(triangles)},
            {QStringLiteral("bones"), qulonglong(model->skeleton ? model->skeleton->bones.size() : 0)},
            {QStringLiteral("hasSkeletonDisplay"), !scene->skeleton.joints.empty()},
            {QStringLiteral("restricted"), qulonglong(restricted)}};
        info[QStringLiteral("sourceNormalsMissing")] = std::ranges::any_of(model->meshes, [](const auto &mesh) {
            return !mesh.normals;
        });
        info[QStringLiteral("sourceTangentsMissing")] = std::ranges::any_of(model->meshes, [](const auto &mesh) {
            return !mesh.tangents;
        });
        std::vector<MaterialSlotRow> rows;
        for (std::size_t n = 0; n < model->meshes.size(); ++n) {
            const auto &mesh = model->meshes[n];
            UiText name = qcodex::desktop::ui_message("message.geometry-preview.empty_material"),
                   detail = qcodex::desktop::ui_message("message.geometry-preview.triangles", {mesh.triangles.size()});
            const auto ordinary_detail = detail;
            if (prepared_materials->appearance) {
                const auto &source = *prepared_materials->appearance;
                const auto binding =
                    std::ranges::find(source.model_slots, mesh.material_slot, &asset::ModelMaterialBinding::slot);
                if (binding != source.model_slots.end()) {
                    if (binding->material && *binding->material < source.materials.size()) {
                        name = QString::fromStdString(source.materials[*binding->material].logical_key);
                    } else if (binding->diagnostic) {
                        detail = ui_text(binding->diagnostic->message);
                    }
                }
            }
            if (n < prepared_materials->meshes.size() && prepared_materials->meshes[n].diagnostic) {
                const auto &issue = *prepared_materials->meshes[n].diagnostic;
                detail = ui_text(issue.code + ": " + issue.message);
            }
            rows.push_back({mesh.material_slot, static_cast<std::uint32_t>(n), std::move(name), std::move(detail)});
            rows.back().ordinary_description = ordinary_detail;
            rows.back().label_asset = QString::fromStdString(ref.asset_id);
            rows.back().label_lod = model->selected_lod;
            if (prepared_materials->appearance) {
                const auto &bindings = prepared_materials->appearance->model_slots;
                const auto found = std::ranges::find(bindings, mesh.material_slot, &asset::ModelMaterialBinding::slot);
                if (found != bindings.end()) {
                    rows.back().label_material = found->material;
                }
            }
        }
        describe_materials(info, *prepared_materials, *uploads);
        const auto &times = native.statistics.preparation_ms;
        info[QStringLiteral("preparationMilliseconds")] = QVariantMap{{QStringLiteral("materials"), times[0]},
            {QStringLiteral("images"), times[1]},
            {QStringLiteral("geometry"), times[2]}};
        operation_output = PreparedGeometryPreview{source,
            std::move(geometry),
            std::move(prepared_materials),
            std::move(uploads),
            std::move(scene),
            std::move(info),
            std::move(rows),
            source,
            {}};
        return true;
    }
    void GeometryPreview::describe_image_uploads(QVariantMap &info, const materials::PreparedImageUploads &uploads) {
        QVariantMap levels;
        for (const auto &[key, source] : uploads.sources) {
            if (source.selected_mip && uploads.textures.contains(key)) {
                const auto mip = QString::number(*source.selected_mip);
                levels.insert(mip, levels.value(mip).toUInt() + 1);
            }
        }
        std::size_t bytes = 0, levels_total = 0;
        for (const auto &resource : uploads.resources) {
            if (const auto *image = std::get_if<render::PassImage>(&resource.value())) {
                levels_total += image->description.mip_levels;
                for (const auto &upload : image->uploads) {
                    bytes += upload.data.size();
                }
            }
        }
        info["materialImageUploads"] = qulonglong(uploads.resources.size());
        info["materialImageUploadBytes"] = qulonglong(bytes);
        info["materialImageUploadMipLevels"] = qulonglong(levels_total);
        info["materialImageSourceMips"] = std::move(levels);
    }
    void GeometryPreview::describe_materials(QVariantMap &info,
        const materials::PreparedMaterials &prepared_materials,
        const materials::PreparedImageUploads &uploads) {
        QVariantList material_status;
        std::size_t prepared = 0, resources = 0, visible = 0, failures = 0;
        UiText first_error;
        for (const auto &mesh : prepared_materials.meshes) {
            const bool shown = !mesh.placements.empty();
            if (shown) {
                ++visible;
                if (uploads.ready(mesh)) {
                    ++resources;
                }
                if (mesh.inputs_prepared) {
                    ++prepared;
                } else {
                    ++failures;
                    if (first_error.isEmpty() && mesh.diagnostic) {
                        first_error = ui_text(mesh.diagnostic->code + ": " + mesh.diagnostic->message);
                    }
                }
            }
            QVariantMap row{{QStringLiteral("mesh"), mesh.mesh},
                {QStringLiteral("slot"), mesh.slot},
                {QStringLiteral("algorithm"),
                    QString::fromStdString(mesh.instance->program->description.key.algorithm)},
                {QStringLiteral("program"), QString::fromStdString(mesh.instance->program->description.key.program)},
                {QStringLiteral("inputsPrepared"), mesh.inputs_prepared},
                {QStringLiteral("resourcesPrepared"), uploads.ready(mesh)},
                {QStringLiteral("referenced"), shown}};
            if (mesh.material && prepared_materials.appearance &&
                *mesh.material < prepared_materials.appearance->materials.size()) {
                const auto &source = prepared_materials.appearance->materials[*mesh.material];
                row[QStringLiteral("material")] = QString::fromStdString(source.logical_key);
                if (source.adaptation && source.adaptation->selected < source.adaptation->candidates.size()) {
                    const auto &selected = source.adaptation->candidates[source.adaptation->selected];
                    row[QStringLiteral("sourcePrepared")] =
                        selected.source_preparation == asset::MaterialSourcePreparation::ready;
                    if (selected.instance) {
                        row[QStringLiteral("sourceAlgorithm")] = QString::fromStdString(selected.instance->algorithm);
                        row[QStringLiteral("sourceProgram")] = QString::fromStdString(selected.instance->program);
                    }
                }
            }
            if (mesh.diagnostic) {
                row[QStringLiteral("failureStage")] = !mesh.material                ? QStringLiteral("binding")
                    : !prepared_materials.materials[*mesh.material].source_prepared ? QStringLiteral("source")
                                                                                    : QStringLiteral("vertex_inputs");
                row[QStringLiteral("code")] = QString::fromStdString(mesh.diagnostic->code);
                row[QStringLiteral("message")] = ui_text(mesh.diagnostic->message);
            } else if (const auto *image = uploads.failure(mesh)) {
                row[QStringLiteral("failureStage")] = QStringLiteral("image_upload");
                row[QStringLiteral("image")] = image->image;
                row[QStringLiteral("code")] = QString::fromStdString(image->diagnostic.code);
                row[QStringLiteral("message")] = ui_text(image->diagnostic.message);
                if (shown && first_error.isEmpty()) {
                    first_error = ui_text(image->diagnostic.code + ": " + image->diagnostic.message);
                }
            }
            material_status.push_back(std::move(row));
        }
        info[QStringLiteral("materials")] = std::move(material_status);
        info[QStringLiteral("materialInputsPrepared")] = qulonglong(prepared);
        info[QStringLiteral("materialResourcesPrepared")] = qulonglong(resources);
        info[QStringLiteral("materialMeshCount")] = qulonglong(visible);
        info[QStringLiteral("materialFailures")] = qulonglong(failures);
        info[QStringLiteral("materialFirstError")] = first_error;
        describe_image_uploads(info, uploads);
        QVariantList image_errors;
        for (const auto &d : uploads.diagnostics) {
            image_errors.push_back(QVariantMap{{QStringLiteral("image"), d.image},
                {QStringLiteral("code"), QString::fromStdString(d.diagnostic.code)},
                {QStringLiteral("message"), ui_text(d.diagnostic.message)}});
        }
        info[QStringLiteral("materialImageDiagnostics")] = std::move(image_errors);
    }
} // namespace qcodex::desktop

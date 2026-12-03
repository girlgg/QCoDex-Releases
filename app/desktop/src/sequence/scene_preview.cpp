#include <qcodex/localization/message.hpp>
#include <qcodex/preview/rendering.hpp>
#include "localization/message.hpp"
#include "scene_preview.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <map>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <numeric>

namespace qcodex::desktop {
    preview::PreparedGeometry native_geometry(const PreparedGeometryPreview &value) {
        preview::PreparedGeometry result;
        result.source = value.source;
        result.geometry = value.geometry;
        result.materials = value.materials;
        result.images = value.images;
        result.scene = value.scene;
        result.model_source = value.model_source;
        result.scene_source = value.scene_source;
        result.composition_source = value.composition_source;
        result.preview_source = value.preview_source;
        result.composition_materials = value.composition_materials;
        for (const auto &part : value.composition_parts) {
            result.composition_parts.push_back(native_geometry(part));
        }
        for (const auto &row : value.slot_rows) {
            result.material_slots.push_back(
                {row.slot, row.mesh, row.label_asset.toStdString(), row.label_material, row.label_lod, row.mesh});
        }
        return result;
    }
    bool prepare_sequence_geometry(const sequence::Scene &source,
        std::span<const std::vector<PreparedGeometryPreview>> parts,
        std::span<const std::uint32_t> visibility_targets,
        PreparedGeometryPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::vector<std::vector<preview::PreparedGeometry>> inputs;
        std::vector<MaterialSlotRow> rows;
        for (const auto &group : parts) {
            auto &values = inputs.emplace_back();
            for (const auto &part : group) {
                values.push_back(native_geometry(part));
            }
        }
        qcodex::preview::PreparedGeometry native;
        if (!preview::prepare_sequence_geometry(source, inputs, native, operation_failure, stop, visibility_targets)) {
            return false;
        }
        for (const auto &slot : native.material_slots) {
            MaterialSlotRow row;
            row.slot = slot.slot;
            row.mesh = slot.mesh;
            row.label_asset = QString::fromStdString(slot.asset);
            row.label_material = slot.material;
            row.label_lod = slot.lod;
            for (const auto &group : parts) {
                for (const auto &part : group) {
                    const auto found = std::ranges::find_if(part.slot_rows, [&](const auto &candidate) {
                        return candidate.mesh == slot.source_mesh && candidate.label_asset == row.label_asset &&
                            candidate.label_material == row.label_material && candidate.label_lod == row.label_lod;
                    });
                    if (found != part.slot_rows.end()) {
                        row.name = found->name;
                        row.description = found->description;
                    }
                }
            }
            rows.push_back(std::move(row));
        }
        auto geometry = native.geometry;
        auto materials = native.materials;
        auto images = native.images;
        auto scene = native.scene;
        const auto triangles = native.statistics.triangles, restricted = native.statistics.restricted;
        QVariantMap info{{"kind", QStringLiteral("sequence")},
            {"name", qcodex::desktop::ui_message("message.scene-preview.composed_sequence_scene")},
            {"assetId", QStringLiteral("sequence-scene")},
            {"meshes", qulonglong(scene->meshes.size())},
            {"visibilityDraws", qulonglong(std::ranges::count_if(scene->meshes, [](const auto &mesh) {
                 return mesh.visibility_bone.has_value();
             }))},
            {"vertices", qulonglong(geometry->vertex_count)},
            {"triangles", qulonglong(triangles)},
            {"bones", qulonglong(source.skeleton.bones.size())},
            {"hasSkeletonDisplay", !scene->skeleton.joints.empty()},
            {"restricted", qulonglong(restricted)}};
        std::size_t prepared = 0;
        UiText first_error;
        for (const auto &mesh : materials->meshes) {
            if (mesh.inputs_prepared) {
                ++prepared;
            } else if (first_error.isEmpty() && mesh.diagnostic) {
                first_error = ui_text(mesh.diagnostic->message);
            }
        }
        info["materialInputsPrepared"] = qulonglong(prepared);
        info["materialMeshCount"] = qulonglong(materials->meshes.size());
        info["materialFailures"] = qulonglong(materials->meshes.size() - prepared);
        info["materialFirstError"] = first_error;
        if (!source.verify(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = PreparedGeometryPreview{{},
            std::move(geometry),
            std::move(materials),
            std::move(images),
            std::move(scene),
            std::move(info),
            std::move(rows),
            {},
            {}};
        return true;
    }
    bool assemble_composition_geometry(std::shared_ptr<const composition::ModelDocument> document,
        std::span<const PreparedGeometryPreview> parts,
        PreparedGeometryPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::vector<preview::PreparedGeometry> inputs;
        for (const auto &part : parts) {
            inputs.push_back(native_geometry(part));
        }
        qcodex::preview::PreparedGeometry native;
        if (!preview::assemble_composition_geometry(document, inputs, native, operation_failure, stop)) {
            return false;
        }
        // Presentation retains the existing Qt material labels for each assembled mesh.
        PreparedGeometryPreview result;
        result.source = native.source;
        result.geometry = native.geometry;
        result.materials = native.materials;
        result.images = native.images;
        result.scene = native.scene;
        result.composition_source = document;
        result.composition_parts.assign(parts.begin(), parts.end());
        result.composition_materials = native.composition_materials;
        result.composition_meshes.resize(parts.size());
        for (const auto &slot : native.material_slots) {
            result.composition_meshes.at(slot.source_part).push_back(slot.mesh);
            MaterialSlotRow row;
            row.slot = slot.slot;
            row.mesh = slot.mesh;
            row.label_asset = QString::fromStdString(slot.asset);
            row.label_material = slot.material;
            row.label_lod = slot.lod;
            for (const auto &part : parts) {
                const auto found = std::ranges::find_if(part.slot_rows, [&](const auto &candidate) {
                    return candidate.mesh == slot.source_mesh && candidate.label_asset == row.label_asset &&
                        candidate.label_material == row.label_material && candidate.label_lod == row.label_lod;
                });
                if (found != part.slot_rows.end()) {
                    row.name = found->name;
                    row.description = found->description;
                }
            }
            result.slot_rows.push_back(std::move(row));
        }
        result.info = {{"meshes", qulonglong(result.scene->meshes.size())},
            {"vertices", qulonglong(result.geometry->vertex_count)},
            {"triangles", qulonglong(native.statistics.triangles)},
            {"bones", qulonglong(document->skeleton->bones.size())},
            {"hasSkeletonDisplay", !result.scene->skeleton.joints.empty()},
            {"restricted", qulonglong(native.statistics.restricted)}};
        GeometryPreview::describe_materials(result.info, *result.materials, *result.images);
        result.info["kind"] = "composition";
        result.info["assetId"] = QString::fromStdString(document->logical_key);
        result.info["source"] =
            qcodex::desktop::ui_message("message.scene-preview.original_parts", {document->parts.size()});
        result.info["parts"] = qulonglong(document->parts.size());
        result.info["name"] = QString::fromStdString(document->name);
        result.info["lod"] = document->parts.front().lod().value();
        QVariantList lods;
        if (std::holds_alternative<composition::CharacterSelection>(document->selection) &&
            document->parts.front().source) {
            for (const auto &lod : document->parts.front().source->model.lods) {
                UiText reason;
                for (const auto &part : document->parts) {
                    if (!part.source) {
                        if (part.lod() != lod.index) {
                            reason = qcodex::desktop::ui_message("message.scene-preview.the_part_has_no_such_lod");
                        }
                        continue;
                    }
                    const auto found = std::ranges::find(part.source->model.lods, lod.index, &asset::ModelLod::index);
                    if (found == part.source->model.lods.end()) {
                        reason = qcodex::desktop::ui_message("message.scene-preview.the_part_has_no_such_lod");
                    } else if (found->unavailable_reason) {
                        reason = ui_text(*found->unavailable_reason);
                    }
                }
                lods.push_back(QVariantMap{{"index", lod.index}, {"reason", reason}});
            }
        } else {
            lods.push_back(QVariantMap{{"index", document->parts.front().lod().value()}, {"reason", QString{}}});
        }
        result.info["lods"] = lods;
        result.info["referencePoseOnly"] = !document->skeleton->bind_pose_verified;
        QVariantList coverage;
        qulonglong verified = 0, missing = 0;
        UiText first_error;
        for (const auto &part : parts) {
            const auto units = part.info.value("coverage").toList();
            for (const auto &unit : units) {
                coverage.push_back(unit);
            }
            verified +=
                part.info.value("verifiedUnits", qulonglong(part.scene ? part.scene->meshes.size() : 0)).toULongLong();
            missing += part.info.value("unavailableUnits", 0).toULongLong();
            if (first_error.isEmpty()) {
                first_error = part.info.value("coverageFirstError").toString();
            }
        }
        for (const auto &part : document->parts) {
            // 无网格的骨架模型不代表挂载失败，只投影真实的放置诊断。
            if (part.placement_error) {
                coverage.push_back(QVariantMap{{"assetId", QString::fromStdString(part.asset_ref().asset_id)},
                    {"object", "head"},
                    {"capability", "attachment"},
                    {"available", false},
                    {"code", QString::fromStdString(part.placement_error->code)},
                    {"message", ui_text(part.placement_error->message)}});
                ++missing;
                if (first_error.isEmpty()) {
                    first_error = ui_text(part.placement_error->message);
                }
            }
        }
        if (!coverage.empty()) {
            result.info["coverage"] = coverage;
            result.info["verifiedUnits"] = verified;
            result.info["unavailableUnits"] = missing;
            result.info["coverageFirstError"] = first_error;
            result.info["geometryState"] = result.scene->meshes.empty() ? "unavailable" : missing ? "partial" : "ready";
        }
        operation_output = std::move(result);
        return true;
    }
    bool prepare_composition_geometry(std::shared_ptr<const composition::ModelDocument> document,
        const materials::Compiler &compiler,
        PreparedGeometryPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const composition::RosterProgressSink &progress) {
        if (!document->verify(operation_failure)) {
            return false;
        }

        QCODEX_MEASURE_SCOPE(Desktop::PrepareCompositionGeometry);
        std::vector<PreparedGeometryPreview> parts;
        for (const auto &part : document->parts) {
            if (progress) {
                progress({"composition.prepare",
                    qcodex::localization::message("ui.Loading.prepare", {part.asset_ref().asset_id}),
                    parts.size(),
                    document->parts.size()});
            }
            if (part.placement_error) {
                PreparedGeometryPreview missing;
                missing.source = part.receipt();
                missing.preview_source = part.preview;
                missing.model_source = part.source;
                if (part.preview) {
                    GeometryPreview::describe_coverage(missing.info, *part.preview);
                }
                parts.push_back(std::move(missing));
                continue;
            }
            PreparedGeometryPreview value;
            auto &part_output = value;
            if (!part.visit([&](const auto &input) -> bool {
                PreparedGeometryPreview read_1;
                if (!GeometryPreview::prepare(input, compiler, read_1, operation_failure, stop)) {
                    return false;
                }
                part_output = std::move(read_1);
                return true;
            })) {
                return false;
            }
            parts.push_back(std::move(value));
        }
        if (progress) {
            progress({"composition.prepare",
                qcodex::localization::message("ui.Loading.prepared"),
                parts.size(),
                document->parts.size()});
            progress({"composition.merge", qcodex::localization::message("ui.Loading.merge")});
        }
        PreparedGeometryPreview result;
        if (!assemble_composition_geometry(document, parts, result, operation_failure, stop)) {
            return false;
        }
        operation_output = std::move(result);
        return true;
    }

} // namespace qcodex::desktop

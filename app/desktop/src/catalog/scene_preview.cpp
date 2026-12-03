#include "localization/message.hpp"
#include <qcodex/preview/rendering.hpp>
#include <qcodex/localization/message.hpp>
#include "geometry_preview.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <algorithm>
#include <cmath>
#include <map>

namespace qcodex::desktop {
    template<class Source>
    static bool prepare_scene(std::shared_ptr<const Source> source,
        const materials::Compiler &compiler,
        PreparedGeometryPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool neutral_inspection = false) {
        qcodex::preview::PreparedGeometry native;
        const auto prepare = [&] {
            if constexpr (std::is_same_v<Source, asset::SourceGeometryPreview>) {
                return preview::prepare_geometry(source, compiler, native, operation_failure, stop, neutral_inspection);
            } else {
                return preview::prepare_geometry(source, compiler, native, operation_failure, stop);
            }
        };
        if (!prepare()) {
            return false;
        }
        const auto &scene = source->scene;
        auto geometry = native.geometry;
        auto prepared_materials = native.materials;
        auto uploads = native.images;
        auto prepared = native.scene;
        const auto instances = native.statistics.instances;
        QVariantList diagnostics;
        for (const auto &d : scene.diagnostics) {
            diagnostics.push_back(QVariantMap{{QStringLiteral("code"), QString::fromStdString(d.code)},
                {QStringLiteral("message"), ui_text(d.message)}});
        }
        std::string read_5;
        if (!io::encode_path(source->asset.source_path.filename(), read_5, operation_failure)) {
            return false;
        }
        QVariantMap info{{QStringLiteral("kind"), QStringLiteral("scene")},
            {QStringLiteral("name"),
                QString::fromStdString(scene.logical_key.empty()
                        ? source->asset.native_key.value_or(source->asset.asset_id)
                        : scene.logical_key)},
            {QStringLiteral("assetId"), QString::fromStdString(source->asset.asset_id)},
            {QStringLiteral("source"), QString::fromStdString(std::move(read_5))},
            {QStringLiteral("meshes"), qulonglong(geometry ? geometry->draws.size() : 0)},
            {QStringLiteral("vertices"), qulonglong(geometry ? geometry->vertex_count : 0)},
            {QStringLiteral("triangles"), qulonglong(geometry ? geometry->index_count / 3 : 0)},
            {QStringLiteral("instances"), qulonglong(instances)},
            {QStringLiteral("models"), qulonglong(scene.models.size())},
            {QStringLiteral("partitions"), qulonglong(scene.partitions.size())},
            {QStringLiteral("diagnostics"), std::move(diagnostics)}};
        info[QStringLiteral("sourceNormalsMissing")] = std::ranges::any_of(scene.meshes, [](const auto &mesh) {
            return !mesh.normals;
        });
        info[QStringLiteral("sourceTangentsMissing")] = std::ranges::any_of(scene.meshes, [](const auto &mesh) {
            return !mesh.tangents;
        });
        if (prepared_materials && uploads && !neutral_inspection) {
            GeometryPreview::describe_materials(info, *prepared_materials, *uploads);
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        PreparedGeometryPreview result;
        result.source = source;
        result.geometry = std::move(geometry);
        result.materials = std::move(prepared_materials);
        result.images = std::move(uploads);
        result.scene = std::move(prepared);
        result.info = std::move(info);
        std::optional<std::uint32_t> selected_lod;
        if constexpr (std::is_same_v<Source, asset::SourceScene>) {
            result.scene_source = source;
        } else {
            result.preview_source = source;
            selected_lod = source->selected_lod;
        }
        std::map<std::uint32_t, std::optional<std::uint32_t>> bound_materials;
        if (source->appearance) {
            for (const auto &binding : source->appearance->model_slots) {
                bound_materials.try_emplace(binding.slot, binding.material);
            }
        }
        result.slot_rows.reserve(scene.meshes.size());
        for (std::size_t n = 0; n < scene.meshes.size(); ++n) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto &mesh = scene.meshes[n];
            result.slot_rows.push_back({mesh.material_slot,
                static_cast<std::uint32_t>(n),
                QString::fromStdString(scene.material_keys[mesh.material_slot].value_or("")),
                QString::number(mesh.surface_index)});
            auto &row = result.slot_rows.back();
            row.ordinary_description = row.description;
            if (selected_lod && result.materials && n < result.materials->meshes.size() &&
                result.materials->meshes[n].diagnostic) {
                const auto &issue = *result.materials->meshes[n].diagnostic;
                row.description = ui_text(issue.code + ": " + issue.message);
            }
            row.label_asset = QString::fromStdString(source->asset.asset_id);
            row.label_lod = selected_lod;
            if (const auto found = bound_materials.find(mesh.material_slot); found != bound_materials.end()) {
                row.label_material = found->second;
            }
        }
        if (stop.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
    bool GeometryPreview::prepare(std::shared_ptr<const asset::SourceScene> source,
        const materials::Compiler &compiler,
        PreparedGeometryPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        PreparedGeometryPreview read_1;
        if (!prepare_scene(std::move(source), compiler, read_1, operation_failure, stop)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    void GeometryPreview::describe_coverage(QVariantMap &info, const asset::SourceGeometryPreview &source) {
        QVariantList units;
        std::size_t missing = 0, ready = 0;
        UiText first;
        for (const auto &unit : source.coverage.units) {
            QVariantMap row{{QStringLiteral("assetId"), QString::fromStdString(unit.asset.asset_id)},
                {QStringLiteral("object"), QString::fromStdString(unit.object)},
                {QStringLiteral("capability"), QString::fromStdString(unit.capability)},
                {QStringLiteral("available"), !unit.diagnostic}};
            if (unit.lod) {
                row[QStringLiteral("lod")] = *unit.lod;
            }
            if (unit.surface) {
                row[QStringLiteral("surface")] = *unit.surface;
            }
            if (unit.material_slot) {
                row[QStringLiteral("slot")] = *unit.material_slot;
            }
            if (unit.mesh) {
                row[QStringLiteral("mesh")] = *unit.mesh;
            }
            if (unit.diagnostic) {
                ++missing;
                row[QStringLiteral("code")] = QString::fromStdString(unit.diagnostic->code);
                row[QStringLiteral("message")] = ui_text(unit.diagnostic->message);
                if (first.isEmpty()) {
                    first = ui_text(unit.diagnostic->code + ": " + unit.diagnostic->message);
                }
            } else if (unit.capability == "geometry") {
                ++ready;
            }
            units.push_back(std::move(row));
        }
        info[QStringLiteral("coverage")] = units;
        info[QStringLiteral("geometryState")] = source.scene.meshes.empty() ? QStringLiteral("unavailable")
            : source.coverage.complete()                                    ? QStringLiteral("ready")
                                                                            : QStringLiteral("partial");
        info[QStringLiteral("verifiedUnits")] = qulonglong(ready);
        info[QStringLiteral("unavailableUnits")] = qulonglong(missing);
        info[QStringLiteral("coverageFirstError")] = first;
    }
    bool GeometryPreview::prepare(std::shared_ptr<const asset::SourceGeometryPreview> source,
        const materials::Compiler &compiler,
        PreparedGeometryPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool neutral_inspection) {
        if (!source->validate(operation_failure)) {
            return false;
        }
        if (!source->selected_lod && source->scene.meshes.empty()) {
            const auto issue = std::ranges::find_if(source->coverage.units, [](const auto &unit) {
                return unit.diagnostic.has_value();
            });
            operation_failure = issue != source->coverage.units.end()
                ? diagnostics::Failure{issue->diagnostic->code,
                      localization::Text("Map geometry preparation failed [stage=") + issue->object +
                          "]: " + issue->diagnostic->message}
                : diagnostics::Failure{"geometry_unavailable", "Map contains no preview geometry"};
            return false;
        }

        PreparedGeometryPreview result;
        if (!prepare_scene(source, compiler, result, operation_failure, stop, neutral_inspection)) {
            return false;
        }
        for (const auto &label : source->label_baseline) {
            if (label.target.kind == asset::LabelKind::root && label.value) {
                result.info[QStringLiteral("name")] = QString::fromStdString(*label.value);
                break;
            }
        }
        describe_coverage(result.info, *source);
        result.info[QStringLiteral("kind")] = source->selected_lod ? QStringLiteral("model") : QStringLiteral("scene");
        result.info[QStringLiteral("bones")] = qulonglong(source->skeleton ? source->skeleton->bones.size() : 0);
        if (source->selected_lod) {
            result.info[QStringLiteral("lod")] = *source->selected_lod;
        }
        result.info[QStringLiteral("hasSkeletonDisplay")] = result.scene && !result.scene->skeleton.joints.empty();
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }

} // namespace qcodex::desktop

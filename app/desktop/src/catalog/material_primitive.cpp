#include "tasks/transfer_tasks.hpp"
#include "tasks/outcome.hpp"
#include <qcodex/preview/rendering.hpp>
#include <qcodex/preview/material_preparation.hpp>
#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include "material_inspector.hpp"
#include "geometry_preview.hpp"
#include <qcodex/catalog/service.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <algorithm>

namespace qcodex::desktop {
    QObject *MaterialInspector::primitive_preview() const {
        return primitive_geometry.get();
    }
    void MaterialInspector::cancel_primitive() {
        ++primitive_epoch;
        primitive_task.cancel();
        is_preparing_primitive = is_primitive_available = false;
        primitive_material.reset();
        primitive_source.reset();
        primitive_needs_geometry = false;
        primitive_error_text.clear();
        emit primitiveChanged();
    }
    void MaterialInspector::set_primitive_shape(int shape) {
        if ((shape != 1 && shape != 2) || selected_primitive_shape == shape) {
            return;
        }
        selected_primitive_shape = shape;
        if (is_primitive_available && primitive_material) {
            start_primitive(primitive_document, *primitive_material);
        }
        emit primitiveChanged();
    }
    void MaterialInspector::start_primitive(int document, std::uint32_t index) {

        const auto doc = document == 0 ? geometry : this->material;
        if (!doc.source || !doc.appearance || index >= doc.appearance->materials.size()) {
            return;
        }
        const bool same =
            primitive_source == doc.source && primitive_material == index && primitive_document == document;
        if (!same) {
            ++primitive_selection;
            primitive_needs_geometry = false;
        }
        primitive_source = doc.source;
        primitive_material = index;
        primitive_document = document;
        primitive_task.cancel();
        const auto epoch = ++primitive_epoch;
        const auto shape = selected_primitive_shape;
        const auto selection = primitive_selection;
        is_primitive_available = is_preparing_primitive = true;
        primitive_error_text.clear();
        struct Prepared {
            PreparedGeometryPreview value;
            UiText error;
            bool diagnostic_material = false;
            bool requires_asset_geometry = false;
        };
        auto result = std::make_shared<Prepared>();
        std::erase_if(this->tasks, [](const auto &task) {
            return task.ready();
        });
        emit primitiveChanged();
        if (diagnostics::Failure admitted_1_failure; ![&]() -> bool {
            qcodex::jobs::TaskHandle read_1_input_value;
            if (!executor.launch(jobs::Lane::cpu,
                    [this, doc, index, shape, selection, result, compiler = this->compiler](
                        std::stop_token stop) -> tasks::Result<void> {
                if ((stop).stop_requested()) {
                    return diagnostics::cancellation_failure();
                }

                if (!doc.source->lease) {
                    return diagnostics::Failure{"source_changed",
                        qcodex::localization::message(
                            "message.material-primitive.primitive_source_lease_is_unavailable")};
                }
                if (diagnostics::Failure validation_failure; !doc.verify(validation_failure)) {
                    return validation_failure;
                }
                const auto &data = doc.appearance->materials[index];
                std::optional<preview::Source> source;
                if (doc.composition_source) {
                    source = doc.composition_source;
                } else if (doc.model_source) {
                    source = doc.model_source;
                } else if (doc.scene_source) {
                    source = doc.scene_source;
                } else if (doc.material_source) {
                    source = doc.material_source;
                } else if (doc.preview_source) {
                    source = doc.preview_source;
                }
                if (!source) {
                    return diagnostics::Failure{"unsupported_material_preview",
                        localization::message("message.material-primitive.no_retained_source_document_is_available")};
                }
                preview::MaterialPrimitiveRequest request;
                request.source = *source;
                request.receipt = doc.source;
                request.appearance = doc.appearance;
                request.material = index;
                request.shape = shape;
                request.diagnostic_for_missing_channels = true;
                request.composition_materials = doc.composition_materials;
                for (const auto &part : doc.composition_parts) {
                    request.part_appearances.push_back(part.materials ? part.materials->appearance : nullptr);
                }
                if (const auto edited = doc.previews.find(index); edited != doc.previews.end()) {
                    request.edited = edited->second->instance;
                }
                if (const auto values = doc.overrides.find(index); values != doc.overrides.end()) {
                    request.overrides = values->second;
                }
                preview::MaterialPrimitivePreparation prepared;
                diagnostics::Failure preparation_failure;
                if (!preview::prepare_material_primitive_source(
                        request, &this->service, *compiler, prepared, preparation_failure, stop)) {
                    return preparation_failure;
                }
                result->diagnostic_material = prepared.diagnostic.has_value() && !prepared.base_color_only;
                result->requires_asset_geometry = prepared.requires_asset_geometry;
                if (prepared.diagnostic) {
                    result->error = ui_text(prepared.diagnostic->message);
                    QCODEX_LOG_WARNING("MaterialPreview",
                        diagnostics::Failure{prepared.diagnostic->code, prepared.diagnostic->message},
                        "material {} preview={}",
                        data.logical_key,
                        prepared.base_color_only ? "base_color" : "diagnostic");
                }
                auto inputs = std::move(prepared.geometry.materials);
                auto images = std::move(prepared.geometry.images);
                auto scene = std::move(prepared.geometry.scene);
                auto normal = std::move(prepared.geometry.geometry);
                const auto &mesh = scene->meshes.front();
                QVariantMap info{{"kind", "material"},
                    {"name", QString::fromStdString(data.logical_key)},
                    {"assetId", QStringLiteral("material-preview/%1/%2").arg(selection).arg(index)},
                    {"material", index},
                    {"meshes", 1},
                    {"vertices", qulonglong(mesh.vertices.size())},
                    {"triangles", qulonglong(mesh.indices.size() / 3)},
                    {"shape", shape},
                    {"fallback", prepared.diagnostic.has_value()},
                    {"previewMode",
                        prepared.base_color_only          ? "baseColor"
                            : result->diagnostic_material ? "diagnostic"
                                                          : "native"}};
                result->value = {doc.source,
                    std::move(normal),
                    std::move(inputs),
                    std::move(images),
                    std::move(scene),
                    std::move(info)};
                if ((stop).stop_requested()) {
                    return diagnostics::cancellation_failure();
                }

                if (diagnostics::Failure validation_failure; !doc.verify(validation_failure)) {
                    return validation_failure;
                }

                return {};
            },
                    read_1_input_value,
                    admitted_1_failure,
                    [this, doc, result, epoch, dispatch = gui_dispatcher(this)](const jobs::Outcome &outcome) {
                dispatch([this, doc, result, epoch, outcome] {
                    if (epoch != primitive_epoch) {
                        return;
                    }
                    is_preparing_primitive = false;
                    if (outcome.state == jobs::State::succeeded) {
                        diagnostics::Failure failure;
                        if (!doc.verify(failure)) {
                            primitive_error_text = task_error(failure, {}, false);
                            emit primitiveChanged();
                            return;
                        }
                        primitive_geometry->publish(std::move(result->value));
                        primitive_needs_geometry = result->requires_asset_geometry;
                        primitive_error_text = result->diagnostic_material
                            ? qcodex::desktop::ui_message("message.material-primitive.error_material", {result->error})
                            : QString{};
                    } else if (outcome.state != jobs::State::cancelled) {
                        primitive_error_text = task_error(outcome,
                            qcodex::desktop::ui_message(
                                "message.material-primitive.material_primitive_did_not_publish_geometry"),
                            false);
                    }
                    emit primitiveChanged();
                }, [](diagnostics::Failure) {
                });
            })) {
                return false;
            }
            auto read_1 = std::move(read_1_input_value);
            primitive_task = std::move(read_1);
            this->tasks.push_back(primitive_task);
            return true;
        }()) {
            const auto &e = admitted_1_failure;
            is_preparing_primitive = false;
            primitive_error_text = task_error(e, {}, false);
            emit primitiveChanged();
        }
    }
} // namespace qcodex::desktop

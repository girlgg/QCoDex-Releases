#include "tasks/transfer_tasks.hpp"
#include "tasks/outcome.hpp"
#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include "material_inspector.hpp"
#include <qcodex/preview/material_preparation.hpp>
#include "geometry_preview.hpp"
#include "sequence/scene_preview.hpp"
#include <qcodex/catalog/service.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <charconv>
#include <cmath>
#include <limits>
#include <set>

namespace qcodex::desktop {
    namespace {
        QStringList components(const material::Value &value) {
            return std::visit([](const auto &data) {
                QStringList out;
                for (const auto v : data) {
                    if constexpr (std::is_same_v<typename std::decay_t<decltype(data)>::value_type, float>) {
                        out.push_back(QString::number(v, 'g', std::numeric_limits<float>::max_digits10));
                    } else if constexpr (std::is_signed_v<typename std::decay_t<decltype(data)>::value_type>) {
                        out.push_back(QString::number(qlonglong(v)));
                    } else {
                        out.push_back(QString::number(qulonglong(v)));
                    }
                }
                return out;
            }, value);
        }
        bool edited(material::Value value,
            int component,
            const QString &input,
            material::Value &operation_output,
            diagnostics::Failure &operation_failure) {
            auto bytes = input.trimmed().toUtf8();
            std::string_view token(bytes.constData(), std::size_t(bytes.size()));
            if (token.empty()) {
                operation_failure = diagnostics::Failure{
                    "invalid_input", qcodex::localization::message("message.material-preview.enter_a_number")};
                return false;
            }
            auto parsed = std::visit([&](auto &data) -> bool {
                using T = typename std::decay_t<decltype(data)>::value_type;
                if (component < 0 || std::size_t(component) >= data.size()) {
                    operation_failure = diagnostics::Failure{"invalid_input",
                        qcodex::localization::message("message.material-preview.invalid_parameter_component")};
                    return false;
                }
                T parsed{};
                auto text = token;
                std::from_chars_result result;
                if constexpr (std::is_same_v<T, float>) {
                    if (text.starts_with("+")) {
                        text.remove_prefix(1);
                    }
                    result =
                        std::from_chars(text.data(), text.data() + text.size(), parsed, std::chars_format::general);
                    if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || !std::isfinite(parsed)) {
                        operation_failure = diagnostics::Failure{"invalid_input",
                            qcodex::localization::message("message.material-preview.enter_a_finite_f32_number")};
                        return false;
                    }
                } else if constexpr (std::is_same_v<T, std::uint32_t>) {
                    int base = 10;
                    if (text.starts_with("0x") || text.starts_with("0X")) {
                        base = 16;
                        text.remove_prefix(2);
                    } else if (text.starts_with("+")) {
                        text.remove_prefix(1);
                    }
                    result = std::from_chars(text.data(), text.data() + text.size(), parsed, base);
                    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
                        operation_failure = diagnostics::Failure{"invalid_input",
                            qcodex::localization::message(
                                "message.material-preview.enter_an_integer_from_0_to_4294967295_0x_hexadecimal_is_accepted")};
                        return false;
                    }
                } else {
                    if (text.starts_with("+")) {
                        text.remove_prefix(1);
                    }
                    result = std::from_chars(text.data(), text.data() + text.size(), parsed, 10);
                    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
                        operation_failure = diagnostics::Failure{"invalid_input",
                            qcodex::localization::message(
                                "message.material-preview.enter_an_integer_from_2147483648_to_2147483647")};
                        return false;
                    }
                }
                data[component] = parsed;
                return true;
            }, value);
            if (!parsed) {
                operation_failure = diagnostics::Failure(operation_failure);
                return false;
            }
            operation_output = value;
            return true;
        }
    } // namespace
    QVariant PreviewParameterRows::data(const QModelIndex &index, int role) const {
        if (!index.isValid() || index.row() < 0 || std::size_t(index.row()) >= this->rows.size()) {
            return {};
        }
        const auto &row = this->rows[index.row()];
        const auto &d = row.declaration;
        switch (role) {
        case Id:
            return QString::fromStdString(d.name);
        case Label:
            return ui_text(d.label.empty() ? localization::Text(d.name) : d.label);
        case Type: {
            UiText label = QString::fromStdString(d.type.hlsl());
            if (d.minimum || d.maximum) {
                label += qcodex::desktop::ui_message("message.material-preview.to",
                    {(d.minimum ? QString::number(*d.minimum, 'g', 17)
                                : qcodex::desktop::ui_message("message.material-preview.unlimited")),
                        (d.maximum ? QString::number(*d.maximum, 'g', 17)
                                   : qcodex::desktop::ui_message("message.material-preview.unlimited"))});
            }
            return label;
        }
        case Values:
            return components(row.value);
        case Minimum:
            return d.minimum                           ? QVariant(*d.minimum)
                : d.type.scalar == shader::Scalar::u32 ? QVariant(0.0)
                : d.type.scalar == shader::Scalar::i32 ? QVariant(double(std::numeric_limits<std::int32_t>::min()))
                                                       : QVariant::fromValue(nullptr);
        case Maximum:
            return d.maximum                           ? QVariant(*d.maximum)
                : d.type.scalar == shader::Scalar::u32 ? QVariant(double(std::numeric_limits<std::uint32_t>::max()))
                : d.type.scalar == shader::Scalar::i32 ? QVariant(double(std::numeric_limits<std::int32_t>::max()))
                                                       : QVariant::fromValue(nullptr);
        case Ui:
            return d.ui == materials::ParameterUi::color ? "color"
                : d.ui == materials::ParameterUi::toggle ? "toggle"
                                                         : "number";
        case Integer:
            return d.type.scalar != shader::Scalar::f32 && d.type.scalar != shader::Scalar::f16;
        case Modified:
            return row.value != row.original;
        case Slider:
            return d.minimum && d.maximum && *d.maximum > *d.minimum;
        case Token:
            return parameter_token;
        case Labels: {
            UiTextList out;
            const QStringList axes = d.ui == materials::ParameterUi::color ? QStringList{"R", "G", "B", "A"}
                                                                           : QStringList{"X", "Y", "Z", "W"};
            const auto count = d.type.components();
            for (std::uint32_t n = 0; n < count; ++n) {
                out.push_back(count == 1 ? qcodex::desktop::ui_message("message.material-preview.value")
                        : count <= 4     ? axes[n]
                                         : QString::number(n));
            }
            return out;
        }
        default:
            return {};
        }
    }
    QHash<int, QByteArray> PreviewParameterRows::roleNames() const {
        return {{Id, "pId"},
            {Label, "pLabel"},
            {Type, "pType"},
            {Values, "pValues"},
            {Labels, "pLabels"},
            {Token, "pToken"},
            {Minimum, "pMinimum"},
            {Maximum, "pMaximum"},
            {Ui, "pUi"},
            {Integer, "pInteger"},
            {Modified, "pModified"},
            {Slider, "pSlider"}};
    }
    void PreviewParameterRows::publish(std::vector<EditableMaterialParameter> rows, QString token) {
        beginResetModel();
        this->rows = std::move(rows);
        parameter_token = std::move(token);
        endResetModel();
    }
    const EditableMaterialParameter *PreviewParameterRows::parameter(const QString &name) const {
        const auto id = name.toStdString();
        const auto found = std::ranges::find(this->rows, id, [](const auto &row) {
            return row.declaration.name;
        });
        return found == this->rows.end() ? nullptr : &*found;
    }
    void PreviewParameterRows::update(const QString &name, material::Value value) {
        for (std::size_t n = 0; n < this->rows.size(); ++n) {
            if (this->rows[n].declaration.name == name.toStdString()) {
                this->rows[n].value = std::move(value);
                emit dataChanged(index(static_cast<int>(n)), index(static_cast<int>(n)), {Values, Modified});
                return;
            }
        }
    }
    void PreviewParameterRows::reset() {
        for (auto &row : this->rows) {
            row.value = row.original;
        }
        if (!this->rows.empty()) {
            emit dataChanged(index(0), index(static_cast<int>(this->rows.size() - 1)), {Values, Modified});
        }
    }
    void PreviewParameterRows::reset(const QString &name) {
        if (const auto *field = parameter(name)) {
            update(name, field->original);
        }
    }
    void MaterialInspector::queue_preview() {
        const auto document = this->document;
        ++preview_epochs[document];
        preview_tasks[document].cancel();
        ++epoch;
        task.cancel();
        ++primitive_epoch;
        primitive_task.cancel();
        is_preparing_primitive = false;
        is_busy = false;
        is_preparing_preview[document] = true;
        pending_parameter_document = document;
        if (!parameter_update.isActive()) {
            parameter_update.start();
        }
    }
    void MaterialInspector::flushParameters() {
        if (!pending_parameter_document) {
            return;
        }
        parameter_update.stop();
        const int document = *pending_parameter_document;
        pending_parameter_document.reset();
        start_preview(document);
    }
    void MaterialInspector::resetParameter(const QString &token, const QString &name) {
        if (token != parameter_rows.token() || !editor_material || !parameter_rows.parameter(name)) {
            return;
        }
        auto &doc = this->document == 0 ? geometry : material;
        if (const auto found = doc.overrides.find(*editor_material); found != doc.overrides.end()) {
            found->second.erase(name.toStdString());
        }
        parameter_rows.reset(name);
        queue_preview();
        flushParameters();
        emit previewChanged();
    }
    void MaterialInspector::editParameterValues(const QString &token, const QString &name, const QVariantList &values) {
        const auto *field = parameter_rows.parameter(name);
        if (token != parameter_rows.token() || !field || values.size() != field->declaration.type.components()) {
            return;
        }
        auto value = field->value;
        diagnostics::Failure failure;
        for (qsizetype n = 0; n < values.size(); ++n) {
            material::Value next;
            if (!edited(value, static_cast<int>(n), QString::number(values[n].toDouble(), 'g', 9), next, failure)) {
                return;
            }
            value = std::move(next);
        }
        apply_parameter(token, name, std::move(value));
    }
    struct MaterialInspector::PreviewPrepared {
        std::vector<PreparedGeometryPreview> composition_parts;
        std::map<std::uint32_t, std::shared_ptr<const asset::MaterialPreview>> previews;
        std::shared_ptr<const materials::PreparedMaterials> materials;
        std::shared_ptr<const preview::SceneGeometry> scene;
        std::shared_ptr<const materials::PreparedImageUploads> images;
    };
    bool MaterialInspector::preview_modified() const {
        const auto &doc = this->document == 0 ? this->geometry : this->material;
        return editor_material && doc.overrides.contains(*editor_material) &&
            !doc.overrides.at(*editor_material).empty();
    }
    UiText MaterialInspector::preview_error() const {
        UiTextList errors;
        if (!preview_errors[this->document].isEmpty()) {
            errors.push_back(
                qcodex::desktop::ui_message("message.material-preview.preview_update_failed_previous_result_preserved",
                    {preview_errors[this->document]}));
        }
        std::vector<UiText> unique;
        for (const auto &[key, value] : input_errors[this->document]) {
            if (std::ranges::find(unique, value) == unique.end()) {
                unique.push_back(value);
            }
        }
        for (const auto &value : unique) {
            errors.push_back(value);
        }
        return errors.join("；");
    }
    void MaterialInspector::apply_parameter(const QString &token, const QString &name, material::Value value) {
        auto &doc = this->document == 0 ? geometry : material;
        const auto *field = parameter_rows.parameter(name);
        if (token != parameter_rows.token() || !editor_material || !doc.appearance || !field || field->value == value) {
            return;
        }
        const auto index = *editor_material;
        const auto &data = doc.appearance->materials.at(index);
        if (!data.adaptation || data.adaptation->selected >= data.adaptation->candidates.size() ||
            !data.adaptation->candidates[data.adaptation->selected].instance) {
            return;
        }
        auto overrides = doc.overrides[index];
        if (value == field->original) {
            overrides.erase(name.toStdString());
        } else {
            overrides[name.toStdString()] = value;
        }
        material::InstanceDesc validated;
        materials::InstanceFailure failure;
        if (!compiler->apply_overrides(
                *data.adaptation->candidates[data.adaptation->selected].instance, overrides, validated, failure)) {
            return;
        }
        doc.overrides[index] = std::move(overrides);
        parameter_rows.update(name, std::move(value));
        queue_preview();
        emit previewChanged();
    }
    void MaterialInspector::editParameter(
        const QString &token, const QString &name, int component, const QString &input) {
        const auto *field = parameter_rows.parameter(name);
        if (token != parameter_rows.token() || !field) {
            return;
        }
        material::Value value;
        diagnostics::Failure failure;
        if (edited(field->value, component, input, value, failure)) {
            apply_parameter(token, name, std::move(value));
        }
    }
    void MaterialInspector::resetParameters() {
        if (!editor_material) {
            return;
        }
        auto &doc = this->document == 0 ? this->geometry : this->material;
        doc.overrides.erase(*editor_material);
        input_errors[this->document].clear();
        parameter_rows.reset();
        queue_preview();
        flushParameters();
        emit previewChanged();
    }

    void MaterialInspector::start_preview(int document) {

        auto &retained = document == 0 ? this->geometry : this->material;
        preview_tasks[document].cancel();
        const auto epoch = ++preview_epochs[document];
        auto doc = retained;
        doc.previews.clear();
        is_preparing_preview[document] = true;
        preview_errors[document].clear();
        auto result = std::make_shared<PreviewPrepared>();
        std::erase_if(this->tasks, [](const auto &task) {
            return task.ready();
        });
        if (diagnostics::Failure admitted_2_failure; ![&]() -> bool {
            qcodex::jobs::TaskHandle read_1_input_value;
            if (!executor.launch(jobs::Lane::cpu,
                    [this, doc, result, compiler = this->compiler](std::stop_token stop) -> tasks::Result<void> {
                diagnostics::Failure failure;
                if (!doc.verify(failure)) {
                    return failure;
                }
                preview::PreparedGeometry base;
                base.source = doc.source;
                base.materials = doc.base_prepared;
                base.images = doc.base_images;
                base.scene = doc.base_scene;
                base.composition_source = doc.composition_source;
                base.composition_materials = doc.composition_materials;
                for (const auto &part : doc.base_composition_parts) {
                    base.composition_parts.push_back(native_geometry(part));
                }
                const preview::Source source = [&]() -> preview::Source {
                    if (doc.composition_source) {
                        return doc.composition_source;
                    }
                    if (doc.model_source) {
                        return doc.model_source;
                    }
                    if (doc.preview_source) {
                        return doc.preview_source;
                    }
                    if (doc.scene_source) {
                        return doc.scene_source;
                    }
                    return doc.material_source;
                }();
                preview::MaterialPreparation prepared;
                if (!preview::prepare_material_update(
                        source, base, doc.appearance, doc.overrides, service, *compiler, prepared, failure, stop) ||
                    !doc.verify(failure)) {
                    return failure;
                }
                result->previews = std::move(prepared.previews);
                result->materials = prepared.geometry.materials;
                result->images = prepared.geometry.images;
                result->scene = prepared.geometry.scene;
                result->composition_parts = doc.base_composition_parts;
                for (std::size_t n = 0; n < result->composition_parts.size(); ++n) {
                    auto &part = result->composition_parts[n];
                    const auto &updated = prepared.geometry.composition_parts[n];
                    part.materials = updated.materials;
                    part.images = updated.images;
                    part.scene = updated.scene;
                }
                return {};
            },
                    read_1_input_value,
                    admitted_2_failure,
                    [this, document, epoch, result, dispatch = gui_dispatcher(this)](const jobs::Outcome &outcome) {
                dispatch([this, document, epoch, result, outcome] {
                    if (epoch != preview_epochs[document]) {
                        return;
                    }
                    is_preparing_preview[document] = false;
                    if (outcome.state == jobs::State::succeeded) {
                        publish_preview(document, epoch, result);
                        return;
                    } else if (outcome.state != jobs::State::cancelled) {
                        preview_errors[document] = task_error(outcome,
                            qcodex::desktop::ui_message(
                                "message.material-preview.preview_preparation_did_not_publish_a_result"),
                            false);
                    }
                    emit previewChanged();
                }, [](diagnostics::Failure) {
                });
            })) {
                return false;
            }
            auto read_1 = std::move(read_1_input_value);
            preview_tasks[document] = std::move(read_1);
            this->tasks.push_back(preview_tasks[document]);
            return true;
        }()) {
            const auto &e = admitted_2_failure;
            is_preparing_preview[document] = false;
            preview_errors[document] = task_error(e, {}, false);
        }
    }
    void MaterialInspector::publish_preview(
        int document, std::uint64_t epoch, std::shared_ptr<PreviewPrepared> result) {
        if (epoch != preview_epochs[document]) {
            return;
        }
        const auto doc = document == 0 ? this->geometry : this->material;
        if (doc.composition_source) {
            auto &retained = this->geometry;
            retained.previews = std::move(result->previews);
            preview_errors[document].clear();
            geometry_host.publish_composition_materials(std::move(result->composition_parts),
                std::move(result->materials),
                std::move(result->scene),
                std::move(result->images));
            emit previewChanged();
            return;
        }
        if (result->materials && result->materials->appearance != doc.appearance) {
            is_preparing_preview[document] = true;
            emit previewChanged();
            if (diagnostics::Failure admitted_1_failure; ![&]() -> bool {
                qcodex::jobs::TaskHandle read_1_input_value;
                if (!executor.launch(jobs::Lane::cpu,
                        [doc, result](std::stop_token stop) -> tasks::Result<void> {
                    if (diagnostics::Failure validation_failure; !doc.verify(validation_failure)) {
                        return validation_failure;
                    }
                    diagnostics::Failure failure;
                    if (!preview::prepare_material_images(*result->materials,
                            doc.appearance,
                            "preview-images",
                            result->materials,
                            result->images,
                            failure,
                            stop)) {
                        return failure;
                    }
                    if (diagnostics::Failure validation_failure; !doc.verify(validation_failure)) {
                        return validation_failure;
                    }
                    if ((stop).stop_requested()) {
                        return diagnostics::cancellation_failure();
                    }

                    return {};
                },
                        read_1_input_value,
                        admitted_1_failure,
                        [this, document, epoch, result, dispatch = gui_dispatcher(this)](const jobs::Outcome &outcome) {
                    dispatch([this, document, epoch, result, outcome] {
                        if (epoch != preview_epochs[document]) {
                            return;
                        }
                        if (outcome.state == jobs::State::succeeded) {
                            publish_preview(document, epoch, result);
                            return;
                        }
                        is_preparing_preview[document] = false;
                        if (outcome.state != jobs::State::cancelled) {
                            preview_errors[document] = task_error(outcome,
                                qcodex::desktop::ui_message(
                                    "message.material-preview.preview_image_plan_did_not_publish"),
                                false);
                        }
                        emit previewChanged();
                    }, [](diagnostics::Failure) {
                    });
                })) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                preview_tasks[document] = std::move(read_1);
                this->tasks.push_back(preview_tasks[document]);
                return true;
            }()) {
                const auto &e = admitted_1_failure;
                is_preparing_preview[document] = false;
                preview_errors[document] = task_error(e, {}, false);
                emit previewChanged();
            }

            return;
        }
        auto &retained = document == 0 ? this->geometry : this->material;
        is_preparing_preview[document] = false;
        retained.previews = std::move(result->previews);
        preview_errors[document].clear();
        if (document == 0 && result->materials && result->scene) {
            geometry_host.publish_material_preview(
                std::move(result->materials), std::move(result->scene), std::move(result->images));
        } else if (this->document == document && is_open) {
            request(page, true);
        }
        emit previewChanged();
    }

} // namespace qcodex::desktop

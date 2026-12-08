#include "tasks/transfer_tasks.hpp"
#include <qcodex/diagnostics/crash.hpp>
#include "tasks/outcome.hpp"
#include <qcodex/asset/display_name.hpp>
#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include "material_inspector.hpp"
#include "geometry_preview.hpp"
#include "image_upgrade.hpp"
#include "image_provider.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <array>
#include <limits>
#include <set>
#include <QBuffer>
#include <QImage>
#include <qcodex/materials/texture_inspection.hpp>

namespace qcodex::desktop {
    namespace {
        UiText text(const localization::Text &value) {
            return ui_text(value);
        }
        QString text(std::string_view value) {
            return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
        }
        QString text(const char *value) {
            return QString::fromUtf8(value);
        }
        QString text(const std::string &value) {
            return QString::fromStdString(value);
        }
        QString number(double value) {
            return QString::number(value, 'g', 17);
        }
        QString values(const material::Value &value) {
            return std::visit([](const auto &data) {
                QStringList out;
                out.reserve(static_cast<qsizetype>(data.size()));
                for (const auto v : data) {
                    if constexpr (std::is_same_v<typename std::decay_t<decltype(data)>::value_type, float>) {
                        out.push_back(QString::number(v, 'g', std::numeric_limits<float>::max_digits10));
                    } else if constexpr (std::is_signed_v<typename std::decay_t<decltype(data)>::value_type>) {
                        out.push_back(QString::number(qlonglong(v)));
                    } else {
                        out.push_back(QString::number(qulonglong(v)));
                    }
                }
                return out.join(", ");
            }, value);
        }
        QString program_name(const materials::ProgramKey &key) {
            return text(key.algorithm) + " / " + text(key.program) +
                (key.variant.empty() ? QString{} : " / " + text(key.variant));
        }
        UiText view_name(material::TextureView v) {
            return v == material::TextureView::srgb  ? "sRGB"
                : v == material::TextureView::linear ? ui_message("ui.common.linear")
                                                     : ui_message("ui.common.native");
        }
        UiText dimension(asset::ImageDimension d) {
            switch (d) {
            case asset::ImageDimension::d2:
                return "2D";
            case asset::ImageDimension::d3:
                return "3D";
            case asset::ImageDimension::d2_array:
                return ui_message("ui.common.array_2d");
            case asset::ImageDimension::cube:
                return ui_message("ui.common.cube");
            }
            return {};
        }
    } // namespace
    QVariant MaterialInspectionRows::data(const QModelIndex &index, int role) const {
        const auto *r = row(index.row());
        if (!index.isValid() || !r) {
            return {};
        }
        switch (role) {
        case Group:
            return r->group;
        case Name:
            return r->name;
        case Value:
            return r->value;
        case Linked:
            return r->link != MaterialInspectionRow::Link::none;
        case ResolvedName:
            return r->resolved_name;
        case Thumbnail:
            return r->thumbnail;
        case TextureName:
            return r->texture_name;
        default:
            return {};
        }
    }
    QHash<int, QByteArray> MaterialInspectionRows::roleNames() const {
        return {{Group, "category"},
            {Name, "label"},
            {Value, "content"},
            {Linked, "linked"},
            {ResolvedName, "resolvedName"},
            {Thumbnail, "thumbnail"},
            {TextureName, "textureName"}};
    }
    const MaterialInspectionRow *MaterialInspectionRows::row(int index) const {
        if (index < 0 || std::size_t(index) >= visible.size()) {
            return nullptr;
        }
        return &this->rows[visible[index]];
    }
    void MaterialInspectionRows::filter() {
        visible.clear();
        const auto matches = [&](const UiText &value) {
            return QString::fromStdString(localization::render(value.value(), selected_display_language.toStdString()))
                .contains(query, Qt::CaseInsensitive);
        };
        for (std::size_t n = 0; n < this->rows.size(); ++n) {
            const auto &row = this->rows[n];
            if (row.advanced && !advanced_visible && query.isEmpty()) {
                continue;
            }
            if (query.isEmpty() || matches(row.group) || matches(row.name) || matches(row.value) ||
                matches(row.resolved_name)) {
                visible.push_back(n);
            }
        }
    }
    void MaterialInspectionRows::set_display_language(const QString &value) {
        if (selected_display_language == value) {
            return;
        }
        beginResetModel();
        selected_display_language = value;
        filter();
        endResetModel();
        emit displayLanguageChanged();
    }
    void MaterialInspectionRows::publish(std::vector<MaterialInspectionRow> rows) {
        beginResetModel();
        this->rows = std::move(rows);
        filter();
        endResetModel();
    }
    void MaterialInspectionRows::set_show_advanced(bool value) {
        if (advanced_visible == value) {
            return;
        }
        beginResetModel();
        advanced_visible = value;
        filter();
        endResetModel();
        emit advancedChanged();
    }
    void MaterialInspectionRows::search(QString value) {
        if (query == value) {
            return;
        }
        beginResetModel();
        query = std::move(value);
        filter();
        endResetModel();
    }
    MaterialInspector::MaterialInspector(std::shared_ptr<const materials::Compiler> compiler,
        jobs::Executor &executor,
        const catalog::Service &service,
        const preview::Service &previews,
        GeometryPreview &geometry,
        QObject *parent)
        : QObject(parent), compiler(std::move(compiler)), executor(executor), row_data(this), texture_rows(this),
          parameter_rows(this), service(service), geometry_host(geometry),
          image_loader(std::make_unique<ImageUpgradeLoader>(previews, this)),
          primitive_geometry(std::make_unique<GeometryPreview>(this)),
          names(previews, executor, this, [this](std::shared_ptr<const PreviewNames> value, UiText error) {
              names_error = std::move(error);
              if (value) {
                  publish_names(1, std::move(value));
              }
              emit changed();
          }) {
        row_data.set_show_advanced(true);
        connect(&row_data, &MaterialInspectionRows::modelReset, this, &MaterialInspector::originalAssetLinksChanged);
        parameter_update.setInterval(100);
        parameter_update.setSingleShot(true);
        connect(&parameter_update, &QTimer::timeout, this, &MaterialInspector::flushParameters);
        map_mip_timer.setInterval(250);
        map_mip_timer.setSingleShot(true);
        connect(&map_mip_timer, &QTimer::timeout, this, &MaterialInspector::plan_map_mips);
        connect(&geometry_host, &GeometryPreview::mapTextureViewChanged, this,
            [this](const render::VisibilityView &view, std::uint32_t height) {
            const MapMipView current{view, height};
            if (map_mip_view != current) {
                map_mip_view = current;
                schedule_map_mips();
            }
        });
        connect(&geometry_host, &GeometryPreview::materialPresented, this, [this] {
            image_batch_presented(0);
        });
        connect(primitive_geometry.get(), &GeometryPreview::materialPresented, this, [this] {
            image_batch_presented(primitive_document);
        });
        connect(&geometry_host,
            &GeometryPreview::materialPresentationFailed,
            this,
            [this](const diagnostics::Failure &failure) {
            image_presentation_failed(0, failure);
        });
        connect(primitive_geometry.get(),
            &GeometryPreview::materialPresentationFailed,
            this,
            [this](const diagnostics::Failure &failure) {
            image_presentation_failed(primitive_document, failure);
        });
        if (!this->compiler) {
            diagnostics::fatal("Material inspector needs the application compiler");
        }
    }
    MaterialInspector::~MaterialInspector() {
        parameter_update.stop();
        cancel_map_mips();
        names.shutdown();
        for (const auto &task : this->tasks) {
            task.cancel();
        }
        image_loader.reset();
        for (const auto &task : this->tasks) {
            task.wait();
        }
    }
    void MaterialInspector::publish_geometry(
        const GeometryPreview &value, const std::optional<source::SourceContext> &installation, bool images_only) {
        const bool same =
            this->geometry.source == value.receipt() && this->geometry.composition_source == value.composition_source();
        if (!same) {
            cancel_images(0);
            map_mips_pinned = false;
            map_mip_base.reset();
            map_mip_view.reset();
            map_mip_leases.clear();
            ++preview_epochs[0];
            preview_tasks[0].cancel();
            is_preparing_preview[0] = false;
            preview_errors[0].clear();
            input_errors[0].clear();
            this->geometry = {};
            this->geometry.installation = installation;
            this->geometry.base_composition_parts = value.composition_parts();
            this->geometry.base_prepared = value.materials();
            this->geometry.base_scene = value.scene();
            this->geometry.base_images = value.images();
        }
        this->geometry.composition_source = value.composition_source();
        this->geometry.composition_parts = value.composition_parts();
        this->geometry.composition_materials = value.composition_materials();
        this->geometry.source = value.receipt();
        this->geometry.appearance = value.streamed_image_appearance()
            ? value.streamed_image_appearance()
            : value.materials() ? value.materials()->appearance : nullptr;
        if (value.streamed_image_appearance()) {
            this->geometry.base_images = value.images();
        }
        this->geometry.prepared = value.materials();
        this->geometry.preview_enabled = static_cast<bool>(value.images());
        this->geometry.name = value.info().value("name").toString();
        this->geometry.model_source = value.model_source();
        this->geometry.preview_source = value.preview_source();
        this->geometry.scene_source = value.scene_source();
        if (is_open && document == 0) {
            request(same ? this->page : Page{}, same, !images_only);
        }
        emit previewChanged();
        emit imagesChanged();
    }
    void MaterialInspector::publish_material(
        std::shared_ptr<const asset::SourceMaterial> source, source::SourceContext installation, bool preview) {
        cancel_images(1);
        ++preview_epochs[1];
        preview_tasks[1].cancel();
        is_preparing_preview[1] = false;
        preview_errors[1].clear();
        input_errors[1].clear();
        const auto index = source->material;
        this->material = {};
        this->material.installation = std::move(installation);
        this->material.source = source;
        this->material.preview_enabled = preview;
        this->material.appearance = std::shared_ptr<const asset::AppearanceData>(source, &source->appearance);
        this->material.name = text(source->asset.asset_id);
        this->material.material_source = std::move(source);
        names_error.clear();
        names.set_origin(*this->material.installation, this->material.material_source);
        document = 1;
        request({Page::instance, index});
        emit imagesChanged();
    }
    bool MaterialInspector::open_snapshot(const MaterialInspector &origin, int slot) {
        if (retained_slot == slot && geometry.source == origin.geometry.source &&
            geometry.composition_source == origin.geometry.composition_source && is_open) {
            return false;
        }
        reset_document();
        const auto material_slot = slot < 0 ? std::nullopt : std::optional{static_cast<std::uint32_t>(slot)};
        geometry_host.publish(origin.geometry_host.snapshot(), material_slot);
        geometry = origin.geometry;
        geometry.base_prepared = geometry.prepared;
        geometry.base_scene = geometry_host.scene();
        geometry.base_images = geometry_host.images();
        geometry.base_composition_parts = geometry.composition_parts;
        retained_slot = slot;
        document = 0;
        request(slot < 0 ? Page{} : Page{Page::slot, static_cast<std::uint32_t>(slot)});
        return true;
    }
    void MaterialInspector::open_image_snapshot(const MaterialInspector &origin, int row) {
        const auto *binding = origin.row_data.row(row);
        if (!binding || binding->link != MaterialInspectionRow::Link::texture) {
            return;
        }
        const auto retained = origin.document == 0 ? origin.geometry : origin.material;
        Page next{Page::texture, binding->target};
        next.material = binding->inspection_material;
        next.binding = binding->inspection_binding;
        reset_document();
        material = retained;
        document = 1;
        request(std::move(next), false, false);
    }
    const asset::AssetRef *MaterialInspector::image_original_asset() const {
        const auto &snapshot = document == 0 ? geometry : material;
        if (!image_available() || !snapshot.source || !snapshot.appearance ||
            page.index >= snapshot.appearance->images.size()) {
            return nullptr;
        }
        const auto &id = snapshot.appearance->images[page.index].source_asset_id;
        if (id.empty()) {
            return nullptr;
        }
        const auto &dependencies = snapshot.source->dependencies;
        const auto linked = std::ranges::find(dependencies, id, &asset::AssetRef::asset_id);
        return linked != dependencies.end() ? &*linked : nullptr;
    }
    void MaterialInspector::openTexture(int index) {
        const auto *texture = texture_rows.row(index);
        if (!texture) {
            return;
        }
        for (int n = 0; n < row_data.rowCount(); ++n) {
            const auto *row = row_data.row(n);
            if (row && row->link == MaterialInspectionRow::Link::texture && row->target == texture->target &&
                row->inspection_material == texture->inspection_material &&
                row->inspection_binding == texture->inspection_binding) {
                emit imageRequested(n);
                return;
            }
        }
    }
    void MaterialInspector::openGeometry() {
        emit slotRequested(-1);
    }
    void MaterialInspector::openSlot(int slot) {
        if (slot >= 0) {
            emit slotRequested(slot);
        }
    }
    void MaterialInspector::openRegistry() {
        request({Page::registry});
    }
    QVariantList MaterialInspector::original_asset_links() const {
        QVariantList result;
        for (int index = 0; index < row_data.rowCount(); ++index) {
            const auto *row = row_data.row(index);
            if (row && row->link == MaterialInspectionRow::Link::source_asset) {
                result.push_back(QVariantMap{{QStringLiteral("row"), index},
                    {QStringLiteral("label"), row->name},
                    {QStringLiteral("content"), row->value}});
            }
        }
        return result;
    }
    void MaterialInspector::openRow(int index) {
        const auto *r = row_data.row(index);
        if (!r) {
            return;
        }
        switch (r->link) {
        case MaterialInspectionRow::Link::material:
            request({Page::instance, r->target});
            return;
        case MaterialInspectionRow::Link::texture:
            emit imageRequested(index);
            return;
        case MaterialInspectionRow::Link::program:
            request({Page::program_detail, 0, r->program});
            return;
        case MaterialInspectionRow::Link::source_asset: {
            const auto &snapshot = document == 0 ? geometry : material;
            diagnostics::Failure failure;
            if (!snapshot.verify(failure)) {
                detail_text = ui_text(failure.message);
                emit changed();
                return;
            }
            const auto &dependencies = snapshot.source->dependencies;
            const auto source = std::ranges::find(dependencies, r->source_asset_id, &asset::AssetRef::asset_id);
            if (source != dependencies.end()) {
                emit sourceAssetRequested(*source);
            }
            return;
        }
        case MaterialInspectionRow::Link::none:
            detail_text = r->name + "\n\n" + r->value;
            emit changed();
            return;
        }
    }
    void MaterialInspector::inspectImage(int mip, int mode) {
        if (page.kind != Page::texture || mip < 0 || mode < 0 ||
            mode >= inspection_image_info.value(QStringLiteral("modes")).toList().size()) {
            return;
        }
        auto next = page;
        next.mip = static_cast<std::uint32_t>(mip);
        next.mode = mode;
        request(std::move(next));
    }
    void MaterialInspector::inspectImagePlane(int mip, int plane) {
        if (page.kind != Page::texture || mip < 0 || plane < -1) {
            return;
        }
        auto next = page;
        next.mip = static_cast<std::uint32_t>(mip);
        if (plane >= 0) {
            next.plane = static_cast<std::uint32_t>(plane);
        } else if (inspection_image_info.contains(QStringLiteral("slice"))) {
            const auto depth = std::max(1u, inspection_image_info.value(QStringLiteral("depth")).toUInt() >>
                    std::min(*next.mip, 31u));
            next.plane = std::min(next.plane, depth - 1);
        }
        request(std::move(next));
    }
    void MaterialInspector::suspend() {
        close();
        names.cancel();
        for (int i = 0; i < 2; ++i) {
            cancel_images(i);
            ++preview_epochs[i];
            preview_tasks[i].cancel();
            is_preparing_preview[i] = false;
        }
        for (const auto &task : this->tasks) {
            task.cancel();
        }
    }
    void MaterialInspector::reset_document() {
        parameter_update.stop();
        pending_parameter_document.reset();
        suspend();
        primitive_geometry->publish({});
        names.clear();
        retained_slot.reset();
        this->geometry = {};
        this->material = {};
        this->page = {};
        this->editor_material.reset();
        parameter_rows.publish({}, {});
        row_data.publish({});
        texture_rows.publish({});
        current_support_level = -1;
        title_text.clear();
        status_text.clear();
        error_text.clear();
        detail_text.clear();
        specification_text.clear();
        hlsl_text.clear();
        inspection_image_url.clear();
        inspection_image_info.clear();
        names_error.clear();
        for (auto &errors : input_errors) {
            errors.clear();
        }
        for (auto &error : preview_errors) {
            error.clear();
        }
        emit previewChanged();
        emit imagesChanged();
        emit changed();
    }
    void MaterialInspector::cancelPreparation() {
        parameter_update.stop();
        pending_parameter_document.reset();
        ++epoch;
        task.cancel();
        cancel_primitive();
        for (int i = 0; i < 2; ++i) {
            ++preview_epochs[i];
            preview_tasks[i].cancel();
            is_preparing_preview[i] = false;
        }
        is_busy = false;
        error_text = ui_text(diagnostics::cancellation_failure().message);
        emit previewChanged();
        emit changed();
    }
    void MaterialInspector::close() {
        cancel_primitive();
        ++this->epoch;
        this->task.cancel();
        is_open = is_busy = false;
        emit changed();
    }
    void MaterialInspector::request(Page page, bool keep_editor, bool primitive) {
        this->page = page;
        if (!keep_editor) {
            cancel_primitive();
            this->editor_material.reset();
            parameter_rows.publish({}, {});
            input_errors[document].clear();
            emit previewChanged();
        }
        emit imagesChanged();
        std::erase_if(this->tasks, [](const auto &task) {
            return task.ready();
        });
        this->task.cancel();
        const auto epoch = ++this->epoch;
        const auto doc = document == 0 ? this->geometry : this->material;
        auto result = std::make_shared<Result>();
        is_open = is_busy = true;
        error_text.clear();
        detail_text.clear();
        specification_text.clear();
        hlsl_text.clear();
        current_support_level = -1;
        title_text = qcodex::desktop::ui_message("ui.MaterialInspectorPane.material_inspection");
        status_text = qcodex::desktop::ui_message("message.material-inspector.organizing_materials");
        row_data.publish({});
        texture_rows.publish({});
        emit changed();
        if (diagnostics::Failure admitted_1_failure; ![&]() -> bool {
            qcodex::jobs::TaskHandle read_1_input_value;
            if (!this->executor.launch(jobs::Lane::cpu,
                    [doc, page, result, compiler = this->compiler](std::stop_token stop) -> tasks::Result<void> {
                Result read_1;
                diagnostics::Failure prepare_failure;
                if (!prepare(doc, page, *compiler, read_1, prepare_failure, stop)) {
                    return prepare_failure;
                }
                *result = std::move(read_1);
                return {};
            },
                    read_1_input_value,
                    admitted_1_failure,
                    [this, result, epoch, keep_editor, primitive, doc, dispatch = gui_dispatcher(this)](
                        const jobs::Outcome &outcome) {
                dispatch([this, result, epoch, keep_editor, primitive, doc, outcome] {
                    if (epoch != this->epoch) {
                        return;
                    }
                    is_busy = false;
                    if (outcome.state == jobs::State::succeeded) {
                        diagnostics::Failure publish_failure;
                        if (doc.source && this->page.kind != Page::registry &&
                            this->page.kind != Page::program_detail && !doc.verify(publish_failure)) {
                            error_text = task_error(publish_failure, {}, false);
                            emit changed();
                            return;
                        }
                        current_support_level = result->support_level;
                        title_text = result->title;
                        status_text = result->status;
                        specification_text = std::move(result->specification);
                        hlsl_text = std::move(result->hlsl);
                        inspection_image_url = std::move(result->image_url);
                        inspection_image_info = std::move(result->image_info);
                        std::vector<MaterialInspectionRow> textures;
                        for (const auto &row : result->rows) {
                            if (row.link == MaterialInspectionRow::Link::texture) {
                                if (row.inspection_binding.empty() &&
                                    std::ranges::any_of(result->rows, [&](const auto &bound) {
                                    return bound.link == MaterialInspectionRow::Link::texture &&
                                        bound.target == row.target && !bound.inspection_binding.empty();
                                })) {
                                    continue;
                                }
                                auto texture = row;
                                texture.advanced = false;
                                textures.push_back(std::move(texture));
                            }
                        }
                        texture_rows.publish(std::move(textures));
                        row_data.publish(std::move(result->rows));
                        apply_names(document);
                        if (!keep_editor) {
                            this->editor_material = result->editor_material;
                            parameter_rows.publish(std::move(result->editable), QString::number(epoch));
                            emit previewChanged();
                        }
                        if (primitive && result->instance_material &&
                            (document == 0 ? this->geometry : this->material).preview_enabled) {
                            start_primitive(document, *result->instance_material);
                        }
                    } else if (outcome.state != jobs::State::cancelled) {
                        error_text = task_error(outcome,
                            qcodex::desktop::ui_message(
                                "message.material-inspector.material_inspection_did_not_produce_a_page"),
                            false);
                        status_text.clear();
                    }
                    emit changed();
                }, [](diagnostics::Failure) {
                });
            })) {
                return false;
            }
            auto read_1 = std::move(read_1_input_value);
            this->task = std::move(read_1);
            this->tasks.push_back(this->task);
            return true;
        }()) {
            const auto &e = admitted_1_failure;
            is_busy = false;
            error_text = task_error(e, {}, false);
            emit changed();
        }
    }
    bool MaterialInspector::prepare(const Document &doc,
        Page page,
        const materials::Compiler &compiler,
        Result &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        Result out;
        const auto row = [&](UiText group, UiText name, UiText value) {
            MaterialInspectionRow entry{std::move(group), std::move(name), std::move(value)};
            for (const auto id : {"message.material-inspector.source_record",
                     "message.material-inspector.automatic_identification",
                     "message.material-inspector.identification_evidence",
                     "message.material-inspector.other_inputs",
                     "message.material-inspector.effective_parameters",
                     "message.material-inspector.native_texture_slots",
                     "ui.NameDictionaryPane.candidates"}) {
                if (entry.group == ui_message(id)) {
                    entry.advanced = true;
                    break;
                }
            }
            out.rows.push_back(std::move(entry));
        };
        const auto inspect_program = [&](const materials::ProgramKey &key,
                                         std::shared_ptr<const materials::MaterialProgram> &operation_output,
                                         diagnostics::Failure &operation_failure) -> bool {
            std::shared_ptr<const qcodex::materials::MaterialProgram> composed;
            if (!compiler.compose(key, composed, operation_failure, stop)) {
                return false;
            }
            qcodex::materials::Source source;
            if (!compiler.declaration_source(key, source, operation_failure)) {
                return false;
            }
            out.specification = text(source.text);
            for (const auto &phase : composed->phases) {
                out.hlsl += "// phase: " + text(phase.name) + "\n" + text(phase.source.text) + "\n";
            }
            row(qcodex::desktop::ui_message("ui.Main.material_programs"),
                qcodex::desktop::ui_message("message.material-inspector.program"),
                program_name(key));
            if (!source.segments.empty()) {
                row(qcodex::desktop::ui_message("ui.Main.material_programs"),
                    "JSON",
                    text(source.segments.front().origin));
            }
            operation_output = std::move(composed);
            return true;
        };
        if (page.kind == Page::registry) {
            out.title = qcodex::desktop::ui_message("message.material-inspector.program_registry");
            const auto descriptions = compiler.descriptions();
            out.status = qcodex::desktop::ui_message(
                "message.material-inspector.registered_programs_variants_read_only", {descriptions.size()});
            for (const auto &d : descriptions) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                MaterialInspectionRow r{qcodex::desktop::ui_message("ui.Main.material_programs"),
                    text(d.name),
                    program_name(d.key) + "\n" + text(d.source)};
                r.link = MaterialInspectionRow::Link::program;
                r.program = d.key;
                out.rows.push_back(std::move(r));
            }
            operation_output = std::move(out);
            return true;
        }
        if (page.kind == Page::program_detail) {
            out.title = program_name(page.program);
            out.status =
                qcodex::desktop::ui_message("message.material-inspector.program_specification_and_source_read_only");
            std::shared_ptr<const materials::MaterialProgram> composed;
            if (!inspect_program(page.program, composed, operation_failure)) {
                return false;
            }
            for (const auto &p : composed->description.parameters) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto label = p.label.empty() ? p.name : p.label;
                UiText info = qcodex::desktop::ui_message("message.material-inspector.default",
                    {text(p.type.hlsl()),
                        values(p.default_value),
                        (p.required ? qcodex::desktop::ui_message("message.material-inspector.required")
                                    : qcodex::desktop::ui_message("message.material-inspector.optional")),
                        (p.editable
                                ? qcodex::desktop::ui_message("message.material-inspector.preview_overrides_allowed")
                                : qcodex::desktop::ui_message("message.material-inspector.read_only"))});
                if (p.minimum) {
                    info += qcodex::desktop::ui_message("message.material-inspector.minimum", {number(*p.minimum)});
                }
                if (p.maximum) {
                    info += qcodex::desktop::ui_message("message.material-inspector.maximum", {number(*p.maximum)});
                }
                info += "\nUI：" +
                    QString(p.ui == materials::ParameterUi::color    ? "color"
                            : p.ui == materials::ParameterUi::toggle ? "toggle"
                                                                     : "number");
                row(qcodex::desktop::ui_message("message.material-inspector.parameter_declaration"),
                    text(label) + " [" + text(p.name) + "]",
                    info);
            }
            for (const auto &t : composed->instance_schema.textures) {
                row(qcodex::desktop::ui_message("message.material-inspector.texture_declaration"),
                    text(t.name),
                    UiText(t.required ? qcodex::desktop::ui_message("message.material-inspector.required")
                                      : qcodex::desktop::ui_message("message.material-inspector.optional")) +
                        " · " + view_name(t.view) +
                        (t.load_only ? qcodex::desktop::ui_message("message.material-inspector.load_only") : ""));
            }
            operation_output = std::move(out);
            return true;
        }
        if (!doc.source || !doc.appearance) {
            out.title = qcodex::desktop::ui_message("ui.MaterialInspectorPane.material_inspection");
            out.status = qcodex::desktop::ui_message(
                "message.material-inspector.no_model_map_or_material_with_appearance_data_has_been_loaded");
            operation_output = std::move(out);
            return true;
        }
        if (!doc.verify(operation_failure)) {
            return false;
        }

        const auto &appearance = *doc.appearance;
        const auto requested_slot = page.kind == Page::slot ? std::optional{page.index} : std::nullopt;
        if (page.kind == Page::slot) {
            const auto found =
                std::ranges::find(appearance.model_slots, page.index, &asset::ModelMaterialBinding::slot);
            if (found == appearance.model_slots.end() || !found->material ||
                *found->material >= appearance.materials.size()) {
                out.title = qcodex::desktop::ui_message(
                    "message.material-inspector.slot_material_reference_missing", {page.index});
                out.status = qcodex::desktop::ui_message("message.material-inspector.error_material_missing_reference");
                if (found != appearance.model_slots.end() && found->diagnostic) {
                    row(qcodex::desktop::ui_message("message.material-inspector.diagnostics"),
                        text(found->diagnostic->code),
                        text(found->diagnostic->message));
                }
                operation_output = std::move(out);
                return true;
            }
            if (const auto &source = found->source) {
                const auto group = ui_message("message.material-inspector.source");
                MaterialInspectionRow evidence{
                    group, ui_message("ui.MaterialInspectorView.variation_source"),
                    ui_message("ui.MaterialInspectorView.variation_source_row",
                        {source->table_row, source->original_slot, source->selector})};
                evidence.link = MaterialInspectionRow::Link::source_asset;
                evidence.source_asset_id = source->table_asset;
                out.rows.push_back(std::move(evidence));
                if (!source->selector_asset.empty()) {
                    MaterialInspectionRow selection{
                        group, ui_message("ui.MaterialInspectorView.variation_selector"),
                        QString::number(source->selector)};
                    selection.link = MaterialInspectionRow::Link::source_asset;
                    selection.source_asset_id = source->selector_asset;
                    out.rows.push_back(std::move(selection));
                }
            }
            page.kind = Page::instance;
            page.index = *found->material;
        }
        if (page.kind == Page::root) {
            out.title = doc.name;
            out.status = qcodex::desktop::ui_message(
                "message.material-inspector.materials_source_snapshot_inspection", {appearance.materials.size()});
            for (std::size_t n = 0; n < appearance.materials.size(); ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &m = appearance.materials[n];
                MaterialInspectionRow r{qcodex::desktop::ui_message("ui.MaterialInspectorView.document_materials"),
                    text(asset::display_name(m.name.value_or(m.logical_key))),
                    qcodex::desktop::ui_message("message.material-inspector.material_candidates",
                        {n, m.adaptation ? m.adaptation->candidates.size() : 0})};
                r.link = MaterialInspectionRow::Link::material;
                r.target = static_cast<std::uint32_t>(n);
                out.rows.push_back(std::move(r));
            }
        } else if (page.kind == Page::texture) {
            if (page.index >= appearance.images.size()) {
                operation_failure = diagnostics::Failure{"invalid_input",
                    qcodex::localization::message(
                        "message.material-inspector.material_image_reference_is_outside_its_document")};
                return false;
            }
            const auto &image = appearance.images[page.index];
            const auto &d = image.description;
            out.title = text(asset::display_name(d.name.value_or(d.logical_key)));
            row(qcodex::desktop::ui_message("message.material-inspector.image"),
                qcodex::desktop::ui_message("message.material-inspector.native_key"),
                text(d.logical_key));
            out.status = qcodex::desktop::ui_message(
                "message.material-inspector.image_source_metadata_does_not_indicate_gpu_residency");
            row(qcodex::desktop::ui_message("message.material-inspector.image"),
                qcodex::desktop::ui_message("message.material-inspector.dimensions"),
                qcodex::desktop::ui_message(
                    "message.material-inspector.layers", {d.width, d.height, d.depth, d.array_layers}));
            row(qcodex::desktop::ui_message("message.material-inspector.image"),
                qcodex::desktop::ui_message("ui.AudioPane.format"),
                UiText(QStringLiteral("DXGI %1 · ").arg(d.dxgi_format)) + dimension(d.dimension) + " · " +
                    (d.srgb ? UiText("sRGB") : ui_message("ui.common.linear")));
            row(qcodex::desktop::ui_message("message.material-inspector.image"), "Mip", QString::number(d.mip_count));
            row(qcodex::desktop::ui_message("message.material-inspector.image"),
                qcodex::desktop::ui_message("message.material-inspector.source"),
                text(d.source));
            row(qcodex::desktop::ui_message("message.material-inspector.image"), "SHA-256", text(d.source_sha256));
            row(qcodex::desktop::ui_message("message.material-inspector.image"),
                qcodex::desktop::ui_message("message.material-inspector.raw_bytes_read"),
                QString::number(d.native_payload().size()));
            for (const auto &mip : d.native_mips()) {
                row(qcodex::desktop::ui_message("message.material-inspector.native_mip"),
                    QString::number(mip.level),
                    qcodex::desktop::ui_message(
                        "message.material-inspector.bytes", {mip.width, mip.height, mip.depth, mip.bytes.size()}));
            }
            if (image.diagnostic) {
                row(qcodex::desktop::ui_message("message.material-inspector.diagnostics"),
                    text(image.diagnostic->code),
                    text(image.diagnostic->message));
            }
            materials::TextureInspectionRequest inspection;
            inspection.mip = page.mip;
            inspection.mode = static_cast<materials::TextureInspectionMode>(page.mode);
            if (d.dimension == asset::ImageDimension::d3) {
                inspection.slice = page.plane;
                out.image_info[QStringLiteral("slice")] = inspection.slice;
            } else if (d.dimension == asset::ImageDimension::cube || d.dimension == asset::ImageDimension::d2_array) {
                inspection.layer = page.plane;
                out.image_info[QStringLiteral("layer")] = inspection.layer;
            }
            QVariantList modes{ui_message("ui.MaterialInspectorView.raw_rgba"),
                ui_message("ui.MaterialInspectorView.raw_r"),
                ui_message("ui.MaterialInspectorView.raw_g"),
                ui_message("ui.MaterialInspectorView.raw_b"),
                ui_message("ui.MaterialInspectorView.raw_a")};
            if (page.material && *page.material < appearance.materials.size()) {
                const auto &owner = appearance.materials[*page.material];
                const material::InstanceDesc *description = nullptr;
                if (const auto edited = doc.previews.find(*page.material); edited != doc.previews.end()) {
                    description = &edited->second->instance;
                } else if (owner.adaptation && owner.adaptation->selected < owner.adaptation->candidates.size()) {
                    const auto &candidate = owner.adaptation->candidates[owner.adaptation->selected];
                    if (candidate.instance) {
                        description = &*candidate.instance;
                    }
                }
                if (description) {
                    materials::ProgramKey key;
                    std::shared_ptr<const materials::MaterialProgram> program;
                    if (!compiler.select(description->algorithm,
                            description->program,
                            description->params,
                            key,
                            operation_failure) ||
                        !compiler.compose(key, program, operation_failure, stop)) {
                        return false;
                    }
                    const auto binding = description->textures.find(page.binding);
                    const auto slot = std::ranges::find(
                        program->instance_schema.textures, page.binding, &materials::TextureSlot::name);
                    if (binding != description->textures.end() && binding->second.image == page.index &&
                        slot != program->instance_schema.textures.end()) {
                        const auto effective_view = binding->second.view.value_or(slot->view);
                        out.image_info[QStringLiteral("binding")] = program_name(key) + " / " + text(page.binding);
                        out.image_info[QStringLiteral("view")] = view_name(effective_view);
                        const auto sampler = slot->resolve_sampler(binding->second.sampler);
                        const auto address = [](material::Address value) {
                            return QString::fromLatin1(std::array{
                                "clamp", "repeat", "mirror", "border_white"}[static_cast<std::size_t>(value)]);
                        };
                        const auto filter = [](material::Filter value) {
                            return value == material::Filter::linear ? QStringLiteral("linear")
                                                                     : QStringLiteral("nearest");
                        };
                        auto filters = filter(sampler.min_filter);
                        if (sampler.min_filter != sampler.mag_filter || sampler.min_filter != sampler.mip_filter) {
                            filters += " / " + filter(sampler.mag_filter) + " / " + filter(sampler.mip_filter);
                        }
                        out.image_info[QStringLiteral("sampler")] = address(sampler.address_u) + " / " +
                            address(sampler.address_v) + " / " + address(sampler.address_w) + " · " + filters;
                        if (slot->nog_coefficients && effective_view != material::TextureView::srgb &&
                            (effective_view == material::TextureView::linear || !d.srgb)) {
                            const auto parameter = description->params.find(*slot->nog_coefficients);
                            if (parameter != description->params.end()) {
                                const auto *word = std::get_if<std::vector<std::uint32_t>>(&parameter->second);
                                if (word && word->size() == 1) {
                                    inspection.nog_coefficients = word->front();
                                    modes.push_back(ui_message("ui.MaterialInspectorView.nog_normal_xy"));
                                    modes.push_back(ui_message("ui.MaterialInspectorView.nog_ao"));
                                    modes.push_back(ui_message("ui.MaterialInspectorView.nog_gloss"));
                                    out.image_info[QStringLiteral("coefficients")] = text(*slot->nog_coefficients) +
                                        " = 0x" + QString::number(word->front(), 16).rightJustified(8, '0');
                                }
                            }
                        }
                    }
                }
            }
            QVariantList mips;
            for (const auto &mip : d.native_mips()) {
                mips.push_back(QVariant::fromValue(mip.level));
            }
            if (mips.empty()) {
                mips.push_back(QVariant::fromValue(d.selected_mip.value_or(0)));
            }
            out.image_info[QStringLiteral("name")] = out.title;
            out.image_info[QStringLiteral("width")] = d.width;
            out.image_info[QStringLiteral("height")] = d.height;
            out.image_info[QStringLiteral("depth")] = d.depth;
            out.image_info[QStringLiteral("layers")] = d.array_layers;
            out.image_info[QStringLiteral("format")] = d.dxgi_format;
            const auto display_info = image_display_info(d.dxgi_format);
            for (auto it = display_info.constBegin(); it != display_info.constEnd(); ++it) {
                out.image_info.insert(it.key(), it.value());
            }
            out.image_info[QStringLiteral("source")] = text(d.source);
            out.image_info[QStringLiteral("mips")] = mips;
            out.image_info[QStringLiteral("mip")] = page.mip.value_or(d.selected_mip.value_or(0));
            out.image_info[QStringLiteral("mode")] = page.mode;
            out.image_info[QStringLiteral("modes")] = modes;
            materials::TextureInspection pixels;
            diagnostics::Failure image_failure;
            if (!materials::inspect_texture(d, inspection, pixels, image_failure, stop)) {
                if (image_failure.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = image_failure;
                    return false;
                }
                out.image_info[QStringLiteral("error")] = ui_text(image_failure.message);
            } else {
                QImage display(pixels.rgba.data(),
                    static_cast<int>(pixels.width),
                    static_cast<int>(pixels.height),
                    static_cast<qsizetype>(pixels.width) * 4,
                    QImage::Format_RGBA8888);
                QByteArray png;
                QBuffer buffer(&png);
                if (!buffer.open(QIODevice::WriteOnly) || !display.save(&buffer, "PNG")) {
                    operation_failure =
                        diagnostics::Failure{"image_encoding_failed", "Cannot encode inspection display"};
                    return false;
                }
                out.image_url = QStringLiteral("data:image/png;base64,") + QString::fromLatin1(png.toBase64());
            }
        } else if (page.kind == Page::instance) {
            out.instance_material = page.index;
            if (page.index >= appearance.materials.size()) {
                operation_failure = diagnostics::Failure{"invalid_input",
                    qcodex::localization::message("message.material-inspector.material_index_is_outside_its_document")};
                return false;
            }
            const auto &source = appearance.materials[page.index];
            out.title = text(asset::display_name(source.name.value_or(source.logical_key)));
            row(qcodex::desktop::ui_message("message.catalog-controller.material"),
                qcodex::desktop::ui_message("message.material-inspector.native_key"),
                text(source.logical_key));
            row(ui_message("message.material-inspector.source"),
                doc.name + (requested_slot ? QStringLiteral(" / Slot %1").arg(*requested_slot) : QString{}),
                QString::fromStdU16String(doc.source->path.u16string()));
            out.status = qcodex::desktop::ui_message("message.material-inspector.selected_instance_unavailable");
            for (const auto &d : source.diagnostics) {
                row(qcodex::desktop::ui_message("message.material-inspector.source_diagnostics"),
                    text(d.code),
                    text(d.message));
            }
            for (const auto &slot : source.texture_slots) {
                MaterialInspectionRow r{qcodex::desktop::ui_message("message.material-inspector.native_texture_slots"),
                    QString::number(slot.index),
                    slot.image ? qcodex::desktop::ui_message("message.material-inspector.image_2", {*slot.image})
                               : qcodex::desktop::ui_message("message.material-inspector.no_image_reference")};
                r.advanced = true;
                if (slot.diagnostic) {
                    r.value += "\n" + text(slot.diagnostic->code) + ": " + text(slot.diagnostic->message);
                }
                if (slot.image && *slot.image < appearance.images.size()) {
                    r.value += "\n" + text(appearance.images[*slot.image].description.logical_key);
                    r.link = MaterialInspectionRow::Link::texture;
                    r.target = *slot.image;
                }
                out.rows.push_back(std::move(r));
            }
            const material::SupportAssessment *assessment = nullptr;
            if (doc.prepared && page.index < doc.prepared->materials.size()) {
                assessment = &doc.prepared->materials[page.index].support;
            } else if (source.adaptation && source.adaptation->selected < source.adaptation->candidates.size()) {
                assessment = &source.adaptation->candidates[source.adaptation->selected].support;
            }
            if (requested_slot && doc.prepared) {
                const auto mesh = std::ranges::find_if(doc.prepared->meshes, [&](const auto &entry) {
                    return entry.slot == *requested_slot && entry.material == page.index;
                });
                if (mesh != doc.prepared->meshes.end()) {
                    assessment = &mesh->support;
                }
            }
            if (assessment) {
                out.support_level = assessment->checked ? static_cast<int>(assessment->level) : -1;
                row(qcodex::desktop::ui_message("ui.Main.material_preview"),
                    qcodex::desktop::ui_message("message.material-inspector.status"),
                    qcodex::desktop::ui_message(assessment->checked ? std::string("material.support.") +
                                std::string(material::support_level_name(assessment->level))
                                                                    : "material.support.not_checked"));
                for (const auto &issue : assessment->issues) {
                    row(text(issue.stage), text(issue.code) + " / " + text(issue.behavior), text(issue.reason));
                }
            }
            const asset::MaterialResolution *selected = nullptr;
            if (source.adaptation) {
                for (std::size_t n = 0; n < source.adaptation->candidates.size(); ++n) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const auto &c = source.adaptation->candidates[n];
                    const bool chosen = n == source.adaptation->selected;
                    if (chosen) {
                        selected = &c;
                    }
                    UiText value = c.instance ? text(c.instance->algorithm) + " / " + text(c.instance->program)
                                              : qcodex::desktop::ui_message("message.material-inspector.no_instance");
                    value += qcodex::desktop::ui_message("message.material-inspector.source_2",
                        {UiText(c.source_preparation == asset::MaterialSourcePreparation::ready
                                ? qcodex::desktop::ui_message("message.material-inspector.prepared")
                                : c.source_preparation == asset::MaterialSourcePreparation::unavailable
                                ? qcodex::desktop::ui_message("message.material-inspector.unavailable")
                                : qcodex::desktop::ui_message("message.material-inspector.not_requested"))});
                    value += "\nTechnique：" +
                        (c.technique ? QString::number(*c.technique)
                                     : qcodex::desktop::ui_message("message.material-inspector.none"));
                    if (c.diagnostic) {
                        value += "\n" + text(c.diagnostic->code) + ": " + text(c.diagnostic->message);
                    }
                    row(qcodex::desktop::ui_message("ui.NameDictionaryPane.candidates"),
                        QString::number(n) +
                            (chosen ? qcodex::desktop::ui_message("message.material-inspector.selected") : ""),
                        value);
                }
            }
            if (selected) {
                out.status = selected->source_preparation == asset::MaterialSourcePreparation::ready
                    ? qcodex::desktop::ui_message(
                          "message.material-inspector.source_inputs_prepared_mesh_gpu_status_verified_separately")
                    : qcodex::desktop::ui_message("message.material-inspector.source_input_preparation_incomplete");
                if (selected->diagnostic) {
                    row(qcodex::desktop::ui_message("message.material-inspector.selected_source"),
                        text(selected->diagnostic->code),
                        text(selected->diagnostic->message));
                }
            }
            if (selected && selected->instance) {
                const auto preview = doc.previews.find(page.index);
                const auto &desc = preview == doc.previews.end() ? *selected->instance : preview->second->instance;
                if (desc.source_record) {
                    const auto &record = *desc.source_record;
                    row(qcodex::desktop::ui_message("message.material-inspector.source_record"),
                        qcodex::desktop::ui_message("ui.AudioPane.format"),
                        text(record.format) + " / " + QString::number(record.version));
                    row(qcodex::desktop::ui_message("message.material-inspector.source_record"),
                        qcodex::desktop::ui_message("message.material-inspector.identity"),
                        text(record.identity.format.family_id) + " / " + text(record.identity.format.format_version) +
                            " / " + text(record.identity.adapter_revision));
                    row(qcodex::desktop::ui_message("message.material-inspector.source_record"),
                        qcodex::desktop::ui_message("message.material-inspector.read_state"),
                        record.status == material::SourceStatus::validated
                            ? qcodex::desktop::ui_message("message.material-inspector.file_record_verified")
                            : qcodex::desktop::ui_message(
                                  "message.material-inspector.file_record_unavailable", {text(record.reason)}));
                }
                if (desc.matched) {
                    const auto &m = *desc.matched;
                    row(qcodex::desktop::ui_message("message.material-inspector.automatic_identification"),
                        qcodex::desktop::ui_message("message.material-inspector.rule"),
                        text(m.profile) + " / " + text(m.rule_id));
                    row(qcodex::desktop::ui_message("message.material-inspector.automatic_identification"),
                        qcodex::desktop::ui_message("message.material-inspector.status"),
                        m.status == material::MatchStatus::proven
                            ? qcodex::desktop::ui_message("message.material-inspector.verified")
                            : qcodex::desktop::ui_message("message.material-inspector.approximate"));
                    for (const auto &e : m.evidence) {
                        row(qcodex::desktop::ui_message("message.material-inspector.identification_evidence"),
                            qcodex::desktop::ui_message("message.material-inspector.evidence"),
                            text(e));
                    }
                    for (const auto &note : m.notes) {
                        row(qcodex::desktop::ui_message("message.material-inspector.identification_evidence"),
                            qcodex::desktop::ui_message("message.material-inspector.description"),
                            text(note));
                    }
                }
                if (diagnostics::Failure program_result_failure; ![&]() -> bool {
                    qcodex::materials::ProgramKey key;
                    if (!compiler.select(desc.algorithm, desc.program, desc.params, key, program_result_failure)) {
                        return false;
                    }
                    std::shared_ptr<const qcodex::materials::MaterialProgram> composed;
                    if (!compiler.compose(key, composed, program_result_failure, stop)) {
                        return false;
                    }
                    MaterialInspectionRow r{qcodex::desktop::ui_message("ui.Main.material_programs"),
                        qcodex::desktop::ui_message("message.material-inspector.selected_program"),
                        program_name(key)};
                    r.link = MaterialInspectionRow::Link::program;
                    r.program = key;
                    r.advanced = true;
                    out.rows.push_back(std::move(r));
                    std::set<std::string> shown;
                    bool editable_source = selected->source_preparation == asset::MaterialSourcePreparation::ready;
                    if (doc.prepared &&
                        (page.index >= doc.prepared->materials.size() ||
                            !doc.prepared->materials[page.index].source_prepared)) {
                        editable_source = false;
                    }
                    if (editable_source) {
                        qcodex::materials::Instance instance_value;
                        qcodex::materials::InstanceFailure instance_failure;
                        const bool instance = compiler.instantiate(
                            *selected->instance, [&](std::uint32_t i) -> std::optional<material::SceneTextureId> {
                            return i < appearance.images.size() ? std::optional{material::SceneTextureId{i}}
                                                                : std::nullopt;
                        }, instance_value, instance_failure, stop);
                        if (!instance) {
                            if (const auto *failure = std::get_if<diagnostics::Failure>(&instance_failure)) {
                                program_result_failure = *failure;
                                return false;
                            }
                            editable_source = false;
                        }
                    }
                    if (editable_source) {
                        out.editor_material = page.index;
                    }

                    for (const auto &p : composed->description.parameters) {
                        if ((stop).stop_requested()) {
                            program_result_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        shown.insert(p.name);
                        if (p.editable && editable_source) {
                            const auto &baseline = *selected->instance;
                            auto input = baseline.params.find(p.name);
                            auto value = input == baseline.params.end() ? p.default_value : input->second;
                            const auto original = value;
                            if (const auto edited = doc.overrides.find(page.index); edited != doc.overrides.end()) {
                                const auto found = edited->second.find(p.name);
                                if (found != edited->second.end()) {
                                    value = found->second;
                                }
                            }
                            out.editable.push_back({p, std::move(value), original});
                        }
                        const auto it = desc.params.find(p.name);
                        const auto value = it != desc.params.end() ? values(it->second)
                            : p.required
                            ? qcodex::desktop::ui_message("message.material-inspector.required_parameter_missing")
                            : values(p.default_value);
                        UiText suffix = "\n" + text(p.type.hlsl()) + " · " +
                            (it != desc.params.end()
                                    ? qcodex::desktop::ui_message("message.material-inspector.source_value")
                                    : qcodex::desktop::ui_message("message.material-inspector.declared_default")) +
                            " · " +
                            (p.editable ? qcodex::desktop::ui_message(
                                              "message.material-inspector.preview_overrides_allowed")
                                        : qcodex::desktop::ui_message("message.material-inspector.read_only"));
                        row(qcodex::desktop::ui_message("message.material-inspector.effective_parameters"),
                            text(p.label.empty() ? p.name : p.label) + " [" + text(p.name) + "]",
                            value + suffix);
                    }
                    for (const auto &[name, value] : desc.params) {
                        if (!shown.contains(name)) {
                            row(qcodex::desktop::ui_message("message.material-inspector.other_inputs"),
                                text(name),
                                values(value));
                        }
                    }
                    for (const auto &slot : composed->instance_schema.textures) {
                        const auto found = desc.textures.find(slot.name);
                        if (found == desc.textures.end()) {
                            row(qcodex::desktop::ui_message("message.material-inspector.texture_binding"),
                                text(slot.name),
                                slot.required
                                    ? qcodex::desktop::ui_message("message.material-inspector.required_texture_missing")
                                    : qcodex::desktop::ui_message(
                                          "message.material-inspector.unbound_using_declared_fallback"));
                            continue;
                        }
                        const auto &t = found->second;
                        MaterialInspectionRow texture{
                            qcodex::desktop::ui_message("message.material-inspector.texture_binding"),
                            text(slot.name),
                            qcodex::desktop::ui_message(
                                "message.image-upgrade.image", {t.image, view_name(t.view.value_or(slot.view))})};
                        if (t.image < appearance.images.size()) {
                            texture.value += "\n" + text(appearance.images[t.image].description.logical_key);
                            texture.link = MaterialInspectionRow::Link::texture;
                            texture.target = t.image;
                            texture.inspection_material = page.index;
                            texture.inspection_binding = slot.name;
                        } else {
                            texture.value += qcodex::desktop::ui_message(
                                "message.material-inspector.reference_is_outside_the_document_image_range");
                        }
                        out.rows.push_back(std::move(texture));
                    }

                    return true;
                }()) {
                    const auto &issue = program_result_failure;
                    if (issue.kind == diagnostics::FailureKind::cancelled || issue.code == "source_changed") {
                        operation_failure = issue;
                        return false;
                    }
                    row(ui_message("message.material-inspector.program_diagnostics"),
                        ui_message("message.material-inspector.declaration_instance"),
                        ui_text(issue.message));
                }
            }
            if (doc.prepared) {
                for (const auto &mesh : doc.prepared->meshes) {
                    if (mesh.material == page.index) {
                        UiText value = mesh.inputs_prepared
                            ? qcodex::desktop::ui_message("message.material-inspector.mesh_inputs_prepared")
                            : qcodex::desktop::ui_message("message.material-inspector.mesh_input_preparation_failed");
                        if (mesh.instance && mesh.instance->program) {
                            value += qcodex::desktop::ui_message("message.material-inspector.actual_draw_program",
                                {program_name(mesh.instance->program->description.key)});
                        }
                        if (mesh.diagnostic) {
                            value += "\n" + text(mesh.diagnostic->code) + ": " + text(mesh.diagnostic->message);
                        }
                        row(qcodex::desktop::ui_message("message.material-inspector.mesh_inputs"),
                            QStringLiteral("Mesh %1 / Slot %2").arg(mesh.mesh).arg(mesh.slot),
                            value);
                    }
                }
            }
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!doc.verify(operation_failure)) {
            return false;
        }

        std::map<std::uint32_t, QString> thumbnails;
        for (auto &entry : out.rows) {
            if (entry.link == MaterialInspectionRow::Link::texture && entry.target < appearance.images.size()) {
                const auto &description = appearance.images[entry.target].description;
                entry.texture_name = text(asset::display_name(description.name.value_or(description.logical_key)));
            }
            if (entry.link != MaterialInspectionRow::Link::texture || entry.target >= appearance.images.size()) {
                continue;
            }
            auto [cached, inserted] = thumbnails.try_emplace(entry.target);
            if (inserted) {
                materials::TextureInspectionRequest request;
                request.max_edge = 64;
                materials::TextureInspection pixels;
                diagnostics::Failure failure;
                if (materials::inspect_texture(
                        appearance.images[entry.target].description, request, pixels, failure, stop)) {
                    QImage image(pixels.rgba.data(),
                        static_cast<int>(pixels.width),
                        static_cast<int>(pixels.height),
                        static_cast<qsizetype>(pixels.width) * 4,
                        QImage::Format_RGBA8888);
                    QByteArray png;
                    QBuffer buffer(&png);
                    if (buffer.open(QIODevice::WriteOnly) && image.save(&buffer, "PNG")) {
                        cached->second = QStringLiteral("data:image/png;base64,") + QString::fromLatin1(png.toBase64());
                    }
                } else if (failure.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = std::move(failure);
                    return false;
                }
            }
            entry.thumbnail = cached->second;
        }
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::desktop

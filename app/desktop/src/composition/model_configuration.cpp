#include "model_configuration.hpp"
#include "catalog/catalog_controller.hpp"
#include "animation/animation_controller.hpp"
#include "sequence/scene_preview.hpp"
#include "tasks/outcome.hpp"
#include <qcodex/application/preview.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/export/assembly_cast.hpp>
#include <qcodex/export/options.hpp>
#include <qcodex/io/path.hpp>
#include <QFile>
#include <QSaveFile>
#include <QUuid>
#include <numeric>
#include <utility>

namespace qcodex::desktop {
    namespace {
        using Document = composition::ModelDocument;
        std::shared_ptr<const Document> native_document(const PreparedGeometryPreview &value, std::string label) {
            if (value.composition_source) {
                return value.composition_source;
            }
            if (!value.model_source && !value.preview_source) {
                return {};
            }
            auto result = std::make_shared<Document>();
            composition::ModelPart part;
            part.source = value.model_source;
            part.preview = value.preview_source;
            result->identity = part.asset_ref().identity;
            result->selection = composition::NativeModelSource{part.asset_ref().asset_id, part.lod().value_or(0)};
            result->name = std::move(label);
            result->logical_key = part.asset_ref().asset_id;
            result->skeleton = part.skeleton();
            if (result->skeleton) {
                part.bone_map.resize(result->skeleton->bones.size());
                std::iota(part.bone_map.begin(), part.bone_map.end(), 0u);
            }
            result->parts.push_back(std::move(part));
            return result;
        }
        std::vector<asset::AssetRef> references(const Document &document) {
            std::vector<asset::AssetRef> result;
            for (const auto &part : document.parts) {
                result.push_back(part.asset_ref());
            }
            return result;
        }
    }
    ModelConfigurationController::ModelConfigurationController(const catalog::Service &catalog,
        const composition::ICharacters &characters,
        const composition::IWeapons &weapons,
        const preview::Service &previews,
        jobs::Executor &jobs,
        std::shared_ptr<const materials::Compiler> compiler,
        AnimationController &animation,
        QObject *parent)
        : QObject(parent), catalog(catalog), characters(characters), weapons(weapons), previews(previews), jobs(jobs),
          compiler(std::move(compiler)), animation(animation), geometry_document(this) {
        newConfiguration();
        opened = false;
    }
    ModelConfigurationController::~ModelConfigurationController() {
        cancel();
        for (const auto &job : pending) {
            job.cancel();
        }
        for (const auto &job : pending) {
            job.wait();
        }
    }
    void ModelConfigurationController::set_registration(std::optional<source::Registration> value) {
        active = std::move(value);
        emit changed();
    }
    QString ModelConfigurationController::name() const {
        return QString::fromStdString(draft.name);
    }
    QString ModelConfigurationController::file_name() const {
        return path;
    }
    void ModelConfigurationController::setName(const QString &value) {
        const auto text = value.trimmed().toStdString();
        if (text.empty() || text == draft.name) {
            return;
        }
        const bool was_applied = applied();
        draft.name = text;
        ++revision;
        if (was_applied) {
            applied_revision = revision;
        }
        if (assembly.model) {
            auto renamed = std::make_shared<Document>(*assembly.model);
            renamed->name = text;
            assembly.model = renamed;
            prepared.composition_source = renamed;
            prepared.info["name"] = value;
            geometry_document.publish_composition_names({{"name", value}});
        }
        emit changed();
    }
    void ModelConfigurationController::newConfiguration() {
        opened = true;
        cancel();
        draft = {};
        draft.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
        draft.name = "未命名配置";
        bound_registration.reset();
        inputs.clear();
        input_keys.clear();
        assembly = {};
        prepared = {};
        published_part_keys.clear();
        published_nodes.clear();
        hidden_parts.clear();
        unsettled_part.clear();
        geometry_document.publish({});
        selection = -1;
        selected_component = -1;
        path.clear();
        error_text.clear();
        ++revision;
        saved_revision = revision;
        assembled_ready = false;
        emit openRequested();
        emit previewRequested();
        emit changed();
    }
    void ModelConfigurationController::show() {
        opened = true;
        emit openRequested();
        emit changed();
    }
    void ModelConfigurationController::discardChanges() {
        saved_revision = revision;
        emit changed();
    }
    bool ModelConfigurationController::replace_allowed(bool replace) {
        if (replace && modified() && !draft.inputs.empty()) {
            error_text = "当前配置尚未保存，请先保存，或在配置页新建后再创建配置";
            show();
            return false;
        }
        return true;
    }
    bool ModelConfigurationController::accept_context(const source::SourceContext &context) {
        if (!active || active->installation != context ||
            bound_registration && bound_registration->installation != context) {
            error_text = "当前配置与所选模型来自不同来源，请在对应来源中新建或打开配置";
            emit openRequested();
            emit changed();
            return false;
        }
        if (!bound_registration) {
            bound_registration = active;
            draft.registration = active->id;
        }
        return true;
    }
    void ModelConfigurationController::add_asset(
        const source::SourceContext &context, const asset::AssetRef &ref, QString label, bool replace) {
        if (!replace_allowed(replace)) {
            return;
        }
        if (replace) {
            newConfiguration();
        }
        if (!accept_context(context)) {
            return;
        }
        if (draft.inputs.empty()) {
            draft.identity = ref.identity;
        }
        composition::ConfigurationInput input;
        input.label = label.isEmpty() ? ref.native_key.value_or(ref.asset_id) : label.toStdString();
        input.selection = composition::NativeModelSource{ref.asset_id, 0};
        input.references.push_back(ref);
        draft.inputs.push_back(std::move(input));
        inputs.push_back({});
        select_added_input();
    }
    void ModelConfigurationController::addSelected(QObject *object, bool replace) {
        const auto *browser = qobject_cast<CatalogController *>(object);
        if (!browser || !browser->installation() || !browser->selected_reference() ||
            !browser->selected().value("modelAvailable").toBool()) {
            error_text = "请先在资产浏览器中选择模型";
            emit openRequested();
            emit changed();
            return;
        }
        add_asset(*browser->installation(),
            *browser->selected_reference(),
            browser->selected().value("name").toString(),
            replace);
    }
    void ModelConfigurationController::replaceSelected(QObject *object) {
        const auto *browser = qobject_cast<CatalogController *>(object);
        if (selection < 0 || selected_component >= 0 || std::size_t(selection) >= draft.inputs.size() || !browser ||
            !browser->installation() || !browser->selected_reference() ||
            !browser->selected().value("modelAvailable").toBool() || !accept_context(*browser->installation())) {
            return;
        }
        const auto &ref = *browser->selected_reference();
        draft.inputs[selection] = {browser->selected().value("name").toString().toStdString(),
            composition::NativeModelSource{ref.asset_id, 0},
            {ref},
            {}};
        inputs[selection].reset();
        input_keys[selection] = ++next_input_key;
        unsettled_part = selected_part_key();
        edited();
    }
    void ModelConfigurationController::add_composition(
        const QString &registration, const composition::ModelSource &source, bool replace) {
        if (!active || active->id != registration.toStdString()) {
            return;
        }
        if (!replace_allowed(replace)) {
            return;
        }
        if (replace) {
            newConfiguration();
        }
        if (!accept_context(active->installation)) {
            return;
        }
        composition::ConfigurationInput input;
        input.selection = source;
        input.label = std::visit([](const auto &value) -> std::string {
            if constexpr (requires { value.display_name; }) {
                return value.display_name;
            } else if constexpr (requires { value.base; }) {
                return value.base.display_name;
            } else {
                return value.asset_id;
            }
        }, source);
        if (draft.inputs.empty()) {
            draft.identity = active->installation.identity;
        }
        draft.inputs.push_back(std::move(input));
        inputs.push_back({});
        select_added_input();
    }
    void ModelConfigurationController::use_preview(const PreparedGeometryPreview &value, bool replace) {
        if (!active) {
            return;
        }
        if (!replace_allowed(replace)) {
            return;
        }
        const auto document = native_document(value, value.info.value("name").toString().toStdString());
        if (!document) {
            error_text = "当前预览没有可用于模型配置的独立模型来源";
            emit openRequested();
            emit changed();
            return;
        }
        if (replace) {
            newConfiguration();
        }
        if (!accept_context(active->installation)) {
            return;
        }
        if (draft.inputs.empty()) {
            draft.identity = document->identity;
        }
        draft.inputs.push_back({document->name, document->selection, references(*document), {}});
        inputs.push_back(document);
        select_added_input();
    }
    void ModelConfigurationController::select_added_input() {
        input_keys.push_back(++next_input_key);
        selection = static_cast<int>(draft.inputs.size() - 1);
        selected_component = -1;
        unsettled_part = selected_part_key();
        edited();
    }
    void ModelConfigurationController::addCurrentPreview(bool replace) {
        if (model_document) {
            use_preview(model_document->geometry().snapshot(), replace);
        }
    }
    void ModelConfigurationController::edited() {
        opened = true;
        ++revision;
        emit openRequested();
        emit previewRequested();
        rebuild();
    }
    void ModelConfigurationController::cancel() {
        ++epoch;
        task.cancel();
        if (observation) {
            observation->RequestCancel();
        }
        reading = false;
        emit changed();
    }
    void ModelConfigurationController::setDualWield(bool enabled) {
        if (reading || selection < 0 || selected_component >= 0 || std::size_t(selection) >= inputs.size() ||
            !inputs[selection] || !inputs[selection]->dual_wield || *inputs[selection]->dual_wield == enabled) {
            return;
        }
        rebuild({{static_cast<std::size_t>(selection), enabled}});
    }
    void ModelConfigurationController::rebuild(std::optional<std::pair<std::size_t, bool>> dual_wield) {
        if (!dual_wield) {
            assembled_ready = false;
            assembly = {};
        }
        cancel();
        error_text.clear();
        if (draft.inputs.empty() || !bound_registration) {
            prepared = {};
            published_part_keys.clear();
            published_nodes.clear();
            hidden_parts.clear();
            unsettled_part.clear();
            geometry_document.publish({});
            emit changed();
            return;
        }
        struct Result {
            composition::ModelConfiguration config;
            std::vector<std::shared_ptr<const Document>> inputs;
            composition::ConfigurationAssembly assembly;
            PreparedGeometryPreview geometry;
        };
        auto result = std::make_shared<Result>();
        result->config = draft;
        result->inputs = inputs;
        if (dual_wield) {
            const auto [index, enabled] = *dual_wield;
            auto &input = result->config.inputs[index];
            std::get<composition::WeaponConfiguration>(input.selection).dual_wield = enabled;
            input.references.clear();
            result->inputs[index].reset();
        }
        const bool infer_base = path.isEmpty();
        const auto registration = *bound_registration;
        const auto generation = epoch;
        reading = true;
        std::erase_if(pending, [](const auto &job) {
            return job.ready();
        });
        observation = application::Notification::CreateProgress("组装模型配置");
        const auto notice = observation;
        diagnostics::Failure admission;
        if (!jobs.launch(jobs::Lane::resource,
                [this, result, registration, notice, infer_base](std::stop_token stop) -> tasks::Result<void> {
            diagnostics::Failure failure;
            std::vector<std::optional<diagnostics::Failure>> errors(result->inputs.size());
            for (std::size_t n = 0; n < result->inputs.size(); ++n) {
                if (stop.stop_requested()) {
                    return diagnostics::cancellation_failure();
                }
                auto &input = result->config.inputs[n];
                notice->UpdateProgress({"configuration.read", input.label, "models", n, result->inputs.size()});
                if (!result->inputs[n]) {
                    if (const auto *native = std::get_if<composition::NativeModelSource>(&input.selection)) {
                        if (input.references.size() != 1 || input.references.front().asset_id != native->asset_id) {
                            errors[n] = diagnostics::Failure{"source_changed", "模型配置缺少唯一的完整模型引用"};
                            continue;
                        }
                        const auto &ref = input.references.front();
                        catalog::CatalogEntry entry;
                        if (!catalog.asset(registration.installation, ref.asset_id, entry, failure, stop) ||
                            entry.ref != ref) {
                            errors[n] = failure.code.empty()
                                ? diagnostics::Failure{"source_changed", "模型的目录引用已变化"}
                                : failure;
                            continue;
                        }
                        asset::ModelReadOptions options;
                        options.lod = native->lod;
                        options.materials = options.shaders = options.images = true;
                        options.image_options.rgba = options.image_options.tone_map =
                            options.image_options.native_mips = true;
                        options.stream_progress = stream_observer(notice, n, input.label);
                        asset::GeometryPreviewSource source;
                        if (!catalog.geometry_preview(registration.installation, ref, options, source, failure, stop)) {
                            errors[n] = failure;
                            continue;
                        }
                        PreparedGeometryPreview value;
                        std::visit([&](const auto &source_value) {
                            using T = std::decay_t<decltype(source_value)>;
                            if constexpr (std::is_same_v<T, std::shared_ptr<const asset::SourceModel>>) {
                                value.model_source = source_value;
                            } else if constexpr (std::is_same_v<T,
                                                     std::shared_ptr<const asset::SourceGeometryPreview>>) {
                                value.preview_source = source_value;
                            }
                        }, source);
                        result->inputs[n] = native_document(value, input.label);
                    } else {
                        preview::Request request;
                        request.configuration.values = {{"decode_images", true}, {"lod", 0}};
                        preview::Session session;
                        std::optional<composition::ModelSource> first_person;
                        if (input.references.empty()) {
                            const auto *weapon = std::get_if<composition::WeaponSelection>(&input.selection);
                            const auto *configured = std::get_if<composition::WeaponConfiguration>(&input.selection);
                            if ((weapon || (configured && !configured->viewmodel)) &&
                                std::ranges::any_of(result->inputs, [](const auto &model) {
                                return model && model->skeleton && composition::viewmodel_hand_mounts(*model->skeleton);
                            })) {
                                if (weapon) {
                                    first_person = composition::WeaponConfiguration{*weapon, {}, true};
                                } else {
                                    auto candidate = *configured;
                                    candidate.viewmodel = true;
                                    first_person = std::move(candidate);
                                }
                            }
                        }
                        const auto open = [&](const composition::ModelSource &selection) {
                            failure = {};
                            return application::open_composition(previews,
                                characters,
                                weapons,
                                registration.id,
                                registration.installation,
                                selection,
                                request,
                                session,
                                failure,
                                stop,
                                true);
                        };
                        if (first_person && open(*first_person)) {
                            input.selection = std::move(*first_person);
                        } else if ((first_person && failure.code != "first_person_models_unavailable") ||
                            !open(input.selection)) {
                            errors[n] = failure;
                            continue;
                        }
                        const auto snapshot = session.snapshot();
                        if (snapshot) {
                            result->inputs[n] = std::get<std::shared_ptr<const Document>>(snapshot->source);
                        }
                    }
                }
                if (result->inputs[n]) {
                    const auto refs = references(*result->inputs[n]);
                    if (!input.references.empty() && refs != input.references) {
                        result->inputs[n].reset();
                        errors[n] = diagnostics::Failure{"source_changed", "原生组装的完整部件引用已变化"};
                    } else {
                        input.references = refs;
                    }
                }
            }
            if (!composition::assemble_configuration(
                    result->config, result->inputs, result->assembly, failure, stop, infer_base)) {
                return failure;
            }
            for (std::size_t n = 0; n < errors.size(); ++n) {
                if (errors[n]) {
                    result->assembly.placements[n].issue = asset::DataDiagnostic{errors[n]->code, errors[n]->message};
                }
            }
            if (result->assembly.model) {
                if (!prepare_composition_geometry(result->assembly.model, *compiler, result->geometry, failure, stop)) {
                    return failure;
                }
                for (const auto &input : result->config.inputs) {
                    for (const auto &ref : input.references) {
                        catalog::CatalogEntry current;
                        if (!catalog.asset(registration.installation, ref.asset_id, current, failure, stop)) {
                            return failure;
                        }
                        if (current.ref != ref) {
                            return diagnostics::Failure{"source_changed", "组装准备期间的模型引用已变化"};
                        }
                    }
                }
            }
            return {};
        },
                task,
                admission,
                [this, result, generation, notice, dual_wield, dispatch = gui_dispatcher(this)](
                    const jobs::Outcome &outcome) {
            dispatch([this, result, generation, notice, outcome, dual_wield] {
                auto terminal = outcome;
                if (generation == epoch) {
                    reading = false;
                    diagnostics::Failure failure;
                    const bool install = outcome.state == jobs::State::succeeded && result->assembly.model &&
                        result->assembly.model->verify(failure);
                    if (dual_wield && !install && !outcome.failure && failure.code.empty()) {
                        const auto &issue = result->assembly.placements[dual_wield->first].issue;
                        failure = issue ? diagnostics::Failure{issue->code, issue->message}
                                        : diagnostics::Failure{"dual_wield_assembly_failed", "无法完成双持组装"};
                    }
                    if (!dual_wield || install) {
                        inputs = std::move(result->inputs);
                        draft.inputs = std::move(result->config.inputs);
                        assembly = std::move(result->assembly);
                        if (selected_component >= 0 &&
                            (!inputs[selection] ||
                                std::size_t(selected_component) >= inputs[selection]->parts.size() *
                                        (assembly.left_weapons.contains(selection) ? 2 : 1))) {
                            selected_component = -1;
                        }
                    }
                    if (install) {
                        if (dual_wield) {
                            ++revision;
                        }
                        draft.base = assembly.base;
                        prepared = std::move(result->geometry);
                        prepared.info["name"] = name();
                        geometry_document.publish(prepared);
                        publish_part_visibility();
                        assembled_ready = true;
                    } else if (outcome.failure) {
                        error_text = ui_text(outcome.failure->message);
                    } else if (!failure.code.empty()) {
                        error_text = ui_text(failure.message);
                        terminal = task_failure(failure);
                    }
                    const auto settled = std::exchange(unsettled_part, {});
                    emit changed();
                    if (!settled.isEmpty()) {
                        emit partSettled(settled);
                    }
                }
                complete_notification(notice, terminal, {});
            }, [](diagnostics::Failure) {
            });
        })) {
            reading = false;
            error_text = ui_text(admission.message);
            complete_notification(notice, task_failure(admission), error_text);
            unsettled_part.clear();
        } else {
            pending.push_back(task);
            observe_job(notice, task);
            bind_notification_cancel(notice, [this, generation] {
                if (epoch == generation) {
                    cancel();
                }
            });
        }
        emit changed();
    }
    void ModelConfigurationController::select(int row) {
        selectPart(row, -1);
    }
    void ModelConfigurationController::selectPart(int input, int component) {
        if (input < 0 || std::size_t(input) >= inputs.size() || component < -1 ||
            (component >= 0 &&
                (!inputs[input] ||
                    std::size_t(component) >=
                        inputs[input]->parts.size() * (assembly.left_weapons.contains(input) ? 2 : 1)))) {
            return;
        }
        selection = input;
        selected_component = component;
        emit changed();
    }
    QString ModelConfigurationController::part_key(std::size_t input, int component) const {
        auto key = QString::number(input_keys[input]);
        if (component >= 0) {
            key += '/' + QString::number(component);
        }
        return key;
    }
    QString ModelConfigurationController::selected_part_key() const {
        return selection >= 0 && std::size_t(selection) < input_keys.size() ? part_key(selection, selected_component)
                                                                            : QString{};
    }
    bool ModelConfigurationController::part_visible(const std::vector<std::size_t> &indices) const {
        return std::ranges::any_of(indices, [&](std::size_t part) {
            return !hidden_parts.contains(published_part_keys[part]);
        });
    }
    void ModelConfigurationController::publish_part_visibility() {
        published_nodes.clear();
        published_part_keys.assign(prepared.composition_meshes.size(), {});
        QSet<QString> retained;
        for (std::size_t n = 0; n < inputs.size(); ++n) {
            auto &indices = published_nodes[part_key(n)];
            const auto part_count = inputs[n]->parts.size();
            const auto add_parts = [&](std::size_t start, std::size_t offset) {
                for (std::size_t component = 0; component < part_count; ++component) {
                    const auto part = start + component;
                    if (prepared.composition_meshes[part].empty()) {
                        continue;
                    }
                    auto key = part_key(n, static_cast<int>(offset + component));
                    published_part_keys[part] = key;
                    retained.insert(key);
                    indices.push_back(part);
                }
            };
            add_parts(*assembly.placements[n].first_part, 0);
            if (const auto left = assembly.left_weapons.find(n); left != assembly.left_weapons.end()) {
                add_parts(*left->second.first_part, part_count);
            }
        }
        for (std::size_t part = 0; part < published_part_keys.size(); ++part) {
            if (!published_part_keys[part].isEmpty()) {
                published_nodes.insert(published_part_keys[part], {part});
            }
        }
        hidden_parts.intersect(retained);
        update_part_visibility();
    }
    void ModelConfigurationController::update_part_visibility() {
        std::vector<std::size_t> hidden;
        for (std::size_t part = 0; part < published_part_keys.size(); ++part) {
            if (hidden_parts.contains(published_part_keys[part])) {
                hidden.push_back(part);
            }
        }
        geometry_document.set_hidden_composition_parts(hidden);
    }
    void ModelConfigurationController::togglePartVisibility(int input, int component) {
        if (input < 0 || std::size_t(input) >= input_keys.size() || component < -1) {
            return;
        }
        const auto node = published_nodes.constFind(part_key(input, component));
        if (node == published_nodes.cend() || node->empty()) {
            return;
        }
        const bool hide = part_visible(*node);
        for (const auto part : *node) {
            const auto &key = published_part_keys[part];
            if (hide) {
                hidden_parts.insert(key);
            } else {
                hidden_parts.remove(key);
            }
        }
        update_part_visibility();
        emit changed();
    }
    QVariantList ModelConfigurationController::part_tree() const {
        QVariantList rows;
        const auto add_node = [&](QVariantMap row, std::size_t input, int component, const QString &parent_key) {
            const auto key = part_key(input, component);
            const auto published = published_nodes.constFind(key);
            const bool drawable = published != published_nodes.cend() && !published->empty();
            row.insert("key", key);
            row.insert("parentKey", parent_key);
            row.insert("index", static_cast<int>(input));
            row.insert("component", component);
            row.insert("canToggleVisibility", drawable);
            row.insert("drawableVisible", drawable && part_visible(*published));
            rows.push_back(std::move(row));
        };
        for (std::size_t n = 0; n < draft.inputs.size(); ++n) {
            const auto *placement = n < assembly.placements.size() ? &assembly.placements[n] : nullptr;
            const bool pending = placement ? bool(placement->issue) : n != draft.base;
            QVariantMap row{{"name", QString::fromStdString(draft.inputs[n].label)},
                {"base", n == draft.base},
                {"pending", pending},
                {"failed", placement && placement->issue.has_value()}};
            QString parent_key;
            if (placement) {
                row.insert("root", QString::fromStdString(placement->root_name));
                if (placement->issue) {
                    row.insert("issue", QVariant::fromValue(placement->issue->message));
                } else if (placement->parent && placement->parent_bone) {
                    const auto parent = *placement->parent;
                    const auto &document = *inputs[parent];
                    const auto &bone = document.skeleton->bones[*placement->parent_bone];
                    const bool own_part = placement->parent_part && document.parts.size() > 1;
                    parent_key = part_key(parent, own_part ? static_cast<int>(*placement->parent_part) : -1);
                    row.insert("parentName",
                        QString::fromStdString(
                            own_part ? document.parts[*placement->parent_part].name() : draft.inputs[parent].label));
                    row.insert("anchor", QString::fromStdString(bone.name.value_or(bone.identifier)));
                }
            }
            add_node(std::move(row), n, -1, parent_key);
            const bool dual = assembly.left_weapons.contains(n);
            if (!inputs[n] || (inputs[n]->parts.size() < 2 && !dual)) {
                continue;
            }
            const auto &parts = inputs[n]->parts;
            for (std::size_t component_index = 0; component_index < parts.size() * (dual ? 2 : 1); ++component_index) {
                const auto part = component_index % parts.size();
                const auto offset = component_index - part;
                const auto &model = parts[part];
                QString parent_key = part_key(n);
                QVariantMap component{
                    {"name", QString::fromStdString(model.name())}, {"failed", model.placement_error.has_value()}};
                if (dual && !model.mount) {
                    component.insert("name",
                        (offset ? qtTrId("ui.ModelConfiguration.left_hand")
                                : qtTrId("ui.ModelConfiguration.right_hand")) +
                            QStringLiteral(" · ") + QString::fromStdString(model.name()));
                }
                if (const auto &skeleton = model.skeleton();
                    skeleton && skeleton->root_count == 1 && !skeleton->bones.empty()) {
                    const auto &root = skeleton->bones.front();
                    component.insert("root", QString::fromStdString(root.name.value_or(root.identifier)));
                }
                if (model.placement_error) {
                    component.insert("issue", QVariant::fromValue(model.placement_error->message));
                } else if (model.mount) {
                    parent_key = part_key(n, static_cast<int>(offset + model.mount->parent));
                    component.insert("parentName", QString::fromStdString(parts[model.mount->parent].name()));
                    component.insert("anchor", QString::fromStdString(model.mount->anchor));
                }
                add_node(std::move(component), n, static_cast<int>(component_index), parent_key);
            }
        }
        return rows;
    }
    QVariantMap ModelConfigurationController::selected_part() const {
        const auto key = selected_part_key();
        if (key.isEmpty()) {
            return {};
        }
        for (const auto &node : part_tree()) {
            auto row = node.toMap();
            if (row.value("key").toString() != key) {
                continue;
            }
            if (selected_component < 0) {
                const auto input = selected();
                row.insert("parents", input.value("parents"));
                row.insert("chosenParent", input.value("chosenParent"));
                row.insert("anchors", input.value("anchors"));
                row.insert("chosenAnchor", input.value("chosenAnchor"));
                if (inputs[selection] && inputs[selection]->dual_wield) {
                    row.insert("dualWieldAvailable", true);
                    row.insert("dualWield", *inputs[selection]->dual_wield);
                }
            }
            return row;
        }
        return {};
    }
    QVariantList ModelConfigurationController::parts() const {
        QVariantList rows;
        for (std::size_t n = 0; n < draft.inputs.size(); ++n) {
            const auto *placement = n < assembly.placements.size() ? &assembly.placements[n] : nullptr;
            QVariantList components;
            if (n < inputs.size() && inputs[n]) {
                for (const auto &part : inputs[n]->parts) {
                    components.push_back(QString::fromStdString(part.name()));
                }
            }
            QVariantMap row{{"name", QString::fromStdString(draft.inputs[n].label)},
                {"grouped", !std::holds_alternative<composition::NativeModelSource>(draft.inputs[n].selection)},
                {"components", components},
                {"index", int(n)},
                {"base", n == draft.base},
                {"root", placement ? QString::fromStdString(placement->root_name) : QString{}},
                {"rootIdentifier", placement ? QString::fromStdString(placement->root_identifier) : QString{}},
                {"parent", placement && placement->parent ? int(*placement->parent) : -1},
                {"failed", placement && placement->issue.has_value()},
                {"issue", placement && placement->issue ? QVariant::fromValue(placement->issue->message) : QVariant{}},
                {"asset",
                    draft.inputs[n].references.empty()
                        ? QString{}
                        : QString::fromStdString(draft.inputs[n].references.front().asset_id)}};
            rows.push_back(row);
        }
        return rows;
    }
    QVariantMap ModelConfigurationController::selected() const {
        const auto rows = parts();
        if (selection < 0 || selection >= rows.size()) {
            return {};
        }
        auto row = rows[selection].toMap();
        const auto automatic = qcodex::desktop::ui_message("ui.AnimationPanel.automatic_match");
        QVariantList parents{QVariantMap{{"name", automatic}, {"index", -1}}};
        for (std::size_t parent = 0; parent < inputs.size(); ++parent) {
            if (parent != std::size_t(selection) && inputs[parent] && inputs[parent]->skeleton) {
                parents.push_back(QVariantMap{
                    {"name", QString::number(parent + 1) + " · " + QString::fromStdString(draft.inputs[parent].label)},
                    {"index", int(parent)}});
            }
        }
        row["parents"] = parents;
        const auto &input = draft.inputs[selection];
        row["chosenParent"] = input.parent ? int(*input.parent) : -1;
        row["chosenAnchor"] = QString::fromStdString(input.parent_anchor.value_or(""));
        QVariantList anchors{QVariantMap{{"name", automatic}, {"id", QString{}}}};
        if (input.parent && inputs[*input.parent] && inputs[*input.parent]->skeleton) {
            const auto &bones = inputs[*input.parent]->skeleton->bones;
            std::map<std::string, std::size_t> counts;
            for (const auto &bone : bones) {
                ++counts[bone.identifier];
            }
            for (const auto &bone : bones) {
                if (!bone.identifier.empty() && counts[bone.identifier] == 1) {
                    anchors.push_back(QVariantMap{{"name", QString::fromStdString(bone.name.value_or(bone.identifier))},
                        {"id", QString::fromStdString(bone.identifier)}});
                }
            }
        }
        row["anchors"] = anchors;
        return row;
    }
    std::vector<sequence::Object> ModelConfigurationController::sequence_objects() const {
        std::vector<sequence::Object> result;
        if (!assembled_ready || !assembly.model) {
            return result;
        }
        const auto object_id = [this](std::size_t index) {
            return std::uint64_t{0x100000000} - input_keys[index];
        };
        result.reserve(inputs.size() + assembly.left_weapons.size());
        for (std::size_t index = 0; index < inputs.size(); ++index) {
            const auto &input = draft.inputs[index];
            const auto append = [&](const composition::ConfigurationPlacement &placement, bool left) {
                sequence::Object object;
                object.id = object_id(index) + (left ? 0x100000000ull : 0);
                object.label =
                    QStringLiteral("%1 · %2").arg(index + 1).arg(QString::fromStdString(input.label)).toStdString();
                object.source = input.selection;
                if (placement.parent && placement.parent_bone) {
                    const auto parent = *placement.parent;
                    const auto bone = *placement.parent_bone;
                    const auto &model = *inputs[parent];
                    if (!left && inputs[index]->dual_wield) {
                        if (const auto mounts = composition::viewmodel_hand_mounts(*model.skeleton)) {
                            for (std::size_t hand = 0; hand < inputs[index]->dual_wield_animations.size(); ++hand) {
                                const auto &animations = inputs[index]->dual_wield_animations[hand];
                                if (!animations.package_key.empty()) {
                                    object.hand_animation_bindings.push_back({animations,
                                        object_id(parent),
                                        model.skeleton->bones[mounts->left_branch].identifier,
                                        hand == 0,
                                        *inputs[index]->dual_wield});
                                }
                            }
                        }
                    }
                    const auto scope = std::ranges::find_if(model.scopes, [bone](const auto &item) {
                        return std::ranges::count(item.bones, bone) == 1;
                    });
                    object.mount = sequence::Mount{object_id(parent),
                        scope == model.scopes.end() ? "model" : scope->id,
                        model.skeleton->bones[bone].identifier,
                        placement.root_identifier};
                }
                if (assembly.left_weapons.contains(index)) {
                    object.label += left ? " · 左手" : " · 右手";
                }
                result.push_back(std::move(object));
            };
            append(assembly.placements[index], false);
            if (const auto left = assembly.left_weapons.find(index); left != assembly.left_weapons.end()) {
                append(left->second, true);
            }
        }
        return result;
    }
    QVariantList ModelConfigurationController::scopes() const {
        QVariantList result{QStringLiteral("全部模型")};
        for (const auto &input : draft.inputs) {
            result.push_back(QString::number(result.size()) + " · " + QString::fromStdString(input.label));
        }
        return result;
    }
    int ModelConfigurationController::animation_scope() const {
        return draft.animation_scope ? static_cast<int>(*draft.animation_scope) + 1 : 0;
    }
    void ModelConfigurationController::removeSelected() {
        if (selection < 0 || selected_component >= 0 || std::size_t(selection) >= draft.inputs.size()) {
            return;
        }
        const auto erased = std::size_t(selection);
        draft.inputs.erase(draft.inputs.begin() + selection);
        inputs.erase(inputs.begin() + selection);
        input_keys.erase(input_keys.begin() + selection);
        if (draft.base == erased) {
            draft.base = 0;
        } else if (draft.base > erased) {
            --draft.base;
        }
        for (auto &input : draft.inputs) {
            if (input.parent == erased) {
                input.parent.reset();
                input.parent_anchor.reset();
            } else if (input.parent && *input.parent > erased) {
                --*input.parent;
            }
        }
        if (draft.animation_scope == erased) {
            draft.animation_scope.reset();
        } else if (draft.animation_scope && *draft.animation_scope > erased) {
            --*draft.animation_scope;
        }
        selection = draft.inputs.empty() ? -1 : static_cast<int>(std::min(erased, draft.inputs.size() - 1));
        edited();
    }
    void ModelConfigurationController::setBase() {
        if (selection >= 0 && selected_component < 0 && std::size_t(selection) < draft.inputs.size()) {
            draft.base = std::size_t(selection);
            draft.inputs[draft.base].parent.reset();
            draft.inputs[draft.base].parent_anchor.reset();
            edited();
        }
    }
    void ModelConfigurationController::setParent(int value) {
        if (selection >= 0 && selected_component < 0 && std::size_t(selection) < draft.inputs.size() &&
            (value == -1 || value >= 0 && std::size_t(value) < draft.inputs.size() && value != selection)) {
            auto &input = draft.inputs[selection];
            input.parent = value < 0 ? std::nullopt : std::optional(std::size_t(value));
            input.parent_anchor.reset();
            unsettled_part = selected_part_key();
            edited();
        }
    }
    void ModelConfigurationController::setAnchor(const QString &value) {
        if (selection < 0 || selected_component >= 0 || std::size_t(selection) >= draft.inputs.size()) {
            return;
        }
        auto &input = draft.inputs[selection];
        if (!input.parent || !inputs[*input.parent] || !inputs[*input.parent]->skeleton) {
            return;
        }
        const auto identifier = value.toStdString();
        if (!identifier.empty() &&
            std::ranges::count(inputs[*input.parent]->skeleton->bones, identifier, &asset::Bone::identifier) != 1) {
            return;
        }
        input.parent_anchor = identifier.empty() ? std::nullopt : std::optional(identifier);
        unsettled_part = selected_part_key();
        edited();
    }
    void ModelConfigurationController::setAnimationScope(int index) {
        if (index >= 0 && std::size_t(index) <= draft.inputs.size()) {
            draft.animation_scope = index ? std::optional(std::size_t(index - 1)) : std::nullopt;
            ++revision;
            emit changed();
        }
    }
    void ModelConfigurationController::setPlaybackMode(int index) {
        if (index >= 0 && index < 3) {
            draft.playback_mode = static_cast<asset::AnimPlaybackMode>(index);
            ++revision;
            emit changed();
        }
    }
    void ModelConfigurationController::retry() {
        for (std::size_t n = 0; n < assembly.placements.size(); ++n) {
            if (assembly.placements[n].issue) {
                inputs[n].reset();
            }
        }
        rebuild();
    }
    void ModelConfigurationController::useForAnimation() {
        if (!ready() || busy() || !assembly.model) {
            return;
        }
        diagnostics::Failure failure;
        if (!assembly.model->verify(failure)) {
            error_text = ui_text(failure.message);
            assembled_ready = false;
            emit changed();
            return;
        }
        animation.use_configuration(assembly.model, prepared, draft.animation_scope, draft.playback_mode);
        applied_revision = revision;
        emit animationRequested();
        emit changed();
    }
    bool ModelConfigurationController::can_export_parts() const {
        return !reading && !exporting_parts && bound_registration && !inputs.empty() &&
            std::ranges::all_of(inputs, [](const auto &input) {
                return input && !input->parts.empty();
            });
    }
    bool ModelConfigurationController::exportConfiguration(const QUrl &url, bool merged) {
        if (!can_export_parts() || (merged && !assembly.model) || !url.isLocalFile()) {
            return false;
        }
        diagnostics::Failure failure;
        std::filesystem::path folder;
        if (!io::decode_path(url.toLocalFile().toUtf8().toStdString(), folder, failure)) {
            error_text = ui_text(failure.message);
            emit changed();
            return false;
        }
        auto document = assembly.model;
        if (!document) {
            // Independent export is also available when all inputs loaded but mounts are unresolved.
            auto detached = std::make_shared<Document>();
            detached->name = draft.name;
            for (const auto &input : inputs) {
                detached->selection_leases.insert(detached->selection_leases.end(),
                    input->selection_leases.begin(), input->selection_leases.end());
                for (auto part : input->parts) {
                    part.mount.reset();
                    detached->parts.push_back(std::move(part));
                }
            }
            document = std::move(detached);
        }
        const auto installation = bound_registration->installation;
        const auto mode = merged ? exporting::AssemblyCastMode::merged : exporting::AssemblyCastMode::parts;
        const auto quality = highest_texture_quality ? exporting::ImageQuality::highest : exporting::ImageQuality::local_highest;
        const auto notice = application::Notification::CreateProgress("导出模型配置");
        auto output = std::make_shared<std::filesystem::path>();
        jobs::TaskHandle export_task;
        error_text.clear();
        if (!jobs.launch(jobs::Lane::resource,
                [this, document, installation, folder, mode, quality, output](std::stop_token stop) -> tasks::Result<void> {
                    diagnostics::Failure failure;
                    if (!exporting::export_assembly_cast(catalog, installation, *document, folder, mode, quality,
                            *output, failure, stop)) {
                        return failure;
                    }
                    return {};
                },
                export_task, failure,
                [this, notice, output, dispatch = gui_dispatcher(this)](const jobs::Outcome &outcome) {
                    dispatch([this, notice, output, outcome] {
                        exporting_parts = false;
                        if (outcome.failure && outcome.state != jobs::State::cancelled) {
                            error_text = ui_text(outcome.failure->message);
                        }
                        complete_notification(notice, outcome, QString::fromStdWString(output->wstring()));
                        emit changed();
                    }, [](diagnostics::Failure) {});
                })) {
            error_text = ui_text(failure.message);
            complete_notification(notice, task_failure(failure), error_text);
            emit changed();
            return false;
        }
        exporting_parts = true;
        std::erase_if(pending, [](const auto &job) { return job.ready(); });
        pending.push_back(export_task);
        observe_job(notice, export_task);
        bind_notification_cancel(notice, [export_task] { export_task.cancel(); });
        emit changed();
        return true;
    }
    bool ModelConfigurationController::saveFile(const QUrl &url) {
        std::string bytes;
        diagnostics::Failure failure;
        if (busy() || !url.isLocalFile() || !composition::encode_configuration(draft, bytes, failure)) {
            error_text = failure.code.empty() ? UiText("请选择本地配置文件，并等待读取结束") : ui_text(failure.message);
            emit changed();
            return false;
        }
        QSaveFile file(url.toLocalFile());
        if (!file.open(QIODevice::WriteOnly) ||
            file.write(bytes.data(), qint64(bytes.size())) != qint64(bytes.size()) || !file.commit()) {
            error_text = file.errorString();
            emit changed();
            return false;
        }
        path = url.toLocalFile();
        saved_revision = revision;
        error_text.clear();
        emit changed();
        return true;
    }
    bool ModelConfigurationController::openFile(const QUrl &url) {
        QFile file(url.toLocalFile());
        if (!active || !url.isLocalFile() || !file.open(QIODevice::ReadOnly) || file.size() > 32 * 1024 * 1024) {
            error_text = "无法读取模型配置文件，请先选择对应的游戏来源";
            emit changed();
            return false;
        }
        const auto bytes = file.readAll();
        composition::ModelConfiguration value;
        diagnostics::Failure failure;
        if (!composition::decode_configuration(
                std::string_view(bytes.constData(), std::size_t(bytes.size())), value, failure)) {
            error_text = ui_text(failure.message);
            emit changed();
            return false;
        }
        if (value.registration != active->id) {
            error_text = "请先切换到配置保存时使用的游戏来源";
            emit changed();
            return false;
        }
        cancel();
        draft = std::move(value);
        opened = true;
        bound_registration = active;
        inputs.assign(draft.inputs.size(), {});
        input_keys.resize(inputs.size());
        for (auto &key : input_keys) {
            key = ++next_input_key;
        }
        hidden_parts.clear();
        unsettled_part.clear();
        assembly = {};
        selection = inputs.empty() ? -1 : 0;
        selected_component = -1;
        path = url.toLocalFile();
        ++revision;
        saved_revision = revision;
        emit openRequested();
        emit previewRequested();
        rebuild();
        return true;
    }
}

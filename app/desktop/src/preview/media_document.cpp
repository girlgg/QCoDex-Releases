#include <qcodex/application/preview.hpp>
#include <qcodex/serialization/json.hpp>
#include "tasks/outcome.hpp"
#include <qcodex/asset/display_name.hpp>
#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include <qcodex/measurement/scope.hpp>
#include "media_document.hpp"
#include <utility>
#include "installation_identity.hpp"
#include "sequence/scene_preview.hpp"
#include "tasks/transfer_tasks.hpp"
#include <qcodex/preview/media_previewer.hpp>
#include <qcodex/preview/window_previewer.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/diagnostics/cancellation.hpp>

namespace qcodex::desktop {
    namespace {
        QString label(std::string_view value) {
            return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
        }
        QString label(const char *value) {
            return QString::fromUtf8(value);
        }
        QString label(const std::string &value) {
            return QString::fromStdString(value);
        }
        UiText error_message(const jobs::Outcome &outcome) {
            return task_error(
                outcome, qcodex::desktop::ui_message("message.audio-controller.operation_did_not_complete"));
        }
        void finish_read(const std::shared_ptr<application::Notification> &observation,
            const jobs::Outcome &outcome,
            bool current,
            const UiText &error,
            bool await_frame = false) {
            if (current && outcome.state == jobs::State::succeeded && !error.isEmpty()) {
                complete_notification(
                    observation, task_failure(diagnostics::Failure{"preview_publish_failed", error.value()}), error);
            } else if (current && outcome.state == jobs::State::succeeded && await_frame) {
                observation->UpdateProgress(
                    {"render.waiting", qcodex::localization::message("ui.Loading.viewport_wait"), {}});
            } else {
                complete_notification(observation,
                    outcome,
                    !current && outcome.state == jobs::State::succeeded
                        ? qcodex::desktop::ui_message("message.catalog-controller.result_expired_it_was_not_published")
                        : QString{});
            }
        }
        std::string factory(MediaDocument::Kind kind) {
            switch (kind) {
            case MediaDocument::Kind::model:
                return "builtin.preview.model";
            case MediaDocument::Kind::material:
                return "builtin.preview.material";
            case MediaDocument::Kind::image:
                return "builtin.preview.image";
            case MediaDocument::Kind::map:
                return "builtin.preview.scene";
            case MediaDocument::Kind::shape:
                return "builtin.preview.shape";
            }
            diagnostics::fatal("Unknown media panel");
        }
        bool image_updates_allowed(const preview::Configuration &config, bool &allowed, diagnostics::Failure &failure) {
            if (!config.values.is_object()) {
                failure = {"invalid_preview", "Invalid JSON field: object"};
                return false;
            }
            const auto &values = config.values.get_object();
            const auto mip = values.find("mip"), decode = values.find("decode_images");
            if (decode != values.end() && !decode->second.is_boolean()) {
                failure = {"invalid_preview", "Invalid JSON field: decode_images"};
                return false;
            }
            const bool enabled = decode == values.end() || decode->second.get_boolean();
            allowed = enabled &&
                (mip == values.end() || mip->second.is_null() ||
                    serialization::equal_values(mip->second, glz::generic_sorted_u64(0)));
            return true;
        }
    } // namespace
    MediaDocument::MediaDocument(Kind kind,
        const catalog::Service &service,
        const preview::Service &previews,
        PreviewPreferences &preferences,
        jobs::Executor &jobs,
        std::shared_ptr<ImageStore> images,
        std::shared_ptr<const materials::Compiler> materials,
        QObject *parent)
        : QObject(parent), previews(previews), kind(kind), service(service), jobs(jobs), images(std::move(images)),
          loader(previews, jobs, this), parameters(previews, preferences, this), materials(std::move(materials)),
          geometry_document(this), material_document(this->materials, jobs, service, previews, geometry_document, this),
          geometry_names(previews,
              jobs,
              this,
              [this](std::shared_ptr<const PreviewNames> value, UiText error) {
                  if (closing) {
                      return;
                  }
                  geometry_names_error = std::move(error);
                  if (value) {
                      if (diagnostics::Failure published_failure;
                          !geometry_document.publish_names(std::move(value), published_failure)) {
                          geometry_names_error = ui_text(published_failure.message);
                      }
                  }
                  emit changed();
              }),
          image_names(previews, jobs, this, [this](std::shared_ptr<const PreviewNames> value, UiText error) {
              if (closing) {
                  return;
              }
              image_names_error = std::move(error);
              if (value && !value->sources.empty()) {
                  image_names_view = std::move(value);
                  image_description[QStringLiteral("name")] = image_names_view->sources[0].name;
                  is_selected[QStringLiteral("name")] = image_names_view->sources[0].name;
                  for (const auto *key : {"internalName", "chineseName", "englishName"}) {
                      const auto text = image_names_view->sources[0].display_names.value(key);
                      image_description[key] = text;
                      is_selected[key] = text;
                  }
              }
              emit changed();
          }) {
        connect(&material_document, &MaterialInspector::changed, this, [this] {
            if (retained_image) {
                is_selected.insert(QStringLiteral("name"), material_document.title());
                emit changed();
            }
        });
        geometry_updates = std::make_unique<NotificationUpdates>(this, [this](const auto &ids) {
            if (geometry_observation && std::ranges::find(ids, geometry_observation->Snapshot().id) != ids.end()) {
                emit changed();
            }
        });
        connect(&geometry_document, &GeometryPreview::changed, this, [this] {
            geometry_names_error.clear();
            if (!this->installation) {
                return;
            }
            if (auto source = geometry_document.composition_source()) {
                geometry_names.set_origin(*this->installation, std::move(source));
            } else if (auto source = geometry_document.model_source()) {
                geometry_names.set_origin(*this->installation, std::move(source));
            } else if (auto source = geometry_document.scene_source()) {
                geometry_names.set_origin(*this->installation, std::move(source));
            } else if (auto source = geometry_document.preview_source()) {
                geometry_names.set_origin(*this->installation, std::move(source));
            } else {
                geometry_names.clear();
            }
            material_document.publish_geometry(geometry_document, this->installation);
        });
        connect(&geometry_document, &GeometryPreview::materialsChanged, this, [this] {
            material_document.publish_geometry(geometry_document, this->installation);
        });
        connect(&geometry_document, &GeometryPreview::imagesChanged, this, [this] {
            material_document.publish_geometry(geometry_document, this->installation, true);
        });
        connect(&geometry_document, &GeometryPreview::infoChanged, this, [this] {
            if (composition_selection && !composition_labels.isEmpty()) {
                geometry_document.publish_composition_names(composition_labels);
            }
            const auto info = geometry_document.info();
            for (const auto *key : {"name", "internalName", "chineseName", "englishName"}) {
                if (info.contains(key)) {
                    is_selected[key] = info.value(key);
                }
            }
            emit changed();
        });
        connect(&geometry_document, &GeometryPreview::namesChanged, this, [this] {
            material_document.publish_names(0, geometry_document.name_view());
        });
    }
    MediaDocument::~MediaDocument() {
        closing = true;
        if (geometry_observation) {
            geometry_observation->Cancelled();
        }
        geometry_names.shutdown();
        image_names.shutdown();
        ++text_epoch;
        ++image_epoch;
        ++geometry_epoch;
        loader.shutdown();
        for (const auto &task : this->tasks) {
            task.cancel();
        }
        for (const auto &task : this->tasks) {
            task.wait();
        }
    }
    void MediaDocument::open(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        QVariantMap summary,
        const preview::Configuration &configuration,
        int max_edge,
        bool fields,
        bool shaders,
        std::string_view previewer) {
        geometry_document.setProperty("qcodexDiagnosticTask", QString::fromStdString(measurement::correlation().task));
        if (closing) {
            return;
        }
        if (kind == Kind::material && !fields && selected_ref && *selected_ref == ref && this->installation &&
            same_preview_installation(*this->installation, installation)) {
            emit openRequested();
            return;
        }
        if (retained_image || retained_material || composition_selection || !this->installation || !selected_ref ||
            *selected_ref != ref || !same_preview_installation(*this->installation, installation)) {
            close_document(true);
        }
        this->installation = installation;
        selected_ref = ref;
        is_selected = std::move(summary);
        parameters.set_origin(this->installation, selected_ref);
        const auto id = previewer.empty() ? factory(this->kind) : std::string(previewer);
        if (diagnostics::Failure failure; !parameters.configure(id, configuration, failure)) {
            text_error_text = ui_text(failure.message);
            emit changed();
        } else if (fields) {
            readMaterial(shaders);
        } else {
            readConfiguredPreview(max_edge);
        }
        emit openRequested();
        emit changed();
    }
    void MediaDocument::open_composition(
        std::string registration, const source::SourceContext &installation, composition::ModelSource selection) {
        if (closing || this->kind != Kind::model) {
            return;
        }
        {
            if (diagnostics::Failure checked_input_failure;
                !composition::validate_source(selection, checked_input_failure)) {
                geometry_error_text = ui_text(checked_input_failure.message);
                emit changed();
                return;
            }
        };
        close_document(true);
        this->installation = installation;
        composition_registration = std::move(registration);
        composition_selection = std::move(selection);
        std::visit([this](const auto &value) {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, composition::CharacterSelection>) {
                selected_ref = value.root;
                is_selected = {{"name", label(asset::display_name(value.display_name))},
                    {"type", qcodex::desktop::ui_message("ui.AssemblyPane.full_character")},
                    {"modelAvailable", true}};
            } else if constexpr (std::is_same_v<T, composition::WeaponSelection>) {
                selected_ref = value.root;
                is_selected = {{"name", label(asset::display_name(value.display_name))},
                    {"type", qcodex::desktop::ui_message("message.media-document.weapon_composition")},
                    {"modelAvailable", true}};
            } else if constexpr (std::is_same_v<T, composition::WeaponConfiguration>) {
                selected_ref = value.base.root;
                is_selected = {{"name", label(asset::display_name(value.base.display_name))},
                    {"type", qcodex::desktop::ui_message("message.media-document.weapon_composition")},
                    {"modelAvailable", true}};
            }
        }, *composition_selection);
        if (selected_ref) {
            is_selected["assetId"] = label(selected_ref->asset_id);
        }
        read_composition(1024);
        emit openRequested();
        emit changed();

        return;
    }
    QVariantMap MediaDocument::geometry_progress() const {
        return notification_progress(geometry_observation);
    }
    void MediaDocument::read_composition(int edge) {
        if (closing || !this->installation || !composition_selection || !characters || !weapons) {
            return;
        }

        geometry_max_edge = edge;
        if (geometry_observation) {
            geometry_observation->RequestCancel();
        }
        geometry_task.cancel();
        composition_task.cancel();
        reap();
        const auto epoch = ++geometry_epoch;
        const auto installation = *this->installation;
        auto selection = *composition_selection;
        const auto registration = composition_registration;
        auto config = parameters.configuration("builtin.preview.model");
        if (config.values.empty()) {
            qcodex::preview::MediaPreviewer read_1_input_value;
            if (diagnostics::Failure read_1_input_failure;
                !preview::MediaPreviewer::open("builtin.preview.model", read_1_input_value, read_1_input_failure)) {
                is_reading_geometry = false;
                geometry_error_text = ui_text(read_1_input_failure.message);
                emit changed();
                return;
            }
            auto read_1 = std::move(read_1_input_value);
            qcodex::preview::Configuration read_2_input_value;
            if (diagnostics::Failure read_2_input_failure;
                !std::move(read_1).validate_settings({}, read_2_input_value, read_2_input_failure)) {
                is_reading_geometry = false;
                geometry_error_text = ui_text(read_2_input_failure.message);
                emit changed();
                return;
            }
            auto read_2 = std::move(read_2_input_value);
            config = std::move(read_2);
        }
        config.values["decode_images"] = true;
        if (auto *character = std::get_if<composition::CharacterSelection>(&selection)) {
            if (parameters.available()) {
                std::uint32_t lod = 0;
                if (!config.values.is_object() || !config.values.contains("lod") ||
                    !serialization::read_integer_value(config.values.at("lod"), lod)) {
                    is_reading_geometry = false;
                    geometry_error_text = ui_text(localization::Text("Invalid JSON field: lod"));
                    emit changed();
                    return;
                }
                character->lod = lod;
            } else {
                config.values["lod"] = character->lod;
            }
        } else {
            config.values["lod"] = 0;
        }
        struct Result {
            PreparedGeometryPreview geometry;
            std::shared_ptr<const preview::Snapshot> snapshot;
        };
        auto result = std::make_shared<Result>();
        is_reading_geometry = true;
        geometry_error_text.clear();
        auto observation = create_preview_notification(
            (qcodex::desktop::ui_message("message.media-document.read_and_assemble_complete_model")).value());
        geometry_observation = observation;

        qcodex::jobs::TaskHandle scheduled_task_value;
        if (diagnostics::Failure task_input_failure; !this->jobs.launch(jobs::Lane::resource,
                [this, installation, selection, registration, config, edge, result, observation](
                    std::stop_token stop) -> tasks::Result<void> {
            preview::Request request;
            request.configuration = config;

            request.max_edge = std::uint32_t(edge);
            const auto progress = [observation](const composition::RosterProgress &value) {
                application::NotificationProgress step{
                    value.phase, value.message, "parts", value.completed, value.total};
                observation->UpdateStep({"composition.parts", qcodex::localization::message("ui.Loading.parts"), step});
                observation->UpdateProgress(std::move(step));
            };
            preview::Session adopted;
            diagnostics::Failure adopted_failure;
            if (!application::open_composition(this->previews,
                    *characters,
                    *weapons,
                    registration,
                    installation,
                    selection,
                    std::move(request),
                    adopted,
                    adopted_failure,
                    stop,
                    true,
                    progress,
                    [observation](const asset::StreamProgress &value) {
                observe_stream(observation, 0, value.current, value);
                application::NotificationProgress step{
                    "read.images", value.current, "bytes", value.completed, value.total};
                observation->UpdateStep({"read.images", qcodex::localization::message("ui.Loading.images"), step});
                observation->UpdateProgress(std::move(step));
            })) {
                return adopted_failure;
            }
            result->snapshot = adopted.snapshot();
            if (!result->snapshot) {
                return diagnostics::Failure{"invalid_preview", "An adopted composition has no source snapshot"};
            }
            const auto document = std::get<std::shared_ptr<const composition::ModelDocument>>(result->snapshot->source);
            observation->SetStage(qcodex::localization::message(
                "message.media-document.prepare_complete_model_geometry_materials_and_textures"));
            qcodex::desktop::PreparedGeometryPreview read_7;
            diagnostics::Failure read_7_failure;
            if (!prepare_composition_geometry(document, *this->materials, read_7, read_7_failure, stop, progress)) {
                return read_7_failure;
            }
            result->geometry = std::move(read_7);
            if (diagnostics::Failure validation_failure; !document->verify(validation_failure)) {
                return validation_failure;
            }
            for (const auto &part : document->parts) {
                catalog::CatalogEntry read_8;
                diagnostics::Failure read_8_failure;
                if (!this->service.asset(installation, part.asset_ref().asset_id, read_8, read_8_failure, stop)) {
                    return read_8_failure;
                }
                if (std::move(read_8).ref != part.asset_ref()) {
                    return diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.media-document.assembly_part_reference_changed")};
                }
            }

            return {};
        },
                scheduled_task_value,
                task_input_failure,
                [this, result, epoch, config, observation, dispatch = gui_dispatcher(this)](
                    const jobs::Outcome &outcome) {
            dispatch([this, result, epoch, config, observation, outcome] {
                auto terminal = outcome;
                if (epoch == geometry_epoch && !closing) {
                    is_reading_geometry = false;
                    if (outcome.state == jobs::State::succeeded) {
                        diagnostics::Failure failure;
                        bool automatic_images = false;
                        diagnostics::Failure verified_failure;
                        const bool verified = result->geometry.composition_source->verify(verified_failure);
                        bool ready = bool(verified);
                        if (!ready) {
                            failure = verified_failure;
                        }
                        if (ready) {
                            ready = image_updates_allowed(config, automatic_images, failure);
                        }
                        if (ready) {
                            parameters.set_origin(
                                this->installation, result->geometry.composition_source->parts.front().asset_ref());
                            ready = parameters.configure("builtin.preview.model", config, failure);
                        }
                        if (!ready) {
                            terminal = task_failure(failure);
                            geometry_error_text = ui_text(failure.message);
                        } else {
                            composition_snapshot = result->snapshot;
                            geometry_document.set_loading_notification(observation);
                            geometry_document.publish(std::move(result->geometry));
                            geometry_document.log_preparation();
                            material_document.configure_image_updates(0, automatic_images);
                        }

                    } else if (outcome.state != jobs::State::cancelled) {
                        geometry_error_text = error_message(outcome);
                    }
                }
                finish_read(observation, terminal, epoch == geometry_epoch, geometry_error_text, true);
                emit changed();
            }, [](diagnostics::Failure) {
            });
        })) {
            const auto &e = task_input_failure;
            is_reading_geometry = false;
            geometry_error_text = ui_text(e.message);
            complete_notification(observation, task_failure(e), geometry_error_text);
            emit changed();
            return;
        }
        auto task = std::move(scheduled_task_value);
        composition_task = task;
        this->tasks.push_back(task);
        observe_job(observation, task);
        bind_notification_cancel(observation, [this, task, epoch] {
            task.cancel();
            if (epoch == geometry_epoch) {
                cancelGeometry();
            }
        });

        emit changed();

        return;
    }
    void MediaDocument::open_material_image(const MediaDocument &origin, int row) {
        if (kind != Kind::image || closing) {
            return;
        }
        close_document(true);
        retained_image = true;
        installation = origin.installation;
        is_selected = {{QStringLiteral("imageAvailable"), true},
            {QStringLiteral("name"), origin.is_selected.value(QStringLiteral("name"))}};
        material_document.open_image_snapshot(origin.material_document, row);
        emit changed();
        emit openRequested();
    }
    void MediaDocument::open_material_slot(const MediaDocument &origin, int slot) {
        if (kind != Kind::material || closing || !origin.geometry_document.receipt()) {
            return;
        }
        if (slot >= 0 && !origin.geometry_document.contains_material_slot(static_cast<std::uint32_t>(slot))) {
            return;
        }
        if (!retained_material) {
            closeDocument();
        }
        retained_material = true;
        installation = origin.installation;
        is_selected = origin.is_selected;
        is_selected.insert(QStringLiteral("name"),
            origin.is_selected.value(QStringLiteral("name")).toString() + QStringLiteral(" · %1").arg(slot));
        if (material_document.open_snapshot(origin.material_document, slot)) {
            ++text_epoch;
            ++geometry_epoch;
        }
        emit changed();
        emit openRequested();
    }
    void MediaDocument::clear_contents(bool keep_display) {
        if (!keep_display) {
            material_document.reset_document();
            geometry_document.publish({});
            image_names_view.reset();
            image_description.clear();
            displayed_image_url.clear();
            if (this->kind == Kind::image) {
                this->images->clear();
            }
        }
        geometry_names.clear();
        image_names.clear();
        geometry_document.set_loading_notification({});
        text_preview.reset();
        is_text_loaded = false;
        text_error_text.clear();
        image_error_text.clear();
        geometry_error_text.clear();
        geometry_names_error.clear();
        image_names_error.clear();
    }
    void MediaDocument::closeDocument() {
        close_document(false);
    }
    void MediaDocument::close_document(bool keep_display) {
        if (keep_display && retained_image) {
            displayed_image_url = image_url();
            image_description = image_info();
        }
        ++text_epoch;
        ++image_epoch;
        ++geometry_epoch;
        for (const auto &o : {text_observation, image_observation, geometry_observation}) {
            if (o) {
                o->RequestCancel();
            }
        }
        text_task.cancel();
        image_task.close();
        material_task.close();
        geometry_task.close();
        composition_task.cancel();
        is_reading = is_reading_image = is_reading_geometry = false;
        retained_material = retained_image = false;
        composition_selection.reset();
        composition_labels.clear();
        composition_snapshot.reset();
        composition_registration.clear();
        if (keep_display) {
            material_document.cancelPreparation();
            material_document.cancelImageUpgrade();
            material_document.cancelGeometryImageUpgrade();
        }
        clear_contents(keep_display);
        this->installation.reset();
        selected_ref.reset();
        is_selected.clear();
        parameters.set_origin({}, {});
        if (!keep_display) {
            emit changed();
        }
    }
    void MediaDocument::suspend() {
        closing = true;
        cancelText();
        cancelImage();
        cancelGeometry();
        geometry_names.cancel();
        image_names.cancel();
        material_document.suspend();
    }
    void MediaDocument::resume() {
        closing = false;
        refreshNames();
    }
    void MediaDocument::refreshRosterNames(const composition::Characters &roster) {
        if (!composition_selection) {
            return;
        }
        const auto *selected = std::get_if<composition::CharacterSelection>(&*composition_selection);
        if (!selected || !selected->root) {
            return;
        }
        for (const auto &character : roster.characters) {
            if (character.asset != *selected->root) {
                continue;
            }
            for (const auto &skin : character.skins) {
                if (skin.identity != selected->skin_identity) {
                    continue;
                }
                const auto title = [&](std::string_view language) {
                    return QString::fromStdString(
                        asset::preferred_display_name(character.names,
                            character.display_name.value_or(character.codename.value_or(character.identity)),
                            language) +
                        " · " + asset::preferred_display_name(skin.names, skin.name.value_or(skin.identity), language));
                };
                const auto internal = QString::fromStdString(
                    (character.names.internal_name.empty() ? character.codename.value_or(character.identity)
                                                           : character.names.internal_name) +
                    " · " +
                    (skin.names.internal_name.empty() ? skin.name.value_or(skin.identity) : skin.names.internal_name));
                composition_labels = {{"name", internal},
                    {"internalName", internal},
                    {"chineseName", title("zh")},
                    {"englishName", title("en")}};
                geometry_document.publish_composition_names(composition_labels);
                for (auto it = composition_labels.cbegin(); it != composition_labels.cend(); ++it) {
                    is_selected[it.key()] = it.value();
                }
                emit changed();
                return;
            }
        }
    }
    void MediaDocument::refreshRosterNames(const composition::Weapons &roster) {
        if (!composition_selection) {
            return;
        }
        const auto *selected = std::get_if<composition::WeaponSelection>(&*composition_selection);
        if (const auto *configuration = std::get_if<composition::WeaponConfiguration>(&*composition_selection)) {
            selected = &configuration->base;
        }
        if (!selected || !selected->root) {
            return;
        }
        for (const auto &weapon : roster.weapons) {
            if (weapon.asset != *selected->root) {
                continue;
            }
            const composition::WeaponAppearance *appearance = nullptr;
            const auto find = [&](const auto &value) {
                if (value.preview && value.preview->blueprint_identity == selected->blueprint_identity) {
                    appearance = &value;
                }
            };
            if (weapon.default_appearance) {
                find(*weapon.default_appearance);
            }
            for (const auto &value : weapon.default_variants) {
                find(value);
            }
            for (const auto &value : weapon.blueprints) {
                find(value);
            }
            const auto title = [&](std::string_view language) {
                auto text =
                    asset::preferred_display_name(weapon.names, weapon.display_name.value_or(weapon.family), language);
                if (appearance && appearance->name) {
                    text += " · " + localization::render(*appearance->name, language);
                }
                return QString::fromStdString(text);
            };
            auto internal = weapon.names.internal_name.empty() ? weapon.family : weapon.names.internal_name;
            if (appearance) {
                internal += " · " + appearance->selection;
            }
            composition_labels = {{"name", QString::fromStdString(internal)},
                {"internalName", QString::fromStdString(internal)},
                {"chineseName", title("zh")},
                {"englishName", title("en")}};
            geometry_document.publish_composition_names(composition_labels);
            for (auto it = composition_labels.cbegin(); it != composition_labels.cend(); ++it) {
                is_selected[it.key()] = it.value();
            }
            emit changed();
            return;
        }
    }
    void MediaDocument::refreshNames() {
        if (closing) {
            return;
        }
        geometry_names.refresh();
        image_names.refresh();
        material_document.refreshNames();
    }
    void MediaDocument::cancelText() {
        if (!is_reading) {
            return;
        }
        if (text_observation) {
            text_observation->RequestCancel();
        }
        ++text_epoch;
        text_task.cancel();
        material_task.cancel();
        is_reading = false;
        text_error_text = qcodex::desktop::ui_message("message.catalog-controller.content_reading_cancelled");
        emit changed();
    }
    void MediaDocument::readConfiguredPreview(int edge) {
        if (closing || !this->installation) {
            return;
        }
        if (composition_selection) {
            read_composition(edge);
            return;
        }
        if (!parameters.valid() || !selected_ref) {
            return;
        }
        if (!surface_set() && parameters.previewer_id() != factory(this->kind)) {
            text_error_text =
                qcodex::desktop::ui_message("message.media-document.open_this_preview_mode_in_the_asset_browser");
            emit changed();
            return;
        }
        const auto config = parameters.configuration();
        const auto *fields = config.values.get_if<glz::generic_sorted_u64::object_t>();
        const auto integer_option = [&](std::string_view key, int &output) {
            if (!fields) {
                return false;
            }
            const auto found = fields->find(key);
            return found != fields->end() && serialization::read_integer_value(found->second, output);
        };
        switch (this->kind) {
        case Kind::model: {
            int lod = 0;
            if (!integer_option("lod", lod)) {
                text_error_text = ui_text(localization::Text("Invalid JSON field: lod"));
                emit changed();
                return;
            }
            readModel(lod, edge);
            break;
        }
        case Kind::material: {
            readMaterialPreview(edge);
            break;
        }
        case Kind::image: {
            if (!fields || !fields->contains("mip")) {
                text_error_text = ui_text(localization::Text("Invalid JSON field: mip"));
                emit changed();
                return;
            }
            int mip = -1;
            if (!fields->at("mip").is_null() && !integer_option("mip", mip)) {
                text_error_text = ui_text(localization::Text("Invalid JSON field: mip"));
                emit changed();
                return;
            }
            readImage(mip, edge);
            break;
        }
        case Kind::map: {
            readScene(edge);
            break;
        }
        case Kind::shape: {
            read_geometry(false, 0, 0);
            break;
        }
        }

        return;
    }
    template<class T>
    std::shared_ptr<const MediaDocument::TextPreview> MediaDocument::prepare_text(
        std::shared_ptr<const T> source, QString value) const {
        auto view = std::make_shared<TextPreview>();
        view->lease = source->lease;
        view->source = std::move(source);
        view->value = std::move(value);
        return view;
    }
    void MediaDocument::readMaterial(bool shaders) {
        read_material(shaders, false);
    }
    void MediaDocument::readMaterialPreview(int maxEdge) {
        if (retained_material) {
            material_document.reload();
            return;
        }
        read_material(true, true, maxEdge);
    }
    void MediaDocument::read_material(bool shaders, bool images, int maxEdge) {
        if (closing || !this->installation || !selected_ref ||
            !is_selected.value(QStringLiteral("materialAvailable")).toBool()) {
            return;
        }

        reap();
        text_task.cancel();
        material_task.cancel();
        if (text_observation) {
            text_observation->RequestCancel();
        }
        const auto epoch = ++text_epoch;
        const auto installation = *this->installation;
        const auto ref = *selected_ref;
        is_reading = true;
        text_error_text.clear();
        auto observation =
            create_preview_notification((qcodex::desktop::ui_message("message.media-document.read_material",
                                             {label(ref.native_key.value_or(ref.asset_id))}))
                    .value());
        text_observation = observation;
        const auto progress = stream_observer(observation, 0, ref.native_key.value_or(ref.asset_id));
        auto configuration = parameters.configuration("builtin.preview.material");
        configuration.values["decode_images"] = images;
        bool automatic_images = false;
        diagnostics::Failure failure;
        if (images && !image_updates_allowed(configuration, automatic_images, failure)) {
            is_reading = false;
            text_error_text = ui_text(failure.message);
            complete_notification(observation, task_failure(failure), text_error_text);
            emit changed();
            return;
        }
        auto completion = [this, epoch, images, installation, automatic_images, observation](
                              tasks::Result<std::shared_ptr<const TextPreview>> value) {
            const auto outcome = value ? jobs::Outcome{jobs::State::succeeded, {}} : task_failure(value.error());
            auto result = value ? std::optional(std::move(value).value()) : std::nullopt;
            auto terminal = outcome;
            if (epoch == text_epoch) {
                is_reading = false;
                if (outcome.state == jobs::State::succeeded && *result) {
                    if (diagnostics::Failure verified_failure; !(*result)->lease->verify(verified_failure)) {
                        const auto &e = verified_failure;
                        terminal = task_failure(e);
                        text_error_text = ui_text(e.message);
                    } else {
                        auto view = std::move(*result);
                        auto source = std::static_pointer_cast<const asset::SourceMaterial>(view->source);
                        material_document.publish_material(std::move(source), installation, images);
                        material_document.configure_image_updates(1, automatic_images);
                        text_preview = std::move(view);
                        is_text_loaded = true;
                    }

                } else if (outcome.state != jobs::State::cancelled) {
                    text_error_text = error_message(outcome);
                }
            }
            finish_read(observation, terminal, epoch == text_epoch, text_error_text);
            emit changed();
        };
        if (images) {
            preview::Request request;
            request.origin = preview::AssetOrigin{ref};
            request.previewer_id = "builtin.preview.material";
            request.configuration = configuration;
            if (automatic_images) {
                request.configuration.values["mip"] = nullptr;
            }
            request.max_edge = static_cast<std::uint32_t>(maxEdge);

            PreviewLoad read_2_input_value;
            if (diagnostics::Failure read_2_input_failure;
                !loader.submit<std::shared_ptr<const TextPreview>>(installation,
                    std::move(request),
                    observation,
                    [this, observation](const PreviewInput &input,
                        std::shared_ptr<const TextPreview> &output,
                        diagnostics::Failure &failure,
                        std::stop_token stop) -> bool {
                observation->SetStage(
                    qcodex::localization::message("message.media-document.preparing_material_inspection_text"));

                auto source = std::get<std::shared_ptr<const asset::SourceMaterial>>(input.source);
                preview::StructuredWindow window;
                glz::generic_sorted_u64 document;
                if (const auto error = glz::read<serialization::JsonReadOptions{}>(document, source->inspection_json);
                    error) {
                    failure =
                        diagnostics::Failure{"invalid_preview", glz::format_error(error, source->inspection_json)};
                    return false;
                }
                window.value = std::move(document);
                window.total_bytes = source->inspection_json.size();
                qcodex::preview::WindowPreviewer read_1;
                if (!preview::WindowPreviewer::open("builtin.preview.structured", read_1, failure)) {
                    return false;
                }
                qcodex::preview::TextPresentation read_2;
                if (!read_1.prepare(window, read_2, failure)) {
                    return false;
                }
                auto value = label(std::move(read_2).body);
                if ((stop).stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }

                output = prepare_text(std::move(source), std::move(value));
                return true;
            },
                    completion,
                    read_2_input_value,
                    read_2_input_failure,
                    material_task)) {
                const auto &e = read_2_input_failure;
                is_reading = false;
                text_error_text = ui_text(e.message);
                complete_notification(observation, task_failure(e), text_error_text);
                emit changed();
                return;
            }
            auto read_2 = std::move(read_2_input_value);
            material_task = std::move(read_2);
            observe_job(observation, material_task.task());
            bind_notification_cancel(observation, [this, epoch, task = material_task] {
                task.cancel();
                if (epoch == text_epoch) {
                    cancelText();
                }
            });
        } else {
            const auto task = this->jobs.launch(jobs::Lane::resource,
                "background",
                [this, installation, ref, shaders, images, observation, progress](
                    jobs::TaskContext &context) -> tasks::Result<std::shared_ptr<const TextPreview>> {
                const auto stop = context.stop_token();
                observation->SetStage(qcodex::localization::message("message.media-document.reading_material"));
                asset::MaterialReadOptions options;
                options.stream_progress = progress;
                options.shaders = shaders;
                options.images = images;

                qcodex::preview::MediaPreviewer factory;
                if (diagnostics::Failure factory_failure; !preview::MediaPreviewer::open(
                        "builtin.preview.material", factory, factory_failure, {1, {{"decode_images", images}}})) {
                    return factory_failure;
                }
                asset::MaterialReadOptions read_1;
                if (diagnostics::Failure read_1_failure;
                    !factory.material_options(read_1, read_1_failure, std::move(options))) {
                    return read_1_failure;
                }
                options = std::move(read_1);
                std::shared_ptr<const asset::SourceMaterial> read_2;
                if (diagnostics::Failure read_2_failure;
                    !this->service.material_shared(installation, ref, read_2, read_2_failure, options, stop)) {
                    return read_2_failure;
                }
                std::remove_cvref_t<decltype(std::move(read_2))> source;
                if (diagnostics::Failure source_failure; !factory.prepare(std::move(read_2), source, source_failure)) {
                    return source_failure;
                }
                preview::StructuredWindow window;
                glz::generic_sorted_u64 read_3;
                if (const auto error = glz::read<serialization::JsonReadOptions{}>(read_3, source->inspection_json);
                    error) {
                    return diagnostics::Failure{"invalid_preview", glz::format_error(error, source->inspection_json)};
                }
                window.value = std::move(read_3);
                window.total_bytes = source->inspection_json.size();
                qcodex::preview::WindowPreviewer read_4;
                if (diagnostics::Failure read_4_failure;
                    !preview::WindowPreviewer::open("builtin.preview.structured", read_4, read_4_failure)) {
                    return read_4_failure;
                }
                qcodex::preview::TextPresentation read_5;
                if (diagnostics::Failure read_5_failure; !std::move(read_4).prepare(window, read_5, read_5_failure)) {
                    return read_5_failure;
                }
                auto value = label(std::move(read_5).body);
                if ((stop).stop_requested()) {
                    return diagnostics::cancellation_failure();
                }

                return prepare_text(std::move(source), std::move(value));
            });
            consume_gui(task, this, completion);
            text_task = task.view();
            this->tasks.push_back(text_task);
            observe_job(observation, text_task);
            bind_notification_cancel(observation, [this, epoch, task = text_task] {
                task.cancel();
                if (epoch == text_epoch) {
                    cancelText();
                }
            });
        }

        emit changed();

        return;
    }
    void MediaDocument::retryGeometry() {
        readConfiguredPreview(geometry_max_edge);
    }
    void MediaDocument::cancelGeometry() {
        const bool reading_source = is_reading_geometry;
        if (!reading_source && (!geometry_observation || !geometry_observation->Snapshot().active())) {
            return;
        }
        if (geometry_observation) {
            geometry_observation->RequestCancel();
        }
        ++geometry_epoch;
        geometry_task.cancel();
        composition_task.cancel();
        if (!reading_source) {
            geometry_document.cancel_loading();
            geometry_observation->Cancelled();
        }
        is_reading_geometry = false;
        geometry_error_text = qcodex::desktop::ui_message("message.media-document.geometry_reading_cancelled");
        emit changed();
    }
    void MediaDocument::readModel(int lod, int maxEdge) {
        if (!this->installation || !selected_ref || lod < 0 ||
            !is_selected.value(QStringLiteral("modelAvailable")).toBool()) {
            return;
        }
        if (parameters.previewer_id() == "builtin.preview.model") {
            parameters.setText(QStringLiteral("lod"), QString::number(lod));
        }
        if (composition_selection) {
            read_composition(maxEdge);
            return;
        }
        read_geometry(false, lod, maxEdge);
    }
    void MediaDocument::readScene(int maxEdge) {
        if (closing) {
            return;
        }
        if (!this->installation || !selected_ref) {
            geometry_error_text = ui_text(localization::Text("Map preview has no selected source or AssetRef"));
            emit changed();
            return;
        }
        read_geometry(true, 0, maxEdge);
    }
    QVariantList MediaDocument::shape_choices() const {
        QVariantList choices;
        if (const auto source = geometry_document.preview_source(); kind == Kind::shape && source) {
            const bool surface_choices = surface_set();
            if (surface_choices) {
                choices.push_back(ui_message("ui.RenderWorkspace.all_surfaces"));
            }
            for (const auto &partition : source->scene.partitions) {
                choices.push_back(surface_choices
                        ? QVariant(ui_text(partition.label))
                        : QVariant(QString::fromStdString(localization::render(partition.label))));
            }
        }
        return choices;
    }

    void MediaDocument::selectShape(int index) {
        if (kind != Kind::shape || is_reading_geometry || index < 0 || index == selected_shape) {
            return;
        }
        std::optional<std::uint32_t> surface;
        if (!surface_set() || index > 0) {
            surface = static_cast<std::uint32_t>(index - (surface_set() ? 1 : 0));
        }
        if (geometry_document.show_surface(surface)) {
            selected_shape = index;
            emit changed();
        }
    }

    void MediaDocument::read_geometry(bool scene, int lod, int max_edge) {
        if (closing) {
            return;
        }

        geometry_max_edge = max_edge;
        reap();
        geometry_task.cancel();
        if (geometry_observation) {
            geometry_observation->RequestCancel();
        }
        const auto epoch = ++geometry_epoch;
        const auto installation = *this->installation;
        const auto ref = *selected_ref;
        is_reading_geometry = true;
        geometry_error_text.clear();
        const bool shape = kind == Kind::shape;
        const bool mesh_set = surface_set();
        const auto display_name = is_selected.value(QStringLiteral("name")).toString();
        auto observation = create_preview_notification(
            (qcodex::desktop::ui_message(mesh_set ? "message.media-document.read_surface_set"
                     : shape                      ? "message.media-document.read_shape"
                     : scene                      ? "message.media-document.read_map"
                                                  : "message.media-document.read_model",
                 {display_name.isEmpty() ? label(ref.native_key.value_or(ref.asset_id)) : display_name}))
                .value());
        geometry_observation = observation;
        preview::Request request;
        request.origin = preview::AssetOrigin{ref};
        request.previewer_id = mesh_set ? "builtin.preview.surface_set"
            : shape                     ? "builtin.preview.shape"
            : scene                     ? "builtin.preview.scene"
                                        : "builtin.preview.model";
        request.configuration = parameters.configuration(request.previewer_id);
        request.max_edge = static_cast<std::uint32_t>(max_edge);
        if (!shape) {
            request.configuration.values["decode_images"] = true;
        }
        if (!shape && !scene) {
            request.configuration.values["lod"] = lod;
        }
        bool images_allowed = false;
        if (diagnostics::Failure failure;
            !shape && !image_updates_allowed(request.configuration, images_allowed, failure)) {
            is_reading_geometry = false;
            geometry_error_text = ui_text(failure.message);
            complete_notification(observation, task_failure(failure), geometry_error_text);
            emit changed();
            return;
        }
        const bool automatic_images = images_allowed;
        if (images_allowed) {
            request.configuration.values["mip"] = nullptr;
        }
        if (scene) {
            auto &map_mips = request.configuration.values["map_material_mips"];
            if (map_mips.is_null()) {
                map_mips = true;
            }
        }

        PreviewLoad submitted_load;
        if (diagnostics::Failure read_1_input_failure;
            !loader.submit<std::shared_ptr<PreparedGeometryPreview>>(installation,
                std::move(request),
                observation,
                [compiler = materials, observation, shape, mesh_set](const PreviewInput &input,
                    std::shared_ptr<PreparedGeometryPreview> &output,
                    diagnostics::Failure &failure,
                    std::stop_token stop) -> bool {
            auto prepared = std::make_shared<PreparedGeometryPreview>();
            observation->SetStage(
                qcodex::localization::message("message.media-document.preparing_geometry_and_materials"));

            if (!std::visit([&](const auto &source) -> bool {
                using T = typename std::decay_t<decltype(source)>::element_type;
                if constexpr (std::is_same_v<T, const asset::SourceGeometryPreview>) {
                    return GeometryPreview::prepare(source, *compiler, *prepared, failure, stop, mesh_set);
                } else if constexpr (std::is_same_v<T, const asset::SourceModel> ||
                    std::is_same_v<T, const asset::SourceScene>) {
                    return GeometryPreview::prepare(source, *compiler, *prepared, failure, stop);
                }
                failure = diagnostics::Failure{"invalid_preview", "Geometry request returned another media kind"};
                return false;
            }, input.source)) {
                return false;
            }

            if (shape) {
                prepared->info[QStringLiteral("kind")] = QStringLiteral("shape");
            }
            output = std::move(prepared);
            return true;
        },
                [this, epoch, scene, shape, mesh_set, ref, automatic_images, observation](
                    tasks::Result<std::shared_ptr<PreparedGeometryPreview>> value) {
            const auto outcome = value ? jobs::Outcome{jobs::State::succeeded, {}} : task_failure(value.error());
            auto prepared = value ? std::move(value).value() : nullptr;
            auto terminal = outcome;
            if (epoch == geometry_epoch) {
                is_reading_geometry = false;
                if (outcome.state == jobs::State::succeeded && prepared->source) {
                    diagnostics::Failure verified_failure;
                    const bool verified = prepared->source->lease->verify(verified_failure);
                    if (!verified) {
                        const auto &e = verified_failure;
                        terminal = task_failure(e);
                        geometry_error_text = ui_text(e.message);
                    } else {
                        geometry_document.setProperty(
                            "qcodexDiagnosticTask", QString::number(geometry_task.task().id()));
                        geometry_document.set_loading_notification(observation);
                        if (shape) {
                            selected_shape = 0;
                            geometry_document.publish(
                                std::move(*prepared), {}, mesh_set ? std::nullopt : std::optional<std::uint32_t>{0});
                        } else {
                            geometry_document.publish(std::move(*prepared));
                            geometry_document.log_preparation();
                        }
                        material_document.configure_image_updates(0, automatic_images);
                    }

                } else if (outcome.state != jobs::State::cancelled) {
                    geometry_error_text = error_message(outcome);
                }
                if (scene && !geometry_error_text.isEmpty()) {
                    geometry_error_text += ui_text(localization::Text(" [map AssetRef=") + ref.asset_id +
                        ", source=" + ref.source_id + ", key=" + ref.native_key.value_or(ref.asset_id) + "]");
                }
            }
            finish_read(observation, terminal, epoch == geometry_epoch, geometry_error_text, true);
            emit changed();
        },
                submitted_load,
                read_1_input_failure,
                geometry_task)) {
            const auto &e = read_1_input_failure;
            is_reading_geometry = false;
            geometry_error_text = ui_text(e.message);
            complete_notification(observation, task_failure(e), geometry_error_text);
            emit changed();
            return;
        }
        geometry_task = std::move(submitted_load);
        observe_job(observation, geometry_task.task());
        bind_notification_cancel(observation, [this, epoch, task = geometry_task] {
            task.cancel();
            if (epoch == geometry_epoch) {
                cancelGeometry();
            }
        });

        emit changed();

        return;
    }
    void MediaDocument::cancelImage() {
        if (!is_reading_image) {
            return;
        }
        if (image_observation) {
            image_observation->RequestCancel();
        }
        ++image_epoch;
        image_task.cancel();
        is_reading_image = false;
        image_error_text = qcodex::desktop::ui_message("message.media-document.image_reading_cancelled");
        emit changed();
    }
    void MediaDocument::readImage(int mip, int maxEdge) {
        if (retained_image) {
            material_document.inspectImage(mip < 0 ? material_document.image_info().value("mip").toInt() : mip,
                material_document.image_info().value("mode").toInt());
            return;
        }
        if (closing || !this->installation || !selected_ref ||
            !is_selected.value(QStringLiteral("imageAvailable")).toBool()) {
            return;
        }

        if (parameters.previewer_id() == "builtin.preview.image") {
            parameters.setText(QStringLiteral("mip"), mip < 0 ? QString{} : QString::number(mip));
        }
        reap();
        image_task.cancel();
        if (image_observation) {
            image_observation->RequestCancel();
        }
        const auto epoch = ++image_epoch;
        const auto installation = *this->installation;
        const auto ref = *selected_ref;
        struct Prepared {
            std::shared_ptr<const asset::SourceImage> source;
            QImage image;
        };
        is_reading_image = true;
        image_error_text.clear();
        auto observation = create_preview_notification((qcodex::desktop::ui_message("message.media-document.read_image",
                                                            {label(ref.native_key.value_or(ref.asset_id))}))
                .value());
        image_observation = observation;
        preview::Request request;
        request.origin = preview::AssetOrigin{ref};
        request.previewer_id = "builtin.preview.image";
        request.configuration = parameters.configuration(request.previewer_id);
        request.configuration.values["decode_images"] = true;
        request.max_edge = static_cast<std::uint32_t>(maxEdge);

        request.configuration.values["mip"] =
            mip >= 0 ? glz::generic_sorted_u64(std::int64_t(mip)) : glz::generic_sorted_u64{};
        const auto plane_option = [&](std::string_view key) -> std::optional<std::uint32_t> {
            const auto &values = request.configuration.values.get_object();
            const auto found = values.find(key);
            std::uint32_t index = 0;
            if (found != values.end() && serialization::read_integer_value(found->second, index)) {
                return index;
            }
            return std::nullopt;
        };
        const auto layer = plane_option("layer").value_or(0);
        const auto slice = plane_option("slice");

        PreviewLoad submitted_load;
        if (diagnostics::Failure read_1_input_failure; !loader.submit<Prepared>(installation,
                std::move(request),
                observation,
                [observation](const PreviewInput &input,
                    Prepared &output,
                    diagnostics::Failure &failure,
                    std::stop_token stop) -> bool {
            Prepared prepared;
            observation->SetStage(qcodex::localization::message("message.media-document.preparing_image_display"));

            prepared.source = std::get<std::shared_ptr<const asset::SourceImage>>(input.source);
            const auto &data = prepared.source->image;
            if (data.diagnostic) {
                if (data.diagnostic->code == "not_requested") {
                    prepared.image = {};
                    output = std::move(prepared);
                    return true;
                }
                failure = diagnostics::Failure{data.diagnostic->code, data.diagnostic->message};
                return false;
            }
            QImage pixels(data.rgba.data(),
                static_cast<int>(data.pixel_width),
                static_cast<int>(data.pixel_height),
                static_cast<qsizetype>(data.pixel_width) * 4,
                QImage::Format_RGBA8888);
            if (pixels.isNull()) {
                failure = diagnostics::Failure{"invalid_image",
                    qcodex::localization::message("message.media-document.decoded_image_cannot_be_presented")};
                return false;
            }
            prepared.image = pixels.copy();
            if ((stop).stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }

            output = std::move(prepared);
            return true;
        },
                [this, epoch, observation, installation, layer, slice](tasks::Result<Prepared> value) {
            const auto outcome = value ? jobs::Outcome{jobs::State::succeeded, {}} : task_failure(value.error());
            auto prepared = value ? std::move(value).value() : Prepared{};
            auto terminal = outcome;
            if (epoch == image_epoch) {
                is_reading_image = false;
                if (outcome.state == jobs::State::succeeded && prepared.source) {
                    diagnostics::Failure verified_failure;
                    const bool verified = prepared.source->lease->verify(verified_failure);
                    if (!verified) {
                        const auto &e = verified_failure;
                        terminal = task_failure(e);
                        image_error_text = ui_text(e.message);
                    } else {
                        const auto &data = prepared.source->image;
                        if (prepared.image.isNull()) {
                            this->images->clear();
                            displayed_image_url.clear();
                        } else {
                            displayed_image_url = this->images->publish(std::move(prepared.image));
                        }
                        image_description = {{QStringLiteral("name"), is_selected.value(QStringLiteral("name"))},
                            {QStringLiteral("width"), data.width},
                            {QStringLiteral("height"), data.height},
                            {QStringLiteral("depth"), data.depth},
                            {QStringLiteral("layers"), data.array_layers},
                            {QStringLiteral("mips"), data.mip_count},
                            {QStringLiteral("mip"),
                                data.selected_mip ? QVariant::fromValue(*data.selected_mip) : QVariant{}},
                            {QStringLiteral("pixelsAvailable"), !data.rgba.empty()},
                            {QStringLiteral("format"), data.dxgi_format},
                            {QStringLiteral("srgb"), data.srgb},
                            {QStringLiteral("mipSelectable"), data.mip_selectable},
                            {QStringLiteral("source"), label(data.source)}};
                        if (data.dimension == asset::ImageDimension::cube ||
                            data.dimension == asset::ImageDimension::d2_array) {
                            image_description.insert(QStringLiteral("layer"), layer);
                            image_description.insert(QStringLiteral("view"),
                                ui_message(data.dimension == asset::ImageDimension::cube
                                        ? "message.media-document.cube_face_index"
                                        : "message.media-document.array_layer_index",
                                    {layer}));
                        } else if (data.dimension == asset::ImageDimension::d3) {
                            const auto depth =
                                (std::max)(1u, data.depth >> (std::min)(31u, data.selected_mip.value_or(0)));
                            const auto index = slice.value_or(depth / 2);
                            image_description.insert(QStringLiteral("slice"), index);
                            image_description.insert(QStringLiteral("view"),
                                ui_message("message.media-document.volume_slice_index", {index}));
                        }
                        for (const auto info = image_display_info(data.dxgi_format); const auto &key : info.keys()) {
                            image_description.insert(key, info.value(key));
                        }
                        image_names_error.clear();
                        image_names.set_origin(installation, prepared.source);
                        image_description.insert(QStringLiteral("notice"),
                            data.diagnostic
                                ? (data.diagnostic->code == "not_requested"
                                          ? qcodex::desktop::ui_message(
                                                "message.media-document.pixels_were_not_read_showing_image_information_only")
                                          : ui_text(data.diagnostic->message))
                                : QString{});
                    }

                } else if (outcome.state != jobs::State::cancelled) {
                    image_error_text = error_message(outcome);
                }
            }
            finish_read(observation, terminal, epoch == image_epoch, image_error_text);
            emit changed();
        },
                submitted_load,
                read_1_input_failure,
                image_task)) {
            const auto &e = read_1_input_failure;
            is_reading_image = false;
            image_error_text = ui_text(e.message);
            complete_notification(observation, task_failure(e), image_error_text);
            emit changed();
            return;
        }
        image_task = std::move(submitted_load);
        observe_job(observation, image_task.task());
        bind_notification_cancel(observation, [this, epoch, task = image_task] {
            task.cancel();
            if (epoch == image_epoch) {
                cancelImage();
            }
        });

        emit changed();
    }
    MediaWorkspace::MediaWorkspace(const catalog::Service &service,
        const preview::Service &previews,
        PreviewPreferences &preferences,
        jobs::Executor &jobs,
        std::shared_ptr<ImageStore> images,
        std::shared_ptr<const materials::Compiler> materials,
        QObject *parent)
        : QObject(parent),
          model_document(MediaDocument::Kind::model, service, previews, preferences, jobs, images, materials, this),
          material_document(
              MediaDocument::Kind::material, service, previews, preferences, jobs, images, materials, this),
          stored_image(MediaDocument::Kind::image, service, previews, preferences, jobs, images, materials, this),
          map_document(MediaDocument::Kind::map, service, previews, preferences, jobs, images, materials, this),
          shape_document(MediaDocument::Kind::shape, service, previews, preferences, jobs, images, materials, this) {
        for (auto *origin : {&model_document, &map_document}) {
            connect(&origin->inspector(), &MaterialInspector::slotRequested, this, [this, origin](int slot) {
                material_document.open_material_slot(*origin, slot);
            });
        }
        for (auto *origin : {&model_document, &map_document, &material_document}) {
            connect(&origin->inspector(), &MaterialInspector::imageRequested, this, [this, origin](int row) {
                stored_image.open_material_image(*origin, row);
            });
        }
        const auto docs = documents();
        for (int i = 0; i < static_cast<int>(docs.size()); ++i) {
            connect(docs[i], &MediaDocument::openRequested, this, [this, i] {
                emit openRequested(i);
            });
        }
    }
    MediaDocument &MediaWorkspace::document(MediaDocument::Kind kind) {
        return *documents()[static_cast<std::size_t>(kind)];
    }
    void MediaWorkspace::refreshNames() {
        for (auto *doc : documents()) {
            doc->refreshNames();
        }
    }
    void MediaWorkspace::suspend() {
        for (auto *doc : documents()) {
            doc->suspend();
        }
    }
    void MediaWorkspace::resume() {
        for (auto *doc : documents()) {
            doc->resume();
        }
    }
} // namespace qcodex::desktop

#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include "tasks/outcome.hpp"
#include <qcodex/localization/message.hpp>
#include "localization/message.hpp"
#include "weapons_controller.hpp"
#include <qcodex/asset/display_name.hpp>
#include "tasks/transfer_tasks.hpp"
#include "sequence/scene_preview.hpp"
#include <QMetaObject>

namespace qcodex::desktop {
    namespace {
        QVariantMap appearance(const composition::WeaponAppearance &source, const std::string &root, UiText fallback) {
            QVariantList parts;
            for (const auto &part : source.parts) {
                parts.push_back(
                    QVariantMap{{"title",
                                    part.slot == composition::WeaponPartSlot::weapon_right
                                        ? qcodex::desktop::ui_message("message.weapons-controller.weapon_model")
                                        : qcodex::desktop::ui_message("ui.AssemblyPane.attachment")},
                        {"name", QString::fromStdString(part.name.value_or(part.reference))},
                        {"available", part.asset_id.has_value()},
                        {"diagnostic", part.diagnostic ? ui_text(part.diagnostic->message) : QString{}}});
            }
            return {{"id",
                        QString::fromStdString(
                            root + "/" + (source.preview ? source.preview->blueprint_identity : source.selection))},
                {"title", source.name ? ui_text(*source.name) : fallback},
                {"available", source.preview.has_value()},
                {"parts", parts}};
        }
    } // namespace
    WeaponsController::WeaponsController(const composition::IWeapons &source,
        const sources::Library &games,
        const catalog::Service &catalog,
        MediaDocument &media,
        jobs::Executor &jobs,
        QObject *parent)
        : QObject(parent), source(source), games(games), catalog(catalog), jobs(jobs), media(media) {
        progress_updates = std::make_unique<NotificationUpdates>(this, [this](const auto &ids) {
            if (active_notice && std::ranges::find(ids, active_notice->Snapshot().id) != ids.end()) {
                emit changed();
            }
        });
    }
    WeaponsController::~WeaponsController() {
        ++this->epoch;
        for (const auto &task : pending) {
            task.cancel();
        }
        for (const auto &task : pending) {
            task.wait();
        }
    }
    void WeaponsController::set_registration(std::optional<source::Registration> value) {
        if (this->registration && value && this->registration->id == value->id &&
            this->registration->installation.identity == value->installation.identity) {
            this->registration = std::move(value);
            return;
        }
        ++this->epoch;
        active_task.cancel();
        is_busy = false;
        active_notice.reset();
        this->registration = std::move(value);
        roster.reset();
        rosters.clear();
        this->selected.reset();
        this->options.reset();
        this->rows.clear();
        is_blocked.clear();
        status_text.clear();
        error_text.clear();
        emit rosterChanged();
        emit selectionChanged();
        emit optionsChanged();
        emit changed();
    }
    void WeaponsController::task(UiText label,
        std::function<tasks::Result<void>(std::stop_token, const std::shared_ptr<application::Notification> &)> work,
        std::function<bool(diagnostics::Failure &)> accept) {
        if (is_busy) {
            return;
        }
        is_busy = true;
        error_text.clear();
        status_text = label;
        const auto epoch = this->epoch;
        std::erase_if(pending, [](const auto &task) {
            return task.ready();
        });
        auto observation = application::Notification::CreateProgress((label).value());
        active_notice = observation;
        qcodex::jobs::TaskHandle admitted_value;
        diagnostics::Failure admitted_failure;
        const bool admitted = this->jobs.launch(jobs::Lane::backend,
            [work = std::move(work), observation](std::stop_token stop) -> tasks::Result<void> {
            return work(stop, observation);
        },
            admitted_value,
            admitted_failure,
            [this, epoch, accept = std::move(accept), observation, dispatch = gui_dispatcher(this)](
                const jobs::Outcome &outcome) {
            dispatch([this, epoch, accept, observation, outcome] {
                if (epoch != this->epoch) {
                    complete_notification(observation,
                        outcome,
                        outcome.state == jobs::State::succeeded
                            ? ui_message("message.catalog-controller.result_expired_it_was_not_published")
                            : QString{});
                    return;
                }
                is_busy = false;
                UiText error;
                auto final = outcome;
                if (outcome.state == jobs::State::succeeded) {
                    if (diagnostics::Failure published_failure; !accept(published_failure)) {
                        error = ui_text(published_failure.message);
                        final = {published_failure.kind == diagnostics::FailureKind::cancelled ? jobs::State::cancelled
                                                                                               : jobs::State::failed,
                            published_failure};
                    }
                } else if (outcome.state == jobs::State::cancelled) {
                    status_text = ui_message("message.weapons-controller.weapon_operation_cancelled");
                } else {
                    error = task_error(
                        outcome, ui_message("message.weapons-controller.weapon_operation_returned_no_result"));
                }
                error_text = error;
                complete_notification(observation, final, error);
                emit changed();
                if (names_pending) {
                    refreshNames();
                }
            }, [](diagnostics::Failure) {
            });
        });
        if (admitted) {
            active_task = std::move(admitted_value);
            pending.push_back(active_task);
            observe_job(observation, active_task);
            bind_notification_cancel(observation, [task = active_task] {
                task.cancel();
            });
        } else {
            is_busy = false;
            error_text = ui_text(admitted_failure.message);
            complete_notification(observation, {jobs::State::failed, admitted_failure}, error_text);
        }
        emit changed();
    }
    bool WeaponsController::publish(std::shared_ptr<const composition::Weapons> source,
        diagnostics::Failure &operation_failure,
        bool preserve_selection) {
        QCODEX_MEASURE_SCOPE(Desktop::PublishWeapon);
        if (!source->verify(operation_failure)) {
            return false;
        }

        for (const auto &weapon : source->weapons) {
            rosters[weapon.asset.asset_id] = source;
        }
        QVariantList rows;
        UiTextList blocked;
        for (const auto &[root, loaded] : rosters) {
            for (const auto &weapon : loaded->weapons) {
                if (weapon.asset.asset_id == root) {
                    QVariantList appearances;
                    UiTextList diagnostics;
                    if (weapon.default_appearance) {
                        appearances.push_back(appearance(*weapon.default_appearance,
                            root,
                            qcodex::desktop::ui_message("message.weapons-controller.default_appearance")));
                    }
                    for (const auto &value : weapon.default_variants) {
                        appearances.push_back(appearance(
                            value, root, qcodex::desktop::ui_message("message.weapons-controller.appearance_variant")));
                    }
                    for (const auto &value : weapon.blueprints) {
                        appearances.push_back(appearance(
                            value, root, qcodex::desktop::ui_message("message.weapons-controller.blueprint")));
                    }
                    for (const auto &value : weapon.diagnostics) {
                        diagnostics.push_back(ui_text(value.code + ": " + value.message));
                    }
                    rows.push_back(QVariantMap{{"id", QString::fromStdString(weapon.asset.asset_id)},
                        {"revision", QString::fromStdString(weapon.asset.source_revision)},
                        {"generation", qulonglong(weapon.asset.source_generation)},
                        {"title", QString::fromStdString(weapon.display_name.value_or(weapon.family))},
                        {"internalName", QString::fromStdString(weapon.family)},
                        {"chineseName",
                            QString::fromStdString(weapon.names.chinese ? weapon.names.chinese->text : std::string{})},
                        {"englishName",
                            QString::fromStdString(weapon.names.english ? weapon.names.english->text : std::string{})},
                        {"appearances", appearances},
                        {"diagnostics", diagnostics}});
                }
            }
        }
        for (const auto &branch : source->blocked) {
            blocked.push_back(ui_text(branch.reason + "；" + branch.recovery));
        }
        roster = std::move(source);
        this->rows = std::move(rows);
        is_blocked = std::move(blocked);
        if (!preserve_selection) {
            this->selected.reset();
            this->options.reset();
        }
        status_text = qcodex::desktop::ui_message("message.weapons-controller.weapons", {this->rows.size()});
        if (!preserve_selection) {
            emit selectionChanged();
            emit optionsChanged();
        }
        emit rosterChanged();

        return true;
    }
    void WeaponsController::loadAsset(const QVariant &reference) {
        QCODEX_MEASURE_SCOPE(Desktop::ExpandWeapon);
        if (!available() || is_busy) {
            return;
        }
        if (reference.metaType() != QMetaType::fromType<asset::AssetRef>()) {
            error_text = ui_text(localization::Text("组装条目的资产引用无效，请刷新列表"));
            emit changed();
            return;
        }
        const auto registration = *this->registration;
        const auto ref = reference.value<asset::AssetRef>();
        const auto found = rosters.find(ref.asset_id);
        const auto previous = found != rosters.end() ? found->second : nullptr;
        auto names_changed = std::make_shared<bool>(false);
        auto result = std::make_shared<std::shared_ptr<const composition::Weapons>>();
        task(qcodex::desktop::ui_message("message.weapons-controller.read_selected_weapon_relationships"),
            [this, registration, ref, previous, result, names_changed](
                std::stop_token stop, const auto &observation) -> tasks::Result<void> {
            QCODEX_MEASURE_SCOPE(Desktop::WeaponWork);
            source::Registration current;
            if (diagnostics::Failure current_failure;
                !this->games.inspect(registration.id, current, current_failure, stop)) {
                return current_failure;
            }
            if (current.installation.identity != ref.identity) {
                return diagnostics::Failure{"identity_mismatch",
                    qcodex::localization::message("message.weapons-controller.weapon_source_identity_changed")};
            }
            catalog::CatalogEntry current_asset;
            diagnostics::Failure failure;
            if (!this->catalog.asset(current.installation, ref.asset_id, current_asset, failure, stop)) {
                return failure;
            }
            if (current_asset.ref != ref) {
                return diagnostics::Failure{"source_changed",
                    localization::message("message.catalog-controller.result_expired_it_was_not_published")};
            }
            if (previous && std::ranges::any_of(previous->weapons, [&](const auto &row) {
                return row.asset == ref;
            })) {
                if (previous->verify(failure)) {
                    if (stop.stop_requested()) {
                        return diagnostics::cancellation_failure();
                    }
                    *result = previous;
                    return {};
                }
            }
            qcodex::composition::Weapons read_1;
            if (diagnostics::Failure read_1_failure; !this->source.read_asset(current.installation,
                    ref,
                    read_1,
                    read_1_failure,
                    stop,
                    [observation](const composition::RosterProgress &p) {
                observation->UpdateProgress({p.phase, p.message, "parts", p.completed, p.total});
            })) {
                return read_1_failure;
            }
            *result = std::make_shared<const composition::Weapons>(std::move(read_1));
            asset::SourceDisplayNames names;
            names.sources = (*result)->sources;
            names.lookups = (*result)->name_lookups;
            for (const auto &row : (*result)->weapons) {
                names.entries.push_back({row.asset, row.names});
            }
            bool read_2;
            if (diagnostics::Failure read_2_failure;
                !this->catalog.publish_display_names(current.installation, names, read_2, read_2_failure, stop)) {
                return read_2_failure;
            }
            *names_changed = read_2;
            if (diagnostics::Failure validation_failure; !(*result)->verify(validation_failure)) {
                return validation_failure;
            }

            return {};
        },
            [this, result, previous, names_changed](diagnostics::Failure &operation_failure) -> bool {
            if (*result == previous) {
                return true;
            }
            if (!publish(*result, operation_failure)) {
                return false;
            }

            if (*names_changed) {
                emit namesPublished();
            }
            return true;
        });
    }
    void WeaponsController::refreshNames() {
        ++names_epoch;
        names_pending = true;
        if (is_busy || !available()) {
            return;
        }
        names_pending = false;
        if (rosters.empty()) {
            return;
        }
        const auto request_epoch = names_epoch;
        const auto installation = registration->installation;
        const auto inputs = rosters;
        auto results = std::make_shared<std::vector<std::shared_ptr<const composition::Weapons>>>();
        task(ui_text(localization::Text("刷新已加载名单名称")),
            [this, installation, inputs, results](
                std::stop_token stop, const std::shared_ptr<application::Notification> &) -> tasks::Result<void> {
            for (const auto &[id, previous] : inputs) {
                const auto root = std::ranges::find_if(previous->weapons, [&](const auto &row) {
                    return row.asset.asset_id == id;
                });
                if (root == previous->weapons.end()) {
                    continue;
                }
                composition::Weapons current;
                diagnostics::Failure failure;
                if (!source.read_asset(installation, root->asset, current, failure, stop)) {
                    return failure;
                }
                auto output = std::make_shared<composition::Weapons>(*previous);
                std::erase_if(output->weapons, [&](const auto &row) {
                    return row.asset.asset_id != id;
                });
                for (auto &row : output->weapons) {
                    const auto named = std::ranges::find(current.weapons, row.asset, &composition::Weapon::asset);
                    if (named == current.weapons.end()) {
                        continue;
                    }
                    row.names = named->names;
                    row.display_name = named->display_name;
                    const auto appearance = [](auto &target, const auto &label) {
                        target.name = label.name;
                        for (auto &part : target.parts) {
                            const auto found = std::ranges::find_if(label.parts, [&](const auto &value) {
                                return value.slot == part.slot && value.reference == part.reference &&
                                    value.asset == part.asset;
                            });
                            if (found != label.parts.end()) {
                                part.name = found->name;
                            }
                        }
                    };
                    if (row.default_appearance && named->default_appearance) {
                        appearance(*row.default_appearance, *named->default_appearance);
                    }
                    const auto appearances = [&](auto &targets, const auto &labels) {
                        for (auto &target : targets) {
                            const auto label =
                                std::ranges::find(labels, target.selection, &composition::WeaponAppearance::selection);
                            if (label != labels.end()) {
                                appearance(target, *label);
                            }
                        }
                    };
                    appearances(row.default_variants, named->default_variants);
                    appearances(row.blueprints, named->blueprints);
                }
                output->name_dictionary = current.name_dictionary;
                output->sources = std::move(current.sources);
                output->name_lookups = std::move(current.name_lookups);
                results->push_back(std::move(output));
            }
            return {};
        },
            [this, results, request_epoch](diagnostics::Failure &failure) {
            if (request_epoch != names_epoch) {
                return true;
            }
            for (const auto &result : *results) {
                if (!publish(result, failure, true)) {
                    return false;
                }
                media.refreshRosterNames(*result);
            }
            return true;
        });
    }
    void WeaponsController::refresh() {
        if (!available() || is_busy) {
            return;
        }
        const auto registration = *this->registration;
        auto result = std::make_shared<std::shared_ptr<const composition::Weapons>>();
        task(qcodex::desktop::ui_message("message.weapons-controller.read_weapons_and_blueprints"),
            [this, registration, result](std::stop_token stop, const auto &observation) -> tasks::Result<void> {
            source::Registration current;
            if (diagnostics::Failure current_failure;
                !this->games.inspect(registration.id, current, current_failure, stop)) {
                return current_failure;
            }
            if (current.installation.identity != registration.installation.identity) {
                return diagnostics::Failure{"identity_mismatch",
                    qcodex::localization::message("message.weapons-controller.weapon_game_identity_changed")};
            }
            qcodex::composition::Weapons read_1;
            if (diagnostics::Failure read_1_failure; !this->source.read(current.installation,
                    read_1,
                    read_1_failure,
                    stop,
                    [observation](const composition::RosterProgress &progress) {
                observation->UpdateProgress(
                    {progress.phase, progress.message, "parts", progress.completed, progress.total});
            })) {
                return read_1_failure;
            }
            *result = std::make_shared<const composition::Weapons>(std::move(read_1));
            return {};
        },
            [this, result](diagnostics::Failure &operation_failure) -> bool {
            return publish(*result, operation_failure);
        });
    }
    void WeaponsController::selectAppearance(const QString &id, const QString &language) {
        std::optional<composition::WeaponSelection> requested;
        std::size_t matches = 0;
        if (roster) {
            const auto select = [&](const auto &value, const composition::Weapon &weapon) {
                if (value.preview && value.preview->root &&
                    (value.preview->root->asset_id + "/" + value.preview->blueprint_identity == id.toStdString() ||
                        value.preview->blueprint_identity == id.toStdString())) {
                    ++matches;
                    requested = *value.preview;
                    const auto display_language = language.isEmpty() ? std::string("zh") : language.toStdString();
                    requested->display_name = asset::preferred_display_name(
                        weapon.names, weapon.display_name.value_or(weapon.family), display_language);
                    if (value.name) {
                        requested->display_name += " · " + localization::render(*value.name, display_language);
                    }
                }
            };
            for (const auto &[root, loaded] : rosters) {
                for (const auto &row : loaded->weapons) {
                    if (row.asset.asset_id != root) {
                        continue;
                    }
                    if (row.default_appearance) {
                        select(*row.default_appearance, row);
                    }
                    for (const auto &value : row.default_variants) {
                        select(value, row);
                    }
                    for (const auto &value : row.blueprints) {
                        select(value, row);
                    }
                }
            }
        }
        if (matches != 1) {
            requested.reset();
        }
        if (selected && requested) {
            auto previous = *selected;
            previous.display_name = requested->display_name;
            if (previous == *requested) {
                selected->display_name = requested->display_name;
                return;
            }
        }
        // 名称变化只更新标题；真实冻结来源变化才取消旧选项并建立新选择。
        ++this->epoch;
        active_task.cancel();
        is_busy = false;
        this->selected = std::move(requested);
        this->options.reset();
        error_text.clear();
        status_text = this->selected
            ? qcodex::desktop::ui_message(
                  "message.weapons-controller.appearance_selected_preview_it_or_read_native_slots")
            : qcodex::desktop::ui_message(
                  "message.weapons-controller.the_complete_model_configuration_for_this_appearance_has_not_been_resolved");
        emit selectionChanged();
        emit optionsChanged();
        emit changed();
    }
    void WeaponsController::loadOptions() {
        if (!available() || is_busy || !this->selected) {
            return;
        }
        const auto registration = *this->registration;
        const auto base = *this->selected;
        const auto epoch = this->epoch;
        is_busy = true;
        error_text.clear();
        const auto notice = application::Notification::CreateProgress(
            ui_message("message.weapons-controller.read_native_attachment_slots").value());
        active_notice = notice;
        const auto task = this->jobs.launch(jobs::Lane::io,
            "background",
            [notice, games = &this->games, source = &this->source, registration, base](
                jobs::TaskContext &context) -> tasks::Result<composition::WeaponOptions> {
            source::Registration current;
            if (diagnostics::Failure current_failure;
                !games->inspect(registration.id, current, current_failure, context.stop_token())) {
                return current_failure;
            }
            if (current.installation.identity != registration.installation.identity) {
                return diagnostics::Failure{"identity_mismatch",
                    localization::message("message.weapons-controller.weapon_game_identity_changed")};
            }
            qcodex::composition::WeaponOptions options;
            if (diagnostics::Failure options_failure; !source->options(current.installation,
                    base,
                    options,
                    options_failure,
                    context.stop_token(),
                    [notice](const composition::RosterProgress &p) {
                report_notification(notice, {"options", p.message, "slots", p.completed, p.total});
            })) {
                return options_failure;
            }
            if (diagnostics::Failure validation_failure; !options.lease->verify(validation_failure)) {
                return validation_failure;
            }
            return options;
        });
        active_task = task.view();
        pending.push_back(active_task);
        observe_job(notice, task.view());
        consume_gui(task, this, [this, epoch, notice](tasks::Result<composition::WeaponOptions> result) {
            complete_notification(
                notice, result ? jobs::Outcome{jobs::State::succeeded, {}} : task_failure(result.error()));
            if (epoch != this->epoch) {
                return;
            }
            is_busy = false;
            if (result) {
                this->options = std::move(result).value();
                status_text = ui_message(
                    "message.weapons-controller.native_attachment_slots_read_unavailable_candidates_retain_their_reasons");
                emit optionsChanged();
            } else {
                error_text = ui_text(result.error().message);
            }
            emit changed();
        });
        emit changed();
    }

    QVariantList WeaponsController::attachment_slots() const {
        QVariantList rows;
        if (!this->options) {
            return rows;
        }
        for (const auto &slot : this->options->attachment_slots) {
            QVariantList choices;
            for (const auto &option : slot.options) {
                choices.push_back(QVariantMap{{"id", QString::fromStdString(option.id)},
                    {"title", ui_text(option.label)},
                    {"available", !option.unavailable},
                    {"diagnostic", ui_text(option.unavailable.value_or(""))}});
            }
            rows.push_back(QVariantMap{{"id", QString::fromStdString(slot.id)},
                {"title", ui_text(slot.label)},
                {"selected", QString::fromStdString(slot.selected)},
                {"available", !slot.unavailable},
                {"diagnostic", ui_text(slot.unavailable.value_or(""))},
                {"options", choices}});
        }
        return rows;
    }
    void WeaponsController::selectOption(const QString &slot, const QString &option) {
        if (is_busy || !this->options) {
            return;
        }
        for (auto &item : this->options->attachment_slots) {
            if (item.id == slot.toStdString() && !item.unavailable) {
                const auto found =
                    std::ranges::find(item.options, option.toStdString(), &composition::WeaponOption::id);
                if (found != item.options.end() && !found->unavailable) {
                    item.selected = found->id;
                    status_text = qcodex::desktop::ui_message(
                        "message.weapons-controller.configuration_modified_preview_to_see_the_result");
                    emit optionsChanged();
                    emit changed();
                }
                return;
            }
        }
    }
    bool WeaponsController::configuration(
        composition::WeaponConfiguration &operation_output, diagnostics::Failure &operation_failure) const {
        if (!this->selected || !this->options) {
            operation_failure = diagnostics::Failure{"input_missing",
                qcodex::localization::message(
                    "message.weapons-controller.read_the_current_appearance_s_attachment_slots_first")};
            return false;
        }
        if (!this->options->lease->verify(operation_failure)) {
            return false;
        }

        composition::WeaponConfiguration value;
        value.base = *this->selected;
        for (const auto &slot : this->options->attachment_slots) {
            value.selections.push_back({slot.id, slot.selected});
        }
        operation_output = std::move(value);
        return true;
    }
    void WeaponsController::previewWeapon(bool custom) {
        if (!available() || is_busy || !this->selected || custom && !this->options) {
            return;
        }
        composition::ModelSource value = *this->selected;
        if (custom) {
            composition::WeaponConfiguration configured_value;
            if (diagnostics::Failure configured_failure; !configuration(configured_value, configured_failure)) {
                error_text = ui_text(configured_failure.message);
                emit changed();
                return;
            }
            value = std::move(configured_value);
        }
        this->media.open_composition(this->registration->id, this->registration->installation, std::move(value));
    }
    void WeaponsController::configureWeapon(bool custom, bool replace) {
        if (!available() || is_busy || !selected || custom && !options) {
            return;
        }
        composition::ModelSource value = *selected;
        if (custom) {
            composition::WeaponConfiguration configured;
            diagnostics::Failure failure;
            if (!configuration(configured, failure)) {
                error_text = ui_text(failure.message);
                emit changed();
                return;
            }
            value = std::move(configured);
        }
        emit configurationRequested(QString::fromStdString(registration->id), value, replace);
    }
    bool WeaponsController::addToSequence(bool custom, bool replace) {
        if (!available() || is_busy || !this->selected || custom && !this->options) {
            return false;
        }
        composition::ModelSource prepared_value;
        if (diagnostics::Failure prepared_failure; ![&]() -> bool {
            if (this->selected->root) {
                const auto loaded = rosters.find(this->selected->root->asset_id);
                if (loaded == rosters.end()) {
                    prepared_failure = diagnostics::Failure{"source_changed",
                        localization::message("message.weapons-controller.weapon_game_identity_changed")};
                    return false;
                }
                if (!loaded->second->verify(prepared_failure)) {
                    return false;
                }
            }
            if (custom) {
                composition::WeaponConfiguration value;
                if (!configuration(value, prepared_failure)) {
                    return false;
                }
                prepared_value = composition::ModelSource{std::move(value)};
                return true;
            }
            prepared_value = composition::ModelSource{*this->selected};
            return true;
        }()) {
            error_text = ui_text(prepared_failure.message);
            emit changed();
            return false;
        }
        emit sourceRequested(QString::fromStdString(this->registration->id), prepared_value, replace);
        return true;
    }
    void WeaponsController::cancel() {
        active_task.cancel();
    }
    void WeaponsController::closePreview() {
        this->media.closeDocument();
    }
} // namespace qcodex::desktop

#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include "tasks/outcome.hpp"
#include <qcodex/localization/message.hpp>
#include "localization/message.hpp"
#include "characters_controller.hpp"
#include <qcodex/asset/display_name.hpp>
#include "tasks/transfer_tasks.hpp"
#include "sequence/scene_preview.hpp"
#include <QMetaObject>
#include <format>

namespace qcodex::desktop {
    namespace {
        UiText title(composition::CharacterSlot slot) {
            using S = composition::CharacterSlot;
            switch (slot) {
            case S::head:
                return qcodex::desktop::ui_message("message.characters-controller.head");
            case S::head_frontend:
                return qcodex::desktop::ui_message("message.characters-controller.frontend_head");
            case S::body:
                return qcodex::desktop::ui_message("message.characters-controller.body");
            case S::body_frontend:
                return qcodex::desktop::ui_message("message.characters-controller.frontend_body");
            case S::viewhands:
                return qcodex::desktop::ui_message("message.characters-controller.first_person_arms");
            case S::viewlegs:
                return qcodex::desktop::ui_message("message.characters-controller.first_person_legs");
            case S::auxiliary:
                return qcodex::desktop::ui_message("message.characters-controller.auxiliary");
            }
            return {};
        }
        UiText component_status_text(composition::ComponentStatus value) {
            using S = composition::ComponentStatus;
            switch (value) {
            case S::resolved:
                return qcodex::desktop::ui_message("ui.CharactersPane.resolved");
            case S::unresolved:
                return qcodex::desktop::ui_message("ui.CharactersPane.unresolved");
            case S::missing_definition:
                return qcodex::desktop::ui_message("ui.CharactersPane.not_configured");
            case S::unsupported:
                return qcodex::desktop::ui_message("message.characters-controller.unsupported");
            case S::missing_cdn:
                return qcodex::desktop::ui_message("message.characters-controller.missing_content");
            }
            return {};
        }
        UiTextList diagnostics(const std::vector<asset::DataDiagnostic> &values) {
            UiTextList result;
            for (const auto &d : values) {
                result.push_back(ui_text(d.code + ": " + d.message));
            }
            return result;
        }
    } // namespace
    CharactersController::CharactersController(const composition::ICharacters &source,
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
    CharactersController::~CharactersController() {
        ++this->epoch;
        for (const auto &task : pending) {
            task.cancel();
        }
        for (const auto &task : pending) {
            task.wait();
        }
    }
    void CharactersController::set_registration(std::optional<source::Registration> value) {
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
        this->rows.clear();
        is_blocked.clear();
        status_text.clear();
        error_text.clear();
        emit rosterChanged();
        emit changed();
    }
    void CharactersController::task(UiText label,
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
                    status_text = ui_message("message.characters-controller.character_operation_cancelled");
                } else {
                    error = task_error(
                        outcome, ui_message("message.characters-controller.character_operation_returned_no_result"));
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
    bool CharactersController::publish(
        std::shared_ptr<const composition::Characters> source, diagnostics::Failure &operation_failure) {
        QCODEX_MEASURE_SCOPE(Desktop::PublishCharacter);
        if (!source->lease->verify(operation_failure)) {
            return false;
        }

        for (const auto &character : source->characters) {
            rosters[character.asset.asset_id] = source;
        }
        QVariantList rows;
        UiTextList blocked;
        std::size_t skin_count = 0;
        for (const auto &[root, loaded] : rosters) {
            for (const auto &character : loaded->characters) {
                if (character.asset.asset_id == root) {
                    QVariantList skins;
                    for (const auto &skin : character.skins) {
                        ++skin_count;
                        QVariantList parts;
                        for (const auto &part : skin.components) {
                            using Slot = composition::CharacterSlot;
                            const bool frontend = part.slot == Slot::head_frontend || part.slot == Slot::body_frontend;
                            const bool paired = frontend || part.slot == Slot::head || part.slot == Slot::body ||
                                part.slot == Slot::auxiliary;
                            parts.push_back(QVariantMap{{"slot", static_cast<int>(part.slot)},
                                {"title", title(part.slot)},
                                {"status", component_status_text(part.status)},
                                {"reference",
                                    part.reference ? QString::fromStdString(std::format("{:016x}", *part.reference))
                                                   : QString{}},
                                {"name", QString::fromStdString(part.name.value_or(""))},
                                {"asset", QString::fromStdString(part.asset_id.value_or(""))},
                                {"available",
                                    part.status == composition::ComponentStatus::resolved && part.asset_id.has_value()},
                                {"frontend", frontend},
                                {"paired", paired},
                                {"diagnostic", part.diagnostic ? ui_text(part.diagnostic->message) : QString{}}});
                        }
                        const auto skin_title = skin.name
                            ? QString::fromStdString(*skin.name)
                            : qcodex::desktop::ui_message(
                                  "message.characters-controller.skin", {QString::fromStdString(skin.identity)});
                        skins.push_back(QVariantMap{
                            {"id", QString::fromStdString(character.asset.asset_id + "/" + skin.identity)},
                            {"title",
                                skin_title +
                                    (skin.default_for_gender
                                            ? qcodex::desktop::ui_message("message.characters-controller.default")
                                            : QString{})},
                            {"internalName", QString::fromStdString(skin.names.internal_name)},
                            {"chineseName",
                                QString::fromStdString(skin.names.chinese ? skin.names.chinese->text : std::string{})},
                            {"englishName",
                                QString::fromStdString(skin.names.english ? skin.names.english->text : std::string{})},
                            {"parts", parts},
                            {"standard", skin.previews.standard.has_value()},
                            {"frontend", skin.previews.variant.has_value()},
                            {"frontendConfigured", skin.previews.variant_configured},
                            {"diagnostics", diagnostics(skin.diagnostics)}});
                    }
                    rows.push_back(QVariantMap{{"id", QString::fromStdString(character.asset.asset_id)},
                        {"revision", QString::fromStdString(character.asset.source_revision)},
                        {"generation", qulonglong(character.asset.source_generation)},
                        {"title",
                            QString::fromStdString(
                                character.display_name.value_or(character.codename.value_or(character.identity)))},
                        {"internalName", QString::fromStdString(character.names.internal_name)},
                        {"chineseName",
                            QString::fromStdString(
                                character.names.chinese ? character.names.chinese->text : std::string{})},
                        {"englishName",
                            QString::fromStdString(
                                character.names.english ? character.names.english->text : std::string{})},
                        {"gender", QString::fromStdString(character.gender.value_or(""))},
                        {"skins", skins},
                        {"diagnostics", diagnostics(character.diagnostics)}});
                }
            }
        }
        for (const auto &branch : source->blocked) {
            blocked.push_back(ui_text(branch.reason + "；" + branch.recovery));
        }
        roster = std::move(source);
        this->rows = std::move(rows);
        is_blocked = std::move(blocked);
        status_text = qcodex::desktop::ui_message(
            "message.characters-controller.characters_skins", {this->rows.size(), skin_count});
        emit rosterChanged();

        return true;
    }
    void CharactersController::loadAsset(const QVariant &reference) {
        QCODEX_MEASURE_SCOPE(Desktop::ExpandCharacter);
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
        auto result = std::make_shared<std::shared_ptr<const composition::Characters>>();
        task(qcodex::desktop::ui_message("message.characters-controller.read_selected_character_relationships"),
            [this, registration, ref, previous, result, names_changed](
                std::stop_token stop, const auto &observation) -> tasks::Result<void> {
            QCODEX_MEASURE_SCOPE(Desktop::CharacterWork);
            source::Registration current;
            if (diagnostics::Failure current_failure;
                !this->games.inspect(registration.id, current, current_failure, stop)) {
                return current_failure;
            }
            if (current.installation.identity != ref.identity) {
                return diagnostics::Failure{"identity_mismatch",
                    qcodex::localization::message("message.characters-controller.character_source_identity_changed")};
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
            if (previous && previous->anchor == ref) {
                if (previous->lease->verify(failure)) {
                    if (stop.stop_requested()) {
                        return diagnostics::cancellation_failure();
                    }
                    *result = previous;
                    return {};
                }
            }
            qcodex::composition::Characters read_1;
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
            *result = std::make_shared<const composition::Characters>(std::move(read_1));
            asset::SourceDisplayNames names;
            names.sources = (*result)->name_sources;
            names.lookups = (*result)->name_lookups;
            names.sources.push_back(static_cast<const asset::SourceReceipt &>(**result));
            for (const auto &c : (*result)->characters) {
                names.entries.push_back({c.asset, c.names});
            }
            bool read_2;
            if (diagnostics::Failure read_2_failure;
                !this->catalog.publish_display_names(current.installation, names, read_2, read_2_failure, stop)) {
                return read_2_failure;
            }
            *names_changed = read_2;
            if (diagnostics::Failure validation_failure; !(*result)->lease->verify(validation_failure)) {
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
    void CharactersController::refreshNames() {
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
        auto results = std::make_shared<std::vector<std::shared_ptr<const composition::Characters>>>();
        task(ui_text(localization::Text("刷新已加载名单名称")),
            [this, installation, inputs, results](
                std::stop_token stop, const std::shared_ptr<application::Notification> &) -> tasks::Result<void> {
            for (const auto &[id, previous] : inputs) {
                const auto root = std::ranges::find_if(previous->characters, [&](const auto &row) {
                    return row.asset.asset_id == id;
                });
                if (root == previous->characters.end()) {
                    continue;
                }
                composition::Characters current;
                diagnostics::Failure failure;
                if (!source.read_asset(installation, root->asset, current, failure, stop)) {
                    return failure;
                }
                auto output = std::make_shared<composition::Characters>(*previous);
                std::erase_if(output->characters, [&](const auto &row) {
                    return row.asset.asset_id != id;
                });
                for (auto &row : output->characters) {
                    const auto named = std::ranges::find(current.characters, row.asset, &composition::Character::asset);
                    if (named == current.characters.end()) {
                        continue;
                    }
                    row.names = named->names;
                    row.display_name = named->display_name;
                    for (auto &skin : row.skins) {
                        const auto label =
                            std::ranges::find(named->skins, skin.identity, &composition::CharacterSkin::identity);
                        if (label == named->skins.end()) {
                            continue;
                        }
                        skin.names = label->names;
                        skin.name = label->name;
                        for (auto &part : skin.components) {
                            const auto component = std::ranges::find_if(label->components, [&](const auto &value) {
                                return value.slot == part.slot && value.reference == part.reference &&
                                    value.asset == part.asset;
                            });
                            if (component != label->components.end()) {
                                part.name = component->name;
                            }
                        }
                    }
                }
                output->name_dictionary = current.name_dictionary;
                output->name_sources = std::move(current.name_sources);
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
                if (!publish(result, failure)) {
                    return false;
                }
                media.refreshRosterNames(*result);
            }
            return true;
        });
    }
    void CharactersController::refresh(const QString &root) {
        if (!available() || is_busy) {
            return;
        }
        const auto registration = *this->registration;
        auto result = std::make_shared<std::shared_ptr<const composition::Characters>>();
        const auto input = root.trimmed().toStdString();
        task(qcodex::desktop::ui_message("message.characters-controller.read_characters_and_skins"),
            [this, registration, result, input](std::stop_token stop, const auto &observation) -> tasks::Result<void> {
            source::Registration current;
            if (diagnostics::Failure current_failure;
                !this->games.inspect(registration.id, current, current_failure, stop)) {
                return current_failure;
            }
            if (current.installation.identity != registration.installation.identity) {
                return diagnostics::Failure{"identity_mismatch",
                    qcodex::localization::message("message.characters-controller.character_game_identity_changed")};
            }
            qcodex::composition::Characters read_1;
            if (diagnostics::Failure read_1_failure; !this->source.read(current.installation,
                    input,
                    read_1,
                    read_1_failure,
                    stop,
                    [observation](const composition::RosterProgress &progress) {
                observation->UpdateProgress(
                    {progress.phase, progress.message, "parts", progress.completed, progress.total});
            })) {
                return read_1_failure;
            }
            *result = std::make_shared<const composition::Characters>(std::move(read_1));
            return {};
        },
            [this, result](diagnostics::Failure &operation_failure) -> bool {
            return publish(*result, operation_failure);
        });
    }
    void CharactersController::previewPart(const QString &id, int lod, const QString &skin_id) {
        if (!available() || is_busy || lod < 0) {
            return;
        }
        for (const auto &[root, loaded] : rosters) {
            for (const auto &character : loaded->characters) {
                if (character.asset.asset_id != root) {
                    continue;
                }
                for (const auto &skin : character.skins) {
                    if (!skin_id.isEmpty() && character.asset.asset_id + "/" + skin.identity != skin_id.toStdString()) {
                        continue;
                    }
                    for (const auto &part : skin.components) {
                        if (part.asset && part.asset->asset_id == id.toStdString()) {
                            if (diagnostics::Failure verified_failure; !loaded->lease->verify(verified_failure)) {
                                error_text = ui_text(verified_failure.message);
                                emit changed();
                                return;
                            }
                            preview::Configuration config;
                            config.values["lod"] = lod;
                            this->media.open(this->registration->installation,
                                *part.asset,
                                {{"name", QString::fromStdString(part.name.value_or(id.toStdString()))},
                                    {"type", qcodex::desktop::ui_message("ui.AssemblyPane.model")},
                                    {"assetId", id},
                                    {"modelAvailable", true}},
                                config,
                                false,
                                0);
                            return;
                        }
                    }
                }
            }
        }
    }

    std::optional<composition::CharacterSelection> CharactersController::selection(
        const QString &id, bool frontend, int lod, const QString &language) const {
        if (!available() || !roster || lod < 0) {
            return {};
        }
        for (const auto &[root, loaded] : rosters) {
            for (const auto &character : loaded->characters) {
                if (character.asset.asset_id != root) {
                    continue;
                }
                for (const auto &skin : character.skins) {
                    if (character.asset.asset_id + "/" + skin.identity == id.toStdString()) {
                        const auto &pair = frontend ? skin.previews.variant : skin.previews.standard;
                        if (!pair) {
                            return {};
                        }
                        composition::CharacterSelection result;
                        result.skin_identity = skin.identity;
                        result.root = character.asset;
                        result.roster_input_sha256 = character.input_sha256;
                        for (const auto &part : skin.components) {
                            if (part.asset) {
                                if (part.asset_id == pair->head_asset_id) {
                                    result.head = part.asset;
                                }
                                if (part.asset_id == pair->body_asset_id) {
                                    result.body = part.asset;
                                }
                                if (part.asset_id == pair->auxiliary_asset_id) {
                                    result.auxiliary = part.asset;
                                }
                            }
                        }
                        result.head_asset_id = pair->head_asset_id;
                        result.body_asset_id = pair->body_asset_id;
                        const auto display_language = language.isEmpty() ? std::string("zh") : language.toStdString();
                        result.display_name =
                            asset::preferred_display_name(character.names,
                                character.display_name.value_or(character.codename.value_or(character.identity)),
                                display_language) +
                            " · " +
                            asset::preferred_display_name(
                                skin.names, skin.name.value_or(skin.identity), display_language);
                        if (frontend) {
                            result.display_name += " · frontend";
                        }
                        result.kind =
                            frontend ? composition::CharacterKind::variant : composition::CharacterKind::standard;
                        result.lod = static_cast<std::uint32_t>(lod);
                        return result;
                    }
                }
            }
        }
        return {};
    }
    void CharactersController::previewCharacter(const QString &skin, bool frontend, int lod, const QString &language) {
        if (is_busy) {
            return;
        }
        const auto value = selection(skin, frontend, lod, language);
        if (value) {
            this->media.open_composition(this->registration->id, this->registration->installation, *value);
        }
    }
    void CharactersController::configureCharacter(
        const QString &skin, bool frontend, int lod, const QString &language, bool replace) {
        if (!available() || is_busy) {
            return;
        }
        if (const auto value = selection(skin, frontend, lod, language)) {
            emit configurationRequested(QString::fromStdString(registration->id), *value, replace);
        }
    }
    bool CharactersController::addToSequence(
        const QString &skin, bool frontend, int lod, bool replace, const QString &language) {
        if (is_busy) {
            return false;
        }
        const auto requested = selection(skin, frontend, lod, language);
        if (!requested) {
            return false;
        }
        if (requested->root) {
            const auto loaded = rosters.find(requested->root->asset_id);
            if (loaded == rosters.end()) {
                error_text = ui_message("message.characters-controller.character_source_identity_changed");
                emit changed();
                return false;
            }
            if (diagnostics::Failure verified_failure; !loaded->second->lease->verify(verified_failure)) {
                error_text = ui_text(verified_failure.message);
                emit changed();
                return false;
            }
        }
        emit characterRequested(QString::fromStdString(this->registration->id), *requested, replace);
        return true;
    }
    void CharactersController::cancel() {
        active_task.cancel();
    }
    void CharactersController::closePreview() {
        this->media.closeDocument();
    }
} // namespace qcodex::desktop

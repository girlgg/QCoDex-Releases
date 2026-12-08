#include <qcodex/preview/material_preparation.hpp>
#include <qcodex/measurement/scope.hpp>
#include "tasks/transfer_tasks.hpp"
#include "tasks/outcome.hpp"
#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include "material_inspector.hpp"
#include "image_upgrade.hpp"
#include "geometry_preview.hpp"
#include "sequence/scene_preview.hpp"
#include <qcodex/materials/image_uploads.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <utility>

namespace qcodex::desktop {
    struct MaterialInspector::ImageRound {
        bool waiting = false;
        std::size_t part = 0, updated = 0, processed = 0, total = 0;
        std::shared_ptr<application::Notification> observation;
        bool complete = false, cancelled = false;
        UiText status;
        std::optional<diagnostics::Failure> failure;
        /** @brief 所有读取及准备回调释放整轮后，只结算一次通知。 */
        ~ImageRound() {
            if (!observation) {
                return;
            }
            if (cancelled) {
                observation->Cancelled(status.value());
            } else if (complete && errors.empty()) {
                observation->Complete(status.value());
            } else {
                observation->Fail(
                    failure.value_or(diagnostics::Failure{"image_upgrade_failed", status.value()}), status.value());
            }
        }
        std::vector<std::set<std::uint32_t>> attempted;
        UiTextList errors;
    };
    bool MaterialInspector::image_upgrade_available() const {
        const auto &doc = this->document == 0 ? geometry : this->material;
        return doc.source && doc.installation && doc.appearance && !doc.appearance->images.empty();
    }
    void MaterialInspector::release_image_round(int document, bool complete) {
        if (const auto round = image_rounds[document]) {
            round->complete = complete;
            if (round->status.isEmpty()) {
                round->status = image_upgrade_status_text[document];
            }
            image_rounds[document].reset();
        }
    }
    void MaterialInspector::cancel_images(int document) {
        if (document == 0) {
            cancel_map_mips();
        }
        if (const auto round = image_rounds[document]) {
            round->cancelled = true;
            round->observation->SetCancellationRequested();
        }
        ++image_epochs[document];
        image_tasks[document].cancel();
        const auto ticket = std::exchange(image_tickets[document], 0);
        image_loader->cancel(ticket);
        release_image_round(document);
        is_upgrading_images[document] = false;
        image_automatic[document] = false;
        image_upgrade_status_text[document].clear();
        emit imagesChanged();
    }
    void MaterialInspector::cancelImageUpgrade() {
        cancel_images(this->document);
        image_upgrade_status_text[this->document] = qcodex::desktop::ui_message(
            "message.material-image-upgrade.texture_update_cancelled_currently_displayed_textures_are_preserved");
        emit imagesChanged();
    }
    void MaterialInspector::image_presentation_failed(int document, const diagnostics::Failure &failure) {
        const auto round = image_rounds[document];
        if (!round || !round->waiting) {
            return;
        }
        round->failure = failure;
        round->status = ui_text(failure.message);
        ++image_epochs[document];
        image_tasks[document].cancel();
        image_loader->cancel(std::exchange(image_tickets[document], 0));
        release_image_round(document);
        is_upgrading_images[document] = false;
        image_automatic[document] = false;
        image_upgrade_status_text[document] = round->status;
        emit imagesChanged();
    }
    void MaterialInspector::upgradeImages() {
        if (this->document == 0 && map_mip_base) {
            map_mips_pinned = true;
            cancel_map_mips();
        }
        start_image_upgrade(this->document, false);
    }
    void MaterialInspector::cancelGeometryImageUpgrade() {
        cancel_images(0);
        image_upgrade_status_text[0] = qcodex::desktop::ui_message(
            "message.material-image-upgrade.texture_update_cancelled_currently_displayed_textures_are_preserved");
        emit imagesChanged();
    }
    void MaterialInspector::configure_image_updates(int document, bool eligible) {
        auto &doc = document == 0 ? geometry : this->material;
        doc.image_automatic_eligible = eligible;
        doc.image_auto_attempted = false;
        if (document == 0 && eligible && doc.appearance && geometry_host.scene() && geometry_host.scene()->map_scene &&
            std::ranges::any_of(doc.appearance->images, [](const auto &image) {
                return image.description.map_mip_streamable;
            })) {
            map_mip_base = doc.appearance;
        }
        try_automatic_images(document);
    }
    void MaterialInspector::set_automatic_images(bool enabled) {
        if (load_images_automatically == enabled) {
            return;
        }
        load_images_automatically = enabled;
        cancel_map_mips();
        for (int document = 0; document < 2; ++document) {
            auto &doc = document == 0 ? geometry : this->material;
            doc.image_auto_attempted = false;
            if (!enabled && image_automatic[document]) {
                cancel_images(document);
            }
            if (enabled) {
                try_automatic_images(document);
            }
        }
        schedule_map_mips();
        emit automaticImagesChanged();
        emit imagesChanged();
    }
    void MaterialInspector::set_image_concurrency(std::uint32_t count) {
        image_loader->set_concurrency(count);
    }
    void MaterialInspector::try_automatic_images(int document) {
        if (document == 0 && map_mip_base) {
            schedule_map_mips();
            return;
        }
        auto &doc = document == 0 ? geometry : this->material;
        const bool presented = document == 0 ? geometry_host.material_presented()
                                             : is_primitive_available && primitive_geometry->material_presented();
        if (!load_images_automatically || !doc.preview_enabled || !doc.image_automatic_eligible ||
            doc.image_auto_attempted || is_upgrading_images[document] || !presented) {
            return;
        }
        doc.image_auto_attempted = true;
        start_image_upgrade(document, true);
    }
    void MaterialInspector::image_batch_presented(int document) {
        if ((document == 0 && !geometry_host.material_presented()) ||
            (is_primitive_available && primitive_document == document && !primitive_geometry->material_presented())) {
            return;
        }
        const auto round = image_rounds[document];
        if (round && round->waiting) {
            round->waiting = false;
            next_image_batch(document, image_epochs[document]);
        } else {
            try_automatic_images(document);
        }
    }
    void MaterialInspector::start_image_upgrade(int document, bool automatic) {
        const auto &doc = document == 0 ? geometry : this->material;
        if (is_upgrading_images[document] || !doc.source || !doc.installation || !doc.appearance) {
            return;
        }
        auto round = std::make_shared<ImageRound>();
        round->attempted.resize(doc.composition_source ? doc.base_composition_parts.size() : 1);
        for (std::size_t part = 0; part < round->attempted.size(); ++part) {
            const auto appearance = doc.composition_source
                ? (doc.base_composition_parts[part].materials ? doc.base_composition_parts[part].materials->appearance
                                                              : nullptr)
                : doc.appearance;
            if (!appearance) {
                continue;
            }
            std::set<std::uint32_t> candidates, scanned;
            if (automatic) {
                const auto uploads = doc.composition_source ? doc.base_composition_parts[part].images
                    : document == 0                         ? doc.base_images
                                                            : primitive_geometry->images();
                // 上传规划的来源表也保留缺失图像；只排除未被实际启用绑定引用的声明。
                for (std::uint32_t index = 0; index < appearance->images.size(); ++index) {
                    if (!uploads || !std::ranges::any_of(uploads->sources, [index](const auto &entry) {
                        return entry.first.first == index;
                    })) {
                        scanned.insert(index);
                    }
                }
            }
            while (true) {
                const auto window = preview::material_image_candidates(*appearance, scanned, 32);
                if (window.empty()) {
                    break;
                }
                candidates.insert(window.begin(), window.end());
                scanned.insert(window.begin(), window.end());
            }
            round->total += candidates.size();
            for (std::uint32_t index = 0; index < appearance->images.size(); ++index) {
                if (!candidates.contains(index)) {
                    round->attempted[part].insert(index);
                }
            }
        }
        if (!round->total) {
            return;
        }
        round->observation =
            create_preview_notification(ui_message("message.image-upgrade.load_textures", {doc.name}).value());
        round->observation->UpdateProgress({"read", {}, "items", 0, round->total});
        const auto operation_epoch = image_epochs[document] + 1;
        bind_notification_cancel(round->observation, [this, document, operation_epoch] {
            if (image_epochs[document] == operation_epoch) {
                cancel_images(document);
            }
        });
        image_rounds[document] = round;
        is_upgrading_images[document] = true;
        image_automatic[document] = automatic;
        image_upgrade_status_text[document].clear();
        next_image_batch(document, ++image_epochs[document]);
    }
    void MaterialInspector::next_image_batch(int document, std::uint64_t epoch) {
        if (epoch != image_epochs[document]) {
            return;
        }
        const auto round = image_rounds[document];
        if (!round) {
            return;
        }
        auto &doc = document == 0 ? geometry : this->material;
        diagnostics::Failure prepared_4_failure;
        bool prepared_4 = [&]() -> bool {
            while (round->part < round->attempted.size()) {
                const auto part = round->part;
                const bool composed = bool(doc.composition_source);
                if (composed && !doc.base_composition_parts[part].materials) {
                    ++round->part;
                    continue;
                }
                const auto appearance =
                    composed ? doc.base_composition_parts[part].materials->appearance : doc.appearance;
                const auto source = composed ? doc.composition_source->parts[part].receipt() : doc.source;
                const auto owner = composed ? doc.composition_source->parts[part].asset_ref()
                    : doc.preview_source    ? doc.preview_source->asset
                    : doc.model_source      ? doc.model_source->asset
                    : doc.scene_source      ? doc.scene_source->asset
                                            : doc.material_source->asset;
                if (!appearance) {
                    ++round->part;
                    continue;
                }
                auto skip = round->attempted[part];
                image_tickets[document] = image_loader->start(*doc.installation,
                    owner,
                    source,
                    appearance,
                    round->observation,
                    round->processed,
                    round->total,
                    [this, document, epoch, round](std::size_t done, std::size_t total) {
                    if (epoch == image_epochs[document]) {
                        image_upgrade_status_text[document] = qcodex::desktop::ui_message(
                            "message.material-image-upgrade.high_resolution_textures_batch_updated",
                            {done, total, round->updated});
                        emit imagesChanged();
                    }
                },
                    [this, document, epoch, part, composed, round](ImageUpgradePatch patch) {
                    if (epoch != image_epochs[document]) {
                        return;
                    }
                    image_tickets[document] = 0;
                    if (patch.cancelled || patch.failure) {
                        round->cancelled = patch.cancelled;
                        if (patch.failure) {
                            round->failure = diagnostics::Failure{patch.failure->code, patch.failure->message};
                        }
                        is_upgrading_images[document] = false;
                        image_upgrade_status_text[document] = patch.failure
                            ? ui_text(patch.failure->message)
                            : qcodex::desktop::ui_message(
                                  "message.material-image-upgrade.texture_update_cancelled_currently_displayed_textures_are_preserved");
                        release_image_round(document);
                        emit imagesChanged();
                        return;
                    }
                    for (const auto &image : patch.images) {
                        round->attempted[part].insert(image.index);
                        ++round->processed;
                        if (image.error) {
                            round->errors.push_back(ui_message("message.material-image-upgrade.image",
                                {image.index,
                                    QString::fromStdString(image.error->code),
                                    ui_text(image.error->message)}));
                        } else if (!image.value || image.value->image.description.selected_mip != 0 ||
                            image.value->image.description.native_payload().empty() || image.value->image.diagnostic) {
                            const auto error = image.value
                                ? (image.value->image.diagnostic ? image.value->image.diagnostic
                                                                 : image.value->image.description.diagnostic)
                                : std::optional<asset::DataDiagnostic>{};
                            round->errors.push_back(qcodex::desktop::ui_message("message.image-upgrade.image",
                                {image.index,
                                    error ? ui_text(error->message)
                                          : qcodex::desktop::ui_message(
                                                "message.image-upgrade.no_usable_mip_0_returned")}));
                        }
                    }
                    if (composed) {
                        apply_composition_image_patch(document, epoch, part, std::move(patch));
                    } else {
                        apply_image_patch(document, epoch, std::move(patch));
                    }
                },
                    skip);
                if (image_tickets[document]) {
                    emit imagesChanged();
                    return true;
                }
                ++round->part;
            }
            is_upgrading_images[document] = false;
            image_upgrade_status_text[document] = qcodex::desktop::ui_message(
                "message.material-image-upgrade.high_resolution_textures_complete_updated", {round->updated});
            if (!round->errors.empty()) {
                image_upgrade_status_text[document] =
                    ui_message("message.material-image-upgrade.high_resolution_textures_partial",
                        {round->updated, round->errors.size()});
                const auto details = round->errors.join(QStringLiteral("\n")).value();
                QCODEX_LOG_ERROR("Desktop.MaterialImages", diagnostics::Failure("image_upgrade_partial", details));
                round->failure =
                    diagnostics::Failure{"image_upgrade_partial", image_upgrade_status_text[document].value()};
                round->observation->UpdateStep({"image_upgrade_errors",
                    localization::message("message.material-image-upgrade.high_resolution_textures_partial",
                        {round->updated, static_cast<std::uint64_t>(round->errors.size())}),
                    {"image_upgrade_errors", details}});
            }
            release_image_round(document, true);
            emit imagesChanged();

            return true;
        }();
        if (!prepared_4) {
            const auto &e = prepared_4_failure;
            is_upgrading_images[document] = false;
            image_upgrade_status_text[document] = ui_text(e.message);
            release_image_round(document);
            emit imagesChanged();
        }
    }
    void MaterialInspector::apply_composition_image_patch(
        int document, std::uint64_t epoch, std::size_t part, ImageUpgradePatch patch) {
        QCODEX_MEASURE_SCOPE(Desktop::AcceptCompositionImagePatch);
        const auto operation = image_rounds[document];
        const auto before = geometry;
        if (patch.source != before.composition_source->parts.at(part).receipt() ||
            patch.appearance != before.base_composition_parts.at(part).materials->appearance) {
            cancel_images(document);
            return;
        }
        struct Prepared {
            std::vector<PreparedGeometryPreview> parts;
            PreparedGeometryPreview combined;
            std::vector<std::shared_ptr<const asset::ISourceLease>> leases;
            std::size_t updated = 0;
        };
        auto result = std::make_shared<Prepared>();
        if (diagnostics::Failure admitted_3_failure; ![&]() -> bool {
            qcodex::jobs::TaskHandle read_1_input_value;
            if (!executor.launch(jobs::Lane::cpu,
                    [before, part, patch = std::move(patch), result](
                        std::stop_token stop) mutable -> tasks::Result<void> {
                QCODEX_MEASURE_SCOPE(Desktop::PrepareCompositionImagePatch);
                if (diagnostics::Failure validation_failure; !before.verify(validation_failure)) {
                    return validation_failure;
                }
                result->parts = before.base_composition_parts;
                std::shared_ptr<asset::AppearanceData> appearance;
                for (auto &image : patch.images) {
                    if ((stop).stop_requested()) {
                        return diagnostics::cancellation_failure();
                    }

                    if (!image.value) {
                        continue;
                    }
                    if (diagnostics::Failure validation_failure; !image.value->lease->verify(validation_failure)) {
                        return validation_failure;
                    }
                    if (image.value->image.description.selected_mip != 0 ||
                        image.value->image.description.native_payload().empty() || image.value->image.diagnostic) {
                        continue;
                    }
                    if (!appearance) {
                        appearance = std::make_shared<asset::AppearanceData>(*patch.appearance);
                    }
                    appearance->images.at(image.index) = std::move(image.value->image);
                    result->leases.push_back(image.value->lease);
                    ++result->updated;
                }
                if (appearance) {
                    diagnostics::Failure failure;
                    if (!preview::prepare_material_images(*result->parts[part].materials,
                            std::move(appearance),
                            before.composition_source->parts[part].asset_ref().asset_id,
                            result->parts[part].materials,
                            result->parts[part].images,
                            failure,
                            stop)) {
                        return failure;
                    }
                    qcodex::desktop::PreparedGeometryPreview read_2;
                    diagnostics::Failure read_2_failure;
                    if (!assemble_composition_geometry(
                            before.composition_source, result->parts, read_2, read_2_failure, stop)) {
                        return read_2_failure;
                    }
                    result->combined = std::move(read_2);
                }
                if (diagnostics::Failure validation_failure; !before.verify(validation_failure)) {
                    return validation_failure;
                }
                for (const auto &lease : result->leases) {
                    diagnostics::Failure validation_failure;
                    if (!lease->verify(validation_failure)) {
                        return validation_failure;
                    }
                }
                if ((stop).stop_requested()) {
                    return diagnostics::cancellation_failure();
                }

                return {};
            },
                    read_1_input_value,
                    admitted_3_failure,
                    [this, document, epoch, operation, before, result, dispatch = gui_dispatcher(this)](
                        const jobs::Outcome &outcome) {
                dispatch([this, document, epoch, operation, before, result, outcome] {
                    QCODEX_MEASURE_SCOPE(Desktop::PublishCompositionImagePatch);
                    if (epoch != image_epochs[document] || geometry.composition_source != before.composition_source) {
                        return;
                    }
                    const auto round = image_rounds[document];
                    if (!round) {
                        return;
                    }
                    if (outcome.state != jobs::State::succeeded) {
                        if (operation) {
                            operation->cancelled = outcome.state == jobs::State::cancelled;
                            operation->failure = outcome.failure;
                            operation->status = task_error(outcome,
                                ui_message("message.material-image-upgrade.image_batch_did_not_complete"),
                                false);
                        }
                        is_upgrading_images[document] = false;
                        image_upgrade_status_text[document] = task_error(outcome,
                            qcodex::desktop::ui_message("message.material-image-upgrade.image_batch_did_not_complete"),
                            false);
                        release_image_round(document);
                        emit imagesChanged();
                        return;
                    }
                    // worker 已核验同一冻结文档和全部新增租约；此处只检查发布快照，避免 GUI 重做文件 IO。
                    if (geometry.source != before.source || geometry.base_prepared != before.base_prepared ||
                        geometry.base_images != before.base_images) {
                        cancel_images(document);
                        return;
                    }
                    if (!result->updated) {
                        next_image_batch(document, epoch);
                        emit imagesChanged();
                        return;
                    }
                    round->updated += result->updated;
                    round->waiting = true;
                    geometry.base_composition_parts = result->parts;
                    geometry.base_prepared = result->combined.materials;
                    geometry.base_images = result->combined.images;
                    geometry.image_leases.insert(
                        geometry.image_leases.end(), result->leases.begin(), result->leases.end());
                    if (geometry.overrides.empty()) {
                        geometry_host.publish_composition_images(std::move(result->parts),
                            std::move(result->combined.materials),
                            std::move(result->combined.images));
                    } else {
                        start_preview(document);
                    }
                    if (is_primitive_available && primitive_document == document && primitive_material) {
                        start_primitive(document, *primitive_material);
                    }
                    emit imagesChanged();
                }, [](diagnostics::Failure) {
                });
            })) {
                return false;
            }
            auto read_1 = std::move(read_1_input_value);
            image_tasks[document] = std::move(read_1);
            this->tasks.push_back(image_tasks[document]);
            return true;
        }()) {
            const auto &e = admitted_3_failure;
            is_upgrading_images[document] = false;
            image_upgrade_status_text[document] = ui_text(e.message);
            release_image_round(document);
            emit imagesChanged();
        }
    }
    void MaterialInspector::apply_image_patch(int document, std::uint64_t epoch, ImageUpgradePatch patch) {
        QCODEX_MEASURE_SCOPE(Desktop::AcceptImagePatch);
        const auto operation = image_rounds[document];

        const auto doc = document == 0 ? geometry : this->material;
        if (doc.source != patch.source || doc.appearance != patch.appearance) {
            is_upgrading_images[document] = false;
            image_upgrade_status_text[document] = qcodex::desktop::ui_message(
                "message.material-image-upgrade.the_document_changed_update_textures_again");
            release_image_round(document);
            emit imagesChanged();
            return;
        }
        struct Prepared {
            std::shared_ptr<const asset::AppearanceData> appearance;
            std::shared_ptr<const materials::PreparedMaterials> base;
            std::shared_ptr<const materials::PreparedImageUploads> images;
            std::vector<std::shared_ptr<const asset::ISourceLease>> leases;
            UiText status;
            std::optional<diagnostics::Failure> failure;
            std::size_t updated = 0;
        };
        auto result = std::make_shared<Prepared>();
        image_upgrade_status_text[document] =
            qcodex::desktop::ui_message("message.material-image-upgrade.preparing_texture_update");
        emit imagesChanged();
        std::erase_if(this->tasks, [](const auto &task) {
            return task.ready();
        });
        if (diagnostics::Failure admitted_2_failure; ![&]() -> bool {
            qcodex::jobs::TaskHandle read_1_input_value;
            if (!executor.launch(jobs::Lane::cpu,
                    [this, doc, patch = std::move(patch), result](std::stop_token stop) mutable -> tasks::Result<void> {
                QCODEX_MEASURE_SCOPE(Desktop::PrepareImagePatch);
                if (diagnostics::Failure validation_failure; !doc.verify(validation_failure)) {
                    return validation_failure;
                }
                std::shared_ptr<asset::AppearanceData> appearance;
                UiTextList errors;
                for (auto &item : patch.images) {
                    if ((stop).stop_requested()) {
                        return diagnostics::cancellation_failure();
                    }

                    if (item.value) {
                        if (diagnostics::Failure validation_failure; !item.value->lease->verify(validation_failure)) {
                            return validation_failure;
                        }
                        if (item.value->image.description.selected_mip == 0 &&
                            !item.value->image.description.native_payload().empty() && !item.value->image.diagnostic) {
                            if (!appearance) {
                                appearance = std::make_shared<asset::AppearanceData>(*patch.appearance);
                            }
                            appearance->images.at(item.index) = std::move(item.value->image);
                            result->leases.push_back(item.value->lease);
                            ++result->updated;
                        } else {
                            errors.push_back(qcodex::desktop::ui_message(
                                "message.material-image-upgrade.image_returned_no_usable_mip_0", {item.index}));
                        }
                    } else if (item.error) {
                        errors.push_back(qcodex::desktop::ui_message("message.material-image-upgrade.image",
                            {item.index, QString::fromStdString(item.error->code), ui_text(item.error->message)}));
                    }
                }
                result->appearance = appearance ? std::move(appearance) : doc.appearance;
                if (result->updated && doc.base_prepared) {
                    diagnostics::Failure failure;
                    if (!preview::prepare_material_images(*doc.base_prepared,
                            result->appearance,
                            "preview-images",
                            result->base,
                            result->images,
                            failure,
                            stop)) {
                        return failure;
                    }
                }
                result->status =
                    qcodex::desktop::ui_message("message.material-image-upgrade.textures_upgraded_to_mip_0",
                        {result->updated, patch.images.size()});
                if (!errors.empty()) {
                    result->status += QStringLiteral("；") + errors.join(QStringLiteral("；"));
                }
                if (diagnostics::Failure validation_failure; !doc.verify(validation_failure)) {
                    return validation_failure;
                }
                for (const auto &lease : result->leases) {
                    diagnostics::Failure validation_failure;
                    if (!lease->verify(validation_failure)) {
                        return validation_failure;
                    }
                }
                if ((stop).stop_requested()) {
                    return diagnostics::cancellation_failure();
                }

                return {};
            },
                    read_1_input_value,
                    admitted_2_failure,
                    [this,
                        document,
                        epoch,
                        operation,
                        source = doc.source,
                        base = doc.base_prepared,
                        images = doc.base_images,
                        result,
                        dispatch = gui_dispatcher(this)](const jobs::Outcome &outcome) {
                dispatch([this, document, epoch, operation, source, base, images, result, outcome] {
                    QCODEX_MEASURE_SCOPE(Desktop::PublishImagePatch);
                    if (epoch != image_epochs[document]) {
                        return;
                    }
                    is_upgrading_images[document] = false;
                    auto &doc = document == 0 ? geometry : this->material;
                    if (doc.source != source || doc.base_prepared != base || doc.base_images != images) {
                        cancel_images(document);
                        return;
                    }
                    if (outcome.state != jobs::State::succeeded) {
                        if (operation) {
                            operation->cancelled = outcome.state == jobs::State::cancelled;
                            operation->failure = outcome.failure;
                            operation->status = task_error(outcome,
                                ui_message("message.material-image-upgrade.image_batch_did_not_complete"),
                                false);
                        }
                        release_image_round(document);
                    }
                    if (outcome.state == jobs::State::succeeded) {
                        image_upgrade_status_text[document] = result->status;
                        if (auto round = image_rounds[document]) {
                            round->updated += result->updated;
                            round->waiting = result->updated != 0;
                        }
                        if (result->updated) {
                            doc.appearance = std::move(result->appearance);
                            doc.image_leases.insert(
                                doc.image_leases.end(), result->leases.begin(), result->leases.end());
                            if (result->base) {
                                doc.base_prepared = std::move(result->base);
                                doc.base_images = std::move(result->images);
                            }
                            is_upgrading_images[document] = true;
                            refresh_image_views(document, epoch);
                        } else {
                            is_upgrading_images[document] = true;
                            next_image_batch(document, epoch);
                        }
                    } else if (outcome.state != jobs::State::cancelled) {
                        image_upgrade_status_text[document] = task_error(outcome,
                            qcodex::desktop::ui_message(
                                "message.material-image-upgrade.image_update_did_not_publish_a_result"),
                            false);
                    }
                    emit imagesChanged();
                }, [](diagnostics::Failure) {
                });
            })) {
                return false;
            }
            auto read_1 = std::move(read_1_input_value);
            image_tasks[document] = std::move(read_1);
            this->tasks.push_back(image_tasks[document]);
            return true;
        }()) {
            const auto &e = admitted_2_failure;
            is_upgrading_images[document] = false;
            image_upgrade_status_text[document] = ui_text(e.message);
            release_image_round(document);
            emit imagesChanged();
        }
    }
    void MaterialInspector::refresh_image_views(int document, std::uint64_t epoch) {
        const auto operation = image_rounds[document];
        if (epoch != image_epochs[document]) {
            return;
        }
        const auto doc = document == 0 ? geometry : this->material;
        struct View {
            GeometryPreview *target;
            std::shared_ptr<const materials::PreparedMaterials> before, updated;
            std::shared_ptr<const preview::SceneGeometry> scene;
            std::shared_ptr<const materials::PreparedImageUploads> images, before_images;
            std::string prefix;
        };
        auto views = std::make_shared<std::vector<View>>();
        const auto collect = [&](GeometryPreview &target, std::string prefix) {
            if (target.receipt() == doc.source && target.materials() && target.scene() &&
                target.materials()->appearance != doc.appearance) {
                views->push_back(
                    {&target, target.materials(), {}, target.scene(), {}, target.images(), std::move(prefix)});
            }
        };
        if (document == 0) {
            collect(geometry_host, "preview-images");
        }
        if (is_primitive_available && primitive_document == document) {
            collect(*primitive_geometry, "material-primitive");
        }
        if (views->empty()) {
            if (auto round = image_rounds[document]) {
                round->waiting = false;
                next_image_batch(document, epoch);
                return;
            }
            is_upgrading_images[document] = image_rounds[document] && image_rounds[document]->waiting;
            if (is_open && this->document == document && document == 1) {
                request(page, true, false);
            }
            emit imagesChanged();
            return;
        }
        if (diagnostics::Failure admitted_1_failure; ![&]() -> bool {
            qcodex::jobs::TaskHandle read_1_input_value;
            if (!executor.launch(jobs::Lane::cpu,
                    [this, doc, views](std::stop_token stop) -> tasks::Result<void> {
                if (diagnostics::Failure validation_failure; !doc.verify(validation_failure)) {
                    return validation_failure;
                }
                for (auto &view : *views) {
                    if ((stop).stop_requested()) {
                        return diagnostics::cancellation_failure();
                    }

                    diagnostics::Failure failure;
                    if (!preview::prepare_material_images(
                            *view.before, doc.appearance, view.prefix, view.updated, view.images, failure, stop)) {
                        return failure;
                    }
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
                    [this,
                        operation,
                        document,
                        epoch,
                        source = doc.source,
                        appearance = doc.appearance,
                        views,
                        dispatch = gui_dispatcher(this)](const jobs::Outcome &outcome) {
                dispatch([this, document, epoch, operation, source, appearance, views, outcome] {
                    if (epoch != image_epochs[document]) {
                        return;
                    }
                    auto &doc = document == 0 ? geometry : this->material;
                    if (doc.source != source) {
                        release_image_round(document);
                        return;
                    }
                    if (outcome.state != jobs::State::succeeded) {
                        if (operation) {
                            operation->cancelled = outcome.state == jobs::State::cancelled;
                            operation->failure = outcome.failure;
                            operation->status = task_error(outcome,
                                ui_message("message.material-image-upgrade.image_batch_did_not_complete"),
                                false);
                        }
                        release_image_round(document);
                    }
                    if (outcome.state == jobs::State::succeeded) {
                        bool retry = doc.appearance != appearance;
                        for (auto &view : *views) {
                            if (retry || view.target->materials() != view.before ||
                                view.target->scene() != view.scene || view.target->images() != view.before_images) {
                                retry = true;
                                continue;
                            }
                            view.target->publish_images(std::move(view.updated), std::move(view.images));
                        }
                        if (retry) {
                            refresh_image_views(document, epoch);
                            return;
                        }
                    } else if (outcome.state != jobs::State::cancelled) {
                        image_upgrade_status_text[document] +=
                            qcodex::desktop::ui_message("message.material-image-upgrade.preview_update_failed",
                                {task_error(outcome,
                                    qcodex::desktop::ui_message(
                                        "message.material-image-upgrade.image_view_plan_did_not_publish"),
                                    false)});
                    }
                    is_upgrading_images[document] = image_rounds[document] && image_rounds[document]->waiting;
                    if (is_open && this->document == document && document == 1) {
                        request(page, true, false);
                    }
                    emit imagesChanged();
                }, [](diagnostics::Failure) {
                });
            })) {
                return false;
            }
            auto read_1 = std::move(read_1_input_value);
            image_tasks[document] = std::move(read_1);
            this->tasks.push_back(image_tasks[document]);
            return true;
        }()) {
            const auto &e = admitted_1_failure;
            is_upgrading_images[document] = false;
            image_upgrade_status_text[document] += qcodex::desktop::ui_message(
                "message.material-image-upgrade.preview_update_failed", {ui_text(e.message)});
            release_image_round(document);
            emit imagesChanged();
        }
    }

} // namespace qcodex::desktop

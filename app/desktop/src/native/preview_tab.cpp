#include "preview_tab.hpp"
#include "inspection.hpp"
#include "material_details.hpp"
#include "media_pane.hpp"
#include "record_inspection.hpp"
#include "original_asset_view.hpp"
#include "texture_pane.hpp"
#include "widgets.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/catalog.hpp>
#include <qcodex/materials/source_materials.hpp>
#include <qcodex/preview/material_preparation.hpp>
#include <misc/cpp/imgui_stdlib.h>
#include <algorithm>
#include <cctype>
#include <format>
#include <cmath>
#include <mutex>
#include <atomic>
#include <qcodex/diagnostics/log.hpp>
#include <ranges>

namespace qcodex::desktop {
    namespace {
        bool sample_pose(const asset::SourceAnimation &clip,
            const asset::SourceModel &model,
            const animation::Binding &binding,
            float frame,
            std::shared_ptr<const render::ScenePose> &result,
            diagnostics::Failure &failure,
            std::stop_token stop = {}) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto &document = clip.data.animation;
            animation::Sample sample;
            animation::Pose pose;
            auto rendered = std::make_shared<render::ScenePose>();
            if (!animation::sample_at(document, frame, sample, failure) ||
                !animation::evaluate(*model.model.skeleton,
                    binding,
                    sample,
                    document.capabilities.playback_modes.front(),
                    pose,
                    failure) ||
                !preview::prepare_skeleton_pose(*model.model.skeleton, pose.worlds, *rendered, failure, stop)) {
                return false;
            }
            result = std::move(rendered);
            return true;
        }

        template<class T> std::shared_ptr<const T> source(const std::shared_ptr<const preview::Snapshot> &snapshot) {
            if (snapshot) {
                if (const auto *value = std::get_if<std::shared_ptr<const T>>(&snapshot->source)) {
                    return *value;
                }
            }
            return {};
        }

        void splitter(const char *id, ImVec2 size, ImGuiMouseCursor cursor) {
            ImGui::InvisibleButton(id, size);
            if (ImGui::IsItemActive() || ImGui::IsItemHovered()) {
                ImGui::SetMouseCursor(cursor);
                ImGui::GetWindowDrawList()->AddRectFilled(
                    ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(ImGuiCol_SeparatorHovered));
            }
        }

        bool edge_arrow(const char *id, ui::Icon icon, const std::string &hint, ImVec2 position, ImVec2 size) {
            ImGui::SetCursorScreenPos(position);
            ImGui::PushStyleColor(ImGuiCol_Text, ui::viewport_foreground);
            ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4{0.17F, 0.21F, 0.29F, 0.95F});
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.24F, 0.32F, 0.45F, 1.0F});
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{0.29F, 0.39F, 0.55F, 1.0F});
            const bool activated = ui::tool_button(id, icon, hint.c_str(), 0.9F, true, size);
            ImGui::PopStyleColor(4);
            return activated;
        }

        std::string_view read_phase(asset::GeometryReadPhase phase) {
            using Phase = asset::GeometryReadPhase;
            switch (phase) {
            case Phase::model_geometry:
            case Phase::surfaces:
            case Phase::static_models:
            case Phase::placements:
            case Phase::vertex_inputs:
                return "ui.PreviewTab.loading_geometry";
            case Phase::materials:
            case Phase::material_inputs:
                return "ui.PreviewTab.loading_materials";
            case Phase::images:
                return "ui.PreviewTab.loading_images";
            case Phase::verification:
                return "ui.PreviewTab.loading_verify";
            default:
                return "ui.PreviewTab.loading_source";
            }
        }
    }

    /// @brief 来源 worker 发布最新计数，桌面线程按代次消费。不会从后台访问标签对象。
    struct PreviewTab::SourceProgress {
        std::mutex mutex;
        std::optional<std::pair<std::uint64_t, application::NotificationProgress>> latest;
    };

    /// @brief 标签页持有计划和通知。读取线程仅写入本窗口的字节观察值。
    struct PreviewTab::ImageRound {
        struct Transfer {
            std::mutex mutex;
            std::map<std::pair<std::size_t, std::string>, std::uint64_t> received;
            std::set<std::size_t> cached, downloaded;
            std::uint64_t bytes = 0;
            void record(std::size_t position, const asset::StreamProgress &event) {
                const std::lock_guard lock(mutex);
                if (event.phase == asset::StreamPhase::cache) {
                    cached.insert(position);
                    return;
                }
                auto &last = received[{position, event.current}];
                bytes += event.completed >= last ? event.completed - last : event.completed;
                last = event.completed;
                if (event.completed) {
                    downloaded.insert(position);
                }
            }
        };
        std::vector<preview::UpgradeBatch> plan;
        std::size_t cursor = 0;
        std::shared_ptr<Transfer> transfer;
        std::uint64_t before = 0;
        std::shared_ptr<std::atomic_bool> cancelled = std::make_shared<std::atomic_bool>(false);
        application::NotificationTask notice;
        std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now(), refresh;
    };

    void PreviewTab::finish_images(bool cancelled, const diagnostics::Failure &error) {
        if (!image_round) {
            return;
        }
        auto round = std::move(image_round);
        image_report.active = false;
        auto &report = image_report;
        if (round->transfer) {
            const std::lock_guard lock(round->transfer->mutex);
            report.bytes = round->before + round->transfer->bytes;
        }
        application::NotificationOutcome outcome;
        outcome.cancelled = cancelled;
        if (!cancelled && !error.code.empty()) {
            outcome.failure = error;
        } else if (!cancelled && report.failed) {
            outcome.failure = diagnostics::Failure{"material_images_incomplete",
                localization::message("ui.PreviewTab.hd_failed", {std::to_string(report.failed)})};
        }
        outcome.detail = localization::message("ui.PreviewTab.hd_result",
            {std::to_string(report.updated),
                std::to_string(report.cached),
                std::to_string(report.failed),
                std::format("{:.2f}", report.bytes / 1048576.0)});
        round->notice.update({.count = std::pair{report.updated + report.failed, std::optional{report.total}}});
        round->notice.finish(std::move(outcome));
    }

    void PreviewTab::poll_upgrades(
        const preview::Service &previews, const std::shared_ptr<const preview::RenderInput> &prepared) {
        if (!image_round) {
            if (images_attempted || view.has_pending_input() || view.load_stage() != SceneView::LoadStage::ready) {
                return;
            }
            images_attempted = true;
            auto plan = preview::material_upgrades(*prepared);
            if (plan.empty()) {
                return;
            }
            image_round = std::make_unique<ImageRound>();
            image_report = {};
            image_report.active = true;
            for (const auto &batch : plan) {
                image_report.total += batch.images.size();
            }
            image_round->plan = std::move(plan);
            auto title = localization::message("ui.PreviewTab.hd_title");
            title += " · " + label;
            image_round->notice =
                application::NotificationCenter::begin(std::move(title), {.cancel = [flag = image_round->cancelled] {
                flag->store(true);
            }});
            image_report.notification = image_round->notice.id();
        }
        auto &round = *image_round;
        auto &report = image_report;
        if (round.cancelled->load() && (!staged_images || view.has_pending_input())) {
            cancel_material_images();
            images_attempted = true;
            return;
        }
        const auto &batch = round.plan[round.cursor];
        if (!round.transfer) {
            round.before = report.bytes;
            round.transfer = std::make_shared<ImageRound::Transfer>();
            image_update = previews.start_material_upgrade(*source_installation,
                prepared,
                batch,
                [transfer = round.transfer](std::size_t position, const asset::StreamProgress &event) {
                transfer->record(position, event);
            });
            if (!image_update.valid()) {
                finish_images(false, {"invalid_material_images", "Invalid texture upgrade window"});
                return;
            }
            jobs.manage(image_update.view());
        }
        const auto now = std::chrono::steady_clock::now();
        if (now >= round.refresh || (image_update.valid() && image_update.ready())) {
            round.refresh = now + std::chrono::milliseconds(100);
            {
                const std::lock_guard lock(round.transfer->mutex);
                report.bytes = round.before + round.transfer->bytes;
            }
            auto detail = localization::message(staged_images ? "ui.PreviewTab.hd_upload"
                    : report.bytes > round.before             ? "ui.PreviewTab.loading_download"
                                                              : "ui.PreviewTab.hd_read");
            const auto elapsed = std::chrono::duration<double>(now - round.started).count();
            detail += std::format(" · {} · {:.2f} MiB · {:.2f} MiB/s",
                diagnostics::path_text(batch.source->path.filename()),
                report.bytes / 1048576.0,
                report.bytes / 1048576.0 / std::max(0.001, elapsed));
            const auto done = report.updated + report.failed;
            round.notice.update({.progress = application::NotificationProgress{.stage_id = "textures",
                                     .detail = std::move(detail),
                                     .unit = "items",
                                     .completed = done,
                                     .total = report.total,
                                     .estimated_percent = static_cast<unsigned>(done * 100 / report.total),
                                     .stage_started = round.started}});
        }
        if (image_update.valid()) {
            if (!image_update.ready()) {
                return;
            }
            auto result = image_update.get();
            image_update = {};
            if (!result) {
                finish_images(result.error().kind == diagnostics::FailureKind::cancelled, result.error());
                return;
            }
            auto next = std::move(result).value();
            if (next != prepared) {
                // 后台准备完成时及 SceneView 发布前均核验来源，桌面线程只比较本页代次和场景。
                if (next->snapshot != snapshot || next->geometry.scene != prepared->geometry.scene) {
                    finish_images(false, {"source_changed", "Material preview changed before publication"});
                    return;
                }
                staged_images = std::move(next);
                view.stage_input(staged_images);
                round.refresh = {};
                return;
            }
        }
        if (staged_images && view.has_pending_input()) {
            return;
        }
        if (staged_images && prepared != staged_images) {
            staged_images.reset();
            auto issue = view.staging_error();
            if (issue.code.empty()) {
                issue = {"upload_failed", "Texture update was not published"};
            }
            finish_images(false, issue);
            return;
        }
        // 只有真正替换了视口输入才记成功，读取完成不等于 GPU 已接收。
        {
            const std::lock_guard lock(round.transfer->mutex);
            report.bytes = round.before + round.transfer->bytes;
            for (std::size_t i = 0; i < batch.images.size(); ++i) {
                if (staged_images && std::ranges::all_of(batch.images[i].slots, [&](auto slot) {
                    return prepared->image_leases.contains(slot) &&
                        prepared->geometry.materials->appearance->images[slot].description.selected_mip == 0;
                })) {
                    ++report.updated;
                    if (round.transfer->cached.contains(i) && !round.transfer->downloaded.contains(i)) {
                        ++report.cached;
                    }
                } else {
                    ++report.failed;
                }
            }
        }
        if (staged_images) {
            ++report.batches;
            staged_images.reset();
        }
        round.transfer.reset();
        round.refresh = {};
        if (++round.cursor == round.plan.size()) {
            finish_images(false);
        }
    }

    jobs::Task<std::shared_ptr<const preview::RenderInput>> start_preview_geometry(jobs::TaskScope &jobs,
        const catalog::Service &catalog,
        const application::MaterialServices &pipelines,
        std::shared_ptr<const preview::Snapshot> snapshot,
        std::optional<std::uint32_t> material,
        std::optional<material::Values> overrides) {
        const auto backend = pipelines.select(*snapshot, material || overrides);
        return jobs.launch("desktop.prepare-preview",
            [snapshot = std::move(snapshot), catalog = &catalog, backend, material, overrides = std::move(overrides)](
                jobs::TaskContext &task) -> tasks::Result<std::shared_ptr<const preview::RenderInput>> {
            auto input = std::make_shared<preview::RenderInput>();
            diagnostics::Failure failure;
            if (material || overrides) {
                preview::MaterialPrimitiveRequest request;
                if (const auto model = source<asset::SourceModel>(snapshot); model && model->appearance && material) {
                    request.source = model;
                    request.receipt = model;
                    request.appearance = std::shared_ptr<const asset::AppearanceData>(model, &*model->appearance);
                    request.material = *material;
                } else if (const auto projection = source<asset::SourceGeometryPreview>(snapshot);
                    projection && projection->appearance && material) {
                    request.source = projection;
                    request.receipt = projection;
                    request.appearance =
                        std::shared_ptr<const asset::AppearanceData>(projection, &*projection->appearance);
                    request.material = *material;
                } else if (const auto asset = source<asset::SourceMaterial>(snapshot)) {
                    request.source = asset;
                    request.receipt = asset;
                    request.appearance = std::shared_ptr<const asset::AppearanceData>(asset, &asset->appearance);
                    request.material = asset->material;
                } else {
                    return diagnostics::Failure{"missing_material_binding",
                        localization::message("ui.PreviewTab.material_binding_unavailable")};
                }
                request.overrides = overrides;
                request.diagnostic_for_missing_channels = true;
                preview::MaterialPrimitivePreparation primitive;
                if (!preview::prepare_material_primitive_source(
                        request, catalog, *backend, primitive, failure, task.stop_token())) {
                    return failure;
                }
                if (overrides && primitive.diagnostic) {
                    return *primitive.diagnostic;
                }
                input->geometry = std::move(primitive.geometry);
                input->snapshot = snapshot;
            } else if (!preview::prepare_render_input(
                           snapshot, {}, *catalog, *backend, *input, failure, task.stop_token())) {
                return failure;
            }
            return std::shared_ptr<const preview::RenderInput>(std::move(input));
        });
    }

    void PreviewLayout::set_details_width(float width) {
        details_width = width;
    }

    void PreviewLayout::draw(
        const Draw &viewport, const Draw &details, const Draw &timeline, std::string_view language) {
        const auto area = ImGui::GetContentRegionAvail();
        const auto origin = ImGui::GetCursorScreenPos();
        if (area.x < 8 || area.y < 8) {
            return;
        }
        const float scale = ImGui::GetWindowViewport()->DpiScale;
        const float divider = 5.0F * scale;
        const bool right_fits = details && area.x >= 310.0F * scale;
        const bool bottom_fits = timeline && area.y >= 224.0F * scale;
        const bool right = right_fits && details_open;
        const bool bottom = bottom_fits && timeline_open;
        const float right_size = right ? std::min(details_width * scale, area.x - 152.0F * scale) : 0.0F;
        const float bottom_size = bottom ? std::min(timeline_height * scale, area.y - 112.0F * scale) : 0.0F;
        const float view_width = area.x - (right ? right_size + divider : 0.0F);
        const float view_height = area.y - (bottom ? bottom_size + divider : 0.0F);

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{});
        const bool draw_view = ImGui::BeginChild("##viewport",
            {view_width, view_height},
            ImGuiChildFlags_AlwaysUseWindowPadding,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleVar();
        if (draw_view) {
            auto *draw = ImGui::GetWindowDrawList();
            const auto start = ImGui::GetCursorScreenPos();
            ImDrawListSplitter overlays;
            overlays.Split(draw, 2);
            overlays.SetCurrentChannel(draw, 1);
            const float thin = 20.0F * scale;
            const float length = 42.0F * scale;
            if (right_fits && view_height >= length &&
                edge_arrow("##details-toggle",
                    right ? ui::Icon::next : ui::Icon::previous,
                    localization::translate(
                        right ? "ui.PreviewTab.hide_details" : "ui.PreviewTab.show_details", language),
                    {start.x + view_width - thin, start.y + (view_height - length) * 0.5F},
                    {thin, length})) {
                details_open = !details_open;
            }
            if (bottom_fits && view_width >= length &&
                edge_arrow("##timeline-toggle",
                    bottom ? ui::Icon::chevron_down : ui::Icon::chevron_up,
                    localization::translate(
                        bottom ? "ui.PreviewTab.hide_timeline" : "ui.PreviewTab.show_timeline", language),
                    {start.x + (view_width - length) * 0.5F, start.y + view_height - thin},
                    {length, thin})) {
                timeline_open = !timeline_open;
            }
            overlays.SetCurrentChannel(draw, 0);
            ImGui::SetCursorScreenPos(start);
            viewport();
            overlays.Merge(draw);
        }
        ImGui::EndChild();
        if (right) {
            ImGui::SetCursorScreenPos({origin.x + view_width, origin.y});
            splitter("##details-width", {divider, area.y}, ImGuiMouseCursor_ResizeEW);
            if (ImGui::IsItemActive()) {
                details_width = std::clamp(details_width - ImGui::GetIO().MouseDelta.x / scale, 152.0F, 480.0F);
            }
            ImGui::SetCursorScreenPos({origin.x + view_width + divider, origin.y});
            if (ImGui::BeginChild("##details", {right_size, area.y}, ImGuiChildFlags_AlwaysUseWindowPadding)) {
                details();
            }
            ImGui::EndChild();
        }
        if (bottom) {
            ImGui::SetCursorScreenPos({origin.x, origin.y + view_height});
            splitter("##timeline-height", {view_width, divider}, ImGuiMouseCursor_ResizeNS);
            if (ImGui::IsItemActive()) {
                timeline_height = std::clamp(timeline_height - ImGui::GetIO().MouseDelta.y / scale, 105.0F, 460.0F);
            }
            ImGui::SetCursorScreenPos({origin.x, origin.y + view_height + divider});
            if (ImGui::BeginChild("##timeline", {view_width, bottom_size}, ImGuiChildFlags_AlwaysUseWindowPadding)) {
                timeline();
            }
            ImGui::EndChild();
        }
    }

    void PreviewLayout::show_timeline() {
        timeline_open = true;
    }

    PreviewTab::PreviewTab(std::string id,
        std::string label,
        std::optional<asset::AssetRef> reference,
        preview::Session session,
        const SceneView::Services &graphics,
        jobs::TaskScope &jobs,
        const catalog::Service &catalog,
        const application::MaterialServices &pipelines,
        std::string language,
        OpenBoundMaterial open_material,
        std::optional<ModelMaterials::Binding> binding,
        std::shared_ptr<const source::SourceContext> installation,
        bool original_asset)
        : id(std::move(id)), label(std::move(label)), reference(std::move(reference)), session(std::move(session)),
          view(graphics, language), original_asset(original_asset), graphics(graphics), jobs(jobs), catalog(catalog),
          pipelines(pipelines), language(std::move(language)), open_bound_material(std::move(open_material)),
          material_binding(binding), source_installation(std::move(installation)) {
        jobs.manage(this->session.task().view());
        source_progress = std::make_shared<SourceProgress>();
        events = this->session.ObserveEvents([latest = source_progress](const preview::Event &event) {
            if (event.progress) {
                auto progress = std::visit([](const auto &value) {
                    application::NotificationProgress report{
                        .stage_id = "source", .completed = value.completed, .total = value.total};
                    if constexpr (std::same_as<std::decay_t<decltype(value)>, asset::StreamProgress>) {
                        report.detail = localization::message(value.phase == asset::StreamPhase::download
                                ? "ui.PreviewTab.loading_download"
                                : "ui.PreviewTab.loading_source");
                        report.unit = "bytes";
                        if (!value.current.empty()) {
                            report.detail += " · " + value.current;
                        }
                    } else if constexpr (std::same_as<std::decay_t<decltype(value)>, preview::AssemblyProgress>) {
                        report.stage_id = value.phase;
                        report.detail = value.message;
                    } else {
                        report.stage_id = read_phase(value.phase);
                        report.detail = localization::message(read_phase(value.phase));
                        if (!value.current.empty()) {
                            report.detail += " · " + value.current;
                        }
                    }
                    return report;
                }, *event.progress);
                const std::lock_guard lock(latest->mutex);
                latest->latest.emplace(event.generation, std::move(progress));
            }
        });
        begin_notice();
    }

    PreviewTab::~PreviewTab() {
        close();
    }

    void PreviewTab::close() {
        if (closed) {
            return;
        }
        if (map_view && (image_update.valid() || staged_images)) {
            QCODEX_MEASURE_COUNT(Desktop::ClosedMapRequest, 1);
        }
        closed = true;
        if (texture_pane) {
            texture_pane->cancel_upgrade();
        }
        cancel_material_images();
        session.close();
        events.Disconnect();
        geometry.cancel();
        material_names.cancel();
        material_update.cancel();
        material_details.reset();
        if (record_inspection) {
            record_inspection->close();
        }
        if (original_asset_view) {
            original_asset_view->close();
        }
        pose_task.cancel();
        notice.finish({.cancelled = true});
        view.request_shutdown();
    }

    void PreviewTab::poll_material_names(const names::IDictionary &dictionary, std::uint64_t epoch) {
        if (!snapshot || geometry.valid()) {
            return;
        }
        if (label_epoch != epoch) {
            material_names.cancel();
            material_names = {};
            label_epoch = epoch;
            std::vector<names::IDictionary::LookupKey> keys;
            for (const auto &row : model_materials.materials()) {
                if (row.lookup) {
                    keys.push_back(*row.lookup);
                }
            }
            if (material_details && material_details->lookup) {
                keys.push_back(*material_details->lookup);
            }
            if (!keys.empty()) {
                material_names = jobs.launch("desktop.material-labels",
                    [&dictionary, keys = std::move(keys)](jobs::TaskContext &task) -> tasks::Result<names::Snapshot> {
                    names::Snapshot result;
                    diagnostics::Failure issue;
                    if (!dictionary.lookup(keys, result, issue, task.stop_token())) {
                        return issue;
                    }
                    if (result.names.size() != keys.size()) {
                        return diagnostics::Failure{"name_dictionary_failed", "Incomplete material labels"};
                    }
                    return result;
                });
            }
        }
        if (material_names.valid() && material_names.ready()) {
            auto result = material_names.get();
            material_names = {};
            if (result) {
                const auto &labels = result.value();
                model_materials.apply_names(labels);
                if (material_details && material_details->lookup && labels.names.back() &&
                    !labels.names.back()->name.empty()) {
                    material_details->display_name = labels.names.back()->name;
                    label = *material_details->display_name;
                }
            }
        }
    }
    bool PreviewTab::preparing() const {
        // 视口发布与下一次轮询之间，待确认的取景批次仍会触发目标档重读。
        return !snapshot || geometry.valid() || image_round || image_update.valid() || staged_images ||
            view.has_pending_input() || (map_view && !images_attempted && preview::streams_map_geometry(*snapshot)) ||
            (texture_pane && (snapshot->read_generation != session.generation() || texture_pane->preparing()));
    }

    const char *PreviewTab::map_status() const {
        if (!snapshot || !preview::streams_map_geometry(*snapshot)) {
            return nullptr;
        }
        if (map_error()) {
            return "ui.PreviewTab.map_failed";
        }
        const auto &published = view.published_input();
        if (!published || published->snapshot != snapshot) {
            return "ui.PreviewTab.map_opening";
        }
        if (image_update.valid() || staged_images || view.has_pending_input()) {
            return "ui.PreviewTab.map_loading";
        }
        if (published->geometry.preview_source == source<asset::SourceGeometryPreview>(snapshot)) {
            return "ui.PreviewTab.map_overview";
        }
        return preparing() ? "ui.PreviewTab.map_loading" : "ui.PreviewTab.map_ready";
    }

    const diagnostics::Failure *PreviewTab::map_error() const {
        return map_view && snapshot && preview::streams_map_geometry(*snapshot) && !material_failure.code.empty()
            ? &material_failure
            : nullptr;
    }

    bool PreviewTab::has_texture() const {
        return static_cast<bool>(texture_pane);
    }

    std::string PreviewTab::document_title() const {
        return original_asset ? text("ui.DataPreview.original_title") + " · " + label : label;
    }

    std::string PreviewTab::text(std::string_view id) const {
        return localization::translate(id, language);
    }

    void PreviewTab::set_language(const std::string &value) {
        language = value;
        view.set_language(value);
        if (media) {
            media->set_language(value);
        }
    }

    void PreviewTab::begin_notice() {
        load_generation = session.generation();
        notice.finish({.cancelled = true});
        notice = application::NotificationCenter::begin(localization::message("ui.Loading.viewport_wait"));
        notification_id = notice.id();
        load_progress = {};
        set_progress({.stage_id = "source", .detail = localization::message("ui.PreviewTab.loading_source")});
    }

    void PreviewTab::end_notice() {
        if (!notice) {
            return;
        }
        if (failure.kind == diagnostics::FailureKind::cancelled) {
            notice.finish({.cancelled = true});
        } else if (!failure.code.empty()) {
            notice.finish({.failure = failure});
        } else {
            notice.finish();
        }
        notice = {};
    }

    void PreviewTab::set_progress(application::NotificationProgress value) {
        if (!value.stage_started) {
            value.stage_started = value.stage_id == load_progress.stage_id ? load_progress.stage_started
                                                                           : std::chrono::steady_clock::now();
        }
        if (value != load_progress) {
            load_progress = std::move(value);
            notice.update({.progress = load_progress});
        }
    }

    void PreviewTab::poll_load_progress() {
        if (!notice) {
            return;
        }
        if (!failure.code.empty()) {
            end_notice();
            return;
        }
        if (session.status() == preview::Status::loading) {
            std::optional<std::pair<std::uint64_t, application::NotificationProgress>> latest;
            {
                const std::lock_guard lock(source_progress->mutex);
                latest = std::exchange(source_progress->latest, {});
            }
            if (latest && latest->first == load_generation) {
                set_progress(std::move(latest->second));
            }
            return;
        }
        if (geometry.valid()) {
            return;
        }
        using Stage = SceneView::LoadStage;
        const auto stage = view.load_stage();
        if (!view.error().code.empty()) {
            failure = view.error();
            end_notice();
            return;
        }
        if (stage == Stage::idle || stage == Stage::ready) {
            end_notice();
            return;
        }
        const bool waiting_for_view = stage == Stage::preparing && last_visible_frame != ImGui::GetFrameCount();
        const auto [completed, total] = view.load_counts(stage);
        const auto stage_label =
            waiting_for_view ? "ui.PreviewTab.loading_wait_for_view" : SceneView::load_stage_label(stage);
        set_progress({.stage_id = std::string(stage_label),
            .detail = localization::message(stage_label),
            .unit = stage == Stage::uploading ? "bytes" : "passes",
            .completed = completed,
            .total = total ? std::optional{total} : std::nullopt});
    }

    ui::ViewportFeedback PreviewTab::load_feedback() const {
        if (failure.code.empty() &&
            !notice) {
            return {};
        }
        ui::ViewportFeedback feedback{.phase = localization::render(load_progress.detail, language),
            .detail = ui::progress_count(load_progress.completed, load_progress.total, load_progress.unit, language),
            .percent = load_progress.estimated_percent,
            .busy = failure.code.empty()};
        if (failure.code.empty() && load_progress.stage_started) {
            const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::steady_clock::now() - *load_progress.stage_started)
                                     .count();
            if (seconds > 0) {
                feedback.detail += (feedback.detail.empty() ? "" : " · ") +
                    localization::render(localization::message("ui.Notifications.stage_elapsed", {seconds}), language);
            }
        }
        if (!failure.code.empty()) {
            feedback.phase =
                text(failure.kind == diagnostics::FailureKind::cancelled ? "message.transfer-tasks.cancelled"
                                                                         : "ui.PreviewTab.loading_failed");
            const auto reason = localization::render(failure.message, language);
            feedback.detail = feedback.detail.empty() ? reason : reason + " · " + feedback.detail;
        }
        return feedback;
    }

    void PreviewTab::poll(const preview::Service &previews, bool automatic_images) {
        if (session.generation() != load_generation) {
            cancel_material_images();
            image_report = {};
            failure = {};
            material_update.cancel();
            material_update = {};
            begin_notice();
        }
        if (auto next = session.snapshot(); next && snapshot != next) {
            if (!animation_model) {
                skeleton_tree = {};
            }
            material_names.cancel();
            material_names = {};
            label_epoch = 0;
            snapshot = std::move(next);
            if (!material_binding && !snapshot->display_name.empty()) {
                label = snapshot->display_name;
            }
            failure = {};
            geometry.cancel();
            geometry = {};
            material_update.cancel();
            material_update = {};
            material_draft.clear();
            material_overrides.clear();
            material_failure = {};
            material_details.reset();
            if (auto image = source<asset::SourceImage>(snapshot)) {
                if (!texture_pane) {
                    texture_pane =
                        std::make_unique<TexturePane>(graphics.desktop, graphics.context, graphics.jobs, session);
                }
                texture_pane->set_source(std::move(image), snapshot->request.configuration);
            } else if (auto audio = source<asset::SourceAudio>(snapshot)) {
                media = std::make_unique<MediaPane>(graphics.jobs, language);
                media->set_audio(std::move(audio));
            } else if (const auto *clip = animation()) {
                pose_task.cancel();
                pose_task = {};
                animation_model.reset();
                binding.reset();
                binding_name.clear();
                animation_failure = {};
                frame = std::clamp(frame, 0.0F, static_cast<float>(clip->data.animation.last_frame()));
                playing = false;
                pose_dirty = false;
                view.set_document({});
            } else if (!source<asset::SourceRecord>(snapshot)) {
                if (material_binding) {
                    inspected_material.reset();
                    const auto model = source<asset::SourceModel>(snapshot);
                    const auto projection = source<asset::SourceGeometryPreview>(snapshot);
                    const auto *bound = model && model->appearance && model->model.selected_lod == material_binding->lod
                        ? &*model->appearance
                        : projection && projection->appearance && projection->selected_lod == material_binding->lod
                        ? &*projection->appearance
                        : nullptr;
                    if (bound) {
                        const auto &appearance = *bound;
                        const auto slot = std::ranges::find(
                            appearance.model_slots, material_binding->slot, &asset::ModelMaterialBinding::slot);
                        if (slot != appearance.model_slots.end() && slot->material &&
                            *slot->material < appearance.materials.size()) {
                            inspected_material = slot->material;
                            const auto &material = appearance.materials[*inspected_material];
                            label = material.name.value_or(material.logical_key);
                        }
                    }
                    if (!inspected_material) {
                        failure = {"missing_material_binding",
                            localization::message("ui.PreviewTab.material_binding_unavailable")};
                    }
                }
                if (failure.code.empty()) {
                    if (inspected_material || source<asset::SourceMaterial>(snapshot)) {
                        if (!material_width_set) {
                            layout.set_details_width(414.0F);
                            material_width_set = true;
                        }
                        material_details = std::make_unique<MaterialDetails>(graphics.desktop,
                            graphics.context,
                            jobs,
                            catalog,
                            source_installation,
                            snapshot,
                            inspected_material,
                            pipelines.select(*snapshot, true)->compiler());
                    }
                    geometry = start_preview_geometry(jobs, catalog, pipelines, snapshot, inspected_material);
                    set_progress(
                        {.stage_id = "geometry", .detail = localization::message("ui.PreviewTab.loading_projection")});
                }
            }
        } else if (auto error = session.error()) {
            failure = std::move(*error);
        } else if (session.status() == preview::Status::cancelled && !geometry.valid()) {
            failure = diagnostics::cancellation_failure();
        }
        if (geometry.valid() && geometry.ready()) {
            auto result = geometry.get();
            geometry = {};
            if (result) {
                view.set_document(std::move(result).value());
                if (!material_binding) {
                    const auto &prepared = view.published_input();
                    if (prepared &&
                        (prepared->geometry.model_source || prepared->geometry.composition_source ||
                            (prepared->geometry.preview_source &&
                                snapshot->request.previewer_id == "builtin.preview.model"))) {
                        model_materials.publish(prepared->geometry);
                        label_epoch = 0;
                        view.set_mesh_states(model_materials.mesh_states());
                    }
                }
            } else {
                failure = result.error();
            }
        }
        if (material_update.valid() && material_update.ready()) {
            auto result = material_update.get();
            material_update = {};
            if (result && preview::verify_source(snapshot->source, material_failure)) {
                view.set_document(std::move(result).value());
                material_overrides = material_draft;
            } else {
                if (!result) {
                    material_failure = result.error();
                }
                material_draft = material_overrides;
                material_details->restore(material_overrides);
            }
        }
        poll_load_progress();
        if (media) {
            media->poll();
        }
        const bool current = source_installation && snapshot && snapshot->read_generation == session.generation() &&
            failure.code.empty() &&
            (session.status() == preview::Status::ready || session.status() == preview::Status::partial);
        if (texture_pane) {
            texture_pane->poll(
                previews, current && reference && automatic_images ? source_installation.get() : nullptr);
        } else if (current) {
            poll_material_images(previews, automatic_images);
        } else {
            cancel_material_images();
        }
        if (pose_task.valid() && pose_task.ready()) {
            auto result = pose_task.get();
            pose_task = {};
            if (result) {
                view.set_pose(std::move(result).value());
                animation_failure = {};
            } else {
                animation_failure = result.error();
                playing = false;
            }
        }
        if (pose_dirty && !pose_task.valid()) {
            evaluate_pose();
        }
    }

    void PreviewTab::cancel_material_images() {
        view.restore_overview();
        finish_images(true);
        image_update.cancel();
        image_update = {};
        if (staged_images) {
            if (!closed) {
                view.stage_input({});
            }
            staged_images.reset();
        }
        images_attempted = false;
        map_transfer.reset();
        map_view.reset();
    }

    void PreviewTab::poll_material_images(const preview::Service &previews, bool automatic) {
        const bool released = view.collect_map_frames();
        if (!image_round && staged_images && !view.has_pending_input()) {
            if (view.published_input() != staged_images) {
                map_transfer.reset();
                material_failure = view.staging_error();
            } else if (map_view && snapshot && preview::streams_map_geometry(*snapshot)) {
                map_view->base = staged_images->geometry.materials->appearance;
                if (staged_images->geometry.preview_source == source<asset::SourceGeometryPreview>(snapshot)) {
                    // 已切回取景批次。等待旧画面退休，再以相同相机申请目标档。
                    images_attempted = false;
                    map_settles = std::chrono::steady_clock::now() + std::chrono::milliseconds(150);
                }
            }
            staged_images.reset();
        }
        const auto &prepared = view.published_input();
        if (animation_model || !prepared ||
            (!automatic && !prepared->geometry.scene_source && !prepared->geometry.preview_source) ||
            prepared->snapshot != snapshot || material_update.valid() || geometry.valid()) {
            cancel_material_images();
            return;
        }
        if (!prepared->geometry.scene_source && !prepared->geometry.preview_source) {
            poll_upgrades(previews, prepared);
            return;
        }
        if (!reference) {
            return;
        }
        if (!prepared->geometry.materials || !prepared->geometry.materials->appearance) {
            return;
        }
        if (!map_view &&
            (images_attempted ||
                (!preview::streams_map_geometry(*snapshot) &&
                    !std::ranges::any_of(prepared->geometry.materials->appearance->images, [](const auto &image) {
            return image.description.map_mip_streamable;
        })))) {
            images_attempted = true;
            return;
        }
        preview::MapMipView current;
        current.base = map_view ? map_view->base : prepared->geometry.materials->appearance;
        current.download = automatic;
        if (!view.visibility_camera(current.camera, current.height)) {
            return;
        }
        if (map_view != current) {
            if (image_update.valid() || staged_images) {
                QCODEX_MEASURE_COUNT(Desktop::CancelledMapRequests, 1);
            }
            if (staged_images) {
                view.stage_input({});
                staged_images.reset();
            }
            map_transfer.reset();
            image_update.cancel();
            image_update = {};
            map_view = std::move(current);
            material_failure = {};
            images_attempted = false;
            map_settles = std::chrono::steady_clock::now() + std::chrono::milliseconds(150);
        }
        if (staged_images || std::chrono::steady_clock::now() < map_settles) {
            return;
        }
        if (image_update.valid()) {
            if (!image_update.ready()) {
                return;
            }
            auto result = image_update.get();
            image_update = {};
            if (!result) {
                if (result.error().code == "resource_limit" && view.release_overview()) {
                    images_attempted = false;
                    return;
                }
                view.restore_overview();
                material_failure = result.error();
                return;
            }
            auto next = std::move(result).value();
            if (next != prepared && next->snapshot == snapshot &&
                (next->geometry.scene == prepared->geometry.scene || preview::streams_map_geometry(*snapshot)) &&
                next->verify_sources(material_failure)) {
                map_transfer = next->geometry.map_retry.lock();
                staged_images = std::move(next);
                view.stage_input(staged_images);
            }
            view.restore_overview();
            return;
        }
        if (!released || images_attempted || view.load_stage() != SceneView::LoadStage::ready) {
            return;
        }
        images_attempted = true;
        auto request = *map_view;
        request.transfer = std::move(map_transfer);
        image_update = previews.start_map_image_upgrade(*source_installation, *reference, prepared, std::move(request));
        if (image_update.valid()) {
            jobs.manage(image_update.view());
        } else {
            view.restore_overview();
        }
    }

    const asset::SourceAnimation *PreviewTab::animation() const {
        return source<asset::SourceAnimation>(snapshot).get();
    }

    const asset::SkeletonData *PreviewTab::skeleton() const {
        if (const auto model = animation_model ? animation_model : source<asset::SourceModel>(snapshot)) {
            return model->model.skeleton ? &*model->model.skeleton : nullptr;
        }
        if (const auto geometry = source<asset::SourceGeometryPreview>(snapshot)) {
            return geometry->skeleton ? &*geometry->skeleton : nullptr;
        }
        return nullptr;
    }

    void PreviewTab::bind_animation(const PreviewTab &model_tab) {
        const auto clip = source<asset::SourceAnimation>(snapshot);
        const auto model = source<asset::SourceModel>(model_tab.snapshot);
        if (!clip || !model || !model_tab.view.published_input() || model_tab.material_binding ||
            clip->identity != model->identity || !model->model.skeleton || !model->model.skeleton->bind_pose_verified ||
            clip->data.animation.capabilities.playback_modes.empty()) {
            animation_failure = {"animation_binding", localization::message("ui.PreviewTab.incompatible_model")};
            return;
        }
        auto candidate = animation::bind(clip->data.animation, *model->model.skeleton);
        if (!clip->data.animation.curves.empty() && !candidate.identifier_hits) {
            animation_failure = {"animation_binding", localization::message("ui.PreviewTab.incompatible_model")};
            return;
        }
        pose_task.cancel();
        pose_task = {};
        playing = false;
        animation_failure = {};
        if (animation_model != model) {
            skeleton_tree = {};
        }
        animation_model = model;
        binding = std::move(candidate);
        binding_name = model_tab.label;
        auto input = std::make_shared<preview::RenderInput>(*model_tab.view.published_input());
        input->snapshot = snapshot;
        input->verify = [base = model_tab.view.published_input()](diagnostics::Failure &failure) {
            return base->verify_sources(failure);
        };
        input->evaluate = [clip, model, binding = *binding](double seconds,
                              std::shared_ptr<const render::ScenePose> &pose,
                              diagnostics::Failure &failure) {
            return sample_pose(
                *clip, *model, binding, static_cast<float>(seconds * clip->data.animation.framerate), pose, failure);
        };
        view.set_document(std::move(input));
        failure = {};
        begin_notice();
        pose_dirty = true;
    }

    void PreviewTab::evaluate_pose() {
        pose_dirty = false;
        if (!animation_model || !binding) {
            return;
        }
        pose_task = jobs.launch("desktop.preview-animation-pose",
            [clip = source<asset::SourceAnimation>(snapshot),
                model = animation_model,
                binding = *binding,
                frame = frame](jobs::TaskContext &context) -> tasks::Result<std::shared_ptr<const render::ScenePose>> {
            diagnostics::Failure failure;
            std::shared_ptr<const render::ScenePose> pose;
            if (!sample_pose(*clip, *model, binding, frame, pose, failure, context.stop_token())) {
                return failure;
            }
            return pose;
        });
    }

    namespace {
        std::string particle_count(const SceneView::Frame &frame, const std::string &key) {
            const auto found = frame.particles.find(key);
            return found != frame.particles.end() ? std::to_string(found->second) : frame.particles.empty() ? "–" : "0";
        }

        void draw_particle_components(std::span<const asset::ParticleComponentRecord> components,
            std::span<const asset::ParticleInputs> inputs,
            std::string_view language,
            const SceneView::Frame *frame = nullptr,
            const pipeline::SceneEffects *effects = nullptr) {
            const auto text = [&](std::string_view key) {
                return localization::translate(key, language);
            };
            ImGui::TextDisabled("%s", text("ui.Effect.legend").c_str());
            for (std::size_t i = 0; i < components.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                const auto &component = components[i];
                auto title = std::format("#{}   {} {}", i, text("ui.Effect.states"), component.states);
                for (auto type : component.state_types) {
                    title += std::format("  [{}]", type);
                }
                if (effects && frame) {
                    title += "    " +
                        (std::ranges::contains(effects->preview_components, i) ? text("ui.Effect.packed") + " " +
                                    particle_count(*frame, std::format("component_{}_packed", i))
                                                                               : text("ui.Effect.unbound"));
                }
                if (ImGui::TreeNodeEx(
                        "##component", i == 0 ? ImGuiTreeNodeFlags_DefaultOpen : 0, "%s", title.c_str())) {
                    for (const auto &module : component.modules) {
                        ImGui::Text("%s  %u / %u    #%u",
                            !module.enabled       ? "?"
                                : *module.enabled ? "+"
                                                  : "–",
                            module.state,
                            module.phase,
                            module.tag);
                        for (const auto &key : module.candidates) {
                            ImGui::TextDisabled("   %s", key.c_str());
                        }
                    }
                    if (i < inputs.size()) {
                        const auto &input = inputs[i];
                        for (auto index : input.materials) {
                            ImGui::Text("%s #%u", text("ui.PreviewTab.materials").c_str(), index);
                        }
                        for (auto id : input.children) {
                            ImGui::Text(
                                "%s  %s", text("ui.Effect.child").c_str(), id ? std::format("#{}", id).c_str() : "–");
                        }
                    }
                    for (const auto &issue : component.issues) {
                        ImGui::TextWrapped("%s", issue.c_str());
                    }
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
        }

        /// @brief 目录导航只消费本次收据中的精确引用，内联目标保留原始键。
        void draw_particle_details(const asset::SourceScene &scene,
            const SceneView::Frame &frame,
            const pipeline::SceneEffects &effects,
            Inspection &inspector,
            const source::SourceContext *installation,
            std::string_view language,
            bool materials) {
            const auto &preview = *scene.particle_preview;
            const auto text = [&](std::string_view key) {
                return localization::translate(key, language);
            };
            const auto link = [&](const std::string &id, const std::string &key) {
                const auto it = std::ranges::find(scene.dependencies, id, &asset::AssetRef::asset_id);
                if (!id.empty() && it != scene.dependencies.end()) {
                    if (ImGui::SmallButton(key.c_str())) {
                        inspector.show_asset(*it, installation);
                    }
                } else {
                    ImGui::TextWrapped("%s", key.c_str());
                }
            };
            if (materials) {
                if (!scene.appearance) {
                    return;
                }
                for (const auto &binding : preview.bindings) {
                    ImGui::PushID(static_cast<int>(binding.material));
                    ImGui::SeparatorText(
                        std::format("{} #{}", text("ui.PreviewTab.materials"), binding.material).c_str());
                    const auto &material = scene.appearance->materials.at(binding.material);
                    link(binding.source_asset_id, material.logical_key);
                    std::string requests = text("ui.Effect.requests");
                    for (auto value : binding.requests) {
                        requests += std::format("  {}", value);
                    }
                    ImGui::TextWrapped(
                        "%s", binding.requests.empty() ? text("ui.Effect.unbound").c_str() : requests.c_str());
                    ImGui::Text("%s  %s",
                        text("ui.Effect.packed").c_str(),
                        particle_count(frame, std::format("material_{}_packed", binding.material)).c_str());
                    for (const auto &[slot, index] : binding.images) {
                        ImGui::PushID(slot.c_str());
                        const auto &image = scene.appearance->images.at(index);
                        ImGui::Text("R%s", slot.c_str());
                        ImGui::SameLine();
                        link(image.source_asset_id, image.description.logical_key);
                        ImGui::PopID();
                    }
                    ImGui::PopID();
                }
                return;
            }
            ImGui::Text("%s  %s    %s  %s",
                text("ui.Effect.live").c_str(),
                particle_count(frame, "live").c_str(),
                text("ui.Effect.packed").c_str(),
                particle_count(frame, "packed").c_str());
            for (const auto &system : preview.systems) {
                const bool root = &system == &preview.systems.front();
                ImGui::PushID(std::to_string(system.id).c_str());
                if (ImGui::CollapsingHeader(
                        std::format("{} #{}", text(root ? "ui.Effect.root" : "ui.Effect.child"), system.id).c_str(),
                        ImGuiTreeNodeFlags_DefaultOpen)) {
                    if (!root) {
                        link(system.source_asset_id, system.key);
                    }
                    draw_particle_components(
                        system.components, system.inputs, language, root ? &frame : nullptr, root ? &effects : nullptr);
                }
                ImGui::PopID();
            }
            for (const auto &issue : scene.scene.diagnostics) {
                ImGui::TextWrapped("%s", localization::render(issue.message, language).c_str());
            }
        }
    }

    void PreviewTab::apply_material_actions(const ModelMaterials::Actions &actions) {
        if (actions.display_changed) {
            view.set_mesh_states(model_materials.mesh_states());
        }
        if (actions.open && open_bound_material && snapshot) {
            open_bound_material(*snapshot, *actions.open);
        }
    }

    void PreviewTab::draw_details(Inspection &inspector, std::span<const std::unique_ptr<PreviewTab>> tabs) {
        const auto prepared = animation_model ? nullptr : view.published_input();
        if (material_details) {
            const auto materials = prepared && prepared->snapshot == snapshot ? prepared->geometry.materials : nullptr;
            const bool can_edit = session.generation() == snapshot->read_generation && materials &&
                !materials->materials.empty() && materials->materials.front().source_prepared;
            const auto model_slot = material_binding ? std::optional{material_binding->slot} : std::nullopt;
            if (auto edit = material_details->draw(
                    inspector, language, model_slot, can_edit, material_update.valid(), material_failure);
                edit && *edit != material_draft) {
                cancel_material_images();
                material_draft = std::move(*edit);
                material_failure = {};
                material_update.cancel();
                material_update =
                    start_preview_geometry(jobs, catalog, pipelines, snapshot, inspected_material, material_draft);
            }
            return;
        }
        if (material_binding) {
            return;
        }
        if (!ImGui::BeginTabBar("##preview-details-tabs")) {
            return;
        }
        const auto *particles = prepared && prepared->geometry.scene_source &&
                prepared->geometry.scene_source->particle_preview && prepared->geometry.scene &&
                prepared->geometry.scene->effects
            ? prepared->geometry.scene_source.get()
            : nullptr;
        if (ImGui::BeginTabItem(text("ui.RenderWorkspace.details").c_str())) {
            ui::detail(label.c_str());
            if (particles) {
                draw_particle_details(*particles,
                    view.frame_state(),
                    *prepared->geometry.scene->effects,
                    inspector,
                    source_installation.get(),
                    language,
                    false);
            } else if (prepared) {
                const auto &counts = prepared->geometry.statistics;
                const auto info = localization::render(
                    localization::message("ui.PreviewTab.geometry_counts", {counts.vertices, counts.triangles}),
                    language);
                ui::detail(info.c_str());
                if (prepared->geometry.unindexed_meshes) {
                    const auto warning = localization::render(
                        localization::message("ui.PreviewTab.index_missing", {prepared->geometry.unindexed_meshes}),
                        language);
                    ImGui::TextWrapped("%s", warning.c_str());
                }
            }
            if (animation()) {
                const auto placeholder = text("ui.PreviewTab.bind_model");
                ImGui::SetNextItemWidth(-1.0F);
                if (ImGui::BeginCombo(
                        "##model-binding", binding_name.empty() ? placeholder.c_str() : binding_name.c_str())) {
                    for (const auto &tab : tabs) {
                        if (tab->view.published_input() && !tab->material_binding &&
                            source<asset::SourceModel>(tab->snapshot)) {
                            ImGui::PushID(tab->id.c_str());
                            if (ImGui::Selectable(tab->label.c_str())) {
                                bind_animation(*tab);
                            }
                            ImGui::PopID();
                        }
                    }
                    ImGui::EndCombo();
                }
                if (!animation_failure.code.empty()) {
                    ImGui::TextWrapped("%s", localization::render(animation_failure.message, language).c_str());
                }
            }
            ImGui::EndTabItem();
        }
        if (snapshot && !animation() &&
            ImGui::BeginTabItem(text("ui.PreviewTab.materials").c_str(),
                nullptr,
                reveal_materials ? ImGuiTabItemFlags_SetSelected : 0)) {
            reveal_materials = false;
            if (particles) {
                draw_particle_details(*particles,
                    view.frame_state(),
                    *prepared->geometry.scene->effects,
                    inspector,
                    source_installation.get(),
                    language,
                    true);
            } else if (prepared && prepared->snapshot == snapshot &&
                (prepared->geometry.model_source || prepared->geometry.composition_source ||
                    !model_materials.parts().empty())) {
                apply_material_actions(model_materials.draw(language));
            } else if (!source<asset::SourceModel>(snapshot)) {
                inspector.draw_material(*snapshot, language);
            }
            ImGui::EndTabItem();
        }
        auto &tree = skeleton_tree;
        tree.hovered.reset();
        if (const auto *bones = skeleton()) {
            if (const auto picked = view.take_bone_pick(); picked && *picked < bones->bones.size()) {
                tree.selected = picked;
                tree.search.clear();
                tree.reveal = true;
            }
            if (ImGui::BeginTabItem(
                    text("ui.PreviewTab.skeleton").c_str(), nullptr, tree.reveal ? ImGuiTabItemFlags_SetSelected : 0)) {
                draw_skeleton(*bones);
                ImGui::EndTabItem();
            }
            view.highlight_bone(tree.hovered ? tree.hovered : tree.selected);
        }
        const auto *scene = prepared ? prepared->geometry.scene.get() : nullptr;
        const auto model = prepared ? source<asset::SourceModel>(prepared->snapshot) : nullptr;
        if ((scene && scene->collision) || (model && model->physics_diagnostic)) {
            const bool reveal = view.take_collision_pick();
            if (ImGui::BeginTabItem(
                    text("ui.Collision.physics").c_str(), nullptr, reveal ? ImGuiTabItemFlags_SetSelected : 0)) {
                if (scene && scene->collision) {
                    if (ImGui::BeginChild("##physics-scroll")) {
                        draw_physics(inspector, *scene->collision, reveal);
                    }
                    ImGui::EndChild();
                } else {
                    ImGui::TextWrapped(
                        "%s", localization::render(model->physics_diagnostic->message, language).c_str());
                }
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();
    }

    void PreviewTab::draw_physics(Inspection &inspector, const pipeline::CollisionDisplay &layer, bool reveal) {
        const auto &physics = *layer.source;
        const auto label_for = [](const asset::AssetRef &ref) {
            return ref.native_key.value_or(ref.asset_id);
        };
        if (physics.ragdoll) {
            ImGui::TextWrapped("Ragdoll · %s", label_for(*physics.ragdoll).c_str());
        } else {
            ui::detail(text("ui.Collision.direct").c_str());
        }
        ImGui::TextWrapped("PhysicsAsset · %s", label_for(physics.source).c_str());
        ImGui::TextWrapped(
            "%s", text(physics.model_from_physics ? "ui.Collision.aligned" : "ui.Collision.unaligned").c_str());
        if (ImGui::Button(text("ui.Collision.original").c_str())) {
            inspector.show_asset(physics.source, source_installation.get(), true);
        }
        const auto select = [&](std::uint32_t index, const std::string &name, const std::string &type) {
            ImGui::PushID(static_cast<int>(index));
            const bool selected = view.selected_collision() == index;
            if (ImGui::Selectable(std::format("{} · {} {}", index, name, type).c_str(), selected)) {
                view.select_collision(selected ? 0 : index);
            }
            if (reveal && selected) {
                ImGui::SetScrollHereY();
            }
            ImGui::PopID();
            return selected;
        };
        std::uint32_t index = 0;
        ImGui::SeparatorText(text("ui.Collision.geometry").c_str());
        for (const auto &body : physics.bodies) {
            if (select(++index, body.name, body.shape)) {
                ImGui::TextWrapped("%s  %.3f, %.3f, %.3f",
                    text("ui.Collision.position").c_str(),
                    body.position[0],
                    body.position[1],
                    body.position[2]);
                if (body.radius) {
                    ImGui::Text("%s  %.3f", text("ui.Collision.radius").c_str(), *body.radius);
                }
                if (body.triangles.empty()) {
                    ImGui::TextWrapped("%s", text("ui.Collision.geometry_unavailable").c_str());
                }
            }
        }
        ImGui::SeparatorText(text("ui.Collision.constraints").c_str());
        for (const auto &constraint : physics.constraints) {
            if (select(++index, constraint.name, constraint.type)) {
                for (unsigned i = 0; i < 2; ++i) {
                    const auto body = constraint.bodies[i];
                    ImGui::TextWrapped("%s  %u · %s",
                        text(i ? "ui.Collision.bodyB" : "ui.Collision.bodyA").c_str(),
                        body + 1,
                        physics.bodies[body].name.c_str());
                }
                if (constraint.angle_limits) {
                    ImGui::TextWrapped("%s  %.3f – %.3f",
                        text("ui.Collision.limits").c_str(),
                        (*constraint.angle_limits)[0],
                        (*constraint.angle_limits)[1]);
                }
            }
        }
    }

    void PreviewTab::update_skeleton_rows(const asset::SkeletonData &skeleton) {
        const auto &bones = skeleton.bones;
        auto &tree = skeleton_tree;
        std::vector<std::vector<std::uint32_t>> children(bones.size());
        for (std::uint32_t index = skeleton.root_count; index < bones.size(); ++index) {
            children[*bones[index].parent].push_back(index);
        }

        const bool filtering = !tree.search.empty();
        std::vector<bool> matches(bones.size(), !filtering), visible(bones.size(), !filtering);
        if (filtering) {
            const auto lowercase = [](unsigned char ch) {
                return std::tolower(ch);
            };
            for (std::size_t index = bones.size(); index-- > 0;) {
                const auto &bone = bones[index];
                const auto contains = [&](std::string_view value) {
                    return !std::ranges::search(value, tree.search, {}, lowercase, lowercase).empty();
                };
                matches[index] = (bone.name && contains(*bone.name)) || contains(bone.identifier);
                visible[index] = visible[index] || matches[index];
                if (visible[index] && bone.parent) {
                    visible[*bone.parent] = true;
                }
            }
        }

        tree.rows.clear();
        std::vector<std::pair<std::uint32_t, std::uint32_t>> pending;
        for (auto index = skeleton.root_count; index-- > 0;) {
            pending.emplace_back(index, 0);
        }
        while (!pending.empty()) {
            const auto [bone, depth] = pending.back();
            pending.pop_back();
            if (!visible[bone]) {
                continue;
            }
            tree.rows.push_back({bone, depth, !filtering && !children[bone].empty(), !matches[bone]});
            if (filtering || tree.expanded[bone]) {
                for (const auto child : std::views::reverse(children[bone])) {
                    pending.emplace_back(child, depth + 1);
                }
            }
        }
        tree.rows_dirty = false;
    }

    void PreviewTab::draw_skeleton(const asset::SkeletonData &skeleton) {
        auto &tree = skeleton_tree;
        if (tree.expanded.empty()) {
            tree.expanded.resize(skeleton.bones.size());
            std::fill_n(tree.expanded.begin(), skeleton.root_count, true);
        }
        if (tree.reveal && tree.selected) {
            for (auto parent = skeleton.bones[*tree.selected].parent; parent; parent = skeleton.bones[*parent].parent) {
                tree.expanded[*parent] = true;
            }
            tree.rows_dirty = true;
        }
        ImGui::SetNextItemWidth(-1.0F);
        if (ImGui::InputTextWithHint("##bone-search", text("ui.PreviewTab.search_bones").c_str(), &tree.search)) {
            tree.rows_dirty = true;
            ImGui::SetNextWindowScroll({-1.0F, 0.0F});
        }
        if (tree.rows_dirty) {
            update_skeleton_rows(skeleton);
        }

        if (ImGui::BeginChild("##bone-tree", {}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) {
            if (tree.rows.empty()) {
                ImGui::TextDisabled("%s", text("ui.PreviewTab.no_matching_bones").c_str());
            }
            const float indent_step = ImGui::GetFontSize() * .7F;
            ImGuiListClipper clip;
            clip.Begin(static_cast<int>(tree.rows.size()));
            if (tree.reveal && tree.selected) {
                const auto row = std::ranges::find(tree.rows, *tree.selected, &SkeletonTree::Row::bone);
                if (row != tree.rows.end()) {
                    clip.IncludeItemByIndex(static_cast<int>(row - tree.rows.begin()));
                }
            }
            while (clip.Step()) {
                for (int index = clip.DisplayStart; index < clip.DisplayEnd; ++index) {
                    const auto &row = tree.rows[index];
                    const auto &bone = skeleton.bones[row.bone];
                    auto flags = ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth;
                    flags |= row.branch ? ImGuiTreeNodeFlags_OpenOnArrow : ImGuiTreeNodeFlags_Leaf;
                    if (tree.selected == row.bone) {
                        flags |= ImGuiTreeNodeFlags_Selected;
                    }
                    const float indent = indent_step * static_cast<float>(row.depth);
                    if (row.depth > 0) {
                        ImGui::Indent(indent);
                    }
                    if (row.ancestor_only) {
                        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                    }
                    ImGui::PushID(static_cast<int>(row.bone));
                    if (row.branch) {
                        ImGui::SetNextItemOpen(tree.expanded[row.bone]);
                    }
                    const auto &name = bone.name ? *bone.name : bone.identifier;
                    const bool open = ImGui::TreeNodeEx("##bone", flags, "%s", name.c_str());
                    if (ImGui::IsItemHovered()) {
                        if (ImGui::CalcTextSize(name.c_str()).x + indent + ImGui::GetFrameHeight() >
                            ImGui::GetWindowWidth()) {
                            ImGui::SetItemTooltip("%s", name.c_str());
                        }
                        tree.hovered = row.bone;
                    }
                    if (tree.reveal && tree.selected == row.bone) {
                        ImGui::SetScrollHereY();
                        tree.reveal = false;
                    }
                    if (ImGui::IsItemToggledOpen()) {
                        tree.expanded[row.bone] = open;
                        tree.rows_dirty = true;
                    } else if (ImGui::IsItemClicked() ||
                        (ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_Enter))) {
                        tree.selected = tree.selected == row.bone ? std::nullopt : std::optional{row.bone};
                    }
                    ImGui::PopID();
                    if (row.ancestor_only) {
                        ImGui::PopStyleColor();
                    }
                    if (row.depth > 0) {
                        ImGui::Unindent(indent);
                    }
                }
            }
        }
        ImGui::EndChild();
    }

    void PreviewTab::draw_timeline() {
        const auto &clip = animation()->data.animation;
        const auto last = static_cast<float>(clip.last_frame());
        if (!ImGui::BeginTabBar("##preview-animation-tabs")) {
            return;
        }
        if (ImGui::BeginTabItem(text("ui.PreviewTab.timeline").c_str())) {
            const auto action = text(playing ? "ui.PreviewTab.pause" : "ui.PreviewTab.play");
            ImGui::BeginDisabled(!binding || clip.last_frame() == 0);
            if (ImGui::Button(action.c_str())) {
                playing = !playing;
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-1.0F);
            const auto counter = std::format("%.0f / {}", clip.last_frame());
            if (ImGui::SliderFloat("##animation-frame", &frame, 0.0F, last, counter.c_str())) {
                playing = false;
                pose_dirty = true;
            }
            const auto width = ImGui::GetContentRegionAvail().x;
            if (width >= ImGui::GetFrameHeight()) {
                ImGui::InvisibleButton("##clip-range", {width, ImGui::GetFrameHeight()});
                const auto min = ImGui::GetItemRectMin();
                const auto max = ImGui::GetItemRectMax();
                if (ImGui::IsItemActive() && last > 0.0F) {
                    frame = std::round(std::clamp((ImGui::GetIO().MousePos.x - min.x) / width, 0.0F, 1.0F) * last);
                    playing = false;
                    pose_dirty = true;
                }
                const auto x_at = [&](float frame_position) {
                    return min.x + width * std::clamp(frame_position / std::max(1.0F, last), 0.0F, 1.0F);
                };
                auto &draw = *ImGui::GetWindowDrawList();
                const float scale = ImGui::GetWindowViewport()->DpiScale;
                const float rounding = ImGui::GetStyle().FrameRounding;
                draw.AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_Header), rounding);
                draw.AddRect(min, max, ImGui::GetColorU32(ImGuiCol_Border), rounding);
                draw.PushClipRect(min, max, true);
                draw.AddText({min.x + 8.0F * scale, min.y + ImGui::GetStyle().FramePadding.y},
                    ImGui::GetColorU32(ImGuiCol_Text),
                    label.c_str());
                for (const auto &event : clip.events) {
                    const float x = x_at(event.frame);
                    draw.AddLine({x, max.y - 7.0F * scale}, {x, max.y}, ImGui::GetColorU32(ImGuiCol_TextDisabled));
                }
                const float head = std::clamp(x_at(frame), min.x + scale, max.x - scale);
                draw.AddLine({head, min.y}, {head, max.y}, ImGui::GetColorU32(ImGuiCol_NavCursor), 2.0F * scale);
                draw.PopClipRect();
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(text("ui.AnimationPanel.events").c_str())) {
            if (clip.events.empty()) {
                ui::detail(text("ui.PreviewTab.no_events").c_str());
            }
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(clip.events.size()));
            while (clipper.Step()) {
                for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index) {
                    const auto &event = clip.events[index];
                    ImGui::PushID(index);
                    const auto label = std::format(
                        "{:.2f}  {}", event.frame, event.identifier.value_or(std::to_string(event.identifier_index)));
                    if (ImGui::Selectable(label.c_str())) {
                        frame = std::clamp(event.frame, 0.0F, last);
                        playing = false;
                        pose_dirty = true;
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    void PreviewTab::draw(Inspection &inspector,
        std::span<const std::unique_ptr<PreviewTab>> tabs,
        const std::function<void()> &render_options) {
        if (original_asset && !snapshot) {
            if (failure.code.empty()) {
                ui::detail(text("ui.DataPreview.reading").c_str());
            } else {
                ImGui::TextWrapped("%s", localization::render(failure.message, language).c_str());
            }
            return;
        }
        if (texture_pane) {
            texture_pane->draw(language, failure);
            return;
        }
        if (!failure.code.empty() && (media || source<asset::SourceRecord>(snapshot))) {
            ImGui::TextWrapped("%s", localization::render(failure.message, language).c_str());
        }
        if (media) {
            media->draw_audio();
            return;
        }
        if (auto record = source<asset::SourceRecord>(snapshot)) {
            if (original_asset) {
                if (!original_asset_view) {
                    original_asset_view = std::make_unique<OriginalAssetView>(jobs);
                }
                original_asset_view->draw(std::move(record), language, [&](const asset::AssetRef &target) {
                    inspector.show_asset(target, source_installation.get());
                });
            } else if (snapshot->view_id == "builtin.view.data" || record->data) {
                if (record->particles &&
                    ImGui::CollapsingHeader(text("ui.Effect.root").c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
                    if (ImGui::BeginChild(
                            "##particle-components", ImVec2{0, ImGui::GetContentRegionAvail().y * .45f})) {
                        draw_particle_components(record->particles->components, {}, language);
                    }
                    ImGui::EndChild();
                }
                if (!record_inspection) {
                    record_inspection = std::make_unique<RecordInspection>(jobs);
                }
                record_inspection->draw(std::move(record), language, [&](const asset::AssetRef &target) {
                    inspector.show_asset(target, source_installation.get());
                });
            } else {
                ImGui::TextUnformatted(snapshot->display_name.c_str());
                if (record->data_failure) {
                    ImGui::TextWrapped("%s", localization::render(record->data_failure->message, language).c_str());
                }
                if (!snapshot->record_metadata.empty()) {
                    ImGui::TextUnformatted(snapshot->record_metadata.c_str());
                }
                if (ImGui::CollapsingHeader("Hex") && !snapshot->record_hex.empty()) {
                    ImGui::TextUnformatted(snapshot->record_hex.c_str());
                }
                if (!snapshot->display_text.empty()) {
                    ImGui::TextWrapped("%s", snapshot->display_text.c_str());
                }
            }
            return;
        }
        const auto *clip = animation();
        const int draw_frame = ImGui::GetFrameCount();
        if (last_visible_frame + 1 != draw_frame) {
            playing = false;
        }
        last_visible_frame = draw_frame;
        if (playing && clip) {
            const auto &document = clip->data.animation;
            frame = std::fmod(
                frame + ImGui::GetIO().DeltaTime * document.framerate, static_cast<float>(document.sample_count()));
            pose_dirty = true;
        }
        if (!failure.code.empty() && (!snapshot || assembly)) {
            if (ImGui::Button(text("ui.Loading.retry").c_str())) {
                if (snapshot) {
                    snapshot.reset();
                    failure = {};
                    begin_notice();
                } else if (session.retry(failure)) {
                    failure = {};
                    jobs.manage(session.task().view());
                }
            }
        }
        const auto feedback = load_feedback();
        layout.draw(
            [&] {
            view.draw(render_options,
                clip && !animation_model ? text("ui.PreviewTab.bind_model") : std::string{},
                notice || !failure.code.empty() ? &feedback : nullptr);
        },
            [&] {
            if (snapshot) {
                draw_details(inspector, tabs);
            } else {
                ui::detail(label.c_str());
            }
        },
            clip ? PreviewLayout::Draw([&] {
            draw_timeline();
        })
                 : PreviewLayout::Draw{},
            language);
    }
}

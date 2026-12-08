#include <qcodex/diagnostics/log.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/vulkan/command_batch.hpp>
#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include <qcodex/preview/capture_settings.hpp>
#include <qcodex/preview/scene_plan.hpp>
#include <qcodex/preview/lighting.hpp>
#include "viewport_item.hpp"
#include "render_controller.hpp"
#include "catalog/geometry_preview.hpp"
#include "material_scene.hpp"
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
#include <QtQuick/qsgtexture_platform.h>
#include <QtCore/qscopeguard.h>
#include <QCursor>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QFocusEvent>
#include <Windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>
#include <set>
#include <tuple>
#include <utility>

namespace qcodex::desktop {
    /** @brief GUI 线程上的右键捕获与光标寿命；相机转向统一由 Qt 鼠标事件驱动。 */
    struct ViewportItem::Navigation final : QObject {
        ViewportItem &item;
        QPointer<QQuickWindow> capture_window;
        bool active = false, physical_pointer = false;
        QPoint restore_position;
        explicit Navigation(ViewportItem &value) : QObject(&value), item(value) {}
        ~Navigation() override {
            stop(false);
        }
        bool start(const QMouseEvent &event) {
            stop();
            capture_window = item.window();
            if (!capture_window) {
                return false;
            }
            physical_pointer = event.spontaneous() && capture_window->isVisible();
            restore_position = event.globalPosition().toPoint();
            active = true;
            capture_window->installEventFilter(this);
            item.setCursor(Qt::BlankCursor);
            return true;
        }
        void stop(bool restore_cursor = true) {
            if (!active) {
                return;
            }
            const bool restore = restore_cursor && physical_pointer && capture_window && capture_window->isActive();
            active = false;
            if (capture_window) {
                capture_window->removeEventFilter(this);
            }
            capture_window.clear();
            item.unsetCursor();
            if (restore) {
                QCursor::setPos(restore_position);
            }
            physical_pointer = false;
        }
        /** @brief 仅复位真实鼠标；基准同步到复位点，使随后的复位事件产生零旋转。 */
        void recenter(const QMouseEvent &event) {
            if (!physical_pointer || !event.spontaneous()) {
                return;
            }
            const auto bounds = item.boundingRect();
            if (bounds.width() < 32 || bounds.height() < 32 ||
                bounds.adjusted(8, 8, -8, -8).contains(event.position())) {
                return;
            }
            const auto center = item.mapToGlobal(bounds.center()).toPoint();
            item.drag_position = item.mapFromGlobal(center);
            QCursor::setPos(center);
        }
        bool eventFilter(QObject *object, QEvent *event) override {
            if (object == capture_window &&
                (event->type() == QEvent::WindowDeactivate || event->type() == QEvent::Hide ||
                    event->type() == QEvent::Close || event->type() == QEvent::Resize)) {
                item.stop_navigation(false);
            }
            return false;
        }
    };
    class ViewportNode final : public QObject, public QSGNode {
    public:
        static bool open(ViewportItem &item, ViewportNode *&operation_output, diagnostics::Failure &operation_failure) {
            auto bridge = item.bridge;
            auto window = item.window();
            bridge->require_submission_thread();
            const auto resource =
                window->rendererInterface()->getResource(window, QSGRendererInterface::DeviceResource);
            if (!resource || *static_cast<VkDevice *>(resource) != bridge->context(window)->device()) {
                operation_failure = diagnostics::Failure{"vulkan_device_mismatch",
                    localization::message(
                        "message.viewport-item.the_viewport_and_qt_window_do_not_share_one_vkdevice")};
                return false;
            }
            operation_output = new ViewportNode(item);
            return true;
        }
        explicit ViewportNode(ViewportItem &item)
            : item(&item), host_window(item.window()), bridge(item.bridge),
              native_context(item.bridge->context(item.window())), capture_frame(item.capture_frame_state) {
            connect(host_window, &QQuickWindow::beforeRendering, this, &ViewportNode::render, Qt::DirectConnection);
            connect(host_window, &QQuickWindow::frameSwapped, this, [this] {
                if (!this->item || !std::exchange(frame_recorded, false)) {
                    return;
                }
                sample_frame_rate();
                QMetaObject::invokeMethod(this->item,
                    [target = this->item,
                        generation = frame_generation,
                        frame = recorded_frame,
                        source = rendered_image_source,
                        revision = rendered_image_revision] {
                    if (!target || target->load_generation != generation) {
                        return;
                    }
                    target->swapped_frame = frame;
                    target->mark_load_stage(QStringLiteral("materialFrameSwappedMs"));
                    if (source && source == target->source_geometry && revision == source->image_revision()) {
                        target->mark_image_stage(QStringLiteral("imageFrameSwappedMs"));
                        source->notify_material_presented(revision);
                    }
                },
                    Qt::QueuedConnection);
            }, Qt::DirectConnection);
            item.node = this;
        }
        ~ViewportNode() override {
            try {
                this->bridge->require_submission_thread();
                retire(std::move(material), std::move(pending_material), std::move(material_textures));
                for (auto &old : retired) {
                    old.fence->wait();
                }
                retired.clear();
            } catch (const vulkan::Error &error) {
                QCODEX_LOG_WARNING("Vulkan", vulkan::failure(error), "viewport retirement");
            }
            clear_texture_node();
            material_textures.clear();
            this->material.reset();
            pending_material.reset();
        }
        bool matches(const ViewportItem &item) const {
            return item.bridge == this->bridge && item.window() == host_window;
        }
        bool sync(diagnostics::Failure &operation_failure) try {
            QCODEX_MEASURE_SCOPE(Desktop::Viewport::Sync);
            this->bridge->require_submission_thread();
            if (!this->item) {
                return true;
            }
            collect_retired();
            frame_generation = this->item->load_generation;
            view_revision = this->item->view_revision;
            path_sample_target = static_cast<std::uint32_t>(this->item->path_sample_goal);
            denoise_options = this->item->denoise_options();
            const auto material_display = this->item->requested_material_display();
            if (material_display != preview::MaterialDisplay::native) {
                denoise_options.enabled = false;
            }
            visible = this->item->isVisible();
            document_id = this->item->geometry_id.toStdString();
            diagnostic_task = this->item->source_geometry
                ? this->item->source_geometry->property("qcodexDiagnosticTask").toString().toStdString()
                : std::string{};
            source_snapshot = this->item->source_geometry;
            image_revision_snapshot = this->item->material_image_revision;
            recorded_frame = std::max(recorded_frame, this->item->recorded_frame);
            const auto scale = host_window->effectiveDevicePixelRatio();
            const VkExtent2D size{static_cast<std::uint32_t>(std::ceil(this->item->width() * scale)),
                static_cast<std::uint32_t>(std::ceil(this->item->height() * scale))};
            const auto frame_count = static_cast<std::uint32_t>(host_window->graphicsStateInfo().framesInFlight);
            this->size = size;
            std::copy_n(this->item->matrix.constData(), matrix.size(), matrix.begin());
            const auto inverse = this->item->matrix.inverted();
            std::copy_n(inverse.constData(), this->inverse.size(), this->inverse.begin());
            lighting = this->item->frame_lighting();
            if (material_display == preview::MaterialDisplay::native) {
                lighting.material_view = static_cast<std::uint32_t>(this->item->material_view());
            }
            surface_mode =
                !this->item->use_materials || this->item->selected_surface_mode == render::SurfaceMode::normals
                ? render::SurfaceMode::lit
                : this->item->selected_surface_mode;
            display_flags = this->item->active_display_flags;
            if (material_display != preview::MaterialDisplay::native &&
                this->item->selected_technique == render::Technique::path_tracing) {
                surface_mode = render::SurfaceMode::lit;
                display_flags &= ~render::display_facing;
            }
            this->mesh_states = this->item->source_geometry ? this->item->source_geometry->mesh_states()
                                                            : std::vector<render::MeshViewState>{};
            const auto collision_mode = this->item->collision_mode_value;
            collision_selection = static_cast<std::uint32_t>(this->item->collision_selection_value);
            sky_sample = this->item->sky_sample_value;
            map_time = this->item->map_weather_time_value;
            map_surface_weather.reset();
            map_weather_row.reset();
            map_regional_rain.clear();
            map_weather_geometry.reset();
            map_sky_atlas_override.reset();
            if (material_display == preview::MaterialDisplay::native &&
                this->item->selected_technique == render::Technique::forward && this->item->source_geometry) {
                map_weather_geometry = this->item->source_geometry->scene();
                map_surface_weather = this->item->map_surface_weather().value_or(std::array<float, 3>{});
                if (map_weather_geometry) {
                    if (this->item->map_weather_row_value >= 0) {
                        map_weather_row = static_cast<std::uint32_t>(this->item->map_weather_row_value);
                    }
                    const auto phase = map_weather_geometry->weather_phase_for_time(map_weather_row, map_time).value_or(0.f);
                    map_regional_rain = map_weather_geometry->regional_rain_volumes(map_weather_row, phase);
                }
                if (const auto replay = this->item->map_environment_replay()) {
                    map_sky_atlas_override = replay->shader_atlas();
                }
            }
            if (collision_mode) {
                display_flags |= render::display_collision;
            }
            if (collision_mode == 2 && this->item->source_geometry && this->item->source_geometry->scene()) {
                const auto &meshes = this->item->source_geometry->scene()->meshes;
                std::size_t count = this->mesh_states.size();
                for (const auto &mesh : meshes) {
                    count = (std::max)(count, std::size_t(mesh.mesh) + 1);
                }
                this->mesh_states.assign(count, {false, false});
                display_flags &= ~(render::display_skeleton | render::display_normals | render::display_tangents);
            }
            const auto eye = this->item->camera.position();
            this->eye = {eye.x(), eye.y(), eye.z()};
            manual_lod = this->item->use_automatic_lod
                ? std::optional<std::uint32_t>{}
                : std::optional<std::uint32_t>{static_cast<std::uint32_t>(this->item->selected_manual_lod)};
            const bool enabled = this->item->source_geometry;
            auto candidate = enabled ? this->item->material_candidate : nullptr;
            if (candidate &&
                (!candidate->execution().fits(size, frame_count) ||
                    this->item->material_candidate_ticket != this->item->material_preparation.ticket())) {
                candidate.reset();
            }
            if (candidate_marker && candidate_marker_owner != candidate) {
                retired.push_back({{}, std::move(candidate_marker_owner), {}, std::move(candidate_marker)});
            }
            if (validation_owner != candidate) {
                validation_owner.reset();
            }
            auto pending = candidate && !candidate->execution().ready() ? candidate : nullptr;
            if (pending != pending_material) {
                retire({}, std::move(pending_material), {});
                pending_material = std::move(pending);
            }
            if (candidate && candidate->execution().ready()) {
                // Upload commands from the previous Qt frame must complete before
                // publishing the current ticket or retiring its visible predecessor.
                if (candidate_marker_owner != candidate) {
                    candidate_marker = std::make_unique<vulkan::CommandBatch>(native_context);
                    candidate_marker->submit();
                    candidate_marker_owner = candidate;
                }
                if (!candidate_marker->wait_for(0)) {
                    QMetaObject::invokeMethod(this->item, &QQuickItem::update, Qt::QueuedConnection);
                    candidate.reset();
                }
            }
            if (candidate && candidate->execution().ready()) {
                if (this->item->validated_candidate != candidate) {
                    if (validation_owner != candidate) {
                        validation_owner = candidate;
                        QMetaObject::invokeMethod(this->item,
                            [target = this->item, candidate, ticket = this->item->material_candidate_ticket] {
                            if (target) {
                                target->validate_material_candidate(candidate, ticket);
                            }
                        },
                            Qt::QueuedConnection);
                    }
                    candidate.reset();
                }
            }
            if (candidate && candidate->execution().ready()) {
                this->item->material_renderer = candidate;
                candidate->execution().publish_shared_resources();
                this->item->material_image_revision = this->item->candidate_image_revision;
                this->item->material_candidate.reset();
                this->item->validated_candidate.reset();
                validation_owner.reset();
                candidate_marker.reset();
                candidate_marker_owner.reset();
                this->item->is_preparing_material = false;
                image_revision_snapshot = this->item->material_image_revision;
                QMetaObject::invokeMethod(this->item, [target = this->item, generation = frame_generation] {
                    if (target && target->load_generation == generation) {
                        target->mark_image_stage(QStringLiteral("uploadCompletedMs"));
                        target->mark_load_stage(QStringLiteral("uploadCompletedMs"));
                        emit target->materialChanged();
                    }
                }, Qt::QueuedConnection);
            }
            auto next = enabled ? this->item->material_renderer : nullptr;
            // Keep the predecessor available for immutable resource reuse, but its
            // output no longer represents the newly published document geometry.
            if (next && next->geometry() != this->item->source_geometry->scene()) {
                next.reset();
            }
            if (next && this->item->source_geometry->scene() == next->geometry()) {
                material_mesh_states = this->mesh_states;
                this->pose = this->item->source_geometry->pose();
            } else {
                this->pose.reset();
            }
            if (next != this->material) {
                clear_texture_node();
                retire(std::move(material), {}, std::move(material_textures));
                material_textures.clear();
                this->material = std::move(next);
                submitted_samples.assign(this->material ? this->material->execution().frame_slots() : 0, 0);
                completed_samples = submitted_samples;
                submitted_slots.assign(submitted_samples.size(), false);
                if (this->material) {
                    for (std::uint32_t slot = 0; slot < this->material->execution().frame_slots(); ++slot) {
                        const vulkan::Image *output;
                        if (!this->material->execution().output(slot, output, operation_failure)) {
                            return false;
                        }
                        auto *wrapper = QNativeInterface::QSGVulkanTexture::fromNative(output->handle(),
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            host_window,
                            QSize(static_cast<int>(output->size().width), static_cast<int>(output->size().height)));
                        if (!wrapper) {
                            operation_failure = diagnostics::Failure{"viewport_unavailable",
                                qcodex::localization::message(
                                    "message.viewport-item.qt_could_not_wrap_the_material_scene_output")};
                            return false;
                        }
                        material_textures.emplace_back(wrapper);
                    }
                }
            }
            if (this->item->source_geometry) {
                QMetaObject::invokeMethod(this->item, [item = this->item, size, frame_count] {
                    if (item) {
                        item->prepare_materials(size, frame_count);
                    }
                }, Qt::QueuedConnection);
            }
            const auto color = this->item->map_scene_active() ? QColor(Qt::black) : this->item->background_color;
            background = {color.redF(), color.greenF(), color.blueF(), color.alphaF()};
            // Establish a valid material before Qt's preprocess; beforeRendering
            // chooses the output belonging to the fence-retired current frame slot.
            if (this->material && !material_textures.empty()) {
                setTexture(material_textures.front().get());
            } else {
                clear_texture_node();
            }
            setRect(0, 0, this->item->width(), this->item->height());

            return true;
        } catch (const vulkan::Error &error) {
            operation_failure = vulkan::failure(error);
            return false;
        }

    private:
        void collect_retired() {
            QCODEX_MEASURE_SCOPE(Desktop::Viewport::CollectRetired);
            std::erase_if(retired, [](const auto &old) {
                return old.fence->wait_for(0).has_value();
            });
        }
        /** @brief 标记之前提交到共享队列的全部使用；fence 完成后只在 Qt 渲染线程销毁纹理包装。 */
        void retire(std::shared_ptr<PreparedMaterialScene> visible,
            std::shared_ptr<PreparedMaterialScene> uploading,
            std::vector<std::unique_ptr<QSGTexture>> textures) {
            if (!visible && !uploading && textures.empty()) {
                return;
            }
            auto fence = std::make_unique<vulkan::CommandBatch>(native_context);
            fence->submit();
            retired.push_back({std::move(visible), std::move(uploading), std::move(textures), std::move(fence)});
        }
        void clear_texture_node() {
            if (texture_node) {
                removeChildNode(texture_node);
                delete texture_node;
                texture_node = nullptr;
            }
        }
        void setTexture(QSGTexture *texture) {
            if (!texture_node) {
                texture_node = new QSGSimpleTextureNode();
                texture_node->setOwnsTexture(false);
                texture_node->setFiltering(QSGTexture::Linear);
                texture_node->setRect(target_rect);
                appendChildNode(texture_node);
            }
            texture_node->setTexture(texture);
        }
        void setRect(qreal x, qreal y, qreal width, qreal height) {
            target_rect = {x, y, width, height};
            if (texture_node) {
                texture_node->setRect(target_rect);
            }
        }
        void sample_frame_rate() {
            const auto now = std::chrono::steady_clock::now();
            const bool restart = last_frame == decltype(last_frame){} || now - last_frame >= std::chrono::seconds(2) ||
                sample_generation != frame_generation;
            last_frame = now;
            double fps = -1;
            if (restart) {
                sample_start = now;
                sample_frames = 0;
                sample_generation = frame_generation;
            } else {
                ++sample_frames;
                const auto seconds = std::chrono::duration<double>(now - sample_start).count();
                if (seconds < .5) {
                    return;
                }
                fps = std::round(double(sample_frames) / seconds * 10) / 10;
                sample_start = now;
                sample_frames = 0;
            }
            // Only publish a half-second sample (or a new activity window). The
            // single-shot idle reset never schedules continuous viewport updates.
            QMetaObject::invokeMethod(this->item,
                [item = this->item, node = QPointer<ViewportNode>(this), generation = sample_generation, fps] {
                if (item && node && item->node == node && item->load_generation == generation && item->isVisible()) {
                    item->publish_frame_rate(fps);
                }
            },
                Qt::QueuedConnection);
        }
        void render() {
            collect_retired();
            if (!this->item || !visible || failed) {
                return;
            }
            const measurement::Association association([this] {
                return measurement::Correlation{diagnostic_task, document_id, frame_generation, recorded_frame + 1};
            });

            QCODEX_MEASURE_SCOPE(Desktop::Viewport::Record);
            if (diagnostics::Failure frame_failure; ![&]() -> bool {
                try {
                    this->bridge->require_submission_thread();
                    host_window->beginExternalCommands();
                    const auto external = qScopeGuard([this] {
                        host_window->endExternalCommands();
                    });
                    const auto resource = host_window->rendererInterface()->getResource(
                        host_window, QSGRendererInterface::CommandListResource);
                    if (!resource) {
                        frame_failure = diagnostics::Failure{"viewport_unavailable",
                            qcodex::localization::message(
                                "message.viewport-item.qt_has_no_recording_vulkan_command_buffer")};
                        return false;
                    }
                    const auto slot = static_cast<std::uint32_t>(host_window->graphicsStateInfo().currentFrameSlot);
                    if (slot < completed_samples.size()) {
                        completed_samples[slot] = submitted_samples[slot];
                        if (submitted_slots[slot] && material) {
                            material->execution().publish_shared_resources(slot);
                        }
                    }
                    std::optional<vulkan::DebugRegion> diagnostic;
                    if (native_context->api().vkCmdBeginDebugUtilsLabelEXT) {
                        const auto id = measurement::correlation();
                        const auto label = "QCoDex task=" + id.task + " document=" + id.document +
                            " generation=" + std::to_string(id.generation) + " frame=" + std::to_string(id.frame);
                        diagnostic.emplace(*native_context, *static_cast<VkCommandBuffer *>(resource), label.c_str());
                    }
                    if (pending_material) {
                        if (!pending_material->execution().record_uploads(*static_cast<VkCommandBuffer *>(resource),
                                slot,
                                frame_failure,
                                std::chrono::milliseconds(material ? 1 : 3))) {
                            return false;
                        }

                        if (pending_material->execution().upload_statistics().bytes) {
                            QMetaObject::invokeMethod(this->item, [target = this->item, generation = frame_generation] {
                                if (target && target->load_generation == generation) {
                                    target->mark_load_stage(QStringLiteral("uploadStartedMs"));
                                    target->mark_image_stage(QStringLiteral("uploadStartedMs"));
                                }
                            }, Qt::QueuedConnection);
                        }
                        QMetaObject::invokeMethod(this->item,
                            [target = this->item,
                                owner = pending_material,
                                generation = frame_generation,
                                metrics = pending_material->execution().upload_statistics()] {
                            if (target && target->load_generation == generation &&
                                (target->material_candidate == owner || target->material_renderer == owner)) {
                                const bool advanced = target->upload_metrics_owner.lock() != owner ||
                                    target->upload_metrics.bytes != metrics.bytes;
                                target->upload_metrics = metrics;
                                target->upload_metrics_owner = owner;
                                if (advanced && target->source_geometry && metrics.planned_bytes) {
                                    if (const auto notice = target->source_geometry->loading_notice()) {
                                        if (notice->Snapshot().progress.stage_id != "render.frame") {
                                            notice->UpdateProgress({"render.upload",
                                                qcodex::localization::message("ui.Loading.upload"),
                                                "bytes",
                                                metrics.bytes,
                                                metrics.planned_bytes});
                                        }
                                    }
                                }
                            }
                        },
                            Qt::QueuedConnection);
                        QMetaObject::invokeMethod(this->item, &QQuickItem::update, Qt::QueuedConnection);
                    }
                    if (!this->material) {
                        return true;
                    }
                    std::optional<std::uint32_t> water_sun_history_updates;
                    if (slot < this->material->execution().frame_slots()) {
                        qcodex::render::PassStatistics validation;
                        const bool use_map_weather = map_weather_geometry &&
                            this->material->geometry() == map_weather_geometry &&
                            this->material->material_display() == preview::MaterialDisplay::native &&
                            this->material->matches_weather_resources(map_weather_row);
                        if (!this->material->record(*static_cast<VkCommandBuffer *>(resource),
                                slot,
                                render::FrameSnapshot{matrix,
                                    this->inverse,
                                    this->eye,
                                    manual_lod,
                                    material_mesh_states,
                                    surface_mode,
                                    lighting,
                                    display_flags,
                                    this->pose.get(),
                                    nullptr,
                                    slot < submitted_samples.size() && submitted_samples[slot] >= path_sample_target
                                        ? 0u
                                        : UINT32_MAX,
                                    denoise_options,
                                    path_sample_target,
                                    collision_selection,
                                    sky_sample,
                                    use_map_weather ? map_time : 0,
                                    use_map_weather ? map_surface_weather : std::nullopt,
                                    use_map_weather ? map_sky_atlas_override : std::nullopt,
                                    std::nullopt,
                                    use_map_weather
                                        ? std::optional{std::span<const render::MapRegionalRainVolume>(map_regional_rain)}
                                        : std::nullopt},
                                validation,
                                frame_failure)) {
                            return false;
                        }
                        const auto denoising = validation.denoise;
                        water_sun_history_updates = validation.water_sun_history_updates_remaining;
                        QMetaObject::invokeMethod(this->item,
                            [target = this->item,
                                current = this->material,
                                denoising,
                                water_sun_history_updates,
                                generation = frame_generation,
                                revision = view_revision,
                                image_revision = image_revision_snapshot] {
                            if (!target || target->material_renderer != current ||
                                target->load_generation != generation || target->view_revision != revision ||
                                target->material_image_revision != image_revision) {
                                return;
                            }
                            const auto timing = [](const std::optional<std::uint64_t> &value) -> QVariant {
                                return value ? QVariant::fromValue(qulonglong(*value)) : QVariant{};
                            };
                            const QVariantMap status{
                                {"requested", QString::fromUtf8(render::denoiser_name(denoising.requested))},
                                {"actual",
                                    denoising.actual ? QString::fromUtf8(render::denoiser_name(*denoising.actual))
                                                     : QString{}},
                                {"state", QString::fromUtf8(render::denoise_state_name(denoising.state))},
                                {"samples", denoising.samples},
                                {"enqueueNs", qulonglong(denoising.enqueue_ns)},
                                {"filterNs", timing(denoising.filter_ns)},
                                {"samplingNs", timing(denoising.sampling_ns)},
                                {"interopNs", timing(denoising.interop_ns)},
                                {"displayNs", timing(denoising.display_ns)},
                                {"error",
                                    denoising.failure
                                        ? QString::fromStdString(localization::render(denoising.failure->message))
                                        : QString{}}};
                            if (target->denoise_status_value != status) {
                                target->denoise_status_value = status;
                                emit target->denoiseStatusChanged();
                            }
                            if (denoising.state == render::DenoiseState::queued ||
                                water_sun_history_updates.value_or(0)) {
                                target->update();
                            }
                        },
                            Qt::QueuedConnection);
                        if (slot < submitted_samples.size()) {
                            if (validation.recorded_samples < submitted_samples[slot]) {
                                std::fill(completed_samples.begin(), completed_samples.end(), 0);
                            }
                            submitted_samples[slot] = static_cast<std::uint32_t>(validation.recorded_samples);
                            submitted_slots[slot] = true;
                        }
                    }

                    if (this->material && source_snapshot) {
                        rendered_image_source = source_snapshot;
                        rendered_image_revision = image_revision_snapshot;
                        QMetaObject::invokeMethod(this->item, [target = this->item, generation = frame_generation] {
                            if (target && target->load_generation == generation) {
                                target->mark_load_stage(QStringLiteral("materialFrameRecordedMs"));
                                target->mark_image_stage(QStringLiteral("imageFrameRecordedMs"));
                            }
                        }, Qt::QueuedConnection);
                    }
                    if (this->material->execution().technique() == render::Technique::path_tracing &&
                        !(display_flags & render::display_facing) &&
                        (surface_mode == render::SurfaceMode::lit || surface_mode == render::SurfaceMode::unlit)) {
                        const auto count =
                            completed_samples.empty() ? 0u : *std::ranges::min_element(completed_samples);
                        const auto current = this->material;
                        QMetaObject::invokeMethod(this->item,
                            [item = this->item,
                                current,
                                count,
                                generation = frame_generation,
                                revision = view_revision] {
                            if (!item || item->material_renderer != current || !item->material_rendered() ||
                                item->load_generation != generation || item->view_revision != revision) {
                                return;
                            }
                            if (item->path_sample_count != int(count)) {
                                item->path_sample_count = int(count);
                                emit item->pathProgressChanged();
                            }
                            if (count < std::uint32_t(item->path_sample_goal)) {
                                item->update();
                            }
                        },
                            Qt::QueuedConnection);
                    }
                    if (this->material && slot < material_textures.size()) {
                        setTexture(material_textures[slot].get());
                    }
                    if (texture_node) {
                        texture_node->markDirty(QSGNode::DirtyMaterial);
                    }
                    frame_recorded = true;
                    ++recorded_frame;
                    *capture_frame = {recorded_frame, frame_generation, view_revision, rendered_image_revision};
                    QMetaObject::invokeMethod(this->item,
                        [target = this->item,
                            frame = recorded_frame,
                            generation = frame_generation,
                            revision = view_revision,
                            weather = this->material->execution().recorded_frame().map_weather,
                            water_sun_history_updates,
                            image = rendered_image_revision] {
                        if (target && target->load_generation == generation) {
                            target->recorded_frame = frame;
                            target->recorded_generation = generation;
                            target->recorded_view_revision = revision;
                            target->recorded_map_weather = weather;
                            target->recorded_water_sun_history_updates = water_sun_history_updates;
                            target->recorded_image_revision = image;
                        }
                    },
                        Qt::QueuedConnection);
                    return true;
                } catch (const vulkan::Error &error) {
                    frame_failure = vulkan::failure(error);
                    return false;
                }
            }()) {
                failed = true;
                if (this->item) {
                    this->item->report_error(ui_text(frame_failure.message));
                }
            }
        }
        std::uint64_t rendered_image_revision = 0, image_revision_snapshot = 0, recorded_frame = 0;
        QPointer<GeometryPreview> rendered_image_source, source_snapshot;
        std::string diagnostic_task, document_id;
        bool visible = false;
        QPointer<ViewportItem> item;
        std::shared_ptr<const preview::GeometryPose> pose;
        QQuickWindow *host_window;
        VulkanBridge *bridge;
        std::shared_ptr<vulkan::Context> native_context;
        std::shared_ptr<ViewportCaptureFrame> capture_frame;
        QSGSimpleTextureNode *texture_node = nullptr;
        QRectF target_rect;
        struct Retired {
            std::shared_ptr<PreparedMaterialScene> visible, uploading;
            std::vector<std::unique_ptr<QSGTexture>> textures;
            std::unique_ptr<vulkan::CommandBatch> fence;
        };
        std::vector<Retired> retired;
        std::shared_ptr<PreparedMaterialScene> candidate_marker_owner;
        std::shared_ptr<PreparedMaterialScene> validation_owner;
        std::unique_ptr<vulkan::CommandBatch> candidate_marker;
        std::shared_ptr<PreparedMaterialScene> material;
        std::shared_ptr<PreparedMaterialScene> pending_material;
        std::vector<std::unique_ptr<QSGTexture>> material_textures;
        std::vector<std::uint32_t> submitted_samples, completed_samples;
        std::vector<bool> submitted_slots;
        VkExtent2D size{};
        render::Matrix matrix = render::identity_matrix;
        render::Matrix inverse = render::identity_matrix;
        std::array<float, 3> eye{};
        std::optional<std::uint32_t> manual_lod;
        std::vector<render::MeshViewState> mesh_states, material_mesh_states;
        std::uint32_t collision_selection = 0;
        float sky_sample = 0;
        double map_time = 0;
        std::optional<std::uint32_t> map_weather_row;
        std::optional<std::array<float, 3>> map_surface_weather;
        std::vector<render::MapRegionalRainVolume> map_regional_rain;
        std::optional<std::uint32_t> map_sky_atlas_override;
        std::shared_ptr<const preview::SceneGeometry> map_weather_geometry;
        render::SceneLighting lighting;
        render::SurfaceMode surface_mode = render::SurfaceMode::lit;
        std::uint32_t display_flags = 0;
        std::array<float, 4> background{};
        bool failed = false;
        bool frame_recorded = false;
        std::chrono::steady_clock::time_point sample_start{}, last_frame{};
        render::DenoiseOptions denoise_options;
        std::uint32_t path_sample_target = 128;
        std::uint64_t sample_frames = 0, sample_generation = 0, frame_generation = 0;
        std::uint64_t view_revision = 0;
    };

    ViewportItem::ViewportItem(QQuickItem *parent) : QQuickItem(parent), viewport_lighting(this) {
        const auto changed = [this] {
            ++view_revision;
            update();
        };
        connect(this, &ViewportItem::viewProjectionChanged, this, changed);
        connect(this, &ViewportItem::viewOptionsChanged, this, changed);
        connect(this, &ViewportItem::skySampleChanged, this, changed);
        connect(this, &ViewportItem::mapEnvironmentStateChanged, this, changed);
        connect(this, &ViewportItem::mapFogStateChanged, this, changed);
        connect(this, &ViewportItem::mapWeatherChanged, this, changed);
        connect(this, &ViewportItem::mapWeatherTimeChanged, this, changed);
        connect(this, &ViewportItem::mapLightingChanged, this, changed);
        connect(this, &ViewportItem::environmentChanged, this, &ViewportItem::skySampleChanged);
        connect(this, &ViewportItem::collisionViewChanged, this, changed);
        connect(this, &ViewportItem::backgroundChanged, this, changed);
        connect(&viewport_lighting, &ViewportLighting::changed, this, changed);
        connect(&viewport_lighting, &ViewportLighting::changed, this, [this] {
            save_view_preferences();
            update();
        });
        setFlag(ItemHasContents);
        setAcceptedMouseButtons(Qt::LeftButton | Qt::MiddleButton | Qt::RightButton);
        setActiveFocusOnTab(true);
        navigation = std::make_unique<Navigation>(*this);
        BOOL animations = TRUE;
        if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0)) {
            use_camera_animations = animations;
        }
        camera_timer.setInterval(100);
        camera_timer.setTimerType(Qt::PreciseTimer);
        connect(&camera_timer, &QTimer::timeout, this, [this] {
            if (camera_clock.elapsed() >= 100) {
                advance_camera();
            }
        });
        frame_rate_idle_timer.setSingleShot(true);
        frame_rate_idle_timer.setInterval(2500);
        connect(&frame_rate_idle_timer, &QTimer::timeout, this, &ViewportItem::reset_frame_rate);
        connect(this, &QQuickItem::visibleChanged, this, [this] {
            if (!isVisible()) {
                stop_navigation(false);
                reset_frame_rate();
            }
        });
        connect(this, &QQuickItem::enabledChanged, this, [this] {
            if (!isEnabled()) {
                stop_navigation(false);
            }
        });
        connect(this, &QQuickItem::windowChanged, this, [this](QQuickWindow *window) {
            stop_navigation(false);
            reset_frame_rate();
            disconnect(camera_frame_connection);
            disconnect(denoise_device_connection);
            ++view_revision;
            denoise_status_value.clear();
            emit denoiseStatusChanged();
            if (window) {
                denoise_device_connection = connect(window, &QQuickWindow::sceneGraphInvalidated, this, [this] {
                    ++view_revision;
                    denoise_status_value.clear();
                    emit denoiseStatusChanged();
                }, Qt::QueuedConnection);
            }
            if (window) {
                camera_frame_connection = connect(window, &QQuickWindow::frameSwapped, this, [this, window] {
                    if (window == this->window() && camera_timer.isActive() && window->isVisible() &&
                        window->visibility() != QWindow::Minimized) {
                        advance_camera();
                    }
                });
            }
            if (window && this->bridge) {
                this->bridge->attach(*window);
            }
            update();
        });
    }
    ViewportItem::~ViewportItem() {
        environment_task.cancel();
        for (const auto &task : environment_tasks) {
            task.cancel();
        }
        for (const auto &task : environment_tasks) {
            task.wait();
        }
        stop_navigation(false);
        camera_timer.stop();
        navigation.reset();
        material_preparation.cancel();
    }
    bool ViewportItem::material_ready() const {
        if (!material_rendered() || !source_geometry->materials() || !source_geometry->images() ||
            material_image_revision != source_geometry->image_revision()) {
            return false;
        }
        const auto &meshes = source_geometry->materials()->meshes;
        return std::ranges::any_of(meshes,
                   [](const auto &mesh) {
            return !mesh.placements.empty();
        }) &&
            std::ranges::all_of(meshes, [this](const auto &mesh) {
            return mesh.placements.empty() || source_geometry->images()->ready(mesh);
        });
    }
    bool ViewportItem::material_rendered() const {
        return material_renderer && material_renderer->execution().ready() &&
            material_renderer->execution().technique() == selected_technique && source_geometry &&
            material_renderer->material_display() == requested_material_display() &&
            material_renderer->geometry() == source_geometry->scene() &&
            requested_geometry == source_geometry->scene() && !is_preparing_material;
    }
    QVariant ViewportItem::material_execution_status() const {
        if (!material_rendered()) {
            return {};
        }
        const auto &issues = material_renderer->material_execution_issues();
        std::set<std::tuple<std::string, std::string, std::uint64_t, std::uint32_t>> diagnostic_slots;
        for (const auto &issue : issues) {
            diagnostic_slots.emplace(issue.source ? issue.source->source_id : "",
                issue.source ? issue.source->asset_id : "",
                issue.source ? issue.source->source_generation : 0,
                issue.slot);
        }
        return diagnostic_slots.empty()
            ? QVariant{}
            : QVariant(ui_message("ui.RenderViewport.diagnostic_material_slots", {diagnostic_slots.size()}));
    }
    preview::MaterialDisplay ViewportItem::requested_material_display() const {
        if (active_display_flags & render::display_facing) {
            return preview::MaterialDisplay::face_orientation;
        }
        if (!use_materials || selected_surface_mode == render::SurfaceMode::normals) {
            return preview::MaterialDisplay::geometry;
        }
        return selected_surface_mode == render::SurfaceMode::wire ? preview::MaterialDisplay::wire
                                                                  : preview::MaterialDisplay::native;
    }
    void ViewportItem::publish_frame_rate(double fps) {
        frame_rate_idle_timer.start();
        if (measured_frame_rate == fps) {
            return;
        }
        measured_frame_rate = fps;
        emit framesPerSecondChanged();
    }
    void ViewportItem::reset_frame_rate() {
        frame_rate_idle_timer.stop();
        if (measured_frame_rate < 0) {
            return;
        }
        measured_frame_rate = -1;
        emit framesPerSecondChanged();
    }
    QVariantMap ViewportItem::load_metrics() const {
        auto result = current_load_metrics;
        if (image_clock.isValid()) {
            result[QStringLiteral("imageUpdate")] = image_metrics;
        }
        const auto owner = material_candidate ? material_candidate : material_renderer;
        if (owner && source_geometry && owner->geometry() == source_geometry->scene()) {
            const auto p = owner->preparation_statistics();
            result[QStringLiteral("backendStages")] = QVariantMap{{"planMs", p.plan_ms},
                {"shaderWaitMs", p.shader_wait_ms},
                {"shaderEntriesMs", p.shaders_ms},
                {"resourcesMs", p.resources_ms},
                {"passesMs", p.passes_ms}};
            const auto u = upload_metrics_owner.lock() == owner ? upload_metrics : render::UploadStatistics{};
            result[QStringLiteral("uploads")] = QVariantMap{{"bytes", qulonglong(u.bytes)},
                {"chunks", qulonglong(u.chunks)},
                {"stagingBuffers", qulonglong(u.staging_buffers)},
                {"batches", qulonglong(u.preparation_batches)},
                {"queueMs", double(u.preparation_queue_ns) / 1e6},
                {"prepareMs", double(u.preparation_ns) / 1e6},
                {"recordCalls", qulonglong(u.record_calls)},
                {"recordMs", double(u.record_ns) / 1e6},
                {"gpuMs", double(u.gpu_ns) / 1e6},
                {"gpuChunks", qulonglong(u.gpu_chunks)}};
        }
        return result;
    }
    void ViewportItem::cancel_materials(bool keep_previous) {
        QCODEX_MEASURE_SCOPE(Desktop::Viewport::CancelMaterials);
        if (!denoise_status_value.isEmpty()) {
            denoise_status_value.clear();
            emit denoiseStatusChanged();
        }
        if (path_sample_count) {
            path_sample_count = 0;
            emit pathProgressChanged();
        }
        material_preparation.cancel();
        source_validation_failed = false;
        validating_candidate.reset();
        validated_candidate.reset();
        if (material_candidate) {
            material_candidate->execution().cancel_upload_preparation();
        }
        material_candidate.reset();
        if (!keep_previous) {
            material_renderer.reset();
            update();
        }
        requested_geometry.reset();
        requested_cloud_shape.reset();
        requested_fog.reset();
        requested_projected_weather.reset();
        requested_classified_weather.reset();
        requested_weather_regions.reset();
        requested_sky_irradiance.reset();
        is_preparing_material = false;
    }
    void ViewportItem::set_material_enabled(bool value) {
        if (use_materials == value) {
            return;
        }
        cancel_materials(true);
        use_materials = value;
        error_text.clear();
        emit viewOptionsChanged();
        emit errorChanged();
        emit materialChanged();
        update();
    }
    void ViewportItem::prepare_materials(VkExtent2D extent, std::uint32_t frame_slots) {
        QCODEX_MEASURE_SCOPE(Desktop::Viewport::PrepareMaterials);
        if (source_validation_failed) {
            return;
        }
        bool verified = false;
        diagnostics::Failure validation_failure;
        if (!material_preparation.collect_validation(verified, validation_failure)) {
            cancel_materials(true);
            source_validation_failed = true;
            error_text = ui_text(validation_failure.message);
            if (source_geometry) {
                source_geometry->notify_material_presentation_failed(validation_failure);
                if (const auto notice = source_geometry->loading_notice(); notice && notice->Snapshot().active()) {
                    notice->Fail(validation_failure);
                }
            }
            emit errorChanged();
            emit materialChanged();
            return;
        }
        if (verified && validating_candidate == material_candidate) {
            validated_candidate = std::move(validating_candidate);
            update();
        }
        if (source_geometry) {
            if (const auto notice = source_geometry->loading_notice()) {
                const auto state = notice->Snapshot().state;
                if (state == application::NotificationState::cancelled ||
                    state == application::NotificationState::failed) {
                    return;
                }
            }
        }
        prepare_environment();
        std::optional<qcodex::preview::ScenePreparation::Result> collected_value;
        diagnostics::Failure collected_failure;
        const bool collected = material_preparation.collect(collected_value, collected_failure);
        if (collected) {
            if (auto result = std::move(collected_value)) {
                material_candidate_ticket = result->ticket;
                material_candidate = std::move(result->viewport);
                candidate_image_revision = preparing_image_revision;
                mark_image_stage(QStringLiteral("backendReadyMs"));
                current_load_metrics[QStringLiteral("backendQueueMs")] = result->queue_ms;
                current_load_metrics[QStringLiteral("backendBuildMs")] = result->build_ms;
                mark_load_stage(QStringLiteral("backendReadyMs"));
                update();
            }
        } else {
            is_preparing_material = false;
            error_text = ui_text(collected_failure.message);
            if (source_geometry) {
                source_geometry->notify_material_presentation_failed(collected_failure);
                if (const auto notice = source_geometry->loading_notice()) {
                    notice->Fail(collected_failure);
                }
            }
            emit errorChanged();
            emit materialChanged();
        }
        if (material_preparation.pending()) {
            update();
        }
        if (!this->bridge || !source_geometry || !source_geometry->scene() || !source_geometry->images() ||
            !extent.width || !extent.height || !frame_slots) {
            return;
        }
        const auto geometry = source_geometry->scene();
        const auto weather_row = map_weather_row_value >= 0
            ? std::optional{static_cast<std::uint32_t>(map_weather_row_value)}
            : std::nullopt;
        const auto selected_cloud = geometry->cloud_shape_for_weather(weather_row);
        const auto fog_state = static_cast<std::uint32_t>(map_fog_state_value);
        const auto selected_fog = geometry->fog_for_state(fog_state);
        const auto eye = camera.position();
        const auto *weather_region = geometry->projected_weather_for_eye({eye.x(), eye.y(), eye.z()});
        const auto selected_weather = weather_region ? weather_region->projection : nullptr;
        const auto replay = map_environment_replay();
        const bool native_forward = selected_technique == render::Technique::forward &&
            requested_material_display() == preview::MaterialDisplay::native;
        const auto selected_classified_weather = native_forward ? geometry->classified_weather_for_row(weather_row) : nullptr;
        const auto selected_weather_regions = native_forward ? geometry->weather_regions_for_row(weather_row) : nullptr;
        const auto selected_sky_irradiance =
            native_forward ? geometry->sky_irradiance_for_state(replay ? replay->light_state : 0) : nullptr;
        if (requested_geometry == geometry && requested_extent.width == extent.width &&
            requested_extent.height == extent.height && requested_slots == frame_slots &&
            requested_cloud_shape == selected_cloud && requested_fog == selected_fog &&
            requested_projected_weather == selected_weather && requested_classified_weather == selected_classified_weather &&
            requested_weather_regions == selected_weather_regions && requested_sky_irradiance == selected_sky_irradiance) {
            return;
        }
        cancel_materials(true);
        requested_geometry = geometry;
        requested_cloud_shape = selected_cloud;
        requested_fog = selected_fog;
        requested_projected_weather = selected_weather;
        requested_classified_weather = selected_classified_weather;
        requested_weather_regions = selected_weather_regions;
        requested_sky_irradiance = selected_sky_irradiance;
        requested_extent = extent;
        requested_slots = frame_slots;
        mark_load_stage(QStringLiteral("backendRequestedMs"));
        error_text.clear();
        is_preparing_material = true;
        emit errorChanged();
        emit materialChanged();
        update();
        const auto images = source_geometry->images();
        const auto context = this->bridge->context(window());
        const auto previous = material_renderer;
        const auto staging = this->bridge->staging();
        const auto light = frame_lighting();
        preview::SceneView frame;
        frame.map_environment_replay = replay;
        frame.map_atmospheric_fog_state = fog_state;
        frame.map_weather_row = weather_row;
        constexpr VkFormatFeatureFlags water_moment_features =
            VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        frame.map_water_moment_sun_history = native_forward && geometry->water_coverage && context &&
            context->info().features.shaderStorageImageExtendedFormats &&
            (context->format_properties(VK_FORMAT_R16G16B16A16_UNORM).optimalTilingFeatures & water_moment_features) ==
                water_moment_features;
        frame.map_water_moment_sun_shadow = frame.map_water_moment_sun_history;
        frame.technique = selected_technique;
        frame.material_display = requested_material_display();
        frame.denoise = denoise_options();
        frame.samples = frame.technique != render::Technique::forward ? VK_SAMPLE_COUNT_1_BIT : VK_SAMPLE_COUNT_4_BIT;
        frame.compilation = this->bridge->compilation();
        frame.device_programs = this->bridge->device_programs(window());
        frame.environment = frame_environment();
        frame.extent = extent;
        frame.values.camera_exposure = {eye.x(), eye.y(), eye.z(), light.exposure};
        frame.lights.assign(light.lights.begin(), light.lights.begin() + light.count);
        frame.values.light_count[1] = 1;
        std::copy_n(matrix.constData(), 16, frame.values.view_projection.begin());
        bool invertible = false;
        const auto inverse = matrix.inverted(&invertible);
        std::copy_n(inverse.constData(), 16, frame.values.inverse_view_projection.begin());
        if (!invertible) {
            is_preparing_material = false;
            error_text =
                qcodex::desktop::ui_message("message.viewport-item.material_scene_view_projection_is_not_invertible");
            if (const auto notice = source_geometry->loading_notice()) {
                notice->Fail({"invalid_view", error_text.value()});
            }
            emit errorChanged();
            emit materialChanged();
            return;
        }
        preparing_image_revision = source_geometry->image_revision();
        mark_image_stage(QStringLiteral("backendRequestedMs"));
        (void)material_preparation.begin({context, geometry, images, std::move(frame), frame_slots, staging, previous},
            [owner = QPointer<ViewportItem>(this)] {
            if (owner) {
                QMetaObject::invokeMethod(owner, [owner] {
                    if (owner) {
                        owner->update();
                    }
                }, Qt::QueuedConnection);
            }
        });
    }
    void ViewportItem::validate_material_candidate(
        const std::shared_ptr<PreparedMaterialScene> &candidate, std::uint64_t ticket) {
        if (!source_geometry || material_candidate != candidate || material_preparation.ticket() != ticket ||
            validating_candidate == candidate) {
            return;
        }
        validating_candidate = candidate;
        auto source = source_geometry->freeze_render_input();
        material_preparation.begin_validation([source = std::move(source)](diagnostics::Failure &failure) {
            return source.verify_sources(failure);
        }, [owner = QPointer<ViewportItem>(this)] {
            if (owner) {
                QMetaObject::invokeMethod(owner, [owner] {
                    if (owner) {
                        owner->update();
                    }
                }, Qt::QueuedConnection);
            }
        });
    }
    void ViewportItem::set_graphics(QObject *value) {
        auto *bridge = qobject_cast<VulkanBridge *>(value);
        if (value && !bridge) {
            report_error(qcodex::desktop::ui_message(
                "message.viewport-item.the_viewport_requires_a_native_vulkan_graphics_device"));
            return;
        }
        if (this->bridge == bridge) {
            return;
        }
        if (bridge && window()) {
            bridge->attach(*window());
        }
        cancel_materials();
        this->bridge = bridge;
        if (bridge) {
            material_preparation.bind(bridge->executor());
        }
        emit materialChanged();
        emit graphicsChanged();
        update();
    }
    void ViewportItem::set_background(const QColor &value) {
        if (background_color == value) {
            return;
        }
        background_color = value;
        emit backgroundChanged();
        update();
    }
    void ViewportItem::set_view_projection(const QMatrix4x4 &value) {
        if (matrix == value) {
            return;
        }
        matrix = value;
        emit viewProjectionChanged();
        update();
    }
    void ViewportItem::mark_image_stage(const QString &key) {
        if (!image_clock.isValid() || image_metrics.contains(key)) {
            return;
        }
        if ((key == "imageFrameRecordedMs" || key == "imageFrameSwappedMs") && source_geometry &&
            material_image_revision != source_geometry->image_revision()) {
            return;
        }
        image_metrics[key] = double(image_clock.nsecsElapsed()) / 1e6;
        emit loadMetricsChanged();
    }
    void ViewportItem::mark_load_stage(const QString &key) {
        if (!load_clock.isValid() || current_load_metrics.contains(key)) {
            return;
        }
        current_load_metrics[key] = double(load_clock.nsecsElapsed()) / 1e6;
        if (source_geometry) {
            if (const auto notice = source_geometry->loading_notice(); notice && notice->Snapshot().active()) {
                if (key == "backendRequestedMs") {
                    notice->UpdateProgress(
                        {"render.programs", qcodex::localization::message("ui.Loading.programs"), {}});
                } else if (key == "backendReadyMs") {
                    notice->UpdateProgress(
                        {"render.upload.waiting", qcodex::localization::message("ui.Loading.upload_wait"), {}});
                } else if (key == "uploadCompletedMs") {
                    notice->UpdateProgress(
                        {"render.frame", qcodex::localization::message("ui.Loading.frame_wait"), {}});
                } else if (key == "materialFrameSwappedMs") {
                    notice->Complete(qcodex::localization::message("ui.Loading.presented"));
                }
            }
        }
        emit loadMetricsChanged();
    }
    void ViewportItem::set_geometry(std::shared_ptr<const render::GeometrySummary> geometry) {
        const auto notice = source_geometry ? source_geometry->loading_notice() : nullptr;
        const auto notice_id = notice ? notice->Snapshot().id : 0;
        const bool new_request = current_load_metrics.value("notificationId").toULongLong() != notice_id;
        if (this->geometry != geometry || new_request) {
            reset_frame_rate();
        }
        if (this->geometry != geometry || new_request) {
            image_clock.invalidate();
            image_metrics.clear();
            camera_framed = false;
            ++load_generation;
            load_clock.start();
            current_load_metrics = {{QStringLiteral("notificationId"), qulonglong(notice_id)},
                {QStringLiteral("generation"), qulonglong(load_generation)},
                {QStringLiteral("offscreen"), window() && window()->property("qcodexOffscreen").toBool()}};
            if (source_geometry) {
                current_load_metrics[QStringLiteral("name")] = source_geometry->info().value(QStringLiteral("name"));
            }
            emit loadMetricsChanged();
        }
        this->geometry = std::move(geometry);
        update();
    }
    QObject *ViewportItem::geometry_source() const {
        return source_geometry;
    }
    void ViewportItem::set_geometry_source(QObject *source) {
        auto *value = qobject_cast<GeometryPreview *>(source);
        if (source && !value) {
            report_error(qcodex::desktop::ui_message(
                "message.viewport-item.the_viewport_requires_prepared_model_or_scene_data"));
            return;
        }
        if (value == source_geometry) {
            return;
        }
        if (source_geometry) {
            disconnect(source_geometry, nullptr, this, nullptr);
        }
        cancel_materials(value != nullptr);
        source_geometry = value;
        if (value) {
            connect(value, &GeometryPreview::poseChanged, this, [this] {
                update_camera();
                update();
            });
            connect(value, &GeometryPreview::poseBoundsChanged, this, [this] {
                fit_model();
            });
        }
        if (value) {
            connect(value, &GeometryPreview::imagesChanged, this, [this] {
                image_clock.start();
                image_metrics = {{QStringLiteral("revision"), qulonglong(source_geometry->image_revision())}};
                cancel_materials(true);
                emit materialChanged();
                update();
            });
            connect(value, &GeometryPreview::materialsChanged, this, [this] {
                cancel_materials(true);
                emit materialChanged();
                update();
            });
            connect(value, &GeometryPreview::loadingCancelled, this, [this] {
                cancel_materials(true);
                emit materialChanged();
                update();
            });
            connect(value, &GeometryPreview::viewChanged, this, [this] {
                update();
            });
            connect(value, &GeometryPreview::changed, this, [this] {
                if (source_geometry) {
                    const auto info = source_geometry->info();
                    const auto id = info.value("assetId").toString();
                    const bool same_material = info.value("kind") == "material" && !id.isEmpty() && id == geometry_id;
                    cancel_materials(bool(source_geometry->scene()));
                    emit materialChanged();
                    const bool keep = same_material && camera_framed;
                    if (info.value("kind") == "material" && !keep) {
                        camera = ViewportCamera{};
                    }
                    set_geometry(source_geometry->geometry());
                    collision_source_changed();
                    if (id != geometry_id || map_environment_state_value > map_environment_state_count()) {
                        map_environment_state_value = 0;
                    }
                    if (id != geometry_id || map_fog_state_value > map_fog_state_count()) {
                        map_fog_state_value = 0;
                    }
                    if (id != geometry_id || sky_sample_value >= sky_sample_count()) {
                        sky_sample_value = 0;
                    }
                    if (id != geometry_id || map_weather_row_value >= map_weather_row_count()) {
                        map_weather_row_value = -1;
                        map_weather_time_value = 0;
                        emit mapWeatherTimeChanged();
                    }
                    emit skySampleChanged();
                    emit mapEnvironmentStateChanged();
                    emit mapFogStateChanged();
                    emit mapWeatherSourceChanged();
                    emit mapWeatherChanged();
                    emit mapLightingChanged();
                    geometry_id = id;
                    if (keep) {
                        camera_framed = true;
                    } else {
                        fit_model();
                    }
                }
            });
            geometry_id = value->info().value("assetId").toString();
            set_geometry(value->geometry());
            fit_model();
        } else {
            geometry_id.clear();
            set_geometry({});
        }
        emit materialChanged();
        collision_source_changed();
        sky_sample_value = 0;
        map_environment_state_value = 0;
        map_fog_state_value = 0;
        map_weather_row_value = -1;
        map_weather_time_value = 0;
        emit skySampleChanged();
        emit mapEnvironmentStateChanged();
        emit mapFogStateChanged();
        emit mapWeatherSourceChanged();
        emit mapWeatherChanged();
        emit mapWeatherTimeChanged();
        emit mapLightingChanged();
        emit geometrySourceChanged();
    }
    int ViewportItem::sky_sample_count() const {
        if (frame_environment()) {
            return 0;
        }
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        if (const auto replay = map_environment_replay()) {
            const auto *atlas = scene->sky_for_atlas(replay->sky_atlas);
            return atlas ? static_cast<int>(atlas->sampling[3]) + 1 : 0;
        }
        return scene && scene->sky_atlas ? static_cast<int>(scene->sky_atlas->sampling[3]) + 1 : 0;
    }
    void ViewportItem::set_sky_sample(float position) {
        if (!std::isfinite(position) || position < 0 || position > sky_sample_count() - 1 ||
            position == sky_sample_value) {
            return;
        }
        sky_sample_value = position;
        emit skySampleChanged();
    }
    int ViewportItem::map_environment_state_count() const {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        return scene && scene->environment_overrides
            ? static_cast<int>(scene->environment_overrides->sky_atlases.size())
            : 0;
    }
    void ViewportItem::set_map_environment_state(int state) {
        if (state < 0 || state > map_environment_state_count() || state == map_environment_state_value) {
            return;
        }
        map_environment_state_value = state;
        if (sky_sample_value >= sky_sample_count()) {
            sky_sample_value = 0;
        }
        emit skySampleChanged();
        emit mapEnvironmentStateChanged();
    }
    std::optional<preview::SceneEnvironmentReplay> ViewportItem::map_environment_replay() const {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        return scene && map_environment_state_value
            ? scene->environment_replay(static_cast<std::uint32_t>(map_environment_state_value))
            : std::nullopt;
    }
    int ViewportItem::map_fog_state_count() const {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        return scene ? static_cast<int>(scene->atmospheric_fog_states.size()) : 0;
    }
    void ViewportItem::set_map_fog_state(int state) {
        if (state < 0 || state > map_fog_state_count() || state == map_fog_state_value) {
            return;
        }
        map_fog_state_value = state;
        emit mapFogStateChanged();
    }
    int ViewportItem::map_weather_row_count() const {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        if (!scene) {
            return 0;
        }
        return static_cast<int>(
            scene->map_weather ? scene->map_weather->rows.size() : scene->weather_cloud_shapes.size());
    }
    void ViewportItem::set_map_weather_row(int row) {
        if (row < -1 || row >= map_weather_row_count() || row == map_weather_row_value) {
            return;
        }
        map_weather_row_value = row;
        emit mapWeatherChanged();
        update();
    }
    std::optional<std::array<float, 3>> ViewportItem::map_surface_weather() const {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        if (!scene) {
            return {};
        }
        std::optional<std::uint32_t> row;
        if (map_weather_row_value >= 0) {
            row = static_cast<std::uint32_t>(map_weather_row_value);
        }
        const auto phase = scene->weather_phase_for_time(row, map_weather_time_value);
        if (const auto weather = scene->surface_weather(row, phase.value_or(0.f))) {
            return std::array{weather->base_wetness, weather->rain_strength.value_or(0.f),
                weather->base_puddles.value_or(0.f)};
        }
        return {};
    }
    bool ViewportItem::map_rain_available() const {
        const auto weather = map_surface_weather();
        return weather && (*weather)[1] > 0;
    }
    bool ViewportItem::map_weather_time_available() const {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        const auto weather = map_surface_weather();
        const auto row = map_weather_row_value >= 0 ? std::optional{static_cast<std::uint32_t>(map_weather_row_value)}
                                                    : std::nullopt;
        return scene &&
            (scene->global_wind || (weather && (*weather)[1] > 0) || scene->weather_phase_for_time(row, 0.0));
    }
    void ViewportItem::set_map_weather_time(double seconds) {
        if (!std::isfinite(seconds) || seconds < 0 || seconds == map_weather_time_value) {
            return;
        }
        map_weather_time_value = seconds;
        emit mapWeatherTimeChanged();
    }
    bool ViewportItem::map_directional_light_available() const {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        return scene &&
            (scene->map_directional_light ||
                std::ranges::any_of(scene->map_directional_light_rows, [](const auto &row) {
            return row.light.has_value();
        }));
    }
    bool ViewportItem::map_spot_lights_available() const {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        return scene && (!scene->map_spot_lights.empty() || scene->map_area_lighting);
    }
    bool ViewportItem::map_baked_lighting_available() const {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        return scene && (!scene->baked_volumes.empty() || scene->surface_lightmap_receivers != 0);
    }
    void ViewportItem::set_map_lighting(bool enabled) {
        if (use_map_lighting == enabled) {
            return;
        }
        use_map_lighting = enabled;
        emit mapLightingChanged();
    }
    bool ViewportItem::map_scene_active() const {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        return scene && scene->map_scene;
    }
    render::SceneLighting ViewportItem::frame_lighting() const {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        const auto y_up = scene && scene->source_up_axis == asset::SourceUpAxis::positive_y;
        auto lighting = viewport_lighting.snapshot(y_up);
        lighting.map_spot_lighting = use_map_lighting;
        lighting.map_baked_lighting = use_map_lighting;
        lighting.map_reflection_probes = use_map_lighting;
        lighting.map_sky_irradiance = use_map_lighting;
        if (map_scene_active()) {
            lighting.lights = {};
            lighting.count = 0;
            if (environment_path.isEmpty()) {
                lighting.environment_enabled = false;
                lighting.environment_background = false;
            }
            if (use_map_lighting) {
                const auto eye = camera.position();
                const auto replay = map_environment_replay();
                lighting.map_surface_lightmap_scale =
                    scene->surface_lightmap_scale(static_cast<std::uint32_t>(map_environment_state_value));
                const auto row = replay ? replay->row : scene->map_environment_row({eye.x(), eye.y(), eye.z()});
                scene->apply_map_directional_light(row, lighting);
            }
        }
        return lighting;
    }
    void ViewportItem::set_path_sample_target(int value) {
        if (value < 1 || value > 1048576 || value == path_sample_goal) {
            return;
        }
        path_sample_goal = value;
        emit pathProgressChanged();
        update();
    }
    void ViewportItem::set_render_technique(int value) {
        if ((value != 0 && value != 2 && value != 3) || static_cast<int>(selected_technique) == value) {
            return;
        }
        selected_technique = static_cast<render::Technique>(value);
        cancel_materials(true);
        emit viewOptionsChanged();
        emit materialChanged();
        update();
    }
    QVariantList ViewportItem::technique_options() const {
        QVariantList options;
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        const auto context =
            scene && bridge && window() && window()->isSceneGraphInitialized() ? bridge->context(window()) : nullptr;
        for (const auto technique :
            {render::Technique::forward, render::Technique::deferred, render::Technique::path_tracing}) {
            QString reason;
            const bool ray = technique == render::Technique::path_tracing;
            diagnostics::Failure failure;
            if (!scene) {
                reason = tr("Document geometry is not ready");
            } else if (ray &&
                (!context || !context->info().rays.ray_query || !context->info().rays.acceleration_structure)) {
                reason = tr("The active Vulkan device has no enabled Ray Query / acceleration structure support");
            } else if (technique == render::Technique::deferred && context &&
                context->info().limits.maxColorAttachments < 6) {
                reason = tr("The active Vulkan device has fewer than six color attachments");
            } else if (ray && !preview::ray_technique_supported(*scene, technique, failure)) {
                reason = QString::fromStdString(localization::render(failure.message));
            }
            options.push_back(QVariantMap{{"available", reason.isEmpty()}, {"reason", reason}});
        }
        return options;
    }
    QString ViewportItem::active_technique() const {
        return material_renderer && material_renderer->execution().ready()
            ? QString::fromUtf8(render::technique_name(material_renderer->execution().technique()))
            : QString{};
    }
    void ViewportItem::set_surface_mode(int value) {
        if (value < 0 || value > 2 || static_cast<int>(selected_surface_mode) == value) {
            return;
        }
        if ((selected_surface_mode == render::SurfaceMode::wire) != (value == int(render::SurfaceMode::wire))) {
            cancel_materials(true);
        }
        selected_surface_mode = static_cast<render::SurfaceMode>(value);
        save_view_preferences();
        emit viewOptionsChanged();
        update();
    }
    void ViewportItem::set_material_view(int value) {
        if (value < 0 || static_cast<std::size_t>(value) >= preview::capture_views.size() ||
            selected_material_view == value) {
            return;
        }
        selected_material_view = value;
        emit viewOptionsChanged();
    }
    void ViewportItem::set_display_flags(int value) {
        if (value < 0 || value > 15 || active_display_flags == std::uint32_t(value)) {
            return;
        }
        if ((active_display_flags ^ std::uint32_t(value)) & render::display_facing) {
            cancel_materials(true);
        }
        active_display_flags = std::uint32_t(value);
        save_view_preferences();
        emit viewOptionsChanged();
        update();
    }
    void ViewportItem::setDisplayEnabled(int flag, bool enabled) {
        if (flag != 1 && flag != 2 && flag != 4 && flag != 8) {
            return;
        }
        set_display_flags(
            enabled ? active_display_flags | std::uint32_t(flag) : active_display_flags & ~std::uint32_t(flag));
    }
    void ViewportItem::set_automatic_lod(bool value) {
        if (use_automatic_lod == value) {
            return;
        }
        use_automatic_lod = value;
        emit viewOptionsChanged();
        update();
    }
    void ViewportItem::set_manual_lod(int value) {
        if (value < 0 || selected_manual_lod == value) {
            return;
        }
        selected_manual_lod = value;
        emit viewOptionsChanged();
        update();
    }
    bool ViewportItem::camera_navigating() const {
        return navigation && navigation->active;
    }
    QVariantList ViewportItem::navigation_axes() const {
        static const QVector3D directions[] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        static const char *labels[] = {"+X", "鈭扻", "+Y", "鈭扽", "+Z", "鈭抁"};
        const auto inverse = camera.orientation().conjugated();
        QVariantList result;
        for (int axis = 0; axis < 6; ++axis) {
            const auto view = inverse.rotatedVector(directions[axis]);
            result.push_back(QVariantMap{{"axis", axis},
                {"label", QString::fromUtf8(labels[axis])},
                {"x", view.x()},
                {"y", -view.y()},
                {"depth", view.z()}});
        }
        return result;
    }
    void ViewportItem::set_camera_animations(bool enabled) {
        if (use_camera_animations == enabled) {
            return;
        }
        use_camera_animations = enabled;
        if (!enabled) {
            camera.finish_transition();
            update_camera();
        }
        emit cameraChanged();
    }
    QVariantMap ViewportItem::projectBone(int bone) const {
        if (bone < 0 || !source_geometry || !source_geometry->scene() || width() <= 0 || height() <= 0) {
            return {};
        }
        const auto &scene = *source_geometry->scene();
        const auto pose = source_geometry->pose();
        const auto &joints = pose ? pose->skeleton.joints : scene.skeleton.joints;
        if (std::size_t(bone) >= joints.size()) {
            return {};
        }
        const auto &transform = joints[std::size_t(bone)].transform;
        const auto &display = scene.display_model;
        const QVector4D point(transform[12], transform[13], transform[14], 1);
        QMatrix4x4 display_matrix;
        std::copy(display.begin(), display.end(), display_matrix.data());
        const auto clip = camera.view_projection(float(width() / height())) * display_matrix * point;
        if (!std::isfinite(clip.w()) || clip.w() <= 0) {
            return {};
        }
        const auto x = (clip.x() / clip.w() + 1) * width() * .5;
        const auto y = (1 - clip.y() / clip.w()) * height() * .5;
        return {{"x", x}, {"y", y}, {"visible", x >= 0 && x <= width() && y >= 0 && y <= height()}};
    }
    QVariantMap ViewportItem::camera_state() const {
        const auto eye = camera.position();
        const auto orientation = camera.orientation();
        QVariantMap result{{"nearClipMeters", camera.lens().near_meters},
            {"reversedZ", true},
            {"position", QVariantList{eye.x(), eye.y(), eye.z()}},
            {"rotation", QVariantList{orientation.x(), orientation.y(), orientation.z(), orientation.scalar()}}};
        if (const auto planes = camera.clipping()) {
            result.insert("nearClipDisplay", planes->near_plane);
            result.insert("farClipDisplay", planes->far_plane);
        }
        return result;
    }
    QVariantMap ViewportItem::sequence_camera() const {
        if (!camera.sequence_view_active()) {
            return {};
        }
        return {{"position", QVariant::fromValue(camera.position())},
            {"rotation", QVariant::fromValue(camera.orientation())}};
    }
    void ViewportItem::set_sequence_camera(const QVariantMap &view) {
        if (view == sequence_camera()) {
            return;
        }
        const auto position = view.value("position");
        const auto rotation = view.value("rotation");
        if (position.metaType() == QMetaType::fromType<QVector3D>() &&
            rotation.metaType() == QMetaType::fromType<QQuaternion>()) {
            const auto eye = position.value<QVector3D>();
            const auto orientation = rotation.value<QQuaternion>();
            if (!std::isfinite(eye.x()) || !std::isfinite(eye.y()) || !std::isfinite(eye.z()) ||
                !std::isfinite(orientation.lengthSquared()) || std::abs(orientation.lengthSquared() - 1) > .001f) {
                return;
            }
            if (!camera.sequence_view_active()) {
                stop_navigation(false);
                camera.begin_navigation();
            }
            camera.set_sequence_view(std::pair{eye, orientation});
        } else {
            camera.set_sequence_view({});
        }
        update_camera();
        emit cameraChanged();
    }
    void ViewportItem::configure_camera_scene() {
        if (source_geometry && source_geometry->scene() && this->geometry && this->geometry->bounds) {
            const auto &bounds = *this->geometry->bounds;
            QVector3D low(bounds[0][0], bounds[0][1], bounds[0][2]);
            QVector3D high(bounds[1][0], bounds[1][1], bounds[1][2]);
            const auto &scene = *source_geometry->scene();
            const auto display_bounds = [&scene](const render::SpatialBounds &source_bounds) {
                QVector3D from(INFINITY, INFINITY, INFINITY);
                QVector3D to(-INFINITY, -INFINITY, -INFINITY);
                for (unsigned corner = 0; corner < 8; ++corner) {
                    const render::Point3 point{corner & 1 ? source_bounds.max[0] : source_bounds.min[0],
                        corner & 2 ? source_bounds.max[1] : source_bounds.min[1],
                        corner & 4 ? source_bounds.max[2] : source_bounds.min[2]};
                    const auto transformed = render::transform_point(scene.display_model, point);
                    for (int axis = 0; axis < 3; ++axis) {
                        from[axis] = std::min(from[axis], transformed[axis]);
                        to[axis] = std::max(to[axis], transformed[axis]);
                    }
                }
                return std::pair{from, to};
            };
            const auto include = [&](QVector3D from, QVector3D to) {
                for (int axis = 0; axis < 3; ++axis) {
                    low[axis] = std::min(low[axis], from[axis]);
                    high[axis] = std::max(high[axis], to[axis]);
                }
            };
            const auto pose = source_geometry->pose();
            if (const auto known_bounds = source_geometry->pose_bounds()) {
                const auto [from, to] = display_bounds(*known_bounds);
                include(from, to);
            } else if (pose && pose->skeleton.bounds && scene.skeleton.bounds) {
                const auto [reference_low, reference_high] = display_bounds(*scene.skeleton.bounds);
                const auto [posed_low, posed_high] = display_bounds(*pose->skeleton.bounds);
                QVector3D reference_offset;
                for (int axis = 0; axis < 3; ++axis) {
                    reference_offset[axis] = std::max(
                        std::abs(reference_high[axis] - low[axis]), std::abs(high[axis] - reference_low[axis]));
                }
                // 以参考网格到任一参考关节的最大距离扩展当前关节边界，覆盖旋转后蒙皮的顶点。
                const auto distance = reference_offset.length();
                const QVector3D padding(distance, distance, distance);
                include(posed_low - padding, posed_high + padding);
            }
            const auto units = scene.display_units_per_meter();
            // 对物理单位未证的碰撞几何，按包围球设置观察相机的裁剪范围。
            const auto radius = (high - low).length() * .5f;
            const bool is_physics_shape = source_geometry->info().value(QStringLiteral("kind")) == "shape";
            const auto camera_units = units == 0 && (scene.collision || is_physics_shape) ? radius : units;
            camera.set_scene(camera_units, (low + high) * .5f, radius, pose != nullptr, scene.source_up_axis);
        }
    }
    void ViewportItem::update_camera() {
        configure_camera_scene();
        if (width() > 0 && height() > 0) {
            set_view_projection(camera.view_projection(float(width() / height())));
            if (isVisible() && source_geometry && source_geometry->scene() && source_geometry->scene()->map_scene) {
                render::Matrix projection;
                std::copy_n(matrix.constData(), projection.size(), projection.begin());
                const auto eye = camera.position();
                render::VisibilityView view;
                diagnostics::Failure failure;
                if (render::visibility_view(projection,
                        source_geometry->scene()->display_model,
                        {eye.x(), eye.y(), eye.z()},
                        view,
                        failure)) {
                    const auto pixel_ratio = window() ? window()->effectiveDevicePixelRatio() : 1.0;
                    emit source_geometry->mapTextureViewChanged(
                        view, static_cast<std::uint32_t>(std::max(1.0, height() * pixel_ratio)));
                }
            }
        }
    }
    void ViewportItem::start_camera_timer() {
        if (!camera_timer.isActive()) {
            camera_clock.start();
            camera_timer.start();
        }
    }
    void ViewportItem::advance_camera() {
        const auto seconds = float(camera_clock.restart()) / 1000;
        bool changed = camera.tick();
        if (camera_navigating()) {
            changed =
                camera.fly({float(movement_keys.contains(Qt::Key_D)) - float(movement_keys.contains(Qt::Key_A)),
                               float(movement_keys.contains(Qt::Key_W)) - float(movement_keys.contains(Qt::Key_S)),
                               float(movement_keys.contains(Qt::Key_E)) - float(movement_keys.contains(Qt::Key_Q))},
                    seconds) ||
                changed;
        }
        if (changed) {
            update_camera();
        }
        if (!camera.transitioning() && movement_keys.isEmpty()) {
            camera_timer.stop();
        }
    }
    void ViewportItem::stop_navigation(bool restore_cursor) {
        const bool held = camera_navigating();
        if (navigation) {
            navigation->stop(restore_cursor);
        }
        movement_keys.clear();
        setKeepMouseGrab(false);
        if (window() && window()->mouseGrabberItem() == this) {
            ungrabMouse();
        }
        if (!camera.transitioning()) {
            camera_timer.stop();
        }
        if (held) {
            emit cameraChanged();
        }
    }
    void ViewportItem::frameCamera() {
        if (camera.sequence_view_active()) {
            return;
        }
        stop_navigation();
        fit_model();
        forceActiveFocus(Qt::OtherFocusReason);
    }
    void ViewportItem::alignCamera(int axis) {
        if (camera.sequence_view_active() || !this->geometry ||
            (!this->geometry->vertex_count && !this->geometry->bounds)) {
            return;
        }
        stop_navigation();
        camera.align(axis, use_camera_animations);
        update_camera();
        if (camera.transitioning()) {
            start_camera_timer();
        }
    }
    void ViewportItem::cameraInput(const QString &operation, double x, double y, double z, double seconds) {
        if (camera.sequence_view_active()) {
            return;
        }
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(seconds) || seconds < 0) {
            report_error(ui_text(qcodex::localization::message(
                "message.viewport-item.camera_input_must_be_finite_with_a_nonnegative_duration")));
            return;
        };
        stop_navigation(false);
        camera.begin_navigation();
        if (operation == "orbit") {
            camera.orbit({float(x), float(y)});
        } else if (operation == "pan") {
            camera.pan({float(x), float(y)}, float(height()));
        } else if (operation == "zoom") {
            camera.zoom(float(x));
        } else if (operation == "look") {
            camera.look({float(x), float(y)});
        } else if (operation == "fly") {
            camera.fly({float(x), float(y), float(z)}, float(seconds));
        } else if (operation == "near_clip") {
            if (!camera.set_lens({float(x)})) {
                report_error(QStringLiteral("Near clipping distance must be finite and positive (metres)"));
                return;
            }
        } else if (operation == "speed") {
            camera.adjust_speed(float(x));
        } else {
            report_error(ui_text(qcodex::localization::message("message.viewport-item.unknown_camera_operation")));
            return;
        };
        update_camera();
    }
    void ViewportItem::fit_model() {
        if (!this->geometry || (!this->geometry->vertex_count && !this->geometry->bounds) || width() <= 0 ||
            height() <= 0) {
            return;
        }
        stop_navigation();
        configure_camera_scene();
        if (source_geometry && source_geometry->info().value("kind") == "material") {
            camera.frame({0, 0, 0}, 1.f, float(width() / height()));
            camera_framed = true;
            update_camera();
            return;
        }
        QVector3D low(INFINITY, INFINITY, INFINITY), high(-INFINITY, -INFINITY, -INFINITY);
        const auto states = source_geometry ? source_geometry->mesh_states() : std::vector<render::MeshViewState>{};
        if (source_geometry && source_geometry->pose_bounds() && source_geometry->scene()) {
            const auto bounds = *source_geometry->pose_bounds();
            const auto &transform = source_geometry->scene()->display_model;
            for (unsigned corner = 0; corner < 8; ++corner) {
                for (std::size_t a = 0; a < 3; ++a) {
                    float value = transform[12 + a];
                    for (std::size_t b = 0; b < 3; ++b) {
                        value += transform[b * 4 + a] * ((corner & (1u << b)) ? bounds.max[b] : bounds.min[b]);
                    }
                    low[int(a)] = std::min(low[int(a)], value);
                    high[int(a)] = std::max(high[int(a)], value);
                }
            }
        } else if (!states.empty()) {
            bool any = false;
            for (const auto &draw : this->geometry->draws) {
                if (draw.view_bounds &&
                    (!draw.state_key || *draw.state_key >= states.size() || states[*draw.state_key].visible)) {
                    for (int axis = 0; axis < 3; ++axis) {
                        low[axis] = std::min(low[axis], draw.view_bounds->min[axis]);
                        high[axis] = std::max(high[axis], draw.view_bounds->max[axis]);
                    }
                    any = true;
                }
            }
            if (!any) {
                return;
            }
        } else if (this->geometry->bounds) {
            for (int axis = 0; axis < 3; ++axis) {
                low[axis] = (*this->geometry->bounds)[0][axis];
                high[axis] = (*this->geometry->bounds)[1][axis];
            }
        } else {
            return;
        }
        const auto center = (low + high) * .5f;
        const auto radius = (high - low).length() * .5f;
        camera.frame(center, radius > 0 ? radius : 1.f, float(width() / height()));
        camera_framed = true;
        update_camera();
    }
    bool ViewportItem::collision_drawable() const {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        return scene && scene->collision && !scene->collision->vertices.empty();
    }

    bool ViewportItem::collision_aligned() const {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        return scene && !scene->meshes.empty() && scene->collision &&
            scene->collision->source->model_from_physics.has_value();
    }

    QVariantList ViewportItem::collision_rows() const {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        QVariantList rows;
        if (!scene || !scene->collision) {
            return rows;
        }
        const auto &display = *scene->collision;
        const auto &source = *display.source;
        const auto body_label = [&](std::size_t i) {
            return source.bodies[i].name.empty() ? QStringLiteral("#%1").arg(i)
                                                 : QString::fromStdString(source.bodies[i].name);
        };
        for (std::size_t i = 0; i < source.bodies.size(); ++i) {
            const auto &body = source.bodies[i];
            rows.push_back(QVariantMap{{"id", int(i + 1)},
                {"name", body_label(i)},
                {"type", QString::fromStdString(body.shape)},
                {"constraint", false},
                {"position",
                    QStringLiteral("%1, %2, %3")
                        .arg(body.position[0], 0, 'g', 5)
                        .arg(body.position[1], 0, 'g', 5)
                        .arg(body.position[2], 0, 'g', 5)},
                {"radius", body.radius ? QVariant(*body.radius) : QVariant{}},
                {"drawable", display.draws[i].triangles != 0}});
        }
        for (std::size_t i = 0; i < source.constraints.size(); ++i) {
            const auto &joint = source.constraints[i];
            rows.push_back(QVariantMap{{"id", int(source.bodies.size() + i + 1)},
                {"name", joint.name.empty() ? QStringLiteral("#%1").arg(i) : QString::fromStdString(joint.name)},
                {"type", QString::fromStdString(joint.type)},
                {"constraint", true},
                {"bodyA", body_label(joint.bodies[0])},
                {"bodyB", body_label(joint.bodies[1])},
                {"limits",
                    joint.angle_limits ? QStringLiteral("%1 … %2")
                                             .arg((*joint.angle_limits)[0], 0, 'g', 6)
                                             .arg((*joint.angle_limits)[1], 0, 'g', 6)
                                       : QString{}},
                {"drawable", true}});
        }
        return rows;
    }

    void ViewportItem::collision_source_changed() {
        collision_mode_value = 0;
        collision_selection_value = 0;
        emit collisionSourceChanged();
        emit collisionViewChanged();
    }

    void ViewportItem::set_collision_mode(int mode) {
        if (mode < 0 || mode > 2 || mode == collision_mode_value ||
            (mode && (!collision_drawable() || (mode == 1 && !collision_aligned())))) {
            return;
        }
        collision_mode_value = mode;
        emit collisionViewChanged();
    }

    void ViewportItem::set_collision_selection(int selection) {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        if (!scene || !scene->collision || selection < 0 || std::size_t(selection) > scene->collision->draws.size() ||
            selection == collision_selection_value) {
            return;
        }
        collision_selection_value = selection;
        if (selection && !collision_mode_value && collision_drawable()) {
            collision_mode_value = collision_aligned() ? 1 : 2;
        }
        emit collisionViewChanged();
    }

    /** @brief 在 GUI 线程投影同一批只读叠加顶点；选择不触发 GPU 读回。 */
    void ViewportItem::pick_collision(QPointF point) {
        const auto scene = source_geometry ? source_geometry->scene() : nullptr;
        if (!collision_mode_value || !scene || !scene->collision || width() <= 0 || height() <= 0) {
            return;
        }
        const auto &collision = *scene->collision;
        QMatrix4x4 model;
        std::copy_n(scene->display_model.data(), 16, model.data());
        const auto clip = camera.view_projection(float(width() / height())) * model;
        const auto project = [&](const asset::Vec3 &vertex, QVector3D &screen) {
            const auto p = clip * QVector4D(vertex[0], vertex[1], vertex[2], 1);
            if (p.w() <= 0 || p.z() < 0 || p.z() > p.w()) {
                return false;
            }
            screen = {float(width()) * (.5f + .5f * p.x() / p.w()),
                float(height()) * (.5f - .5f * p.y() / p.w()),
                p.z() / p.w()};
            return true;
        };
        const QVector2D cursor(point);
        int shape = 0, joint = 0;
        float nearest_depth = -1, nearest_line = 36.f;
        for (std::size_t i = 0; i < collision.draws.size(); ++i) {
            const auto &range = collision.draws[i];
            for (std::uint32_t vertex = range.first; vertex < range.first + range.triangles; vertex += 3) {
                QVector3D a, b, c;
                if (!project(collision.vertices[vertex], a) || !project(collision.vertices[vertex + 1], b) ||
                    !project(collision.vertices[vertex + 2], c)) {
                    continue;
                }
                const auto u = (b - a).toVector2D(), v = (c - a).toVector2D(), p = cursor - a.toVector2D();
                const auto det = u.x() * v.y() - u.y() * v.x();
                if (std::abs(det) < .0001f) {
                    continue;
                }
                const auto s = (p.x() * v.y() - p.y() * v.x()) / det;
                const auto t = (u.x() * p.y() - u.y() * p.x()) / det;
                const auto z = a.z() + s * (b.z() - a.z()) + t * (c.z() - a.z());
                if (s >= 0 && t >= 0 && s + t <= 1 && z > nearest_depth) {
                    nearest_depth = z;
                    shape = int(i + 1);
                }
            }
            const auto line = range.first + range.triangles;
            for (std::uint32_t vertex = line; vertex < line + range.lines; vertex += 2) {
                QVector3D a, b;
                if (!project(collision.vertices[vertex], a) || !project(collision.vertices[vertex + 1], b)) {
                    continue;
                }
                const auto ab = (b - a).toVector2D(), p = cursor - a.toVector2D();
                const auto t = ab.lengthSquared() > 0
                    ? std::clamp(QVector2D::dotProduct(p, ab) / ab.lengthSquared(), 0.f, 1.f)
                    : 0.f;
                const auto distance = (p - t * ab).lengthSquared();
                if (distance < nearest_line) {
                    nearest_line = distance;
                    joint = int(i + 1);
                }
            }
        }
        set_collision_selection(joint ? joint : shape);
    }

    void ViewportItem::mousePressEvent(QMouseEvent *event) {
        if (!this->geometry || (!this->geometry->vertex_count && !this->geometry->bounds)) {
            event->ignore();
            return;
        }
        forceActiveFocus(Qt::MouseFocusReason);
        if (camera.sequence_view_active()) {
            event->ignore();
            return;
        }
        drag_position = event->position();
        collision_press = event->position();
        collision_drag = false;
        camera.begin_navigation();
        setKeepMouseGrab(true);
        if (event->button() == Qt::RightButton) {
            grabMouse();
            if (!navigation->start(*event)) {
                stop_navigation();
                report_error(qcodex::desktop::ui_message(
                    "message.viewport-item.could_not_capture_mouse_input_for_camera_fly_mode"));
                event->ignore();
                return;
            }
            emit cameraChanged();
        }
        event->accept();
    }
    void ViewportItem::mouseMoveEvent(QMouseEvent *event) {
        if (camera_navigating()) {
            if (!(event->buttons() & Qt::RightButton)) {
                stop_navigation();
                event->ignore();
                return;
            }
            const auto delta = event->position() - drag_position;
            drag_position = event->position();
            if (!delta.isNull()) {
                camera.look(QVector2D(delta));
                update_camera();
            }
            navigation->recenter(*event);
            event->accept();
            return;
        }
        const auto delta = event->position() - drag_position;
        drag_position = event->position();
        if (event->buttons() & Qt::MiddleButton) {
            camera.pan(QVector2D(delta), float(height()));
        } else if (event->buttons() & Qt::LeftButton) {
            if (collision_mode_value && !collision_drag &&
                (event->position() - collision_press).manhattanLength() < 4) {
                event->accept();
                return;
            }
            collision_drag = true;
            camera.orbit(QVector2D(delta));
        } else {
            event->ignore();
            return;
        }
        update_camera();
        event->accept();
    }
    void ViewportItem::mouseReleaseEvent(QMouseEvent *event) {
        if (event->button() == Qt::RightButton) {
            stop_navigation();
        } else if (event->button() == Qt::LeftButton && !collision_drag &&
            (event->position() - collision_press).manhattanLength() < 4) {
            pick_collision(event->position());
        }
        if (!event->buttons()) {
            setKeepMouseGrab(false);
        }
        event->accept();
    }
    void ViewportItem::mouseUngrabEvent() {
        if (camera_navigating()) {
            stop_navigation();
        }
        QQuickItem::mouseUngrabEvent();
    }
    void ViewportItem::wheelEvent(QWheelEvent *event) {
        if (camera.sequence_view_active() || !this->geometry ||
            (!this->geometry->vertex_count && !this->geometry->bounds)) {
            event->ignore();
            return;
        }
        const auto delta =
            event->pixelDelta().isNull() ? event->angleDelta().y() * .5f : float(event->pixelDelta().y());
        if (camera_navigating()) {
            camera.adjust_speed(delta);
        } else {
            camera.zoom(delta);
            update_camera();
        }
        event->accept();
    }
    void ViewportItem::keyPressEvent(QKeyEvent *event) {
        if (event->key() == Qt::Key_Escape && camera_navigating()) {
            stop_navigation();
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_F && event->modifiers() == Qt::NoModifier && !event->isAutoRepeat()) {
            frameCamera();
            event->accept();
            return;
        }
        const auto key = event->key();
        if (camera_navigating() &&
            (key == Qt::Key_W || key == Qt::Key_A || key == Qt::Key_S || key == Qt::Key_D || key == Qt::Key_Q ||
                key == Qt::Key_E)) {
            movement_keys.insert(key);
            start_camera_timer();
            event->accept();
            return;
        }
        QQuickItem::keyPressEvent(event);
    }
    void ViewportItem::keyReleaseEvent(QKeyEvent *event) {
        if (movement_keys.contains(event->key())) {
            if (!event->isAutoRepeat()) {
                movement_keys.remove(event->key());
            }
            event->accept();
            return;
        }
        QQuickItem::keyReleaseEvent(event);
    }
    void ViewportItem::focusOutEvent(QFocusEvent *event) {
        stop_navigation(false);
        QQuickItem::focusOutEvent(event);
    }
    void ViewportItem::geometryChange(const QRectF &next, const QRectF &previous) {
        QQuickItem::geometryChange(next, previous);
        if (next != previous && camera_navigating()) {
            stop_navigation(false);
        }
        if (next.size() != previous.size()) {
            if (!camera_framed) {
                fit_model();
            } else {
                update_camera();
            }
            update();
        }
    }
    void ViewportItem::report_error(UiText error) {
        QMetaObject::invokeMethod(this, [this, generation = load_generation, error = std::move(error)] {
            if (generation != load_generation) {
                return;
            }
            error_text = error;
            if (source_geometry) {
                if (const auto notice = source_geometry->loading_notice()) {
                    notice->Fail({"viewport_failed", error.value()});
                }
            }
            emit errorChanged();
        }, Qt::QueuedConnection);
    }
    QSGNode *ViewportItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *) {
        auto *node = static_cast<ViewportNode *>(old);
        if (!this->bridge || !window() || width() <= 0 || height() <= 0) {
            delete node;
            return nullptr;
        }
        if (node && !node->matches(*this)) {
            delete node;
            node = nullptr;
        }
        if (!node) {
            if (diagnostics::Failure created_failure; !ViewportNode::open(*this, node, created_failure)) {
                report_error(ui_text(created_failure.message));
                return nullptr;
            }
        }
        if (diagnostics::Failure synced_failure; !node->sync(synced_failure)) {
            delete node;
            report_error(ui_text(synced_failure.message));
            return nullptr;
        }
        return node;
    }
    QVariantMap ViewportItem::frame_state() const {
        QVariantMap source;
        QVariantList material_issues;
        if (material_renderer && source_geometry && material_renderer->geometry() == source_geometry->scene()) {
            for (const auto &issue : material_renderer->material_execution_issues()) {
                material_issues.push_back(QVariantMap{{"mesh", issue.mesh},
                    {"slot", issue.slot},
                    {"material", QString::fromStdString(issue.material_key)},
                    {"algorithm", QString::fromStdString(issue.algorithm)},
                    {"program", QString::fromStdString(issue.program)},
                    {"variant", QString::fromStdString(issue.variant)},
                    {"executionAlgorithm", QString::fromStdString(issue.execution_algorithm)},
                    {"diagnosticDrawOmitted", issue.diagnostic_draw_omitted},
                    {"nativeSupport", QString::fromStdString(issue.native_support)},
                    {"code", QString::fromStdString(issue.code)},
                    {"message", QString::fromStdString(issue.message)},
                    {"asset", issue.source ? QString::fromStdString(issue.source->asset_id) : QString{}},
                    {"sourceId", issue.source ? QString::fromStdString(issue.source->source_id) : QString{}},
                    {"sourceGeneration", qulonglong(issue.source ? issue.source->source_generation : 0)},
                    {"sourceRevision",
                        issue.source ? QString::fromStdString(issue.source->source_revision) : QString{}}});
            }
        }
        if (source_geometry) {
            if (const auto receipt = source_geometry->receipt()) {
                source = {{"provider", QString::fromStdString(receipt->identity.provider_id)},
                    {"game", QString::fromStdString(receipt->identity.family_id)},
                    {"build", QString::fromStdString(receipt->identity.format_version)},
                    {"inputSha256", QString::fromStdString(receipt->input_sha256)},
                    {"readerRevision", QString::fromStdString(receipt->reader_revision)},
                    {"dependencyCount", qulonglong(receipt->dependencies.size())}};
            }
        }
        return {{"denoising", denoise_status_value},
            {"pathSamples", path_sample_count},
            {"pathSampleTarget", path_sample_goal},
            {"techniqueRequested", QString::fromUtf8(render::technique_name(selected_technique))},
            {"techniqueActive", active_technique()},
            {"skySample", sky_sample_value},
            {"skySampleCount", sky_sample_count()},
            {"mapEnvironmentState", map_environment_state_value},
            {"mapEnvironmentStateCount", map_environment_state_count()},
            {"mapFogState", map_fog_state_value},
            {"mapFogStateCount", map_fog_state_count()},
            {"mapWeatherRow", map_weather_row_value},
            {"mapWeatherTime", map_weather_time_value},
            {"recordedMapSurfaceWetness", recorded_map_weather[0]},
            {"recordedMapRainStrength", recorded_map_weather[1]},
            {"recordedMapRainPhase", recorded_map_weather[1] > 0.f ? recorded_map_weather[2] : 0.f},
            {"recordedMapGlobalWind", recorded_map_weather[3] > 0.f},
            {"recordedMapWindPhase", recorded_map_weather[3] > 0.f ? recorded_map_weather[2] : 0.f},
            {"recordedMapWaterSunHistoryUpdatesRemaining",
                recorded_water_sun_history_updates ? QVariant(*recorded_water_sun_history_updates) : QVariant{}},
            {"mapDirectionalLightAvailable", map_directional_light_available()},
            {"mapSpotLightsAvailable", map_spot_lights_available()},
            {"mapLighting", use_map_lighting},
            {"requestGeneration", qulonglong(load_generation)},
            {"viewRevision", qulonglong(view_revision)},
            {"recordedFrame", qulonglong(recorded_frame)},
            {"swappedFrame", qulonglong(swapped_frame)},
            {"recordedGeneration", qulonglong(recorded_generation)},
            {"recordedViewRevision", qulonglong(recorded_view_revision)},
            {"recordedImageRevision", qulonglong(recorded_image_revision)},
            {"imageRevision", qulonglong(source_geometry ? source_geometry->image_revision() : 0)},
            {"asset", source_geometry ? source_geometry->info().value("assetId") : QVariant{}},
            {"source", source},
            {"sourceTaskId", source_geometry ? source_geometry->property("qcodexDiagnosticTask") : QVariant{}},
            {"sourceReady", bool(this->geometry)},
            {"uploadPreparing", is_preparing_material},
            {"materialRendered", material_rendered()},
            {"materialExecutionIssues", material_issues},
            {"materialExecutionStatus", material_execution_status()},
            {"materialDisplay",
                material_renderer && source_geometry && material_renderer->geometry() == source_geometry->scene()
                    ? QString::fromUtf8(preview::material_display_name(material_renderer->material_display()))
                    : QString{}},
            {"materialDisplayRequested",
                QString::fromUtf8(preview::material_display_name(requested_material_display()))},
            {"materialViewRequested", QString::fromUtf8(preview::capture_views[selected_material_view])},
            {"materialReady", material_ready()}};
    }
    QString ViewportItem::renderOutput(const QVariantMap &options) {
        if (!bridge || !bridge->render_jobs()) {
            return {};
        }
        return bridge->render_jobs()->start(*this, options);
    }

    bool ViewportItem::freeze_render_input(
        std::uint32_t width, std::uint32_t height, preview::RenderInput &input, diagnostics::Failure &failure) const {
        if (!source_geometry || !source_geometry->scene() || !width || !height) {
            failure = {"invalid_render_input", "Select a prepared 3D document before rendering"};
            return false;
        }
        auto result = source_geometry->freeze_render_input();
        result.surface_mode = !use_materials || selected_surface_mode == render::SurfaceMode::normals
            ? render::SurfaceMode::normals
            : selected_surface_mode;
        if (!result.verify_sources(failure)) {
            return false;
        }
        const auto vp = camera.view_projection(float(width) / float(height));
        bool invertible = false;
        const auto inverse = vp.inverted(&invertible);
        if (!invertible) {
            failure = {"invalid_render_input", "The render camera is not invertible"};
            return false;
        }
        preview::RenderCamera frozen;
        std::copy_n(vp.constData(), 16, frozen.view_projection.begin());
        std::copy_n(inverse.constData(), 16, frozen.inverse.begin());
        const auto eye = camera.position();
        frozen.eye = {eye.x(), eye.y(), eye.z()};
        result.camera = frozen;
        result.lighting = frame_lighting();
        if (map_environment_state_value > 0) {
            result.map_environment_state = static_cast<std::uint32_t>(map_environment_state_value);
        }
        result.map_atmospheric_fog_state = static_cast<std::uint32_t>(map_fog_state_value);
        result.environment.environment = frame_environment();
        if (!environment_path.isEmpty()) {
            qcodex::render::EnvironmentInput loaded_value;
            if (!render::load_environment(std::filesystem::path(environment_path.toStdWString()),
                    bridge->executor().memory_budget(),
                    loaded_value,
                    failure,
                    {})) {
                return false;
            }
            result.environment = std::move(loaded_value);
        }
        if (!use_automatic_lod) {
            result.manual_lod = static_cast<std::uint32_t>(selected_manual_lod);
        }
        input = std::move(result);
        return true;
    }

    bool ViewportItem::freeze_capture_source(preview::RenderInput &input, diagnostics::Failure &failure) const {
        if (!verify_source(failure)) {
            return false;
        }
        input = source_geometry ? source_geometry->freeze_render_input() : preview::RenderInput{};
        input.map_atmospheric_fog_state = static_cast<std::uint32_t>(map_fog_state_value);
        return true;
    }

    bool ViewportItem::verify_source(diagnostics::Failure &operation_failure) const {
        QCODEX_MEASURE_SCOPE(Desktop::Viewport::VerifySource);
        if (!source_geometry) {
            return true;
        }
        return source_geometry->verify_sources(operation_failure);
    }

} // namespace qcodex::desktop

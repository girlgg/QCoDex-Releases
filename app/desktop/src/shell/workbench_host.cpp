#include <qcodex/io/error.hpp>
#include <qcodex/measurement/scope.hpp>
#include "rendering/viewport_item.hpp"
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QQuickItemGrabResult>
#include <QScopeGuard>
#include <qcodex/localization/message.hpp>
#include "workbench_host.hpp"
#include "rendering/vulkan_bridge.hpp"
#include "rendering/material_scene.hpp"
#include <qcodex/render/device_cache.hpp>
#include <qcodex/shader/cache.hpp>
#include <qcodex/vulkan/command_batch.hpp>
#include <qcodex/vulkan/resources.hpp>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickItem>
#include <QEvent>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QPalette>
#include <cmath>
#include <cstring>

namespace qcodex::desktop {
    /// @brief GUI 冻结来源与请求，取消位跨线程；帧采样、清理诊断和 Association 由渲染拥有线程独占，完成后交回 GUI。
    struct WorkbenchHost::FrameCapture {
        std::uint64_t token = 0;
        std::shared_ptr<vulkan::Context> context;
        void *window = nullptr;
        QSize size;
        application::CaptureCorrelation correlation;
        preview::RenderInput source;
        std::shared_ptr<const ViewportCaptureFrame> viewport;
        ViewportCaptureFrame recorded;
        std::uint64_t starting_frame = 0, host_frame = 0, host_swapped = 0;
        std::optional<diagnostics::Failure> cleanup_failure;
        measurement::Correlation measurement;
        std::atomic<bool> cancelled = false;
        std::optional<measurement::Association> association;
    };
    struct WorkbenchHost::Target {
        std::shared_ptr<vulkan::Context> context;
        VkImage image = VK_NULL_HANDLE;
        std::unique_ptr<vulkan::Image> owned_image;
        std::unique_ptr<vulkan::Buffer> owned_buffer;
        VkBuffer buffer = VK_NULL_HANDLE;
        QSize size;
        explicit Target(std::shared_ptr<vulkan::Context> value, QSize extent)
            : context(std::move(value)), size(extent) {}
        void initialize() {
            owned_image = std::make_unique<vulkan::Image>(context,
                VkExtent2D{std::uint32_t(size.width()), std::uint32_t(size.height())},
                VK_FORMAT_R8G8B8A8_UNORM,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
            owned_buffer = std::make_unique<vulkan::Buffer>(context,
                VkDeviceSize(size.width()) * size.height() * 4,
                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
            image = owned_image->handle();
            buffer = owned_buffer->handle();
            vulkan::CommandBatch batch(context);
            barrier(batch.commands(),
                VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                0,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
            batch.submit_and_wait();
        }
        void barrier(VkCommandBuffer commands,
            VkImageLayout before,
            VkImageLayout after,
            VkAccessFlags source,
            VkAccessFlags destination,
            VkPipelineStageFlags source_stage,
            VkPipelineStageFlags destination_stage) {
            VkImageMemoryBarrier value{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            value.srcAccessMask = source;
            value.dstAccessMask = destination;
            value.oldLayout = before;
            value.newLayout = after;
            value.srcQueueFamilyIndex = value.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            value.image = image;
            value.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            context->api().vkCmdPipelineBarrier(
                commands, source_stage, destination_stage, 0, 0, nullptr, 0, nullptr, 1, &value);
        }
        void release() {
            owned_buffer.reset();
            owned_image.reset();
            buffer = VK_NULL_HANDLE;
            image = VK_NULL_HANDLE;
        }
        ~Target() {
            release();
        }
    };
    WorkbenchHost::WorkbenchHost(
        VulkanBridge &graphics, const UiRunOptions &options, QSize initial, renderdoc::Capture *diagnostic)
        : graphics(graphics), options(options), diagnostic(diagnostic) {
        if (offscreen()) {
            this->control = std::make_unique<QQuickRenderControl>();
            connect(this->control.get(), &QQuickRenderControl::sceneChanged, this, [this] {
                dirty = true;
            });
            connect(this->control.get(), &QQuickRenderControl::renderRequested, this, [this] {
                dirty = true;
            });
        }
        QCoreApplication::instance()->installEventFilter(this);
        host_window = std::make_unique<QQuickWindow>(this->control.get());
        host_window->setTitle(QStringLiteral("QCoDex"));
        host_window->setFlags(Qt::Window | Qt::FramelessWindowHint);
        connect(host_window.get(), &QQuickWindow::afterRendering, this, [this] {
            ++recorded_frame;
        }, Qt::DirectConnection);
        connect(host_window.get(), &QQuickWindow::frameSwapped, this, [this] {
            swapped_frame.store(recorded_frame.load());
            if (!offscreen()) {
                QCODEX_MEASURE_FRAME_SWAPPED(Desktop::Window::FrameSwapped, swap_measurement);
            }
        }, Qt::DirectConnection);
        if (!offscreen()) {
            connect(host_window.get(),
                &QQuickWindow::beforeFrameBegin,
                this,
                &WorkbenchHost::begin_capture,
                Qt::DirectConnection);
            connect(host_window.get(),
                &QQuickWindow::afterFrameEnd,
                this,
                &WorkbenchHost::end_capture,
                Qt::DirectConnection);
        }
        connect(host_window.get(), &QQuickWindow::sceneGraphInvalidated, this, [this] {
            // Qt emits this on the rendering owner during surface teardown.
            const auto request = capture_request.load();
            if (!request || !this->diagnostic) {
                return;
            }
            request->cancelled = true;
            diagnostics::Failure failure;
            const bool settled = this->diagnostic->cancel(request->token, failure);
            rendering_capture.reset();
            request->association.reset();
            QMetaObject::invokeMethod(this, [this, request, settled, failure = std::move(failure)] {
                finish_capture(request,
                    {},
                    settled ? diagnostics::Failure{"target_destroyed", "Capture surface was destroyed"} : failure);
            }, Qt::QueuedConnection);
        }, Qt::DirectConnection);
        host_window->setProperty("qcodexOffscreen", offscreen());
        host_window->installEventFilter(this);
        host_window->resize(offscreen() ? QSize(options.width, options.height) : initial);
        if (!offscreen()) {
            host_window->setMinimumSize({920, 600});
        }
        this->graphics.attach(*host_window);
    }
    WorkbenchHost::~WorkbenchHost() {
        const auto request = capture_request.load();
        if (request) {
            request->cancelled = true;
        }
        if (this->control) {
            this->graphics.context()->wait_idle();
            this->control->invalidate();
        }
        this->target.reset();
        host_window.reset(); // Qt joins the window rendering owner before native identities disappear.
        if (request && diagnostic) {
            diagnostics::Failure failure;
            diagnostic->cancel(request->token, failure);
        }
    }
    QString WorkbenchHost::device_name() const {
        return QString::fromStdString(this->graphics.context()->info().name);
    }
    QVariantMap WorkbenchHost::graphics_metrics() const {
        const auto memory = graphics.context()->memory_usage();
        const auto stats = this->graphics.device_programs()->statistics();
        const auto cache = [](const render::NativeCacheStatistics &s) {
            return QVariantMap{{"entries", qulonglong(s.entries)},
                {"pending", qulonglong(s.pending)},
                {"builds", qulonglong(s.builds)},
                {"hits", qulonglong(s.hits)},
                {"buildMs", double(s.build_ns) / 1e6},
                {"waitMs", double(s.wait_ns) / 1e6}};
        };
        const auto c = this->graphics.compilation()->statistics();
        const auto cpu = graphics.context()->cpu_memory()->statistics();
        return {{"cpuMemory",
                    QVariantMap{{"reservedBytes", qulonglong(cpu.reserved)},
                        {"resourceBytes", qulonglong(cpu.resource_bytes)},
                        {"workspaceBytes", qulonglong(cpu.workspace_bytes)},
                        {"usedBytes", qulonglong(cpu.used)},
                        {"estimatedBytes", qulonglong(cpu.estimated)},
                        {"peakBytes", qulonglong(cpu.peak)},
                        {"pressure", qulonglong(cpu.pressure)},
                        {"reclaimedBytes", qulonglong(cpu.reclaimed)},
                        {"processWorkingSetBytes", qulonglong(cpu.process_working_set)},
                        {"processPeakWorkingSetBytes", qulonglong(cpu.process_peak_working_set)},
                        {"processPrivateBytes", qulonglong(cpu.process_private)}}},
            {"nativeMemory",
                QVariantMap{{"driverBudgetAvailable", memory.driver_budget_available},
                    {"deviceBytes", qulonglong(memory.device)},
                    {"hostBytes", qulonglong(memory.host)},
                    {"peakDeviceBytes", qulonglong(memory.peak_device)},
                    {"peakHostBytes", qulonglong(memory.peak_host)},
                    {"maximumDeviceBytes", qulonglong(memory.maximum_device)},
                    {"maximumHostBytes", qulonglong(memory.maximum_host)},
                    {"requestedDeviceBytes", qulonglong(memory.requested_device)},
                    {"requestedHostBytes", qulonglong(memory.requested_host)},
                    {"driverDeviceBytes", qulonglong(memory.driver_device)},
                    {"driverHostBytes", qulonglong(memory.driver_host)},
                    {"heapBudgetDeviceBytes", qulonglong(memory.heap_budget_device)},
                    {"heapBudgetHostBytes", qulonglong(memory.heap_budget_host)}}},
            {"materialViewports", qulonglong(PreparedMaterialScene::live_instances())},
            {"shaders", cache(stats.shaders)},
            {"programs", cache(stats.programs)},
            {"graphics", cache(stats.graphics)},
            {"compute", cache(stats.compute)},
            {"compilation",
                QVariantMap{{"entries", qulonglong(c.tracked_entries)},
                    {"retainedBytes", qulonglong(c.retained_bytes)},
                    {"parallelism", qulonglong(c.maximum.value_or(0))},
                    {"peakActive", qulonglong(c.peak_active)},
                    {"diskHits", qulonglong(c.disk_hits)},
                    {"diskMisses", qulonglong(c.disk_misses)},
                    {"diskInvalid", qulonglong(c.disk_invalid)},
                    {"diskWrites", qulonglong(c.disk_writes)},
                    {"diskWriteFailures", qulonglong(c.disk_write_failures)},
                    {"diskReadMs", double(c.disk_read_ns) / 1e6},
                    {"diskWriteMs", double(c.disk_write_ns) / 1e6},
                    {"active", qulonglong(c.active)},
                    {"completed", qulonglong(c.completed)},
                    {"failed", qulonglong(c.failed)},
                    {"hits", qulonglong(c.cache_hits)},
                    {"misses", qulonglong(c.cache_misses)},
                    {"compileMs", double(c.compile_ns) / 1e6},
                    {"admissionWaitMs", double(c.admission_wait_ns) / 1e6},
                    {"sharedWaitMs", double(c.shared_wait_ns) / 1e6}}}};
    }
    bool WorkbenchHost::initialize(diagnostics::Failure &operation_failure) try {
        QCODEX_MEASURE_SCOPE(Desktop::InitializeHost);
        if (this->control) {
            if (!this->control->initialize()) {
                operation_failure = diagnostics::Failure{"ui_initialization_failed",
                    qcodex::localization::message("message.workbench-host.qt_quick_offscreen_initialization_failed")};
                return false;
            }
            return resize_window(host_window->width(), host_window->height(), operation_failure);
        }
        host_window->show();
        return true;
    } catch (const vulkan::Error &error) {
        operation_failure = vulkan::failure(error);
        return false;
    }
    bool WorkbenchHost::resize(int width, int height) {
        diagnostics::Failure failure;
        return resize_window(width, height, failure);
    }
    bool WorkbenchHost::resize_window(int width, int height, diagnostics::Failure &operation_failure) try {
        if (width < 320 || height < 320 || width > 8192 || height > 8192) {
            operation_failure = diagnostics::Failure{"invalid_ui_dimensions",
                qcodex::localization::message("message.workbench-host.ui_dimensions_must_be_from_320_to_8192")};
            return false;
        }
        if (!this->control) {
            host_window->resize(width, height);
            return true;
        }
        const QSize pixels(
            int(std::ceil(width * this->options.pixel_ratio)), int(std::ceil(height * this->options.pixel_ratio)));
        if (quint64(pixels.width()) * pixels.height() > 64 * 1024 * 1024) {
            operation_failure = diagnostics::Failure{"ui_capture_limit",
                qcodex::localization::message("message.workbench-host.ui_capture_exceeds_64_million_pixels")};
            return false;
        }
        auto replacement = std::make_unique<Target>(this->graphics.context(), pixels);
        // 新目标的转换提交位于同一队列，并已等待真实 fence，旧 Qt target 已退休。
        replacement->initialize();
        host_window->resize(width, height);
        host_window->setRenderTarget({});
        this->target = std::move(replacement);
        auto target = QQuickRenderTarget::fromVulkanImage(
            this->target->image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_FORMAT_R8G8B8A8_UNORM, pixels);
        target.setDevicePixelRatio(this->options.pixel_ratio);
        host_window->setRenderTarget(target);
        dirty = true;
        return true;
    } catch (const vulkan::Error &error) {
        operation_failure = vulkan::failure(error);
        return false;
    }
    void WorkbenchHost::render() {
        if (!this->control || !dirty) {
            return;
        }
        dirty = false;
        this->control->polishItems();
        begin_capture();
        this->control->beginFrame();
        this->control->sync();
        this->control->render();
        this->control->endFrame();
        end_capture();
    }
    bool WorkbenchHost::capture(QImage &operation_output, diagnostics::Failure &operation_failure) try {
        QCODEX_MEASURE_SCOPE(Desktop::Screenshot::Readback);
        if (!this->control || !this->target) {
            operation_failure = diagnostics::Failure{"ui_offscreen_required",
                qcodex::localization::message(
                    "message.workbench-host.complete_ui_capture_requires_the_offscreen_host")};
            return false;
        }
        dirty = true;
        render();
        this->graphics.context()->wait_idle();
        auto &t = *this->target;
        vulkan::CommandBatch batch(this->graphics.context());
        t.barrier(batch.commands(),
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            VK_ACCESS_TRANSFER_READ_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {std::uint32_t(t.size.width()), std::uint32_t(t.size.height()), 1};
        this->graphics.context()->api().vkCmdCopyImageToBuffer(
            batch.commands(), t.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t.buffer, 1, &copy);
        t.barrier(batch.commands(),
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_ACCESS_TRANSFER_READ_BIT,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        batch.submit_and_wait();
        const auto pixels = t.owned_buffer->read();
        const auto result = QImage(reinterpret_cast<const uchar *>(pixels.data()),
            t.size.width(),
            t.size.height(),
            QImage::Format_RGBA8888_Premultiplied)
                                .copy();
        operation_output = std::move(result);
        return true;

    } catch (const vulkan::Error &error) {
        operation_failure = vulkan::failure(error);
        return false;
    }
    void WorkbenchHost::minimize() {
        if (!offscreen()) {
            host_window->showMinimized();
        }
    }
    void WorkbenchHost::maximize() {
        if (!offscreen()) {
            if (host_window->visibility() == QWindow::Maximized) {
                host_window->showNormal();
            } else {
                host_window->showMaximized();
            }
        }
    }
    void WorkbenchHost::move() {
        if (!offscreen()) {
            host_window->startSystemMove();
        }
    }
    void WorkbenchHost::resizeEdge(int edges) {
        if (!offscreen()) {
            host_window->startSystemResize(Qt::Edges(edges));
        }
    }
    void WorkbenchHost::close() {
        emit closeRequested();
    }
    void WorkbenchHost::acceptClose() {
        if (is_closing) {
            return;
        }
        if (request_exit && !request_exit()) {
            return;
        }
        is_closing = true;
        QCoreApplication::quit();
    }
    void WorkbenchHost::setDark(bool dark) {
        QPalette palette;
        const QColor background(dark ? "#11151b" : "#edf0f5"), panel(dark ? "#191e26" : "#f8f9fc"),
            raised(dark ? "#252d38" : "#ffffff"), text(dark ? "#e9eef6" : "#182638"),
            muted(dark ? "#aebacd" : "#526478"), line(dark ? "#303945" : "#dce2ec"),
            selection(dark ? "#25394f" : "#dce8f8");
        for (const auto role : {QPalette::Window, QPalette::AlternateBase}) {
            palette.setColor(role, background);
        }
        for (const auto role : {QPalette::Base, QPalette::Button, QPalette::Midlight}) {
            palette.setColor(role, panel);
        }
        for (const auto role :
            {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::HighlightedText}) {
            palette.setColor(role, text);
        }
        for (const auto role : {QPalette::Mid, QPalette::Dark, QPalette::Shadow}) {
            palette.setColor(role, line);
        }
        palette.setColor(QPalette::Light, raised);
        palette.setColor(QPalette::PlaceholderText, muted);
        palette.setColor(QPalette::Highlight, selection);
        for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
            palette.setColor(QPalette::Disabled, role, QColor(dark ? "#8794a7" : "#6d7888"));
        }
        QGuiApplication::setPalette(palette);
    }
    bool WorkbenchHost::eventFilter(QObject *object, QEvent *event) {
        if (object == QCoreApplication::instance() && event->type() == QEvent::Quit && !is_closing) {
            acceptClose();
            return true;
        }
        if (object == host_window.get() && event->type() == QEvent::Close && !is_closing) {
            event->ignore();
            emit closeRequested();
            return true;
        }
        return false;
    }
    QVariantMap WorkbenchHost::frame_state() const {
        return {{"recordedFrame", recorded_frame.load()},
            {"swappedFrame", swapped_frame.load()},
            {"offscreen", offscreen()},
            {"completion", offscreen() ? "render-control-submitted" : "window-frame-swapped"}};
    }
    void WorkbenchHost::request_frame() {
        dirty = true;
        host_window->update();
    }
    script::Result WorkbenchHost::arm_renderdoc(
        QObject &target, const std::filesystem::path &path, const script::Context &context) {
        if (!this->diagnostic || !this->diagnostic->available()) {
            return script::Result::failure("renderdoc_unavailable", "Start with --renderdoc <installation directory>");
        }
        if (this->diagnostic->pending() || this->diagnostic->capturing()) {
            return script::Result::failure("capture_busy", "Another frame capture is pending");
        }
        if (capture_result.pending) {
            return script::Result::failure("capture_busy", "The previous capture is awaiting publication");
        }
        if (auto *item = qobject_cast<QQuickItem *>(&target); item && item->window() != host_window.get()) {
            return script::Result::failure("invalid_target", "The capture target belongs to another window");
        }
        diagnostics::Failure failure;
        auto request = std::make_shared<FrameCapture>();
        if (auto *viewport = qobject_cast<ViewportItem *>(&target)) {
            if (!viewport->freeze_capture_source(request->source, failure)) {
                return script::Result{failure};
            }
            request->viewport = viewport->capture_frame();
        }
        capture_expected = target.property("frameState").toMap();
        const auto expected =
            QJsonDocument(QJsonObject::fromVariantMap(capture_expected)).toJson(QJsonDocument::Compact).toStdString();
        request->context = graphics.context(host_window.get());
        request->window = offscreen() ? nullptr : reinterpret_cast<void *>(host_window->winId());
        request->size = host_window->size();
        request->correlation = {
            context.request_id, context.task_id, target.objectName().toStdString(), expected, offscreen()};
        request->measurement = {context.task_id,
            capture_expected.value("asset").toString().toStdString(),
            capture_expected.value("requestGeneration").toULongLong(),
            capture_expected.value("recordedFrame").toULongLong() + 1};
        std::string title;
        if (!application::capture_title(request->correlation, title, failure) ||
            !diagnostic->arm(path, std::move(title), request->token, failure)) {
            return script::Result{failure};
        }
        capture_request.store(request);
        capture_target = &target;
        connect(&target, &QObject::destroyed, this, [this, weak = std::weak_ptr<FrameCapture>(request)] {
            if (const auto owned = weak.lock(); owned && capture_request.load() == owned) {
                cancel_renderdoc(owned->correlation.task_id);
            }
        });
        capture_task = context.task_id;
        capture_result = script::Result::waiting();
        if (auto *item = qobject_cast<QQuickItem *>(&target)) {
            item->update();
        }
        request_frame();
        return {true, QJsonObject{{"status", "armed"}, {"performanceSampling", false}, {"captureAltersTiming", true}}};
    }
    script::Result WorkbenchHost::renderdoc_result(std::string_view task) const {
        if (task != capture_task) {
            return script::Result::failure("unknown_capture", "This task does not own the capture");
        }
        return capture_result;
    }
    std::optional<script::Result> WorkbenchHost::cancel_renderdoc(std::string_view task) {
        if (task != capture_task) {
            return {};
        }
        if (!capture_result.pending) {
            return capture_result;
        }
        if (const auto request = capture_request.load()) {
            request->cancelled = true;
            if (diagnostic->cancel_pending(request->token)) {
                finish_capture(request,
                    {},
                    diagnostics::Failure{
                        "cancelled", "Capture cancelled before recording", diagnostics::FailureKind::cancelled});
            } else {
                request_frame();
            }
        }
        return capture_result;
    }
    void WorkbenchHost::begin_capture() {
        const auto request = capture_request.load();
        if (!request || rendering_capture) {
            return;
        }
        // Consume once; GUI may still retain the request for cancellation/publication.
        if (!diagnostic->pending()) {
            return;
        }
        diagnostics::Failure failure;
        if (request->cancelled) {
            diagnostic->cancel(request->token, failure);
            QMetaObject::invokeMethod(this, [this, request] {
                finish_capture(request,
                    {},
                    diagnostics::Failure{
                        "cancelled", "Capture cancelled before recording", diagnostics::FailureKind::cancelled});
            }, Qt::QueuedConnection);
            return;
        }
        request->starting_frame = request->viewport ? request->viewport->frame : recorded_frame.load();
        request->association.emplace([request] {
            return request->measurement;
        });
        if (!diagnostic->begin(request->token, request->context->instance(), request->window, failure)) {
            request->association.reset();
            QMetaObject::invokeMethod(this, [this, request, failure = std::move(failure)] {
                finish_capture(request, {}, failure);
            }, Qt::QueuedConnection);
            return;
        }
        rendering_capture = request;
    }
    void WorkbenchHost::end_capture() {
        const auto request = std::exchange(rendering_capture, {});
        if (!request) {
            return;
        }
        const auto restore = qScopeGuard([&] {
            request->association.reset();
        });
        std::optional<renderdoc::CaptureResult> artifact;
        std::optional<diagnostics::Failure> issue;
        diagnostics::Failure failure;
        try {
            // afterFrameEnd follows Qt submission/present on this exact window queue.
            // A queue marker's fence proves GPU completion without idling other devices.
            vulkan::CommandBatch marker(request->context);
            marker.submit_and_wait();
            request->host_frame = recorded_frame.load();
            request->host_swapped = swapped_frame.load();
            if (request->viewport) {
                request->recorded = *request->viewport;
            }
            const bool rendered =
                (request->viewport ? request->recorded.frame : request->host_frame) > request->starting_frame;
            if (!rendered) {
                if (!diagnostic->cancel(request->token, failure)) {
                    issue = failure;
                } else {
                    issue =
                        diagnostics::Failure{"target_not_rendered", "The capture target did not record in this frame"};
                }
            } else if (request->cancelled) {
                if (diagnostic->cancel(request->token, failure)) {
                    issue = diagnostics::Failure{
                        "cancelled", "Capture cancelled before completion", diagnostics::FailureKind::cancelled};
                } else {
                    issue = failure;
                }
            } else {
                renderdoc::CaptureResult completed;
                if (diagnostic->end(request->token, completed, failure)) {
                    artifact = std::move(completed);
                } else {
                    issue = failure;
                }
            }
        } catch (const vulkan::Error &error) {
            issue = vulkan::failure(error);
            if (!diagnostic->cancel(request->token, failure)) {
                issue = failure;
            }
        }
        if (diagnostic->capturing()) {
            // A failed SDK discard must stay visibly active and keep process ownership.
            // Retry only on this same rendering owner at its next frame boundary.
            request->cancelled = true;
            if (!request->cleanup_failure) {
                request->cleanup_failure = issue;
            }
            rendering_capture = request;
            return;
        }
        QMetaObject::invokeMethod(
            this, [this, request, artifact = std::move(artifact), issue = std::move(issue)]() mutable {
            finish_capture(request, std::move(artifact), std::move(issue));
        }, Qt::QueuedConnection);
    }
    void WorkbenchHost::finish_capture(const std::shared_ptr<FrameCapture> &request,
        std::optional<renderdoc::CaptureResult> artifact,
        std::optional<diagnostics::Failure> issue) {
        if (capture_request.load() != request) {
            return;
        }
        capture_request.store({});
        if (request->cleanup_failure) {
            issue = request->cleanup_failure;
        }
        if (issue) {
            capture_result = script::Result{*issue};
            return;
        }
        QVariantMap actual;
        diagnostics::Failure failure;
        if (!capture_target) {
            issue = diagnostics::Failure{"target_destroyed", "The capture target was closed"};
        } else {
            actual = capture_target->property("frameState").toMap();
            for (const auto *key : {"requestGeneration", "viewRevision", "imageRevision", "asset", "source"}) {
                if (actual.value(key) != capture_expected.value(key)) {
                    issue = diagnostics::Failure{"superseded", "The capture target source or generation changed"};
                    break;
                }
            }
            if (!issue && host_window->size() != request->size) {
                issue = diagnostics::Failure{"superseded", "The capture window was resized"};
            }
            if (!issue && request->viewport &&
                (request->recorded.generation != capture_expected.value("requestGeneration").toULongLong() ||
                    request->recorded.view_revision != capture_expected.value("viewRevision").toULongLong() ||
                    request->recorded.image_revision != capture_expected.value("imageRevision").toULongLong())) {
                issue =
                    diagnostics::Failure{"superseded", "The recorded frame belongs to a different document revision"};
            }
            actual["recordedFrame"] = qulonglong(request->viewport ? request->recorded.frame : request->host_frame);
            actual["swappedFrame"] = qulonglong(request->viewport
                    ? std::min(actual.value("swappedFrame").toULongLong(), qulonglong(request->recorded.frame))
                    : request->host_swapped);
            if (request->viewport) {
                actual["recordedGeneration"] = qulonglong(request->recorded.generation);
                actual["recordedViewRevision"] = qulonglong(request->recorded.view_revision);
                actual["recordedImageRevision"] = qulonglong(request->recorded.image_revision);
            }
        }

        if (!issue && !request->source.verify_sources(failure)) {
            issue = failure;
        }
        if (!artifact) {
            capture_result = script::Result::failure("capture_failed", "No capture artifact was returned");
            return;
        }
        // A stale source rejects publication as a current-view success, while retaining the real .rdc.
        const auto frame =
            QJsonDocument(QJsonObject::fromVariantMap(actual)).toJson(QJsonDocument::Compact).toStdString();
        std::string report;
        if (!application::capture_report(*artifact, request->correlation, frame, report, failure)) {
            capture_result = script::Result{failure};
            capture_result.value = QJsonObject{
                {"path", QString::fromStdString(artifact->path)}, {"timestamp", qint64(artifact->timestamp)}};
            return;
        }
        if (issue) {
            auto record = QJsonDocument::fromJson(QByteArray::fromStdString(report)).object();
            record.insert("publicationFailure",
                QJsonObject{{"code", QString::fromStdString(issue->code)},
                    {"message", QString::fromStdString(localization::render(issue->message, "en"))}});
            report = QJsonDocument(record).toJson(QJsonDocument::Compact).toStdString();
            capture_result = script::Result{*issue};
            capture_result.encoded_value = report;
        } else {
            capture_result = script::Result::encoded(true, report);
        }
        diagnostic->annotate(*artifact, std::move(report));
    }
    script::Result WorkbenchHost::begin_screenshot(QObject &target, const script::Context &context) {
        if (screenshot_request) {
            return script::Result::failure("screenshot_busy", "A screenshot readback is already pending");
        }
        screenshot_task = context.task_id;
        screenshot_target = &target;
        captured_image = {};
        screenshot_cancelled = false;
        screenshot_reply = script::Result::waiting();
        const auto finish = [this] {
            if (screenshot_cancelled) {
                return;
            }
            if (!screenshot_target) {
                screenshot_reply = script::Result::failure("target_destroyed", "Screenshot target was closed");
                return;
            }
            if (captured_image.isNull()) {
                screenshot_reply = script::Result::failure("readback_failed", "The UI image readback failed");
                return;
            }
            const auto frame = QJsonObject::fromVariantMap(screenshot_target->property("frameState").toMap());
            const auto host = QJsonObject::fromVariantMap(frame_state());
            screenshot_reply = {true,
                QJsonObject{{"frame", frame},
                    {"hostFrame", host},
                    {"gpuCompleted", true},
                    {"offscreen", offscreen()},
                    {"readback", offscreen() ? "render-control-image" : "qt-item-grab"}}};
        };
        if (offscreen()) {
            QImage captured_value;
            if (diagnostics::Failure captured_failure; !capture(captured_value, captured_failure)) {
                screenshot_reply = script::Result(captured_failure);
                return screenshot_reply;
            }
            captured_image = std::move(captured_value);
            finish();
            return screenshot_reply;
        }
        // Asynchronous item capture keeps the regular Qt/native frame lifecycle.
        // QQuickWindow::grabWindow performs a nested render and can invalidate native
        // viewport frame resources while an external Vulkan scene is attached.
        screenshot_request = host_window->contentItem()->grabToImage();
        if (!screenshot_request) {
            screenshot_reply = script::Result::failure("readback_failed", "Could not schedule visible UI capture");
            return screenshot_reply;
        }
        connect(screenshot_request.data(), &QQuickItemGrabResult::ready, this, [this, finish] {
            captured_image = screenshot_request->image();
            finish();
            screenshot_request.reset();
        });
        request_frame();
        return script::Result::waiting();
    }
    script::Result WorkbenchHost::screenshot_result(std::string_view task) const {
        if (task != screenshot_task) {
            return script::Result::failure("unknown_screenshot", "This task does not own the readback");
        }
        return screenshot_reply;
    }
    void WorkbenchHost::cancel_screenshot(std::string_view task) {
        if (task != screenshot_task || !screenshot_reply.pending) {
            return;
        }
        screenshot_cancelled = true;
        screenshot_reply = script::Result::failure("cancelled", "Screenshot cancelled before publication");
    }
} // namespace qcodex::desktop

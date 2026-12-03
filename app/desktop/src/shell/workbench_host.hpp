#include "script_session.hpp"
#include <qcodex/diagnostics/failure.hpp>
#pragma once
#include <qcodex/desktop/entry.hpp>
#include <QImage>
#include <QObject>
#include <QQuickWindow>
#include <QVariantMap>
#include <QElapsedTimer>
#include <qcodex/measurement/infrastructure.hpp>
#include <QPointer>
#include <QSharedPointer>
#include <qcodex/renderdoc/capture.hpp>
#include <qcodex/application/diagnostics.hpp>
#include <memory>
#include <atomic>

class QQuickRenderControl;
class QQuickItemGrabResult;
namespace qcodex::measurement {
    class Association;
}
namespace qcodex::desktop {
    class VulkanBridge;
    // Window ownership and presentation only; both hosts load the same workbench.
    class WorkbenchHost final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool offscreen READ offscreen CONSTANT)
        Q_PROPERTY(QString deviceName READ device_name CONSTANT)
        Q_PROPERTY(QVariantMap graphicsMetrics READ graphics_metrics)
        Q_PROPERTY(QVariantMap frameState READ frame_state)
    public:
        WorkbenchHost(VulkanBridge &, const UiRunOptions &, QSize initial, renderdoc::Capture *diagnostic = nullptr);
        ~WorkbenchHost() override;
        QQuickWindow &window() {
            return *host_window;
        }
        bool offscreen() const {
            return options.offscreen;
        }
        bool closing() const {
            return is_closing;
        }
        QString device_name() const;
        QVariantMap graphics_metrics() const;
        QVariantMap frame_state() const;
        void request_frame();
        script::Result arm_renderdoc(QObject &, const std::filesystem::path &, const script::Context &);
        script::Result renderdoc_result(std::string_view task) const;
        std::optional<script::Result> cancel_renderdoc(std::string_view task);
        script::Result begin_screenshot(QObject &, const script::Context &);
        script::Result screenshot_result(std::string_view task) const;
        QImage screenshot_image() const {
            return captured_image;
        }
        void cancel_screenshot(std::string_view task);
        bool initialize(diagnostics::Failure &operation_failure);
        bool resize_window(int, int, diagnostics::Failure &operation_failure);
        void set_exit_handler(std::function<bool()> handler) {
            request_exit = std::move(handler);
        }
        void render();
        bool capture(QImage &operation_output, diagnostics::Failure &operation_failure);
        Q_INVOKABLE bool resize(int width, int height);
        Q_INVOKABLE void minimize();
        Q_INVOKABLE void maximize();
        Q_INVOKABLE void move();
        Q_INVOKABLE void resizeEdge(int edges);
        Q_INVOKABLE void close();
        Q_INVOKABLE void acceptClose();
        Q_INVOKABLE void setDark(bool dark);
    signals:
        void closeRequested();

    private:
        bool eventFilter(QObject *, QEvent *) override;
        void begin_capture();
        void end_capture();
        struct Target;
        struct FrameCapture;
        /// @brief 渲染线程只消费冻结请求；完成通知排队到 GUI 后才核验来源并发布。
        void finish_capture(const std::shared_ptr<FrameCapture> &,
            std::optional<renderdoc::CaptureResult>,
            std::optional<diagnostics::Failure>);
        std::atomic<std::shared_ptr<FrameCapture>> capture_request;
        std::shared_ptr<FrameCapture> rendering_capture; // rendering owner only

        VulkanBridge &graphics;
        UiRunOptions options;
        std::unique_ptr<QQuickRenderControl> control;
        std::unique_ptr<QQuickWindow> host_window;
        std::unique_ptr<Target> target;
        std::function<bool()> request_exit;
        bool is_closing = false;
        bool dirty = true;
        std::atomic<quint64> recorded_frame = 0, swapped_frame = 0;
        measurement::detail::PresentationClock swap_measurement;
        renderdoc::Capture *diagnostic = nullptr;
        QPointer<QObject> capture_target;
        QVariantMap capture_expected;
        std::string capture_task;
        script::Result capture_result;
        QSharedPointer<QQuickItemGrabResult> screenshot_request;
        QPointer<QObject> screenshot_target;
        std::string screenshot_task;
        QImage captured_image;
        script::Result screenshot_reply;
        bool screenshot_cancelled = false;
    };
} // namespace qcodex::desktop

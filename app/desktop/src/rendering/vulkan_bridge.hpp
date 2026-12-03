#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/vulkan/context.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QObject>
#include <QSet>
#include <QVulkanInstance>
#include <map>

class QQuickWindow;
class QThread;
namespace qcodex::shader {
    class CompilerCache;
}
namespace qcodex::render {
    class StagingBudget;
    class DeviceCache;
} // namespace qcodex::render
namespace qcodex::desktop {
    // 在 QGuiApplication 之前选择 Vulkan；实际 Qt 渲染线程由窗口初始化信号登记。
    void configure_vulkan_ui();
    class RenderController;
    class VulkanBridge final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QObject *renderJobs READ render_jobs_object CONSTANT)
    public:
        static bool open(std::shared_ptr<vulkan::Context>,
            jobs::Executor &,
            std::shared_ptr<shader::CompilerCache>,
            std::shared_ptr<render::StagingBudget>,
            std::shared_ptr<render::DeviceCache>,
            std::unique_ptr<VulkanBridge> &operation_output,
            diagnostics::Failure &operation_failure);
        explicit VulkanBridge(std::shared_ptr<vulkan::Context> context,
            jobs::Executor &jobs,
            std::shared_ptr<shader::CompilerCache> compilation,
            std::shared_ptr<render::StagingBudget>,
            std::shared_ptr<render::DeviceCache>,
            QObject *parent = nullptr);
        ~VulkanBridge() override;
        // Attach before scene-graph initialization. The bridge outlives all windows.
        void attach(QQuickWindow &window);
        const std::shared_ptr<vulkan::Context> &context() const {
            return device_context;
        }
        /** @brief 每个 Qt 顶层窗口使用自己的实际 Context；同窗文档共享，跨窗不共用宿主队列。 */
        std::shared_ptr<vulkan::Context> context(QQuickWindow *) const;
        std::shared_ptr<render::DeviceCache> device_programs(QQuickWindow *) const;
        const std::shared_ptr<shader::CompilerCache> &compilation() const {
            return compilation_queue;
        }
        const std::shared_ptr<render::StagingBudget> &staging() const {
            return staging_queue;
        }
        const std::shared_ptr<render::DeviceCache> &device_programs() const {
            return program_cache;
        }
        jobs::Executor &executor() const {
            return this->jobs;
        }
        void require_submission_thread() const;
        void set_render_jobs(RenderController *value) {
            output_jobs = value;
        }
        RenderController *render_jobs() const {
            return output_jobs;
        }
        QObject *render_jobs_object() const;

    private:
        std::shared_ptr<vulkan::Context> device_context;
        jobs::Executor &jobs;
        std::shared_ptr<shader::CompilerCache> compilation_queue;
        std::shared_ptr<render::StagingBudget> staging_queue;
        std::shared_ptr<render::DeviceCache> program_cache;
        QVulkanInstance instance;
        struct WindowDevice;
        std::map<QQuickWindow *, std::shared_ptr<WindowDevice>> windows;
        mutable std::mutex thread_mutex;
        QSet<QThread *> rendering_threads;
        RenderController *output_jobs = nullptr;
    };
} // namespace qcodex::desktop

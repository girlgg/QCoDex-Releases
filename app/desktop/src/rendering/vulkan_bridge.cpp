#include <stdexcept>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include "vulkan_bridge.hpp"
#include "render_controller.hpp"
#include <qcodex/render/device_cache.hpp>
#include <QGuiApplication>
#include <QQuickGraphicsDevice>
#include <QQuickWindow>
#include <QThread>

namespace qcodex::desktop {
    struct VulkanBridge::WindowDevice {
        std::shared_ptr<vulkan::Context> context;
        std::shared_ptr<render::DeviceCache> programs;
        QVulkanInstance instance;
    };
    std::shared_ptr<vulkan::Context> VulkanBridge::context(QQuickWindow *window) const {
        const std::lock_guard lock(thread_mutex);
        return windows.at(window)->context;
    }
    std::shared_ptr<render::DeviceCache> VulkanBridge::device_programs(QQuickWindow *window) const {
        const std::lock_guard lock(thread_mutex);
        return windows.at(window)->programs;
    }
    QObject *VulkanBridge::render_jobs_object() const {
        return output_jobs;
    }
    void configure_vulkan_ui() {
        // Vulkan FIFO presentation already throttles the visible window. Avoid a
        // second timer delay in QWindow's fallback update scheduling after input.
        if (!qEnvironmentVariableIsSet("QT_QPA_UPDATE_IDLE_TIME")) {
            qputenv("QT_QPA_UPDATE_IDLE_TIME", "0");
        }
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);
    }
    VulkanBridge::VulkanBridge(std::shared_ptr<vulkan::Context> context,
        jobs::Executor &jobs,
        std::shared_ptr<shader::CompilerCache> compilation,
        std::shared_ptr<render::StagingBudget> staging,
        std::shared_ptr<render::DeviceCache> device_programs,
        QObject *parent)
        : QObject(parent), device_context(std::move(context)), jobs(jobs), compilation_queue(std::move(compilation)),
          staging_queue(std::move(staging)), program_cache(std::move(device_programs)) {
        if (!device_context) {
            throw std::invalid_argument("A Qt Vulkan bridge needs an application-owned device");
        }
        if (!compilation_queue) {
            throw std::invalid_argument("A Qt Vulkan bridge needs the application shader cache");
        }
        if (!staging_queue) {
            throw std::invalid_argument("A Qt Vulkan bridge needs the application staging budget");
        }
        if (!program_cache || program_cache->context() != device_context) {
            throw std::invalid_argument("A Qt Vulkan bridge needs the same device program cache");
        }
    }
    bool VulkanBridge::open(std::shared_ptr<vulkan::Context> context,
        jobs::Executor &jobs,
        std::shared_ptr<shader::CompilerCache> compilation,
        std::shared_ptr<render::StagingBudget> staging,
        std::shared_ptr<render::DeviceCache> device_programs,
        std::unique_ptr<VulkanBridge> &operation_output,
        diagnostics::Failure &operation_failure) {
        QCODEX_MEASURE_SCOPE(Desktop::CreateVulkanBridge);
        auto value = std::unique_ptr<VulkanBridge>(new VulkanBridge(
            std::move(context), jobs, std::move(compilation), std::move(staging), std::move(device_programs), nullptr));
        value->instance.setVkInstance(value->device_context->instance());
        value->instance.setApiVersion(QVersionNumber(1, 3, 0));
        if (!value->instance.create()) {
            operation_failure = diagnostics::Failure{"vulkan_unavailable",
                qcodex::localization::message("message.vulkan-bridge.qt_could_not_borrow_the_native_vulkan_instance")};
            return false;
        }
        operation_output = std::move(value);
        return true;
    }
    VulkanBridge::~VulkanBridge() {
        Q_ASSERT(windows.empty());
    }
    void VulkanBridge::require_submission_thread() const {
        const std::lock_guard lock(thread_mutex);
        if (!rendering_threads.contains(QThread::currentThread())) {
            throw std::logic_error("Native Qt rendering requires the registered window rendering thread");
        }
    }
    void VulkanBridge::attach(QQuickWindow &window) {
        if (!qGuiApp || QThread::currentThread() != qGuiApp->thread()) {
            throw std::logic_error("Attach a Quick window on the GUI thread before scene graph initialization");
        }
        const std::lock_guard registry_lock(thread_mutex);
        if (windows.contains(&window)) {
            return;
        }
        if (window.isSceneGraphInitialized()) {
            throw std::logic_error("Attach the native Vulkan device before initializing a Quick window");
        }
        auto device = std::make_shared<WindowDevice>();
        if (windows.empty()) {
            device->context = device_context;
            device->programs = program_cache;
            window.setVulkanInstance(&this->instance);
        } else {
            vulkan::Options options;
            options.cpu_memory = jobs.memory_budget();
            options.presentation = true;
            options.device_uuid = device_context->info().uuid;
            options.debug_annotations = device_context->api().vkCmdBeginDebugUtilsLabelEXT != nullptr;
            device->context = std::make_shared<vulkan::Context>(options);
            device->programs = std::make_shared<render::DeviceCache>(device->context);
            device->instance.setVkInstance(device->context->instance());
            device->instance.setApiVersion(QVersionNumber(1, 3, 0));
            if (!device->instance.create()) {
                throw std::runtime_error("Qt could not borrow the additional window Vulkan instance");
            }
            window.setVulkanInstance(&device->instance);
        }
        window.setGraphicsDevice(QQuickGraphicsDevice::fromDeviceObjects(device->context->physical_device(),
            device->context->device(),
            static_cast<int>(device->context->queue_family()),
            0));
        windows.emplace(&window, device);
        connect(&window, &QQuickWindow::sceneGraphInitialized, &window, [this] {
            const std::lock_guard lock(thread_mutex);
            rendering_threads.insert(QThread::currentThread());
        }, Qt::DirectConnection);
        connect(&window, &QQuickWindow::beforeFrameBegin, &window, [context = device->context] {
            QCODEX_MEASURE_WAIT(Desktop::QtSubmissionLock);
            context->submission_mutex().lock();
        }, Qt::DirectConnection);
        connect(&window, &QQuickWindow::afterFrameEnd, &window, [context = device->context] {
            context->submission_mutex().unlock();
        }, Qt::DirectConnection);
        connect(&window, &QObject::destroyed, this, [this, pointer = &window] {
            const std::lock_guard lock(thread_mutex);
            windows.erase(pointer);
        });
    }
} // namespace qcodex::desktop

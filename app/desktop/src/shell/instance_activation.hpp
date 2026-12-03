#pragma once

#include <QWinEventNotifier>

class QQuickWindow;
namespace qcodex::instance {
    class SingleInstance;
}

namespace qcodex::desktop {

    /**
     * @brief 在 GUI 线程接入实例的自动复位通知事件并恢复窗口、尝试置前或提醒。
     * @note instance 和 window 必须覆盖本对象寿命；本对象在 GUI 线程创建和销毁，
     *       销毁 notifier 后才能关闭借用句柄。拒绝关闭时继续接收通知。
     */
    class InstanceActivation final {
    public:
        InstanceActivation(instance::SingleInstance &instance, QQuickWindow &window);

    private:
        QWinEventNotifier notifier;
    };

} // namespace qcodex::desktop

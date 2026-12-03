#include "instance_activation.hpp"

#include <qcodex/desktop/entry.hpp>
#include <qcodex/instance/single_instance.hpp>
#include <QQuickWindow>
#include <Windows.h>

namespace qcodex::desktop {

    void allow_instance_foreground() noexcept {
        // No owner PID is exchanged. ASFW_ANY permits all processes, when Windows allows it.
        // Failure is expected for background callers; the owner still restores and alerts.
        AllowSetForegroundWindow(ASFW_ANY);
    }

    InstanceActivation::InstanceActivation(instance::SingleInstance &instance, QQuickWindow &window) {
        QObject::connect(&notifier, &QWinEventNotifier::activated, &notifier, [&window] {
            // The native wait has consumed this auto-reset event. Do not wait again.
            const auto handle = reinterpret_cast<HWND>(window.winId());
            if (IsIconic(handle)) {
                ShowWindow(handle, SW_RESTORE);
            }
            if (!window.isVisible()) {
                window.show();
            }
            if (!SetForegroundWindow(handle)) {
                window.alert(0);
            }
        });
        // Connect first; enabling also delivers a request pending since owner startup.
        notifier.setHandle(instance.notification_handle());
        notifier.setEnabled(true);
    }

} // namespace qcodex::desktop

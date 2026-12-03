#include "localization/message.hpp"
#include "viewport_item.hpp"
#include "shell/viewport_preferences.hpp"
#include <QScopedValueRollback>

namespace qcodex::desktop {
    QObject *ViewportItem::preferences() const {
        return this->viewport_preferences;
    }
    void ViewportItem::set_preferences(QObject *object) {
        auto *value = qobject_cast<ViewportPreferences *>(object);
        if (object && !value) {
            report_error(qcodex::desktop::ui_message(
                "message.viewport-settings.the_viewport_requires_a_separate_preferences_service"));
            return;
        }
        if (this->viewport_preferences == value) {
            return;
        }
        if (this->viewport_preferences) {
            disconnect(this->viewport_preferences, nullptr, this, nullptr);
        }
        this->viewport_preferences = value;
        if (value) {
            connect(value, &ViewportPreferences::renderingChanged, this, [this] {
                ++view_revision;
                denoise_status_value.clear();
                emit denoiseStatusChanged();
                update();
            });
            restore_preferences(value->view(), value->display);
        }
        emit preferencesChanged();
        update();
    }
    render::DenoiseOptions ViewportItem::denoise_options() const {
        return viewport_preferences ? viewport_preferences->rendering() : render::DenoiseOptions{};
    }
    void ViewportItem::initializePreferences(QObject *object) {
        const auto *value = qobject_cast<ViewportPreferences *>(object);
        if (value) {
            restore_preferences(value->view(), value->display);
            update();
        }
    }
    void ViewportItem::restore_preferences(
        const settings::LightingConfiguration &view, const ViewportDisplayState &display) {
        const QScopedValueRollback restoring(restoring_preferences, true);
        // All values were decoded before QML construction. Restoration does not
        // queue partial saves or load an unused HDR on the GUI thread.
        viewport_lighting.restore_settings(view.lighting.value_or(preview::default_lighting()));
        set_surface_mode(display.surface_mode);
        set_display_flags(display.display_flags);
        ++environment_epoch;
        environment_task.cancel();
        environment.reset();
        this->environment_path = view.environment_path ? QString::fromStdString(*view.environment_path) : QString{};
        environment_error_text.clear();
        is_preparing_environment = environment_requested = environment_force = false;
        cancel_materials(true);
        emit environmentChanged();
        emit materialChanged();
    }
    void ViewportItem::save_view_preferences() {
        if (!this->viewport_preferences || restoring_preferences) {
            return;
        }
        settings::LightingConfiguration view;
        view.lighting = viewport_lighting.settings();
        viewport_preferences->display.surface_mode = static_cast<int>(selected_surface_mode);
        viewport_preferences->display.display_flags = active_display_flags;
        if (!this->environment_path.isEmpty()) {
            view.environment_path = this->environment_path.toStdString();
        }
        this->viewport_preferences->set_view(view);
    }
}

#pragma once
#include "localization/message.hpp"
#include <qcodex/settings/repository.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QObject>
#include "configuration_save.hpp"
#include <vector>

namespace qcodex::desktop {
    /// @brief 本进程的视口显示状态，不编码进用户配置。
    struct ViewportDisplayState {
        int surface_mode = 0, display_flags = 0;
    };
    /// @brief 组合照明持久节、桌面面板偏好与独立运行显示状态，不拥有文档或 GPU 资源。
    class ViewportPreferences final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool denoiseEnabled READ denoise_enabled WRITE set_denoise_enabled NOTIFY renderingChanged)
        Q_PROPERTY(QString denoiser READ denoiser WRITE set_denoiser NOTIFY renderingChanged)
        Q_PROPERTY(bool lightingOpen READ lighting_open WRITE set_lighting_open NOTIFY panelChanged)
        Q_PROPERTY(QVariant error READ error NOTIFY errorChanged)
    public:
        ViewportPreferences(settings::Repository &, jobs::Executor &, QObject *parent = nullptr);
        ~ViewportPreferences() override;
        const settings::LightingConfiguration &view() const {
            return current.configuration;
        }
        const render::DenoiseOptions &rendering() const {
            return rendering_options;
        }
        bool denoise_enabled() const {
            return rendering_options.enabled;
        }
        QString denoiser() const {
            return rendering_options.kind == render::DenoiserKind::optix ? QStringLiteral("optix")
                                                                         : QStringLiteral("oidn");
        }
        void set_denoise_enabled(bool);
        void set_denoiser(const QString &);
        ViewportDisplayState display;
        void set_view(const settings::LightingConfiguration &);
        bool lighting_open() const {
            return current.panel.open;
        }
        void set_lighting_open(bool);
        UiText error() const {
            return error_text;
        }
        Q_INVOKABLE bool flush();
        Q_INVOKABLE void retry();
    signals:
        void panelChanged();
        void renderingChanged();
        void errorChanged();

    private:
        void changed();
        settings::LightingSection current;
        UiText error_text;
        ConfigurationSave persistence;
        render::DenoiseOptions rendering_options;
        ConfigurationSave rendering_persistence;
    };
}

#pragma once
#include "localization/message.hpp"
#include <qcodex/jobs/executor.hpp>
#include "parameters/preferences.hpp"
#include <qcodex/preview/service.hpp>
#include <QObject>
#include <QTimer>

namespace qcodex::desktop {
    // One writer for defaults shared by the browser and independent media documents.
    class PreviewPreferences final : public QObject {
        Q_OBJECT
    public:
        PreviewPreferences(std::filesystem::path configuration_root, jobs::Executor &, QObject *parent = nullptr);
        ~PreviewPreferences() override;
        const parameters::PreviewOptions &values() const {
            return preferences;
        }
        bool pending() const {
            return revision != written;
        }
        UiText error() const {
            return save_error;
        }
        void report_error(UiText value) {
            save_error = std::move(value);
            emit changed();
        }
        void remember(const std::string &binding,
            const std::string &key,
            const std::string &factory,
            const preview::Configuration &);
        void retrySave();
        bool flush();
        bool saved(std::string_view factory,
            preview::Configuration &operation_output,
            diagnostics::Failure &operation_failure) const;
    signals:
        void changed();

    private:
        void start_save();
        std::filesystem::path configuration_root;
        jobs::Executor &executor;
        parameters::PreviewOptions preferences;
        UiText save_error;
        QTimer delay;
        jobs::TaskHandle task;
        std::vector<jobs::TaskHandle> tasks;
        std::uint64_t revision = 0, written = 0, inflight = 0, epoch = 0;
        bool saving = false;
    };
} // namespace qcodex::desktop

#pragma once

#include "localization/message.hpp"
#include <qcodex/application/releases.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/update/portable.hpp>
#include <QObject>
#include <QTimer>
#include <QUrl>

namespace qcodex::desktop {
    /// @brief GUI 线程拥有的更新查询、准备与关闭交接；实际网络和 ZIP 工作在 Jobs 后台完成。
    class UpdateController final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool managed READ managed CONSTANT)
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(bool ready READ ready NOTIFY changed)
        Q_PROPERTY(bool available READ available NOTIFY changed)
        Q_PROPERTY(double progress READ progress NOTIFY changed)
        Q_PROPERTY(QString phase READ phase NOTIFY changed)
        Q_PROPERTY(QVariant error READ error NOTIFY changed)
        Q_PROPERTY(QString version READ version NOTIFY changed)
        Q_PROPERTY(QString size READ size NOTIFY changed)
        Q_PROPERTY(bool preview READ preview NOTIFY changed)
        Q_PROPERTY(QUrl releasePage READ releasePage NOTIFY changed)
    public:
        UpdateController(jobs::Executor &, std::filesystem::path data_root, std::string version);
        ~UpdateController() override;
        bool managed() const {
            return !layout.root.empty();
        }
        bool busy() const {
            return running;
        }
        bool ready() const {
            return prepared;
        }
        bool available() const {
            return selected.has_value();
        }
        double progress() const;
        QString phase() const {
            return phase_id;
        }
        QVariant error() const {
            return error_text;
        }
        QString version() const;
        QString size() const;
        bool preview() const {
            return selected && selected->preview;
        }
        QUrl releasePage() const;

        Q_INVOKABLE void check();
        Q_INVOKABLE void choose(const QUrl &);
        Q_INVOKABLE void download();
        Q_INVOKABLE void cancel();
        Q_INVOKABLE void armInstall(bool value) {
            armed = value && prepared;
        }
        Q_INVOKABLE bool commitClose(bool chinese);

    signals:
        void changed();

    private:
        struct Report {
            std::vector<application::ReleasePackage> releases;
            std::optional<application::ReleasePackage> prepared;
            bool missing_package = false;
        };
        void start(std::filesystem::path local, bool download);

        update::Layout layout;
        std::filesystem::path data_root;
        std::string current;
        jobs::TaskScope scope;
        jobs::Task<Report> task;
        QTimer refresh;
        std::vector<application::ReleasePackage> releases;
        std::optional<application::ReleasePackage> selected;
        QString phase_id = QStringLiteral("ui.UpdateDialog.idle");
        UiText error_text;
        bool running = false, prepared = false, armed = false;
    };
}

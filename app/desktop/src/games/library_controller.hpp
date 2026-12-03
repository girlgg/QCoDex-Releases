#pragma once
#include "localization/message.hpp"
#include <qcodex/sources/library.hpp>
#include <qcodex/cache/contracts.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QObject>
#include <QUrl>
#include <QVariantList>

namespace qcodex::desktop {
    class Preferences;

    class LibraryController final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QVariantList games READ games NOTIFY libraryChanged)
        Q_PROPERTY(QString selectedId READ selected_id NOTIFY libraryChanged)
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(bool cancellable READ cancellable NOTIFY changed)
        Q_PROPERTY(QVariant message READ message NOTIFY changed)
        Q_PROPERTY(QString errorCode READ error_code NOTIFY changed)
        Q_PROPERTY(double progress READ progress NOTIFY changed)
    public:
        LibraryController(
            const sources::Library &, cache::ICache &, jobs::Executor &, Preferences &, QObject *parent = nullptr);
        ~LibraryController() override;
        QVariantList games() const {
            return rows;
        }
        QString selected_id() const {
            return selected;
        }
        bool busy() const {
            return is_busy;
        }
        bool cancellable() const {
            return is_busy && can_cancel;
        }
        UiText message() const {
            return message_text;
        }
        QString error_code() const {
            return error;
        }
        double progress() const {
            return current_progress;
        }
        const std::optional<source::Registration> &active() const {
            return active_installation;
        }
        /// @brief 为仍处于活动状态的登记采用完整刷新发现的新来源范围，沿用已提交目录。
        void use_catalog_binding(const source::SourceContext &previous, const source::SourceContext &refreshed);
        /// @brief 启动时只恢复一个登记，显式进程选择优先于历史。
        void restore();
        Q_INVOKABLE void reload();
        Q_INVOKABLE void add(const QUrl &);
        Q_INVOKABLE void choose(const QString &);
        Q_INVOKABLE void update(const QString &);
        Q_INVOKABLE void relocate(const QString &, const QUrl &);
        Q_INVOKABLE void remove(const QString &);
        Q_INVOKABLE void rename(const QString &, const QString &);
        Q_INVOKABLE void cancel();
        Q_INVOKABLE void prepareClose();
        Q_INVOKABLE void resume();
    signals:
        void changed();
        void libraryChanged();
        void installationChanged(bool reuse_index);

    private:
        enum class Operation {
            load,
            restore,
            add,
            select,
            update,
            relocate,
            remove,
            rename
        };
        void run(Operation, std::string id = {}, std::filesystem::path path = {}, std::string name = {});
        const sources::Library &service;
        cache::ICache &memory;
        jobs::Executor &executor;
        Preferences &preferences;

        std::vector<jobs::TaskHandle> jobs;
        jobs::TaskHandle current;
        QVariantList rows;
        QString selected;
        QString error;
        UiText message_text;
        std::optional<source::Registration> active_installation;
        bool is_busy = false, can_cancel = false, suppress_activation = false, pending_activation = false;
        double current_progress = -1;
    };
}

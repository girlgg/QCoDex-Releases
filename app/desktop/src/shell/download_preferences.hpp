#pragma once
#include "localization/message.hpp"
#include <qcodex/settings/downloads.hpp>
#include <qcodex/settings/repository.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/http/http.hpp>
#include <QObject>
#include "configuration_save.hpp"

namespace qcodex::desktop {
    /// @brief GUI 线程拥有下载配置、代理草稿与主动连接检查，后台保存失败不撤销生效配置。
    class DownloadPreferences final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool automaticImages READ automatic_images WRITE set_automatic_images NOTIFY changed)
        Q_PROPERTY(int concurrency READ concurrency WRITE set_concurrency NOTIFY changed)
        Q_PROPERTY(int speedLimitMiB READ speed_limit_mib WRITE set_speed_limit_mib NOTIFY changed)
        Q_PROPERTY(QString proxyMode READ proxy_mode WRITE set_proxy_mode NOTIFY draftChanged)
        Q_PROPERTY(QString proxyAddress READ proxy_address WRITE set_proxy_address NOTIFY draftChanged)
        Q_PROPERTY(QString proxyBypass READ proxy_bypass WRITE set_proxy_bypass NOTIFY draftChanged)
        Q_PROPERTY(bool proxyDirty READ proxy_dirty NOTIFY draftChanged)
        Q_PROPERTY(bool testing READ testing NOTIFY connectionChanged)
        Q_PROPERTY(QString connectionResult READ connection_result NOTIFY connectionChanged)
        Q_PROPERTY(QVariant error READ error NOTIFY errorChanged)
        Q_PROPERTY(bool saving READ saving NOTIFY saveChanged)
        Q_PROPERTY(bool pending READ pending NOTIFY saveChanged)
    public:
        DownloadPreferences(settings::Repository &, jobs::Executor &, QObject *parent = nullptr);
        ~DownloadPreferences() override;
        bool automatic_images() const {
            return current.automatic_images;
        }
        int concurrency() const {
            return static_cast<int>(current.concurrency);
        }
        int speed_limit_mib() const {
            return static_cast<int>(current.speed_limit_mib);
        }
        void set_automatic_images(bool);
        void set_concurrency(int);
        void set_speed_limit_mib(int);
        UiText error() const {
            return error_text;
        }
        bool saving() const {
            return persistence.saving();
        }
        bool pending() const {
            return persistence.pending();
        }
        Q_INVOKABLE void retry();
        /// @brief 代理编辑只更新草稿；应用时一次激活并安排原子保存。
        QString proxy_mode() const {
            return QString::fromStdString(draft.proxy_mode);
        }
        QString proxy_address() const {
            return QString::fromStdString(draft.proxy_address);
        }
        QString proxy_bypass() const {
            return QString::fromStdString(draft.proxy_bypass);
        }
        void set_proxy_mode(const QString &);
        void set_proxy_address(const QString &);
        void set_proxy_bypass(const QString &);
        bool proxy_dirty() const;
        bool testing() const {
            return outstanding != 0;
        }
        QString connection_result() const {
            return connection_text;
        }
        Q_INVOKABLE bool applyProxy();
        /// @brief 用户主动测试生效配置；只发少量 HEAD 请求，不下载词库。
        Q_INVOKABLE void testConnection();
        Q_INVOKABLE bool flush();
    signals:
        void changed();
        void draftChanged();
        void connectionChanged();
        void errorChanged();
        void saveChanged();

    private:
        void update(settings::DownloadOptions);
        bool apply(const settings::DownloadOptions &, diagnostics::Failure &);
        settings::DownloadOptions current;
        settings::NetworkOptions draft;
        std::vector<http::RequestPtr> probes;
        unsigned outstanding = 0;
        QString connection_text;
        UiText error_text;
        ConfigurationSave persistence;
    };
}

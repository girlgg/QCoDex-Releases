#include <qcodex/application/download_configuration.hpp>
#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include "download_preferences.hpp"
#include <algorithm>
#include <QPointer>
#include <QUrl>

namespace qcodex::desktop {
    DownloadPreferences::DownloadPreferences(
        settings::Repository &repository, jobs::Executor &executor, QObject *parent)
        : QObject(parent), current(repository.initial().downloads), draft(current),
          persistence(repository, executor, [this] {
              return current;
          }) {
        if (diagnostics::Failure failure; !apply(current, failure)) {
            error_text = ui_text(failure.message);
        }
        connect(&persistence, &ConfigurationSave::stateChanged, this, [this] {
            error_text = persistence.error();
            emit errorChanged();
            emit saveChanged();
        });
    }
    DownloadPreferences::~DownloadPreferences() {
        for (const auto &probe : probes) {
            probe->CancelRequest();
        }
        flush();
    }
    bool DownloadPreferences::apply(const settings::DownloadOptions &next, diagnostics::Failure &failure) {
        if (next.proxy_mode != "system" && next.proxy_mode != "direct" && next.proxy_mode != "manual") {
            failure = {"invalid_http_proxy", "请选择系统、直连或手动代理"};
            return false;
        }
        auto configuration = http::HttpModule::Get().GetConfiguration();
        application::apply_download_configuration(next, configuration);
        return http::HttpModule::Get().Configure(configuration, failure);
    }
    void DownloadPreferences::set_automatic_images(bool value) {
        auto next = current;
        next.automatic_images = value;
        update(next);
    }
    void DownloadPreferences::set_concurrency(int value) {
        auto next = current;
        next.concurrency = static_cast<std::uint32_t>(std::clamp(value, 1, 32));
        update(next);
    }
    void DownloadPreferences::set_speed_limit_mib(int value) {
        auto next = current;
        next.speed_limit_mib = static_cast<std::uint32_t>(std::clamp(value, 0, 1'048'576));
        update(next);
    }
    void DownloadPreferences::update(settings::DownloadOptions next) {
        if (next == current) {
            return;
        }
        if (diagnostics::Failure failure; !apply(next, failure)) {
            error_text = ui_text(failure.message);
            emit errorChanged();
            emit changed();
            return;
        }
        current = next;
        persistence.changed();
        emit changed();
        emit saveChanged();
    }
    void DownloadPreferences::retry() {
        persistence.retry();
    }
    void DownloadPreferences::set_proxy_mode(const QString &value) {
        draft.proxy_mode = value.toStdString();
        emit draftChanged();
    }
    void DownloadPreferences::set_proxy_address(const QString &value) {
        draft.proxy_address = value.toStdString();
        emit draftChanged();
    }
    void DownloadPreferences::set_proxy_bypass(const QString &value) {
        draft.proxy_bypass = value.toStdString();
        emit draftChanged();
    }
    bool DownloadPreferences::proxy_dirty() const {
        return draft.proxy_mode != current.proxy_mode || draft.proxy_address != current.proxy_address ||
            draft.proxy_bypass != current.proxy_bypass;
    }
    bool DownloadPreferences::applyProxy() {
        auto next = current;
        next.proxy_mode = draft.proxy_mode;
        next.proxy_address = draft.proxy_address;
        next.proxy_bypass = draft.proxy_bypass;
        diagnostics::Failure failure;
        if (!apply(next, failure)) {
            error_text = ui_text(failure.message);
            emit errorChanged();
            return false;
        }
        current = std::move(next);
        error_text.clear();
        persistence.changed();
        emit errorChanged();
        emit draftChanged();
        emit changed();
        emit saveChanged();
        return true;
    }
    void DownloadPreferences::testConnection() {
        if (testing() || proxy_dirty()) {
            return;
        }
        probes.clear();
        connection_text.clear();
        outstanding = 2;
        for (const auto &url :
            {"https://api.github.com/meta", "https://raw.githubusercontent.com/github/gitignore/main/README.md"}) {
            auto request = http::HttpModule::Get().CreateRequest();
            request->SetURL(url);
            request->SetVerb("HEAD");
            request->SetResponseSizeLimit(4096);
            http::Timeouts timeouts;
            timeouts.connect = timeouts.response = timeouts.read = std::chrono::seconds(10);
            request->SetTimeouts(timeouts);
            request->SetCallbackThread(http::CallbackThread::main);
            const auto start = std::chrono::steady_clock::now();
            const auto host = QUrl(QString::fromUtf8(url)).host();
            request->OnProcessRequestComplete().BindLambda(
                [guard = QPointer<DownloadPreferences>(this), host, start](
                    http::RequestPtr completed, http::ResponsePtr response, bool success) {
                if (!guard) {
                    return;
                }
                const auto elapsed =
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start)
                        .count();
                QString detail;
                if (!success) {
                    detail = QString::fromStdString(localization::render(completed->GetFailure().message));
                } else if (response && response->status_code >= 200 && response->status_code < 300) {
                    detail = QStringLiteral("连接成功");
                } else {
                    detail = QStringLiteral("服务拒绝请求，不能确认可下载；请检查权限或限流");
                    if (response) {
                        for (const auto &name : {"Retry-After", "X-RateLimit-Remaining", "X-RateLimit-Reset"}) {
                            const auto value = response->GetHeader(name);
                            if (!value.empty()) {
                                detail += QStringLiteral("; %1=%2").arg(
                                    QString::fromUtf8(name), QString::fromStdString(value));
                            }
                        }
                    }
                }
                guard->connection_text += QStringLiteral("%1 — %2 ms，HTTP %3：%4\n")
                                              .arg(host)
                                              .arg(elapsed)
                                              .arg(response ? response->status_code : 0)
                                              .arg(detail);
                --guard->outstanding;
                emit guard->connectionChanged();
            });
            probes.push_back(request);
            request->ProcessRequest();
        }
        emit connectionChanged();
    }
    bool DownloadPreferences::flush() {
        return persistence.flush();
    }
}

#pragma once
#include "localization/message.hpp"
#include <qcodex/application/render.hpp>
#include <QObject>
#include <QVariantMap>
namespace qcodex::desktop {
    class ViewportItem;
    class RenderController final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QVariant error READ error NOTIFY changed)
        Q_PROPERTY(QVariantMap result READ result NOTIFY changed)
    public:
        RenderController(jobs::Executor &,
            const exporting::Service &,
            const catalog::Service &,
            std::shared_ptr<const materials::Compiler>,
            std::shared_ptr<shader::CompilerCache>);
        ~RenderController() override;
        QString start(ViewportItem &, const QVariantMap &);
        UiText error() const {
            return error_text;
        }
        QVariantMap result() const {
            return last_result;
        }
    signals:
        void changed();

    private:
        bool prepare_request(
            ViewportItem &, const QVariantMap &, application::RenderRequest &, diagnostics::Failure &) const;
        std::shared_ptr<const materials::Compiler> compiler;
        std::shared_ptr<shader::CompilerCache> compilation;
        application::OfflineRendering rendering;

        UiText error_text;
        QVariantMap last_result;
    };
}

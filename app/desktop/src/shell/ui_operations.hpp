#include <qcodex/diagnostics/failure.hpp>
#pragma once
#include <qcodex/desktop/entry.hpp>
#include <QHash>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QPointer>
#include <functional>
#include "shell/script_session.hpp"

#include <map>

class QQuickItem;
namespace qcodex::desktop {
    class WorkbenchHost;
    class Localization;
    // Product-local commands. No operating-system input or arbitrary code evaluation.
    class UiOperations final {
    public:
        UiOperations(WorkbenchHost &, QQuickItem &, Localization &, measurement::Session &, renderdoc::Capture *);
        void bind(const QString &, QObject &);
        int run(const UiRunOptions &, diagnostics::Failure &);

    private:
        bool target(const QJsonValue &, QObject *&operation_output, diagnostics::Failure &operation_failure);
        QJsonObject inspect(QObject *, int depth);
        bool execute(const QJsonObject &, QJsonValue &operation_output, diagnostics::Failure &operation_failure);
        script::Result execute_operation(const std::string &, const QJsonObject &, const script::Context &);
        std::optional<script::Result> cancel_operation(
            const std::string &, const QJsonObject &, const script::Context &);
        void pump();
        WorkbenchHost &host;
        QQuickItem &root;
        Localization &localization;
        measurement::Session &measurement;
        renderdoc::Capture *diagnostic;
        script::Session *session = nullptr;
        QHash<QString, QPointer<QObject>> bindings;
        QHash<int, QPointer<QObject>> objects;
        int next_id = 1;
        Qt::MouseButtons mouse_buttons;
        QElapsedTimer input_clock;
        struct Observation {
            QElapsedTimer timer;
            QPointer<QObject> object;
            QJsonObject state;
        };
        std::map<std::string, Observation> observations;
    };
} // namespace qcodex::desktop

#pragma once
#include "localization/message.hpp"
#include <qcodex/settings/repository.hpp>
#include "message.hpp"
#include <QObject>
#include <QTranslator>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
class QQmlEngine;
class QJSEngine;

namespace qcodex::desktop {
    class Localization final : public QObject {
        Q_OBJECT
        QML_NAMED_ELEMENT(L10n)
        QML_SINGLETON
        Q_PROPERTY(QString requestedLanguage READ requested_language WRITE set_requested_language NOTIFY changed)
        Q_PROPERTY(QString effectiveLanguage READ effective_language NOTIFY changed)
        Q_PROPERTY(QVariantList languages READ languages NOTIFY changed)
        Q_PROPERTY(QVariant error READ error NOTIFY changed)
    public:
        explicit Localization(settings::Repository &settings, QObject *parent = nullptr);
        static Localization *create(QQmlEngine *, QJSEngine *);
        ~Localization() override;
        QString requested_language() const {
            return requested;
        }
        QString effective_language() const {
            return effective;
        }
        QVariantList languages() const;
        UiText error() const {
            return error_text;
        }
        void set_requested_language(const QString &value);
        Q_INVOKABLE QString text(const QVariant &value) const;
        /** @brief 按当前语言选择行中已确认的名称，缺失时保留提供方生成的展示回退。 */
        Q_INVOKABLE QString assetName(const QVariant &value) const;
        /** @brief 从 ComboBox 的实际数组或 Qt 模型读取一个文本角色，保留原模型与选择值。 */
        Q_INVOKABLE QString choiceText(const QVariant &model, const QString &role, int row) const;
        Q_INVOKABLE QString join(const QVariantList &values, const QString &separator) const;
        Q_INVOKABLE QString format(const QString &id, const QVariantList &arguments = {}, int count = -1) const;
        void bind_engine(QQmlEngine &engine) {
            this->engine = &engine;
        }
    signals:
        void changed();

    private:
        class Translator final : public QTranslator {
        public:
            QString language = "en";
            bool isEmpty() const override {
                return false;
            }
            QString translate(const char *context,
                const char *source,
                const char *disambiguation = nullptr,
                int n = -1) const override;
        } translator;
        settings::Repository &settings;
        QString requested = "auto", effective = "en";
        UiText error_text;
        QQmlEngine *engine = nullptr;
        void apply();
        void mark_binding() const;
    };
}

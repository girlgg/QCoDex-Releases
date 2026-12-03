#pragma once
#include "localization/message.hpp"
#include <qcodex/preview/service.hpp>
#include "preferences.hpp"
#include <QAbstractListModel>
#include <QTimer>
#include <QVariantMap>

namespace qcodex::desktop {
    class PreviewParameters final : public QAbstractListModel {
        Q_OBJECT
        Q_PROPERTY(int count READ count NOTIFY changed)
        Q_PROPERTY(bool available READ available NOTIFY changed)
        Q_PROPERTY(bool valid READ valid NOTIFY changed)
        Q_PROPERTY(QVariant previewerName READ previewer_name NOTIFY changed)
        Q_PROPERTY(QVariantList factories READ factories NOTIFY changed)
        Q_PROPERTY(int selectedFactory READ selected_factory NOTIFY changed)
        Q_PROPERTY(QVariantMap values READ values NOTIFY changed)
        Q_PROPERTY(QVariant error READ error NOTIFY changed)
        Q_PROPERTY(bool pending READ pending NOTIFY saveChanged)
        Q_PROPERTY(QVariant saveError READ save_error NOTIFY saveChanged)
        Q_PROPERTY(QString configurationJson READ configuration_json NOTIFY configurationJsonChanged)
        Q_PROPERTY(QVariant configurationError READ configuration_error NOTIFY configurationJsonChanged)
    public:
        enum Role {
            Key = Qt::UserRole + 1,
            FieldLabel,
            Kind,
            TextValue,
            BoolValue,
            Optional,
            FieldError,
            RangeText
        };
        PreviewParameters(const preview::Service &, PreviewPreferences &, QObject *parent = nullptr);
        int rowCount(const QModelIndex &parent = {}) const override {
            return parent.isValid() ? 0 : static_cast<int>(rows.size());
        }
        QVariant data(const QModelIndex &, int) const override;
        QHash<int, QByteArray> roleNames() const override;
        int count() const {
            return rowCount();
        }
        bool available() const {
            return selected_previewer_index >= 0;
        }
        bool valid() const;
        UiText previewer_name() const;
        UiTextList factories() const;
        int selected_factory() const {
            return selected_previewer_index;
        }
        QVariantMap values() const;
        UiText error() const {
            return error_text;
        }
        bool pending() const {
            return this->preferences.pending();
        }
        UiText save_error() const {
            return this->preferences.error();
        }
        QString configuration_json() const;
        UiText configuration_error() const {
            return configuration_error_text;
        }
        std::string previewer_id() const;
        preview::Configuration configuration(std::string_view factory = {}) const;
        bool configure(std::string_view factory, const preview::Configuration &, diagnostics::Failure &);
        void set_origin(std::optional<source::SourceContext>, std::optional<asset::AssetRef>);
        Q_INVOKABLE void selectFactory(int);
        Q_INVOKABLE void setText(const QString &key, const QString &value);
        Q_INVOKABLE void setBool(const QString &key, bool);
        Q_INVOKABLE void restoreDefaults();
        Q_INVOKABLE void refresh();
        Q_INVOKABLE void retrySave() {
            this->preferences.retrySave();
        }
        Q_INVOKABLE bool flush() {
            return this->preferences.flush();
        }
        Q_INVOKABLE bool setConfigurationJson(const QString &);
        Q_INVOKABLE void clearConfigurationError();
    signals:
        void changed();
        void saveChanged();
        void configurationJsonChanged();

    private:
        struct Row {
            preview::ParameterField field;
            QString draft;
            UiText error;
            bool has_draft = false;
        };
        std::string profile_key() const;
        bool normalize(preview::Configuration &, diagnostics::Failure &) const;
        void load_factory(int);
        void set_value(const QString &, const glz::generic_sorted_u64 &, const QString &, bool parsed);
        void remember();
        const preview::Service &previews;
        PreviewPreferences &preferences;
        std::optional<source::SourceContext> installation;
        std::optional<asset::AssetRef> asset;
        preview::Support support;
        int selected_previewer_index = -1;
        std::vector<Row> rows;
        preview::Configuration current_configuration;
        UiText error_text, configuration_error_text;
    };
}

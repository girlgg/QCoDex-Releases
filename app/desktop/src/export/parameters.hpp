#pragma once
#include "localization/message.hpp"
#include <qcodex/export/service.hpp>
#include <qcodex/export/configuration.hpp>
#include <QAbstractListModel>
#include <QString>
#include <QUrl>
#include <map>

namespace qcodex::desktop {
    struct ExportGroupState {
        exporting::Group info;
        exporting::Selection selection;
        exporting::SettingsValue values;
        std::map<std::string, QString> drafts;
        std::map<std::string, UiText> errors;
        const exporting::ExporterInfo &exporter() const;
    };
    class ExportParameters final : public QAbstractListModel {
        Q_OBJECT
        Q_PROPERTY(bool available READ available NOTIFY changed)
        Q_PROPERTY(QVariant validation READ validation NOTIFY changed)
        Q_PROPERTY(QString configurationJson READ configuration_json NOTIFY changed)
        Q_PROPERTY(QVariant configurationError READ configuration_error NOTIFY changed)
        Q_PROPERTY(QString pageId READ page_id NOTIFY changed)
        Q_PROPERTY(QUrl pageUrl READ page_url NOTIFY changed)
    public:
        enum Role {
            Key = Qt::UserRole + 1,
            Label,
            Group,
            Help,
            Kind,
            TextValue,
            BoolValue,
            Choices,
            ChoiceIndex,
            FieldVisible,
            FieldError,
            GroupStart
        };
        ExportParameters(const exporting::Service &, QObject *parent = nullptr);
        int rowCount(const QModelIndex &parent = {}) const override;
        QVariant data(const QModelIndex &, int) const override;
        QHash<int, QByteArray> roleNames() const override;
        bool available() const {
            return group != nullptr;
        }
        UiText validation() const;
        QString configuration_json() const;
        UiText configuration_error() const {
            return json_error;
        }
        QString page_id() const;
        QUrl page_url() const;
        void bind(ExportGroupState *);
        void set_highest_texture_quality(bool enabled) {
            highest_texture_quality = enabled;
        }
        bool apply_texture_quality(const exporting::ExporterInfo &, exporting::Options &,
            exporting::SettingsValue &, diagnostics::Failure &) const;
        void set_asset(const QString &, const std::optional<asset::AssetRef> &);
        Q_INVOKABLE void setText(const QString &, const QString &);
        Q_INVOKABLE void setBool(const QString &, bool);
        Q_INVOKABLE void setChoice(const QString &, int);
        Q_INVOKABLE void clearAsset(const QString &);
        Q_INVOKABLE bool setConfigurationJson(const QString &);
    signals:
        void changed();
        void edited();

    private:
        void set(const std::string &, const exporting::SettingsValue &, const QString &, bool);
        const exporting::Service &service;
        ExportGroupState *group = nullptr;
        bool highest_texture_quality = true;
        UiText json_error;
    };
}

#include "localization.hpp"
#include <qcodex/localization/catalog.hpp>
#include <qcodex/localization/message.hpp>
#include <QCoreApplication>
#include <QLocale>
#include <QQmlEngine>
#include <QJSValue>
#include <QAbstractItemModel>

namespace qcodex::desktop {
    Localization *Localization::create(QQmlEngine *engine, QJSEngine *) {
        engine->throwError(
            QStringLiteral("The desktop entry must install the localization instance before loading QML"));
        return nullptr;
    }
    namespace {
        QString utf8(std::string_view value) {
            return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
        }
    }
    QString Localization::Translator::translate(
        const char *context, const char *source, const char *, int count) const {
        // ID-based Qt translations have no context. Qt's own source-based strings
        // are deliberately not interpreted as application message identifiers.
        if (!source || (context && *context)) {
            return {};
        }
        const auto translated = localization::translate(source, language.toStdString(), count);
        return translated == source ? QString{} : utf8(translated);
    }
    Localization::Localization(settings::Repository &settings, QObject *parent) : QObject(parent), settings(settings) {
        requested = utf8(settings.initial().localization.language);
        if (requested != "auto" && !localization::has_language(requested.toStdString())) {
            requested = "en";
        }
        apply();
        QCoreApplication::installTranslator(&translator);
    }
    Localization::~Localization() {
        QCoreApplication::removeTranslator(&translator);
    }
    void Localization::apply() {
        std::vector<std::string> candidates;
        if (requested == "auto") {
            for (const auto &candidate : QLocale::system().uiLanguages()) {
                candidates.push_back(candidate.toStdString());
            }
        }
        effective = requested == "auto" ? utf8(localization::match_languages(candidates)) : requested;
        translator.language = effective;
    }
    QVariantList Localization::languages() const {
        QVariantList result{QVariantMap{{"id", "auto"}, {"name", format("localization.follow_system")}}};
        for (const auto &language : localization::languages()) {
            result.push_back(QVariantMap{{"id", utf8(language.id)}, {"name", utf8(language.native_name)}});
        }
        return result;
    }
    void Localization::set_requested_language(const QString &value) {
        if (value == requested) {
            return;
        }
        if (value != "auto" && !localization::has_language(value.toStdString())) {
            return;
        }
        diagnostics::Failure save_failure;
        const bool saved = this->settings.save(settings::LocalizationOptions{value.toStdString()}, save_failure);
        if (saved) {
            requested = value;
            error_text.clear();
            apply();
        } else {
            error_text = ui_text(save_failure.message);
        }
        emit changed();
    }
    void Localization::mark_binding() const {
        if (this->engine) {
            this->engine->markCurrentFunctionAsTranslationBinding();
        }
    }
    QString Localization::text(const QVariant &input) const {
        mark_binding();
        const QVariant value =
            input.metaType() == QMetaType::fromType<QJSValue>() ? input.value<QJSValue>().toVariant() : input;
        if (value.metaType() == QMetaType::fromType<localization::Text>()) {
            return utf8(localization::render(value.value<localization::Text>(), effective.toStdString()));
        }
        return value.toString();
    }
    QString Localization::assetName(const QVariant &input) const {
        mark_binding();
        const QVariant value =
            input.metaType() == QMetaType::fromType<QJSValue>() ? input.value<QJSValue>().toVariant() : input;
        const auto row = value.toMap();
        const auto first = row.value(effective.startsWith("zh") ? "chineseName" : "englishName").toString();
        if (!first.isEmpty()) {
            return first;
        }
        const auto internal = row.value("internalName").toString();
        if (!internal.isEmpty()) {
            return internal;
        }
        return text(row.value("title", row.value("assetName", row.value("name"))));
    }
    QString Localization::choiceText(const QVariant &input, const QString &role, int row) const {
        mark_binding();
        if (row < 0) {
            return {};
        }
        const QVariant model =
            input.metaType() == QMetaType::fromType<QJSValue>() ? input.value<QJSValue>().toVariant() : input;
        if (auto *source = qobject_cast<QAbstractItemModel *>(model.value<QObject *>())) {
            int role_id = Qt::DisplayRole;
            if (!role.isEmpty()) {
                const auto roles = source->roleNames();
                role_id = roles.key(role.toUtf8(), -1);
            }
            return role_id >= 0 && row < source->rowCount() ? text(source->data(source->index(row, 0), role_id))
                                                            : QString{};
        }
        const auto values = model.toList();
        if (row >= values.size()) {
            return {};
        }
        return text(role.isEmpty() ? values[row] : values[row].toMap().value(role));
    }
    QString Localization::join(const QVariantList &values, const QString &separator) const {
        mark_binding();
        QStringList strings;
        for (const auto &value : values) {
            strings.push_back(text(value));
        }
        return strings.join(separator);
    }
    QString Localization::format(const QString &id, const QVariantList &arguments, int count) const {
        mark_binding();
        localization::Message message{id.toStdString(), {}, count};
        for (const auto &argument : arguments) {
            switch (argument.metaType().id()) {
            case QMetaType::LongLong:
            case QMetaType::Int:
                message.arguments.emplace_back(static_cast<std::int64_t>(argument.toLongLong()));
                break;
            case QMetaType::ULongLong:
            case QMetaType::UInt:
                message.arguments.emplace_back(static_cast<std::uint64_t>(argument.toULongLong()));
                break;
            case QMetaType::Double:
            case QMetaType::Float:
                message.arguments.emplace_back(argument.toDouble());
                break;
            case QMetaType::Bool:
                message.arguments.emplace_back(argument.toBool());
                break;
            default:
                if (argument.metaType() == QMetaType::fromType<localization::Text>()) {
                    message.arguments.emplace_back(argument.value<localization::Text>());
                } else {
                    message.arguments.emplace_back(argument.toString().toUtf8().toStdString());
                }
                break;
            }
        }
        return utf8(localization::render(localization::Text(std::move(message)), effective.toStdString()));
    }
}

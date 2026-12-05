#include <qcodex/serialization/json.hpp>
#include <qcodex/serialization/values.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/localization/message.hpp>
#include "localization/message.hpp"
#include "parameters.hpp"
#include "format_pages.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>

namespace qcodex::desktop::export_configuration {
    /// @brief 导出参数编辑器交换的版本化配置，字段由实际导出工厂校验。
    struct Document {
        std::uint32_t schema_version = 0;
        exporting::SettingsValue values;
        bool version_seen = false, values_seen = false;
    };
    struct ReadOptions : serialization::JsonReadOptions {
        constexpr ReadOptions() {
            error_on_unknown_keys = true;
        }
    };
    struct PrettyOptions : serialization::JsonWriteOptions {
        std::uint8_t indentation_width = 2;
        constexpr PrettyOptions() {
            prettify = true;
        }
    };
}
template<> struct glz::meta<qcodex::desktop::export_configuration::Document> {
    using T = qcodex::desktop::export_configuration::Document;
    static constexpr auto read_version = [](T &document, glz::raw_json_view raw, glz::context &context) {
        if (document.version_seen) {
            context.error = glz::error_code::syntax_error;
            return;
        }
        document.version_seen = true;
        qcodex::serialization::read_integer(raw, document.schema_version, context);
    };
    static constexpr auto read_values = [](T &document, glz::raw_json_view raw, glz::context &context) {
        if (document.values_seen) {
            context.error = glz::error_code::syntax_error;
            return;
        }
        document.values_seen = true;
        if (const auto error = glz::read<qcodex::serialization::JsonReadOptions{}>(document.values, raw.str); error) {
            context.error = error.ec;
        }
    };
    static constexpr auto value = glz::object("schema_version",
        glz::custom<read_version, &T::schema_version>,
        "values",
        glz::custom<read_values, &T::values>);
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};
namespace qcodex::desktop {
    namespace {
        using Json = exporting::SettingsValue;
        UiText text(const localization::Text &value) {
            return ui_text(value);
        }
        QString text(const Json &value) {
            return value.is_null()
                ? QString{}
                : QString::fromStdString(value.is_string()
                          ? value.get_string()
                          : glz::write<serialization::JsonWriteOptions{}>(value).value_or(std::string{}));
        }
    } // namespace
    const exporting::ExporterInfo &ExportGroupState::exporter() const {
        const auto found = std::ranges::find(info.exporters, selection.exporter_id, &exporting::ExporterInfo::id);
        if (found == info.exporters.end()) {
            diagnostics::fatal(localization::render(diagnostics::Failure{"invalid_export",
                qcodex::localization::message("message.parameters.the_current_exporter_does_not_belong_to_the_binding")}
                    .message));
        }
        return *found;
    }
    ExportParameters::ExportParameters(const exporting::Service &service, QObject *parent)
        : QAbstractListModel(parent), service(service) {}
    bool ExportParameters::apply_texture_quality(const exporting::ExporterInfo &exporter,
        exporting::Options &configuration, Json &values, diagnostics::Failure &failure) const {
        if (!service.settings_values(exporter.id, configuration, values, failure)) {
            return false;
        }
        const auto field = std::ranges::find(exporter.settings.fields, "quality", &exporting::Field::key);
        const auto quality = highest_texture_quality ? "highest" : "local_highest";
        if (field == exporter.settings.fields.end() ||
            std::ranges::find(field->choices, quality, &exporting::Choice::value) == field->choices.end() ||
            !values.is_object() || !values.get_object().contains("quality") ||
            (values.at("quality").is_string() && values.at("quality").get_string() == quality)) {
            return true;
        }
        values["quality"] = std::string(quality);
        return service.parse_settings(exporter.id, values, configuration, failure, exporter.settings.version);
    }
    void ExportParameters::bind(ExportGroupState *group) {
        beginResetModel();
        this->group = group;
        json_error.clear();
        endResetModel();
        emit changed();
    }
    int ExportParameters::rowCount(const QModelIndex &parent) const {
        return parent.isValid() || !this->group ? 0 : static_cast<int>(this->group->exporter().settings.fields.size());
    }
    QHash<int, QByteArray> ExportParameters::roleNames() const {
        return {{Key, "fieldKey"},
            {Label, "fieldLabel"},
            {Group, "fieldGroup"},
            {Help, "fieldHelp"},
            {Kind, "fieldKind"},
            {TextValue, "textValue"},
            {BoolValue, "boolValue"},
            {Choices, "choices"},
            {ChoiceIndex, "choiceIndex"},
            {FieldVisible, "fieldVisible"},
            {FieldError, "fieldError"},
            {GroupStart, "groupStart"}};
    }
    QVariant ExportParameters::data(const QModelIndex &index, int role) const {
        if (!index.isValid() || index.column() != 0 || index.row() < 0 || index.row() >= rowCount()) {
            return {};
        }
        const auto &f = this->group->exporter().settings.fields[std::size_t(index.row())];
        const auto &v = this->group->values.at(f.key);
        switch (role) {
        case Key:
            return QString::fromStdString(f.key);
        case Label:
            return ui_text(f.label);
        case Group:
            return ui_text(f.group);
        case Help:
            return f.type == exporting::FieldType::integer || f.type == exporting::FieldType::real
                ? qcodex::desktop::ui_message("message.parameters.range", {f.minimum, f.maximum})
                : ui_text(f.description);
        case Kind:
            return static_cast<int>(f.type);
        case TextValue:
            if (const auto draft = this->group->drafts.find(f.key); draft != this->group->drafts.end()) {
                return draft->second;
            }
            if (f.type == exporting::FieldType::asset_reference && !v.is_null()) {
                return text(v.at("asset_id"));
            }
            return text(v);
        case BoolValue:
            return v.is_boolean() && v.get<bool>();
        case Choices: {
            UiTextList values;
            for (const auto &choice : f.choices) {
                values.push_back(ui_text(choice.label));
            }
            return values;
        }
        case ChoiceIndex: {
            const auto found = std::ranges::find_if(f.choices, [&](const auto &c) {
                return v.is_string() && c.value == v.get_string();
            });
            return found == f.choices.end() ? -1 : static_cast<int>(found - f.choices.begin());
        }
        case FieldVisible:
            return !f.visible_when ||
                serialization::equal_values(this->group->values.at(f.visible_when->field), f.visible_when->equals);
        case GroupStart:
            return index.row() == 0 ||
                this->group->exporter().settings.fields[std::size_t(index.row() - 1)].group != f.group;
        case FieldError: {
            const auto found = this->group->errors.find(f.key);
            return found == this->group->errors.end() ? QString{} : found->second;
        }
        default:
            return {};
        }
    }
    UiText ExportParameters::validation() const {
        if (!this->group) {
            return {};
        }
        UiText result;
        for (const auto &[key, error] : this->group->errors) {
            result += error + "\n";
        }
        if (diagnostics::Failure checked_failure; !this->service.validate_settings(this->group->selection.exporter_id,
                this->group->selection.configuration,
                this->group->info.sample,
                checked_failure)) {
            result += ui_text(checked_failure.message);
        }
        return result;
    }
    QUrl ExportParameters::page_url() const {
        return export_page(this->group ? this->group->exporter().settings.page_id : std::string{});
    }
    QString ExportParameters::page_id() const {
        return this->group ? QString::fromStdString(this->group->exporter().settings.page_id) : QString{};
    }
    QString ExportParameters::configuration_json() const {
        if (!this->group) {
            return {};
        }
        const export_configuration::Document document{this->group->exporter().settings.version, this->group->values};
        return QString::fromStdString(
            glz::write<export_configuration::PrettyOptions{}>(document).value_or(std::string{}));
    }
    void ExportParameters::set(const std::string &key, const Json &value, const QString &draft, bool parsed) {
        if (!this->group || key == "quality" || key == "mip" ||
            std::ranges::find(this->group->exporter().settings.fields, key, &exporting::Field::key) ==
                this->group->exporter().settings.fields.end()) {
            return;
        }
        this->group->drafts[key] = draft;
        auto candidate = this->group->values;
        candidate[key] = value;
        if (!parsed) {
            this->group->errors[key] = ui_message("message.parameters.invalid_parameter_format");
        } else {
            qcodex::exporting::Options typed_value;
            if (diagnostics::Failure typed_failure; !this->service.parse_settings(this->group->selection.exporter_id,
                    candidate,
                    typed_value,
                    typed_failure,
                    this->group->exporter().settings.version)) {
                this->group->errors[key] = ui_text(typed_failure.message);
            } else {
                this->group->selection.configuration = std::move(typed_value);
                this->group->values = std::move(candidate);
                this->group->errors.erase(key);
                const auto field =
                    std::ranges::find(this->group->exporter().settings.fields, key, &exporting::Field::key);
                if (field->type != exporting::FieldType::integer && field->type != exporting::FieldType::real &&
                    field->type != exporting::FieldType::object) {
                    this->group->drafts.erase(key);
                }
                json_error.clear();
                emit edited();
            }
        }
        if (rowCount()) {
            emit dataChanged(
                index(0), index(rowCount() - 1), {TextValue, BoolValue, ChoiceIndex, FieldVisible, FieldError});
        }
        emit changed();
    }
    void ExportParameters::setText(const QString &key, const QString &value) {
        if (!this->group) {
            return;
        }
        const auto name = key.toStdString();
        const auto found = std::ranges::find(this->group->exporter().settings.fields, name, &exporting::Field::key);
        if (found == this->group->exporter().settings.fields.end()) {
            return;
        }
        auto bytes = value.trimmed().toStdString();
        std::string_view raw = bytes;
        if (raw.starts_with('+')) {
            raw.remove_prefix(1);
        }
        Json parsed;
        bool good = false;
        if (found->optional && raw.empty()) {
            good = true;
        } else if (found->type == exporting::FieldType::integer) {
            std::int64_t v = 0;
            const auto result = std::from_chars(raw.data(), raw.data() + raw.size(), v);
            good = !raw.empty() && result.ec == std::errc{} && result.ptr == raw.data() + raw.size();
            if (good) {
                parsed = v;
            }
        } else if (found->type == exporting::FieldType::real) {
            double v = 0;
            const auto result = std::from_chars(raw.data(), raw.data() + raw.size(), v);
            good =
                !raw.empty() && result.ec == std::errc{} && result.ptr == raw.data() + raw.size() && std::isfinite(v);
            if (good) {
                parsed = v;
            }
        } else if (found->type == exporting::FieldType::object) {
            const auto error = glz::read<export_configuration::ReadOptions{}>(parsed, raw);
            good = !error && parsed.is_object();
        }
        set(name, parsed, value, good);
    }
    void ExportParameters::setBool(const QString &key, bool value) {
        set(key.toStdString(), value, {}, true);
    }
    void ExportParameters::setChoice(const QString &key, int choice) {
        if (!this->group) {
            return;
        }
        const auto found =
            std::ranges::find(this->group->exporter().settings.fields, key.toStdString(), &exporting::Field::key);
        if (found == this->group->exporter().settings.fields.end() || choice < 0 ||
            std::size_t(choice) >= found->choices.size()) {
            return;
        }
        set(found->key, found->choices[std::size_t(choice)].value, {}, true);
    }
    void ExportParameters::set_asset(const QString &key, const std::optional<asset::AssetRef> &ref) {
        Json value;
        if (ref) {
            exporting::SettingsValue encoded_value;
            if (diagnostics::Failure encoded_failure;
                !exporting::reference_value(*ref, encoded_value, encoded_failure)) {
                if (this->group) {
                    this->group->errors[key.toStdString()] = ui_text(encoded_failure.message);
                }
                emit changed();
                return;
            }
            value = std::move(encoded_value);
        }
        set(key.toStdString(), value, {}, true);
    }
    void ExportParameters::clearAsset(const QString &key) {
        set_asset(key, {});
    }
    bool ExportParameters::setConfigurationJson(const QString &source) {
        if (!this->group) {
            return false;
        }
        std::pair<exporting::Options, Json> prepared_value;
        if (diagnostics::Failure prepared_failure; ![&]() -> bool {
            export_configuration::Document document;
            const auto source_text = source.toUtf8().toStdString();
            if (const auto error = glz::read<export_configuration::ReadOptions{}>(document, source_text); error) {
                prepared_failure = {"invalid_export", glz::format_error(error, source_text)};
                return false;
            }
            qcodex::exporting::Options typed;
            if (!this->service.parse_settings(this->group->selection.exporter_id,
                    document.values,
                    typed,
                    prepared_failure,
                    document.schema_version)) {
                return false;
            }
            exporting::SettingsValue values;
            if (!apply_texture_quality(this->group->exporter(), typed, values, prepared_failure)) {
                return false;
            }
            prepared_value = std::pair{std::move(typed), std::move(values)};
            return true;
        }()) {
            json_error = ui_text(prepared_failure.message);
            emit changed();
            return false;
        }
        auto [typed, values] = std::move(prepared_value);
        beginResetModel();
        this->group->selection.configuration = std::move(typed);
        this->group->values = std::move(values);
        this->group->errors.clear();
        this->group->drafts.clear();
        json_error.clear();
        endResetModel();
        emit edited();
        emit changed();
        return true;
    }
} // namespace qcodex::desktop

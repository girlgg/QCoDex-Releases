#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include "parameters.hpp"
#include "parameters/profile_exchange.hpp"
#include "installation_identity.hpp"
#include <qcodex/preview/media_previewer.hpp>
#include <qcodex/preview/window_previewer.hpp>
#include <algorithm>
#include <qcodex/serialization/json.hpp>

namespace qcodex::desktop {
    namespace {
        using Json = glz::generic_sorted_u64;
        UiText text(const localization::Text &value) {
            return ui_text(value);
        }
        QString text(const Json &v) {
            if (v.is_null()) {
                return {};
            }
            if (v.is_string()) {
                return QString::fromStdString(v.get_string());
            }
            std::string text;
            if (glz::write<serialization::JsonWriteOptions{}>(v, text)) {
                return {};
            }
            return QString::fromStdString(text);
        }
    } // namespace
    PreviewParameters::PreviewParameters(
        const preview::Service &previews, PreviewPreferences &preferences, QObject *parent)
        : QAbstractListModel(parent), previews(previews), preferences(preferences) {
        connect(&this->preferences, &PreviewPreferences::changed, this, &PreviewParameters::saveChanged);
        connect(this, &PreviewParameters::changed, this, &PreviewParameters::configurationJsonChanged);
    }
    QHash<int, QByteArray> PreviewParameters::roleNames() const {
        return {{Key, "parameterKey"},
            {FieldLabel, "fieldLabel"},
            {Kind, "kind"},
            {TextValue, "textValue"},
            {BoolValue, "boolValue"},
            {Optional, "optionalValue"},
            {FieldError, "fieldError"},
            {RangeText, "rangeText"}};
    }
    QVariant PreviewParameters::data(const QModelIndex &item, int role) const {
        if (!item.isValid() || item.row() < 0 || item.row() >= rowCount()) {
            return {};
        }
        const auto &row = rows[item.row()];
        const auto &f = row.field;
        const auto &value = current_configuration.values.at(f.key);
        switch (role) {
        case Key:
            return QString::fromStdString(f.key);
        case FieldLabel:
            return ui_text(f.label);
        case Kind:
            return f.type == preview::ParameterType::boolean ? 0 : 1;
        case TextValue:
            return row.has_draft ? row.draft : text(value);
        case BoolValue:
            return value.is_boolean() && value.get<bool>();
        case Optional:
            return f.optional;
        case FieldError:
            return row.error;
        case RangeText:
            return f.type == preview::ParameterType::integer
                ? qcodex::desktop::ui_message("message.parameters.range", {f.minimum, f.maximum})
                : QString{};
        default:
            return {};
        }
    }
    bool PreviewParameters::valid() const {
        return available() && std::ranges::none_of(rows, [](const auto &row) {
            return !row.error.isEmpty();
        });
    }
    UiText PreviewParameters::previewer_name() const {
        return available() ? ui_text(support.previewers[selected_previewer_index].descriptor.name) : QString{};
    }
    UiTextList PreviewParameters::factories() const {
        UiTextList out;
        for (const auto &f : support.previewers) {
            out.push_back(ui_text(f.descriptor.name));
        }
        return out;
    }
    std::string PreviewParameters::previewer_id() const {
        return available() ? support.previewers[selected_previewer_index].descriptor.id : std::string{};
    }
    preview::Configuration PreviewParameters::configuration(std::string_view factory) const {
        return factory.empty() || factory == previewer_id() ? current_configuration : preview::Configuration{};
    }
    QVariantMap PreviewParameters::values() const {
        QVariantMap out;
        for (const auto &[key, value] : current_configuration.values.get_object()) {
            QVariant v;
            if (value.is_boolean()) {
                v = value.get<bool>();
            } else if ((value.is_int64() || value.is_uint64())) {
                v = QVariant::fromValue<qlonglong>(value.as<std::int64_t>());
            }
            out.insert(QString::fromStdString(key), v);
        }
        return out;
    }
    std::string PreviewParameters::profile_key() const {
        if (!available() || !support.binding) {
            return {};
        }
        const auto &f = support.previewers[selected_previewer_index];
        return f.descriptor.id;
    }
    namespace {
        bool normalize_for(std::string_view id, preview::Configuration &value, diagnostics::Failure &failure) {
            if (id == "builtin.preview.record" || id == "builtin.preview.data" || id == "builtin.preview.text" ||
                id == "builtin.preview.structured" || id == "builtin.preview.binary") {
                qcodex::preview::WindowPreviewer factory_value;
                if (!preview::WindowPreviewer::open(id, factory_value, failure)) {
                    return false;
                }
                qcodex::preview::Configuration checked_value;
                if (!factory_value.validate_settings(value, checked_value, failure)) {
                    return false;
                }
                value = std::move(checked_value);
            } else {
                qcodex::preview::MediaPreviewer factory_value;
                if (!preview::MediaPreviewer::open(id, factory_value, failure)) {
                    return false;
                }
                qcodex::preview::Configuration checked_value;
                if (!factory_value.validate_settings(value, checked_value, failure)) {
                    return false;
                }
                value = std::move(checked_value);
            }
            return true;
        }
    } // namespace
    bool PreviewParameters::normalize(preview::Configuration &value, diagnostics::Failure &failure) const {
        return normalize_for(previewer_id(), value, failure);
    }

    void PreviewParameters::set_origin(
        std::optional<source::SourceContext> installation, std::optional<asset::AssetRef> asset) {
        if (available() && this->asset == asset && this->installation && installation &&
            same_preview_installation(*this->installation, *installation)) {
            return;
        }
        this->installation = std::move(installation);
        this->asset = std::move(asset);
        support = {};
        error_text.clear();
        if (this->installation && this->asset) {
            qcodex::preview::Support inspected_value;
            diagnostics::Failure inspected_failure;
            const bool inspected =
                this->previews.inspect(*this->installation, *this->asset, inspected_value, inspected_failure);
            if (inspected) {
                support = std::move(inspected_value);
            } else {
                error_text = ui_text(inspected_failure.message);
            }
        }
        int selected = -1;
        if (support.binding) {
            const auto &b = *support.binding;
            auto chosen = b.default_previewer;
            const auto &choices = this->preferences.values().choices;
            const auto found = choices.find(b.id);
            if (found != choices.end()) {
                chosen = found->second;
            }
            for (std::size_t i = 0; i < support.previewers.size(); ++i) {
                if (support.previewers[i].descriptor.id == chosen) {
                    selected = static_cast<int>(i);
                }
            }
            if (selected < 0) {
                for (std::size_t i = 0; i < support.previewers.size(); ++i) {
                    if (support.previewers[i].descriptor.id == b.default_previewer) {
                        selected = static_cast<int>(i);
                    }
                }
            }
        }
        if (error_text.isEmpty() && !support.reason.empty()) {
            error_text = ui_text(support.reason);
        }
        load_factory(selected);
    }
    void PreviewParameters::load_factory(int value) {
        beginResetModel();
        selected_previewer_index = value;
        rows.clear();
        current_configuration = {};
        configuration_error_text.clear();
        if (available()) {
            const auto &info = support.previewers[selected_previewer_index];
            current_configuration.schema_version = info.settings.version;
            for (const auto &field : info.settings.fields) {
                rows.push_back({field, {}, {}, false});
                current_configuration.values[field.key] = field.default_value;
            }
            preview::Configuration saved_value;
            diagnostics::Failure saved_failure;
            const bool saved = preferences.saved(info.descriptor.id, saved_value, saved_failure);
            if (saved) {
                current_configuration = std::move(saved_value);
            } else {
                preferences.report_error(ui_text(saved_failure.message));
            }
            const auto &profiles = this->preferences.values().configurations;
            const auto found = profiles.find(profile_key());
            if (found != profiles.end()) {
                glz::generic_sorted_u64 encoded_value;
                diagnostics::Failure encoded_failure;
                const bool encoded =
                    parameters::exchange::encode_preview(found->second, encoded_value, encoded_failure);
                bool restored = false;
                if (encoded) {
                    preview::Configuration candidate{found->second.schema_version, std::move(encoded_value)};
                    diagnostics::Failure failure;
                    restored = normalize(candidate, failure);
                    if (restored) {
                        current_configuration = std::move(candidate);
                    }
                }
                if (!restored) {
                    this->preferences.report_error(
                        ui_message("message.parameters.saved_read_parameters_are_unavailable_defaults_are_in_use"));
                }
            }
            for (const auto &field : info.settings.fields) {
                if (field.source_local) {
                    current_configuration.values[field.key] = field.default_value;
                }
            }
        }
        endResetModel();
        emit changed();
    }
    void PreviewParameters::selectFactory(int value) {
        if (value < 0 || value >= static_cast<int>(support.previewers.size()) || value == selected_previewer_index) {
            return;
        }
        load_factory(value);
        remember();
    }
    void PreviewParameters::refresh() {
        auto installation = this->installation;
        auto asset = this->asset;
        this->asset.reset();
        set_origin(std::move(installation), std::move(asset));
    }
    void PreviewParameters::restoreDefaults() {
        if (!available()) {
            return;
        }
        beginResetModel();
        current_configuration = {};
        current_configuration.schema_version = support.previewers[selected_previewer_index].settings.version;
        for (auto &row : rows) {
            current_configuration.values[row.field.key] = row.field.default_value;
            row.error.clear();
            row.draft.clear();
            row.has_draft = false;
        }
        endResetModel();
        remember();
        emit changed();
    }
    void PreviewParameters::setText(const QString &key, const QString &value) {
        const auto utf8 = value.trimmed().toStdString();
        const auto field = std::ranges::find(rows, key.toStdString(), [](const auto &row) -> const std::string & {
            return row.field.key;
        });
        if (field != rows.end() && field->field.type == preview::ParameterType::string) {
            set_value(key, utf8.empty() ? Json{} : Json(utf8), value, true);
            return;
        }
        Json parsed;
        const bool good = utf8.empty() || !glz::read<serialization::JsonReadOptions{}>(parsed, utf8);
        set_value(key, parsed, value, good);
    }
    void PreviewParameters::setBool(const QString &key, bool value) {
        set_value(key, Json(value), {}, true);
    }
    void PreviewParameters::set_value(const QString &key, const Json &value, const QString &draft, bool parsed) {
        if (!available()) {
            return;
        }
        const auto name = key.toStdString();
        const auto found = std::ranges::find(rows, name, [](const auto &row) -> const std::string & {
            return row.field.key;
        });
        if (found == rows.end()) {
            return;
        }
        auto &row = *found;
        row.draft = draft;
        row.has_draft = true;
        auto candidate = current_configuration;
        candidate.values[name] = value;
        diagnostics::Failure failure;
        if (parsed && normalize(candidate, failure)) {
            current_configuration = std::move(candidate);
            row.error.clear();
            row.has_draft = false;
            remember();
        } else {
            row.error = row.field.type == preview::ParameterType::integer
                ? qcodex::desktop::ui_message("message.parameters.enter_an_integer_from_to",
                      {row.field.minimum,
                          row.field.maximum,
                          row.field.optional ? qcodex::desktop::ui_message("message.parameters.or_leave_blank")
                                             : QStringLiteral("。")})
                : qcodex::desktop::ui_message("message.parameters.invalid_parameter_value");
        }
        const auto idx = index(static_cast<int>(found - rows.begin()));
        emit dataChanged(idx, idx, {TextValue, BoolValue, FieldError});
        emit changed();
    }
    void PreviewParameters::remember() {
        if (available()) {
            auto persistent = current_configuration;
            for (const auto &row : rows) {
                if (row.field.source_local) {
                    persistent.values[row.field.key] = row.field.default_value;
                }
            }
            this->preferences.remember(support.binding->id, profile_key(), previewer_id(), persistent);
        }
    }
    bool PreviewParameters::configure(
        std::string_view factory, const preview::Configuration &configuration, diagnostics::Failure &failure) {
        const auto found = std::ranges::find(support.previewers, factory, [](const auto &info) -> const std::string & {
            return info.descriptor.id;
        });
        if (found == support.previewers.end()) {
            failure = {"unsupported_previewer",
                localization::message("message.parameters.requested_previewer_is_unavailable_for_this_document")};
            return false;
        }
        auto candidate = configuration;
        if (!normalize_for(factory, candidate, failure)) {
            return false;
        }
        load_factory(static_cast<int>(found - support.previewers.begin()));
        beginResetModel();
        current_configuration = std::move(candidate);
        endResetModel();
        emit changed();
        return true;
    }
} // namespace qcodex::desktop

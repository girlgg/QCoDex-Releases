#include <qcodex/localization/message.hpp>
#include "parameters.hpp"
#include <limits>
#include <stdexcept>
#include <qcodex/serialization/json.hpp>

namespace qcodex::desktop::preview_input {
    /// @brief 参数编辑器完整文档；重复键和未知键按遇到顺序保留首个具体诊断。
    struct Document {
        glz::raw_json_view version, values;
        bool version_seen = false, values_seen = false;
        std::optional<localization::Text> issue;
        void unknown(const glz::sv &key, const glz::raw_json_view &) {
            if (!issue) {
                issue = localization::message("message.parameters.unknown_configuration_field", {std::string(key)});
            }
        }
    };
    struct ReadOptions : serialization::JsonReadOptions {
        constexpr ReadOptions() {
            error_on_missing_keys = false;
        }
    };
    struct WriteOptions : serialization::JsonWriteOptions {
        std::uint8_t indentation_width = 2;
        constexpr WriteOptions() {
            prettify = true;
        }
    };
}
template<> struct glz::meta<qcodex::desktop::preview_input::Document> {
    using T = qcodex::desktop::preview_input::Document;
    static constexpr auto version = [](T &document, glz::raw_json_view value) {
        if (document.version_seen && !document.issue) {
            document.issue =
                qcodex::localization::message("message.parameters.duplicate_configuration_field", {"schema_version"});
        }
        document.version_seen = true;
        document.version = value;
    };
    static constexpr auto values = [](T &document, glz::raw_json_view value) {
        if (document.values_seen && !document.issue) {
            document.issue =
                qcodex::localization::message("message.parameters.duplicate_configuration_field", {"values"});
        }
        document.values_seen = true;
        document.values = value;
    };
    static constexpr auto value =
        glz::object("schema_version", glz::custom<version, &T::version>, "values", glz::custom<values, &T::values>);
    static constexpr auto unknown_read = &T::unknown;
};

namespace qcodex::desktop {
    QString PreviewParameters::configuration_json() const {
        if (!available()) {
            return {};
        }
        std::string text;
        if (glz::write<preview_input::WriteOptions{}>(current_configuration, text)) {
            return {};
        }
        return QString::fromStdString(text);
    }
    void PreviewParameters::clearConfigurationError() {
        if (configuration_error_text.isEmpty()) {
            return;
        }
        configuration_error_text.clear();
        emit configurationJsonChanged();
    }
    bool PreviewParameters::setConfigurationJson(const QString &source) {
        const auto reject = [this](localization::Text message) {
            configuration_error_text = ui_text(message);
            emit configurationJsonChanged();
            return false;
        };

        if (!available()) {
            return reject(localization::message("message.parameters-json.no_available_previewer_selected"));
        }
        const auto text = source.toUtf8().toStdString();
        preview_input::Document document;
        const auto error = glz::read<preview_input::ReadOptions{}>(document, text);
        if (document.issue) {
            return reject(*document.issue);
        }
        if (error || !document.version_seen || !document.values_seen) {
            return reject(localization::message(
                "message.parameters-json.configuration_must_be_a_json_object_containing_schema_version_and_values"));
        }
        preview::Configuration candidate;
        glz::context context;
        if (!serialization::read_integer(document.version, candidate.schema_version, context)) {
            return reject(localization::message(
                "message.parameters-json.schema_version_must_be_an_integer_from_0_to_4294967295"));
        }
        if (const auto value_error =
                glz::read<serialization::JsonReadOptions{}>(candidate.values, document.values.str)) {
            return reject(glz::format_error(value_error, document.values.str));
        }
        if (diagnostics::Failure issue; !normalize(candidate, issue)) {
            return reject(issue.message);
        }
        beginResetModel();
        current_configuration = std::move(candidate);
        configuration_error_text.clear();
        for (auto &row : rows) {
            row.error.clear();
            row.draft.clear();
            row.has_draft = false;
        }
        endResetModel();
        remember();
        emit changed();
        return true;
    }
} // namespace qcodex::desktop

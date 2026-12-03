#include <qcodex/io/file_lock.hpp>
#include <qcodex/export/service.hpp>
#include "codec.hpp"
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/io/read_only_file.hpp>
namespace qcodex::exporting::settings_storage {
    /// @brief 所属导出器的持久配置，values 的键和值由实际工厂 schema 核验。
    struct Document {
        std::string schema, exporter;
        std::uint32_t version = 0;
        SettingsValue values;
    };
    struct WriteOptions : serialization::JsonWriteOptions {
        std::uint8_t indentation_width = 2;
        constexpr WriteOptions() {
            prettify = true;
        }
    };
}
template<> struct glz::meta<qcodex::exporting::settings_storage::Document> {
    using T = qcodex::exporting::settings_storage::Document;
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "exporter",
        &T::exporter,
        "version",
        qcodex::serialization::IntegerField<&T::version>::value,
        "values",
        &T::values);
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};
namespace qcodex::exporting {
    bool reference_value(
        const asset::AssetRef &value, SettingsValue &operation_output, diagnostics::Failure &operation_failure) {
        SettingsValue encoded_value;
        if (!detail::reference(value, encoded_value, operation_failure)) {
            return false;
        }
        operation_output = std::move(encoded_value);
        return true;
    }
    bool parse_reference_value(const SettingsValue &value, asset::AssetRef &output, diagnostics::Failure &failure) {
        return detail::decode_reference(value, output, failure);
    }
    bool Service::settings_values(std::string_view id,
        const Options &value,
        SettingsValue &operation_output,
        diagnostics::Failure &operation_failure) const {
        std::unique_ptr<qcodex::exporting::Exporter> instance;
        if (!registry.create(id, instance, operation_failure)) {
            return false;
        }
        SettingsValue validation_value;
        if (!instance->serialize(value, validation_value, operation_failure)) {
            return false;
        }
        operation_output = std::move(validation_value);
        return true;
    }
    bool Service::parse_settings(std::string_view id,
        const SettingsValue &values,
        Options &operation_output,
        diagnostics::Failure &operation_failure,
        std::uint32_t version) const {
        std::unique_ptr<qcodex::exporting::Exporter> instance;
        if (!registry.create(id, instance, operation_failure)) {
            return false;
        }
        qcodex::exporting::Options validation_value;
        if (!instance->parse(values, validation_value, operation_failure, version)) {
            return false;
        }
        operation_output = std::move(validation_value);
        return true;
    }
    bool Service::default_settings(
        std::string_view id, Options &operation_output, diagnostics::Failure &operation_failure) const {
        return parse_settings(id, SettingsValue::object_t{}, operation_output, operation_failure);
    }
    bool Service::validate_settings(std::string_view id,
        const Options &value,
        const asset::AssetRef &sample,
        diagnostics::Failure &operation_failure) const {
        std::unique_ptr<qcodex::exporting::Exporter> instance;
        if (!registry.create(id, instance, operation_failure)) {
            return false;
        }
        return instance->validate(value, sample, operation_failure);
    }
} // namespace qcodex::exporting

namespace qcodex::exporting {
    bool Service::saved_settings(std::string_view id,
        Options &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        std::unique_ptr<qcodex::exporting::Exporter> instance;
        if (!registry.create(id, instance, operation_failure)) {
            return false;
        }
        const auto *info = &instance->descriptor();
        const auto path = configuration_root / (info->id + ".json");
        std::filesystem::file_status status;
        if (!io::query_status(path, status, operation_failure)) {
            return false;
        }
        if (!std::filesystem::exists(status)) {
            return default_settings(id, operation_output, operation_failure);
        }
        io::ReadOnlyFile file;
        if (!io::ReadOnlyFile::open(path, file, operation_failure)) {
            return false;
        }
        if (file.opened_observation().size > 1048576) {
            operation_failure =
                diagnostics::Failure{"invalid_export_configuration", "Exporter configuration exceeds 1 MiB"};
            return false;
        }
        std::vector<std::byte> bytes;
        if (!file.read_bytes(
                0, static_cast<std::size_t>(file.opened_observation().size), bytes, operation_failure, stop)) {
            return false;
        }
        settings_storage::Document document;
        const std::string_view text(reinterpret_cast<const char *>(bytes.data()), bytes.size());
        if (const auto error = glz::read<serialization::JsonReadOptions{}>(document, text); error) {
            operation_failure = {"invalid_export_configuration", glz::format_error(error, text)};
            return false;
        }
        if (document.schema != "qcodex.exporter-settings/1" || document.exporter != id) {
            operation_failure = {"invalid_export_configuration", "Exporter configuration identity differs"};
            return false;
        }
        if (!file.verify(operation_failure)) {
            return false;
        }

        return parse_settings(id, document.values, operation_output, operation_failure, document.version);
    }
    bool Service::remember_settings(std::string_view id,
        const SettingsValue &values,
        diagnostics::Failure &operation_failure,
        std::uint32_t version,
        std::stop_token stop) const {
        std::unique_ptr<qcodex::exporting::Exporter> instance;
        if (!registry.create(id, instance, operation_failure)) {
            return false;
        }
        const auto *info = &instance->descriptor();
        Options parsed;
        if (!parse_settings(id, values, parsed, operation_failure, version)) {
            return false;
        }
        SettingsValue saved;
        if (!settings_values(id, parsed, saved, operation_failure)) {
            return false;
        }
        // Bindings to particular source assets belong to this export request.
        for (const auto &field : info->settings.fields) {
            if (field.type == FieldType::asset_reference) {
                saved.get_object().erase(field.key);
            }
        }
        std::error_code error;
        std::filesystem::create_directories(configuration_root, error);
        if (error) {
            operation_failure = diagnostics::Failure{"export_configuration_io", io::error_message(error)};
            return false;
        }
        io::FileLock lock;
        if (!io::FileLock::acquire(configuration_root / (info->id + ".lock"), lock, operation_failure, stop)) {
            return false;
        }
        const settings_storage::Document document{"qcodex.exporter-settings/1", info->id, version, std::move(saved)};
        std::string text;
        if (!detail::encode_json_record<settings_storage::WriteOptions{}>(document, text, operation_failure)) {
            return false;
        }
        text += '\n';
        return io::publish_atomically(
            configuration_root / (info->id + ".json"), std::as_bytes(std::span(text)), operation_failure, stop);
    }
} // namespace qcodex::exporting

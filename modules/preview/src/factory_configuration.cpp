#include <qcodex/io/file_lock.hpp>
#include <qcodex/preview/configuration.hpp>
#include <qcodex/preview/media_previewer.hpp>
#include <qcodex/preview/window_previewer.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/io/error.hpp>
namespace qcodex::preview::storage {
    /// @brief 工厂持久配置的完整拥有记录，values 的字段由工厂运行时 schema 核验。
    struct Configuration {
        std::string previewer, schema;
        glz::generic_sorted_u64 values;
        std::uint32_t version = 0;
    };
    struct WriteOptions : serialization::JsonWriteOptions {
        std::uint8_t indentation_width = 2;
        constexpr WriteOptions() {
            prettify = true;
        }
    };
}
template<> struct glz::meta<qcodex::preview::storage::Configuration> {
    using T = qcodex::preview::storage::Configuration;
    static constexpr auto value = glz::object("previewer",
        &T::previewer,
        "schema",
        &T::schema,
        "values",
        &T::values,
        "version",
        qcodex::serialization::IntegerField<&T::version>::value);
};
namespace qcodex::preview {
    namespace {
        bool validate(std::string_view id,
            const Configuration &value,
            Configuration &operation_output,
            diagnostics::Failure &operation_failure) {
            if (id == "builtin.preview.record" || id == "builtin.preview.data" || id == "builtin.preview.text" || id == "builtin.preview.structured" ||
                id == "builtin.preview.binary") {
                WindowPreviewer factory;
                if (!WindowPreviewer::open(id, factory, operation_failure)) {
                    return false;
                }
                return factory.validate_settings(value, operation_output, operation_failure);
            }
            MediaPreviewer factory;
            if (!MediaPreviewer::open(id, factory, operation_failure, value)) {
                return false;
            }
            operation_output = factory.read_configuration();
            return true;
        }
    } // namespace
    bool load_factory_configuration(const std::filesystem::path &root,
        std::string_view id,
        Configuration &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        Configuration defaults;
        if (!validate(id, {}, defaults, operation_failure)) {
            return false;
        }
        const auto path = root / (std::string(id) + ".json");
        std::filesystem::file_status status;
        if (!io::query_status(path, status, operation_failure)) {
            return false;
        }
        if (!std::filesystem::exists(status)) {
            operation_output = std::move(defaults);
            return true;
        }
        io::ReadOnlyFile file;
        if (!io::ReadOnlyFile::open(path, file, operation_failure)) {
            return false;
        }
        if (file.opened_observation().size > 1048576) {
            operation_failure =
                diagnostics::Failure{"invalid_preview_configuration", "Preview configuration exceeds 1 MiB"};
            return false;
        }
        std::vector<std::byte> bytes;
        if (!file.read_bytes(
                0, static_cast<std::size_t>(file.opened_observation().size), bytes, operation_failure, stop)) {
            return false;
        }
        storage::Configuration document;
        const auto text = std::string_view(reinterpret_cast<const char *>(bytes.data()), bytes.size());
        if (const auto error = glz::read<serialization::JsonReadOptions{}>(document, text)) {
            operation_failure = {"invalid_preview_configuration", glz::format_error(error, text)};
            return false;
        }
        if (document.schema != "qcodex.previewer-settings/1" || document.previewer != id) {
            operation_failure = {"invalid_preview_configuration", "Preview configuration identity differs"};
            return false;
        }
        if (!file.verify(operation_failure)) {
            return false;
        }

        return validate(id, {document.version, std::move(document.values)}, operation_output, operation_failure);
    }
    bool save_factory_configuration(const std::filesystem::path &root,
        std::string_view id,
        const Configuration &value,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        Configuration configuration;
        if (!validate(id, value, configuration, operation_failure)) {
            return false;
        }
        std::error_code error;
        std::filesystem::create_directories(root, error);
        if (error) {
            operation_failure = diagnostics::Failure{"preview_configuration_io", io::error_message(error)};
            return false;
        }
        io::FileLock lock;
        if (!io::FileLock::acquire(root / (std::string(id) + ".lock"), lock, operation_failure, stop)) {
            return false;
        }
        const storage::Configuration document{std::string(id),
            "qcodex.previewer-settings/1",
            std::move(configuration.values),
            configuration.schema_version};
        std::string text;
        if (const auto error = glz::write<storage::WriteOptions{}>(document, text)) {
            operation_failure = {"invalid_preview_configuration", glz::format_error(error, text)};
            return false;
        }
        if (const auto error = glz::validate_json(text)) {
            operation_failure = {"invalid_preview_configuration", glz::format_error(error, text)};
            return false;
        }
        text += '\n';
        return io::publish_atomically(
            root / (std::string(id) + ".json"), std::as_bytes(std::span(text)), operation_failure, stop);
    }
} // namespace qcodex::preview

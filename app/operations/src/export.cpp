#include <qcodex/application/export.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/serialization/values.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
namespace qcodex::application::export_documents {
    /// @brief 文件交换使用的配置版本与所属工厂动态字段；不包含冻结来源或执行状态。
    struct Configuration {
        std::uint32_t version = 0;
        exporting::SettingsValue values;
    };
    struct Selection {
        std::string binding_id, exporter_id;
        Configuration configuration;
    };
    struct Profile {
        std::string schema;
        std::vector<Selection> selections;
    };
    struct ReadOptions : serialization::JsonReadOptions {
        constexpr ReadOptions() {
            error_on_unknown_keys = true;
        }
    };
}
template<> struct glz::meta<qcodex::application::export_documents::Configuration> {
    using T = qcodex::application::export_documents::Configuration;
    static constexpr auto value =
        glz::object("version", qcodex::serialization::IntegerField<&T::version>::value, "values", &T::values);
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};
template<> struct glz::meta<qcodex::application::export_documents::Selection> {
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};
template<> struct glz::meta<qcodex::application::export_documents::Profile> {
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};
namespace qcodex::application {
    namespace {
        using Json = exporting::SettingsValue;
        using namespace exporting;
        diagnostics::Failure invalid(localization::Text message) {
            return diagnostics::Failure{"invalid_export", std::move(message)};
        }
        template<class T>
        bool read_json(const std::filesystem::path &path,
            T &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            const auto read = [&]() -> bool {
                io::ReadOnlyFile input;
                if (!io::ReadOnlyFile::open(path, input, operation_failure)) {
                    return false;
                }
                const auto length = input.opened_observation().size;
                if (length > SIZE_MAX) {
                    operation_failure =
                        invalid(localization::message("message.commands.export_configuration_is_too_large"));
                    return false;
                }
                std::vector<std::byte> bytes;
                if (!input.read_bytes(0, static_cast<std::size_t>(length), bytes, operation_failure, stop)) {
                    return false;
                }
                if (bytes.empty()) {
                    operation_failure = invalid(localization::message("message.commands.empty_export_configuration"));
                    return false;
                }
                const std::string_view input_text(reinterpret_cast<const char *>(bytes.data()), bytes.size());
                T value;
                if (const auto error = glz::read<export_documents::ReadOptions{}>(value, input_text); error) {
                    operation_failure = {"invalid_export", glz::format_error(error, input_text)};
                    return false;
                }
                if (!input.verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(value);
                return true;
            };
            if (read()) {
                return true;
            }
            if (operation_failure.kind == diagnostics::FailureKind::cancelled) {
                return false;
            }
            operation_failure = invalid(localization::message(
                "message.commands.cannot_read_export_configuration", {operation_failure.message}));
            return false;
        }
        bool profile(const Service &service,
            const std::filesystem::path &path,
            std::vector<Selection> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            export_documents::Profile value;
            if (!read_json(path, value, operation_failure, stop)) {
                return false;
            }
            if (value.schema != "qcodex.export-profile/1") {
                operation_failure =
                    invalid(localization::message("message.commands.unsupported_qcodex_export_profile"));
                return false;
            }
            std::vector<Selection> result;
            for (auto &item : value.selections) {
                if (stop.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                Options options;
                if (!service.parse_settings(item.exporter_id,
                        item.configuration.values,
                        options,
                        operation_failure,
                        item.configuration.version)) {
                    return false;
                }
                result.push_back({std::move(item.binding_id), std::move(item.exporter_id), std::move(options)});
            }
            operation_output = std::move(result);
            return true;
        }
        bool selected(const Service &service,
            const Binding &binding,
            const std::string &id,
            const Options &options,
            Selection &operation_output,
            diagnostics::Failure &operation_failure) {
            std::unique_ptr<qcodex::exporting::Exporter> instance;
            if (!service.create(id, instance, operation_failure)) {
                return false;
            }
            Json raw;
            if (!options.values(raw, operation_failure)) {
                return false;
            }
            Json values = Json::object_t{};
            for (const auto &field : instance->descriptor().settings.fields) {
                if (raw.contains(field.key)) {
                    values[field.key] = raw[field.key];
                }
            }
            qcodex::exporting::Options parsed;
            if (!instance->parse(values, parsed, operation_failure)) {
                return false;
            }
            operation_output = Selection{binding.id, id, std::move(parsed)};
            return true;
        }
        bool configured(const catalog::Service &catalog,
            const Service &service,
            const source::SourceContext &installation,
            const Binding &binding,
            const ExportOptions &options,
            Selection &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            auto id = binding.default_exporter;
            if (id.starts_with("builtin.model.")) {
                auto value = options.model;
                value.image = options.configuration;
                if (!options.model_format.empty()) {
                    id = "builtin.model." + options.model_format;
                }
                return selected(service, binding, id, value, operation_output, operation_failure);
            }
            if (id.starts_with("builtin.animation.")) {
                auto value = options.animation;
                if (!options.bind_model.empty()) {
                    catalog::CatalogEntry read_1;
                    if (!catalog.asset(installation, options.bind_model, read_1, operation_failure, stop)) {
                        return false;
                    }
                    value.bind_model = std::move(read_1).ref;
                }
                if (!options.animation_format.empty()) {
                    id = "builtin.animation." + options.animation_format;
                }
                return selected(service, binding, id, value, operation_output, operation_failure);
            }
            if (id.starts_with("builtin.audio.")) {
                if (!options.audio_format.empty()) {
                    id = "builtin.audio." + options.audio_format;
                }
                operation_output = Selection{binding.id, id, AudioConfiguration{}};
                return true;
            }
            if (id == "builtin.material.json") {
                auto value = options.material;
                value.image = options.configuration;
                return selected(service, binding, id, value, operation_output, operation_failure);
            }
            if (id.starts_with("builtin.image.")) {
                if (!options.format.empty()) {
                    id = "builtin.image." + options.format;
                }
                return selected(service, binding, id, options.configuration, operation_output, operation_failure);
            }
            qcodex::exporting::Options read_2;
            if (!service.default_settings(id, read_2, operation_failure)) {
                return false;
            }
            operation_output = Selection{binding.id, id, std::move(read_2)};
            return true;
        }
    } // namespace

    bool configure_export(const exporting::Service &service,
        const catalog::Service &catalog,
        const source::SourceContext &installation,
        const ExportOptions &options,
        const std::filesystem::path &output,
        ConfiguredExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        Request request;
        request.installation = installation;
        request.scope = options.scope;
        request.stop_on_failure = options.settings.stop_on_failure;
        request.targets.resize((std::max)(std::size_t{1}, options.formats.size()));
        for (auto &target : request.targets) {
            target.output = output;
            target.existing = options.settings.existing;
            target.live = options.settings.live;
            target.filename = options.filename;
            target.individual_directories = options.individual_directories;
        }
        std::optional<Inspection> inspection;
        if (options.plan_only || !options.formats.empty() || options.configuration_flags) {
            qcodex::exporting::Inspection read_3;
            if (!service.inspect(installation, request.scope, read_3, operation_failure, stop)) {
                return false;
            }
            inspection = std::move(read_3);
            if (request.scope.kind == ScopeKind::filter) {
                request.scope.generation = inspection->generation;
            }
        }
        if (!options.profile.empty()) {
            std::vector<Selection> read_4;
            if (!profile(service, options.profile, read_4, operation_failure, stop)) {
                return false;
            }
            request.targets.front().selections = std::move(read_4);
        } else {
            if (!options.formats.empty()) {
                for (std::size_t index = 0; index < options.formats.size(); ++index) {
                    const auto &format = options.formats[index];
                    auto &target = request.targets[index];
                    Options value;
                    if (format.options_file.empty()) {
                        qcodex::exporting::Options read_5;
                        if (!service.default_settings(format.exporter, read_5, operation_failure)) {
                            return false;
                        }
                        value = std::move(read_5);
                    } else {
                        export_documents::Configuration read_6;
                        if (!read_json(format.options_file, read_6, operation_failure, stop)) {
                            return false;
                        }
                        Options read_7;
                        if (!service.parse_settings(
                                format.exporter, read_6.values, read_7, operation_failure, read_6.version)) {
                            return false;
                        }
                        value = std::move(read_7);
                    }
                    for (const auto &group : inspection->groups) {
                        if (std::ranges::find(group.binding.exporters, format.exporter) ==
                            group.binding.exporters.end()) {
                            operation_failure = invalid(qcodex::localization::message(
                                "message.commands.exporter_does_not_support_binding_use_a_profile_or_provider_defaults_for_mixed",
                                {format.exporter, group.binding.id}));
                            return false;
                        }
                        target.selections.push_back({group.binding.id, format.exporter, value});
                    }
                    if (!options.settings.live && options.formats.size() > 1) {
                        target.output /= std::to_string(index + 1) + "-" + format.exporter;
                    }
                }
            } else {
                if (options.configuration_flags) {
                    for (const auto &group : inspection->groups) {
                        Selection read_8;
                        if (!configured(catalog,
                                service,
                                installation,
                                group.binding,
                                options,
                                read_8,
                                operation_failure,
                                stop)) {
                            return false;
                        }
                        request.targets.front().selections.push_back(std::move(read_8));
                    }
                }
            }
        }
        operation_output = ConfiguredExport{std::move(request), std::move(inspection)};
        return true;
    }
    bool execute_export(const exporting::Service &service,
        const exporting::Request &request,
        ExportResult &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const exporting::ProgressSink &progress) {
        qcodex::exporting::Plan plan;
        if (!service.plan(request, plan, operation_failure, stop, progress)) {
            return false;
        }
        qcodex::exporting::Report report;
        if (!service.execute(plan, report, operation_failure, stop, progress)) {
            return false;
        }
        operation_output = ExportResult{plan.info(), std::move(report)};
        return true;
    }
} // namespace qcodex::application

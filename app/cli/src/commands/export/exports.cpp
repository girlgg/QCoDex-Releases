#include "output.hpp"
#include "console/cancellation.hpp"
#include <qcodex/localization/message.hpp>
#include "installation_options.hpp"
#include "commands/export/exports.hpp"
#include <qcodex/export/service.hpp>
#include <algorithm>
#include <qcodex/io/path.hpp>
#include <charconv>
#include <ostream>
#include <set>
#include <cmath>
#include <qcodex/application/export.hpp>
#include <qcodex/cli/application.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include "output.hpp"
#include <qcodex/cli/commands.hpp>
#include <qcodex/io/error.hpp>
#include <format>
#include <array>
#include <vector>

namespace qcodex::cli {
    CommandLine parse_exports(std::span<const std::string_view> args) {
        const bool canonical = args.front() == "export";
        const auto start = canonical ? 2u : 1u;
        if (canonical && args.size() < 2) {
            return CommandLine{
                Command::invalid, qcodex::localization::message("message.exports.usage_export_list_describe_plan_run")};
        }
        Command command = Command::export_assets;
        if (canonical) {
            if (args[1] == "list") {
                command = Command::export_list;
            } else if (args[1] == "describe") {
                command = Command::export_describe;
            } else if (args[1] != "plan" && args[1] != "run") {
                return CommandLine{
                    Command::invalid, qcodex::localization::message("message.exports.unknown_export_operation")};
            }
        } else if (args.front() == "export-inspect") {
            command = Command::export_inspect;
        }
        CommandLine result{command, {}};
        auto &options = result.export_arguments();
        if (canonical && args[1] == "plan") {
            options.plan_only = true;
        }
        if (command == Command::export_list || command == Command::export_describe) {
            for (std::size_t i = start; i < args.size(); ++i) {
                const auto key = args[i];
                if (i + 1 >= args.size() || args[i + 1].empty()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.exports.export_metadata_options_require_values")};
                }
                const auto value = args[++i];
                if (command == Command::export_list) {
                    bool assigned;
                    if (diagnostics::Failure assigned_input_failure;
                        !assign_installation(result, key, value, assigned, assigned_input_failure)) {
                        return invalid_arguments(assigned_input_failure);
                    }

                    if (assigned) {
                        continue;
                    }
                }
                if (command == Command::export_list && key == "--asset" && options.scope.assets.empty()) {
                    options.scope.assets.emplace_back(value);
                } else if (command == Command::export_describe && key == "--exporter" && options.formats.empty()) {
                    options.formats.push_back({std::string(value)});
                } else {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.exports.unknown_or_repeated_export_metadata_option")};
                }
            }
            if (command == Command::export_describe && options.formats.empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.exports.export_describe_requires_exporter")};
            }
            if (!options.scope.assets.empty()) {
                if (!has_installation(result)) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.exports.asset_export_list_requires_resource_or_source")};
                }
                options.scope.kind = exporting::ScopeKind::assets;
            }
            return result;
        }
        bool quality = false, mip = false, existing = false, search = false;
        std::set<std::string_view> model_options;
        for (std::size_t i = start; i < args.size(); ++i) {
            const auto flag = args[i];
            if (flag == "--live" && !options.settings.live) {
                options.settings.live = true;
                continue;
            }
            if (flag == "--all" && !options.all) {
                options.all = true;
                continue;
            }

            if (flag == "--stop-on-failure" && !options.settings.stop_on_failure) {
                options.settings.stop_on_failure = true;
                continue;
            }
            if (flag == "--plan-only" && result.command == Command::export_assets && !options.plan_only) {
                options.plan_only = true;
                continue;
            }
            if (flag == "--individual-directories" && !options.individual_directories) {
                options.individual_directories = true;
                continue;
            }
            if (flag == "--channel-views" && model_options.insert(flag).second) {
                options.configuration.channel_views = true;
                continue;
            }
            if (flag == "--no-textures" && model_options.insert(flag).second) {
                options.model.textures = false;
                options.material.textures = false;
                continue;
            }
            if (flag == "--allow-missing-textures" && model_options.insert(flag).second) {
                options.model.allow_missing_textures = true;
                options.material.allow_missing_textures = true;
                continue;
            }
            if (flag == "--compact" && model_options.insert(flag).second) {
                options.material.pretty = false;
                continue;
            }
            if (i + 1 >= args.size() || (args[i + 1].empty() && flag != "--search" && flag != "--text")) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.exports.export_option_is_missing_a_value")};
            }
            const auto value = args[++i];
            bool installation_option;
            if (diagnostics::Failure option_failure;
                !assign_installation(result, flag, value, installation_option, option_failure)) {
                return invalid_arguments(option_failure);
            }
            if (installation_option) {
            } else if ((flag == "--out" || flag == "--output") && result.command == Command::export_assets &&
                result.output.empty()) {
                std::filesystem::path read_4;
                if (diagnostics::Failure read_4_input_failure; !io::decode_path(value, read_4, read_4_input_failure)) {
                    return invalid_arguments(read_4_input_failure);
                }
                result.output = std::move(read_4);
            } else if (flag == "--filename" && options.filename == "{name}") {
                options.filename = value;
            } else if (flag == "--asset") {
                options.scope.assets.emplace_back(value);
            } else if ((flag == "--search" || flag == "--text") && !search) {
                options.scope.query.text = value;
                search = true;
            } else if (flag == "--type") {
                options.scope.query.type_ids.emplace_back(value);
            } else if (flag == "--source" && options.scope.query.source_id.empty()) {
                options.scope.query.source_id = value;
            } else if (flag == "--exporter" && command == Command::export_assets && !value.empty()) {
                if (options.formats.empty() || !options.formats.back().exporter.empty()) {
                    options.formats.emplace_back();
                }
                options.formats.back().exporter = value;
            } else if (flag == "--options" && command == Command::export_assets &&
                (options.formats.empty() || options.formats.back().options_file.empty())) {
                if (options.formats.empty()) {
                    options.formats.emplace_back();
                }
                std::filesystem::path read_5;
                if (diagnostics::Failure read_5_input_failure; !io::decode_path(value, read_5, read_5_input_failure)) {
                    return invalid_arguments(read_5_input_failure);
                }
                options.formats.back().options_file = std::move(read_5);
            } else if (flag == "--profile" && options.profile.empty() && command == Command::export_assets) {
                std::filesystem::path read_6;
                if (diagnostics::Failure read_6_input_failure; !io::decode_path(value, read_6, read_6_input_failure)) {
                    return invalid_arguments(read_6_input_failure);
                }
                options.profile = std::move(read_6);
            } else if (flag == "--generation" && !options.scope.generation) {
                std::uint64_t generation = 0;
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), generation);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.exports.invalid_export_catalog_generation")};
                }
                options.scope.generation = generation;
            } else if (flag == "--format" && options.format.empty()) {
                if (value != "png" && value != "dds") {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message(
                            "message.exports.implemented_batch_image_formats_are_png_and_dds")};
                }
                options.format = value;
            } else if (flag == "--model-format" && model_options.insert(flag).second) {
                if (value != "gltf" && value != "cast" && value != "fbx" && value != "blender" && value != "unreal") {
                    return CommandLine{Command::invalid, "Expected model format cast, fbx, gltf, blender or unreal"};
                }
                options.model_format = value;
            } else if (flag == "--audio-format" && model_options.insert(flag).second) {
                if (value != "wav" && value != "flac") {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.exports.audio_formats_are_wav_and_flac")};
                }
                options.audio_format = value;
            } else if (flag == "--animation-format" && model_options.insert(flag).second) {
                if (value != "cast" && value != "fbx" && value != "gltf") {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.exports.animation_formats_are_cast_fbx_and_gltf")};
                }
                options.animation_format = value;
            } else if (flag == "--bind-model" && options.bind_model.empty()) {
                options.bind_model = value;
            } else if (flag == "--scale" && model_options.insert(flag).second) {
                float scale = 0;
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), scale);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || !std::isfinite(scale) ||
                    scale < 0.000001f || scale > 1000000.f) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.exports.model_scale_must_be_0_000001_1000000")};
                }
                options.model.scale = scale;
                options.animation.scale = scale;
            } else if (flag == "--lod-mode" && model_options.insert(flag).second) {
                if (value == "highest") {
                    options.model.lod_mode = exporting::LodMode::highest;
                } else if (value == "one") {
                    options.model.lod_mode = exporting::LodMode::one;
                } else if (value == "all") {
                    options.model.lod_mode = exporting::LodMode::all;
                } else {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.exports.model_lod_mode_must_be_highest_one_or_all")};
                }
            } else if (flag == "--lod" && model_options.insert(flag).second) {
                std::uint32_t lod = 0;
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), lod);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || lod > 31) {
                    return CommandLine{
                        Command::invalid, qcodex::localization::message("message.exports.model_lod_must_be_0_31")};
                }
                options.model.lod = lod;
            } else if (flag == "--texture-format" && model_options.insert(flag).second) {
                if (value == "png") {
                    options.model.texture_format = options.material.texture_format = exporting::TextureFormat::png;
                } else if (value == "dds") {
                    options.model.texture_format = options.material.texture_format = exporting::TextureFormat::dds;
                } else {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.exports.texture_format_must_be_png_or_dds")};
                }
            } else if (flag == "--quality" && !quality) {
                if (value == "local_highest") {
                    options.configuration.quality = exporting::ImageQuality::local_highest;
                } else if (value == "highest") {
                    options.configuration.quality = exporting::ImageQuality::highest;
                } else if (value == "mip") {
                    options.configuration.quality = exporting::ImageQuality::mip;
                } else {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.exports.unknown_export_image_quality")};
                }
                quality = true;
            } else if (flag == "--mip" && !mip) {
                std::uint32_t level = 0;
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), level);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || level > 31) {
                    return CommandLine{
                        Command::invalid, qcodex::localization::message("message.exports.export_mip_must_be_0_31")};
                }
                options.configuration.mip = level;
                mip = true;
            } else if (flag == "--exposure" && model_options.insert(flag).second) {
                float exposure = 0;
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), exposure);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || !std::isfinite(exposure) ||
                    exposure < .25f || exposure > 4) {
                    return CommandLine{
                        Command::invalid, qcodex::localization::message("message.exports.png_exposure_must_be0_25_4")};
                }
                options.configuration.exposure = exposure;
            } else if (flag == "--existing" && !existing) {
                if (value == "skip") {
                    options.settings.existing = exporting::ExistingFiles::skip;
                } else if (value == "error") {
                    options.settings.existing = exporting::ExistingFiles::error;
                } else if (value == "overwrite") {
                    options.settings.existing = exporting::ExistingFiles::overwrite;
                } else if (value == "rename") {
                    options.settings.existing = exporting::ExistingFiles::rename;
                } else {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.exports.unknown_existing_output_policy")};
                }
                existing = true;
            } else {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.exports.unknown_or_repeated_export_option")};
            }
        }
        if (options.format == "dds" && (options.configuration.channel_views || model_options.contains("--exposure"))) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.exports.exposure_and_channel_views_require_png_output")};
        }
        if (!has_installation(result) || (result.command == Command::export_assets && result.output.empty())) {
            return CommandLine{Command::invalid,
                qcodex::localization::message(
                    "message.exports.export_requires_source_or_resource_export_assets_also_requires_out")};
        }
        options.configuration_flags =
            !model_options.empty() || quality || mip || !options.format.empty() || !options.bind_model.empty();
        if ((!options.profile.empty() && !options.formats.empty()) ||
            (!options.formats.empty() && options.formats.front().exporter.empty())) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.exports.use_profile_or_exporter_options_file")};
        }
        if (options.configuration_flags && (!options.profile.empty() || !options.formats.empty())) {
            return CommandLine{Command::invalid,
                qcodex::localization::message(
                    "message.exports.factory_profile_configuration_cannot_be_mixed_with_convenience_format_flags")};
        }
        if (!options.scope.assets.empty()) {
            if (options.all || search || !options.scope.query.source_id.empty() ||
                !options.scope.query.type_ids.empty() || options.scope.generation) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.exports.selected_asset_ids_cannot_be_mixed_with_all_or_query_scope")};
            }
            options.scope.kind = exporting::ScopeKind::assets;
        } else if (command == Command::export_assets && !options.all) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.exports.export_plan_run_requires_explicit_asset_or_all")};
        }
        return result;
    }
    namespace {
        bool describe(const exporting::Service &service,
            const exporting::ExporterInfo &info,
            std::string &output,
            diagnostics::Failure &failure) {
            exporting::Options defaults;
            if (!service.default_settings(info.id, defaults, failure)) {
                return false;
            }
            return exporting::exporter_json(info, output, failure, &defaults);
        }
    } // namespace
    bool write_export_factories(std::ostream &out,
        const exporting::Service &service,
        diagnostics::Failure &failure,
        std::span<const source::FormatIdentity> identities) {
        std::vector<glz::raw_json> values;
        for (const auto &info : service.exporters()) {
            std::string text;
            if (!describe(service, info, text, failure)) {
                return false;
            }
            values.push_back({std::move(text)});
        }
        if (!identities.empty()) {
            std::vector<glz::raw_json> bindings;
            std::vector<SourceContextPresentation::Identity> formats;
            for (const auto &identity : identities) {
                formats.push_back({identity.provider_id, identity.family_id, identity.format_version});
                for (const auto &binding : service.bindings(identity)) {
                    std::string text;
                    if (!exporting::binding_json(binding, text, failure)) {
                        return false;
                    }
                    bindings.push_back({std::move(text)});
                }
            }
            const auto identity = formats.size() == 1 ? std::optional(formats.front()) : std::nullopt;
            return write_json(out,
                glz::obj{"schema",
                    "qcodex.export-factories/1",
                    "status",
                    "ok",
                    "exporters",
                    values,
                    "identity",
                    identity,
                    "identities",
                    formats,
                    "bindings",
                    bindings},
                failure);
        }
        return write_json(
            out, glz::obj{"schema", "qcodex.export-factories/1", "status", "ok", "exporters", values}, failure);
    }
    bool write_exporter_description(
        std::ostream &out, const exporting::Service &service, std::string_view id, diagnostics::Failure &failure) {
        const auto found = std::ranges::find(service.exporters(), id, &exporting::ExporterInfo::id);
        if (found == service.exporters().end()) {
            failure = {"invalid_export", localization::message("message.exports.unknown_exporter", {std::string(id)})};
            return false;
        }
        std::string text;
        if (!describe(service, *found, text, failure)) {
            return false;
        }
        return write_json(out,
            glz::obj{"schema", "qcodex.exporter/1", "status", "ok", "exporter", glz::raw_json{std::move(text)}},
            failure);
    }
    bool write_export_inspection(std::ostream &out, const exporting::Inspection &value, diagnostics::Failure &failure) {
        std::string text;
        if (!exporting::inspection_json(value, text, failure)) {
            return false;
        }
        return write_json(out,
            glz::obj{
                "schema", "qcodex.export-inspection/1", "status", "ok", "inspection", glz::raw_json{std::move(text)}},
            failure);
    }
    bool write_export_plan(std::ostream &out, const exporting::PlanInfo &value, diagnostics::Failure &failure) {
        std::string text;
        if (!exporting::plan_json(value, text, failure)) {
            return false;
        }
        return write_json(out,
            glz::obj{"schema", "qcodex.export-plan/1", "status", "ok", "plan", glz::raw_json{std::move(text)}},
            failure);
    }
    bool write_export_plan(std::ostream &out,
        const exporting::PlanInfo &value,
        const exporting::Inspection &inspection,
        const std::vector<exporting::PlannedAsset> &preview,
        diagnostics::Failure &failure) {
        std::string text;
        if (!exporting::plan_json(value, inspection, preview, text, failure)) {
            return false;
        }
        return write_json(out,
            glz::obj{"schema", "qcodex.export-plan/1", "status", "ok", "plan", glz::raw_json{std::move(text)}},
            failure);
    }
    bool write_export_report(std::ostream &out,
        const exporting::PlanInfo &plan,
        const exporting::Report &value,
        diagnostics::Failure &operation_failure) {
        std::string plan_text, report_text;
        if (!exporting::plan_json(plan, plan_text, operation_failure) ||
            !exporting::report_json(value, report_text, operation_failure)) {
            return false;
        }
        return write_json(out,
            glz::obj{"schema",
                "qcodex.export-report/1",
                "status",
                std::string_view(value.cancelled            ? "cancelled"
                        : value.failed || value.unsupported ? "incomplete"
                                                            : "ok"),
                "plan",
                glz::raw_json{std::move(plan_text)},
                "report",
                glz::raw_json{std::move(report_text)}},
            operation_failure);
    }
} // namespace qcodex::cli

namespace qcodex::cli {
    int run_export_command(std::ostream &output,
        std::ostream &messages,
        Services &services,
        const cli::CommandLine &input,
        std::stop_token stop) {
        auto &errors = messages;
        using namespace exporting;
        const auto &options = input.export_arguments();
        auto &service = services.exports;
        if (input.command == cli::Command::export_describe) {
            if (diagnostics::Failure checked_failure;
                !cli::write_exporter_description(output, service, options.formats.front().exporter, checked_failure)) {
                return report_failure(errors, checked_failure);
            }
            return 0;
        }
        if (input.command == cli::Command::export_list && input.location.empty() && input.resource_id.empty()) {
            if (diagnostics::Failure checked_failure; !cli::write_export_factories(output, service, checked_failure)) {
                return report_failure(errors, checked_failure);
            }
            return 0;
        }
        source::SourceContext installation;
        if (diagnostics::Failure installation_input_failure; !services.resolve_installation(
                input.location, input.resource_id, installation, installation_input_failure, stop)) {
            return report_failure(errors, installation_input_failure);
        }
        if (input.command == cli::Command::export_list) {
            if (options.scope.assets.empty()) {
                if (diagnostics::Failure checked_failure;
                    !cli::write_export_factories(output, service, checked_failure, installation.formats())) {
                    return report_failure(errors, checked_failure);
                }

            } else {
                qcodex::exporting::Inspection read_1_input_value;
                if (diagnostics::Failure read_1_input_failure;
                    !service.inspect(installation, options.scope, read_1_input_value, read_1_input_failure, stop)) {
                    return report_failure(errors, read_1_input_failure);
                }
                auto read_1 = std::move(read_1_input_value);
                if (diagnostics::Failure checked_failure;
                    !cli::write_export_inspection(output, std::move(read_1), checked_failure)) {
                    return report_failure(errors, checked_failure);
                }
            }
            return 0;
        }
        if (input.command == cli::Command::export_inspect) {
            qcodex::exporting::Inspection read_2_input_value;
            if (diagnostics::Failure read_2_input_failure;
                !service.inspect(installation, options.scope, read_2_input_value, read_2_input_failure, stop)) {
                return report_failure(errors, read_2_input_failure);
            }
            auto read_2 = std::move(read_2_input_value);
            if (diagnostics::Failure checked_failure;
                !cli::write_export_inspection(output, std::move(read_2), checked_failure)) {
                return report_failure(errors, checked_failure);
            }
            return 0;
        }
        qcodex::application::ConfiguredExport configured_input_value;
        if (diagnostics::Failure configured_input_failure; !application::configure_export(service,
                services.catalog,
                installation,
                options,
                input.output,
                configured_input_value,
                configured_input_failure,
                stop)) {
            return report_failure(errors, configured_input_failure);
        }
        auto configured = std::move(configured_input_value);
        const auto &request = configured.request;
        const ProgressSink progress = [&](const Progress &value) {
            messages << value.stage << ' ' << value.completed << '/'
                     << (value.total ? std::to_string(*value.total) : "?") << ' ' << value.current << '\n';
        };
        if (options.plan_only) {
            qcodex::exporting::Plan plan_input_value;
            if (diagnostics::Failure plan_input_failure;
                !service.plan(request, plan_input_value, plan_input_failure, stop, progress)) {
                return report_failure(errors, plan_input_failure);
            }
            auto plan = std::move(plan_input_value);
            std::vector<qcodex::exporting::PlannedAsset> assets_input_value;
            if (diagnostics::Failure assets_input_failure;
                !service.preview(plan, assets_input_value, assets_input_failure, stop)) {
                return report_failure(errors, assets_input_failure);
            }
            auto assets = std::move(assets_input_value);
            if (diagnostics::Failure checked_failure;
                !cli::write_export_plan(output, plan.info(), *configured.inspection, assets, checked_failure)) {
                return report_failure(errors, checked_failure);
            }
            return 0;
        }
        const auto task = service.start_export(request);
        wait_for_task(task.view(), stop, messages);
        auto executed_input = task.get();
        // 完整结算的批次即使有单项失败，也保留汇总计数和逐项报告位置。
        if (!executed_input &&
            (!executed_input.has_value() ||
                (executed_input.error().code != "export_incomplete" &&
                    executed_input.error().code != "export_cancelled"))) {
            return report_failure(errors, executed_input.error());
        }
        const auto &executed = executed_input.value();
        if (diagnostics::Failure checked_failure;
            !cli::write_export_report(output, executed.plan, executed.report, checked_failure)) {
            return report_failure(errors, checked_failure);
        }
        if (!executed_input) {
            return report_failure(errors, executed_input.error());
        }
        return task.outcome().state == jobs::State::cancelled ? 130
            : task.outcome().state == jobs::State::failed     ? 1
                                                              : 0;
    }
} // namespace qcodex::cli

namespace qcodex::cli {
    int run_export(Services &services,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop) {
        switch (request.command) {
        case Command::export_inspect:
        case Command::export_assets:
        case Command::export_list:
        case Command::export_describe: {
            return qcodex::cli::run_export_command(output, errors, services, request, stop);
        }
        case Command::export_image: {
            source::SourceContext installation;
            if (diagnostics::Failure installation_input_failure; !services.resolve_installation(request.location,
                    request.resource_id,
                    installation,
                    installation_input_failure,
                    stop,
                    request.text_encoding)) {
                return report_failure(errors, installation_input_failure);
            }
            qcodex::application::ImageExportResult result_input_value;
            if (diagnostics::Failure result_input_failure; !application::export_image(services.exports,
                    services.catalog,
                    installation,
                    {request.asset_id, request.output, request.mip},
                    result_input_value,
                    result_input_failure,
                    stop)) {
                return report_failure(errors, result_input_failure);
            }
            auto result = std::move(result_input_value);
            if (diagnostics::Failure checked_failure;
                !write_image_export(output, result.details, request.output, result.bytes, checked_failure)) {
                return report_failure(errors, checked_failure);
            }
            return 0;
        }
        default:
            diagnostics::fatal("Command routed to the wrong CLI group");
        }
    }

} // namespace qcodex::cli

namespace qcodex::cli {
    bool write_image_export(std::ostream &output,
        const exporting::ImageExportDetails &details,
        const std::filesystem::path &path,
        std::uint64_t bytes,
        diagnostics::Failure &operation_failure) {
        return output_result(output, operation_failure, [&](diagnostics::Failure &writer_failure) -> bool {
            std::error_code error;
            const auto absolute = std::filesystem::absolute(path, error);
            if (error) {
                writer_failure =
                    diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                return false;
            }
            std::string encoded;
            if (!io::encode_path(absolute, encoded, writer_failure)) {
                return false;
            }
            return write_json(output, glz::merge{details, glz::obj{"path", encoded, "bytes", bytes}}, writer_failure);
        });
    }

} // namespace qcodex::cli

namespace qcodex::cli {
    CommandLine parse_export_command(std::span<const std::string_view> arguments) {
        if (arguments.front() == "export-image") {
            CommandLine result{Command::export_image, {}};
            for (std::size_t n = 1; n < arguments.size();) {
                const auto key = arguments[n++];

                if (n >= arguments.size() || arguments[n].empty()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.commands.image_export_options_require_nonempty_values")};
                }
                const auto value = arguments[n++];
                bool installation_option;
                if (diagnostics::Failure option_failure;
                    !assign_installation(result, key, value, installation_option, option_failure)) {
                    return invalid_arguments(option_failure);
                }
                if (installation_option) {
                } else if (key == "--asset" && result.asset_id.empty()) {
                    result.asset_id = value;
                } else if (key == "--out" && result.output.empty()) {
                    std::filesystem::path read_13;
                    if (diagnostics::Failure read_13_input_failure;
                        !io::decode_path(value, read_13, read_13_input_failure)) {
                        return invalid_arguments(read_13_input_failure);
                    }
                    result.output = std::move(read_13);
                } else if (key == "--mip" && !result.mip) {
                    std::uint32_t mip = 0;
                    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), mip);
                    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message("message.commands.image_mip_must_be_an_unsigned_integer")};
                    }
                    result.mip = mip;
                } else {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.commands.unknown_or_repeated_image_export_option")};
                }
            }
            if (!has_installation(result) || result.asset_id.empty() || result.output.empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.commands.usage_export_image_source_installation_resource_id_asset_catalog_id_out_file_dds")};
            }
            return result;
        }
        diagnostics::fatal("Command routed to the wrong CLI parser");
    }

} // namespace qcodex::cli

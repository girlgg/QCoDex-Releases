#include "console/cancellation.hpp"
#include <qcodex/cli/commands.hpp>
#include "output.hpp"
#include "commands/names/presentation.hpp"
#include <ostream>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/render/device_cache.hpp>
#include <qcodex/application/recovery.hpp>
#include <qcodex/cli/application.hpp>
#include "commands/names/exchange.hpp"
#include "dispatch.hpp"
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/localization/message.hpp>
#include "installation_options.hpp"
#include <qcodex/io/path.hpp>
#include <vector>

namespace qcodex::cli {
    /// @brief 推算命中与已有文件证据分列，新增数仅统计首次获得本地归属的记录。
    struct RecoverySummary {
        std::uint64_t targets, cpu, gpu, resumed, inferred, evidence, added, existing, rejected;
        bool fallback, committed;
    };
    bool write_name_status(std::ostream &output, const asset::NameIndexStatus &status, diagnostics::Failure &failure) {
        return write_json(output, NameStatusReport{name_status_record(status)}, failure);
    }
    bool write_name_index(std::ostream &output, const asset::NameIndexReport &report, diagnostics::Failure &failure) {
        return write_json(output, name_index_record(report), failure);
    }
} // namespace qcodex::cli

namespace qcodex::cli {
    int run_names(Services &services,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop) {
        switch (request.command) {
        case Command::name_lookup:
        case Command::asset_names:
        case Command::export_missing_names:
        case Command::export_name_targets:
        case Command::import_names:
        case Command::import_name_publication:
        case Command::name_import_status:
        case Command::verify_name_imports:
        case Command::clear_name_imports: {
            return qcodex::cli::run_name_exchange(services, request, output, errors, stop);
        }
        case Command::names_index:
        case Command::names_recover:
        case Command::names_status: {

            source::SourceContext installation;
            if (diagnostics::Failure installation_input_failure; !services.resolve_installation(request.location,
                    request.resource_id,
                    installation,
                    installation_input_failure,
                    stop,
                    request.text_encoding)) {
                return report_failure(errors, installation_input_failure);
            }
            if (request.command == Command::names_recover) {
                recovery::Progress progress;
                if (!request.data_root.empty()) {
                    progress.cache = request.data_root / L"cache" / L"name-recovery";
                }
                std::shared_ptr<render::DeviceCache> device;
                if (request.recovery_gpu) {
                    try {
                        vulkan::Options options;
                        options.cpu_memory = services.jobs.memory_budget();
                        device = std::make_shared<render::DeviceCache>(
                            std::make_shared<vulkan::Context>(std::move(options)));
                    } catch (const std::exception &e) {
                        return report_failure(errors, diagnostics::Failure{"compute_unavailable", e.what()});
                    }
                }
                const auto report = application::recover_names(services.jobs,
                    services.catalog,
                    services.name_dictionary,
                    installation,
                    device.get(),
                    progress,
                    stop);
                const auto &added = report.publication;
                if (added.failure) {
                    return report_failure(errors, *added.failure);
                }
                diagnostics::Failure failure;
                const RecoverySummary summary{progress.targets.load(),
                    progress.cpu.load(),
                    progress.gpu.load(),
                    progress.resumed.load(),
                    report.inferred,
                    report.evidence,
                    added.added,
                    added.existing,
                    added.rejected,
                    progress.fallback.load(),
                    added.committed};
                if (!write_json(output, summary, failure)) {
                    return report_failure(errors, failure);
                }
                return 0;
            }
            if (request.command == qcodex::cli::Command::names_status) {
                asset::NameIndexStatus read_1_input_value;
                if (diagnostics::Failure read_1_input_failure;
                    !services.catalog.name_status(installation, read_1_input_value, read_1_input_failure, stop)) {
                    return report_failure(errors, read_1_input_failure);
                }
                auto read_1 = std::move(read_1_input_value);
                diagnostics::Failure failure;
                if (!write_name_status(output, read_1, failure)) {
                    return report_failure(errors, failure);
                }
                return 0;
            }
            const auto report =
                services.catalog.index_names({installation, request.retry_failed}, stop, catalog_progress(errors));
            diagnostics::Failure failure;
            if (!write_name_index(output, report, failure)) {
                return report_failure(errors, failure);
            }
            if (report.failure) {
                return report_failure(errors, *report.failure);
            }
            return 0;
        }
        default:
            diagnostics::fatal("Command routed to the wrong CLI group");
        }
    }

} // namespace qcodex::cli

namespace qcodex::cli {
    CommandLine parse_names_command(std::span<const std::string_view> arguments) {
        if (arguments.front() == "names-index" || arguments.front() == "names-status" ||
            arguments.front() == "names-recover") {
            CommandLine result{arguments.front() == "names-index" ? Command::names_index
                    : arguments.front() == "names-recover"        ? Command::names_recover
                                                                  : Command::names_status,
                {}};
            for (std::size_t n = 1; n < arguments.size(); ++n) {
                if (arguments[n] == "--gpu" && result.command == Command::names_recover && !result.recovery_gpu) {
                    result.recovery_gpu = true;
                    continue;
                }
                if (arguments[n] == "--retry-failed" && result.command == Command::names_index &&
                    !result.retry_failed) {
                    result.retry_failed = true;
                    continue;
                }
                if (n + 1 < arguments.size() && !arguments[n + 1].empty()) {
                    bool assigned;
                    if (diagnostics::Failure assigned_input_failure; !assign_installation(
                            result, arguments[n], arguments[n + 1], assigned, assigned_input_failure)) {
                        return invalid_arguments(assigned_input_failure);
                    }

                    if (assigned) {
                        ++n;
                        continue;
                    }
                }
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.commands.names_commands_accept_source_path_or_resource_id_names_index_also_accepts_retry")};
            }
            if (!has_installation(result)) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.commands.names_commands_require_source_or_resource")};
            }
            return result;
        }
        diagnostics::fatal("Command routed to the wrong CLI parser");
    }

} // namespace qcodex::cli

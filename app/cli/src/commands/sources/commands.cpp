#include <qcodex/cli/application.hpp>
#include "commands/sources/capabilities_query.hpp"
#include <iostream>
#include "dispatch.hpp"
#include <qcodex/diagnostics/crash.hpp>

namespace qcodex::cli {

    int run_sources(Services &services,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop) {
        switch (request.command) {
        case Command::capabilities:
        case Command::domains: {

            return qcodex::cli::capabilities_command(errors, output, services, request, stop);
        }
        case Command::providers: {

            if (diagnostics::Failure checked_failure;
                !qcodex::cli::write_providers(output, services.providers, checked_failure)) {
                return report_failure(errors, checked_failure);
            }
            return 0;
        }
        case Command::parse_audit: {

            source::SourceContext installation;
            if (diagnostics::Failure installation_input_failure; !services.resolve_installation(request.location,
                    request.resource_id,
                    installation,
                    installation_input_failure,
                    stop,
                    request.text_encoding)) {
                return report_failure(errors, installation_input_failure);
            }
            if (diagnostics::Failure checked_failure; !qcodex::cli::run_parse_audit(output,
                    services.sources,
                    services.catalog,
                    installation,
                    request.parse_audit(),
                    checked_failure,
                    stop)) {
                return report_failure(errors, checked_failure);
            }
            return 0;
        }
        case Command::probe_source: {

            source::SourceContext context_input_value;
            if (diagnostics::Failure context_input_failure;
                !services.formats.probe(request.location, context_input_value, context_input_failure, stop)) {
                return report_failure(errors, context_input_failure);
            }
            auto context = std::move(context_input_value);
            if (diagnostics::Failure checked_failure;
                !qcodex::cli::write_source_context(output, context, checked_failure)) {
                return report_failure(errors, checked_failure);
            }
            return 0;
        }
        case Command::inspect_source:
        case Command::localize: {

            source::SourceContext installation;
            if (diagnostics::Failure installation_input_failure; !services.resolve_installation(request.location,
                    request.resource_id,
                    installation,
                    installation_input_failure,
                    stop,
                    request.text_encoding)) {
                return report_failure(errors, installation_input_failure);
            }
            const auto selected = request.source.empty() ? installation.input : request.source;
            if (request.command == qcodex::cli::Command::localize) {
                asset::SourceLocalization read_1_input_value;
                if (diagnostics::Failure read_1_input_failure; !services.sources.localize(installation,
                        selected,
                        read_1_input_value,
                        read_1_input_failure,
                        stop,
                        {},
                        {request.text_encoding})) {
                    return report_failure(errors, read_1_input_failure);
                }
                auto read_1 = std::move(read_1_input_value);
                if (diagnostics::Failure checked_failure;
                    !qcodex::cli::write_localization(output, std::move(read_1), checked_failure)) {
                    return report_failure(errors, checked_failure);
                }

            } else {
                asset::SourceInspection read_2_input_value;
                if (diagnostics::Failure read_2_input_failure;
                    !services.sources.inspect(installation, selected, read_2_input_value, read_2_input_failure, stop)) {
                    return report_failure(errors, read_2_input_failure);
                }
                auto read_2 = std::move(read_2_input_value);
                if (diagnostics::Failure checked_failure;
                    !qcodex::cli::write_source(output, std::move(read_2), checked_failure)) {
                    return report_failure(errors, checked_failure);
                }
            }
            return 0;
        }
        case Command::resources: {
            source::LibrarySnapshot snapshot_input_value;
            if (diagnostics::Failure snapshot_input_failure;
                !services.resource_library.snapshot(snapshot_input_value, snapshot_input_failure)) {
                return report_failure(errors, snapshot_input_failure);
            }
            auto snapshot = std::move(snapshot_input_value);
            if (diagnostics::Failure checked_failure;
                !qcodex::cli::write_resources(output, snapshot, checked_failure)) {
                return report_failure(errors, checked_failure);
            }
            return 0;
        }
        case Command::register_resource:
        case Command::select_resource:
        case Command::relocate_resource:
        case Command::remove_resource:
        case Command::update_resources: {
            if (request.command == Command::update_resources) {
                auto report = services.resource_library.update_all(
                    request.resource_id.empty() ? std::nullopt : std::optional(request.resource_id), stop);
                for (const auto &entry : report.entries) {
                    if (entry.change) {
                        application::retire_source_cache(*services.memory, *entry.change);
                    }
                }
                if (report.failure) {
                    return report_failure(errors, *report.failure);
                }
                if (diagnostics::Failure written_failure; !cli::write_updates(output, report, written_failure)) {
                    return report_failure(errors, written_failure);
                }
                if (report.cancelled) {
                    return 130;
                }
                for (const auto &entry : report.entries) {
                    if (!entry.error_code.empty()) {
                        return 1;
                    }
                }
                return 0;
            }
            application::SourceUpdate mutation;
            mutation.id = request.resource_id;
            mutation.path = request.location;
            switch (request.command) {
            case Command::register_resource:
                mutation.action = application::SourceAction::add;
                break;
            case Command::select_resource:
                mutation.action = application::SourceAction::select;
                break;
            case Command::relocate_resource:
                mutation.action = application::SourceAction::relocate;
                break;
            case Command::remove_resource:
                mutation.action = application::SourceAction::remove;
                break;
            default:
                break;
            }
            auto changed = application::update_source(services.resource_library, *services.memory, mutation, stop);
            if (changed.failure) {
                return report_failure(errors, *changed.failure, changed.committed);
            }
            if (changed.refresh_failure) {
                return report_failure(errors, *changed.refresh_failure, changed.committed);
            }
            if (request.command == Command::remove_resource) {
                if (diagnostics::Failure written_failure;
                    !cli::write_removed(output, request.resource_id, written_failure)) {
                    return report_failure(errors, written_failure, changed.committed);
                }
            } else {
                if (diagnostics::Failure written_failure;
                    !cli::write_registration(output, *changed.registration, changed.changed, written_failure)) {
                    return report_failure(errors, written_failure, changed.committed);
                }
            }
            return 0;
        }
        default:
            diagnostics::fatal("Command routed to the wrong CLI group");
        }
    }

} // namespace qcodex::cli

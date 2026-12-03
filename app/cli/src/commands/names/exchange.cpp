#include <qcodex/application/name_exchange.hpp>
#include <qcodex/localization/message.hpp>
#include <charconv>
#include <qcodex/cli/application.hpp>
#include "commands/names/exchange.hpp"

namespace qcodex::cli {
    namespace {
        int report_exchange_failure(Command command, std::ostream &errors, const diagnostics::Failure &issue) {
            write_error(errors, issue.code, issue.message);
            if (issue.kind == diagnostics::FailureKind::cancelled) {
                return 130;
            }
            return command == Command::name_lookup || command == Command::asset_names ? 1
                                                                                      : name_exchange_exit(issue.code);
        }
    } // namespace

    int run_name_exchange(Services &runtime,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop) {

        diagnostics::Failure failure;
        application::NameLookupRequest lookup;
        if (request.command == Command::name_lookup) {
            const auto &input = request.name_lookup();
            std::string_view digits = input.key;
            while (digits.starts_with("0x")) {
                digits.remove_prefix(2);
            }
            if (digits.starts_with('+')) {
                digits.remove_prefix(1);
            }
            const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), lookup.key, 16);
            if (digits.empty() || parsed.ec != std::errc{} || parsed.ptr != digits.data() + digits.size()) {
                return report_exchange_failure(request.command,
                    errors,
                    {"invalid_arguments",
                        localization::message("message.name-exchange.name_key_must_be_a_u64_hexadecimal_value")});
            }
            lookup.domain = input.domain;
            lookup.candidates = input.candidates;
        }
        source::SourceContext source;
        const application::SourceSelection selection{request.location, request.resource_id, request.text_encoding};
        const bool importing =
            request.command == Command::import_names || request.command == Command::import_name_publication;
        const bool resolved = importing
            ? application::resolve_name_import_source(
                  runtime.formats, runtime.resource_library, runtime.sources, selection, source, failure, stop)
            : application::resolve_source(
                  runtime.formats, runtime.resource_library, runtime.sources, selection, source, failure, stop);
        if (!resolved) {
            return report_exchange_failure(request.command, errors, failure);
        }
        bool success = false;
        switch (request.command) {
        case Command::name_lookup: {
            names::ResolvedName report;
            success = application::lookup_name(source, runtime.name_dictionary, lookup, report, failure, stop) &&
                write_resolved_name(output, "qcodex.name-lookup/1", report, failure);
            break;
        }
        case Command::asset_names: {
            names::ResolvedName report;
            success = runtime.catalog.asset_names(source, request.asset_id, report, failure, stop) &&
                write_resolved_name(output, "qcodex.asset-names/1", report, failure);
            break;
        }
        case Command::export_missing_names: {
            std::uint64_t rows = 0;
            success = runtime.catalog.export_missing_names(source, request.output, rows, failure, stop) &&
                write_missing_names(output, request.output, rows, failure);
            break;
        }
        case Command::export_name_targets: {
            names::TargetExport report;
            success = application::export_name_targets(
                          runtime.catalog, source, request.name_export(), request.output, report, failure, stop) &&
                write_name_targets(output, report, request.output, failure);
            break;
        }
        case Command::import_names: {
            names::ResultsImportReport report;
            const auto &options = request.name_import();
            success = application::import_names(
                          runtime.catalog, source, options.file, options.dry_run, report, failure, stop) &&
                write_name_import(output, report.json, options.dry_run, failure);
            break;
        }
        case Command::import_name_publication: {
            application::PublicationImportReport report;
            const auto &options = request.name_import();
            success = application::import_name_publication(runtime.catalog,
                          source,
                          options.directory,
                          options.revision,
                          options.dry_run,
                          request.output,
                          report,
                          failure,
                          stop) &&
                write_name_publication(
                    output, report.publication, report.imported.json, options.dry_run, request.output, failure);
            break;
        }
        case Command::name_import_status: {
            std::string report;
            success = application::name_import_status_json(runtime.catalog, source, report, failure, stop) &&
                write_name_audit(output, "qcodex.name-import-status/1", report, failure);
            break;
        }
        case Command::verify_name_imports: {
            names::VerifyImports report;
            success = application::verify_name_imports(runtime.catalog, source, report, failure, stop) &&
                write_name_audit(output, "qcodex.name-import-verify/1", report.json, failure);
            break;
        }
        case Command::clear_name_imports: {
            names::ClearImports report;
            success = application::clear_name_imports(
                          runtime.catalog, source, request.name_import().envelope, report, failure, stop) &&
                write_name_clear(output, report, failure);
            break;
        }
        default:
            failure = {"invalid_arguments", "Unsupported name exchange command"};
        }
        return success ? 0 : report_exchange_failure(request.command, errors, failure);
    }
} // namespace qcodex::cli

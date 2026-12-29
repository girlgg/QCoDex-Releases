#include "output.hpp"
#include <qcodex/application/material_services.hpp>
#include "commands/preview/read.hpp"
#include "commands/preview/capture.hpp"
#include <qcodex/application/audit.hpp>
#include <qcodex/application/materials.hpp>
#include <qcodex/cli/application.hpp>
#include <qcodex/materials/compiler.hpp>
#include <iostream>
#include "dispatch.hpp"
#include <qcodex/diagnostics/crash.hpp>

namespace qcodex::cli {
    struct PreviewReportWriteOptions : serialization::JsonWriteOptions {
        std::uint8_t indentation_width = 2;
        constexpr PreviewReportWriteOptions() {
            prettify = true;
        }
    };

    int run_preview(Services &services,
        const CommandLine &request,
        application::MaterialServices &materials,
        const application::PerformanceInput *performance,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop) {
        switch (request.command) {
        case Command::preview: {
            if ((request.preview().operation == cli::PreviewOperation::capture ||
                    request.preview().operation == cli::PreviewOperation::render)) {
                return capture_preview_command(errors, output, services, materials, request, stop);
            }
            if (request.preview().operation == cli::PreviewOperation::compose) {
                return preview_compose(errors, output, services, request, stop);
            }
            std::optional<source::SourceContext> installation;
            if (!request.asset_id.empty()) {
                source::SourceContext read_1;
                if (diagnostics::Failure read_1_input_failure; !services.resolve_installation(request.location,
                        request.resource_id,
                        read_1,
                        read_1_input_failure,
                        stop,
                        request.text_encoding)) {
                    return report_failure(errors, read_1_input_failure);
                }
                installation = std::move(read_1);
            }
            return preview_command(errors, output, services.catalog, services.previews, installation, request, stop);
        }
        case Command::preview_audit: {
            auto options = request.preview_audit();
            options.registration = request.resource_id;

            qcodex::application::AuditReport result_input_value;
            if (diagnostics::Failure result_input_failure; !application::audit_preview(services.exports,
                    services.catalog,
                    services.previews,
                    services.resource_library,
                    services.jobs,
                    materials,
                    options,
                    performance,
                    result_input_value,
                    result_input_failure,
                    stop,
                    [&](const application::AuditProgress &value) {
                errors << "preview-audit assets=" << value.assets << " attempts=" << value.attempts
                       << " asset=" << value.asset;
                if (!options.particles) {
                    errors << " lod=" << value.lod;
                }
                errors << " status=" << value.status << '\n';
            })) {
                return report_failure(errors, result_input_failure);
            }
            auto result = std::move(result_input_value);
            if (diagnostics::Failure output_failure;
                !write_json<PreviewReportWriteOptions{}>(output, result.summary, output_failure)) {
                return report_failure(errors, output_failure);
            }
            if (!output.good() || !errors.good()) {
                return report_failure(errors, diagnostics::Failure{"io_error", "Could not write preview audit output"});
            }
            return result.cancelled ? 130 : 0;
        }
        case Command::material_scan: {
            const application::ScanProgressSink progress = [&](const auto &value) {
                if (value.errors || value.status != "scanned") {
                    errors << "material-scan " << value.scanned;
                    if (value.total) {
                        errors << '/' << value.total;
                    }
                    errors << ' ' << value.name << " status=" << value.status << " errors=" << value.errors << '\n';
                }
            };
            application::ScanReport scanned_value;
            diagnostics::Failure scanned_failure;
            const auto &options = request.material_scan();
            if (!options.documents.empty()) {
                if (!application::scan_document_materials(
                        progress, *materials.compiler, options, scanned_value, scanned_failure, stop)) {
                    return report_failure(errors, scanned_failure);
                }
            } else {
                source::SourceContext installation;
                if (!services.resolve_installation(request.location,
                        request.resource_id,
                        installation,
                        scanned_failure,
                        stop,
                        request.text_encoding)) {
                    return report_failure(errors, scanned_failure);
                }
                if (options.scope == "models" && options.preview_assets.empty()) {
                    const auto types = services.previews.native_types(installation, {"qcodex.preview.input.model", 1});
                    if (!application::scan_model_materials(progress,
                            services.catalog,
                            services.sources,
                            *materials.compiler,
                            services.jobs,
                            installation,
                            types,
                            options,
                            scanned_value,
                            scanned_failure,
                            stop)) {
                        return report_failure(errors, scanned_failure);
                    }
                } else if (!options.preview_assets.empty() || options.scope != "materials") {
                    if (!application::scan_preview_materials(progress,
                            services.catalog,
                            services.previews,
                            *materials.compiler,
                            installation,
                            options,
                            scanned_value,
                            scanned_failure,
                            stop,
                            services.characters,
                            services.weapons)) {
                        return report_failure(errors, scanned_failure);
                    }
                } else {
                    asset::SourceAdapterDescription descriptor;
                    if (!services.sources.descriptor(installation, descriptor, scanned_failure) ||
                        !application::scan_catalog_materials(progress,
                            services.catalog,
                            *materials.compiler,
                            installation,
                            descriptor.material_type_ids,
                            options,
                            scanned_value,
                            scanned_failure,
                            stop)) {
                        return report_failure(errors, scanned_failure);
                    }
                }
            }
            if (diagnostics::Failure output_failure;
                !write_json<PreviewReportWriteOptions{}>(output, scanned_value.summary, output_failure)) {
                return report_failure(errors, output_failure);
            }
            if (!output.good() || !errors.good()) {
                return report_failure(errors, diagnostics::Failure{"io_error", "Could not write material scan output"});
            }
            return scanned_value.cancelled ? 130 : 0;
        }
        default:
            diagnostics::fatal("Command routed to the wrong CLI group");
        }
    }

} // namespace qcodex::cli

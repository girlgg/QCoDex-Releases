#include <qcodex/localization/message.hpp>
#include "commands/sources/capabilities_query.hpp"
#include <qcodex/cli/application.hpp>
#include <qcodex/cli/capabilities.hpp>
#include <qcodex/cli/commands.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>

namespace qcodex::cli {
    int capabilities_command(std::ostream &errors,
        std::ostream &output,
        const Services &runtime,
        const cli::CommandLine &request,
        std::stop_token stop) {
        std::vector<source::FormatIdentity> selected;
        if (!request.location.empty() || !request.resource_id.empty()) {
            source::SourceContext read_1;
            if (diagnostics::Failure read_1_input_failure; !runtime.resolve_installation(
                    request.location, request.resource_id, read_1, read_1_input_failure, stop)) {
                return report_failure(errors, read_1_input_failure);
            }
            selected = read_1.formats();
        }
        std::vector<cli::CapabilityFormat> builds;
        for (const auto &provider : runtime.providers.descriptors()) {
            for (const auto &build : provider.formats) {
                if ((stop).stop_requested()) {
                    return report_failure(errors, diagnostics::cancellation_failure());
                }

                if (!selected.empty() && std::ranges::find(selected, build.identity) == selected.end()) {
                    continue;
                }
                cli::CapabilityFormat value{build};
                if (auto metadata = runtime.sources.metadata(build.identity)) {
                    value.source = std::move(metadata->source);
                    value.types = std::move(metadata->types);
                    value.domains = std::move(metadata->domains);
                }
                value.previews = runtime.previews.bindings(build.identity);
                value.exports = runtime.exports.bindings(build.identity);
                builds.push_back(std::move(value));
            }
        }
        if ((stop).stop_requested()) {
            return report_failure(errors, diagnostics::cancellation_failure());
        }

        if (!selected.empty() && builds.empty()) {
            return report_failure(errors,
                diagnostics::Failure{"unsupported_build",
                    qcodex::localization::message(
                        "message.capabilities.no_capabilities_registered_for_the_selected_build")});
        }
        if (request.command == cli::Command::domains) {
            if (builds.size() != 1 || !builds.front().source) {
                return report_failure(errors,
                    diagnostics::Failure{"unsupported_source",
                        qcodex::localization::message(
                            "message.capabilities.the_selected_build_has_no_registered_source_domains")});
            }
            diagnostics::Failure failure;
            if (!cli::write_domains(output, builds.front(), failure)) {
                return report_failure(errors, failure);
            }
        } else {
            diagnostics::Failure failure;
            if (!cli::write_capabilities(output, runtime.providers.descriptors(), builds, failure)) {
                return report_failure(errors, failure);
            }
        }
        return 0;
    }
} // namespace qcodex::cli

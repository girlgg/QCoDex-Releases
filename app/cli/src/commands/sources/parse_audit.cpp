#include "output.hpp"
#include <qcodex/cli/commands.hpp>
#include <qcodex/assets/source_service.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/localization/message.hpp>
#include "installation_options.hpp"
#include <charconv>
#include <format>
#include <set>
#include <ostream>

namespace qcodex::cli::audit_output {
    struct Diagnostic {
        std::string code, message;
    };
    struct Candidate {
        std::optional<Diagnostic> diagnostic;
        std::string display_name;
        std::optional<std::string> observation_key;
        std::string path;
    };
    struct Type {
        std::string display_name;
        std::optional<std::string> native_name;
        std::string type_id;
    };
    struct Inventory {
        std::string input;
        std::string schema = "qcodex.parse-audit.inventory/1";
        std::string scope;
        std::vector<Candidate> sources;
        std::vector<Type> types;
    };
    struct Record {
        std::string checker;
        std::vector<Diagnostic> diagnostics;
        std::uint64_t header_bytes = 0;
        std::string native_key;
        std::uint64_t ordinal = 0;
        std::string status;
        bool structure_verified = false;
        std::string type_id;
        std::map<std::string, std::uint64_t> values;
    };
    struct Component {
        std::string path;
        std::optional<std::string> revision;
        std::uint64_t size = 0;
    };
    struct Membership {
        bool exists = false;
        std::string path;
    };
    /// @brief 解析检查报告只陈述读取器实际核验范围，发布前复核完整来源 lease。
    struct Report {
        std::string adapter_revision;
        std::vector<Component> components;
        std::uint64_t consumed_bytes = 0;
        std::map<std::string, std::uint64_t> counts;
        std::uint64_t declared = 0;
        bool information_complete = false;
        std::string input_sha256;
        std::vector<Membership> membership;
        std::optional<std::string> observation_key;
        std::string path, reader_revision;
        std::vector<Record> records;
        std::string schema = "qcodex.parse-audit.source/1";
        bool state_gap = false, structure_complete = false;
        std::uint64_t unresolved_bindings = 0, walked = 0;
    };
}
template<> struct glz::meta<qcodex::cli::audit_output::Candidate> {
    template<class T> static constexpr bool skip_if(T &&value, std::string_view key, const glz::meta_context &) {
        if constexpr (std::is_same_v<std::decay_t<T>, std::optional<qcodex::cli::audit_output::Diagnostic>>) {
            return key == "diagnostic" && !value;
        }
        return false;
    }
};

namespace qcodex::cli {
    CommandLine parse_parse_audit(std::span<const std::string_view> args) {
        CommandLine out{Command::parse_audit, {}};
        std::set<std::string_view> seen;
        for (std::size_t i = 1; i < args.size();) {
            const auto key = args[i++];
            if (key != "--type" && !seen.insert(key).second) {
                return CommandLine{Command::invalid, "Repeated parse-audit option"};
            }
            if (key == "--list") {
                out.parse_audit().list = true;
                continue;
            }
            if (key == "--structure-only") {
                out.parse_audit().options.structure_only = true;
                continue;
            }
            if (i == args.size() || args[i].empty()) {
                return CommandLine{Command::invalid, "parse-audit option requires a value"};
            }
            const auto value = args[i++];
            bool installation_option;
            if (diagnostics::Failure option_failure;
                !assign_installation(out, key, value, installation_option, option_failure)) {
                return invalid_arguments(option_failure);
            }
            if (installation_option) {
            } else if (key == "--file") {
                std::filesystem::path read_2;
                if (diagnostics::Failure read_2_input_failure; !io::decode_path(value, read_2, read_2_input_failure)) {
                    return invalid_arguments(read_2_input_failure);
                }
                out.parse_audit().file = std::move(read_2);
            } else if (key == "--type") {
                out.parse_audit().options.types.emplace_back(value);
            } else if (key == "--asset-limit") {
                std::uint64_t count = 0;
                const auto r = std::from_chars(value.data(), value.data() + value.size(), count);
                if (r.ec != std::errc{} || r.ptr != value.data() + value.size() || !count) {
                    return CommandLine{Command::invalid, "--asset-limit requires a positive integer"};
                }
                out.parse_audit().options.asset_limit = count;
            } else {
                return CommandLine{Command::invalid, "Unknown parse-audit option"};
            }
        }
        if (out.location.empty() == out.resource_id.empty() ||
            (!out.parse_audit().list && out.parse_audit().file.empty())) {
            return CommandLine{Command::invalid, "parse-audit requires --source or --resource, and --list or --file"};
        }
        return out;
    }
    bool run_parse_audit(std::ostream &output,
        const assets::SourceService &sources,
        const catalog::Service &catalog,
        const source::SourceContext &context,
        const ParseAuditArguments &args,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        return output_result(output, operation_failure, [&](diagnostics::Failure &writer_failure) -> bool {
            if (args.list) {
                audit_output::Inventory report;
                std::vector<asset::SourceCandidate> candidates;
                if (args.file.empty()) {
                    if (!sources.audit_sources(context, candidates, writer_failure, stop)) {
                        return false;
                    }
                } else {
                    candidates.push_back({args.file, {}, {}, {}});
                }
                std::set<std::filesystem::path> seen;
                for (const auto &candidate : candidates) {
                    if (!seen.insert(candidate.path).second) {
                        continue;
                    }
                    audit_output::Candidate row{{}, candidate.display_name, std::string{}, {}};
                    if (!io::encode_path(candidate.path, row.path, writer_failure)) {
                        return false;
                    }
                    asset::SourceCandidate observed;
                    diagnostics::Failure observation_failure;
                    if (sources.observe(context, candidate.path, observed, observation_failure, stop)) {
                        if (!io::encode_path(observed.path, row.path, writer_failure)) {
                            return false;
                        }
                        row.observation_key = observed.observation_key;
                    } else {
                        if (observation_failure.kind == diagnostics::FailureKind::cancelled) {
                            writer_failure = observation_failure;
                            return false;
                        }
                        row.diagnostic = audit_output::Diagnostic{
                            observation_failure.code, localization::render(observation_failure.message, "en")};
                    }
                    report.sources.push_back(std::move(row));
                }
                std::vector<asset::SourceTypeCount> types;
                if (!sources.declared_types(context, types, writer_failure)) {
                    return false;
                }
                for (const auto &type : types) {
                    report.types.push_back({type.display_name, type.native_name, type.type_id});
                }
                if (!io::encode_path(context.input, report.input, writer_failure)) {
                    return false;
                }
                report.scope = args.file.empty() ? "discovered_sources" : "selected_file";
                return write_json(output, report, writer_failure);
            }
            asset::SourceParseAudit data;
            if (!catalog.audit(context, args.file, data, writer_failure, args.options, stop)) {
                return false;
            }
            const auto &audit = data.audit;
            audit_output::Report report;
            for (const auto &record : audit.records) {
                audit_output::Record row{record.checker,
                    {},
                    record.header_bytes,
                    std::format("{:016x}", record.native_key),
                    record.ordinal,
                    record.status,
                    record.structure_verified,
                    record.type_id,
                    record.values};
                for (const auto &diagnostic : record.diagnostics) {
                    row.diagnostics.push_back({diagnostic.code, localization::render(diagnostic.message, "en")});
                }
                ++report.counts[record.status];
                report.records.push_back(std::move(row));
            }
            for (const auto &component : data.components) {
                audit_output::Component row{{}, component.revision, component.size};
                if (!io::encode_path(component.path, row.path, writer_failure)) {
                    return false;
                }
                report.components.push_back(std::move(row));
            }
            for (const auto &member : data.membership) {
                audit_output::Membership row{member.exists, {}};
                if (!io::encode_path(member.path, row.path, writer_failure)) {
                    return false;
                }
                report.membership.push_back(std::move(row));
            }
            if (!io::encode_path(data.path, report.path, writer_failure)) {
                return false;
            }
            report.adapter_revision = data.adapter_revision;
            report.input_sha256 = data.input_sha256;
            report.observation_key = data.observation_key;
            report.reader_revision = data.reader_revision;
            report.consumed_bytes = audit.consumed_bytes;
            report.declared = audit.declared;
            report.walked = audit.walked;
            report.unresolved_bindings = audit.unresolved_bindings;
            report.state_gap = audit.state_gap;
            report.structure_complete = audit.structure_complete;
            report.information_complete = audit.structure_complete && report.counts["complete"] == audit.declared;
            std::string text;
            if (const auto error = glz::write<serialization::JsonWriteOptions{}>(report, text)) {
                writer_failure = {"invalid_output", glz::format_error(error, text)};
                return false;
            }
            if (const auto error = glz::validate_json(text)) {
                writer_failure = {"invalid_output", glz::format_error(error, text)};
                return false;
            }
            if (!data.lease->verify(writer_failure)) {
                return false;
            }
            output << text << '\n';
            return true;
        });
    }
} // namespace qcodex::cli

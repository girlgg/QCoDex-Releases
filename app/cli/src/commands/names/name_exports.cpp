#include "output.hpp"
#include <qcodex/localization/message.hpp>
#include "installation_options.hpp"
#include "commands/names/name_exports.hpp"
#include "commands/names/presentation.hpp"
#include <qcodex/io/path.hpp>
#include <charconv>
#include <ostream>

namespace qcodex::cli::name_output {
    struct TargetCounts {
        std::uint64_t unresolved_total = 0, exported = 0;
        const std::map<std::string, std::uint64_t> *by_domain;
    };
    /// @brief 名称模块生成的完整信封与 CLI 输出位置；正文不经过中间 DOM。
    struct Targets {
        std::string_view schema = "qcodex.name-targets/1", status = "ok";
        TargetCounts counts;
        const std::string *envelope_sha256;
        glz::raw_json envelope;
        std::optional<std::string> output;
    };
    struct Resolved {
        std::optional<std::string> display_name;
        bool ambiguous = false;
        std::vector<NameEvidencePresentation> evidence;
        std::optional<std::string> fallback_name;
    };
    struct PublicationSource {
        std::string target_set_id, revision, source_revision;
        std::uint64_t rule_revision = 0;
    };
    struct PublicationVerified {
        std::uint64_t pages_verified = 0, target_hashes = 0, adopted_hashes = 0;
    };
    struct Publication {
        std::string_view schema = "qcodex.name-publication-import/1", status = "ok";
        bool dry_run = false;
        PublicationSource source;
        PublicationVerified publication_verified;
        std::uint64_t entry_count = 0;
        const std::string *envelope_sha256;
        glz::raw_json report;
        std::optional<std::string> output;
    };
}
template<> struct glz::meta<qcodex::cli::name_output::Targets> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return key == "output" && !value;
        } else {
            return false;
        }
    }
};
template<> struct glz::meta<qcodex::cli::name_output::Publication> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return key == "output" && !value;
        } else {
            return false;
        }
    }
};
template<> struct glz::meta<qcodex::cli::name_output::Resolved> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return key == "fallback_name" && !value;
        } else {
            return false;
        }
    }
};
namespace qcodex::cli {
    CommandLine parse_name_lookup(std::span<const std::string_view> args) {
        const bool lookup = args.front() == "name-lookup";
        CommandLine result{lookup ? Command::name_lookup : Command::asset_names, {}};
        auto &request = result.name_lookup();
        for (std::size_t n = 1; n < args.size(); n += 2) {
            if (n + 1 >= args.size()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.name-exports.name_query_option_is_missing_its_value")};
            }
            const auto option = args[n];
            const auto value = args[n + 1];
            if (option == "--candidate" && lookup) {
                request.candidates.emplace_back(value);
                continue;
            }
            if (value.empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.name-exports.name_query_options_require_nonempty_values")};
            }
            bool installation_option;
            if (diagnostics::Failure option_failure;
                !assign_installation(result, option, value, installation_option, option_failure)) {
                return invalid_arguments(option_failure);
            }
            if (installation_option) {
            } else if (option == "--domain" && lookup && request.domain.empty()) {
                request.domain = value;
            } else if (option == "--key" && lookup && request.key.empty()) {
                request.key = value;
            } else if (option == "--asset" && !lookup && result.asset_id.empty()) {
                result.asset_id = value;
            } else {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.name-exports.unknown_or_repeated_name_query_option")};
            }
        }
        if (!has_installation(result) || (lookup && (request.domain.empty() || request.key.empty())) ||
            (!lookup && result.asset_id.empty())) {
            return CommandLine{Command::invalid,
                qcodex::localization::message(
                    "message.name-exports.name_lookup_requires_source_or_resource_domain_key_asset_names_requires_source_or")};
        }
        return result;
    }
    CommandLine parse_name_imports(std::span<const std::string_view> args) {
        const auto command = args.front();
        CommandLine result{command == "names-import-results" ? Command::import_names
                : command == "names-import-publication"      ? Command::import_name_publication
                : command == "names-import-status"           ? Command::name_import_status
                : command == "names-verify-imports"          ? Command::verify_name_imports
                                                             : Command::clear_name_imports,
            {}};
        const bool publication = result.command == Command::import_name_publication,
                   importing = result.command == Command::import_names || publication;
        for (std::size_t n = 1; n < args.size(); ++n) {
            const auto option = args[n];
            if (option == "--dry-run" && (result.command == Command::import_names || publication) &&
                !result.name_import().dry_run) {
                result.name_import().dry_run = true;
                continue;
            }
            if (n + 1 >= args.size() || args[n + 1].empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.name-exports.name_import_options_require_nonempty_values")};
            }
            const auto value = args[++n];
            bool installation_option;
            if (diagnostics::Failure option_failure;
                !assign_installation(result, option, value, installation_option, option_failure)) {
                return invalid_arguments(option_failure);
            }
            if (installation_option) {
            } else if (option == "--file" && result.command == Command::import_names &&
                result.name_import().file.empty()) {
                std::filesystem::path read_2;
                if (diagnostics::Failure read_2_input_failure; !io::decode_path(value, read_2, read_2_input_failure)) {
                    return invalid_arguments(read_2_input_failure);
                }
                result.name_import().file = std::move(read_2);
            } else if (option == "--dir" && publication && result.name_import().directory.empty()) {
                std::filesystem::path read_3;
                if (diagnostics::Failure read_3_input_failure; !io::decode_path(value, read_3, read_3_input_failure)) {
                    return invalid_arguments(read_3_input_failure);
                }
                result.name_import().directory = std::move(read_3);
            } else if (option == "--revision" && publication && !result.name_import().revision) {
                result.name_import().revision = value;
            } else if (option == "--out" && publication && result.output.empty()) {
                std::filesystem::path read_4;
                if (diagnostics::Failure read_4_input_failure; !io::decode_path(value, read_4, read_4_input_failure)) {
                    return invalid_arguments(read_4_input_failure);
                }
                result.output = std::move(read_4);
            } else if (option == "--envelope" && result.command == Command::clear_name_imports &&
                result.name_import().envelope.empty()) {
                result.name_import().envelope = value;
            } else {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.name-exports.unknown_or_repeated_name_import_option")};
            }
        }
        if ((!importing && !has_installation(result)) ||
            (result.command == Command::import_names && result.name_import().file.empty()) ||
            (publication && result.name_import().directory.empty())) {
            return CommandLine{Command::invalid,
                qcodex::localization::message(
                    "message.name-exports.name_audit_commands_require_source_or_resource_names_import_results_requires_file_names")};
        }
        return result;
    }
    CommandLine parse_name_exports(std::span<const std::string_view> args) {
        CommandLine result{
            args.front() == "names-export-missing" ? Command::export_missing_names : Command::export_name_targets, {}};
        auto &request = result.name_export();
        bool domain = false;
        for (std::size_t n = 1; n < args.size(); n += 2) {
            if (n + 1 >= args.size() || args[n + 1].empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.name-exports.name_export_options_require_nonempty_values")};
            }
            const auto option = args[n];
            const auto value = args[n + 1];
            bool installation_option;
            if (diagnostics::Failure option_failure;
                !assign_installation(result, option, value, installation_option, option_failure)) {
                return invalid_arguments(option_failure);
            }
            if (installation_option) {
            } else if (option == "--output" && result.command == Command::export_missing_names &&
                result.output.empty()) {
                std::filesystem::path read_2;
                if (diagnostics::Failure read_2_input_failure; !io::decode_path(value, read_2, read_2_input_failure)) {
                    return invalid_arguments(read_2_input_failure);
                }
                result.output = std::move(read_2);
            } else if (option == "--out" && result.command == Command::export_name_targets && result.output.empty()) {
                std::filesystem::path read_3;
                if (diagnostics::Failure read_3_input_failure; !io::decode_path(value, read_3, read_3_input_failure)) {
                    return invalid_arguments(read_3_input_failure);
                }
                result.output = std::move(read_3);
            } else if (option == "--domain" && result.command == Command::export_name_targets && !domain) {
                domain = true;
                request.domain = value;
            } else if (option == "--asset-type" && result.command == Command::export_name_targets &&
                !request.asset_type) {
                request.asset_type = std::string(value);
            } else if (option == "--query" && result.command == Command::export_name_targets && request.query.empty()) {
                request.query = value;
            } else if (option == "--limit" && result.command == Command::export_name_targets && !request.limit) {
                std::uint64_t limit = 0;
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), limit);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.name-exports.invalid_name_export_limit")};
                }
                request.limit = limit;
            } else {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.name-exports.unknown_or_repeated_name_export_option")};
            }
        }
        if (!has_installation(result) || (result.command == Command::export_missing_names && result.output.empty())) {
            return CommandLine{Command::invalid,
                qcodex::localization::message(
                    "message.name-exports.name_export_requires_source_or_resource_names_export_missing_also_requires_output")};
        }
        return result;
    }
    bool write_missing_names(
        std::ostream &output, const std::filesystem::path &path, std::uint64_t count, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            std::string text;
            if (!io::encode_path(path, text, issue)) {
                return false;
            }
            return write_json(output,
                glz::obj{"schema", "qcodex.missing-names/1", "status", "ok", "output", text, "hashes", count},
                issue);
        });
    }
    bool write_name_targets(std::ostream &output,
        const names::TargetExport &value,
        const std::filesystem::path &path,
        diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            name_output::Targets result;
            result.counts = {value.unresolved_total, value.exported, &value.by_domain};
            result.envelope_sha256 = &value.envelope_sha256;
            if (!validated_json(value.json, result.envelope, issue)) {
                return false;
            }
            if (!path.empty()) {
                std::string text;
                if (!io::encode_path(path, text, issue)) {
                    return false;
                }
                result.output = std::move(text);
            }
            return write_json(output, result, issue);
        });
    }
    bool write_name_import(std::ostream &output, std::string_view report, bool dry, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            glz::raw_json document;
            if (!validated_json(report, document, issue)) {
                return false;
            }
            return write_json(output,
                glz::obj{"schema", "qcodex.name-import/1", "status", "ok", "dry_run", dry, "report", document},
                issue);
        });
    }
    bool write_resolved_name(std::ostream &output,
        std::string_view schema,
        const names::ResolvedName &value,
        diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            name_output::Resolved result{value.display_name, value.ambiguous, {}, value.fallback_name};
            for (const auto &item : value.evidence) {
                result.evidence.push_back(name_evidence_record(item));
            }
            return write_json(output, glz::obj{"schema", schema, "status", "ok", "result", result}, issue);
        });
    }
    bool write_name_publication(std::ostream &output,
        const names::PublicationEnvelope &value,
        std::string_view report,
        bool dry,
        const std::filesystem::path &path,
        diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            name_output::Publication result;
            result.dry_run = dry;
            result.source = {value.target_set_id, value.revision, value.source_revision, value.rule_revision};
            result.publication_verified = {value.pages_verified, value.target_hashes, value.adopted_hashes};
            result.entry_count = value.entry_count;
            result.envelope_sha256 = &value.envelope_sha256;
            if (!validated_json(report, result.report, issue)) {
                return false;
            }
            if (!path.empty()) {
                std::string text;
                if (!io::encode_path(path, text, issue)) {
                    return false;
                }
                result.output = std::move(text);
            }
            return write_json(output, result, issue);
        });
    }
    bool write_name_audit(
        std::ostream &output, std::string_view schema, std::string_view report, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            glz::raw_json document;
            if (!validated_json(report, document, issue)) {
                return false;
            }
            return write_json(output, glz::obj{"schema", schema, "status", "ok", "report", document}, issue);
        });
    }
    bool write_name_clear(std::ostream &output, const names::ClearImports &value, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            return write_json(output,
                glz::obj{"schema",
                    "qcodex.name-import-clear/1",
                    "status",
                    "ok",
                    "report",
                    glz::obj{"resource_id",
                        value.catalog_id,
                        "envelopes",
                        value.envelopes,
                        "evidence_removed",
                        value.evidence_removed,
                        "entries_removed",
                        value.entries_removed}},
                issue);
        });
    }
    int name_exchange_exit(std::string_view code) {
        return code == "invalid_json" || code == "unsupported_schema_version" || code == "unexpected_kind" ||
                code == "build_mismatch" || code == "unsupported_domain" || code == "unknown_rule" ||
                code == "rule_mismatch" || code == "unknown_field" || code == "no_input_observation" ||
                code == "invalid_arguments" || code == "publication_invalid" || code == "publication_tampered"
            ? 2
            : 4;
    }
} // namespace qcodex::cli

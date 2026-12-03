#include <qcodex/localization/message.hpp>
#include "commands/dictionary/dictionary.hpp"
#include <qcodex/names/service.hpp>
#include <qcodex/io/path.hpp>
#include "output.hpp"
#include "commands/names/presentation.hpp"
#include <charconv>
#include <chrono>
#include <format>
#include <ostream>

namespace qcodex::cli {
    CommandLine parse_dictionary(std::span<const std::string_view> args) {
        CommandLine result{Command::dictionary, {}};
        auto &d = result.dictionary();
        const auto command = args.front();
        bool limit_seen = false;
        d.operation = command == "names-import-csv" ? DictionaryOperation::import_csv
            : command == "names-sync"               ? DictionaryOperation::sync
            : command == "names-query"              ? DictionaryOperation::query
            : command == "names-lookup"             ? DictionaryOperation::lookup
            : command == "names-candidates"         ? DictionaryOperation::candidates
            : command == "names-choose"             ? DictionaryOperation::choose
            : command == "names-sources"            ? DictionaryOperation::sources
            : command == "names-select-source"      ? DictionaryOperation::select_source
            : command == "names-update-source"      ? DictionaryOperation::update_source
            : command == "names-remove-source"      ? DictionaryOperation::remove_source
            : command == "names-add-source"         ? DictionaryOperation::add_source
                                                    : DictionaryOperation::status;
        for (std::size_t n = 1; n < args.size(); ++n) {
            const auto option = args[n];

            if (option == "--default" && d.operation == DictionaryOperation::choose && !d.restore_default &&
                !d.choice) {
                d.restore_default = true;
                continue;
            }
            if (n + 1 == args.size() || args[n + 1].empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.dictionary.dictionary_options_require_nonempty_values")};
            }
            const auto value = args[++n];
            if (option == "--domain") {
                d.query.domain = value;
                continue;
            }
            if (option == "--directory" && d.operation == DictionaryOperation::import_csv && d.directory.empty()) {
                std::filesystem::path path_value;
                if (diagnostics::Failure path_failure; !io::decode_path(value, path_value, path_failure)) {
                    return CommandLine{Command::invalid, path_failure.message};
                }
                d.directory = std::move(path_value);
            } else if (option == "--id" &&
                (d.operation == DictionaryOperation::select_source ||
                    d.operation == DictionaryOperation::update_source ||
                    d.operation == DictionaryOperation::remove_source) &&
                d.source_id.empty()) {
                d.source_id = value;
            } else if (option == "--repository" &&
                (d.operation == DictionaryOperation::add_source || d.operation == DictionaryOperation::update_source) &&
                d.repository.empty()) {
                d.repository = value;
            } else if (option == "--branch" &&
                (d.operation == DictionaryOperation::add_source || d.operation == DictionaryOperation::update_source) &&
                d.branch.empty()) {
                d.branch = value;
            } else if (option == "--commit" && d.operation == DictionaryOperation::import_csv && d.commit.empty()) {
                d.commit = value;
            } else if (option == "--name" && d.operation == DictionaryOperation::choose && !d.choice &&
                !d.restore_default) {
                d.choice = std::string(value);
            } else if (option == "--hash" &&
                (d.operation == DictionaryOperation::lookup || d.operation == DictionaryOperation::candidates ||
                    d.operation == DictionaryOperation::choose)) {
                auto digits = value;
                if (digits.starts_with("0x") || digits.starts_with("0X")) {
                    digits.remove_prefix(2);
                }
                names::Key key = 0;
                const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), key, 16);
                if (digits.empty() || digits.size() > 16 || parsed.ec != std::errc{} ||
                    parsed.ptr != digits.data() + digits.size() || key > INT64_MAX || d.keys.size() >= 100000 ||
                    (d.operation != DictionaryOperation::lookup && !d.keys.empty())) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message(
                            "message.dictionary.expected_a_normalized_63_bit_hexadecimal_name_key")};
                }
                d.keys.push_back(key);
            } else if (option == "--search" && d.operation == DictionaryOperation::query && d.query.text.empty()) {
                d.query.text = value;
            } else if (option == "--filter" && d.operation == DictionaryOperation::query && d.query.filter.empty()) {
                d.query.filter = value;
            } else if (option == "--cursor" && d.operation == DictionaryOperation::query && !d.query.cursor) {
                d.query.cursor = std::string(value);
            } else if (option == "--limit" && d.operation == DictionaryOperation::query && !limit_seen) {
                limit_seen = true;
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), d.query.limit);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.dictionary.invalid_dictionary_page_limit")};
                }
            } else {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.dictionary.unknown_or_repeated_dictionary_option")};
            }
        }
        if (d.operation == DictionaryOperation::import_csv && (d.directory.empty() || d.commit.empty())) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.dictionary.names_import_csv_requires_directory_and_commit")};
        }

        if ((d.operation == DictionaryOperation::select_source || d.operation == DictionaryOperation::update_source ||
                d.operation == DictionaryOperation::remove_source) &&
            d.source_id.empty()) {
            return CommandLine{
                Command::invalid, qcodex::localization::message("message.dictionary.names_select_source_requires_id")};
        }
        if ((d.operation == DictionaryOperation::add_source || d.operation == DictionaryOperation::update_source) &&
            d.repository.empty()) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.dictionary.names_add_source_requires_repository")};
        }
        if ((d.operation == DictionaryOperation::lookup || d.operation == DictionaryOperation::candidates ||
                d.operation == DictionaryOperation::choose) &&
            d.keys.empty()) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.dictionary.this_dictionary_command_requires_hash")};
        }
        if (d.operation == DictionaryOperation::choose && !d.choice && !d.restore_default) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.dictionary.names_choose_requires_name_or_default")};
        }
        return result;
    }
}
namespace qcodex::cli::dictionary_output {
    struct Identity {
        std::string repository, branch;
        std::uint64_t generation = 0;
    };
    struct Status {
        Identity identity;
        std::string commit;
        std::uint64_t keys = 0, mappings = 0, conflicts = 0, manual = 0, skipped_rows = 0;
        std::vector<std::string> unconfigured_files;
    };
    struct Source {
        std::string id, repository, branch;
    };
    struct Sources {
        std::string active;
        std::vector<Source> items;
    };
    struct Row {
        std::string hash;
        std::optional<SharedNamePresentation> selected;
    };
    /// @brief 阶段耗时，单位为毫秒；同一阶段的逐文件进度合并计时。
    struct PhaseTiming {
        std::string stage;
        double milliseconds = 0;
    };
    /// @brief 各词库动作的实际字段，不从编码后的状态反推提交或退出结果。
    struct Report {
        std::string_view schema = "qcodex.name-dictionary/1";
        std::string status = "ok";
        std::optional<Sources> sources;
        std::optional<Status> dictionary;
        std::optional<std::uint64_t> changed_files, added_keys, added_mappings, removed_mappings, discarded_choices;
        std::optional<bool> content_changed;
        std::optional<std::vector<PhaseTiming>> timings;
        std::optional<Identity> identity;
        std::optional<std::optional<std::string>> next_cursor;
        std::optional<std::vector<Row>> rows;
        std::optional<bool> ready;
        std::optional<std::string> hash;
        std::optional<std::vector<std::string>> candidates;
        std::optional<bool> committed;
        std::optional<DiagnosticPresentation> error;
    };
    Identity identity(const names::Identity &value) {
        return {value.source.repository, value.source.branch, value.generation};
    }
    Status status(const names::Status &value) {
        return {identity(value.identity),
            value.commit,
            value.keys,
            value.mappings,
            value.conflicts,
            value.manual,
            value.skipped_rows,
            value.unconfigured_files};
    }
    Sources sources(const names::Sources &value) {
        Sources result{value.active, {}};
        for (const auto &item : value.items) {
            result.items.push_back({item.id, item.source.repository, item.source.branch});
        }
        return result;
    }
}
template<> struct glz::meta<qcodex::cli::dictionary_output::Report> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        } else {
            return false;
        }
    }
};
namespace qcodex::cli {
    int run_dictionary(std::ostream &errors,
        std::ostream &output,
        const names::DictionaryService &library,
        const DictionaryArguments &request,
        std::stop_token cancel) {
        dictionary_output::Report result;
        using Clock = std::chrono::steady_clock;
        auto phase_started = Clock::now();
        std::vector<dictionary_output::PhaseTiming> timings;
        const auto finish_phase = [&](Clock::time_point now) {
            if (!timings.empty()) {
                timings.back().milliseconds = std::chrono::duration<double, std::milli>(now - phase_started).count();
            }
        };
        auto value = application::dictionary(library, request, cancel, [&](const names::Progress &progress) {
            if (timings.empty() || timings.back().stage != progress.stage) {
                const auto now = Clock::now();
                finish_phase(now);
                timings.push_back({progress.stage});
                phase_started = now;
            }
        });
        finish_phase(Clock::now());
        if (value.failure) {
            return report_failure(errors, *value.failure, value.committed);
        }
        if (value.sources) {
            result.sources = dictionary_output::sources(*value.sources);
        }
        if (value.status) {
            result.dictionary = dictionary_output::status(*value.status);
        }
        if (value.imported) {
            const auto &report = *value.imported;
            result.dictionary = dictionary_output::status(report.status);
            result.changed_files = report.changed_files;
            result.added_keys = report.added_keys;
            result.added_mappings = report.added_mappings;
            result.removed_mappings = report.removed_mappings;
            result.discarded_choices = report.discarded_choices;
            result.content_changed = report.content_changed;
            result.committed = report.committed;
            result.timings = std::move(timings);
        }
        if (value.page) {
            const auto &page = *value.page;
            result.identity = dictionary_output::identity(page.identity);
            result.next_cursor.emplace(page.next_cursor);
            result.rows.emplace();
            for (const auto &row : page.rows) {
                result.rows->push_back({std::format("{:016x}", row.key), shared_name_record(row.selected)});
            }
        }
        bool failed = false;
        if (value.snapshot) {
            const auto &snapshot = *value.snapshot;
            result.identity = dictionary_output::identity(snapshot.identity);
            result.ready = snapshot.ready;
            result.rows.emplace();
            for (std::size_t n = 0; n < request.keys.size(); ++n) {
                result.rows->push_back(
                    {std::format("{:016x}", request.keys[n]), shared_name_record(snapshot.names[n])});
            }
            if (snapshot.error) {
                failed = true;
                result.status = "failed";
                result.error = diagnostic_record(*snapshot.error);
            }
        }
        if (value.candidates) {
            result.hash = std::format("{:016x}", request.keys.front());
            result.candidates = *value.candidates;
        }
        if (value.refresh_failure) {
            failed = true;
            result.status = "failed";
            result.committed = value.committed;
            result.error = diagnostic_record(*value.refresh_failure);
        }
        diagnostics::Failure issue;
        if (!output_result(output, issue, [&](diagnostics::Failure &failure) {
            return write_json(output, result, failure);
        })) {
            return report_failure(errors, issue, value.committed);
        }
        return failed ? 1 : 0;
    }
}

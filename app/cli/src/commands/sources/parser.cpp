#include "installation_options.hpp"
#include <qcodex/cli/commands.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <charconv>
#include <set>

namespace qcodex::cli {
    CommandLine parse_sources_command(std::span<const std::string_view> arguments) {
        if (arguments.front() == "resources" || arguments.front() == "register-resource" ||
            arguments.front() == "select-resource" || arguments.front() == "relocate-resource" ||
            arguments.front() == "update-resources" || arguments.front() == "remove-resource") {
            const auto name = arguments.front();
            CommandLine result{name == "resources" ? Command::resources
                    : name == "register-resource"  ? Command::register_resource
                    : name == "select-resource"    ? Command::select_resource
                    : name == "relocate-resource"  ? Command::relocate_resource
                    : name == "update-resources"   ? Command::update_resources
                                                   : Command::remove_resource,
                {}};
            for (std::size_t n = 1; n < arguments.size(); n += 2) {
                if (n + 1 >= arguments.size() || arguments[n + 1].empty()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.commands.game_library_options_require_nonempty_values")};
                }
                const auto key = arguments[n];
                const auto value = arguments[n + 1];
                if (key == "--source" &&
                    (result.command == Command::register_resource || result.command == Command::relocate_resource) &&
                    result.location.empty()) {
                    std::filesystem::path read_9;
                    if (diagnostics::Failure read_9_input_failure;
                        !io::decode_path(value, read_9, read_9_input_failure)) {
                        return invalid_arguments(read_9_input_failure);
                    }
                    result.location = std::move(read_9);
                } else if (key == "--id" && result.command != Command::resources &&
                    result.command != Command::register_resource && result.resource_id.empty()) {
                    result.resource_id = value;
                } else {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.commands.unknown_or_repeated_game_library_option")};
                }
            }
            if ((result.command == Command::register_resource || result.command == Command::relocate_resource) &&
                result.location.empty()) {
                return CommandLine{
                    Command::invalid, qcodex::localization::message("message.commands.this_command_requires_source")};
            }
            if ((result.command == Command::select_resource || result.command == Command::relocate_resource ||
                    result.command == Command::remove_resource) &&
                result.resource_id.empty()) {
                return CommandLine{
                    Command::invalid, qcodex::localization::message("message.commands.this_command_requires_id")};
            }
            return result;
        }
        if (arguments.front() == "probe-source") {
            if (arguments.size() != 3 || arguments[1] != "--source" || arguments[2].empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.commands.usage_qcodex_probe_source_source_ff_or_fp_or_directory")};
            }
            std::filesystem::path read_16;
            if (diagnostics::Failure read_16_input_failure;
                !io::decode_path(arguments[2], read_16, read_16_input_failure)) {
                return invalid_arguments(read_16_input_failure);
            }
            return CommandLine{Command::probe_source, {}, std::move(read_16)};
        }
        if (arguments.front() == "inspect-source" || arguments.front() == "localize") {
            CommandLine result{arguments.front() == "localize" ? Command::localize : Command::inspect_source, {}};
            if (arguments.size() < 3 || arguments.size() % 2 != 1) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.commands.usage_qcodex_inspect_source_localize_source_file_or_directory_resource_id_file_file")};
            }
            for (std::size_t n = 1; n < arguments.size(); n += 2) {
                if (arguments[n + 1].empty()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.commands.source_inspection_paths_must_be_nonempty")};
                }
                bool installation_option;
                if (diagnostics::Failure option_failure;
                    !assign_installation(result, arguments[n], arguments[n + 1], installation_option, option_failure)) {
                    return invalid_arguments(option_failure);
                }
                if (installation_option) {
                    continue;
                }

                if (result.command == Command::localize && arguments[n] == "--encoding" &&
                    result.text_encoding.empty()) {
                    result.text_encoding = arguments[n + 1];
                    continue;
                }
                if (arguments[n] != "--file" || !result.source.empty()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.commands.expected_one_installation_and_one_file")};
                }
                std::filesystem::path read_18;
                if (diagnostics::Failure read_18_input_failure;
                    !io::decode_path(arguments[n + 1], read_18, read_18_input_failure)) {
                    return invalid_arguments(read_18_input_failure);
                }
                result.source = std::move(read_18);
            }
            if (!has_installation(result)) {
                return CommandLine{
                    Command::invalid, qcodex::localization::message("message.commands.expected_one_resource_source")};
            }
            return result;
        }
        diagnostics::fatal("Command routed to the wrong CLI parser");
    }

} // namespace qcodex::cli

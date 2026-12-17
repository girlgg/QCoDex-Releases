#include <qcodex/localization/message.hpp>
#include "installation_options.hpp"
#include <qcodex/cli/commands.hpp>
#include "commands/dictionary/dictionary.hpp"
#include "commands/names/name_exports.hpp"
#include "commands/export/exports.hpp"
#include "commands/animation/animation.hpp"
#include "commands/audio/audio.hpp"
#include "commands/animation/playback.hpp"
#include "commands/composition/roster.hpp"
#include "commands/composition/offline_sequence.hpp"
#include "commands/composition/composition_graph.hpp"
#include "commands/preview/material_scan.hpp"
#include "commands/preview/preview.hpp"
#include "commands/preview/preview_audit.hpp"
#include "commands/catalog/references.hpp"
#include "commands/sources/capabilities_parser.hpp"
#include "commands/catalog/catalog.hpp"
#include <qcodex/io/path.hpp>
#include <ostream>
#include <vector>
#include <charconv>

namespace qcodex::cli {
    CommandLine parse_catalog_command(std::span<const std::string_view>);
    CommandLine parse_sources_command(std::span<const std::string_view>);
    CommandLine parse_names_command(std::span<const std::string_view>);
    CommandLine parse_export_command(std::span<const std::string_view>);
} // namespace qcodex::cli
namespace qcodex::cli {

    namespace {
        CommandLine parse_command(std::span<const std::string_view> arguments) {
            if (arguments.empty()) {
                return CommandLine{Command::desktop, {}};
            }
            if (arguments.front() == "memory-status" || arguments.front() == "renderdoc-status" ||
                arguments.front() == "renderdoc-replay" || arguments.front() == "measurement-start" ||
                arguments.front() == "measurement-stop" || arguments.front() == "measurement-report" ||
                arguments.front() == "layout-package-check") {
                return parse_diagnostics(arguments);
            }
            if (arguments.front() == "parse-audit") {
                return parse_parse_audit(arguments);
            }
            if (arguments.front() == "mcp") {
                if (arguments.size() == 2 && arguments[1] == "--attach") {
                    return CommandLine{Command::mcp_attach, {}};
                }
                return CommandLine{Command::invalid, "Use mcp --attach to connect to the current editor"};
            }
            if (arguments.front() == "ui") {
                CommandLine result{Command::desktop, {}};
                for (std::size_t i = 1; i < arguments.size(); ++i) {
                    const auto key = arguments[i];
                    if (key == "--offscreen") {
                        result.ui().offscreen = true;
                        continue;
                    }
                    if (key == "--automation") {
                        result.ui().automation = true;
                        continue;
                    }
                    if (i + 1 == arguments.size()) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message(
                                "message.commands.ui_option_requires_a_value", {std::string(key)})};
                    }
                    const auto value = arguments[++i];
                    if (key == "--script") {
                        std::filesystem::path read_1;
                        if (diagnostics::Failure read_1_input_failure;
                            !io::decode_path(value, read_1, read_1_input_failure)) {
                            return invalid_arguments(read_1_input_failure);
                        }
                        result.ui().script = std::move(read_1);
                    } else if (key == "--output") {
                        std::filesystem::path read_2;
                        if (diagnostics::Failure read_2_input_failure;
                            !io::decode_path(value, read_2, read_2_input_failure)) {
                            return invalid_arguments(read_2_input_failure);
                        }
                        result.ui().output = std::move(read_2);
                    } else if (key == "--width" || key == "--height") {
                        int number = 0;
                        const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), number);
                        if (error != std::errc{} || end != value.data() + value.size() || number < 320 ||
                            number > 8192) {
                            return CommandLine{Command::invalid,
                                qcodex::localization::message(
                                    "message.commands.ui_dimensions_must_be_integers_from_320_to_8192")};
                        }
                        (key == "--width" ? result.ui().width : result.ui().height) = number;
                    } else if (key == "--pixel-ratio") {
                        double number = 0;
                        const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), number);
                        if (error != std::errc{} || end != value.data() + value.size() ||
                            !(number >= 1 && number <= 4)) {
                            return CommandLine{Command::invalid,
                                qcodex::localization::message("message.commands.ui_pixel_ratio_must_be_from_1_to_4")};
                        }
                        result.ui().pixel_ratio = number;
                    } else {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message("message.commands.unknown_ui_option", {std::string(key)})};
                    }
                }
                if (!result.ui().offscreen && !result.ui().output.empty()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.commands.ui_screenshot_output_requires_offscreen")};
                }
                if (!result.ui().script.empty() && !result.ui().output.empty()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message(
                            "message.commands.use_screenshot_operations_in_a_ui_script_or_output_without_a_script")};
                }
                if (result.ui().offscreen && result.ui().script.empty() && result.ui().output.empty()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.commands.offscreen_ui_requires_script_or_output")};
                }
                return result;
            }
            if (arguments.front() == "catalog-status" || arguments.front() == "asset-types" ||
                arguments.front() == "asset" || arguments.front() == "sources" || arguments.front() == "lui-load" ||
                arguments.front() == "lui-execute" || arguments.front() == "lui-build") {
                return parse_catalog_metadata(arguments);
            }
            if (arguments.front() == "catalog-compact") {
                return parse_catalog_command(arguments);
            }
            if (arguments.front() == "asset-references") {
                return parse_references(arguments);
            }
            if (arguments.front() == "capabilities" || arguments.front() == "domains") {
                return parse_capabilities(arguments);
            }
            if (arguments.front() == "audio-data") {
                return parse_audio(arguments);
            }
            if (arguments.front() == "animation-data") {
                return parse_animation(arguments);
            }
            if (arguments.front() == "playback") {
                return parse_playback(arguments);
            }
            if (arguments.front() == "roster") {
                return parse_roster(arguments);
            }
            if (arguments.front() == "vm-sequence") {
                return parse_offline_sequence(arguments);
            }
            if (arguments.front() == "compose") {
                return parse_composition_graph(arguments);
            }
            if (arguments.front() == "preview-audit") {
                return parse_preview_audit(arguments);
            }
            if (arguments.front() == "material-scan") {
                return parse_material_scan(arguments);
            }
            if (arguments.front() == "preview-list" || arguments.front() == "preview-describe" ||
                arguments.front() == "preview-read" || arguments.front() == "preview-compose" ||
                arguments.front() == "preview-capture" || arguments.front() == "render") {
                return parse_preview(arguments);
            }
            if (arguments.front() == "export" || arguments.front() == "export-inspect" ||
                arguments.front() == "export-assets") {
                return parse_exports(arguments);
            }
            if (arguments.front() == "names-export-missing" || arguments.front() == "names-export-targets") {
                return parse_name_exports(arguments);
            }
            if (arguments.front() == "name-lookup" || arguments.front() == "asset-names") {
                return parse_name_lookup(arguments);
            }
            if (arguments.front() == "names-import-results" || arguments.front() == "names-import-publication" ||
                arguments.front() == "names-import-status" || arguments.front() == "names-verify-imports" ||
                arguments.front() == "names-clear-imports") {
                return parse_name_imports(arguments);
            }
            if (arguments.front() == "names-dictionary-status" || arguments.front() == "names-import" ||
                arguments.front() == "names-import-csv" || arguments.front() == "names-sync" ||
                arguments.front() == "names-query" || arguments.front() == "names-lookup" ||
                arguments.front() == "names-candidates" || arguments.front() == "names-choose" ||
                arguments.front() == "names-sources" || arguments.front() == "names-select-source" ||
                arguments.front() == "names-update-source" || arguments.front() == "names-remove-source" ||
                arguments.front() == "names-add-source") {
                return parse_dictionary(arguments);
            }
            if (arguments.front() == "names-index" || arguments.front() == "names-status" ||
                arguments.front() == "names-recover") {
                return parse_names_command(arguments);
            }
            if (arguments.front() == "resources" || arguments.front() == "register-resource" ||
                arguments.front() == "select-resource" || arguments.front() == "relocate-resource" ||
                arguments.front() == "update-resources" || arguments.front() == "remove-resource") {
                return parse_sources_command(arguments);
            }
            if (arguments.front() == "catalog-objects") {
                return parse_catalog_command(arguments);
            }
            if (arguments.front() == "model-data" || arguments.front() == "scene-data") {
                return parse_catalog_command(arguments);
            }
            if (arguments.front() == "export-image") {
                return parse_export_command(arguments);
            }
            if (arguments.front() == "catalog-refresh" || arguments.front() == "catalog-query" ||
                arguments.front() == "catalog-text" || arguments.front() == "record-data" ||
                arguments.front() == "material-data") {
                return parse_catalog_command(arguments);
            }
            if (arguments.front() == "probe-source") {
                return parse_sources_command(arguments);
            }
            if (arguments.front() == "inspect-source" || arguments.front() == "localize") {
                return parse_sources_command(arguments);
            }
            if (arguments.size() != 1) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.commands.expected_one_command_use_help_for_usage")};
            }
            const auto argument = arguments.front();
            if (argument == "--help" || argument == "-h" || argument == "help") {
                return CommandLine{Command::help, {}};
            }
            if (argument == "--version" || argument == "-v") {
                return CommandLine{Command::version, {}};
            }
            if (argument == "providers") {
                return CommandLine{Command::providers, {}};
            }
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.commands.unknown_command", {std::string(argument)})};
        }
    } // namespace

    CommandLine parse_arguments(std::span<const std::string_view> arguments) {
        std::vector<std::string_view> command;
        std::filesystem::path data_root;
        for (std::size_t index = 0; index < arguments.size(); ++index) {
            if (arguments[index] != "--data-root") {
                command.push_back(arguments[index]);
                continue;
            }
            if (!data_root.empty() || index + 1 == arguments.size() || arguments[index + 1].empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.commands.data_root_requires_one_nonempty_directory_and_may_appear_once")};
            }
            std::filesystem::path read_1;
            if (diagnostics::Failure read_1_input_failure;
                !io::decode_path(arguments[++index], read_1, read_1_input_failure)) {
                return invalid_arguments(read_1_input_failure);
            }
            data_root = std::move(read_1);
        }
        auto result = parse_command(command);
        if (result.command == Command::invalid) {
            return result;
        }
        result.data_root = std::move(data_root);
        return result;
    }

} // namespace qcodex::cli

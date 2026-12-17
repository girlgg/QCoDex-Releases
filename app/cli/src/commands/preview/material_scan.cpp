#include <qcodex/localization/message.hpp>
#include "commands/preview/material_scan.hpp"
#include <qcodex/io/path.hpp>
#include <charconv>

namespace qcodex::cli {
    CommandLine parse_material_scan(std::span<const std::string_view> args) {
        CommandLine result{Command::material_scan, {}};
        auto &scan = result.material_scan();
        bool scope_seen = false, parallelism_seen = false;
        for (std::size_t n = 1; n < args.size(); ++n) {
            const auto key = args[n];
            if (key == "--validate-programs" && !scan.validate_programs) {
                scan.validate_programs = true;
                continue;
            }
            if (key == "--resume" && !scan.resume) {
                scan.resume = true;
                continue;
            }

            if (n + 1 >= args.size() || args[n + 1].empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.material-scan.material_scan_options_require_values")};
            }
            const auto value = args[++n];
            if (key == "--source" && result.location.empty()) {
                std::filesystem::path read_1;
                if (diagnostics::Failure read_1_input_failure; !io::decode_path(value, read_1, read_1_input_failure)) {
                    return invalid_arguments(read_1_input_failure);
                }
                result.location = std::move(read_1);
            } else if (key == "--source-id" && scan.source_id.empty()) {
                scan.source_id = value;
            } else if (key == "--resource" && result.resource_id.empty()) {
                result.resource_id = value;
            } else if (key == "--output-dir" && scan.output_directory.empty()) {
                std::filesystem::path read_2;
                if (diagnostics::Failure read_2_input_failure; !io::decode_path(value, read_2, read_2_input_failure)) {
                    return invalid_arguments(read_2_input_failure);
                }
                scan.output_directory = std::move(read_2);
            } else if (key == "--scope" && !scope_seen &&
                (value == "materials" || value == "maps" || value == "characters" || value == "weapons" ||
                    value == "models")) {
                scan.scope = value;
                scope_seen = true;
            } else if (key == "--compare" && scan.compare_directory.empty()) {
                std::filesystem::path read_3;
                if (diagnostics::Failure read_3_input_failure; !io::decode_path(value, read_3, read_3_input_failure)) {
                    return invalid_arguments(read_3_input_failure);
                }
                scan.compare_directory = std::move(read_3);
            } else if (key == "--asset") {
                scan.assets.emplace_back(value);
            } else if (key == "--preview-asset") {
                scan.preview_assets.emplace_back(value);
            } else if (key == "--document") {
                std::filesystem::path read_4;
                if (diagnostics::Failure read_4_input_failure; !io::decode_path(value, read_4, read_4_input_failure)) {
                    return invalid_arguments(read_4_input_failure);
                }
                scan.documents.push_back(std::move(read_4));
            } else if (key == "--lod" && !scan.preview_lod) {
                std::uint32_t lod = 0;
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), lod);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.material-scan.lod_requires_an_unsigned_32_bit_integer")};
                }
                scan.preview_lod = lod;
            } else if (key == "--asset-list" && scan.asset_list.empty()) {
                std::filesystem::path read_5;
                if (diagnostics::Failure read_5_input_failure; !io::decode_path(value, read_5, read_5_input_failure)) {
                    return invalid_arguments(read_5_input_failure);
                }
                scan.asset_list = std::move(read_5);
            } else if (key == "--source-parallelism" && !parallelism_seen) {
                std::uint32_t count = 0;
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), count);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || !count || count > 32) {
                    return CommandLine{Command::invalid, "Source parallelism must be between 1 and 32"};
                }
                scan.source_parallelism = count;
                parallelism_seen = true;
            } else if (key == "--limit" && !scan.limit) {
                std::uint64_t count = 0;
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), count);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.material-scan.limit_requires_an_unsigned_integer")};
                }
                scan.limit = count;
            } else {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.material-scan.unknown_or_repeated_material_scan_option")};
            }
        }
        if ((!scan.source_id.empty() || parallelism_seen || scan.validate_programs) &&
            (scan.scope != "models" || !scan.preview_assets.empty() || !scan.documents.empty())) {
            return CommandLine{Command::invalid, "Source batch options require model census scope"};
        }
        if (scan.scope == "weapons" && scan.preview_lod.value_or(0) != 0) {
            return CommandLine{Command::invalid, "Weapon composition uses the default model LOD"};
        }
        if (scan.scope == "models" && scan.preview_assets.empty() && scan.preview_lod) {
            return CommandLine{Command::invalid, "Model census includes all declared LOD material slots"};
        }
        if (scan.documents.empty()) {
            if (result.location.empty() == result.resource_id.empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.material-scan.material_scan_requires_one_of_source_or_resource")};
            }
        } else if (!result.location.empty() || !result.resource_id.empty() || !scan.assets.empty() ||
            !scan.asset_list.empty() || !scan.preview_assets.empty() || scan.preview_lod) {
            return CommandLine{Command::invalid,
                qcodex::localization::message(
                    "message.material-scan.saved_document_scan_is_offline_and_conflicts_with_game_or_native_source_options")};
        }
        if (scan.output_directory.empty()) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.material-scan.material_scan_requires_output_dir")};
        }
        if (!scan.asset_list.empty() && !scan.assets.empty()) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.material-scan.asset_list_conflicts_with_asset")};
        }
        if (!scan.preview_assets.empty() && (!scan.assets.empty() || !scan.asset_list.empty())) {
            return CommandLine{Command::invalid,
                qcodex::localization::message(
                    "message.material-scan.preview_asset_conflicts_with_catalog_asset_filters")};
        }
        if (scan.scope != "materials" &&
            ((!scan.assets.empty() && scan.scope != "models") || !scan.asset_list.empty() || !scan.documents.empty())) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.material-scan.scope_conflicts_with_native_filters")};
        }
        if (scan.preview_lod && scan.preview_assets.empty() && scan.scope == "materials") {
            return CommandLine{
                Command::invalid, qcodex::localization::message("message.material-scan.lod_requires_preview_asset")};
        }
        return result;
    }
} // namespace qcodex::cli

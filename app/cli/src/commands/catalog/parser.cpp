#include "commands/catalog/catalog.hpp"
#include "installation_options.hpp"
#include <qcodex/cli/commands.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <charconv>
#include <set>
#include "output.hpp"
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
#include <qcodex/preview/window_previewer.hpp>
#include <qcodex/io/error.hpp>
#include <sstream>
#include <ostream>
#include <vector>
#include <format>
#include <array>

namespace qcodex::cli {
    CommandLine parse_catalog_metadata(std::span<const std::string_view> args) {
        CommandLine result{args.front() == "catalog-status"                      ? Command::catalog_status
                : (args.front() == "lui-execute" || args.front() == "lui-build") ? Command::lui_execute
                : args.front() == "lui-load"                                     ? Command::lui_load
                : args.front() == "asset-types"                                  ? Command::asset_types
                : args.front() == "sources"                                      ? Command::catalog_sources
                                                                                 : Command::asset,
            {}};
        result.lua_build = args.front() == "lui-build";
        const bool lua = result.command == Command::lui_load || result.command == Command::lui_execute;
        result.query.include_summary =
            result.command == Command::catalog_status || result.command == Command::asset_types;
        std::set<std::string_view> seen;
        for (std::size_t i = 1; i < args.size();) {
            const auto key = args[i++];
            if (key != "--init" && !seen.insert(key).second) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.catalog.repeated_catalog_metadata_option")};
            }
            if (i >= args.size() ||
                (args[i].empty() && !(key == "--text" && result.command == Command::catalog_sources))) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.catalog.catalog_metadata_options_require_values")};
            }
            const auto value = args[i++];
            bool installation_option;
            if (diagnostics::Failure option_failure;
                !assign_installation(result, key, value, installation_option, option_failure)) {
                return invalid_arguments(option_failure);
            }
            if (installation_option) {
            } else if (key == "--asset" && (result.command == Command::asset || lua)) {
                result.asset_id = value;
            } else if (key == "--module" && lua) {
                result.lua_module = value;
            } else if (key == "--flags" && result.lua_build) {
                result.lua_flags = value;
            } else if (key == "--factory" && result.lua_build) {
                result.lua_factory = value;
            } else if (key == "--controller" && result.lua_build) {
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result.lua_controller);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() ||
                    result.lua_controller < 0) {
                    return CommandLine{Command::invalid, "Expected a non-negative controller index"};
                }
            } else if (key == "--init" && result.command == Command::lui_execute) {
                result.lua_initialization.emplace_back(value);
            } else if (key == "--frontend" && result.command == Command::lui_execute) {
                if (value != "true" && value != "false") {
                    return CommandLine{Command::invalid, "--frontend requires true or false"};
                }
                result.lua_frontend = value == "true";
            } else if (key == "--text" && result.command == Command::catalog_sources) {
                result.object_query.text = value;
            } else if (key == "--limit" && result.command == Command::catalog_sources) {
                std::uint32_t limit = 0;
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), limit);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || !limit || limit > 500) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.catalog.source_limit_must_be_between_1_and_500")};
                }
                result.object_query.limit = limit;
            } else {
                return CommandLine{
                    Command::invalid, qcodex::localization::message("message.catalog.unknown_catalog_metadata_option")};
            }
        }
        if (result.location.empty() == result.resource_id.empty()) {
            return CommandLine{Command::invalid,
                qcodex::localization::message(
                    "message.catalog.catalog_metadata_requires_exactly_one_of_source_or_resource")};
        }
        if (lua && result.asset_id.empty() == result.lua_module.empty()) {
            return CommandLine{Command::invalid, "LuaFile requires exactly one of --asset or --module"};
        }
        if (result.command == Command::asset && result.asset_id.empty()) {
            return CommandLine{
                Command::invalid, qcodex::localization::message("message.catalog.asset_requires_asset_id")};
        }
        return result;
    }
} // namespace qcodex::cli

namespace qcodex::cli {
    CommandLine parse_catalog_command(std::span<const std::string_view> arguments) {
        if (arguments.front() == "catalog-compact") {
            CommandLine result{Command::catalog_compact, {}};
            if (arguments.size() == 3 && !arguments[2].empty()) {
                bool assigned;
                if (diagnostics::Failure assigned_input_failure;
                    !assign_installation(result, arguments[1], arguments[2], assigned, assigned_input_failure)) {
                    return invalid_arguments(assigned_input_failure);
                }

                if (assigned) {
                    return result;
                }
            }
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.commands.usage_qcodex_catalog_compact_source_path_resource_id")};
        }
        if (arguments.front() == "catalog-objects") {
            CommandLine result{Command::catalog_objects, {}};
            bool limit_seen = false;
            auto &q = result.object_query;
            for (std::size_t n = 1; n < arguments.size(); n += 2) {
                if (n + 1 >= arguments.size() || arguments[n + 1].empty()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.commands.object_query_options_require_nonempty_values")};
                }
                const auto key = arguments[n];
                const auto value = arguments[n + 1];
                bool installation_option;
                if (diagnostics::Failure option_failure;
                    !assign_installation(result, key, value, installation_option, option_failure)) {
                    return invalid_arguments(option_failure);
                }
                if (installation_option) {
                } else if (key == "--source-id" && q.source_id.empty()) {
                    q.source_id = value;
                } else if (key == "--search" && q.text.empty()) {
                    q.text = value;
                } else if (key == "--format" && q.format.empty()) {
                    q.format = value;
                } else if (key == "--cursor" && !q.cursor) {
                    q.cursor = std::string(value);
                } else if (key == "--limit" && !limit_seen) {
                    std::uint32_t limit = 0;
                    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), limit);
                    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || !limit ||
                        limit > 1000) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message(
                                "message.commands.object_query_limit_must_be_between_1_and_1000")};
                    }
                    q.limit = limit;
                    limit_seen = true;
                } else {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.commands.unknown_or_repeated_object_query_option")};
                }
            }
            if (!has_installation(result)) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.commands.catalog_objects_requires_source_or_resource")};
            }
            return result;
        }
        if (arguments.front() == "model-data" || arguments.front() == "scene-data") {
            CommandLine result{arguments.front() == "model-data" ? Command::model_data : Command::scene_data, {}};
            bool lod_seen = false;
            for (std::size_t n = 1; n < arguments.size();) {
                const auto key = arguments[n++];
                if (key == "--materials") {
                    if (result.materials) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message("message.commands.repeated_materials_option")};
                    }
                    result.materials = true;
                    continue;
                }
                if (key == "--shaders") {
                    if (result.shaders) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message("message.commands.repeated_shaders_option")};
                    }
                    result.shaders = true;
                    continue;
                }
                if (key == "--images") {
                    if (result.images) {
                        return CommandLine{
                            Command::invalid, qcodex::localization::message("message.commands.repeated_images_option")};
                    }
                    result.images = true;
                    continue;
                }
                if (key == "--all-images") {
                    if (result.all_images) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message("message.commands.repeated_all_images_option")};
                    }
                    result.all_images = true;
                    continue;
                }

                if (n >= arguments.size() || arguments[n].empty()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.commands.model_options_require_nonempty_values")};
                }
                const auto value = arguments[n++];
                bool installation_option;
                if (diagnostics::Failure option_failure;
                    !assign_installation(result, key, value, installation_option, option_failure)) {
                    return invalid_arguments(option_failure);
                }
                if (installation_option) {
                } else if (key == "--asset" && result.asset_id.empty()) {
                    result.asset_id = value;
                } else if (key == "--mip" && !result.mip) {
                    std::uint32_t mip = 0;
                    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), mip);
                    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || mip > 31) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message("message.commands.preview_mip_must_be_0_31")};
                    }
                    result.mip = mip;
                } else if (key == "--dependency-asset" && result.command == Command::model_data) {
                    result.dependency_assets.emplace_back(value);
                } else if (key == "--lod" && !lod_seen && result.command == Command::model_data) {
                    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result.lod);
                    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message("message.commands.model_lod_must_be_an_unsigned_integer")};
                    }
                    lod_seen = true;
                } else {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.commands.unknown_or_repeated_model_option")};
                }
            }
            if (!has_installation(result) || result.asset_id.empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.commands.model_data_scene_data_requires_source_or_resource_and_asset")};
            }
            if ((result.all_images || result.mip) && !result.images) {
                return CommandLine{
                    Command::invalid, qcodex::localization::message("message.commands.all_images_mip_requires_images")};
            }
            if ((result.shaders || result.images) && !result.materials) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.commands.model_data_scene_data_shaders_images_requires_materials")};
            }
            return result;
        }
        if (arguments.front() == "catalog-refresh" || arguments.front() == "catalog-query" ||
            arguments.front() == "catalog-text" || arguments.front() == "record-data" ||
            arguments.front() == "material-data") {
            CommandLine result{arguments.front() == "catalog-refresh" ? Command::catalog_refresh
                    : arguments.front() == "catalog-query"            ? Command::catalog_query
                    : arguments.front() == "material-data"            ? Command::material_data
                    : arguments.front() == "record-data"              ? Command::record_data
                                                                      : Command::catalog_text,
                {}};
            result.query.include_summary = result.command == Command::catalog_query;
            bool limit_seen = false, name_domain = false, name_key = false, name_bits = false;
            for (std::size_t n = 1; n < arguments.size();) {
                if (arguments[n] == "--count-only" && result.command == Command::catalog_query) {
                    if (result.query.count_only) {
                        return CommandLine{Command::invalid, "Repeated --count-only option"};
                    }
                    result.query.count_only = true;
                    ++n;
                    continue;
                }
                if (arguments[n] == "--hide-empty-assemblies" && result.command == Command::catalog_query &&
                    !result.query.hide_empty_assemblies) {
                    result.query.hide_empty_assemblies = true;
                    ++n;
                    continue;
                }
                if (arguments[n] == "--assembly-only" &&
                    (result.command == Command::catalog_refresh || result.command == Command::catalog_query)) {
                    if (result.assembly_only) {
                        return CommandLine{Command::invalid, "Repeated --assembly-only option"};
                    }
                    result.assembly_only = true;
                    ++n;
                    continue;
                }
                if (arguments[n] == "--definitions" && result.command == Command::catalog_refresh) {
                    if (result.refresh_definitions) {
                        return CommandLine{Command::invalid, "Repeated --definitions option"};
                    }
                    result.refresh_definitions = true;
                    ++n;
                    continue;
                }
                if (arguments[n] == "--force" && result.command == Command::catalog_refresh) {
                    if (result.force_refresh) {
                        return CommandLine{
                            Command::invalid, qcodex::localization::message("message.commands.repeated_force_option")};
                    }
                    result.force_refresh = true;
                    ++n;
                    continue;
                }
                const auto key = arguments[n++];
                if (key == "--implementation" && result.command == Command::material_data && !result.implementation) {
                    result.implementation = true;
                    continue;
                }
                if (key == "--shaders" && result.command == Command::material_data) {
                    if (result.shaders) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message("message.commands.repeated_shaders_option")};
                    }
                    result.shaders = true;
                    continue;
                }
                if (key == "--images" && result.command == Command::material_data) {
                    if (result.images) {
                        return CommandLine{
                            Command::invalid, qcodex::localization::message("message.commands.repeated_images_option")};
                    }
                    result.images = true;
                    continue;
                }
                if (key == "--all-images" && result.command == Command::material_data) {
                    if (result.all_images) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message("message.commands.repeated_all_images_option")};
                    }
                    result.all_images = true;
                    continue;
                }

                if (n >= arguments.size() || arguments[n].empty()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.commands.catalog_options_require_a_nonempty_value")};
                }
                const auto value = arguments[n++];
                bool installation_option;
                if (diagnostics::Failure option_failure;
                    !assign_installation(result, key, value, installation_option, option_failure)) {
                    return invalid_arguments(option_failure);
                }
                if (installation_option) {
                } else if (key == "--file" && result.command == Command::catalog_refresh) {
                    std::filesystem::path read_15;
                    if (diagnostics::Failure read_15_input_failure;
                        !io::decode_path(value, read_15, read_15_input_failure)) {
                        return invalid_arguments(read_15_input_failure);
                    }
                    result.sources.push_back(std::move(read_15));
                } else if (key == "--search" && result.command == Command::catalog_query && result.query.text.empty()) {
                    result.query.text = value;
                } else if (key == "--source-id" && result.command == Command::catalog_query &&
                    result.query.source_id.empty()) {
                    result.query.source_id = value;
                } else if (key == "--unit" && result.command == Command::catalog_query && !result.query.unit_key) {
                    result.query.unit_key = std::string(value);
                } else if (key == "--type" && result.command == Command::catalog_query) {
                    result.query.type_ids.emplace_back(value);
                } else if (key == "--cursor" && result.command == Command::catalog_query && !result.query.cursor) {
                    result.query.cursor = std::string(value);
                } else if (key == "--name-domain" && result.command == Command::catalog_query && !name_domain) {
                    if (!result.query.name_key) {
                        result.query.name_key.emplace();
                    }
                    result.query.name_key->domain = value;
                    name_domain = true;
                } else if (key == "--name-key" && result.command == Command::catalog_query && !name_key) {
                    if (!result.query.name_key) {
                        result.query.name_key.emplace();
                    }
                    result.query.name_key->key = value;
                    name_key = true;
                } else if (key == "--name-bits" && result.command == Command::catalog_query && !name_bits) {
                    std::uint16_t bits = 0;
                    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), bits);
                    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || !bits) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message("message.commands.invalid_name_key_bit_width")};
                    }
                    if (!result.query.name_key) {
                        result.query.name_key.emplace();
                    }
                    result.query.name_key->bit_width = bits;
                    name_bits = true;
                } else if (key == "--page" && result.command == Command::catalog_query && !result.catalog_page) {
                    std::uint32_t number = 0;
                    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
                    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || !number) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message("message.commands.page_must_be_a_positive_integer")};
                    }
                    result.catalog_page = number;
                } else if (key == "--generation" && result.command == Command::catalog_query &&
                    !result.catalog_generation) {
                    std::uint64_t generation = 0;
                    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), generation);
                    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message("message.commands.invalid_catalog_generation")};
                    }
                    result.catalog_generation = generation;
                } else if (key == "--limit" && result.command == Command::catalog_query && !limit_seen) {
                    std::uint32_t limit = 0;
                    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), limit);
                    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || !limit ||
                        limit > 500) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message("message.commands.catalog_limit_must_be_between_1_and_500")};
                    }
                    result.query.limit = limit;
                    limit_seen = true;
                } else if (key == "--mip" && result.command == Command::material_data && !result.mip) {
                    std::uint32_t mip = 0;
                    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), mip);
                    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || mip > 31) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message("message.commands.preview_mip_must_be_0_31")};
                    }
                    result.mip = mip;
                } else if (key == "--asset" &&
                    (result.command == Command::catalog_text || result.command == Command::record_data ||
                        result.command == Command::material_data) &&
                    result.asset_id.empty()) {
                    result.asset_id = value;
                } else {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.commands.unknown_or_repeated_catalog_option")};
                }
            }
            if (!has_installation(result) ||
                ((result.command == Command::catalog_text || result.command == Command::record_data ||
                     result.command == Command::material_data) &&
                    result.asset_id.empty())) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.commands.catalog_commands_require_source_or_resource_content_reads_also_require_asset")};
            }
            if (result.assembly_only && result.refresh_definitions) {
                return CommandLine{Command::invalid, "--assembly-only cannot be combined with --definitions"};
            }
            if (result.command == Command::material_data && (result.all_images || result.mip) && !result.images &&
                !result.implementation) {
                return CommandLine{
                    Command::invalid, qcodex::localization::message("message.commands.all_images_mip_requires_images")};
            }

            if ((name_domain || name_key || name_bits) && !(name_domain && name_key && name_bits)) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.commands.exact_name_lookup_requires_name_domain_name_key_and_name_bits")};
            }
            if (result.query.hide_empty_assemblies && !result.assembly_only) {
                return CommandLine{Command::invalid, "--hide-empty-assemblies requires --assembly-only"};
            }
            if (result.assembly_only && result.query.cursor) {
                return CommandLine{Command::invalid, "Use --page for assembly browsing"};
            }
            if ((!result.assembly_only && result.catalog_page && !result.catalog_generation) ||
                (!result.catalog_page && result.catalog_generation) || (result.catalog_page && result.query.cursor)) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.commands.page_location_requires_page_and_generation_without_cursor")};
            }
            return result;
        }
        diagnostics::fatal("Command routed to the wrong CLI parser");
    }

} // namespace qcodex::cli

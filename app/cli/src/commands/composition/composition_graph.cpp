#include <qcodex/cli/application.hpp>
#include <qcodex/application/composition.hpp>
#include <qcodex/composition/description.hpp>
#include "output.hpp"
#include <qcodex/localization/message.hpp>
#include "commands/composition/composition_graph.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <set>
#include <charconv>
#include <ostream>

namespace qcodex::cli::composition_output {
    struct ExportSummary {
        std::uint64_t assets = 0, exported = 0, failed = 0;
        std::string exporter = "builtin.model.cast", report_path;
        glz::raw_json report;
    };
    struct Slot {
        std::string slot, reference;
        std::optional<std::string> name, asset_id;
        std::string status;
        std::optional<composition::CompositionDiagnostic> diagnostic;
        std::optional<application::AssetReferenceDescription> asset;
        std::optional<asset::BoneTransform> placement;
        std::vector<std::uint32_t> bone_map;
        std::string role;
    };
    struct WriteOptions : serialization::JsonWriteOptions {
        std::uint8_t indentation_width = 2;
        constexpr WriteOptions() {
            prettify = true;
        }
    };
}
namespace qcodex::cli {
    CommandLine parse_composition_graph(std::span<const std::string_view> arguments) {
        CommandLine out{Command::compose, {}};
        std::set<std::string_view> single;
        std::optional<std::filesystem::path> input;
        std::optional<std::string> blueprint;
        auto &request = out.graph().request;
        auto &model = out.graph().model;
        auto &formats = out.graph().formats;
        for (std::size_t i = 1; i < arguments.size();) {
            const auto key = arguments[i++];
            if (key != "--model-format" && key != "--attachment" && key != "--weapon-model" &&
                !single.insert(key).second) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.composition-graph.repeated_compose_option")};
            }
            if (key == "--live") {
                out.graph().live = true;
                continue;
            }
            if (key == "--assembly") {
                request.require_assembly = true;
                continue;
            }
            if (key == "--allow-reference-pose") {
                model.allow_reference_pose = true;
                continue;
            }
            if (key == "--no-textures") {
                model.textures = false;
                continue;
            }
            if (key == "--dual-wield") {
                request.dual_wield = true;
                continue;
            }
            if (i == arguments.size() || arguments[i].empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.composition-graph.compose_option_requires_a_nonempty_value")};
            }
            const auto value = arguments[i++];
            if (key == "--model-format") {
                if (std::ranges::find(formats, value) != formats.end()) {
                    return CommandLine{Command::invalid, "Duplicate assembly format"};
                }
                formats.emplace_back(value);
            } else if (key == "--lod-mode") {
                if (value == "highest") {
                    model.lod_mode = exporting::LodMode::highest;
                } else if (value == "one") {
                    model.lod_mode = exporting::LodMode::one;
                } else if (value == "all") {
                    model.lod_mode = exporting::LodMode::all;
                } else {
                    return CommandLine{Command::invalid, "Expected --lod-mode highest, one or all"};
                }
            } else if (key == "--lod") {
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), model.lod);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || model.lod > 31) {
                    return CommandLine{Command::invalid, "Expected --lod 0..31"};
                }
            } else if (key == "--resource") {
                out.resource_id = value;
            } else if (key == "--root") {
                request.root = value;
            } else if (key == "--operator") {
                request.operator_ref = value;
            } else if (key == "--skin") {
                request.skin = value;
            } else if (key == "--weapon") {
                request.weapon = value;
            } else if (key == "--weapon-model") {
                out.graph().weapon_models.emplace_back(value);
            } else if (key == "--customization-profile") {
                out.graph().customization_profile = value;
            } else if (key == "--viewhands") {
                out.graph().viewhands = value;
            } else if (key == "--head") {
                out.graph().character_head = value;
            } else if (key == "--body") {
                out.graph().character_body = value;
            } else if (key == "--attachment") {
                request.attachments.emplace_back(value);
            } else if (key == "--camo") {
                request.camo = value;
            } else if (key == "--blueprint-input") {
                std::filesystem::path read_1;
                if (diagnostics::Failure read_1_input_failure; !io::decode_path(value, read_1, read_1_input_failure)) {
                    return invalid_arguments(read_1_input_failure);
                }
                input = std::move(read_1);
            } else if (key == "--blueprint") {
                blueprint = value;
            } else if (key == "--output") {
                std::filesystem::path read_2;
                if (diagnostics::Failure read_2_input_failure; !io::decode_path(value, read_2, read_2_input_failure)) {
                    return invalid_arguments(read_2_input_failure);
                }
                out.output = std::move(read_2);
            } else if (key == "--export-dir") {
                std::filesystem::path read_3;
                if (diagnostics::Failure read_3_input_failure; !io::decode_path(value, read_3, read_3_input_failure)) {
                    return invalid_arguments(read_3_input_failure);
                }
                out.graph().export_directory = std::move(read_3);
            } else {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.composition-graph.unknown_compose_option")};
            }
        }

        if (out.resource_id.empty() || request.root.empty()) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.composition-graph.compose_requires_resource_and_root")};
        }
        if (input && !blueprint) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.composition-graph.blueprint_input_requires_blueprint")};
        }
        if (blueprint) {
            request.blueprint = composition::BlueprintRequest{input.value_or(std::filesystem::path{}), *blueprint};
        }
        if (!request.require_assembly &&
            (!formats.empty() || single.contains("--lod-mode") || single.contains("--lod") ||
                model.allow_reference_pose)) {
            return CommandLine{Command::invalid, "Model formats, LOD and pose options require --assembly"};
        }
        if ((model.lod_mode == exporting::LodMode::one) != single.contains("--lod")) {
            return CommandLine{Command::invalid, "Use --lod-mode one and --lod together"};
        }
        if ((request.require_assembly || !model.textures) && out.graph().export_directory.empty()) {
            return CommandLine{Command::invalid, "Composition export options require --export-dir"};
        }
        request.resource_id = out.resource_id;
        return out;
    }
    static bool write_composition(std::ostream &output,
        const composition::GraphSnapshot &source,
        const std::optional<composition_output::ExportSummary> &exported,
        diagnostics::Failure &failure) {
        composition::CompositionDescription full;
        if (!composition::describe_composition(source, full, failure)) {
            return false;
        }
        std::vector<composition_output::Slot> nodes;
        for (const auto &row : full.nodes) {
            nodes.push_back({row.slot,
                row.reference,
                row.name,
                row.asset_id,
                row.status,
                row.diagnostic,
                row.asset,
                row.placement,
                row.bone_map,
                row.role});
        }
        return write_json<composition_output::WriteOptions{}>(output,
            glz::obj{"status",
                "ok",
                "root",
                source.root,
                "operator",
                source.operator_ref,
                "skin",
                source.skin,
                "counts",
                full.counts,
                "slots",
                nodes,
                "edges",
                source.edges.size(),
                "skin_variants",
                source.skin_list.size(),
                "blueprint",
                full.blueprint,
                "camo",
                full.camo,
                "dual_wield",
                full.dual_wield,
                "diagnostics",
                full.diagnostics,
                "roots",
                full.roots,
                "weapon_skeleton",
                full.weapon_skeleton,
                "character_skeleton",
                full.character_skeleton,
                "export",
                exported},
            failure);
    }
} // namespace qcodex::cli

namespace qcodex::cli {
    int run_composition_graph(std::ostream &errors,
        Services &services,
        const CommandLine &input,
        std::ostream &output,
        std::stop_token stop) {
        qcodex::application::CompositionResult composed_value;
        diagnostics::Failure composed_failure;
        const auto &arguments = input.graph();
        auto selection = arguments.request;
        if (!arguments.customization_profile.empty() || !arguments.viewhands.empty() ||
            !arguments.character_head.empty() || !arguments.character_body.empty() ||
            !arguments.weapon_models.empty()) {
            source::Registration registration;
            if (!services.resource_library.inspect(selection.resource_id, registration, composed_failure, stop)) {
                return report_failure(errors, composed_failure);
            }
            for (const auto &[id, target] :
                {std::pair{&arguments.customization_profile, &selection.character_customization.profile},
                    std::pair{&arguments.viewhands, &selection.character_customization.viewhands},
                    std::pair{&arguments.character_head, &selection.character_head},
                    std::pair{&arguments.character_body, &selection.character_body}}) {
                if (id->empty()) {
                    continue;
                }
                catalog::CatalogEntry entry;
                if (!services.catalog.asset(registration.installation, *id, entry, composed_failure, stop)) {
                    return report_failure(errors, composed_failure);
                }
                *target = std::move(entry.ref);
            }
            for (const auto &id : arguments.weapon_models) {
                catalog::CatalogEntry entry;
                if (!services.catalog.asset(registration.installation, id, entry, composed_failure, stop)) {
                    return report_failure(errors, composed_failure);
                }
                selection.weapon_models.push_back(std::move(entry.ref));
            }
        }
        const bool succeeded = application::compose_graph(services.resource_library,
            services.composition_graph,
            services.exports,
            selection,
            input.output,
            arguments.export_directory,
            arguments.model,
            arguments.formats,
            arguments.live,
            composed_value,
            composed_failure,
            stop);
        if (!succeeded) {
            write_error(output, composed_failure.code, composed_failure.message);
            return input.graph().export_directory.empty() ? 1 : 4;
        }
        const auto &value = composed_value;
        std::optional<composition_output::ExportSummary> exported;
        if (value.exported) {
            const auto &report = *value.exported;
            std::string result;
            if (diagnostics::Failure failure; !exporting::report_json(report, result, failure)) {
                return report_failure(errors, failure);
            }
            if (report.cancelled || !report.succeeded || report.failed || report.unsupported) {
                diagnostics::Failure failure;
                if (!write_json<composition_output::WriteOptions{}>(output,
                        glz::obj{"status",
                            "error",
                            "code",
                            report.cancelled ? "cancelled" : "blueprint_export_empty",
                            "message",
                            "Component asset export contains failed or unsupported items; see the full report",
                            "result",
                            glz::raw_json{std::move(result)}},
                        failure)) {
                    return report_failure(errors, failure);
                }
                return 4;
            }
            std::string path;
            if (diagnostics::Failure path_input_failure;
                !io::encode_path(report.report_path, path, path_input_failure)) {
                return report_failure(errors, path_input_failure);
            }
            exported = composition_output::ExportSummary{report.succeeded,
                report.succeeded,
                report.failed,
                arguments.formats.size() > 1 ? "multiple" : report.items.front().exporter_id.value_or(""),
                std::move(path),
                glz::raw_json{std::move(result)}};
        }
        if (diagnostics::Failure checked_failure;
            !write_composition(output, value.snapshot, exported, checked_failure)) {
            return report_failure(errors, checked_failure);
        }
        return 0;
    }
} // namespace qcodex::cli

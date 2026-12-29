#include <qcodex/application/composition.hpp>
#include <qcodex/application/export.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/localization/message.hpp>
#include <algorithm>
#include <map>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/composition/description.hpp>
namespace qcodex::application {
    bool compose_selection(const composition::ICompositionGraph &provider,
        const source::SourceContext &installation,
        const AssemblySelection &selection,
        composition::GraphSnapshot &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto &request = selection.request;
        composition::GraphSnapshot graph;
        if (!provider.compose(installation, request, graph, failure, stop)) {
            return false;
        }
        const auto contains = [&](const asset::AssetRef &ref) {
            return std::ranges::contains(graph.resolved_assets, ref);
        };
        if (!std::ranges::contains(graph.roots, selection.definition) || (request.skin && graph.skin != request.skin) ||
            (request.character_head && !contains(*request.character_head)) ||
            (request.character_body && !contains(*request.character_body)) ||
            !std::ranges::all_of(request.weapon_models, contains)) {
            failure = {"source_changed", "The assembly no longer matches the selected definition or parts"};
            return false;
        }
        const auto key = selection.definition.asset_id +
            (request.blueprint
                    ? "/weapon/" + request.blueprint->selection
                    : (request.character_kind == composition::CharacterKind::variant ? "/variant/" : "/standard/") +
                        request.skin.value_or(""));
        if (!crypto::sha256(std::as_bytes(std::span(key)), graph.selection_id.emplace(), failure, stop) ||
            !graph.verify(failure)) {
            return false;
        }
        graph.display_name = selection.name + "_" + graph.selection_id->substr(0, 8);
        output = std::move(graph);
        return true;
    }

    bool save_composition(const composition::GraphSnapshot &source,
        const std::filesystem::path &path,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto verify = [&](diagnostics::Failure &operation_failure) -> bool {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            return source.verify(operation_failure);
        };
        if (!path.empty()) {
            std::string bytes;
            if (!composition::encode_graph(source, bytes, operation_failure)) {
                return false;
            }
            if (!io::publish_new_atomically(
                    path, [&](const io::StreamWriter &write, diagnostics::Failure &stream_failure) -> bool {
                if (!write(std::as_bytes(std::span(bytes)), stream_failure)) {
                    return false;
                }
                return verify(stream_failure);
            }, operation_failure, stop)) {
                return false;
            }
        }
        return verify(operation_failure);
    }
    bool compose_graph(const sources::Library &library,
        const composition::ICompositionGraph &graph,
        const exporting::Service &exports,
        const composition::GraphRequest &request,
        const std::filesystem::path &output,
        const std::filesystem::path &export_directory,
        const exporting::ModelConfiguration &configuration,
        std::span<const std::string> formats,
        bool live,
        CompositionResult &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (live &&
            (!request.require_assembly || formats.empty() || std::ranges::any_of(formats, [](const auto &format) {
            return format != "blender" && format != "unreal";
        }))) {
            operation_failure = {"invalid_export", "--live requires --assembly and --model-format blender or unreal"};
            return false;
        }
        for (const auto &format : formats) {
            if (format != "cast" && format != "fbx" && format != "gltf" && format != "blender" && format != "unreal") {
                operation_failure = {"invalid_export", "Unsupported assembly format"};
                return false;
            }
        }
        source::Registration registration;
        if (!library.inspect(request.resource_id, registration, operation_failure, stop)) {
            return false;
        }
        qcodex::composition::GraphSnapshot snapshot;
        if (!graph.compose(registration.installation, request, snapshot, operation_failure, stop)) {
            return false;
        }

        if (!save_composition(snapshot, output, operation_failure, stop)) {
            return false;
        }

        CompositionResult result{std::move(snapshot), {}};
        if (!export_directory.empty()) {
            exporting::Request export_request;
            export_request.installation = registration.installation;
            if (request.require_assembly) {
                export_request.assembly = std::make_shared<const composition::GraphSnapshot>(result.snapshot);
                const auto add_target = [&](const std::string &format) {
                    auto &target = export_request.targets.emplace_back();
                    target.output = export_directory;
                    target.live = live;
                    if (!live && formats.size() > 1) {
                        target.output /= format;
                    }
                    target.selections.push_back({"qcodex.composition", "builtin.composition." + format, configuration});
                };
                if (formats.empty()) {
                    add_target("cast");
                }
                for (const auto &format : formats) {
                    add_target(format);
                }
            } else {
                export_request.targets.emplace_back().output = export_directory;
                std::map<std::string, asset::AssetRef> assets;
                for (const auto &node : result.snapshot.nodes) {
                    if (node.role != composition::GraphRole::geometry) {
                        continue;
                    }
                    if (node.status != composition::ComponentStatus::resolved || !node.asset_id) {
                        operation_failure = node.diagnostic
                            ? diagnostics::Failure{node.diagnostic->code, node.diagnostic->message}
                            : diagnostics::Failure{
                                  "incomplete_composition", "A required composition component is unresolved"};
                        return false;
                    }
                    const auto found =
                        std::ranges::find(result.snapshot.resolved_assets, *node.asset_id, &asset::AssetRef::asset_id);
                    if (found == result.snapshot.resolved_assets.end()) {
                        operation_failure = {
                            "invalid_composition", "A component has no complete frozen source reference"};
                        return false;
                    }
                    assets.emplace(*node.asset_id, *found);
                }
                if (assets.empty()) {
                    operation_failure = diagnostics::Failure{"blueprint_export_empty",
                        localization::message(
                            "message.graph.the_composition_resolved_no_exportable_assets_no_geometry_output_was_produced")};
                    return false;
                }
                export_request.scope.kind = exporting::ScopeKind::references;
                for (const auto &[id, ref] : assets) {
                    export_request.scope.references.push_back(ref);
                }
                exporting::Inspection inspection;
                if (!exports.inspect(
                        export_request.installation, export_request.scope, inspection, operation_failure, stop)) {
                    return false;
                }
                for (const auto &group : inspection.groups) {
                    if (group.binding.input_contract != "qcodex.model") {
                        continue;
                    }
                    exporting::Options options;
                    if (!exports.default_settings(group.binding.default_exporter, options, operation_failure)) {
                        return false;
                    }
                    const auto *defaults = options.find<exporting::ModelConfiguration>();
                    if (!defaults) {
                        operation_failure = {"invalid_export", "The model exporter has no model configuration"};
                        return false;
                    }
                    auto model = *defaults;
                    model.textures = configuration.textures;
                    model.allow_reference_pose = group.binding.default_exporter != "builtin.model.cast";
                    export_request.targets.front().selections.push_back(
                        {group.binding.id, group.binding.default_exporter, std::move(model)});
                }
            }
            if (!result.snapshot.verify(operation_failure)) {
                return false;
            }

            qcodex::application::ExportResult executed_input_value;
            if (!execute_export(exports, export_request, executed_input_value, operation_failure, stop)) {
                return false;
            }
            auto executed = std::move(executed_input_value);
            result.exported = std::move(executed.report);
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::application

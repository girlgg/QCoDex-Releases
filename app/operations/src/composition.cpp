#include <qcodex/application/composition.hpp>
#include <qcodex/application/export.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/localization/message.hpp>
#include <map>
#include <qcodex/serialization/json.hpp>
template<> struct glz::meta<qcodex::application::CompositionDescription> {
    using T = qcodex::application::CompositionDescription;
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "schema_version",
        &T::schema_version,
        "resource_id",
        &T::resource_id,
        "root",
        &T::root,
        "operator",
        &T::operator_ref,
        "skin",
        &T::skin,
        "nodes",
        &T::nodes,
        "edges",
        &T::edges,
        "skin_list",
        &T::skin_list,
        "blueprint",
        &T::blueprint,
        "camo",
        &T::camo,
        "dual_wield",
        &T::dual_wield,
        "counts",
        &T::counts,
        "diagnostics",
        &T::diagnostics,
        "roots",
        &T::roots,
        "weapon_skeleton",
        &T::weapon_skeleton,
        "character_skeleton",
        &T::character_skeleton);
};
namespace qcodex::application {
    namespace {
        using namespace composition;
        const char *slot(GraphSlot value) {
            switch (value) {
            case GraphSlot::head:
                return "head";
            case GraphSlot::head_frontend:
                return "head_frontend";
            case GraphSlot::body:
                return "body";
            case GraphSlot::body_frontend:
                return "body_frontend";
            case GraphSlot::viewhands:
                return "viewhands";
            case GraphSlot::viewlegs:
                return "viewlegs";
            case GraphSlot::weapon_left:
                return "weapon_left";
            case GraphSlot::weapon_right:
                return "weapon_right";
            case GraphSlot::attachment:
                return "attachment";
            case GraphSlot::camo:
                return "camo";
            case GraphSlot::auxiliary:
                return "auxiliary";
            }
            return "";
        }
        const char *status(ComponentStatus value) {
            switch (value) {
            case ComponentStatus::resolved:
                return "resolved";
            case ComponentStatus::unresolved:
                return "unresolved";
            case ComponentStatus::missing_cdn:
                return "missing_cdn";
            case ComponentStatus::missing_definition:
                return "missing_definition";
            case ComponentStatus::unsupported:
                return "unsupported";
            }
            return "unresolved";
        }
        std::optional<CompositionDiagnostic> diagnostic(const std::optional<asset::DataDiagnostic> &value) {
            if (!value) {
                return std::nullopt;
            }
            return CompositionDiagnostic{value->code, localization::render(value->message, "en")};
        }
        std::vector<CompositionDiagnostic> diagnostics(const std::vector<asset::DataDiagnostic> &values) {
            std::vector<CompositionDiagnostic> result;
            for (const auto &value : values) {
                result.push_back({value.code, localization::render(value.message, "en")});
            }
            return result;
        }
        CompositionBlocked blocked(const BlockedState &value) {
            return {"blocked", localization::render(value.reason, "en"), localization::render(value.recovery, "en")};
        }
        bool full(const GraphSnapshot &source, CompositionDescription &output, diagnostics::Failure &failure) {
            CompositionDescription result;
            result.schema_version = source.schema_version;
            result.resource_id = source.resource_id;
            result.root = source.root;
            result.operator_ref = source.operator_ref;
            result.skin = source.skin;
            for (const auto &value : source.nodes) {
                result.nodes.push_back({value.id,
                    slot(value.slot),
                    value.reference,
                    value.name,
                    value.asset_id,
                    value.logical_key,
                    status(value.status),
                    diagnostic(value.diagnostic),
                    value.provenance});
                result.nodes.back().placement = value.placement;
                result.nodes.back().bone_map = value.bone_map;
                result.nodes.back().role = value.role == GraphRole::skeleton_anchor ? "skeleton_anchor"
                    : value.role == GraphRole::definition                           ? "definition"
                                                                                    : "geometry";
                if (value.asset_id) {
                    const auto found =
                        std::ranges::find(source.resolved_assets, *value.asset_id, &asset::AssetRef::asset_id);
                    if (found == source.resolved_assets.end()) {
                        failure = {"invalid_composition", "A component has no complete frozen source reference"};
                        return false;
                    }
                    AssetReferenceDescription ref;
                    if (!describe_asset_reference(*found, ref, failure)) {
                        return false;
                    }
                    result.nodes.back().asset = std::move(ref);
                }
            }
            for (const auto &edge : source.edges) {
                result.edges.push_back({edge.from,
                    edge.to,
                    edge.kind == EdgeKind::bone_remap  ? "bone_remap"
                        : edge.kind == EdgeKind::mount ? "mount"
                                                       : "hand",
                    edge.tag_hash});
            }
            for (const auto &skin : source.skin_list) {
                CompositionSkin record{skin.identity, skin.name, skin.array_index};
                for (const auto &value : skin.components) {
                    record.components.push_back({slot(value.slot),
                        value.reference,
                        value.name,
                        status(value.status),
                        diagnostic(value.diagnostic)});
                }
                result.skin_list.push_back(std::move(record));
            }
            if (source.blueprint) {
                result.blueprint = std::visit([](const auto &state) -> CompositionBlueprint {
                    using T = std::decay_t<decltype(state)>;
                    if constexpr (std::is_same_v<T, BlockedState>) {
                        return blocked(state);
                    } else {
                        return CompositionProven{
                            "proven", state.imported, state.resolved, diagnostics(state.diagnostics), state.provenance};
                    }
                }, *source.blueprint);
            }
            result.camo = blocked(source.camo);
            result.dual_wield = blocked(source.dual_wield);
            result.counts = source.counts;
            result.diagnostics = diagnostics(source.diagnostics);
            result.weapon_skeleton = source.weapon_skeleton;
            result.character_skeleton = source.character_skeleton;
            for (const auto &ref : source.roots) {
                AssetReferenceDescription record;
                if (!describe_asset_reference(ref, record, failure)) {
                    return false;
                }
                result.roots.push_back(std::move(record));
            }

            output = std::move(result);
            return true;
        }
        struct WriteOptions : serialization::JsonWriteOptions {
            std::uint8_t indentation_width = 2;
            constexpr WriteOptions() {
                prettify = true;
            }
        };
    } // namespace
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
            CompositionDescription description;
            if (!full(source, description, operation_failure)) {
                return false;
            }
            std::string bytes;
            if (const auto error = glz::write<WriteOptions{}>(description, bytes); error) {
                operation_failure = {"invalid_output", glz::format_error(error, bytes)};
                return false;
            }
            if (const auto error = glz::validate_json(bytes); error) {
                operation_failure = {"invalid_output", glz::format_error(error, bytes)};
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
    bool describe_composition(
        const composition::GraphSnapshot &source, CompositionDescription &output, diagnostics::Failure &failure) {
        if (!source.verify(failure)) {
            return false;
        }
        return full(source, output, failure);
    }
    bool compose_graph(const sources::Library &library,
        const composition::ICompositionGraph &graph,
        const exporting::Service &exports,
        const composition::GraphRequest &request,
        const std::filesystem::path &output,
        const std::filesystem::path &export_directory,
        CompositionResult &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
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
                    operation_failure = {"invalid_composition", "A component has no complete frozen source reference"};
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
            exporting::Request export_request;
            export_request.installation = registration.installation;
            export_request.output = export_directory;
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
                // 拼装输出使用图中的参考放置，受限网格以已核验的参考几何写出。
                auto model = *defaults;
                model.allow_reference_pose = true;
                export_request.selections.push_back(
                    {group.binding.id, group.binding.default_exporter, std::move(model)});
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

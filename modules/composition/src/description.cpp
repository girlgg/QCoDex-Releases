#include <qcodex/composition/description.hpp>
#include <qcodex/serialization/json.hpp>
#include <algorithm>
template<> struct glz::meta<qcodex::composition::CompositionDescription> {
    using T = qcodex::composition::CompositionDescription;
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "schema_version",
        &T::schema_version,
        "resource_id",
        &T::resource_id,
        "root",
        &T::root,
        "selection_id",
        &T::selection_id,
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
namespace qcodex::composition {
    namespace {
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
            result.selection_id = source.selection_id;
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
    bool describe_composition(
        const composition::GraphSnapshot &source, CompositionDescription &output, diagnostics::Failure &failure) {
        if (!source.verify(failure)) {
            return false;
        }
        return full(source, output, failure);
    }
    bool encode_graph(const GraphSnapshot &source, std::string &output, diagnostics::Failure &failure) {
        CompositionDescription description;
        if (!describe_composition(source, description, failure)) {
            return false;
        }
        std::string bytes;
        if (const auto error = glz::write<WriteOptions{}>(description, bytes); error) {
            failure = {"invalid_output", glz::format_error(error, bytes)};
            return false;
        }
        if (const auto error = glz::validate_json(bytes); error) {
            failure = {"invalid_output", glz::format_error(error, bytes)};
            return false;
        }
        output = std::move(bytes);
        return true;
    }
}

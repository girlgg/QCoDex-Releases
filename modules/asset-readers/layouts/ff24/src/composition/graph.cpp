#include <qcodex/cache/contracts.hpp>
#include <qcodex/localization/message.hpp>
// 仅为明确请求的完整角色拼装读取原生骨架，检查图保留原始成员关系。
#include "roster.hpp"
#include "../formats/ff24.hpp"
#include <qcodex/asset_readers/ff24/composition.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <format>
#include <charconv>
namespace qcodex::asset_readers::ff24 {
    namespace {
        using namespace composition;
        diagnostics::Failure invalid(localization::Text message) {
            return diagnostics::Failure{"invalid_selection", message};
        }
        bool slot(CharacterSlot value, GraphSlot &operation_output, diagnostics::Failure &operation_failure) {
            switch (value) {
            case CharacterSlot::head: {
                operation_output = GraphSlot::head;
                return true;
            }
            case CharacterSlot::head_frontend: {
                operation_output = GraphSlot::head_frontend;
                return true;
            }
            case CharacterSlot::body: {
                operation_output = GraphSlot::body;
                return true;
            }
            case CharacterSlot::body_frontend: {
                operation_output = GraphSlot::body_frontend;
                return true;
            }
            case CharacterSlot::viewhands: {
                operation_output = GraphSlot::viewhands;
                return true;
            }
            case CharacterSlot::viewlegs: {
                operation_output = GraphSlot::viewlegs;
                return true;
            }
            case CharacterSlot::auxiliary: {
                break;
            }
            }
            operation_failure = invalid(qcodex::localization::message("message.graph.unknown_character_part_slot"));
            return false;
        }
        /// @brief 保持节点原序，按提供方要求的身体、头部次序计算放置与骨映射。
        bool place_character(const catalog::Service &catalog,
            const source::SourceContext &installation,
            const CharacterSkin &skin,
            GraphSnapshot &out,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::array<asset::SourceSkeleton, 2> skeletons;
            std::array<const asset::SkeletonData *, 2> sources;
            std::array<GraphNode *, 2> nodes;
            const std::array slots{CharacterSlot::body, CharacterSlot::head};
            for (std::size_t i = 0; i < slots.size(); ++i) {
                const auto part = std::ranges::find(skin.components, slots[i], &CharacterComponent::slot);
                if (part == skin.components.end() || !part->asset) {
                    failure = part != skin.components.end() && part->diagnostic
                        ? diagnostics::Failure{part->diagnostic->code, part->diagnostic->message}
                        : diagnostics::Failure{"missing_dependency", "Missing native body or head reference"};
                    return false;
                }
                if (!catalog.skeleton(installation, *part->asset, skeletons[i], failure, stop)) {
                    return false;
                }
                sources[i] = &skeletons[i].skeleton;
                nodes[i] = &out.nodes[part - skin.components.begin()];
            }
            roster::CharacterMountPlan mounts;
            if (!roster::character_mounts(sources, mounts, failure, stop)) {
                return false;
            }
            if (!mounts.hierarchy_complete) {
                failure = mounts.diagnostics.empty()
                    ? diagnostics::Failure{"character_alignment_failed", "Native character hierarchy is incomplete"}
                    : diagnostics::Failure{mounts.diagnostics.front().code, mounts.diagnostics.front().message};
                return false;
            }
            for (std::size_t i = 0; i < nodes.size(); ++i) {
                nodes[i]->placement = mounts.references[i];
                nodes[i]->bone_map = std::move(mounts.bone_maps[i]);
                out.sources.push_back(std::move(static_cast<asset::SourceReceipt &>(skeletons[i])));
            }
            if (mounts.head_mount) {
                out.edges.push_back({nodes[1]->id, nodes[0]->id, EdgeKind::bone_remap, mounts.head_mount->anchor});
            }
            auto &rig = mounts.skeleton;
            out.character_skeleton = GraphSkeleton{
                rig.ordinary_bone_count, rig.root_count, std::move(rig.bones), std::move(rig.attachment_frames)};
            out.diagnostics.insert(out.diagnostics.end(), mounts.diagnostics.begin(), mounts.diagnostics.end());
            return true;
        }
        bool node(std::uint32_t id,
            const CharacterComponent &part,
            GraphNode &operation_output,
            diagnostics::Failure &operation_failure) {
            const auto reference = std::format("{:016x}", part.reference.value_or(0));
            GraphSlot read_1;
            if (!slot(part.slot, read_1, operation_failure)) {
                return false;
            }
            operation_output = GraphNode{id,
                std::move(read_1),
                reference,
                part.name,
                part.asset_id,
                reference,
                part.status,
                part.diagnostic,
                part.provenance};
            return true;
        }
        bool node(std::uint32_t id,
            const WeaponComponent &part,
            GraphNode &operation_output,
            diagnostics::Failure &operation_failure) {
            operation_output = GraphNode{id,
                part.slot == WeaponPartSlot::weapon_right ? GraphSlot::weapon_right : GraphSlot::attachment,
                part.reference,
                part.name,
                part.asset_id,
                part.reference,
                part.status,
                part.diagnostic,
                part.provenance};
            return true;
        }
        class CompositionGraph final : public ICompositionGraph {
        public:
            CompositionGraph(const catalog::Service &catalog, std::shared_ptr<cache::ICache> cpu_cache)
                : catalog(catalog), cpu_cache(std::move(cpu_cache)) {}
            bool supports(const source::FormatIdentity &identity) const {
                return identity == formats::format_descriptor().identity;
            }
            bool compose(const source::SourceContext &installation,
                const GraphRequest &request,
                GraphSnapshot &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) const override {
                if (!formats::validate_source_context(installation, operation_failure)) {
                    return false;
                }

                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (request.camo || request.dual_wield) {
                    operation_failure = diagnostics::Failure{"unsupported_selection",
                        qcodex::localization::message(
                            "FF24 camo and dual-wield selection require native configuration rules that are not yet verified")};
                    return false;
                }
                if (!request.weapon && !request.attachments.empty()) {
                    operation_failure = invalid("FF24 attachment choices require an explicit weapon root");
                    return false;
                }
                GraphSnapshot out;
                out.resource_id = request.resource_id;
                out.root = request.root;
                out.operator_ref = request.operator_ref;
                out.skin = request.skin;
                out.camo = {qcodex::localization::message(
                                "message.graph.the_original_program_did_not_enable_camo_material_composition"),
                    qcodex::localization::message("message.graph.original_material_bindings_preserved")};
                out.dual_wield = {qcodex::localization::message(
                                      "message.graph.the_original_program_did_not_enable_dual_wield_composition"),
                    qcodex::localization::message("message.graph.select_a_single_weapon_appearance_from_the_roster")};
                catalog::ReadSession view;
                if (!this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                if (request.operator_ref || request.skin || (request.require_assembly && !request.weapon)) {
                    std::optional<catalog::CatalogEntry> selected_root;
                    if (request.require_assembly && request.root.size() == 64) {
                        if (!view.asset(request.root, selected_root.emplace(), operation_failure)) {
                            return false;
                        }
                        if (selected_root->ref.type_id != "native:24:000000dd") {
                            operation_failure = invalid("FF24 character assembly requires an operator definition");
                            return false;
                        }
                    }
                    composition::Characters source_input_value;
                    if (!roster::characters(cpu_cache,
                            installation,
                            view,
                            request.root,
                            source_input_value,
                            operation_failure,
                            stop,
                            {},
                            selected_root ? &selected_root->ref : nullptr,
                            request.skin.value_or(""),
                            nullptr,
                            request.character_customization,
                            request.character_head ? &*request.character_head : nullptr,
                            request.character_body ? &*request.character_body : nullptr)) {
                        return false;
                    }
                    auto source = std::move(source_input_value);
                    if (source.customization.profile) {
                        out.roots.push_back(*source.customization.profile);
                    }
                    const auto character = std::ranges::find_if(source.characters, [&](const auto &value) {
                        return request.operator_ref ? value.identity == *request.operator_ref
                                                    : selected_root && value.asset == selected_root->ref;
                    });
                    if (character == source.characters.end()) {
                        operation_failure = invalid(qcodex::localization::message(
                            "message.graph.character_identity_is_not_declared_in_the_current_roster"));
                        return false;
                    }
                    const auto selected = request.skin ? request.skin : character->default_skin;
                    if (!selected) {
                        operation_failure =
                            invalid(qcodex::localization::message("message.graph.character_declares_no_default_skin"));
                        return false;
                    }
                    const auto skin = std::ranges::find(character->skins, *selected, &CharacterSkin::identity);
                    if (skin == character->skins.end()) {
                        operation_failure = invalid(qcodex::localization::message(
                            "message.graph.the_skin_does_not_belong_to_the_selected_character"));
                        return false;
                    }
                    out.roots.push_back(character->asset);
                    for (const auto &part : skin->components) {
                        qcodex::composition::GraphNode read_3_input_value;
                        if (!node(static_cast<std::uint32_t>(out.nodes.size()),
                                part,
                                read_3_input_value,
                                operation_failure)) {
                            return false;
                        }
                        auto read_3 = std::move(read_3_input_value);
                        out.nodes.push_back(std::move(read_3));
                    }
                    if (request.require_assembly) {
                        out.skin = skin->identity;
                        out.operator_ref = character->identity;
                        if (!place_character(catalog, installation, *skin, out, operation_failure, stop)) {
                            return false;
                        }
                    }
                    for (const auto &value : character->skins) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        SkinVariant variant;
                        variant.identity = value.identity;
                        variant.name = value.name;
                        variant.array_index = value.array_index;
                        for (const auto &part : value.components) {
                            qcodex::composition::GraphSlot read_2_input_value;
                            if (!slot(part.slot, read_2_input_value, operation_failure)) {
                                return false;
                            }
                            auto read_2 = std::move(read_2_input_value);
                            variant.components.push_back({std::move(read_2),
                                std::format("{:016x}", part.reference.value_or(0)),
                                part.name,
                                part.status,
                                part.diagnostic});
                        }
                        out.skin_list.push_back(std::move(variant));
                    }
                    out.sources.push_back(std::move(static_cast<asset::SourceReceipt &>(source)));
                }
                if (request.weapon) {
                    std::vector<catalog::CatalogEntry> roots;
                    if (!roster::entries(view,
                            61,
                            roots,
                            operation_failure,
                            stop,
                            catalog::NameKeyFilter{"native:24:asset", *request.weapon, 63})) {
                        return false;
                    }
                    if (roots.empty()) {
                        operation_failure = invalid("FF24 weapon root key is not registered");
                        return false;
                    }
                    std::vector<const catalog::CatalogEntry *> real_roots;
                    for (const auto &candidate : roots) {
                        catalog_detail::Occurrence occurrence;
                        if (!catalog_detail::occurrence(candidate.ref, occurrence, operation_failure)) {
                            return false;
                        }
                        if (!(occurrence.key >> 63)) {
                            real_roots.push_back(&candidate);
                        }
                    }
                    if (!request.root.empty()) {
                        std::vector<const catalog::CatalogEntry *> scoped;
                        for (const auto *candidate : real_roots) {
                            if (request.root == candidate->ref.asset_id || request.root == candidate->ref.source_id ||
                                request.root == candidate->source_name) {
                                scoped.push_back(candidate);
                            }
                        }
                        if (!scoped.empty()) {
                            real_roots = std::move(scoped);
                        }
                    }
                    if (real_roots.size() != 1) {
                        operation_failure = {real_roots.empty() ? "missing_weapon_root" : "ambiguous_weapon_root",
                            "FF24 weapon key requires exactly one real source; specify its asset or source identity as root"};
                        return false;
                    }
                    const auto *root = real_roots.front();
                    composition::Weapons source_input_value;
                    if (!roster::weapons(cpu_cache,
                            installation,
                            view,
                            source_input_value,
                            operation_failure,
                            stop,
                            {},
                            &root->ref,
                            nullptr,
                            request.weapon_models)) {
                        return false;
                    }
                    auto source = std::move(source_input_value);
                    const auto weapon = std::ranges::find(source.weapons, *request.weapon, &Weapon::family);
                    if (weapon == source.weapons.end()) {
                        operation_failure = invalid(qcodex::localization::message(
                            "message.graph.weapon_identity_is_not_declared_in_the_current_roster"));
                        return false;
                    }
                    out.roots.push_back(weapon->asset);
                    const WeaponAppearance *selected = nullptr;
                    if (request.blueprint) {
                        if (!request.blueprint->input.empty()) {
                            operation_failure = invalid(qcodex::localization::message(
                                "message.graph.iw_ff24_selections_come_directly_from_registered_ff_files"));
                            return false;
                        }
                        const auto found = std::ranges::find(
                            weapon->blueprints, request.blueprint->selection, &WeaponAppearance::selection);
                        if (found != weapon->blueprints.end()) {
                            selected = &*found;
                        }
                        if (!selected) {
                            const auto variant = std::ranges::find(
                                weapon->default_variants, request.blueprint->selection, &WeaponAppearance::selection);
                            if (variant != weapon->default_variants.end()) {
                                selected = &*variant;
                            }
                        }
                        if (!selected && weapon->default_appearance &&
                            weapon->default_appearance->selection == request.blueprint->selection) {
                            selected = &*weapon->default_appearance;
                        }
                    } else if (weapon->default_appearance) {
                        selected = &*weapon->default_appearance;
                    }
                    if (!selected) {
                        operation_failure = invalid(qcodex::localization::message(
                            "message.graph.weapon_appearance_is_not_declared_in_the_current_roster"));
                        return false;
                    }
                    WeaponAppearance configured;
                    WeaponOptions options;
                    roster::WeaponConfigurationDetails details;
                    if (selected->preview) {
                        std::vector<WeaponSlotSelection> choices;
                        for (const auto &text : request.attachments) {
                            const auto separator = text.find('=');
                            if (separator == std::string::npos) {
                                operation_failure =
                                    invalid("FF24 attachment selection syntax is native_slot=option_index");
                                return false;
                            }
                            choices.push_back({text.substr(0, separator), text.substr(separator + 1)});
                        }
                        compression::Oodle decoder;
                        std::shared_ptr<const catalog_detail::LoadedSource> loaded;
                        if (!compression::Oodle::open(decoder, operation_failure, stop) ||
                            !catalog_detail::load_records(
                                cpu_cache, installation, weapon->asset, decoder, loaded, operation_failure, stop) ||
                            !roster::weapon_configuration(*loaded,
                                view,
                                *selected->preview,
                                choices,
                                configured,
                                options,
                                operation_failure,
                                stop,
                                &details)) {
                            return false;
                        }
                        selected = &configured;
                        out.input_leases.push_back(options.lease);
                    } else if (!request.attachments.empty()) {
                        operation_failure =
                            invalid("FF24 attachment editing requires a complete base weapon selection");
                        return false;
                    }
                    const auto first_weapon_node = static_cast<std::uint32_t>(out.nodes.size());
                    for (const auto &part : selected->parts) {
                        qcodex::composition::GraphNode read_4_input_value;
                        if (!node(static_cast<std::uint32_t>(out.nodes.size()),
                                part,
                                read_4_input_value,
                                operation_failure)) {
                            return false;
                        }
                        auto read_4 = std::move(read_4_input_value);
                        out.nodes.push_back(std::move(read_4));
                    }
                    if (selected->preview) {
                        std::vector<asset::SourceSkeleton> skeletons;
                        for (std::size_t index = 0; index < selected->parts.size(); ++index) {
                            const auto &part = selected->parts[index];
                            asset::SourceSkeleton skeleton;
                            diagnostics::Failure skeleton_failure;
                            if (!part.asset ||
                                !catalog.skeleton(installation, *part.asset, skeleton, skeleton_failure, stop)) {
                                if (skeleton_failure.kind == diagnostics::FailureKind::cancelled ||
                                    skeleton_failure.code == "source_changed") {
                                    operation_failure = std::move(skeleton_failure);
                                    return false;
                                }
                                skeletons.push_back({});
                                out.diagnostics.push_back({"mount_skeleton_unavailable",
                                    std::format("FF24 attachment node {}: {}",
                                        first_weapon_node + index,
                                        localization::render(skeleton_failure.message, "en"))});
                                continue;
                            }
                            out.input_leases.push_back(skeleton.lease);
                            skeletons.push_back(std::move(skeleton));
                        }
                        std::vector<const asset::SkeletonData *> inputs;
                        for (const auto &skeleton : skeletons) {
                            inputs.push_back(skeleton.skeleton.bones.empty() ? nullptr : &skeleton.skeleton);
                        }
                        roster::WeaponMountPlan mounts;
                        std::vector<std::size_t> native_order;
                        if (!roster::weapon_model_order(details, {}, native_order, operation_failure) ||
                            !roster::weapon_mounts(inputs,
                                selected->preview->mount_tags,
                                mounts,
                                operation_failure,
                                stop,
                                {},
                                native_order)) {
                            return false;
                        }
                        for (std::size_t child = 0; child < mounts.anchors.size(); ++child) {
                            if (mounts.anchors[child] && mounts.references[child]) {
                                out.edges.push_back({first_weapon_node + static_cast<std::uint32_t>(child),
                                    first_weapon_node + static_cast<std::uint32_t>(mounts.anchors[child]->first),
                                    EdgeKind::mount,
                                    selected->preview->mount_tags[child]});
                            }
                        }
                        for (auto &diagnostic : mounts.diagnostics) {
                            out.diagnostics.push_back(std::move(diagnostic));
                        }
                        if (mounts.complete && mounts.skeleton) {
                            for (std::size_t index = 0; index < selected->parts.size(); ++index) {
                                auto &part_node = out.nodes[first_weapon_node + index];
                                part_node.placement = mounts.references[index];
                                part_node.bone_map = std::move(mounts.bone_maps[index]);
                            }
                            const auto &base = selected->parts.front();
                            if (base.slot == WeaponPartSlot::weapon_right && base.asset &&
                                !details.model_categories.empty() && !details.model_categories.front()) {
                                asset::SourceModel model;
                                if (!this->catalog.model(
                                        installation, *base.asset, model, operation_failure, {}, stop)) {
                                    return false;
                                }
                                if (model.model.meshes.empty() && model.model.material_keys.empty() &&
                                    std::ranges::all_of(model.model.lods, [](const auto &lod) {
                                    return lod.surface_count == 0;
                                })) {
                                    out.nodes[first_weapon_node].role = GraphRole::skeleton_anchor;
                                }
                                out.sources.push_back(std::move(static_cast<asset::SourceReceipt &>(model)));
                            }
                            out.weapon_skeleton = GraphSkeleton{mounts.skeleton->ordinary_bone_count,
                                mounts.skeleton->root_count,
                                std::move(mounts.skeleton->bones),
                                std::move(mounts.skeleton->attachment_frames)};
                        }
                    }
                    for (auto &receipt : source.sources) {
                        out.sources.push_back(std::move(receipt));
                    }
                }
                out.counts.edges = static_cast<std::uint32_t>(out.edges.size());
                out.counts.nodes = static_cast<std::uint32_t>(out.nodes.size());
                for (const auto &value : out.nodes) {
                    if (value.asset_id) {
                        ++out.counts.resolved;
                        catalog::CatalogEntry read_1;
                        if (!view.asset(*value.asset_id, read_1, operation_failure)) {
                            return false;
                        }
                        out.resolved_assets.push_back(std::move(read_1).ref);
                    }
                }
                out.counts.unresolved = out.counts.nodes - out.counts.resolved;
                out.counts.skin_variants = static_cast<std::uint32_t>(out.skin_list.size());
                if (!out.verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(out);
                return true;
            }

        private:
            const catalog::Service &catalog;
            std::shared_ptr<cache::ICache> cpu_cache;
        };
    } // namespace
    std::unique_ptr<composition::ICompositionGraph> make_composition_graph(
        const catalog::Service &catalog, std::shared_ptr<cache::ICache> cpu_cache) {
        return std::make_unique<CompositionGraph>(catalog, std::move(cpu_cache));
    }
} // namespace qcodex::asset_readers::ff24

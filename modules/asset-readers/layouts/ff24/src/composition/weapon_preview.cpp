#include <qcodex/localization/message.hpp>
// 保留原生部件次序；显式挂接计划独立按骨架依赖计算。
#include "roster.hpp"
#include <map>
#include <set>
#include <tuple>
#include <qcodex/animation/animation.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <charconv>
#include <format>

namespace qcodex::asset_readers::ff24::roster {
    namespace {
        diagnostics::Failure bad(localization::Text text) {
            return diagnostics::Failure{"weapon_alignment_failed", text};
        }
        std::string identifier(std::string value) {
            for (auto &c : value) {
                if (c >= 'A' && c <= 'Z') {
                    c = char(c + 32);
                }
            }
            return value;
        }
        std::optional<std::uint64_t> tag(std::string_view text) {
            while (text.starts_with("0x")) {
                text.remove_prefix(2);
            }
            std::uint64_t value = 0;
            const auto result = std::from_chars(text.data(), text.data() + text.size(), value, 16);
            if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
                return {};
            }
            return value;
        }
        bool same_frame(asset::BoneTransform a, asset::BoneTransform b) {
            float distance = 0, rotation = INFINITY;
            for (std::size_t i = 0; i < 3; ++i) {
                distance += (a.translation[i] - b.translation[i]) * (a.translation[i] - b.translation[i]);
            }
            for (float sign : {1.f, -1.f}) {
                float error = 0;
                for (std::size_t i = 0; i < 4; ++i) {
                    error += (a.rotation[i] - sign * b.rotation[i]) * (a.rotation[i] - sign * b.rotation[i]);
                }
                rotation = std::min(rotation, error);
            }
            return distance < .001f * .001f && rotation < .001f * .001f;
        }

        /** @brief 仅折叠显式挂接且同ID/同参考帧的根别名，构造父先子后的骨架和原始joint映射。 */
        bool canonical_skeletons(std::span<const asset::SkeletonData *const> sources,
            WeaponMountPlan &plan,
            diagnostics::Failure &failure,
            std::stop_token stop,
            std::optional<std::size_t> viewhands,
            std::span<const std::size_t> native_order) {
            std::vector<bool> aliases(sources.size());
            for (std::size_t part = 0; part < sources.size(); ++part) {
                plan.bone_maps.emplace_back(sources[part]->bones.size());
                if (!plan.anchors[part]) {
                    continue;
                }
                const auto [parent, joint] = *plan.anchors[part];
                const auto &root = sources[part]->bones.front();
                const auto &anchor = sources[parent]->bones[joint];
                if (identifier(root.identifier) != identifier(anchor.identifier)) {
                    continue;
                }
                const auto placed_root = animation::compose(*plan.references[part], root.reference_world);
                const auto placed_anchor = animation::compose(*plan.references[parent], anchor.reference_world);
                if (!same_frame(placed_root, placed_anchor)) {
                    plan.complete = false;
                    plan.diagnostics.push_back({"mount_root_alias_incompatible",
                        std::format("FF24 weapon component {} root {} differs from its declared anchor reference frame",
                            part,
                            root.identifier)});
                    return true;
                }
                aliases[part] = true;
            }
            asset::SkeletonData result;
            std::vector<std::pair<std::size_t, std::size_t>> order;
            std::set<std::pair<bool, std::string>> identities;
            for (int category = 0; category < 3; ++category) {
                for (const auto part : plan.order) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto &source = *sources[part];
                    for (std::size_t bone = 0; bone < source.bones.size(); ++bone) {
                        if (!bone && aliases[part]) {
                            continue;
                        }
                        const auto group = !source.bones[bone].parent && !plan.anchors[part] ? 0
                            : bone < source.ordinary_bone_count                              ? 1
                                                                                             : 2;
                        if (group != category) {
                            continue;
                        }
                        if (result.bones.size() > UINT16_MAX) {
                            failure = bad("FF24 canonical weapon skeleton exceeds its native joint range");
                            return false;
                        }
                        // 48c6a40 的非零 boneName 分支只挂接模型，不产生同名骨 meld。
                        const auto group_identity =
                            std::pair{viewhands && part == *viewhands, identifier(source.bones[bone].identifier)};
                        if (!identities.insert(group_identity).second) {
                            plan.complete = false;
                            plan.diagnostics.push_back({"mount_bone_identity_ambiguous",
                                std::format(
                                    "FF24 weapon component {} repeats stable bone {} outside a proven mount-root alias",
                                    part,
                                    source.bones[bone].identifier)});
                            return true;
                        }
                        plan.bone_maps[part][bone] = static_cast<std::uint32_t>(result.bones.size());
                        result.bones.push_back(source.bones[bone]);
                        order.emplace_back(part, bone);
                        result.root_count += category == 0;
                        result.ordinary_bone_count += category < 2;
                    }
                }
            }
            for (const auto part : plan.order) {
                if (aliases[part]) {
                    const auto [parent, joint] = *plan.anchors[part];
                    plan.bone_maps[part][0] = plan.bone_maps[parent][joint];
                }
            }
            for (std::size_t index = 0; index < order.size(); ++index) {
                const auto [part, bone_index] = order[index];
                auto &bone = result.bones[index];
                bone.reference_world = animation::compose(*plan.references[part], bone.reference_world);
                if (bone.parent) {
                    bone.parent = plan.bone_maps[part][*bone.parent];
                } else if (plan.anchors[part]) {
                    const auto [parent, joint] = *plan.anchors[part];
                    bone.parent = plan.bone_maps[parent][joint];
                }
            }
            for (std::size_t part = 0; part < sources.size(); ++part) {
                for (const auto &source_frame : sources[part]->attachment_frames) {
                    auto frame = source_frame;
                    frame.bone = plan.bone_maps[part][frame.bone];
                    result.attachment_frames.push_back(std::move(frame));
                }
            }
            if (!result.validate(failure)) {
                return false;
            }
            std::vector<asset::BoneTransform> rebuilt;
            rebuilt.reserve(result.bones.size());
            for (std::size_t bone_index = 0; bone_index < result.bones.size(); ++bone_index) {
                const auto &bone = result.bones[bone_index];
                auto world = bone.parent ? animation::compose(rebuilt[*bone.parent], bone.local) : bone.local;
                if (!same_frame(world, bone.reference_world)) {
                    plan.complete = false;
                    plan.diagnostics.push_back({"mount_bind_reference_mismatch",
                        std::format(
                            "FF24 canonical bone {} ({}) local/parent chain differs from the transformed native reference frame",
                            bone_index,
                            bone.identifier)});
                    return true;
                }
                rebuilt.push_back(world);
            }
            result.bind_pose_verified = std::ranges::all_of(sources, [](const auto *source) {
                return source->bind_pose_verified;
            });
            for (std::size_t part = 0; part < sources.size(); ++part) {
                composition::AnimationScope scope{std::format("part:{}", part), std::format("part:{}", part), {}};
                for (std::size_t bone = 0; bone < plan.bone_maps[part].size(); ++bone) {
                    if (bone || !aliases[part]) {
                        scope.bones.push_back(plan.bone_maps[part][bone]);
                    }
                }
                plan.scopes.push_back(std::move(scope));
            }
            std::set<std::string> animated;
            // 4933e60 仅在空桶写入骨索引；6d84ff0 先创建手模型记录。
            for (const auto part : native_order) {
                for (std::size_t bone = 0; bone < sources[part]->bones.size(); ++bone) {
                    if (animated.insert(identifier(sources[part]->bones[bone].identifier)).second) {
                        plan.animation_bones.push_back(plan.bone_maps[part][bone]);
                    }
                }
            }
            plan.skeleton = std::move(result);
            return true;
        }

    } // namespace
    bool weapon_mounts(std::span<const asset::SkeletonData *const> skeletons,
        std::span<const std::string> tags,
        WeaponMountPlan &operation_output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        std::optional<std::size_t> viewhands,
        std::span<const std::size_t> native_order) {
        if (skeletons.size() != tags.size()) {
            failure = bad("FF24 weapon component and mount tag counts differ");
            return false;
        }
        if (viewhands && (*viewhands == 0 || *viewhands >= skeletons.size())) {
            failure = bad("FF24 hand component index is outside the selected component range");
            return false;
        }
        std::vector<std::size_t> native_positions(skeletons.size());
        if (!native_order.empty()) {
            std::set<std::size_t> ordered(native_order.begin(), native_order.end());
            if (native_order.size() != skeletons.size() || ordered.size() != skeletons.size() ||
                *ordered.rbegin() >= skeletons.size() || (viewhands && native_order.front() != *viewhands)) {
                failure = bad("FF24 native model order is not a complete selected-component permutation");
                return false;
            }
            for (std::size_t position = 0; position < native_order.size(); ++position) {
                native_positions[native_order[position]] = position;
            }
        }
        using Owner = std::pair<std::size_t, std::size_t>;
        WeaponMountPlan output;
        output.references.resize(skeletons.size());
        output.anchor_frames.resize(skeletons.size());
        std::vector<std::optional<Owner>> parents(skeletons.size());
        std::vector<bool> blocked(skeletons.size());
        std::vector<std::uint64_t> parsed;
        for (std::size_t part = 0; part < skeletons.size(); ++part) {
            const auto value = tag(tags[part]);
            if (!value) {
                failure = bad("FF24 mount tag is not a complete hexadecimal identity");
                return false;
            }
            // 6d84d10 将实际武器模型通过 scr_const.tag_weapon 挂到先创建的手模型。
            const auto declared = viewhands && !part ? std::uint64_t{0xa7bf6ee8} : *value;
            parsed.push_back(declared);
            if (!skeletons[part] || skeletons[part]->bones.empty()) {
                blocked[part] = true;
                continue;
            }
            if (!skeletons[part]->validate(failure)) {
                return false;
            }
            for (std::size_t root = 0; root < skeletons[part]->root_count; ++root) {
                if (!same_frame(skeletons[part]->bones[root].reference_world, {})) {
                    blocked[part] = true;
                    output.diagnostics.push_back({"mount_reference_incompatible",
                        std::format("FF24 weapon component {} has a non-identity source root reference", part)});
                    break;
                }
            }
            if (!blocked[part] && !declared) {
                output.references[part] = asset::BoneTransform{};
                output.order.push_back(part);
            }
        }
        if (!viewhands && !parsed.empty() && parsed.front()) {
            failure = bad("FF24 first weapon component declares a nonzero mount tag");
            return false;
        }
        const auto ancestry = [&](Owner owner) {
            std::vector<std::string> result;
            const auto &bones = skeletons[owner.first]->bones;
            for (std::optional<std::size_t> index = owner.second; index; index = bones[*index].parent) {
                result.push_back(bones[*index].identifier);
            }
            return result;
        };
        for (std::size_t child = 0; child < skeletons.size(); ++child) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (blocked[child]) {
                continue;
            }
            const auto mount_tag = std::format("{:08x}", parsed[child]);
            const auto &source = *skeletons[child];
            if (!parsed[child] || source.bones.empty()) {
                continue;
            }
            if (!native_order.empty() && child) {
                bool enabled = false;
                for (std::size_t parent = 0; parent < skeletons.size() && !enabled; ++parent) {
                    if (!skeletons[parent] || native_positions[parent] >= native_positions[child]) {
                        continue;
                    }
                    for (std::size_t bone = 0; bone < skeletons[parent]->ordinary_bone_count; ++bone) {
                        if (tag(skeletons[parent]->bones[bone].identifier) == parsed[child]) {
                            enabled = true;
                            break;
                        }
                    }
                }
                // 63e7b70 只在 48d2780 的前序 ordinary 骨检查成功后采用 Attachment+0x278。
                if (!enabled) {
                    output.diagnostics.push_back({"mount_tag_precondition_missing",
                        std::format(
                            "FF24 component {} declares tag {}, but no previous native model ordinary bone enables it; the native zero-tag meld fallback is not prepared",
                            child,
                            mount_tag)});
                    continue;
                }
            }
            if (source.root_count != 1 || !same_frame(source.bones.front().reference_world, {})) {
                output.diagnostics.push_back({"mount_reference_incompatible",
                    std::format(
                        "FF24 weapon component {} requires one identity reference root for declared mount tag {}",
                        child,
                        mount_tag)});
                continue;
            }
            std::vector<Owner> candidates;
            std::map<Owner, asset::BoneTransform> candidate_frames;
            for (std::size_t parent = 0; parent < skeletons.size(); ++parent) {
                if (parent == child || !skeletons[parent]) {
                    continue;
                }
                if (viewhands && !child && parent != *viewhands) {
                    continue;
                }
                if (!native_order.empty() && native_positions[parent] >= native_positions[child]) {
                    continue;
                }
                const auto &owner = *skeletons[parent];
                const auto &bones = owner.bones;
                std::optional<std::size_t> selected;
                asset::BoneTransform frame;
                // 48d3940：ordinary、独立 attachment frame、extra 按此顺序首匹配。
                for (std::size_t bone = 0; bone < owner.ordinary_bone_count; ++bone) {
                    if (tag(bones[bone].identifier) == parsed[child]) {
                        selected = bone;
                        break;
                    }
                }
                if (!selected) {
                    for (std::size_t index = 0; index < owner.attachment_frames.size(); ++index) {
                        const auto &declared_frame = owner.attachment_frames[index];
                        if (tag(declared_frame.identifier) == parsed[child]) {
                            if (index > UINT8_MAX) {
                                blocked[child] = true;
                                output.diagnostics.push_back({"mount_frame_index_truncated",
                                    std::format(
                                        "FF24 component {} tag {} matches attachment-frame row {}; native 48d3a1b truncates its row to u8, so this row cannot be consumed as an unbounded frame index",
                                        child,
                                        mount_tag,
                                        index)});
                                break;
                            }
                            selected = declared_frame.bone;
                            frame = declared_frame.local;
                            break;
                        }
                    }
                }
                if (blocked[child]) {
                    break;
                }
                if (!selected) {
                    for (std::size_t bone = owner.ordinary_bone_count; bone < bones.size(); ++bone) {
                        if (tag(bones[bone].identifier) == parsed[child]) {
                            selected = bone;
                            break;
                        }
                    }
                }
                if (selected) {
                    candidates.push_back({parent, *selected});
                    candidate_frames.emplace(candidates.back(), frame);
                }
            }
            if (blocked[child]) {
                continue;
            }
            if (candidates.empty()) {
                output.diagnostics.push_back({"mount_tag_not_found",
                    std::format("FF24 weapon component {} declares tag {} at {}; no eligible selected skeleton owns it",
                        child,
                        mount_tag,
                        viewhands && !child ? "native 6d84d10 tag_weapon" : "Attachment+0x278")});
                continue;
            }
            // 48c6eb0 从原生 DObjModel 前序记录逆向查找；明确的原生次序可选择最近的实际所有者。
            if (!native_order.empty() && candidates.size() > 1) {
                const auto closest = std::ranges::max_element(candidates, [&](Owner a, Owner b) {
                    return native_positions[a.first] < native_positions[b.first];
                });
                const auto owner = *closest;
                candidates.assign(1, owner);
            }
            // 无原生记录次序时，只排除同 tag 且自身也挂到该 tag 的根别名，不任择多 owner。
            const auto root_alias = [&](Owner owner) {
                const auto &bone = skeletons[owner.first]->bones[owner.second];
                return !bone.parent && parsed[owner.first] == parsed[child] &&
                    same_frame(candidate_frames.at(owner), {});
            };
            if (std::ranges::any_of(candidates, [&](Owner owner) {
                return !root_alias(owner);
            })) {
                std::erase_if(candidates, root_alias);
            }
            if (candidates.size() > 1) {
                const auto &reference = skeletons[candidates.front().first]->bones[candidates.front().second];
                const auto chain = ancestry(candidates.front());
                const bool incompatible = std::ranges::any_of(candidates, [&](Owner owner) {
                    return ancestry(owner) != chain ||
                        !same_frame(
                            animation::compose(reference.reference_world, candidate_frames.at(candidates.front())),
                            animation::compose(skeletons[owner.first]->bones[owner.second].reference_world,
                                candidate_frames.at(owner)));
                });
                std::string owners;
                for (const auto owner : candidates) {
                    owners += std::format(" {}:{}", owner.first, owner.second);
                }
                output.diagnostics.push_back({incompatible ? "mount_reference_incompatible" : "mount_tag_ambiguous",
                    std::format(
                        "FF24 weapon component {} tag {} has multiple owners:{}; raw parent chains/reference frames {}; no owner selected",
                        child,
                        mount_tag,
                        owners,
                        incompatible ? "differ" : "agree")});
                continue;
            }
            parents[child] = candidates.front();
            output.anchor_frames[child] = candidate_frames.at(candidates.front());
        }
        for (std::size_t start = 0; start < parents.size(); ++start) {
            std::vector<std::size_t> chain;
            auto current = start;
            while (parents[current] && !blocked[current]) {
                const auto repeated = std::ranges::find(chain, current);
                if (repeated != chain.end()) {
                    std::string cycle;
                    for (auto item = repeated; item != chain.end(); ++item) {
                        blocked[*item] = true;
                        parents[*item].reset();
                        cycle += std::format(" {}", *item);
                    }
                    output.diagnostics.push_back({"mount_cycle",
                        std::format(
                            "FF24 declared mount owners form a cycle at components{}; cycle edges omitted", cycle)});
                    break;
                }
                chain.push_back(current);
                current = parents[current]->first;
            }
        }
        bool progress = true;
        while (progress) {
            progress = false;
            for (std::size_t part = 0; part < parents.size(); ++part) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (blocked[part] || output.references[part] || !parents[part]) {
                    continue;
                }
                const auto [parent, bone] = *parents[part];
                if (!output.references[parent]) {
                    continue;
                }
                auto reference = animation::compose(*output.references[parent],
                    animation::compose(skeletons[parent]->bones[bone].reference_world, output.anchor_frames[part]));
                if (!reference.validate(failure)) {
                    return false;
                }
                output.references[part] = reference;
                output.order.push_back(part);
                progress = true;
            }
        }
        for (std::size_t part = 0; part < parents.size(); ++part) {
            if (parents[part] && !output.references[part]) {
                output.diagnostics.push_back({"mount_parent_unresolved",
                    std::format(
                        "FF24 weapon component {} has no verified reference frame for its selected parent", part)});
            }
        }
        output.anchors = std::move(parents);
        output.complete = std::ranges::all_of(output.references, [](const auto &reference) {
            return reference.has_value();
        });
        for (std::size_t part = 0; part < output.anchor_frames.size(); ++part) {
            if (!same_frame(output.anchor_frames[part], {})) {
                output.complete = false;
                output.diagnostics.push_back({"unverified_dynamic_mount_frame",
                    std::format(
                        "FF24 weapon component {} has a native attachment-frame offset; its frame is resolved, but dynamic parent-frame composition is not implemented",
                        part)});
            }
        }
        if (output.complete && !canonical_skeletons(skeletons, output, failure, stop, viewhands, native_order)) {
            return false;
        }
        operation_output = std::move(output);
        return true;
    }
    bool assemble_weapon(composition::ModelSource selection,
        std::vector<std::shared_ptr<const asset::SourceModel>> documents,
        std::span<const std::string> tags,
        std::string name,
        composition::ModelDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        std::span<const std::size_t> native_order) {
        if (documents.empty() || documents.size() != tags.size()) {
            operation_failure = bad(qcodex::localization::message(
                "message.weapon-preview.weapon_component_and_attachment_record_counts_differ"));
            return false;
        }
        if (!composition::validate_source(selection, operation_failure)) {
            return false;
        }

        const auto &first = *documents.front();
        std::map<std::string, std::tuple<std::string, std::string, std::string, std::string>> revisions;
        bool drawable = false;
        for (std::size_t part = 0; part < documents.size(); ++part) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &document = *documents[part];
            if (!document.lease->verify(operation_failure)) {
                return false;
            }

            const auto &model = document.model;
            if (!model.validate(operation_failure)) {
                return false;
            }

            const auto parsed_tag = tag(tags[part]);
            if (!parsed_tag) {
                operation_failure = bad(qcodex::localization::message(
                    "message.weapon-preview.weapon_attachment_tag_is_not_a_complete_hexadecimal_identity"));
                return false;
            }
            if (document.identity != first.identity || document.asset.catalog_id.empty() ||
                document.asset.catalog_id != first.asset.catalog_id || document.asset.asset_id.empty() ||
                document.asset.source_revision.empty() || document.input_sha256.empty() ||
                document.reader_revision.empty()) {
                operation_failure = bad(qcodex::localization::message(
                    "message.weapon-preview.weapon_component_source_identities_are_incompatible"));
                return false;
            }
            const auto revision = std::tuple{document.asset.source_revision,
                document.input_sha256,
                document.reader_revision,
                document.adapter_revision};
            const auto [old, inserted] = revisions.emplace(document.asset.asset_id, revision);
            if (!inserted && old->second != revision) {
                operation_failure = bad(qcodex::localization::message(
                    "message.weapon-preview.components_of_the_same_weapon_asset_have_conflicting_revisions"));
                return false;
            }
            if (model.selected_lod != 0 || !model.skeleton || model.skeleton_diagnostic) {
                operation_failure = bad(qcodex::localization::message(
                    "message.weapon-preview.weapon_components_require_lod_0_and_an_available_reference_skeleton"));
                return false;
            }
            const auto &skeleton = *model.skeleton;
            if (!skeleton.validate(operation_failure)) {
                return false;
            }

            for (std::size_t i = 0; i < skeleton.root_count; ++i) {
                if (!same_frame(skeleton.bones[i].reference_world, {})) {
                    operation_failure = bad(qcodex::localization::message(
                        "message.weapon-preview.weapon_component_root_coordinate_convention_not_verified"));
                    return false;
                }
            }
            std::set<std::string> identifiers;
            for (const auto &bone : skeleton.bones) {
                if (!identifiers.insert(identifier(bone.identifier)).second) {
                    operation_failure = bad(qcodex::localization::message(
                        "message.weapon-preview.weapon_component_has_ambiguous_bone_identities"));
                    return false;
                }
            }
            if (model.meshes.empty()) {
                if (!model.material_keys.empty() || model.lods.empty()) {
                    operation_failure = bad(qcodex::localization::message(
                        "message.weapon-preview.invalid_weapon_component_layout_without_geometry"));
                    return false;
                }
                for (std::size_t i = 0; i < model.lods.size(); ++i) {
                    const auto &lod = model.lods[i];
                    if (lod.index != i || lod.surface_start || lod.surface_count ||
                        lod.unavailable_reason != std::optional<std::string>{"no_geometry_declared"}) {
                        operation_failure = bad(qcodex::localization::message(
                            "message.weapon-preview.weapon_component_geometry_unavailable"));
                        return false;
                    }
                }
            } else {
                drawable = true;
            }
        }
        if (!drawable) {
            operation_failure = diagnostics::Failure{"weapon_geometry_unavailable",
                qcodex::localization::message(
                    "message.weapon-preview.this_weapon_configuration_has_no_displayable_geometry")};
            return false;
        }
        std::vector<const asset::SkeletonData *> skeletons;
        for (const auto &document : documents) {
            skeletons.push_back(&*document->model.skeleton);
        }
        WeaponMountPlan mounts;
        if (!weapon_mounts(skeletons, tags, mounts, operation_failure, stop, {}, native_order)) {
            return false;
        }
        if (!mounts.complete || !mounts.skeleton) {
            operation_failure = mounts.diagnostics.empty()
                ? bad("FF24 weapon mount plan has no complete reference skeleton")
                : diagnostics::Failure{mounts.diagnostics.front().code, mounts.diagnostics.front().message};
            return false;
        }

        composition::ModelDocument result;
        result.identity = first.identity;
        result.selection = std::move(selection);
        result.name = std::move(name);
        result.skeleton = std::move(mounts.skeleton);
        crypto::Sha256 read_1;
        if (!crypto::Sha256::open(read_1, operation_failure)) {
            return false;
        }
        crypto::Sha256 digest = std::move(read_1);
        const std::string prefix = "iw24-weapon-native-mounts-v2";
        if (!digest.append(std::as_bytes(std::span(prefix)), operation_failure, stop)) {
            return false;
        }

        for (std::size_t part = 0; part < documents.size(); ++part) {
            const auto &document = *documents[part];
            for (const auto &value : {document.asset.asset_id,
                     document.asset.source_revision,
                     document.input_sha256,
                     document.reader_revision,
                     tags[part]}) {
                const auto size = std::uint64_t(value.size());
                if (!digest.append(std::as_bytes(std::span(&size, 1)), operation_failure, stop)) {
                    return false;
                }

                if (!digest.append(std::as_bytes(std::span(value)), operation_failure, stop)) {
                    return false;
                }
            }
            mounts.scopes[part].label = document.model.name.value_or(document.model.logical_key);
            result.scopes.push_back(std::move(mounts.scopes[part]));
            result.parts.push_back({documents[part], *mounts.references[part], std::move(mounts.bone_maps[part])});
            if (const auto &anchor = mounts.anchors[part]) {
                result.parts.back().mount = composition::PartMount{anchor->first, tags[part]};
            }
        }
        std::string read_2;
        if (!digest.finish(read_2, operation_failure, stop)) {
            return false;
        }
        result.logical_key = "weapon:" + std::move(read_2);
        if (!result.verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::roster

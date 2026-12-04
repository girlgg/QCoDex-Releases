#include <qcodex/localization/message.hpp>
// Preserve source skin indices and reuse verified common joints in the preview rig.
#include "characters.hpp"
#include <qcodex/animation/animation.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <map>
#include <set>
#include <numeric>

namespace qcodex::asset_readers::ff25::characters {
    namespace {
        diagnostics::Failure invalid(localization::Text message) {
            return diagnostics::Failure{"character_alignment_failed", message};
        }
        std::string identifier(std::string value) {
            for (auto &c : value) {
                if (c >= 'A' && c <= 'Z') {
                    c = char(c + 32);
                }
            }
            return value;
        }
        bool logical_key(const composition::ModelPart &body,
            const composition::ModelPart &head,
            const composition::ModelPart *auxiliary,
            std::string &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            crypto::Sha256 read_1;
            if (!crypto::Sha256::open(read_1, operation_failure)) {
                return false;
            }
            crypto::Sha256 digest = std::move(read_1);
            for (const auto &value : {std::string("character-bind-preview-v1"),
                     body.asset_ref().asset_id,
                     head.asset_ref().asset_id,
                     body.receipt()->input_sha256,
                     head.receipt()->input_sha256}) {
                const auto length = std::uint64_t(value.size());
                if (!digest.append(std::as_bytes(std::span(&length, 1)), operation_failure, stop)) {
                    return false;
                }

                if (!digest.append(std::as_bytes(std::span(value)), operation_failure, stop)) {
                    return false;
                }
            }
            if (auxiliary) {
                for (const auto &value : {auxiliary->asset_ref().asset_id, auxiliary->receipt()->input_sha256}) {
                    const auto length = std::uint64_t(value.size());
                    if (!digest.append(std::as_bytes(std::span(&length, 1)), operation_failure, stop) ||
                        !digest.append(std::as_bytes(std::span(value)), operation_failure, stop)) {
                        return false;
                    }
                }
            }
            std::string read_2;
            if (!digest.finish(read_2, operation_failure, stop)) {
                return false;
            }
            operation_output = "character:" + std::move(read_2);
            return true;
        }
        bool compatible(asset::BoneTransform a, asset::BoneTransform b) {
            float distance = 0;
            for (std::size_t i = 0; i < 3; ++i) {
                distance += (a.translation[i] - b.translation[i]) * (a.translation[i] - b.translation[i]);
            }
            float rotation = INFINITY;
            for (const float sign : {1.f, -1.f}) {
                float error = 0;
                for (std::size_t i = 0; i < 4; ++i) {
                    error += (a.rotation[i] - sign * b.rotation[i]) * (a.rotation[i] - sign * b.rotation[i]);
                }
                rotation = std::min(rotation, error);
            }
            return distance < .001f * .001f && rotation < .001f * .001f;
        }
        /**
         * @brief 将来源声明的第三模型接入已核验头身骨架，保留每个模型的原始蒙皮索引域。
         * @note 原生第三键和空挂接标识经 SP 4453680 / 7769E70 核验。这里依据完整骨骼标识
         *       与参考帧求放置；不执行原生 DObj 合并，不把不一致部件放到原点。
         */
        bool attach_auxiliary(composition::ModelDocument &document,
            composition::ModelPart &auxiliary,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &body = document.parts.front();
            if (!document.skeleton || !body.skeleton() || !auxiliary.skeleton() ||
                !auxiliary.skeleton()->bind_pose_verified) {
                failure = invalid("Character auxiliary model requires a verified binding skeleton");
                return false;
            }
            const auto &body_skeleton = *body.skeleton();
            const auto &auxiliary_skeleton = *auxiliary.skeleton();
            const auto &current_skeleton = *document.skeleton;
            std::map<std::string, std::uint32_t> body_identifiers;
            std::set<std::string> auxiliary_identifiers;
            for (std::size_t index = 0; index < body_skeleton.bones.size(); ++index) {
                if (!body_identifiers
                        .emplace(identifier(body_skeleton.bones[index].identifier), static_cast<std::uint32_t>(index))
                        .second) {
                    failure = invalid("Character body has ambiguous attachment bone identities");
                    return false;
                }
            }
            for (const auto &bone : auxiliary_skeleton.bones) {
                if (!auxiliary_identifiers.insert(identifier(bone.identifier)).second) {
                    failure = invalid("Character auxiliary model has ambiguous bone identities");
                    return false;
                }
            }
            const auto anchor = body_identifiers.find(identifier(auxiliary_skeleton.bones.front().identifier));
            if (anchor == body_identifiers.end()) {
                failure = invalid("Character auxiliary root has no matching body attachment bone");
                return false;
            }
            const auto transform = animation::compose(body_skeleton.bones[anchor->second].reference_world,
                animation::inverse(auxiliary_skeleton.bones.front().reference_world));
            for (std::size_t index = 0; index < auxiliary_skeleton.bones.size(); ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &bone = auxiliary_skeleton.bones[index];
                const auto matched = body_identifiers.find(identifier(bone.identifier));
                if ((index < auxiliary_skeleton.root_count && matched == body_identifiers.end()) ||
                    (matched != body_identifiers.end() &&
                        !compatible(animation::compose(transform, bone.reference_world),
                            body_skeleton.bones[matched->second].reference_world))) {
                    failure = invalid("Character auxiliary shared reference frames do not confirm one attachment");
                    return false;
                }
            }
            asset::SkeletonData skeleton;
            skeleton.bind_pose_verified = true;
            skeleton.root_count = current_skeleton.root_count;
            skeleton.ordinary_bone_count =
                current_skeleton.ordinary_bone_count + auxiliary_skeleton.ordinary_bone_count;
            std::vector<std::uint32_t> current_map(current_skeleton.bones.size());
            std::vector<std::uint32_t> auxiliary_map(auxiliary_skeleton.bones.size());
            for (const bool ordinary : {true, false}) {
                for (const bool additional : {false, true}) {
                    const auto &input = additional ? auxiliary_skeleton : current_skeleton;
                    auto &indices = additional ? auxiliary_map : current_map;
                    for (std::size_t index = 0; index < input.bones.size(); ++index) {
                        if ((index < input.ordinary_bone_count) != ordinary) {
                            continue;
                        }
                        if (stop.stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        if (skeleton.bones.size() > UINT16_MAX) {
                            failure = invalid("Character auxiliary assembly exceeds the original joint range");
                            return false;
                        }
                        indices[index] = static_cast<std::uint32_t>(skeleton.bones.size());
                        skeleton.bones.push_back(input.bones[index]);
                    }
                }
            }
            for (std::size_t index = 0; index < current_skeleton.bones.size(); ++index) {
                auto &bone = skeleton.bones[current_map[index]];
                if (bone.parent) {
                    bone.parent = current_map[*bone.parent];
                }
            }
            std::vector<std::uint32_t> auxiliary_scope;
            for (std::size_t index = 0; index < auxiliary_skeleton.bones.size(); ++index) {
                auto &bone = skeleton.bones[auxiliary_map[index]];
                bone.reference_world = animation::compose(transform, bone.reference_world);
                if (bone.parent) {
                    bone.parent = auxiliary_map[*bone.parent];
                    auxiliary_scope.push_back(auxiliary_map[index]);
                } else {
                    const auto matched = body_identifiers.at(identifier(bone.identifier));
                    bone.parent = current_map[body.bone_map[matched]];
                    bone.local = animation::compose(
                        animation::inverse(body_skeleton.bones[matched].reference_world), bone.reference_world);
                }
            }
            if (!skeleton.validate(failure) || !document.verify(failure) ||
                !auxiliary.receipt()->lease->verify(failure)) {
                return false;
            }
            for (auto &part : document.parts) {
                for (auto &index : part.bone_map) {
                    index = current_map[index];
                }
            }
            for (auto &scope : document.scopes) {
                for (auto &index : scope.bones) {
                    index = current_map[index];
                }
            }
            document.scopes.push_back({"auxiliary", auxiliary.name(), std::move(auxiliary_scope)});
            document.skeleton = std::move(skeleton);
            auxiliary.reference = transform;
            auxiliary.bone_map = std::move(auxiliary_map);
            auxiliary.mount = composition::PartMount{0, body_skeleton.bones[anchor->second].identifier};
            document.parts.push_back(std::move(auxiliary));
            return true;
        }
        /** @brief 严格读取拒绝未放置的附加模型；可用几何投影保留其来源及放置诊断。 */
        bool finish_auxiliary(composition::ModelDocument &document,
            std::optional<composition::ModelPart> &auxiliary,
            bool available,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (!auxiliary) {
                return true;
            }
            diagnostics::Failure placement_failure;
            if (!attach_auxiliary(document, *auxiliary, placement_failure, stop)) {
                if (!available || placement_failure.code != "character_alignment_failed") {
                    failure = std::move(placement_failure);
                    return false;
                }
                auxiliary->placement_error = asset::DataDiagnostic{placement_failure.code, placement_failure.message};
                document.parts.push_back(std::move(*auxiliary));
            }
            return document.verify(failure);
        }
    } // namespace
    static bool assemble_parts(const composition::CharacterSelection &selection,
        composition::ModelPart body,
        composition::ModelPart head,
        std::optional<composition::ModelPart> auxiliary,
        composition::ModelDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool available = false) {
        const auto body_source = body.receipt();
        const auto head_source = head.receipt();
        if (!selection.validate(operation_failure)) {
            return false;
        }

        if (!body.validate(operation_failure)) {
            return false;
        }

        if (!head.validate(operation_failure)) {
            return false;
        }

        if (!body_source->lease->verify(operation_failure)) {
            return false;
        }

        if (!head_source->lease->verify(operation_failure)) {
            return false;
        }

        if (body_source->identity != head_source->identity || body.asset_ref().catalog_id.empty() ||
            body.asset_ref().catalog_id != head.asset_ref().catalog_id ||
            body.asset_ref().asset_id == head.asset_ref().asset_id ||
            body.asset_ref().asset_id != selection.body_asset_id ||
            head.asset_ref().asset_id != selection.head_asset_id || body.lod() != selection.lod ||
            head.lod() != selection.lod) {
            operation_failure = invalid(qcodex::localization::message(
                "message.character-preview.character_parts_have_incompatible_source_identities"));
            return false;
        }
        for (const auto *part : {&body, &head}) {
            if (part->asset_ref().source_id.empty() || part->asset_ref().source_revision.empty() ||
                part->receipt()->input_sha256.empty() || part->receipt()->reader_revision.empty()) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.character-preview.character_part_lacks_a_complete_source_revision"));
                return false;
            }
        }
        // FF files and separate embedded FF objects have independent body digests.
        // SourceService has checked each complete occurrence and its input lease.
        if (body.asset_ref().source_id == head.asset_ref().source_id) {
            if (body.asset_ref().source_generation != head.asset_ref().source_generation ||
                body.asset_ref().source_observation != head.asset_ref().source_observation) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.character-preview.character_part_revisions_differ_within_one_source"));
                return false;
            }
            if (body.asset_ref().object_key == head.asset_ref().object_key &&
                body.asset_ref().source_revision != head.asset_ref().source_revision) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.character-preview.character_part_revisions_differ_within_one_ff_object"));
                return false;
            }
        }
        if (bool(auxiliary) != bool(selection.auxiliary)) {
            operation_failure = invalid("Character auxiliary model differs from the complete selection");
            return false;
        }
        if (auxiliary) {
            if (!auxiliary->validate(operation_failure) || !auxiliary->receipt()->lease->verify(operation_failure)) {
                return false;
            }
            if (auxiliary->asset_ref() != *selection.auxiliary ||
                auxiliary->receipt()->identity != body_source->identity ||
                auxiliary->asset_ref().catalog_id != body.asset_ref().catalog_id || auxiliary->lod() != selection.lod ||
                auxiliary->receipt()->input_sha256.empty()) {
                operation_failure = invalid("Character auxiliary model has incompatible source identity or LOD");
                return false;
            }
            for (const auto *part : {&body, &head}) {
                if (part->asset_ref().source_id == auxiliary->asset_ref().source_id &&
                    (part->asset_ref().source_generation != auxiliary->asset_ref().source_generation ||
                        part->asset_ref().source_observation != auxiliary->asset_ref().source_observation ||
                        part->asset_ref().object_key == auxiliary->asset_ref().object_key &&
                            part->asset_ref().source_revision != auxiliary->asset_ref().source_revision)) {
                    operation_failure = invalid("Character auxiliary model revision differs within one source");
                    return false;
                }
            }
        }
        composition::ModelDocument assembled_value;
        diagnostics::Failure assembled_failure;
        const bool assembled = [&]() -> bool {
            if (!body.skeleton() || !head.skeleton() || !body.skeleton()->bind_pose_verified ||
                !head.skeleton()->bind_pose_verified) {
                assembled_failure = invalid(qcodex::localization::message(
                    "message.character-preview.character_parts_require_a_verified_binding_skeleton"));
                return false;
            }
            const auto &bs = *body.skeleton();
            const auto &hs = *head.skeleton();
            std::map<std::string, std::uint32_t> body_ids;
            std::set<std::string> head_ids;
            for (std::size_t i = 0; i < bs.bones.size(); ++i) {
                if (!body_ids.emplace(identifier(bs.bones[i].identifier), static_cast<std::uint32_t>(i)).second) {
                    assembled_failure = invalid(qcodex::localization::message(
                        "message.character-preview.body_skeleton_has_ambiguous_bone_identities"));
                    return false;
                }
            }
            for (const auto &bone : hs.bones) {
                if (!head_ids.insert(identifier(bone.identifier)).second) {
                    assembled_failure = invalid(qcodex::localization::message(
                        "message.character-preview.head_skeleton_has_ambiguous_bone_identities"));
                    return false;
                }
            }
            const auto anchor = body_ids.find(identifier(hs.bones[0].identifier));
            if (anchor == body_ids.end()) {
                assembled_failure = invalid(qcodex::localization::message(
                    "message.character-preview.head_root_has_no_matching_body_attachment_bone"));
                return false;
            }
            const auto transform = animation::compose(
                bs.bones[anchor->second].reference_world, animation::inverse(hs.bones[0].reference_world));
            std::size_t agreement = 0;
            std::size_t shared_identities = 0;
            for (std::size_t i = 0; i < hs.bones.size(); ++i) {
                if ((stop).stop_requested()) {
                    assembled_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto match = body_ids.find(identifier(hs.bones[i].identifier));
                shared_identities += match != body_ids.end();
                const bool agrees = match != body_ids.end() &&
                    compatible(animation::compose(transform, hs.bones[i].reference_world),
                        bs.bones[match->second].reference_world);
                if (i < hs.root_count && !agrees) {
                    assembled_failure = invalid(qcodex::localization::message(
                        "message.character-preview.head_root_reference_frames_do_not_jointly_confirm_the_same_attachment"));
                    return false;
                }
                agreement += agrees;
            }
            // 唯一共享的普通根帧提供完整挂接变换，头部独有的附属骨骼随根一起放置。
            const bool root_only_binding = hs.root_count == 1 && hs.ordinary_bone_count == 1 &&
                shared_identities == 1 && anchor->second < bs.ordinary_bone_count;
            if (agreement < (root_only_binding ? 1u : 3u)) {
                assembled_failure = invalid(qcodex::localization::message(
                    "message.character-preview.character_attachment_lacks_at_least_three_consistent_reference_frames"));
                return false;
            }
            asset::SkeletonData skeleton;
            skeleton.bind_pose_verified = true;
            skeleton.root_count = bs.root_count;
            std::vector<std::uint32_t> body_map(bs.bones.size()), head_map(hs.bones.size());
            std::vector<std::pair<bool, std::size_t>> order;
            for (const bool ordinary : {true, false}) {
                for (const bool is_head : {false, true}) {
                    const auto &source = is_head ? hs : bs;
                    auto &map = is_head ? head_map : body_map;
                    for (std::size_t i = 0; i < source.bones.size(); ++i) {
                        if ((i < source.ordinary_bone_count) != ordinary) {
                            continue;
                        }
                        if (stop.stop_requested()) {
                            assembled_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        const auto &bone = source.bones[i];
                        if (is_head) {
                            const auto match = body_ids.find(identifier(bone.identifier));
                            if (match != body_ids.end() && (match->second < bs.ordinary_bone_count) == ordinary) {
                                const auto &body_bone = bs.bones[match->second];
                                const bool same_parent = !bone.parent ||
                                    (body_bone.parent && head_map[*bone.parent] == body_map[*body_bone.parent]);
                                const bool same_scale = !bone.parent ||
                                    (!bone.translation_basis && !body_bone.translation_basis) ||
                                    (bone.translation_basis && body_bone.translation_basis &&
                                        bone.translation_basis->scale == body_bone.translation_basis->scale);
                                if (same_parent && same_scale &&
                                    compatible(animation::compose(transform, bone.reference_world),
                                        body_bone.reference_world)) {
                                    map[i] = body_map[match->second];
                                    continue;
                                }
                            }
                        }
                        if (skeleton.bones.size() > UINT16_MAX) {
                            assembled_failure = invalid(qcodex::localization::message(
                                "message.character-preview.composed_skeleton_exceeds_the_original_joint_range"));
                            return false;
                        }
                        map[i] = static_cast<std::uint32_t>(skeleton.bones.size());
                        skeleton.bones.push_back(bone);
                        skeleton.ordinary_bone_count += ordinary;
                        order.emplace_back(is_head, i);
                    }
                }
            }
            for (std::size_t i = 0; i < order.size(); ++i) {
                const auto [is_head, n] = order[i];
                auto &bone = skeleton.bones[i];
                if (is_head) {
                    bone.reference_world = animation::compose(transform, bone.reference_world);
                    if (hs.bones[n].parent) {
                        bone.parent = head_map[*hs.bones[n].parent];
                    } else {
                        const auto matched = body_ids.at(identifier(bone.identifier));
                        bone.parent = body_map[matched];
                        bone.local = animation::compose(
                            animation::inverse(bs.bones[matched].reference_world), bone.reference_world);
                    }
                } else if (bone.parent) {
                    bone.parent = body_map[*bone.parent];
                }
            }
            if (!skeleton.validate(assembled_failure)) {
                return false;
            }

            composition::ModelDocument out;
            out.identity = body_source->identity;
            out.selection = selection;
            out.name = selection.display_name;
            out.skeleton = std::move(skeleton);
            out.scopes.push_back({"body", body.name(), body_map});
            std::vector<std::uint32_t> head_scope;
            for (std::size_t i = 0; i < hs.bones.size(); ++i) {
                if (hs.bones[i].parent) {
                    head_scope.push_back(head_map[i]);
                }
            }
            out.scopes.push_back({"head", head.name(), std::move(head_scope)});
            std::string read_1;
            if (!logical_key(body, head, auxiliary ? &*auxiliary : nullptr, read_1, assembled_failure, stop)) {
                return false;
            }
            out.logical_key = std::move(read_1);
            body.bone_map = std::move(body_map);
            head.reference = transform;
            head.bone_map = std::move(head_map);
            head.mount = composition::PartMount{0, bs.bones[anchor->second].identifier};
            out.parts.push_back(std::move(body));
            out.parts.push_back(std::move(head));
            if (!out.verify(assembled_failure)) {
                return false;
            }

            assembled_value = std::move(out);
            return true;
        }();
        if (assembled) {
            if (!finish_auxiliary(assembled_value, auxiliary, available, operation_failure, stop)) {
                return false;
            }
            operation_output = std::move(assembled_value);
            return true;
        }
        const auto &error = assembled_failure;
        if (!available || error.code != "character_alignment_failed" || !body.skeleton() ||
            !body.skeleton()->bind_pose_verified || body.meshes().empty()) {
            operation_failure = diagnostics::Failure(error);
            return false;
        }
        // The body's own reference frame is verified. Keep an unplaceable head
        // as an explicit missing attachment, without drawing it at the origin.
        composition::ModelDocument out;
        out.identity = body_source->identity;
        out.selection = selection;
        out.name = selection.display_name;
        out.skeleton = body.skeleton();
        body.bone_map.resize(out.skeleton->bones.size());
        std::iota(body.bone_map.begin(), body.bone_map.end(), 0u);
        out.scopes.push_back({"body", body.name(), body.bone_map});
        head.placement_error = asset::DataDiagnostic{error.code, error.message};
        std::string read_1;
        if (!logical_key(body, head, auxiliary ? &*auxiliary : nullptr, read_1, operation_failure, stop)) {
            return false;
        }
        out.logical_key = std::move(read_1);
        out.parts.push_back(std::move(body));
        out.parts.push_back(std::move(head));
        if (!out.verify(operation_failure)) {
            return false;
        }

        if (!finish_auxiliary(out, auxiliary, available, operation_failure, stop)) {
            return false;
        }
        operation_output = std::move(out);
        return true;
    }
    bool assemble(const composition::CharacterSelection &selection,
        std::shared_ptr<const asset::SourceModel> body,
        std::shared_ptr<const asset::SourceModel> head,
        std::shared_ptr<const asset::SourceModel> auxiliary,
        composition::ModelDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::optional<composition::ModelPart> auxiliary_part;
        if (auxiliary) {
            auxiliary_part = composition::ModelPart{std::move(auxiliary)};
        }
        composition::ModelDocument read_1;
        if (!assemble_parts(selection,
                {std::move(body)},
                {std::move(head)},
                std::move(auxiliary_part),
                read_1,
                operation_failure,
                stop)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    bool assemble_geometry(const composition::CharacterSelection &selection,
        asset::GeometryPreviewSource body,
        asset::GeometryPreviewSource head,
        std::optional<asset::GeometryPreviewSource> auxiliary,
        composition::ModelDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto part = [](const asset::GeometryPreviewSource &input,
                              composition::ModelPart &operation_output,
                              diagnostics::Failure &operation_failure) -> bool {
            return std::visit([&](const auto &value) -> bool {
                using T = typename std::decay_t<decltype(value)>::element_type;
                if constexpr (std::is_same_v<T, const asset::SourceModel>) {
                    operation_output.source = value;
                } else if constexpr (std::is_same_v<T, const asset::SourceGeometryPreview>) {
                    operation_output.preview = value;
                } else {
                    operation_failure = invalid("Character component must be a model geometry projection");
                    return false;
                }
                return true;
            }, input);
        };
        composition::ModelPart read_1;
        if (!part(body, read_1, operation_failure)) {
            return false;
        }
        composition::ModelPart read_2;
        if (!part(head, read_2, operation_failure)) {
            return false;
        }
        std::optional<composition::ModelPart> auxiliary_part;
        if (auxiliary) {
            auxiliary_part.emplace();
            if (!part(*auxiliary, *auxiliary_part, operation_failure)) {
                return false;
            }
        }
        composition::ModelDocument read_3;
        if (!assemble_parts(selection,
                std::move(read_1),
                std::move(read_2),
                std::move(auxiliary_part),
                read_3,
                operation_failure,
                stop,
                true)) {
            return false;
        }
        operation_output = std::move(read_3);
        return true;
    }

} // namespace qcodex::asset_readers::ff25::characters

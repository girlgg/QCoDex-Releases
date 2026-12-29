#include <qcodex/localization/message.hpp>
// Preserve source skin indices and reuse verified common joints in the preview rig.
#include "characters.hpp"
#include <qcodex/animation/animation.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <map>
#include <limits>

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
            for (const auto &value : {std::string("character-bind-preview-v2"),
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
        /**
         * @brief 按模型顺序建立零挂点骨骼映射。普通骨和额外骨分域，同一模型内部不相互折叠。
         * @note MP 39703 AE8B9BE、AE8BAF4、AE8DE40 生成重复骨对，AE919EB、AE92B2D 复制姿态。
         * 这里用同一姿态索引表达复制关系。每个模型的源参考姿态留给蒙皮调色板。
         */
        bool bind_parts(
            composition::ModelDocument &document, bool available, diagnostics::Failure &failure, std::stop_token stop) {
            using Owner = std::pair<std::size_t, std::size_t>;
            std::map<std::pair<bool, std::string>, Owner> registered;
            std::vector<std::vector<Owner>> owners(document.parts.size());
            std::array<std::vector<Owner>, 3> groups;
            for (std::size_t p = 0; p < document.parts.size(); ++p) {
                auto &part = document.parts[p];
                const auto &source = part.skeleton();
                if (!source || !source->bind_pose_verified) {
                    const auto issue = invalid(localization::message(
                        "message.character-preview.character_parts_require_a_verified_binding_skeleton"));
                    if (!available || !p) {
                        failure = issue;
                        return false;
                    }
                    part.placement_error = asset::DataDiagnostic{issue.code, issue.message};
                    continue;
                }
                if (!source->validate(failure)) {
                    return false;
                }
                part.bone_map.resize(source->bones.size());
                const auto key = [&](std::size_t i) {
                    return std::pair{i < source->ordinary_bone_count, identifier(source->bones[i].identifier)};
                };
                for (std::size_t i = 0; i < source->bones.size(); ++i) {
                    const auto found = registered.find(key(i));
                    if (found != registered.end()) {
                        owners[p].push_back(found->second);
                        continue;
                    }
                    owners[p].emplace_back(p, i);
                    const auto group = i < source->root_count ? 0 : i < source->ordinary_bone_count ? 1 : 2;
                    groups[group].emplace_back(p, i);
                }
                for (std::size_t i = 0; i < owners[p].size(); ++i) {
                    registered.try_emplace(key(i), owners[p][i]);
                }
            }

            asset::SkeletonData skeleton;
            skeleton.bind_pose_verified = true;
            for (std::size_t group = 0; group < groups.size(); ++group) {
                for (const auto &[p, i] : groups[group]) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (skeleton.bones.size() > UINT16_MAX) {
                        failure = invalid(localization::message(
                            "message.character-preview.composed_skeleton_exceeds_the_original_joint_range"));
                        return false;
                    }
                    auto &part = document.parts[p];
                    auto bone = part.skeleton()->bones[i];
                    if (bone.parent) {
                        const auto [model, joint] = owners[p][*bone.parent];
                        bone.parent = document.parts[model].bone_map[joint];
                        bone.reference_world =
                            animation::compose(skeleton.bones.at(*bone.parent).reference_world, bone.local);
                    }
                    part.bone_map[i] = static_cast<std::uint32_t>(skeleton.bones.size());
                    skeleton.bones.push_back(std::move(bone));
                    skeleton.root_count += group == 0;
                    skeleton.ordinary_bone_count += group != 2;
                }
            }
            constexpr std::array labels{"body", "head", "auxiliary"};
            for (std::size_t p = 0; p < document.parts.size(); ++p) {
                auto &part = document.parts[p];
                if (part.placement_error) {
                    continue;
                }
                const auto &source = *part.skeleton();
                for (std::size_t i = 0; i < owners[p].size(); ++i) {
                    const auto [model, joint] = owners[p][i];
                    part.bone_map[i] = document.parts[model].bone_map[joint];
                }
                if (source.root_count == 1 && owners[p].front().first != p) {
                    const auto &anchor = skeleton.bones[part.bone_map.front()];
                    part.mount = composition::PartMount{owners[p].front().first, anchor.identifier};
                    part.reference = animation::compose(
                        anchor.reference_world, animation::inverse(source.bones.front().reference_world));
                }
                for (auto frame : source.attachment_frames) {
                    frame.bone = part.bone_map[frame.bone];
                    skeleton.attachment_frames.push_back(std::move(frame));
                }
                document.scopes.push_back({labels[p], part.name(), part.bone_map});
            }
            if (!skeleton.validate(failure)) {
                return false;
            }
            document.skeleton = std::move(skeleton);
            return true;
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
        composition::ModelDocument out;
        out.identity = body_source->identity;
        out.selection = selection;
        out.name = selection.display_name;
        if (!logical_key(body, head, auxiliary ? &*auxiliary : nullptr, out.logical_key, operation_failure, stop)) {
            return false;
        }
        out.parts.push_back(std::move(body));
        out.parts.push_back(std::move(head));
        if (auxiliary) {
            out.parts.push_back(std::move(*auxiliary));
        }
        if (!bind_parts(out, available, operation_failure, stop) || !out.verify(operation_failure)) {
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

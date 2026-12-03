#include <qcodex/localization/message.hpp>
// 已证 body/head 零标签 DObj：保留原部件绑定，并按原生 duplicate pair 建立组合映射。
#include "roster.hpp"
#include <qcodex/animation/animation.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <map>
#include <set>
#include <format>

namespace qcodex::asset_readers::ff24::roster {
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
    } // namespace
    bool character_mounts(std::span<const asset::SkeletonData *const> sources,
        CharacterMountPlan &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (sources.size() != 2 || !sources[0] || !sources[1]) {
            failure = {"character_alignment_failed", "Native zero-tag character plan requires body and head skeletons"};
            return false;
        }
        using Owner = std::pair<std::size_t, std::size_t>;
        CharacterMountPlan result;
        result.references.resize(2);
        result.bone_maps.resize(2);
        std::vector<std::vector<Owner>> owners(2);
        std::map<std::pair<bool, std::string>, Owner> previous;
        std::uint64_t declared_ordinary = 0, declared_bones = 0;
        for (std::size_t part = 0; part < sources.size(); ++part) {
            if (!sources[part]->validate(failure)) {
                return false;
            }
            declared_ordinary += sources[part]->ordinary_bone_count;
            declared_bones += sources[part]->bones.size();
            if (declared_ordinary > 254 || declared_bones > 1024) {
                result.diagnostics.push_back({"native_character_bone_limit",
                    "Native DObj declared ordinary/client totals exceed 254/1024 before duplicate folding"});
                output = std::move(result);
                return true;
            }
            result.bone_maps[part].resize(sources[part]->bones.size(), UINT32_MAX);
            std::set<std::pair<bool, std::string>> local;
            for (std::size_t bone = 0; bone < sources[part]->bones.size(); ++bone) {
                const auto identity = std::pair{
                    bone < sources[part]->ordinary_bone_count, identifier(sources[part]->bones[bone].identifier)};
                if (!local.insert(identity).second) {
                    result.diagnostics.push_back({"unverified_character_duplicate_source",
                        std::format(
                            "Character part {} repeats native ID {} within one bone category", part, identity.second)});
                    output = std::move(result);
                    return true;
                }
                const auto found = previous.find(identity);
                owners[part].push_back(found == previous.end() ? Owner{part, bone} : found->second);
            }
            // 同一模型内部不产生 duplicate pair；只有后续 DObjModel 才查询前序模型。
            for (std::size_t bone = 0; bone < sources[part]->bones.size(); ++bone) {
                previous.try_emplace(std::pair{bone < sources[part]->ordinary_bone_count,
                                         identifier(sources[part]->bones[bone].identifier)},
                    owners[part][bone]);
            }
        }
        std::optional<asset::BoneTransform> head_reference;
        bool independent_root = false;
        for (std::size_t root = 0; root < sources[1]->root_count; ++root) {
            const auto [part, bone] = owners[1][root];
            if (part == 1) {
                independent_root = true;
                continue;
            }
            const auto reference = animation::compose(sources[part]->bones[bone].reference_world,
                animation::inverse(sources[1]->bones[root].reference_world));
            if (head_reference && !compatible(*head_reference, reference)) {
                result.diagnostics.push_back({"unverified_character_root_frames",
                    "Native head roots map to different body frames; no common source-model placement is prepared"});
                output = std::move(result);
                return true;
            }
            head_reference = reference;
        }
        if (independent_root && head_reference) {
            result.diagnostics.push_back({"unverified_character_root_frames",
                "Native head has both independent and melded roots; one model placement cannot represent both"});
            output = std::move(result);
            return true;
        }
        result.references[1] = head_reference.value_or(asset::BoneTransform{});
        if (head_reference) {
            const auto &anchor = sources[0]->bones[owners[1].front().second];
            result.head_mount = composition::PartMount{0, sources[1]->root_count == 1 ? anchor.identifier : ""};
        }
        std::vector<Owner> pending;
        for (std::size_t part = 0; part < sources.size(); ++part) {
            for (std::size_t bone = 0; bone < sources[part]->bones.size(); ++bone) {
                if (owners[part][bone] == Owner{part, bone}) {
                    pending.emplace_back(part, bone);
                }
            }
        }
        const auto category = [&](Owner owner) {
            const auto &source = *sources[owner.first];
            return !source.bones[owner.second].parent ? 0 : owner.second < source.ordinary_bone_count ? 1 : 2;
        };
        for (int group = 0; group < 3; ++group) {
            bool progress = true;
            while (progress) {
                progress = false;
                for (auto it = pending.begin(); it != pending.end();) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto [part, bone] = *it;
                    const auto &source = *sources[part];
                    const auto parent = source.bones[bone].parent
                        ? std::optional<Owner>{owners[part][*source.bones[bone].parent]}
                        : std::nullopt;
                    if (category(*it) != group ||
                        parent && result.bone_maps[parent->first][parent->second] == UINT32_MAX) {
                        ++it;
                        continue;
                    }
                    result.bone_maps[part][bone] = static_cast<std::uint32_t>(result.skeleton.bones.size());
                    auto value = source.bones[bone];
                    value.parent =
                        parent ? std::optional{result.bone_maps[parent->first][parent->second]} : std::nullopt;
                    value.reference_world = animation::compose(result.references[part], value.reference_world);
                    result.skeleton.bones.push_back(std::move(value));
                    result.skeleton.root_count += group == 0;
                    result.skeleton.ordinary_bone_count += group < 2;
                    it = pending.erase(it);
                    progress = true;
                }
            }
        }
        if (!pending.empty()) {
            result.diagnostics.push_back({"unverified_character_parent_map",
                "Native body/head duplicate map does not produce an ordinary-before-extra acyclic hierarchy"});
            output = std::move(result);
            return true;
        }
        for (std::size_t part = 0; part < sources.size(); ++part) {
            composition::AnimationScope scope{part ? "head" : "body", part ? "head" : "body", {}};
            for (std::size_t bone = 0; bone < sources[part]->bones.size(); ++bone) {
                const auto [owner_part, owner_bone] = owners[part][bone];
                result.bone_maps[part][bone] = result.bone_maps[owner_part][owner_bone];
                scope.bones.push_back(result.bone_maps[part][bone]);
            }
            result.scopes.push_back(std::move(scope));
            for (auto frame : sources[part]->attachment_frames) {
                frame.bone = result.bone_maps[part][frame.bone];
                result.skeleton.attachment_frames.push_back(std::move(frame));
            }
        }
        std::vector<asset::BoneTransform> rebuilt;
        for (std::size_t index = 0; index < result.skeleton.bones.size(); ++index) {
            const auto &bone = result.skeleton.bones[index];
            auto world = bone.parent ? animation::compose(rebuilt[*bone.parent], bone.local) : bone.local;
            if (!compatible(world, bone.reference_world)) {
                result.diagnostics.push_back({"unverified_character_bind_frame",
                    std::format(
                        "Canonical character bone {} cannot retain its native local/basis in the placed source frame",
                        bone.identifier)});
                output = std::move(result);
                return true;
            }
            rebuilt.push_back(world);
        }
        result.skeleton.bind_pose_verified = sources[0]->bind_pose_verified && sources[1]->bind_pose_verified;
        if (!result.skeleton.validate(failure)) {
            return false;
        }
        std::set<std::string> animated;
        // 4933e60 每个原生模型先 ordinary 后 client，共用同一首次 ID 表。
        for (std::size_t part = 0; part < sources.size(); ++part) {
            for (std::size_t bone = 0; bone < sources[part]->bones.size(); ++bone) {
                if (animated.insert(identifier(sources[part]->bones[bone].identifier)).second) {
                    result.animation_bones.push_back(result.bone_maps[part][bone]);
                }
            }
        }
        result.hierarchy_complete = true;
        output = std::move(result);
        return true;
    }
    bool assemble_character(const composition::CharacterSelection &selection,
        std::shared_ptr<const asset::SourceModel> body,
        std::shared_ptr<const asset::SourceModel> head,
        composition::ModelDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (!selection.validate(operation_failure)) {
            return false;
        }

        if (!body->model.validate(operation_failure)) {
            return false;
        }

        if (!head->model.validate(operation_failure)) {
            return false;
        }

        if (!body->lease->verify(operation_failure)) {
            return false;
        }

        if (!head->lease->verify(operation_failure)) {
            return false;
        }

        if (body->identity != head->identity || body->asset.catalog_id != head->asset.catalog_id ||
            body->asset.asset_id == head->asset.asset_id || body->asset.asset_id != selection.body_asset_id ||
            head->asset.asset_id != selection.head_asset_id || body->model.selected_lod != selection.lod ||
            head->model.selected_lod != selection.lod) {
            operation_failure = invalid(qcodex::localization::message(
                "message.character-preview.character_parts_have_incompatible_source_identities"));
            return false;
        }
        if (!body->model.skeleton || !head->model.skeleton || body->model.skeleton_diagnostic ||
            head->model.skeleton_diagnostic || body->model.lods[selection.lod].unavailable_reason ||
            head->model.lods[selection.lod].unavailable_reason) {
            operation_failure = invalid(qcodex::localization::message(
                "message.character-preview.character_part_lacks_an_available_reference_skeleton"));
            return false;
        }
        const std::array<const asset::SkeletonData *, 2> sources{&*body->model.skeleton, &*head->model.skeleton};
        CharacterMountPlan plan;
        if (!character_mounts(sources, plan, operation_failure, stop)) {
            return false;
        }
        if (!plan.hierarchy_complete) {
            operation_failure = plan.diagnostics.empty()
                ? diagnostics::Failure{"character_alignment_failed",
                      "Native zero-tag character hierarchy is incomplete"}
                : diagnostics::Failure{plan.diagnostics.front().code, plan.diagnostics.front().message};
            return false;
        }
        composition::ModelDocument out;
        out.identity = body->identity;
        out.selection = selection;
        out.name = selection.display_name;
        out.skeleton = std::move(plan.skeleton);
        out.scopes = std::move(plan.scopes);
        out.scopes.push_back(
            {"ff24:dobj-animation-map", "Native body/head animation mapping", std::move(plan.animation_bones)});
        crypto::Sha256 read_1;
        if (!crypto::Sha256::open(read_1, operation_failure)) {
            return false;
        }
        crypto::Sha256 digest = std::move(read_1);
        for (const auto &value : {std::string("iw24-character-native-zero-tag-v2"),
                 body->asset.asset_id,
                 head->asset.asset_id,
                 body->input_sha256,
                 head->input_sha256}) {
            const auto length = std::uint64_t(value.size());
            if (!digest.append(std::as_bytes(std::span(&length, 1)), operation_failure, stop)) {
                return false;
            }

            if (!digest.append(std::as_bytes(std::span(value)), operation_failure, stop)) {
                return false;
            }
        }
        std::string read_2;
        if (!digest.finish(read_2, operation_failure, stop)) {
            return false;
        }
        out.logical_key = "character:" + std::move(read_2);
        out.parts.push_back({std::move(body), plan.references[0], std::move(plan.bone_maps[0])});
        out.parts.push_back({std::move(head), plan.references[1], std::move(plan.bone_maps[1])});
        out.parts.back().mount = std::move(plan.head_mount);
        if (!out.verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::roster

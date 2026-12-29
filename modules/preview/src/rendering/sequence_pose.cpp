#include "part_skin.hpp"
#include <qcodex/animation/skinning.hpp>
#include <algorithm>
#include <qcodex/diagnostics/cancellation.hpp>
#include <cmath>
namespace qcodex::preview {
    namespace {
        std::vector<asset::BoneTransform> reference(const asset::SkeletonData &skeleton) {
            std::vector<asset::BoneTransform> out;
            for (const auto &bone : skeleton.bones) {
                out.push_back(bone.reference_world);
            }
            return out;
        }
    }
    bool prepare_skeleton_pose(const asset::SkeletonData &skeleton,
        std::span<const asset::BoneTransform> worlds,
        pipeline::GeometryPose &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (stop.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        animation::SkinningPalette palette;
        if (!animation::SkinningPalette::open(reference(skeleton), worlds, palette, operation_failure)) {
            return false;
        }
        pipeline::GeometryPose pose;
        if (!palette.matrices(pose.joints, operation_failure) ||
            !pipeline::prepare_pose_skeleton(skeleton, worlds, pose.skeleton, operation_failure, stop)) {
            return false;
        }
        const auto rotations = palette.rotations();
        for (std::size_t n = 0; n < pose.joints.size(); ++n) {
            for (std::size_t component = 0; component < 4; ++component) {
                pose.joints[n][component * 4 + 3] = rotations[n][component];
            }
        }
        operation_output = std::move(pose);
        return true;
    }

    bool evaluate_model_pose(const asset::SourceModel &model,
        const asset::SourceAnimation &source,
        const animation::Binding &binding,
        asset::AnimPlaybackMode mode,
        double time,
        std::shared_ptr<const pipeline::GeometryPose> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        diagnostics::Failure *skin_issue) {
        if (!model.lease->verify(operation_failure)) {
            return false;
        }

        if (!source.lease->verify(operation_failure)) {
            return false;
        }

        if (!model.model.skeleton || !model.model.skeleton->bind_pose_verified || model.identity != source.identity ||
            !std::isfinite(time)) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                "Animation rendering requires a matching verified model skeleton and finite time"};
            return false;
        }
        const auto &skeleton = *model.model.skeleton;
        const auto &animation = source.data.animation;
        // SourceService / 预览归档在发布不可变来源前已校验完整轨道表，不在每帧重复扫描。
        if (std::ranges::find(animation.capabilities.playback_modes, mode) ==
            animation.capabilities.playback_modes.end()) {
            operation_failure = diagnostics::Failure{
                "animation_mode_unavailable", "The animation does not declare the requested playback mode"};
            return false;
        }
        const auto frame =
            static_cast<float>((std::clamp)(time * animation.framerate, 0., double(animation.numframes)));
        animation::Sample sampled;
        if (!animation::sample_at(animation, frame, sampled, operation_failure)) {
            return false;
        }
        qcodex::animation::Pose evaluated;
        if (!animation::evaluate(skeleton, binding, sampled, mode, evaluated, operation_failure)) {
            return false;
        }
        if (skin_issue) {
            *skin_issue = {};
            animation::SkinningPalette palette;
            if (!animation::SkinningPalette::open(reference(skeleton), evaluated.worlds, palette, operation_failure)) {
                return false;
            }
            for (const auto &mesh : model.model.meshes) {
                if (mesh.skin) {
                    std::vector<asset::Vec3> deformed;
                    std::vector<asset::Vec4> frames;
                    if (!palette.deform_positions(mesh.positions,
                            *mesh.skin,
                            deformed,
                            *skin_issue,
                            animation::SkinningMethod::source,
                            stop,
                            &frames)) {
                        if (skin_issue->kind == diagnostics::FailureKind::cancelled) {
                            operation_failure = *skin_issue;
                            return false;
                        }
                        break;
                    }
                }
            }
        }
        auto pose = std::make_shared<pipeline::GeometryPose>();
        if (!prepare_skeleton_pose(skeleton, evaluated.worlds, *pose, operation_failure, stop) ||
            !model.lease->verify(operation_failure) || !source.lease->verify(operation_failure)) {
            return false;
        }
        operation_output = std::shared_ptr<const pipeline::GeometryPose>(std::move(pose));
        return true;
    }

    bool evaluate_sequence_pose(sequence::EvaluationWorkspace &workspace,
        float time,
        bool playing,
        std::shared_ptr<const pipeline::GeometryPose> &operation_output,
        diagnostics::Failure &operation_failure) {
        return evaluate_sequence_pose(workspace, [time, playing] {
            return SequencePosePosition{time, playing};
        }, operation_output, operation_failure);
    }

    bool evaluate_sequence_pose(sequence::EvaluationWorkspace &workspace,
        const std::function<SequencePosePosition()> &read_clock,
        std::shared_ptr<const pipeline::GeometryPose> &operation_output,
        diagnostics::Failure &operation_failure) {
        const auto &playback = workspace.playback();
        if (!playback.scene) {
            operation_failure = {"invalid_sequence", "The sequence pose has no verified scene"};
            return false;
        }
        if (!playback.scene->verify(operation_failure)) {
            return false;
        }
        for (const auto &clip : playback.clips) {
            if (!clip.source->lease->verify(operation_failure)) {
                return false;
            }
        }
        // 避免用物理输入复核前的旧设备位置求值。以下计算仅访问已拥有的不可变副本。
        const auto [time, playing] = read_clock();
        if (!workspace.evaluate(time, playing, operation_failure)) {
            return false;
        }
        auto pose = std::make_shared<pipeline::GeometryPose>();
        if (!prepare_skeleton_pose(playback.scene->skeleton, workspace.worlds(), *pose, operation_failure)) {
            return false;
        }
        PartSkin skin;
        for (const auto &rig : playback.scene->objects) {
            const auto &model = *playback.scene->sources[rig.source].model;
            for (const auto &part : model.parts) {
                if (!skin.append(model, part, &rig, workspace.worlds().size(), operation_failure)) {
                    return false;
                }
            }
        }
        if (!skin.extend(workspace.worlds(), pose->joints, operation_failure)) {
            return false;
        }
        const auto hidden = workspace.hidden_bone_roots();
        if (!hidden.empty()) {
            for (const auto target : playback.visibility_targets) {
                for (std::optional<std::uint32_t> bone = target; bone; bone = playback.scene->bone_parents[*bone]) {
                    if (std::ranges::binary_search(hidden, *bone)) {
                        pose->hidden_bones.push_back(target);
                        break;
                    }
                }
            }
        }
        operation_output = std::shared_ptr<const pipeline::GeometryPose>(std::move(pose));
        return true;
    }
    static bool animation_bounds(const asset::ModelGeometry &model,
        const PartSkin &skin,
        const asset::SourceAnimation &source,
        const animation::Binding &binding,
        asset::AnimPlaybackMode mode,
        render::SpatialBounds &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (!source.lease->verify(operation_failure) || !source.data.validate(operation_failure)) {
            return false;
        }
        if (!model.skeleton || !model.skeleton->bind_pose_verified ||
            std::ranges::find(source.data.animation.capabilities.playback_modes, mode) ==
                source.data.animation.capabilities.playback_modes.end()) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                "Animation bounds require a matching verified skeleton and declared playback mode"};
            return false;
        }
        const auto &doc = source.data.animation;
        const auto &skeleton = *model.skeleton;
        if (skeleton.bones.empty()) {
            operation_failure = diagnostics::Failure{"invalid_content", "Animation bounds require bones"};
            return false;
        }
        const auto steps = std::uint64_t(doc.numframes) * 4;
        const auto count = steps + 1;
        std::uint64_t vertices = 0;
        for (const auto &mesh : model.meshes) {
            vertices += mesh.positions.size();
        }
        if (steps > UINT32_MAX || count > 1'000'001 || vertices && count > 250'000'000 / vertices ||
            count > 25'000'000 / skeleton.bones.size() ||
            !doc.curves.empty() && count > 25'000'000 / doc.curves.size()) {
            operation_failure = diagnostics::Failure{"animation_bounds_limit",
                qcodex::localization::message(
                    "message.pose-worker.the_full_animation_range_exceeds_the_original_sampling_work_limit")};
            return false;
        }
        render::SpatialBounds out{{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
        auto bind = reference(skeleton);
        bind.insert(bind.end(), skin.bind.begin(), skin.bind.end());
        const auto include = [&](asset::Vec3 p, diagnostics::Failure &operation_failure) -> bool {
            for (std::size_t a = 0; a < 3; ++a) {
                if (!std::isfinite(p[a])) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.pose-worker.the_animation_range_contains_non_finite_vertices")};
                    return false;
                }
                out.min[a] = (std::min)(out.min[a], p[a]);
                out.max[a] = (std::max)(out.max[a], p[a]);
            }
            return true;
        };
        for (const auto &mesh : model.meshes) {
            if (mesh.skin && !mesh.skin->validate(mesh.positions.size(), bind.size(), operation_failure)) {
                return false;
            }
            if (mesh.skin && mesh.skin->reference_pose_only) {
                operation_failure = diagnostics::Failure{
                    mesh.skin->reference_pose_only->reason, mesh.skin->reference_pose_only->message};
                return false;
            }
        }
        animation::Sample sampled;
        animation::Evaluator evaluator(skeleton);
        animation::Pose evaluated;
        for (std::uint64_t step = 0; step <= steps; ++step) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (!animation::sample_at(doc, float(step) / 4, sampled, operation_failure)) {
                return false;
            }
            if (!evaluator.evaluate(binding, sampled, mode, evaluated, operation_failure)) {
                return false;
            }
            qcodex::animation::SkinningPalette palette;
            evaluated.worlds.reserve(bind.size());
            for (const auto owner : skin.owners) {
                evaluated.worlds.push_back(evaluated.worlds[owner]);
            }
            if (!animation::SkinningPalette::open(bind, evaluated.worlds, palette, operation_failure)) {
                return false;
            }
            for (const auto &mesh : model.meshes) {
                std::vector<asset::Vec3> deformed;
                if (mesh.skin &&
                    !palette.deform_positions(mesh.positions,
                        *mesh.skin,
                        deformed,
                        operation_failure,
                        animation::SkinningMethod::source,
                        stop)) {
                    return false;
                }
                const auto &positions = mesh.skin ? deformed : mesh.positions;
                for (std::size_t n = 0; n < positions.size(); ++n) {
                    if ((n & 1023) == 0 && stop.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (!include(positions[n], operation_failure)) {
                        return false;
                    }
                }
            }
        }
        if (!render::display_normalization(out)) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.pose-worker.the_full_animation_range_has_no_finite_nonzero_geometry_bounds")};
            return false;
        }
        if (stop.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!source.lease->verify(operation_failure)) {
            return false;
        }
        operation_output = std::move(out);
        return true;
    }

    bool prepare_animation_bounds(const asset::SourceModel &model,
        const asset::SourceAnimation &source,
        const animation::Binding &binding,
        asset::AnimPlaybackMode mode,
        render::SpatialBounds &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (!model.lease->verify(failure)) {
            return false;
        }
        if (model.identity != source.identity) {
            failure = {"identity_mismatch", "Animation and model have different source identities"};
            return false;
        }
        render::SpatialBounds bounds;
        if (!animation_bounds(model.model, {}, source, binding, mode, bounds, failure, stop) ||
            !model.lease->verify(failure)) {
            return false;
        }
        output = bounds;
        return true;
    }

    bool evaluate_model_pose(const composition::ModelDocument &model,
        const asset::SourceAnimation &source,
        const animation::Binding &binding,
        asset::AnimPlaybackMode mode,
        double time,
        std::shared_ptr<const pipeline::GeometryPose> &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        diagnostics::Failure *skin_issue) {
        if (!model.verify(failure) || !source.lease->verify(failure)) {
            return false;
        }
        if (!model.skeleton || !model.skeleton->bind_pose_verified || model.identity != source.identity ||
            !std::isfinite(time)) {
            failure = {"invalid_render_input", "动画需要来源匹配且参考姿态已核验的模型配置"};
            return false;
        }
        const auto &document = source.data.animation;
        if (std::ranges::find(document.capabilities.playback_modes, mode) ==
            document.capabilities.playback_modes.end()) {
            failure = {"animation_mode_unavailable", "该动画尚未声明当前采样模式，不能播放此分支"};
            return false;
        }
        animation::Sample sample;
        animation::Pose evaluated;
        if (!animation::sample_at(document,
                float(std::clamp(time * document.framerate, 0., double(document.numframes))),
                sample,
                failure) ||
            !animation::evaluate(*model.skeleton, binding, sample, mode, evaluated, failure)) {
            return false;
        }
        if (skin_issue) {
            *skin_issue = {};
            for (const auto &part : model.parts) {
                for (const auto &mesh : part.meshes()) {
                    if (mesh.skin && mesh.skin->reference_pose_only) {
                        *skin_issue = {mesh.skin->reference_pose_only->reason, mesh.skin->reference_pose_only->message};
                    }
                }
            }
        }
        auto pose = std::make_shared<pipeline::GeometryPose>();
        PartSkin skin;
        for (const auto &part : model.parts) {
            if (!skin.append(model, part, nullptr, evaluated.worlds.size(), failure)) {
                return false;
            }
        }
        if (!prepare_skeleton_pose(*model.skeleton, evaluated.worlds, *pose, failure, stop) ||
            !skin.extend(evaluated.worlds, pose->joints, failure) || !model.verify(failure) ||
            !source.lease->verify(failure)) {
            return false;
        }
        output = std::move(pose);
        return true;
    }

    bool prepare_animation_bounds(const composition::ModelDocument &model,
        const asset::SourceAnimation &source,
        const animation::Binding &binding,
        asset::AnimPlaybackMode mode,
        render::SpatialBounds &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (!model.verify(failure)) {
            return false;
        }
        if (model.identity != source.identity || !model.skeleton) {
            failure = {"identity_mismatch", "动画与模型配置的来源或骨架不匹配"};
            return false;
        }
        asset::ModelGeometry geometry;
        geometry.skeleton = model.skeleton;
        PartSkin skin;
        for (const auto &part : model.parts) {
            if (part.placement_error) {
                continue;
            }
            const auto first = skin.bind.size();
            if (!skin.append(model, part, nullptr, model.skeleton->bones.size(), failure)) {
                return false;
            }
            for (const auto &original : part.meshes()) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                asset::MeshData mesh;
                mesh.positions.reserve(original.positions.size());
                for (const auto &position : original.positions) {
                    auto point = animation::rotate(part.reference.rotation, position);
                    for (std::size_t a = 0; a < 3; ++a) {
                        point[a] += part.reference.translation[a];
                    }
                    mesh.positions.push_back(point);
                }
                if (original.skin) {
                    mesh.skin = original.skin;
                    for (auto &joints : mesh.skin->joints) {
                        for (auto &joint : joints) {
                            if (joint >= part.bone_map.size() || part.bone_map[joint] > UINT16_MAX) {
                                failure = {"invalid_bone_map", "配置的蒙皮骨骼映射超出已核验范围"};
                                return false;
                            }
                            joint = static_cast<std::uint16_t>(first == skin.bind.size()
                                    ? part.bone_map[joint]
                                    : model.skeleton->bones.size() + first + joint);
                        }
                    }
                } else if (model.rigid_parts_follow_roots && !part.bone_map.empty()) {
                    mesh.skin.emplace();
                    mesh.skin->joints.resize(mesh.positions.size(),
                        {static_cast<std::uint16_t>(part.bone_map.front()), 0, 0, 0, 0, 0, 0, 0});
                    mesh.skin->weights.resize(mesh.positions.size(), {1, 0, 0, 0, 0, 0, 0, 0});
                }
                geometry.meshes.push_back(std::move(mesh));
            }
        }
        render::SpatialBounds bounds;
        if (!animation_bounds(geometry, skin, source, binding, mode, bounds, failure, stop) || !model.verify(failure)) {
            return false;
        }
        output = bounds;
        return true;
    }

} // namespace qcodex::preview

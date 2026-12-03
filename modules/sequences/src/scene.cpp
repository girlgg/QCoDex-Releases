#include <qcodex/localization/message.hpp>
#include <qcodex/sequences/scene.hpp>
#include <qcodex/sequences/timeline.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <numeric>
#include <set>

namespace qcodex::sequence {
    namespace {
        diagnostics::Failure invalid(localization::Text message) {
            return diagnostics::Failure{"invalid_sequence", message};
        }

        bool verified(const composition::ModelDocument &model) {
            return model.skeleton && model.skeleton->bind_pose_verified;
        }

        std::optional<float> event_time(const asset::AnimDocument &doc, std::string_view marker) {
            const auto matches = [&](const auto &event) {
                return event.identifier && *event.identifier == marker;
            };
            const auto event = std::ranges::find_if(doc.events, matches);
            if (event == doc.events.end() || !std::isfinite(event->seconds) || event->seconds < 0 ||
                event->seconds > doc.duration_secs() ||
                std::find_if(event + 1, doc.events.end(), matches) != doc.events.end()) {
                return {};
            }
            return event->seconds;
        }

        std::optional<std::array<WeightKey, 4>> bind_event_keys(
            const std::array<std::string, 4> &markers, const asset::AnimDocument &doc) {
            std::array<WeightKey, 4> keys;
            constexpr std::array<float, 4> values{0.f, 1.f, 1.f, 0.f};
            for (std::size_t n = 0; n < markers.size(); ++n) {
                const auto seconds = event_time(doc, markers[n]);
                if (!seconds) {
                    return {};
                }
                keys[n] = {*seconds, values[n]};
            }
            if (keys[0].time >= keys[1].time || keys[2].time >= keys[3].time ||
                (keys[1].time > keys[2].time && keys[3].time > keys[0].time)) {
                return {};
            }
            std::ranges::stable_sort(keys, {}, &WeightKey::time);
            return keys;
        }

        std::optional<BoundEventWeight> bind_event_weight(
            const EventWeight &binding, std::span<const BoundClip> clips) {
            const auto source = std::ranges::find_if(clips, [&](const auto &clip) {
                return clip.clip.id == binding.source_clip;
            });
            if (source != clips.end()) {
                if (const auto keys = bind_event_keys(binding.markers, source->source->data.animation)) {
                    return BoundEventWeight{std::size_t(source - clips.begin()), *keys};
                }
            }
            return {};
        }

        /** @brief 从具备普通时钟的片段向后展开，使源缺失和循环依赖不进入求值。 */
        void bind_sampling_order(Playback &playback) {
            auto &order = playback.sampling_order;
            auto &clips = playback.clips;
            std::vector<std::vector<std::size_t>> dependents(clips.size());
            std::map<std::uint64_t, std::size_t> ids;
            for (std::size_t n = 0; n < clips.size(); ++n) {
                ids.emplace(clips[n].clip.id, n);
            }
            for (std::size_t n = 0; n < clips.size(); ++n) {
                const auto &sampling = clips[n].clip.event_sample;
                if (!sampling) {
                    order.push_back(n);
                    continue;
                }
                const auto source = ids.find(sampling->source_clip);
                if (source == ids.end()) {
                    continue;
                }
                const auto seconds = event_time(clips[source->second].source->data.animation, sampling->marker);
                if (seconds) {
                    clips[n].event_sample = BoundEventSample{source->second, *seconds};
                    dependents[source->second].push_back(n);
                }
            }
            std::vector<bool> ordered(clips.size());
            for (std::size_t n = 0; n < order.size(); ++n) {
                const auto clip = order[n];
                ordered[clip] = true;
                order.append_range(dependents[clip]);
            }
            for (std::size_t n = 0; n < clips.size(); ++n) {
                if (!ordered[n]) {
                    playback.diagnostics.push_back({"event_sample_unavailable",
                        clips[n].clip.label + ": " + localization::message("message.scene.event_sample_unavailable")});
                }
            }
        }

        std::optional<std::uint32_t> rig_bone(const Scene &scene, std::uint64_t object, std::string_view identifier) {
            const auto rig = std::ranges::find(scene.objects, object, &ObjectRig::id);
            if (rig == scene.objects.end()) {
                return {};
            }
            std::optional<std::uint32_t> result;
            for (const auto bone : rig->bone_map) {
                if (scene.skeleton.bones[bone].identifier == identifier) {
                    if (result) {
                        return {};
                    }
                    result = bone;
                }
            }
            return result;
        }

        std::optional<BoundBoneVisibility> bind_bone_visibility(const Scene &scene,
            const asset::AnimDocument &doc,
            std::size_t clip,
            const BoneVisibility &rule) {
            const auto bone = rig_bone(scene, rule.object, rule.bone);
            if (!bone) {
                return {};
            }
            BoundBoneVisibility bound{clip, *bone, rule.initially_visible, {}};
            std::set<std::string_view> matched;
            for (const auto &event : doc.events) {
                if (!event.identifier) {
                    continue;
                }
                const auto marker = std::ranges::find(rule.markers, *event.identifier, &VisibilityMarker::marker);
                if (marker != rule.markers.end()) {
                    bound.keys.push_back({event.seconds, marker->visible});
                    matched.insert(marker->marker);
                }
            }
            if (matched.size() != rule.markers.size()) {
                return {};
            }
            std::ranges::stable_sort(bound.keys, {}, &BoundBoneVisibility::Key::time);
            return bound;
        }

        /** @brief 仅折叠优先部件能唯一定位的键，同时保留组装其它部件的候选。 */
        std::optional<std::vector<std::uint32_t>> preferred_binding_bones(const Scene &scene,
            std::span<const std::uint32_t> bones,
            const BindingPreference &preference) {
            const auto rig = std::ranges::find(scene.objects, preference.object, &ObjectRig::id);
            if (rig == scene.objects.end()) {
                return {};
            }
            const auto scope = std::ranges::find(rig->scopes, preference.scope, &composition::AnimationScope::id);
            if (scope == rig->scopes.end()) {
                return {};
            }
            const std::set<std::uint32_t> allowed(bones.begin(), bones.end());
            std::map<std::string_view, std::optional<std::uint32_t>> winners;
            for (const auto bone : scope->bones) {
                const auto &key = scene.skeleton.bones[bone].identifier;
                if (!key.empty() && allowed.contains(bone)) {
                    const auto [entry, inserted] = winners.emplace(key, bone);
                    if (!inserted && entry->second != bone) {
                        entry->second.reset();
                    }
                }
            }
            std::vector<std::uint32_t> result;
            result.reserve(bones.size());
            for (const auto bone : bones) {
                const auto winner = winners.find(scene.skeleton.bones[bone].identifier);
                if (winner == winners.end() || !winner->second || *winner->second == bone) {
                    result.push_back(bone);
                }
            }
            return result;
        }

        std::optional<BoundTwoBoneIk> bind_two_bone_ik(const TwoBoneIk &ik, const Playback &playback) {
            const auto source = std::ranges::find_if(playback.clips, [&](const auto &clip) {
                return clip.clip.id == ik.source_clip;
            });
            if (source == playback.clips.end()) {
                return {};
            }
            const auto &scene = *playback.scene;
            BoundTwoBoneIk result{std::size_t(source - playback.clips.begin()), {}, {}, {}, {}};
            for (std::size_t n = 0; n < result.chain.size(); ++n) {
                const auto bone = rig_bone(scene, ik.object, ik.chain[n]);
                if (!bone || (n && scene.bone_parents[*bone] != result.chain[n - 1])) {
                    return {};
                }
                result.chain[n] = *bone;
            }
            const auto controlling_joint = [&](std::uint32_t bone) -> std::optional<std::size_t> {
                for (auto parent = std::optional{bone}; parent; parent = scene.bone_parents[*parent]) {
                    if (std::ranges::find(result.world_pins, *parent) != result.world_pins.end()) {
                        return {};
                    }
                    const auto joint = std::ranges::find(result.chain, *parent);
                    if (joint != result.chain.end()) {
                        return joint - result.chain.begin();
                    }
                }
                return {};
            };
            std::vector<std::uint32_t> pins;
            for (const auto &identifier : ik.world_pins) {
                const auto bone = rig_bone(scene, ik.object, identifier);
                if (!bone || std::ranges::find(result.chain, *bone) != result.chain.end() ||
                    !controlling_joint(*bone)) {
                    return {};
                }
                pins.push_back(*bone);
            }
            result.world_pins = std::move(pins);
            for (const auto &target : ik.targets) {
                const auto bone = rig_bone(scene, target.object, target.bone);
                if (!bone || controlling_joint(*bone) ||
                    std::ranges::find(result.targets, *bone, &BoundIkTarget::bone) != result.targets.end()) {
                    return {};
                }
                std::optional<std::array<WeightKey, 4>> keys;
                if (target.markers) {
                    keys = bind_event_keys(*target.markers, source->source->data.animation);
                    if (!keys) {
                        return {};
                    }
                }
                result.targets.push_back({*bone, target.weight, keys});
            }
            for (std::uint32_t bone = 0; bone < scene.bone_parents.size(); ++bone) {
                if (const auto joint = controlling_joint(bone); joint && result.chain[*joint] != bone) {
                    result.descendants[*joint].push_back(bone);
                }
            }
            return result;
        }

        /** @brief 以已挂接姿态混合世界目标，并按每节关节的变化传播到其附着子树。 */
        bool apply_two_bone_ik(const BoundTwoBoneIk &ik,
            float source_seconds,
            float clip_weight,
            std::span<asset::BoneTransform> worlds,
            std::optional<std::uint32_t> inspected_bone,
            animation::BonePoseTrace *trace) {
            asset::BoneTransform blended{{}, {}};
            asset::Vec4 reference{};
            float sum = 0;
            const bool inspect = trace && std::ranges::find(ik.chain, *inspected_bone) != ik.chain.end();
            animation::IkPoseTrace details;
            for (const auto &target : ik.targets) {
                const float weight = target.weight * (target.keys ? weight_at(*target.keys, source_seconds, 0) : 1);
                if (inspect) {
                    details.target_weights.push_back(weight);
                }
                if (weight <= 0) {
                    continue;
                }
                const auto &pose = worlds[target.bone];
                if (!sum) {
                    reference = pose.rotation;
                }
                const auto dot = std::inner_product(reference.begin(), reference.end(), pose.rotation.begin(), 0.f);
                const auto sign = dot < 0 ? -1.f : 1.f;
                for (std::size_t n = 0; n < pose.rotation.size(); ++n) {
                    blended.rotation[n] += pose.rotation[n] * weight * sign;
                }
                sum += weight;
                for (std::size_t n = 0; n < pose.translation.size(); ++n) {
                    blended.translation[n] = std::lerp(blended.translation[n], pose.translation[n], weight / sum);
                }
            }
            if (sum <= 0) {
                return false;
            }
            blended.rotation = animation::normalize_rotation(blended.rotation);
            const auto amount = (std::min)(1.f, sum) * clip_weight;
            std::array joints{worlds[ik.chain[0]], worlds[ik.chain[1]], worlds[ik.chain[2]]};
            if (!animation::solve_two_bone_ik(joints, blended, amount)) {
                return false;
            }
            if (inspect) {
                details.before_world = worlds[*inspected_bone];
                details.target_world = blended;
                details.weight = amount;
                trace->ik.push_back(std::move(details));
            }
            for (std::size_t n = 0; n < joints.size(); ++n) {
                auto &joint = worlds[ik.chain[n]];
                const auto delta = animation::compose(joints[n], animation::inverse(joint));
                joint = joints[n];
                for (const auto child : ik.descendants[n]) {
                    worlds[child] = animation::compose(delta, worlds[child]);
                }
            }
            return true;
        }
    } // namespace

    bool assemble(const Project &project,
        std::vector<ObjectSource> sources,
        Scene &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        ObjectOrder graph;
        if (!project.validate(operation_failure, &graph)) {
            return false;
        }

        if (project.objects.empty() || project.objects.size() > 65535 || sources.size() != project.objects.size()) {
            operation_failure = invalid(qcodex::localization::message("message.scene.invalid_sequence_model_count"));
            return false;
        }
        Scene result;
        result.sources = std::move(sources);
        auto &skeleton = result.skeleton;
        skeleton.bind_pose_verified = true;
        std::vector<ObjectRig> rigs;
        std::vector<std::optional<std::pair<std::size_t, std::uint32_t>>> parents(project.objects.size());
        for (std::size_t n = 0; n < project.objects.size(); ++n) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &object = project.objects[n];
            auto &source = result.sources[n];
            if (source.id != object.id || !source.model || source.model->identity != project.identity ||
                source.model->selection != object.source || source.model->parts.empty()) {
                operation_failure =
                    invalid(qcodex::localization::message("message.scene.sequence_objects_do_not_match_model_sources"));
                return false;
            }
            if (!source.model->verify(operation_failure)) {
                return false;
            }

            if (source.model->skeleton) {
                if (!source.model->skeleton->validate(operation_failure)) {
                    return false;
                }
            }
            const auto root = static_cast<std::uint32_t>(skeleton.bones.size());
            asset::Bone bone;
            bone.identifier = "scene-instance:" + std::to_string(object.id);
            bone.name = object.label;
            skeleton.bones.push_back(std::move(bone));
            ObjectRig rig;
            rig.id = object.id;
            rig.source = n;
            rig.root = root;
            rig.local = object.transform;
            if (verified(*source.model)) {
                rig.bone_map.resize(source.model->skeleton->bones.size());
            }
            rigs.push_back(std::move(rig));
        }
        skeleton.root_count = skeleton.ordinary_bone_count = static_cast<std::uint32_t>(rigs.size());
        for (std::size_t n = 0; n < rigs.size(); ++n) {
            if (const auto &mount = project.objects[n].mount) {
                const auto p = *graph.parents[n];
                const auto &model = *result.sources[p].model;
                if (!verified(model)) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.scene.the_attachment_parent_has_no_verified_skeleton"));
                    return false;
                }
                std::vector<std::uint32_t> candidates;
                if (model.scopes.empty()) {
                    candidates.resize(model.skeleton->bones.size());
                    std::iota(candidates.begin(), candidates.end(), 0u);
                } else {
                    const auto scope = std::ranges::find(model.scopes, mount->scope, &composition::AnimationScope::id);
                    if (scope == model.scopes.end()) {
                        operation_failure = invalid(qcodex::localization::message(
                            "message.scene.the_current_model_has_no_specified_attachment_component"));
                        return false;
                    }
                    candidates = scope->bones;
                }
                std::optional<std::uint32_t> match;
                for (const auto b : candidates) {
                    if (model.skeleton->bones.at(b).identifier == mount->bone) {
                        if (match) {
                            operation_failure = invalid(qcodex::localization::message(
                                "message.scene.attachment_bone_identity_is_not_unique_within_the_parent_object"));
                            return false;
                        }
                        match = static_cast<std::uint32_t>(b);
                    }
                }
                if (!match) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.scene.attachment_bone_identity_does_not_exist"));
                    return false;
                }
                parents[n] = std::pair{p, *match};
            }
        }
        const auto &order = graph.order;
        for (const auto n : order) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            auto &rig = rigs[n];
            rig.reference = rig.local;
            if (parents[n]) {
                const auto [p, b] = *parents[n];
                rig.reference = animation::compose(
                    animation::compose(rigs[p].reference, result.sources[p].model->skeleton->bones[b].reference_world),
                    rig.local);
            }
            if (!rig.reference.validate(operation_failure)) {
                return false;
            }

            skeleton.bones[*rig.root].reference_world = rig.reference;
        }
        // All source roots, then ordinary children, then additional bones.
        for (int group = 0; group < 3; ++group) {
            for (auto &rig : rigs) {
                if (rig.bone_map.empty()) {
                    continue;
                }
                const auto &source = *result.sources[rig.source].model->skeleton;
                for (std::size_t b = 0; b < source.bones.size(); ++b) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const auto category = !source.bones[b].parent ? 0 : b < source.ordinary_bone_count ? 1 : 2;
                    if (category != group) {
                        continue;
                    }
                    if (skeleton.bones.size() >= 65536) {
                        operation_failure = invalid(qcodex::localization::message(
                            "message.scene.scene_skeleton_exceeds_the_original_u16_range"));
                        return false;
                    }
                    rig.bone_map[b] = static_cast<std::uint32_t>(skeleton.bones.size());
                    skeleton.bones.push_back(source.bones[b]);
                }
            }
        }
        for (auto &rig : rigs) {
            if (!rig.bone_map.empty()) {
                const auto &source = *result.sources[rig.source].model->skeleton;
                skeleton.root_count += source.root_count;
                skeleton.ordinary_bone_count += source.ordinary_bone_count;
                for (std::size_t b = 0; b < source.bones.size(); ++b) {
                    auto &copied = skeleton.bones[rig.bone_map[b]];
                    copied.parent =
                        source.bones[b].parent ? std::optional{rig.bone_map[*source.bones[b].parent]} : std::nullopt;
                    copied.reference_world = animation::compose(rig.reference, source.bones[b].reference_world);
                }
                rig.bones = rig.bone_map;
                const auto &declared = result.sources[rig.source].model->scopes;
                if (declared.empty()) {
                    rig.scopes.push_back({"model", project.objects[rig.source].label, rig.bone_map});
                } else {
                    for (const auto &scope : declared) {
                        composition::AnimationScope mapped{scope.id, scope.label, {}};
                        for (const auto bone : scope.bones) {
                            mapped.bones.push_back(rig.bone_map.at(bone));
                        }
                        rig.scopes.push_back(std::move(mapped));
                    }
                }
            } else {
                result.diagnostics.push_back({"skeleton_unavailable",
                    qcodex::localization::message(
                        "message.scene.object_has_no_verified_skeleton_and_moves_only_as_a_rigid_object",
                        {std::to_string(rig.id)})});
            }
            rig.bones.push_back(*rig.root);
            if (parents[rig.source]) {
                const auto [p, b] = *parents[rig.source];
                rig.mount_bone = rigs[p].bone_map[b];
            }
        }
        if (!skeleton.validate(operation_failure)) {
            return false;
        }

        for (const auto n : order) {
            auto &rig = rigs[n];
            std::string_view driven_root;
            if (rig.mount_bone) {
                const auto &mount = *project.objects[n].mount;
                if (mount.driven_root) {
                    driven_root = *mount.driven_root;
                    if (std::ranges::count_if(rig.bone_map, [&](std::uint32_t bone) {
                        const auto &native = skeleton.bones[bone];
                        return !native.parent && native.identifier == driven_root;
                    }) != 1) {
                        operation_failure = invalid(localization::message("message.scene.driven_root_unavailable"));
                        return false;
                    }
                } else {
                    driven_root = skeleton.bones[*rig.mount_bone].identifier;
                }
            }
            for (const auto bone : rig.bone_map) {
                const auto &native = skeleton.bones[bone];
                if (rig.mount_bone && !native.parent && native.identifier == driven_root) {
                    continue;
                }
                result.binding_bones.push_back(bone);
            }
            result.objects.push_back(std::move(rig));
        }
        result.bone_parents.reserve(skeleton.bones.size());
        for (const auto &bone : skeleton.bones) {
            result.bone_parents.push_back(bone.parent);
        }
        for (const auto &object : result.objects) {
            result.bone_parents[*object.root] = object.mount_bone;
            for (const auto bone : object.bone_map) {
                if (!result.bone_parents[bone]) {
                    result.bone_parents[bone] = object.root;
                }
            }
        }
        if (!result.verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }

    Playback prepare_playback(const Project &project,
        std::shared_ptr<const Scene> scene,
        std::span<const std::shared_ptr<const asset::SourceAnimation>> sources) {
        Playback result;
        result.scene = std::move(scene);
        result.duration = sequence::duration(project);
        result.diagnostics = result.scene->diagnostics;
        for (const auto &object : project.objects) {
            if (!object.placement_keys.empty()) {
                result.object_placements.emplace(object.id, object.placement_keys);
            }
        }
        for (const auto &clip : project.clips) {
            const auto reject = [&](const char *code, localization::Text detail) {
                result.diagnostics.push_back({code, clip.label + ": " + detail});
            };
            const auto found = std::ranges::find_if(sources, [&](const auto &s) {
                return s && s->asset.asset_id == clip.animation && s->input_sha256 == clip.content_revision;
            });
            if (found == sources.end()) {
                reject("animation_unavailable",
                    qcodex::localization::message("message.scene.animation_source_or_content_revision_unavailable"));
                continue;
            }
            const auto &source = **found;
            if (source.identity != project.identity) {
                reject("identity_mismatch",
                    qcodex::localization::message("message.scene.animation_source_identity_mismatch"));
                continue;
            }
            auto branch = clip.binding_branch;
            if (!branch && !clip.binding_preference && !clip.object && !clip.bone_mask) {
                const HandAnimationBinding *matched = nullptr;
                bool ambiguous = false;
                for (const auto &object : project.objects) {
                    for (const auto &binding : object.hand_animation_bindings) {
                        if (std::ranges::find(binding.animation_assets, source.asset.asset_id) !=
                            binding.animation_assets.end()) {
                            ambiguous |= matched != nullptr;
                            matched = &binding;
                        }
                    }
                }
                if (matched && !ambiguous) {
                    if (!matched->enabled) {
                        continue;
                    }
                    branch = BindingBranch{matched->character, matched->left_branch, !matched->left};
                }
            }
            const auto &doc = source.data.animation;
            if (std::ranges::find(doc.capabilities.playback_modes, clip.mode) ==
                doc.capabilities.playback_modes.end()) {
                reject("unsupported_playback_mode",
                    qcodex::localization::message("message.scene.the_animation_does_not_support_the_selected_mode"));
                continue;
            }
            std::span<const std::uint32_t> bones = result.scene->binding_bones;
            if (clip.object) {
                const auto rig = std::ranges::find(result.scene->objects, clip.object, &ObjectRig::id);
                if (rig == result.scene->objects.end()) {
                    reject("scope_unavailable",
                        localization::message("message.scene.the_object_has_no_specified_animation_component"));
                    continue;
                }
                const auto scope = clip.scope.empty()
                    ? rig->scopes.begin()
                    : std::ranges::find(rig->scopes, clip.scope, &composition::AnimationScope::id);
                if (scope == rig->scopes.end()) {
                    reject("scope_unavailable",
                        localization::message("message.scene.the_object_has_no_specified_animation_component"));
                    continue;
                }
                bones = scope->bones;
            }
            std::vector<std::uint32_t> branch_bones;
            std::vector<std::string> branch_keys;
            const auto *mask = clip.bone_mask ? &*clip.bone_mask : nullptr;
            if (branch) {
                const auto root = rig_bone(*result.scene, branch->object, branch->root);
                if (!root) {
                    reject("binding_branch_unavailable", localization::Text("The selected bone branch is unavailable"));
                    continue;
                }
                std::set<std::string> identifiers;
                for (const auto bone : bones) {
                    bool in_branch = false;
                    for (auto parent = std::optional{bone}; parent; parent = result.scene->bone_parents[*parent]) {
                        if (*parent == *root) {
                            in_branch = true;
                            break;
                        }
                    }
                    const auto &key = result.scene->skeleton.bones[bone].identifier;
                    if (in_branch != branch->exclude) {
                        branch_bones.push_back(bone);
                        if (!key.empty() && (!mask || std::ranges::find(*mask, key) != mask->end())) {
                            identifiers.insert(key);
                        }
                    }
                }
                branch_keys.assign(identifiers.begin(), identifiers.end());
                bones = branch_bones;
                mask = &branch_keys;
            }
            std::optional<std::vector<std::uint32_t>> preferred;
            if (clip.binding_preference) {
                preferred = preferred_binding_bones(*result.scene, bones, *clip.binding_preference);
                if (preferred) {
                    bones = *preferred;
                } else {
                    reject("binding_preference_unavailable",
                        localization::message("message.scene.binding_preference_unavailable"));
                }
            }
            auto binding = animation::bind_scope(doc, result.scene->skeleton, bones, mask);
            if (!binding.identifier_hits) {
                reject("scope_bone_unbound",
                    qcodex::localization::message("message.scene.curves_do_not_match_the_current_object_mask"));
                continue;
            }
            if (!clip.muted && !binding.misses.empty()) {
                reject("partial_binding",
                    qcodex::localization::message("message.scene.curves_unbound_reference_pose_preserved",
                        {std::to_string(binding.misses.size())}));
            }
            result.clips.push_back({clip, *found, std::move(binding), {}, {}});
        }
        bind_sampling_order(result);
        for (auto &clip : result.clips) {
            if (clip.clip.event_weight) {
                clip.event_weight = bind_event_weight(*clip.clip.event_weight, result.clips);
                if (!clip.event_weight) {
                    result.diagnostics.push_back({"event_weight_unavailable", clip.clip.label + ": " +
                            localization::message("message.scene.event_weight_source_or_markers_unavailable")});
                }
            }
        }
        for (std::size_t n = 0; n < project.two_bone_ik.size(); ++n) {
            if (auto ik = bind_two_bone_ik(project.two_bone_ik[n], result)) {
                result.two_bone_ik.push_back(std::move(*ik));
            } else {
                result.diagnostics.push_back({"two_bone_ik_unavailable",
                    localization::message("message.scene.two_bone_ik_unavailable", {std::to_string(n + 1)})});
            }
        }
        std::set<std::uint32_t> visibility_targets;
        for (std::size_t n = 0; n < result.clips.size(); ++n) {
            const auto &clip = result.clips[n];
            for (const auto &rule : clip.clip.bone_visibility) {
                if (auto bound = bind_bone_visibility(*result.scene, clip.source->data.animation, n, rule)) {
                    visibility_targets.insert(bound->bone);
                    result.bone_visibility.push_back(std::move(*bound));
                } else {
                    result.diagnostics.push_back({"bone_visibility_unavailable",
                        clip.clip.label + ": " + localization::message("message.scene.bone_visibility_unavailable")});
                }
            }
        }
        result.visibility_targets.assign(visibility_targets.begin(), visibility_targets.end());
        std::map<std::uint64_t, std::size_t> track_ids;
        for (const auto &track : project.tracks) {
            track_ids.emplace(track.id, result.branches.size());
            animation::PoseBranch branch{track.id, track.mode, track.weight, track.muted};
            if (track.bone_mask) {
                auto &mask = branch.mask.emplace();
                for (const auto &rig : result.scene->objects) {
                    if (track.object && track.object != rig.id) {
                        continue;
                    }
                    for (const auto bone : rig.bone_map) {
                        const auto &identifier = result.scene->skeleton.bones[bone].identifier;
                        if (std::ranges::find(*track.bone_mask, identifier) != track.bone_mask->end()) {
                            mask.push_back(bone);
                        }
                    }
                }
            }
            result.branches.push_back(std::move(branch));
        }
        for (std::size_t n = 0; n < project.tracks.size(); ++n) {
            const auto parent = project.tracks[n].parent;
            auto &siblings = parent ? result.branches[track_ids.at(parent)].children : result.branch_roots;
            siblings.push_back(n);
        }
        for (std::size_t n = 0; n < project.tracks.size(); ++n) {
            const auto input = project.tracks[n].blend_input;
            if (!input) {
                continue;
            }
            using BlendPoint = std::pair<float, std::size_t>;
            std::vector<BlendPoint> points;
            for (const auto child : result.branches[n].children) {
                const auto position = project.tracks[child].blend_position;
                if (position) {
                    points.emplace_back(*position, child);
                }
                result.branches[child].weight = 0;
                result.branches[child].mode = asset::AnimPlaybackMode::additive;
            }
            if (points.empty()) {
                continue;
            }
            std::ranges::sort(points);
            const auto upper = std::ranges::lower_bound(points, *input, {}, &BlendPoint::first);
            const auto set_weight = [&](const auto &point, float fraction) {
                const auto child = point.second;
                result.branches[child].weight = project.tracks[child].weight * fraction;
            };
            if (upper == points.begin()) {
                set_weight(*upper, 1);
            } else if (upper == points.end()) {
                set_weight(points.back(), 1);
            } else {
                const auto &lower = *(upper - 1);
                const auto fraction =
                    static_cast<float>((double(*input) - lower.first) / (double(upper->first) - lower.first));
                set_weight(lower, 1 - fraction);
                set_weight(*upper, fraction);
            }
        }
        for (std::size_t n = 0; n < result.clips.size(); ++n) {
            const auto track = result.clips[n].clip.track;
            if (track) {
                result.branches[track_ids.at(track)].leaves.push_back(n);
            }
        }
        return result;
    }

    EvaluationWorkspace::EvaluationWorkspace(std::shared_ptr<const Playback> playback)
        : playback_source(std::move(playback)), evaluator(playback_source->scene->skeleton),
          track_weights(playback_source->clips.size()), samples(playback_source->clips.size()),
          branch_layers(playback_source->clips.size()), clip_weights(playback_source->clips.size()),
          sample_seconds(playback_source->clips.size()) {
        layers.reserve(playback_source->clips.size());
        std::vector<std::pair<std::size_t, float>> branches;
        for (const auto root : playback_source->branch_roots) {
            branches.emplace_back(root, 1.f);
        }
        while (!branches.empty()) {
            const auto [index, inherited] = branches.back();
            branches.pop_back();
            const auto &branch = playback_source->branches[index];
            if (branch.muted || branch.weight == 0 || (branch.mask && branch.mask->empty())) {
                continue;
            }
            const auto weight = inherited * branch.weight;
            for (const auto child : branch.children) {
                branches.emplace_back(child, weight);
            }
            for (const auto clip : branch.leaves) {
                track_weights[clip] = weight;
            }
        }
        for (std::size_t n = 0; n < playback_source->clips.size(); ++n) {
            const auto &clip = playback_source->clips[n].clip;
            if (!clip.track) {
                track_weights[n] = 1.f;
            }
            if (track_weights[n] > 0 && clip.solo && !clip.muted) {
                solos.push_back(clip.object);
            }
        }
        std::ranges::sort(solos);
        solos.erase(std::unique(solos.begin(), solos.end()), solos.end());
    }
    bool EvaluationWorkspace::evaluate(float time, bool playing, diagnostics::Failure &operation_failure) {
        const auto &request = *playback_source;
        if (!std::isfinite(time)) {
            operation_failure = invalid(qcodex::localization::message("message.scene.invalid_sequence_time"));
            return false;
        }
        const auto activity_time =
            !playing && time == request.duration ? (std::max)(0.f, std::nextafter(time, -INFINITY)) : time;
        const bool solo_sequence = !solos.empty() && solos.front() == 0;
        const auto active_source = [&](std::size_t index) {
            return track_weights[index] > 0 && sequence::active(request.clips[index].clip, activity_time);
        };
        std::ranges::fill(sample_seconds, std::nullopt);
        for (const auto n : request.sampling_order) {
            const auto &bound = request.clips[n];
            const auto &clip = bound.clip;
            if (!active_source(n)) {
                continue;
            }
            const auto duration = bound.source->data.animation.duration_secs();
            if (bound.event_sample) {
                const auto &driver = sample_seconds[bound.event_sample->source_clip];
                if (driver) {
                    const bool reached = *driver >= bound.event_sample->marker_seconds;
                    sample_seconds[n] = clip.event_sample->phases[reached] * duration;
                }
            } else {
                sample_seconds[n] = sequence::source_seconds(clip, clip.looping ? activity_time : time, duration);
            }
        }
        layers.clear();
        for (std::size_t n = 0; n < request.clips.size(); ++n) {
            branch_layers[n].reset();
            clip_weights[n] = 0;
            const auto &bound = request.clips[n];
            const auto &clip = bound.clip;
            if (!sample_seconds[n] ||
                (!clip.solo && (solo_sequence || std::ranges::binary_search(solos, clip.object)))) {
                continue;
            }
            auto weight = sequence::weight_at(clip, time);
            if (clip.event_weight) {
                if (!bound.event_weight || !sample_seconds[bound.event_weight->source_clip]) {
                    continue;
                }
                const auto &envelope = *bound.event_weight;
                weight *= sequence::weight_at(envelope.keys, *sample_seconds[envelope.source_clip], 0.f);
            }
            clip_weights[n] = weight * track_weights[n];
            const auto &doc = bound.source->data.animation;
            const auto seconds = *sample_seconds[n];
            const auto frame = doc.duration_secs() > 0 ? seconds / doc.duration_secs() * float(doc.numframes) : 0;
            if (!animation::sample_at(doc, frame, samples[n], operation_failure)) {
                return false;
            }
            const animation::PoseLayer layer{bound.binding, samples[n], weight, clip.mode, clip.id, frame};
            if (clip.track) {
                branch_layers[n].emplace(layer);
            } else {
                layers.push_back(layer);
            }
        }
        std::optional<animation::BonePoseTrace> trace;
        if (inspected_bone && *inspected_bone < request.scene->skeleton.bones.size()) {
            trace.emplace();
        }
        if (!evaluator.evaluate_layers(layers,
                pending_worlds,
                operation_failure,
                inspected_bone,
                trace ? &*trace : nullptr,
                request.branches,
                request.branch_roots,
                branch_layers)) {
            return false;
        }
        for (const auto &object : request.scene->objects) {
            auto local = object.local;
            if (const auto keys = request.object_placements.find(object.id); keys != request.object_placements.end()) {
                const auto offset = placement_offset_at(keys->second, time);
                for (std::size_t axis = 0; axis < offset.size(); ++axis) {
                    local.translation[axis] += offset[axis];
                }
                if (trace && inspected_bone == object.root) {
                    trace->final_local = local;
                }
            }
            const auto transform = object.mount_bone
                ? animation::compose(pending_worlds.at(*object.mount_bone), local)
                : local;
            for (const auto bone : object.bones) {
                pending_worlds.at(bone) = animation::compose(transform, pending_worlds.at(bone));
            }
        }
        bool pinned = false;
        for (const auto &ik : request.two_bone_ik) {
            if (const auto weight = clip_weights[ik.source_clip]; weight > 0) {
                const auto solved = apply_two_bone_ik(ik,
                    *sample_seconds[ik.source_clip],
                    weight,
                    pending_worlds,
                    inspected_bone,
                    trace ? &*trace : nullptr);
                if (solved && trace && std::ranges::find(ik.world_pins, *inspected_bone) != ik.world_pins.end()) {
                    pinned = true;
                }
            }
        }
        if (trace) {
            trace->final_world = pending_worlds.at(*inspected_bone);
            if (pinned || !trace->ik.empty()) {
                const auto parent = request.scene->bone_parents[*inspected_bone];
                trace->final_local = parent
                    ? animation::compose(animation::inverse(pending_worlds[*parent]), trace->final_world)
                    : trace->final_world;
            }
        }
        published_hidden_bones.clear();
        for (const auto &rule : request.bone_visibility) {
            if (clip_weights[rule.clip] <= 0) {
                continue;
            }
            const auto key = std::ranges::upper_bound(rule.keys, *sample_seconds[rule.clip],
                {}, &BoundBoneVisibility::Key::time);
            const bool visible = key == rule.keys.begin() ? rule.initially_visible : (key - 1)->visible;
            const auto found = std::ranges::lower_bound(published_hidden_bones, rule.bone);
            const bool hidden = found != published_hidden_bones.end() && *found == rule.bone;
            if (visible && hidden) {
                published_hidden_bones.erase(found);
            } else if (!visible && !hidden) {
                published_hidden_bones.insert(found, rule.bone);
            }
        }
        published_worlds.swap(pending_worlds);
        published_trace = std::move(trace);
        return true;
    }
} // namespace qcodex::sequence

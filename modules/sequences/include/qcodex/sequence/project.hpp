#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/asset/animation.hpp>
#include <qcodex/composition/model.hpp>
#include <array>
#include <set>
#include <map>
#include <numeric>
#include <queue>

namespace qcodex::sequence {
    using ModelSource = composition::NativeModelSource;
    /**
     * @brief 序列对象的父对象及明确 scope / bone 绑定。
     */
    struct Mount {
        std::uint64_t parent = 0;
        std::string scope, bone;
        /// @brief 由父挂点驱动的子对象原生根。省略时同名根自动随父挂点。
        std::optional<std::string> driven_root;
        bool operator==(const Mount &) const = default;
    };
    /** @brief 在工程时间采样的对象平移偏移，使用场景源单位及父挂点坐标轴。 */
    struct PlacementKey {
        float time = 0;
        asset::Vec3 offset{};
        bool operator==(const PlacementKey &) const = default;
    };
    /** @brief 模型配置投影的武器侧别。停用时仍识别对应的原生双持片段。 */
    struct HandAnimationBinding {
        composition::WeaponHandAnimations animations;
        std::uint64_t character = 0;
        std::string left_branch;
        bool left = false, enabled = false;
        /// @brief 本次播放准备中已核对发生项的动画标识。
        std::vector<std::string> animation_assets;
        bool operator==(const HandAnimationBinding &) const = default;
    };
    /**
     * @brief 序列持久对象、原始模型选择、变换和可选挂载。
     */
    struct Object {
        std::uint64_t id = 0;
        std::string label;
        composition::ModelSource source;
        asset::BoneTransform transform;
        std::optional<Mount> mount;
        std::vector<PlacementKey> placement_keys;
        /// @brief 临时预览按装备和包来源路由双持片段；工程文件不记录。
        std::vector<HandAnimationBinding> hand_animation_bindings;
        bool operator==(const Object &other) const {
            return id == other.id && label == other.label && source == other.source &&
                transform.translation == other.transform.translation &&
                transform.rotation == other.transform.rotation && mount == other.mount &&
                placement_keys == other.placement_keys && hand_animation_bindings == other.hand_animation_bindings;
        }
    };
    /**
     * @brief 动画权重曲线键，time 为秒坐标。
     */
    struct WeightKey {
        float time = 0, value = 1;
        bool operator==(const WeightKey &) const = default;
    };
    /** @brief 由指定片段的源事件调节权重，四个标识依次为淡入起止、淡出起止。 */
    struct EventWeight {
        std::uint64_t source_clip = 0;
        std::array<std::string, 4> markers;
        bool operator==(const EventWeight &) const = default;
    };
    /** @brief 在驱动片段的源事件前后分别保持一个采样位置，phase 范围为 [0,1]。 */
    struct EventSample {
        std::uint64_t source_clip = 0;
        std::string marker;
        std::array<float, 2> phases{};
        bool operator==(const EventSample &) const = default;
    };
    /** @brief 源事件标识及进入该事件后采用的显隐值。 */
    struct VisibilityMarker {
        std::string marker;
        bool visible = true;
        bool operator==(const VisibilityMarker &) const = default;
    };
    /** @brief 片段作用期间，指定同一对象一支骨骼的几何显隐。 */
    struct BoneVisibility {
        std::uint64_t object = 0;
        std::string bone;
        bool initially_visible = true;
        std::vector<VisibilityMarker> markers;
        bool operator==(const BoneVisibility &) const = default;
    };
    /** @brief 合并骨架中的 IK 目标。object 与 bone 共同标识已组装的目标骨骼。 */
    struct IkTarget {
        std::uint64_t object = 0;
        std::string bone;
        float weight = 1;
        /// @brief 可选淡入起止、淡出起止四个源事件，取自约束的驱动片段。
        std::optional<std::array<std::string, 4>> markers;
        bool operator==(const IkTarget &) const = default;
    };
    /** @brief 在驱动片段参与播放时，求解连续的根关节、中间关节、末端关节。 */
    struct TwoBoneIk {
        std::uint64_t object = 0, source_clip = 0;
        std::array<std::string, 3> chain;
        std::vector<IkTarget> targets;
        /// @brief 求解后保留场景变换的同对象骨骼及其挂接子树。
        std::vector<std::string> world_pins;
        bool operator==(const TwoBoneIk &) const = default;
    };
    /** @brief 重名原生键优先绑定的对象和部件范围。 */
    struct BindingPreference {
        std::uint64_t object = 0;
        std::string scope;
        bool operator==(const BindingPreference &) const = default;
    };
    /** @brief 会话中按实际挂接树保留或排除的骨骼分支。 */
    struct BindingBranch {
        std::uint64_t object = 0;
        std::string root;
        bool exclude = false;
        bool operator==(const BindingBranch &) const = default;
    };
    /**
     * @brief 持久动画 clip；start/duration/source_in 为秒坐标，speed 为播放倍率。
     */
    struct Clip {
        std::uint64_t id = 0;
        /// @brief 零按整个组装绑定，非零保留明确指定的对象与部件范围。
        std::uint64_t object = 0;
        std::string scope, label, animation, content_revision;
        float start = 0, duration = 0, source_in = 0, speed = 1, weight = 1;
        bool looping = true, muted = false, solo = false;
        asset::AnimPlaybackMode mode = asset::AnimPlaybackMode::lerp_to_target;
        std::vector<WeightKey> weight_keys;
        std::optional<std::vector<std::string>> bone_mask;
        /// @brief 仅在所选部件能唯一识别同名键时优先使用该部件。
        std::optional<BindingPreference> binding_preference;
        /// @brief 临时序列使用的实例范围。项目文件不记录此项。
        std::optional<BindingBranch> binding_branch;
        /// @brief 可选源事件包络，与本片段手工权重相乘。
        std::optional<EventWeight> event_weight;
        /// @brief 可选源事件采样；事件所在时刻使用 phases 的后一项。
        std::optional<EventSample> event_sample;
        /// @brief 按自身片段源时间求值；不修改蒙皮姿态和骨骼查看值。
        std::vector<BoneVisibility> bone_visibility;
        /// @brief 按原片段事件下标保存的手工音频资产定位 ID，随片段移动和裁剪。
        std::map<std::uint32_t, std::string> event_audio;
        /// @brief 零为原有直接片段，非零引用独立轨道。
        std::uint64_t track = 0;
        bool operator==(const Clip &) const = default;
    };
    /** @brief 有序轨道分支；parent 为零时直接合成到根，weight 作用于分支输出。 */
    struct Track {
        std::uint64_t id = 0;
        /// @brief 旧文件的骨骼遮罩范围；零使用整个组装。轨道始终属于序列。
        std::uint64_t object = 0;
        std::uint64_t parent = 0;
        std::string label;
        asset::AnimPlaybackMode mode = asset::AnimPlaybackMode::lerp_to_target;
        float weight = 1;
        bool muted = false;
        std::optional<std::vector<std::string>> bone_mask;
        /// @brief 有值时对子轨道按坐标线性取权。未设置坐标的子轨道不参与该 BlendSpace。
        std::optional<float> blend_input;
        /// @brief 本轨道在父级 BlendSpace 中的样点坐标。
        std::optional<float> blend_position;
        bool operator==(const Track &) const = default;
    };
    /** @brief 已核验挂载图的对象索引；parents 与原对象次序对应，order 为确定的父先子后次序。 */
    struct ObjectOrder {
        std::vector<std::optional<std::size_t>> parents;
        std::vector<std::size_t> order;
    };
    /** @brief 工程相机关键帧；时间为秒，位置坐标域由工程声明，朝向为 xyzw 四元数。 */
    struct CameraKey {
        float time = 0;
        asset::Vec3 position{};
        asset::Vec4 rotation{0, 0, 0, 1};
        bool operator==(const CameraKey &) const = default;
    };
    /** @brief 序列持久工程值，不保存 Qt、GPU 或视口对象。 */
    struct Project {
        std::uint32_t version = 6;
        source::FormatIdentity identity;
        std::string resource_id;
        std::vector<Object> objects;
        std::vector<Clip> clips;
        std::vector<CameraKey> camera_keys;
        std::vector<Track> tracks;
        /// @brief 真值使用场景原始坐标；旧配置省略该字段时保留归一化显示坐标。
        bool camera_scene_space = false;
        /// @brief 按配置顺序应用的骨骼约束，目标采样使用已挂接的场景坐标。
        std::vector<TwoBoneIk> two_bone_ik;
        bool operator==(const Project &) const = default;
        /** @brief 校验工程；可选输出仅在全部成功后发布，供组装复用挂载图。 */
        bool validate(diagnostics::Failure &operation_failure, ObjectOrder *object_order = nullptr) const {
            const auto invalid = [](localization::Text message) {
                return diagnostics::Failure{"invalid_sequence", std::move(message)};
            };
            const auto bone_identifier = [](const std::string &text) {
                if (text.empty()) {
                    return false;
                }
                for (std::size_t n = 0; n < text.size(); ++n) {
                    const auto c = static_cast<unsigned char>(text[n]);
                    if (c < 32 || c == 127 ||
                        (c == 0xc2 && n + 1 < text.size() && static_cast<unsigned char>(text[n + 1]) >= 0x80 &&
                            static_cast<unsigned char>(text[n + 1]) <= 0x9f)) {
                        return false;
                    }
                }
                return true;
            };
            const auto valid_markers = [](const auto &markers) {
                std::set<std::string_view> unique;
                return std::ranges::all_of(markers, [&](const auto &key) {
                    return !key.empty() && unique.insert(key).second;
                });
            };
            if (version != 6 || resource_id.empty() || identity.provider_id.empty() || identity.family_id.empty() ||
                identity.format_version.empty()) {
                operation_failure = invalid(
                    qcodex::localization::message("message.project.invalid_sequence_version_or_asset_identity"));
                return false;
            }
            float previous_camera_time = -1;
            for (const auto &key : camera_keys) {
                const auto length =
                    std::inner_product(key.rotation.begin(), key.rotation.end(), key.rotation.begin(), 0.f);
                if (!std::isfinite(key.time) || key.time < 0 || key.time <= previous_camera_time ||
                    !std::isfinite(length) || std::abs(length - 1) > .001f ||
                    !std::ranges::all_of(key.position, [](float value) {
                    return std::isfinite(value);
                })) {
                    operation_failure = invalid(localization::message("message.project.invalid_camera_key"));
                    return false;
                }
                previous_camera_time = key.time;
            }
            std::map<std::uint64_t, const Object *> ids;
            for (const auto &object : objects) {
                if (!object.id || !ids.emplace(object.id, &object).second) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.project.invalid_object_identity"));
                    return false;
                }
                if (!composition::validate_source(object.source, operation_failure)) {
                    return false;
                }

                if (!object.transform.validate(operation_failure)) {
                    return false;
                }
                float previous_placement_time = -1;
                for (const auto &key : object.placement_keys) {
                    if (!std::isfinite(key.time) || key.time < 0 || key.time <= previous_placement_time ||
                        !std::ranges::all_of(key.offset, [](float value) {
                            return std::isfinite(value);
                        })) {
                        operation_failure = invalid(localization::message("message.project.invalid_placement_key"));
                        return false;
                    }
                    previous_placement_time = key.time;
                }

                float norm = 0;
                for (auto q : object.transform.rotation) {
                    norm += q * q;
                }
                if (std::abs(norm - 1) > .001f) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.project.object_rotation_is_not_normalized"));
                    return false;
                }
            }
            ObjectOrder graph;
            graph.parents.resize(objects.size());
            std::vector<std::vector<std::size_t>> children(objects.size());
            std::priority_queue<std::size_t, std::vector<std::size_t>, std::greater<>> ready;
            for (std::size_t n = 0; n < objects.size(); ++n) {
                if (const auto &mount = objects[n].mount) {
                    const auto parent = ids.find(mount->parent);
                    if (parent == ids.end() || mount->bone.empty() ||
                        (mount->driven_root && !bone_identifier(*mount->driven_root))) {
                        operation_failure = invalid(localization::message(
                            "message.project.attachment_cycle_missing_parent_object_or_empty_bone_identity"));
                        return false;
                    }
                    const auto index = static_cast<std::size_t>(parent->second - objects.data());
                    graph.parents[n] = index;
                    children[index].push_back(n);
                } else {
                    ready.push(n);
                }
            }
            while (!ready.empty()) {
                const auto n = ready.top();
                ready.pop();
                graph.order.push_back(n);
                for (const auto child : children[n]) {
                    ready.push(child);
                }
            }
            if (graph.order.size() != objects.size()) {
                operation_failure = invalid(localization::message(
                    "message.project.attachment_cycle_missing_parent_object_or_empty_bone_identity"));
                return false;
            }
            const auto valid_mode = [](asset::AnimPlaybackMode mode) {
                return mode == asset::AnimPlaybackMode::additive || mode == asset::AnimPlaybackMode::lerp_to_target ||
                    mode == asset::AnimPlaybackMode::relative_rotation;
            };
            const auto valid_mask = [&bone_identifier](const std::optional<std::vector<std::string>> &mask) {
                std::set<std::string_view> seen;
                return !mask || std::ranges::all_of(*mask, [&](const auto &bone) {
                    return bone_identifier(bone) && seen.insert(bone).second;
                });
            };
            const auto invalid_track = [&] {
                return invalid(localization::message("message.project.invalid_animation_track"));
            };
            std::map<std::uint64_t, std::size_t> track_ids;
            for (std::size_t n = 0; n < tracks.size(); ++n) {
                const auto &track = tracks[n];
                if (!track.id || (track.object && !ids.contains(track.object)) || !track_ids.emplace(track.id, n).second ||
                    track.label.empty() || !std::isfinite(track.weight) || track.weight < 0 || track.weight > 1 ||
                    !valid_mode(track.mode) || !valid_mask(track.bone_mask) ||
                    (track.blend_input && !std::isfinite(*track.blend_input)) ||
                    (track.blend_position && !std::isfinite(*track.blend_position))) {
                    operation_failure = invalid_track();
                    return false;
                }
            }
            std::vector<std::uint8_t> visited(tracks.size());
            std::vector<std::size_t> chain;
            std::set<std::pair<std::uint64_t, float>> blend_points;
            for (std::size_t n = 0; n < tracks.size(); ++n) {
                const auto &track = tracks[n];
                if (track.parent && track.blend_position) {
                    const auto parent = track_ids.find(track.parent);
                    if (parent != track_ids.end() && tracks[parent->second].blend_input &&
                        !blend_points.emplace(track.parent, *track.blend_position).second) {
                        operation_failure = invalid_track();
                        return false;
                    }
                }
                auto child = n;
                chain.clear();
                while (!visited[child]) {
                    visited[child] = 1;
                    chain.push_back(child);
                    if (!tracks[child].parent) {
                        break;
                    }
                    const auto parent = track_ids.find(tracks[child].parent);
                    if (parent == track_ids.end() || visited[parent->second] == 1) {
                        operation_failure = invalid_track();
                        return false;
                    }
                    child = parent->second;
                }
                for (const auto pos : chain) {
                    visited[pos] = 2;
                }
            }
            std::set<std::uint64_t> clip_ids;
            for (const auto &clip : clips) {
                const bool invalid_target = clip.object ? !ids.contains(clip.object) : !clip.scope.empty();
                if (!clip.id || !clip_ids.insert(clip.id).second || invalid_target ||
                    clip.animation.empty() || !std::isfinite(clip.start) || clip.start < 0 ||
                    !std::isfinite(clip.duration) || clip.duration <= 0 || !std::isfinite(clip.start + clip.duration) ||
                    !std::isfinite(clip.source_in) || clip.source_in < 0 || !std::isfinite(clip.speed) ||
                    clip.speed <= 0 || !std::isfinite(clip.source_in + clip.duration * clip.speed) ||
                    !std::isfinite(clip.weight) || clip.weight < 0 || clip.weight > 1) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.project.invalid_clip_object_source_time_or_weight"));
                    return false;
                }
                if (clip.track && !track_ids.contains(clip.track)) {
                    operation_failure = invalid_track();
                    return false;
                }
                if (!valid_mode(clip.mode)) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.library.invalid_clip_blend_mode"));
                    return false;
                }
                if (std::ranges::any_of(clip.event_audio, [](const auto &item) {
                    return item.second.empty();
                })) {
                    operation_failure = invalid("Sequence event audio binding requires an asset ID");
                    return false;
                }
                if (!valid_mask(clip.bone_mask)) {
                    operation_failure = invalid(localization::message(
                        "message.project.bone_mask_identities_are_empty_duplicated_or_contain_control_characters"));
                    return false;
                }
                if (clip.binding_preference &&
                    (!ids.contains(clip.binding_preference->object) ||
                        !bone_identifier(clip.binding_preference->scope))) {
                    operation_failure = invalid(localization::message("message.project.invalid_binding_preference"));
                    return false;
                }
                if (clip.binding_branch &&
                    (!ids.contains(clip.binding_branch->object) || !bone_identifier(clip.binding_branch->root))) {
                    operation_failure = invalid(localization::Text("Invalid animation binding branch"));
                    return false;
                }
                if (clip.event_weight) {
                    const auto &event_weight = *clip.event_weight;
                    if (!event_weight.source_clip || !valid_markers(event_weight.markers)) {
                        operation_failure = invalid(localization::message("message.project.event_weight_markers_invalid"));
                        return false;
                    }
                }
                if (clip.event_sample) {
                    const auto &sampling = *clip.event_sample;
                    if (!sampling.source_clip || sampling.source_clip == clip.id || sampling.marker.empty() ||
                        !std::ranges::all_of(sampling.phases, [](float phase) {
                            return std::isfinite(phase) && phase >= 0 && phase <= 1;
                        })) {
                        operation_failure = invalid(localization::message("message.project.invalid_event_sample"));
                        return false;
                    }
                }
                std::set<std::pair<std::uint64_t, std::string_view>> visible_bones;
                for (const auto &rule : clip.bone_visibility) {
                    std::set<std::string_view> markers;
                    if (!ids.contains(rule.object) || !bone_identifier(rule.bone) ||
                        !visible_bones.emplace(rule.object, rule.bone).second ||
                        !std::ranges::all_of(rule.markers, [&](const auto &marker) {
                            return bone_identifier(marker.marker) && markers.insert(marker.marker).second;
                        })) {
                        operation_failure = invalid(localization::message("message.project.invalid_bone_visibility"));
                        return false;
                    }
                }
                std::optional<float> previous;
                for (const auto &key : clip.weight_keys) {
                    if (!std::isfinite(key.time) || key.time < 0 || key.time > clip.duration ||
                        previous && key.time <= *previous || !std::isfinite(key.value) || key.value < 0 ||
                        key.value > 1) {
                        operation_failure = invalid(qcodex::localization::message(
                            "message.project.weight_keyframes_must_increase_remain_within_the_clip_and_have_values_between_0"));
                        return false;
                    }
                    previous = key.time;
                }
            }
            for (const auto &ik : two_bone_ik) {
                std::set<std::string_view> pins;
                if (!ik.object || !ik.source_clip || ik.targets.empty() ||
                    !std::ranges::all_of(ik.chain, bone_identifier) ||
                    !std::ranges::all_of(ik.world_pins, [&](const auto &pin) {
                        return bone_identifier(pin) && pins.insert(pin).second;
                    }) ||
                    !std::ranges::all_of(ik.targets, [&](const auto &target) {
                        return target.object && bone_identifier(target.bone) && std::isfinite(target.weight) &&
                            target.weight >= 0 && target.weight <= 1 &&
                            (!target.markers || valid_markers(*target.markers));
                    })) {
                    operation_failure = invalid(localization::message("message.project.invalid_two_bone_ik"));
                    return false;
                }
            }
            if (object_order) {
                *object_order = std::move(graph);
            }
            return true;
        }
    };
    /**
     * @brief 序列文档的稳定 ID、显示名和工程值。
     */
    struct Document {
        std::string id, name;
        Project project;
    };
} // namespace qcodex::sequence

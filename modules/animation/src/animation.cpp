#include <qcodex/localization/message.hpp>
#include <qcodex/animation/animation.hpp>
#include <map>
#include "rotation_math.hpp"
#include <limits>
#include <xmmintrin.h>

namespace qcodex::animation {
    namespace a = asset;

    Binding bind_scope(const a::AnimDocument &document,
        const a::SkeletonData &skeleton,
        std::span<const std::uint32_t> bones,
        const std::vector<std::string> *bone_mask) {
        std::map<std::string_view, std::optional<std::uint32_t>> index;
        const bool invalid_scope = std::ranges::any_of(bones, [&](auto bone) {
            return bone >= skeleton.bones.size();
        });
        for (const auto bone : bones) {
            if (!invalid_scope && !skeleton.bones[bone].identifier.empty()) {
                const auto [entry, inserted] = index.emplace(skeleton.bones[bone].identifier, bone);
                if (!inserted && entry->second != bone) {
                    entry->second.reset();
                }
            }
        }
        Binding result;
        result.translation_space = document.translation_space;
        for (std::size_t n = 0; n < document.curves.size(); ++n) {
            const auto &curve = document.curves[n];
            std::optional<std::uint32_t> bone;
            if (bone_mask &&
                (!curve.bone.identifier || std::ranges::find(*bone_mask, *curve.bone.identifier) == bone_mask->end())) {
                result.curve_bones.push_back(std::nullopt);
                continue;
            }
            if (curve.bone.identifier) {
                const auto found = index.find(*curve.bone.identifier);
                if (found != index.end()) {
                    bone = found->second;
                }
            }
            result.curve_bones.push_back(bone);
            if (bone) {
                ++result.identifier_hits;
            } else {
                const auto found = curve.bone.identifier ? index.find(*curve.bone.identifier) : index.end();
                const auto code = invalid_scope ? "binding_scope_out_of_range"
                    : found != index.end()      ? "bone_identifier_ambiguous"
                                                : "bone_identifier_unbound";
                result.misses.push_back({code,
                    qcodex::localization::message(
                        "message.animation.curve_is_missing_within_the_current_component_or_has_duplicate_bone_identities",
                        {std::to_string(n)})});
            }
        }
        return result;
    }

    Binding bind(const a::AnimDocument &document, const a::SkeletonData &skeleton) {
        std::vector<std::uint32_t> bones;
        bones.reserve(skeleton.bones.size());
        for (std::size_t n = 0; n < skeleton.bones.size(); ++n) {
            bones.push_back(static_cast<std::uint32_t>(n));
        }
        return bind_scope(document, skeleton, bones);
    }

    namespace {
        template<class T, std::size_t N>
        std::array<float, N> sampled(const a::AnimTrack<std::array<T, N>> &track, float frame) {
            return sample_track(track, frame, [](const auto &x, const auto &y, float t) {
                std::array<float, N> out;
                for (std::size_t n = 0; n < N; ++n) {
                    out[n] = float(x[n]) + (float(y[n]) - float(x[n])) * t;
                }
                return out;
            }).value_or(std::array<float, N>{});
        }

        a::Vec4 align(a::Vec4 pose, a::Vec4 target) {
            const float dot = (pose[0] * target[0] + pose[1] * target[1]) + (pose[2] * target[2] + pose[3] * target[3]);
            if (std::signbit(dot)) {
                for (auto &v : target) {
                    v = -v;
                }
            }
            return target;
        }

        /** @brief 原生浮点轨道的最短弧归一化线性插值。
         * @note 点积为零时取反后端点。保持分组求和、倒平方根估计与两次修正顺序。
         */
        a::Vec4 sample_quaternion(const a::Vec4 &left, const a::Vec4 &right, float t) {
            const auto dot = [](__m128 x, __m128 y) {
                const auto xyzw = _mm_mul_ps(x, y);
                const auto pairs = _mm_add_ps(_mm_shuffle_ps(xyzw, xyzw, 0xb1), xyzw);
                return _mm_add_ps(_mm_shuffle_ps(pairs, pairs, 0x4e), pairs);
            };
            const auto a0 = _mm_loadu_ps(left.data());
            const auto a1 = _mm_loadu_ps(right.data());
            const auto weight = _mm_set1_ps(t);
            const auto q = _mm_cvtss_f32(dot(a0, a1)) > 0 ? _mm_add_ps(a0, _mm_mul_ps(_mm_sub_ps(a1, a0), weight))
                                                          : _mm_sub_ps(a0, _mm_mul_ps(_mm_add_ps(a1, a0), weight));
            const auto norm = dot(q, q);
            const auto half = _mm_set1_ps(.5f);
            const auto scaled = _mm_mul_ps(half, norm);
            auto inv = _mm_rsqrt_ps(norm);
            for (int i = 0; i < 2; ++i) {
                const auto error = _mm_sub_ps(half, _mm_mul_ps(_mm_mul_ps(inv, inv), scaled));
                inv = _mm_add_ps(inv, _mm_mul_ps(error, inv));
            }
            a::Vec4 output;
            _mm_storeu_ps(output.data(), _mm_mul_ps(q, inv));
            return output;
        }

        a::Vec4 relative(a::Vec4 target, float weight) {
            const float sign = std::signbit(target[3]) ? -1.f : 1.f;
            a::Vec4 r = {sign * weight * target[0],
                sign * weight * target[1],
                sign * weight * target[2],
                1.f - weight + sign * weight * target[3]};
            const float length = std::sqrt((r[0] * r[0] + r[1] * r[1]) + (r[2] * r[2] + r[3] * r[3]));
            if (length <= std::numeric_limits<float>::epsilon()) {
                return {0, 0, 0, 1};
            }
            for (auto &v : r) {
                v /= length;
            }
            return r;
        }

        a::Vec3 translation_record(
            const SampledCurve &curve, const a::Bone &bone, a::AnimTranslationSpace space, a::AnimPlaybackMode mode) {
            const bool target = mode == a::AnimPlaybackMode::lerp_to_target;
            auto value =
                curve.translation ? (target ? curve.translation->target : curve.translation->additive) : a::Vec3{};
            if (const auto &basis = bone.translation_basis; basis && space == a::AnimTranslationSpace::local_position) {
                for (std::size_t c = 0; c < value.size(); ++c) {
                    value[c] = basis->scale != 0 ? (value[c] - (target ? basis->offset[c] : 0.f)) / basis->scale : 0.f;
                }
            }
            return value;
        }

        void apply(a::BoneTransform &pose,
            const SampledCurve &curve,
            const a::Bone &bone,
            a::AnimTranslationSpace space,
            a::AnimPlaybackMode mode,
            float weight) {
            if (weight == 0) {
                return;
            }
            using C = a::AnimCurveClass;
            using M = a::AnimPlaybackMode;
            switch (curve.classification) {
            case C::zero_rot:
                if (mode == M::additive) {
                    pose.rotation[3] += pose.rotation[3] < 0 ? -weight : weight;
                } else if (mode == M::lerp_to_target) {
                    const a::Vec4 target = {0, 0, 0, 1};
                    for (std::size_t n = 0; n < 4; ++n) {
                        pose.rotation[n] += weight * (target[n] - pose.rotation[n]);
                    }
                }
                break;
            case C::rot2d_anim:
            case C::rot3d_anim:
            case C::rot2d_static:
            case C::rot3d_static:
                if (curve.rotation) {
                    const auto q = *curve.rotation;
                    if (mode == M::relative_rotation) {
                        const auto r = relative(q, weight);
                        auto p = pose.rotation;
                        const a::Vec3 cross = {
                            p[1] * r[2] - p[2] * r[1], p[2] * r[0] - p[0] * r[2], p[0] * r[1] - p[1] * r[0]};
                        const float dot = (p[0] * r[0] + p[1] * r[1]) + p[2] * r[2];
                        pose.rotation = {(cross[0] + p[3] * r[0]) + r[3] * p[0],
                            (cross[1] + p[3] * r[1]) + r[3] * p[1],
                            (cross[2] + p[3] * r[2]) + r[3] * p[2],
                            p[3] * r[3] - dot};
                    } else {
                        const auto target = align(pose.rotation, q);
                        for (std::size_t n = 0; n < 4; ++n) {
                            pose.rotation[n] +=
                                weight * (mode == M::lerp_to_target ? target[n] - pose.rotation[n] : target[n]);
                        }
                    }
                }
                break;
            case C::trans_float:
            case C::trans_byte:
            case C::trans_u16:
            case C::trans_static:
            case C::zero_trans: {
                const auto value = translation_record(curve, bone, space, mode);
                for (std::size_t n = 0; n < value.size(); ++n) {
                    pose.translation[n] +=
                        weight * (mode == M::lerp_to_target ? value[n] - pose.translation[n] : value[n]);
                }
                break;
            }
            }
        }
    } // namespace

    bool sample_at(const a::AnimDocument &document, float frame, Sample &result, diagnostics::Failure &failure) {
        if (!std::isfinite(frame) || document.curve_classes.size() != document.curves.size()) {
            failure = diagnostics::Failure{
                "animation_sample_invalid", "Sampling requires a finite frame and complete provider classifications"};
            return false;
        }
        result.clear();
        result.reserve(document.curves.size());
        for (std::size_t n = 0; n < document.curves.size(); ++n) {
            const auto &curve = document.curves[n];
            SampledCurve out;
            out.classification = document.curve_classes.at(n);
            out.rotation = std::visit([&](const auto &value) -> std::optional<a::Vec4> {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, std::monostate>) {
                    return {};
                } else if constexpr (std::is_same_v<T, a::Vec2>) {
                    return a::Vec4{0, 0, value[0], value[1]};
                } else if constexpr (std::is_same_v<T, a::Vec4>) {
                    return value;
                } else if constexpr (std::is_same_v<T, a::AnimTrack<a::Vec4>>) {
                    return sample_track(value, frame, sample_quaternion);
                } else if constexpr (std::is_same_v<T, a::AnimI4>) {
                    return a::Vec4{float(value[0]) / 32767.f,
                        float(value[1]) / 32767.f,
                        float(value[2]) / 32767.f,
                        float(value[3]) / 32767.f};
                } else {
                    auto q = sampled(value, frame);
                    if constexpr (std::is_same_v<T, a::AnimTrack<a::AnimI2>>) {
                        return a::Vec4{0, 0, q[0] / 32767.f, q[1] / 32767.f};
                    } else {
                        return a::Vec4{q[0] / 32767.f, q[1] / 32767.f, q[2] / 32767.f, q[3] / 32767.f};
                    }
                }
            }, curve.rotation);
            out.translation = std::visit([&](const auto &value) -> std::optional<SampledTranslation> {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, std::monostate>) {
                    return {};
                } else if constexpr (std::is_same_v<T, a::Vec3>) {
                    return SampledTranslation{value, value};
                } else if constexpr (std::is_same_v<T, a::AnimTrack<a::Vec4>>) {
                    const auto raw = sampled(value, frame);
                    const a::Vec3 position{raw[0], raw[1], raw[2]};
                    return SampledTranslation{position, position};
                } else {
                    const auto raw = sampled(value, frame);
                    const float divisor =
                        curve.translation_quantization == a::AnimTranslationQuantization::raw_components ? 1.f
                        : std::is_same_v<T, a::AnimTrack<a::AnimI3>>                                     ? 32767.f
                                                                                                         : 65535.f;
                    SampledTranslation v;
                    for (std::size_t c = 0; c < 3; ++c) {
                        v.additive[c] = curve.trans_mins[c] + curve.trans_scale[c] * raw[c];
                        v.target[c] = curve.trans_mins[c] + curve.trans_scale[c] * (raw[c] / divisor);
                    }
                    return v;
                }
            }, curve.translation);
            result.push_back(std::move(out));
        }
        return true;
    }

    a::Vec4 multiply(a::Vec4 a, a::Vec4 b) {
        return detail::product(a, b);
    }

    a::Vec3 rotate(a::Vec4 q, a::Vec3 v) {
        return detail::rotated(q, v);
    }

    a::BoneTransform compose(a::BoneTransform parent, a::BoneTransform child) {
        const auto offset = rotate(parent.rotation, child.translation);
        for (std::size_t n = 0; n < 3; ++n) {
            parent.translation[n] += offset[n];
        }
        parent.rotation = multiply(parent.rotation, child.rotation);
        return parent;
    }

    a::Vec4 normalize_rotation(a::Vec4 value) {
        float sum = 0;
        for (auto v : value) {
            sum += v * v;
        }
        const float length = std::sqrt(sum);
        if (length <= std::numeric_limits<float>::epsilon()) {
            return {0, 0, 0, 1};
        }
        for (auto &v : value) {
            v /= length;
        }
        return value;
    }

    a::BoneTransform inverse(a::BoneTransform value) {
        const a::Vec4 rotation = {-value.rotation[0], -value.rotation[1], -value.rotation[2], value.rotation[3]};
        const auto translation =
            rotate(rotation, {-value.translation[0], -value.translation[1], -value.translation[2]});
        return {translation, rotation};
    }

    namespace {
        bool invalid_pose(diagnostics::Failure &failure) {
            failure = diagnostics::Failure{
                "invalid_content", localization::message("message.animation.layer_produced_an_invalid_pose")};
            return false;
        }

        bool apply_sample(const a::SkeletonData &skeleton,
            std::vector<a::BoneTransform> &locals,
            const Binding &binding,
            std::span<const SampledCurve> sample,
            a::AnimPlaybackMode mode,
            float weight,
            std::span<const float> weights,
            diagnostics::Failure &failure) {
            if (sample.size() != binding.curve_bones.size() || (!weights.empty() && weights.size() != sample.size()) ||
                !std::isfinite(weight) || weight < 0 || weight > 1 ||
                (mode != a::AnimPlaybackMode::additive && mode != a::AnimPlaybackMode::lerp_to_target &&
                    mode != a::AnimPlaybackMode::relative_rotation)) {
                failure = diagnostics::Failure{"invalid_content",
                    localization::message("message.animation.invalid_layer_weight_or_curve_binding")};
                return false;
            }
            for (std::size_t n = 0; n < sample.size(); ++n) {
                const auto &curve = sample[n];
                using C = a::AnimCurveClass;
                const bool channels_match = [&] {
                    switch (curve.classification) {
                    case C::zero_rot:
                    case C::zero_trans:
                        return !curve.rotation && !curve.translation;
                    case C::rot2d_anim:
                    case C::rot3d_anim:
                    case C::rot2d_static:
                    case C::rot3d_static:
                        return curve.rotation.has_value() && !curve.translation;
                    case C::trans_float:
                    case C::trans_byte:
                    case C::trans_u16:
                    case C::trans_static:
                        return !curve.rotation && curve.translation.has_value();
                    }
                    return false;
                }();
                const auto finite = [](const auto &values) {
                    return std::ranges::all_of(values, [](float v) {
                        return std::isfinite(v);
                    });
                };
                if (!channels_match || (curve.rotation && !finite(*curve.rotation)) ||
                    (curve.translation &&
                        (!finite(curve.translation->additive) || !finite(curve.translation->target)))) {
                    return invalid_pose(failure);
                }
                const auto w = weights.empty() ? weight : weights[n];
                if (!std::isfinite(w) || w < 0 || w > 1) {
                    failure = diagnostics::Failure{"animation_weight_invalid",
                        localization::message("message.animation.curve_weight_is_outside_finite_0_1",
                            {std::to_string(n), std::to_string(w)})};
                    return false;
                }
                if (const auto bone = binding.curve_bones[n]) {
                    if (*bone >= locals.size()) {
                        failure = diagnostics::Failure{"invalid_content",
                            localization::message("message.animation.layer_bone_index_out_of_range")};
                        return false;
                    }
                    apply(locals[*bone], sample[n], skeleton.bones[*bone], binding.translation_space, mode, w);
                }
            }
            return true;
        }

        void reset_pose(const a::SkeletonData &skeleton, Pose &pose) {
            pose.locals.clear();
            pose.worlds.clear();
            pose.locals.reserve(skeleton.bones.size());
            for (const auto &bone : skeleton.bones) {
                auto &local = pose.locals.emplace_back(bone.local);
                // 将参考姿态投到曲线累积域，最终姿态再按骨骼基准还原。
                if (const auto &basis = bone.translation_basis) {
                    for (std::size_t c = 0; c < local.translation.size(); ++c) {
                        local.translation[c] =
                            basis->scale != 0 ? (local.translation[c] - basis->offset[c]) / basis->scale : 0.f;
                    }
                }
            }
        }

        /** @brief 原生累加完成后一次归一化，再按父先子后的顺序构造有效世界姿态。 */
        bool finalize(const a::SkeletonData &skeleton, Pose &pose, diagnostics::Failure &failure) {
            pose.worlds.reserve(pose.locals.size());
            for (std::size_t n = 0; n < pose.locals.size(); ++n) {
                auto &local = pose.locals[n];
                if (const auto &basis = skeleton.bones[n].translation_basis) {
                    for (std::size_t c = 0; c < local.translation.size(); ++c) {
                        local.translation[c] = basis->offset[c] + basis->scale * local.translation[c];
                    }
                }
                double sum = 0;
                for (const auto q : local.rotation) {
                    sum += double(q) * q;
                }
                if (!std::isfinite(sum) ||
                    sum <= std::numeric_limits<float>::epsilon() * std::numeric_limits<float>::epsilon() ||
                    !std::ranges::all_of(local.translation, [](float v) {
                    return std::isfinite(v);
                })) {
                    return invalid_pose(failure);
                }
                const auto norm = std::sqrt(sum);
                for (auto &q : local.rotation) {
                    q = static_cast<float>(q / norm);
                }
                const auto parent = skeleton.bones[n].parent;
                if (parent && *parent >= n) {
                    failure = diagnostics::Failure{
                        "invalid_content", localization::message("message.animation.invalid_bone_hierarchy_order")};
                    return false;
                }
                auto world = parent ? compose(pose.worlds[*parent], local) : local;
                if (!std::ranges::all_of(world.translation, [](float v) {
                    return std::isfinite(v);
                })) {
                    return invalid_pose(failure);
                }
                pose.worlds.push_back(world);
            }
            return true;
        }

        a::BoneTransform record_transform(const PoseRecord &record) {
            return {record.translation, record.rotation};
        }

        void accumulate(PoseRecord &record,
            const SampledCurve &curve,
            const a::Bone &bone,
            a::AnimTranslationSpace space,
            float weight,
            a::AnimPlaybackMode mode) {
            using Curve = a::AnimCurveClass;
            using Mode = a::AnimPlaybackMode;
            const auto previous = mode == Mode::lerp_to_target ? 1 - weight : 1.f;
            if (curve.rotation || curve.classification == Curve::zero_rot) {
                const auto source = curve.rotation.value_or(a::Vec4{0, 0, 0, 1});
                if (mode == Mode::relative_rotation) {
                    const auto base = record.rotated ? record.rotation : a::Vec4{0, 0, 0, 1};
                    record.rotation = multiply(base, relative(source, weight));
                } else {
                    const auto aligned = align(record.rotation, source);
                    for (std::size_t n = 0; n < 4; ++n) {
                        record.rotation[n] = previous * record.rotation[n] + aligned[n] * weight;
                    }
                }
                record.rotated = true;
            }
            if (curve.translation || curve.classification == Curve::zero_trans) {
                const auto value = translation_record(curve, bone, space, mode);
                for (std::size_t n = 0; n < 3; ++n) {
                    record.translation[n] = previous * record.translation[n] + value[n] * weight;
                }
                record.translation_weight = previous * record.translation_weight + weight;
                record.translated = true;
            }
        }

        void merge_record(PoseRecord &target, const PoseRecord &source, const PoseBranch &branch) {
            using Mode = a::AnimPlaybackMode;
            const auto weight = branch.weight;
            if (source.rotated) {
                float length_squared = 0;
                for (const auto v : source.rotation) {
                    length_squared += v * v;
                }
                const auto length = std::sqrt(length_squared);
                if (length > 0) {
                    if (branch.mode == Mode::relative_rotation) {
                        const auto sign = std::copysign(1.f, source.rotation[3]);
                        auto delta = source.rotation;
                        for (auto &v : delta) {
                            v *= weight;
                        }
                        delta[3] += sign * (1 - weight * length);
                        const auto base = target.rotated ? target.rotation : a::Vec4{0, 0, 0, 1};
                        target.rotation = multiply(base, delta);
                    } else {
                        const auto aligned = align(target.rotation, source.rotation);
                        const auto previous = branch.mode == Mode::lerp_to_target ? 1 - weight * length : 1;
                        for (std::size_t n = 0; n < 4; ++n) {
                            target.rotation[n] = previous * target.rotation[n] + weight * aligned[n];
                        }
                    }
                    target.rotated = true;
                }
            }
            if (source.translated) {
                const auto previous = branch.mode == Mode::lerp_to_target ? 1 - weight * source.translation_weight : 1;
                for (std::size_t n = 0; n < 3; ++n) {
                    target.translation[n] = previous * target.translation[n] + weight * source.translation[n];
                }
                if (branch.mode == Mode::relative_rotation) {
                    if (!target.translated) {
                        target.translation_weight = 1;
                    }
                } else {
                    target.translation_weight =
                        previous * target.translation_weight + weight * source.translation_weight;
                }
                target.translated = true;
            }
        }

        bool sample_branch(const a::SkeletonData &skeleton,
            std::span<PoseRecord> output,
            const PoseBranch &branch,
            std::span<const std::optional<PoseLayer>> inputs,
            std::optional<std::uint32_t> bone,
            BonePoseTrace *trace,
            diagnostics::Failure &failure) {
            for (const auto index : branch.leaves) {
                if (index >= inputs.size()) {
                    return invalid_pose(failure);
                }
                if (!inputs[index] || inputs[index]->weight == 0) {
                    continue;
                }
                const auto &layer = *inputs[index];
                if (layer.sample.size() != layer.binding.curve_bones.size() || !std::isfinite(layer.weight) ||
                    layer.weight < 0 || layer.weight > 1) {
                    return invalid_pose(failure);
                }
                PoseLayerTrace step;
                if (trace) {
                    step.clip_id = layer.clip_id;
                    step.track_id = branch.id;
                    step.weight = layer.weight;
                    step.source_frame = layer.source_frame;
                    step.before = record_transform(output[*bone]);
                }
                for (std::size_t n = 0; n < layer.sample.size(); ++n) {
                    const auto target = layer.binding.curve_bones[n];
                    if (!target) {
                        continue;
                    }
                    if (*target >= output.size()) {
                        return invalid_pose(failure);
                    }
                    accumulate(output[*target],
                        layer.sample[n],
                        skeleton.bones[*target],
                        layer.binding.translation_space,
                        layer.weight,
                        layer.mode);
                    if (trace && target == bone) {
                        step.samples.push_back(layer.sample[n]);
                    }
                }
                if (trace && !step.samples.empty()) {
                    step.after = record_transform(output[*bone]);
                    step.translation_weight = output[*bone].translation_weight;
                    trace->layers.push_back(std::move(step));
                }
            }
            return true;
        }

        bool evaluate_branches(const a::SkeletonData &skeleton,
            std::span<PoseRecord> output,
            std::vector<std::vector<PoseRecord>> &scratch,
            std::span<const PoseBranch> branches,
            std::span<const std::size_t> roots,
            std::span<const std::optional<PoseLayer>> leaves,
            std::optional<std::uint32_t> bone,
            BonePoseTrace *trace,
            diagnostics::Failure &failure) {
            struct Frame {
                std::size_t branch, child = 0;
            };
            std::vector<Frame> pending;
            const auto enter = [&](std::size_t index) {
                if (index >= branches.size() || pending.size() >= branches.size()) {
                    return invalid_pose(failure);
                }
                const auto depth = pending.size();
                const auto &branch = branches[index];
                if (branch.muted || branch.weight == 0) {
                    return true;
                }
                if (depth == scratch.size()) {
                    scratch.emplace_back();
                }
                scratch[depth].assign(output.size(), {});
                if (!sample_branch(skeleton, scratch[depth], branch, leaves, bone, trace, failure)) {
                    return false;
                }
                pending.push_back({index});
                return true;
            };
            for (const auto root : roots) {
                if (!enter(root)) {
                    return false;
                }
                while (!pending.empty()) {
                    auto &frame = pending.back();
                    const auto &branch = branches[frame.branch];
                    if (frame.child < branch.children.size()) {
                        if (!enter(branch.children[frame.child++])) {
                            return false;
                        }
                        continue;
                    }
                    const auto depth = pending.size() - 1;
                    const auto &source = scratch[depth];
                    auto target = depth ? std::span<PoseRecord>(scratch[depth - 1]) : output;
                    const auto merge = [&](std::size_t n) {
                        if (!source[n].rotated && !source[n].translated) {
                            return;
                        }
                        const auto before = record_transform(target[n]);
                        merge_record(target[n], source[n], branch);
                        if (trace && n == *bone) {
                            auto &step = trace->layers.emplace_back();
                            step.track_id = branch.id;
                            step.weight = branch.weight;
                            step.before = before;
                            step.after = record_transform(target[n]);
                            step.branch_output = record_transform(source[n]);
                            step.translation_weight = source[n].translation_weight;
                        }
                    };
                    if (branch.mask) {
                        for (const auto n : *branch.mask) {
                            if (n >= source.size()) {
                                return invalid_pose(failure);
                            }
                            merge(n);
                        }
                    } else {
                        for (std::size_t n = 0; n < source.size(); ++n) {
                            merge(n);
                        }
                    }
                    pending.pop_back();
                }
            }
            return true;
        }
    }

    bool Evaluator::evaluate(const Binding &binding,
        std::span<const SampledCurve> sample,
        a::AnimPlaybackMode mode,
        Pose &operation_output,
        diagnostics::Failure &operation_failure,
        float weight) {
        auto &pose = pending;
        reset_pose(skeleton, pose);
        if (!apply_sample(skeleton, pose.locals, binding, sample, mode, weight, {}, operation_failure) ||
            !finalize(skeleton, pose, operation_failure)) {
            return false;
        }
        std::swap(operation_output, pending);
        return true;
    }

    bool Evaluator::evaluate_per_curve(const Binding &binding,
        std::span<const SampledCurve> sample,
        std::span<const float> weights,
        a::AnimPlaybackMode mode,
        Pose &operation_output,
        diagnostics::Failure &operation_failure) {
        if (weights.size() != sample.size()) {
            operation_failure = diagnostics::Failure{"animation_weight_length",
                localization::message("message.animation.curve_weight_count_differs_from_binding_count",
                    {std::to_string(weights.size()), std::to_string(binding.curve_bones.size())})};
            return false;
        }
        auto &pose = pending;
        reset_pose(skeleton, pose);
        if (!apply_sample(skeleton, pose.locals, binding, sample, mode, 1, weights, operation_failure) ||
            !finalize(skeleton, pose, operation_failure)) {
            return false;
        }
        std::swap(operation_output, pending);
        return true;
    }

    bool Evaluator::evaluate_layers(std::span<const PoseLayer> layers,
        std::vector<a::BoneTransform> &operation_output,
        diagnostics::Failure &operation_failure,
        std::optional<std::uint32_t> trace_bone,
        BonePoseTrace *trace,
        std::span<const PoseBranch> branches,
        std::span<const std::size_t> branch_roots,
        std::span<const std::optional<PoseLayer>> branch_layers) {
        auto &pose = pending;
        reset_pose(skeleton, pose);
        const bool tracing = trace && trace_bone && *trace_bone < pose.locals.size();
        BonePoseTrace result;
        for (const auto &layer : layers) {
            if (tracing) {
                auto &step = result.layers.emplace_back();
                step.clip_id = layer.clip_id;
                step.source_frame = layer.source_frame;
                step.weight = layer.weight;
                step.before = pose.locals[*trace_bone];
            }
            if (!apply_sample(skeleton,
                    pose.locals,
                    layer.binding,
                    layer.sample,
                    layer.mode,
                    layer.weight,
                    {},
                    operation_failure)) {
                return false;
            }
            if (tracing) {
                auto &step = result.layers.back();
                step.after = pose.locals[*trace_bone];
                for (std::size_t n = 0; n < layer.sample.size(); ++n) {
                    if (layer.binding.curve_bones[n] == trace_bone) {
                        step.samples.push_back(layer.sample[n]);
                    }
                }
            }
        }
        if (!branch_roots.empty()) {
            tree_output.clear();
            tree_output.reserve(pose.locals.size());
            for (const auto &value : pose.locals) {
                tree_output.push_back({value.rotation, value.translation, 1, true, true});
            }
            if (!evaluate_branches(skeleton,
                    tree_output,
                    branch_stack,
                    branches,
                    branch_roots,
                    branch_layers,
                    trace_bone,
                    tracing ? &result : nullptr,
                    operation_failure)) {
                return false;
            }
            for (std::size_t n = 0; n < tree_output.size(); ++n) {
                const auto &record = tree_output[n];
                auto &value = pose.locals[n];
                value = record_transform(record);
                if (record.translation_weight != 0) {
                    for (auto &component : value.translation) {
                        component /= record.translation_weight;
                    }
                }
            }
        }
        if (!finalize(skeleton, pose, operation_failure)) {
            return false;
        }
        operation_output.swap(pose.worlds);
        if (tracing) {
            result.final_local = pose.locals[*trace_bone];
            result.final_world = operation_output[*trace_bone];
            *trace = std::move(result);
        }
        return true;
    }
    bool evaluate(const a::SkeletonData &skeleton,
        const Binding &binding,
        std::span<const SampledCurve> sample,
        a::AnimPlaybackMode mode,
        Pose &output,
        diagnostics::Failure &failure,
        float weight) {
        return Evaluator(skeleton).evaluate(binding, sample, mode, output, failure, weight);
    }
    bool evaluate_per_curve(const a::SkeletonData &skeleton,
        const Binding &binding,
        std::span<const SampledCurve> sample,
        std::span<const float> weights,
        a::AnimPlaybackMode mode,
        Pose &output,
        diagnostics::Failure &failure) {
        return Evaluator(skeleton).evaluate_per_curve(binding, sample, weights, mode, output, failure);
    }
    bool evaluate_layers(const a::SkeletonData &skeleton,
        std::span<const PoseLayer> layers,
        std::vector<a::BoneTransform> &output,
        diagnostics::Failure &failure) {
        return Evaluator(skeleton).evaluate_layers(layers, output, failure);
    }
} // namespace qcodex::animation

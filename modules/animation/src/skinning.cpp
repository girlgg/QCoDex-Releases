#include <qcodex/localization/message.hpp>
#include "rotation_math.hpp"
// Linear blend skinning and CPU dual-quaternion deformation.
#include <qcodex/animation/skinning.hpp>
#include <qcodex/diagnostics/cancellation.hpp>

namespace qcodex::animation {
    namespace {
        using Q = std::array<double, 4>;
        using V = std::array<double, 3>;

        using detail::conjugate;
        using detail::product;
        using detail::rotated;

        bool rotation(asset::BoneTransform value, Q &operation_output, diagnostics::Failure &operation_failure) {
            if (!value.validate(operation_failure)) {
                return false;
            }

            Q out;
            double sum = 0;
            for (std::size_t n = 0; n < 4; ++n) {
                out[n] = value.rotation[n];
                sum += out[n] * out[n];
            }
            const auto norm = std::sqrt(sum);
            for (auto &v : out) {
                v /= norm;
            }
            operation_output = std::move(out);
            return true;
        }
    } // namespace

    bool SkinningPalette::open(std::span<const asset::BoneTransform> bind,
        std::span<const asset::BoneTransform> pose,
        SkinningPalette &operation_output,
        diagnostics::Failure &operation_failure) {
        SkinningPalette result;
        if (bind.empty() || bind.size() > 65536 || bind.size() != pose.size()) {
            operation_failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.skinning.bind_and_pose_joint_counts_differ")};
            return false;
        }
        result.values.reserve(bind.size());
        result.dual.reserve(bind.size());
        for (std::size_t n = 0; n < bind.size(); ++n) {
            Q read_1;
            if (!rotation(pose[n], read_1, operation_failure)) {
                return false;
            }
            Q read_2;
            if (!rotation(bind[n], read_2, operation_failure)) {
                return false;
            }
            const auto q = product(std::move(read_1), conjugate(std::move(read_2)));
            const auto p = bind[n].translation;
            const auto offset = rotated(q, {p[0], p[1], p[2]});
            Rigid value;
            value.rotation = q;
            for (std::size_t a = 0; a < 3; ++a) {
                value.translation[a] = double(pose[n].translation[a]) - offset[a];
            }
            result.values.push_back(value);
            auto dual = product({value.translation[0], value.translation[1], value.translation[2], 0}, q);
            for (auto &v : dual) {
                v *= .5;
            }
            result.dual.push_back(dual);
        }
        operation_output = std::move(result);
        return true;
    }

    bool SkinningPalette::matrices(
        std::vector<std::array<float, 16>> &operation_output, diagnostics::Failure &operation_failure) const {
        std::vector<std::array<float, 16>> out;
        out.reserve(values.size());
        for (const auto &value : values) {
            std::array<float, 16> matrix{};
            for (std::size_t n = 0; n < 3; ++n) {
                V axis{};
                axis[n] = 1;
                const auto v = rotated(value.rotation, axis);
                for (std::size_t a = 0; a < 3; ++a) {
                    matrix[n * 4 + a] = float(v[a]);
                }
                matrix[12 + n] = float(value.translation[n]);
            }
            matrix[15] = 1;
            if (!std::ranges::all_of(matrix, [](float v) {
                return std::isfinite(v);
            })) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.skinning.pose_matrix_exceeds_finite_float_range")};
                return false;
            }
            out.push_back(matrix);
        }
        operation_output = std::move(out);
        return true;
    }

    std::vector<asset::Vec4> SkinningPalette::rotations() const {
        std::vector<asset::Vec4> out;
        out.reserve(values.size());
        for (const auto &value : values) {
            const auto &q = value.rotation;
            out.push_back({float(q[0]), float(q[1]), float(q[2]), float(q[3])});
        }
        return out;
    }

    bool SkinningPalette::blended_dual(const std::array<std::uint16_t, 8> &joints,
        const std::array<float, 8> &weights,
        SkinningPalette::Rigid &operation_output,
        diagnostics::Failure &operation_failure) const {
        const auto reference = values[joints[0]].rotation;
        Q real{}, dual{};
        // Preserve the unified consumer's original influence order and hemisphere.
        // Even zero-weight entries have validated joint indices; never sort slots.
        for (std::size_t n = 1; n <= 8; ++n) {
            const auto influence = n % 8;
            const auto joint = joints[influence];
            const auto &rotation = values[joint].rotation;
            double dot = 0;
            for (std::size_t a = 0; a < 4; ++a) {
                dot += rotation[a] * reference[a];
            }
            const auto weight = double(weights[influence]) * (dot < 0 ? -1. : 1.);
            for (std::size_t a = 0; a < 4; ++a) {
                real[a] += weight * rotation[a];
                dual[a] += weight * this->dual[joint][a];
            }
        }
        double sum = 0;
        for (auto v : real) {
            sum += v * v;
        }
        const auto norm = std::sqrt(sum);
        if (!std::isfinite(norm) || norm <= 1e-12) {
            operation_failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.skinning.degenerate_dual_quaternion_blend")};
            return false;
        }
        for (std::size_t a = 0; a < 4; ++a) {
            real[a] /= norm;
            dual[a] /= norm;
        }
        const auto translation = product(dual, conjugate(real));
        operation_output = Rigid{{2 * translation[0], 2 * translation[1], 2 * translation[2]}, real};
        return true;
    }

    bool SkinningPalette::deform_positions(std::span<const asset::Vec3> positions,
        const asset::SkinWeights &skin,
        std::vector<asset::Vec3> &operation_output,
        diagnostics::Failure &operation_failure,
        SkinningMethod method,
        std::stop_token stop,
        std::vector<asset::Vec4> *frames) const {
        if (!skin.validate(positions.size(), values.size(), operation_failure)) {
            return false;
        }

        if (skin.reference_pose_only) {
            operation_failure =
                diagnostics::Failure{skin.reference_pose_only->reason, skin.reference_pose_only->message};
            return false;
        }
        std::vector<asset::Vec3> out;
        std::vector<asset::Vec4> out_frames;
        if (frames && skin.weight_blend && method == SkinningMethod::source) {
            out_frames.reserve(positions.size());
        }
        out.reserve(positions.size());
        for (std::size_t n = 0; n < positions.size(); ++n) {
            if ((n & 1023) == 0) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
            }
            const auto p = positions[n];
            if (!std::ranges::all_of(p, [](float v) {
                return std::isfinite(v);
            })) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.skinning.nonfinite_source_position")};
                return false;
            }
            V sum{};
            const auto selected = method == SkinningMethod::source
                ? (skin.uses_dual_quaternion_skinning() ? SkinningMethod::dual_quaternion : SkinningMethod::linear)
                : method;
            switch (selected) {
            case SkinningMethod::linear: {
                for (std::size_t j = 0; j < 8; ++j) {
                    const auto &value = values[skin.joints[n][j]];
                    const auto v = rotated(value.rotation, {p[0], p[1], p[2]});
                    for (std::size_t a = 0; a < 3; ++a) {
                        sum[a] += double(skin.weights[n][j]) * (v[a] + value.translation[a]);
                    }
                }
                break;
            }
            case SkinningMethod::dual_quaternion: {
                Rigid value;
                if (!blended_dual(skin.joints[n], skin.weights[n], value, operation_failure)) {
                    return false;
                }
                sum = rotated(value.rotation, {p[0], p[1], p[2]});
                for (std::size_t a = 0; a < 3; ++a) {
                    sum[a] += value.translation[a];
                }
                if (method == SkinningMethod::source && skin.weight_blend) {
                    const auto alpha = skin.weight_blend->blend[n];
                    const auto source_frame = skin.weight_blend->frames[n];
                    Q frame =
                        product(value.rotation, {source_frame[0], source_frame[1], source_frame[2], source_frame[3]});
                    if (alpha != 0) {
                        V linear{};
                        Q alternate{};
                        for (std::size_t slot = 1; slot <= 8; ++slot) {
                            const auto influence = slot % 8;
                            const auto weight = double(skin.weights[n][influence]);
                            if (weight == 0) {
                                continue;
                            }
                            const auto &bone = values[skin.joints[n][influence]];
                            const auto position = rotated(bone.rotation, {p[0], p[1], p[2]});
                            for (std::size_t a = 0; a < 3; ++a) {
                                linear[a] += weight * (position[a] + bone.translation[a]);
                            }
                            auto candidate = product(
                                bone.rotation, {source_frame[0], source_frame[1], source_frame[2], source_frame[3]});
                            double dot = 0;
                            for (std::size_t a = 0; a < 4; ++a) {
                                dot += candidate[a] * alternate[a];
                            }
                            for (std::size_t a = 0; a < 4; ++a) {
                                alternate[a] += candidate[a] * weight * (dot < 0 ? -1 : 1);
                            }
                        }
                        double dot = 0;
                        for (std::size_t a = 0; a < 4; ++a) {
                            dot += alternate[a] * frame[a];
                        }
                        double norm = 0;
                        for (std::size_t a = 0; a < 4; ++a) {
                            frame[a] += alpha * (alternate[a] * (dot < 0 ? -1 : 1) - frame[a]);
                            norm += frame[a] * frame[a];
                        }
                        if (!std::isfinite(norm) || norm <= 1e-24) {
                            operation_failure = {"invalid_content", "Degenerate weight-blend frame"};
                            return false;
                        }
                        for (auto &component : frame) {
                            component /= std::sqrt(norm);
                        }
                        for (std::size_t a = 0; a < 3; ++a) {
                            sum[a] += alpha * (linear[a] - sum[a]);
                        }
                    }
                    if (frames) {
                        out_frames.push_back({float(frame[0]), float(frame[1]), float(frame[2]), float(frame[3])});
                    }
                }
                break;
            }
            default: {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.skinning.unknown_skinning_method")};
                return false;
            }
            }
            asset::Vec3 next{float(sum[0]), float(sum[1]), float(sum[2])};
            if (!std::ranges::all_of(next, [](float v) {
                return std::isfinite(v);
            })) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.skinning.deformed_position_exceeds_finite_float_range")};
                return false;
            }
            out.push_back(next);
        }
        operation_output = std::move(out);
        if (frames) {
            *frames = std::move(out_frames);
        }
        return true;
    }
} // namespace qcodex::animation

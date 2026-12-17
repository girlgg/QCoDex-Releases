#include "geometry_math.hpp"
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
namespace qcodex::pipeline {
    using namespace geometry_math;
    namespace {
        render::Matrix shape_transform(V position, V scale, asset::Vec4 q = {0, 0, 0, 1}) {
            const auto [x, y, z, w] = q;
            return {(1 - 2 * (y * y + z * z)) * scale[0],
                2 * (x * y + w * z) * scale[0],
                2 * (x * z - w * y) * scale[0],
                0,
                2 * (x * y - w * z) * scale[1],
                (1 - 2 * (x * x + z * z)) * scale[1],
                2 * (y * z + w * x) * scale[1],
                0,
                2 * (x * z + w * y) * scale[2],
                2 * (y * z - w * x) * scale[2],
                (1 - 2 * (x * x + y * y)) * scale[2],
                0,
                position[0],
                position[1],
                position[2],
                1};
        }
    }
    bool prepare_pose_skeleton(const asset::SkeletonData &source,
        std::span<const asset::BoneTransform> worlds,
        SkeletonDisplay &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        SkeletonDisplay result;
        if (!source.bind_pose_verified) {
            operation_output = std::move(result);
            return true;
        }
        if (!source.validate(operation_failure)) {
            return false;
        }

        if (!worlds.empty() && worlds.size() != source.bones.size()) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.display-geometry.pose_skeleton_joint_count_differs")};
            return false;
        }
        if (source.bones.size() > UINT32_MAX) {
            operation_failure = diagnostics::Failure{"resource_limit",
                qcodex::localization::message("message.display-geometry.skeleton_display_instance_range_overflow")};
            return false;
        }
        V low{INFINITY, INFINITY, INFINITY}, high{-INFINITY, -INFINITY, -INFINITY};
        for (const auto &bone : source.bones) {
            for (std::size_t a = 0; a < 3; ++a) {
                low[a] = std::min(low[a], bone.reference_world.translation[a]);
                high[a] = std::max(high[a], bone.reference_world.translation[a]);
            }
        }
        double squared = 0;
        for (std::size_t a = 0; a < 3; ++a) {
            const auto delta = double(high[a]) - double(low[a]);
            squared += delta * delta;
        }
        const auto radius = static_cast<float>((std::max)(std::sqrt(squared) * .004, 1e-6));
        result.joints.reserve(source.bones.size());
        result.bones.reserve(source.bones.size() - source.root_count);
        low = {INFINITY, INFINITY, INFINITY};
        high = {-INFINITY, -INFINITY, -INFINITY};
        const auto position = [&](std::size_t n) {
            return worlds.empty() ? source.bones[n].reference_world.translation : worlds[n].translation;
        };
        for (std::size_t n = 0; n < source.bones.size(); ++n) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &bone = source.bones[n];
            const auto end = position(n);
            if (!std::ranges::all_of(end, [](float v) {
                return std::isfinite(v);
            })) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.display-geometry.pose_skeleton_position_is_nonfinite")};
                return false;
            }
            for (std::size_t a = 0; a < 3; ++a) {
                low[a] = std::min(low[a], end[a]);
                high[a] = std::max(high[a], end[a]);
            }
            if (auto instance = render::make_scene_instance(shape_transform(end, {radius, radius, radius}))) {
                result.joints.push_back(*instance);
            }
            if (!bone.parent) {
                continue;
            }
            const auto start = position(*bone.parent);
            const auto delta = sub(end, start);
            const auto size = length(delta);
            if (size <= radius * .01f) {
                render::SceneInstance hidden;
                hidden.transform = {};
                hidden.transform[15] = 1;
                result.bones.push_back(hidden);
                continue;
            }
            const auto width = std::clamp(size * .09f, radius, radius * 3);
            const auto direction = unit(delta);
            asset::Vec4 rotation;
            // The shortest arc from +Z, with the original opposite-axis fallback.
            if (direction[2] < -0.9999999f) {
                rotation = {1, 0, 0, 0};
            } else {
                rotation = {-direction[1], direction[0], 0, 1 + direction[2]};
                const auto norm =
                    std::sqrt(rotation[0] * rotation[0] + rotation[1] * rotation[1] + rotation[3] * rotation[3]);
                for (auto &v : rotation) {
                    v /= norm;
                }
            }
            if (auto instance = render::make_scene_instance(shape_transform(start, {width, width, size}, rotation))) {
                result.bones.push_back(*instance);
            }
        }
        if (!result.joints.empty()) {
            for (std::size_t a = 0; a < 3; ++a) {
                low[a] -= radius * 5;
                high[a] += radius * 5;
            }
            result.bounds = render::SpatialBounds{low, high};
        }
        operation_output = std::move(result);
        return true;
    }
}

#include <qcodex/animation/animation.hpp>
#include <numeric>

namespace qcodex::animation {
    namespace {
        using asset::Vec3;
        using asset::Vec4;

        Vec3 difference(const Vec3 &a, const Vec3 &b) {
            return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
        }

        Vec3 add_scaled(const Vec3 &a, const Vec3 &b, float scale) {
            return {a[0] + b[0] * scale, a[1] + b[1] * scale, a[2] + b[2] * scale};
        }

        Vec3 cross(const Vec3 &a, const Vec3 &b) {
            return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        }

        template<std::size_t N> float dot(const std::array<float, N> &a, const std::array<float, N> &b) {
            return std::inner_product(a.begin(), a.end(), b.begin(), 0.f);
        }

        float length(const Vec3 &value) {
            return std::hypot(value[0], value[1], value[2]);
        }

        Vec3 unit(const Vec3 &value, float magnitude) {
            return {value[0] / magnitude, value[1] / magnitude, value[2] / magnitude};
        }

        Vec3 perpendicular(const Vec3 &direction) {
            const auto axis = std::abs(direction[0]) < .75f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
            const auto normal = cross(direction, axis);
            return unit(normal, length(normal));
        }

        Vec4 shortest_arc(const Vec3 &from, const Vec3 &to, float segment_length) {
            const auto a = unit(from, segment_length);
            const auto b = unit(to, segment_length);
            const float cosine = dot(a, b);
            if (cosine < -.999999f) {
                const auto axis = perpendicular(a);
                return {axis[0], axis[1], axis[2], 0};
            }
            const auto axis = cross(a, b);
            return normalize_rotation({axis[0], axis[1], axis[2], 1 + cosine});
        }
    }

    bool solve_two_bone_ik(
        std::array<asset::BoneTransform, 3> &chain, const asset::BoneTransform &target, float weight) {
        const auto upper = difference(chain[1].translation, chain[0].translation);
        const auto lower = difference(chain[2].translation, chain[1].translation);
        const auto upper_length = length(upper);
        const auto lower_length = length(lower);
        const float reach = upper_length + lower_length;
        if (!std::isfinite(reach) || reach <= 0 || (std::min)(upper_length, lower_length) <= reach * .000001f) {
            return false;
        }
        if (weight == 0) {
            return true;
        }

        const auto &root = chain[0].translation;
        const auto goal =
            add_scaled(chain[2].translation, difference(target.translation, chain[2].translation), weight);
        auto ray = difference(goal, root);
        const auto goal_distance = length(ray);
        if (!std::isfinite(goal_distance)) {
            return false;
        }
        const float epsilon = reach * .000001f;
        if (goal_distance < epsilon) {
            ray = difference(chain[2].translation, root);
            if (length(ray) < epsilon) {
                ray = upper;
            }
        }
        const auto direction = unit(ray, length(ray));
        const auto distance =
            (std::clamp)(goal_distance, (std::max)(std::abs(upper_length - lower_length), epsilon), reach);
        auto bend = add_scaled(upper, direction, -dot(upper, direction));
        if (length(bend) < epsilon) {
            bend = cross(cross(upper, lower), direction);
        }
        const auto bend_length = length(bend);
        const auto bend_direction = bend_length > epsilon ? unit(bend, bend_length) : perpendicular(direction);

        // 余弦定理给出肘部沿目标轴的投影，垂向长度在原方位上保留弯曲。
        const auto projection = float(
            (double(upper_length) * upper_length - double(lower_length) * lower_length + double(distance) * distance) /
            (2. * distance));
        const auto height =
            float(std::sqrt((std::max)(0., double(upper_length) * upper_length - double(projection) * projection)));
        const auto solved_upper = add_scaled(add_scaled({}, direction, projection), bend_direction, height);
        const auto solved_wrist = add_scaled(root, direction, distance);
        const auto solved_elbow = add_scaled(root, solved_upper, 1);
        const auto solved_lower = difference(solved_wrist, solved_elbow);
        const auto upper_turn = shortest_arc(upper, solved_upper, upper_length);
        const auto lower_turn = shortest_arc(rotate(upper_turn, lower), solved_lower, lower_length);
        const auto elbow_rotation = multiply(lower_turn, multiply(upper_turn, chain[1].rotation));
        const auto hand_rotation = chain[2].rotation;
        const auto sign = dot(hand_rotation, target.rotation) < 0 ? -1.f : 1.f;
        Vec4 end_rotation;
        for (std::size_t n = 0; n < end_rotation.size(); ++n) {
            end_rotation[n] = std::lerp(hand_rotation[n], sign * target.rotation[n], weight);
        }

        chain[0].rotation = normalize_rotation(multiply(upper_turn, chain[0].rotation));
        chain[1] = {solved_elbow, normalize_rotation(elbow_rotation)};
        chain[2] = {solved_wrist, normalize_rotation(end_rotation)};
        return true;
    }
}

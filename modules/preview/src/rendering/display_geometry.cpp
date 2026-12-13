#include <qcodex/localization/message.hpp>
#include "display_geometry.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace qcodex::preview {
    using namespace materials;
    namespace {
        using V = asset::Vec3;
        V sub(V a, V b) {
            return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
        }
        V cross(V a, V b) {
            return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        }
        float length(V v) {
            return std::sqrt((v[0] * v[0] + v[1] * v[1]) + v[2] * v[2]);
        }
        V unit(V v) {
            const auto n = length(v);
            return n > 0 ? V{v[0] / n, v[1] / n, v[2] / n} : V{};
        }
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
        template<class T>
        void buffer(render::PassPlan &plan,
            std::string id,
            VkBufferUsageFlags usage,
            const std::vector<T> &values,
            bool immutable = true) {
            const auto bytes = std::as_bytes(std::span(values));
            plan.resources.push_back(
                {std::move(id), render::PassBuffer{bytes.size(), usage, {bytes.begin(), bytes.end()}}, immutable});
        }
        struct DirectionSample {
            asset::Vec4 position{}, normal{}, tangent{};
            std::array<std::uint32_t, 4> joints0{};
            asset::Vec4 weights0{};
            std::array<std::uint32_t, 4> joints1{};
            asset::Vec4 weights1{};
            std::array<std::uint32_t, 4> valid{};
        };
        struct ShapeVertex {
            V position, normal;
        };
        static_assert(
            sizeof(DirectionSample) == 128 && offsetof(DirectionSample, valid) == 112 && sizeof(ShapeVertex) == 24);
    } // namespace
    bool prepare_skeleton_display(const asset::SkeletonData &source,
        SkeletonDisplay &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        SkeletonDisplay read_1;
        if (!prepare_pose_skeleton(source, {}, read_1, operation_failure, cancel)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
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
    void prepare_collision_display(SceneGeometry &scene, std::shared_ptr<const asset::ModelPhysics> physics) {
        if (!physics) {
            return;
        }
        const auto map = [](const render::Matrix &matrix, asset::Vec3 v) {
            asset::Vec3 result{};
            for (std::size_t i = 0; i < 3; ++i) {
                result[i] = matrix[i] * v[0] + matrix[i + 4] * v[1] + matrix[i + 8] * v[2] + matrix[i + 12];
            }
            return result;
        };
        auto display = std::make_shared<CollisionDisplay>();
        display->source = std::move(physics);
        const auto &source = *display->source;
        render::Matrix transform = render::identity_matrix;
        if (source.model_from_physics) {
            transform = *source.model_from_physics;
        } else {
            render::SpatialBounds bounds{{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
            const auto expand = [&](const asset::Vec3 &point) {
                for (std::size_t i = 0; i < 3; ++i) {
                    bounds.min[i] = (std::min)(bounds.min[i], point[i]);
                    bounds.max[i] = (std::max)(bounds.max[i], point[i]);
                }
            };
            for (const auto &body : source.bodies) {
                expand(body.position);
                for (const auto &vertex : body.vertices) {
                    expand(vertex);
                }
            }
            if (const auto normal = render::display_normalization(bounds);
                normal && scene.display_model[0] > 0 && scene.display_model[5] > 0 && scene.display_model[10] > 0) {
                for (std::size_t i = 0; i < 3; ++i) {
                    const auto axis = i * 5;
                    transform[axis] = normal->transform[axis] / scene.display_model[axis];
                    transform[12 + i] =
                        (normal->transform[12 + i] - scene.display_model[12 + i]) / scene.display_model[axis];
                }
            }
        }
        for (const auto &body : source.bodies) {
            const auto first = static_cast<std::uint32_t>(display->vertices.size());
            for (const auto &triangle : body.triangles) {
                for (const auto index : triangle) {
                    display->vertices.push_back(map(transform, body.vertices[index]));
                }
            }
            display->draws.push_back({first, static_cast<std::uint32_t>(display->vertices.size()) - first, 0});
        }
        for (const auto &joint : source.constraints) {
            const auto first = static_cast<std::uint32_t>(display->vertices.size());
            for (const auto index : joint.bodies) {
                display->vertices.push_back(map(transform, source.bodies[index].position));
            }
            display->draws.push_back({first, 0, 2});
        }
        scene.collision = std::move(display);
    }

    bool prepare_display_geometry(render::PassPlan &plan,
        const SceneGeometry &source,
        const std::string &prefix,
        DisplayGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        DisplayGeometry result;
        if (source.collision && !source.collision->vertices.empty()) {
            buffer(plan, prefix + "/collision/vertices", VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, source.collision->vertices);
        }
        result.samples.resize(source.meshes.size());
        std::uint64_t total = 0;
        for (const auto &mesh : source.meshes) {
            total += mesh.vertices.size();
        }
        std::uint64_t remaining = 4096;
        for (std::size_t n = 0; n < source.meshes.size(); ++n) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &mesh = source.meshes[n];
            const auto size = std::uint64_t(mesh.vertices.size());
            const auto count = size && remaining
                ? (std::min)({(std::max)(size * remaining / (std::max)(total, std::uint64_t(1)), std::uint64_t(1)),
                      remaining,
                      size})
                : 0;
            remaining -= count;
            total -= size;
            result.samples[n] = static_cast<std::uint32_t>(count);
            if (!count) {
                continue;
            }
            std::vector<DirectionSample> values;
            values.reserve(count);
            for (std::uint64_t i = 0; i < count; ++i) {
                const auto index = i * (size / count) + i * (size % count) / count;
                const auto &v = mesh.vertices[index];
                if (index >= mesh.direction_flags.size()) {
                    operation_failure =
                        diagnostics::Failure{"invalid_content", "Geometry direction sample index is out of range"};
                    return false;
                }
                const auto flags = mesh.direction_flags[index];
                DirectionSample sample;
                sample.position = {v.position[0], v.position[1], v.position[2], v.weight_blend};
                sample.normal = {v.normal[0], v.normal[1], v.normal[2], 0};
                sample.tangent = v.tangent;
                sample.weights0 = v.weights0;
                sample.weights1 = v.weights1;
                for (std::size_t j = 0; j < 4; ++j) {
                    sample.joints0[j] = v.joints[j] & 65535u;
                    sample.joints1[j] = v.joints[j] >> 16;
                }
                sample.valid = {std::uint32_t((flags & render::direction_normal) != 0),
                    std::uint32_t((flags & render::direction_tangent) != 0),
                    static_cast<std::uint32_t>(index),
                    0};
                values.push_back(sample);
            }
            buffer(plan,
                prefix + "/mesh/" + std::to_string(mesh.mesh) + "/directions",
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                values);
        }
        if (source.skeleton.joints.empty()) {
            operation_output = std::move(result);
            return true;
        }
        std::vector<ShapeVertex> sphere, bone;
        std::vector<std::uint32_t> sphere_indices, bone_indices;
        constexpr unsigned rings = 6, sides = 10;
        for (unsigned y = 0; y <= rings; ++y) {
            const auto phi = float(y) * std::numbers::pi_v<float> / float(rings);
            for (unsigned x = 0; x <= sides; ++x) {
                const auto theta = float(x) * (2 * std::numbers::pi_v<float>) / float(sides);
                V p{std::sin(phi) * std::cos(theta), std::sin(phi) * std::sin(theta), std::cos(phi)};
                sphere.push_back({p, p});
            }
        }
        for (unsigned y = 0; y < rings; ++y) {
            for (unsigned x = 0; x < sides; ++x) {
                const auto a = y * (sides + 1) + x;
                const auto b = a + 1;
                const auto c = a + sides + 1;
                const auto d = c + 1;
                if (y > 0) {
                    sphere_indices.insert(sphere_indices.end(), {a, b, c});
                }
                if (y < rings - 1) {
                    sphere_indices.insert(sphere_indices.end(), {c, b, d});
                }
            }
        }
        const std::array<V, 4> base{{{-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}}};
        const auto triangle = [&](V a, V b, V c) {
            const auto normal = unit(cross(sub(b, a), sub(c, a)));
            for (const auto p : {a, b, c}) {
                bone_indices.push_back(static_cast<std::uint32_t>(bone.size()));
                bone.push_back({p, normal});
            }
        };
        triangle(base[2], base[1], base[0]);
        triangle(base[3], base[2], base[0]);
        for (std::size_t i = 0; i < 4; ++i) {
            triangle(base[i], base[(i + 1) % 4], {0, 0, 1});
        }
        result.sphere_indices = static_cast<std::uint32_t>(sphere_indices.size());
        result.bone_indices = static_cast<std::uint32_t>(bone_indices.size());
        const auto stem = prefix + "/skeleton/";
        buffer(plan, stem + "sphere", VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, sphere);
        buffer(plan, stem + "sphere-indices", VK_BUFFER_USAGE_INDEX_BUFFER_BIT, sphere_indices);
        buffer(plan, stem + "joints", VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, source.skeleton.joints, false);
        if (!source.skeleton.bones.empty()) {
            buffer(plan, stem + "bone", VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, bone);
            buffer(plan, stem + "bone-indices", VK_BUFFER_USAGE_INDEX_BUFFER_BIT, bone_indices);
            buffer(plan, stem + "bones", VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, source.skeleton.bones, false);
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::preview

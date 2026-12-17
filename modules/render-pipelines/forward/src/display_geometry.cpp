#include "geometry_math.hpp"
#include <qcodex/localization/message.hpp>
#include <qcodex/forward/display_geometry.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace qcodex::pipeline {
    using namespace materials;
    namespace {
        using namespace geometry_math;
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
} // namespace qcodex::pipeline

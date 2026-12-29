#include <qcodex/forward/model.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/pipeline/scene_geometry.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace qcodex::pipeline {
    using namespace materials;
    bool material_primitive_compatible(const MaterialProgram &material, diagnostics::Failure &failure) {
        const auto &program = material.execution;
        if (program.material_vertex_channels || program.deforms_vertices || program.prepared_positions ||
            program.mesh_source_buffer || program.receiver_overlay) {
            failure = {"requires_asset_geometry",
                qcodex::localization::message(
                    "message.material-primitive.this_material_requires_an_asset_mesh_preview_it_in_a_model_or_map")};
            return false;
        }
        if (program.material_instance_channels) {
            failure = {"primitive_instance_missing",
                qcodex::localization::message(
                    "message.material-primitive.the_primitive_lacks_the_per_instance_source_required_by_the_program_preview_it")};
            return false;
        }
        return true;
    }
    bool prepare_material_primitive(const Pipeline &pipeline,
        std::shared_ptr<const Instance> material,
        int shape,
        bool wire,
        SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!material) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.primitive-geometry.material_preview_has_no_instance")};
            return false;
        }
        if (!pipeline.supports_primitive(*material->program, operation_failure)) {
            return false;
        }
        if (shape != 1 && shape != 2) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.primitive-geometry.unknown_material_preview_primitive")};
            return false;
        }
        SceneGeometry result;
        result.material_primitive = true;
        // Built-in unit sphere/plane are authored in metres.
        result.source_units_per_meter = 1;
        result.reference_joints = {render::identity_matrix};
        PreparedMeshGeometry mesh;
        std::vector<std::uint32_t> indices;
        mesh.native_program = material->program->description.key;
        mesh.material_inputs_prepared = true;
        mesh.material = std::move(material);
        qcodex::render::GraphicsState read_2_input_value;
        if (!render::scene_vertex_state(read_2_input_value, operation_failure)) {
            return false;
        }
        auto read_2 = std::move(read_2_input_value);
        mesh.vertex_state = std::move(read_2);
        const auto vertex = [](asset::Vec3 p, asset::Vec3 n, asset::Vec2 uv) {
            render::SceneVertex value;
            value.position = p;
            value.normal = n;
            value.tangent = {1, 0, 0, -1};
            value.texcoords_01 = {uv[0], uv[1], uv[0], uv[1]};
            value.texcoords_23 = value.texcoords_01;
            value.color = {1, 1, 1, 1};
            for (auto &frame : value.normal_transforms) {
                frame = {1, 0, 0, 1};
            }
            return value;
        };
        if (shape == 2) {
            mesh.vertices = {vertex({-1, 0, -1}, {0, -1, 0}, {0, 1}),
                vertex({1, 0, -1}, {0, -1, 0}, {1, 1}),
                vertex({1, 0, 1}, {0, -1, 0}, {1, 0}),
                vertex({-1, 0, 1}, {0, -1, 0}, {0, 0})};
            indices = {0, 1, 2, 0, 2, 3};
        } else {
            constexpr std::uint32_t rings = 24, sides = 48;
            for (std::uint32_t y = 0; y <= rings; ++y) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto v = float(y) / rings;
                const auto a = v * std::numbers::pi_v<float>;
                for (std::uint32_t x = 0; x <= sides; ++x) {
                    const auto u = float(x) / sides;
                    const auto b = u * (2 * std::numbers::pi_v<float>);
                    const asset::Vec3 p{std::sin(a) * std::cos(b), std::sin(a) * std::sin(b), std::cos(a)};
                    auto value = vertex(p, p, {u, v});
                    value.tangent = {-std::sin(b), std::cos(b), 0, -1};
                    mesh.vertices.push_back(value);
                }
            }
            for (std::uint32_t y = 0; y < rings; ++y) {
                for (std::uint32_t x = 0; x < sides; ++x) {
                    const auto a = y * (sides + 1) + x;
                    const auto b = a + sides + 1;
                    if (y > 0) {
                        indices.insert(indices.end(), {a, b, a + 1});
                    }
                    if (y + 1 < rings) {
                        indices.insert(indices.end(), {a + 1, b, b + 1});
                    }
                }
            }
        }
        render::SpatialBounds bounds{{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
        for (const auto &value : mesh.vertices) {
            for (unsigned axis = 0; axis < 3; ++axis) {
                bounds.min[axis] = std::min(bounds.min[axis], value.position[axis]);
                bounds.max[axis] = std::max(bounds.max[axis], value.position[axis]);
            }
        }
        mesh.indices = std::move(indices);
        if (wire) {
            for (std::size_t n = 0; n < mesh.indices.size(); n += 3) {
                const auto a = mesh.indices[n];
                const auto b = mesh.indices[n + 1];
                const auto c = mesh.indices[n + 2];
                mesh.wire_indices.insert(mesh.wire_indices.end(), {a, b, b, c, c, a});
            }
        }
        mesh.direction_flags.assign(mesh.vertices.size(), render::direction_normal | render::direction_tangent);
        std::shared_ptr<const qcodex::render::InstanceSet> read_1_input_value;
        if (!render::InstanceSet::prepare(
                {render::SceneInstance{}}, bounds, true, read_1_input_value, operation_failure, {}, stop)) {
            return false;
        }
        auto read_1 = std::move(read_1_input_value);
        mesh.placements = std::move(read_1);
        result.meshes.push_back(std::move(mesh));
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::pipeline

#include <qcodex/render/geometry.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <cstring>
#include <qcodex/localization/message.hpp>
#include <qcodex/render/scene_data.hpp>
#include <qcodex/render/camera.hpp>
#include <algorithm>
#include <cmath>

namespace qcodex::render {
    const SkyRegion *select_sky_region(
        std::span<const SkyRegion> regions, const Matrix &display_model, const std::array<float, 3> &display_eye) {
        if (regions.empty()) {
            return nullptr;
        }
        const auto source_model = inverse(display_model);
        if (!source_model) {
            return nullptr;
        }
        const auto eye = transform_point(*source_model, display_eye);
        const auto found = std::ranges::find_if(regions, [&](const SkyRegion &region) {
            return std::ranges::any_of(region.groups, [&](const auto &group) {
                return std::ranges::all_of(group, [&](const auto &plane) {
                    return eye[0] * plane[0] + eye[1] * plane[1] + eye[2] * plane[2] <= plane[3];
                });
            });
        });
        return found != regions.end() ? &*found : nullptr;
    }

    // Byte-address readers in ray_deform and path_material share these offsets.
    static_assert(offsetof(SceneVertex, joints) == 76 && offsetof(SceneVertex, weights0) == 92 &&
        offsetof(SceneVertex, weights1) == 124);

    bool GeometryVertices::read_bytes(std::size_t offset,
        std::span<std::byte> output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        const auto count = size() * sizeof(render::SceneVertex);
        if (offset > count || output.size() > count - offset) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "Prepared vertex byte read exceeds its source"};
            return false;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (output.empty()) {
            return true;
        }
        if (!vertex_source) {
            std::memcpy(output.data(), reinterpret_cast<const std::byte *>(owned.data()) + offset, output.size());
            return true;
        }
        std::size_t written = 0;
        while (written < output.size()) {
            if ((offset / sizeof(render::SceneVertex) & 1023) == 0) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
            }
            const auto value = at(offset / sizeof(render::SceneVertex));
            const auto inside = offset % sizeof(value),
                       bytes = (std::min)(sizeof(value) - inside, output.size() - written);
            std::memcpy(output.data() + written, reinterpret_cast<const std::byte *>(&value) + inside, bytes);
            written += bytes;
            offset += bytes;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        return true;
    }
    std::string_view technique_name(Technique value) {
        switch (value) {
        case Technique::deferred:
            return "deferred";
        case Technique::path_tracing:
            return "path_tracing";
        case Technique::forward:
            return "forward";
        default:
            return "unknown";
        }
    }
    std::optional<SceneInstance> make_scene_instance(const Matrix &m) {
        if (!std::ranges::all_of(m,
                [](float v) {
            return std::isfinite(v);
        }) ||
            m[3] != 0 || m[7] != 0 || m[11] != 0 || m[15] != 1) {
            return {};
        }
        using V = std::array<double, 3>;
        const auto cross = [](V a, V b) -> V {
            return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        };
        const V a{m[0], m[1], m[2]}, b{m[4], m[5], m[6]}, c{m[8], m[9], m[10]};
        const std::array<V, 3> cofactor{cross(b, c), cross(c, a), cross(a, b)};
        const auto determinant = a[0] * cofactor[0][0] + a[1] * cofactor[0][1] + a[2] * cofactor[0][2];
        if (!std::isfinite(determinant) || determinant == 0) {
            return {};
        }
        SceneInstance result;
        result.transform = m;
        for (std::size_t column = 0; column < 3; ++column) {
            double inverse_translation = 0;
            for (std::size_t row = 0; row < 3; ++row) {
                const auto value = cofactor[column][row] / determinant;
                const auto converted = static_cast<float>(value);
                if (!std::isfinite(converted)) {
                    return {};
                }
                result.normal_columns[column][row] = converted;
                inverse_translation -= value * m[12 + row];
            }
            if (!std::isfinite(static_cast<float>(inverse_translation))) {
                return {};
            }
        }
        result.normal_columns[0][3] = static_cast<float>(std::copysign(1., determinant));
        return result;
    }
    bool scene_vertex_state(GraphicsState &operation_output,
        diagnostics::Failure &operation_failure,
        std::uint32_t vertex_channels,
        std::uint32_t instance_channels) {
        if (vertex_channels > 8 || instance_channels > 4) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.scene-data.scene_material_channel_capacity_exceeded")};
            return false;
        }
        GraphicsState state;
        state.vertices = {{0, sizeof(SceneVertex), VK_VERTEX_INPUT_RATE_VERTEX},
            {1, sizeof(SceneInstance), VK_VERTEX_INPUT_RATE_INSTANCE}};
        const auto attribute = [&](std::uint32_t location, std::uint32_t binding, VkFormat format, std::size_t offset) {
            state.attributes.push_back({location, binding, format, static_cast<std::uint32_t>(offset)});
        };
        attribute(0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SceneVertex, position));
        attribute(1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(SceneVertex, normal));
        attribute(2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SceneVertex, tangent));
        attribute(3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SceneVertex, texcoords_01));
        attribute(4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SceneVertex, color));
        attribute(5, 0, VK_FORMAT_R32G32B32A32_UINT, offsetof(SceneVertex, joints));
        attribute(6, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SceneVertex, weights0));
        attribute(7, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SceneVertex, texcoords_23));
        attribute(8, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SceneVertex, weights1));
        for (std::uint32_t i = 0; i < 4; ++i) {
            attribute(9 + i, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SceneInstance, transform) + i * 16);
        }
        for (std::uint32_t i = 0; i < 3; ++i) {
            attribute(13 + i, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SceneInstance, normal_columns) + i * 16);
            attribute(16 + i, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SceneVertex, normal_transforms) + i * 16);
        }
        if (vertex_channels) {
            state.vertices.push_back({2, vertex_channels * 16, VK_VERTEX_INPUT_RATE_VERTEX});
            for (std::uint32_t i = 0; i < vertex_channels; ++i) {
                attribute(19 + i, 2, VK_FORMAT_R32G32B32A32_SFLOAT, i * 16);
            }
        }
        for (std::uint32_t i = 0; i < instance_channels; ++i) {
            attribute(27 + i, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SceneInstance, material_values) + i * 16);
        }
        attribute(31, 1, VK_FORMAT_R32_UINT, offsetof(SceneInstance, baked_sample));
        operation_output = std::move(state);
        return true;
    }
} // namespace qcodex::render

#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
#include "material_model_source.hpp"
#include "geometry.hpp"
namespace qcodex::asset_readers::ff25::native::material_model_source {
    bool packed_card(const materials::Declaration &contract,
        const geometry::MeshSnapshot &snapshot,
        const asset::MeshData &mesh,
        material::VertexMaterialInputs &operation_output,
        MaterialError &operation_failure) {
        using namespace geometry;
        const auto unknown = [](localization::Text reason) {
            return diagnostics::Failure{"semantic_unknown", std::move(reason)};
        };
        if (!snapshot.static_reference_geometry || mesh.skin) {
            operation_failure = unknown(localization::message(
                "message.material-packed-card.packed_card_has_no_original_static_reference_model_source"));
            return false;
        }
        if (diagnostics::Failure validation_failure; !mesh.validate(validation_failure)) {
            operation_failure = validation_failure;
            return false;
        }
        const auto *indices = std::get_if<ParsedIndices>(&snapshot.native_indices);
        if (!indices || indices->state != "source_parsed") {
            operation_failure = unknown(localization::message(
                "message.material-packed-card.packed_card_has_no_corresponding_source_parsed_triangles"));
            return false;
        }
        if (diagnostics::Failure validation_failure; !validate_source_indices(*indices, mesh, validation_failure)) {
            operation_failure = validation_failure;
            return false;
        }
        const ByteSpan header = indices->surface_header.bytes;
        const auto &layout = index_layout(*indices);
        std::uint16_t flags;
        if (diagnostics::Failure read_failure; !u16(header, layout.flags, flags, read_failure)) {
            operation_failure = read_failure;
            return false;
        }
        if (flags != 0x41 && flags != 0x63) {
            operation_failure = unknown(localization::message(
                "message.material-packed-card.original_vertex_layout_has_no_supported_packed_card_control_encoding"));
            return false;
        }
        bool primary_frame;
        if (diagnostics::Failure declaration_failure;
            !materials::declarations::optional(contract, "primary_frame", false, primary_frame, declaration_failure)) {
            operation_failure = declaration_failure;
            return false;
        }
        if (primary_frame && !primary_frame_source(snapshot, *indices, mesh, operation_failure)) {
            return false;
        }
        const auto &inputs = snapshot.native_vertex_inputs;
        if (diagnostics::Failure validation_failure;
            !validate_native_vertices(inputs, layout, mesh.positions.size(), validation_failure)) {
            operation_failure = validation_failure;
            return false;
        }
        const auto checked = [&](const auto &channel, const char *rule, std::size_t offset) {
            if (channel.state != "decoded") {
                operation_failure = unknown(localization::message(
                    "message.material-packed-card.packed_card_original_vertex_channel_is_unresolved"));
                return false;
            }
            if (!channel.provenance || !channel.values) {
                operation_failure =
                    diagnostics::Failure{"invalid_content", "Missing packed card channel values or provenance"};
                return false;
            }
            const auto &source = *channel.provenance;
            std::uint32_t start;
            if (diagnostics::Failure read_failure; !u32(header, offset, start, read_failure)) {
                operation_failure = read_failure;
                return false;
            }
            const auto buffer = indices->buffer_bytes;
            if (source.rule != rule || source.header_offset != offset || source.surface_flags != flags ||
                source.declared_vertices != mesh.positions.size() || source.buffer_bytes != buffer ||
                !source.stream_offset || source.stream_offset != start || start == UINT32_MAX || start > buffer ||
                std::uint64_t(mesh.positions.size()) * 4 > buffer - start) {
                operation_failure = unknown(localization::message(
                    "message.material-packed-card.packed_card_vertex_channel_differs_from_original_triangle_header_buffer_source"));
                return false;
            }
            return true;
        };
        if (!checked(inputs.packed_colors, "ff25-f0-native-vertex-v1", layout.color_offset) ||
            !checked(inputs.secondary_uvs, "ff25-f0-native-vertex-v1", layout.secondary_uv_offset) ||
            !checked(inputs.packed_primary_qtangents, "ff25-f0-primary-qtangent-v1", layout.frame_offset)) {
            return false;
        }
        const auto &colors = *inputs.packed_colors.values;
        const auto &secondary = *inputs.secondary_uvs.values;
        const auto &qtangents = *inputs.packed_primary_qtangents.values;
        std::vector<asset::Vec4> controls, rotations, normals;
        controls.reserve(mesh.positions.size());
        rotations.reserve(mesh.positions.size());
        normals.reserve(mesh.positions.size());
        for (std::size_t n = 0; n < mesh.positions.size(); ++n) {
            const auto word = colors[n];
            const auto q = qtangents[n];
            bool read_13;
            if (diagnostics::Failure read_13_failure;
                !materials::declarations::optional(contract, "nonzero_scale", false, read_13, read_13_failure)) {
                operation_failure = read_13_failure;
                return false;
            }
            bool condition_read_14 = static_cast<bool>(std::move(read_13));
            if (condition_read_14) {
                condition_read_14 = static_cast<bool>(!((word >> 4) & 15));
            }
            if (condition_read_14) {
                operation_failure = unknown(qcodex::localization::message(
                    "message.material-packed-card.three_ray_packed_card_scale_is_zero_projection_basis_unavailable"));
                return false;
            }

            const auto read_15 = secondary[n][0];
            const auto read_16 = secondary[n][1];
            controls.push_back({static_cast<float>(word & 15), static_cast<float>((word >> 4) & 15), read_15, read_16});
            rotations.push_back({static_cast<float>((word >> 24) & 255) - 128.0f,
                static_cast<float>((word >> 16) & 255) - 128.0f,
                static_cast<float>((word >> 8) & 255) - 128.0f,
                0});
            normals.push_back({static_cast<float>(q & 65535), static_cast<float>(q >> 16), 0, 0});
        }
        material::VertexMaterialInputs out;
        out.material_values.push_back(std::move(controls));
        out.material_values.push_back(std::move(rotations));
        out.material_values.push_back(std::move(normals));
        if (diagnostics::Failure validation_failure; !out.validate(mesh.positions.size(), validation_failure)) {
            operation_failure = validation_failure;
            return false;
        }
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::material_model_source

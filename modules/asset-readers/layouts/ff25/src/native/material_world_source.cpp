#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
// Rendering transports the world source's published vertex channels.
#include "material_world_source.hpp"
#include "cod_program_inputs.hpp"
#include "geometry.hpp"
#include "material_model_source.hpp"
#include "world_source.hpp"
#include "fastfile/source_input.hpp"

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using Inputs = material::VertexMaterialInputs;
        using Colors = material::VertexColors;
        diagnostics::Failure unknown(localization::Text reason) {
            return diagnostics::Failure{"semantic_unknown", reason};
        }
        /** @brief 按实际顶点序号绑定原位移半字。原空流的生成值为 (0, 1)。 */
        bool world_displacement_vertices(const WorldSnapshot &snapshot,
            std::size_t count,
            std::vector<std::uint8_t> &output,
            MaterialError &failure) {
            std::uint32_t offset;
            diagnostics::Failure read_failure;
            if (!geometry::u32(
                    snapshot.ugb_row.bytes, world_mesh_evidence_layout(snapshot).displacement, offset, read_failure)) {
                failure = std::move(read_failure);
                return false;
            }
            if (!offset) {
                output.resize(count * 4);
                for (std::size_t vertex = 0; vertex < count; ++vertex) {
                    output[vertex * 4 + 3] = 0x3c;
                }
                return true;
            }
            if (!snapshot.packed_displacement || snapshot.packed_displacement->bytes.size() != count * 4 ||
                offset > snapshot.vertex_buffer_bytes || count * 4 > snapshot.vertex_buffer_bytes - offset) {
                failure = unknown("Original World vertex displacement stream is unavailable for this surface");
                return false;
            }
            const auto &bytes = snapshot.packed_displacement->bytes;
            for (std::size_t vertex = 0; vertex < count; ++vertex) {
                const auto at = vertex * 4;
                std::uint16_t scale, texture_factor;
                if (!geometry::u16(bytes, at, scale, read_failure) ||
                    !geometry::u16(bytes, at + 2, texture_factor, read_failure)) {
                    failure = std::move(read_failure);
                    return false;
                }
                if (!std::isfinite(geometry::half(scale)) || !std::isfinite(geometry::half(texture_factor)) ||
                    geometry::half(texture_factor) <= 0.f) {
                    failure = unknown("Original World vertex displacement has an invalid scale or texture factor");
                    return false;
                }
            }
            output = bytes;
            return true;
        }
        bool standalone(const asset::SceneGeometry *scene, std::uint32_t mesh_index, MaterialError &operation_failure) {

            if (!scene) {
                operation_failure = unknown(qcodex::localization::message(
                    "message.material-world-source.reference_world_pose_requires_a_scene"));
                return false;
            }
            constexpr asset::SceneTransform identity = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
            bool placed = false;
            for (const auto &i : scene->instances) {
                if (i.mesh_index == mesh_index) {
                    placed = true;
                    if (i.transform != identity) {
                        operation_failure = unknown(qcodex::localization::message(
                            "message.material-world-source.reference_world_material_cannot_consume_an_unresolved_placement_transform"));
                        return false;
                    }
                }
            }
            if (!placed || std::ranges::any_of(scene->models, [&](const auto &model) {
                return std::ranges::any_of(model.lods, [&](const auto &lod) {
                    return std::ranges::find(lod.meshes, mesh_index) != lod.meshes.end();
                });
            })) {
                operation_failure = unknown(qcodex::localization::message(
                    "message.material-world-source.reference_world_pose_has_no_standalone_surface_instance_contract"));
                return false;
            }

            return true;
        }
        bool source(const material_evidence::MaterialSnapshot &raw,
            const WorldSnapshot &snapshot,
            const asset::MeshData &mesh,
            MaterialError &operation_failure) {

            const auto descriptor = fastfile::source_description();
            const auto &origin = raw.source;
            const auto &identity = origin.identity;
            if (identity.provider != descriptor.identity.provider_id ||
                identity.family != descriptor.identity.family_id ||
                identity.format_version != descriptor.identity.format_version ||
                origin.adapter_revision != descriptor.adapter_revision ||
                origin.reader_revision != descriptor.reader_revision || origin.input_sha256.empty() ||
                origin.path.empty() || mesh.payload.format != "ff25.world_mesh" || mesh.payload.version != 2) {
                operation_failure = unknown(localization::message(
                    "message.material-world-source.world_surface_has_no_current_source_identity_and_vertex_envelope"));
                return false;
            }

            if (diagnostics::Failure checked_failure; !validate_world_mesh(snapshot, mesh, checked_failure)) {
                operation_failure = diagnostics::Failure{"semantic_unknown", checked_failure.message};
                return false;
            }

            if (snapshot.native_indices.state != "decoded_native_packed_v1") {
                operation_failure = unknown(localization::message(
                    "message.material-world-source.world_surface_has_no_decoded_native_packed_index_source"));
                return false;
            }
            if (snapshot.qtangents.state != "decoded") {
                operation_failure = unknown(localization::message(
                    "message.material-world-source.original_world_qtangent_words_are_unresolved"));
                return false;
            }
            return true;
        }
        bool texcoords(const WorldSnapshot &snapshot,
            bool all,
            std::vector<std::vector<asset::Vec2>> &output,
            MaterialError &failure) {
            const auto &channel = snapshot.uv_layers;
            if (channel.state != "decoded") {
                failure = unknown(localization::message(
                    "message.material-world-source.world_material_needs_original_decoded_float2_uvs"));
                return false;
            }
            if (!channel.values) {
                failure = diagnostics::Failure{"invalid_content", "Missing decoded world UV values"};
                return false;
            }
            const auto count = all ? snapshot.source_uv_layers : 1;
            std::vector<std::vector<asset::Vec2>> result(count);
            for (const auto &vertex : *channel.values) {
                for (std::size_t layer = 0; layer < count; ++layer) {
                    if (layer >= vertex.size()) {
                        failure = unknown(
                            localization::message("message.material-world-source.original_world_uv_layer_is_empty"));
                        return false;
                    }
                    result[layer].push_back(
                        {std::bit_cast<float>(vertex[layer][0]), std::bit_cast<float>(vertex[layer][1])});
                }
            }
            output = std::move(result);
            return true;
        }
        bool colors(const WorldSnapshot &snapshot, Colors &output, MaterialError &failure) {
            const auto &channel = snapshot.packed_colors;
            if (channel.state == "absent") {
                output = asset::Vec4{1, 1, 1, 1};
                return true;
            }
            if (channel.state != "decoded") {
                failure = unknown(localization::message(
                    "message.material-world-source.consumed_world_color_source_is_unresolved_or_uninspected"));
                return false;
            }
            if (!channel.values) {
                failure = diagnostics::Failure{"invalid_content", "Missing decoded world color values"};
                return false;
            }
            std::vector<asset::Vec4> result;
            result.reserve(channel.values->size());
            for (const auto word : *channel.values) {
                asset::Vec4 value;
                for (std::size_t lane = 0; lane < 4; ++lane) {
                    value[lane] = static_cast<float>((word >> (lane * 8)) & 255) * std::bit_cast<float>(0x3b808081u);
                }
                result.push_back(value);
            }
            output = std::move(result);
            return true;
        }
        asset::Vec4 frame(std::uint32_t word) {
            asset::Vec4 out;
            for (std::size_t lane = 0; lane < 4; ++lane) {
                out[lane] = static_cast<float>((word >> (lane * 8)) & 255) * std::bit_cast<float>(0x3c008081u) - 1.0f;
            }
            return out;
        }
        bool frames(const WorldSnapshot &snapshot,
            std::size_t layer,
            std::size_t vertices,
            bool angular_basis,
            std::vector<asset::Vec4> &output,
            MaterialError &failure) {
            if (layer < 1 || layer > 3) {
                failure = unknown(
                    localization::message("message.material-world-source.world_extra_frame_layer_is_outside_1_3"));
                return false;
            }
            if (layer > snapshot.packed_normal_transforms.size()) {
                failure = diagnostics::Failure{"invalid_content", "Missing world extra frame channel"};
                return false;
            }
            const auto &channel = snapshot.packed_normal_transforms[layer - 1];
            const auto decode = angular_basis ? geometry::angular_frame : frame;
            if (channel.state == "absent") {
                output = std::vector<asset::Vec4>(vertices, decode(angular_basis ? 16384u : 0xff8080ffu));
                return true;
            }
            if (channel.state != "decoded") {
                failure = unknown(localization::message(
                    "message.material-world-source.consumed_world_extra_frame_is_unresolved_or_uninspected"));
                return false;
            }
            if (!channel.values) {
                failure = diagnostics::Failure{"invalid_content", "Missing world extra frame values"};
                return false;
            }
            std::vector<asset::Vec4> result;
            result.reserve(vertices);
            for (const auto word : *channel.values) {
                result.push_back(decode(word));
            }
            output = std::move(result);
            return true;
        }
        bool layered(const MaterialDemand &demand,
            const WorldSnapshot &snapshot,
            const asset::MeshData &mesh,
            bool angular_basis,
            Inputs &operation_output,
            MaterialError &operation_failure) {

            const auto count = demand.layer_count();
            if (count < 1 || count > 4) {
                operation_failure = unknown(qcodex::localization::message(
                    "message.material-world-source.world_material_layer_count_is_invalid"));
                return false;
            }
            const auto layers = snapshot.source_uv_layers;
            std::vector<std::pair<bool, std::uint32_t>> controls;
            for (std::uint32_t layer = 0; layer < count; ++layer) {
                std::array<std::uint32_t, 4> words_input_value;
                if (!demand.control_words(layer, words_input_value, operation_failure)) {
                    return false;
                }
                auto words = std::move(words_input_value);
                bool active;
                if (!demand.layer_active(layer, active, operation_failure)) {
                    return false;
                }

                controls.emplace_back(active, words[0]);
                if (active && layer >= layers) {
                    operation_failure = unknown(qcodex::localization::message(
                        "message.material-world-source.active_world_material_uv_layer_is_absent_from_original_source"));
                    return false;
                }
            }
            Inputs out;
            std::vector<std::vector<asset::Vec2>> read_2;
            if (!texcoords(snapshot, true, read_2, operation_failure)) {
                return false;
            }
            out.texcoords = std::move(read_2);
            for (std::size_t layer = 1; layer < controls.size(); ++layer) {
                const auto [active, flags] = controls[layer];
                if (active && (flags & (1u << 8))) {
                    std::vector<asset::Vec4> read_3;
                    if (!frames(snapshot, layer, mesh.positions.size(), angular_basis, read_3, operation_failure)) {
                        return false;
                    }
                    out.normal_transforms.push_back(std::move(read_3));
                } else {
                    const asset::Vec4 neutral =
                        angular_basis ? geometry::angular_frame(16384u) : asset::Vec4{1, 0, 0, 1};
                    out.normal_transforms.emplace_back(mesh.positions.size(), neutral);
                }
            }
            const auto &contract = demand.contract();
            bool weights = false;
            for (std::size_t layer = 1; layer < controls.size(); ++layer) {
                const auto [active, flags] = controls[layer];
                const auto selector = (flags >> 4) & 7;
                const auto lane = selector == 4 ? static_cast<std::uint32_t>(layer) : selector;
                if (active && contract.contains("world_weight_channels")) {
                    const materials::Declaration *world_weight_channels_field;
                    if (diagnostics::Failure world_weight_channels_field_failure;
                        !materials::declarations::field(contract,
                            "world_weight_channels",
                            world_weight_channels_field,
                            world_weight_channels_field_failure)) {
                        operation_failure = world_weight_channels_field_failure;
                        return false;
                    }
                    for (const auto &channel : world_weight_channels_field->get_array()) {
                        const auto index = serialization::equal_values(channel, materials::Declaration("r")) ? 0u
                            : serialization::equal_values(channel, materials::Declaration("g"))              ? 1u
                            : serialization::equal_values(channel, materials::Declaration("b"))              ? 2u
                                                                                                             : 3u;
                        weights = weights || index == lane;
                    }
                }
            }
            std::optional<std::uint32_t> coverage_input_value;
            if (!demand.coverage_kind(coverage_input_value, operation_failure)) {
                return false;
            }
            auto coverage = std::move(coverage_input_value);
            const bool explicit_color = contract.contains("coverage_colour");
            std::string colour;
            if (diagnostics::Failure colour_failure; !materials::declarations::optional(
                    contract, "coverage_colour", std::string{}, colour, colour_failure)) {
                operation_failure = colour_failure;
                return false;
            }
            const bool coverage_color = coverage &&
                (colour == "selected_argb" || colour == "byte_zero" ||
                    (!explicit_color && (*coverage == 2 || *coverage == 3))) &&
                ((controls[0].second >> 4) & 7) != 5;
            if (weights || coverage_color) {
                Colors read_5;
                if (!colors(snapshot, read_5, operation_failure)) {
                    return false;
                }
                out.colors = std::move(read_5);
            }
            if (diagnostics::Failure validation_failure; !out.validate(mesh.positions.size(), validation_failure)) {
                operation_failure = validation_failure;
                return false;
            }
            operation_output = std::move(out);
            return true;
        }
    } // namespace
    bool material_world_vertices(const material_evidence::MaterialSnapshot &raw,
        const MaterialDemand &demand,
        std::string_view rule_id,
        const WorldSnapshot &snapshot,
        const asset::MeshData &mesh,
        const asset::SceneGeometry *scene,
        std::uint32_t mesh_index,
        std::uint32_t channels,
        material::VertexMaterialInputs &operation_output,
        MaterialError &operation_failure) {

        const auto &contract = demand.contract();
        bool condition_read_2 = static_cast<bool>(mesh.skin);
        if (!condition_read_2) {
            materials::Declaration read_1;
            if (diagnostics::Failure read_1_failure; !materials::declarations::optional(
                    contract, "colors", materials::Declaration("white"), read_1, read_1_failure)) {
                operation_failure = read_1_failure;
                return false;
            }
            condition_read_2 = static_cast<bool>(!(read_1.is_string() && read_1.get_string() == "white"));
        }
        if (condition_read_2) {
            operation_failure = unknown(qcodex::localization::message(
                "message.material-world-source.world_input_cannot_satisfy_skin_or_colour_producers"));
            return false;
        }

        std::string read_3;
        if (diagnostics::Failure read_3_failure;
            !materials::declarations::optional(contract, "world_pose", std::string{}, read_3, read_3_failure)) {
            operation_failure = read_3_failure;
            return false;
        }
        if (std::move(read_3) == "standalone_identity") {
            if (!standalone(scene, mesh_index, operation_failure)) {
                return false;
            }
        }
        if (!source(raw, snapshot, mesh, operation_failure)) {
            return false;
        }

        std::string mode;
        if (diagnostics::Failure mode_failure;
            !materials::declarations::optional(contract, "geometry", std::string{}, mode, mode_failure)) {
            operation_failure = mode_failure;
            return false;
        }
        Inputs out;
        if (mode == "world_layered") {
            Inputs read_4;
            if (!layered(demand, snapshot, mesh, cod_uses_world_angular_basis(rule_id), read_4, operation_failure)) {
                return false;
            }
            out = std::move(read_4);
            if (cod_uses_world_displacement(rule_id) &&
                (!standalone(scene, mesh_index, operation_failure) ||
                    !world_displacement_vertices(snapshot, mesh.positions.size(), out.source_buffer, operation_failure))) {
                return false;
            }
        } else {
            if (mode == "world_packed") {
                if (!standalone(scene, mesh_index, operation_failure)) {
                    return false;
                }
            }
            std::vector<std::vector<asset::Vec2>> read_5;
            if (!texcoords(snapshot, false, read_5, operation_failure)) {
                return false;
            }
            out.texcoords = std::move(read_5);
            if (mode == "world_packed") {
                std::vector<asset::Vec4> words;
                words.reserve(mesh.positions.size());
                for (const auto q : *snapshot.qtangents.values) {
                    words.push_back({static_cast<float>(q & 65535), static_cast<float>(q >> 16), 0, 0});
                }
                out.material_values.push_back(std::move(words));
            }
        }
        if (!material_model_source::validate_prepared(out, mesh, channels, operation_failure)) {
            return false;
        }
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native

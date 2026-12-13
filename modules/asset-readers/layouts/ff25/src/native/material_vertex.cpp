#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
#include "material_vertex.hpp"
#include "cod_program_inputs.hpp"
#include "material_model_source.hpp"
#include "material_world_source.hpp"
#include "geometry.hpp"
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <bit>
#include <format>
#include <functional>
#include <charconv>
#include <qcodex/serialization/cbor.hpp>

namespace qcodex::asset_readers::ff25::native {
    namespace model_source = material_model_source;
    namespace {
        using Colors = material::VertexColors;
        using Vec4 = asset::Vec4;
        diagnostics::Failure unknown(localization::Text reason) {
            return diagnostics::Failure{"semantic_unknown", std::move(reason)};
        }
        const materials::Declaration &table_object(const materials::Declaration &j, const char *key) {
            static const materials::Declaration empty = materials::Declaration::object_t{};
            return j.contains(key) ? j.at(key) : empty;
        }

        const materials::Declaration::array_t &table_rows(const materials::Declaration &j, const char *key) {
            return materials::declarations::items(j, key);
        }

        struct Policy {
            bool first = false, second = false;
            bool forced(std::size_t lane) const {
                return !lane ? first : lane == 1 ? second : false;
            }
            Vec4 decode(std::uint32_t packed) const {
                const auto byte = [&](std::uint32_t n) {
                    return static_cast<float>((packed >> (n * 8)) & 255) * 0.003921568859368563f;
                };
                return {first ? 1.0f : byte(3), second ? 1.0f : byte(0), byte(1), byte(2)};
            }
        };
        bool colour_prefix(
            const MaterialPacket &packet, fastfile::ByteSpan &operation_output, MaterialError &operation_failure) {

            std::optional<fastfile::ByteSpan> prefix_input_value;
            if (!packet.find_constant(8, prefix_input_value, operation_failure)) {
                return false;
            }
            auto prefix = std::move(prefix_input_value);
            if (!prefix) {
                operation_failure = unknown(
                    qcodex::localization::message("message.material-vertex.native_map_color_prefix_is_unreadable"));
                return false;
            }
            operation_output = *prefix;
            return true;
        }
        bool policy(const MaterialPacket &packet, Policy &operation_output, MaterialError &operation_failure) {

            fastfile::ByteSpan prefix;
            if (!colour_prefix(packet, prefix, operation_failure)) {
                return false;
            }
            std::uint32_t read_1;
            if (diagnostics::Failure read_1_failure; !fastfile::u32(prefix, 0, read_1, read_1_failure)) {
                operation_failure = read_1_failure;
                return false;
            }
            std::uint32_t read_2;
            if (diagnostics::Failure read_2_failure; !fastfile::u32(prefix, 8, read_2, read_2_failure)) {
                operation_failure = read_2_failure;
                return false;
            }
            operation_output = Policy{bool(read_1 & (1u << 27)), bool(read_2 & (1u << 22))};
            return true;
        }
        bool colour_source(const geometry::MeshSnapshot &snapshot,
            const asset::MeshData &mesh,
            const geometry::NativeChannel<std::uint32_t> *&output,
            MaterialError &failure) {
            const auto &channel = snapshot.native_vertex_inputs.packed_colors;
            const auto &provenance = channel.provenance;
            if (provenance && provenance->rule == "ff25-f0-native-vertex-v1" &&
                provenance->header_offset == geometry::index_layout(snapshot.native_indices).color_offset &&
                provenance->declared_vertices == mesh.positions.size()) {
                if ((channel.state == "absent" && !(provenance->surface_flags & 5)) ||
                    (channel.state == "decoded" && (provenance->surface_flags & 1) && channel.values &&
                        channel.values->size() == mesh.positions.size())) {
                    output = &channel;
                    return true;
                }
            }
            failure = unknown(
                localization::message("message.material-vertex.native_color_is_unresolved_or_has_invalid_provenance"));
            return false;
        }
        bool authenticate_colour(const material_evidence::MaterialSnapshot &raw,
            const geometry::MeshSnapshot &snapshot,
            const asset::MeshData &mesh,
            MaterialError &failure) {
            const auto *source = std::get_if<geometry::ParsedIndices>(&snapshot.native_indices);
            if (!source || source->state != "source_parsed") {
                failure = unknown(localization::message(
                    "message.material-vertex.native_color_source_header_is_uninspected_or_unresolved"));
                return false;
            }
            const auto &layout = geometry::index_layout(*source);
            const fastfile::ByteSpan header = source->surface_header.bytes;
            if (header.size() < layout.surface_size) {
                failure = unknown(
                    localization::message("message.material-vertex.native_color_source_header_length_differs"));
                return false;
            }
            std::uint16_t vertices;
            if (diagnostics::Failure read_failure;
                !geometry::u16(header, layout.vertex_count, vertices, read_failure)) {
                failure = read_failure;
                return false;
            }
            if (!vertices || vertices != mesh.positions.size()) {
                failure =
                    unknown(localization::message("message.material-vertex.native_color_source_vertex_count_differs"));
                return false;
            }
            const auto &origin = source->origin;
            const auto &identity = origin.identity;
            const auto &expected = raw.source.identity;
            if (identity.provider != expected.provider || identity.family != expected.family ||
                identity.format_version != expected.format_version ||
                identity.adapter_revision != raw.source.adapter_revision || identity.family.empty() ||
                identity.format_version.empty() || identity.adapter_revision.empty()) {
                failure =
                    unknown(localization::message("message.material-vertex.native_color_source_identity_differs"));
                return false;
            }
            const fastfile::ByteSpan row = origin.shared_row.bytes;
            if (row.size() != layout.shared_size || origin.lod_surface_index != source->surface_index) {
                failure = unknown(
                    localization::message("message.material-vertex.native_color_source_identity_or_buffer_differs"));
                return false;
            }
            std::uint32_t buffer;
            std::uint64_t resident, key;
            if (diagnostics::Failure read_failure;
                !geometry::u32(row, layout.buffer_byte_count, buffer, read_failure) ||
                !geometry::u64(row, layout.resident_slot, resident, read_failure) ||
                !geometry::u64(row, layout.stream_key, key, read_failure)) {
                failure = read_failure;
                return false;
            }
            if (buffer != source->buffer_bytes) {
                failure = unknown(
                    localization::message("message.material-vertex.native_color_source_identity_or_buffer_differs"));
                return false;
            }
            if (!((origin.storage == "resident" && resident) ||
                    (origin.storage == "streamed" && !resident && key && origin.stream_key == key))) {
                failure = unknown(
                    localization::message("message.material-vertex.native_color_source_storage_identity_differs"));
                return false;
            }
            std::uint32_t start;
            if (diagnostics::Failure read_failure; !geometry::u32(header, layout.color_offset, start, read_failure)) {
                failure = read_failure;
                return false;
            }
            if (start != UINT32_MAX && std::uint64_t(start) + std::uint64_t(vertices) * 4 > source->buffer_bytes) {
                failure = unknown(
                    localization::message("message.material-vertex.native_color_source_descriptor_exceeds_buffer"));
                return false;
            }
            const geometry::NativeChannel<std::uint32_t> *channel;
            if (!colour_source(snapshot, mesh, channel, failure)) {
                return false;
            }
            const auto &provenance = *channel->provenance;
            std::uint16_t flags;
            if (diagnostics::Failure read_failure; !geometry::u16(header, layout.flags, flags, read_failure)) {
                failure = read_failure;
                return false;
            }
            const auto offset = start == UINT32_MAX ? std::optional<std::uint32_t>{} : std::optional{start};
            if (provenance.surface_flags != flags || provenance.stream_offset != offset ||
                provenance.buffer_bytes != source->buffer_bytes) {
                failure = unknown(
                    localization::message("message.material-vertex.native_color_descriptor_provenance_differs"));
                return false;
            }
            if (channel->state == "decoded") {
                if (!(flags & 1) || start == UINT32_MAX) {
                    failure = unknown(
                        localization::message("message.material-vertex.native_color_decoded_descriptor_differs"));
                    return false;
                }
            } else if ((flags & 5) || start != UINT32_MAX) {
                failure =
                    unknown(localization::message("message.material-vertex.native_color_absent_descriptor_differs"));
                return false;
            }
            return true;
        }
        bool decode_colours(const geometry::MeshSnapshot &snapshot,
            const asset::MeshData &mesh,
            const std::function<Vec4(std::uint32_t)> &project,
            Colors &output,
            MaterialError &failure) {
            const geometry::NativeChannel<std::uint32_t> *source;
            if (!colour_source(snapshot, mesh, source, failure)) {
                return false;
            }
            if (source->state == "absent") {
                output = project(UINT32_MAX);
                return true;
            }
            std::vector<Vec4> result;
            result.reserve(mesh.positions.size());
            bool white = true;
            for (const auto word : *source->values) {
                const Vec4 value = project(word);
                white = white && value == Vec4{1, 1, 1, 1};
                result.push_back(value);
            }
            output = white ? Colors(Vec4{1, 1, 1, 1}) : Colors(std::move(result));
            return true;
        }
        bool colour_demand(const MaterialDemand &demand,
            std::array<bool, 4> &operation_output,
            MaterialError &operation_failure,
            bool include_colour = true) {

            std::array<bool, 4> out{};
            if (demand.contract().contains("weight_consumers")) {
                for (std::uint32_t layer = 0; layer < demand.layer_count(); ++layer) {
                    std::optional<MaterialDemand::Weight> w_input_value;
                    if (!demand.weight_controls(layer, w_input_value, operation_failure)) {
                        return false;
                    }
                    auto w = std::move(w_input_value);
                    if (w && w->initial) {
                        std::array<std::uint32_t, 4> read_1_input_value;
                        if (!demand.control_words(layer, read_1_input_value, operation_failure)) {
                            return false;
                        }
                        auto read_1 = std::move(read_1_input_value);
                        const auto selector = (std::move(read_1)[0] >> 4) & 7;
                        if (selector < 4) {
                            out[selector] = true;
                        } else if (selector == 4 && layer < 4) {
                            out[layer] = true;
                        }
                    }
                }
            }
            if (include_colour) {
                for (const auto &lane : table_rows(demand.contract(), "color_consumers")) {
                    if (lane.is_string() && lane.get_string() == "r") {
                        out[0] = true;
                    } else if (lane.is_string() && lane.get_string() == "g") {
                        out[1] = true;
                    } else if (lane.is_string() && lane.get_string() == "b") {
                        out[2] = true;
                    } else if (lane.is_string() && lane.get_string() == "a") {
                        out[3] = true;
                    } else {
                        operation_failure = unknown(
                            qcodex::localization::message("message.material-vertex.unknown_declared_colour_consumer"));
                        return false;
                    }
                }
            }
            operation_output = std::move(out);
            return true;
        }
        bool select_colour(const MaterialPacket &packet,
            const MaterialDemand &demand,
            std::span<const std::uint32_t> formats,
            materials::Declaration &operation_output,
            MaterialError &operation_failure) {
            const auto &c = demand.contract();
            materials::Declaration declared;
            if (diagnostics::Failure declared_failure; !materials::declarations::optional(
                    c, "colors", materials::Declaration("white"), declared, declared_failure)) {
                operation_failure = declared_failure;
                return false;
            }
            if (c.contains("curve")) {
                MaterialCurvePlan plan;
                if (!material_curve_plan(packet, demand, formats, plan, operation_failure)) {
                    return false;
                }
                operation_output = std::ranges::any_of(plan.colour_lanes,
                                       [](bool used) {
                    return used;
                })
                    ? materials::Declaration("argb")
                    : materials::Declaration("white");
                return true;
            }
            if ((c.contains("weight_consumers") || !table_rows(c, "color_consumers").empty()) &&
                ((declared.is_string() && declared.get_string() == "model_layer_weights") ||
                    (declared.is_string() && declared.get_string() == "argb") ||
                    (declared.is_string() && declared.get_string() == "opaque_rgb"))) {
                std::array<bool, 4> read_1;
                if (!colour_demand(demand, read_1, operation_failure)) {
                    return false;
                }
                operation_output = std::ranges::any_of(std::move(read_1),
                                       [](bool used) {
                    return used;
                })
                    ? declared
                    : materials::Declaration("white");
                return true;
            }
            if (c.contains("surface_consumers")) {
                bool later = false;
                for (std::uint32_t n = 1; n < demand.layer_count(); ++n) {
                    std::optional<MaterialDemand::Weight> read_2_input_value;
                    if (!demand.weight_controls(n, read_2_input_value, operation_failure)) {
                        return false;
                    }
                    auto read_2 = std::move(read_2_input_value);
                    later = bool(std::move(read_2)) || later;
                }
                if (!later) {
                    operation_output = "white";
                    return true;
                }
            }
            std::string read_3;
            if (diagnostics::Failure read_3_failure;
                !materials::declarations::optional(c, "color_scope", std::string{}, read_3, read_3_failure)) {
                operation_failure = read_3_failure;
                return false;
            }
            bool condition_read_5 = static_cast<bool>(std::move(read_3) == "replicated_coverage_scalar");
            if (condition_read_5) {
                std::array<std::uint32_t, 4> read_4_input_value;
                if (!demand.control_words(0, read_4_input_value, operation_failure)) {
                    return false;
                }
                auto read_4 = std::move(read_4_input_value);
                condition_read_5 = static_cast<bool>(((std::move(read_4)[0] >> 4) & 7) == 5);
            }
            if (condition_read_5) {
                operation_output = "white";
                return true;
            }
            if ((declared.is_string() && declared.get_string() == "layer_weights") ||
                (declared.is_string() && declared.get_string() == "coverage_layer_weights")) {
                bool consumed = false;
                for (std::uint32_t layer = 1; layer < demand.layer_count(); ++layer) {
                    std::array<std::uint32_t, 4> read_6_input_value;
                    if (!demand.control_words(layer, read_6_input_value, operation_failure)) {
                        return false;
                    }
                    auto read_6 = std::move(read_6_input_value);
                    consumed = bool(std::move(read_6)[1] & (1u << 13)) || consumed;
                }
                if (consumed) {
                    operation_output = "argb";
                    return true;
                }
                if ((declared.is_string() && declared.get_string() == "layer_weights")) {
                    operation_output = "white";
                    return true;
                }
                std::string read_7;
                if (diagnostics::Failure read_7_failure;
                    !materials::declarations::optional(c, "coverage_uv", std::string{}, read_7, read_7_failure)) {
                    operation_failure = read_7_failure;
                    return false;
                }
                bool condition_read_9 = static_cast<bool>(std::move(read_7) == "post_vertex");
                if (condition_read_9) {
                    std::array<std::uint32_t, 4> read_8_input_value;
                    if (!demand.control_words(0, read_8_input_value, operation_failure)) {
                        return false;
                    }
                    auto read_8 = std::move(read_8_input_value);
                    condition_read_9 = static_cast<bool>(((std::move(read_8)[0] >> 4) & 7) == 5);
                }
                if (condition_read_9) {
                    operation_output = "white";
                    return true;
                }
                operation_output = "coverage_alpha";
                return true;
            }
            operation_output = std::move(declared);
            return true;
        }
        bool weight_colours(const material_evidence::MaterialSnapshot &raw,
            const geometry::MeshSnapshot &snapshot,
            const asset::MeshData &mesh,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool model,
            bool opaque,
            Colors &operation_output,
            MaterialError &operation_failure) {

            std::array<bool, 4> used;
            if (!colour_demand(demand, used, operation_failure)) {
                return false;
            }
            if (model) {
                bool condition_read_3 = static_cast<bool>(used[1]);
                if (condition_read_3) {
                    fastfile::ByteSpan read_1;
                    if (!colour_prefix(packet, read_1, operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_2;
                    if (diagnostics::Failure read_2_failure;
                        !fastfile::u32(std::move(read_1), 8, read_2, read_2_failure)) {
                        operation_failure = read_2_failure;
                        return false;
                    }
                    condition_read_3 = static_cast<bool>(!(read_2 & (1u << 22)));
                }
                const bool r = condition_read_3;
                const bool g = used[2];
                if (!r && !g) {
                    operation_output = Vec4{1, 1, 1, 1};
                    return true;
                }
                if (!authenticate_colour(raw, snapshot, mesh, operation_failure)) {
                    return false;
                }

                Colors read_4;
                if (!decode_colours(snapshot, mesh, [&](std::uint32_t p) {
                    return Vec4{1,
                        r ? static_cast<float>(p & 255) / 255.0f : 1,
                        g ? static_cast<float>((p >> 8) & 255) / 255.0f : 1,
                        1};
                }, read_4, operation_failure)) {
                    return false;
                }
                operation_output = std::move(read_4);
                return true;
            }
            std::array<bool, 4> consumed{};
            for (std::size_t lane = 0; lane < 4; ++lane) {
                if (used[lane]) {
                    if (demand.contract().contains("color_components")) {
                        const materials::Declaration *color_components_field;
                        if (diagnostics::Failure color_components_field_failure;
                            !materials::declarations::field(demand.contract(),
                                "color_components",
                                color_components_field,
                                color_components_field_failure)) {
                            operation_failure = color_components_field_failure;
                            return false;
                        }
                        const auto &component = (*color_components_field)[lane];
                        if (component.contains("lane")) {
                            const materials::Declaration *lane_field;
                            if (diagnostics::Failure lane_field_failure;
                                !materials::declarations::field(component, "lane", lane_field, lane_field_failure)) {
                                operation_failure = lane_field_failure;
                                return false;
                            }
                            std::size_t read_7;
                            if (diagnostics::Failure read_7_failure;
                                !materials::declarations::scalar((*lane_field), read_7, read_7_failure)) {
                                operation_failure = read_7_failure;
                                return false;
                            }
                            consumed[read_7] = true;
                        }
                    } else {
                        consumed[lane] = true;
                    }
                }
            }
            Policy selected{opaque, false};
            if ((consumed[0] && !opaque) || consumed[1]) {
                Policy current;
                if (!policy(packet, current, operation_failure)) {
                    return false;
                }
                if (!opaque) {
                    selected.first = current.first;
                }
                selected.second = current.second;
            }
            bool required = false;
            for (std::size_t n = 0; n < 4; ++n) {
                required = required || (consumed[n] && !selected.forced(n));
            }
            if (!required) {
                operation_output = Vec4{1, 1, 1, 1};
                return true;
            }
            if (!authenticate_colour(raw, snapshot, mesh, operation_failure)) {
                return false;
            }

            Colors read_8;
            if (!decode_colours(snapshot, mesh, [&](std::uint32_t p) {
                const auto value = selected.decode(p);
                Vec4 out;
                for (std::size_t n = 0; n < 4; ++n) {
                    out[n] = consumed[n] ? value[n] : 1;
                }
                return out;
            }, read_8, operation_failure)) {
                return false;
            }
            operation_output = std::move(read_8);
            return true;
        }
        bool project_colours(const material_evidence::MaterialSnapshot &raw,
            const geometry::MeshSnapshot &snapshot,
            const asset::MeshData &mesh,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            const materials::Declaration &source,
            Colors &operation_output,
            MaterialError &operation_failure) {

            if ((source.is_string() && source.get_string() == "white")) {
                operation_output = Vec4{1, 1, 1, 1};
                return true;
            }
            if (source.is_object() && source.contains("constant")) {
                const materials::Declaration *constant_field;
                if (diagnostics::Failure constant_field_failure;
                    !materials::declarations::field(source, "constant", constant_field, constant_field_failure)) {
                    operation_failure = constant_field_failure;
                    return false;
                }
                Vec4 read_2;
                if (diagnostics::Failure read_2_failure;
                    !materials::declarations::scalar((*constant_field), read_2, read_2_failure)) {
                    operation_failure = read_2_failure;
                    return false;
                }
                operation_output = std::move(read_2);
                return true;
            }
            const auto &contract = demand.contract();
            if ((source.is_string() && source.get_string() == "native_default")) {
                operation_failure = unknown(qcodex::localization::message(
                    "message.material-vertex.native_default_requires_inspected_primary_geometry"));
                return false;
            }
            if ((source.is_string() && source.get_string() == "coverage_alpha")) {
                operation_failure = unknown(qcodex::localization::message(
                    "message.material-vertex.coverage_alpha_requires_inspected_primary_geometry"));
                return false;
            }
            const bool weights =
                contract.contains("weight_consumers") || !table_rows(contract, "color_consumers").empty();
            if (weights &&
                ((source.is_string() && source.get_string() == "argb") ||
                    (source.is_string() && source.get_string() == "opaque_rgb") ||
                    (source.is_string() && source.get_string() == "model_layer_weights"))) {
                Colors read_3;
                if (!weight_colours(raw,
                        snapshot,
                        mesh,
                        packet,
                        demand,
                        (source.is_string() && source.get_string() == "model_layer_weights"),
                        (source.is_string() && source.get_string() == "opaque_rgb"),
                        read_3,
                        operation_failure)) {
                    return false;
                }
                operation_output = std::move(read_3);
                return true;
            }
            if ((source.is_string() && source.get_string() == "model_layer_weights")) {
                if (demand.layer_count() <= 1) {
                    operation_output = Vec4{1, 1, 1, 1};
                    return true;
                }
                fastfile::ByteSpan read_4_input_value;
                if (!packet.file_constant(8, read_4_input_value, operation_failure)) {
                    return false;
                }
                auto read_4 = std::move(read_4_input_value);
                std::uint32_t read_5;
                if (diagnostics::Failure read_5_failure; !fastfile::u32(std::move(read_4), 8, read_5, read_5_failure)) {
                    operation_failure = read_5_failure;
                    return false;
                }
                const bool forced = read_5 & (1u << 22);
                Colors read_6;
                if (!decode_colours(snapshot, mesh, [&](std::uint32_t p) {
                    return Vec4{1,
                        forced ? 1 : static_cast<float>(p & 255) / 255.0f,
                        static_cast<float>((p >> 8) & 255) / 255.0f,
                        1};
                }, read_6, operation_failure)) {
                    return false;
                }
                operation_output = std::move(read_6);
                return true;
            }
            Policy selected;
            if (!policy(packet, selected, operation_failure)) {
                return false;
            }
            if ((source.is_string() && source.get_string() == "native_alpha")) {
                if (selected.first) {
                    operation_output = Vec4{1, 1, 1, 1};
                    return true;
                }
                Colors read_7;
                if (!decode_colours(snapshot, mesh, [&](std::uint32_t p) {
                    return Vec4{selected.decode(p)[0], 1, 1, 1};
                }, read_7, operation_failure)) {
                    return false;
                }
                operation_output = std::move(read_7);
                return true;
            }
            if ((source.is_string() && source.get_string() == "opaque_rgb")) {
                selected.first = true;
            } else if (!(source.is_string() && source.get_string() == "argb")) {
                operation_failure =
                    unknown(qcodex::localization::message("message.material-vertex.model_colour_producer_unavailable"));
                return false;
            }
            Colors read_8;
            if (!decode_colours(snapshot, mesh, [&](std::uint32_t p) {
                return selected.decode(p);
            }, read_8, operation_failure)) {
                return false;
            }
            operation_output = std::move(read_8);
            return true;
        }
        bool components(Colors colors,
            const materials::Declaration &contract,
            Colors &operation_output,
            MaterialError &operation_failure) {

            if (!contract.contains("color_components")) {
                operation_output = colors;
                return true;
            }
            const auto project = [&](const Vec4 &in, Vec4 &operation_output, MaterialError &operation_failure) -> bool {
                Vec4 out;
                for (std::size_t n = 0; n < 4; ++n) {
                    const materials::Declaration *color_components_field;
                    if (diagnostics::Failure color_components_field_failure; !materials::declarations::field(
                            contract, "color_components", color_components_field, color_components_field_failure)) {
                        operation_failure = color_components_field_failure;
                        return false;
                    }
                    const auto &component = (*color_components_field)[n];
                    if (component.contains("lane")) {
                        const materials::Declaration *lane_field;
                        if (diagnostics::Failure lane_field_failure;
                            !materials::declarations::field(component, "lane", lane_field, lane_field_failure)) {
                            operation_failure = lane_field_failure;
                            return false;
                        }
                        std::size_t read_3;
                        if (diagnostics::Failure read_3_failure;
                            !materials::declarations::scalar((*lane_field), read_3, read_3_failure)) {
                            operation_failure = read_3_failure;
                            return false;
                        }
                        out[n] = in[read_3];
                    } else {
                        const materials::Declaration *literal_field;
                        if (diagnostics::Failure literal_field_failure; !materials::declarations::field(
                                component, "literal", literal_field, literal_field_failure)) {
                            operation_failure = literal_field_failure;
                            return false;
                        }
                        float read_5;
                        if (diagnostics::Failure read_5_failure;
                            !materials::declarations::scalar((*literal_field), read_5, read_5_failure)) {
                            operation_failure = read_5_failure;
                            return false;
                        }
                        out[n] = read_5;
                    }
                }
                operation_output = std::move(out);
                return true;
            };
            if (auto *value = std::get_if<Vec4>(&colors)) {
                Vec4 read_1;
                if (!project(*value, read_1, operation_failure)) {
                    return false;
                }
                *value = std::move(read_1);
            } else {
                for (auto &value : std::get<std::vector<Vec4>>(colors)) {
                    Vec4 read_2;
                    if (!project(value, read_2, operation_failure)) {
                        return false;
                    }
                    value = std::move(read_2);
                }
            }
            operation_output = colors;
            return true;
        }
        bool constant_colour_projection(const material_evidence::MaterialSnapshot &raw,
            const geometry::MeshSnapshot &snapshot,
            const asset::MeshData &mesh,
            const MaterialPacket &packet,
            const std::array<bool, 4> &consumed,
            Colors &operation_output,
            MaterialError &operation_failure) {

            Policy selected;
            if (!policy(packet, selected, operation_failure)) {
                return false;
            }
            bool required = false;
            for (std::size_t lane = 0; lane < 4; ++lane) {
                required = required || (consumed[lane] && !selected.forced(lane));
            }
            if (!required) {
                operation_output = Vec4{1, 1, 1, 1};
                return true;
            }
            if (!authenticate_colour(raw, snapshot, mesh, operation_failure)) {
                return false;
            }

            Colors out;
            if (!decode_colours(snapshot, mesh, [&](std::uint32_t p) {
                return selected.decode(p);
            }, out, operation_failure)) {
                return false;
            }
            if (const auto *values = std::get_if<std::vector<Vec4>>(&out)) {
                if (values->empty()) {
                    operation_failure = unknown(
                        qcodex::localization::message("message.material-vertex.native_consumed_color_source_is_empty"));
                    return false;
                }
                const auto &first = values->front();
                for (const auto &value : *values) {
                    for (std::size_t lane = 0; lane < 4; ++lane) {
                        if (consumed[lane] &&
                            std::bit_cast<std::uint32_t>(value[lane]) != std::bit_cast<std::uint32_t>(first[lane])) {
                            operation_failure = unknown(qcodex::localization::message(
                                "message.material-vertex.shader_output_requires_constant_consumed_native_color"));
                            return false;
                        }
                    }
                }
            }
            operation_output = std::move(out);
            return true;
        }
        bool constant_weight_colours(const material_evidence::MaterialSnapshot &raw,
            const geometry::MeshSnapshot &snapshot,
            const asset::MeshData &mesh,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            Colors &operation_output,
            MaterialError &operation_failure) {

            const auto &contract = demand.contract();
            if (!contract.contains("layer_outputs")) {
                operation_failure =
                    unknown(qcodex::localization::message("message.material-vertex.colour_weight_consumers_absent"));
                return false;
            }
            std::array<bool, 4> consumed{};
            if (contract.contains("weight_consumers")) {
                std::array<bool, 4> read_1;
                if (!colour_demand(demand, read_1, operation_failure, false)) {
                    return false;
                }
                consumed = std::move(read_1);
            } else {
                const materials::Declaration *layer_outputs_field;
                if (diagnostics::Failure layer_outputs_field_failure; !materials::declarations::field(
                        contract, "layer_outputs", layer_outputs_field, layer_outputs_field_failure)) {
                    operation_failure = layer_outputs_field_failure;
                    return false;
                }
                std::decay_t<decltype(std::string("all"))> weights;
                if (diagnostics::Failure weights_failure; !materials::declarations::optional(
                        (*layer_outputs_field), "weights", std::string("all"), weights, weights_failure)) {
                    operation_failure = weights_failure;
                    return false;
                }
                for (std::uint32_t layer = 0; layer < demand.layer_count(); ++layer) {
                    bool condition_read_5 = static_cast<bool>((weights == "all" || (weights == "layers" && layer)));
                    if (condition_read_5) {
                        bool read_4;
                        if (!demand.layer_active(layer, read_4, operation_failure)) {
                            return false;
                        }

                        condition_read_5 = static_cast<bool>(std::move(read_4));
                    }
                    if (condition_read_5) {
                        std::array<std::uint32_t, 4> read_3_input_value;
                        if (!demand.control_words(layer, read_3_input_value, operation_failure)) {
                            return false;
                        }
                        auto read_3 = std::move(read_3_input_value);
                        const auto selector = (std::move(read_3)[0] >> 4) & 7;
                        if (selector < 4) {
                            consumed[selector] = true;
                        } else if (selector == 4 && layer < 4) {
                            consumed[layer] = true;
                        }
                    }
                }
            }
            Colors read_6;
            if (!constant_colour_projection(raw, snapshot, mesh, packet, consumed, read_6, operation_failure)) {
                return false;
            }
            operation_output = std::move(read_6);
            return true;
        }
        bool parsed_colours(const material_evidence::MaterialSnapshot &raw,
            const geometry::MeshSnapshot &snapshot,
            const asset::MeshData &mesh,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            const materials::Declaration &source,
            Colors &operation_output,
            MaterialError &operation_failure) {

            const auto &contract = demand.contract();
            std::string read_2;
            if (diagnostics::Failure read_2_failure;
                !materials::declarations::optional(contract, "color_scope", std::string{}, read_2, read_2_failure)) {
                operation_failure = read_2_failure;
                return false;
            }
            if (std::move(read_2) == "constant_consumed_weights") {
                Colors read_1;
                if (!constant_weight_colours(raw, snapshot, mesh, packet, demand, read_1, operation_failure)) {
                    return false;
                }
                operation_output = std::move(read_1);
                return true;
            }
            if ((source.is_string() && source.get_string() == "white")) {
                operation_output = Vec4{1, 1, 1, 1};
                return true;
            }
            if (source.is_object() && source.contains("constant")) {
                const materials::Declaration *constant_field;
                if (diagnostics::Failure constant_field_failure;
                    !materials::declarations::field(source, "constant", constant_field, constant_field_failure)) {
                    operation_failure = constant_field_failure;
                    return false;
                }
                Vec4 read_4;
                if (diagnostics::Failure read_4_failure;
                    !materials::declarations::scalar((*constant_field), read_4, read_4_failure)) {
                    operation_failure = read_4_failure;
                    return false;
                }
                operation_output = std::move(read_4);
                return true;
            }
            const bool weights =
                contract.contains("weight_consumers") || !table_rows(contract, "color_consumers").empty();
            if (weights &&
                ((source.is_string() && source.get_string() == "model_layer_weights") ||
                    (source.is_string() && source.get_string() == "argb") ||
                    (source.is_string() && source.get_string() == "opaque_rgb"))) {
                Colors read_5;
                if (!weight_colours(raw,
                        snapshot,
                        mesh,
                        packet,
                        demand,
                        (source.is_string() && source.get_string() == "model_layer_weights"),
                        (source.is_string() && source.get_string() == "opaque_rgb"),
                        read_5,
                        operation_failure)) {
                    return false;
                }
                operation_output = std::move(read_5);
                return true;
            }
            if ((source.is_string() && source.get_string() == "argb")) {
                if (!authenticate_colour(raw, snapshot, mesh, operation_failure)) {
                    return false;
                }

                Policy selected;
                if (!policy(packet, selected, operation_failure)) {
                    return false;
                }
                Colors read_6;
                if (!decode_colours(snapshot, mesh, [&](std::uint32_t p) {
                    return selected.decode(p);
                }, read_6, operation_failure)) {
                    return false;
                }
                operation_output = std::move(read_6);
                return true;
            }
            operation_failure = unknown(
                qcodex::localization::message("message.material-vertex.parsed_primary_colour_producer_unavailable"));
            return false;
        }
        bool static_colours(const material_evidence::MaterialSnapshot &raw,
            const geometry::MeshSnapshot &snapshot,
            const geometry::ParsedIndices &indices,
            const asset::MeshData &mesh,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            const materials::Declaration &source,
            std::span<const std::uint32_t> formats,
            Colors &operation_output,
            MaterialError &operation_failure) {

            const auto &contract = demand.contract();
            if ((source.is_string() && source.get_string() == "native_default")) {
                if (!model_source::primary_default_source(snapshot, indices, mesh, operation_failure)) {
                    return false;
                }
                operation_output = Vec4{1, 1, 1, 1};
                return true;
            }
            if ((source.is_string() && source.get_string() == "coverage_alpha")) {

                MaterialSurfaceControls surface_controls_value;
                if (!demand.surface_controls(surface_controls_value, operation_failure)) {
                    return false;
                }
                auto surface_controls = std::move(surface_controls_value);
                if (std::move(surface_controls).coverage_alpha_override) {
                    operation_output = Vec4{1, 1, 1, 1};
                    return true;
                }

                material::VertexColors read_2;
                if (!model_source::coverage_alpha(snapshot, indices, mesh, read_2, operation_failure)) {
                    return false;
                }
                operation_output = std::move(read_2);
                return true;
            }
            const bool weights =
                contract.contains("weight_consumers") || !table_rows(contract, "color_consumers").empty();
            if (!weights &&
                ((source.is_string() && source.get_string() == "argb") ||
                    (source.is_string() && source.get_string() == "opaque_rgb"))) {
                bool condition_read_7 = static_cast<bool>((source.is_string() && source.get_string() == "argb"));
                if (condition_read_7) {
                    bool condition_read_6 = static_cast<bool>(contract.contains("curve"));
                    if (condition_read_6) {
                        std::string read_5;
                        if (diagnostics::Failure read_5_failure; !materials::declarations::optional(
                                contract, "color_scope", std::string{}, read_5, read_5_failure)) {
                            operation_failure = read_5_failure;
                            return false;
                        }
                        condition_read_6 = static_cast<bool>(std::move(read_5) == "constant_consumed_weights");
                    }
                    condition_read_7 = static_cast<bool>(condition_read_6);
                }
                if (condition_read_7) {
                    MaterialCurvePlan read_3;
                    if (!material_curve_plan(packet, demand, formats, read_3, operation_failure)) {
                        return false;
                    }
                    Colors read_4;
                    if (!constant_colour_projection(
                            raw, snapshot, mesh, packet, std::move(read_3).colour_lanes, read_4, operation_failure)) {
                        return false;
                    }
                    operation_output = std::move(read_4);
                    return true;
                }

                if (!authenticate_colour(raw, snapshot, mesh, operation_failure)) {
                    return false;
                }
            }
            Colors read_8;
            if (!project_colours(raw, snapshot, mesh, packet, demand, source, read_8, operation_failure)) {
                return false;
            }
            operation_output = std::move(read_8);
            return true;
        }
    } // namespace
    bool read_material_geometry_source(
        const asset::ProviderPayload &payload, MaterialGeometrySource &output, diagnostics::Failure &failure) {
        if (payload.format == "ff25.spline_mesh" && (payload.version == 2u || payload.version == 3u)) {
            spline_source::Snapshot snapshot;
            if (!spline_source::read(payload, snapshot, failure)) {
                return false;
            }
            output = std::move(snapshot);
            return true;
        }
        if (payload.format == "ff25.world_mesh") {
            WorldSnapshot snapshot;
            if (!read_world_snapshot(payload, snapshot, failure)) {
                return false;
            }
            output = std::move(snapshot);
            return true;
        }
        if (payload.format == "ff25.mesh" || payload.format == "ff25.spline_mesh" ||
            payload.format == "ff25.procedural_rest_mesh") {
            geometry::MeshSnapshot snapshot;
            if (!geometry::read_mesh_snapshot(payload, snapshot, failure)) {
                return false;
            }
            output = std::move(snapshot);
            return true;
        }
        failure = {"invalid_content", "Unsupported retained material geometry source format"};
        return false;
    }
    bool material_model_vertices(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &packet,
        const MaterialDemand &demand,
        std::string_view rule_id,
        const MaterialGeometrySource &geometry_source,
        const asset::MeshData &mesh,
        std::span<const std::uint32_t> formats,
        std::uint32_t channels,
        material::VertexMaterialInputs &operation_output,
        MaterialError &operation_failure,
        const asset::SceneGeometry *scene,
        std::uint32_t mesh_index,
        model_source::ScenePoses &scene_poses) {

        std::string mode;
        if (diagnostics::Failure mode_failure;
            !materials::declarations::optional(demand.contract(), "geometry", std::string{}, mode, mode_failure)) {
            operation_failure = mode_failure;
            return false;
        }
        // The frozen provider uses primary UV and white colour when no geometry
        // producer is declared; only explicit producers require native admission.
        if (mode.empty()) {
            operation_output = material::VertexMaterialInputs{};
            return true;
        }
        if (mode == "primary_or_ordinary_layered") {
            bool secondary;
            if (!model_source::consumes_secondary(demand, secondary, operation_failure)) {
                return false;
            }
            mode = secondary ? "ordinary_layered" : "primary";
        }
        if (mode == "spline_reference_primary") {
            QCODEX_MEASURE_SCOPE(Ff25::VerifySplineMaterialSource);
            const auto *spline = std::get_if<spline_source::Snapshot>(&geometry_source);
            if (!scene || channels != 1u || !spline || !spline->material_reference || !raw.spline_reference ||
                !raw.preview_request || !is_reference_world_spline_draw_request(*raw.preview_request)) {
                operation_failure =
                    unknown("Own spline material requires its actual independent World frame/reference context");
                return false;
            }
            const auto &reference = *spline->material_reference;
            if (reference.policy != "ff25.qcodex.file-spline-frame-reference/1" ||
                raw.spline_reference->policy != reference.policy || raw.spline_reference->world != reference.world ||
                reference.preview_slot != mesh.material_slot || reference.original_slot == reference.preview_slot ||
                reference.world.asset_id.empty() || !reference.world.native_key || mesh.skin ||
                mesh_index >= scene->meshes.size() || reference.preview_slot >= scene->material_keys.size() ||
                scene->material_keys[reference.preview_slot] != raw.logical_key ||
                reference.original_slot >= scene->material_keys.size() ||
                scene->material_keys[reference.original_slot] != raw.logical_key) {
                operation_failure = diagnostics::Failure{
                    "source_changed", "Spline frame/material/source slot mapping differs from the actual World"};
                return false;
            }
            std::uint64_t world_key = 0;
            std::string_view key = *reference.world.native_key;
            if (key.starts_with("0x") || key.starts_with("0X")) {
                key.remove_prefix(2);
            }
            const auto parsed_key = std::from_chars(key.data(), key.data() + key.size(), world_key, 16);
            if (key.empty() || parsed_key.ec != std::errc{} || parsed_key.ptr != key.data() + key.size()) {
                operation_failure =
                    diagnostics::Failure{"invalid_content", "Spline full World source has no native numeric key"};
                return false;
            }
            asset::MeshData original = mesh;
            original.material_slot = reference.original_slot;
            original.payload = {"native", "ff25.mesh", 1u, spline->source_mesh.bytes};
            geometry::MeshSnapshot snapshot;
            diagnostics::Failure source_failure;
            if (!geometry::read_mesh_snapshot(original.payload, snapshot, source_failure)) {
                operation_failure = source_failure;
                return false;
            }
            const geometry::ParsedIndices *indices;
            if (!snapshot.static_reference_geometry ||
                !model_source::parsed_indices(raw, snapshot, original, indices, operation_failure) ||
                !model_source::primary_frame_source(snapshot, *indices, original, operation_failure)) {
                if (!snapshot.static_reference_geometry) {
                    operation_failure = unknown("Spline frame has no authenticated original static input source");
                }
                return false;
            }
            // 原 source_mesh 的 preview mapping 仍属于原槽；只在此真实派生来源上对完整 World placement 核验。
            fastfile::Bytes expected_recipe;
            if (const auto error = glz::write_cbor(spline->source, expected_recipe)) {
                operation_failure = diagnostics::Failure{"invalid_content", glz::format_error(error, expected_recipe)};
                return false;
            }
            model_source::ScenePoses::SplinePlacements placements;
            if (!scene_poses.spline_placements(mesh_index, placements, operation_failure)) {
                return false;
            }
            constexpr asset::SceneTransform identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
            for (const auto *instance : placements.model) {
                instance_pose::PlacementSnapshot placement;
                if (!instance_pose::read_placement(instance->payload, placement, source_failure)) {
                    operation_failure = source_failure;
                    return false;
                }
                fastfile::Bytes actual_recipe;
                if (!placement.spline || placement.world_key != world_key ||
                    placement.model_key != indices->origin.model_key || instance->transform != identity ||
                    placement.identity.provider != reference.world.identity.provider_id ||
                    placement.identity.family != reference.world.identity.family_id ||
                    placement.identity.format_version != reference.world.identity.format_version ||
                    placement.identity.adapter_revision != reference.world.adapter_revision) {
                    operation_failure = diagnostics::Failure{
                        "source_changed", "Spline actual World/model/recipe placement identity differs"};
                    return false;
                }
                if (const auto error = glz::write_cbor(*placement.spline, actual_recipe)) {
                    operation_failure =
                        diagnostics::Failure{"invalid_content", glz::format_error(error, actual_recipe)};
                    return false;
                }
                if (actual_recipe != expected_recipe) {
                    operation_failure = diagnostics::Failure{
                        "source_changed", "Spline actual placement recipe differs from retained frame input"};
                    return false;
                }
            }
            if (placements.invalid_model) {
                operation_failure =
                    diagnostics::Failure{"invalid_content", "Spline placement model exceeds the actual Scene"};
                return false;
            }
            if (placements.model.empty() || placements.direct) {
                operation_failure =
                    unknown("Spline reference requires an actual model placement for its baked World-space frame");
                return false;
            }
            // 重新从原 packed 数据和实际 recipe 生成参考帧；不从现有 unit N/T 逆算，也不把 nested source_mesh 当输出。
            auto replay = original;
            if (!spline_geometry(
                    spline->source, replay, source_failure, {}, true, spline->recipe ? &*spline->recipe : nullptr)) {
                operation_failure = source_failure;
                return false;
            }
            spline_source::Snapshot replay_source;
            if (!spline_source::read(replay.payload, replay_source, source_failure)) {
                operation_failure = source_failure;
                return false;
            }
            if (replay.positions != mesh.positions || replay.normals != mesh.normals ||
                replay.tangents != mesh.tangents || replay_source.generated_qtangents != spline->generated_qtangents ||
                spline->generated_qtangents.size() != mesh.positions.size()) {
                operation_failure = diagnostics::Failure{"source_changed",
                    "Spline ordered reference P/N/T or packed frame output differs from its original inputs"};
                return false;
            }
            materials::Declaration source;
            if (!select_colour(packet, demand, formats, source, operation_failure)) {
                return false;
            }
            Colors decoded;
            if (!static_colours(
                    raw, snapshot, *indices, original, packet, demand, source, formats, decoded, operation_failure)) {
                return false;
            }
            Colors colors;
            if (!components(std::move(decoded), demand.contract(), colors, operation_failure)) {
                return false;
            }
            material::VertexMaterialInputs out;
            out.colors = std::move(colors);
            std::vector<asset::Vec4> packed_frames;
            packed_frames.reserve(spline->generated_qtangents.size());
            for (const auto word : spline->generated_qtangents) {
                packed_frames.push_back({float(word & 65535u), float(word >> 16u), 0.f, 0.f});
            }
            out.material_values.push_back(std::move(packed_frames));
            if (!model_source::primary_uv(out, snapshot, original, operation_failure) ||
                !model_source::validate_prepared(out, mesh, channels, operation_failure)) {
                return false;
            }
            operation_output = std::move(out);
            return true;
        }
        if (mode.starts_with("world_")) {
            if (mesh.payload.format != "ff25.world_mesh") {
                operation_failure =
                    unknown(qcodex::localization::message("message.material-vertex.native_world_source_absent"));
                return false;
            }
            const auto *world_snapshot = std::get_if<WorldSnapshot>(&geometry_source);
            if (!world_snapshot) {
                operation_failure = diagnostics::Failure{"invalid_content", "Expected retained world geometry source"};
                return false;
            }
            material::VertexMaterialInputs read_1;
            if (!material_world_vertices(raw,
                    demand,
                    rule_id,
                    *world_snapshot,
                    mesh,
                    scene,
                    mesh_index,
                    channels,
                    read_1,
                    operation_failure)) {
                return false;
            }
            operation_output = std::move(read_1);
            return true;
        }
        if (mesh.payload.format == "ff25.world_mesh") {
            operation_failure = unknown(
                qcodex::localization::message("message.material-vertex.native_model_input_received_a_world_snapshot"));
            return false;
        }
        const auto *model_snapshot = std::get_if<geometry::MeshSnapshot>(&geometry_source);
        if (!model_snapshot) {
            operation_failure = diagnostics::Failure{"invalid_content", "Expected retained model geometry source"};
            return false;
        }
        const auto &snapshot = *model_snapshot;
        bool unit_pre_coverage;
        if (diagnostics::Failure field_failure; !materials::declarations::optional(
                demand.contract(), "source_absent_pre_coverage", false, unit_pre_coverage, field_failure)) {
            operation_failure = field_failure;
            return false;
        }
        const bool authored_unit_pre_coverage = unit_pre_coverage && raw.techset == "2013c89c1243fee1";
        if (unit_pre_coverage) {
            const geometry::NativeChannel<std::uint32_t> *colour = nullptr;
            if (mode != "inspected_primary" || channels != 0u || !raw.preview_request ||
                !is_ordinary_model_draw_request(*raw.preview_request) || raw.spline_reference ||
                raw.preview_request->material_policy != "ff25.qcodex.source-local-material/1" ||
                !raw.preview_request->retro_view ||
                raw.preview_request->retro_view->selection != material_evidence::PreviewRetroSelection::inactive ||
                raw.preview_request->retro_view->raise_authored_colour != false) {
                operation_failure =
                    unknown("Own unit pre coverage has no matching ordinary source-local reference context");
                return false;
            }
            if (!authenticate_colour(raw, snapshot, mesh, operation_failure) ||
                !colour_source(snapshot, mesh, colour, operation_failure)) {
                return false;
            }
            // VSB3FEC 从原 COLOR 高字节取预通道 Alpha。0xff 精确解码为 1，边内插值保持 1。
            const bool has_authored_alpha =
                colour && colour->state == "decoded" && colour->values && !colour->values->empty();
            const bool unit_authored_alpha = authored_unit_pre_coverage && has_authored_alpha &&
                std::ranges::all_of(*colour->values, [](std::uint32_t packed) {
                    return (packed >> 24u) == 0xffu;
                });
            if (!colour || (colour->state != "absent" && !unit_authored_alpha)) {
                if (authored_unit_pre_coverage && has_authored_alpha) {
                    operation_failure = MaterialInputError(MaterialFailure::required_operand_missing,
                        "native_map6e91.pre_coverage_colour",
                        "Original authored Alpha falls outside unit coverage. PSD2DCE0 evaluates Source40 and "
                        "cb3[41].zw thresholds with the R74 descriptor and the current cb3[526].xy, cb3[520].w "
                        "and cb2[8].zw sampling inputs",
                        MaterialStorage::absent);
                    return false;
                }
                operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                    "native_map6e91.pre_coverage_colour",
                    authored_unit_pre_coverage
                        ? "Own 2013 unit pre requires authenticated absent COLOR or unit Alpha at every original vertex"
                        : "Own unit pre requires authenticated original absent COLOR");
                return false;
            }
        }

        /** @brief 为普通模型或已资格的场景静态模型准备原 UV、次级法线基及 COLOR。
         * @note 场景路径要求已检查的静态网格及正的均匀缩放摆放，仍核验原索引与实际通道。
         */
        if (mode == "ordinary_layered" || mode == "ordinary_camo_static") {
            const bool placed_static_model = scene && rule_id == "ff25.map.model_6e91.secondary_reference" &&
                snapshot.static_reference_geometry && !mesh.skin;
            if ((scene && !placed_static_model) || channels != 0u || mesh.payload.format != "ff25.mesh" ||
                raw.spline_reference || !raw.preview_request || !is_ordinary_model_draw_request(*raw.preview_request) ||
                raw.preview_request->material_policy != "ff25.qcodex.source-local-material/1") {
                operation_failure = MaterialInputError(MaterialFailure::interface_mismatch,
                    "native_model.ordinary_layered",
                    "Layered inputs require the original source-local model snapshot and zero-extra-channel interface, with an inspected static model for scene placement");
                return false;
            }
            const geometry::ParsedIndices *indices;
            if (!model_source::parsed_indices(raw, snapshot, mesh, indices, operation_failure) ||
                (placed_static_model && !scene_poses.require_uniform(mesh_index, operation_failure))) {
                return false;
            }
            materials::Declaration source;
            if (!select_colour(packet, demand, formats, source, operation_failure)) {
                return false;
            }
            Colors decoded;
            if (!project_colours(raw, snapshot, mesh, packet, demand, source, decoded, operation_failure)) {
                return false;
            }
            Colors colors;
            if (!components(std::move(decoded), demand.contract(), colors, operation_failure)) {
                return false;
            }
            material::VertexMaterialInputs out;
            // ordinal 原路径逐项核验 primary packed Q/UV、secondary descriptor/extent，
            // 再按真实流或自身 VS 的缺流分支发布，最后统一验证完整输出。
            if (!model_source::ordinal(
                    demand, snapshot, *indices, mesh, std::move(colors), false, out, operation_failure) ||
                !model_source::validate_prepared(out, mesh, channels, operation_failure)) {
                return false;
            }
            operation_output = std::move(out);
            return true;
        }
        if (mode == "ordinary_da2f_mayhem") {
            if (scene || channels != 1u || !raw.preview_request ||
                !is_ordinary_model_draw_request(*raw.preview_request) ||
                raw.preview_request->material_policy != "ff25.qcodex.source-local-material/1") {
                operation_failure = MaterialInputError(MaterialFailure::interface_mismatch,
                    "native_frame.da2f_source27_weights",
                    "The own da2f MAYHEM vertex producer requires the explicit ordinary-model source-local material domain and one float4 channel; old, standalone and World context does not select it");
                return false;
            }
            // The genuine skinned u32 plane supplies indices, not evaluated
            // animation float4 values. No partial vertex input is published.
            operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                "native_frame.da2f_source27_weights",
                "The selected own da2f programme requires the fourfloat native VS uniform/per-vertex source27 values. Retained skinned index words describe source indices and do not supply evaluated weights. The actual target animation AssetRef/time or a separately qualified initialized empty-buffer branch is not available. PE zero-fill, release/reset descriptor1, missing scene and reference pose do not supply those values. No material vertex channel is published",
                MaterialStorage::absent);
            return false;
        }
        if (mode == "ordinary_eye") {
            if (scene || channels != 4) {
                operation_failure = diagnostics::Failure{"native_eye_instance_unavailable",
                    "Fresh ordinary eye inputs require an ordinary model and four semantic channels"};
                return false;
            }
            return model_source::ordinary_eye(raw, packet, snapshot, mesh, operation_output, operation_failure);
        }
        if (mode == "ordinary_visibility_primary") {
            diagnostics::Failure context_failure;
            if (scene || channels != 0u || !raw.preview_request ||
                !is_ordinary_model_draw_request(*raw.preview_request) ||
                !model_source::eye_preview_context(snapshot, context_failure)) {
                operation_failure = diagnostics::Failure{"native_visibility_instance_unavailable",
                    "SP551 visibility requires the matching frozen fresh ordinary source-model instance context; old, standalone and World state does not close the native dither gate"};
                return false;
            }
            const geometry::ParsedIndices *indices;
            if (!model_source::parsed_indices(raw, snapshot, mesh, indices, operation_failure) ||
                !model_source::primary_frame_source(snapshot, *indices, mesh, operation_failure) ||
                !model_source::primary_uv_source(snapshot, *indices, mesh, operation_failure)) {
                return false;
            }
            // The retained fresh context historically names the eye instance policy,
            // but carries the same source-model/no-authored-instance constructor domain.
            // This distinct consumer needs no eye axes or additional vertex channels.
            mode = "decoded_primary";
        }
        if (mode == "parsed_primary") {
            materials::Declaration source;
            if (!select_colour(packet, demand, formats, source, operation_failure)) {
                return false;
            }
            const geometry::ParsedIndices *read_2;
            if (!model_source::parsed_indices(raw, snapshot, mesh, read_2, operation_failure)) {
                return false;
            }
            const auto &indices = (*read_2);
            if (!model_source::primary_uv_source(snapshot, indices, mesh, operation_failure)) {
                return false;
            }
            material::VertexMaterialInputs out;
            Colors read_3;
            if (!parsed_colours(raw, snapshot, mesh, packet, demand, source, read_3, operation_failure)) {
                return false;
            }
            out.colors = std::move(read_3);
            if (!model_source::primary_uv(out, snapshot, mesh, operation_failure)) {
                return false;
            }
            if (!model_source::validate_prepared(out, mesh, channels, operation_failure)) {
                return false;
            }
            operation_output = std::move(out);
            return true;
        }
        if (mode != "primary" && mode != "decoded_primary") {
            materials::Declaration source;
            if (!select_colour(packet, demand, formats, source, operation_failure)) {
                return false;
            }
            const bool source_model_7d52 =
                rule_id == "ff25.map.model_3395.static_local" || rule_id == "ff25.map.model_acdd.static_local";
            const bool source_model_6e91 =
                rule_id == "ff25.map.model_6e91.static_local" || rule_id == "ff25.map.model_6e91.screen_diffusion" ||
                rule_id == "ff25.map.model_9a8b.unit_uv" || rule_id == "ff25.map.model_14118.unit_uv";
            const bool source_model_6d07 = rule_id == "ff25.map.model_6d07.static_local";
            const bool source_model_unit_pre = unit_pre_coverage &&
                rule_id == "ff25.map.model_6e91.unit_pre_reference";
            const bool source_model_0b65 = rule_id == "ff25.map.model_0b65.static_local";
            const auto source_gate = source_model_0b65 ? "native_map0b65"
                : source_model_6d07 ? "native_map6d07"
                : (source_model_6e91 || source_model_unit_pre) ? "native_map6e91"
                                                              : "native_map7d52";
            // 单位覆盖已核原缺色或原作者 Alpha。继续核验冻结模型坐标、原索引及刚性绑定。
            const bool ordinary_source_mode =
                (mode == "inspected_layered" && (source_model_7d52 || source_model_6e91 || source_model_6d07)) ||
                (mode == "inspected_primary" && (source_model_unit_pre || source_model_0b65));
            const bool ordinary_source_model = ordinary_source_mode &&
                !scene && !snapshot.static_reference_geometry && channels == 0u &&
                raw.preview_request && !raw.spline_reference && is_ordinary_model_draw_request(*raw.preview_request) &&
                raw.preview_request->material_policy == "ff25.qcodex.source-local-material/1";
            if (ordinary_source_model) {
                diagnostics::Failure context_failure;
                if (!model_source::eye_preview_context(snapshot, context_failure)) {
                    operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                        std::format("{}.model_source", source_gate),
                        "Ordinary static inputs require the frozen native model, LOD and index mapping for their UV and frame");
                    return false;
                }
            }
            if (ordinary_source_model && mesh.skin) {
                const auto &indices = std::get<geometry::ParsedIndices>(snapshot.native_indices);
                const auto &layout = geometry::index_layout(indices);
                std::optional<asset::SkinWeights> original;
                diagnostics::Failure context_failure;
                std::uint16_t joint = 0;
                const bool source_rigid_joint = rule_id == "ff25.map.model_6e91.static_local" ||
                    (source_model_unit_pre && authored_unit_pre_coverage);
                // PS6E91 的普通局部参考保留完整表面的原单关节绑定。装配和绘制校验实际骨架，
                // 顶点阶段按该索引变换位置及法线基；此处重读原记录并核对发布的逐顶点绑定。
                if (snapshot.rigid_records.bytes.size() != layout.rigid.size || mesh.skin->reference_pose_only ||
                    (source_rigid_joint &&
                        !geometry::u16(snapshot.rigid_records.bytes, layout.rigid.joint, joint, context_failure)) ||
                    !geometry::rigid_skin(snapshot.header.bytes,
                        layout,
                        snapshot.rigid_records.bytes,
                        static_cast<std::size_t>(joint) + 1u,
                        original,
                        context_failure) ||
                    !original || original->joints != mesh.skin->joints || original->weights != mesh.skin->weights) {
                    operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                        std::format("{}.rigid_model_source", source_gate),
                        source_rigid_joint
                            ? "Ordinary static inputs require one verified native rigid joint across the surface"
                            : "Ordinary static inputs require a verified single native rigid root binding for the model source");
                    return false;
                }
            }
            if (!ordinary_source_model && (mesh.skin || !snapshot.static_reference_geometry)) {
                operation_failure = unknown(qcodex::localization::message(
                    "message.material-vertex.native_input_requires_an_inspected_static_model_source"));
                return false;
            }

            const geometry::ParsedIndices *read_6;
            if (!model_source::parsed_indices(raw, snapshot, mesh, read_6, operation_failure)) {
                return false;
            }
            const auto &indices = (*read_6);
            const auto &contract = demand.contract();
            bool read_7;
            if (diagnostics::Failure read_7_failure;
                !materials::declarations::optional(contract, "source_coordinates", false, read_7, read_7_failure)) {
                operation_failure = read_7_failure;
                return false;
            }
            if (std::move(read_7)) {
                if (!scene) {
                    operation_failure = unknown(qcodex::localization::message(
                        "message.material-vertex.static_source_coordinates_require_scene_model_ownership"));
                    return false;
                }
                if (!model_source::source_scene_coordinates(
                        raw, *scene, mesh_index, snapshot, scene_poses, operation_failure)) {
                    return false;
                }
            }

            bool read_8;
            if (diagnostics::Failure read_8_failure;
                !materials::declarations::optional(contract, "uniform_scene_pose", false, read_8, read_8_failure)) {
                operation_failure = read_8_failure;
                return false;
            }
            bool condition_read_9 = static_cast<bool>(std::move(read_8));
            if (!condition_read_9) {
                condition_read_9 = static_cast<bool>(mode == "packed_card");
            }
            if (condition_read_9 && !ordinary_source_model) {
                if (!scene) {
                    operation_failure = unknown(qcodex::localization::message(
                        "message.material-vertex.static_reference_material_has_no_scene_placement_source"));
                    return false;
                }
                if (!scene_poses.require_uniform(mesh_index, operation_failure)) {
                    return false;
                }
            }

            if (mode == "packed_card") {
                const materials::Declaration *packed_card_field;
                if (diagnostics::Failure packed_card_field_failure; !materials::declarations::field(
                        contract, "packed_card", packed_card_field, packed_card_field_failure)) {
                    operation_failure = packed_card_field_failure;
                    return false;
                }
                material::VertexMaterialInputs read_11;
                if (!model_source::packed_card((*packed_card_field), snapshot, mesh, read_11, operation_failure)) {
                    return false;
                }
                operation_output = std::move(read_11);
                return true;
            }
            bool read_12;
            if (diagnostics::Failure read_12_failure;
                !materials::declarations::optional(contract, "source_frame", false, read_12, read_12_failure)) {
                operation_failure = read_12_failure;
                return false;
            }
            if (std::move(read_12)) {
                if (!model_source::primary_frame_source(snapshot, indices, mesh, operation_failure)) {
                    return false;
                }
            }

            Colors read_13;
            if (!static_colours(
                    raw, snapshot, indices, mesh, packet, demand, source, formats, read_13, operation_failure)) {
                return false;
            }
            Colors colors;
            if (!components(std::move(read_13), contract, colors, operation_failure)) {
                return false;
            }
            material::VertexMaterialInputs out;
            if (!model_source::ordinal(demand,
                    snapshot,
                    indices,
                    mesh,
                    std::move(colors),
                    cod_uses_model_ordinal_angles(rule_id),
                    out,
                    operation_failure)) {
                return false;
            }
            if (!model_source::validate_prepared(out, mesh, channels, operation_failure)) {
                return false;
            }
            operation_output = std::move(out);
            return true;
        }
        material::VertexMaterialInputs out;
        materials::Declaration source;
        if (!select_colour(packet, demand, formats, source, operation_failure)) {
            return false;
        }
        Colors read_14;
        if (!project_colours(raw, snapshot, mesh, packet, demand, source, read_14, operation_failure)) {
            return false;
        }
        Colors read_15;
        if (!components(std::move(read_14), demand.contract(), read_15, operation_failure)) {
            return false;
        }
        out.colors = std::move(read_15);
        if (mode == "decoded_primary") {
            if (!model_source::primary_uv(out, snapshot, mesh, operation_failure)) {
                return false;
            }
        }
        if (diagnostics::Failure validation_failure; !out.validate(mesh.positions.size(), validation_failure)) {
            operation_failure = validation_failure;
            return false;
        }
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native

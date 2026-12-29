#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
// Geometry and skin encoding ported from frozen native/geometry/reader.rs.
#include "geometry.hpp"
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <format>
#include <limits>

namespace qcodex::asset_readers::ff25::native::geometry {
    float half(std::uint16_t v) {
        return model::half_float(v);
    }
    std::uint16_t half_bits(float source) {
        const auto bits = std::bit_cast<std::uint32_t>(source);
        const auto sign = (bits >> 16) & 0x8000u;
        const auto exponent = static_cast<int>((bits >> 23) & 255u) - 127;
        const auto fraction = bits & 0x7fffffu;
        std::uint32_t packed;
        if (exponent > 15) {
            packed = 0x7c00u;
        } else if (exponent < -25) {
            packed = 0;
        } else {
            const auto shift = exponent < -14 ? static_cast<unsigned>(-exponent - 1) : 13u;
            const auto significand = exponent < -14 ? fraction | 0x800000u : fraction;
            packed = significand >> shift;
            if (exponent >= -14) {
                packed |= static_cast<std::uint32_t>(exponent + 15) << 10;
            }
            const auto remainder = significand & ((1u << shift) - 1u);
            const auto midpoint = 1u << (shift - 1u);
            if (remainder > midpoint || (remainder == midpoint && (packed & 1u))) {
                ++packed;
            }
        }
        return static_cast<std::uint16_t>(sign | packed);
    }
    static std::array<double, 4> quaternion_frame(std::uint32_t packed) {
        const double divisor = 1.4142135;
        const auto a = (double(packed & 1023) / 511.5 - 1) / divisor,
                   b = (double((packed >> 10) & 1023) / 511.5 - 1) / divisor,
                   c = (double((packed >> 20) & 511) / 255.5 - 1) / divisor,
                   d = std::sqrt((std::max)(0.0, 1 - a * a - b * b - c * c));
        std::array<double, 4> q;
        switch (packed >> 30) {
        case 0:
            q = {d, a, b, c};
            break;
        case 1:
            q = {a, d, b, c};
            break;
        case 2:
            q = {a, b, d, c};
            break;
        default:
            q = {a, b, c, d};
        }
        return q;
    }
    std::pair<asset::Vec3, asset::Vec4> qtangent(std::uint32_t packed) {
        const auto [x, y, z, w] = quaternion_frame(packed);
        const std::array<double, 3> t = {1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y)},
                                    bt = {2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x)};
        return {{float(t[1] * bt[2] - t[2] * bt[1]),
                    float(t[2] * bt[0] - t[0] * bt[2]),
                    float(t[0] * bt[1] - t[1] * bt[0])},
            {float(t[0]), float(t[1]), float(t[2]), (packed & 0x20000000) ? -1.0f : 1.0f}};
    }
    namespace {
        constexpr std::string_view skin_groups[] = {"skin_group_1_vertices",
            "skin_group_2_vertices",
            "skin_group_3_vertices",
            "skin_group_4_vertices",
            "skin_group_5_vertices",
            "skin_group_6_vertices",
            "skin_group_7_vertices",
            "skin_group_8_vertices"};
        constexpr std::string_view bone_masks[] = {"bone_mask_0",
            "bone_mask_1",
            "bone_mask_2",
            "bone_mask_3",
            "bone_mask_4",
            "bone_mask_5",
            "bone_mask_6",
            "bone_mask_7"};

        std::uint32_t bits(ByteSpan b, std::size_t at, std::size_t count) {
            std::uint32_t result = 0;
            for (std::size_t i = 0; i < count; ++i) {
                result |= std::uint32_t((b[(at + i) / 8] >> ((at + i) % 8)) & 1) << i;
            }
            return result;
        }
        bool flags43(ByteSpan h,
            const RecordLayout &layout,
            std::size_t meshlet_stride,
            ByteSpan buffer,
            diagnostics::Failure &operation_failure) {
            std::uint16_t read_1;
            if (!u16(h, layout.at("vertex_count"), read_1, operation_failure)) {
                return false;
            }
            const auto vertices = std::size_t(read_1);
            float scale;
            if (!f32(h, layout.at("position_scale"), scale, operation_failure)) {
                return false;
            }
            std::uint32_t declared_vertices;
            if (!u32(h, layout.at("expanded_vertex_count"), declared_vertices, operation_failure)) {
                return false;
            }
            std::uint16_t single_influence;
            if (!u16(h, layout.at("skin_group_1_vertices"), single_influence, operation_failure)) {
                return false;
            }
            std::uint32_t weight_bytes;
            if (!u32(h, layout.at("skin_byte_count"), weight_bytes, operation_failure)) {
                return false;
            }
            if (!vertices || declared_vertices != vertices || h[layout.count_at("rigid_groups")] ||
                single_influence != vertices || weight_bytes != vertices * 4 || !std::isfinite(scale) || scale <= 0) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.geometry.0x43_surface_has_no_proven_positive_scale_single_influence_layout")};
                return false;
            }
            for (std::size_t n = 1; n < 8; ++n) {
                std::uint16_t read_2;
                if (!u16(h, layout.at(skin_groups[n]), read_2, operation_failure)) {
                    return false;
                }
                if (read_2) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.geometry.0x43_surface_has_multiple_influences")};
                    return false;
                }
            }
            std::uint32_t read_3;
            if (!u32(h, layout.at("skin_offset"), read_3, operation_failure)) {
                return false;
            }
            const auto start = std::size_t(read_3);
            const auto end = start + vertices * 4;
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan weights;
            if (!range(buffer, start, vertices * 4, weights, operation_failure)) {
                return false;
            }
            for (std::size_t i = 0; i < weights.size(); i += 4) {
                std::uint16_t read_4;
                if (!u16(weights, i + 2, read_4, operation_failure)) {
                    return false;
                }
                if (read_4) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.geometry.0x43_weight_auxiliary_bits_are_unsupported")};
                    return false;
                }
            }
            std::uint32_t read_5;
            if (!u32(h, layout.at("position_offset"), read_5, operation_failure)) {
                return false;
            }
            const auto position = std::size_t(read_5);
            std::uint32_t read_6;
            if (!u32(h, layout.at("remap_offset"), read_6, operation_failure)) {
                return false;
            }
            const auto lookup = std::size_t(read_6);
            if (lookup > position) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.geometry.0x43_lookup_range_is_invalid")};
                return false;
            }
            std::uint32_t read_7;
            if (!u32(h, layout.at("uv_offset"), read_7, operation_failure)) {
                return false;
            }
            std::uint32_t read_8;
            if (!u32(h, layout.at("frame_offset"), read_8, operation_failure)) {
                return false;
            }
            std::uint32_t read_9;
            if (!u32(h, layout.at("meshlet_offset"), read_9, operation_failure)) {
                return false;
            }
            std::uint16_t read_10;
            if (!u16(h, layout.at("meshlet_count"), read_10, operation_failure)) {
                return false;
            }
            std::uint32_t read_11;
            if (!u32(h, layout.at("index_bits_offset"), read_11, operation_failure)) {
                return false;
            }
            std::uint32_t read_12;
            if (!u32(h, layout.at("index_byte_count"), read_12, operation_failure)) {
                return false;
            }
            std::uint32_t read_13;
            if (!u32(h, layout.at("vertex_color_offset"), read_13, operation_failure)) {
                return false;
            }
            std::uint32_t read_14;
            if (!u32(h, layout.at("secondary_attributes_offset"), read_14, operation_failure)) {
                return false;
            }
            std::uint32_t read_15;
            if (!u32(h, layout.at("secondary_frame_offset"), read_15, operation_failure)) {
                return false;
            }
            const std::array<std::pair<std::size_t, std::size_t>, 9> channels = {{{position, vertices * 8},
                {read_7, vertices * 4},
                {read_8, vertices * 4},
                {lookup, position - lookup},
                {read_9, std::size_t(read_10) * meshlet_stride},
                {read_11, read_12},
                {read_13, vertices * 4},
                {read_14, vertices * 4},
                {read_15, vertices * 4}}};
            for (auto [at, size] : channels) {
                if (qcodex::asset_readers::ff25::native::fastfile::ByteSpan validated_bytes;
                    !range(buffer, at, size, validated_bytes, operation_failure)) {
                    return false;
                }
                if (size && start < at + size && at < end) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.geometry.0x43_weights_overlap_a_geometry_or_vertex_channel")};
                    return false;
                }
            }

            return true;
        }
    } // namespace
    bool decode_meshlet_triangles(ByteSpan buffer,
        const MeshletEvidenceLayout &layout,
        std::size_t lookup_offset,
        std::size_t position_offset,
        std::size_t table_offset,
        std::size_t index_offset,
        std::size_t bitstream,
        std::size_t first_table,
        std::size_t tables,
        std::size_t first_face,
        std::size_t faces,
        std::size_t vertices,
        std::vector<std::array<std::uint32_t, 3>> &triangles,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Model::IndexDecode);
        triangles.reserve(faces);
        std::uint32_t first_lookup;
        if (!u32(buffer,
                table_offset + first_table * layout.size + layout.remap_range,
                first_lookup,
                operation_failure)) {
            return false;
        }
        std::size_t expected_lookup = first_table ? first_lookup & 0xffffff : 0;
        std::vector<bool> used(vertices, false);
        for (std::size_t table = first_table; table < tables; ++table) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto record = table_offset + table * layout.size;
            std::uint32_t fw;
            if (!u32(buffer, record + layout.triangle_range, fw, operation_failure)) {
                return false;
            }
            std::uint32_t lw;
            if (!u32(buffer, record + layout.remap_range, lw, operation_failure)) {
                return false;
            }
            const auto count = std::size_t((fw >> 24) + 1);
            const auto lookup_count = std::size_t((lw >> 24) + 1);
            if ((fw & 0xffffff) != first_face + triangles.size() || (lw & 0xffffff) != expected_lookup ||
                count > faces - triangles.size()) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.geometry.index_tables_are_not_contiguous_or_exceed_face_count")};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan lookup;
            if (!range(buffer, lookup_offset + expected_lookup * 2, lookup_count * 2, lookup, operation_failure)) {
                return false;
            }
            expected_lookup += lookup_count;
            const auto width = std::size_t(std::bit_width(lookup_count - 1));
            std::uint32_t read_13;
            if (!u32(buffer, record + layout.packing_selector, read_13, operation_failure)) {
                return false;
            }
            const auto delta = std::size_t(read_13);
            const bool direct = delta == 16;
            if (!direct && (delta < 1 || delta > width)) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.geometry.unsupported_compressed_index_codec")};
                return false;
            }
            const auto face_bits = direct ? width * 3 : width + 2 * delta;
            std::uint32_t read_14;
            if (!u32(buffer, record + layout.packed_byte_offset, read_14, operation_failure)) {
                return false;
            }
            const auto start = std::size_t(read_14);
            const bool last = table + 1 == tables;
            auto end = bitstream;
            if (!last) {
                std::uint32_t next;
                if (!u32(buffer, record + layout.size + layout.packed_byte_offset, next, operation_failure)) {
                    return false;
                }
                end = next;
            }
            const auto required = (count * face_bits + 31) / 32 * 4;
            if (end < start || end > bitstream ||
                (last ? (start > bitstream || required > bitstream - start) : (end - start != required)) ||
                (!table && start)) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.geometry.compressed_index_span_or_alignment_differs")};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan packed;
            if (!range(buffer, index_offset + start, required, packed, operation_failure)) {
                return false;
            }
            std::vector<bool> local_used(lookup_count, false);
            for (std::size_t face = 0; face < count; ++face) {
                const auto first = std::int32_t(bits(packed, face * face_bits, width));
                std::array<std::int32_t, 3> local{first, first, first};
                for (std::size_t corner = 1; corner < 3; ++corner) {
                    if (direct) {
                        local[corner] = std::int32_t(bits(packed, face * face_bits + corner * width, width));
                    } else {
                        const auto code = bits(packed, face * face_bits + width + (corner - 1) * delta, delta);
                        const auto sign = std::uint32_t{1} << (delta - 1);
                        if (code == sign) {
                            operation_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message(
                                    "message.geometry.index_delta_has_unencodable_negative_zero")};
                            return false;
                        }
                        const auto magnitude = std::int32_t(code & (sign - 1));
                        local[corner] = first + ((code & sign) ? -magnitude : magnitude);
                    }
                }
                if (local[0] == local[1] || local[0] == local[2] || local[1] == local[2]) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.geometry.compressed_local_triangle_has_repeated_indices")};
                    return false;
                }
                std::array<std::uint32_t, 3> triangle;
                for (std::size_t c = 0; c < 3; ++c) {
                    if (local[c] < 0 || std::size_t(local[c]) >= lookup_count) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message("message.geometry.local_triangle_index_exceeds_lookup")};
                        return false;
                    }
                    local_used[local[c]] = true;
                    std::uint16_t vertex;
                    if (!u16(lookup, std::size_t(local[c]) * 2, vertex, operation_failure)) {
                        return false;
                    }
                    if (vertex >= vertices) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message("message.geometry.triangle_index_exceeds_vertex_count")};
                        return false;
                    }
                    used[vertex] = true;
                    triangle[c] = vertex;
                }
                triangles.push_back({triangle[0], triangle[2], triangle[1]});
            }
            if (std::ranges::find(local_used, false) != local_used.end()) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.geometry.compressed_table_has_unused_lookup_entries")};
                return false;
            }
            for (auto b = count * face_bits; b < required * 8; ++b) {
                if (bits(packed, b, 1)) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.geometry.compressed_index_padding_is_nonzero")};
                    return false;
                }
            }
        }
        if (expected_lookup * 2 > position_offset - lookup_offset || triangles.size() != faces ||
            std::ranges::find(used, false) != used.end()) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.decoded_topology_does_not_cover_the_source_surface")};
            return false;
        }
        return true;
    }
    double SurfaceBounds::tolerance(std::size_t axis) const {
        return 1e-3 * max_extent + 4 * (2 * max_extent / 2097151.0) +
            8 * double(std::numeric_limits<float>::epsilon()) * (std::abs(center[axis]) + extent[axis]);
    }

    bool surface_bounds(
        ByteSpan h, const RecordLayout &layout, SurfaceBounds &output, diagnostics::Failure &operation_failure) {
        SurfaceBounds candidate;
        auto &[center, extent, max_extent] = candidate;
        constexpr std::string_view centers[] = {"bounds_center_x", "bounds_center_y", "bounds_center_z"};
        constexpr std::string_view half_sizes[] = {"bounds_half_size_x", "bounds_half_size_y", "bounds_half_size_z"};
        for (std::size_t a = 0; a < 3; ++a) {
            float read_7;
            if (!f32(h, layout.at(centers[a]), read_7, operation_failure)) {
                return false;
            }
            center[a] = read_7;
            float read_8;
            if (!f32(h, layout.at(half_sizes[a]), read_8, operation_failure)) {
                return false;
            }
            extent[a] = read_8;
            if (!std::isfinite(center[a]) || !std::isfinite(extent[a]) || extent[a] < 0) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.geometry.surface_bounds_are_invalid")};
                return false;
            }
            max_extent = (std::max)(max_extent, extent[a]);
        }
        output = candidate;
        return true;
    }

    bool decode_surface(ByteSpan h,
        const RecordLayout &layout,
        const MeshletEvidenceLayout &meshlet,
        ByteSpan buffer,
        std::uint32_t surface,
        std::uint32_t material,
        asset::MeshData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Model::SurfaceDecode);
        if (h.size() < layout.size) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.native_xsurface_header_length_differs")};
            return false;
        }
        std::uint16_t read_1;
        if (!u16(h, layout.at("vertex_count"), read_1, operation_failure)) {
            return false;
        }
        const auto vertices = std::size_t(read_1);
        std::uint16_t read_2;
        if (!u16(h, layout.at("triangle_count"), read_2, operation_failure)) {
            return false;
        }
        const auto faces = std::size_t(read_2);
        std::uint16_t read_3;
        if (!u16(h, layout.at("meshlet_count"), read_3, operation_failure)) {
            return false;
        }
        const auto tables = std::size_t(read_3);
        if (!vertices || !faces || !tables) {
            operation_failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.geometry.native_surface_is_empty")};
            return false;
        }
        std::array<std::size_t, 6> offsets;
        for (std::size_t n = 0; n < 6; ++n) {
            std::uint32_t read_4;
            if (!u32(h, layout.at(surface_buffer_offsets[n]), read_4, operation_failure)) {
                return false;
            }
            offsets[n] = read_4;
        }
        std::uint32_t read_5;
        if (!u32(h, layout.at("index_byte_count"), read_5, operation_failure)) {
            return false;
        }
        const auto bitstream = std::size_t(read_5);
        for (const auto [at, size] : std::array<std::pair<std::size_t, std::size_t>, 5>{{{offsets[0], vertices * 8},
                 {offsets[1], vertices * 4},
                 {offsets[2], vertices * 4},
                 {offsets[4], tables * meshlet.size},
                 {offsets[5], bitstream}}}) {
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan validation;
            if (!range(buffer, at, size, validation, operation_failure)) {
                return false;
            }
        }
        // Position/topology decoding does not consume skin weights. The skin
        // reader validates their layout when a caller actually requests them.
        if (offsets[3] > offsets[0]) {
            operation_failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.geometry.native_lookup_range_is_invalid")};
            return false;
        }
        std::uint16_t read_6;
        if (!u16(h, layout.at("flags"), read_6, operation_failure)) {
            return false;
        }
        const bool foliage = read_6 == 0x43;
        SurfaceBounds bounds;
        if (!surface_bounds(h, layout, bounds, operation_failure)) {
            return false;
        }
        const auto &[center, extent, max_extent] = bounds;
        std::array<double, 3> minimum, maximum;
        minimum.fill(INFINITY);
        maximum.fill(-INFINITY);
        float read_9;
        if (!f32(h, layout.at("position_scale"), read_9, operation_failure)) {
            return false;
        }
        const double new_scale = read_9;
        if (!std::isfinite(new_scale)) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.surface_coordinate_scale_is_invalid")};
            return false;
        }
        const auto scale = new_scale == -1 ? max_extent : new_scale;
        asset::MeshData mesh;
        mesh.surface_index = surface;
        mesh.material_slot = material;
        mesh.positions.reserve(vertices);
        mesh.normals.emplace().reserve(vertices);
        mesh.tangents.emplace().reserve(vertices);
        mesh.uv_layers.emplace_back().reserve(vertices);
        {
            QCODEX_MEASURE_SCOPE(Model::VertexDecode);
            for (std::size_t n = 0; n < vertices; ++n) {
                if ((n & 1023) == 0) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                }
                std::uint64_t packed;
                if (!u64(buffer, offsets[0] + n * 8, packed, operation_failure)) {
                    return false;
                }
                asset::Vec3 p;
                for (std::size_t a = 0; a < 3; ++a) {
                    const auto v = (double((packed >> (a * 21)) & 2097151) * (2.0 / 2097151.0) - 1) * scale +
                        (new_scale == -1 ? center[a] : 0);
                    minimum[a] = (std::min)(minimum[a], v);
                    maximum[a] = (std::max)(maximum[a], v);
                    p[a] = float(v);
                }
                mesh.positions.push_back(p);
                std::uint16_t read_10;
                if (!u16(buffer, offsets[1] + n * 4, read_10, operation_failure)) {
                    return false;
                }
                std::uint16_t read_11;
                if (!u16(buffer, offsets[1] + n * 4 + 2, read_11, operation_failure)) {
                    return false;
                }
                mesh.uv_layers.front().push_back({half(read_10), half(read_11)});
                std::uint32_t read_12;
                if (!u32(buffer, offsets[2] + n * 4, read_12, operation_failure)) {
                    return false;
                }
                const auto [normal, tangent] = qtangent(read_12);
                mesh.normals->push_back(normal);
                mesh.tangents->push_back(tangent);
            }
        }
        for (std::size_t a = 0; a < 3; ++a) {
            const auto tolerance = bounds.tolerance(a);
            if (foliage
                    ? (minimum[a] < center[a] - extent[a] - tolerance || maximum[a] > center[a] + extent[a] + tolerance)
                    : (std::abs(minimum[a] - (center[a] - extent[a])) > tolerance ||
                          std::abs(maximum[a] - (center[a] + extent[a])) > tolerance)) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.geometry.decoded_positions_differ_from_source_bounds")};
                return false;
            }
        }
        if (!decode_meshlet_triangles(buffer,
                meshlet,
                offsets[3],
                offsets[0],
                offsets[4],
                offsets[5],
                bitstream,
                0,
                tables,
                0,
                faces,
                vertices,
                mesh.triangles,
                operation_failure,
                stop)) {
            return false;
        }
        if (!mesh.validate(operation_failure)) {
            return false;
        }

        operation_output = std::move(mesh);
        return true;
    }
    namespace {
        /** @brief 将原邻点流恢复为相邻三角，按 shader 的扇起点、结束游标和溢出段读。 */
        bool decode_frame_rebuild(ByteSpan data,
            ByteSpan frames,
            std::size_t vertices,
            asset::FrameRebuild &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto invalid = [&] {
                failure = {"invalid_content", "Invalid FF25 skin frame rebuild stream"};
                return false;
            };
            const auto inline_size = vertices * 48;
            if (data.size() < inline_size || data.size() % 16 || frames.size() != vertices * 4) {
                return invalid();
            }
            asset::FrameRebuild result;
            result.offsets.reserve(vertices + 1);
            for (std::size_t vertex = 0; vertex < vertices; ++vertex) {
                if ((vertex & 1023) == 0 && stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto record = data.subspan(vertex * 48, 48);
                const auto weighted_end = std::size_t(record[1]);
                const auto end = weighted_end + (record[0] & 127u);
                const auto overflow = inline_size + (std::size_t(record[2]) | (std::size_t(record[3]) << 8)) * 16;
                if (end < 3 || weighted_end < 3 || (weighted_end - 3) % 3 ||
                    ((frames[vertex * 4 + 3] & 0x20u) != 0) != ((record[0] & 0x80u) != 0)) {
                    return invalid();
                }
                if (end > 24 && (overflow > data.size() || ((end - 24 + 7) / 8) * 16 > data.size() - overflow)) {
                    return invalid();
                }
                const auto word = [&](std::size_t n) -> std::uint32_t {
                    const auto raw = n < 24 ? record.subspan(n * 2, 2) : data.subspan(overflow + (n - 24) * 2, 2);
                    return std::uint32_t(raw[0]) | (std::uint32_t(raw[1]) << 8);
                };
                auto previous = word(2);
                if (previous >= vertices) {
                    return invalid();
                }
                result.offsets.push_back(static_cast<std::uint32_t>(result.triangles.size()));
                for (std::size_t cursor = 3; cursor < end;) {
                    const bool weighted = cursor < weighted_end;
                    const auto neighbor = word(cursor + (weighted ? 2 : 0));
                    if (neighbor == 65535) {
                        if (weighted && word(cursor + 1) != 0) {
                            return invalid();
                        }
                        if (!weighted && cursor + 1 >= end) {
                            return invalid();
                        }
                        previous = word(cursor + (weighted ? 0 : 1));
                        cursor += weighted ? 3 : 2;
                        if (previous >= vertices) {
                            return invalid();
                        }
                        continue;
                    }
                    if (neighbor >= vertices) {
                        return invalid();
                    }
                    const auto weights = weighted ? asset::Vec2{half(static_cast<std::uint16_t>(word(cursor))),
                                                        half(static_cast<std::uint16_t>(word(cursor + 1)))}
                                                  : asset::Vec2{};
                    if (!std::isfinite(weights[0]) || !std::isfinite(weights[1])) {
                        return invalid();
                    }
                    result.triangles.push_back({previous, neighbor, weights});
                    previous = neighbor;
                    cursor += weighted ? 3 : 1;
                }
            }
            result.offsets.push_back(static_cast<std::uint32_t>(result.triangles.size()));
            output = std::move(result);
            return true;
        }
    }
    bool attach_frame_rebuild(ByteSpan header,
        const RecordLayout &layout,
        ByteSpan geometry,
        asset::SkinWeights &skin,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (skin.reference_pose_only || skin.frame_factors) {
            return true;
        }
        std::uint16_t flags;
        std::uint32_t size;
        if (!u16(header, layout.at("flags"), flags, failure) ||
            !u32(header, layout.at("auxiliary_stream_byte_count"), size, failure)) {
            return false;
        }
        // 0812E853..0812E876：按已绑定的非因子附加流决定重建资格，独立于 0x0400。
        if (!size || (flags & 0x1000)) {
            return true;
        }
        std::uint32_t offset, frame_offset;
        ByteSpan stream, frames;
        const auto vertices = skin.weights.size();
        if (!u32(header, layout.at("auxiliary_stream_offset"), offset, failure) ||
            !u32(header, layout.at("frame_offset"), frame_offset, failure) ||
            !range(geometry, offset, size, stream, failure) ||
            !range(geometry, frame_offset, vertices * 4, frames, failure)) {
            return false;
        }
        asset::FrameRebuild rebuild;
        if (!decode_frame_rebuild(stream, frames, vertices, rebuild, failure, stop)) {
            return false;
        }
        skin.frame_rebuild = std::move(rebuild);
        return true;
    }
    bool skin_deformation_restriction(ByteSpan h,
        const RecordLayout &layout,
        std::optional<asset::DeformationRestriction> &operation_output,
        diagnostics::Failure &operation_failure) {
        if (h.size() < layout.size) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.complex_skin_surface_header_is_invalid")};
            return false;
        }
        std::uint16_t flags;
        if (!u16(h, layout.at("flags"), flags, operation_failure)) {
            return false;
        }
        std::uint32_t auxiliary_bytes;
        if (!u32(h, layout.at("auxiliary_stream_byte_count"), auxiliary_bytes, operation_failure)) {
            return false;
        }
        if (flags == 0x1403 || ((flags == 0x0102 || flags == 0x0502) && auxiliary_bytes) ||
            (flags == 0x0c02 && !auxiliary_bytes && (h[layout.at("bone_mask_7")] & 2))) {
            operation_output.reset();
            return true;
        }
        if ((flags & 0x400) && (flags & (0x100 | 0x200 | 0x800 | 0x1000))) {
            operation_output = asset::DeformationRestriction{"unsupported_deformation",
                "Weight-blend with additional native deformation modes has not been verified; reference pose only"};
            return true;
        }
        operation_output = std::optional<asset::DeformationRestriction>{};
        return true;
    }
    bool complex_skin(ByteSpan h,
        const RecordLayout &layout,
        std::size_t meshlet_stride,
        ByteSpan buffer,
        const asset::SkeletonData &skeleton,
        std::optional<std::vector<std::uint16_t>> &auxiliary,
        std::optional<serialization::Binary> &deformation_factors,
        std::optional<asset::SkinWeights> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Model::SkinDecode);
        const auto bones = skeleton.bones.size();
        if (h.size() < layout.size || !bones || bones > 65536) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.complex_skin_surface_or_bone_range_is_invalid")};
            return false;
        }
        std::uint16_t flags;
        if (!u16(h, layout.at("flags"), flags, operation_failure)) {
            return false;
        }
        std::uint16_t vertices;
        if (!u16(h, layout.at("vertex_count"), vertices, operation_failure)) {
            return false;
        }
        std::array<std::size_t, 8> counts;
        std::size_t total = 0, records = 0;
        for (std::size_t n = 0; n < 8; ++n) {
            std::uint16_t read_1;
            if (!u16(h, layout.at(skin_groups[n]), read_1, operation_failure)) {
                return false;
            }
            counts[n] = read_1;
            total += counts[n];
            records += counts[n] * (n + 1);
        }
        std::uint32_t read_2;
        if (!u32(h, layout.at("skin_byte_count"), read_2, operation_failure)) {
            return false;
        }
        const auto declared = std::size_t(read_2);
        if (flags == 0x43) {
            if (!flags43(h, layout, meshlet_stride, buffer, operation_failure)) {
                return false;
            }
        }
        if (flags == 0x1403 && (!declared || total != vertices)) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.complex_skin_bucket_counts_or_byte_length_differ")};
            return false;
        }
        if (!(flags & 2) || !declared) {
            operation_output = std::optional<asset::SkinWeights>{};
            deformation_factors.reset();
            return true;
        }
        constexpr std::array<std::uint16_t, 6> single_influence_flags = {0x22, 0x23, 0x42, 0x43, 0x62, 0x63};
        const bool single = std::ranges::find(single_influence_flags, flags) != single_influence_flags.end() &&
            counts[0] == vertices && std::ranges::all_of(std::span(counts).subspan(1), [](auto v) {
            return v == 0;
        });
        // 0x0423、0x042b、0x0463 同样由 0812F3F2..0812F54D 按 0x0400 选择 weight-blend，
        // 已观察的 +0x78 长度与八桶总数相符。
        constexpr std::array<std::uint16_t, 15> supported = {
            0x2, 0x3, 0x12, 0x402, 0x403, 0x422, 0x423, 0x42b, 0x442, 0x443, 0x462, 0x463, 0x502, 0x0802, 0x0c02};
        const bool single_bone_0102 = flags == 0x0102 && counts.front() == vertices && total == vertices;
        if (std::ranges::find(supported, flags) == supported.end() && !single && flags != 0x1403 && !single_bone_0102) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.complex_skin_flags_are_outside_the_supported_set") +
                    std::format(" (flags=0x{:04x})", flags)};
            return false;
        }
        if (h[layout.count_at("rigid_groups")] || total > vertices || records * 4 != declared) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.complex_skin_bucket_counts_or_byte_length_differ")};
            return false;
        }
        std::optional<serialization::Binary> factor_source;
        ByteSpan factor_bytes;
        if (flags == 0x1403) {
            // deform-factors 程序保持 +0x78 八桶权重，+0x7c 提供每个次级骨骼的 half2 因子。
            std::uint32_t factor_size, factor_offset;
            if (!u32(h, layout.at("auxiliary_stream_byte_count"), factor_size, operation_failure) ||
                !u32(h, layout.at("auxiliary_stream_offset"), factor_offset, operation_failure)) {
                return false;
            }
            if (factor_size != (records - total) * 4) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.geometry.complex_skin_factor_byte_length_differs")};
                return false;
            }
            if (factor_size && !range(buffer, factor_offset, factor_size, factor_bytes, operation_failure)) {
                return false;
            }
            for (std::size_t at = 0; at < factor_bytes.size(); at += 2) {
                std::uint16_t value;
                if (!u16(factor_bytes, at, value, operation_failure)) {
                    return false;
                }
                if (!std::isfinite(half(value))) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.geometry.complex_skin_factor_is_nonfinite")};
                    return false;
                }
            }
            factor_source = serialization::Binary{Bytes(factor_bytes.begin(), factor_bytes.end())};
        }
        std::uint32_t read_3;
        if (!u32(h, layout.at("skin_offset"), read_3, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
        if (!range(buffer, read_3, declared, bytes, operation_failure)) {
            return false;
        }
        if (single) {
            for (std::size_t n = 0; n < bytes.size(); n += 4) {
                std::uint16_t read_4;
                if (!u16(bytes, n + 2, read_4, operation_failure)) {
                    return false;
                }
                if (read_4) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.geometry.single_influence_auxiliary_bits_are_unsupported")};
                    return false;
                }
            }
        }
        asset::SkinWeights skin;
        skin.joints.resize(vertices);
        skin.weights.resize(vertices);
        std::optional<asset::DeformationRestriction> restriction;
        if (!skin_deformation_restriction(h, layout, restriction, operation_failure)) {
            return false;
        }
        // 原生普通消费器 0835D4E0 与 compute key 4a617f67b5e00aaf 已核验：
        // 主记录 high16 / 65535 是混合系数；次记录 high16 / 65536 才是骨骼权重。
        // 独立预览为已核验的 0x400 曲面启用 weight-blend。
        // 0x1403 的程序 5b0db6704d9f4686 在同一混合结果上应用 half2 帧修正。
        const bool weight_blend = (flags & 0x400) && !restriction;
        const bool restricted = restriction.has_value();
        // 0812F3F2..0812F54D：普通多影响曲面在未启用 0x400 时选择 DQ 程序。
        skin.dual_quaternion = (flags == 0x0002 || flags == 0x0003 || flags == 0x0012) && counts.front() != vertices;
        if (flags == 0x1403) {
            auto &factors = skin.frame_factors.emplace();
            factors.coefficients.resize(vertices);
        }
        auto &influence_counts =
            skin.frame_factors ? skin.frame_factors->influence_counts : skin.grouped_influence_counts;
        influence_counts.reserve(vertices);
        if (weight_blend) {
            auto &blend = skin.weight_blend.emplace();
            blend.blend.reserve(vertices);
            blend.frames.reserve(vertices);
            std::uint32_t frame_offset;
            if (!u32(h, layout.at("frame_offset"), frame_offset, operation_failure)) {
                return false;
            }
            for (std::size_t n = 0; n < vertices; ++n) {
                std::uint32_t packed;
                if (!u32(buffer, std::size_t(frame_offset) + n * 4, packed, operation_failure)) {
                    return false;
                }
                const auto q = quaternion_frame(packed);
                blend.frames.push_back({float(q[0]), float(q[1]), float(q[2]), float(q[3])});
            }
        }
        auxiliary.emplace();
        std::size_t cursor = 0, vertex = 0, factor_cursor = 0;
        for (std::size_t bucket = 0; bucket < 8; ++bucket) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto count = counts[bucket];
            const auto influences = bucket + 1;
            influence_counts.insert(influence_counts.end(), count, static_cast<std::uint8_t>(influences));
            std::vector<std::array<std::uint16_t, 8>> raw(count);
            for (std::size_t influence = 0; influence < influences; ++influence) {
                for (std::size_t n = 0; n < count; ++n) {
                    std::uint32_t record;
                    if (!u32(bytes, cursor, record, operation_failure)) {
                        return false;
                    }
                    cursor += 4;
                    const auto joint = std::uint16_t(record);
                    if (joint >= bones) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message("message.geometry.complex_skin_joint_exceeds_skeleton")};
                        return false;
                    }
                    skin.joints[vertex + n][influence] = joint;
                    raw[n][influence] = std::uint16_t(record >> 16);
                    if (influence && skin.frame_factors) {
                        std::uint16_t a, b;
                        if (!u16(factor_bytes, factor_cursor, a, operation_failure) ||
                            !u16(factor_bytes, factor_cursor + 2, b, operation_failure)) {
                            return false;
                        }
                        skin.frame_factors->coefficients[vertex + n][influence - 1] = {half(a), half(b)};
                        factor_cursor += 4;
                    }
                }
            }
            for (std::size_t n = 0; n < count; ++n) {
                if (restricted || weight_blend || skin.frame_factors) {
                    auxiliary->push_back(raw[n][0]);
                }
                if (weight_blend) {
                    skin.weight_blend->blend.push_back(float(raw[n][0]) / 65535.0f);
                }
                float explicit_weights = 0;
                for (std::size_t i = 1; i < influences; ++i) {
                    explicit_weights += float(raw[n][i]) / 65536.0f;
                }
                const auto first = 1 - explicit_weights;
                if (!std::isfinite(first) || first < -std::numeric_limits<float>::epsilon()) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.geometry.complex_skin_explicit_weights_exceed_one")};
                    return false;
                }
                skin.weights[vertex + n][0] = (std::max)(0.0f, first);
                for (std::size_t i = 1; i < influences; ++i) {
                    skin.weights[vertex + n][i] = float(raw[n][i]) / 65536.0f;
                }
            }
            vertex += count;
        }
        if (cursor != bytes.size() || vertex != vertices || factor_cursor != factor_bytes.size()) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.complex_weights_do_not_cover_all_vertices")};
            return false;
        }
        if (flags == 0x0c02 && !restricted) {
            for (std::size_t n = 0; n < skin.joints.size(); ++n) {
                for (std::size_t i = 0; i < skin.joints[n].size(); ++i) {
                    const auto joint = skin.joints[n][i];
                    if (!skin.weights[n][i] || joint < skeleton.ordinary_bone_count) {
                        continue;
                    }
                    std::uint32_t word;
                    if (joint >= 254 || !u32(h, layout.at(bone_masks[joint / 32]), word, operation_failure) ||
                        !(word & (0x80000000u >> (joint % 32)))) {
                        operation_failure = {"invalid_content", "FF25 surface mask omits an extra skin joint"};
                        return false;
                    }
                }
            }
        }
        skin.reference_pose_only = restriction;
        if (!skin.validate(vertices, bones, operation_failure)) {
            return false;
        }

        deformation_factors = std::move(factor_source);
        operation_output = std::move(skin);
        return true;
    }
    bool rigid_skin(ByteSpan h,
        const IndexEvidenceLayout &layout,
        ByteSpan rows,
        std::size_t bones,
        std::optional<asset::SkinWeights> &operation_output,
        diagnostics::Failure &operation_failure) {
        QCODEX_MEASURE_SCOPE(Model::SkinDecode);
        if (h.size() < layout.surface_size || !bones || bones > 65536) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.rigid_skin_surface_or_bone_range_is_invalid")};
            return false;
        }
        std::uint16_t flags;
        if (!u16(h, layout.flags, flags, operation_failure)) {
            return false;
        }
        std::uint16_t vertices;
        if (!u16(h, layout.vertex_count, vertices, operation_failure)) {
            return false;
        }
        ByteSpan rigid_count;
        if (!range(h, layout.rigid_count, 1, rigid_count, operation_failure)) {
            return false;
        }
        const auto count = std::size_t(rigid_count.front());
        if ((flags & 2) || !count) {
            operation_output = std::optional<asset::SkinWeights>{};
            return true;
        }
        // 08562E2A 按 bit1 选择刚性组分支。0x0800、0x0801 的 +0x90 组仍为 16 字节。
        constexpr std::array<std::uint16_t, 15> supported = {
            0, 1, 8, 0x09, 0x20, 0x21, 0x28, 0x29, 0x40, 0x41, 0x60, 0x61, 0x88, 0x0800, 0x0801};
        if (std::ranges::find(supported, flags) == supported.end() || !layout.rigid.size ||
            rows.size() / count != layout.rigid.size || rows.size() % count || !vertices) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.rigid_skin_flags_or_record_count_are_unsupported")};
            return false;
        }
        asset::SkinWeights skin;
        std::size_t vertex = 0, face = 0, table = 0;
        for (std::size_t n = 0; n < count; ++n) {
            const auto row = rows.subspan(n * layout.rigid.size, layout.rigid.size);
            std::uint16_t bone;
            if (!u16(row, layout.rigid.joint, bone, operation_failure)) {
                return false;
            }
            std::uint16_t base;
            if (!u16(row, layout.rigid.vertex_start, base, operation_failure)) {
                return false;
            }
            std::uint16_t length;
            if (!u16(row, layout.rigid.vertex_count, length, operation_failure)) {
                return false;
            }
            std::uint16_t reserved;
            if (!u16(row, layout.rigid.reserved, reserved, operation_failure)) {
                return false;
            }
            std::uint16_t face_base;
            if (!u16(row, layout.rigid.triangle_start, face_base, operation_failure)) {
                return false;
            }
            std::uint16_t table_base;
            if (!u16(row, layout.rigid.meshlet_start, table_base, operation_failure)) {
                return false;
            }
            if (reserved || bone >= bones || !length || base != vertex || face_base != face || table_base != table) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.geometry.rigid_skin_record_or_run_chain_differs")};
                return false;
            }
            vertex += length;
            std::uint16_t read_1;
            if (!u16(row, layout.rigid.triangle_count, read_1, operation_failure)) {
                return false;
            }
            face += read_1;
            std::uint16_t read_2;
            if (!u16(row, layout.rigid.meshlet_count, read_2, operation_failure)) {
                return false;
            }
            table += read_2;
            if (vertex > vertices) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.geometry.rigid_vertex_run_exceeds_surface")};
                return false;
            }
            for (std::size_t i = 0; i < length; ++i) {
                std::array<std::uint16_t, 8> joints;
                joints.fill(bone);
                skin.joints.push_back(joints);
                skin.weights.push_back({1, 0, 0, 0, 0, 0, 0, 0});
            }
        }
        std::uint16_t declared_faces;
        if (!u16(h, layout.triangle_count, declared_faces, operation_failure)) {
            return false;
        }
        std::uint16_t declared_tables;
        if (!u16(h, layout.meshlet_count, declared_tables, operation_failure)) {
            return false;
        }
        if (vertex != vertices || face != declared_faces || table != declared_tables) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.rigid_runs_do_not_cover_source_surface")};
            return false;
        }
        if (!skin.validate(vertices, bones, operation_failure)) {
            return false;
        }

        operation_output = std::move(skin);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::geometry

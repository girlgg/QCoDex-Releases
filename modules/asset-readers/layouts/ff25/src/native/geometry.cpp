#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
// Geometry and skin encoding ported from frozen native/geometry/reader.rs.
#include "geometry.hpp"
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
        std::uint32_t bits(ByteSpan b, std::size_t at, std::size_t count) {
            std::uint32_t result = 0;
            for (std::size_t i = 0; i < count; ++i) {
                result |= std::uint32_t((b[(at + i) / 8] >> ((at + i) % 8)) & 1) << i;
            }
            return result;
        }
        bool flags43(ByteSpan h, ByteSpan buffer, diagnostics::Failure &operation_failure) {
            std::uint16_t read_1;
            if (!u16(h, 2, read_1, operation_failure)) {
                return false;
            }
            const auto vertices = std::size_t(read_1);
            float scale;
            if (!f32(h, 0x3c, scale, operation_failure)) {
                return false;
            }
            std::uint32_t declared_vertices;
            if (!u32(h, 0x14, declared_vertices, operation_failure)) {
                return false;
            }
            std::uint16_t single_influence;
            if (!u16(h, 0x24, single_influence, operation_failure)) {
                return false;
            }
            std::uint32_t weight_bytes;
            if (!u32(h, 0x34, weight_bytes, operation_failure)) {
                return false;
            }
            if (!vertices || declared_vertices != vertices || h[0xc] || single_influence != vertices ||
                weight_bytes != vertices * 4 || !std::isfinite(scale) || scale <= 0) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.geometry.0x43_surface_has_no_proven_positive_scale_single_influence_layout")};
                return false;
            }
            for (std::size_t n = 1; n < 8; ++n) {
                std::uint16_t read_2;
                if (!u16(h, 0x24 + n * 2, read_2, operation_failure)) {
                    return false;
                }
                if (read_2) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.geometry.0x43_surface_has_multiple_influences")};
                    return false;
                }
            }
            std::uint32_t read_3;
            if (!u32(h, 0x78, read_3, operation_failure)) {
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
            if (!u32(h, 0x40, read_5, operation_failure)) {
                return false;
            }
            const auto position = std::size_t(read_5);
            std::uint32_t read_6;
            if (!u32(h, 0x4c, read_6, operation_failure)) {
                return false;
            }
            const auto lookup = std::size_t(read_6);
            if (lookup > position) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.geometry.0x43_lookup_range_is_invalid")};
                return false;
            }
            std::uint32_t read_7;
            if (!u32(h, 0x44, read_7, operation_failure)) {
                return false;
            }
            std::uint32_t read_8;
            if (!u32(h, 0x48, read_8, operation_failure)) {
                return false;
            }
            std::uint32_t read_9;
            if (!u32(h, 0x50, read_9, operation_failure)) {
                return false;
            }
            std::uint16_t read_10;
            if (!u16(h, 6, read_10, operation_failure)) {
                return false;
            }
            std::uint32_t read_11;
            if (!u32(h, 0x54, read_11, operation_failure)) {
                return false;
            }
            std::uint32_t read_12;
            if (!u32(h, 8, read_12, operation_failure)) {
                return false;
            }
            std::uint32_t read_13;
            if (!u32(h, 0x5c, read_13, operation_failure)) {
                return false;
            }
            std::uint32_t read_14;
            if (!u32(h, 0x60, read_14, operation_failure)) {
                return false;
            }
            std::uint32_t read_15;
            if (!u32(h, 0x64, read_15, operation_failure)) {
                return false;
            }
            const std::array<std::pair<std::size_t, std::size_t>, 9> channels = {{{position, vertices * 8},
                {read_7, vertices * 4},
                {read_8, vertices * 4},
                {lookup, position - lookup},
                {read_9, std::size_t(read_10) * 32},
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
    bool decode_surface(ByteSpan h,
        ByteSpan buffer,
        std::uint32_t surface,
        std::uint32_t material,
        asset::MeshData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Model::SurfaceDecode);
        if (h.size() != 240) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.native_xsurface_header_length_differs")};
            return false;
        }
        std::uint16_t read_1;
        if (!u16(h, 2, read_1, operation_failure)) {
            return false;
        }
        const auto vertices = std::size_t(read_1);
        std::uint16_t read_2;
        if (!u16(h, 4, read_2, operation_failure)) {
            return false;
        }
        const auto faces = std::size_t(read_2);
        std::uint16_t read_3;
        if (!u16(h, 6, read_3, operation_failure)) {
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
            if (!u32(h, 0x40 + n * 4, read_4, operation_failure)) {
                return false;
            }
            offsets[n] = read_4;
        }
        std::uint32_t read_5;
        if (!u32(h, 8, read_5, operation_failure)) {
            return false;
        }
        const auto bitstream = std::size_t(read_5);
        for (const auto [at, size] : std::array<std::pair<std::size_t, std::size_t>, 5>{{{offsets[0], vertices * 8},
                 {offsets[1], vertices * 4},
                 {offsets[2], vertices * 4},
                 {offsets[4], tables * 32},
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
        if (!u16(h, 0, read_6, operation_failure)) {
            return false;
        }
        const bool foliage = read_6 == 0x43;
        std::array<double, 3> center, extent, minimum, maximum;
        double max_extent = 0;
        for (std::size_t a = 0; a < 3; ++a) {
            float read_7;
            if (!f32(h, 0xc0 + a * 4, read_7, operation_failure)) {
                return false;
            }
            center[a] = read_7;
            float read_8;
            if (!f32(h, 0xcc + a * 4, read_8, operation_failure)) {
                return false;
            }
            extent[a] = read_8;
            if (!std::isfinite(center[a]) || !std::isfinite(extent[a]) || extent[a] < 0) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.geometry.surface_bounds_are_invalid")};
                return false;
            }
            max_extent = (std::max)(max_extent, extent[a]);
            minimum[a] = INFINITY;
            maximum[a] = -INFINITY;
        }
        float read_9;
        if (!f32(h, 0x3c, read_9, operation_failure)) {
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
        mesh.uvs.emplace().reserve(vertices);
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
                mesh.uvs->push_back({half(read_10), half(read_11)});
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
            const auto tolerance = 1e-3 * max_extent + 4 * (2 * max_extent / 2097151.0) +
                8 * double(std::numeric_limits<float>::epsilon()) * (std::abs(center[a]) + std::abs(extent[a]));
            if (foliage
                    ? (minimum[a] < center[a] - extent[a] - tolerance || maximum[a] > center[a] + extent[a] + tolerance)
                    : (std::abs(minimum[a] - (center[a] - extent[a])) > tolerance ||
                          std::abs(maximum[a] - (center[a] + extent[a])) > tolerance)) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.geometry.decoded_positions_differ_from_source_bounds")};
                return false;
            }
        }
        {
            QCODEX_MEASURE_SCOPE(Model::IndexDecode);
            mesh.triangles.reserve(faces);
            std::size_t expected_lookup = 0;
            std::vector<bool> used(vertices, false);
            for (std::size_t table = 0; table < tables; ++table) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto record = offsets[4] + table * 32;
                std::uint32_t fw;
                if (!u32(buffer, record + 16, fw, operation_failure)) {
                    return false;
                }
                std::uint32_t lw;
                if (!u32(buffer, record + 20, lw, operation_failure)) {
                    return false;
                }
                const auto count = std::size_t((fw >> 24) + 1);
                const auto lookup_count = std::size_t((lw >> 24) + 1);
                if ((fw & 0xffffff) != mesh.triangles.size() || (lw & 0xffffff) != expected_lookup ||
                    count > faces - mesh.triangles.size()) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.geometry.index_tables_are_not_contiguous_or_exceed_face_count")};
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan lookup;
                if (!range(buffer, offsets[3] + expected_lookup * 2, lookup_count * 2, lookup, operation_failure)) {
                    return false;
                }
                expected_lookup += lookup_count;
                const auto width = std::size_t(std::bit_width(lookup_count - 1));
                std::uint32_t read_13;
                if (!u32(buffer, record + 28, read_13, operation_failure)) {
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
                if (!u32(buffer, record + 24, read_14, operation_failure)) {
                    return false;
                }
                const auto start = std::size_t(read_14);
                const bool last = table + 1 == tables;
                auto end = bitstream;
                if (!last) {
                    std::uint32_t next;
                    if (!u32(buffer, record + 56, next, operation_failure)) {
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
                if (!range(buffer, offsets[5] + start, required, packed, operation_failure)) {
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
                    mesh.triangles.push_back({triangle[0], triangle[2], triangle[1]});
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
            if (expected_lookup * 2 > offsets[0] - offsets[3] || mesh.triangles.size() != faces ||
                std::ranges::find(used, false) != used.end()) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.geometry.decoded_topology_does_not_cover_the_source_surface")};
                return false;
            }
        }
        if (!mesh.validate(operation_failure)) {
            return false;
        }

        operation_output = std::move(mesh);
        return true;
    }
    bool skin_deformation_restriction(ByteSpan h,
        std::optional<asset::DeformationRestriction> &operation_output,
        diagnostics::Failure &operation_failure) {
        if (h.size() != 240) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.complex_skin_surface_header_is_invalid")};
            return false;
        }
        std::uint16_t flags;
        if (!u16(h, 0, flags, operation_failure)) {
            return false;
        }
        if (flags == 0x1403) {
            operation_output = asset::DeformationRestriction{"unsupported_deformation",
                qcodex::localization::message("message.geometry.ff25_factor_frame_reference_only")};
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
        ByteSpan buffer,
        std::size_t bones,
        std::optional<std::vector<std::uint16_t>> &auxiliary,
        std::optional<serialization::Binary> &deformation_factors,
        std::optional<asset::SkinWeights> &operation_output,
        diagnostics::Failure &operation_failure) {
        QCODEX_MEASURE_SCOPE(Model::SkinDecode);
        if (h.size() != 240 || !bones || bones > 65536) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.complex_skin_surface_or_bone_range_is_invalid")};
            return false;
        }
        std::uint16_t flags;
        if (!u16(h, 0, flags, operation_failure)) {
            return false;
        }
        std::uint16_t vertices;
        if (!u16(h, 2, vertices, operation_failure)) {
            return false;
        }
        std::array<std::size_t, 8> counts;
        std::size_t total = 0, records = 0;
        for (std::size_t n = 0; n < 8; ++n) {
            std::uint16_t read_1;
            if (!u16(h, 0x24 + n * 2, read_1, operation_failure)) {
                return false;
            }
            counts[n] = read_1;
            total += counts[n];
            records += counts[n] * (n + 1);
        }
        std::uint32_t read_2;
        if (!u32(h, 0x34, read_2, operation_failure)) {
            return false;
        }
        const auto declared = std::size_t(read_2);
        if (flags == 0x43) {
            if (!flags43(h, buffer, operation_failure)) {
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
        const bool single = (flags == 0x22 || flags == 0x42 || flags == 0x43) && counts[0] == vertices &&
            std::ranges::all_of(std::span(counts).subspan(1), [](auto v) {
            return v == 0;
        });
        // 0x0443、0x0802 与 0x0c02 保留原生八桶布局和 +0x78 权重流。
        constexpr std::array<std::uint16_t, 12> supported = {
            0x2, 0x3, 0x12, 0x402, 0x403, 0x422, 0x442, 0x443, 0x462, 0x502, 0x0802, 0x0c02};
        if (std::ranges::find(supported, flags) == supported.end() && !single && flags != 0x1403) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.complex_skin_flags_are_outside_the_supported_set") +
                    std::format(" (flags=0x{:04x})", flags)};
            return false;
        }
        if (h[0xc] || total > vertices || records * 4 != declared) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.complex_skin_bucket_counts_or_byte_length_differ")};
            return false;
        }
        std::optional<serialization::Binary> factor_source;
        if (flags == 0x1403) {
            // 原 8586F00 / deform-factors 核保持 +0x78 八桶权重；+0x7c 是每个次级骨骼的 half2 因子。
            // 只保留并核验来源，不执行依赖原运行期骨骼调色板的切线/法线修正。
            std::uint32_t factor_size, factor_offset;
            if (!u32(h, 0x38, factor_size, operation_failure) || !u32(h, 0x7c, factor_offset, operation_failure)) {
                return false;
            }
            if (factor_size != (records - total) * 4) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.geometry.complex_skin_factor_byte_length_differs")};
                return false;
            }
            ByteSpan factor_bytes;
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
        if (!u32(h, 0x78, read_3, operation_failure)) {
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
        if (!skin_deformation_restriction(h, restriction, operation_failure)) {
            return false;
        }
        // 原生普通消费器 0835D4E0 与 compute key 4a617f67b5e00aaf 已核验：
        // 主记录 high16 / 65535 是混合系数；次记录 high16 / 65536 才是骨骼权重。
        // 独立预览明确选择已核验的 weight-blend 策略，不冒充游戏运行期开关状态。
        const bool weight_blend = (flags & 0x400) && !restriction;
        const bool restricted = restriction.has_value();
        if (weight_blend) {
            auto &blend = skin.weight_blend.emplace();
            blend.blend.reserve(vertices);
            blend.frames.reserve(vertices);
            std::uint32_t frame_offset;
            if (!u32(h, 0x48, frame_offset, operation_failure)) {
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
        std::size_t cursor = 0, vertex = 0;
        for (std::size_t bucket = 0; bucket < 8; ++bucket) {
            const auto count = counts[bucket];
            const auto influences = bucket + 1;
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
                }
            }
            for (std::size_t n = 0; n < count; ++n) {
                if (restricted || weight_blend) {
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
        if (cursor != bytes.size() || vertex != vertices) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.complex_weights_do_not_cover_all_vertices")};
            return false;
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
        ByteSpan rows,
        std::size_t bones,
        std::optional<asset::SkinWeights> &operation_output,
        diagnostics::Failure &operation_failure) {
        QCODEX_MEASURE_SCOPE(Model::SkinDecode);
        if (h.size() != 240 || !bones || bones > 65536) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.rigid_skin_surface_or_bone_range_is_invalid")};
            return false;
        }
        std::uint16_t flags;
        if (!u16(h, 0, flags, operation_failure)) {
            return false;
        }
        std::uint16_t vertices;
        if (!u16(h, 2, vertices, operation_failure)) {
            return false;
        }
        const auto count = std::size_t(h[0xc]);
        if ((flags & 2) || !count) {
            operation_output = std::optional<asset::SkinWeights>{};
            return true;
        }
        // 08562E2A 按 bit1 选择刚性组分支。0x0800、0x0801 的 +0x90 组仍为 16 字节。
        constexpr std::array<std::uint16_t, 15> supported = {
            0, 1, 8, 0x09, 0x20, 0x21, 0x28, 0x29, 0x40, 0x41, 0x60, 0x61, 0x88, 0x0800, 0x0801};
        if (std::ranges::find(supported, flags) == supported.end() || rows.size() != count * 16 || !vertices) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.geometry.rigid_skin_flags_or_record_count_are_unsupported")};
            return false;
        }
        asset::SkinWeights skin;
        std::size_t vertex = 0, face = 0, table = 0;
        for (std::size_t n = 0; n < count; ++n) {
            const auto at = n * 16;
            std::uint16_t bone;
            if (!u16(rows, at, bone, operation_failure)) {
                return false;
            }
            std::uint16_t base;
            if (!u16(rows, at + 4, base, operation_failure)) {
                return false;
            }
            std::uint16_t length;
            if (!u16(rows, at + 6, length, operation_failure)) {
                return false;
            }
            std::uint16_t reserved;
            if (!u16(rows, at + 2, reserved, operation_failure)) {
                return false;
            }
            std::uint16_t face_base;
            if (!u16(rows, at + 8, face_base, operation_failure)) {
                return false;
            }
            std::uint16_t table_base;
            if (!u16(rows, at + 12, table_base, operation_failure)) {
                return false;
            }
            if (reserved || bone >= bones || !length || base != vertex || face_base != face || table_base != table) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.geometry.rigid_skin_record_or_run_chain_differs")};
                return false;
            }
            vertex += length;
            std::uint16_t read_1;
            if (!u16(rows, at + 10, read_1, operation_failure)) {
                return false;
            }
            face += read_1;
            std::uint16_t read_2;
            if (!u16(rows, at + 14, read_2, operation_failure)) {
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
        if (!u16(h, 4, declared_faces, operation_failure)) {
            return false;
        }
        std::uint16_t declared_tables;
        if (!u16(h, 6, declared_tables, operation_failure)) {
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

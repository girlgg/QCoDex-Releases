#include "geometry.hpp"
#include "model_record.hpp"
#include <qcodex/diagnostics/cancellation.hpp>

namespace qcodex::asset_readers::ff25::native::geometry {
    bool decode_subdivision(ByteSpan header,
        const ModelLayouts &layouts,
        ByteSpan buffer,
        ByteSpan child,
        const std::array<ByteSpan, 4> &streams,
        asset::SurfaceSubdivision &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto &surface = layouts.surface;
        const auto &subdivision = layouts.subdivision;
        const auto meshlet = index_layout(layouts).meshlet;
        const auto invalid = [&] {
            failure = {
                "invalid_content", "FF25 subdivision counts or channel ranges do not match the selected surface"};
            return false;
        };
        std::uint16_t base_vertices, base_triangles, base_tables;
        std::uint32_t bitstream, expanded_vertices, expanded_triangles, expanded_tables;
        std::array<std::uint32_t, 6> offsets;
        std::array<std::uint32_t, 17> fields;
        asset::SurfaceSubdivision result;
        if (!u16(header, surface.at("vertex_count"), base_vertices, failure) ||
            !u16(header, surface.at("triangle_count"), base_triangles, failure) ||
            !u16(header, surface.at("meshlet_count"), base_tables, failure) ||
            !u32(header, surface.at("index_byte_count"), bitstream, failure) ||
            !u32(header, surface.at("expanded_vertex_count"), expanded_vertices, failure) ||
            !u32(header, surface.at("expanded_triangle_count"), expanded_triangles, failure) ||
            !u32(header, surface.at("expanded_meshlet_count"), expanded_tables, failure) ||
            !f32(header, surface.at("position_scale"), result.position_radius, failure)) {
            return false;
        }
        for (std::size_t n = 0; n < offsets.size(); ++n) {
            if (!u32(header, surface.at(surface_buffer_offsets[n]), offsets[n], failure)) {
                return false;
            }
        }
        constexpr std::string_view names[] = {"additional_vertex_count",
            "base_vertex_count",
            "additional_triangle_count",
            "base_triangle_count",
            "additional_cluster_count",
            "base_cluster_count",
            "face_count",
            "quad_count",
            "face_points_bytes",
            "edge_count",
            "edge_partition_1_end",
            "edge_partition_2_end",
            "vertex_count",
            "fixed_vertex_record_count",
            "vertex_points_bytes",
            "normal_count",
            "normals_bytes"};
        for (std::size_t n = 0; n < fields.size(); ++n) {
            if (!u32(child, subdivision.at(names[n]), fields[n], failure)) {
                return false;
            }
        }
        const auto [vertices,
            previous_vertices,
            triangles,
            previous_triangles,
            tables,
            previous_tables,
            faces,
            quads,
            face_bytes,
            edges,
            first_edge_partition,
            smooth_edges,
            points,
            fixed_points,
            point_bytes,
            normals,
            normal_bytes] = fields;
        if (!vertices || vertices > 65535 || !triangles || !tables || !std::isfinite(result.position_radius) ||
            result.position_radius <= 0 || previous_vertices != base_vertices || previous_triangles != base_triangles ||
            previous_tables != base_tables || std::uint64_t(base_vertices) + vertices != expanded_vertices ||
            std::uint64_t(base_triangles) + triangles != expanded_triangles ||
            std::uint64_t(base_tables) + tables != expanded_tables || normals != vertices || points != base_vertices ||
            std::uint64_t(faces) + edges + points != vertices || quads > faces || fixed_points > points ||
            first_edge_partition > smooth_edges || smooth_edges > edges || offsets[3] > offsets[0] ||
            std::uint64_t(offsets[0]) + std::uint64_t(expanded_vertices) * 8 != offsets[1] ||
            std::uint64_t(offsets[1]) + std::uint64_t(expanded_vertices) * 4 != offsets[2] ||
            std::uint64_t(offsets[2]) + std::uint64_t(expanded_vertices) * 4 != offsets[4] ||
            std::uint64_t(offsets[4]) + std::uint64_t(expanded_tables) * meshlet.size != offsets[5] ||
            streams[0].size() != layouts.subdivision_inputs[0].bytes(face_bytes) ||
            streams[1].size() != layouts.subdivision_inputs[1].bytes(edges) ||
            streams[2].size() != layouts.subdivision_inputs[2].bytes(point_bytes) ||
            streams[3].size() != layouts.subdivision_inputs[3].bytes(normal_bytes)) {
            return invalid();
        }
        if (!decode_meshlet_triangles(buffer,
                meshlet,
                offsets[3],
                offsets[0],
                offsets[4],
                offsets[5],
                bitstream,
                base_tables,
                expanded_tables,
                base_triangles,
                triangles,
                vertices,
                result.triangles,
                failure,
                stop)) {
            return false;
        }
        result.face_point_count = faces;
        result.positions.reserve(vertices);
        result.normals.reserve(vertices);
        result.tangents.reserve(vertices);
        result.uvs.reserve(vertices);
        result.points.reserve(vertices + 1);
        constexpr double position_steps = 2097151.0;
        const auto point_begin = [&] {
            result.points.push_back({static_cast<std::uint32_t>(result.position_weights.size()),
                static_cast<std::uint32_t>(result.tangent_sources.size()),
                static_cast<std::uint32_t>(result.normal_pairs.size())});
        };
        for (std::uint32_t n = 0; n < vertices; ++n) {
            if ((n & 1023u) == 0 && stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto vertex = base_vertices + n;
            std::uint64_t position;
            std::uint32_t frame, ring;
            std::uint16_t u, v;
            if (!u64(buffer, offsets[0] + vertex * 8, position, failure) ||
                !u16(buffer, offsets[1] + vertex * 4, u, failure) ||
                !u16(buffer, offsets[1] + vertex * 4 + 2, v, failure) ||
                !u32(buffer, offsets[2] + vertex * 4, frame, failure) || !u32(streams[3], n * 4, ring, failure)) {
                return false;
            }
            asset::Vec3 p;
            for (std::size_t axis = 0; axis < 3; ++axis) {
                const auto unit = static_cast<double>((position >> (axis * 21)) & 0x1fffff);
                p[axis] = static_cast<float>((unit * (2.0 / position_steps) - 1.0) * result.position_radius);
            }
            const auto [normal, tangent] = qtangent(frame);
            result.positions.push_back(p);
            result.normals.push_back(normal);
            result.tangents.push_back(tangent);
            result.uvs.push_back({half(u), half(v)});
            point_begin();
            const auto ring_count = (std::min)(ring >> 24, 64u);
            const auto ring_offset = ring & 0xffffff;
            for (std::uint32_t i = 0; i < ring_count; ++i) {
                std::uint16_t low, high;
                if (!u16(streams[3], ring_offset + i * 4, low, failure) ||
                    !u16(streams[3], ring_offset + i * 4 + 2, high, failure)) {
                    return false;
                }
                result.normal_pairs.push_back({low, high});
            }
            if (n < faces) {
                std::uint32_t count = 4;
                std::size_t offset = n * 8;
                if (n >= quads) {
                    std::uint32_t word_offset;
                    if (!u32(streams[0], offset, word_offset, failure) ||
                        !u32(streams[0], offset + 4, count, failure)) {
                        return false;
                    }
                    count = (std::min)(count, 64u);
                    offset = std::size_t(word_offset) * 4;
                }
                for (std::uint32_t i = 0; i < count; ++i) {
                    std::uint32_t source;
                    if (n < quads) {
                        std::uint16_t index;
                        if (!u16(streams[0], offset + i * 2, index, failure)) {
                            return false;
                        }
                        source = index;
                    } else if (!u32(streams[0], offset + i * 4, source, failure)) {
                        return false;
                    }
                    result.position_weights.push_back({source, 1.0f / static_cast<float>(count)});
                    result.tangent_sources.push_back(source);
                }
            } else if (n < faces + edges) {
                const auto edge = n - faces;
                std::array<std::uint16_t, 4> indices;
                for (std::size_t i = 0; i < indices.size(); ++i) {
                    if (!u16(streams[1], edge * 8 + i * 2, indices[i], failure)) {
                        return false;
                    }
                }
                const bool smooth = edge < smooth_edges;
                const auto weight = smooth ? 0.25f : 0.5f;
                result.position_weights.insert(
                    result.position_weights.end(), {{indices[0], weight}, {indices[1], weight}});
                result.tangent_sources.insert(result.tangent_sources.end(), {indices[0], indices[1]});
                if (smooth) {
                    result.position_weights.insert(result.position_weights.end(),
                        {{base_vertices + std::uint32_t(indices[2]), weight},
                            {base_vertices + std::uint32_t(indices[3]), weight}});
                }
            } else {
                const auto index = n - faces - edges;
                const auto fixed = index < fixed_points;
                const auto offset = fixed ? index * 20 : fixed_points * 20 + (index - fixed_points) * 8;
                std::uint32_t word;
                if (!u32(streams[2], offset, word, failure)) {
                    return false;
                }
                const auto source = word >> 16;
                result.tangent_sources.push_back(source);
                if (word & 3u) {
                    result.position_weights.push_back({source, 1.0f});
                    continue;
                }
                const auto count = (std::min)((word >> 8) & 255u, 64u);
                if (count < 2 || (fixed && count > 4)) {
                    return invalid();
                }
                auto pair_offset = offset + 4;
                if (!fixed && !u32(streams[2], offset + 4, pair_offset, failure)) {
                    return false;
                }
                const auto inverse = 1.0f / static_cast<float>(count);
                result.position_weights.push_back({source, static_cast<float>(count - 2) * inverse});
                for (std::uint32_t i = 0; i < count; ++i) {
                    std::uint16_t neighbor_vertex, neighbor_face;
                    if (!u16(streams[2], pair_offset + i * 4, neighbor_vertex, failure) ||
                        !u16(streams[2], pair_offset + i * 4 + 2, neighbor_face, failure)) {
                        return false;
                    }
                    result.position_weights.insert(result.position_weights.end(),
                        {{neighbor_vertex, inverse * inverse},
                            {base_vertices + std::uint32_t(neighbor_face), inverse * inverse}});
                }
            }
        }
        point_begin();
        if (!result.validate(base_vertices, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
}

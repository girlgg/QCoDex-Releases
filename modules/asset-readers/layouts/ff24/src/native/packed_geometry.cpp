#include <qcodex/asset_readers/model/encoding.hpp>
#include "packed_geometry.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <glaze/cbor/read.hpp>
#include <bit>
#include <format>
#include <limits>
#include <cmath>
namespace qcodex::asset_readers::ff24::native {

    bool world_file_pose(ByteSpan row,
        const WorldPlacementLayout &layout,
        asset::SceneTransform &operation_output,
        diagnostics::Failure &operation_failure) {
        using model_geometry::u16;
        float q[4];
        float norm = 0;
        for (std::size_t n = 0; n < 4; ++n) {
            std::uint16_t read_1;
            if (!u16(row, layout.quaternion + n * 2, read_1, operation_failure)) {
                return false;
            }
            q[n] = std::clamp(float(read_1) * (2.f / 65535.f) - 1.f, -1.f, 1.f);
            norm += q[n] * q[n];
        }
        if (!std::isfinite(norm) || norm < 1e-12f) {
            operation_failure = diagnostics::Failure{"invalid_content", "World instance quaternion is invalid"};
            return false;
        }
        for (auto &v : q) {
            v /= std::sqrt(norm);
        }
        const auto [x, y, z, w] = std::array{q[0], q[1], q[2], q[3]};
        std::uint16_t read_2;
        if (!u16(row, layout.scale, read_2, operation_failure)) {
            return false;
        }
        const auto scale = half_float(read_2);
        if (!std::isfinite(scale) || scale <= 0) {
            operation_failure = diagnostics::Failure{"invalid_content", "World instance scale is invalid"};
            return false;
        }
        asset::SceneTransform m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        m[0] = (1 - 2 * (y * y + z * z)) * scale;
        m[1] = 2 * (x * y + w * z) * scale;
        m[2] = 2 * (x * z - w * y) * scale;
        m[4] = 2 * (x * y - w * z) * scale;
        m[5] = (1 - 2 * (x * x + z * z)) * scale;
        m[6] = 2 * (y * z + w * x) * scale;
        m[8] = 2 * (x * z + w * y) * scale;
        m[9] = 2 * (y * z - w * x) * scale;
        m[10] = (1 - 2 * (x * x + y * y)) * scale;
        for (std::size_t n = 0; n < 3; ++n) {
            std::uint32_t read_3;
            if (!u32(row, layout.position + n * 4, read_3, operation_failure)) {
                return false;
            }
            m[12 + n] = float(std::bit_cast<std::int32_t>(read_3)) * (1.f / float(layout.position_divisor));
        }
        operation_output = std::move(m);
        return true;
    }

    bool read_world_placement(
        const asset::ProviderPayload &payload, WorldPlacementSnapshot &placement, WorldPlacementLayout &layout) {
        constexpr glz::opts options{.format = glz::CBOR, .error_on_unknown_keys = true, .error_on_missing_keys = true};
        if (payload.provider_id != "native" || payload.format != "ff24.placement") {
            return false;
        }
        WorldPlacementSnapshot source;
        WorldPlacementLayout coordinates;
        if (payload.version == 1) {
            const auto error = glz::read<options>(source, payload.bytes);
            if (error || error.count != payload.bytes.size()) {
                return false;
            }
        } else if (payload.version == 2) {
            WorldPlacementSnapshotV2 value;
            const auto error = glz::read<options>(value, payload.bytes);
            if (error || error.count != payload.bytes.size()) {
                return false;
            }
            source = std::move(value.original);
            coordinates = value.layout;
        } else {
            return false;
        }
        const auto contains = [](std::size_t extent, std::size_t field, std::size_t width) {
            return field <= extent && width <= extent - field;
        };
        if (coordinates.collection_size != source.collection.size() || coordinates.pose_size != source.pose.size() ||
            !coordinates.position_divisor || !contains(coordinates.collection_size, coordinates.first_instance, 4) ||
            !contains(coordinates.collection_size, coordinates.instance_count, 4) ||
            !contains(coordinates.collection_size, coordinates.model_index, 2) ||
            !contains(coordinates.pose_size, coordinates.position, 12) ||
            !contains(coordinates.pose_size, coordinates.quaternion, 8) ||
            !contains(coordinates.pose_size, coordinates.scale, 2)) {
            return false;
        }
        placement = std::move(source);
        layout = coordinates;
        return true;
    }
    bool read_world_mesh_snapshot(
        const asset::ProviderPayload &payload, WorldMeshSnapshot &snapshot, WorldMeshLayout &layout) {
        if (payload.provider_id != "native" || payload.format != "ff24.world_mesh") {
            return false;
        }
        constexpr glz::opts options{.format = glz::CBOR, .error_on_unknown_keys = false, .error_on_missing_keys = true};
        WorldMeshSnapshot source;
        WorldMeshLayout coordinates;
        if (payload.version == 1) {
            const auto error = glz::read<options>(source, payload.bytes);
            if (error || error.count != payload.bytes.size()) {
                return false;
            }
        } else if (payload.version == 2) {
            WorldMeshSnapshotV2 value;
            const auto error = glz::read<options>(value, payload.bytes);
            if (error || error.count != payload.bytes.size()) {
                return false;
            }
            source = std::move(value.original);
            coordinates = value.layout;
        } else {
            return false;
        }
        const auto contains = [](std::size_t extent, std::size_t field, std::size_t width) {
            return field <= extent && width <= extent - field;
        };
        if (coordinates.surface_size != source.surface.size() || coordinates.draw_size != source.ugb.size() ||
            !contains(coordinates.surface_size, coordinates.surface_vertices, 2)) {
            return false;
        }
        for (const auto field : {coordinates.stream_source,
                 coordinates.layer_count,
                 coordinates.draw_vertices,
                 coordinates.colour,
                 coordinates.normal1,
                 coordinates.normal2}) {
            if (!contains(coordinates.draw_size, field, 4)) {
                return false;
            }
        }
        snapshot = std::move(source);
        layout = coordinates;
        return true;
    }

    float half_float(std::uint16_t bits) {
        return model::half_float(bits);
    }
    std::pair<asset::Vec3, asset::Vec4> packed_tangent(std::uint32_t packed) {
        const float scale10 = std::bit_cast<float>(0x3ab53240u), scale9 = std::bit_cast<float>(0x3b355fa3u),
                    bias = std::bit_cast<float>(0xbf3504f3u);
        const float a = float(packed & 1023) * scale10 + bias, b = float((packed >> 10) & 1023) * scale10 + bias,
                    c = float((packed >> 20) & 511) * scale9 + bias;
        const float d = std::sqrt(1.f - std::clamp(a * a + b * b + c * c, 0.f, 1.f));
        asset::Vec4 q;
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
        const auto [x, y, z, w] = q;
        return {{2.f * (z * x + w * y), 2.f * (y * z - x * w), (1.f - 2.f * x * x) - 2.f * y * y},
            {(1.f - 2.f * y * y) - 2.f * z * z,
                2.f * (x * y + w * z),
                2.f * (x * z - w * y),
                packed & 0x20000000 ? -1.f : 1.f}};
    }
    TriangleClusterLayout triangle_cluster_layout(
        const iw_fastfile::RecordLayout &cluster, const iw_fastfile::RecordLayout &lookup) {
        return {cluster.size,
            cluster.at("first_lookup"),
            cluster.at("local_vertices"),
            cluster.at("faces"),
            cluster.at("packed_offset"),
            lookup.size,
            lookup.at("vertex")};
    }

    bool triangle_clusters(ByteSpan tables,
        ByteSpan lookup,
        ByteSpan packed,
        const TriangleClusterLayout &layout,
        std::size_t faces,
        std::size_t vertices,
        std::vector<std::array<std::uint32_t, 3>> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const TriangleClusterSplit *split) {
        using model_geometry::u16;
        std::vector<std::array<std::uint32_t, 3>> result;
        result.reserve(faces);
        std::size_t expected_lookup = 0;
        if (tables.size() % layout.cluster_stride || lookup.size() % layout.lookup_stride) {
            operation_failure = {"invalid_content",
                std::format(
                    "Native triangle table/lookup alignment is invalid: {} / {} bytes", tables.size(), lookup.size())};
            return false;
        }
        const auto lookup_entries = lookup.size() / layout.lookup_stride;
        for (std::size_t at = 0; at < tables.size(); at += layout.cluster_stride) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto cluster_index = at / layout.cluster_stride;
            if (split && cluster_index == split->base_clusters && result.size() != split->base_faces) {
                operation_failure = {
                    "invalid_content", "FF24 base cluster face count differs from the subdivision record"};
                return false;
            }
            const bool additional = split && cluster_index >= split->base_clusters;
            const auto vertex_base = additional ? split->base_vertices : 0;
            const auto vertex_limit = split && !additional ? split->base_vertices : vertices - vertex_base;

            std::uint32_t read_1;
            if (!u32(tables, at + layout.first_lookup, read_1, operation_failure)) {
                return false;
            }
            const auto start = std::size_t(read_1);
            const auto count = std::size_t(tables[at + layout.face_count]);
            const auto local = std::size_t(tables[at + layout.vertex_count]);
            if (!local || !count || start != expected_lookup || count > faces - result.size() ||
                start + local > lookup_entries) {
                operation_failure = {"invalid_content",
                    std::format(
                        "Native triangle cluster {} has local vertices {}, triangles {}, lookup start {} (expected {}), remaining faces {}, lookup entries {}",
                        cluster_index,
                        local,
                        count,
                        start,
                        expected_lookup,
                        faces - result.size(),
                        lookup_entries)};
                return false;
            }
            const auto width = static_cast<unsigned>(std::bit_width(std::uint32_t(local - 1)));
            std::uint32_t offset;
            if (!u32(tables, at + layout.packed_offset, offset, operation_failure)) {
                return false;
            }
            const auto length = (count * 3 * width + 7) / 8;
            if (offset > packed.size() || length > packed.size() - offset) {
                operation_failure = {"invalid_content",
                    std::format("Native triangle cluster {} packed range {}+{} exceeds {} bytes",
                        cluster_index,
                        offset,
                        length,
                        packed.size())};
                return false;
            }
            for (std::size_t face = 0; face < count; ++face) {
                std::array<std::uint32_t, 3> tri{};
                for (std::size_t lane = 0; lane < 3; ++lane) {
                    std::uint32_t index = 0;
                    const auto begin = (face * 3 + lane) * width;
                    for (unsigned bit = 0; bit < width; ++bit) {
                        index |= std::uint32_t((packed[offset + (begin + bit) / 8] >> ((begin + bit) % 8)) & 1) << bit;
                    }
                    if (index >= local) {
                        operation_failure = {"invalid_content",
                            std::format("Native triangle cluster {} face {} lane {} local index {} exceeds {} entries",
                                cluster_index,
                                face,
                                lane,
                                index,
                                local)};
                        return false;
                    }
                    std::uint16_t read_2;
                    if (!u16(lookup,
                            (start + index) * layout.lookup_stride + layout.lookup_vertex,
                            read_2,
                            operation_failure)) {
                        return false;
                    }
                    tri[lane] = read_2;
                    if (tri[lane] >= vertex_limit) {
                        operation_failure = {"invalid_content",
                            std::format(
                                "Native triangle cluster {} face {} lane {} vertex {} exceeds {} source vertices",
                                cluster_index,
                                face,
                                lane,
                                tri[lane],
                                vertex_limit)};
                        return false;
                    }
                    tri[lane] += static_cast<std::uint32_t>(vertex_base);
                }
                if (tri[0] == tri[1] || tri[0] == tri[2] || tri[1] == tri[2]) {
                    operation_failure = {"invalid_content",
                        std::format("Native triangle cluster {} face {} has repeated vertex indices [{}, {}, {}]",
                            cluster_index,
                            face,
                            tri[0],
                            tri[1],
                            tri[2])};
                    return false;
                }
                result.push_back({tri[0], tri[2], tri[1]});
            }
            expected_lookup += local;
        }
        if (result.size() != faces) {
            operation_failure = {"invalid_content",
                std::format("Native triangle clusters decoded {} of {} declared faces", result.size(), faces)};
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native

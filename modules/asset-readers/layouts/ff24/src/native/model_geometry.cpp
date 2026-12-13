#include <qcodex/measurement/scope.hpp>
#include <qcodex/serialization/cbor.hpp>
#include <qcodex/localization/message.hpp>
#include "model_geometry.hpp"
#include "model_record.hpp"
#include "blend_shapes.hpp"
#include "packed_geometry.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <format>
#include <limits>
namespace qcodex::asset_readers::ff24::native::model_geometry {
    namespace {

        SurfaceSnapshotLayout retain_layout(const model_record::Layouts &layouts) {
            const auto &surface = layouts.surface;
            const auto &rigid = layouts.rigid;
            SurfaceSnapshotLayout out{
                .surface_size = surface.size,
                .flags = surface.at("flags"),
                .vertices = surface.at("vertex_count"),
                .rigid_count = surface.count_at("rigid_groups"),
                .rigid_size = rigid.size,
                .rigid_joint = rigid.at("joint"),
                .rigid_vertices = rigid.at("vertex_count"),
                .color_offset = surface.at("color_offset"),
                .skin_bytes = surface.at("skin_byte_count"),
                .position_offset = surface.at("position_offset"),
                .frame_offset = surface.at("frame_offset"),
                .position_scale = surface.at("position_scale"),
                .blend_size = layouts.blend.size,
                .blend_count = layouts.blend.count_at("controls"),
                .blend_bytes = layouts.blend.at("byte_count"),
                .buffer_size = layouts.buffer.size,
                .buffer_bytes = layouts.buffer.count_at("inline_data"),
            };
            const auto offset = [&](std::string_view name) {
                return surface.at(name);
            };
            std::ranges::transform(model_record::skin_counts, out.skin_counts.begin(), offset);
            std::ranges::transform(model_record::bounds_center, out.bounds_center.begin(), offset);
            std::ranges::transform(model_record::bounds_extent, out.bounds_extent.begin(), offset);
            std::ranges::transform(model_record::extra_streams, out.extra_streams.begin(), offset);
            return out;
        }

        float half(std::uint16_t v) {
            return half_float(v);
        }
        std::pair<asset::Vec3, asset::Vec4> qtangent(std::uint32_t v) {
            return packed_tangent(v);
        }
        bool skin_records(ByteSpan h,
            const model_record::Layouts &layouts,
            ByteSpan b,
            ByteSpan rigid,
            std::optional<std::size_t> bones,
            ByteSpan &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            QCODEX_MEASURE_SCOPE(Model::SkinDecode);
            const auto &surface = layouts.surface;
            const auto &group = layouts.rigid;
            if (rigid.size() != std::size_t(h[surface.count_at("rigid_groups")]) * group.size ||
                (bones && (!*bones || *bones > 65536))) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.model-geometry.iw_ff24_native_skin_record_counts_differ")};
                return false;
            }
            const auto valid = [&](std::uint16_t joint) {
                return !bones || joint < *bones;
            };
            for (std::size_t at = 0; at < rigid.size(); at += group.size) {
                std::uint16_t read_1;
                if (!u16(rigid, at + group.at("joint"), read_1, operation_failure)) {
                    return false;
                }
                if (!valid(read_1)) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.model-geometry.iw_ff24_rigid_joint_exceeds_skeleton")};
                    return false;
                }
            }
            std::array<std::size_t, 8> counts{};
            std::size_t expected = 0, total = 0;
            for (std::size_t i = 0; i < 8; ++i) {
                std::uint16_t read_2;
                if (!u16(h, surface.at(model_record::skin_counts[i]), read_2, operation_failure)) {
                    return false;
                }
                counts[i] = read_2;
                total += counts[i];
                expected += counts[i] * (i + 1) * 4;
            }
            std::uint32_t declared;
            if (!u32(h, surface.at("skin_byte_count"), declared, operation_failure)) {
                return false;
            }
            std::uint32_t read_3;
            if (!u32(h, surface.at("vertex_count"), read_3, operation_failure)) {
                return false;
            }
            bool condition_read_4 = static_cast<bool>(total > read_3);
            if (!condition_read_4) {
                condition_read_4 = static_cast<bool>(expected != declared);
            }
            if (condition_read_4) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.model-geometry.iw_ff24_complex_skin_buckets_differ_from_vertices_declared_length")};
                return false;
            }

            if (!declared) {
                operation_output = ByteSpan{};
                return true;
            }
            std::uint32_t offset;
            if (!u32(h, surface.at("skin_offset"), offset, operation_failure)) {
                return false;
            }
            if (offset == UINT32_MAX || offset % 4) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.model-geometry.iw_ff24_complex_skin_offset_is_absent_or_unaligned")};
                return false;
            }
            ByteSpan source;
            if (!range(b, offset, declared, source, operation_failure)) {
                return false;
            }
            std::size_t cursor = 0;
            for (std::size_t bucket = 0; bucket < 8; ++bucket) {
                std::vector<std::uint32_t> sums(counts[bucket]);
                for (std::size_t influence = 0; influence <= bucket; ++influence) {
                    for (std::size_t vertex = 0; vertex < counts[bucket]; ++vertex) {
                        if (!(vertex % 1024)) {
                            if ((stop).stop_requested()) {
                                operation_failure = diagnostics::cancellation_failure();
                                return false;
                            }
                        }
                        std::uint32_t word;
                        if (!u32(source, cursor, word, operation_failure)) {
                            return false;
                        }
                        cursor += 4;
                        if (!valid(std::uint16_t(word))) {
                            operation_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message(
                                    "message.model-geometry.iw_ff24_complex_joint_exceeds_skeleton")};
                            return false;
                        }
                        if (influence) {
                            sums[vertex] += word >> 16;
                        }
                    }
                }
                if (std::ranges::any_of(sums, [](auto sum) {
                    return sum > 65536;
                })) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.model-geometry.iw_ff24_explicit_skin_weights_exceed_one")};
                    return false;
                }
            }
            if (cursor != source.size()) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.model-geometry.iw_ff24_complex_influence_records_are_not_completely_consumed")};
                return false;
            }
            operation_output = std::move(source);
            return true;
        }
        bool rigid_runs(ByteSpan h,
            const model_record::Layouts &layouts,
            ByteSpan rigid,
            std::span<const std::array<std::uint32_t, 3>> triangles,
            diagnostics::Failure &operation_failure) {
            QCODEX_MEASURE_SCOPE(Model::SkinDecode);
            const auto &surface = layouts.surface;
            const auto &group = layouts.rigid;
            std::uint16_t read_1;
            if (!u16(h, surface.at("flags"), read_1, operation_failure)) {
                return false;
            }
            bool condition_read_2 = static_cast<bool>(read_1 & 2);
            if (!condition_read_2) {
                condition_read_2 = static_cast<bool>(rigid.empty());
            }
            if (condition_read_2) {
                return true;
            }

            std::size_t vb = 0, fb = 0, tb = 0;
            std::uint32_t vertices;
            if (!u32(h, surface.at("vertex_count"), vertices, operation_failure)) {
                return false;
            }
            std::uint16_t tables;
            if (!u16(h, surface.at("base_cluster_count"), tables, operation_failure)) {
                return false;
            }
            for (std::size_t at = 0; at < rigid.size(); at += group.size) {
                std::uint16_t read_3;
                if (!u16(rigid, at + group.at("vertex_count"), read_3, operation_failure)) {
                    return false;
                }
                const auto ve = vb + read_3;
                std::uint16_t read_4;
                if (!u16(rigid, at + group.at("triangle_count"), read_4, operation_failure)) {
                    return false;
                }
                const auto fe = fb + read_4;
                std::uint16_t read_5;
                if (!u16(rigid, at + group.at("cluster_count"), read_5, operation_failure)) {
                    return false;
                }
                const auto te = tb + read_5;
                bool condition_read_11 = static_cast<bool>(ve > vertices);
                if (!condition_read_11) {
                    bool condition_read_10 = static_cast<bool>(fe > triangles.size());
                    if (!condition_read_10) {
                        bool condition_read_9 = static_cast<bool>(te > tables);
                        if (!condition_read_9) {
                            std::uint16_t read_6;
                            if (!u16(rigid, at + group.at("triangle_start"), read_6, operation_failure)) {
                                return false;
                            }
                            bool condition_read_8 = static_cast<bool>(read_6 != fb);
                            if (!condition_read_8) {
                                std::uint16_t read_7;
                                if (!u16(rigid, at + group.at("cluster_start"), read_7, operation_failure)) {
                                    return false;
                                }
                                condition_read_8 = static_cast<bool>(read_7 != tb);
                            }
                            condition_read_9 = static_cast<bool>(condition_read_8);
                        }
                        condition_read_10 = static_cast<bool>(condition_read_9);
                    }
                    condition_read_11 = static_cast<bool>(condition_read_10);
                }
                if (condition_read_11) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.model-geometry.iw_ff24_rigid_partition_exceeds_vertex_triangle_table_range")};
                    return false;
                }

                for (std::size_t f = fb; f < fe; ++f) {
                    for (const auto v : triangles[f]) {
                        if (v < vb || v >= ve) {
                            operation_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message(
                                    "message.model-geometry.iw_ff24_rigid_triangle_leaves_its_vertex_partition")};
                            return false;
                        }
                    }
                }
                vb = ve;
                fb = fe;
                tb = te;
            }
            if (vb != vertices || fb != triangles.size() || tb != tables) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.model-geometry.iw_ff24_rigid_partitions_do_not_cover_the_surface")};
                return false;
            }

            return true;
        }
    } // namespace
    bool f32(ByteSpan b, std::size_t at, float &operation_output, diagnostics::Failure &operation_failure) {
        std::uint32_t read_1;
        if (!u32(b, at, read_1, operation_failure)) {
            return false;
        }
        operation_output = std::bit_cast<float>(read_1);
        return true;
    }
    bool decode_surface(ByteSpan h,
        const model_record::Layouts &layouts,
        const TriangleClusterLayout &clusters,
        ByteSpan buffer,
        ByteSpan rigid,
        std::optional<std::size_t> bones,
        ByteSpan info,
        std::uint64_t key,
        const SurfaceLocation &location,
        std::string_view buffer_sha256,
        std::uint32_t surface,
        std::uint32_t material,
        asset::MeshData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const SurfaceBlendShapes *blend_shapes,
        bool retain_packed_positions,
        bool retain_packed_frames,
        ByteSpan subdivision) {
        QCODEX_MEASURE_SCOPE(Model::SurfaceDecode);
        const auto &surface_layout = layouts.surface;
        const auto &buffer_layout = layouts.buffer;
        bool condition_read_4 = static_cast<bool>(h.size() != surface_layout.size);
        if (!condition_read_4) {
            bool condition_read_3 = static_cast<bool>(info.size() != buffer_layout.size);
            if (!condition_read_3) {
                std::uint32_t read_1;
                if (!u32(info, buffer_layout.count_at("inline_data"), read_1, operation_failure)) {
                    return false;
                }
                bool condition_read_2 = static_cast<bool>(buffer.size() != read_1);
                if (!condition_read_2) {
                    condition_read_2 = static_cast<bool>(buffer.empty() || buffer.size() > 512ull * 1024 * 1024);
                }
                condition_read_3 = static_cast<bool>(condition_read_2);
            }
            condition_read_4 = static_cast<bool>(condition_read_3);
        }
        if (condition_read_4) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.model-geometry.iw_ff24_surface_buffer_length_differs_from_native_declaration")};
            return false;
        }

        std::uint32_t vertices;
        if (!u32(h, surface_layout.at("vertex_count"), vertices, operation_failure)) {
            return false;
        }
        std::uint32_t faces;
        if (!u32(h, surface_layout.at("triangle_count"), faces, operation_failure)) {
            return false;
        }
        std::uint16_t tables;
        if (!u16(h, surface_layout.at("base_cluster_count"), tables, operation_failure)) {
            return false;
        }
        std::optional<TriangleClusterSplit> cluster_split;
        if (!subdivision.empty()) {
            const auto &parts = layouts.subdivision;
            std::uint32_t additional_vertices, base_vertices, additional_faces, base_faces, header_base_vertices;
            std::uint16_t additional_clusters, base_clusters, all_clusters, header_base_faces;
            if (!u32(subdivision, parts.at("additional_vertex_count"), additional_vertices, operation_failure) ||
                !u32(subdivision, parts.at("base_vertex_count"), base_vertices, operation_failure) ||
                !u32(subdivision, parts.at("additional_triangle_count"), additional_faces, operation_failure) ||
                !u32(subdivision, parts.at("base_triangle_count"), base_faces, operation_failure) ||
                !u16(subdivision, parts.at("additional_cluster_count"), additional_clusters, operation_failure) ||
                !u16(subdivision, parts.at("base_cluster_count"), base_clusters, operation_failure) ||
                !u16(h, surface_layout.at("base_triangle_count"), header_base_faces, operation_failure) ||
                !u16(h, surface_layout.at("total_cluster_count"), all_clusters, operation_failure) ||
                !u32(h, surface_layout.at("base_vertex_count"), header_base_vertices, operation_failure)) {
                return false;
            }
            // global_stream_mp.ff 0x47af83187af95ecf Surface[2]：两个索引域各从零开始。
            if (!base_vertices || !base_faces || !base_clusters || !additional_vertices || !additional_faces ||
                !additional_clusters || base_vertices != header_base_vertices || base_faces != header_base_faces ||
                base_clusters != tables || std::uint64_t(base_vertices) + additional_vertices != vertices ||
                std::uint64_t(base_faces) + additional_faces != faces ||
                base_clusters + additional_clusters != all_clusters) {
                operation_failure = {
                    "invalid_content", "FF24 subdivision counts disagree with the native surface header"};
                return false;
            }
            cluster_split = TriangleClusterSplit{base_clusters, base_faces, base_vertices};
            tables = all_clusters;
        }
        if (!vertices || !faces || !tables) {
            operation_failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.model-geometry.iw_ff24_surface_is_empty")};
            return false;
        }
        ByteSpan colors;
        std::uint32_t color_offset;
        if (!u32(h, surface_layout.at("color_offset"), color_offset, operation_failure)) {
            return false;
        }
        if (color_offset != UINT32_MAX) {
            if (color_offset % 4) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.model-geometry.iw_ff24_color_stream_is_unaligned")};
                return false;
            }
            ByteSpan read_5;
            if (!range(buffer, color_offset, std::size_t(vertices) * 4, read_5, operation_failure)) {
                return false;
            }
            colors = std::move(read_5);
        }
        ByteSpan skin;
        if (!skin_records(h, layouts, buffer, rigid, bones, skin, operation_failure, stop)) {
            return false;
        }
        std::array<std::size_t, 6> offsets{};
        for (std::size_t i = 0; i < 6; ++i) {
            std::uint32_t read_6;
            if (!u32(h, surface_layout.at(model_record::geometry_streams[i]), read_6, operation_failure)) {
                return false;
            }
            offsets[i] = read_6;
        }
        if (offsets[5] > buffer.size() || offsets[3] > offsets[0]) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.model-geometry.iw_ff24_lookup_bitstream_range_is_invalid")};
            return false;
        }
        const auto bitstream_size = buffer.size() - offsets[5];
        if (ByteSpan validated_bytes;
            !range(buffer, offsets[0], std::size_t(vertices) * 8, validated_bytes, operation_failure)) {
            return false;
        }
        if (ByteSpan validated_bytes;
            !range(buffer, offsets[1], std::size_t(vertices) * 4, validated_bytes, operation_failure)) {
            return false;
        }
        if (ByteSpan validated_bytes;
            !range(buffer, offsets[2], std::size_t(vertices) * 4, validated_bytes, operation_failure)) {
            return false;
        }
        if (ByteSpan validated_bytes; !range(buffer,
                offsets[4],
                std::size_t(tables) * clusters.cluster_stride,
                validated_bytes,
                operation_failure)) {
            return false;
        }
        std::array<double, 3> center{}, extent{}, minimum{}, maximum{};
        std::array<std::size_t, 3> minimum_vertices{}, maximum_vertices{};
        std::array<std::uint64_t, 3> minimum_packed{}, maximum_packed{};
        double maximum_extent = 0;
        for (std::size_t a = 0; a < 3; ++a) {
            float read_7;
            if (!f32(h, surface_layout.at(model_record::bounds_center[a]), read_7, operation_failure)) {
                return false;
            }
            center[a] = read_7;
            float read_8;
            if (!f32(h, surface_layout.at(model_record::bounds_extent[a]), read_8, operation_failure)) {
                return false;
            }
            extent[a] = read_8;
            if (!std::isfinite(center[a]) || !std::isfinite(extent[a]) || extent[a] < 0) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.model-geometry.iw_ff24_geometry_bounds_are_invalid")};
                return false;
            }
            maximum_extent = std::max(maximum_extent, extent[a]);
            minimum[a] = std::numeric_limits<double>::infinity();
            maximum[a] = -minimum[a];
        }
        float read_9;
        if (!f32(h, surface_layout.at("position_scale"), read_9, operation_failure)) {
            return false;
        }
        const double new_scale = read_9;
        if (!std::isfinite(new_scale)) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.model-geometry.iw_ff24_geometry_quantization_scale_is_not_finite")};
            return false;
        }
        const auto scale = new_scale > 0 ? new_scale : maximum_extent;
        asset::MeshData result;
        result.surface_index = surface;
        result.material_slot = material;
        result.positions.reserve(vertices);
        result.normals.emplace();
        result.tangents.emplace();
        result.uvs.emplace();
        result.normals->reserve(vertices);
        result.tangents->reserve(vertices);
        result.uvs->reserve(vertices);
        {
            QCODEX_MEASURE_SCOPE(Model::VertexDecode);
            for (std::size_t i = 0; i < vertices; ++i) {
                if (!(i % 1024)) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                }
                std::uint64_t packed;
                if (!u64(buffer, offsets[0] + i * 8, packed, operation_failure)) {
                    return false;
                }
                asset::Vec3 point;
                for (std::size_t a = 0; a < 3; ++a) {
                    const double v = (double((packed >> (a * 21)) & 2097151) * (2.0 / 2097151.0) - 1.0) * scale +
                        (new_scale > 0 ? 0.0 : center[a]);
                    point[a] = float(v);
                    if (v < minimum[a]) {
                        minimum[a] = v;
                        minimum_vertices[a] = i;
                        minimum_packed[a] = packed;
                    }
                    if (v > maximum[a]) {
                        maximum[a] = v;
                        maximum_vertices[a] = i;
                        maximum_packed[a] = packed;
                    }
                }
                result.positions.push_back(point);
                std::uint16_t read_10;
                if (!u16(buffer, offsets[1] + i * 4, read_10, operation_failure)) {
                    return false;
                }
                std::uint16_t read_11;
                if (!u16(buffer, offsets[1] + i * 4 + 2, read_11, operation_failure)) {
                    return false;
                }
                result.uvs->push_back({half(read_10), half(read_11)});
                std::uint32_t read_12;
                if (!u32(buffer, offsets[2] + i * 4, read_12, operation_failure)) {
                    return false;
                }
                const auto [normal, tangent] = qtangent(read_12);
                result.normals->push_back(normal);
                result.tangents->push_back(tangent);
            }
        }
        for (std::size_t a = 0; a < 3; ++a) {
            // 与上方21bit解码同域：正+3c可远大于本surface紧包围盒的最大半径。
            const auto tolerance = 1e-3 * maximum_extent + 4.0 * (2.0 * scale / 2097151.0) +
                8.0 * double(std::numeric_limits<float>::epsilon()) * (std::abs(center[a]) + std::abs(extent[a]));
            if (minimum[a] < center[a] - extent[a] - tolerance || maximum[a] > center[a] + extent[a] + tolerance) {
                std::uint16_t flags;
                if (!u16(h, surface_layout.at("flags"), flags, operation_failure)) {
                    return false;
                }
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.model-geometry.iw_ff24_decoded_positions_exceed_declared_bounds") +
                        localization::Text(std::format(
                            " (surface_set={:016x}, surface={}, material={}, flags={:04x}, axis={}, "
                            "decoded=[{},{}], vertices=[{},{}], packed=[{:016x},{:016x}], "
                            "center=[{},{},{}], extent=[{},{},{}], source_scale_3c={}, scale={}, tolerance={}, "
                            "buffer_sha256={})",
                            key,
                            surface,
                            material,
                            flags,
                            a,
                            minimum[a],
                            maximum[a],
                            minimum_vertices[a],
                            maximum_vertices[a],
                            minimum_packed[a],
                            maximum_packed[a],
                            center[0],
                            center[1],
                            center[2],
                            extent[0],
                            extent[1],
                            extent[2],
                            new_scale,
                            scale,
                            tolerance,
                            buffer_sha256))};
                return false;
            }
        }
        {
            QCODEX_MEASURE_SCOPE(Model::IndexDecode);
            ByteSpan read_13;
            if (!range(buffer, offsets[4], std::size_t(tables) * clusters.cluster_stride, read_13, operation_failure)) {
                return false;
            }
            ByteSpan read_14;
            if (!range(buffer, offsets[3], offsets[0] - offsets[3], read_14, operation_failure)) {
                return false;
            }
            ByteSpan read_15;
            if (!range(buffer, offsets[5], bitstream_size, read_15, operation_failure)) {
                return false;
            }
            std::vector<std::array<std::uint32_t, 3>> read_16;
            if (!triangle_clusters(std::move(read_13),
                    std::move(read_14),
                    std::move(read_15),
                    clusters,
                    faces,
                    vertices,
                    read_16,
                    operation_failure,
                    stop,
                    cluster_split ? &*cluster_split : nullptr)) {
                return false;
            }
            result.triangles = std::move(read_16);
        }
        if (!rigid_runs(h, layouts, rigid, result.triangles, operation_failure)) {
            return false;
        }

        if ((info[buffer_layout.at("flags")] & layouts.shared_external_mask) ? location.storage != "local_stream"
                                                                             : location.storage != "resident") {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.model-geometry.iw_ff24_buffer_source_storage_differs_from_native_flags")};
            return false;
        }
        SurfaceSnapshot snapshot{Bytes(h.begin(), h.end()),
            Bytes(colors.begin(), colors.end()),
            Bytes(rigid.begin(), rigid.end()),
            Bytes(skin.begin(), skin.end()),
            SurfaceBufferSource{
                Bytes(info.begin(), info.end()), std::format("{:016x}", key), std::string(buffer_sha256), location}};
        snapshot.source_layout = retain_layout(layouts);
        if (retain_packed_positions) {
            const auto packed = buffer.subspan(offsets[0], std::size_t(vertices) * 8);
            snapshot.packed_positions = Bytes(packed.begin(), packed.end());
        }
        if (retain_packed_frames) {
            const auto frames = buffer.subspan(offsets[2], std::size_t(vertices) * 4);
            snapshot.packed_frames = Bytes(frames.begin(), frames.end());
        }
        if ((h[surface_layout.at("flags")] & 0xc0u) == 0x40u) {
            std::uint32_t uv_at, frame_at;
            if (!u32(h, surface_layout.at("stream_offset_0x60"), uv_at, operation_failure) ||
                !u32(h, surface_layout.at("stream_offset_0x64"), frame_at, operation_failure)) {
                return false;
            }
            const auto uv_size = std::size_t(vertices) * 4;
            // FF24 VSc296 从独立 UGB 流取半精 UV。原 0x40 表面两条 N×4B 流相邻，UV 在先。
            if (frame_at != UINT32_MAX && frame_at <= buffer.size() && frame_at >= uv_at &&
                frame_at - uv_at == uv_size && uv_size <= buffer.size() - frame_at) {
                const auto uv = buffer.subspan(uv_at, uv_size);
                snapshot.packed_secondary_uv = Bytes(uv.begin(), uv.end());
            }
        }
        if (blend_shapes && blend_shapes->present) {
            SurfaceBlendShapeSource source{blend_shapes->header, blend_shapes->control_bytes, {}};
            if (!read_surface_blend_shape_data(*blend_shapes, buffer, source.shared_data, operation_failure)) {
                return false;
            }
            snapshot.blend_shapes = std::move(source);
        }
        std::string wire;
        if (const auto error = glz::write_cbor(snapshot, wire)) {
            operation_failure = {"invalid_content", glz::format_error(error, wire)};
            return false;
        }
        result.payload = {"native", "ff24.surface", 1, Bytes(wire.begin(), wire.end())};
        if (!result.validate(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool secondary_material_uvs(const SurfaceSnapshot &source,
        std::size_t vertices,
        std::vector<asset::Vec2> &output,
        diagnostics::Failure &failure) {
        if (!source.packed_secondary_uv || source.packed_secondary_uv->size() / 4 != vertices ||
            source.packed_secondary_uv->size() % 4) {
            failure = {"required_input_missing", "The original surface has no retained secondary UV stream"};
            return false;
        }
        const auto &packed = *source.packed_secondary_uv;
        std::vector<asset::Vec2> result;
        result.reserve(vertices);
        for (std::size_t at = 0; at < packed.size(); at += 4) {
            const auto u = half(std::uint16_t(packed[at] | (std::uint32_t(packed[at + 1]) << 8u)));
            const auto v = half(std::uint16_t(packed[at + 2] | (std::uint32_t(packed[at + 3]) << 8u)));
            if (!std::isfinite(u) || !std::isfinite(v)) {
                failure = {"invalid_content", "The original secondary UV stream contains a non-finite coordinate"};
                return false;
            }
            result.push_back({u, v});
        }
        output = std::move(result);
        return true;
    }

    const SurfaceSnapshotLayout &snapshot_layout(const SurfaceSnapshot &snapshot) {
        static constexpr SurfaceSnapshotLayout legacy{
            .surface_size = 224,
            .flags = 0,
            .vertices = 0x18,
            .rigid_count = 0x12,
            .rigid_size = 12,
            .rigid_joint = 0,
            .rigid_vertices = 2,
            .color_offset = 0x58,
            .skin_bytes = 0x34,
            .skin_counts = {0x24, 0x26, 0x28, 0x2a, 0x2c, 0x2e, 0x30, 0x32},
            .position_offset = 0x40,
            .frame_offset = 0x48,
            .position_scale = 0x3c,
            .bounds_center = {0xb0, 0xb4, 0xb8},
            .bounds_extent = {0xbc, 0xc0, 0xc4},
            .extra_streams = {0x5c, 0x60, 0x64, 0x68, 0x6c, 0x70},
            .blend_size = 32,
            .blend_count = 0x10,
            .blend_bytes = 12,
            .buffer_size = 16,
            .buffer_bytes = 8,
        };
        return snapshot.source_layout ? *snapshot.source_layout : legacy;
    }

    bool mesh_record(const asset::MeshData &mesh,
        SurfaceSnapshot &operation_output,
        diagnostics::Failure &operation_failure,
        std::optional<std::string> *reference_vertex_material,
        std::optional<std::string> *secondary_vertex_material) {
        const auto &p = mesh.payload;
        if (p.provider_id != "native" || p.format != "ff24.surface" || (p.version != 1 && p.version != 2)) {
            operation_failure = diagnostics::Failure{"invalid_content",
                localization::message("message.model-geometry.iw_ff24_native_mesh_snapshot_is_unavailable")};
            return false;
        }
        SurfaceSnapshot record;
        ReferenceSurfaceSnapshot reference;
        constexpr glz::opts options{.format = glz::CBOR, .error_on_unknown_keys = false, .error_on_missing_keys = true};
        constexpr glz::opts reference_options{
            .format = glz::CBOR, .error_on_unknown_keys = true, .error_on_missing_keys = true};
        const auto error =
            p.version == 1 ? glz::read<options>(record, p.bytes) : glz::read<reference_options>(reference, p.bytes);
        if (error) {
            operation_failure = {"invalid_content", glz::format_error(error, p.bytes)};
            return false;
        }
        if (error.count != p.bytes.size()) {
            operation_failure = {"invalid_content", "Trailing bytes in native surface snapshot"};
            return false;
        }
        if (p.version == 2) {
            record = std::move(reference.source);
        }
        const auto &h = record.header;
        const auto &layout = snapshot_layout(record);
        if (h.size() != layout.surface_size || layout.rigid_count >= h.size() ||
            layout.rigid_size < sizeof(std::uint16_t) ||
            layout.rigid_joint > layout.rigid_size - sizeof(std::uint16_t) ||
            layout.rigid_vertices > layout.rigid_size - sizeof(std::uint16_t)) {
            operation_failure = diagnostics::Failure{"invalid_content",
                localization::message("message.model-geometry.iw_ff24_native_mesh_vertex_identity_differs")};
            return false;
        }
        std::uint32_t vertices;
        if (!u32(h, layout.vertices, vertices, operation_failure)) {
            return false;
        }
        if (vertices != mesh.positions.size()) {
            operation_failure = diagnostics::Failure{"invalid_content",
                localization::message("message.model-geometry.iw_ff24_native_mesh_vertex_identity_differs")};
            return false;
        }
        std::uint32_t offset;
        if (!u32(h, layout.color_offset, offset, operation_failure)) {
            return false;
        }
        const auto colors = offset == UINT32_MAX ? 0 : mesh.positions.size() * 4;
        const auto &color_bytes = record.colors;
        const auto &rigid_bytes = record.rigid;
        const auto &influences = record.influences;
        std::uint32_t declared;
        if (!u32(h, layout.skin_bytes, declared, operation_failure)) {
            return false;
        }
        if (color_bytes.size() != colors || rigid_bytes.size() % layout.rigid_size ||
            rigid_bytes.size() / layout.rigid_size != h[layout.rigid_count] || influences.size() != declared) {
            operation_failure = diagnostics::Failure{"invalid_content",
                localization::message("message.model-geometry.iw_ff24_retained_native_vertex_intervals_differ")};
            return false;
        }
        if (record.blend_shapes) {
            const auto &source = *record.blend_shapes;
            std::uint16_t control_count;
            std::uint32_t byte_count;
            if (source.header.size() != layout.blend_size ||
                !u16(source.header, layout.blend_count, control_count, operation_failure) ||
                !u32(source.header, layout.blend_bytes, byte_count, operation_failure)) {
                operation_failure = {"invalid_content", "FF24 retained surface blendshape descriptor is incomplete"};
                return false;
            }
            if (source.controls.size() != std::size_t(control_count) * 2 || source.shared_data.size() != byte_count) {
                operation_failure = {"invalid_content",
                    "FF24 retained surface blendshape byte extents differ from their original descriptor"};
                return false;
            }
        }
        operation_output = std::move(record);
        if (reference_vertex_material) {
            *reference_vertex_material =
                p.version == 2 ? std::optional{std::move(reference.vertex_material)} : std::nullopt;
        }
        if (secondary_vertex_material) {
            *secondary_vertex_material = p.version == 2 ? std::move(reference.secondary_vertex_material) : std::nullopt;
        }
        return true;
    }
    bool retain_reference_vertex_materials(asset::ModelGeometry &model,
        diagnostics::Failure &failure,
        const std::optional<std::string> &secondary_vertex_material) {
        for (auto &mesh : model.meshes) {
            SurfaceSnapshot source;
            if (!mesh_record(mesh, source, failure)) {
                return false;
            }
            Bytes wire;
            if (const auto error = glz::write_cbor(
                    ReferenceSurfaceSnapshot{
                        std::move(source), "source_absent_colour_default", secondary_vertex_material},
                    wire)) {
                failure = {"invalid_content", glz::format_error(error, wire)};
                return false;
            }
            mesh.payload = {"native", "ff24.surface", 2, std::move(wire)};
        }
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native::model_geometry

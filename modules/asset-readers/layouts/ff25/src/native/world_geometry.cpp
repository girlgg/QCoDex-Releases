#include <qcodex/asset_readers/iw_fastfile/world_surfaces.hpp>
#include <qcodex/localization/message.hpp>
// Retained GfxWorld records describe source geometry independently of native packed-ID publication.
#include "world_geometry.hpp"
#include "read_progress.hpp"
#include "world_source.hpp"
#include "model_record.hpp"
#include "geometry.hpp"
#include <qcodex/measurement/scope.hpp>
#include <format>
#include <tuple>
#include <numeric>
#include <qcodex/io/path.hpp>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using namespace geometry;
        using fastfile::PackageGraph;
        using fastfile::zone::View;
        serialization::Binary binary(ByteSpan b) {
            return {Bytes(b.begin(), b.end())};
        }
        bool finite(ByteSpan b, std::size_t at, float &operation_output, diagnostics::Failure &operation_failure) {
            float value;
            if (!f32(b, at, value, operation_failure)) {
                return false;
            }
            if (!std::isfinite(value)) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.world-geometry.world_source_contains_a_non_finite_value")};
                return false;
            }
            operation_output = value;
            return true;
        }
        bool array(const PackageGraph &graph,
            View owner,
            std::size_t slot,
            std::size_t size,
            ByteSpan &operation_output,
            diagnostics::Failure &operation_failure) {
            if (!size) {
                operation_output = ByteSpan{};
                return true;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> view;
            if (!graph.resolve(owner, slot, view, operation_failure)) {
                return false;
            }
            if (!view) {
                operation_failure = diagnostics::Failure{"input_missing",
                    qcodex::localization::message(
                        "message.world-geometry.world_array_is_not_materialized", {std::format("{:x}", slot)})};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!graph.subview(*view, 0, size, read_1, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_2;
            if (!graph.bytes(std::move(read_1), read_2, operation_failure)) {
                return false;
            }
            operation_output = std::move(read_2);
            return true;
        }
        struct Draw {
            ByteSpan vertices, lookup, tables, packed;
            bool packed_unresolved = false;
            WorldDrawSource index_source, packed_source;
            const FeatureRecord *meshlet_layout = nullptr;
            std::size_t lookup_stride = 0;
            std::optional<WorldDrawEvidenceLayout> index_layout, packed_layout;
        };
        bool zone_draw(const PackageGraph &graph,
            View zone,
            std::uint32_t slot,
            Draw &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::SourceReceipt *origin = nullptr) {
            const auto *layout = world_partition_layout(graph, zone, operation_failure);
            if (!layout) {
                return false;
            }
            ByteSpan header;
            if (!graph.bytes(zone, header, operation_failure)) {
                return false;
            }
            WorldDrawSource source;
            source.kind = "transient_zone";
            source.zone_slot = slot;
            source.zone_row = binary(header);
            if (origin) {
                std::string read_1;
                if (!io::encode_path(origin->path, read_1, operation_failure)) {
                    return false;
                }
                std::uint64_t read_2;
                if (!u64(header, layout->wire.at("registered_asset_key"), read_2, operation_failure)) {
                    return false;
                }
                source.external_source = WorldExternalSource{std::move(read_1), origin->input_sha256, read_2};
            }
            const auto &draw_field = *layout->child("draw");
            const auto &draw_layout = *draw_field.element;
            View draw;
            ByteSpan fields;
            if (!graph.subview(zone, draw_field.offset, draw_layout.wire.size, draw, operation_failure) ||
                !graph.bytes(draw, fields, operation_failure)) {
                return false;
            }
            const auto read = [&](std::string_view field, std::string_view count_field, ByteSpan &output) {
                const auto &table = *draw_layout.child(field);
                std::uint32_t count;
                return u32(fields, draw_layout.wire.at(count_field), count, operation_failure) &&
                    array(graph, draw, table.offset, std::size_t(count) * table.stride, output, operation_failure);
            };
            Draw output;
            if (!read("vertices", "vertex_bytes", output.vertices) || !read("lookup", "lookup_count", output.lookup) ||
                !read("tables", "table_count", output.tables) || !read("packed", "packed_bytes", output.packed)) {
                return false;
            }
            output.meshlet_layout = draw_layout.child("tables")->element;
            output.lookup_stride = draw_layout.child("lookup")->stride;
            const WorldDrawEvidenceLayout evidence{.size = layout->wire.size,
                .vertices = draw_field.offset + draw_layout.wire.at("vertex_bytes"),
                .lookups = draw_field.offset + draw_layout.wire.at("lookup_count"),
                .tables = draw_field.offset + draw_layout.wire.at("table_count"),
                .packed_or_buffer_bytes = draw_field.offset + draw_layout.wire.at("packed_bytes"),
                .vertex_stride = draw_layout.child("vertices")->stride,
                .lookup_stride = output.lookup_stride,
                .table_stride = draw_layout.child("tables")->stride,
                .packed_stride = draw_layout.child("packed")->stride};
            if (evidence != legacy_world_draw_evidence_layout(source.kind, header.size())) {
                output.index_layout = evidence;
                output.packed_layout = evidence;
            }
            output.index_source = source;
            output.packed_source = std::move(source);
            operation_output = std::move(output);
            return true;
        }
        bool shared_draw(const PackageGraph &graph,
            View surfaces,
            const FeatureRecord &layout,
            std::uint32_t index,
            Draw &operation_output,
            diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan header;
            if (!graph.bytes(surfaces, header, operation_failure)) {
                return false;
            }
            const auto &table_field = *layout.child("stream_buffers");
            const auto &row_layout = *table_field.element;
            const auto &stream = *row_layout.child("stream_buffer");
            const auto &buffer = *stream.element->child("buffer");
            const auto alignment_mask = std::size_t(row_layout.constants.at("blob_alignment") - 1);
            const auto lookup_stride = std::size_t(row_layout.constants.at("lookup_stride"));
            std::uint32_t slots;
            if (!u32(header, table_field.count_offset, slots, operation_failure)) {
                return false;
            }
            if (index >= slots) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.world-geometry.world_shared_source_index_exceeds_its_declaration")};
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> table;
            if (!graph.resolve(surfaces, table_field.offset, table, operation_failure)) {
                return false;
            }
            if (!table) {
                operation_failure = diagnostics::Failure{"input_missing",
                    qcodex::localization::message(
                        "message.world-geometry.world_shared_source_table_is_not_materialized")};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View row;
            if (!graph.subview(
                    *table, std::size_t(index) * table_field.stride, table_field.stride, row, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan h;
            if (!graph.bytes(row, h, operation_failure)) {
                return false;
            }
            std::uint32_t read_1;
            if (!u32(h, stream.offset + buffer.flags_offset, read_1, operation_failure)) {
                return false;
            }
            if ((read_1 & buffer.inline_mask) == 0) {
                operation_failure = diagnostics::Failure{"semantic_unknown",
                    qcodex::localization::message(
                        "message.world-geometry.external_shared_world_buffer_has_no_complete_resource_key_routing")};
                return false;
            }

            std::uint32_t read_2;
            if (!u32(h, stream.offset + buffer.count_offset, read_2, operation_failure)) {
                return false;
            }
            ByteSpan blob;
            if (!array(graph, row, stream.offset + buffer.offset, read_2, blob, operation_failure)) {
                return false;
            }
            std::uint32_t read_3;
            if (!u32(h, row_layout.wire.at("lookup_count"), read_3, operation_failure)) {
                return false;
            }
            const auto lookup = std::size_t(read_3) * lookup_stride;
            std::uint32_t read_4;
            if (!u32(h, row_layout.wire.at("vertex_bytes"), read_4, operation_failure)) {
                return false;
            }
            const auto vertices = std::size_t(read_4);
            const auto vertex_start = (lookup + alignment_mask) & ~alignment_mask;
            const auto table_start = vertex_start + ((vertices + alignment_mask) & ~alignment_mask);
            if (table_start > blob.size()) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.world-geometry.world_resident_shared_table_range_exceeds_source")};
                return false;
            }
            WorldDrawSource source;
            source.kind = "resident_shared";
            source.slot = index;
            source.declared_slots = slots;
            source.shared_row = binary(h);
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_5;
            if (!range(blob, vertex_start, vertices, read_5, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_6;
            if (!range(blob, 0, lookup, read_6, operation_failure)) {
                return false;
            }
            const auto *profile = graph.model_layouts(surfaces, operation_failure);
            if (!profile) {
                return false;
            }
            if (!profile->feature_failure.code.empty()) {
                operation_failure = profile->feature_failure;
                return false;
            }
            operation_output = Draw{read_5,
                read_6,
                blob.subspan(table_start),
                {},
                true,
                source,
                source,
                &profile->features.records.at("WorldPartitionDrawTable"),
                lookup_stride};
            const WorldDrawEvidenceLayout evidence{.size = row_layout.wire.size,
                .vertices = row_layout.wire.at("vertex_bytes"),
                .lookups = row_layout.wire.at("lookup_count"),
                .packed_or_buffer_bytes = stream.offset + buffer.count_offset,
                .lookup_stride = lookup_stride,
                .flags = stream.offset + buffer.flags_offset,
                .alignment = alignment_mask + 1,
                .inline_mask = buffer.inline_mask};
            if (evidence != legacy_world_draw_evidence_layout(source.kind, h.size())) {
                operation_output.index_layout = evidence;
                operation_output.packed_layout = evidence;
            }
            return true;
        }
        bool world_vertex_inputs(ByteSpan row,
            ByteSpan ugb,
            ByteSpan bounds,
            ByteSpan buffer,
            std::size_t vertices,
            const iw_fastfile::RecordLayout &draw_layout,
            WorldSnapshot &operation_output,
            diagnostics::Failure &operation_failure) {
            const auto packed = [&](std::uint32_t offset,
                                    WorldWordChannel &operation_output,
                                    diagnostics::Failure &operation_failure) -> bool {
                if (offset > buffer.size() || vertices * 4 > buffer.size() - offset) {
                    operation_output = WorldWordChannel{"unresolved", offset, "out_of_bounds", {}};
                    return true;
                }
                std::vector<std::uint32_t> values;
                for (std::size_t n = 0; n < vertices; ++n) {
                    std::uint32_t read_1;
                    if (!u32(buffer, offset + n * 4, read_1, operation_failure)) {
                        return false;
                    }
                    values.push_back(read_1);
                }
                operation_output = WorldWordChannel{"decoded", offset, {}, std::move(values)};
                return true;
            };
            std::uint32_t layers;
            if (!u32(ugb, draw_layout.at("vertex_layers"), layers, operation_failure)) {
                return false;
            }
            std::uint32_t source_vertices;
            if (!u32(ugb, draw_layout.at("vertex_count"), source_vertices, operation_failure)) {
                return false;
            }
            std::uint32_t uv_offset;
            if (!u32(ugb, draw_layout.at("uv"), uv_offset, operation_failure)) {
                return false;
            }
            std::uint32_t colour_offset;
            if (!u32(ugb, draw_layout.at("colors"), colour_offset, operation_failure)) {
                return false;
            }
            std::vector<WorldWordChannel> frames;
            for (std::size_t frame = 0; frame < 3; ++frame) {
                std::uint32_t offset;
                if (!u32(ugb,
                        draw_layout.at("layer_frames") + frame * sizeof(std::uint32_t),
                        offset,
                        operation_failure)) {
                    return false;
                }
                if (!offset) {
                    frames.emplace_back();
                } else if (layers < 1 || layers > 4 || frame >= layers - 1 || source_vertices != vertices) {
                    frames.push_back(WorldWordChannel{"unresolved", offset, "source_layer_or_vertex_count", {}});
                } else {
                    WorldWordChannel read_1;
                    if (!packed(offset, read_1, operation_failure)) {
                        return false;
                    }
                    frames.push_back(std::move(read_1));
                }
            }
            WorldUvChannel uv{"unresolved", uv_offset, "source_layers_or_range", {}};
            WorldWordChannel colors;
            if (colour_offset) {
                if (layers >= 1 && layers <= 4) {
                    WorldWordChannel value;
                    if (!packed(colour_offset, value, operation_failure)) {
                        return false;
                    }
                    colors = std::move(value);
                } else {
                    colors = {"unresolved", colour_offset, "source_layers", {}};
                }
            }
            const auto stride = std::size_t(layers) * 8;
            if (layers >= 1 && layers <= 4 && uv_offset <= buffer.size() &&
                vertices * stride <= buffer.size() - uv_offset) {
                bool good = true;
                std::vector<std::vector<std::array<std::uint32_t, 2>>> values;
                for (std::size_t n = 0; n < vertices; ++n) {
                    std::vector<std::array<std::uint32_t, 2>> v;
                    for (std::size_t layer = 0; layer < layers; ++layer) {
                        const auto at = uv_offset + n * stride + layer * 8;
                        std::uint32_t x;
                        if (!u32(buffer, at, x, operation_failure)) {
                            return false;
                        }
                        std::uint32_t y;
                        if (!u32(buffer, at + 4, y, operation_failure)) {
                            return false;
                        }
                        good = good && std::isfinite(std::bit_cast<float>(x)) && std::isfinite(std::bit_cast<float>(y));
                        v.push_back({x, y});
                    }
                    values.push_back(std::move(v));
                }
                if (good) {
                    uv = {"decoded", uv_offset, {}, std::move(values)};
                } else {
                    uv.reason = "non_finite";
                }
            }
            std::uint32_t read_2;
            if (!u32(ugb, draw_layout.at("qtangents"), read_2, operation_failure)) {
                return false;
            }
            WorldWordChannel read_3;
            if (!packed(read_2, read_3, operation_failure)) {
                return false;
            }
            // MP VS8B3BF0 / SP VS1AB1CB 的 UGB +84 为每顶点一组位移半字。
            std::uint32_t displacement_offset;
            if (!u32(ugb, draw_layout.at("displacement"), displacement_offset, operation_failure)) {
                return false;
            }
            std::optional<serialization::Binary> displacement;
            if (displacement_offset && source_vertices == vertices && displacement_offset <= buffer.size() &&
                vertices * 4 <= buffer.size() - displacement_offset) {
                displacement = binary(buffer.subspan(displacement_offset, vertices * 4));
            }
            operation_output = {binary(row),
                binary(ugb),
                binary(bounds),
                buffer.size(),
                layers,
                std::move(read_3),
                std::move(uv),
                std::move(colors),
                std::move(frames),
                {},
                std::move(displacement)};
            return true;
        }
        bool surface(ByteSpan row,
            ByteSpan ugb,
            ByteSpan bounds,
            const iw_fastfile::RecordLayout &surface_layout,
            const FeatureRecord &draw_layout,
            const iw_fastfile::RecordLayout &bounds_layout,
            const Draw &draw,
            std::uint32_t surface_index,
            std::uint32_t material,
            std::uint32_t zone,
            std::uint32_t partition_source,
            std::uint32_t partition_count,
            std::optional<asset::MeshData> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            const auto &meshlet = draw.meshlet_layout->wire;
            const auto &packing = draw.meshlet_layout->constants;
            const auto meshlet_stride = meshlet.size;
            const auto count_shift = packing.at("count_shift");
            const auto count_bias = packing.at("count_bias");
            const auto first_mask = packing.at("first_mask");
            const auto direct_mode = packing.at("direct_mode");
            const auto lookup_stride = draw.lookup_stride;
            std::uint16_t read_1;
            if (!u16(row, surface_layout.at("vertex_count"), read_1, operation_failure)) {
                return false;
            }
            const auto vertices = std::size_t(read_1);
            std::uint16_t read_2;
            if (!u16(row, surface_layout.at("face_count"), read_2, operation_failure)) {
                return false;
            }
            const auto faces = std::size_t(read_2);
            std::uint16_t read_3;
            if (!u16(row, surface_layout.at("meshlet_count"), read_3, operation_failure)) {
                return false;
            }
            const auto count = std::size_t(read_3);
            if (!vertices || !faces || !count) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.world-geometry.world_surface_is_empty")};
                return false;
            }
            std::uint32_t read_4;
            if (!u32(row, surface_layout.at("meshlet_base"), read_4, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan tables;
            if (!range(draw.tables,
                    std::size_t(read_4) * meshlet_stride,
                    count * meshlet_stride,
                    tables,
                    operation_failure)) {
                return false;
            }
            std::uint32_t read_5;
            if (!u32(row, surface_layout.at("lookup_base"), read_5, operation_failure)) {
                return false;
            }
            const auto lookup_base = std::size_t(read_5) * lookup_stride;
            std::uint32_t read_6;
            if (!u32(row, surface_layout.at("packed_base"), read_6, operation_failure)) {
                return false;
            }
            const auto packed_base = std::size_t(read_6);
            std::uint32_t read_7;
            if (!u32(ugb, draw_layout.wire.at("packed_offset"), read_7, operation_failure)) {
                return false;
            }
            const auto packed_source = std::size_t(read_7);
            std::uint32_t read_8;
            if (!u32(ugb, draw_layout.wire.at("packed_bytes"), read_8, operation_failure)) {
                return false;
            }
            const auto packed_bytes = std::size_t(read_8);
            const auto packed_end = packed_source + packed_bytes;
            if (!draw.packed_unresolved) {
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan validation;
                if (!range(draw.packed, packed_source, packed_bytes, validation, operation_failure)) {
                    return false;
                }
            }
            std::size_t declared_faces = 0, declared_lookup = 0;
            bool missing_direct = false;
            for (std::size_t n = 0; n < count; ++n) {
                const auto table = tables.subspan(n * meshlet_stride, meshlet_stride);
                std::uint32_t fw;
                if (!u32(table, meshlet.at("face_word"), fw, operation_failure)) {
                    return false;
                }
                std::uint32_t lw;
                if (!u32(table, meshlet.at("lookup_word"), lw, operation_failure)) {
                    return false;
                }
                const auto face_count = std::size_t((fw >> count_shift) + count_bias);
                const auto lookup_count = std::size_t((lw >> count_shift) + count_bias);
                if ((fw & first_mask) != declared_faces || (lw & first_mask) != declared_lookup ||
                    declared_faces + face_count > faces) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.world-geometry.world_surface_index_declarations_are_not_contiguous")};
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan lookup;
                if (!range(draw.lookup,
                        lookup_base + declared_lookup * lookup_stride,
                        lookup_count * lookup_stride,
                        lookup,
                        operation_failure)) {
                    return false;
                }
                for (std::size_t at = 0; at < lookup.size(); at += lookup_stride) {
                    std::uint16_t read_9;
                    if (!u16(lookup, at, read_9, operation_failure)) {
                        return false;
                    }
                    if (read_9 >= vertices) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message(
                                "message.world-geometry.world_lookup_vertex_exceeds_declaration")};
                        return false;
                    }
                }
                declared_faces += face_count;
                declared_lookup += lookup_count;
                std::uint32_t read_11;
                if (!u32(table, meshlet.at("packed_format"), read_11, operation_failure)) {
                    return false;
                }
                bool condition_read_12 = static_cast<bool>(read_11 == direct_mode);
                if (condition_read_12) {
                    condition_read_12 = static_cast<bool>(lookup_count == face_count * 3);
                }
                if (condition_read_12) {
                    const auto width = std::size_t(std::bit_width(lookup_count - 1));
                    const auto required = (face_count * width * 3 + 31) / 32 * 4;
                    std::uint32_t read_10;
                    if (!u32(table, meshlet.at("packed_offset"), read_10, operation_failure)) {
                        return false;
                    }
                    const auto start = packed_base + read_10;
                    missing_direct = missing_direct || draw.packed_unresolved || !packed_bytes ||
                        start < packed_source || start > packed_end || required > packed_end - start;
                }
            }
            if (declared_faces != faces) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.world-geometry.world_surface_face_count_differs_from_tables")};
                return false;
            }
            if (missing_direct) {
                operation_output = std::optional<asset::MeshData>{};
                return true;
            }
            asset::MeshData mesh;
            mesh.surface_index = surface_index;
            mesh.material_slot = material;
            std::size_t lookup_start = 0, packed_start = 0;
            for (std::size_t n = 0; n < count; ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto table = tables.subspan(n * meshlet_stride, meshlet_stride);
                std::uint32_t fw;
                if (!u32(table, meshlet.at("face_word"), fw, operation_failure)) {
                    return false;
                }
                std::uint32_t lw;
                if (!u32(table, meshlet.at("lookup_word"), lw, operation_failure)) {
                    return false;
                }
                const auto face_count = std::size_t((fw >> count_shift) + count_bias);
                const auto lookup_count = std::size_t((lw >> count_shift) + count_bias);
                bool condition_read_16 = static_cast<bool>((fw & first_mask) != mesh.triangles.size());
                if (!condition_read_16) {
                    bool condition_read_15 = static_cast<bool>((lw & first_mask) != lookup_start);
                    if (!condition_read_15) {
                        std::uint32_t read_13;
                        if (!u32(table, meshlet.at("packed_offset"), read_13, operation_failure)) {
                            return false;
                        }
                        bool condition_read_14 = static_cast<bool>(read_13 != packed_start);
                        if (!condition_read_14) {
                            condition_read_14 = static_cast<bool>(mesh.triangles.size() + face_count > faces);
                        }
                        condition_read_15 = static_cast<bool>(condition_read_14);
                    }
                    condition_read_16 = static_cast<bool>(condition_read_15);
                }
                if (condition_read_16) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.world-geometry.world_surface_tables_are_not_contiguous")};
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::ByteSpan lookup;
                if (!range(draw.lookup,
                        lookup_base + lookup_start * lookup_stride,
                        lookup_count * lookup_stride,
                        lookup,
                        operation_failure)) {
                    return false;
                }
                lookup_start += lookup_count;
                const auto width = std::size_t(std::bit_width(lookup_count - 1));
                std::uint32_t read_17;
                if (!u32(table, meshlet.at("packed_format"), read_17, operation_failure)) {
                    return false;
                }
                const auto delta = std::size_t(read_17);
                const bool direct = (delta & direct_mode) != 0;
                if (delta > 31 || (!direct && (delta < 1 || delta > width))) {
                    operation_failure = diagnostics::Failure{"semantic_unknown",
                        qcodex::localization::message("message.world-geometry.unsupported_world_index_mode")};
                    return false;
                }
                const auto face_bits = direct ? width * 3 : width + delta * 2;
                const auto required = (face_count * face_bits + 31) / 32 * 4;
                if (required && draw.packed_unresolved) {
                    operation_failure = diagnostics::Failure{"semantic_unknown",
                        qcodex::localization::message(
                            "message.world-geometry.world_shared_packed_index_source_is_unresolved")};
                    return false;
                }
                const auto start = packed_base + packed_start;
                if (start < packed_source || start > packed_end || required > packed_end - start) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.world-geometry.world_packed_indices_exceed_their_ugb_declaration")};
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan packed;
                if (!range(draw.packed, start, required, packed, operation_failure)) {
                    return false;
                }
                packed_start += required;
                const auto bits = [&](std::size_t at, std::size_t size) {
                    std::uint32_t value = 0;
                    for (std::size_t bit = 0; bit < size; ++bit) {
                        value |= std::uint32_t((packed[(at + bit) / 8] >> ((at + bit) % 8)) & 1) << bit;
                    }
                    return value;
                };
                for (std::size_t f = 0; f < face_count; ++f) {
                    const auto first = static_cast<std::int32_t>(bits(f * face_bits, width));
                    std::array<std::int32_t, 3> local{first, first, first};
                    for (std::size_t corner = 1; corner < 3; ++corner) {
                        if (direct) {
                            local[corner] = static_cast<std::int32_t>(bits(f * face_bits + corner * width, width));
                        } else {
                            const auto code = bits(f * face_bits + width + (corner - 1) * delta, delta);
                            const auto sign = 1u << (delta - 1);
                            if (code == sign) {
                                operation_failure = diagnostics::Failure{"invalid_content",
                                    qcodex::localization::message(
                                        "message.world-geometry.world_index_has_negative_zero")};
                                return false;
                            }
                            const auto magnitude = static_cast<std::int32_t>(code & (sign - 1));
                            local[corner] = first + ((code & sign) ? -magnitude : magnitude);
                        }
                    }
                    std::array<std::uint32_t, 3> triangle;
                    for (std::size_t corner = 0; corner < 3; ++corner) {
                        if (local[corner] < 0 || std::size_t(local[corner]) >= lookup_count) {
                            operation_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message(
                                    "message.world-geometry.world_local_index_exceeds_lookup")};
                            return false;
                        }
                        std::uint16_t read_18;
                        if (!u16(lookup, std::size_t(local[corner]) * lookup_stride, read_18, operation_failure)) {
                            return false;
                        }
                        triangle[corner] = read_18;
                        if (triangle[corner] >= vertices) {
                            operation_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message(
                                    "message.world-geometry.world_vertex_index_exceeds_declaration")};
                            return false;
                        }
                    }
                    if (triangle[0] == triangle[1] || triangle[0] == triangle[2] || triangle[1] == triangle[2]) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message(
                                "message.world-geometry.world_surface_has_a_degenerate_triangle")};
                        return false;
                    }
                    mesh.triangles.push_back({triangle[0], triangle[2], triangle[1]});
                }
            }
            if (mesh.triangles.size() != faces) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.world-geometry.decoded_world_triangles_differ_from_declaration")};
                return false;
            }
            std::uint32_t read_19;
            if (!u32(ugb, draw_layout.wire.at("positions"), read_19, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan positions;
            if (!range(draw.vertices, read_19, vertices * 8, positions, operation_failure)) {
                return false;
            }
            float read_20;
            if (!finite(ugb, draw_layout.wire.at("position_origin") + 0 * sizeof(float), read_20, operation_failure)) {
                return false;
            }
            float read_21;
            if (!finite(ugb, draw_layout.wire.at("position_origin") + 1 * sizeof(float), read_21, operation_failure)) {
                return false;
            }
            float read_22;
            if (!finite(ugb, draw_layout.wire.at("position_origin") + 2 * sizeof(float), read_22, operation_failure)) {
                return false;
            }
            float read_23;
            if (!finite(bounds, bounds_layout.at("center") + 0 * sizeof(float), read_23, operation_failure)) {
                return false;
            }
            float read_24;
            if (!finite(bounds, bounds_layout.at("center") + 1 * sizeof(float), read_24, operation_failure)) {
                return false;
            }
            float read_25;
            if (!finite(bounds, bounds_layout.at("center") + 2 * sizeof(float), read_25, operation_failure)) {
                return false;
            }
            float read_26;
            if (!finite(bounds, bounds_layout.at("half_extent") + 0 * sizeof(float), read_26, operation_failure)) {
                return false;
            }
            float read_27;
            if (!finite(bounds, bounds_layout.at("half_extent") + 1 * sizeof(float), read_27, operation_failure)) {
                return false;
            }
            float read_28;
            if (!finite(bounds, bounds_layout.at("half_extent") + 2 * sizeof(float), read_28, operation_failure)) {
                return false;
            }
            const asset::Vec3 origin = {read_20, read_21, read_22}, center = {read_23, read_24, read_25},
                              extent = {read_26, read_27, read_28};
            float scale;
            if (!finite(ugb, draw_layout.wire.at("position_scale"), scale, operation_failure)) {
                return false;
            }
            if (scale <= 0 || std::ranges::any_of(extent, [](float v) {
                return v < 0;
            })) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.world-geometry.world_quantization_scale_or_bounds_is_invalid")};
                return false;
            }
            const auto axis_bits = draw_layout.constants.at("position_axis_bits");
            const auto axis_mask = (std::uint64_t{1} << axis_bits) - 1;
            for (std::size_t n = 0; n < vertices; ++n) {
                std::uint64_t packed;
                if (!u64(positions, n * 8, packed, operation_failure)) {
                    return false;
                }
                asset::Vec3 p;
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    p[axis] = static_cast<float>((packed >> (axis * axis_bits)) & axis_mask) * scale + origin[axis];
                    const auto tolerance = scale * 4.0f +
                        8.0f * std::numeric_limits<float>::epsilon() * (std::abs(center[axis]) + extent[axis]);
                    if (!std::isfinite(p[axis]) || p[axis] < center[axis] - extent[axis] - tolerance ||
                        p[axis] > center[axis] + extent[axis] + tolerance) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message(
                                "message.world-geometry.decoded_world_position_exceeds_source_surface_bounds")};
                        return false;
                    }
                }
                mesh.positions.push_back(p);
            }
            WorldSnapshot snapshot;
            if (!world_vertex_inputs(
                    row, ugb, bounds, draw.vertices, vertices, draw_layout.wire, snapshot, operation_failure)) {
                return false;
            }
            const auto &draw_wire = draw_layout.wire;
            const WorldMeshEvidenceLayout evidence{.surface_size = surface_layout.size,
                .draw_size = draw_wire.size,
                .bounds_size = bounds_layout.size,
                .vertex_count = surface_layout.at("vertex_count"),
                .face_count = surface_layout.at("face_count"),
                .meshlet_count = surface_layout.at("meshlet_count"),
                .material_index = surface_layout.at("material_index"),
                .packed_base = surface_layout.at("packed_base"),
                .index_source = surface_layout.at("index_source"),
                .meshlet_base = surface_layout.at("meshlet_base"),
                .lookup_base = surface_layout.at("lookup_base"),
                .draw_vertex_count = draw_wire.at("vertex_count"),
                .packed_offset = draw_wire.at("packed_offset"),
                .packed_bytes = draw_wire.at("packed_bytes"),
                .vertex_source = draw_wire.at("vertex_source"),
                .vertex_layers = draw_wire.at("vertex_layers"),
                .qtangents = draw_wire.at("qtangents"),
                .uv = draw_wire.at("uv"),
                .colors = draw_wire.at("colors"),
                .layer_frames = draw_wire.at("layer_frames"),
                .displacement = draw_wire.at("displacement"),
                .meshlet_stride = meshlet_stride,
                .lookup_stride = lookup_stride,
                .face_word = meshlet.at("face_word"),
                .lookup_word = meshlet.at("lookup_word"),
                .table_packed_offset = meshlet.at("packed_offset"),
                .packed_format = meshlet.at("packed_format"),
                .count_shift = static_cast<std::uint32_t>(count_shift),
                .count_bias = static_cast<std::uint32_t>(count_bias),
                .first_mask = static_cast<std::uint32_t>(first_mask),
                .direct_mode = static_cast<std::uint32_t>(direct_mode),
                .partition_source = partition_source,
                .partition_count = partition_count};
            if (evidence != legacy_world_mesh_evidence_layout()) {
                snapshot.source_layout = evidence;
            }
            snapshot.index_layout = draw.index_layout;
            snapshot.packed_layout = draw.packed_layout;
            if (snapshot.qtangents.state == "decoded") {
                mesh.normals.emplace();
                mesh.tangents.emplace();
                for (const auto &value : *snapshot.qtangents.values) {
                    const auto [normal, tangent] = qtangent(value);
                    mesh.normals->push_back(normal);
                    mesh.tangents->push_back(tangent);
                }
            }
            if (snapshot.uv_layers.state == "decoded") {
                mesh.uv_layers.emplace_back();
                for (const auto &value : *snapshot.uv_layers.values) {
                    mesh.uv_layers.front().push_back(
                        {std::bit_cast<float>(value[0][0]), std::bit_cast<float>(value[0][1])});
                }
            }
            std::optional<serialization::Binary> source_packed;
            if (!draw.packed_unresolved) {
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan data;
                if (!range(draw.packed, packed_source, packed_bytes, data, operation_failure)) {
                    return false;
                }
                source_packed = binary(data);
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_29;
            if (!range(draw.lookup, lookup_base, lookup_start * lookup_stride, read_29, operation_failure)) {
                return false;
            }
            auto &indices = snapshot.native_indices;
            indices.state = "source_parsed";
            indices.surface_index = surface_index;
            indices.zone_slot = zone;
            indices.index_source = draw.index_source;
            indices.packed_source = draw.packed_source;
            indices.table_rows = binary(tables);
            indices.lookup_words = binary(read_29);
            indices.packed_bytes = std::move(source_packed);
            indices.native_to_preview = std::array<std::uint32_t, 3>{0, 2, 1};
            if (!mesh.validate(operation_failure)) {
                return false;
            }

            if (!validate_world_channels(snapshot, mesh, operation_failure)) {
                return false;
            }

            if (!publish_world_indices(snapshot, mesh, operation_failure)) {
                return false;
            }

            std::string wire;
            constexpr glz::opts options{.format = glz::CBOR, .skip_null_members = false};
            if (const auto error = glz::write<options>(snapshot, wire)) {
                operation_failure = {"invalid_content", glz::format_error(error, wire)};
                return false;
            }
            mesh.payload = {"native", "ff25.world_mesh", 2, Bytes(wire.begin(), wire.end())};
            operation_output = std::move(mesh);
            return true;
        }
    } // namespace

    bool read_world_shared_vertices(const fastfile::PackageGraph &graph,
        fastfile::zone::View surface_table,
        const FeatureRecord &layout,
        std::uint32_t source_slot,
        fastfile::ByteSpan &output,
        diagnostics::Failure &failure) {
        Draw draw;
        if (!shared_draw(graph, surface_table, layout, source_slot, draw, failure)) {
            return false;
        }
        output = draw.vertices;
        return true;
    }

    /// @brief 已装配网格的拥有型向量容量，供整图读取阶段与 OS 采样独立对照。
    std::uint64_t mesh_geometry_capacity(const asset::MeshData &mesh) {
        const auto bytes = [](const auto &values) -> std::uint64_t {
            return std::uint64_t(values.capacity()) * sizeof(typename std::decay_t<decltype(values)>::value_type);
        };
        std::uint64_t size = bytes(mesh.positions) + bytes(mesh.triangles);
        if (mesh.normals) {
            size += bytes(*mesh.normals);
        }
        if (mesh.tangents) {
            size += bytes(*mesh.tangents);
        }
        size += bytes(mesh.uv_layers) + bytes(mesh.color_layers);
        for (const auto &layer : mesh.uv_layers) {
            size += bytes(layer);
        }
        for (const auto &layer : mesh.color_layers) {
            size += bytes(layer);
        }
        if (mesh.skin) {
            size += bytes(mesh.skin->joints) + bytes(mesh.skin->weights);
        }
        return size;
    }

    namespace {
        /// @brief 读取期按源表面排序，命中只借用旧块，未命中才移动新解码的通道。
        /// @brief 同源连续表面的独立存储，最后一个网格引用释放时结束驻留。
        struct SurfaceStorage {
            std::vector<asset::MeshData> meshes;
            std::uint64_t bytes = 0;

            ~SurfaceStorage() {
                QCODEX_MEASURE_COUNT(Ff25::ReleasedSurfaceBytes, bytes);
            }
        };

        using SurfaceInput = std::variant<asset::MeshData, std::shared_ptr<const asset::MeshData>>;
        const asset::MeshData &surface_mesh(const SurfaceInput &input) {
            if (const auto *owned = std::get_if<asset::MeshData>(&input)) {
                return *owned;
            }
            return *std::get<std::shared_ptr<const asset::MeshData>>(input);
        }
    }
    bool read_world_geometry(const fastfile::PackageGraph &graph,
        fastfile::zone::View body,
        WorldGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        asset::GeometryCoverage *coverage,
        const asset::AssetRef *root,
        const WorldZoneReader &external,
        const asset::GeometryReadProgressSink &progress,
        const SurfaceReuse &reuse) {
        using namespace geometry;
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        WorldSourceLayout layout;
        if (!world_source_layout(graph, body, layout, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::zone::View surfaces;
        if (!graph.subview(body,
                layout.draw_inputs->offset,
                layout.draw_inputs->element->wire.size,
                surfaces,
                operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan h;
        if (!graph.bytes(surfaces, h, operation_failure)) {
            return false;
        }
        const auto &inputs = *layout.draw_inputs->element;
        const auto &surface_table = *inputs.child("surfaces");
        const auto &bounds_table = *inputs.child("surface_bounds");
        const auto &partitions = *inputs.child("surface_partitions");
        const auto &draw_table = *inputs.child("surface_draw");
        const auto &materials = *inputs.child("materials");
        const auto &material_slot = *materials.element->child("material");
        const auto partition_source = inputs.constants.at("partition_source");
        const auto &surface_wire = surface_table.element->wire;
        const auto &draw_wire = draw_table.element->wire;
        std::uint32_t count, ugb_count, material_count;
        if (!u32(h, surface_table.count_offset, count, operation_failure) ||
            !u32(h, draw_table.count_offset, ugb_count, operation_failure) ||
            !u32(h, materials.count_offset, material_count, operation_failure)) {
            return false;
        }
        ByteSpan rows, bounds, zone_ids, ugb;
        if (!array(graph,
                surfaces,
                surface_table.offset,
                std::size_t(count) * surface_table.stride,
                rows,
                operation_failure) ||
            !array(graph,
                surfaces,
                bounds_table.offset,
                std::size_t(count) * bounds_table.stride,
                bounds,
                operation_failure) ||
            !array(graph,
                surfaces,
                partitions.offset,
                std::size_t(count) * partitions.stride,
                zone_ids,
                operation_failure) ||
            !array(graph,
                surfaces,
                draw_table.offset,
                std::size_t(ugb_count) * draw_table.stride,
                ugb,
                operation_failure)) {
            return false;
        }
        WorldGeometry out;
        std::vector<SurfaceInput> decoded_surfaces;
        const auto *ranges = inputs.child("array_058");
        if (!ranges) {
            operation_failure = {"invalid_content", "Missing world surface range layout"};
            return false;
        }
        std::uint32_t range_count;
        ByteSpan range_rows;
        if (!u32(h, ranges->count_offset, range_count, operation_failure) ||
            (range_count &&
                !array(graph,
                    surfaces,
                    ranges->offset,
                    std::size_t(range_count) * ranges->stride,
                    range_rows,
                    operation_failure)) ||
            !iw_fastfile::world_surface_limit(
                h, range_rows, ranges->stride, count, out.primary_limit, operation_failure)) {
            return false;
        }
        if (out.primary_limit < count) {
            out.diagnostics.push_back({"world_surface_placement_unresolved",
                std::format("{} of {} source surfaces require separate placement", count - out.primary_limit, count)});
        }
        if (material_count) {
            if (diagnostics::Failure attempt_3_failure; ![&]() -> bool {
                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> refs;
                if (!graph.resolve(surfaces, materials.offset, refs, attempt_3_failure)) {
                    return false;
                }
                if (!refs) {
                    attempt_3_failure = diagnostics::Failure{"input_missing",
                        qcodex::localization::message(
                            "message.world-geometry.world_material_table_is_not_materialized")};
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!graph.subview(
                        *refs, 0, std::size_t(material_count) * materials.stride, read_1, attempt_3_failure)) {
                    return false;
                }
                if (qcodex::asset_readers::ff25::native::fastfile::ByteSpan validated_bytes;
                    !graph.bytes(std::move(read_1), validated_bytes, attempt_3_failure)) {
                    return false;
                }
                for (std::size_t n = 0; n < material_count; ++n) {
                    if ((stop).stop_requested()) {
                        attempt_3_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    diagnostics::Failure attempt_2_failure;
                    const bool attempt_2 = [&]() -> bool {
                        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_1;
                        if (!graph.asset_field(*refs,
                                n * materials.stride + material_slot.offset,
                                material_slot.kind,
                                read_1,
                                attempt_2_failure)) {
                            return false;
                        }
                        out.materials.push_back(std::move(read_1));
                        return true;
                    }();
                    if (!attempt_2) {
                        const auto &e = attempt_2_failure;
                        if (e.code != "input_missing" && (!coverage || !asset::isolatable_content_error(e.code))) {
                            attempt_3_failure = diagnostics::Failure(e);
                            return false;
                        }
                        out.materials.push_back({});
                        if (coverage) {
                            coverage->units.push_back({*root,
                                "world_material",
                                "native_material",
                                {},
                                {},
                                static_cast<std::uint32_t>(n),
                                {},
                                {},
                                asset::DataDiagnostic{e.code, e.message}});
                        }
                        out.diagnostics.push_back({e.code,
                            qcodex::localization::message(
                                "message.world-geometry.world_material_slot", {n, e.message})});
                    }
                }
                return true;
            }()) {
                const auto &e = attempt_3_failure;
                if (!coverage || !asset::isolatable_content_error(e.code)) {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                out.materials.resize(material_count);
                coverage->units.push_back({*root,
                    "world_material_table",
                    "native_material",
                    {},
                    {},
                    {},
                    {},
                    {},
                    asset::DataDiagnostic{e.code, e.message}});
            }
        }
        struct Cached {
            std::optional<Draw> draw;
            std::optional<asset::DataDiagnostic> error;
        };
        std::map<std::uint32_t, Cached> zones, shared;
        std::map<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t, std::string, std::string>, std::size_t>
            missing;
        std::size_t unknown = 0;
        const auto cache = [&](auto &map,
                               std::uint32_t index,
                               auto read,
                               const Cached *&operation_output,
                               diagnostics::Failure &operation_failure) -> bool {
            if (auto found = map.find(index); found != map.end()) {
                operation_output = &found->second;
                return true;
            }
            Cached value;
            std::optional<Draw> loaded_value;
            diagnostics::Failure loaded_failure;
            const bool loaded = read(loaded_value, loaded_failure);
            if (loaded) {
                value.draw = std::move(loaded_value);
                if (!value.draw) {
                    value.error = asset::DataDiagnostic{"input_missing",
                        localization::message("message.world-geometry.original_transient_slot_is_empty")};
                }
            } else {
                const auto &error = loaded_failure;
                if (error.code != "input_missing" && error.code != "semantic_unknown" &&
                    (!coverage || !asset::isolatable_content_error(error.code))) {
                    operation_failure = diagnostics::Failure(error);
                    return false;
                }
                value.error = asset::DataDiagnostic{error.code, error.message};
            }
            operation_output = &map.emplace(index, std::move(value)).first->second;
            return true;
        };

        // Decode one zone at a time so external native arenas do not accumulate.
        // Restore source surface order and coverage indices after decoding.
        std::vector<std::size_t> order(count);
        std::iota(order.begin(), order.end(), 0);
        std::vector<std::uint16_t> zone_order;
        zone_order.reserve(count);
        for (std::size_t n = 0; n < count; ++n) {
            std::uint16_t zone_id;
            if (!u16(zone_ids, n * partitions.stride, zone_id, operation_failure)) {
                return false;
            }
            zone_order.push_back(zone_id);
        }
        std::stable_sort(order.begin(), order.end(), [&](auto a, auto b) {
            return zone_order[a] < zone_order[b];
        });
        std::optional<std::uint32_t> active_zone;
        std::shared_ptr<const fastfile::PackageGraph> external_owner;
        ReadStage surface_progress(progress, asset::GeometryReadPhase::surfaces, order.size());
        std::vector<SurfaceAddress> sources(reuse.record ? count : 0);
        std::size_t surface_count = 0;
        for (const auto n : order) {
            surface_progress.update(surface_count++);
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            std::uint16_t read_5;
            if (!u16(zone_ids, n * partitions.stride, read_5, operation_failure)) {
                return false;
            }
            const auto next_zone = std::uint32_t(read_5);
            if (active_zone != next_zone) {
                zones.clear();
                external_owner.reset();
                active_zone = next_zone;
            }
            const auto row = rows.subspan(n * surface_table.stride, surface_table.stride);
            std::uint16_t read_6;
            if (!u16(zone_ids, n * partitions.stride, read_6, operation_failure)) {
                return false;
            }
            const auto zone = std::uint32_t(read_6);
            std::uint32_t read_7;
            if (!u32(row, surface_wire.at("draw_index"), read_7, operation_failure)) {
                return false;
            }
            const auto ugb_index = std::size_t(read_7);
            std::uint16_t read_8;
            if (!u16(row, surface_wire.at("index_source"), read_8, operation_failure)) {
                return false;
            }
            const auto indices = std::uint32_t(read_8);
            std::uint32_t vertices = static_cast<std::uint32_t>(partition_source);
            bool needs_zone = true;
            if (diagnostics::Failure attempt_1_failure; ![&]() -> bool {
                if (ugb_index >= ugb_count) {
                    attempt_1_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.world-geometry.world_surface_ugb_index_exceeds_declaration")};
                    return false;
                }
                const auto ugb_row = ugb.subspan(ugb_index * draw_table.stride, draw_table.stride);
                std::uint32_t read_1;
                if (!u32(ugb_row, draw_wire.at("vertex_source"), read_1, attempt_1_failure)) {
                    return false;
                }
                vertices = read_1;
                needs_zone = indices == partition_source || vertices == partition_source;
                if (needs_zone && zone >= layout.transient_count) {
                    attempt_1_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.world-geometry.world_transient_slot_exceeds_original_array")};
                    return false;
                }
                const SurfaceAddress address{zone, indices, vertices};
                const auto append = [&](SurfaceInput mesh) {
                    if (coverage) {
                        coverage->units.push_back({*root,
                            "world_surface",
                            "geometry",
                            {},
                            static_cast<std::uint32_t>(n),
                            surface_mesh(mesh).material_slot,
                            {},
                            static_cast<std::uint32_t>(decoded_surfaces.size()),
                            {}});
                    }
                    decoded_surfaces.push_back(std::move(mesh));
                    out.zones.push_back(zone);
                };
                if (reuse.record) {
                    sources[n] = address;
                }
                if (reuse.base && reuse.addresses) {
                    const auto next = std::ranges::upper_bound(*reuse.addresses, n, {}, &SurfaceBlock::first);
                    if (next != reuse.addresses->begin()) {
                        const auto &block = *std::prev(next);
                        const auto offset = n - block.first;
                        if (offset < block.count && block.address == address &&
                            block.mesh + offset < reuse.base->scene.meshes.size()) {
                            const auto &mesh = reuse.base->scene.meshes[block.mesh + offset];
                            std::uint32_t slot;
                            if (!u32(row, surface_wire.at("material_index"), slot, attempt_1_failure)) {
                                return false;
                            }
                            if (mesh.surface_index == n && mesh.material_slot == slot && slot < material_count) {
                                append(reuse.base->scene.meshes.owner(block.mesh + offset));
                                ++reuse.reads->reused_surfaces;
                                reuse.reads->shared_surface_bytes +=
                                    mesh_geometry_capacity(mesh) + mesh.payload.bytes.capacity();
                                return true;
                            }
                        }
                    }
                }
                const auto select = [&](std::uint32_t source,
                                        const Draw *&operation_output,
                                        diagnostics::Failure &operation_failure) -> bool {
                    const Cached *selected = nullptr;
                    if (source == partition_source) {
                        const Cached *value;
                        if (!cache(zones,
                                zone,
                                [&](std::optional<Draw> &operation_output,
                                    diagnostics::Failure &operation_failure) -> bool {
                            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> view;
                            if (!graph.asset_field(body,
                                    layout.transient_slots + std::size_t(zone) * layout.transient_stride,
                                    layout.transient_kind,
                                    view,
                                    operation_failure)) {
                                return false;
                            }
                            if (view) {
                                Draw draw;
                                if (!zone_draw(graph, *view, zone, draw, operation_failure)) {
                                    return false;
                                }
                                operation_output = std::optional<Draw>(std::move(draw));
                                return true;
                            }
                            if (external) {
                                std::optional<qcodex::asset_readers::ff25::native::WorldZoneSource> input;
                                if (!external(zone, input, operation_failure)) {
                                    return false;
                                }
                                if (input) {
                                    external_owner = std::move(input->graph);
                                    const qcodex::asset_readers::ff25::native::fastfile::LoadedZone *origin;
                                    if (!external_owner->origin(input->root, origin, operation_failure)) {
                                        return false;
                                    }
                                    Draw draw;
                                    if (!zone_draw(*external_owner,
                                            input->root,
                                            zone,
                                            draw,
                                            operation_failure,
                                            &origin->source)) {
                                        return false;
                                    }
                                    operation_output = std::optional<Draw>(std::move(draw));
                                    return true;
                                }
                            }
                            operation_output = std::optional<Draw>{};
                            return true;
                        },
                                value,
                                operation_failure)) {
                            return false;
                        }
                        selected = value;
                    } else {
                        const Cached *value;
                        if (!cache(shared,
                                source,
                                [&](std::optional<Draw> &operation_output,
                                    diagnostics::Failure &operation_failure) -> bool {
                            Draw draw;
                            if (!shared_draw(graph, surfaces, inputs, source, draw, operation_failure)) {
                                return false;
                            }
                            operation_output = std::optional<Draw>(std::move(draw));
                            return true;
                        },
                                value,
                                operation_failure)) {
                            return false;
                        }
                        selected = value;
                    }
                    if (selected->error) {
                        operation_failure = diagnostics::Failure{selected->error->code, selected->error->message};
                        return false;
                    }
                    operation_output = &*selected->draw;
                    return true;
                };
                const Draw *index_draw;
                if (!select(indices, index_draw, attempt_1_failure)) {
                    return false;
                }
                const Draw *vertex_draw;
                if (!select(vertices, vertex_draw, attempt_1_failure)) {
                    return false;
                }
                const Draw draw = {vertex_draw->vertices,
                    index_draw->lookup,
                    index_draw->tables,
                    vertex_draw->packed,
                    vertex_draw->packed_unresolved,
                    index_draw->index_source,
                    vertex_draw->packed_source,
                    index_draw->meshlet_layout,
                    index_draw->lookup_stride,
                    index_draw->index_layout,
                    vertex_draw->packed_layout};
                std::uint32_t material;
                if (!u32(row, surface_wire.at("material_index"), material, attempt_1_failure)) {
                    return false;
                }
                if (material >= material_count) {
                    attempt_1_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.world-geometry.world_material_slot_exceeds_table")};
                    return false;
                }
                std::optional<asset::MeshData> mesh;
                if (!surface(row,
                        ugb_row,
                        bounds.subspan(n * bounds_table.stride, bounds_table.stride),
                        surface_wire,
                        *draw_table.element,
                        bounds_table.element->wire,
                        draw,
                        static_cast<std::uint32_t>(n),
                        material,
                        zone,
                        static_cast<std::uint32_t>(partition_source),
                        static_cast<std::uint32_t>(layout.transient_count),
                        mesh,
                        attempt_1_failure,
                        stop)) {
                    return false;
                }
                if (mesh) {
                    append(std::move(*mesh));
                } else {
                    ++unknown;
                    if (coverage) {
                        coverage->units.push_back({*root,
                            "world_surface",
                            "geometry",
                            {},
                            static_cast<std::uint32_t>(n),
                            material,
                            {},
                            {},
                            asset::DataDiagnostic{"semantic_unknown",
                                qcodex::localization::message(
                                    "message.world-geometry.world_shared_packed_index_source_is_unresolved")}});
                    }
                }
                return true;
            }()) {
                const auto &e = attempt_1_failure;
                if (e.code != "input_missing" && e.code != "semantic_unknown" &&
                    (!coverage || !asset::isolatable_content_error(e.code))) {
                    operation_failure = diagnostics::Failure{e.code,
                        qcodex::localization::message(
                            "message.world-geometry.surface_zone_ugb", {e.message, n, zone, ugb_index})};
                    return false;
                }
                if (coverage) {
                    std::uint32_t read_9;
                    if (!u32(row, surface_wire.at("material_index"), read_9, operation_failure)) {
                        return false;
                    }
                    coverage->units.push_back({*root,
                        "world_surface",
                        "geometry",
                        {},
                        static_cast<std::uint32_t>(n),
                        read_9,
                        {},
                        {},
                        asset::DataDiagnostic{e.code, e.message}});
                }
                ++missing[{
                    indices, vertices, needs_zone ? zone : 0xffff, e.code, localization::render(e.message, "en")}];
            }
        }
        std::vector<std::size_t> sorted(decoded_surfaces.size());
        std::iota(sorted.begin(), sorted.end(), 0);
        const auto surface = [&](std::size_t index) {
            return surface_mesh(decoded_surfaces[index]).surface_index;
        };
        std::ranges::sort(sorted, {}, surface);
        std::vector<std::uint32_t> ordered_zones, remap(sorted.size());
        ordered_zones.reserve(sorted.size());
        out.meshes.reserve(sorted.size());
        for (const auto old : sorted) {
            remap[old] = static_cast<std::uint32_t>(ordered_zones.size());
            ordered_zones.push_back(out.zones[old]);
            if (reuse.record) {
                const auto first = surface(old);
                const auto address = sources[first];
                auto &blocks = *reuse.record;
                if (!blocks.empty() && blocks.back().address == address &&
                    blocks.back().first + blocks.back().count == first) {
                    ++blocks.back().count;
                } else {
                    blocks.push_back({address, first, remap[old], 1});
                }
            } else if (auto *mesh = std::get_if<asset::MeshData>(&decoded_surfaces[old])) {
                out.meshes.push_back(std::move(*mesh));
            } else {
                auto &borrowed = std::get<std::shared_ptr<const asset::MeshData>>(decoded_surfaces[old]);
                const auto slot = borrowed->material_slot;
                out.meshes.share(std::move(borrowed), slot);
            }
        }
        if (reuse.record) {
            QCODEX_MEASURE_SCOPE(Ff25::ShareWorldSurfaceBlocks);
            QCODEX_MEASURE_COUNT(Ff25::WorldSurfaceBlocks, reuse.record->size());
            for (const auto &range : *reuse.record) {
                auto block = std::make_shared<SurfaceStorage>();
                block->meshes.reserve(range.count);
                auto &bytes = block->bytes;
                for (std::size_t i = 0; i < range.count; ++i) {
                    auto &mesh = std::get<asset::MeshData>(decoded_surfaces[sorted[range.mesh + i]]);
                    bytes += mesh_geometry_capacity(mesh) + mesh.payload.bytes.capacity();
                    block->meshes.push_back(std::move(mesh));
                }
                if (const auto budget = graph.memory_budget();
                    budget && !budget->manage(block, bytes, operation_failure)) {
                    return false;
                }
                for (const auto &mesh : block->meshes) {
                    out.meshes.share(std::shared_ptr<const asset::MeshData>(block, &mesh), mesh.material_slot);
                }
            }
        }
        out.zones = std::move(ordered_zones);
        if (coverage) {
            for (auto &unit : coverage->units) {
                if (unit.object == "world_surface" && unit.mesh) {
                    unit.mesh = remap.at(*unit.mesh);
                }
            }
        }
        for (const auto &[key, count_missing] : missing) {
            const auto &[indices, vertices, zone, code, reason] = key;
            out.diagnostics.push_back({code,
                qcodex::localization::message("message.world-geometry.world_indices_vertices_zone_surfaces_unavailable",
                    {indices, vertices, zone, count_missing, reason})});
        }
        if (unknown) {
            out.diagnostics.push_back({"semantic_unknown",
                qcodex::localization::message(
                    "message.world-geometry.world_surfaces_have_no_declared_packed_bytes_for_direct_indices",
                    {unknown})});
        }
        const auto normals = std::ranges::count_if(out.meshes, [](const auto &m) {
            return !m.normals;
        });
        const auto uvs = std::ranges::count_if(out.meshes, [](const auto &m) {
            return !m.primary_uvs();
        });
        if (normals || uvs) {
            out.diagnostics.push_back({"semantic_unknown",
                qcodex::localization::message(
                    "message.world-geometry.world_channels_unresolved_qtangent_surfaces_uv_surfaces", {normals, uvs})});
        }
        if (reuse.reads) {
            reuse.reads->surfaces = static_cast<std::uint32_t>(out.meshes.size());
        }
        surface_progress.update(surface_count);
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
